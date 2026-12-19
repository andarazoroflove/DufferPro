#include "gpu_render.h"
#include "links3d_render.h"
#include "char_anim.h"
#include "sim_sprites.h"
#include "ui_font.h"
#include "golf_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static inline uint32_t col_rgb(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t shade_256(uint32_t c, int32_t s256) {
    int32_t r = (((int32_t)(c >> 16) & 0xFF) * s256) >> 8;
    int32_t g = (((int32_t)(c >> 8) & 0xFF) * s256) >> 8;
    int32_t b = (((int32_t)c & 0xFF) * s256) >> 8;
    if (r > 255) r = 255; else if (r < 0) r = 0;
    if (g > 255) g = 255; else if (g < 0) g = 0;
    if (b > 255) b = 255; else if (b < 0) b = 0;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t blend_rgb(uint32_t a, uint32_t b, int32_t t256) {
    int32_t inv = 256 - t256;
    int32_t r = ((((int32_t)(a >> 16) & 0xFF) * inv) + (((int32_t)(b >> 16) & 0xFF) * t256)) >> 8;
    int32_t g = ((((int32_t)(a >> 8)  & 0xFF) * inv) + (((int32_t)(b >> 8)  & 0xFF) * t256)) >> 8;
    int32_t bl = ((((int32_t)a        & 0xFF) * inv) + (((int32_t)b         & 0xFF) * t256)) >> 8;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static inline uint32_t hash2d(int32_t x, int32_t y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline int32_t cur_gw(const GolfState *gs) {
    return (gs && gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
}
static inline int32_t cur_gh(const GolfState *gs) {
    return (gs && gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
}

/* ========================================================================= */
/* GPU 4-DIRECTIONAL SPRITE ATLAS TEXTURES & THEME BACKDROP                  */
/* ========================================================================= */
static SDL_Texture *s_spr_tex[SIM_SPR_COUNT][4];
static int32_t s_spr_w[SIM_SPR_COUNT][4];
static int32_t s_spr_h[SIM_SPR_COUNT][4];
static int32_t s_spr_ax[SIM_SPR_COUNT][4];
static int32_t s_spr_ay[SIM_SPR_COUNT][4];

static SDL_Texture *s_bg_tex = NULL;
static CourseTheme s_bg_theme = (CourseTheme)-1;

/* 8x8 tile chunk cache: each chunk covers (CHUNK_SIZE x CHUNK_SIZE) tiles in 2x-HD */
#define CHUNK_TEX_W   1024
#define CHUNK_TEX_H   768
#define CHUNK_OX      512
#define CHUNK_OY      180

typedef struct {
    SDL_Texture *tex;
    CourseTheme theme;
    uint32_t rev;
    bool valid;
} TerrainChunk;

static TerrainChunk s_chunks[MAX_CHUNKS_X][MAX_CHUNKS_Y];
static uint32_t *s_chunk_px = NULL;
static CourseTheme s_last_chunk_theme = (CourseTheme)-1;
static int32_t s_last_gw = 0, s_last_gh = 0;

/* Procedural shadow ellipse texture for crisp soft drop shadows */
static SDL_Texture *s_shadow_tex = NULL;
static SDL_Texture *s_glow_tex = NULL;

static void build_soft_circle_textures(SDL_Renderer *renderer) {
    const int sz = 64;
    uint32_t px[64 * 64];
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            float dx = (x - 31.5f) / 31.5f;
            float dy = (y - 31.5f) / 31.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float a = (d >= 1.0f) ? 0.0f : powf(1.0f - d, 1.85f);
            px[y * sz + x] = ((uint32_t)(a * 255.0f) << 24) | 0x0008100Au;
        }
    }
    s_shadow_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, sz, sz);
    if (s_shadow_tex) {
        SDL_UpdateTexture(s_shadow_tex, NULL, px, sz * 4);
        SDL_SetTextureBlendMode(s_shadow_tex, SDL_BLENDMODE_BLEND);
    }
    for (int y = 0; y < sz; ++y) {
        for (int x = 0; x < sz; ++x) {
            float dx = (x - 31.5f) / 31.5f;
            float dy = (y - 31.5f) / 31.5f;
            float d = sqrtf(dx * dx + dy * dy);
            float a = (d >= 1.0f) ? 0.0f : powf(1.0f - d, 2.0f);
            px[y * sz + x] = ((uint32_t)(a * 255.0f) << 24) | 0x00FFFFFFu;
        }
    }
    s_glow_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, sz, sz);
    if (s_glow_tex) {
        SDL_UpdateTexture(s_glow_tex, NULL, px, sz * 4);
        SDL_SetTextureBlendMode(s_glow_tex, SDL_BLENDMODE_BLEND);
    }
}

SDL_Texture *gpu_get_shadow_texture(void) { return s_shadow_tex; }
SDL_Texture *gpu_get_glow_texture(void)   { return s_glow_tex; }

SDL_Texture *gpu_get_sprite_texture_dir(SDL_Renderer *renderer, SimSpriteId id, int dir4,
                                        int32_t *out_w, int32_t *out_h,
                                        int32_t *out_ax, int32_t *out_ay) {
    if (id < 0 || id >= SIM_SPR_COUNT) return NULL;
    int d = dir4 & 3;
    if (!s_spr_tex[id][d] && renderer) {
        const SimSprite *sp = sim_get_sprite_dir(id, d);
        if (sp && sp->w > 0 && sp->h > 0 && sp->argb32) {
            SDL_Texture *tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                                 SDL_TEXTUREACCESS_STATIC, sp->w, sp->h);
            if (tex) {
                SDL_UpdateTexture(tex, NULL, sp->argb32, sp->w * 4);
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            }
            s_spr_tex[id][d] = tex;
            s_spr_w[id][d]   = sp->w;
            s_spr_h[id][d]   = sp->h;
            s_spr_ax[id][d]  = sp->anchor_x;
            s_spr_ay[id][d]  = sp->anchor_y;
        }
    }
    if (out_w)  *out_w  = s_spr_w[id][d];
    if (out_h)  *out_h  = s_spr_h[id][d];
    if (out_ax) *out_ax = s_spr_ax[id][d];
    if (out_ay) *out_ay = s_spr_ay[id][d];
    return s_spr_tex[id][d];
}

SDL_Texture *gpu_get_sprite_texture(SDL_Renderer *renderer, SimSpriteId id,
                                    int32_t *out_w, int32_t *out_h,
                                    int32_t *out_ax, int32_t *out_ay) {
    return gpu_get_sprite_texture_dir(renderer, id, 0, out_w, out_h, out_ax, out_ay);
}

static bool upload_sprites(SDL_Renderer *renderer) {
    (void)renderer;
    /* Load compact RLE sprite table; individual SDL_Textures upload lazily on first draw! */
    return sim_sprites_load();
}

static void rebuild_bg_texture(SDL_Renderer *renderer, CourseTheme theme) {
    const int bw = 512, bh = 256;
    uint32_t *px = (uint32_t *)malloc((size_t)bw * bh * 4);
    if (!px) return;
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            float wave = sinf((float)x * 0.049f + sinf((float)y * 0.098f) * 1.6f) * 0.5f +
                         cosf((float)y * 0.073f - (float)x * 0.024f) * 0.5f;
            int grain = (int)(hash2d(x, y) & 15) - 7;
            if (theme == THEME_LA_PLAYA) {
                int dune = (int)(sinf((float)x * 0.0245f + cosf((float)y * 0.049f) * 1.2f) * 10.0f);
                px[y * bw + x] = col_rgb(206 + dune + grain / 2, 180 + dune + grain / 2, 134 + dune / 2 + grain / 2);
            } else if (theme == THEME_VALKENVANIA) {
                int r = 18 + (int)(wave * 6.0f) + grain / 3;
                int g = 28 + (int)(wave * 8.0f) + grain / 3;
                int b = 52 + (int)(wave * 11.0f) + grain / 2;
                if (((x + y * 3) & 63) == 0 && (hash2d(x >> 3, y >> 3) & 3) == 0) { r += 28; g += 36; b += 48; }
                px[y * bw + x] = col_rgb(r, g, b);
            } else {
                int r = 30 + (int)(wave * 7.0f) + grain / 3;
                int g = 86 + (int)(wave * 12.0f) + grain / 3;
                int b = 138 + (int)(wave * 16.0f) + grain / 2;
                if (((x + y * 2) & 63) < 2 && wave > 0.35f) { r += 30; g += 40; b += 42; }
                px[y * bw + x] = col_rgb(r, g, b);
            }
        }
    }
    if (s_bg_tex) SDL_DestroyTexture(s_bg_tex);
    s_bg_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, bw, bh);
    if (s_bg_tex) {
        SDL_UpdateTexture(s_bg_tex, NULL, px, bw * 4);
    }
    free(px);
    s_bg_theme = theme;
}

static void invalidate_all_chunks(void) {
    for (int cy = 0; cy < MAX_CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < MAX_CHUNKS_X; ++cx) {
            s_chunks[cx][cy].valid = false;
        }
    }
}

bool gpu_render_init(GpuRenderContext *rc, SDL_Renderer *renderer, int32_t w, int32_t h) {
    memset(rc, 0, sizeof(*rc));
    rc->renderer = renderer;
    rc->width = (w < 320) ? 320 : w;
    rc->height = (h < 240) ? 240 : h;
    rc->zoom = 0.72f;
    rc->zoom_idx = 2;
    rc->show_leaderboard = true;
    rc->show_minimap = true;
    rc->lounge_music_on = true;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (!s_chunk_px) {
        s_chunk_px = (uint32_t *)malloc((size_t)CHUNK_TEX_W * CHUNK_TEX_H * sizeof(uint32_t));
    }
    build_soft_circle_textures(renderer);
    ui_font_init(renderer);
    upload_sprites(renderer);
    links3d_init(renderer);
    invalidate_all_chunks();
    return true;
}

void gpu_render_resize(GpuRenderContext *rc, int32_t w, int32_t h) {
    rc->width = (w < 320) ? 320 : w;
    rc->height = (h < 240) ? 240 : h;
}

void gpu_render_shutdown(GpuRenderContext *rc) {
    (void)rc;
    links3d_shutdown();
    for (int cy = 0; cy < MAX_CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < MAX_CHUNKS_X; ++cx) {
            if (s_chunks[cx][cy].tex) {
                SDL_DestroyTexture(s_chunks[cx][cy].tex);
                s_chunks[cx][cy].tex = NULL;
            }
            s_chunks[cx][cy].valid = false;
        }
    }
    if (s_chunk_px) { free(s_chunk_px); s_chunk_px = NULL; }
    if (s_bg_tex) { SDL_DestroyTexture(s_bg_tex); s_bg_tex = NULL; }
    if (s_shadow_tex) { SDL_DestroyTexture(s_shadow_tex); s_shadow_tex = NULL; }
    if (s_glow_tex) { SDL_DestroyTexture(s_glow_tex); s_glow_tex = NULL; }
    for (int i = 0; i < SIM_SPR_COUNT; ++i) {
        for (int d = 0; d < 4; ++d) {
            if (s_spr_tex[i][d]) { SDL_DestroyTexture(s_spr_tex[i][d]); s_spr_tex[i][d] = NULL; }
        }
    }
    char_anim_shutdown();
    ui_font_shutdown();
    sim_sprites_free();
}

/* ========================================================================= */
/* ZOOM-AWARE COORDINATE PROJECTION                                          */
/* ========================================================================= */
void gpu_grid_to_screen(const GpuRenderContext *rc, int32_t gx, int32_t gy, int32_t elevation, float *sx, float *sy) {
    float wx = (float)((gx - gy) * TILE_HALF_W);
    float wy = (float)((gx + gy) * TILE_HALF_H - elevation * HEIGHT_STEP_PX);
    *sx = wx * rc->zoom + rc->camera_x;
    *sy = wy * rc->zoom + rc->camera_y;
}

void gpu_world_to_screen_fixed(const GpuRenderContext *rc, fixed fx, fixed fy, fixed gz, float *sx, float *sy) {
    float fxg = (float)fx / (float)FIXED_ONE;
    float fyg = (float)fy / (float)FIXED_ONE;
    float fzg = (float)gz / (float)FIXED_ONE;
    float wx = (fxg - fyg) * (float)TILE_HALF_W + (float)TILE_HALF_W;
    float wy = (fxg + fyg) * (float)TILE_HALF_H - fzg;
    *sx = wx * rc->zoom + rc->camera_x;
    *sy = wy * rc->zoom + rc->camera_y;
}

bool gpu_screen_to_world_fixed(const GpuRenderContext *rc, const GolfState *gs, int32_t sx, int32_t sy, fixed *out_fx, fixed *out_fy) {
    float inv_z = (rc->zoom > 0.05f) ? (1.0f / rc->zoom) : 1.0f;
    float wx = ((float)sx - rc->camera_x) * inv_z - (float)TILE_HALF_W;
    float wy = ((float)sy - rc->camera_y) * inv_z;
    int32_t gw = cur_gw(gs), gh = cur_gh(gs);

    for (int elev = MAX_ELEVATION_TIER; elev >= 0; --elev) {
        float v = wy + (float)(elev * HEIGHT_STEP_PX);
        float fxg = (wx / (float)TILE_HALF_W + v / (float)TILE_HALF_H) * 0.5f;
        float fyg = (v / (float)TILE_HALF_H - wx / (float)TILE_HALF_W) * 0.5f;
        int32_t gx = (int32_t)floorf(fxg);
        int32_t gy = (int32_t)floorf(fyg);
        if (gx >= 0 && gx < gw && gy >= 0 && gy < gh && gs->grid[gx][gy].elevation == elev) {
            *out_fx = (fixed)(fxg * (float)FIXED_ONE);
            *out_fy = (fixed)(fyg * (float)FIXED_ONE);
            return true;
        }
    }
    float fxg = (wx / (float)TILE_HALF_W + wy / (float)TILE_HALF_H) * 0.5f;
    float fyg = (wy / (float)TILE_HALF_H - wx / (float)TILE_HALF_W) * 0.5f;
    int32_t gx = (int32_t)floorf(fxg);
    int32_t gy = (int32_t)floorf(fyg);
    if (gx >= 0 && gx < gw && gy >= 0 && gy < gh) {
        *out_fx = (fixed)(fxg * (float)FIXED_ONE);
        *out_fy = (fixed)(fyg * (float)FIXED_ONE);
        return true;
    }
    return false;
}

bool gpu_screen_to_grid(const GpuRenderContext *rc, const GolfState *gs, int32_t sx, int32_t sy, int32_t *out_gx, int32_t *out_gy) {
    fixed fx = 0, fy = 0;
    if (gpu_screen_to_world_fixed(rc, gs, sx, sy, &fx, &fy)) {
        *out_gx = FROM_FIXED(fx);
        *out_gy = FROM_FIXED(fy);
        return true;
    }
    return false;
}

void gpu_center_camera_on(GpuRenderContext *rc, int32_t gx, int32_t gy, int32_t elevation) {
    float wx = (float)((gx - gy) * TILE_HALF_W + TILE_HALF_W);
    float wy = (float)((gx + gy) * TILE_HALF_H - elevation * HEIGHT_STEP_PX + TILE_HALF_H);
    rc->camera_x = (float)rc->width * 0.5f - wx * rc->zoom;
    rc->camera_y = (float)rc->height * 0.5f - wy * rc->zoom;
}

/* ========================================================================= */
/* 2x-HD CHUNKED TERRAIN BAKER (8x8 TILES PER GPU TEXTURE)                   */
/* ========================================================================= */
static uint32_t sample_surface_color(CourseTheme theme, SurfaceType surf, int32_t gx, int32_t gy, int32_t u, int32_t v) {
    int32_t wx = gx * 64 + u / 4;
    int32_t wy = gy * 64 + v / 4;
    int32_t n1 = (int32_t)(hash2d(wx >> 2, wy >> 2) & 31) - 15;
    int32_t n2 = (int32_t)(hash2d(wx, wy) & 15) - 7;
    int32_t blade = (int32_t)(hash2d(wx * 3, wy * 3) & 7) - 3;
    int32_t tex = (n1 * 2 + n2) / 3 + blade;
    int32_t stripe = ((gx + gy) & 1) ? 10 : -8;
    if (surf == SURF_FAIRWAY) {
        int32_t s1 = ((gx * 2 + (u >> 7)) & 1) ? 9 : -8;
        int32_t s2 = ((gy * 2 + (v >> 7)) & 1) ? 4 : -3;
        stripe = s1 + s2;
    }
    if (surf == SURF_GREEN) {
        stripe = (((gx + gy) * 2 + ((u + v) >> 6)) & 1) ? 10 : -8;
    }
    int32_t rake = (surf == SURF_SAND) ? ((((u + v * 2) >> 3) & 1) ? 6 : -5) : 0;

    if (theme == THEME_LA_PLAYA) {
        switch (surf) {
            case SURF_WATER:    return col_rgb(44 + tex / 3, 128 + tex / 2, 172 + tex / 2);
            case SURF_FAIRWAY:  return col_rgb(98 + stripe + tex / 2, 152 + stripe + tex / 2, 72 + tex / 3);
            case SURF_GREEN:    return col_rgb(90 + stripe + tex / 2, 176 + stripe + tex / 2, 78 + tex / 3);
            case SURF_TEE:      return col_rgb(104 + stripe, 162 + stripe, 78);
            case SURF_SAND:     return col_rgb(234 + rake + tex / 3, 210 + rake + tex / 3, 158 + rake / 2 + tex / 3);
            case SURF_CARTPATH: return col_rgb(186 + tex / 2, 170 + tex / 2, 146 + tex / 2);
            case SURF_BRIDGE:   return col_rgb(140 + tex / 2, 98 + tex / 2, 62 + tex / 3);
            default:            return col_rgb(198 + tex, 172 + tex, 128 + tex / 2);
        }
    } else if (theme == THEME_VALKENVANIA) {
        switch (surf) {
            case SURF_WATER:    return col_rgb(20 + tex / 3, 38 + tex / 2, 74 + tex / 2);
            case SURF_FAIRWAY:  return col_rgb(46 + stripe + tex / 2, 98 + stripe + tex / 2, 62 + tex / 3);
            case SURF_GREEN:    return col_rgb(56 + stripe + tex / 2, 122 + stripe + tex / 2, 74 + tex / 3);
            case SURF_TEE:      return col_rgb(60 + stripe, 110 + stripe, 66);
            case SURF_SAND:     return col_rgb(150 + rake + tex / 3, 140 + rake + tex / 3, 118 + rake / 2 + tex / 3);
            case SURF_CARTPATH: return col_rgb(96 + tex / 2, 94 + tex / 2, 108 + tex / 2);
            case SURF_BRIDGE:   return col_rgb(84 + tex / 2, 62 + tex / 2, 46 + tex / 3);
            default:            return col_rgb(42 + tex / 2, 64 + tex / 2, 48 + tex / 2);
        }
    }
    /* Bushwood Classic */
    switch (surf) {
        case SURF_WATER:    return col_rgb(32 + tex / 3, 108 + tex / 2, 168 + tex / 2);
        case SURF_FAIRWAY:  return col_rgb(76 + stripe + tex / 2, 172 + stripe + tex / 2, 58 + tex / 3);
        case SURF_GREEN:    return col_rgb(94 + stripe + tex / 2, 200 + stripe + tex / 2, 74 + tex / 3);
        case SURF_TEE:      return col_rgb(88 + stripe, 182 + stripe, 66);
        case SURF_SAND:     return col_rgb(234 + rake + tex / 3, 214 + rake + tex / 3, 162 + rake / 2 + tex / 3);
        case SURF_CARTPATH: return col_rgb(172 + tex / 2, 172 + tex / 2, 164 + tex / 2);
        case SURF_BRIDGE:   return col_rgb(142 + tex / 2, 98 + tex / 2, 58 + tex / 3);
        default:            return col_rgb(52 + tex / 2, 120 + tex / 2, 44 + tex / 2);
    }
}

typedef struct {
    int32_t sx, sy;
    int32_t u, v;
    int32_t shade;
} TriV;

