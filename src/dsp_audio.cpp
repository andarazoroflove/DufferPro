#include "dsp_audio.h"
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/* Fast deterministic float noise in [-1..+1] */
static inline float hash_noise(uint32_t s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return ((float)(s & 0xFFFFu) / 32768.0f) - 1.0f;
}

/* ========================================================================= */
/* OUTDOOR GOLF-VALLEY ACOUSTIC ENGINE (C++14 REAL-TIME FLOAT STEREO DSP)    */
/* - Dual Tree-Line Stereo Slapback Delay (69 ms Left Ridge, 113 ms Pines)   */
/* - 4x4 Hadamard Feedback-Delay-Network (FDN) Open-Air Valley Tail          */
/* - Zero-Overshoot Envelope Mastering Limiter (-0.8 dBFS True Ceiling)      */
/* ========================================================================= */
struct OutdoorValleyDsp {
    int sample_rate;
    int theme;

    /* World-space listener */
    float cam_x, cam_y;
    float rgt_x, rgt_y;
    float range_tiles;

    /* Input high-pass (165 Hz) so sub-bass never muddies outdoor reverb */
    float hp_prev_in_l, hp_prev_out_l;
    float hp_prev_in_r, hp_prev_out_r;

    /* Stereo Tree-Line Early Slapback Ring Buffers (~150 ms max @ 48 kHz = 7200 samples) */
    static const int ER_LEN = 8192;
    float er_buf_l[ER_LEN];
    float er_buf_r[ER_LEN];
    int   er_wp;
    float er_lp_l, er_lp_r;

    /* 4-Channel Prime-Length Hadamard FDN Open-Air Tail */
    static const int FDN_MAX = 4096;
    float fdn_buf[4][FDN_MAX];
    int   fdn_len[4];
    int   fdn_wp[4];
    float fdn_lp[4];

    /* Mastering bus DC blocker & soft-knee envelope limiter */
    float lim_env;

    void init(int sr) {
        sample_rate = (sr > 8000) ? sr : 48000;
        theme = 0;
        cam_x = 16.0f; cam_y = 32.0f;
        rgt_x = 0.7071f; rgt_y = -0.7071f;
        range_tiles = 26.0f;
        reset();
    }

    void reset() {
        hp_prev_in_l = hp_prev_out_l = 0.0f;
        hp_prev_in_r = hp_prev_out_r = 0.0f;
        memset(er_buf_l, 0, sizeof(er_buf_l));
        memset(er_buf_r, 0, sizeof(er_buf_r));
        er_wp = 0;
        er_lp_l = er_lp_r = 0.0f;

        memset(fdn_buf, 0, sizeof(fdn_buf));
        /* Mutually prime delay lengths (~31 ms .. 59 ms @ 48 kHz) for smooth echo-free tail */
        float scale = (float)sample_rate / 48000.0f;
        static const int base_primes[4] = { 1493, 1879, 2311, 2833 };
        for (int c = 0; c < 4; ++c) {
            int L = (int)((float)base_primes[c] * scale);
            if (L < 256) L = 256;
            if (L >= FDN_MAX) L = FDN_MAX - 1;
            fdn_len[c] = L;
            fdn_wp[c] = 0;
            fdn_lp[c] = 0.0f;
        }
        lim_env = 0.0f;
    }

