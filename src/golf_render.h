#ifndef GOLF_RENDER_H
#define GOLF_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include "golf_core.h"

/* High-Definition Default Canvas & Dynamic Sizing */
#define DEFAULT_SCREEN_W    1280
#define DEFAULT_SCREEN_H    800
#define SCREEN_W            1024
#define SCREEN_H            768

/* Isometric Tile Geometry (2:1 Ratio) */
#define TILE_W              64
#define TILE_H              32
#define TILE_HALF_W         32
#define TILE_HALF_H         16

/* Render Context */
typedef struct {
    uint32_t *framebuffer;      /* width x height 32-bit ARGB (0xAARRGGBB) */
    uint32_t *hud_framebuffer;  /* Optional width x height HUD overlay buffer */
    int32_t *depth_buffer;      /* Dynamic depth buffer (width x height) */
    bool owns_depth_buffer;
    int32_t width;
    int32_t height;
    int32_t camera_x;
    int32_t camera_y;
    int32_t mouse_gx;       /* Hovered grid tile */
    int32_t mouse_gy;
    int32_t mouse_sx;       /* Screen mouse X for UI hover */
    int32_t mouse_sy;       /* Screen mouse Y for UI hover */
    bool mouse_valid;
    uint32_t tick_count;
    bool show_leaderboard;
    bool show_minimap;
    bool lounge_music_on;
    int32_t zoom_level;     /* Synced for HUD indicator */
} RenderContext;

/* Core Renderer Prototypes */
void render_init(RenderContext *rc, uint32_t *buffer);
void render_init_sized(RenderContext *rc, uint32_t *buffer, int32_t w, int32_t h);
void render_resize(RenderContext *rc, uint32_t *world_buf, uint32_t *hud_buf, int32_t new_w, int32_t new_h);
void render_free(RenderContext *rc);

/* Isometric coordinate conversions */
void grid_to_screen(int32_t gx, int32_t gy, int32_t elevation, int32_t cam_x, int32_t cam_y, int32_t *sx, int32_t *sy);
void world_to_screen_fixed(fixed fx, fixed fy, fixed gz, int32_t cam_x, int32_t cam_y, int32_t *sx, int32_t *sy);
bool screen_to_grid(const GolfState *gs, int32_t sx, int32_t sy, int32_t cam_x, int32_t cam_y, int32_t *out_gx, int32_t *out_gy);
bool screen_to_world_fixed(const GolfState *gs, int32_t sx, int32_t sy, int32_t cam_x, int32_t cam_y, fixed *out_fx, fixed *out_fy);

/* Main Draw Entrypoint */
void render_frame(RenderContext *rc, const GolfState *gs);
void render_world(RenderContext *rc, const GolfState *gs);
void render_hud(RenderContext *rc, const GolfState *gs);

/* Camera helpers */
void render_center_camera_on(RenderContext *rc, int32_t gx, int32_t gy, int32_t elevation);
void render_pan_camera(RenderContext *rc, int32_t dx, int32_t dy);

/* UI Text & Shape Blitters */
void draw_text(RenderContext *rc, int32_t x, int32_t y, const char *str, uint32_t color, bool shadow);
void draw_text_2x(RenderContext *rc, int32_t x, int32_t y, const char *str, uint32_t color, bool shadow);
void draw_rect(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
void draw_rect_alpha(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint8_t alpha);
void draw_rect_border(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);

/* Screenshot helper (saves 1024x768 BMP) */
bool render_save_bmp(const RenderContext *rc, const char *filename);

/* Splash & Setup Screen Renderers */
void render_splash_screen(RenderContext *rc, uint32_t tick_count);
void render_setup_screen(RenderContext *rc, const GolfState *gs, uint32_t tick_count);

#endif /* GOLF_RENDER_H */