static inline int32_t edge_fn(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t px, int32_t py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

/* Smooth 2D value noise in [-1..+1] for organic Augusta kidney-bunker & lakeshore lobes */
static inline float organic_noise2f(float x, float y) {
    int32_t ix = (int32_t)floorf(x);
    int32_t iy = (int32_t)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);
    float n00 = ((float)(hash2d(ix,     iy)     & 1023u) / 511.5f) - 1.0f;
    float n10 = ((float)(hash2d(ix + 1, iy)     & 1023u) / 511.5f) - 1.0f;
    float n01 = ((float)(hash2d(ix,     iy + 1) & 1023u) / 511.5f) - 1.0f;
    float n11 = ((float)(hash2d(ix + 1, iy + 1) & 1023u) / 511.5f) - 1.0f;
    float nx0 = n00 + (n10 - n00) * ux;
    float nx1 = n01 + (n11 - n01) * ux;
    return nx0 + (nx1 - nx0) * uy;
}

static inline SurfaceType grid_surf_clamped(const GolfState *gs, int32_t gw, int32_t gh, int32_t x, int32_t y) {
    if (x < 0 || x >= gw || y < 0 || y >= gh) return SURF_WATER;
    return (SurfaceType)gs->grid[x][y].surface;
}

/* Radial smooth cubic kernel density over 3x3 tile neighborhood for organic curved SimGolf splines! */
static float eval_surf_density(const GolfState *gs, int32_t gw, int32_t gh,
                               int32_t gx, int32_t gy, float fx, float fy,
                               SurfaceType target, bool include_green_in_fw,
                               float *out_gx_grad, float *out_gy_grad) {
    float sum = 0.0f, wsum = 0.0f, dx_sum = 0.0f, dy_sum = 0.0f;
    const float inv_r = 1.0f / 1.36f;
    for (int oy = -1; oy <= 1; ++oy) {
        int32_t ny = gy + oy;
        float cy = (float)ny + 0.5f;
        float dy = (fy - cy) * inv_r;
        for (int ox = -1; ox <= 1; ++ox) {
            int32_t nx = gx + ox;
            float cx = (float)nx + 0.5f;
            float dx = (fx - cx) * inv_r;
            float r2 = dx * dx + dy * dy;
            if (r2 >= 1.0f) continue;
            float t = 1.0f - r2;
            float w = t * t;
            SurfaceType s = grid_surf_clamped(gs, gw, gh, nx, ny);
            bool match = (s == target) ||
                         (include_green_in_fw && (s == SURF_GREEN || s == SURF_TEE)) ||
                         (target == SURF_WATER && s == SURF_BRIDGE);
            wsum += w;
            if (match) {
                sum += w;
                /* Derivative of (1 - r^2)^2 wrt fx, fy is -4*(1-r^2)*d * inv_r^2 */
                dx_sum += -4.0f * t * dx * inv_r;
                dy_sum += -4.0f * t * dy * inv_r;
            }
        }
    }
    if (out_gx_grad) *out_gx_grad = (wsum > 1e-4f) ? (dx_sum / wsum) : 0.0f;
    if (out_gy_grad) *out_gy_grad = (wsum > 1e-4f) ? (dy_sum / wsum) : 0.0f;
    return (wsum > 1e-4f) ? (sum / wsum) : 0.0f;
}

/* Distance to continuous winding cartpath capsule segments (connects cardinal + diagonal path tiles!) */
static float eval_cartpath_dist(const GolfState *gs, int32_t gw, int32_t gh,
                                int32_t gx, int32_t gy, float fx, float fy) {
    float best_d2 = 99.0f;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            int32_t ax = gx + ox, ay = gy + oy;
            SurfaceType sa = grid_surf_clamped(gs, gw, gh, ax, ay);
            if (sa != SURF_CARTPATH && sa != SURF_BRIDGE) continue;
            float p0x = (float)ax + 0.5f, p0y = (float)ay + 0.5f;
            float d0 = (fx - p0x) * (fx - p0x) + (fy - p0y) * (fy - p0y);
            if (d0 < best_d2) best_d2 = d0;
            static const int ndir[4][2] = { {1, 0}, {0, 1}, {1, 1}, {1, -1} };
            for (int k = 0; k < 4; ++k) {
                int32_t bx = ax + ndir[k][0], by = ay + ndir[k][1];
                SurfaceType sb = grid_surf_clamped(gs, gw, gh, bx, by);
                if (sb != SURF_CARTPATH && sb != SURF_BRIDGE) continue;
                /* Skip diagonal shortcut if an orthogonal cartpath corner already bridges them */
                if (k >= 2) {
                    SurfaceType c1 = grid_surf_clamped(gs, gw, gh, ax + ndir[k][0], ay);
                    SurfaceType c2 = grid_surf_clamped(gs, gw, gh, ax, ay + ndir[k][1]);
                    if (c1 == SURF_CARTPATH || c2 == SURF_CARTPATH) continue;
                }
                float p1x = (float)bx + 0.5f, p1y = (float)by + 0.5f;
                float vx = p1x - p0x, vy = p1y - p0y;
                float t = ((fx - p0x) * vx + (fy - p0y) * vy) / (vx * vx + vy * vy);
                if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
                float qx = p0x + vx * t, qy = p0y + vy * t;
                float d2 = (fx - qx) * (fx - qx) + (fy - qy) * (fy - qy);
                if (d2 < best_d2) best_d2 = d2;
            }
        }
    }
    return (best_d2 < 90.0f) ? sqrtf(best_d2) : 99.0f;
}

static uint32_t eval_curved_simgolf_pixel(const GolfState *gs, int32_t gw, int32_t gh,
                                          int32_t gx, int32_t gy, SurfaceType tile_surf,
                                          int32_t u, int32_t v) {
    if (tile_surf == SURF_BRIDGE) {
        return sample_surface_color(gs->theme, SURF_BRIDGE, gx, gy, u, v);
    }

    float fx = (float)gx + ((float)u + 0.5f) * (1.0f / 256.0f);
    float fy = (float)gy + ((float)v + 0.5f) * (1.0f / 256.0f);

    /* Fast path: if entire 3x3 neighborhood has identical surface (and isn't cartpath), skip SDF! */
    bool uniform_3x3 = (tile_surf != SURF_CARTPATH);
    for (int oy = -1; oy <= 1 && uniform_3x3; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            if (grid_surf_clamped(gs, gw, gh, gx + ox, gy + oy) != tile_surf) {
                uniform_3x3 = false;
                break;
            }
        }
    }
    if (uniform_3x3) {
        return sample_surface_color(gs->theme, tile_surf, gx, gy, u, v);
    }

    /* Organic shoreline & bunker kidney lobe perturbation */
    float lobe = organic_noise2f(fx * 2.35f + 11.3f, fy * 2.35f + 7.1f) * 0.075f +
                 organic_noise2f(fx * 5.10f + 3.7f,  fy * 5.10f + 19.4f) * 0.032f;

    /* 1. Curved Natural Lakeshores & Creeks */
    float wg_x = 0.0f, wg_y = 0.0f;
    float d_water = eval_surf_density(gs, gw, gh, gx, gy, fx, fy, SURF_WATER, false, &wg_x, &wg_y) + lobe * 0.65f - 0.48f;
    if (d_water >= 0.0f) {
        uint32_t wcol = sample_surface_color(gs->theme, SURF_WATER, gx, gy, u, v);
        if (d_water < 0.045f) {
            /* Crisp stone/foam water edge */
            uint32_t foam = (gs->theme == THEME_VALKENVANIA) ? col_rgb(92, 118, 138) : col_rgb(226, 244, 252);
            return blend_rgb(wcol, foam, (int32_t)((0.045f - d_water) * (165.0f / 0.045f)));
        } else if (d_water < 0.16f) {
            uint32_t shl = (gs->theme == THEME_VALKENVANIA) ? col_rgb(34, 68, 106) : col_rgb(76, 186, 212);
            return blend_rgb(wcol, shl, (int32_t)((0.16f - d_water) * (115.0f / 0.115f)));
        }
        return shade_256(wcol, 242); /* Rich deep water offshore */
    }

    /* Base turf layer: Rough -> Curved First-Cut Fairway -> Curved Frog-Hair Putting Green -> Tee Box */
    uint32_t col = sample_surface_color(gs->theme, SURF_ROUGH, gx, gy, u, v);

    /* Subtle wet bank stone rim right along water's edge */
    if (d_water > -0.045f) {
        uint32_t bank = (gs->theme == THEME_LA_PLAYA) ? col_rgb(154, 132, 98) :
                        (gs->theme == THEME_VALKENVANIA ? col_rgb(58, 62, 66) : col_rgb(108, 104, 88));
        col = blend_rgb(col, bank, (int32_t)((0.045f + d_water) * (180.0f / 0.045f)));
    }

    float d_fw = eval_surf_density(gs, gw, gh, gx, gy, fx, fy, SURF_FAIRWAY, true, NULL, NULL) + lobe * 0.20f - 0.45f;
    if (d_fw > -0.10f) {
        uint32_t collar = (gs->theme == THEME_VALKENVANIA) ? col_rgb(48, 92, 58) :
                          (gs->theme == THEME_LA_PLAYA ? col_rgb(116, 156, 82) : col_rgb(64, 148, 50));
        if (d_fw < 0.0f) {
            col = blend_rgb(col, collar, (int32_t)((d_fw + 0.10f) * (220.0f / 0.10f)));
        } else {
            uint32_t fw_col = sample_surface_color(gs->theme, SURF_FAIRWAY, gx, gy, u, v);
            if (d_fw < 0.08f) col = blend_rgb(collar, fw_col, (int32_t)(d_fw * (256.0f / 0.08f)));
            else              col = fw_col;
        }
    }

    /* Smooth Rounded Championship Putting Greens + Frog-Hair Apron */
    float d_grn = eval_surf_density(gs, gw, gh, gx, gy, fx, fy, SURF_GREEN, false, NULL, NULL) + lobe * 0.25f - 0.44f;
    if (d_grn > -0.09f) {
        uint32_t apron = (gs->theme == THEME_VALKENVANIA) ? col_rgb(54, 110, 68) :
                         (gs->theme == THEME_LA_PLAYA ? col_rgb(98, 166, 78) : col_rgb(84, 184, 66));
        if (d_grn < 0.0f) {
            col = blend_rgb(col, apron, (int32_t)((d_grn + 0.09f) * (240.0f / 0.09f)));
        } else {
            uint32_t grn_col = sample_surface_color(gs->theme, SURF_GREEN, gx, gy, u, v);
            if (d_grn < 0.06f) col = blend_rgb(apron, grn_col, (int32_t)(d_grn * (256.0f / 0.06f)));
            else               col = grn_col;
        }
    }

    /* Manicured Square/Rounded Tee Box Deck */
    if (tile_surf == SURF_TEE) {
        float tx = fabsf(((float)u - 127.5f) * (1.0f / 128.0f));
        float ty = fabsf(((float)v - 127.5f) * (1.0f / 128.0f));
        float box_d = fmaxf(tx, ty) + 0.18f * fminf(tx, ty);
        if (box_d < 0.90f) {
            uint32_t tee_c = sample_surface_color(gs->theme, SURF_TEE, gx, gy, u, v);
            if (box_d > 0.80f) col = blend_rgb(tee_c, shade_256(tee_c, 185), (int32_t)((box_d - 0.80f) * 2000.0f));
            else               col = tee_c;
        }
    }

    /* 2. Organic Curved Augusta Kidney Sand Bunkers with Recessed 3D Clay/Sod Lip! */
    float sg_x = 0.0f, sg_y = 0.0f;
    float d_sand = eval_surf_density(gs, gw, gh, gx, gy, fx, fy, SURF_SAND, false, &sg_x, &sg_y) + lobe * 1.15f - 0.42f;
    if (d_sand > -0.055f) {
        if (d_sand < 0.0f) {
            /* Rolled dark-green turf collar rim hugging the curved bunker */
            uint32_t sod_rim = (gs->theme == THEME_VALKENVANIA) ? col_rgb(30, 52, 36) : col_rgb(44, 96, 36);
            col = blend_rgb(col, sod_rim, (int32_t)((d_sand + 0.055f) * (215.0f / 0.055f)));
        } else {
            uint32_t scol = sample_surface_color(gs->theme, SURF_SAND, gx, gy, u, v);
            /* Concentric curved sand rake contour rings inside basin! */
            int32_t crake = (((int32_t)(d_sand * 56.0f)) & 1) ? 5 : -4;
            scol = shade_256(scol, 256 + crake * 2);
            /* Sun shines from upper-left (-X, -Y): inward gradient > 0 on NW upper wall casts 3D recessed lip! */
            float sun_wall = (sg_x + sg_y) * 0.707f;
            float lip_w = (sun_wall > 0.0f) ? 0.135f : 0.055f;
            if (d_sand < lip_w) {
                float lt = d_sand / lip_w;
                if (sun_wall > 0.05f) {
                    /* Exposed carved tan clay/sod face + recessed shadow */
                    uint32_t clay_lip = (gs->theme == THEME_VALKENVANIA) ? col_rgb(56, 52, 46) : col_rgb(122, 102, 70);
                    if (lt < 0.42f) {
                        col = clay_lip;
                    } else {
                        col = shade_256(scol, 152 + (int32_t)((lt - 0.42f) * 175.0f));
                    }
                } else {
                    /* Sunlit opposite sloped sand bank */
                    col = shade_256(scol, 274 - (int32_t)(lt * 18.0f));
                }
            } else {
                col = scol;
            }
        }
    }

    /* 3. Continuous Serpentine Ribbon Cartpaths with Crisp Stone Curbing */
    float cp_d = eval_cartpath_dist(gs, gw, gh, gx, gy, fx, fy);
    if (cp_d < 0.34f) {
        uint32_t pcol = sample_surface_color(gs->theme, SURF_CARTPATH, gx, gy, u, v);
        if (cp_d > 0.285f) {
            /* Anti-aliased stone curb edge */
            uint32_t curb = shade_256(pcol, 172);
            int32_t t_curb = (int32_t)((0.34f - cp_d) * (256.0f / 0.055f));
            col = blend_rgb(col, curb, t_curb);
        } else if (cp_d > 0.245f) {
            col = shade_256(pcol, 224);
        } else {
            col = pcol;
        }
    }

    return col;
}

static void raster_chunk_tri(const GolfState *gs, int32_t gw, int32_t gh,
                             int32_t gx, int32_t gy, SurfaceType surf,
                             TriV v0, TriV v1, TriV v2) {
    int32_t area = edge_fn(v0.sx, v0.sy, v1.sx, v1.sy, v2.sx, v2.sy);
    if (area == 0) return;
    if (area < 0) { TriV tmp = v1; v1 = v2; v2 = tmp; area = -area; }

    int32_t minx = v0.sx; if (v1.sx < minx) minx = v1.sx; if (v2.sx < minx) minx = v2.sx;
    int32_t maxx = v0.sx; if (v1.sx > maxx) maxx = v1.sx; if (v2.sx > maxx) maxx = v2.sx;
    int32_t miny = v0.sy; if (v1.sy < miny) miny = v1.sy; if (v2.sy < miny) miny = v2.sy;
    int32_t maxy = v0.sy; if (v1.sy > maxy) maxy = v1.sy; if (v2.sy > maxy) maxy = v2.sy;
    if (minx < 0) minx = 0; if (maxx >= CHUNK_TEX_W) maxx = CHUNK_TEX_W - 1;
    if (miny < 0) miny = 0; if (maxy >= CHUNK_TEX_H) maxy = CHUNK_TEX_H - 1;

    int32_t inv_w = (1 << 16) / area;
    int32_t du0 = v1.u - v0.u, du1 = v2.u - v0.u;
    int32_t dv0 = v1.v - v0.v, dv1 = v2.v - v0.v;
    int32_t ds0 = v1.shade - v0.shade, ds1 = v2.shade - v0.shade;

    for (int32_t py = miny; py <= maxy; ++py) {
        uint32_t *row = &s_chunk_px[py * CHUNK_TEX_W];
        for (int32_t px = minx; px <= maxx; ++px) {
            int32_t w0 = edge_fn(v1.sx, v1.sy, v2.sx, v2.sy, px, py);
            int32_t w1 = edge_fn(v2.sx, v2.sy, v0.sx, v0.sy, px, py);
            int32_t w2 = edge_fn(v0.sx, v0.sy, v1.sx, v1.sy, px, py);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;

            int32_t b1 = (w1 * inv_w) >> 8;
            int32_t b2 = (w2 * inv_w) >> 8;
            int32_t u = v0.u + ((b1 * du0 + b2 * du1) >> 8);
            int32_t v = v0.v + ((b1 * dv0 + b2 * dv1) >> 8);
            int32_t sh = v0.shade + ((b1 * ds0 + b2 * ds1) >> 8);
            if (u < 0) u = 0; else if (u > 255) u = 255;
            if (v < 0) v = 0; else if (v > 255) v = 255;

            uint32_t col = eval_curved_simgolf_pixel(gs, gw, gh, gx, gy, surf, u, v);
            row[px] = shade_256(col, sh);
        }
    }
}

