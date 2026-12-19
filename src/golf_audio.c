#include "golf_audio.h"
#include "dsp_audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#if defined(USE_WIN32_GDI)
/* Fallback dummy audio for GDI build */
bool golf_audio_init(void) { return true; }
void golf_audio_shutdown(void) {}
void golf_audio_play_sfx(GolfSfxType sfx) { (void)sfx; }
void golf_audio_play_caddy_quote(int index) { (void)index; }
void golf_audio_play_voice_quote(GolfVoiceQuoteId quote_id) { (void)quote_id; }
void golf_audio_start_intro_music(void) {}
void golf_audio_stop_intro_music(void) {}
void golf_audio_update_ambient(fixed wind_speed, int water_proximity_percent) { (void)wind_speed; (void)water_proximity_percent; }
void golf_audio_update_ambient_pro(fixed wind_speed, int water_proximity_percent, int clubhouse_proximity_percent) { (void)wind_speed; (void)water_proximity_percent; (void)clubhouse_proximity_percent; }
void golf_audio_toggle_lounge_music(void) {}
bool golf_audio_is_lounge_music_on(void) { return false; }
void golf_audio_set_theme(int theme) { (void)theme; }
void golf_audio_set_festival_proximity(int proximity_percent) { (void)proximity_percent; }
void golf_audio_set_3d_focus(bool in_3d_focus) { (void)in_3d_focus; }
void golf_audio_play_sfx_spatial(GolfSfxType sfx, float pan_lr, float dist_norm, float vel_scale) { (void)sfx; (void)pan_lr; (void)dist_norm; (void)vel_scale; }
void golf_audio_set_listener(float cam_wx, float cam_wy, float right_dx, float right_dy, float zoom_scale) { (void)cam_wx; (void)cam_wy; (void)right_dx; (void)right_dy; (void)zoom_scale; }
void golf_audio_play_world_sfx(GolfSfxType sfx, float world_gx, float world_gy, float vel_scale) { (void)sfx; (void)world_gx; (void)world_gy; (void)vel_scale; }
#else
#include <SDL2/SDL.h>
#include <SDL2/SDL_audio.h>

#define AUDIO_SAMPLE_RATE    48000
#define AUDIO_CHANNELS       2
#define AUDIO_BUFFER_SAMPLES 1024
#define MAX_ACTIVE_VOICES    32

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
    int16_t *samples;       /* Interleaved stereo S16 @ 44100 Hz */
    uint32_t frame_count;   /* Number of stereo frames */
} WavClip;

/* Voice descriptor for polyphonic SFX / streamed WAV clips (48 kHz Spatial Stereo + Pitch-Jittered Hermite DSP) */
typedef struct {
    bool active;
    GolfSfxType type;
    const WavClip *wav;
    uint32_t sample_pos;
    uint32_t total_samples;
    double frac_pos;
    double pitch_step;
    float volume;
    float pan;         /* -1.0 (left) to +1.0 (right) */
    float vel_scale;   /* Shot power / impact velocity scale (0.5 .. 1.35) */
    float lpf_alpha;   /* Distance air-absorption 1-pole LPF coefficient (0.18 .. 1.0) */
    float lpf_l;
    float lpf_r;
    float reverb_send; /* Outdoor valley early-reflection + FDN reverb send (0.0 .. 0.45) */
    uint32_t foley_seed;
} SfxVoice;

static WavClip s_sfx_wavs[SFX_COUNT];
static WavClip s_caddy_quotes[8];
static WavClip s_voice_quotes[VOICE_QUOTE_COUNT];
static WavClip s_wav_intro_theme;
static WavClip s_wav_rave;
static WavClip s_wav_lounge_bushwood;
static WavClip s_wav_lounge_valk;
static WavClip s_wav_birds[3];
static WavClip s_wav_werewolf[2];
static WavClip s_wav_breeze;
static WavClip s_wav_shore;
static WavClip s_wav_creek;
static WavClip s_wav_dog_bark;

/* Dedicated Quote Voiceover Playback Channel */
static const WavClip *s_active_quote = NULL;
static uint32_t s_quote_pos = 0;

/* Spaced Random Environmental One-Shot Timers (samples @ 48000 Hz) — 3x sparser, zero overlap */
static int32_t s_env_dog_timer = AUDIO_SAMPLE_RATE * 110;
static int32_t s_env_werewolf_timer = AUDIO_SAMPLE_RATE * 75;
static int32_t s_env_shore_timer = AUDIO_SAMPLE_RATE * 38;
static int32_t s_env_wav_breeze_timer = AUDIO_SAMPLE_RATE * 48;
static int32_t s_env_wav_bird_timer = AUDIO_SAMPLE_RATE * 30;
static int32_t s_env_busy_cooldown = AUDIO_SAMPLE_RATE * 12; /* Global non-overlap guard + post-clip quiet gap */
static float s_rave_target_vol = 0.0f;
static float s_rave_current_vol = 0.0f;
static uint32_t s_rave_clock = 0;
static float s_ambient_wind_factor = 0.30f;
static float s_duck_cur = 1.0f;
static float s_3d_focus_target = 1.0f;
static float s_3d_focus_cur = 1.0f;
static Uint32 s_last_ui_click_ms = 0;
static float s_env_lp_l = 0.0f;
static float s_env_lp_r = 0.0f;

/* Fast PRNG for audio noise synthesis */
static uint32_t s_audio_rand = 54321;
static inline float audio_noise(void) {
    s_audio_rand = s_audio_rand * 1664525 + 1013904223;
    return ((float)(s_audio_rand & 0xFFFF) / 32768.0f) - 1.0f;
}

/* Ambient System State */
static float s_water_target_vol = 0.0f;
static float s_water_current_vol = 0.0f;
static float s_water_phase1 = 0.0f;
static float s_water_phase2 = 0.0f;

static float s_clubhouse_target_vol = 0.0f;
static float s_clubhouse_current_vol = 0.0f;

