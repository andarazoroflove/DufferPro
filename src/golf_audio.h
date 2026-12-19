#ifndef GOLF_AUDIO_H
#define GOLF_AUDIO_H

#include <stdint.h>
#include <stdbool.h>
#include "fixed_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Procedural Sound Effect Types */
typedef enum {
    SFX_NONE = 0,
    SFX_SWING_DRIVER = 1,
    SFX_SWING_IRON = 2,
    SFX_SWING_WEDGE = 3,
    SFX_SWING_PUTTER = 4,
    SFX_BALL_BOUNCE = 5,
    SFX_TREE_HIT = 6,
    SFX_ROCK_HIT = 7,
    SFX_WATER_SPLASH = 8,
    SFX_FOOTSTEP_GRASS = 9,
    SFX_FOOTSTEP_SAND = 10,
    SFX_FOOTSTEP_ROUGH = 11,
    SFX_FOOTSTEP_WOOD = 12,
    SFX_CUP_SINK = 13,
    SFX_SWEETSPOT = 14,
    SFX_APPLAUSE_GOLF = 15,
    SFX_CROWD_CHEER = 16,
    SFX_CROWD_OOH = 17,
    SFX_BUILD_PLACE = 18,
    SFX_TERRAIN_SCULPT = 19,
    SFX_BEVERAGE_WHISTLE = 20,
    SFX_GOPHER_CHUCKLE = 21,
    SFX_GOPHER_GULP = 22,
    SFX_CARL_EXPLOSION = 23,
    SFX_CARL_HOSE = 24,
    SFX_SIREN = 25,
    SFX_SHOTGUN = 26,
    SFX_CHAINSAW = 27,
    SFX_ZOMBIE = 28,
    SFX_SEAMONSTER = 29,
    SFX_BURP = 30,
    SFX_GOLFER_JUMP = 31,
    SFX_SAND_SPLASH = 32,
    SFX_UI_CLICK = 33,
    SFX_CASH_REGISTER = 34,
    SFX_SAD_TROMBONE = 35,
    SFX_BIRDIE_FANFARE = 36,
    SFX_MOOD_HAPPY = 37,
    SFX_MOOD_GRUMBLE = 38,
    SFX_FIZZ_POUR = 39,
    SFX_FIST_FIGHT = 40,
    SFX_GUMBALL_CRASH = 41,
    SFX_DOG_BARK = 42,
    SFX_WEREWOLF_HOWL = 43,
    SFX_COUNT
} GolfSfxType;

typedef enum {
    VOICE_CARL_CINDERELLA = 0,
    VOICE_CARL_GOING_FOR_ME = 1,
    VOICE_CARL_AU_REVOIR = 2,
    VOICE_BEV_DRINKS = 3,
    VOICE_GOLFER_BE_BALL = 4,
    VOICE_GOLFER_HAT = 5,
    VOICE_QUOTE_COUNT
} GolfVoiceQuoteId;

/* Audio Lifecycle */
bool golf_audio_init(void);
void golf_audio_shutdown(void);

/* Procedural Intro & Lounge Music */
void golf_audio_start_intro_music(void);
void golf_audio_stop_intro_music(void);
void golf_audio_toggle_lounge_music(void);
bool golf_audio_is_lounge_music_on(void);
void golf_audio_set_theme(int theme);
void golf_audio_set_festival_proximity(int proximity_percent);
void golf_audio_set_3d_focus(bool in_3d_focus);

/* Play one-shot SFX or Caddyshack voice-acted clip */
void golf_audio_play_sfx(GolfSfxType sfx);
void golf_audio_play_caddy_quote(int index);
void golf_audio_play_voice_quote(GolfVoiceQuoteId quote_id);

/* Update dynamic ambient soundscape (called in main loop) */
void golf_audio_update_ambient(fixed wind_speed, int water_proximity_percent);
void golf_audio_update_ambient_pro(fixed wind_speed, int water_proximity_percent, int clubhouse_proximity_percent);

/* Spatial 2D/3D Stereo Panning, Distance Air-Absorption & Multi-Layered Foley Extensions */
void golf_audio_play_sfx_spatial(GolfSfxType sfx, float pan_lr, float dist_norm, float vel_scale);
void golf_audio_set_listener(float cam_wx, float cam_wy, float right_dx, float right_dy, float zoom_scale);
void golf_audio_play_world_sfx(GolfSfxType sfx, float world_gx, float world_gy, float vel_scale);

#ifdef __cplusplus
}
#endif

#endif /* GOLF_AUDIO_H */