static void bake_chunk(SDL_Renderer *renderer, const GolfState *gs, int32_t cx, int32_t cy) {
    memset(s_chunk_px, 0, (size_t)CHUNK_TEX_W * CHUNK_TEX_H * sizeof(uint32_t));
    int32_t gw = cur_gw(gs), gh = cur_gh(gs);
    int32_t x_start = cx * CHUNK_SIZE;
    int32_t y_start = cy * CHUNK_SIZE;
    int32_t x_end = x_start + CHUNK_SIZE; if (x_end > gw) x_end = gw;
    int32_t y_end = y_start + CHUNK_SIZE; if (y_end > gh) y_end = gh;

    for (int32_t y = y_start; y < y_end; ++y) {
        for (int32_t x = x_start; x < x_end; ++x) {
            const GolfTile *tile = &gs->grid[x][y];
            int32_t t_elev = tile->elevation;
            if (t_elev > MAX_ELEVATION_TIER) t_elev = MAX_ELEVATION_TIER;
            int32_t lx = x - x_start;
            int32_t ly = y - y_start;
            int32_t base_sx = (lx - ly) * TILE_HALF_W + CHUNK_OX - TILE_HALF_W;
            int32_t base_sy = (lx + ly) * TILE_HALF_H + CHUNK_OY;

            int32_t ch[4], cs[4];
            int32_t cvx[4] = { x, x + 1, x + 1, x };
            int32_t cvy[4] = { y, y, y + 1, y + 1 };
            for (int c = 0; c < 4; ++c) {
                int32_t vx = cvx[c], vy = cvy[c];
                if (t_elev == 0) { ch[c] = 0; cs[c] = 256; continue; }
                int32_t sum = t_elev * HEIGHT_STEP_PX, cnt = 1;
                for (int oy = -1; oy <= 0; ++oy) {
                    for (int ox = -1; ox <= 0; ++ox) {
                        int32_t nx = vx + ox, ny = vy + oy;
                        if (nx == x && ny == y) continue;
                        if (nx >= 0 && nx < gw && ny >= 0 && ny < gh) {
                            int32_t ne = gs->grid[nx][ny].elevation;
                            if (ne > MAX_ELEVATION_TIER) ne = MAX_ELEVATION_TIER;
                            if (abs(ne - t_elev) <= 1) { sum += ne * HEIGHT_STEP_PX; cnt++; }
                        }
                    }
                }
                ch[c] = sum / cnt;
                int32_t e_nw = (vx > 0 && vy > 0) ? gs->grid[vx - 1][vy - 1].elevation : t_elev;
                int32_t e_se = (vx < gw && vy < gh) ? gs->grid[vx][vy].elevation : t_elev;
                int32_t e_ne = (vx < gw && vy > 0) ? gs->grid[vx][vy - 1].elevation : t_elev;
                int32_t e_sw = (vx > 0 && vy < gh) ? gs->grid[vx - 1][vy].elevation : t_elev;
                int32_t l = 256 + (e_se - e_nw) * 16 + (e_ne - e_sw) * 8;
                if (l < 204) l = 204; if (l > 304) l = 304;
                cs[c] = l;
            }

            /* 2x-HD Cliff Skirt Walls */
            int32_t sw_elev = (y < gh - 1) ? gs->grid[x][y + 1].elevation : 0;
            if (t_elev - sw_elev >= 2) {
                int drop = (t_elev - sw_elev) * HEIGHT_STEP_PX;
                int sy0 = base_sy - t_elev * HEIGHT_STEP_PX;
                for (int dy = 0; dy < drop; ++dy) {
                    int strata = ((dy / 6) & 1) ? -14 : 12;
                    for (int dx = 0; dx < TILE_HALF_W; ++dx) {
                        int px = base_sx + dx;
                        int py = sy0 + TILE_HALF_H + (dx / 2) + dy;
                        if (px >= 0 && px < CHUNK_TEX_W && py >= 0 && py < CHUNK_TEX_H) {
                            int gr = (int)(hash2d(px, py) & 15) - 7;
                            s_chunk_px[py * CHUNK_TEX_W + px] = (gs->theme == THEME_LA_PLAYA)
                                ? col_rgb(168 + strata + gr, 118 + strata + gr, 76 + strata / 2)
                                : col_rgb(104 + strata + gr, 96 + strata + gr, 82 + strata / 2);
                        }
                    }
                }
            }
            int32_t se_elev = (x < gw - 1) ? gs->grid[x + 1][y].elevation : 0;
            if (t_elev - se_elev >= 2) {
                int drop = (t_elev - se_elev) * HEIGHT_STEP_PX;
                int sy0 = base_sy - t_elev * HEIGHT_STEP_PX;
                for (int dy = 0; dy < drop; ++dy) {
                    int strata = ((dy / 6) & 1) ? -10 : 8;
                    for (int dx = 0; dx < TILE_HALF_W; ++dx) {
                        int px = base_sx + TILE_HALF_W + dx;
                        int py = sy0 + (TILE_H - 1) - (dx / 2) + dy;
                        if (px >= 0 && px < CHUNK_TEX_W && py >= 0 && py < CHUNK_TEX_H) {
                            int gr = (int)(hash2d(px, py) & 15) - 7;
                            s_chunk_px[py * CHUNK_TEX_W + px] = (gs->theme == THEME_LA_PLAYA)
                                ? col_rgb(138 + strata + gr, 94 + strata + gr, 60 + strata / 2)
                                : col_rgb(80 + strata + gr, 74 + strata + gr, 64 + strata / 2);
                        }
                    }
                }
            }

            TriV vN = { base_sx + TILE_HALF_W, base_sy - ch[0],              0,   0,   cs[0] };
            TriV vE = { base_sx + TILE_W,      base_sy + TILE_HALF_H - ch[1], 255, 0,   cs[1] };
            TriV vS = { base_sx + TILE_HALF_W, base_sy + TILE_H - ch[2],      255, 255, cs[2] };
            TriV vW = { base_sx,               base_sy + TILE_HALF_H - ch[3], 0,   255, cs[3] };
            SurfaceType surf = (SurfaceType)tile->surface;
            raster_chunk_tri(gs, gw, gh, x, y, surf, vN, vE, vS);
            raster_chunk_tri(gs, gw, gh, x, y, surf, vN, vS, vW);

            /* Tee Markers & Cup Hole */
            int32_t mid_x = (vN.sx + vS.sx) / 2;
            int32_t mid_y = (vN.sy + vS.sy) / 2;
            int32_t n_h = (gs->hole_count > 1) ? gs->hole_count : 1;
            for (int32_t h = 0; h < n_h; ++h) {
                int32_t tgx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
                int32_t tgy = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
                int32_t pgx = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
                int32_t pgy = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
                if (x == tgx && y == tgy) {
                    for (int dy = -4; dy <= 4; ++dy)
                        for (int dx = -4; dx <= 4; ++dx)
                            if (dx * dx + dy * dy <= 16) {
                                int px1 = mid_x - 24 + dx, px2 = mid_x + 24 + dx, py = mid_y + dy;
                                if (py >= 0 && py < CHUNK_TEX_H) {
                                    if (px1 >= 0 && px1 < CHUNK_TEX_W) s_chunk_px[py * CHUNK_TEX_W + px1] = col_rgb(248, 248, 252);
                                    if (px2 >= 0 && px2 < CHUNK_TEX_W) s_chunk_px[py * CHUNK_TEX_W + px2] = col_rgb(248, 248, 252);
                                }
                            }
                }
                if (x == pgx && y == pgy) {
                    for (int dy = -4; dy <= 4; ++dy)
                        for (int dx = -6; dx <= 6; ++dx)
                            if (dx * dx * 2 + dy * dy * 5 <= 64) {
                                int px = mid_x + dx, py = mid_y + dy;
                                if (px >= 0 && px < CHUNK_TEX_W && py >= 0 && py < CHUNK_TEX_H)
                                    s_chunk_px[py * CHUNK_TEX_W + px] = (dy <= -3) ? col_rgb(242, 246, 250) : col_rgb(16, 22, 18);
                            }
                }
            }
        }
    }

    TerrainChunk *tc = &s_chunks[cx][cy];
    if (!tc->tex) {
        tc->tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STATIC, CHUNK_TEX_W, CHUNK_TEX_H);
        if (tc->tex) SDL_SetTextureBlendMode(tc->tex, SDL_BLENDMODE_BLEND);
    }
    if (tc->tex) {
        SDL_UpdateTexture(tc->tex, NULL, s_chunk_px, CHUNK_TEX_W * 4);
    }
    tc->theme = gs->theme;
    tc->rev = gs->terrain_rev;
    tc->valid = true;
}

/* ========================================================================= */
/* DRAWING HELPERS (GLASS PANELS, SPRITES, SPEECH BUBBLES, SHADOWS)          */
/* ========================================================================= */
static void fill_rect(SDL_Renderer *r, int x, int y, int w, int h, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
    SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderFillRect(r, &rc);
}

static void draw_rect_border(SDL_Renderer *r, int x, int y, int w, int h, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
    SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
    SDL_Rect rc = { x, y, w, h };
    SDL_RenderDrawRect(r, &rc);
}

static void draw_glass_panel(SDL_Renderer *r, int x, int y, int w, int h, Uint8 alpha, bool gold_top) {
    /* Soft drop shadow */
    fill_rect(r, x + 3, y + 4, w, h, 4, 8, 14, (Uint8)(alpha / 2));
    /* Frosted obsidian navy body */
    fill_rect(r, x, y, w, h, 14, 24, 38, alpha);
    /* Top gloss gradient strip */
    fill_rect(r, x + 1, y + 1, w - 2, h / 3, 28, 48, 74, (Uint8)(alpha / 4));
    /* Crisp outer bevel border */
    draw_rect_border(r, x, y, w, h, 96, 130, 168, 185);
    if (gold_top) {
        fill_rect(r, x + 1, y + 1, w - 2, 3, 232, 194, 88, 240);
    } else {
        fill_rect(r, x + 1, y + 1, w - 2, 1, 180, 210, 240, 120);
    }
}

static void draw_pill_button(SDL_Renderer *r, int x, int y, int w, int h, const char *label,
                             bool active, bool hovered, Uint8 ar, Uint8 ag, Uint8 ab) {
    Uint8 br = active ? ar : (hovered ? 46 : 24);
    Uint8 bg = active ? ag : (hovered ? 68 : 38);
    Uint8 bb = active ? ab : (hovered ? 96 : 58);
    fill_rect(r, x, y, w, h, br, bg, bb, active ? 245 : 225);
    fill_rect(r, x + 1, y + 1, w - 2, h / 2 - 1, 255, 255, 255, hovered ? 38 : 22);
    if (active || hovered) {
        draw_rect_border(r, x, y, w, h, 248, 218, 112, 245);
    } else {
        draw_rect_border(r, x, y, w, h, 96, 126, 160, 190);
    }
    int32_t tw = 0, th = 0;
    ui_font_measure(UI_FONT_SM, label, &tw, &th);
    ui_font_draw(r, UI_FONT_SM, x + (w - tw) / 2, y + (h - th) / 2 - 1, label,
                 250, 252, 255, 255, true);
}

static void draw_sprite_dir_ex(const GpuRenderContext *rc, SimSpriteId id, int dir4,
                               float foot_sx, float foot_sy, float scale, bool cast_shadow,
                               float tilt_deg, float shadow_pulse) {
    if (id < 0 || id >= SIM_SPR_COUNT) return;
    int32_t sw = 0, sh = 0, sax = 0, say = 0;
    SDL_Texture *tex = gpu_get_sprite_texture_dir(rc->renderer, id, dir4 & 3, &sw, &sh, &sax, &say);
    if (!tex || sw <= 0 || sh <= 0) return;
    float dw = (float)sw * scale;
    float dh = (float)sh * scale;
    float dx = foot_sx - (float)sax * scale;
    float dy = foot_sy - (float)say * scale;

    if (dx + dw < -16 || dy + dh < -16 || dx > (float)rc->width + 16 || dy > (float)rc->height + 16) return;

    if (cast_shadow && s_shadow_tex) {
        float sp = (shadow_pulse > 0.2f) ? shadow_pulse : 1.0f;
        float sh_w = ((sw <= 96) ? (dw * 0.68f) : (dw * 0.90f)) * sp;
        float sh_h = ((sw <= 96) ? (dw * 0.30f) : (dw * 0.34f)) * sp;
        float sh_x = foot_sx + ((sw <= 96) ? 4.0f * scale : dw * 0.14f) - sh_w * 0.5f;
        float sh_y = foot_sy - sh_h * 0.55f;
        SDL_SetTextureAlphaMod(s_shadow_tex, 128);
        SDL_Rect sdst = { (int)lroundf(sh_x), (int)lroundf(sh_y), (int)lroundf(sh_w), (int)lroundf(sh_h) };
        SDL_RenderCopy(rc->renderer, s_shadow_tex, NULL, &sdst);
    }

    SDL_Rect dst = { (int)lroundf(dx), (int)lroundf(dy), (int)lroundf(dw), (int)lroundf(dh) };
    if (fabsf(tilt_deg) > 0.05f) {
        SDL_Point piv = { (int)lroundf((float)sax * scale), (int)lroundf((float)say * scale) };
        SDL_RenderCopyEx(rc->renderer, tex, NULL, &dst, (double)tilt_deg, &piv, SDL_FLIP_NONE);
    } else {
        SDL_RenderCopy(rc->renderer, tex, NULL, &dst);
    }
}

static void draw_sprite_dir(const GpuRenderContext *rc, SimSpriteId id, int dir4,
                            float foot_sx, float foot_sy, float scale, bool cast_shadow) {
    draw_sprite_dir_ex(rc, id, dir4, foot_sx, foot_sy, scale, cast_shadow, 0.0f, 1.0f);
}

static void draw_animated_person_hd(const GpuRenderContext *rc, CharAnimEntityKind kind, int ent_idx,
                                    SimSpriteId sid, int dir4,
                                    float world_x, float world_y,
                                    float foot_sx, float foot_sy, float scale,
                                    bool is_walking, bool allow_quirks) {
    CharAnimPose pose = char_anim_update_entity(kind, ent_idx, rc->tick_count, world_x, world_y, is_walking, allow_quirks);
    if (pose.mode == CHAR_ANIM_IDLE) {
        draw_sprite_dir_ex(rc, sid, dir4, foot_sx, foot_sy, scale, true, 0.0f, 1.0f);
        return;
    }
    int fw = 0, fh = 0, ax = 0, ay = 0, nframes = 0;
    SDL_Texture *strip = char_anim_get_sdl_strip(rc->renderer, sid, dir4, pose.mode, &fw, &fh, &ax, &ay, &nframes);
    if (!strip || fw <= 0 || fh <= 0 || nframes <= 0) {
        draw_sprite_dir_ex(rc, sid, dir4, foot_sx, foot_sy, scale, true, 0.0f, 1.0f);
        return;
    }
    float dw = (float)fw * scale;
    float dh = (float)fh * scale;
    float dx = foot_sx - (float)ax * scale;
    float dy = foot_sy - (float)ay * scale - pose.foot_lift_px * scale;
    if (dx + dw < -16 || dy + dh < -16 || dx > (float)rc->width + 16 || dy > (float)rc->height + 16) return;

    if (s_shadow_tex) {
        float sh_w = dw * 0.56f * pose.shadow_scale;
        float sh_h = dw * 0.24f * pose.shadow_scale;
        SDL_SetTextureAlphaMod(s_shadow_tex, 128);
        SDL_Rect sdst = { (int)lroundf(foot_sx + 4.0f * scale - sh_w * 0.5f),
                          (int)lroundf(foot_sy - sh_h * 0.55f),
                          (int)lroundf(sh_w), (int)lroundf(sh_h) };
        SDL_RenderCopy(rc->renderer, s_shadow_tex, NULL, &sdst);
    }
    int fidx = (pose.frame_idx >= 0 && pose.frame_idx < nframes) ? pose.frame_idx : 0;
    SDL_Rect src = { fidx * fw, 0, fw, fh };
    SDL_Rect dst = { (int)lroundf(dx), (int)lroundf(dy), (int)lroundf(dw), (int)lroundf(dh) };
    SDL_RenderCopy(rc->renderer, strip, &src, &dst);
}

static void draw_fountain_plumes_hd(const GpuRenderContext *rc, float fx, float fy, float z, uint32_t seed) {
    float t = (float)rc->tick_count * 0.095f + (float)(seed & 31u) * 0.37f;
    float base_y = fy - 36.0f * z;
    /* Concentric shimmering water basin rings */
    for (int r_i = 0; r_i < 2; ++r_i) {
        float ph = fmodf(t * 0.45f + (float)r_i * 0.5f, 1.0f);
        int rw = (int)((14.0f + ph * 26.0f) * z);
        int rh = (int)((6.0f + ph * 11.0f) * z);
        Uint8 ra = (Uint8)((1.0f - ph) * 145.0f);
        draw_rect_border(rc->renderer, (int)fx - rw, (int)(fy - 20.0f * z) - rh, rw * 2, rh * 2, 206, 244, 255, ra);
    }
    /* Soft mist halo */
    if (s_glow_tex) {
        SDL_SetTextureColorMod(s_glow_tex, 210, 245, 255);
        SDL_SetTextureAlphaMod(s_glow_tex, (Uint8)(44 + (int)(sinf(t * 1.4f) * 14.0f)));
        int msz = (int)(66.0f * z);
        SDL_Rect md = { (int)fx - msz / 2, (int)(base_y - 20.0f * z) - msz / 2, msz, msz };
        SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &md);
    }
    /* Central spire jet + 4 parabolic side droplet arcs */
    int spire_h = (int)((32.0f + sinf(t * 2.3f) * 6.5f) * z);
    fill_rect(rc->renderer, (int)fx - (int)fmaxf(1.0f, 2.5f * z), (int)base_y - spire_h,
              (int)fmaxf(2.0f, 5.0f * z), spire_h, 232, 250, 255, 215);
    for (int j = 0; j < 10; ++j) {
        float u = fmodf((float)j * 0.10f + t * 0.18f, 1.0f);
        float dir = (j & 1) ? 1.0f : -1.0f;
        float tier = (j < 6) ? 1.0f : 0.62f;
        float dx = dir * u * 24.0f * tier * z;
        float dy = -(u * (1.0f - u) * 4.0f * 34.0f * tier - u * 10.0f) * z;
        int dsz = (int)fmaxf(2.0f, 3.0f * z);
        Uint8 da = (Uint8)(230.0f * (1.0f - u * 0.55f));
        fill_rect(rc->renderer, (int)(fx + dx) - dsz / 2, (int)(base_y + dy) - dsz / 2, dsz, dsz, 244, 252, 255, da);
    }
}

static void draw_speech_bubble_hd(const GpuRenderContext *rc, float cx, float top_y, const char *msg, Uint8 tr, Uint8 tg, Uint8 tb) {
    if (!msg || !msg[0]) return;
    int32_t tw = 0, th = 0;
    ui_font_measure(UI_FONT_SM, msg, &tw, &th);
    int w = tw + 20, h = 26;
    int x = (int)cx - w / 2;
    int y = (int)top_y - h;
    if (x < 8) x = 8;
    if (x + w > rc->width - 8) x = rc->width - 8 - w;
    if (y < 64) y = 64;
    fill_rect(rc->renderer, x + 2, y + 3, w, h, 0, 0, 0, 110);
    fill_rect(rc->renderer, x, y, w, h, 18, 28, 42, 232);
    draw_rect_border(rc->renderer, x, y, w, h, 230, 198, 102, 220);
    fill_rect(rc->renderer, (int)cx - 3, y + h, 6, 4, 18, 28, 42, 228);
    ui_font_draw(rc->renderer, UI_FONT_SM, x + 10, y + 3, msg, tr, tg, tb, 255, true);
}

static void draw_mood_badge_hd(SDL_Renderer *r, float cx, float cy, int32_t mood) {
    Uint8 cr = 248, cg = 216, cb = 62;
    if (mood < 35) { cr = 232; cg = 72; cb = 64; }
    else if (mood < 52) { cr = 112; cg = 186; cb = 244; }
    int ix = (int)cx, iy = (int)cy;
    fill_rect(r, ix - 6, iy - 6, 12, 12, 14, 20, 28, 240);
    fill_rect(r, ix - 5, iy - 5, 10, 10, cr, cg, cb, 255);
    fill_rect(r, ix - 3, iy - 2, 2, 2, 24, 24, 24, 255);
    fill_rect(r, ix + 1, iy - 2, 2, 2, 24, 24, 24, 255);
    fill_rect(r, ix - 2, iy + (mood >= 52 ? 2 : 1), 4, 2, 24, 24, 24, 255);
}

static void draw_flagstick(const GpuRenderContext *rc, float fx, float fy, bool active_hole, int hole_num) {
    float z = rc->zoom;
    int ph = (int)lroundf((active_hole ? 68.0f : 54.0f) * z);
    if (ph < 18) ph = 18;
    int ix = (int)fx, iy = (int)fy;
    fill_rect(rc->renderer, ix - 1, iy - ph, 3, ph, 242, 244, 248, 255);
    int wave = (int)((rc->tick_count / 7) % 4);
    int fw = (int)lroundf((active_hole ? 30.0f : 22.0f) * z) + wave;
    int fh = (int)lroundf((active_hole ? 18.0f : 13.0f) * z);
    if (fw < 8) fw = 8; if (fh < 6) fh = 6;
    if (active_hole) fill_rect(rc->renderer, ix + 2, iy - ph + 2, fw, fh, 232, 46, 44, 255);
    else             fill_rect(rc->renderer, ix + 2, iy - ph + 2, fw, fh, 242, 198, 56, 235);
    if (hole_num > 0 && z >= 0.45f) {
        char nb[16];
        snprintf(nb, sizeof(nb), "%d", hole_num % 100);
        ui_font_draw(rc->renderer, UI_FONT_SM, ix + 5, iy - ph, nb, 255, 255, 255, 255, true);
    }
}

/* ========================================================================= */
/* WORLD PASS: TILED BACKDROP + CHUNKS + DEPTH-SORTED 2x-HD ENTITIES         */
/* ========================================================================= */
typedef enum {
    GD_CLUBHOUSE, GD_BRIDGE, GD_FEATURE, GD_FLAG, GD_SPEC, GD_CADDY,
    GD_GOLFER, GD_RIVAL, GD_BALL, GD_BEV, GD_CARL, GD_SHACK_KID,
    GD_FESTIVAL_GOER, GD_BURNING_MAN, GD_GOPHER, GD_GOPHER_HOLE, GD_RANGER,
    GD_SIM_GUEST, GD_SIM_STAFF, GD_SIM_CART
} GpuDrawType;

typedef struct {
    int32_t sort_key;
    GpuDrawType type;
    int32_t gx, gy, data;
    float fx, fy;
} GpuDrawItem;

#define MAX_GDRAW 8192
static GpuDrawItem s_gdraw[MAX_GDRAW];
static int s_gdraw_cnt = 0;

