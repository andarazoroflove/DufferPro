#ifndef GPU_RENDER_H
#define GPU_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include <SDL2/SDL.h>
#include "golf_core.h"
#include "sim_sprites.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DEFAULT_SCREEN_W    1280
#define DEFAULT_SCREEN_H    800
#define SCREEN_W            1024
#define SCREEN_H            768

/* 2x Doubled HD Isometric Tile Geometry (2:1 Ratio) */
#define TILE_W              128
#define TILE_H              64
#define TILE_HALF_W         64
#define TILE_HALF_H         32

typedef struct {
    SDL_Renderer *renderer;
    int32_t width;
    int32_t height;
    float camera_x;          /* World-to-screen offset in logical pixels */
    float camera_y;
    float zoom;              /* Smooth zoom multiplier (0.42 .. 1.25) */
    int32_t mouse_gx;
    int32_t mouse_gy;
    int32_t mouse_sx;
    int32_t mouse_sy;
    bool mouse_valid;
    uint32_t tick_count;
    bool show_leaderboard;
    bool show_minimap;
    bool lounge_music_on;
    int32_t zoom_idx;        /* 0..4 preset index for HUD display */
} GpuRenderContext;

/* Lifecycle */
bool gpu_render_init(GpuRenderContext *rc, SDL_Renderer *renderer, int32_t w, int32_t h);
void gpu_render_resize(GpuRenderContext *rc, int32_t w, int32_t h);
void gpu_render_shutdown(GpuRenderContext *rc);

/* Coordinate conversions (zoom-aware float isometric projection) */
void gpu_grid_to_screen(const GpuRenderContext *rc, int32_t gx, int32_t gy, int32_t elevation, float *sx, float *sy);
void gpu_world_to_screen_fixed(const GpuRenderContext *rc, fixed fx, fixed fy, fixed gz, float *sx, float *sy);
bool gpu_screen_to_world_fixed(const GpuRenderContext *rc, const GolfState *gs, int32_t sx, int32_t sy, fixed *out_fx, fixed *out_fy);
bool gpu_screen_to_grid(const GpuRenderContext *rc, const GolfState *gs, int32_t sx, int32_t sy, int32_t *out_gx, int32_t *out_gy);
void gpu_center_camera_on(GpuRenderContext *rc, int32_t gx, int32_t gy, int32_t elevation);

/* Main Draw Entrypoints */
void gpu_render_frame(GpuRenderContext *rc, const GolfState *gs);
void gpu_render_splash(GpuRenderContext *rc, const GolfState *gs);
void gpu_render_setup(GpuRenderContext *rc, const GolfState *gs);
void gpu_render_world(GpuRenderContext *rc, const GolfState *gs);
void gpu_render_hud(GpuRenderContext *rc, const GolfState *gs);

/* Minimap hit-test helper (returns true if clicked inside radar & outputs target grid tile) */
bool gpu_minimap_hit_test(const GpuRenderContext *rc, const GolfState *gs, int32_t mx, int32_t my, int32_t *out_gx, int32_t *out_gy);

/* Build Mode HUD layout helpers shared with main.c click handling */
int32_t gpu_build_tool_at_screen(const GpuRenderContext *rc, const GolfState *gs, int32_t mx, int32_t my);
int32_t gpu_build_cat_at_screen(const GpuRenderContext *rc, int32_t mx, int32_t my);
bool gpu_save_screenshot_bmp(SDL_Renderer *renderer, int32_t w, int32_t h, const char *filename);

/* Shared lazy GPU texture helpers (used by both Isometric Overview and 3D Links/PGA View) */
SDL_Texture *gpu_get_sprite_texture(SDL_Renderer *renderer, SimSpriteId id,
                                    int32_t *out_w, int32_t *out_h,
                                    int32_t *out_ax, int32_t *out_ay);
SDL_Texture *gpu_get_sprite_texture_dir(SDL_Renderer *renderer, SimSpriteId id, int dir4,
                                        int32_t *out_w, int32_t *out_h,
                                        int32_t *out_ax, int32_t *out_ay);
SDL_Texture *gpu_get_shadow_texture(void);
SDL_Texture *gpu_get_glow_texture(void);
SimSpriteId gpu_feature_to_sprite(FeatureType f, uint8_t variant, CourseTheme theme);

#ifdef __cplusplus
}
#endif

#endif /* GPU_RENDER_H */