/* Random Water Gurgle Generator (intermittent with intervals of silence) */
static int32_t s_gurgle_timer_samples = AUDIO_SAMPLE_RATE * 5; /* First gurgle in ~5s */
static bool s_gurgle_active = false;
static uint32_t s_gurgle_pos = 0;
static uint32_t s_gurgle_dur = 0;
static float s_gurgle_pan = 0.0f;
static float s_gurgle_phases[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static float s_gurgle_freqs[4]  = { 260.0f, 390.0f, 520.0f, 320.0f };
static float s_gurgle_stream_phase = 0.0f;

/* Random Light Breeze Generator (intermittent with intervals of silence) */
static int32_t s_breeze_timer_samples = AUDIO_SAMPLE_RATE * 11; /* First breeze in ~11s */
static bool s_breeze_active = false;
static uint32_t s_breeze_pos = 0;
static uint32_t s_breeze_dur = 0;
static float s_breeze_pan = 0.0f;
static float s_breeze_filter1 = 0.0f;
static float s_breeze_filter2 = 0.0f;

/* Bird Chirp Generator */
static int32_t s_bird_timer_samples = AUDIO_SAMPLE_RATE * 2; /* First chirp in 2s */
static bool s_bird_active = false;
static uint32_t s_bird_pos = 0;
static uint32_t s_bird_dur = 0;
static float s_bird_base_freq = 2800.0f;
static float s_bird_pan = 0.0f;
static float s_bird_phase = 0.0f;

/* Polyphonic SFX Pool */
static SfxVoice s_voices[MAX_ACTIVE_VOICES];
static SDL_AudioDeviceID s_audio_device = 0;
static bool s_audio_ready = false;

/* Procedural Intro Melody Synthesizer: Instrumental "I'm Alright (Theme from Caddyshack)" (128 BPM) */
static bool s_intro_music_active = false;
static float s_intro_music_vol = 0.0f;
static float s_intro_music_target_vol = 0.0f;
static uint32_t s_music_sample_clock = 0;
static float s_m_bass_phase = 0.0f;
static float s_m_chord_phase[3] = { 0.0f, 0.0f, 0.0f };
static float s_m_lead_phase = 0.0f;
static float s_m_kick_phase = 0.0f;

/* SimGolf Lounge Mode & Theme Wildlife */
static int s_current_theme = 0;
static bool s_lounge_music_on = true;
static float s_lounge_vol = 0.0f;
static uint32_t s_lounge_clock = 0;
static float s_l_bass_phase = 0.0f;
static float s_l_ep_phases[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

/* Chord triads for 8 measures: Em, D, Em, C, D, Em, C, D */
static const float s_caddy_chords[8][3] = {
    { 329.63f, 392.00f, 493.88f }, /* 0: Em   (E4, G4, B4) */
    { 293.66f, 369.99f, 440.00f }, /* 1: D    (D4, F#4, A4) */
    { 329.63f, 392.00f, 493.88f }, /* 2: Em   (E4, G4, B4) */
    { 261.63f, 329.63f, 392.00f }, /* 3: C    (C4, E4, G4) */
    { 293.66f, 369.99f, 440.00f }, /* 4: D    (D4, F#4, A4) */
    { 329.63f, 392.00f, 493.88f }, /* 5: Em   (E4, G4, B4) */
    { 261.63f, 329.63f, 392.00f }, /* 6: C    (C4, E4, G4) */
    { 293.66f, 369.99f, 440.00f }  /* 7: D    (D4, F#4, A4) */
};

/* 128-step chord stab trigger mask (stabs on syncopated 16th beats) */
static const uint8_t s_caddy_chord_stabs[128] = {
    /* Meas 1 */ 0,0,1,0, 0,0,1,0, 1,0,0,1, 0,0,1,0,
    /* Meas 2 */ 0,0,1,0, 0,0,1,0, 1,0,0,1, 0,0,1,0,
    /* Meas 3 */ 0,0,1,0, 0,0,1,0, 1,0,0,1, 0,0,1,0,
    /* Meas 4 */ 0,0,1,0, 0,0,1,0, 1,0,0,1, 0,0,1,0,
    /* Meas 5 */ 1,0,0,1, 0,0,1,0, 0,1,0,1, 0,0,1,0,
    /* Meas 6 */ 1,0,0,1, 0,0,1,0, 0,1,0,1, 0,0,1,0,
    /* Meas 7 */ 0,0,1,0, 0,0,1,0, 1,0,0,1, 0,0,1,0,
    /* Meas 8 */ 0,0,1,0, 0,0,1,0, 1,0,1,0, 1,1,1,1
};

/* Driving 80s Slap/Synth Bassline in E minor (128 steps) */
static const float s_caddy_bass[128] = {
    /* Meas 1: E2 . E2 . E2 . D3 . E2 . G2 . A2 . E2 D2 */
    82.41f, 0.0f, 82.41f, 0.0f,  82.41f, 0.0f, 146.83f, 0.0f,
    82.41f, 0.0f, 98.00f, 0.0f, 110.00f, 0.0f, 82.41f, 146.83f,
    /* Meas 2: E2 . E2 . E2 . D3 . B2 . A2 . G2 . E2 . */
    82.41f, 0.0f, 82.41f, 0.0f,  82.41f, 0.0f, 146.83f, 0.0f,
    123.47f,0.0f, 110.00f,0.0f,  98.00f, 0.0f, 82.41f, 0.0f,
    /* Meas 3: E2 . E2 . E2 . D3 . E2 . G2 . A2 . E2 D2 */
    82.41f, 0.0f, 82.41f, 0.0f,  82.41f, 0.0f, 146.83f, 0.0f,
    82.41f, 0.0f, 98.00f, 0.0f, 110.00f, 0.0f, 82.41f, 146.83f,
    /* Meas 4: C3 . C3 . C3 . C3 . D3 . D3 . D3 . B2 . */
    130.81f,0.0f, 130.81f,0.0f, 130.81f,0.0f, 130.81f,0.0f,
    146.83f,0.0f, 146.83f,0.0f, 146.83f,0.0f, 123.47f,0.0f,
    /* Meas 5: E2 . E2 . E2 . E3 . G2 . A2 . B2 . D3 . (Chorus) */
    82.41f, 0.0f, 82.41f, 0.0f,  82.41f, 0.0f, 164.81f, 0.0f,
    98.00f, 0.0f, 110.00f,0.0f, 123.47f,0.0f, 146.83f, 0.0f,
    /* Meas 6: E2 . E2 . E2 . E3 . B2 . A2 . G2 . E2 . */
    82.41f, 0.0f, 82.41f, 0.0f,  82.41f, 0.0f, 164.81f, 0.0f,
    123.47f,0.0f, 110.00f,0.0f,  98.00f, 0.0f, 82.41f, 0.0f,
    /* Meas 7: C3 . C3 . C3 . C3 . D3 . D3 . D3 . D3 . */
    130.81f,0.0f, 130.81f,0.0f, 130.81f,0.0f, 130.81f,0.0f,
    146.83f,0.0f, 146.83f,0.0f, 146.83f,0.0f, 146.83f,0.0f,
    /* Meas 8: E2 . E2 . G2 . A2 . B2 . A2 . G2 . D2 . (Turnaround) */
    82.41f, 0.0f, 82.41f, 0.0f,  98.00f, 0.0f, 110.00f, 0.0f,
    123.47f,0.0f, 110.00f,0.0f,  98.00f, 0.0f, 73.42f,  0.0f
};

/* Unmistakable Lead Synth Hook: "I'm Alright (Theme from Caddyshack)" (128 steps) */
static const float s_caddy_lead[128] = {
    /* Meas 1: "I'm alright... nobody worry 'bout me" */
    493.88f, 0.0f, 493.88f, 0.0f,  493.88f, 0.0f, 440.00f, 0.0f,
    392.00f, 0.0f, 329.63f, 0.0f,  0.0f,    0.0f, 0.0f,    0.0f,
    /* Meas 2: "Nobody worry 'bout me..." */
    0.0f,    0.0f, 329.63f, 0.0f,  392.00f, 0.0f, 440.00f, 0.0f,
    392.00f, 0.0f, 329.63f, 0.0f,  0.0f,    0.0f, 0.0f,    0.0f,
    /* Meas 3: "Why you got to give me a fight..." */
    493.88f, 0.0f, 493.88f, 0.0f,  493.88f, 0.0f, 440.00f, 0.0f,
    392.00f, 0.0f, 329.63f, 0.0f,  0.0f,    0.0f, 0.0f,    0.0f,
    /* Meas 4: "Can't you just let it be..." */
    329.63f, 0.0f, 392.00f, 0.0f,  440.00f, 0.0f, 493.88f, 0.0f,
    440.00f, 0.0f, 392.00f, 0.0f,  329.63f, 0.0f, 0.0f,    0.0f,
    /* Meas 5: "I'm al-right!" (Chorus Hook!) */
    659.25f, 659.25f, 659.25f, 0.0f,  587.33f, 0.0f, 493.88f, 493.88f,
    493.88f, 0.0f,    0.0f,    0.0f,  0.0f,    0.0f, 0.0f,    0.0f,
    /* Meas 6: "I'm al-right!" */
    659.25f, 659.25f, 659.25f, 0.0f,  587.33f, 0.0f, 493.88f, 493.88f,
    493.88f, 0.0f,    0.0f,    0.0f,  0.0f,    0.0f, 0.0f,    0.0f,
    /* Meas 7: "Nobody worry 'bout me..." */
    440.00f, 0.0f, 392.00f, 0.0f,  440.00f, 0.0f, 493.88f, 0.0f,
    392.00f, 0.0f, 329.63f, 0.0f,  293.66f, 0.0f, 329.63f, 0.0f,
    /* Meas 8: Signature synth turnaround flourish! */
    329.63f, 0.0f, 392.00f, 0.0f,  440.00f, 0.0f, 493.88f, 0.0f,
    587.33f, 0.0f, 493.88f, 0.0f,  440.00f, 0.0f, 392.00f, 0.0f
};

/* Synthesis helper for single SFX sample */
static float synthesize_sfx_sample(SfxVoice *v) {
    float t = (float)v->sample_pos / (float)AUDIO_SAMPLE_RATE;
    float progress = (float)v->sample_pos / (float)v->total_samples;
    float out = 0.0f;
    
    switch (v->type) {
        case SFX_SWING_DRIVER: {
            /* PGA Tour Grade Driver: 115mph aerodynamic clubhead swoosh into explosive titanium crack,
             * massive 460cc hollow cavity sub-bass thump, and crystalline 2920 Hz titanium face ring */
            float whoosh = 0.0f;
            if (t < 0.065f) {
                float w_env = sinf((t / 0.065f) * (float)M_PI);
                float f_whoosh = 190.0f + 680.0f * (t / 0.065f);
                whoosh = (audio_noise() * 0.7f + sinf(2.0f * (float)M_PI * f_whoosh * t) * 0.3f) * w_env * 0.85f;
            }
            float hit_t = (t >= 0.035f) ? (t - 0.035f) : 0.0f;
            if (t >= 0.035f) {
                /* 1. Explosive Titanium Face Crack: dual high-frequency shell modes */
                float crack_env = expf(-hit_t * 36.0f);
                float face_modes = (sinf(2.0f * (float)M_PI * 3600.0f * hit_t) * 0.70f +
                                    sinf(2.0f * (float)M_PI * 4850.0f * hit_t) * 0.45f) * crack_env;
                float snap = audio_noise() * expf(-hit_t * 55.0f) * 1.45f;
                
                /* 2. Hollow 460cc Head Cavity Sub-Bass Thump: 220 Hz down to 68 Hz */
                float f_thump = 220.0f * expf(-hit_t * 32.0f) + 68.0f;
                float sub_kick = (sinf(2.0f * (float)M_PI * f_thump * hit_t) * 0.85f +
                                  sinf(2.0f * (float)M_PI * 38.0f * hit_t) * 0.45f) * expf(-hit_t * 15.0f);
                
                /* 3. Pure Titanium Overtone Ring (2920 Hz sustained for 90ms) */
                float ring = sinf(2.0f * (float)M_PI * 2920.0f * hit_t) * expf(-hit_t * 18.0f) * 0.45f;
                
                out = (whoosh * 0.4f + face_modes + snap + sub_kick + ring) * v->volume * 1.35f;
            } else {
                out = whoosh * v->volume * 0.85f;
            }
            break;
        }
        
        case SFX_SWING_IRON: {
            /* Forged Carbon Steel Iron: Aerodynamic swish into pure solid blade impact (1180, 2360, 3540 Hz),
             * solid core mass transfer thud (290 Hz), and crisp fairway turf shear */
            float whoosh = 0.0f;
            if (t < 0.05f) {
                whoosh = audio_noise() * sinf((t / 0.05f) * (float)M_PI) * 0.65f;
            }
            float hit_t = (t >= 0.025f) ? (t - 0.025f) : 0.0f;
            if (t >= 0.025f) {
                float hit_env = expf(-hit_t * 19.0f);
                /* Forged steel harmonics */
                float steel_ping = (sinf(2.0f * (float)M_PI * 1180.0f * hit_t) * 0.80f +
                                    sinf(2.0f * (float)M_PI * 2360.0f * hit_t) * 0.45f +
                                    sinf(2.0f * (float)M_PI * 3540.0f * hit_t) * 0.22f) * hit_env;
                /* Solid core mass transfer */
                float core_thud = sinf(2.0f * (float)M_PI * 290.0f * hit_t) * expf(-hit_t * 24.0f) * 0.75f;
                /* Immediate ball compression snap & turf divot shear */
                float snap = audio_noise() * expf(-hit_t * 48.0f) * 1.15f;
                float turf = audio_noise() * expf(-hit_t * 16.0f) * 0.35f;
                
                out = (whoosh * 0.35f + steel_ping + core_thud + snap + turf) * v->volume * 1.25f;
            } else {
                out = whoosh * v->volume * 0.7f;
            }
            break;
        }
        
        case SFX_SWING_WEDGE: {
            /* Spin-Milled High-Loft Wedge: Steep swish into aggressive groove friction "ZIP",
             * lush organic turf divot slice ("SHH-WUP!"), and solid urethane compression */
            float whoosh = 0.0f;
            if (t < 0.05f) {
                whoosh = audio_noise() * sinf((t / 0.05f) * (float)M_PI) * 0.65f;
            }
            float hit_t = (t >= 0.02f) ? (t - 0.02f) : 0.0f;
            if (t >= 0.02f) {
                /* Spin-milled groove bite friction (3400 Hz texture hiss) */
                float groove_zip = audio_noise() * sinf(2.0f * (float)M_PI * 3400.0f * hit_t) * expf(-hit_t * 32.0f) * 0.95f;
                /* Earth divot slice + low turf displacement */
                float turf_thump = sinf(2.0f * (float)M_PI * 210.0f * hit_t) * expf(-hit_t * 18.0f) * 0.85f;
                float grass_slice = audio_noise() * expf(-hit_t * 22.0f) * 1.10f;
                
                out = (whoosh * 0.4f + groove_zip + turf_thump + grass_slice) * v->volume * 1.20f;
            } else {
                out = whoosh * v->volume * 0.7f;
            }
            break;
        }
        
        case SFX_SWING_PUTTER: {
            /* Precision Milled Putter: Gentle smooth takeaway into sweet hollow composite chime
             * (480 Hz & 1120 Hz) with warm rubber-insert undertone (185 Hz) and dimpled ball roll */
            float whoosh = 0.0f;
            if (t < 0.035f) {
                whoosh = audio_noise() * sinf((t / 0.035f) * (float)M_PI) * 0.30f;
            }
            float hit_t = (t >= 0.015f) ? (t - 0.015f) : 0.0f;
            if (t >= 0.015f) {
                float env = expf(-hit_t * 24.0f);
                /* Milled face bell-like composite click */
                float chime = (sinf(2.0f * (float)M_PI * 480.0f * hit_t) * 0.75f +
                               sinf(2.0f * (float)M_PI * 1120.0f * hit_t) * 0.35f) * env;
                /* Soft insert cushion undertone */
                float insert = sinf(2.0f * (float)M_PI * 185.0f * hit_t) * env * 0.65f;
                float tap = audio_noise() * expf(-hit_t * 45.0f) * 0.45f;
                
                out = (whoosh * 0.3f + chime + insert + tap) * v->volume * 1.20f;
            } else {
                out = whoosh * v->volume * 0.5f;
            }
            break;
        }
        
        case SFX_BALL_BOUNCE: {
            /* Multi-layer Urethane Golf Ball Turf Rebound: Sharp cover click (2100 Hz),
             * dense polybutadiene elastic core thump (140 Hz down to 85 Hz), and turf blade rustle */
            float env = expf(-progress * 24.0f);
            float core_f = 140.0f * expf(-progress * 18.0f) + 85.0f;
            float core_thud = sinf(2.0f * (float)M_PI * core_f * t) * env * 0.95f;
            float cover_click = sinf(2.0f * (float)M_PI * 2100.0f * t) * expf(-progress * 42.0f) * 0.55f;
            float turf_brush = audio_noise() * expf(-progress * 28.0f) * 0.45f;
            out = (core_thud + cover_click + turf_brush) * v->volume * 0.95f;
            break;
        }
        
        case SFX_TREE_HIT: {
            /* Wood crack + leafy branch rustle */
            float wood_env = (t < 0.05f) ? (1.0f - t / 0.05f) : 0.0f;
            float wood = (sinf(2.0f * (float)M_PI * 180.0f * t) + audio_noise() * 0.7f) * wood_env;
            float leaf_env = expf(-progress * 6.0f);
            float leaf = audio_noise() * leaf_env * 0.45f;
            out = (wood * 0.8f + leaf) * v->volume;
            break;
        }
        
        case SFX_ROCK_HIT: {
            /* Heavy stone clang */
            float env = expf(-progress * 12.0f);
            float clang = (sinf(2.0f * (float)M_PI * 1320.0f * t) * 0.6f +
                           sinf(2.0f * (float)M_PI * 440.0f * t) * 0.4f) * env;
            float snap = audio_noise() * expf(-progress * 25.0f) * 0.6f;
            out = (clang + snap) * v->volume * 0.85f;
            break;
        }
        
        case SFX_WATER_SPLASH: {
            /* Water splash with descending bubble chirp */
            float env = expf(-progress * 4.5f);
            float bubble_freq = 650.0f * expf(-t * 6.0f) + 180.0f;
            float bubble = sinf(2.0f * (float)M_PI * bubble_freq * t) * env * 0.5f;
            float spray = audio_noise() * env * 0.65f;
            out = (bubble + spray) * v->volume;
            break;
        }
        
        case SFX_FOOTSTEP_GRASS: {
            /* Soft, crisp grass step */
            float env = expf(-progress * 18.0f);
            float rustle = audio_noise() * env * 0.45f;
            float step_sub = sinf(2.0f * (float)M_PI * 90.0f * t) * env * 0.35f;
            out = (rustle + step_sub) * v->volume * 0.5f;
            break;
        }
        
        case SFX_FOOTSTEP_SAND: {
            /* Gritty sand scuff */
            float env = expf(-progress * 14.0f);
            float scuff = audio_noise() * env * 0.6f;
            out = scuff * v->volume * 0.55f;
            break;
        }
        
        case SFX_FOOTSTEP_ROUGH: {
            /* Heather / heavy rough grass brush */
            float env = expf(-progress * 12.0f);
            float brush = audio_noise() * env * 0.55f;
            float low = sinf(2.0f * (float)M_PI * 75.0f * t) * env * 0.4f;
            out = (brush + low) * v->volume * 0.55f;
            break;
        }
        
        case SFX_FOOTSTEP_WOOD: {
            /* Hollow oak plank thud + gentle creak on bridge */
            float env = expf(-progress * 20.0f);
            float plank = sinf(2.0f * (float)M_PI * 140.0f * t) * env * 0.7f;
            float creak = sinf(2.0f * (float)M_PI * 420.0f * t) * expf(-progress * 35.0f) * 0.35f;
            float tap = audio_noise() * env * 0.35f;
            out = (plank + creak + tap) * v->volume * 0.65f;
            break;
        }
        
        case SFX_CUP_SINK: {
            /* Rich authentic golf cup sink: hollow plop -> plastic liner bounce -> pin flag rattle */
            if (t < 0.12f) {
                float p_env = expf(-t * 22.0f);
                float freq = 320.0f * expf(-t * 20.0f) + 150.0f;
                float plop = sinf(2.0f * (float)M_PI * freq * t) * p_env * 1.1f;
                float thud = audio_noise() * p_env * 0.45f;
                out = (plop + thud);
            } else if (t < 0.28f) {
                float rel_t = t - 0.12f;
                float r_env = expf(-rel_t * 22.0f);
                float clatter = (sinf(2.0f * (float)M_PI * 860.0f * rel_t) * 0.7f +
                                 sinf(2.0f * (float)M_PI * 1440.0f * rel_t) * 0.45f) * r_env;
                float tap = audio_noise() * r_env * 0.5f;
                out = (clatter + tap) * 1.15f;
            } else {
                float rel_t = t - 0.28f;
                float s_env = expf(-rel_t * 16.0f);
                float rattle = (sinf(2.0f * (float)M_PI * 680.0f * rel_t) * 0.6f +
                                sinf(2.0f * (float)M_PI * 1280.0f * rel_t) * 0.35f) * s_env;
                float click = audio_noise() * s_env * 0.35f;
                out = (rattle + click) * 0.9f;
            }
            out *= v->volume * 1.35f;
            break;
        }
        
        case SFX_SWEETSPOT: {
            /* Cheerful two-tone chime (1200 Hz & 1800 Hz) */
            float env = expf(-progress * 7.0f);
            float chime = (sinf(2.0f * (float)M_PI * 1200.0f * t) * 0.6f +
                           sinf(2.0f * (float)M_PI * 1800.0f * t) * 0.4f) * env;
            out = chime * v->volume * 0.7f;
            break;
        }
        
        case SFX_APPLAUSE_GOLF: {
            /* Polite, rhythmic golf gallery applause */
            float clap_pulse1 = expf(-fmodf(t * 8.5f, 1.0f) * 12.0f);
            float clap_pulse2 = expf(-fmodf((t + 0.06f) * 7.8f, 1.0f) * 14.0f);
            float clap_pulse3 = expf(-fmodf((t + 0.11f) * 9.2f, 1.0f) * 11.0f);
            float envelope = (t < 0.2f) ? (t / 0.2f) : expf(-(t - 0.2f) * 1.8f);
            float noise = audio_noise();
            float bandpass = sinf(2.0f * (float)M_PI * 1100.0f * t) * noise;
            out = (clap_pulse1 * 0.45f + clap_pulse2 * 0.35f + clap_pulse3 * 0.4f) * (noise * 0.6f + bandpass * 0.4f) * envelope * v->volume * 1.25f;
            break;
        }
        
        case SFX_CROWD_CHEER: {
            /* Enthusiastic gallery cheer & roar for birdie / hole-in-one */
            float env = (t < 0.35f) ? (t / 0.35f) : expf(-(t - 0.35f) * 1.6f);
            float roar_mod = sinf(2.0f * (float)M_PI * 6.5f * t) * 0.15f + 1.0f;
            float vocal1 = sinf(2.0f * (float)M_PI * (480.0f + 60.0f * sinf(t * 4.0f)) * t);
            float vocal2 = sinf(2.0f * (float)M_PI * 720.0f * t) * 0.5f;
            float noise = audio_noise() * 0.65f;
            float clap = expf(-fmodf(t * 11.0f, 1.0f) * 10.0f) * audio_noise() * 0.5f;
            out = ((vocal1 + vocal2) * 0.45f + noise + clap) * env * roar_mod * v->volume * 1.35f;
            break;
        }
        
        case SFX_CROWD_OOH: {
            /* Collective gallery gasp / groan */
            float env = (t < 0.15f) ? (t / 0.15f) : expf(-(t - 0.15f) * 2.5f);
            float freq = 340.0f * expf(-t * 2.2f) + 180.0f;
            float vocal = sinf(2.0f * (float)M_PI * freq * t) * 0.6f +
                          sinf(2.0f * (float)M_PI * (freq * 1.5f) * t) * 0.35f;
            float breath = audio_noise() * expf(-t * 3.0f) * 0.3f;
            out = (vocal + breath) * env * v->volume * 1.1f;
            break;
        }
        
        case SFX_BUILD_PLACE: {
            /* Crisp wooden mallet / construction placement tap */
            float env = expf(-progress * 28.0f);
            float pop = sinf(2.0f * (float)M_PI * 380.0f * t) * env * 0.85f;
            float snap = audio_noise() * expf(-progress * 45.0f) * 0.65f;
            out = (pop + snap) * v->volume * 0.95f;
            break;
        }
        
        case SFX_TERRAIN_SCULPT: {
            /* Earth/stone shift and rumble when raising/lowering elevation */
            float env = sinf(progress * (float)M_PI);
            float rumble_freq = 65.0f + 25.0f * sinf(t * 30.0f);
            float rumble = sinf(2.0f * (float)M_PI * rumble_freq * t) * 0.75f;
            float gravel = audio_noise() * 0.45f;
            out = (rumble + gravel) * env * v->volume * 0.9f;
            break;
        }
        
        case SFX_BEVERAGE_WHISTLE: {
            /* Cart Girl Playful Vocalization: Synthesized Voice saying "BOOM-STICK!" with cold beverage can clink-pop!
             * Syllable 1: "BOOM" (t = 0.00s to 0.28s)
             * Syllable 2: "STICK!" (t = 0.31s to 0.65s) */
            if (t < 0.28f) {
                /* Syllable 1: "BOOM" (/b/ -> /u/ -> /m/) */
                float t_syll = t / 0.28f;
                float f0 = 225.0f - t_syll * 25.0f; /* Pitch: 225 Hz to 200 Hz */
                float phase = 2.0f * (float)M_PI * f0 * t;
                /* Asymmetric glottal pulse */
                float glot = sinf(phase) + 0.35f * sinf(phase * 2.0f) + 0.15f * sinf(phase * 3.0f);
                
                /* Formants for /u/ ("oo"): F1 ~ 320 Hz, F2 ~ 880 Hz, F3 ~ 2300 Hz */
                float f1 = sinf(2.0f * (float)M_PI * 320.0f * t) * 0.60f;
                float f2 = sinf(2.0f * (float)M_PI * 880.0f * t) * 0.40f;
                float f3 = sinf(2.0f * (float)M_PI * 2300.0f * t) * 0.18f;
                
                /* Initial /b/ plosive pop (first 25ms) */
                float b_burst = (t < 0.025f) ? (sinf(2.0f * (float)M_PI * 135.0f * t) * 0.45f + audio_noise() * 0.15f) : 0.0f;
                
                /* Vowel amplitude envelope with smooth onset and nasal decay */
                float env = sinf(t_syll * (float)M_PI);
                if (t_syll > 0.75f) {
                    /* /m/ nasal closure */
                    f1 = sinf(2.0f * (float)M_PI * 260.0f * t) * 0.50f;
                    f2 = sinf(2.0f * (float)M_PI * 1050.0f * t) * 0.20f;
                    f3 = 0.0f;
                }
                
                out = (b_burst + glot * (f1 + f2 + f3) * 0.55f) * env * v->volume * 0.85f;
            } else if (t >= 0.31f && t < 0.65f) {
                /* Syllable 2: "STICK!" (/s/ -> /t/ -> /ih/ -> /k/) */
                float t_syll2 = t - 0.31f;
                
                if (t_syll2 < 0.075f) {
                    /* /s/ sibilant: bandpassed high frequency white noise (5500-7500 Hz) */
                    float s_env = sinf((t_syll2 / 0.075f) * (float)M_PI);
                    float hiss = audio_noise() * (0.45f + 0.3f * sinf(2.0f * (float)M_PI * 6200.0f * t_syll2));
                    out = hiss * s_env * v->volume * 0.55f;
                } else if (t_syll2 >= 0.075f && t_syll2 < 0.095f) {
                    /* /t/ closure gap + tiny 3ms transient burst */
                    float t_burst_t = t_syll2 - 0.090f;
                    if (t_burst_t >= 0.0f && t_burst_t < 0.005f) {
                        out = (sinf(2.0f * (float)M_PI * 3800.0f * t_burst_t) * 0.5f + audio_noise() * 0.25f) * v->volume * 0.65f;
                    }
                } else if (t_syll2 >= 0.095f && t_syll2 < 0.22f) {
                    /* /ih/ ("ih") vowel: F0 ~ 255 Hz -> 238 Hz */
                    float v_t = t_syll2 - 0.095f;
                    float v_prog = v_t / 0.125f;
                    float f0_2 = 255.0f - v_prog * 17.0f;
                    float phase2 = 2.0f * (float)M_PI * f0_2 * v_t;
                    float glot2 = sinf(phase2) + 0.35f * sinf(phase2 * 2.0f) + 0.15f * sinf(phase2 * 3.0f);
                    
                    /* Formants for /ih/: F1 ~ 430 Hz, F2 ~ 1980 Hz, F3 ~ 2650 Hz */
                    float f1 = sinf(2.0f * (float)M_PI * 430.0f * v_t) * 0.60f;
                    float f2 = sinf(2.0f * (float)M_PI * 1980.0f * v_t) * 0.45f;
                    float f3 = sinf(2.0f * (float)M_PI * 2650.0f * v_t) * 0.25f;
                    float env2 = sinf(v_prog * (float)M_PI);
                    out = glot2 * (f1 + f2 + f3) * 0.50f * env2 * v->volume * 0.85f;
                } else {
                    /* /k/ plosive release + ice-cold beverage can tab "click-pop!" */
                    float k_t = t_syll2 - 0.22f;
                    float k_env = expf(-k_t * 38.0f);
                    float k_burst = audio_noise() * expf(-k_t * 48.0f) * 0.45f;
                    /* Crisp metallic can pop & glass clink (2850 Hz & 4150 Hz) */
                    float can_pop = (sinf(2.0f * (float)M_PI * 2850.0f * k_t) * 0.45f +
                                     sinf(2.0f * (float)M_PI * 4150.0f * k_t) * 0.30f) * k_env;
                    out = (k_burst + can_pop) * v->volume * 0.85f;
                }
            }
            break;
        }
        
        case SFX_GOPHER_CHUCKLE: {
            /* Caddyshack mischievous gopher squeak/chuckle: 4 rapid high-pitched squeaks ("Heh-heh-heh-heh!") */
            float chirp_dur = 0.085f;
            float gap_dur = 0.035f;
            float cycle = chirp_dur + gap_dur;
            int chirp_idx = (int)(t / cycle);
            float t_in_cycle = fmodf(t, cycle);
            if (chirp_idx < 4 && t_in_cycle < chirp_dur) {
                float progress = t_in_cycle / chirp_dur;
                /* Pitch sweeps up 1400 Hz to 2400 Hz with playful vibrato */
                float base_f = 1400.0f + (float)chirp_idx * 160.0f;
                float g_freq = base_f + progress * 700.0f + sinf(progress * 42.0f) * 80.0f;
                float g_env = sinf(progress * (float)M_PI);
                float phase = 2.0f * (float)M_PI * g_freq * t;
                float tone = sinf(phase) + 0.35f * sinf(phase * 2.0f) + 0.15f * sinf(phase * 3.0f);
                out = tone * g_env * v->volume * 1.25f;
            }
            break;
        }
        
        case SFX_GOPHER_GULP: {
            /* Comical subterranean suction gulp ("FWUMP-bloop!") as ball vanishes down gopher hole */
            if (t < 0.12f) {
                /* Downward suction woosh/pop (540 Hz down to 90 Hz) */
                float progress = t / 0.12f;
                float f_drop = 540.0f * expf(-progress * 3.2f) + 90.0f;
                float phase = 2.0f * (float)M_PI * f_drop * t;
                float env = sinf(progress * (float)M_PI);
                float air = audio_noise() * 0.25f * (1.0f - progress);
                out = (sinf(phase) * 0.75f + air) * env * v->volume * 1.40f;
            } else if (t < 0.32f) {
                /* Subterranean resonant bubble bloop (180 Hz) */
                float t2 = t - 0.12f;
                float f_bloop = 220.0f * expf(-t2 * 14.0f) + 120.0f;
                float phase = 2.0f * (float)M_PI * f_bloop * t2;
                float env2 = expf(-t2 * 18.0f);
                out = sinf(phase) * env2 * v->volume * 1.30f;
            }
            break;
        }
        
        case SFX_CARL_EXPLOSION: {
            /* Carl Spackler Massive TNT Dynamite Detonation!
             * Sub-bass boom falling 130 Hz down to 26 Hz + noise blast & falling clods */
            float sub_bass = 0.0f;
            if (t < 0.45f) {
                float k_freq = 130.0f * expf(-t * 12.0f) + 26.0f;
                float phase = 2.0f * (float)M_PI * k_freq * t;
                sub_bass = sinf(phase) * expf(-t * 8.0f) * 0.95f;
            }
            float noise_blast = audio_noise() * expf(-t * 6.5f) * 0.75f;
            float dirt_rumble = audio_noise() * expf(-t * 3.2f) * 0.35f;
            out = (sub_bass + noise_blast + dirt_rumble) * v->volume * 1.35f;
            if (out > 1.0f) out = 1.0f;
            if (out < -1.0f) out = -1.0f;
            break;
        }
        
        case SFX_CARL_HOSE: {
            /* Carl Spackler High-Pressure Water Hose Spray into burrow */
            float hiss = audio_noise() * 0.50f;
            float flow = sinf(t * 18.0f) * 0.15f + 0.85f;
            float gurgle = sinf(2.0f * (float)M_PI * (160.0f + sinf(t * 32.0f) * 40.0f) * t) * 0.25f;
            float env = (t < 0.1f) ? (t / 0.1f) : ((t > 0.9f) ? (1.0f - (t - 0.9f) / 0.3f) : 1.0f);
            out = (hiss * flow + gurgle) * env * v->volume * 1.10f;
            break;
        }

        case SFX_SIREN: {
            /* Police Cart Siren: Wailing electronic siren sweeping 650 Hz to 950 Hz */
            float lfo = sinf(2.0f * (float)M_PI * 2.2f * t);
            float f_siren = 780.0f + lfo * 160.0f;
            float phase = 2.0f * (float)M_PI * f_siren * t;
            float tone = sinf(phase) + 0.35f * sinf(phase * 2.0f) + 0.15f * sinf(phase * 3.0f);
            float env = (t < 0.05f) ? (t / 0.05f) : ((progress > 0.85f) ? (1.0f - progress) / 0.15f : 1.0f);
            out = tone * env * v->volume * 1.05f;
            break;
        }

        case SFX_SHOTGUN: {
            /* Ash Williams 12-Gauge Double Barrel Shotgun: Thunderous blast + metallic pump */
            if (t < 0.30f) {
                float blast_t = t;
                float low_f = 160.0f * expf(-blast_t * 18.0f) + 32.0f;
                float thump = sinf(2.0f * (float)M_PI * low_f * blast_t) * expf(-blast_t * 12.0f);
                float crack = audio_noise() * expf(-blast_t * 9.0f) * 1.4f;
                out = (thump * 0.9f + crack * 1.1f) * v->volume * 1.4f;
            } else if (t >= 0.35f && t < 0.65f) {
                /* Pump action metal clack */
                float pt = t - 0.35f;
                float clack_t = (pt < 0.15f) ? pt : (pt - 0.15f);
                float clack_env = expf(-clack_t * 45.0f);
                float clack_tone = sinf(2.0f * (float)M_PI * 1850.0f * clack_t) * 0.6f +
                                   sinf(2.0f * (float)M_PI * 3400.0f * clack_t) * 0.4f;
                out = (clack_tone + audio_noise() * 0.35f) * clack_env * v->volume * 0.85f;
            }
            break;
        }

        case SFX_CHAINSAW: {
            /* Ash Williams Chainsaw: Gritty 2-stroke engine revving and tearing teeth */
            float rev = 110.0f + 55.0f * sinf(2.0f * (float)M_PI * 3.5f * t) + 15.0f * sinf(t * 40.0f);
            float saw_phase = 2.0f * (float)M_PI * rev * t;
            float saw = (fmodf(saw_phase, 2.0f * (float)M_PI) / (float)M_PI) - 1.0f;
            float sub = sinf(saw_phase * 0.5f) * 0.4f;
            float grit = audio_noise() * 0.35f;
            float env = (t < 0.08f) ? (t / 0.08f) : ((progress > 0.88f) ? (1.0f - progress) / 0.12f : 1.0f);
            out = (saw * 0.7f + sub + grit) * env * v->volume * 1.15f;
            break;
        }

        case SFX_ZOMBIE: {
            /* Undead Groan: Low guttural formant slide ("Braaaains...") */
            float z_freq = 85.0f * expf(-t * 0.45f) + 45.0f + sinf(t * 14.0f) * 6.0f;
            float z_phase = 2.0f * (float)M_PI * z_freq * t;
            float z_pulse = (sinf(z_phase) > 0.1f) ? 0.7f : -0.7f;
            float z_formant = sinf(z_phase * 4.2f) * 0.4f + sinf(z_phase * 7.5f) * 0.25f;
            float rasp = audio_noise() * 0.25f;
            float env = sinf(progress * (float)M_PI);
            out = (z_pulse * 0.5f + z_formant + rasp) * env * v->volume * 1.25f;
            break;
        }

        case SFX_SEAMONSTER: {
            /* Sea Monster Eruption & Leviathan Roar: Huge surge splash + cavernous growl */
            float water_surge = audio_noise() * expf(-t * 2.2f) * 0.75f;
            float roar_freq = 62.0f + sinf(t * 12.0f) * 16.0f;
            float roar_phase = 2.0f * (float)M_PI * roar_freq * t;
            float roar = (sinf(roar_phase) + 0.45f * sinf(roar_phase * 2.0f) + 0.2f * sinf(roar_phase * 3.0f));
            float env = sinf(progress * (float)M_PI);
            out = (water_surge * 0.6f + roar * 0.8f) * env * v->volume * 1.35f;
            break;
        }

        case SFX_BURP: {
            /* Comical Guttural Burp: low vocal fry pulse with resonant frequency wobble & throat flutter */
            float b_freq = 92.0f + sinf(t * 32.0f) * 18.0f - progress * 24.0f;
            float b_phase = 2.0f * (float)M_PI * b_freq * t;
            float b_pulse = (sinf(b_phase) > 0.15f) ? 0.8f : -0.6f;
            float formant = sinf(b_phase * 2.8f) * 0.45f + sinf(b_phase * 5.2f) * 0.3f;
            float flutter = audio_noise() * 0.35f * (0.6f + 0.4f * sinf(t * 44.0f));
            float env = (progress < 0.15f) ? (progress / 0.15f) : ((progress > 0.8f) ? (1.0f - progress) / 0.2f : 1.0f);
            out = (b_pulse * 0.55f + formant * 0.5f + flutter * 0.4f) * env * v->volume * 1.45f;
            break;
        }

        case SFX_GOLFER_JUMP: {
            /* Springy athletic leap: upward frequency sweep with resonant bounce */
            float j_freq = 190.0f + 240.0f * (1.0f - expf(-t * 12.0f));
            float j_phase = 2.0f * (float)M_PI * j_freq * t;
            float j_sine = sinf(j_phase);
            float j_env = expf(-t * 9.0f);
            out = j_sine * j_env * v->volume * 1.1f;
            break;
        }

        case SFX_SAND_SPLASH: {
            /* Heavy bunker sand trap blast: soft thud + gritty granular sand spray */
            float sand_thump = sinf(2.0f * (float)M_PI * (115.0f * expf(-t * 16.0f)) * t) * expf(-t * 20.0f) * 0.70f;
            float spray_env = (t < 0.05f) ? (t / 0.05f) : expf(-(t - 0.05f) * 8.5f);
            float grit = audio_noise() * spray_env * 0.85f;
            float patter = sinf(2.0f * (float)M_PI * 1950.0f * t) * audio_noise() * expf(-t * 12.0f) * 0.35f;
            out = (sand_thump + grit + patter) * v->volume * 1.15f;
            break;
        }

        case SFX_UI_CLICK: {
            /* Crisp SimGolf wooden/marimba click */
            float env = expf(-t * 52.0f);
            float tone = sinf(2.0f * (float)M_PI * 720.0f * t) * 0.65f +
                         sinf(2.0f * (float)M_PI * 1440.0f * t) * 0.35f;
            out = tone * env * v->volume * 0.80f;
            break;
        }

        case SFX_CASH_REGISTER: {
            /* Mechanical drawer slide + bright double bell CHA-CHING! */
            float drawer = (t < 0.06f) ? (audio_noise() * expf(-t * 40.0f) * 0.45f) : 0.0f;
            float chime_t = (t > 0.05f) ? (t - 0.05f) : 0.0f;
            float bell = 0.0f;
            if (t >= 0.05f) {
                float env = expf(-chime_t * 10.5f);
                bell = (sinf(2.0f * (float)M_PI * 1760.0f * chime_t) * 0.55f +
                        sinf(2.0f * (float)M_PI * 2637.0f * chime_t) * 0.45f +
                        sinf(2.0f * (float)M_PI * 3520.0f * chime_t) * 0.30f) * env;
            }
            out = (drawer + bell) * v->volume * 0.90f;
            break;
        }

        case SFX_SAD_TROMBONE: {
            /* Comical descending 4-note brass trombone: Wah - Wah - Wah - Waaaah... */
            static const float notes[4] = { 233.08f, 220.00f, 207.65f, 196.00f };
            int idx = (progress < 0.22f) ? 0 : ((progress < 0.44f) ? 1 : ((progress < 0.66f) ? 2 : 3));
            float seg_t = (idx < 3) ? (fmodf(t, 0.24f)) : (t - 0.66f);
            float f = notes[idx];
            if (idx == 3 && seg_t > 0.08f) f -= (seg_t - 0.08f) * 28.0f;
            float vib = sinf(2.0f * (float)M_PI * 6.5f * t) * 2.5f;
            float ph = 2.0f * (float)M_PI * (f + vib) * t;
            float brass = sinf(ph) * 0.60f + sinf(ph * 2.0f) * 0.40f + sinf(ph * 3.0f) * 0.22f;
            float env = (seg_t < 0.02f) ? (seg_t / 0.02f) : expf(-seg_t * ((idx == 3) ? 2.4f : 5.0f));
            out = brass * env * v->volume * 0.95f;
            break;
        }

        case SFX_BIRDIE_FANFARE: {
            /* Country club bright brass + chime major-9th arpeggio! */
            static const float notes[5] = { 523.25f, 659.25f, 783.99f, 987.77f, 1174.66f };
            float chord = 0.0f;
            for (int n = 0; n < 5; ++n) {
                float nt = t - n * 0.085f;
                if (nt >= 0.0f) {
                    float env = (nt < 0.01f) ? (nt / 0.01f) : expf(-nt * 3.2f);
                    float w = sinf(2.0f * (float)M_PI * notes[n] * nt) +
                              0.35f * sinf(4.0f * (float)M_PI * notes[n] * nt);
                    chord += w * env * 0.24f;
                }
            }
            out = chord * v->volume * 1.10f;
            break;
        }

        case SFX_MOOD_HAPPY: {
            /* Ascending two-note SimGolf happy sparkle */
            float f = (t < 0.10f) ? 783.99f : 1174.66f;
            float st = (t < 0.10f) ? t : (t - 0.10f);
            float env = expf(-st * 16.0f);
            out = (sinf(2.0f * (float)M_PI * f * t) + 0.35f * sinf(4.0f * (float)M_PI * f * t)) * env * v->volume * 0.85f;
            break;
        }

        case SFX_MOOD_GRUMBLE: {
            /* Grumpy Judge Smails comic low mutter */
            float f = 132.0f + sinf(t * 24.0f) * 18.0f - progress * 25.0f;
            float ph = 2.0f * (float)M_PI * f * t;
            float mod = 0.6f + 0.4f * sinf(t * 38.0f);
            float env = sinf(progress * (float)M_PI);
            out = (sinf(ph) * 0.6f + sinf(ph * 2.1f) * 0.4f) * mod * env * v->volume * 0.90f;
            break;
        }

        case SFX_FIZZ_POUR: {
            /* Crystal ice clink + cold beverage fizzy pour */
            float clink = (sinf(2.0f * (float)M_PI * 3150.0f * t) * 0.5f +
                           sinf(2.0f * (float)M_PI * 4420.0f * t) * 0.35f) * expf(-t * 19.0f);
            float fizz_env = (t > 0.04f) ? sinf(((t - 0.04f) / 0.55f) * (float)M_PI) : 0.0f;
            if (fizz_env < 0.0f) fizz_env = 0.0f;
            float fizz = audio_noise() * fizz_env * 0.38f;
            out = (clink + fizz) * v->volume * 0.95f;
            break;
        }

        default:
            break;
    }
    
    v->sample_pos++;
    if (v->sample_pos >= v->total_samples) {
        v->active = false;
    }
    return out;
}

/* Synthesize single music sample for Intro Melody: "I'm Alright (Theme from Caddyshack)" (128 BPM) */
static void synthesize_music_sample(uint32_t clock, float vol, float *out_l, float *out_r) {
    uint32_t step_samples = (AUDIO_SAMPLE_RATE * 15) / 128; /* 128 BPM 16th note at 48000 Hz */
    /* Start 2 bars before chorus (Bar 3, step 32) and loop 2 bars after chorus (through Bar 8, step 127).
     * Total loop = 6 bars = 96 steps. */
    uint32_t loop_steps = 96;
    uint32_t total_loop = step_samples * loop_steps;
    uint32_t loop_pos = clock % total_loop;
    uint32_t step = 32 + ((loop_pos / step_samples) % loop_steps);
    uint32_t step_pos = loop_pos % step_samples;
    float t_step = (float)step_pos / (float)AUDIO_SAMPLE_RATE;
    
    /* 1. Rhythm Section (Driving 80s Rock Drum Beat) */
    float drum = 0.0f;
    uint32_t meas_step = step % 16;
    
    /* Kick drum on beats 1, 2, 3, 4 and syncopated pickup */
    bool is_kick = (meas_step == 0 || meas_step == 4 || meas_step == 8 || meas_step == 12 || meas_step == 10);
    if (is_kick && t_step < 0.12f) {
        float k_freq = 135.0f * expf(-t_step * 38.0f) + 42.0f;
        s_m_kick_phase += 2.0f * (float)M_PI * k_freq / (float)AUDIO_SAMPLE_RATE;
        if (s_m_kick_phase > 2.0f * (float)M_PI) s_m_kick_phase -= 2.0f * (float)M_PI;
        drum += sinf(s_m_kick_phase) * expf(-t_step * 24.0f) * 0.45f;
    }
    
    /* Snare on backbeats 2 and 4 (meas_step 4 and 12) + measure 8 fill */
    bool is_snare = (meas_step == 4 || meas_step == 12 || (step >= 124 && step <= 127));
    if (is_snare && t_step < 0.18f) {
        float s_body = sinf(2.0f * (float)M_PI * 185.0f * t_step) * expf(-t_step * 26.0f);
        float s_noise = audio_noise() * expf(-t_step * 18.0f);
        drum += (s_body * 0.35f + s_noise * 0.65f) * 0.36f;
    }
    
    /* Hi-hat on 8th notes */
    if ((meas_step % 2) == 0 && t_step < 0.05f) {
        drum += audio_noise() * expf(-t_step * 68.0f) * 0.10f;
    }
    
    /* 2. Driving 80s Slap/Synth Bass ("I'm Alright" bassline) */
    float bass = 0.0f;
    float b_freq = s_caddy_bass[step];
    if (b_freq > 0.0f) {
        s_m_bass_phase += 2.0f * (float)M_PI * b_freq / (float)AUDIO_SAMPLE_RATE;
        if (s_m_bass_phase > 2.0f * (float)M_PI) s_m_bass_phase -= 2.0f * (float)M_PI;
        float b_env = expf(-t_step * 13.0f);
        bass = (sinf(s_m_bass_phase) + 0.42f * sinf(s_m_bass_phase * 2.0f) + 0.15f * sinf(s_m_bass_phase * 3.0f)) * b_env * 0.38f;
    }
    
    /* 3. Punchy 80s Synth Brass Stabs */
    float chord = 0.0f;
    if (s_caddy_chord_stabs[step]) {
        float c_env = expf(-t_step * 7.5f);
        for (int k = 0; k < 3; ++k) {
            float cf = s_caddy_chords[step / 16][k];
            s_m_chord_phase[k] += 2.0f * (float)M_PI * cf / (float)AUDIO_SAMPLE_RATE;
            if (s_m_chord_phase[k] > 2.0f * (float)M_PI) s_m_chord_phase[k] -= 2.0f * (float)M_PI;
            float saw = sinf(s_m_chord_phase[k]) + 0.35f * sinf(s_m_chord_phase[k] * 2.0f) + 0.15f * sinf(s_m_chord_phase[k] * 3.0f);
            chord += saw * c_env * 0.085f;
        }
    }
    
    /* 4. Lead Synthesizer ("I'm Alright" Theme Melody) */
    float lead = 0.0f;
    float m_freq = s_caddy_lead[step];
    if (m_freq > 0.0f) {
        float l_env = (t_step < 0.012f) ? (t_step / 0.012f) : expf(-t_step * 2.8f);
        float vibrato = (t_step > 0.06f) ? (sinf((t_step - 0.06f) * 36.0f) * 0.025f) : 0.0f;
        s_m_lead_phase += 2.0f * (float)M_PI * (m_freq * (1.0f + vibrato)) / (float)AUDIO_SAMPLE_RATE;
        if (s_m_lead_phase > 2.0f * (float)M_PI) s_m_lead_phase -= 2.0f * (float)M_PI;
        float l_wave = sinf(s_m_lead_phase) + 0.28f * sinf(s_m_lead_phase * 2.0f) + 0.12f * sinf(s_m_lead_phase * 4.0f);
        lead = l_wave * l_env * 0.35f;
    }
    
    /* Stereo Mix: Drums & Bass Center, Chords slightly Left, Lead slightly Right */
    *out_l = (drum * 0.5f + bass * 0.5f + chord * 0.65f + lead * 0.45f) * vol;
    *out_r = (drum * 0.5f + bass * 0.5f + chord * 0.35f + lead * 0.55f) * vol;
}

/* Soft SimGolf Country-Club Lounge Groove (Rhodes + Upright Bass) */
static void synthesize_lounge_sample(uint32_t clock, float vol, float *out_l, float *out_r) {
    /* Smooth 96 BPM Bossa groove: Fmaj7 -> Bbmaj7 -> Gm7 -> C9 */
    static const float chords[4][4] = {
        { 174.61f, 261.63f, 329.63f, 440.00f }, /* Fmaj7 */
        { 233.08f, 349.23f, 440.00f, 587.33f }, /* Bbmaj7 */
        { 196.00f, 293.66f, 349.23f, 466.16f }, /* Gm7 */
        { 261.63f, 329.63f, 466.16f, 587.33f }  /* C9 */
    };
    static const float bass_roots[4] = { 87.31f, 116.54f, 98.00f, 130.81f };
    uint32_t bar_samples = AUDIO_SAMPLE_RATE * 2; /* ~2s per chord bar */
    uint32_t bar = (clock / bar_samples) % 4;
    uint32_t bar_pos = clock % bar_samples;
    float t_bar = (float)bar_pos / (float)AUDIO_SAMPLE_RATE;

    /* Warm upright bass on beat 1 & dotted-quarter syncopation */
    float b_env = (t_bar < 0.85f) ? expf(-t_bar * 2.8f) : expf(-(t_bar - 0.85f) * 3.2f);
    float b_freq = bass_roots[bar] * ((t_bar >= 0.85f && t_bar < 1.35f) ? 1.5f : 1.0f);
    s_l_bass_phase += 2.0f * (float)M_PI * b_freq / (float)AUDIO_SAMPLE_RATE;
    if (s_l_bass_phase > 2.0f * (float)M_PI) s_l_bass_phase -= 2.0f * (float)M_PI;
    float bass = (sinf(s_l_bass_phase) * 0.8f + 0.2f * sinf(s_l_bass_phase * 2.0f)) * b_env * 0.30f;

    /* Rhodes Electric Piano soft bossa stabs */
    float ep_t = fmodf(t_bar, 0.50f);
    float ep_env = (ep_t < 0.01f) ? (ep_t / 0.01f) : expf(-ep_t * 3.6f);
    float ep = 0.0f;
    for (int n = 0; n < 4; ++n) {
        s_l_ep_phases[n] += 2.0f * (float)M_PI * chords[bar][n] / (float)AUDIO_SAMPLE_RATE;
        if (s_l_ep_phases[n] > 2.0f * (float)M_PI) s_l_ep_phases[n] -= 2.0f * (float)M_PI;
        ep += sinf(s_l_ep_phases[n]) * ep_env * 0.085f;
    }

    *out_l = (bass + ep * 0.65f) * vol;
    *out_r = (bass + ep * 0.35f) * vol;
}

/* Audio Callback (Runs on audio thread) */
static void audio_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int16_t *buffer = (int16_t *)stream;
    int num_samples = len / (sizeof(int16_t) * AUDIO_CHANNELS);
    
    for (int i = 0; i < num_samples; ++i) {
        /* 1. Update smooth ambient volume transitions */
        s_water_current_vol += (s_water_target_vol - s_water_current_vol) * 0.0005f;
        s_clubhouse_current_vol += (s_clubhouse_target_vol - s_clubhouse_current_vol) * 0.0005f;
        
        /* 2. Water Ambient (gentle ripple when near water) */
        float water_sample = 0.0f;
        if (s_water_current_vol > 0.001f) {
            s_water_phase1 += 0.0035f;
            if (s_water_phase1 > 2.0f * (float)M_PI) s_water_phase1 -= 2.0f * (float)M_PI;
            s_water_phase2 += 0.008f;
            if (s_water_phase2 > 2.0f * (float)M_PI) s_water_phase2 -= 2.0f * (float)M_PI;
            float w_sine = (sinf(s_water_phase1) * 0.5f + sinf(s_water_phase2) * 0.3f);
            water_sample = w_sine * s_water_current_vol * 0.35f;
        }
        
        /* 3. Clubhouse Ambient (soft patio murmur & faint glasses) */
        float clubhouse_sample = 0.0f;
        if (s_clubhouse_current_vol > 0.001f) {
            float murmur = audio_noise() * 0.12f;
            clubhouse_sample = murmur * s_clubhouse_current_vol * 0.4f;
        }
        
        /* 4. Procedural Theme Wildlife (Songbirds / Desert Hawk / Nocturnal Owl) */
        float bird_left = 0.0f;
        float bird_right = 0.0f;
        
        if (s_bird_active) {
            float b_prog = (float)s_bird_pos / (float)s_bird_dur;
            float freq_mod;
            float b_env;
            if (s_current_theme == 1) {
                /* Desert Hawk downward canyon cry */
                freq_mod = -b_prog * 750.0f;
                b_env = sinf(b_prog * (float)M_PI);
            } else if (s_current_theme == 2) {
                /* Nocturnal Owl twin hoot ("hoo... hoo-hoo!") */
                freq_mod = -b_prog * 60.0f;
                float pulse = (b_prog < 0.32f) ? sinf((b_prog / 0.32f) * (float)M_PI) : ((b_prog > 0.48f) ? sinf(((b_prog - 0.48f) / 0.52f) * (float)M_PI) : 0.0f);
                b_env = pulse;
            } else {
                /* Bushwood Songbird trill */
                freq_mod = sinf(b_prog * 4.0f * (float)M_PI) * 500.0f;
                b_env = sinf(b_prog * (float)M_PI);
            }
            float freq = s_bird_base_freq + freq_mod;
            s_bird_phase += 2.0f * (float)M_PI * freq / (float)AUDIO_SAMPLE_RATE;
            if (s_bird_phase > 2.0f * (float)M_PI) s_bird_phase -= 2.0f * (float)M_PI;
            
            float chirp = sinf(s_bird_phase) * b_env * 0.085f;
            
            float pan_l = 0.5f - (s_bird_pan * 0.4f);
            float pan_r = 0.5f + (s_bird_pan * 0.4f);
            bird_left = chirp * pan_l;
            bird_right = chirp * pan_r;
            
            s_bird_pos++;
            if (s_bird_pos >= s_bird_dur) {
                s_bird_active = false;
                /* Intervals of quietude between calls: 8 to 20 seconds */
                s_bird_timer_samples = AUDIO_SAMPLE_RATE * 8 + (s_audio_rand % (AUDIO_SAMPLE_RATE * 12));
            }
        } else {
            s_bird_timer_samples--;
            if (s_bird_timer_samples <= 0) {
                s_bird_active = true;
                s_bird_pos = 0;
                if (s_current_theme == 1) {
                    s_bird_dur = AUDIO_SAMPLE_RATE * 45 / 100;
                    s_bird_base_freq = 1650.0f + (float)(s_audio_rand % 300);
                } else if (s_current_theme == 2) {
                    s_bird_dur = AUDIO_SAMPLE_RATE * 85 / 100;
                    s_bird_base_freq = 490.0f + (float)(s_audio_rand % 60);
                } else {
                    s_bird_dur = AUDIO_SAMPLE_RATE / 6 + (s_audio_rand % (AUDIO_SAMPLE_RATE / 8));
                    s_bird_base_freq = 2400.0f + (float)(s_audio_rand % 1200);
                }
                s_bird_pan = audio_noise();
                s_bird_phase = 0.0f;
            }
        }
        
        /* 4b. Procedural Random Water Gurgle (intermittent with intervals of silence) */
        float gurgle_left = 0.0f;
        float gurgle_right = 0.0f;
        
        if (s_gurgle_active) {
            float g_prog = (float)s_gurgle_pos / (float)s_gurgle_dur;
            /* Smooth bell curve envelope: sin^2 for seamless onset and offset */
            float g_env = sinf(g_prog * (float)M_PI);
            g_env = g_env * g_env;
            
            /* Continuous low liquid murmur */
            s_gurgle_stream_phase += 2.0f * (float)M_PI * 180.0f / (float)AUDIO_SAMPLE_RATE;
            if (s_gurgle_stream_phase > 2.0f * (float)M_PI) s_gurgle_stream_phase -= 2.0f * (float)M_PI;
            float stream = (sinf(s_gurgle_stream_phase) * 0.4f + audio_noise() * 0.15f) * 0.035f;
            
            /* 4 overlapping resonant micro-bubbles (Minnaert bubble acoustics) */
            float bubble_sum = 0.0f;
            for (int b = 0; b < 4; ++b) {
                uint32_t b_cycle = (AUDIO_SAMPLE_RATE / (7 + b * 3));
                uint32_t b_subpos = (s_gurgle_pos + b * 2200) % b_cycle;
                float b_subprog = (float)b_subpos / (float)b_cycle;
                
                /* Each bubble has pitch rise: f(t) = f0 * (1 + 0.35 * t) and fast exponential decay */
                float b_freq = s_gurgle_freqs[b] * (1.0f + b_subprog * 0.35f);
                s_gurgle_phases[b] += 2.0f * (float)M_PI * b_freq / (float)AUDIO_SAMPLE_RATE;
                if (s_gurgle_phases[b] > 2.0f * (float)M_PI) s_gurgle_phases[b] -= 2.0f * (float)M_PI;
                
                float b_decay = expf(-b_subprog * 12.0f);
                float bubble = sinf(s_gurgle_phases[b]) * b_decay * 0.065f;
                bubble_sum += bubble;
            }
            
            float gurgle_total = (stream + bubble_sum) * g_env * 0.75f;
            float pan_l = 0.5f - (s_gurgle_pan * 0.35f);
            float pan_r = 0.5f + (s_gurgle_pan * 0.35f);
            gurgle_left = gurgle_total * pan_l;
            gurgle_right = gurgle_total * pan_r;
            
            s_gurgle_pos++;
            if (s_gurgle_pos >= s_gurgle_dur) {
                s_gurgle_active = false;
                /* Tranquil interval of silence: 14 to 32 seconds */
                s_gurgle_timer_samples = AUDIO_SAMPLE_RATE * 14 + (s_audio_rand % (AUDIO_SAMPLE_RATE * 18));
            }
        } else {
            s_gurgle_timer_samples--;
            if (s_gurgle_timer_samples <= 0) {
                s_gurgle_active = true;
                s_gurgle_pos = 0;
                /* Active gurgle lasts 2.5 to 4.2 seconds */
                s_gurgle_dur = AUDIO_SAMPLE_RATE * 2 + (s_audio_rand % (AUDIO_SAMPLE_RATE * 2 + AUDIO_SAMPLE_RATE / 4));
                s_gurgle_pan = audio_noise() * 0.7f;
                s_gurgle_freqs[0] = 260.0f + (float)(s_audio_rand % 80);
                s_gurgle_freqs[1] = 380.0f + (float)(s_audio_rand % 120);
                s_gurgle_freqs[2] = 510.0f + (float)(s_audio_rand % 160);
                s_gurgle_freqs[3] = 330.0f + (float)(s_audio_rand % 100);
            }
        }
        
        /* 4c. Procedural Random Light Breeze (intermittent with intervals of silence) */
        float breeze_left = 0.0f;
        float breeze_right = 0.0f;
        
        if (s_breeze_active) {
            float brz_prog = (float)s_breeze_pos / (float)s_breeze_dur;
            /* Smooth bell curve envelope: sin^2 rises and falls seamlessly */
            float brz_env = sinf(brz_prog * (float)M_PI);
            brz_env = brz_env * brz_env;
            
            /* Two-pole resonant low-pass/band-pass filter on white noise */
            float white = audio_noise();
            /* Cutoff frequency gently wavers around 520 Hz */
            float cutoff = 0.07f + 0.02f * sinf(brz_prog * 6.0f * (float)M_PI);
            s_breeze_filter1 += cutoff * (white - s_breeze_filter1);
            s_breeze_filter2 += cutoff * (s_breeze_filter1 - s_breeze_filter2);
            
            /* Light rustling breeze sound */
            float breeze_raw = (s_breeze_filter1 * 0.6f + s_breeze_filter2 * 0.4f) * brz_env * 0.065f;
            
            /* Gentle spatial drift */
            float drift_pan = s_breeze_pan + 0.15f * sinf(brz_prog * (float)M_PI);
            float pan_l = 0.5f - (drift_pan * 0.35f);
            float pan_r = 0.5f + (drift_pan * 0.35f);
            breeze_left = breeze_raw * pan_l;
            breeze_right = breeze_raw * pan_r;
            
            s_breeze_pos++;
            if (s_breeze_pos >= s_breeze_dur) {
                s_breeze_active = false;
                /* Tranquil interval of silence: 16 to 34 seconds */
                s_breeze_timer_samples = AUDIO_SAMPLE_RATE * 16 + (s_audio_rand % (AUDIO_SAMPLE_RATE * 18));
            }
        } else {
            s_breeze_timer_samples--;
            if (s_breeze_timer_samples <= 0) {
                s_breeze_active = true;
                s_breeze_pos = 0;
                /* Breeze lasts 3.5 to 5.5 seconds */
                s_breeze_dur = AUDIO_SAMPLE_RATE * 3 + (s_audio_rand % (AUDIO_SAMPLE_RATE * 2 + AUDIO_SAMPLE_RATE / 2));
                s_breeze_pan = audio_noise() * 0.6f;
            }
        }
        
        /* 4d. Spaced High-Fidelity Environmental WAVs (-50% volume, 3x lower rate, strict zero-overlap guard) */
        if (s_active_quote != NULL && s_env_busy_cooldown < AUDIO_SAMPLE_RATE * 8) {
            s_env_busy_cooldown = AUDIO_SAMPLE_RATE * 8;
        }
        if (s_env_busy_cooldown > 0) {
            s_env_busy_cooldown--;
        }
        if (!s_intro_music_active && s_intro_music_vol < 0.05f) {
            if (s_env_dog_timer > 0) s_env_dog_timer--;
            if (s_env_werewolf_timer > 0) s_env_werewolf_timer--;
            if (s_env_wav_bird_timer > 0) s_env_wav_bird_timer--;
            if (s_env_wav_breeze_timer > 0) s_env_wav_breeze_timer--;
            if (s_env_shore_timer > 0) s_env_shore_timer--;

            /* Only fire ONE ambient clip at a time, with >=14s breathing silence after it finishes */
            if (s_env_busy_cooldown <= 0) {
                const WavClip *chosen_env = NULL;
                GolfSfxType chosen_type = SFX_NONE;
                float chosen_vol = 0.05f;
                float chosen_pan = 0.0f;

                if (s_current_theme == 0 && s_wav_dog_bark.frame_count > 0 && s_env_dog_timer <= 0) {
                    s_env_dog_timer = AUDIO_SAMPLE_RATE * 150 + (int32_t)(s_audio_rand % (AUDIO_SAMPLE_RATE * 120));
                    chosen_env = &s_wav_dog_bark;
                    chosen_type = SFX_DOG_BARK;
                    chosen_vol = 0.055f;
                    chosen_pan = ((s_audio_rand & 1) ? 0.55f : -0.55f);
                } else if (s_current_theme == 2 && s_wav_werewolf[0].frame_count > 0 && s_env_werewolf_timer <= 0) {
                    s_env_werewolf_timer = AUDIO_SAMPLE_RATE * 95 + (int32_t)(s_audio_rand % (AUDIO_SAMPLE_RATE * 75));
                    chosen_env = ((s_audio_rand & 1) && s_wav_werewolf[1].frame_count > 0) ? &s_wav_werewolf[1] : &s_wav_werewolf[0];
                    chosen_type = SFX_WEREWOLF_HOWL;
                    chosen_vol = 0.070f;
                    chosen_pan = audio_noise() * 0.6f;
                } else if (s_current_theme != 2 && s_wav_birds[0].frame_count > 0 && s_env_wav_bird_timer <= 0) {
                    s_env_wav_bird_timer = AUDIO_SAMPLE_RATE * 44 + (int32_t)(s_audio_rand % (AUDIO_SAMPLE_RATE * 42));
                    const WavClip *bc = &s_wav_birds[s_audio_rand % 3];
                    if (bc->frame_count > 0) {
                        chosen_env = bc;
                        chosen_vol = (s_current_theme == 1) ? 0.042f : 0.062f;
                        chosen_pan = audio_noise() * 0.65f;
                    }
                } else if (s_wav_breeze.frame_count > 0 && s_env_wav_breeze_timer <= 0) {
                    s_env_wav_breeze_timer = AUDIO_SAMPLE_RATE * 56 + (int32_t)(s_audio_rand % (AUDIO_SAMPLE_RATE * 48));
                    chosen_env = &s_wav_breeze;
                    chosen_vol = 0.068f + s_ambient_wind_factor * 0.040f;
                    chosen_pan = audio_noise() * 0.45f;
                } else if (s_water_current_vol > 0.015f && (s_wav_shore.frame_count > 0 || s_wav_creek.frame_count > 0) && s_env_shore_timer <= 0) {
                    s_env_shore_timer = AUDIO_SAMPLE_RATE * 40 + (int32_t)(s_audio_rand % (AUDIO_SAMPLE_RATE * 34));
                    const WavClip *wc = ((s_audio_rand & 1) && s_wav_creek.frame_count > 0) ? &s_wav_creek : &s_wav_shore;
                    if (wc->frame_count > 0) {
                        chosen_env = wc;
                        chosen_vol = 0.048f + s_water_current_vol * 0.16f;
                        chosen_pan = audio_noise() * 0.45f;
                    }
                }

                if (chosen_env != NULL && chosen_env->frame_count > 0) {
                    for (int sl = 0; sl < MAX_ACTIVE_VOICES; ++sl) {
                        if (!s_voices[sl].active) {
                            s_voices[sl].active = true;
                            s_voices[sl].type = chosen_type;
                            s_voices[sl].wav = chosen_env;
                            s_voices[sl].sample_pos = 0;
                            s_voices[sl].frac_pos = 0.0;
                            s_voices[sl].pitch_step = 0.97 + (double)((s_audio_rand & 63u) / 63.0) * 0.06;
                            s_voices[sl].total_samples = chosen_env->frame_count;
                            s_voices[sl].volume = chosen_vol;
                            s_voices[sl].pan = chosen_pan;
                            s_voices[sl].vel_scale = 1.0f;
                            s_voices[sl].lpf_alpha = 0.52f; /* Natural distant outdoor air warmth */
                            s_voices[sl].lpf_l = 0.0f;
                            s_voices[sl].lpf_r = 0.0f;
                            s_voices[sl].reverb_send = (chosen_type == SFX_DOG_BARK || chosen_type == SFX_WEREWOLF_HOWL) ? 0.34f : 0.14f;
                            s_voices[sl].foley_seed = s_audio_rand;
                            s_env_busy_cooldown = (int32_t)chosen_env->frame_count + AUDIO_SAMPLE_RATE * 14;
                            break;
                        }
                    }
                }
            }
        }

        /* 5. Mix Active Spatial SFX, Pitch-Jittered Hermite WAVs & Multi-Layered Golf Foley */
        float sfx_mix_left  = 0.0f;
        float sfx_mix_right = 0.0f;
        float rev_send_left  = 0.0f;
        float rev_send_right = 0.0f;

        for (int v = 0; v < MAX_ACTIVE_VOICES; ++v) {
            SfxVoice *vp = &s_voices[v];
            if (!vp->active) continue;

            float vl = 0.0f, vr = 0.0f;
            /* Constant-power stereo pan law */
            float pan_ang = (vp->pan + 1.0f) * 0.25f * (float)M_PI;
            float pan_l = cosf(pan_ang) * 1.4142f;
            float pan_r = sinf(pan_ang) * 1.4142f;

            if (vp->wav != NULL && vp->wav->samples != NULL) {
                uint32_t fc = vp->wav->frame_count;
                if (vp->frac_pos < (double)fc) {
                    float edge = 1.0f;
                    if (vp->frac_pos < 128.0) edge = (float)(vp->frac_pos / 128.0);
                    else if (fc > 256 && vp->frac_pos > (double)(fc - 256)) edge = (float)(((double)fc - vp->frac_pos) / 256.0);

                    float sl_v = 0.0f, sr_v = 0.0f;
                    dsp_sample_wav_hermite(vp->wav->samples, fc, vp->frac_pos, &sl_v, &sr_v);

                    /* Add multi-layered stereo golf foley enhancement (Doppler whoosh, spin whirr, divot/cup detail) */
                    float fl_l = 0.0f, fl_r = 0.0f;
                    float t_sec = (float)vp->sample_pos / (float)AUDIO_SAMPLE_RATE;
                    dsp_synth_golf_foley_layer(vp->type, t_sec, vp->vel_scale, vp->foley_seed, &fl_l, &fl_r);

                    float gain = vp->volume * edge;
                    vl = (sl_v * gain + fl_l) * pan_l * 0.72f;
                    vr = (sr_v * gain + fl_r) * pan_r * 0.72f;
                }
                vp->frac_pos += vp->pitch_step;
                vp->sample_pos++;
                if (vp->frac_pos >= (double)fc) {
                    vp->active = false;
                    vp->wav = NULL;
                }
            } else {
                float samp = synthesize_sfx_sample(vp);
                float fl_l = 0.0f, fl_r = 0.0f;
                float t_sec = (float)vp->sample_pos / (float)AUDIO_SAMPLE_RATE;
                dsp_synth_golf_foley_layer(vp->type, t_sec, vp->vel_scale, vp->foley_seed, &fl_l, &fl_r);
                vl = (samp * 0.68f + fl_l) * pan_l * 0.72f;
                vr = (samp * 0.68f + fl_r) * pan_r * 0.72f;
            }

            /* Per-voice distance air-absorption low-pass filter */
            if (vp->lpf_alpha < 0.995f) {
                vp->lpf_l += (vl - vp->lpf_l) * vp->lpf_alpha;
                vp->lpf_r += (vr - vp->lpf_r) * vp->lpf_alpha;
                vl = vp->lpf_l;
                vr = vp->lpf_r;
            }

            sfx_mix_left   += vl;
            sfx_mix_right  += vr;
            rev_send_left  += vl * vp->reverb_send;
            rev_send_right += vr * vp->reverb_send;
        }

        /* 5b. Dedicated Character Voice Quote Channel (warm outdoor blend + gradual ducking) */
        float quote_l = 0.0f, quote_r = 0.0f;
        float duck_target = 1.0f;
        if (s_active_quote != NULL && s_active_quote->samples != NULL) {
            if (s_quote_pos < s_active_quote->frame_count) {
                quote_l = ((float)s_active_quote->samples[s_quote_pos * 2 + 0] / 32768.0f) * 0.32f;
                quote_r = ((float)s_active_quote->samples[s_quote_pos * 2 + 1] / 32768.0f) * 0.32f;
                s_quote_pos++;
                duck_target = 0.80f;
            } else {
                s_active_quote = NULL;
                s_quote_pos = 0;
            }
        }
        s_duck_cur += (duck_target - s_duck_cur) * 0.00025f;
        
        /* 6. Studio WAV Seamless Crossfade Music (Intro <-> Resort Lounge / La Playa Rave) */
        float music_left = 0.0f;
        float music_right = 0.0f;
        s_intro_music_vol += (s_intro_music_target_vol - s_intro_music_vol) * 0.00008f;
        if (s_intro_music_vol < 0.001f && s_intro_music_target_vol == 0.0f) {
            s_intro_music_active = false;
            s_intro_music_vol = 0.0f;
        }
        if (s_intro_music_vol > 0.001f) {
            if (s_wav_intro_theme.samples != NULL && s_wav_intro_theme.frame_count > 0) {
                uint32_t f_idx = s_music_sample_clock % s_wav_intro_theme.frame_count;
                music_left  += ((float)s_wav_intro_theme.samples[f_idx * 2 + 0] / 32768.0f) * s_intro_music_vol * 0.58f;
                music_right += ((float)s_wav_intro_theme.samples[f_idx * 2 + 1] / 32768.0f) * s_intro_music_vol * 0.58f;
                s_music_sample_clock++;
            } else {
                float il = 0.0f, ir = 0.0f;
                synthesize_music_sample(s_music_sample_clock, s_intro_music_vol * 0.55f, &il, &ir);
                music_left += il;
                music_right += ir;
                s_music_sample_clock++;
            }
        }

        /* Crossfade smoothly into Course Music as intro fades out (+ Links 2003 3D shot-focus music hush!) */
        s_3d_focus_cur += (s_3d_focus_target - s_3d_focus_cur) * 0.00007f;
        float course_gate = (1.0f - s_intro_music_vol) * s_3d_focus_cur;
        if (course_gate < 0.0f) course_gate = 0.0f;

        /* La Playa Burning Man Pulsing Rave Music (softened background level) */
        float rave_t = (s_current_theme == 1) ? ((0.045f + s_rave_target_vol * 0.10f) * course_gate) : 0.0f;
        s_rave_current_vol += (rave_t - s_rave_current_vol) * 0.00008f;
        if (s_rave_current_vol > 0.001f && s_wav_rave.samples != NULL && s_wav_rave.frame_count > 0) {
            uint32_t f_idx = s_rave_clock % s_wav_rave.frame_count;
            music_left  += ((float)s_wav_rave.samples[f_idx * 2 + 0] / 32768.0f) * s_rave_current_vol;
            music_right += ((float)s_wav_rave.samples[f_idx * 2 + 1] / 32768.0f) * s_rave_current_vol;
            s_rave_clock++;
        }

        /* Bushwood / Valkenvania warm lounge music (softened background level) */
        float l_target = (s_lounge_music_on && s_current_theme != 1) ? (0.12f * course_gate) : 0.0f;
        s_lounge_vol += (l_target - s_lounge_vol) * 0.00008f;
        if (s_lounge_vol > 0.001f) {
            const WavClip *lclip = (s_current_theme == 2) ? &s_wav_lounge_valk : &s_wav_lounge_bushwood;
            if (lclip->samples != NULL && lclip->frame_count > 0) {
                uint32_t f_idx = s_lounge_clock % lclip->frame_count;
                music_left  += ((float)lclip->samples[f_idx * 2 + 0] / 32768.0f) * s_lounge_vol;
                music_right += ((float)lclip->samples[f_idx * 2 + 1] / 32768.0f) * s_lounge_vol;
            } else {
                float ll = 0.0f, lr = 0.0f;
                synthesize_lounge_sample(s_lounge_clock, s_lounge_vol * 0.50f, &ll, &lr);
                music_left += ll;
                music_right += lr;
            }
            s_lounge_clock++;
        }
        
        /* Master Mix (-50% background bed, warm gentle 1-pole roll-off) */
        bool have_env_wavs = (s_wav_breeze.frame_count > 0 && s_wav_birds[0].frame_count > 0);
        float raw_env_l = have_env_wavs ? (water_sample * 0.05f + clubhouse_sample * 0.07f)
                                        : (water_sample * 0.14f + clubhouse_sample * 0.12f + gurgle_left * 0.16f + breeze_left * 0.22f + bird_left * 0.14f);
        float raw_env_r = have_env_wavs ? (water_sample * 0.05f + clubhouse_sample * 0.07f)
                                        : (water_sample * 0.14f + clubhouse_sample * 0.12f + gurgle_right * 0.16f + breeze_right * 0.22f + bird_right * 0.14f);
        s_env_lp_l = s_env_lp_l * 0.82f + raw_env_l * 0.18f;
        s_env_lp_r = s_env_lp_r * 0.82f + raw_env_r * 0.18f;
        float left  = (s_env_lp_l + music_left) * s_duck_cur + sfx_mix_left + quote_l;
        float right = (s_env_lp_r + music_right) * s_duck_cur + sfx_mix_right + quote_r;

        /* Subtle outdoor air acoustic send on character quotes too so voices sit naturally outdoors */
        rev_send_left  += quote_l * 0.11f;
        rev_send_right += quote_r * 0.11f;

        /* Process C++14 Outdoor Golf-Valley Reverb (Tree-Line Slapback + Hadamard FDN) & Soft-Knee Mastering Bus! */
        dsp_process_master_frame(left, right, rev_send_left, rev_send_right,
                                 &buffer[i * 2 + 0], &buffer[i * 2 + 1]);
    }
}

static bool load_wav_clip(const char *rel_name, WavClip *out) {
    memset(out, 0, sizeof(WavClip));
    char candidates[4][512];
    int n_cand = 0;

    snprintf(candidates[n_cand++], 512, "assets/audio/%s", rel_name);
    char *base = SDL_GetBasePath();
    if (base) {
        snprintf(candidates[n_cand++], 512, "%sassets/audio/%s", base, rel_name);
        snprintf(candidates[n_cand++], 512, "%s../Resources/assets/audio/%s", base, rel_name);
        SDL_free(base);
    }
    snprintf(candidates[n_cand++], 512, "ports/Duffer/assets/audio/%s", rel_name);

    SDL_AudioSpec spec;
    Uint8 *raw_buf = NULL;
    Uint32 raw_len = 0;
    bool loaded = false;
    for (int i = 0; i < n_cand; ++i) {
        if (SDL_LoadWAV(candidates[i], &spec, &raw_buf, &raw_len) != NULL) {
            loaded = true;
            break;
        }
    }
    if (!loaded || !raw_buf || raw_len == 0) return false;

    SDL_AudioCVT cvt;
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq,
                          AUDIO_S16SYS, AUDIO_CHANNELS, AUDIO_SAMPLE_RATE) < 0) {
        SDL_FreeWAV(raw_buf);
        return false;
    }

    if (cvt.needed) {
        Uint32 alloc_len = (Uint32)((size_t)raw_len * (size_t)cvt.len_mult);
        Uint8 *conv_buf = (Uint8 *)malloc(alloc_len);
        if (!conv_buf) {
            SDL_FreeWAV(raw_buf);
            return false;
        }
        memcpy(conv_buf, raw_buf, raw_len);
        SDL_FreeWAV(raw_buf);
        cvt.buf = conv_buf;
        cvt.len = (int)raw_len;
        if (SDL_ConvertAudio(&cvt) < 0) {
            free(conv_buf);
            return false;
        }
        out->samples = (int16_t *)conv_buf;
        out->frame_count = (uint32_t)(cvt.len_cvt / (sizeof(int16_t) * AUDIO_CHANNELS));
    } else {
        int16_t *pcm = (int16_t *)malloc(raw_len);
        if (!pcm) {
            SDL_FreeWAV(raw_buf);
            return false;
        }
        memcpy(pcm, raw_buf, raw_len);
        SDL_FreeWAV(raw_buf);
        out->samples = pcm;
        out->frame_count = raw_len / (sizeof(int16_t) * AUDIO_CHANNELS);
    }
    return out->samples != NULL && out->frame_count > 0;
}