static int cmp_gdraw(const void *a, const void *b) {
    const GpuDrawItem *da = (const GpuDrawItem *)a;
    const GpuDrawItem *db = (const GpuDrawItem *)b;
    return (da->sort_key < db->sort_key) ? -1 : ((da->sort_key > db->sort_key) ? 1 : 0);
}

SimSpriteId gpu_feature_to_sprite(FeatureType feat, uint8_t variant, CourseTheme theme) {
    int v = (int)variant & (SIM_SPR_VARIANTS - 1);
    switch (feat) {
        case FEAT_CLUBHOUSE:      return (theme == THEME_VALKENVANIA) ? SIM_SPR_CASTLE : SIM_SPR_CLUBHOUSE;
        case FEAT_FOUNTAIN:       return (SimSpriteId)(SIM_SPR_FOUNTAIN_0 + v);
        case FEAT_SNACK_SHACK:    return SIM_SPR_SNACK_SHACK;
        case FEAT_LIGHTHOUSE:     return SIM_SPR_LIGHTHOUSE;
        case FEAT_TV_TOWER:       return SIM_SPR_TV_TOWER;
        case FEAT_CADDY_SHACK:    return SIM_SPR_CADDY_SHACK;
        case FEAT_PRO_SHOP:       return SIM_SPR_PRO_SHOP;
        case FEAT_DRIVING_RANGE:  return SIM_SPR_DRIVING_RANGE;
        case FEAT_RESORT_HOTEL:   return SIM_SPR_RESORT_HOTEL;
        case FEAT_TENNIS_COURT:   return SIM_SPR_TENNIS_COURT;
        case FEAT_MARINA:         return SIM_SPR_MARINA;
        case FEAT_POOL_CABANA:    return SIM_SPR_POOL_CABANA;
        case FEAT_WINDMILL:       return SIM_SPR_WINDMILL;
        case FEAT_GAZEBO:         return SIM_SPR_GAZEBO;
        case FEAT_CHAMP_STATUE:   return SIM_SPR_CHAMP_STATUE;
        case FEAT_CHAPEL:         return SIM_SPR_CHAPEL;
        case FEAT_STONEHENGE:     return SIM_SPR_STONEHENGE;
        case FEAT_COVERED_BRIDGE: return SIM_SPR_COVERED_BRIDGE;
        case FEAT_CLOCK_TOWER:    return SIM_SPR_CLOCK_TOWER;
        case FEAT_HELIPAD:        return SIM_SPR_HELIPAD;
        case FEAT_GRANDSTAND:     return SIM_SPR_GRANDSTAND;
        case FEAT_WEEDS:          return SIM_SPR_WEEDS;
        case FEAT_BALL_WASHER:    return SIM_SPR_BALL_WASHER;
        case FEAT_FESTIVAL_TENT:  return (SimSpriteId)(SIM_SPR_FESTIVAL_TENT_0 + v);
        case FEAT_JOSHUA_TREE:    return (SimSpriteId)(SIM_SPR_JOSHUA_TREE_0 + v);
        case FEAT_CACTUS:         return (SimSpriteId)(SIM_SPR_CACTUS_0 + v);
        case FEAT_DESERT_PALM:    return (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v);
        case FEAT_DESERT_ROCK:    return (SimSpriteId)(SIM_SPR_DESERT_ROCK_0 + v);
        case FEAT_DESERT_BUSH:    return (SimSpriteId)(SIM_SPR_DESERT_BUSH_0 + v);
        case FEAT_DEAD_TREE:      return (SimSpriteId)(SIM_SPR_VALK_DEAD_TREE_0 + v);
        case FEAT_AUTUMN_TREE:    return (SimSpriteId)(SIM_SPR_VALK_AUTUMN_0 + v);
        case FEAT_TOMBSTONE:      return (SimSpriteId)(SIM_SPR_VALK_TOMBSTONE_0 + v);
        case FEAT_THORN_BUSH:     return (SimSpriteId)(SIM_SPR_VALK_BUSH_0 + v);
        case FEAT_FLOWERS:        return (SimSpriteId)(SIM_SPR_FLOWERS_0 + v);
        case FEAT_BENCH:          return (SimSpriteId)(SIM_SPR_BENCH_0 + v);
        case FEAT_CART:           return (SimSpriteId)(SIM_SPR_GOLF_CART_0 + v);
        default: break;
    }
    if (theme == THEME_LA_PLAYA) {
        if (feat == FEAT_PINE) return (SimSpriteId)(SIM_SPR_CACTUS_0 + v);
        if (feat == FEAT_OAK)  return (SimSpriteId)(SIM_SPR_JOSHUA_TREE_0 + v);
        if (feat == FEAT_PALM || feat == FEAT_FLOWERING) return (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v);
        if (feat == FEAT_BUSH) return (SimSpriteId)(SIM_SPR_DESERT_BUSH_0 + v);
        if (feat == FEAT_ROCK) return (SimSpriteId)(SIM_SPR_DESERT_ROCK_0 + v);
    } else if (theme == THEME_VALKENVANIA) {
        if (feat == FEAT_PINE) return (SimSpriteId)(SIM_SPR_VALK_DEAD_TREE_0 + v);
        if (feat == FEAT_OAK || feat == FEAT_PALM || feat == FEAT_FLOWERING) return (SimSpriteId)(SIM_SPR_VALK_AUTUMN_0 + v);
        if (feat == FEAT_BUSH) return (SimSpriteId)(SIM_SPR_VALK_BUSH_0 + v);
        if (feat == FEAT_ROCK) return (SimSpriteId)(SIM_SPR_VALK_TOMBSTONE_0 + v);
    }
    if (feat == FEAT_PINE)      return (SimSpriteId)(SIM_SPR_PINE_0 + v);
    if (feat == FEAT_OAK)       return (SimSpriteId)(SIM_SPR_OAK_0 + v);
    if (feat == FEAT_PALM)      return (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v);
    if (feat == FEAT_FLOWERING) return (SimSpriteId)(SIM_SPR_FLOWERING_0 + v);
    if (feat == FEAT_BUSH)      return (SimSpriteId)(SIM_SPR_BUSH_LUSH_0 + v);
    return (SimSpriteId)(SIM_SPR_ROCK_GRANITE_0 + v);
}

static inline SimSpriteId feature_to_sprite(CourseTheme theme, int feat, int variant) {
    return gpu_feature_to_sprite((FeatureType)feat, (uint8_t)variant, theme);
}

void gpu_render_world(GpuRenderContext *rc, const GolfState *gs) {
    int32_t gw = cur_gw(gs), gh = cur_gh(gs);
    if (s_bg_theme != gs->theme) rebuild_bg_texture(rc->renderer, gs->theme);
    if (s_last_chunk_theme != gs->theme || s_last_gw != gw || s_last_gh != gh) {
        invalidate_all_chunks();
        s_last_chunk_theme = gs->theme;
        s_last_gw = gw; s_last_gh = gh;
    }

    /* 1. Tiled Animated Backdrop */
    if (s_bg_tex) {
        int shift = (gs->theme == THEME_LA_PLAYA) ? 0 : (int)((rc->tick_count / 4) & 511);
        int ox = ((int)rc->camera_x - shift) % 512; if (ox > 0) ox -= 512;
        int oy = ((int)rc->camera_y) % 256;         if (oy > 0) oy -= 256;
        for (int y = oy; y < rc->height; y += 256) {
            for (int x = ox; x < rc->width; x += 512) {
                SDL_Rect dst = { x, y, 512, 256 };
                SDL_RenderCopy(rc->renderer, s_bg_tex, NULL, &dst);
            }
        }
    }

    /* 2. Visible 8x8 GPU Terrain Chunks */
    int32_t cx_cnt = (gw + CHUNK_SIZE - 1) / CHUNK_SIZE;
    int32_t cy_cnt = (gh + CHUNK_SIZE - 1) / CHUNK_SIZE;
    float z = rc->zoom;
    for (int32_t cy = 0; cy < cy_cnt; ++cy) {
        for (int32_t cx = 0; cx < cx_cnt; ++cx) {
            float sx0 = 0, sy0 = 0;
            gpu_grid_to_screen(rc, cx * CHUNK_SIZE, cy * CHUNK_SIZE, 0, &sx0, &sy0);
            float dx = sx0 - (float)(CHUNK_OX - TILE_HALF_W) * z;
            float dy = sy0 - (float)CHUNK_OY * z;
            float dw = (float)CHUNK_TEX_W * z;
            float dh = (float)CHUNK_TEX_H * z;
            if (dx + dw < -10 || dy + dh < -10 || dx > (float)rc->width + 10 || dy > (float)rc->height + 10) continue;

            TerrainChunk *tc = &s_chunks[cx][cy];
            bool dirty = (gs->chunk_dirty[cx][cy] != 0) && (tc->rev != gs->terrain_rev);
            if (!tc->valid || tc->theme != gs->theme || dirty) {
                bake_chunk(rc->renderer, gs, cx, cy);
            }
            if (tc->tex) {
                SDL_Rect dst = { (int)lroundf(dx), (int)lroundf(dy), (int)lroundf(dw), (int)lroundf(dh) };
                SDL_RenderCopy(rc->renderer, tc->tex, NULL, &dst);
            }
        }
    }

    /* 2b. Live Shimmering Water Specular Glints & Gentle Drifting Cloud Shadows */
    float wind_f = (float)gs->wind.speed / (float)FIXED_ONE;
    if (wind_f < 2.0f) wind_f = 4.5f;
    float anim_t = (float)rc->tick_count * 0.045f;
    for (int32_t wy_i = 0; wy_i < gh; wy_i += 2) {
        for (int32_t wx_i = ((wy_i >> 1) & 1); wx_i < gw; wx_i += 2) {
            if (gs->grid[wx_i][wy_i].surface != SURF_WATER) continue;
            float wsx = 0.0f, wsy = 0.0f;
            gpu_grid_to_screen(rc, wx_i, wy_i, gs->grid[wx_i][wy_i].elevation, &wsx, &wsy);
            wsy += (float)TILE_HALF_H * z;
            if (wsx < -40.0f || wsx > (float)rc->width + 40.0f || wsy < -40.0f || wsy > (float)rc->height + 40.0f) continue;
            float ph = sinf(anim_t * 1.35f + (float)wx_i * 0.9f + (float)wy_i * 1.3f);
            if (ph > 0.25f) {
                int gw_px = (int)fmaxf(4.0f, (10.0f + ph * 10.0f) * z);
                int ox_px = (int)(cosf(anim_t * 0.7f + (float)wy_i) * 14.0f * z);
                Uint8 ga = (Uint8)((ph - 0.25f) * (gs->theme == THEME_VALKENVANIA ? 95.0f : 185.0f));
                fill_rect(rc->renderer, (int)wsx + ox_px - gw_px / 2, (int)wsy, gw_px, (int)fmaxf(1.0f, 2.0f * z),
                          gs->theme == THEME_VALKENVANIA ? 140 : 235,
                          gs->theme == THEME_VALKENVANIA ? 175 : 250, 255, ga);
            }
        }
    }

    /* Build brush hover diamond */
    if (gs->mode == MODE_BUILD && rc->mouse_valid) {
        int rad = (gs->brush_size == 3) ? 2 : ((gs->brush_size == 2) ? 1 : 0);
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int tx = rc->mouse_gx + dx, ty = rc->mouse_gy + dy;
                if (tx < 0 || tx >= gw || ty < 0 || ty >= gh) continue;
                float hx, hy;
                gpu_grid_to_screen(rc, tx, ty, gs->grid[tx][ty].elevation, &hx, &hy);
                int hw = (int)(TILE_HALF_W * z), hh = (int)(TILE_HALF_H * z);
                SDL_SetRenderDrawColor(rc->renderer, 255, 224, 72, 185);
                SDL_RenderDrawLine(rc->renderer, (int)hx, (int)hy, (int)hx + hw, (int)hy + hh);
                SDL_RenderDrawLine(rc->renderer, (int)hx + hw, (int)hy + hh, (int)hx, (int)hy + hh * 2);
                SDL_RenderDrawLine(rc->renderer, (int)hx, (int)hy + hh * 2, (int)hx - hw, (int)hy + hh);
                SDL_RenderDrawLine(rc->renderer, (int)hx - hw, (int)hy + hh, (int)hx, (int)hy);
            }
        }
    }

    /* 3. Collect & Depth-Sort Visible Drawables */
    s_gdraw_cnt = 0;
    bool ch_added = false;
    float cull_pad = 260.0f * z + 120.0f;
    for (int32_t y = 0; y < gh; ++y) {
        for (int32_t x = 0; x < gw; ++x) {
            const GolfTile *t = &gs->grid[x][y];
            if (t->surface == SURF_BRIDGE && s_gdraw_cnt < MAX_GDRAW) {
                float sx, sy;
                gpu_grid_to_screen(rc, x, y, t->elevation, &sx, &sy);
                sy += (float)TILE_HALF_H * z;
                if (sx > -cull_pad && sx < rc->width + cull_pad && sy > -cull_pad && sy < rc->height + cull_pad) {
                    int bdir = ((x > 0 && gs->grid[x - 1][y].surface != SURF_WATER) ||
                                (x + 1 < gw && gs->grid[x + 1][y].surface != SURF_WATER)) ? 0 : 1;
                    s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (x + y) * 32 + 8, GD_BRIDGE, x, y, bdir, sx, sy };
                }
            }
            if (t->feature == FEAT_NONE) continue;
            if (t->feature == FEAT_CLUBHOUSE) {
                if (!ch_added && gs->has_clubhouse && s_gdraw_cnt < MAX_GDRAW) {
                    float sx, sy;
                    gpu_grid_to_screen(rc, gs->clubhouse_gx + 1, gs->clubhouse_gy + 1,
                                       gs->grid[gs->clubhouse_gx][gs->clubhouse_gy].elevation, &sx, &sy);
                    sy += (float)(TILE_HALF_H + 14) * z;
                    int ch_dir = (int)golf_tile_get_dir4(gs->grid[gs->clubhouse_gx][gs->clubhouse_gy].variant);
                    s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (gs->clubhouse_gx + gs->clubhouse_gy + 2) * 32 + 18, GD_CLUBHOUSE, x, y, ch_dir, sx, sy };
                    ch_added = true;
                }
                continue;
            }
            if (s_gdraw_cnt < MAX_GDRAW) {
                float sx, sy;
                gpu_grid_to_screen(rc, x, y, t->elevation, &sx, &sy);
                sy += (float)TILE_HALF_H * z;
                if (sx > -cull_pad && sx < rc->width + cull_pad && sy > -cull_pad && sy < rc->height + cull_pad) {
                    s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (x + y) * 32 + 16, GD_FEATURE, x, y, (t->feature << 8) | t->variant, sx, sy };
                }
            }
        }
    }

    /* All Hole Flagsticks (active hole highlighted!) */
    int32_t n_h = (gs->hole_count > 1) ? gs->hole_count : 1;
    for (int32_t h = 0; h < n_h && s_gdraw_cnt < MAX_GDRAW; ++h) {
        int32_t pgx = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int32_t pgy = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        if (pgx < 0 || pgx >= gw || pgy < 0 || pgy >= gh) continue;
        float sx, sy;
        gpu_grid_to_screen(rc, pgx, pgy, gs->grid[pgx][pgy].elevation, &sx, &sy);
        sy += (float)TILE_HALF_H * z;
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (pgx + pgy) * 32 + 17, GD_FLAG, pgx, pgy, (gs->hole_count > 1) ? (h + 1) : 0, sx, sy };
    }

    /* Characters & Entities */
    for (int i = 0; i < gs->spectator_count && s_gdraw_cnt < MAX_GDRAW; ++i) {
        const SpectatorEntity *sp = &gs->spectators[i];
        if (!sp->active) continue;
        float sx, sy; gpu_grid_to_screen(rc, sp->gx, sp->gy, gs->grid[sp->gx][sp->gy].elevation, &sx, &sy);
        sy += (float)TILE_HALF_H * z;
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (sp->gx + sp->gy) * 32 + 16, GD_SPEC, sp->gx, sp->gy, i, sx, sy };
    }
    if (gs->mode == MODE_PLAY && s_gdraw_cnt < MAX_GDRAW) {
        float sx, sy;
        gpu_world_to_screen_fixed(rc, gs->caddy.x, gs->caddy.y, gs->caddy.current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->caddy.x + gs->caddy.y, TO_FIXED(32))), GD_CADDY, 0, 0, 0, sx, sy };
        gpu_world_to_screen_fixed(rc, gs->golfer.x, gs->golfer.y, gs->golfer.current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->golfer.x + gs->golfer.y, TO_FIXED(32))) + 1, GD_GOLFER, 0, 0, 0, sx, sy };
        gpu_world_to_screen_fixed(rc, gs->ball.x, gs->ball.y, gs->ball.ground_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->ball.x + gs->ball.y, TO_FIXED(32))) + 2, GD_BALL, 0, 0, 0, sx, sy };
        for (int i = 0; i < MAX_RIVALS && s_gdraw_cnt < MAX_GDRAW; ++i) {
            const RivalGolfer *rv = &gs->rivals[i];
            if (!rv->name[0] || !rv->on_course) continue;
            gpu_world_to_screen_fixed(rc, rv->x, rv->y, rv->current_z, &sx, &sy);
            s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(rv->x + rv->y, TO_FIXED(32))) + 2, GD_RIVAL, 0, 0, i, sx, sy };
        }
    }
    if (gs->bev_cart.active && s_gdraw_cnt < MAX_GDRAW) {
        float sx, sy; gpu_world_to_screen_fixed(rc, gs->bev_cart.x, gs->bev_cart.y, gs->bev_cart.current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->bev_cart.x + gs->bev_cart.y, TO_FIXED(32))), GD_BEV, 0, 0, 0, sx, sy };
    }
    if (gs->mode == MODE_PLAY && gs->carl.active && s_gdraw_cnt < MAX_GDRAW) {
        float sx, sy; gpu_world_to_screen_fixed(rc, gs->carl.x, gs->carl.y, gs->carl.current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->carl.x + gs->carl.y, TO_FIXED(32))) + 14, GD_CARL, 0, 0, 0, sx, sy };
    }
    if (gs->has_caddy_shack) {
        for (int k = 0; k < MAX_SHACK_KIDS && s_gdraw_cnt < MAX_GDRAW; ++k) {
            const ShackKidEntity *kid = &gs->shack_kids[k];
            if (!kid->active) continue;
            float sx, sy; gpu_world_to_screen_fixed(rc, kid->x, kid->y, kid->current_z, &sx, &sy);
            s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(kid->x + kid->y, TO_FIXED(32))) + 6, GD_SHACK_KID, 0, 0, k, sx, sy };
        }
    }
    if (gs->theme == THEME_LA_PLAYA && gs->has_festival) {
        float sx, sy; gpu_grid_to_screen(rc, gs->festival_gx, gs->festival_gy, gs->grid[gs->festival_gx][gs->festival_gy].elevation, &sx, &sy);
        sy += (float)(TILE_HALF_H + 10) * z;
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ (gs->festival_gx + gs->festival_gy) * 32 + 20, GD_BURNING_MAN, gs->festival_gx, gs->festival_gy, 0, sx, sy };
        for (int f = 0; f < MAX_FESTIVAL_GOERS && s_gdraw_cnt < MAX_GDRAW; ++f) {
            const FestivalGoerEntity *fg = &gs->festival_goers[f];
            if (!fg->active) continue;
            gpu_world_to_screen_fixed(rc, fg->x, fg->y, fg->current_z, &sx, &sy);
            s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(fg->x + fg->y, TO_FIXED(32))) + 4, GD_FESTIVAL_GOER, 0, 0, f, sx, sy };
        }
    }
    if (gs->is_sneak_on && gs->ranger.active && s_gdraw_cnt < MAX_GDRAW) {
        float sx, sy; gpu_world_to_screen_fixed(rc, gs->ranger.x, gs->ranger.y, gs->ranger.current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->ranger.x + gs->ranger.y, TO_FIXED(32))) + 12, GD_RANGER, 0, 0, 0, sx, sy };
    }