    void process_reverb(float send_l, float send_r, float &wet_l, float &wet_r) {
        const float denorm = 1e-20f;

        /* 1. 165 Hz High-Pass on Reverb Send */
        float hp_l = send_l - hp_prev_in_l + 0.978f * hp_prev_out_l;
        hp_prev_in_l = send_l;
        hp_prev_out_l = hp_l + denorm;

        float hp_r = send_r - hp_prev_in_r + 0.978f * hp_prev_out_r;
        hp_prev_in_r = send_r;
        hp_prev_out_r = hp_r + denorm;

        /* 2. Open-Air Tree-Line Early Slapback (69 ms Left Ridge, 113 ms Right Pines) */
        int tap1 = (sample_rate * 69) / 1000;
        int tap2 = (sample_rate * 113) / 1000;
        int r1 = (er_wp - tap1 + ER_LEN) & (ER_LEN - 1);
        int r2 = (er_wp - tap2 + ER_LEN) & (ER_LEN - 1);

        float slap_l = er_buf_r[r1] * 0.24f + er_buf_l[r2] * 0.14f;
        float slap_r = er_buf_l[r2] * 0.24f + er_buf_r[r1] * 0.14f;
        er_lp_l = er_lp_l * 0.68f + slap_l * 0.32f + denorm;
        er_lp_r = er_lp_r * 0.68f + slap_r * 0.32f + denorm;

        er_buf_l[er_wp] = hp_l;
        er_buf_r[er_wp] = hp_r;
        er_wp = (er_wp + 1) & (ER_LEN - 1);

        /* 3. 4x4 Hadamard Diffused Valley Tail */
        /* Theme acoustic character: Valkenvania canyon has deeper gothic echo; Mojave desert is drier */
        float fb_gain = (theme == 2) ? 0.80f : ((theme == 1) ? 0.66f : 0.73f);
        float damp    = (theme == 2) ? 0.38f : 0.46f;

        float d[4];
        for (int c = 0; c < 4; ++c) {
            int rp = fdn_wp[c] + 1;
            if (rp >= fdn_len[c]) rp = 0;
            float raw = fdn_buf[c][rp];
            fdn_lp[c] = fdn_lp[c] * damp + raw * (1.0f - damp) + denorm;
            d[c] = fdn_lp[c];
        }

        /* Normalized 4x4 Hadamard orthogonal mixing matrix (0.5 * H4) */
        float s01 = d[0] + d[1], d01 = d[0] - d[1];
        float s23 = d[2] + d[3], d23 = d[2] - d[3];
        float h0 = 0.5f * (s01 + s23);
        float h1 = 0.5f * (d01 + d23);
        float h2 = 0.5f * (s01 - s23);
        float h3 = 0.5f * (d01 - d23);

        fdn_buf[0][fdn_wp[0]] = hp_l * 0.55f + er_lp_l * 0.35f + h0 * fb_gain;
        fdn_buf[1][fdn_wp[1]] = hp_r * 0.55f + er_lp_r * 0.35f + h1 * fb_gain;
        fdn_buf[2][fdn_wp[2]] = (hp_l - hp_r) * 0.35f + h2 * fb_gain;
        fdn_buf[3][fdn_wp[3]] = (hp_l + hp_r) * 0.35f + h3 * fb_gain;

        for (int c = 0; c < 4; ++c) {
            fdn_wp[c]++;
            if (fdn_wp[c] >= fdn_len[c]) fdn_wp[c] = 0;
        }

        wet_l = er_lp_l + (d[0] + d[2] * 0.7f) * 0.34f;
        wet_r = er_lp_r + (d[1] + d[3] * 0.7f) * 0.34f;
    }

    void master_limit(float in_l, float in_r, int16_t *out_l, int16_t *out_r) {
        /* Subtle 6% M/S outdoor stereo air widening */
        float mid  = 0.5f * (in_l + in_r);
        float side = 0.5f * (in_l - in_r) * 1.06f;
        float L = mid + side;
        float R = mid - side;

        float pk = fmaxf(fabsf(L), fabsf(R));
        float atk = 0.18f;
        float rel = 0.00045f;
        if (pk > lim_env) lim_env += (pk - lim_env) * atk;
        else              lim_env += (pk - lim_env) * rel;

        const float thresh = 0.84f;
        if (lim_env > thresh) {
            float gain = thresh / (lim_env + 1e-6f);
            L *= gain;
            R *= gain;
        }

        /* Final silky analog-style soft ceiling at +/- 0.92 (-0.72 dBFS) */
        if (L > 0.88f || L < -0.88f) L = 0.92f * tanhf(L * (1.0f / 0.92f));
        if (R > 0.88f || R < -0.88f) R = 0.92f * tanhf(R * (1.0f / 0.92f));

        int32_t il = (int32_t)(L * 32000.0f);
        int32_t ir = (int32_t)(R * 32000.0f);
        if (il >  32760) il =  32760; else if (il < -32760) il = -32760;
        if (ir >  32760) ir =  32760; else if (ir < -32760) ir = -32760;
        *out_l = (int16_t)il;
        *out_r = (int16_t)ir;
    }
};

static OutdoorValleyDsp s_dsp;
static bool s_dsp_inited = false;

static inline float hermite4(float frac, float ym1, float y0, float y1, float y2) {
    float c0 = y0;
    float c1 = 0.5f * (y1 - ym1);
    float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

} /* anonymous namespace */

extern "C" void dsp_audio_init(int sample_rate) {
    s_dsp.init(sample_rate);
    s_dsp_inited = true;
}

extern "C" void dsp_audio_reset(void) {
    if (!s_dsp_inited) s_dsp.init(DSP_SAMPLE_RATE);
    else s_dsp.reset();
}