static void free_wav_clip(WavClip *c) {
    if (c->samples) {
        free(c->samples);
        c->samples = NULL;
    }
    c->frame_count = 0;
}

static void load_all_wav_assets(void) {
    /* Optional custom drop-in override "im_alright.wav" wins over bundled studio cover */
    if (!load_wav_clip("im_alright.wav", &s_wav_intro_theme)) {
        load_wav_clip("intro_theme.wav", &s_wav_intro_theme);
    }
    load_wav_clip("rave_laplaya.wav", &s_wav_rave);
    load_wav_clip("lounge_bushwood.wav", &s_wav_lounge_bushwood);
    load_wav_clip("lounge_valkenvania.wav", &s_wav_lounge_valk);

    load_wav_clip("env_bird_1.wav", &s_wav_birds[0]);
    load_wav_clip("env_bird_2.wav", &s_wav_birds[1]);
    load_wav_clip("env_bird_3.wav", &s_wav_birds[2]);
    load_wav_clip("env_werewolf_1.wav", &s_wav_werewolf[0]);
    load_wav_clip("env_werewolf_2.wav", &s_wav_werewolf[1]);
    load_wav_clip("env_breeze_1.wav", &s_wav_breeze);
    load_wav_clip("env_shore_1.wav", &s_wav_shore);
    load_wav_clip("env_creek_1.wav", &s_wav_creek);
    load_wav_clip("env_dog_bark.wav", &s_wav_dog_bark);

    load_wav_clip("sfx_driver.wav", &s_sfx_wavs[SFX_SWING_DRIVER]);
    load_wav_clip("sfx_iron.wav", &s_sfx_wavs[SFX_SWING_IRON]);
    load_wav_clip("sfx_wedge.wav", &s_sfx_wavs[SFX_SWING_WEDGE]);
    load_wav_clip("sfx_putter.wav", &s_sfx_wavs[SFX_SWING_PUTTER]);
    load_wav_clip("sfx_ball_bounce.wav", &s_sfx_wavs[SFX_BALL_BOUNCE]);
    load_wav_clip("sfx_tree_hit.wav", &s_sfx_wavs[SFX_TREE_HIT]);
    load_wav_clip("sfx_rock_hit.wav", &s_sfx_wavs[SFX_ROCK_HIT]);
    load_wav_clip("sfx_water_splash.wav", &s_sfx_wavs[SFX_WATER_SPLASH]);
    load_wav_clip("sfx_cup_sink.wav", &s_sfx_wavs[SFX_CUP_SINK]);
    load_wav_clip("sfx_bev_whistle.wav", &s_sfx_wavs[SFX_BEVERAGE_WHISTLE]);
    load_wav_clip("sfx_gopher_chuckle.wav", &s_sfx_wavs[SFX_GOPHER_CHUCKLE]);
    load_wav_clip("sfx_gopher_gulp.wav", &s_sfx_wavs[SFX_GOPHER_GULP]);
    load_wav_clip("sfx_explosion.wav", &s_sfx_wavs[SFX_CARL_EXPLOSION]);
    load_wav_clip("sfx_hose.wav", &s_sfx_wavs[SFX_CARL_HOSE]);
    load_wav_clip("sfx_boomstick.wav", &s_sfx_wavs[SFX_SHOTGUN]);
    load_wav_clip("sfx_sand_splash.wav", &s_sfx_wavs[SFX_SAND_SPLASH]);
    load_wav_clip("sfx_ui_click.wav", &s_sfx_wavs[SFX_UI_CLICK]);
    load_wav_clip("sfx_cash_register.wav", &s_sfx_wavs[SFX_CASH_REGISTER]);
    load_wav_clip("sfx_sad_trombone.wav", &s_sfx_wavs[SFX_SAD_TROMBONE]);
    load_wav_clip("sfx_birdie_fanfare.wav", &s_sfx_wavs[SFX_BIRDIE_FANFARE]);
    load_wav_clip("sfx_fight.wav", &s_sfx_wavs[SFX_FIST_FIGHT]);
    load_wav_clip("sfx_gumball_crash.wav", &s_sfx_wavs[SFX_GUMBALL_CRASH]);
    s_sfx_wavs[SFX_DOG_BARK] = s_wav_dog_bark;
    s_sfx_wavs[SFX_WEREWOLF_HOWL] = s_wav_werewolf[0];

    for (int i = 0; i < 8; ++i) {
        char qbuf[48];
        snprintf(qbuf, sizeof(qbuf), "quote_coke_%d.wav", i + 1);
        load_wav_clip(qbuf, &s_caddy_quotes[i]);
    }
    load_wav_clip("quote_carl_1.wav", &s_voice_quotes[VOICE_CARL_CINDERELLA]);
    load_wav_clip("quote_carl_2.wav", &s_voice_quotes[VOICE_CARL_GOING_FOR_ME]);
    load_wav_clip("quote_carl_3.wav", &s_voice_quotes[VOICE_CARL_AU_REVOIR]);
    load_wav_clip("quote_bev_1.wav",  &s_voice_quotes[VOICE_BEV_DRINKS]);
    load_wav_clip("quote_golfer_1.wav", &s_voice_quotes[VOICE_GOLFER_BE_BALL]);
    load_wav_clip("quote_golfer_2.wav", &s_voice_quotes[VOICE_GOLFER_HAT]);
}

