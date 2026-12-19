#ifndef CHAR_ANIM_H
#define CHAR_ANIM_H

#include <stdint.h>
#include <stdbool.h>
#include <SDL2/SDL.h>
#include "sim_sprites.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CHAR_ENT_DANNY = 0,
    CHAR_ENT_CADDY,
    CHAR_ENT_RIVAL,
    CHAR_ENT_GUEST,
    CHAR_ENT_STAFF,
    CHAR_ENT_CARL,
    CHAR_ENT_SHACK_KID,
    CHAR_ENT_FESTIVAL,
    CHAR_ENT_SPEC,
    CHAR_ENT_KIND_COUNT
} CharAnimEntityKind;

typedef enum {
    CHAR_ANIM_IDLE = 0,
    CHAR_ANIM_WALK,
    CHAR_ANIM_QUIRK_LOOK_AROUND,
    CHAR_ANIM_QUIRK_CHECK_WATCH,
    CHAR_ANIM_QUIRK_WIPE_BROW,
    CHAR_ANIM_QUIRK_ADJUST_HAT,
    CHAR_ANIM_QUIRK_STRETCH_BACK,
    CHAR_ANIM_QUIRK_WAVE_OR_HOP,
    CHAR_ANIM_KIND_COUNT
} CharAnimMode;

typedef struct {
    CharAnimMode mode;
    int          frame_idx;    /* 0..7 for WALK, 0..5 for QUIRK, 0 for IDLE */
    float        shadow_scale; /* Ground shadow width pulse (0.90..1.14) matching leg stride */
    float        foot_lift_px; /* Extra vertical hop offset for QUIRK_WAVE_OR_HOP */
} CharAnimPose;

void char_anim_shutdown(void);
void char_anim_reset_entities(void);

CharAnimPose char_anim_update_entity(CharAnimEntityKind kind, int entity_idx,
                                     uint32_t tick, float world_x, float world_y,
                                     bool is_walking_state, bool allow_quirks);

SDL_Texture *char_anim_get_sdl_strip(SDL_Renderer *renderer, SimSpriteId sid, int dir4,
                                     CharAnimMode mode,
                                     int *out_frame_w, int *out_frame_h,
                                     int *out_ax, int *out_ay, int *out_num_frames);

const uint32_t *char_anim_get_pixels_strip(SimSpriteId sid, int dir4, CharAnimMode mode,
                                           int *out_frame_w, int *out_frame_h,
                                           int *out_ax, int *out_ay, int *out_num_frames);

#ifdef __cplusplus
}
#endif

#endif /* CHAR_ANIM_H */