extern "C" void dsp_audio_set_theme(int theme) {
    if (!s_dsp_inited) s_dsp.init(DSP_SAMPLE_RATE);
    s_dsp.theme = theme;
}

extern "C" void dsp_audio_set_listener(float cam_wx, float cam_wy, float right_dx, float right_dy, float range_tiles) {
    if (!s_dsp_inited) s_dsp.init(DSP_SAMPLE_RATE);
    s_dsp.cam_x = cam_wx;
    s_dsp.cam_y = cam_wy;
    float rl = sqrtf(right_dx * right_dx + right_dy * right_dy);
    if (rl > 1e-4f) {
        s_dsp.rgt_x = right_dx / rl;
        s_dsp.rgt_y = right_dy / rl;
    }
    s_dsp.range_tiles = (range_tiles > 4.0f) ? range_tiles : 26.0f;
}

extern "C" void dsp_audio_project_world(float world_gx, float world_gy, float *out_pan, float *out_dist01) {
    if (!s_dsp_inited) s_dsp.init(DSP_SAMPLE_RATE);
    float dx = world_gx - s_dsp.cam_x;
    float dy = world_gy - s_dsp.cam_y;
    float dist = sqrtf(dx * dx + dy * dy);
    float lat  = dx * s_dsp.rgt_x + dy * s_dsp.rgt_y;
    if (out_pan)    *out_pan    = clampf(lat / (s_dsp.range_tiles * 0.65f), -0.88f, 0.88f);
    if (out_dist01) *out_dist01 = clampf(dist / (s_dsp.range_tiles * 1.85f), 0.0f, 1.0f);
}

extern "C" void dsp_sample_wav_hermite(const int16_t *stereo_pcm, uint32_t frame_count,
                                       double frac_pos, float *out_l, float *out_r) {
    if (!stereo_pcm || frame_count == 0 || frac_pos < 0.0 || frac_pos >= (double)frame_count) {
        *out_l = 0.0f; *out_r = 0.0f;
        return;
    }
    int64_t i0 = (int64_t)frac_pos;
    float f = (float)(frac_pos - (double)i0);
    int64_t im1 = (i0 > 0) ? (i0 - 1) : 0;
    int64_t i1  = (i0 + 1 < (int64_t)frame_count) ? (i0 + 1) : (int64_t)(frame_count - 1);
    int64_t i2  = (i0 + 2 < (int64_t)frame_count) ? (i0 + 2) : (int64_t)(frame_count - 1);

    const float sc = 1.0f / 32768.0f;
    float lm1 = (float)stereo_pcm[im1 * 2 + 0] * sc, rm1 = (float)stereo_pcm[im1 * 2 + 1] * sc;
    float l0  = (float)stereo_pcm[i0  * 2 + 0] * sc, r0  = (float)stereo_pcm[i0  * 2 + 1] * sc;
    float l1  = (float)stereo_pcm[i1  * 2 + 0] * sc, r1  = (float)stereo_pcm[i1  * 2 + 1] * sc;
    float l2  = (float)stereo_pcm[i2  * 2 + 0] * sc, r2  = (float)stereo_pcm[i2  * 2 + 1] * sc;

    *out_l = hermite4(f, lm1, l0, l1, l2);
    *out_r = hermite4(f, rm1, r0, r1, r2);
}