bool golf_audio_init(void) {
    if (s_audio_ready) return true;
    
    memset(s_voices, 0, sizeof(s_voices));
    dsp_audio_init(AUDIO_SAMPLE_RATE);
    load_all_wav_assets();
    
    SDL_AudioSpec desired;
    SDL_AudioSpec obtained;
    memset(&desired, 0, sizeof(desired));
    
    desired.freq = AUDIO_SAMPLE_RATE;
    desired.format = AUDIO_S16SYS;
    desired.channels = AUDIO_CHANNELS;
    desired.samples = AUDIO_BUFFER_SAMPLES;
    desired.callback = audio_callback;
    desired.userdata = NULL;
    
    s_audio_device = SDL_OpenAudioDevice(NULL, 0, &desired, &obtained, 0);
    if (s_audio_device == 0) {
        if (SDL_OpenAudio(&desired, &obtained) < 0) {
            fprintf(stderr, "SDL Audio Init Warning: %s\n", SDL_GetError());
            s_audio_ready = false;
            return false;
        }
        SDL_PauseAudio(0);
    } else {
        SDL_PauseAudioDevice(s_audio_device, 0);
    }
    
    s_audio_ready = true;
    return true;
}

void golf_audio_shutdown(void) {
    if (s_audio_ready) {
        if (s_audio_device != 0) {
            SDL_CloseAudioDevice(s_audio_device);
            s_audio_device = 0;
        } else {
            SDL_CloseAudio();
        }
        s_audio_ready = false;
    }
    s_active_quote = NULL;
    free_wav_clip(&s_wav_intro_theme);
    free_wav_clip(&s_wav_rave);
    free_wav_clip(&s_wav_lounge_bushwood);
    free_wav_clip(&s_wav_lounge_valk);
    for (int i = 0; i < 3; ++i) free_wav_clip(&s_wav_birds[i]);
    for (int i = 0; i < 2; ++i) free_wav_clip(&s_wav_werewolf[i]);
    free_wav_clip(&s_wav_breeze);
    free_wav_clip(&s_wav_shore);
    free_wav_clip(&s_wav_creek);
    free_wav_clip(&s_wav_dog_bark);
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (i != SFX_DOG_BARK && i != SFX_WEREWOLF_HOWL) {
            free_wav_clip(&s_sfx_wavs[i]);
        }
        s_sfx_wavs[i].samples = NULL;
    }
    for (int i = 0; i < 8; ++i) free_wav_clip(&s_caddy_quotes[i]);
    for (int i = 0; i < VOICE_QUOTE_COUNT; ++i) free_wav_clip(&s_voice_quotes[i]);
}