#if !defined(GBA_BUILD)
    for (int g_i = 0; g_i < MAX_SIM_GUESTS && s_gdraw_cnt < MAX_GDRAW; ++g_i) {
        if (!gs->guests[g_i].active) continue;
        float sx, sy;
        gpu_world_to_screen_fixed(rc, gs->guests[g_i].x, gs->guests[g_i].y, gs->guests[g_i].current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->guests[g_i].x + gs->guests[g_i].y, TO_FIXED(32))) + 5, GD_SIM_GUEST, 0, 0, g_i, sx, sy };
    }
    for (int s_i = 0; s_i < MAX_SIM_STAFF && s_gdraw_cnt < MAX_GDRAW; ++s_i) {
        if (!gs->staff[s_i].active) continue;
        float sx, sy;
        gpu_world_to_screen_fixed(rc, gs->staff[s_i].x, gs->staff[s_i].y, gs->staff[s_i].current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->staff[s_i].x + gs->staff[s_i].y, TO_FIXED(32))) + 5, GD_SIM_STAFF, 0, 0, s_i, sx, sy };
    }
    for (int c_i = 0; c_i < MAX_SIM_CARTS && s_gdraw_cnt < MAX_GDRAW; ++c_i) {
        if (!gs->sim_carts[c_i].active) continue;
        float sx, sy;
        gpu_world_to_screen_fixed(rc, gs->sim_carts[c_i].x, gs->sim_carts[c_i].y, gs->sim_carts[c_i].current_z, &sx, &sy);
        s_gdraw[s_gdraw_cnt++] = (GpuDrawItem){ FROM_FIXED(FMUL(gs->sim_carts[c_i].x + gs->sim_carts[c_i].y, TO_FIXED(32))) + 7, GD_SIM_CART, 0, 0, c_i, sx, sy };
    }
#endif

    qsort(s_gdraw, (size_t)s_gdraw_cnt, sizeof(GpuDrawItem), cmp_gdraw);

    /* 4. Render Sorted 2x-HD 4-Directional Entities */
    for (int i = 0; i < s_gdraw_cnt; ++i) {
        const GpuDrawItem *it = &s_gdraw[i];
        switch (it->type) {
            case GD_CLUBHOUSE:
                draw_sprite_dir(rc, (gs->theme == THEME_VALKENVANIA) ? SIM_SPR_CASTLE : SIM_SPR_CLUBHOUSE, it->data & 3, it->fx, it->fy, z, true);
                if (gs->theme == THEME_VALKENVANIA && s_glow_tex) {
                    /* Flickering haunted Gothic candlelit windows & eerie mist at castle base */
                    float flk = 0.72f + 0.28f * sinf((float)rc->tick_count * 0.21f) * cosf((float)rc->tick_count * 0.37f);
                    SDL_SetTextureColorMod(s_glow_tex, 255, 168, 64);
                    SDL_SetTextureAlphaMod(s_glow_tex, (Uint8)(64.0f * flk));
                    int gsz = (int)(92.0f * z);
                    SDL_Rect wr = { (int)(it->fx - 18.0f * z) - gsz / 2, (int)(it->fy - 118.0f * z) - gsz / 2, gsz, gsz };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &wr);
                }
                break;
            case GD_BRIDGE:
                draw_sprite_dir(rc, SIM_SPR_BRIDGE, it->data & 3, it->fx, it->fy + 6 * z, z, false);
                break;
            case GD_FEATURE: {
                int feat = it->data >> 8;
                int var  = it->data & 31;
                int dir4 = (it->data >> 5) & 3;
                SimSpriteId sid = feature_to_sprite(gs->theme, feat, var);
                float sway_deg = 0.0f;
                if (feat == FEAT_WINDMILL) {
                    int wm_step = (int)((rc->tick_count * (3 + (int)(wind_f * 0.4f))) / 14) & (SIM_SPR_WINDMILL_FRAMES - 1);
                    sid = (SimSpriteId)(SIM_SPR_WINDMILL_0 + wm_step);
                } else if (feat == FEAT_PINE || feat == FEAT_OAK || feat == FEAT_PALM || feat == FEAT_FLOWERING ||
                           feat == FEAT_BUSH || feat == FEAT_DESERT_PALM || feat == FEAT_JOSHUA_TREE ||
                           feat == FEAT_DEAD_TREE || feat == FEAT_AUTUMN_TREE || feat == FEAT_FLOWERS) {
                    /* Wind wave rippling naturally across tree canopies! */
                    float w_amp = fminf(2.6f, 0.55f + wind_f * 0.14f);
                    if (feat == FEAT_BUSH || feat == FEAT_FLOWERS) w_amp *= 0.65f;
                    sway_deg = sinf(anim_t * 1.15f + (float)it->gx * 0.42f + (float)it->gy * 0.31f) * w_amp;
                }
                draw_sprite_dir_ex(rc, sid, dir4, it->fx, it->fy, z, true, sway_deg, 1.0f);

                if (feat == FEAT_FOUNTAIN) {
                    draw_fountain_plumes_hd(rc, it->fx, it->fy, z, (uint32_t)(it->gx * 31 + it->gy * 17));
                } else if (feat == FEAT_LIGHTHOUSE && s_glow_tex) {
                    /* Sweeping Fresnel lighthouse beacon */
                    float beam_a = (float)rc->tick_count * 0.032f;
                    float bx_off = cosf(beam_a) * 68.0f * z;
                    float by_off = sinf(beam_a) * 26.0f * z;
                    SDL_SetTextureColorMod(s_glow_tex, 255, 246, 192);
                    SDL_SetTextureAlphaMod(s_glow_tex, 74);
                    int lsz = (int)(110.0f * z);
                    SDL_Rect ld = { (int)(it->fx + bx_off) - lsz / 2, (int)(it->fy - 168.0f * z + by_off) - lsz / 2, lsz, lsz };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &ld);
                } else if (feat == FEAT_TV_TOWER && s_glow_tex) {
                    /* Blinking red aviation warning strobe atop WLKS broadcast tower */
                    if (((rc->tick_count / 24) & 1) == 0) {
                        SDL_SetTextureColorMod(s_glow_tex, 255, 48, 42);
                        SDL_SetTextureAlphaMod(s_glow_tex, 190);
                        int bsz = (int)fmaxf(12.0f, 28.0f * z);
                        SDL_Rect bd = { (int)it->fx - bsz / 2, (int)(it->fy - 196.0f * z) - bsz / 2, bsz, bsz };
                        SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &bd);
                    }
                } else if (feat == FEAT_STONEHENGE && gs->theme == THEME_VALKENVANIA && s_glow_tex) {
                    SDL_SetTextureColorMod(s_glow_tex, 110, 225, 195);
                    SDL_SetTextureAlphaMod(s_glow_tex, (Uint8)(34 + (int)(sinf(anim_t * 1.1f) * 18.0f)));
                    int msz = (int)(140.0f * z);
                    SDL_Rect md = { (int)it->fx - msz / 2, (int)(it->fy - 26.0f * z) - msz / 2, msz, msz };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &md);
                } else if (feat == FEAT_FESTIVAL_TENT && s_glow_tex) {
                    /* Pulsing neon RGB dome glow at La Playa camp */
                    Uint8 nr = (Uint8)(155 + (int)(sinf(anim_t * 2.2f + (float)var) * 95.0f));
                    Uint8 ng = (Uint8)(110 + (int)(sinf(anim_t * 2.2f + 2.1f + (float)var) * 95.0f));
                    Uint8 nb = (Uint8)(175 + (int)(sinf(anim_t * 2.2f + 4.2f + (float)var) * 75.0f));
                    SDL_SetTextureColorMod(s_glow_tex, nr, ng, nb);
                    SDL_SetTextureAlphaMod(s_glow_tex, 56);
                    int dsz = (int)(150.0f * z);
                    SDL_Rect dd = { (int)it->fx - dsz / 2, (int)(it->fy - 54.0f * z) - dsz / 2, dsz, dsz };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &dd);
                } else if (feat == FEAT_CADDY_SHACK) {
                    draw_sprite_dir(rc, gs->gumball_knocked ? SIM_SPR_GUMBALL_DOWN : SIM_SPR_GUMBALL_UP,
                                    dir4, it->fx + 52 * z, it->fy + 12 * z, z, true);
                    ui_font_draw_centered(rc->renderer, UI_FONT_SM, (int)it->fx, (int)(it->fy + 10 * z),
                                          "CADDY SHACK", 255, 228, 128, 255, true);
                    if (gs->shack_quote_timer > 0 && gs->shack_quote_text[0]) {
                        draw_speech_bubble_hd(rc, it->fx, it->fy - 160 * z, gs->shack_quote_text, 255, 240, 155);
                    }
                }
                break;
            }
            case GD_FLAG: {
                bool is_act = (it->data == 0 || it->data == gs->current_hole + 1);
                draw_flagstick(rc, it->fx, it->fy, is_act, it->data);
                break;
            }
            case GD_SPEC: {
                const SpectatorEntity *sp = &gs->spectators[it->data];
                int sv = (it->data * 3 + sp->shirt_color_idx) % 24;
                if (sp->state == SPEC_STATE_CHEERING || sp->state == SPEC_STATE_CLAPPING) {
                    float bob = ((sp->anim_frame / 2) & 1) ? -4.0f * z : 0.0f;
                    draw_sprite_dir(rc, (SimSpriteId)(SIM_SPR_SPEC_0 + sv), (int)golf_angle_to_dir4(sp->facing_angle), it->fx, it->fy + bob, z, true);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_SPEC, it->data, (SimSpriteId)(SIM_SPR_SPEC_0 + sv),
                                            (int)golf_angle_to_dir4(sp->facing_angle), (float)sp->gx + 0.5f, (float)sp->gy + 0.5f,
                                            it->fx, it->fy, z, false, true);
                }
                break;
            }
            case GD_CADDY: {
                SimSpriteId cid = (gs->tee_gx & 1) ? SIM_SPR_CADDY_0 : SIM_SPR_CADDY_2;
                int cdir = (int)golf_angle_to_dir4(gs->caddy.facing_angle);
                if (gs->caddy.state == CADDY_STATE_CELEBRATING) {
                    float bob = -fabsf(sinf((float)rc->tick_count * 0.4f)) * 4.5f * z;
                    draw_sprite_dir_ex(rc, SIM_SPR_CADDY_3, cdir, it->fx, it->fy + bob, z, true, 0.0f, 1.0f);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_CADDY, 0, cid, cdir,
                                            (float)gs->caddy.x / (float)FIXED_ONE, (float)gs->caddy.y / (float)FIXED_ONE,
                                            it->fx, it->fy, z, (gs->caddy.state == CADDY_STATE_FOLLOWING), true);
                }
                break;
            }
            case GD_GOLFER: {
                int gdir = (int)golf_angle_to_dir4(gs->golfer.facing_angle);
                float bob = 0.0f;
                if (gs->golfer.state == GOLFER_STATE_JUMPING) {
                    bob = -fabsf(sinf((float)rc->tick_count * 0.45f)) * 7.0f * z;
                    draw_sprite_dir_ex(rc, SIM_SPR_DANNY_2, gdir, it->fx, it->fy + bob, z, true, 0.0f, 1.0f);
                } else if (gs->golfer.state == GOLFER_STATE_SWINGING) {
                    SimSpriteId gid = (((rc->tick_count / 4) % 4) < 2) ? SIM_SPR_DANNY_1 : SIM_SPR_DANNY_2;
                    draw_sprite_dir_ex(rc, gid, gdir, it->fx, it->fy, z, true, 0.0f, 1.0f);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_DANNY, 0, SIM_SPR_DANNY_0, gdir,
                                            (float)gs->golfer.x / (float)FIXED_ONE, (float)gs->golfer.y / (float)FIXED_ONE,
                                            it->fx, it->fy, z, (gs->golfer.state == GOLFER_STATE_WALKING), true);
                }
                ui_font_draw_centered(rc->renderer, UI_FONT_SM, (int)it->fx, (int)(it->fy + 6 * z), "Danny", 148, 255, 168, 255, true);
                draw_mood_badge_hd(rc->renderer, it->fx, it->fy - 102 * z + bob, gs->golfer_mood);
                if (gs->golfer_speech_timer > 0) draw_speech_bubble_hd(rc, it->fx, it->fy - 116 * z + bob, gs->golfer_speech, 255, 255, 255);
                break;
            }
            case GD_RIVAL: {
                const RivalGolfer *rv = &gs->rivals[it->data];
                SimSpriteId rid = (SimSpriteId)(SIM_SPR_RIVAL_0 + (it->data & 15));
                draw_animated_person_hd(rc, CHAR_ENT_RIVAL, it->data, rid, (int)golf_angle_to_dir4(rv->facing_angle),
                                        (float)rv->x / (float)FIXED_ONE, (float)rv->y / (float)FIXED_ONE,
                                        it->fx, it->fy, z, (rv->state == RIVAL_STATE_WALKING), true);
                if (rv->speech_timer > 0) draw_speech_bubble_hd(rc, it->fx, it->fy - 112 * z, rv->speech_text, 255, 240, 175);
                break;
            }
            case GD_BALL: {
                float ball_sy = it->fy - (float)FROM_FIXED(gs->ball.z - gs->ball.ground_z) * z;
                if (gs->ball.state == BALL_IN_FLIGHT && gs->ball_trail_len > 1) {
                    for (int t = 1; t < gs->ball_trail_len; ++t) {
                        float x0, y0, x1, y1;
                        gpu_world_to_screen_fixed(rc, gs->ball_trail_x[t - 1], gs->ball_trail_y[t - 1], gs->ball_trail_z[t - 1], &x0, &y0);
                        gpu_world_to_screen_fixed(rc, gs->ball_trail_x[t], gs->ball_trail_y[t], gs->ball_trail_z[t], &x1, &y1);
                        Uint8 ta = (Uint8)(60 + (t * 175) / gs->ball_trail_len);
                        SDL_SetRenderDrawColor(rc->renderer, 255, 248, 198, ta);
                        SDL_RenderDrawLine(rc->renderer, (int)x0, (int)y0, (int)x1, (int)y1);
                        SDL_RenderDrawLine(rc->renderer, (int)x0, (int)y0 - 1, (int)x1, (int)y1 - 1);
                    }
                }
                int br = (int)lroundf(4.0f * z); if (br < 3) br = 3;
                fill_rect(rc->renderer, (int)it->fx - br, (int)it->fy - 1, br * 2, 3, 0, 0, 0, 130);
                fill_rect(rc->renderer, (int)it->fx - br, (int)ball_sy - br, br * 2, br * 2, 252, 252, 255, 255);
                break;
            }
            case GD_BEV: {
                float cbob = sinf((float)rc->tick_count * 0.42f) * 1.2f * z;
                draw_sprite_dir(rc, SIM_SPR_BEV_CART, (int)golf_angle_to_dir4(gs->bev_cart.facing_angle), it->fx, it->fy + cbob, z, true);
                if (gs->bev_cart.speech_timer > 0) draw_speech_bubble_hd(rc, it->fx, it->fy - 106 * z, "Cold Drinks!", 255, 215, 225);
                break;
            }
            case GD_CARL: {
                int cdir = (int)golf_angle_to_dir4(gs->carl.facing_angle);
                float cwx = (float)gs->carl.x / (float)FIXED_ONE;
                float cwy = (float)gs->carl.y / (float)FIXED_ONE;
                if (gs->theme == THEME_VALKENVANIA) {
                    draw_animated_person_hd(rc, CHAR_ENT_CARL, 0, SIM_SPR_ASH, cdir, cwx, cwy, it->fx, it->fy, z,
                                            (gs->carl.state == CARL_STATE_APPROACHING || gs->carl.state == CARL_STATE_LEAVING), true);
                } else if (gs->theme == THEME_LA_PLAYA) {
                    draw_sprite_dir(rc, SIM_SPR_RANGER, cdir, it->fx, it->fy, z, true);
                } else if (gs->carl.state == CARL_STATE_CELEBRATING || gs->carl.state == CARL_STATE_HOSE_SPRAY ||
                           gs->carl.state == CARL_STATE_DYNAMITE_PLANT || gs->carl.state == CARL_STATE_DYNAMITE_PLUNGE) {
                    SimSpriteId cid = (gs->carl.state == CARL_STATE_CELEBRATING) ? SIM_SPR_CARL_3 :
                                      (gs->carl.state == CARL_STATE_HOSE_SPRAY) ? SIM_SPR_CARL_2 : SIM_SPR_CARL_1;
                    draw_sprite_dir_ex(rc, cid, cdir, it->fx, it->fy, z, true, 0.0f, 1.0f);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_CARL, 0, SIM_SPR_CARL_0, cdir, cwx, cwy, it->fx, it->fy, z,
                                            (gs->carl.state == CARL_STATE_APPROACHING || gs->carl.state == CARL_STATE_LEAVING), true);
                }
                if (gs->carl_speech_timer > 0) draw_speech_bubble_hd(rc, it->fx, it->fy - 110 * z, gs->carl_speech, 255, 240, 145);
                break;
            }
            case GD_SHACK_KID: {
                const ShackKidEntity *kid = &gs->shack_kids[it->data];
                SimSpriteId kid_id = (SimSpriteId)(SIM_SPR_SHACK_KID_0 + (it->data & 3));
                if (kid->state == SHACK_KID_FIGHTING) {
                    int jab = (kid->anim_frame / 4) & 1;
                    kid_id = jab ? SIM_SPR_SHACK_KID_1 : SIM_SPR_SHACK_KID_3;
                    float jx = jab ? -4.5f * z : 4.5f * z;
                    draw_sprite_dir_ex(rc, kid_id, (int)golf_angle_to_dir4(kid->facing_angle), it->fx + jx, it->fy, z, true, jab ? -5.0f : 5.0f, 1.0f);
                    if ((kid->anim_frame / 6) % 2 == 0) {
                        ui_font_draw_centered(rc->renderer, UI_FONT_SM, (int)it->fx, (int)(it->fy - 98 * z), "*POW!*", 255, 232, 72, 255, true);
                    }
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_SHACK_KID, it->data, kid_id, (int)golf_angle_to_dir4(kid->facing_angle),
                                            (float)kid->x / (float)FIXED_ONE, (float)kid->y / (float)FIXED_ONE,
                                            it->fx, it->fy, z, (kid->state == SHACK_KID_WALKING), true);
                }
                break;
            }
            case GD_BURNING_MAN: {
                if (s_glow_tex) {
                    float flk = 0.80f + 0.20f * sinf((float)rc->tick_count * 0.29f);
                    SDL_SetTextureColorMod(s_glow_tex, 255, 138, 42);
                    SDL_SetTextureAlphaMod(s_glow_tex, (Uint8)(84.0f * flk));
                    int gs_sz = (int)((260.0f + sinf(anim_t * 2.5f) * 18.0f) * z);
                    SDL_Rect gd = { (int)it->fx - gs_sz / 2, (int)(it->fy - 110 * z) - gs_sz / 2, gs_sz, gs_sz };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &gd);
                }
                draw_sprite_dir(rc, SIM_SPR_BURNING_MAN, 0, it->fx, it->fy, z, true);
                /* Rising glowing bonfire embers! */
                for (int em = 0; em < 6; ++em) {
                    float eu = fmodf(anim_t * 0.55f + (float)em * 0.17f, 1.0f);
                    float ex = it->fx + sinf(anim_t * 1.8f + (float)em * 2.1f) * 26.0f * z;
                    float ey = it->fy - (95.0f + eu * 120.0f) * z;
                    Uint8 ea = (Uint8)((1.0f - eu) * 235.0f);
                    fill_rect(rc->renderer, (int)ex, (int)ey, (int)fmaxf(2.0f, 3.0f * z), (int)fmaxf(2.0f, 3.0f * z), 255, 198, 72, ea);
                }
                ui_font_draw_centered(rc->renderer, UI_FONT_MD, (int)it->fx, (int)(it->fy + 12 * z), "THE MAN BURNS!", 255, 224, 96, 255, true);
                break;
            }
            case GD_FESTIVAL_GOER: {
                const FestivalGoerEntity *fg = &gs->festival_goers[it->data];
                SimSpriteId fid = (SimSpriteId)(SIM_SPR_FESTIVAL_GOER_0 + (it->data & 15));
                if (fg->dancing) {
                    float dph = (float)rc->tick_count * 0.35f + (float)it->data * 1.3f;
                    float bounce = -fabsf(sinf(dph)) * 5.5f * z;
                    draw_sprite_dir_ex(rc, fid, (int)golf_angle_to_dir4(fg->facing_angle), it->fx, it->fy + bounce, z, true, sinf(dph) * 4.2f, 1.0f);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_FESTIVAL, it->data, fid, (int)golf_angle_to_dir4(fg->facing_angle),
                                            (float)fg->x / (float)FIXED_ONE, (float)fg->y / (float)FIXED_ONE,
                                            it->fx, it->fy, z, true, true);
                }
                break;
            }
            case GD_RANGER:
                draw_sprite_dir(rc, SIM_SPR_RANGER, (int)golf_angle_to_dir4(gs->ranger.facing_angle), it->fx, it->fy, z, true);
                ui_font_draw_centered(rc->renderer, UI_FONT_SM, (int)it->fx, (int)(it->fy + 8 * z), "RANGER", 255, 232, 92, 255, true);
                break;