extern "C" void dsp_synth_golf_foley_layer(GolfSfxType type, float t_sec, float vel_scale, uint32_t seed,
                                           float *out_l, float *out_r) {
    *out_l = 0.0f;
    *out_r = 0.0f;
    float v = clampf(vel_scale, 0.35f, 1.35f);
    uint32_t nseed = seed ^ (uint32_t)(t_sec * 48000.0f);
    float nz = hash_noise(nseed);

    switch (type) {
        case SFX_SWING_DRIVER: {
            /* Layer A: Stereo Doppler Graphite Shaft Downswing Whoosh (-0.45 Left -> +0.45 Right!) */
            if (t_sec < 0.072f) {
                float u = t_sec / 0.072f;
                float env = sinf(u * (float)M_PI) * 0.22f * v;
                float sw_pan = -0.45f + 0.90f * u;
                float sig = (nz * 0.55f + sinf(2.0f * (float)M_PI * (185.0f + 540.0f * u * u) * t_sec) * 0.45f) * env;
                *out_l += sig * (0.5f - sw_pan * 0.5f);
                *out_r += sig * (0.5f + sw_pan * 0.5f);
            }
            /* Layer B: Post-Impact Titanium Harmonic Shimmer + Dimpled Ball Launch Spin Whirr */
            if (t_sec >= 0.034f && t_sec < 0.36f) {
                float ht = t_sec - 0.034f;
                float p_jit = 0.97f + ((float)(seed & 63u) / 63.0f) * 0.06f;
                float ti_ping = sinf(2.0f * (float)M_PI * 3140.0f * p_jit * ht) * expf(-ht * 24.0f) * 0.12f * v;
                float spin_whirr = sinf(2.0f * (float)M_PI * (2250.0f - ht * 1400.0f) * ht) * expf(-ht * 8.5f) * 0.035f * v;
                *out_l += ti_ping + spin_whirr * 0.85f;
                *out_r += ti_ping * 0.95f + spin_whirr * 1.15f;
            }
            break;
        }
        case SFX_SWING_IRON:
        case SFX_SWING_WEDGE: {
            /* Crisp Forged-Blade Turf Divot Shear + Urethane Spin-Groove Bite */
            if (t_sec < 0.055f) {
                float u = t_sec / 0.055f;
                float sig = nz * sinf(u * (float)M_PI) * 0.16f * v;
                *out_l += sig * (0.72f - 0.4f * u);
                *out_r += sig * (0.32f + 0.4f * u);
            }
            if (t_sec >= 0.024f && t_sec < 0.24f) {
                float ht = t_sec - 0.024f;
                float divot = (nz * 0.7f + sinf(2.0f * (float)M_PI * 240.0f * ht) * 0.3f) * expf(-ht * 19.0f) * 0.15f * v;
                float zip = sinf(2.0f * (float)M_PI * ((type == SFX_SWING_WEDGE) ? 3580.0f : 2420.0f) * ht) * expf(-ht * 34.0f) * 0.10f * v;
                *out_l += divot + zip;
                *out_r += divot * 0.94f + zip * 1.06f;
            }
            break;
        }
        case SFX_CUP_SINK: {
            /* Extra realistic PVC Cup Liner + Fiberglass Flagstick Stereo Micro-Rattle */
            if (t_sec >= 0.08f && t_sec < 0.42f) {
                float rt = t_sec - 0.08f;
                float hit1 = expf(-fmodf(rt, 0.075f) * 48.0f) * expf(-rt * 6.5f);
                float ping = (sinf(2.0f * (float)M_PI * 1040.0f * rt) * 0.6f +
                              sinf(2.0f * (float)M_PI * 1680.0f * rt) * 0.4f) * hit1 * 0.11f;
                *out_l += ping * 0.92f;
                *out_r += ping * 1.08f;
            }
            break;
        }
        default:
            break;
    }
}

extern "C" float dsp_get_reverb_send_for_sfx(GolfSfxType type) {
    switch (type) {
        case SFX_SWING_DRIVER:     return 0.24f;
        case SFX_SWING_IRON:       return 0.19f;
        case SFX_SWING_WEDGE:      return 0.16f;
        case SFX_SWING_PUTTER:     return 0.06f;
        case SFX_TREE_HIT:
        case SFX_ROCK_HIT:         return 0.22f;
        case SFX_WATER_SPLASH:
        case SFX_SAND_SPLASH:      return 0.18f;
        case SFX_CUP_SINK:         return 0.14f;
        case SFX_APPLAUSE_GOLF:
        case SFX_CROWD_CHEER:
        case SFX_CROWD_OOH:
        case SFX_BIRDIE_FANFARE:   return 0.26f;
        case SFX_CARL_EXPLOSION:
        case SFX_SHOTGUN:          return 0.38f;
        case SFX_DOG_BARK:
        case SFX_WEREWOLF_HOWL:
        case SFX_SEAMONSTER:       return 0.36f;
        case SFX_BEVERAGE_WHISTLE:
        case SFX_GOPHER_CHUCKLE:
        case SFX_FIST_FIGHT:
        case SFX_GUMBALL_CRASH:    return 0.20f;
        case SFX_UI_CLICK:
        case SFX_BUILD_PLACE:      return 0.00f;
        default:                   return 0.10f;
    }
}

extern "C" void dsp_process_master_frame(float dry_bus_l, float dry_bus_r,
                                         float rev_send_l, float rev_send_r,
                                         int16_t *out_s16_l, int16_t *out_s16_r) {
    if (!s_dsp_inited) s_dsp.init(DSP_SAMPLE_RATE);
    float wet_l = 0.0f, wet_r = 0.0f;
    s_dsp.process_reverb(rev_send_l, rev_send_r, wet_l, wet_r);
    s_dsp.master_limit(dry_bus_l + wet_l, dry_bus_r + wet_r, out_s16_l, out_s16_r);
}