void golf_audio_play_sfx_spatial(GolfSfxType sfx, float pan_lr, float dist_norm, float vel_scale) {
    if (!s_audio_ready || sfx <= SFX_NONE || sfx >= SFX_COUNT) return;
    if (sfx == SFX_UI_CLICK) {
        Uint32 now_ms = SDL_GetTicks();
        if (now_ms - s_last_ui_click_ms < 65) return;
        s_last_ui_click_ms = now_ms;
    }
    
    if (s_audio_device != 0) {
        SDL_LockAudioDevice(s_audio_device);
    } else {
        SDL_LockAudio();
    }
    
    bool is_bg_npc_sfx = (sfx == SFX_FIST_FIGHT || sfx == SFX_GUMBALL_CRASH ||
                          sfx == SFX_BEVERAGE_WHISTLE || sfx == SFX_GOPHER_CHUCKLE ||
                          sfx == SFX_DOG_BARK || sfx == SFX_WEREWOLF_HOWL || sfx == SFX_ZOMBIE);
    if (is_bg_npc_sfx && (s_active_quote != NULL || s_env_busy_cooldown > 0)) {
        /* Suppress overlapping background NPC noises so sounds never collide */
        if (s_audio_device != 0) SDL_UnlockAudioDevice(s_audio_device);
        else SDL_UnlockAudio();
        return;
    }

    /* Find free voice slot or oldest voice */
    int best_slot = -1;
    uint32_t max_pos = 0;
    
    for (int i = 0; i < MAX_ACTIVE_VOICES; ++i) {
        if (!s_voices[i].active) {
            best_slot = i;
            break;
        }
        if (s_voices[i].sample_pos > max_pos) {
            max_pos = s_voices[i].sample_pos;
            best_slot = i;
        }
    }
    
    if (best_slot >= 0) {
        SfxVoice *v = &s_voices[best_slot];
        if (pan_lr < -0.92f) pan_lr = -0.92f; else if (pan_lr > 0.92f) pan_lr = 0.92f;
        if (dist_norm < 0.0f) dist_norm = 0.0f; else if (dist_norm > 1.0f) dist_norm = 1.0f;
        if (vel_scale < 0.45f) vel_scale = 0.45f; else if (vel_scale > 1.30f) vel_scale = 1.30f;

        s_audio_rand = s_audio_rand * 1664525u + 1013904223u;
        float rand_bi = ((float)(s_audio_rand & 1023u) / 511.5f) - 1.0f;

        /* Subtle organic +/-3.6% pitch & velocity variation on golf shots, bounces, footsteps & hazards */
        double pitch = 1.0;
        if (sfx != SFX_UI_CLICK && sfx != SFX_BIRDIE_FANFARE && sfx != SFX_SAD_TROMBONE && sfx != SFX_CASH_REGISTER) {
            pitch = 1.0 + (double)(rand_bi * 0.036f) + (double)((vel_scale - 1.0f) * 0.05f);
            if (pitch < 0.88) pitch = 0.88;
            if (pitch > 1.14) pitch = 1.14;
        }

        v->active = true;
        v->type = sfx;
        v->wav = (s_sfx_wavs[sfx].samples != NULL && s_sfx_wavs[sfx].frame_count > 0) ? &s_sfx_wavs[sfx] : NULL;
        v->sample_pos = 0;
        v->frac_pos = 0.0;
        v->pitch_step = pitch;
        v->volume = 1.0f;
        v->pan = pan_lr;
        v->vel_scale = vel_scale;
        /* Air-absorption LPF: close sounds (dist=0) are crystal full-band (1.0); far sounds roll off warmly */
        v->lpf_alpha = 1.0f - dist_norm * 0.76f;
        v->lpf_l = 0.0f;
        v->lpf_r = 0.0f;
        v->reverb_send = dsp_get_reverb_send_for_sfx(sfx) * (1.0f + dist_norm * 0.45f);
        v->foley_seed = s_audio_rand;
        
        if (v->wav) {
            v->total_samples = v->wav->frame_count;
            switch (sfx) {
                case SFX_SWING_DRIVER:     v->volume = 0.78f; break;
                case SFX_SWING_IRON:       v->volume = 0.74f; break;
                case SFX_SWING_WEDGE:      v->volume = 0.70f; break;
                case SFX_SWING_PUTTER:     v->volume = 0.68f; break;
                case SFX_BALL_BOUNCE:      v->volume = 0.48f; break;
                case SFX_CUP_SINK:         v->volume = 0.82f; break;
                case SFX_CARL_EXPLOSION:   v->volume = 0.75f; break;
                case SFX_SHOTGUN:          v->volume = 0.72f; break;
                case SFX_UI_CLICK:         v->volume = 0.25f; break;
                case SFX_FIST_FIGHT:
                case SFX_GUMBALL_CRASH:
                case SFX_BEVERAGE_WHISTLE:
                case SFX_GOPHER_CHUCKLE:
                case SFX_DOG_BARK:
                case SFX_WEREWOLF_HOWL:
                case SFX_ZOMBIE:
                    v->volume = 0.24f;
                    s_env_busy_cooldown = (int32_t)v->wav->frame_count + AUDIO_SAMPLE_RATE * 10;
                    break;
                default:                   v->volume = 0.54f; break;
            }
        } else {
            switch (sfx) {
                case SFX_SWING_DRIVER:     v->total_samples = AUDIO_SAMPLE_RATE * 42 / 100; v->volume = 1.40f; break;
                case SFX_SWING_IRON:       v->total_samples = AUDIO_SAMPLE_RATE * 34 / 100; v->volume = 1.30f; break;
                case SFX_SWING_WEDGE:      v->total_samples = AUDIO_SAMPLE_RATE * 28 / 100; v->volume = 1.25f; break;
                case SFX_SWING_PUTTER:     v->total_samples = AUDIO_SAMPLE_RATE * 22 / 100; v->volume = 1.20f; break;
                case SFX_BALL_BOUNCE:      v->total_samples = AUDIO_SAMPLE_RATE * 14 / 100; v->volume = 0.90f; break;
                case SFX_TREE_HIT:         v->total_samples = AUDIO_SAMPLE_RATE * 42 / 100; v->volume = 1.25f; break;
                case SFX_ROCK_HIT:         v->total_samples = AUDIO_SAMPLE_RATE * 38 / 100; v->volume = 1.25f; break;
                case SFX_WATER_SPLASH:     v->total_samples = AUDIO_SAMPLE_RATE * 55 / 100; v->volume = 1.20f; break;
                case SFX_FOOTSTEP_GRASS:   v->total_samples = AUDIO_SAMPLE_RATE * 10 / 100; v->volume = 0.50f; break;
                case SFX_FOOTSTEP_SAND:    v->total_samples = AUDIO_SAMPLE_RATE * 13 / 100; v->volume = 0.55f; break;
                case SFX_FOOTSTEP_ROUGH:   v->total_samples = AUDIO_SAMPLE_RATE * 15 / 100; v->volume = 0.55f; break;
                case SFX_FOOTSTEP_WOOD:    v->total_samples = AUDIO_SAMPLE_RATE * 12 / 100; v->volume = 0.65f; break;
                case SFX_CUP_SINK:         v->total_samples = AUDIO_SAMPLE_RATE * 55 / 100; v->volume = 1.45f; break;
                case SFX_SWEETSPOT:        v->total_samples = AUDIO_SAMPLE_RATE * 40 / 100; v->volume = 0.95f; break;
                case SFX_APPLAUSE_GOLF:    v->total_samples = AUDIO_SAMPLE_RATE * 160 / 100; v->volume = 1.25f; break;
                case SFX_CROWD_CHEER:      v->total_samples = AUDIO_SAMPLE_RATE * 220 / 100; v->volume = 1.35f; break;
                case SFX_CROWD_OOH:        v->total_samples = AUDIO_SAMPLE_RATE * 90 / 100; v->volume = 1.15f; break;
                case SFX_BUILD_PLACE:      v->total_samples = AUDIO_SAMPLE_RATE * 14 / 100; v->volume = 0.95f; break;
                case SFX_TERRAIN_SCULPT:   v->total_samples = AUDIO_SAMPLE_RATE * 28 / 100; v->volume = 0.90f; break;
                case SFX_BEVERAGE_WHISTLE: v->total_samples = AUDIO_SAMPLE_RATE * 72 / 100; v->volume = 1.45f; break;
                case SFX_GOPHER_CHUCKLE:   v->total_samples = AUDIO_SAMPLE_RATE * 50 / 100; v->volume = 1.30f; break;
                case SFX_GOPHER_GULP:      v->total_samples = AUDIO_SAMPLE_RATE * 35 / 100; v->volume = 1.40f; break;
                case SFX_CARL_EXPLOSION:   v->total_samples = AUDIO_SAMPLE_RATE * 180 / 100; v->volume = 1.60f; break;
                case SFX_CARL_HOSE:        v->total_samples = AUDIO_SAMPLE_RATE * 140 / 100; v->volume = 1.25f; break;
                case SFX_SIREN:            v->total_samples = AUDIO_SAMPLE_RATE * 120 / 100; v->volume = 1.20f; break;
                case SFX_SHOTGUN:          v->total_samples = AUDIO_SAMPLE_RATE * 80 / 100;  v->volume = 1.60f; break;
                case SFX_CHAINSAW:         v->total_samples = AUDIO_SAMPLE_RATE * 100 / 100; v->volume = 1.30f; break;
                case SFX_ZOMBIE:           v->total_samples = AUDIO_SAMPLE_RATE * 120 / 100; v->volume = 1.35f; break;
                case SFX_SEAMONSTER:       v->total_samples = AUDIO_SAMPLE_RATE * 150 / 100; v->volume = 1.45f; break;
                case SFX_BURP:             v->total_samples = AUDIO_SAMPLE_RATE * 55 / 100; v->volume = 1.55f; break;
                case SFX_GOLFER_JUMP:      v->total_samples = AUDIO_SAMPLE_RATE * 24 / 100; v->volume = 1.15f; break;
                case SFX_SAND_SPLASH:      v->total_samples = AUDIO_SAMPLE_RATE * 45 / 100; v->volume = 1.25f; break;
                case SFX_UI_CLICK:         v->total_samples = AUDIO_SAMPLE_RATE * 10 / 100; v->volume = 0.85f; break;
                case SFX_CASH_REGISTER:    v->total_samples = AUDIO_SAMPLE_RATE * 48 / 100; v->volume = 0.95f; break;
                case SFX_SAD_TROMBONE:     v->total_samples = AUDIO_SAMPLE_RATE * 140 / 100; v->volume = 1.15f; break;
                case SFX_BIRDIE_FANFARE:   v->total_samples = AUDIO_SAMPLE_RATE * 115 / 100; v->volume = 1.25f; break;
                case SFX_MOOD_HAPPY:       v->total_samples = AUDIO_SAMPLE_RATE * 32 / 100; v->volume = 0.95f; break;
                case SFX_MOOD_GRUMBLE:     v->total_samples = AUDIO_SAMPLE_RATE * 42 / 100; v->volume = 0.95f; break;
                case SFX_FIZZ_POUR:        v->total_samples = AUDIO_SAMPLE_RATE * 62 / 100; v->volume = 1.05f; break;
                default: v->total_samples = AUDIO_SAMPLE_RATE / 4; break;
            }
        }

        /* Distance attenuation & velocity scaling */
        float dist_atten = 1.0f / (1.0f + dist_norm * 1.35f);
        v->volume *= dist_atten * (0.72f + 0.28f * vel_scale);
    }
    
    if (s_audio_device != 0) {
        SDL_UnlockAudioDevice(s_audio_device);
    } else {
        SDL_UnlockAudio();
    }
}