#if !defined(GBA_BUILD)
            case GD_SIM_GUEST: {
                const SimGuest *g = &gs->guests[it->data];
                bool moving = (g->state == GUEST_WALK_TO_TEE || g->state == GUEST_PLAYING_HOLE || g->state == GUEST_LEAVING);
                draw_animated_person_hd(rc, CHAR_ENT_GUEST, it->data, (SimSpriteId)(SIM_SPR_GUEST_0 + (g->sprite_idx & 31u)),
                                        (int)golf_angle_to_dir4(g->facing_angle),
                                        (float)g->x / (float)FIXED_ONE, (float)g->y / (float)FIXED_ONE,
                                        it->fx, it->fy, z, moving, true);
                if (z >= 0.52f) {
                    ui_font_draw_centered(rc->renderer, UI_FONT_SM, (int)it->fx, (int)(it->fy + 5 * z),
                                          g->name, g->is_vip ? 255 : 210, g->is_vip ? 218 : 234, g->is_vip ? 92 : 252, 230, true);
                }
                if (g->thought_timer > 0 && g->thought[0]) {
                    draw_speech_bubble_hd(rc, it->fx, it->fy - 102 * z, g->thought, 255, 248, 198);
                }
                break;
            }
            case GD_SIM_STAFF: {
                const SimStaff *sf = &gs->staff[it->data];
                SimSpriteId sid = (SimSpriteId)((sf->type == STAFF_MARSHAL ? SIM_SPR_STAFF_MARSHAL_0 : SIM_SPR_STAFF_GK_0) + (sf->sprite_variant & 7u));
                if (sf->type == STAFF_MARSHAL) {
                    draw_sprite_dir_ex(rc, sid, (int)golf_angle_to_dir4(sf->facing_angle), it->fx, it->fy, z, true, 0.0f, 1.0f);
                } else {
                    draw_animated_person_hd(rc, CHAR_ENT_STAFF, it->data, sid, (int)golf_angle_to_dir4(sf->facing_angle),
                                            (float)sf->x / (float)FIXED_ONE, (float)sf->y / (float)FIXED_ONE,
                                            it->fx, it->fy, z, true, true);
                }
                if (sf->speech_timer > 0 && sf->speech_text[0]) {
                    draw_speech_bubble_hd(rc, it->fx, it->fy - 100 * z, sf->speech_text, 172, 255, 196);
                }
                break;
            }
            case GD_SIM_CART: {
                const SimCartEntity *ct = &gs->sim_carts[it->data];
                SimSpriteId sid = (SimSpriteId)(SIM_SPR_GOLF_CART_0 + (ct->variant & 31u));
                float cbob = sinf((float)rc->tick_count * 0.45f + (float)it->data) * 1.1f * z;
                int cdir = (int)golf_angle_to_dir4(ct->facing_angle);
                /* Subtle turf/dust puff behind rolling cart wheels */
                if (s_glow_tex) {
                    float trail_dx = (cdir == 0 || cdir == 3) ? (-18.0f * z) : (18.0f * z);
                    SDL_SetTextureColorMod(s_glow_tex, gs->theme == THEME_LA_PLAYA ? 225 : 210,
                                                       gs->theme == THEME_LA_PLAYA ? 198 : 225,
                                                       gs->theme == THEME_LA_PLAYA ? 148 : 195);
                    SDL_SetTextureAlphaMod(s_glow_tex, 38);
                    int psz = (int)((18.0f + ((rc->tick_count + it->data * 5) % 9)) * z);
                    SDL_Rect pd = { (int)(it->fx + trail_dx) - psz / 2, (int)(it->fy - 4.0f * z) - psz / 3, psz, (psz * 2) / 3 };
                    SDL_RenderCopy(rc->renderer, s_glow_tex, NULL, &pd);
                }
                draw_sprite_dir(rc, sid, cdir, it->fx, it->fy + cbob, z, true);
                break;
            }