void golf_audio_play_sfx(GolfSfxType sfx) {
    golf_audio_play_sfx_spatial(sfx, 0.0f, 0.0f, 1.0f);
}

void golf_audio_set_listener(float cam_wx, float cam_wy, float right_dx, float right_dy, float zoom_scale) {
    float range = (zoom_scale > 0.1f) ? (22.0f / zoom_scale) : 26.0f;
    dsp_audio_set_listener(cam_wx, cam_wy, right_dx, right_dy, range);
}

void golf_audio_play_world_sfx(GolfSfxType sfx, float world_gx, float world_gy, float vel_scale) {
    float pan = 0.0f, dist = 0.0f;
    dsp_audio_project_world(world_gx, world_gy, &pan, &dist);
    golf_audio_play_sfx_spatial(sfx, pan, dist, vel_scale);
}

void golf_audio_play_caddy_quote(int index) {
    if (!s_audio_ready) return;
    int idx = (index >= 0) ? (index % 8) : (int)(s_audio_rand % 8);
    if (s_caddy_quotes[idx].samples == NULL) return;
    if (s_audio_device != 0) SDL_LockAudioDevice(s_audio_device);
    else SDL_LockAudio();
    s_active_quote = &s_caddy_quotes[idx];
    s_quote_pos = 0;
    s_env_busy_cooldown = (int32_t)s_caddy_quotes[idx].frame_count + AUDIO_SAMPLE_RATE * 10;
    if (s_audio_device != 0) SDL_UnlockAudioDevice(s_audio_device);
    else SDL_UnlockAudio();
}

void golf_audio_play_voice_quote(GolfVoiceQuoteId quote_id) {
    if (!s_audio_ready || quote_id < 0 || quote_id >= VOICE_QUOTE_COUNT) return;
    if (s_voice_quotes[quote_id].samples == NULL) return;
    if (s_audio_device != 0) SDL_LockAudioDevice(s_audio_device);
    else SDL_LockAudio();
    if (s_active_quote == NULL && s_env_busy_cooldown <= 0) {
        s_active_quote = &s_voice_quotes[quote_id];
        s_quote_pos = 0;
        s_env_busy_cooldown = (int32_t)s_voice_quotes[quote_id].frame_count + AUDIO_SAMPLE_RATE * 12;
    }
    if (s_audio_device != 0) SDL_UnlockAudioDevice(s_audio_device);
    else SDL_UnlockAudio();
}

void golf_audio_start_intro_music(void) {
    if (!s_audio_ready) return;
    if (s_audio_device != 0) SDL_LockAudioDevice(s_audio_device);
    else SDL_LockAudio();
    
    s_intro_music_active = true;
    s_intro_music_target_vol = 0.72f;
    s_music_sample_clock = 0;
    
    if (s_audio_device != 0) SDL_UnlockAudioDevice(s_audio_device);
    else SDL_UnlockAudio();
}