#endif
            default: break;
        }
    }

    /* 4b. Soft Drifting Overhead Cumulus Cloud Shadows (or Valkenvania Moonlit Fog Banks) */
    if (s_shadow_tex && s_glow_tex) {
        SDL_Texture *ctex = (gs->theme == THEME_VALKENVANIA) ? s_glow_tex : s_shadow_tex;
        if (gs->theme == THEME_VALKENVANIA) SDL_SetTextureColorMod(ctex, 128, 156, 196);
        int span_w = rc->width + 900;
        int span_h = rc->height + 600;
        for (int cl = 0; cl < 4; ++cl) {
            float spd_x = (0.38f + (float)cl * 0.09f) * z;
            float spd_y = (0.16f + (float)cl * 0.04f) * z;
            int cw_px = (int)((540.0f + (float)(cl * 130)) * z);
            int ch_px = (int)((250.0f + (float)(cl * 65)) * z);
            int raw_x = (int)(rc->camera_x * 0.85f + (float)rc->tick_count * spd_x + (float)(cl * 473));
            int raw_y = (int)(rc->camera_y * 0.85f + (float)rc->tick_count * spd_y + (float)(cl * 317));
            int cx_s = ((raw_x % span_w) + span_w) % span_w - 450;
            int cy_s = ((raw_y % span_h) + span_h) % span_h - 300;
            Uint8 calpha = (gs->theme == THEME_LA_PLAYA) ? 18 : ((gs->theme == THEME_VALKENVANIA) ? 24 : 26);
            SDL_SetTextureAlphaMod(ctex, calpha);
            SDL_Rect cdst = { cx_s, cy_s, cw_px, ch_px };
            SDL_RenderCopy(rc->renderer, ctex, NULL, &cdst);
        }
        SDL_SetTextureColorMod(s_glow_tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(s_glow_tex, 255);
        SDL_SetTextureColorMod(s_shadow_tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(s_shadow_tex, 128);
    }

#if !defined(GBA_BUILD)
    /* Floating SimGolf Cashflow Popups (+$85 GREEN FEE, +$42 PRO SHOP, -$400 GREENSKEEPER) */
    for (int i = 0; i < MAX_CASH_FLOATS; ++i) {
        const CashFloat *cf = &gs->cash_floats[i];
        if (!cf->active) continue;
        float sx, sy;
        gpu_world_to_screen_fixed(rc, cf->x, cf->y, cf->z, &sx, &sy);
        char cbuf[48];
        if (cf->amount >= 0) snprintf(cbuf, sizeof(cbuf), "+$%d %s", cf->amount, cf->label);
        else                 snprintf(cbuf, sizeof(cbuf), "-$%d %s", -cf->amount, cf->label);
        Uint8 alpha = (cf->timer < 25) ? (Uint8)(cf->timer * 10) : 255;
        ui_font_draw_centered(rc->renderer, UI_FONT_MD, (int)sx, (int)sy, cbuf,
                              cf->amount >= 0 ? 112 : 255, cf->amount >= 0 ? 255 : 112, 132, alpha, true);
    }
#endif

    /* 5. SimGolf Overhead Shot-Placement Trajectory Arc, Live Cursor Preview & Target Flag! */
    if (gs->mode == MODE_PLAY && gs->shooting_mode && gs->ball.state == BALL_IDLE) {
        fixed disp_tx = gs->aim_target_x;
        fixed disp_ty = gs->aim_target_y;
        bool is_live_hover = false;
        if (!gs->aim_planted && rc->mouse_valid && rc->mouse_sy < rc->height - 110 && rc->mouse_sy > 60) {
            fixed hfx = 0, hfy = 0;
            if (gpu_screen_to_world_fixed(rc, gs, rc->mouse_sx, rc->mouse_sy, &hfx, &hfy)) {
                /* Gentle magnetic pin-lock when hovering right over the cup! */
                if (gs->has_pin) {
                    fixed pfx = TO_FIXED(gs->pin_gx) + FIXED_HALF;
                    fixed pfy = TO_FIXED(gs->pin_gy) + FIXED_HALF;
                    if (FABS(hfx - pfx) < (FIXED_ONE * 4 / 5) && FABS(hfy - pfy) < (FIXED_ONE * 4 / 5)) {
                        hfx = pfx; hfy = pfy;
                    }
                }
                disp_tx = hfx;
                disp_ty = hfy;
                is_live_hover = true;
            }
        }

        float bx, by, ax, ay;
        gpu_world_to_screen_fixed(rc, gs->ball.x, gs->ball.y, gs->ball.ground_z, &bx, &by);
        fixed agz = golf_get_ground_z_fixed(gs, disp_tx, disp_ty);
        gpu_world_to_screen_fixed(rc, disp_tx, disp_ty, agz, &ax, &ay);

        /* Ground shadow line */
        SDL_SetRenderDrawColor(rc->renderer, 10, 20, 14, 105);
        SDL_RenderDrawLine(rc->renderer, (int)bx, (int)by, (int)ax, (int)ay);

        float arc_h = (gs->shot_shape == SHOT_HIGH_LOB) ? 180.0f : ((gs->shot_shape == SHOT_LOW_PUNCH) ? 55.0f : 115.0f);
        arc_h *= z;
        int steps = 30;
        float px = bx, py = by;
        for (int s = 1; s <= steps; ++s) {
            float t = (float)s / (float)steps;
            float nx = bx + (ax - bx) * t;
            float ny = by + (ay - by) * t - sinf(t * (float)M_PI) * arc_h;
            SDL_SetRenderDrawColor(rc->renderer, 76, 234, 255, 220);
            SDL_RenderDrawLine(rc->renderer, (int)px - 1, (int)py, (int)nx - 1, (int)ny);
            SDL_SetRenderDrawColor(rc->renderer, 255, 240, 130, 245);
            SDL_RenderDrawLine(rc->renderer, (int)px, (int)py, (int)nx, (int)ny);
            SDL_RenderDrawLine(rc->renderer, (int)px, (int)py + 1, (int)nx, (int)ny + 1);
            px = nx; py = ny;
        }

        /* Pulsing target landing ring + target flagstick */
        int pulse = (int)(sinf((float)rc->tick_count * 0.14f) * 4.0f);
        int rx_r = (int)(26.0f * z) + pulse;
        int ry_r = (int)(13.0f * z) + pulse / 2;
        draw_rect_border(rc->renderer, (int)ax - rx_r, (int)ay - ry_r, rx_r * 2, ry_r * 2, 255, 226, 92, 240);
        draw_flagstick(rc, ax, ay, true, 0);

        fixed ddx = disp_tx - gs->ball.x;
        fixed ddy = disp_ty - gs->ball.y;
        int32_t d_yds = FROM_FIXED_ROUND(FMUL(fixed_sqrt(FMUL(ddx, ddx) + FMUL(ddy, ddy)), TO_FIXED(YARDS_PER_TILE)));
        if (d_yds < 1) d_yds = 1;
        SurfaceType t_surf = golf_get_surface_at(gs, disp_tx, disp_ty);
        char badge[84];
        if (gs->aim_planted && gs->overview_shot_plant_timer > 0) {
            snprintf(badge, sizeof(badge), "TARGET LOCKED (%d YDS) -> 3D VIEW!", d_yds);
        } else if (is_live_hover) {
            snprintf(badge, sizeof(badge), "CLICK TO AIM HERE: %d YDS (%s) -> 3D", d_yds, golf_get_surface_name(t_surf));
        } else {
            snprintf(badge, sizeof(badge), "%d YDS (%s) - CLICK COURSE TO PLACE SHOT", d_yds, golf_get_surface_name(t_surf));
        }
        draw_speech_bubble_hd(rc, ax, ay - 78 * z, badge, 255, 244, 152);
    }
}

/* ========================================================================= */
/* MINIMAP RADAR (ALL 9 HOLES + VIEWPORT BOX)                                */
/* ========================================================================= */
static void get_minimap_rect(const GpuRenderContext *rc, int *mx, int *my, int *mw, int *mh) {
    *mw = 188;
    *mh = 188;
    *mx = rc->width - *mw - 14;
    *my = 166;
}

bool gpu_minimap_hit_test(const GpuRenderContext *rc, const GolfState *gs, int32_t mx, int32_t my, int32_t *out_gx, int32_t *out_gy) {
    if (!rc->show_minimap) return false;
    int rx, ry, rw, rh;
    get_minimap_rect(rc, &rx, &ry, &rw, &rh);
    int gx0 = rx + 8, gy0 = ry + 26, gw_px = rw - 16, gh_px = rh - 34;
    if (mx < gx0 || mx >= gx0 + gw_px || my < gy0 || my >= gy0 + gh_px) return false;
    *out_gx = ((mx - gx0) * cur_gw(gs)) / gw_px;
    *out_gy = ((my - gy0) * cur_gh(gs)) / gh_px;
    return true;
}

static void draw_minimap(const GpuRenderContext *rc, const GolfState *gs) {
    int rx, ry, rw, rh;
    get_minimap_rect(rc, &rx, &ry, &rw, &rh);
    draw_glass_panel(rc->renderer, rx, ry, rw, rh, 224, true);
    ui_font_draw(rc->renderer, UI_FONT_SM, rx + 10, ry + 5,
                 (gs->hole_count > 1) ? "9-HOLE RADAR" : "COURSE RADAR", 246, 214, 110, 255, true);

    int gx0 = rx + 8, gy0 = ry + 26, gw_px = rw - 16, gh_px = rh - 34;
    int32_t gw = cur_gw(gs), gh = cur_gh(gs);
    int step = (gw > 48) ? 2 : 1;
    for (int y = 0; y < gh; y += step) {
        int py = gy0 + (y * gh_px) / gh;
        int ph = (step * gh_px) / gh + 1;
        for (int x = 0; x < gw; x += step) {
            int px = gx0 + (x * gw_px) / gw;
            int pw = (step * gw_px) / gw + 1;
            uint8_t s = gs->grid[x][y].surface;
            Uint8 cr = 46, cg = 98, cb = 46;
            if (s == SURF_FAIRWAY) { cr = 76; cg = 172; cb = 66; }
            else if (s == SURF_GREEN) { cr = 112; cg = 224; cb = 88; }
            else if (s == SURF_SAND) { cr = 228; cg = 204; cb = 144; }
            else if (s == SURF_WATER) { cr = 42; cg = 118; cb = 186; }
            else if (s == SURF_CARTPATH) { cr = 166; cg = 164; cb = 158; }
            else if (s == SURF_TEE) { cr = 104; cg = 198; cb = 68; }
            fill_rect(rc->renderer, px, py, pw, ph, cr, cg, cb, 255);
        }
    }
    int32_t n_h = (gs->hole_count > 1) ? gs->hole_count : 1;
    for (int h = 0; h < n_h; ++h) {
        int32_t pgx = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int32_t pgy = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        int px = gx0 + (pgx * gw_px) / gw;
        int py = gy0 + (pgy * gh_px) / gh;
        if (h == gs->current_hole) fill_rect(rc->renderer, px - 3, py - 3, 6, 6, 255, 68, 64, 255);
        else                       fill_rect(rc->renderer, px - 2, py - 2, 4, 4, 250, 224, 72, 235);
    }
}

/* ========================================================================= */
/* EARLY-2010S BUILD DOCK THUMBNAILS                                         */
/* ========================================================================= */
static SimSpriteId tool_thumb_sprite(BuildTool t, CourseTheme theme) {
    switch (t) {
        case TOOL_PINE:              return (theme == THEME_LA_PLAYA) ? SIM_SPR_CACTUS_0 : (theme == THEME_VALKENVANIA ? SIM_SPR_VALK_DEAD_TREE_0 : SIM_SPR_PINE_0);
        case TOOL_OAK:               return (theme == THEME_LA_PLAYA) ? SIM_SPR_JOSHUA_TREE_0 : (theme == THEME_VALKENVANIA ? SIM_SPR_VALK_AUTUMN_0 : SIM_SPR_OAK_19);
        case TOOL_PALM:              return SIM_SPR_DESERT_PALM_0;
        case TOOL_FLOWERING:         return SIM_SPR_FLOWERING_22;
        case TOOL_BUSH:              return (theme == THEME_LA_PLAYA) ? SIM_SPR_DESERT_BUSH_0 : (theme == THEME_VALKENVANIA ? SIM_SPR_VALK_BUSH_0 : SIM_SPR_BUSH_LUSH_0);
        case TOOL_FLOWERS:           return SIM_SPR_FLOWERS_0;
        case TOOL_ROCK:              return (theme == THEME_LA_PLAYA) ? SIM_SPR_DESERT_ROCK_0 : (theme == THEME_VALKENVANIA ? SIM_SPR_VALK_TOMBSTONE_0 : SIM_SPR_ROCK_GRANITE_0);
        case TOOL_FOUNTAIN:          return SIM_SPR_FOUNTAIN_0;
        case TOOL_SNACK_SHACK:       return SIM_SPR_SNACK_SHACK;
        case TOOL_LIGHTHOUSE:        return SIM_SPR_LIGHTHOUSE;
        case TOOL_TV_TOWER:          return SIM_SPR_TV_TOWER;
        case TOOL_CLUBHOUSE:         return (theme == THEME_VALKENVANIA) ? SIM_SPR_CASTLE : SIM_SPR_CLUBHOUSE;
        case TOOL_CADDY_SHACK:       return SIM_SPR_CADDY_SHACK;
        case TOOL_FESTIVAL_TENT:     return SIM_SPR_FESTIVAL_TENT_0;
        case TOOL_JOSHUA_TREE:       return SIM_SPR_JOSHUA_TREE_0;
        case TOOL_CACTUS:            return SIM_SPR_CACTUS_0;
        case TOOL_DESERT_PALM:       return SIM_SPR_DESERT_PALM_0;
        case TOOL_DESERT_ROCK:       return SIM_SPR_DESERT_ROCK_0;
        case TOOL_DESERT_BUSH:       return SIM_SPR_DESERT_BUSH_0;
        case TOOL_DEAD_TREE:         return SIM_SPR_VALK_DEAD_TREE_0;
        case TOOL_AUTUMN_TREE:       return SIM_SPR_VALK_AUTUMN_0;
        case TOOL_TOMBSTONE:         return SIM_SPR_VALK_TOMBSTONE_0;
        case TOOL_THORN_BUSH:        return SIM_SPR_VALK_BUSH_0;
        case TOOL_BRIDGE:            return SIM_SPR_BRIDGE;
        case TOOL_COVERED_BRIDGE:    return SIM_SPR_COVERED_BRIDGE;
        case TOOL_BENCH:             return SIM_SPR_BENCH_0;
        case TOOL_BALL_WASHER:       return SIM_SPR_BALL_WASHER;
        case TOOL_CART:              return SIM_SPR_GOLF_CART_0;
        case TOOL_PRO_SHOP:          return SIM_SPR_PRO_SHOP;
        case TOOL_DRIVING_RANGE:     return SIM_SPR_DRIVING_RANGE;
        case TOOL_RESORT_HOTEL:      return SIM_SPR_RESORT_HOTEL;
        case TOOL_TENNIS_COURT:      return SIM_SPR_TENNIS_COURT;
        case TOOL_MARINA:            return SIM_SPR_MARINA;
        case TOOL_POOL_CABANA:       return SIM_SPR_POOL_CABANA;
        case TOOL_WINDMILL:          return SIM_SPR_WINDMILL;
        case TOOL_GAZEBO:            return SIM_SPR_GAZEBO;
        case TOOL_CHAMP_STATUE:      return SIM_SPR_CHAMP_STATUE;
        case TOOL_CHAPEL:            return SIM_SPR_CHAPEL;
        case TOOL_STONEHENGE:        return SIM_SPR_STONEHENGE;
        case TOOL_CLOCK_TOWER:       return SIM_SPR_CLOCK_TOWER;
        case TOOL_HELIPAD:           return SIM_SPR_HELIPAD;
        case TOOL_GRANDSTAND:        return SIM_SPR_GRANDSTAND;
        case TOOL_HIRE_GREENSKEEPER: return SIM_SPR_STAFF_GK_0;
        case TOOL_HIRE_MARSHAL:      return SIM_SPR_STAFF_MARSHAL_0;
        case TOOL_HIRE_BEV_CART:     return SIM_SPR_BEV_CART_0;
        case TOOL_AUTO_NEXT_HOLE:    return SIM_SPR_CLOCK_TOWER;
        case TOOL_LANDSCAPE_MIX:     return (theme == THEME_LA_PLAYA) ? SIM_SPR_DESERT_PALM_1 : (theme == THEME_VALKENVANIA ? SIM_SPR_VALK_AUTUMN_1 : SIM_SPR_OAK_28);
        default:                     return SIM_SPR_COUNT;
    }
}

/* 5-Tab SimGolf Course & Resort Architect Palettes */
static const BuildTool s_cat_terrain[] = {
    TOOL_FAIRWAY, TOOL_GREEN, TOOL_SAND, TOOL_ROUGH, TOOL_WATER, TOOL_CARTPATH,
    TOOL_RAISE, TOOL_LOWER, TOOL_BULLDOZE
};
static const BuildTool s_cat_course[] = {
    TOOL_TEE, TOOL_PIN, TOOL_BRIDGE, TOOL_COVERED_BRIDGE, TOOL_BENCH,
    TOOL_BALL_WASHER, TOOL_CART, TOOL_AUTO_NEXT_HOLE
};
static const BuildTool s_cat_scenery[] = {
    TOOL_LANDSCAPE_MIX, TOOL_PINE, TOOL_OAK, TOOL_FLOWERING, TOOL_PALM,
    TOOL_BUSH, TOOL_FLOWERS, TOOL_ROCK, TOOL_FOUNTAIN, TOOL_AUTUMN_TREE, TOOL_DEAD_TREE
};
static const BuildTool s_cat_resort[] = {
    TOOL_CLUBHOUSE, TOOL_PRO_SHOP, TOOL_DRIVING_RANGE, TOOL_SNACK_SHACK,
    TOOL_RESORT_HOTEL, TOOL_TENNIS_COURT, TOOL_MARINA, TOOL_POOL_CABANA,
    TOOL_GRANDSTAND, TOOL_HELIPAD, TOOL_CADDY_SHACK
};
static const BuildTool s_cat_landmarks[] = {
    TOOL_WINDMILL, TOOL_CHAPEL, TOOL_GAZEBO, TOOL_STONEHENGE, TOOL_CHAMP_STATUE,
    TOOL_LIGHTHOUSE, TOOL_CLOCK_TOWER, TOOL_TV_TOWER,
    TOOL_HIRE_GREENSKEEPER, TOOL_HIRE_MARSHAL, TOOL_HIRE_BEV_CART
};

static const BuildTool *get_cat_palette(BuildCategory cat, int *out_cnt) {
    switch (cat) {
        case BUILD_CAT_TERRAIN:   *out_cnt = (int)(sizeof(s_cat_terrain) / sizeof(BuildTool));   return s_cat_terrain;
        case BUILD_CAT_COURSE:    *out_cnt = (int)(sizeof(s_cat_course) / sizeof(BuildTool));    return s_cat_course;
        case BUILD_CAT_SCENERY:   *out_cnt = (int)(sizeof(s_cat_scenery) / sizeof(BuildTool));   return s_cat_scenery;
        case BUILD_CAT_RESORT:    *out_cnt = (int)(sizeof(s_cat_resort) / sizeof(BuildTool));    return s_cat_resort;
        case BUILD_CAT_LANDMARKS: *out_cnt = (int)(sizeof(s_cat_landmarks) / sizeof(BuildTool)); return s_cat_landmarks;
        default:                  *out_cnt = (int)(sizeof(s_cat_terrain) / sizeof(BuildTool));   return s_cat_terrain;
    }
}

static const char *short_tool_label(BuildTool bt) {
    switch (bt) {
        case TOOL_FAIRWAY:           return "Fairway";
        case TOOL_GREEN:             return "Green";
        case TOOL_SAND:              return "Bunker";
        case TOOL_ROUGH:             return "Rough";
        case TOOL_WATER:             return "Water";
        case TOOL_CARTPATH:          return "Path";
        case TOOL_RAISE:             return "Raise+";
        case TOOL_LOWER:             return "Lower-";
        case TOOL_BULLDOZE:          return "Clear";
        case TOOL_TEE:               return "PlaceTee";
        case TOOL_PIN:               return "PlacePin";
        case TOOL_BRIDGE:            return "Bridge";
        case TOOL_COVERED_BRIDGE:    return "CovBrdg";
        case TOOL_LANDSCAPE_MIX:     return "AutoMix";
        case TOOL_PINE:              return "Pine";
        case TOOL_OAK:               return "OakGrove";
        case TOOL_PALM:              return "Palm";
        case TOOL_FLOWERING:         return "Blossom";
        case TOOL_BUSH:              return "Shrub";
        case TOOL_FLOWERS:           return "Flowers";
        case TOOL_ROCK:              return "Boulders";
        case TOOL_FOUNTAIN:          return "Fountain";
        case TOOL_AUTUMN_TREE:       return "Maple";
        case TOOL_DEAD_TREE:         return "OldOak";
        case TOOL_BENCH:             return "Bench";
        case TOOL_BALL_WASHER:       return "Washer";
        case TOOL_CART:              return "GolfCart";
        case TOOL_CLUBHOUSE:         return "Clubhse";
        case TOOL_PRO_SHOP:          return "ProShop";
        case TOOL_DRIVING_RANGE:     return "DrvRange";
        case TOOL_SNACK_SHACK:       return "SnackBar";
        case TOOL_RESORT_HOTEL:      return "Hotel";
        case TOOL_TENNIS_COURT:      return "Tennis";
        case TOOL_MARINA:            return "Marina";
        case TOOL_POOL_CABANA:       return "PoolBar";
        case TOOL_GRANDSTAND:        return "Bleacher";
        case TOOL_HELIPAD:           return "Helipad";
        case TOOL_CADDY_SHACK:       return "CaddyShk";
        case TOOL_WINDMILL:          return "Windmill";
        case TOOL_CHAPEL:            return "Chapel";
        case TOOL_GAZEBO:            return "Gazebo";
        case TOOL_STONEHENGE:        return "Stones";
        case TOOL_CHAMP_STATUE:      return "Statue";
        case TOOL_LIGHTHOUSE:        return "Lighthse";
        case TOOL_CLOCK_TOWER:       return "ClockTwr";
        case TOOL_TV_TOWER:          return "TVTower";
        case TOOL_HIRE_GREENSKEEPER: return "+Grnskpr";
        case TOOL_HIRE_MARSHAL:      return "+Marshal";
        case TOOL_HIRE_BEV_CART:     return "+BevCart";
        case TOOL_AUTO_NEXT_HOLE:    return "+NewHole";
        default:                     return "Tool";
    }
}

int32_t gpu_build_cat_at_screen(const GpuRenderContext *rc, int32_t mx, int32_t my) {
    int dock_y = rc->height - 106;
    if (my < dock_y - 34 || my > dock_y - 4) return -1;
    for (int c = 0; c < BUILD_CAT_COUNT; ++c) {
        int bx = 244 + c * 174;
        if (mx >= bx && mx <= bx + 168) return c;
    }
    return -1;
}

int32_t gpu_build_tool_at_screen(const GpuRenderContext *rc, const GolfState *gs, int32_t mx, int32_t my) {
    int dock_y = rc->height - 106;
    int strip_x = 244;
    int strip_w = rc->width - strip_x - 246;
    if (my < dock_y + 8 || my > dock_y + 92 || mx < strip_x || mx > strip_x + strip_w) return -1;
    int slot_w = 78;
    int idx = (mx - strip_x) / slot_w;
    int cnt = 0;
    const BuildTool *pal = get_cat_palette(gs->build_category, &cnt);
    if (idx < 0 || idx >= cnt) return -1;
    return (int32_t)pal[idx];
}

/* ========================================================================= */
/* EARLY-2010S IN-GAME HUD & CONTROL DOCK                                    */
/* ========================================================================= */
void gpu_render_hud(GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;

    /* 1. Top-Left Scorecard / Leaderboard */
    if (rc->show_leaderboard) {
        int lw = 248, lh = (gs->hole_count > 1) ? 188 : 164;
        draw_glass_panel(r, 12, 10, lw, lh, 224, true);
        ui_font_draw(r, UI_FONT_SM, 24, 18, golf_get_tournament_name(gs->theme), 248, 214, 108, 255, true);
        if (gs->hole_count > 1) {
            char row[64];
            snprintf(row, sizeof(row), "9-HOLE CARD  PAR %d  TOT %d", gs->total_par, gs->total_strokes);
            ui_font_draw(r, UI_FONT_SM, 24, 38, row, 194, 216, 238, 255, true);
            for (int h = 0; h < 9; ++h) {
                int col_i = h % 3;
                int row_i = h / 3;
                int bx = 22 + col_i * 76, by = 64 + row_i * 36;
                bool cur = (h == gs->current_hole);
                fill_rect(r, bx, by, 70, 30, cur ? 44 : 24, cur ? 92 : 38, cur ? 132 : 56, 220);
                if (cur) draw_rect_border(r, bx, by, 70, 30, 248, 218, 108, 255);
                if (gs->holes[h].completed) snprintf(row, sizeof(row), "H%d:%d(%d)", h + 1, gs->holes[h].strokes, gs->holes[h].par);
                else snprintf(row, sizeof(row), "H%d P%d", h + 1, gs->holes[h].par);
                ui_font_draw(r, UI_FONT_SM, bx + 6, by + 6, row, cur ? 255 : 220, cur ? 244 : 230, cur ? 156 : 242, 255, true);
            }
        } else {
            char line[64];
            snprintf(line, sizeof(line), "Purse $%d | Par %d", gs->tournament_purse, gs->par);
            ui_font_draw(r, UI_FONT_SM, 24, 38, line, 194, 216, 238, 255, true);
            for (int i = 0; i < 5; ++i) {
                const char *nm = (i == 0) ? "1. Danny Noonan" : gs->rivals[i - 1].name;
                snprintf(line, sizeof(line), "%s", nm);
                ui_font_draw(r, UI_FONT_SM, 24, 60 + i * 19, line,
                             i == 0 ? 150 : 224, i == 0 ? 255 : 232, i == 0 ? 172 : 242, 255, true);
            }
        }
    }

    /* 2. Top-Center Hole Telemetry Pill */
    int hw = 430, hx = W / 2 - hw / 2;
    draw_glass_panel(r, hx, 10, hw, 52, 224, true);
    char htitle[96];
    if (gs->hole_count > 1) {
        snprintf(htitle, sizeof(htitle), "HOLE %d/%d  |  PAR %d  |  %d YDS  |  WIND %d MPH",
                 gs->current_hole + 1, gs->hole_count, gs->par, gs->hole_yards, FROM_FIXED(gs->wind.speed));
    } else {
        snprintf(htitle, sizeof(htitle), "HOLE 1  |  PAR %d  |  %d YDS  |  WIND %d MPH",
                 gs->par, gs->hole_yards, FROM_FIXED(gs->wind.speed));
    }
    ui_font_draw_centered(r, UI_FONT_MD, W / 2, 24, htitle, 248, 248, 252, 255, true);

    /* 3. Top-Right Sid Meier's SimGolf Resort Tycoon Panel */
    int ry = 10, rw_p = 258, rx_p = W - rw_p - 12;
    char fbuf[64];
    draw_glass_panel(r, rx_p, ry, rw_p, 146, 228, true);
    snprintf(fbuf, sizeof(fbuf), "$%d", gs->club_funds);
    ui_font_draw(r, UI_FONT_MD, rx_p + 12, ry + 10, fbuf, 112, 248, 138, 255, true);
#if !defined(GBA_BUILD)
    draw_pill_button(r, rx_p + 126, ry + 10, 26, 22, "-", false, false, 64, 92, 128);
    snprintf(fbuf, sizeof(fbuf), "Fee $%d", gs->green_fee);
    ui_font_draw_centered(r, UI_FONT_SM, rx_p + 188, ry + 12, fbuf, 255, 232, 128, 255, true);
    draw_pill_button(r, rx_p + 222, ry + 10, 26, 22, "+", false, false, 44, 144, 84);

    snprintf(fbuf, sizeof(fbuf), "LEN %d  ACC %d  IMG %d  BTY %d",
             gs->rating_length, gs->rating_accuracy, gs->rating_imagination, gs->rating_scenery);
    ui_font_draw(r, UI_FONT_SM, rx_p + 12, ry + 39, fbuf, 168, 222, 255, 255, true);
    snprintf(fbuf, sizeof(fbuf), "Happy %d%% | GK:%d MSH:%d | Weeds:%d",
             gs->happiness_rating, gs->greenskeeper_count, gs->marshal_count, gs->weed_count);
    ui_font_draw(r, UI_FONT_SM, rx_p + 12, ry + 61, fbuf,
                 gs->weed_count > 6 ? 255 : 224, gs->weed_count > 6 ? 168 : 236, 152, 255, true);

    /* Player Golfer RPG Skill Upgrade Bar */
    snprintf(fbuf, sizeof(fbuf), "Skills(%dpt):", gs->skill_points);
    ui_font_draw(r, UI_FONT_SM, rx_p + 12, ry + 86, fbuf, 248, 218, 108, 255, true);
    char skb[16];
    snprintf(skb, sizeof(skb), "P%d", gs->skill_power);
    draw_pill_button(r, rx_p + 98,  ry + 84, 34, 22, skb, gs->skill_points > 0, false, 48, 142, 86);
    snprintf(skb, sizeof(skb), "A%d", gs->skill_accuracy);
    draw_pill_button(r, rx_p + 136, ry + 84, 34, 22, skb, gs->skill_points > 0, false, 48, 142, 86);
    snprintf(skb, sizeof(skb), "I%d", gs->skill_imagination);
    draw_pill_button(r, rx_p + 174, ry + 84, 34, 22, skb, gs->skill_points > 0, false, 48, 142, 86);
    snprintf(skb, sizeof(skb), "G%d", gs->skill_putting);
    draw_pill_button(r, rx_p + 212, ry + 84, 34, 22, skb, gs->skill_points > 0, false, 48, 142, 86);
#endif
    draw_pill_button(r, rx_p + 10,  ry + 114, 54, 24, "SAVE", false, false, 44, 138, 72);
    draw_pill_button(r, rx_p + 68,  ry + 114, 62, 24, (gs->mode == MODE_BUILD) ? "OVERVIEW" : "BUILD", gs->mode == MODE_BUILD, false, 48, 128, 184);
    draw_pill_button(r, rx_p + 134, ry + 114, 64, 24, gs->shooting_mode ? "3D VIEW" : "PLAY", gs->shooting_mode, false, 44, 158, 86);
    draw_pill_button(r, rx_p + 202, ry + 114, 46, 24, "NEW", false, false, 148, 86, 48);

    /* Minimap Radar */
    if (rc->show_minimap) draw_minimap(rc, gs);

    /* Banner toast */
    if (gs->banner_timer > 0 && gs->banner_text[0]) {
        int32_t btw = 0, bth = 0;
        ui_font_measure(UI_FONT_MD, gs->banner_text, &btw, &bth);
        int bw = btw + 44, bx = W / 2 - bw / 2, by = 72;
        draw_glass_panel(r, bx, by, bw, 36, 228, true);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, by + 7, gs->banner_text, 255, 232, 132, 255, true);
    }

    /* 4. Bottom Late-2010s Frosted-Glass SimGolf Architect & Control Dock */
    int dock_h = 106, dock_y = H - dock_h;
    draw_glass_panel(r, 8, dock_y - 4, W - 16, dock_h, 236, true);

    /* Left Command Cluster */
    draw_pill_button(r, 20,  dock_y + 10, 48, 32, "BLD", gs->mode == MODE_BUILD, false, 48, 132, 184);
    draw_pill_button(r, 72,  dock_y + 10, 50, 32, "CARD", rc->show_leaderboard, false, 52, 128, 92);
    draw_pill_button(r, 126, dock_y + 10, 48, 32, "MAP", rc->show_minimap, false, 52, 128, 92);
    draw_pill_button(r, 178, dock_y + 10, 48, 32, "MUS", rc->lounge_music_on, false, 148, 114, 42);

    draw_pill_button(r, 20,  dock_y + 52, 40, 28, "||", gs->sim_speed == 0, false, 148, 62, 62);
    draw_pill_button(r, 64,  dock_y + 52, 40, 28, "1x", gs->sim_speed == 1, false, 46, 132, 76);
    draw_pill_button(r, 108, dock_y + 52, 40, 28, "2x", gs->sim_speed == 2, false, 46, 132, 76);
    draw_pill_button(r, 152, dock_y + 52, 34, 28, "Z-", false, false, 60, 80, 110);
    draw_pill_button(r, 190, dock_y + 52, 36, 28, "Z+", false, false, 60, 80, 110);

    if (gs->mode == MODE_BUILD) {
        /* 5-Tab SimGolf Architect Category Strip above Dock */
        static const char *cat_labels[BUILD_CAT_COUNT] = {
            "1. TERRAIN", "2. COURSE & TEES", "3. TREES & GROVES", "4. RESORT CLUB", "5. LANDMARKS & STAFF"
        };
        for (int c = 0; c < BUILD_CAT_COUNT; ++c) {
            draw_pill_button(r, 244 + c * 174, dock_y - 34, 168, 28, cat_labels[c],
                             (int)gs->build_category == c, false, 46, 128, 184);
        }

        int cnt = 0;
        const BuildTool *pal = get_cat_palette(gs->build_category, &cnt);
        int strip_x = 244, slot_w = 78;
        int max_vis = (W - strip_x - 246) / slot_w;
        if (max_vis > cnt) max_vis = cnt;
        for (int i = 0; i < max_vis; ++i) {
            BuildTool bt = pal[i];
            int bx = strip_x + i * slot_w;
            bool sel = (gs->current_tool == bt);
            fill_rect(r, bx, dock_y + 8, slot_w - 4, 84, sel ? 48 : 22, sel ? 96 : 34, sel ? 138 : 52, 236);
            draw_rect_border(r, bx, dock_y + 8, slot_w - 4, 84, sel ? 250 : 88, sel ? 218 : 118, sel ? 104 : 150, 240);
            SimSpriteId sid = tool_thumb_sprite(bt, gs->theme);
            int32_t sw = 0, sh = 0;
            SDL_Texture *ttex = (sid < SIM_SPR_COUNT) ? gpu_get_sprite_texture_dir(r, sid, gs->build_dir4, &sw, &sh, NULL, NULL) : NULL;
            if (ttex && sw > 0 && sh > 0) {
                float sc = 42.0f / (float)((sw > sh) ? sw : sh);
                if (sc > 1.0f) sc = 1.0f;
                int tw = (int)(sw * sc), th = (int)(sh * sc);
                SDL_Rect td = { bx + (slot_w - 4 - tw) / 2, dock_y + 11 + (42 - th) / 2, tw, th };
                SDL_RenderCopy(r, ttex, NULL, &td);
            } else {
                /* Crisp terrain color swatch for terrain tools */
                Uint8 sr = 68, sg = 166, sb = 58;
                if (bt == TOOL_GREEN || bt == TOOL_PIN) { sr = 108; sg = 216; sb = 86; }
                else if (bt == TOOL_SAND) { sr = 232; sg = 210; sb = 152; }
                else if (bt == TOOL_ROUGH) { sr = 46; sg = 108; sb = 44; }
                else if (bt == TOOL_WATER) { sr = 42; sg = 118; sb = 186; }
                else if (bt == TOOL_CARTPATH) { sr = 168; sg = 166; sb = 158; }
                else if (bt == TOOL_RAISE) { sr = 136; sg = 188; sb = 96; }
                else if (bt == TOOL_LOWER) { sr = 92; sg = 132; sb = 148; }
                else if (bt == TOOL_BULLDOZE) { sr = 196; sg = 88; sb = 64; }
                fill_rect(r, bx + 16, dock_y + 16, slot_w - 36, 30, sr, sg, sb, 235);
                draw_rect_border(r, bx + 16, dock_y + 16, slot_w - 36, 30, 230, 238, 246, 180);
            }
            ui_font_draw_centered(r, UI_FONT_SM, bx + (slot_w - 4) / 2, dock_y + 54,
                                  short_tool_label(bt), 240, 244, 250, 255, true);
            char cstr[16];
            snprintf(cstr, sizeof(cstr), "$%d", golf_get_tool_cost(bt));
            ui_font_draw_centered(r, UI_FONT_SM, bx + (slot_w - 4) / 2, dock_y + 72,
                                  cstr, 138, 238, 152, 240, true);
        }
        /* Right Controls: PLAY HOLE (PLACE SHOT) + Harmonious Mix / Brush Size / 4-Dir Rotate */
        draw_pill_button(r, W - 234, dock_y - 34, 214, 28, "PLAY HOLE (PLACE SHOT) >>", true, false, 42, 158, 82);
        draw_pill_button(r, W - 234, dock_y + 10, 146, 30,
                         gs->harmonious_build ? "HARMONIOUS: ON" : "HARMONIOUS: OFF",
                         gs->harmonious_build, false, 48, 146, 86);
        static const char *rot_tags[4] = { "ROT:SE", "ROT:SW", "ROT:NW", "ROT:NE" };
        draw_pill_button(r, W - 84,  dock_y + 10, 64, 30, rot_tags[gs->build_dir4 & 3], gs->build_dir4 != 0, false, 154, 112, 42);
        draw_pill_button(r, W - 234, dock_y + 50, 68, 28, "1x1", gs->brush_size == 1, false, 52, 122, 178);
        draw_pill_button(r, W - 161, dock_y + 50, 68, 28, "2x2", gs->brush_size == 2, false, 52, 122, 178);
        draw_pill_button(r, W - 88,  dock_y + 50, 68, 28, "3x3", gs->brush_size == 3, false, 52, 122, 178);
    } else if (!gs->shooting_mode && gs->ball.state == BALL_IDLE) {
        /* SimGolf Resort Overview Dock: Build & Edit OR Click PLAY HOLE to Place Your Shot -> 3D Golfer View! */
        ui_font_draw(r, UI_FONT_MD, 248, dock_y + 14,
                     "SIMGOLF OVERVIEW  |  Scroll, manage fees & click 'BUILD' to edit  |  Click 'PLAY HOLE' to place shot!",
                     244, 226, 144, 255, true);
        int n_vis_h = (gs->hole_count > 1) ? gs->hole_count : 1;
        for (int h = 0; h < n_vis_h; ++h) {
            char hb[16];
            snprintf(hb, sizeof(hb), "H%d", (h + 1) % 100);
            draw_pill_button(r, 248 + h * 46, dock_y + 52, 42, 28, hb, h == gs->current_hole, false, 44, 134, 82);
        }
        int next_bx = 256 + n_vis_h * 46;
        draw_pill_button(r, next_bx, dock_y + 52, 126, 28, "BUILD / EDIT", false, false, 48, 128, 184);
        if (gs->is_career_mode && gs->hole_count < MAX_HOLES) {
            draw_pill_button(r, next_bx + 134, dock_y + 52, 148, 28, "+ BUILD NEXT HOLE", false, false, 46, 122, 184);
        }
        draw_pill_button(r, W - 262, dock_y + 18, 240, 60,
                         (gs->hole_completed && gs->hole_count > 1) ? "NEXT HOLE >>" : "PLAY HOLE (PLACE SHOT) >>",
                         true, false, 42, 158, 82);
    } else {
        /* Overhead Shot-Placement Dock: Move cursor & left-click map to place shot -> enters 3D Behind-Golfer View! */
        for (int s = 0; s < SHOT_SHAPE_COUNT; ++s) {
            draw_pill_button(r, 244 + s * 98, dock_y - 36, 92, 28,
                             golf_get_shot_shape_name((ShotShape)s), (int)gs->shot_shape == s, false, 50, 132, 184);
        }
        ui_font_draw(r, UI_FONT_MD, 248, dock_y + 16,
                     "PLACE YOUR SHOT:  Left-click target on course to lock aim & switch to 3D Behind-Golfer View!",
                     252, 234, 136, 255, true);
        char pinfo[112];
        snprintf(pinfo, sizeof(pinfo),
                 "Hole %d (Par %d, %d yds to pin)  |  Current Lie: %s  |  Edge-scroll or WASD to inspect hazards",
                 gs->current_hole + 1, gs->par, golf_distance_to_pin_yards(gs),
                 golf_get_surface_name(gs->ball.current_surf));
        ui_font_draw(r, UI_FONT_SM, 248, dock_y + 52, pinfo, 192, 220, 244, 255, true);

        draw_pill_button(r, W - 278, dock_y + 18, 162, 60, "3D GOLFER VIEW >>", true, false, 42, 154, 84);
        draw_pill_button(r, W - 108, dock_y + 18, 88,  60, "OVERVIEW", false, false, 64, 92, 128);
    }
}