void golf_audio_stop_intro_music(void) {
    if (!s_audio_ready) return;
    if (s_audio_device != 0) SDL_LockAudioDevice(s_audio_device);
    else SDL_LockAudio();
    
    s_intro_music_target_vol = 0.0f;
    
    if (s_audio_device != 0) SDL_UnlockAudioDevice(s_audio_device);
    else SDL_UnlockAudio();
}

void golf_audio_update_ambient(fixed wind_speed, int water_proximity_percent) {
    golf_audio_update_ambient_pro(wind_speed, water_proximity_percent, 0);
}

void golf_audio_update_ambient_pro(fixed wind_speed, int water_proximity_percent, int clubhouse_proximity_percent) {
    if (!s_audio_ready) return;
    int w_mph = FROM_FIXED(wind_speed);
    float wf = (float)w_mph / 25.0f;
    if (wf < 0.1f) wf = 0.1f;
    if (wf > 1.0f) wf = 1.0f;
    s_ambient_wind_factor = wf;
    
    float w_prox = (float)water_proximity_percent / 100.0f;
    if (w_prox < 0.0f) w_prox = 0.0f;
    if (w_prox > 1.0f) w_prox = 1.0f;
    s_water_target_vol = w_prox * 0.18f;
    
    float c_prox = (float)clubhouse_proximity_percent / 100.0f;
    if (c_prox < 0.0f) c_prox = 0.0f;
    if (c_prox > 1.0f) c_prox = 1.0f;
    s_clubhouse_target_vol = c_prox * 0.22f;
}

void golf_audio_set_festival_proximity(int proximity_percent) {
    float p = (float)proximity_percent / 100.0f;
    if (p < 0.0f) p = 0.0f;
    if (p > 1.0f) p = 1.0f;
    s_rave_target_vol = p;
}

void golf_audio_toggle_lounge_music(void) {
    s_lounge_music_on = !s_lounge_music_on;
    golf_audio_play_sfx(SFX_UI_CLICK);
}

bool golf_audio_is_lounge_music_on(void) {
    return s_lounge_music_on;
}

void golf_audio_set_theme(int theme) {
    if (theme >= 0 && theme <= 2) {
        s_current_theme = theme;
        dsp_audio_set_theme(theme);
    }
}

void golf_audio_set_3d_focus(bool in_3d_focus) {
    s_3d_focus_target = in_3d_focus ? 0.42f : 1.0f;
}

#endif /* !USE_WIN32_GDI */