/* ========================================================================= */
/* EARLY-2010S REFACTORED SPLASH & OPTIONS / SETUP SCREENS                   */
/* ========================================================================= */
void gpu_render_splash(GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;
    (void)gs;

    /* 1. Golden-Hour Sky Gradient */
    int sky_h = (H * 58) / 100;
    for (int y = 0; y < sky_h; y += 2) {
        float t = (float)y / (float)sky_h;
        Uint8 cr = (Uint8)(26.0f * (1 - t) + 236.0f * t);
        Uint8 cg = (Uint8)(72.0f * (1 - t) + 178.0f * t);
        Uint8 cb = (Uint8)(136.0f * (1 - t) + 112.0f * t);
        fill_rect(r, 0, y, W, 2, cr, cg, cb, 255);
    }
    /* Glowing Sun */
    if (s_glow_tex) {
        SDL_SetTextureColorMod(s_glow_tex, 255, 224, 146);
        SDL_SetTextureAlphaMod(s_glow_tex, 190);
        SDL_Rect sun = { W / 2 - 220, sky_h - 260, 440, 440 };
        SDL_RenderCopy(r, s_glow_tex, NULL, &sun);
    }
    /* Drifting soft clouds */
    int cshift = (int)(rc->tick_count / 3);
    for (int c = 0; c < 6; ++c) {
        int cx = ((c * 340 + cshift) % (W + 300)) - 150;
        int cy = 72 + (c % 3) * 48;
        if (s_glow_tex) {
            SDL_SetTextureColorMod(s_glow_tex, 255, 246, 234);
            SDL_SetTextureAlphaMod(s_glow_tex, 95);
            SDL_Rect cr = { cx, cy, 240, 72 };
            SDL_RenderCopy(r, s_glow_tex, NULL, &cr);
        }
    }

    /* 2. Rolling Sunlit Resort Hills & Fairway Diorama */
    for (int y = sky_h - 24; y < H; y += 2) {
        float t = (float)(y - (sky_h - 24)) / (float)(H - (sky_h - 24));
        Uint8 cr = (Uint8)(44.0f * (1 - t) + 28.0f * t);
        Uint8 cg = (Uint8)(134.0f * (1 - t) + 92.0f * t);
        Uint8 cb = (Uint8)(52.0f * (1 - t) + 34.0f * t);
        fill_rect(r, 0, y, W, 2, cr, cg, cb, 255);
    }
    /* Smooth perspective-striped center fairway ribbon */
    int fw_y0 = sky_h + 18;
    int fw_span = H - fw_y0;
    if (fw_span < 1) fw_span = 1;
    for (int y = fw_y0; y < H; y += 2) {
        float t = (float)(y - fw_y0) / (float)fw_span;
        float w_frac = 0.24f + 0.62f * t;
        int sw = (int)((float)W * w_frac);
        int stripe = (int)(powf(t, 0.72f) * 10.0f);
        int shade = (stripe & 1) ? 1 : 0;
        fill_rect(r, W / 2 - sw / 2, y, sw, 2,
                  shade ? 86 : 68, shade ? 176 : 152, shade ? 64 : 48, 185);
    }

    /* 3. Live Late-2010s HD Resort Diorama Assets */
    draw_sprite_dir(rc, SIM_SPR_WINDMILL,     0, (float)(W * 0.11f), (float)(sky_h + 44), 0.78f, true);
    draw_sprite_dir(rc, SIM_SPR_OAK_19,       0, (float)(W * 0.23f), (float)(sky_h + 72), 0.96f, true);
    draw_sprite_dir(rc, SIM_SPR_CLUBHOUSE,    0, (float)(W * 0.50f), (float)(sky_h + 62), 0.98f, true);
    draw_sprite_dir(rc, SIM_SPR_RESORT_HOTEL, 0, (float)(W * 0.81f), (float)(sky_h + 56), 0.76f, true);
    draw_sprite_dir(rc, SIM_SPR_PINE_20,      0, (float)(W * 0.90f), (float)(sky_h + 66), 0.90f, true);
    draw_sprite_dir(rc, SIM_SPR_FLOWERING_22, 0, (float)(W * 0.34f), (float)(sky_h + 88), 0.88f, true);
    draw_sprite_dir(rc, SIM_SPR_GAZEBO,       0, (float)(W * 0.66f), (float)(sky_h + 86), 0.86f, true);
    draw_sprite_dir(rc, SIM_SPR_DANNY_2,      0, (float)(W * 0.29f), (float)(H - 196),    1.35f, true);
    draw_sprite_dir(rc, SIM_SPR_CADDY_0,      0, (float)(W * 0.23f), (float)(H - 188),    1.28f, true);
    draw_sprite_dir(rc, SIM_SPR_BEV_CART,     1, (float)(W * 0.73f), (float)(H - 190),    1.32f, true);

    /* 4. Embossed Metallic Gold Title Crest */
    int crest_w = 610, crest_h = 132, crest_x = W / 2 - crest_w / 2, crest_y = 62;
    draw_glass_panel(r, crest_x, crest_y, crest_w, crest_h, 218, true);
    ui_font_draw_centered(r, UI_FONT_TITLE, W / 2, crest_y + 18, "DUFFER PRO", 252, 216, 86, 255, true);
    ui_font_draw_centered(r, UI_FONT_MD, W / 2, crest_y + 86, "SIMGOLF RESORT TYCOON  &  3D PGA / LINKS EDITION", 220, 236, 252, 255, true);

    /* 5. Four Sleek Glass Mode Cards: SIMGOLF CAREER | 9-HOLE RESORT | PLAY 1 HOLE | SNEAK ON */
    int card_w = 236, card_h = 72, gap = 18;
    int total_w = card_w * 4 + gap * 3;
    int sx = W / 2 - total_w / 2, sy = H - 152;
    const char *titles[4] = { "SIMGOLF CAREER", "9-HOLE RESORT", "PLAY 1 HOLE", "SNEAK ON" };
    const char *subs[4]   = { "1:1 Tycoon & build 1-9", "Giant 96x96 + 3D PGA", "Quick 3D Links match", "Avoid the Ranger!" };
    Uint8 cols[4][3]      = { { 218, 174, 48 }, { 42, 118, 184 }, { 42, 148, 82 }, { 166, 98, 40 } };
    for (int i = 0; i < 4; ++i) {
        int bx = sx + i * (card_w + gap);
        bool hov = (rc->mouse_sx >= bx && rc->mouse_sx <= bx + card_w && rc->mouse_sy >= sy && rc->mouse_sy <= sy + card_h);
        draw_glass_panel(r, bx, sy, card_w, card_h, hov ? 248 : 228, true);
        if (hov) draw_rect_border(r, bx - 1, sy - 1, card_w + 2, card_h + 2, 255, 228, 118, 255);
        fill_rect(r, bx + 10, sy + 12, 8, card_h - 24, cols[i][0], cols[i][1], cols[i][2], 255);
        ui_font_draw(r, UI_FONT_MD, bx + 28, sy + 14, titles[i], 252, 252, 255, 255, true);
        ui_font_draw(r, UI_FONT_SM, bx + 28, sy + 44, subs[i], 198, 218, 238, 255, true);
    }

    ui_font_draw_centered(r, UI_FONT_SM, W / 2, H - 56,
                          "F11 Fullscreen  |  Ctrl+S Save  |  Ctrl+L Load  |  Esc Quit  |  Edge Scroll  |  v" DUFFER_VERSION,
                          218, 230, 242, 230, true);
}

void gpu_render_setup(GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;

    /* Darkened live scenic background */
    gpu_render_splash(rc, gs);
    fill_rect(r, 0, 0, W, H, 6, 12, 22, 188);

    int pw = 920, ph = 668;
    int px = W / 2 - pw / 2, py = H / 2 - ph / 2;
    if (py < 12) py = 12;
    draw_glass_panel(r, px, py, pw, ph, 242, true);

    ui_font_draw_centered(r, UI_FONT_LG, W / 2, py + 18, "COURSE DESIGNER & MATCH SETUP", 252, 222, 108, 255, true);

    /* 1. Course Format Toggle: [ SIMGOLF CAREER ] | [ 1 HOLE ] | [ 9 HOLES (96x96) ] */
    ui_font_draw(r, UI_FONT_MD, px + 36, py + 72, "GAMEPLAY MODE:", 212, 228, 244, 255, true);
    bool is_car = (gs->setup_hole_count == 0);
    bool is9    = (gs->setup_hole_count == 9);
    draw_pill_button(r, px + 230, py + 66, 214, 38, "SIMGOLF CAREER (1->9)", is_car, false, 184, 138, 38);
    draw_pill_button(r, px + 454, py + 66, 184, 38, "1 HOLE  (3D PGA)", (!is9 && !is_car), false, 44, 138, 78);
    draw_pill_button(r, px + 648, py + 66, 236, 38, "9-HOLE RESORT (96x96)", is9, false, 44, 118, 188);

    /* 2. Density Sliders (1..5) */
    static const char *labels[4] = { "TREES & WOODS", "BUSHES & SCRUB", "ROCKS & BOULDERS", "WATER & LAKES" };
    int vals[4] = { gs->tree_scale, gs->bush_scale, gs->rock_scale, gs->water_scale };
    for (int i = 0; i < 4; ++i) {
        int ry = py + 132 + i * 48;
        ui_font_draw(r, UI_FONT_MD, px + 36, ry + 6, labels[i], 222, 232, 244, 255, true);
        int bar_x = px + 260, bar_w = 520;
        fill_rect(r, bar_x, ry + 14, bar_w, 8, 36, 52, 74, 255);
        int fill_w = (vals[i] * bar_w) / 5;
        fill_rect(r, bar_x, ry + 14, fill_w, 8, 72, 188, 108, 255);
        for (int v = 1; v <= 5; ++v) {
            int cx = px + 280 + (v - 1) * 116;
            bool on = (vals[i] == v);
            fill_rect(r, cx - 16, ry + 4, 32, 28, on ? 68 : 30, on ? 168 : 48, on ? 104 : 72, 255);
            draw_rect_border(r, cx - 16, ry + 4, 32, 28, on ? 255 : 108, on ? 232 : 138, on ? 128 : 172, 255);
            char vb[4]; snprintf(vb, sizeof(vb), "%d", v);
            ui_font_draw_centered(r, UI_FONT_SM, cx, ry + 8, vb, 255, 255, 255, 255, true);
        }
    }

    /* 3. Three Visual Theme Cards with ACTUAL Miniature 2x-HD Sprite Previews */
    static const char *t_names[3] = { "BUSHWOOD CC", "LA PLAYA OPEN", "VALKENVANIA" };
    static const char *t_subs[3]  = { "Lush greens & clubhouse", "Burning Man desert oasis", "Haunted castle & twilight" };
    static const SimSpriteId t_prev[3][2] = {
        { SIM_SPR_CLUBHOUSE,   SIM_SPR_PINE_0 },
        { SIM_SPR_BURNING_MAN, SIM_SPR_DESERT_PALM_0 },
        { SIM_SPR_CASTLE,      SIM_SPR_VALK_AUTUMN_0 }
    };
    for (int t = 0; t < 3; ++t) {
        int tx = px + 36 + t * 288, ty = py + 344, tw = 272, th = 210;
        bool sel = ((int)gs->theme == t);
        fill_rect(r, tx, ty, tw, th, sel ? 34 : 18, sel ? 62 : 28, sel ? 88 : 44, 245);
        draw_rect_border(r, tx, ty, tw, th, sel ? 252 : 92, sel ? 218 : 122, sel ? 108 : 158, 255);
        if (sel) draw_rect_border(r, tx + 1, ty + 1, tw - 2, th - 2, 252, 218, 108, 255);
        draw_sprite_dir(rc, t_prev[t][1], 0, (float)(tx + 72),  (float)(ty + 138), 0.62f, false);
        draw_sprite_dir(rc, t_prev[t][0], 0, (float)(tx + 174), (float)(ty + 142), 0.48f, false);
        ui_font_draw_centered(r, UI_FONT_MD, tx + tw / 2, ty + 150, t_names[t], sel ? 255 : 226, sel ? 228 : 234, sel ? 120 : 244, 255, true);
        ui_font_draw_centered(r, UI_FONT_SM, tx + tw / 2, ty + 176, t_subs[t], 188, 208, 232, 255, true);
    }

    /* 4. Bottom Action Buttons */
    int by = py + 584;
    draw_pill_button(r, px + 36,  by, 148, 52, "< BACK", false, false, 64, 84, 112);
    draw_pill_button(r, px + 200, by, 178, 52, "RANDOMIZE", false, false, 48, 112, 152);
    draw_pill_button(r, px + 394, by, 184, 52, golf_save_exists(DEFAULT_SAVE_PATH) ? "LOAD SAVED" : "NO SAVE",
                     golf_save_exists(DEFAULT_SAVE_PATH), false, 144, 108, 42);
    draw_pill_button(r, px + 594, by, 290, 52,
                     is_car ? "OPEN RESORT  >>" : (is9 ? "OPEN 9-HOLE OVERVIEW  >>" : "OPEN COURSE OVERVIEW  >>"),
                     true, false, 42, 152, 78);
}

void gpu_render_frame(GpuRenderContext *rc, const GolfState *gs) {
    rc->tick_count++;
    SDL_SetRenderDrawColor(rc->renderer, 14, 22, 32, 255);
    SDL_RenderClear(rc->renderer);
    if (gs->mode == MODE_SPLASH) {
        gpu_render_splash(rc, gs);
    } else if (gs->mode == MODE_SETUP) {
        gpu_render_setup(rc, gs);
    } else if (gs->mode == MODE_PLAY &&
               (gs->play_cam_mode == PLAY_CAM_LINKS_3D || gs->play_cam_mode == PLAY_CAM_SCOUT_3D)) {
        links3d_render_frame(rc, gs);
    } else {
        gpu_render_world(rc, gs);
        gpu_render_hud(rc, gs);
    }
}

bool gpu_save_screenshot_bmp(SDL_Renderer *renderer, int32_t w, int32_t h, const char *filename) {
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return false;
    if (SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, surf->pixels, surf->pitch) != 0) {
        SDL_FreeSurface(surf);
        return false;
    }
    bool ok = (SDL_SaveBMP(surf, filename) == 0);
    SDL_FreeSurface(surf);
    return ok;
}
