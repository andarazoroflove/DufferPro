#include "links3d_render.h"
#include "gl_ultra.h"
#include "sim_sprites.h"
#include "ui_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#if !SDL_VERSION_ATLEAST(2, 0, 18) && (defined(__linux__) || defined(__APPLE__) || defined(__unix__))
#include <dlfcn.h>
#define L3D_USE_DLSYM 1
#else
#define L3D_USE_DLSYM 0
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ========================================================================= */
/* UNIVERSAL HARDWARE 3D GEOMETRY ACCELERATION (D3D11 / Metal / GL / GLES2)  */
/* - Direct SDL_RenderGeometryRaw on SDL >= 2.0.18 (Windows & macOS)         */
/* - Dynamic dlsym("SDL_RenderGeometryRaw") on Linux/ARM64 RG-353V Mali-G52  */
/* - Automatic 540p software Gouraud fallback for legacy pre-2.0.18 systems  */
/* ========================================================================= */
typedef int (SDLCALL *PFN_L3D_RenderGeometryRaw)(
    SDL_Renderer *renderer,
    SDL_Texture *texture,
    const float *xy, int xy_stride,
    const SDL_Color *color, int color_stride,
    const float *uv, int uv_stride,
    int num_vertices,
    const void *indices, int num_indices, int size_indices);

static PFN_L3D_RenderGeometryRaw s_pfn_geom_raw = NULL;
static bool s_hw_geom_checked = false;

/* Software fallback framebuffer (only allocated if GPU geometry is unavailable) */
#define L3D_SW_W  960
#define L3D_SW_H  540
static SDL_Texture *s_sw_tex = NULL;
static uint32_t    *s_sw_px  = NULL;

/* ========================================================================= */
/* 1024x1024 PROCEDURAL PBR GOLF MATERIAL TEXTURE ATLAS (4x4 x 256x256)      */
/* Each 256x256 cell contains a seamless 192x192 tileable PBR detail map     */
/* surrounded by a 32-px wrapped guard border so bilinear GPU filtering      */
/* never bleeds across material cells at any grazing 3D viewing angle!       */
/* ========================================================================= */
#define ATLAS_SIZE   1024
#define CELL_SIZE    256
#define CELL_PAD     32
#define CELL_INNER   192  /* 256 - 2 * 32 */

typedef enum {
    MAT_FAIRWAY  = 0,   /* Crisp cross-mowed championship bentgrass blades */
    MAT_GREEN    = 1,   /* Stimp-11 double-cut velvety creeping bentgrass */
    MAT_ROUGH    = 2,   /* Deep tufted Kentucky bluegrass / fescue & clover */
    MAT_SAND     = 3,   /* Raked Augusta white silica bunker sand & quartz */
    MAT_WATER    = 4,   /* Dual-caustic refractive water wavelets */
    MAT_CARTPATH = 5,   /* Brushed aggregate concrete / crushed granite */
    MAT_BRIDGE   = 6,   /* Weathered oak timber planks & grain */
    MAT_DESERT   = 7,   /* Mojave sun-baked wind-rippled playa hardpan */
    MAT_MOUNTAIN = 8,   /* Alpine granite & canyon ridge strata */
    MAT_CLOUD    = 9,   /* Soft volumetric cumulus cloud puff (alpha-mapped) */
    MAT_SOLID    = 15   /* Pure opaque white (255,255,255,255) for Gouraud geometry */
} PbrMatCell;

static SDL_Texture *s_pbr_atlas_tex = NULL;
static SDL_Renderer *s_atlas_owner  = NULL;

/* ========================================================================= */
/* PRECOMPUTED 192x192 SOFT SUN-CAST CANOPY & BUILDING GROUND SHADOW MAP     */
/* ========================================================================= */
#define SHMAP_RES 192
static uint8_t     s_shadow_map[SHMAP_RES * SHMAP_RES];
static uint32_t    s_shmap_rev   = 0xFFFFFFFFu;
static CourseTheme s_shmap_theme = (CourseTheme)99;
static int32_t     s_shmap_gw    = 0;
static int32_t     s_shmap_gh    = 0;

/* ========================================================================= */
/* ULTRA 3D LOGARITHMIC FRUSTUM TERRAIN MESH (76 RINGS x 88 COLS)            */
/* ========================================================================= */
#define L3D_NZ      76
#define L3D_NX      88
#define L3D_Z_NEAR  0.36f
#define L3D_Z_FAR   118.0f

typedef struct {
    float wx, wy, wz;
    float sx, sy;
    SDL_Color col;
    uint8_t dom_surf;
    uint8_t water_glint;
} TerrainVert3D;

static float         s_ring_z[L3D_NZ];
static bool          s_rings_ready = false;
static TerrainVert3D s_vgrid[L3D_NZ][L3D_NX];

/* Dynamic 3D Turf Divot / Bunker Sand / Water Splash Impact Particles */
#define MAX_IMPACT_PARTICLES 48
typedef struct {
    bool active;
    float wx, wy, wz;
    float vx, vy, vz;
    uint8_t r, g, b;
    int life, max_life;
    float size;
} ImpactParticle3D;

static ImpactParticle3D s_imp_parts[MAX_IMPACT_PARTICLES];
static BallState s_prev_ball_state = BALL_IDLE;
static uint32_t  s_prev_impact_tick = 0;

/* Cached per-frame 3D camera parameters + smooth flyover state */
typedef struct {
    float cam_x, cam_y, cam_z;   /* World coordinates (x,y in tiles; z in world vertical px) */
    float fwd_x, fwd_y;          /* Horizontal unit forward vector */
    float rgt_x, rgt_y;          /* Horizontal unit right vector */
    float pitch_y_off;           /* Horizon screen-Y in full window coordinates */
    float focal_px;              /* Perspective focal length in full window pixels */
    float fov_tan;               /* Horizontal half-FOV tangent */
} LinksCam3D;

static LinksCam3D s_cam;
static bool  s_fly_active = false;
static float s_fly_x = 0.0f, s_fly_y = 0.0f, s_fly_z = 60.0f;
static float s_fly_fx = 0.0f, s_fly_fy = -1.0f;
static float s_fly_hor_frac = 0.38f;
static bool  s_was_putt_stroke = false;

/* ========================================================================= */
/* COLOR, NOISE & UV MATH                                                    */
/* ========================================================================= */
static inline int clamp_i(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float clamp_f(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline uint32_t pack_argb_a(int a, int r, int g, int b) {
    return ((uint32_t)clamp_i(a, 0, 255) << 24) |
           ((uint32_t)clamp_i(r, 0, 255) << 16) |
           ((uint32_t)clamp_i(g, 0, 255) << 8)  |
           (uint32_t)clamp_i(b, 0, 255);
}

static inline uint32_t pack_argb(int r, int g, int b) {
    return 0xFF000000u |
           ((uint32_t)clamp_i(r, 0, 255) << 16) |
           ((uint32_t)clamp_i(g, 0, 255) << 8)  |
           (uint32_t)clamp_i(b, 0, 255);
}

static inline SDL_Color argb_to_sdl(uint32_t c, Uint8 alpha) {
    SDL_Color sc;
    sc.r = (Uint8)((c >> 16) & 0xFFu);
    sc.g = (Uint8)((c >> 8)  & 0xFFu);
    sc.b = (Uint8)(c         & 0xFFu);
    sc.a = alpha;
    return sc;
}

static inline uint32_t lerp_rgb32(uint32_t c0, uint32_t c1, int t256) {
    if (t256 <= 0) return c0;
    if (t256 >= 256) return c1;
    int inv = 256 - t256;
    int r = ((((int)(c0 >> 16) & 0xFF) * inv) + (((int)(c1 >> 16) & 0xFF) * t256)) >> 8;
    int g = ((((int)(c0 >> 8)  & 0xFF) * inv) + (((int)(c1 >> 8)  & 0xFF) * t256)) >> 8;
    int b = ((((int)c0         & 0xFF) * inv) + (((int)c1          & 0xFF) * t256)) >> 8;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t hash_u32(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Periodic tileable 2D value noise with period `per` for seamless procedural PBR textures */
static float tile_noise_2d(float x, float y, int per) {
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    int x0 = ((ix % per) + per) % per;
    int y0 = ((iy % per) + per) % per;
    int x1 = (x0 + 1) % per;
    int y1 = (y0 + 1) % per;
    float n00 = ((float)(hash_u32(x0, y0) & 1023u) / 511.5f) - 1.0f;
    float n10 = ((float)(hash_u32(x1, y0) & 1023u) / 511.5f) - 1.0f;
    float n01 = ((float)(hash_u32(x0, y1) & 1023u) / 511.5f) - 1.0f;
    float n11 = ((float)(hash_u32(x1, y1) & 1023u) / 511.5f) - 1.0f;
    float nx0 = n00 + (n10 - n00) * fx;
    float nx1 = n01 + (n11 - n01) * fx;
    return nx0 + (nx1 - nx0) * fy;
}

/* Smooth 2D value noise in [-1..+1] for organic fairway/bunker contour splatting */
static float value_noise_2d(float x, float y) {
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float n00 = ((float)(hash_u32(ix,     iy)     & 1023u) / 511.5f) - 1.0f;
    float n10 = ((float)(hash_u32(ix + 1, iy)     & 1023u) / 511.5f) - 1.0f;
    float n01 = ((float)(hash_u32(ix,     iy + 1) & 1023u) / 511.5f) - 1.0f;
    float n11 = ((float)(hash_u32(ix + 1, iy + 1) & 1023u) / 511.5f) - 1.0f;
    float nx0 = n00 + (n10 - n00) * fx;
    float nx1 = n01 + (n11 - n01) * fx;
    return nx0 + (nx1 - nx0) * fy;
}

/* C0-continuous triangle wave in [0..1] — eliminates UV wrap discontinuities across triangles! */
static inline float tri_wave01(float t) {
    float a = fabsf(t);
    float m = a - floorf(a * 0.5f) * 2.0f; /* fmod(a, 2.0) */
    return 1.0f - fabsf(m - 1.0f);
}

static inline void cell_uv(PbrMatCell cell, float tu01, float tv01, float *out_u, float *out_v) {
    int cx = ((int)cell) & 3;
    int cy = (((int)cell) >> 2) & 3;
    float px = (float)(cx * CELL_SIZE + CELL_PAD) + tu01 * (float)CELL_INNER;
    float py = (float)(cy * CELL_SIZE + CELL_PAD) + tv01 * (float)CELL_INNER;
    *out_u = px * (1.0f / (float)ATLAS_SIZE);
    *out_v = py * (1.0f / (float)ATLAS_SIZE);
}

static inline int32_t active_w3d(const GolfState *gs) {
    return (gs && gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
}
static inline int32_t active_h3d(const GolfState *gs) {
    return (gs && gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
}

/* ========================================================================= */
/* BAKE 1024x1024 PROCEDURAL PBR GOLF SURFACE ATLAS                          */
/* Neutral luminance micro-detail centered near ~242 so GPU vertex color *   */
/* texture modulation yields rich close-up grass blades, sand furrows, wood  */
/* planks, aggregate gravel, water caustics, and soft volumetric clouds!     */
/* ========================================================================= */
static void write_atlas_cell_padded(uint32_t *atlas, PbrMatCell cell, const uint32_t *inner) {
    int cx0 = (((int)cell) & 3) * CELL_SIZE;
    int cy0 = ((((int)cell) >> 2) & 3) * CELL_SIZE;
    for (int py = 0; py < CELL_SIZE; ++py) {
        int iy = ((py - CELL_PAD) % CELL_INNER + CELL_INNER) % CELL_INNER;
        uint32_t *dst_row = &atlas[(cy0 + py) * ATLAS_SIZE + cx0];
        for (int px = 0; px < CELL_SIZE; ++px) {
            int ix = ((px - CELL_PAD) % CELL_INNER + CELL_INNER) % CELL_INNER;
            dst_row[px] = inner[iy * CELL_INNER + ix];
        }
    }
}

static void build_pbr_atlas(SDL_Renderer *renderer) {
    if (!renderer) return;
    if (s_pbr_atlas_tex && s_atlas_owner == renderer) return;
    if (s_pbr_atlas_tex) {
        SDL_DestroyTexture(s_pbr_atlas_tex);
        s_pbr_atlas_tex = NULL;
    }

    uint32_t *atlas = (uint32_t *)malloc((size_t)ATLAS_SIZE * ATLAS_SIZE * sizeof(uint32_t));
    uint32_t *inner = (uint32_t *)malloc((size_t)CELL_INNER * CELL_INNER * sizeof(uint32_t));
    if (!atlas || !inner) {
        free(atlas);
        free(inner);
        return;
    }
    for (size_t i = 0; i < (size_t)ATLAS_SIZE * ATLAS_SIZE; ++i) atlas[i] = 0xFFFFFFFFu;

    /* 0. MAT_FAIRWAY: Cross-cut championship bentgrass turf blades & morning dew micro-sheen */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float blade1 = tile_noise_2d(fx * 48.0f + fy * 12.0f, fy * 96.0f, 48);
            float blade2 = tile_noise_2d(fx * 96.0f, fy * 48.0f - fx * 12.0f, 48);
            float tuft   = tile_noise_2d(fx * 16.0f, fy * 16.0f, 16);
            int spk = ((hash_u32(x * 7 + 13, y * 11 + 5) & 31u) == 0u) ? 10 : 0;
            int lum = 240 + (int)(blade1 * 13.0f + blade2 * 9.0f + tuft * 7.0f) + spk;
            inner[y * CELL_INNER + x] = pack_argb(lum - 3, lum + 2, lum - 5);
        }
    }
    write_atlas_cell_padded(atlas, MAT_FAIRWAY, inner);

    /* 1. MAT_GREEN: Stimp-11 double-cut velvety creeping bentgrass putting nap */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float nap1 = tile_noise_2d(fx * 96.0f, fy * 96.0f, 96);
            float nap2 = tile_noise_2d(fx * 32.0f, fy * 32.0f, 32);
            int fine = ((int)(hash_u32(x, y) & 7u) - 3);
            int lum = 243 + (int)(nap1 * 8.0f + nap2 * 5.0f) + fine;
            inner[y * CELL_INNER + x] = pack_argb(lum - 2, lum + 2, lum - 3);
        }
    }
    write_atlas_cell_padded(atlas, MAT_GREEN, inner);

    /* 2. MAT_ROUGH: Deep tufted Kentucky bluegrass / fescue clumps & clover micro-flecks */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float clump = tile_noise_2d(fx * 24.0f, fy * 24.0f, 24);
            float stalk = tile_noise_2d(fx * 72.0f, fy * 36.0f, 36);
            float root  = tile_noise_2d(fx * 12.0f + 3.0f, fy * 12.0f + 7.0f, 12);
            int clover = ((hash_u32(x * 3, y * 5) & 63u) == 0u) ? 14 : 0;
            int lum = 234 + (int)(clump * 20.0f + stalk * 14.0f + root * 10.0f) + clover;
            inner[y * CELL_INNER + x] = pack_argb(lum - 4, lum + 3, lum - 6);
        }
    }
    write_atlas_cell_padded(atlas, MAT_ROUGH, inner);

    /* 3. MAT_SAND: Raked Augusta white silica bunker sand furrows & quartz crystal sparkle */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float warp = tile_noise_2d(fx * 8.0f, fy * 8.0f, 8) * 0.35f;
            float rake = sinf((fx * 14.0f + fy * 10.0f + warp) * 2.0f * (float)M_PI);
            float grain = tile_noise_2d(fx * 96.0f, fy * 96.0f, 96);
            int quartz = ((hash_u32(x * 17, y * 23) & 31u) == 0u) ? 13 : 0;
            int lum = 240 + (int)(rake * 11.0f + grain * 9.0f) + quartz;
            inner[y * CELL_INNER + x] = pack_argb(lum + 2, lum, lum - 4);
        }
    }
    write_atlas_cell_padded(atlas, MAT_SAND, inner);

    /* 4. MAT_WATER: Dual-caustic refractive water wavelets */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float w1 = sinf((fx * 6.0f + fy * 4.0f) * 2.0f * (float)M_PI +
                            tile_noise_2d(fx * 12.0f, fy * 12.0f, 12) * 2.2f);
            float w2 = cosf((fx * 5.0f - fy * 7.0f) * 2.0f * (float)M_PI +
                            tile_noise_2d(fx * 16.0f + 4.0f, fy * 16.0f, 16) * 2.0f);
            float caust = fabsf(w1 + w2) * 0.5f;
            int lum = 232 + (int)(caust * 24.0f);
            inner[y * CELL_INNER + x] = pack_argb(lum - 6, lum, lum + 6);
        }
    }
    write_atlas_cell_padded(atlas, MAT_WATER, inner);

    /* 5. MAT_CARTPATH: Brushed aggregate concrete & crushed granite pebble grain */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float agg = tile_noise_2d(fx * 64.0f, fy * 64.0f, 64);
            float mac = tile_noise_2d(fx * 16.0f, fy * 16.0f, 16);
            int sp = ((int)(hash_u32(x * 13, y * 19) & 15u) - 7);
            int lum = 240 + (int)(agg * 11.0f + mac * 7.0f) + sp;
            inner[y * CELL_INNER + x] = pack_argb(lum, lum, lum - 1);
        }
    }
    write_atlas_cell_padded(atlas, MAT_CARTPATH, inner);

    /* 6. MAT_BRIDGE: Weathered oak timber planks, wood grain & plank seams */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        int plank_y = y % 24;
        bool seam = (plank_y == 0 || plank_y == 23);
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float fiber = tile_noise_2d(fx * 96.0f, fy * 16.0f, 16);
            int lum = seam ? 176 : (240 + (int)(fiber * 15.0f));
            inner[y * CELL_INNER + x] = pack_argb(lum + 3, lum - 1, lum - 6);
        }
    }
    write_atlas_cell_padded(atlas, MAT_BRIDGE, inner);

    /* 7. MAT_DESERT: Mojave wind-rippled playa hardpan & mineral pebbles */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float rip = sinf((fx * 8.0f + tile_noise_2d(fx * 12.0f, fy * 12.0f, 12) * 0.45f) * 2.0f * (float)M_PI);
            float grit = tile_noise_2d(fx * 48.0f, fy * 48.0f, 48);
            int peb = ((hash_u32(x * 29, y * 31) & 31u) == 0u) ? -18 : 0;
            int lum = 239 + (int)(rip * 10.0f + grit * 12.0f) + peb;
            inner[y * CELL_INNER + x] = pack_argb(lum + 3, lum, lum - 4);
        }
    }
    write_atlas_cell_padded(atlas, MAT_DESERT, inner);

    /* 8. MAT_MOUNTAIN: Craggy alpine granite ridges & canyon strata */
    for (int y = 0; y < CELL_INNER; ++y) {
        float fy = (float)y / (float)CELL_INNER;
        for (int x = 0; x < CELL_INNER; ++x) {
            float fx = (float)x / (float)CELL_INNER;
            float crag = tile_noise_2d(fx * 32.0f, fy * 16.0f, 16);
            float strata = sinf((fy * 10.0f + crag * 0.4f) * 2.0f * (float)M_PI);
            float scree = tile_noise_2d(fx * 64.0f, fy * 64.0f, 64);
            int lum = 236 + (int)(crag * 18.0f + strata * 9.0f + scree * 9.0f);
            inner[y * CELL_INNER + x] = pack_argb(lum, lum, lum + 2);
        }
    }
    write_atlas_cell_padded(atlas, MAT_MOUNTAIN, inner);

    /* 9. MAT_CLOUD: Billowy radial volumetric cumulus puff (zero-wrapped alpha border!) */
    {
        int cx0 = (((int)MAT_CLOUD) & 3) * CELL_SIZE;
        int cy0 = ((((int)MAT_CLOUD) >> 2) & 3) * CELL_SIZE;
        for (int py = 0; py < CELL_SIZE; ++py) {
            float ny = ((float)py - 127.5f) / 96.0f;
            for (int px = 0; px < CELL_SIZE; ++px) {
                float nx = ((float)px - 127.5f) / 96.0f;
                float r2 = nx * nx + ny * ny * 1.35f;
                if (r2 >= 1.0f) {
                    atlas[(cy0 + py) * ATLAS_SIZE + cx0 + px] = 0x00FFFFFFu;
                } else {
                    float base_a = (1.0f - r2);
                    base_a = base_a * base_a;
                    float billow = value_noise_2d((float)px * 0.045f + 3.1f, (float)py * 0.045f + 7.4f) * 0.30f +
                                   value_noise_2d((float)px * 0.10f, (float)py * 0.10f) * 0.15f;
                    float a = clamp_i((int)((base_a * (0.85f + billow)) * 235.0f), 0, 235);
                    /* Sunlit upper cloud crown, soft silver-blue cloud base */
                    int top_lit = clamp_i(244 - (int)((ny + 0.5f) * 26.0f + billow * -18.0f), 198, 255);
                    atlas[(cy0 + py) * ATLAS_SIZE + cx0 + px] = pack_argb_a((int)a, top_lit, top_lit, clamp_i(top_lit + 5, 0, 255));
                }
            }
        }
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    s_pbr_atlas_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                        SDL_TEXTUREACCESS_STATIC, ATLAS_SIZE, ATLAS_SIZE);
    if (s_pbr_atlas_tex) {
        SDL_UpdateTexture(s_pbr_atlas_tex, NULL, atlas, ATLAS_SIZE * 4);
        SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_NONE);
        s_atlas_owner = renderer;
    }

    free(inner);
    free(atlas);
}

static bool renderer_use_hw_geom(SDL_Renderer *renderer) {
    if (!renderer || !s_pfn_geom_raw) return false;
    if (SDL_getenv("L3D_FORCE_HW_GEOM")) return true;
    SDL_RendererInfo rinfo;
    if (SDL_GetRendererInfo(renderer, &rinfo) == 0) {
        if ((rinfo.flags & SDL_RENDERER_ACCELERATED) != 0) return true;
        return false; /* Pure CPU SDL_RENDERER_SOFTWARE runs 50x faster on our dedicated SW Gouraud path! */
    }
    return true;
}

/* ========================================================================= */
/* LIFECYCLE & HARDWARE CAPABILITY DETECTION                                 */
/* ========================================================================= */
static void init_frustum_rings(void) {
    if (s_rings_ready) return;
    float ratio = L3D_Z_FAR / L3D_Z_NEAR;
    for (int iz = 0; iz < L3D_NZ; ++iz) {
        float t = (float)iz / (float)(L3D_NZ - 1);
        s_ring_z[iz] = L3D_Z_NEAR * powf(ratio, t);
    }
    s_rings_ready = true;
}

bool links3d_init(SDL_Renderer *renderer) {
    init_frustum_rings();

    if (!s_hw_geom_checked) {
        s_hw_geom_checked = true;
#if SDL_VERSION_ATLEAST(2, 0, 18)
        s_pfn_geom_raw = &SDL_RenderGeometryRaw;
#elif L3D_USE_DLSYM
        {
            void *self_dl = dlopen(NULL, RTLD_LAZY);
            if (self_dl) {
                union {
                    void *obj;
                    PFN_L3D_RenderGeometryRaw fn;
                } u;
                u.obj = dlsym(self_dl, "SDL_RenderGeometryRaw");
                s_pfn_geom_raw = u.fn;
            }
        }
#endif
    }

    if (renderer) {
        build_pbr_atlas(renderer);
    }

    if (!s_pfn_geom_raw) {
        if (!s_sw_px) {
            s_sw_px = (uint32_t *)malloc((size_t)L3D_SW_W * L3D_SW_H * sizeof(uint32_t));
            if (!s_sw_px) return false;
        }
        if (!s_sw_tex && renderer) {
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
            s_sw_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, L3D_SW_W, L3D_SW_H);
        }
    }
    return true;
}

void links3d_shutdown(void) {
    gl_ultra_shutdown();
    if (s_pbr_atlas_tex) {
        SDL_DestroyTexture(s_pbr_atlas_tex);
        s_pbr_atlas_tex = NULL;
    }
    s_atlas_owner = NULL;
    if (s_sw_tex) {
        SDL_DestroyTexture(s_sw_tex);
        s_sw_tex = NULL;
    }
    if (s_sw_px) {
        free(s_sw_px);
        s_sw_px = NULL;
    }
}

/* ========================================================================= */
/* SMOOTH HEIGHTFIELD, NORMALS & SOFT CANOPY SHADOW MAP                      */
/* ========================================================================= */
static float sample_height_3d(const GolfState *gs, float wx, float wy) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        if (gs->theme == THEME_LA_PLAYA) {
            /* Gentle rolling outer Mojave dunes instead of a sudden flat drop */
            return 16.0f + sinf(wx * 0.14f) * 4.5f + cosf(wy * 0.11f) * 3.5f;
        }
        return -5.5f;
    }
    return (float)golf_get_ground_z_smooth(gs, wx, wy) / (float)FIXED_ONE;
}

static int shadow_caster_weight(uint8_t feat, float *out_len, float *out_rad) {
    switch (feat) {
        case FEAT_PINE:
        case FEAT_OAK:
        case FEAT_PALM:
        case FEAT_FLOWERING:
        case FEAT_JOSHUA_TREE:
        case FEAT_DESERT_PALM:
        case FEAT_DEAD_TREE:
        case FEAT_AUTUMN_TREE:
            *out_len = 1.65f; *out_rad = 0.82f; return 132;
        case FEAT_CACTUS:
            *out_len = 1.25f; *out_rad = 0.48f; return 105;
        case FEAT_CLUBHOUSE:
        case FEAT_RESORT_HOTEL:
            *out_len = 2.60f; *out_rad = 1.85f; return 164;
        case FEAT_PRO_SHOP:
        case FEAT_DRIVING_RANGE:
        case FEAT_GRANDSTAND:
        case FEAT_WINDMILL:
        case FEAT_CHAPEL:
        case FEAT_LIGHTHOUSE:
        case FEAT_TV_TOWER:
            *out_len = 2.10f; *out_rad = 1.25f; return 148;
        case FEAT_CADDY_SHACK:
        case FEAT_SNACK_SHACK:
        case FEAT_GAZEBO:
        case FEAT_POOL_CABANA:
        case FEAT_COVERED_BRIDGE:
        case FEAT_CLOCK_TOWER:
        case FEAT_FESTIVAL_TENT:
            *out_len = 1.40f; *out_rad = 0.95f; return 124;
        default:
            *out_len = 0.0f; *out_rad = 0.0f; return 0;
    }
}

static void ensure_shadow_map_3d(const GolfState *gs) {
    int32_t gw = active_w3d(gs), gh = active_h3d(gs);
    if (s_shmap_rev == gs->terrain_rev && s_shmap_theme == gs->theme &&
        s_shmap_gw == gw && s_shmap_gh == gh) {
        return;
    }
    s_shmap_rev   = gs->terrain_rev;
    s_shmap_theme = gs->theme;
    s_shmap_gw    = gw;
    s_shmap_gh    = gh;

    memset(s_shadow_map, 0, sizeof(s_shadow_map));
    float sx_scale = (float)SHMAP_RES / (float)gw;
    float sy_scale = (float)SHMAP_RES / (float)gh;

    /* Golden-hour sun casts soft elongated canopy shadows along (+0.74, +0.52) */
    const float sun_dx = 0.74f;
    const float sun_dy = 0.52f;

    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            uint8_t feat = gs->grid[gx][gy].feature;
            if (feat == FEAT_NONE) continue;
            if (feat == FEAT_CLUBHOUSE && !(gs->has_clubhouse && gx == gs->clubhouse_gx && gy == gs->clubhouse_gy)) continue;
            float slen = 0.0f, srad = 0.0f;
            int weight = shadow_caster_weight(feat, &slen, &srad);
            if (weight <= 0) continue;

            float ox = (float)gx + 0.5f + ((feat == FEAT_CLUBHOUSE) ? 1.1f : 0.0f);
            float oy = (float)gy + 0.5f + ((feat == FEAT_CLUBHOUSE) ? 0.9f : 0.0f);

            for (int step = 1; step <= 6; ++step) {
                float f = (float)step / 6.0f;
                float cx = ox + sun_dx * slen * f;
                float cy = oy + sun_dy * slen * f;
                float rad = srad * (0.72f + 0.36f * f);
                int px0 = clamp_i((int)((cx - rad) * sx_scale), 0, SHMAP_RES - 1);
                int px1 = clamp_i((int)((cx + rad) * sx_scale), 0, SHMAP_RES - 1);
                int py0 = clamp_i((int)((cy - rad) * sy_scale), 0, SHMAP_RES - 1);
                int py1 = clamp_i((int)((cy + rad) * sy_scale), 0, SHMAP_RES - 1);
                float inv_r2 = 1.0f / (rad * rad + 0.001f);
                int step_w = (weight * (8 - step)) / 7;

                for (int py = py0; py <= py1; ++py) {
                    float wy = ((float)py + 0.5f) / sy_scale;
                    for (int px = px0; px <= px1; ++px) {
                        float wx = ((float)px + 0.5f) / sx_scale;
                        float d2 = ((wx - cx) * (wx - cx) + (wy - cy) * (wy - cy)) * inv_r2;
                        if (d2 < 1.0f) {
                            int val = (int)((1.0f - d2) * (float)step_w);
                            if (val > (int)s_shadow_map[py * SHMAP_RES + px]) {
                                s_shadow_map[py * SHMAP_RES + px] = (uint8_t)clamp_i(val, 0, 175);
                            }
                        }
                    }
                }
            }
        }
    }

    /* 1-pass separable 3x3 box blur for silky penumbra edges */
    static uint8_t tmp_sh[SHMAP_RES * SHMAP_RES];
    for (int y = 0; y < SHMAP_RES; ++y) {
        int ym = (y > 0) ? (y - 1) : 0;
        int yp = (y + 1 < SHMAP_RES) ? (y + 1) : (SHMAP_RES - 1);
        for (int x = 0; x < SHMAP_RES; ++x) {
            int xm = (x > 0) ? (x - 1) : 0;
            int xp = (x + 1 < SHMAP_RES) ? (x + 1) : (SHMAP_RES - 1);
            int sum = (int)s_shadow_map[y * SHMAP_RES + x] * 4 +
                      (int)s_shadow_map[y * SHMAP_RES + xm] * 2 +
                      (int)s_shadow_map[y * SHMAP_RES + xp] * 2 +
                      (int)s_shadow_map[ym * SHMAP_RES + x] * 2 +
                      (int)s_shadow_map[yp * SHMAP_RES + x] * 2 +
                      (int)s_shadow_map[ym * SHMAP_RES + xm] +
                      (int)s_shadow_map[ym * SHMAP_RES + xp] +
                      (int)s_shadow_map[yp * SHMAP_RES + xm] +
                      (int)s_shadow_map[yp * SHMAP_RES + xp];
            tmp_sh[y * SHMAP_RES + x] = (uint8_t)(sum >> 4);
        }
    }
    memcpy(s_shadow_map, tmp_sh, sizeof(s_shadow_map));
}

static float sample_shadow_map_3d(const GolfState *gs, float wx, float wy) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx <= 0.0f || wy <= 0.0f || wx >= (float)gw || wy >= (float)gh) return 0.0f;
    float fx = (wx / (float)gw) * (float)SHMAP_RES - 0.5f;
    float fy = (wy / (float)gh) * (float)SHMAP_RES - 0.5f;
    int x0 = clamp_i((int)floorf(fx), 0, SHMAP_RES - 1);
    int y0 = clamp_i((int)floorf(fy), 0, SHMAP_RES - 1);
    int x1 = (x0 + 1 < SHMAP_RES) ? (x0 + 1) : x0;
    int y1 = (y0 + 1 < SHMAP_RES) ? (y0 + 1) : y0;
    float tx = fx - floorf(fx);
    float ty = fy - floorf(fy);
    if (tx < 0.0f) tx = 0.0f; else if (tx > 1.0f) tx = 1.0f;
    if (ty < 0.0f) ty = 0.0f; else if (ty > 1.0f) ty = 1.0f;
    float s0 = (float)s_shadow_map[y0 * SHMAP_RES + x0] * (1.0f - tx) + (float)s_shadow_map[y0 * SHMAP_RES + x1] * tx;
    float s1 = (float)s_shadow_map[y1 * SHMAP_RES + x0] * (1.0f - tx) + (float)s_shadow_map[y1 * SHMAP_RES + x1] * tx;
    return ((s0 * (1.0f - ty) + s1 * ty) / 255.0f) * 0.44f;
}

/* ========================================================================= */
/* 3D CAMERA CHOREOGRAPHY & PROJECTION                                       */
/* ========================================================================= */
static void setup_camera_3d(const GpuRenderContext *rc, const GolfState *gs) {
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    float air_h = (float)(gs->ball.z - gs->ball.ground_z) / (float)FIXED_ONE;
    if (air_h < 0.0f) air_h = 0.0f;
    float bz = bgz + air_h;

    float g_wx = (float)gs->golfer.x / (float)FIXED_ONE;
    float g_wy = (float)gs->golfer.y / (float)FIXED_ONE;
    float g_gz = sample_height_3d(gs, g_wx, g_wy);

    float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
    float ty = (float)gs->aim_target_y / (float)FIXED_ONE;

    float adx = tx - bx;
    float ady = ty - by;
    float adl = sqrtf(adx * adx + ady * ady);
    float fx, fy;
    if (adl > 0.02f) {
        fx = adx / adl;
        fy = ady / adl;
    } else {
        float ang_rad = ((float)gs->aim_angle / 256.0f) * 2.0f * (float)M_PI;
        fx = cosf(ang_rad);
        fy = sinf(ang_rad);
    }
    float rx = -fy;
    float ry = fx;

    bool ball_moving = (gs->ball.state == BALL_IN_FLIGHT ||
                        gs->ball.state == BALL_BOUNCING  ||
                        gs->ball.state == BALL_ROLLING);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);

    if (gs->has_pending_shot) {
        s_was_putt_stroke = (gs->current_club == CLUB_PT);
    } else if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed) {
        s_was_putt_stroke = is_putting;
    }

    if (gs->play_cam_mode == PLAY_CAM_SCOUT_3D && gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0) {
        s_fly_active = false;
        float px = (float)gs->pin_gx + 0.5f;
        float py = (float)gs->pin_gy + 0.5f;
        float dx = px - tx, dy = py - ty;
        float dl = sqrtf(dx * dx + dy * dy);
        if (dl > 0.8f) { fx = dx / dl; fy = dy / dl; rx = -fy; ry = fx; }
        float tgz = sample_height_3d(gs, tx, ty);
        s_cam.cam_x = tx - fx * 4.8f;
        s_cam.cam_y = ty - fy * 4.8f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = ((tgz > cgz) ? tgz : cgz) + 62.0f;
        s_cam.pitch_y_off = (float)rc->height * 0.35f;
    } else if (ball_moving || gs->post_shot_settle_ticks > 0 || gs->hole_completed) {
        if (s_was_putt_stroke && !gs->hole_completed) {
            float px = (float)gs->pin_gx + 0.5f;
            float py = (float)gs->pin_gy + 0.5f;
            float pdx = px - g_wx, pdy = py - g_wy;
            float pdl = sqrtf(pdx * pdx + pdy * pdy);
            if (pdl > 0.05f) { fx = pdx / pdl; fy = pdy / pdl; }
            float bdx = bx - g_wx, bdy = by - g_wy;
            float bdl = sqrtf(bdx * bdx + bdy * bdy);
            if (bdl > 0.25f) {
                fx = fx * 0.45f + (bdx / bdl) * 0.55f;
                fy = fy * 0.45f + (bdy / bdl) * 0.55f;
                float fl = sqrtf(fx * fx + fy * fy);
                if (fl > 0.01f) { fx /= fl; fy /= fl; }
            }
            rx = -fy; ry = fx;
            s_cam.cam_x = g_wx - fx * 2.50f - rx * 0.14f;
            s_cam.cam_y = g_wy - fy * 2.50f - ry * 0.14f;
            float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
            s_cam.cam_z = g_gz + 23.0f;
            if (s_cam.cam_z < cgz + 12.0f) s_cam.cam_z = cgz + 12.0f;
            float extra_z = s_cam.cam_z - (g_gz + 23.0f);
            s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.4f;
            s_fly_active = false;
        } else {
            float shot_dx = bx - g_wx;
            float shot_dy = by - g_wy;
            float shot_dl = sqrtf(shot_dx * shot_dx + shot_dy * shot_dy);
            float vx = (float)gs->ball.vx / (float)FIXED_ONE;
            float vy = (float)gs->ball.vy / (float)FIXED_ONE;
            float v_len = sqrtf(vx * vx + vy * vy);

            float dir_x = s_fly_active ? s_fly_fx : fx;
            float dir_y = s_fly_active ? s_fly_fy : fy;
            if (ball_moving && v_len > 0.004f) {
                dir_x = vx / v_len;
                dir_y = vy / v_len;
            } else if (shot_dl > 0.35f) {
                dir_x = shot_dx / shot_dl;
                dir_y = shot_dy / shot_dl;
            }

            float tee_cam_x = g_wx - dir_x * 3.65f - (-dir_y) * 0.18f;
            float tee_cam_y = g_wy - dir_y * 3.65f - ( dir_x) * 0.18f;
            float tee_cgz   = sample_height_3d(gs, tee_cam_x, tee_cam_y);
            float tee_cam_z = g_gz + 37.0f;
            if (tee_cam_z < tee_cgz + 15.0f) tee_cam_z = tee_cgz + 15.0f;

            if (gs->post_impact_ticks <= 15 && ball_moving) {
                fx = dir_x; fy = dir_y;
                rx = -fy;   ry = fx;
                s_cam.cam_x = tee_cam_x;
                s_cam.cam_y = tee_cam_y;
                s_cam.cam_z = tee_cam_z;
                float lift = (float)gs->post_impact_ticks * 0.0035f;
                s_cam.pitch_y_off = (float)rc->height * (0.375f + lift);
                s_fly_x = s_cam.cam_x;
                s_fly_y = s_cam.cam_y;
                s_fly_z = s_cam.cam_z;
                s_fly_fx = fx;
                s_fly_fy = fy;
                s_fly_hor_frac = 0.375f + lift;
                s_fly_active = true;
            } else {
                if (!s_fly_active) {
                    s_fly_x = tee_cam_x; s_fly_y = tee_cam_y; s_fly_z = tee_cam_z;
                    s_fly_fx = dir_x; s_fly_fy = dir_y; s_fly_hor_frac = 0.39f;
                    s_fly_active = true;
                }
                float trail_dist = (gs->ball.state == BALL_IN_FLIGHT) ? 5.2f : 3.9f;
                float want_x = bx - dir_x * trail_dist;
                float want_y = by - dir_y * trail_dist;
                float cgz = sample_height_3d(gs, want_x, want_y);
                float air_lift = (bz - bgz) * 0.58f;
                float base_h = (gs->ball.state == BALL_IN_FLIGHT) ? 52.0f : 37.0f;
                float want_z = bgz + base_h + air_lift;
                if (want_z < cgz + 24.0f) want_z = cgz + 24.0f;
                float want_hor = (gs->ball.state == BALL_IN_FLIGHT) ? 0.42f : 0.355f;

                float alpha = (gs->post_impact_ticks < 36) ? 0.11f : 0.18f;
                s_fly_x += (want_x - s_fly_x) * alpha;
                s_fly_y += (want_y - s_fly_y) * alpha;
                s_fly_z += (want_z - s_fly_z) * alpha;
                s_fly_fx += (dir_x - s_fly_fx) * 0.14f;
                s_fly_fy += (dir_y - s_fly_fy) * 0.14f;
                float fl = sqrtf(s_fly_fx * s_fly_fx + s_fly_fy * s_fly_fy);
                if (fl > 0.01f) { s_fly_fx /= fl; s_fly_fy /= fl; }
                s_fly_hor_frac += (want_hor - s_fly_hor_frac) * 0.12f;

                fx = s_fly_fx; fy = s_fly_fy;
                rx = -fy;      ry = fx;
                s_cam.cam_x = s_fly_x;
                s_cam.cam_y = s_fly_y;
                s_cam.cam_z = s_fly_z;
                s_cam.pitch_y_off = (float)rc->height * s_fly_hor_frac;
            }
        }
    } else if (is_putting) {
        s_fly_active = false;
        if (gs->putt_reverse_cam && gs->has_pin) {
            float px = (float)gs->pin_gx + 0.5f;
            float py = (float)gs->pin_gy + 0.5f;
            float rdx = bx - px, rdy = by - py;
            float rdl = sqrtf(rdx * rdx + rdy * rdy);
            if (rdl > 0.05f) { fx = rdx / rdl; fy = rdy / rdl; }
            else             { fx = -fx; fy = -fy; }
            rx = -fy; ry = fx;
            float pgz = sample_height_3d(gs, px, py);
            s_cam.cam_x = px - fx * 2.25f;
            s_cam.cam_y = py - fy * 2.25f;
            float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
            s_cam.cam_z = ((pgz > cgz) ? pgz : cgz) + 24.0f;
            s_cam.pitch_y_off = (float)rc->height * 0.37f;
        } else {
            s_cam.cam_x = bx - fx * 2.50f - rx * 0.14f;
            s_cam.cam_y = by - fy * 2.50f - ry * 0.14f;
            float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
            s_cam.cam_z = bgz + 23.0f;
            if (s_cam.cam_z < cgz + 12.0f) s_cam.cam_z = cgz + 12.0f;
            float extra_z = s_cam.cam_z - (bgz + 23.0f);
            s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.4f;
        }
    } else {
        s_fly_active = false;
        s_cam.cam_x = bx - fx * 3.65f - rx * 0.18f;
        s_cam.cam_y = by - fy * 3.65f - ry * 0.18f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = bgz + 37.0f;
        if (s_cam.cam_z < cgz + 15.0f) s_cam.cam_z = cgz + 15.0f;
        float extra_z = s_cam.cam_z - (bgz + 37.0f);
        s_cam.pitch_y_off = (float)rc->height * 0.375f - extra_z * 2.1f;
    }

    s_cam.fwd_x = fx;
    s_cam.fwd_y = fy;
    s_cam.rgt_x = rx;
    s_cam.rgt_y = ry;
    s_cam.fov_tan = 0.68f;
    s_cam.focal_px = ((float)rc->width * 0.5f) / s_cam.fov_tan;
}

static bool project_3d(const GpuRenderContext *rc, float wx, float wy, float wz,
                       float *out_sx, float *out_sy, float *out_depth) {
    float dx = wx - s_cam.cam_x;
    float dy = wy - s_cam.cam_y;
    float rz = dx * s_cam.fwd_x + dy * s_cam.fwd_y;
    if (rz < 0.25f) return false;
    float rx = dx * s_cam.rgt_x + dy * s_cam.rgt_y;
    float ry_tiles = (wz - s_cam.cam_z) / 30.0f;

    *out_sx = (float)rc->width * 0.5f + (rx / rz) * s_cam.focal_px;
    *out_sy = s_cam.pitch_y_off - (ry_tiles / rz) * s_cam.focal_px;
    if (out_depth) *out_depth = rz;
    return true;
}

/* Camera-relative 4-directional sprite selector (SE=Front-R, SW=Front-L, NW=Rear-L, NE=Rear-R) */
static int world_angle_to_cam_dir4(uint8_t world_ang) {
    float rad = ((float)world_ang / 256.0f) * 2.0f * (float)M_PI;
    float ofx = cosf(rad);
    float ofy = sinf(rad);
    float v_fwd = ofx * s_cam.fwd_x + ofy * s_cam.fwd_y;
    float v_rgt = ofx * s_cam.rgt_x + ofy * s_cam.rgt_y;
    if (v_fwd <= 0.0f) {
        return (v_rgt >= 0.0f) ? (int)SPR_DIR_SE : (int)SPR_DIR_SW;
    } else {
        return (v_rgt < 0.0f)  ? (int)SPR_DIR_NW : (int)SPR_DIR_NE;
    }
}

/* ========================================================================= */
/* ATMOSPHERE & ANALYTICAL 3D PBR GOLF SURFACE SHADING                       */
/* ========================================================================= */
static void get_theme_atmosphere(CourseTheme theme,
                                 uint32_t *zenith, uint32_t *mid_sky,
                                 uint32_t *horizon, uint32_t *haze, uint32_t *ridge) {
    if (theme == THEME_LA_PLAYA) {
        *zenith  = pack_argb(24,  84, 172);
        *mid_sky = pack_argb(114, 162, 206);
        *horizon = pack_argb(246, 206, 154);
        *haze    = pack_argb(236, 198, 152);
        *ridge   = pack_argb(168, 108,  74);
    } else if (theme == THEME_VALKENVANIA) {
        *zenith  = pack_argb(10,  14,  34);
        *mid_sky = pack_argb(34,  36,  72);
        *horizon = pack_argb(86,  72, 122);
        *haze    = pack_argb(72,  62, 104);
        *ridge   = pack_argb(30,  28,  54);
    } else {
        *zenith  = pack_argb(22,  82, 178);
        *mid_sky = pack_argb(92, 158, 224);
        *horizon = pack_argb(208, 232, 250);
        *haze    = pack_argb(188, 218, 240);
        *ridge   = pack_argb(72, 112, 138);
    }
}

/* Smooth anti-aliased mower stripe band helper (no sudden 1-bit staircase jumps!) */
static inline float smooth_mower_wave(float phase, float freq) {
    float s = sinf(phase * freq * (float)M_PI);
    return clamp_i((int)(s * 340.0f), -256, 256) / 256.0f;
}

static uint32_t eval_single_surf_3d(const GolfState *gs, uint8_t s, float wx, float wy,
                                    uint32_t sky_hor, uint32_t tick, uint8_t *out_glint) {
    if (out_glint) *out_glint = 0;
    if (s == SURF_WATER) {
        float t = (float)tick * 0.045f;
        float rip1 = sinf(wx * 4.4f + t) * cosf(wy * 3.7f - t * 0.8f);
        float rip2 = sinf((wx + wy) * 7.2f - t * 1.3f) * 0.5f;
        float rip = rip1 * 0.68f + rip2 * 0.32f;
        uint32_t w_deep = (gs->theme == THEME_VALKENVANIA) ? pack_argb(18, 34, 70) :
                          (gs->theme == THEME_LA_PLAYA ? pack_argb(22, 112, 168) : pack_argb(22, 96, 164));
        /* Fresnel reflection toward horizon sky */
        float vx = wx - s_cam.cam_x, vy = wy - s_cam.cam_y;
        float hdist = sqrtf(vx * vx + vy * vy) + 0.1f;
        float vz = fabsf(s_cam.cam_z - (-5.0f)) / 30.0f;
        float cos_v = vz / sqrtf(hdist * hdist + vz * vz);
        float fres = 0.24f + 0.58f * powf(1.0f - clamp_i((int)(cos_v * 256.0f), 0, 256) / 256.0f, 3.0f);
        int refl_t = clamp_i((int)(fres * 256.0f + rip * 32.0f), 32, 212);
        uint32_t c = lerp_rgb32(w_deep, sky_hor, refl_t);
        if (rip > 0.48f) {
            int g = clamp_i((int)((rip - 0.48f) * 420.0f), 0, 240);
            if (out_glint) *out_glint = (uint8_t)g;
            c = lerp_rgb32(c, 0xFFFFFFFFu, g / 2);
        }
        return c;
    }
    if (s == SURF_FAIRWAY || s == SURF_TEE) {
        float b1 = smooth_mower_wave(wx * 1.15f + wy * 0.35f, 1.0f);
        float b2 = smooth_mower_wave(wy * 1.15f - wx * 0.35f, 1.0f);
        int st = (int)(b1 * 11.0f + b2 * 5.0f);
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(48 + st / 2, 122 + st, 72 + st / 2);
        if (gs->theme == THEME_LA_PLAYA)    return pack_argb(86 + st, 180 + st, 64 + st / 2);
        return pack_argb(74 + st, 180 + st, 56 + st / 2);
    }
    if (s == SURF_GREEN) {
        float bg = smooth_mower_wave((wx + wy) * 2.2f, 1.0f);
        int st = (int)(bg * 8.0f);
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(68 + st / 2, 164 + st, 96 + st / 2);
        return pack_argb(102 + st, 218 + st, 80 + st / 2);
    }
    if (s == SURF_SAND) {
        float dune = value_noise_2d(wx * 2.2f, wy * 2.2f);
        int dv = (int)(dune * 8.0f);
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(164 + dv, 152 + dv, 130 + dv);
        return pack_argb(244 + dv, 224 + dv, 174 + dv);
    }
    if (s == SURF_CARTPATH) {
        return (gs->theme == THEME_VALKENVANIA) ? pack_argb(104, 102, 116) : pack_argb(186, 184, 176);
    }
    if (s == SURF_BRIDGE) {
        return pack_argb(154, 110, 70);
    }
    /* Deep country-club rough with organic fescue patches */
    float patch = value_noise_2d(wx * 1.4f, wy * 1.4f);
    int pv = (int)(patch * 13.0f);
    if (gs->theme == THEME_LA_PLAYA)    return pack_argb(208 + pv, 176 + pv, 128 + pv / 2);
    if (gs->theme == THEME_VALKENVANIA) return pack_argb(36 + pv / 2, 72 + pv, 52 + pv / 2);
    return pack_argb(46 + pv / 2, 122 + pv, 40 + pv / 2);
}

static inline int smooth_fog_t256(float dist, float density) {
    float f = 1.0f - expf(-dist * density);
    return clamp_i((int)(f * 256.0f), 0, 246);
}

static PbrMatCell surf_to_mat_cell(const GolfState *gs, uint8_t s) {
    switch (s) {
        case SURF_FAIRWAY:
        case SURF_TEE:      return MAT_FAIRWAY;
        case SURF_GREEN:    return MAT_GREEN;
        case SURF_SAND:     return MAT_SAND;
        case SURF_WATER:    return MAT_WATER;
        case SURF_CARTPATH: return MAT_CARTPATH;
        case SURF_BRIDGE:   return MAT_BRIDGE;
        default:            return (gs->theme == THEME_LA_PLAYA) ? MAT_DESERT : MAT_ROUGH;
    }
}

static uint32_t shade_terrain_vertex_3d(const GolfState *gs, float wx, float wy, float gz, float dist,
                                        uint32_t sky_hor, uint32_t fog_col, uint32_t tick,
                                        uint8_t *out_dom_surf, uint8_t *out_glint) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (out_glint) *out_glint = 0;

    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        int fog_t = smooth_fog_t256(dist, 0.022f);
        if (gs->theme == THEME_LA_PLAYA) {
            if (out_dom_surf) *out_dom_surf = SURF_ROUGH;
            float e = 0.45f;
            float dhx = sample_height_3d(gs, wx - e, wy) - sample_height_3d(gs, wx + e, wy);
            float dhy = sample_height_3d(gs, wx, wy - e) - sample_height_3d(gs, wx, wy + e);
            float sun = clamp_i((int)((1.03f + (dhx * 0.65f + dhy * 0.45f) * 0.028f) * 256.0f), 196, 295) / 256.0f;
            uint32_t desert = pack_argb((int)(218.0f * sun), (int)(186.0f * sun), (int)(138.0f * sun));
            return lerp_rgb32(desert, fog_col, fog_t);
        }
        if (out_dom_surf) *out_dom_surf = SURF_WATER;
        uint8_t gl = 0;
        uint32_t ocean = eval_single_surf_3d(gs, SURF_WATER, wx, wy, sky_hor, tick, &gl);
        if (out_glint) *out_glint = gl;
        return lerp_rgb32(ocean, fog_col, fog_t);
    }

    int cx0 = (int)wx, cy0 = (int)wy;
    int nx0 = (cx0 > 0) ? (cx0 - 1) : 0;
    int ny0 = (cy0 > 0) ? (cy0 - 1) : 0;
    int nx1 = (cx0 + 1 < gw) ? (cx0 + 1) : (gw - 1);
    int ny1 = (cy0 + 1 < gh) ? (cy0 + 1) : (gh - 1);
    uint8_t sc = gs->grid[cx0][cy0].surface;
    if (out_dom_surf) *out_dom_surf = sc;

    bool near_edge = (gs->grid[nx0][cy0].surface != sc) || (gs->grid[nx1][cy0].surface != sc) ||
                     (gs->grid[cx0][ny0].surface != sc) || (gs->grid[cx0][ny1].surface != sc) ||
                     (gs->grid[nx1][ny1].surface != sc) || (gs->grid[nx0][ny0].surface != sc);

    uint32_t base_col;
    if (!near_edge) {
        base_col = eval_single_surf_3d(gs, sc, wx, wy, sky_hor, tick, out_glint);
    } else {
        float warp = (dist < 56.0f) ? (value_noise_2d(wx * 1.85f, wy * 1.85f) * 0.23f) : 0.0f;
        float sx = wx - 0.5f + warp;
        float sy = wy - 0.5f + warp * 0.85f;
        if (sx < 0.0f) sx = 0.0f;
        if (sy < 0.0f) sy = 0.0f;
        int x0 = (int)sx, y0 = (int)sy;
        if (x0 >= gw) x0 = gw - 1;
        if (y0 >= gh) y0 = gh - 1;
        int x1 = (x0 + 1 < gw) ? (x0 + 1) : x0;
        int y1 = (y0 + 1 < gh) ? (y0 + 1) : y0;

        uint8_t s00 = gs->grid[x0][y0].surface;
        uint8_t s10 = gs->grid[x1][y0].surface;
        uint8_t s01 = gs->grid[x0][y1].surface;
        uint8_t s11 = gs->grid[x1][y1].surface;

        if (s00 == s10 && s00 == s01 && s00 == s11) {
            if (out_dom_surf) *out_dom_surf = s00;
            base_col = eval_single_surf_3d(gs, s00, wx, wy, sky_hor, tick, out_glint);
        } else {
            float fx = sx - (float)x0;
            float fy = sy - (float)y0;
            fx = fx * fx * (3.0f - 2.0f * fx);
            fy = fy * fy * (3.0f - 2.0f * fy);
            int tx = (int)(fx * 256.0f);
            int ty = (int)(fy * 256.0f);

            uint8_t g00 = 0, g10 = 0, g01 = 0, g11 = 0;
            uint32_t c00 = eval_single_surf_3d(gs, s00, wx, wy, sky_hor, tick, &g00);
            uint32_t c10 = (s10 == s00) ? c00 : eval_single_surf_3d(gs, s10, wx, wy, sky_hor, tick, &g10);
            uint32_t c01 = (s01 == s00) ? c00 : eval_single_surf_3d(gs, s01, wx, wy, sky_hor, tick, &g01);
            uint32_t c11 = (s11 == s10) ? c10 : eval_single_surf_3d(gs, s11, wx, wy, sky_hor, tick, &g11);
            base_col = lerp_rgb32(lerp_rgb32(c00, c10, tx), lerp_rgb32(c01, c11, tx), ty);
            if (out_glint) *out_glint = (uint8_t)(((int)g00 + (int)g10 + (int)g01 + (int)g11) >> 2);

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;
            uint8_t best_s = s00;
            float best_w = w00;
            if (w10 > best_w) { best_w = w10; best_s = s10; }
            if (w01 > best_w) { best_w = w01; best_s = s01; }
            if (w11 > best_w) { best_w = w11; best_s = s11; }
            if (out_dom_surf) *out_dom_surf = best_s;

            float w_sand  = (s00 == SURF_SAND ? w00 : 0.0f) + (s10 == SURF_SAND ? w10 : 0.0f) +
                            (s01 == SURF_SAND ? w01 : 0.0f) + (s11 == SURF_SAND ? w11 : 0.0f);
            float w_water = (s00 == SURF_WATER ? w00 : 0.0f) + (s10 == SURF_WATER ? w10 : 0.0f) +
                            (s01 == SURF_WATER ? w01 : 0.0f) + (s11 == SURF_WATER ? w11 : 0.0f);
            float w_rough = (s00 == SURF_ROUGH ? w00 : 0.0f) + (s10 == SURF_ROUGH ? w10 : 0.0f) +
                            (s01 == SURF_ROUGH ? w01 : 0.0f) + (s11 == SURF_ROUGH ? w11 : 0.0f);
            float w_mowed = ((s00 == SURF_FAIRWAY || s00 == SURF_GREEN) ? w00 : 0.0f) +
                            ((s10 == SURF_FAIRWAY || s10 == SURF_GREEN) ? w10 : 0.0f) +
                            ((s01 == SURF_FAIRWAY || s01 == SURF_GREEN) ? w01 : 0.0f) +
                            ((s11 == SURF_FAIRWAY || s11 == SURF_GREEN) ? w11 : 0.0f);

            if (w_sand > 0.20f && w_sand < 0.74f) {
                /* Carved sod bunker lip */
                float lip = 1.0f - fabsf(w_sand - 0.47f) * 3.8f;
                if (lip > 0.0f) base_col = lerp_rgb32(base_col, pack_argb(40, 62, 32), (int)(lip * 145.0f));
            } else if (w_water > 0.24f && w_water < 0.78f) {
                /* Stone/foam shoreline collar */
                float foam = 1.0f - fabsf(w_water - 0.52f) * 3.9f;
                if (foam > 0.0f) base_col = lerp_rgb32(base_col, pack_argb(182, 228, 238), (int)(foam * 124.0f));
            } else if (w_mowed > 0.20f && w_rough > 0.20f && gs->theme != THEME_LA_PLAYA) {
                /* Intermediate first-cut championship apron / collar */
                uint32_t collar = (gs->theme == THEME_VALKENVANIA) ? pack_argb(46, 98, 64) : pack_argb(60, 150, 48);
                base_col = lerp_rgb32(base_col, collar, 132);
            }
        }
    }

    /* Analytical 3D Surface Normal Illumination (Golden-Hour Sun N*L + Cool Sky Ambient + Canopy Shadow Map) */
    if (sc != SURF_WATER) {
        const float eps = 0.35f;
        float hL = sample_height_3d(gs, wx - eps, wy);
        float hR = sample_height_3d(gs, wx + eps, wy);
        float hU = sample_height_3d(gs, wx, wy - eps);
        float hD = sample_height_3d(gs, wx, wy + eps);
        /* Convert vertical z-pixels to tile-equivalent units (/ 24.0f) for crisp 3D relief */
        float nx = (hL - hR) / (2.0f * eps * 24.0f);
        float ny = (hU - hD) / (2.0f * eps * 24.0f);
        float nz = 1.0f;
        float nlen = sqrtf(nx * nx + ny * ny + nz * nz);
        nx /= nlen; ny /= nlen; nz /= nlen;

        /* Sun vector from upper-northwest (-0.56, -0.39, +0.73) matching cast shadow (+0.74, +0.52) */
        float ndotl = nx * (-0.56f) + ny * (-0.39f) + nz * 0.73f;
        if (ndotl < 0.0f) ndotl = 0.0f;

        float shadow = (dist < 78.0f) ? sample_shadow_map_3d(gs, wx, wy) : 0.0f;
        float direct = ndotl * (1.0f - shadow);
        float sky_amb = 0.44f + 0.14f * nz;

        /* Slight boost (* 1.055) compensates for ~242 average neutral PBR texture modulation */
        float lit_r = (sky_amb * 0.94f + direct * 0.80f) * 1.055f;
        float lit_g = (sky_amb * 0.98f + direct * 0.77f) * 1.055f;
        float lit_b = (sky_amb * 1.06f + direct * 0.68f + shadow * 0.08f) * 1.055f;

        /* Subtle morning-dew grazing backlight sheen on mowed grass */
        if ((sc == SURF_FAIRWAY || sc == SURF_GREEN || sc == SURF_TEE) && shadow < 0.12f) {
            float vdx = wx - s_cam.cam_x, vdy = wy - s_cam.cam_y;
            float vdl = sqrtf(vdx * vdx + vdy * vdy) + 0.01f;
            float sun_align = (vdx / vdl) * (-0.62f) + (vdy / vdl) * (-0.43f);
            if (sun_align > 0.25f) {
                float dew = (sun_align - 0.25f) * 0.11f;
                lit_r += dew * 1.1f;
                lit_g += dew * 1.1f;
                lit_b += dew * 0.7f;
            }
        }
        (void)gz;

        int cr = (int)((float)((base_col >> 16) & 0xFFu) * lit_r);
        int cg = (int)((float)((base_col >> 8)  & 0xFFu) * lit_g);
        int cb = (int)((float)( base_col        & 0xFFu) * lit_b);
        base_col = pack_argb(cr, cg, cb);
    }

    int fog_t = smooth_fog_t256(dist, (gs->theme == THEME_VALKENVANIA) ? 0.020f : 0.0165f);
    return lerp_rgb32(base_col, fog_col, fog_t);
}

/* ========================================================================= */
/* HARDWARE GEOMETRY SUBMISSION HELPERS                                      */
/* ========================================================================= */
static inline void emit_hw_quad(float *xy, SDL_Color *col, float *uv, int *idx,
                                int *io_vc, int *io_ic,
                                float x0, float y0, SDL_Color c0, float u0, float v0,
                                float x1, float y1, SDL_Color c1, float u1, float v1,
                                float x2, float y2, SDL_Color c2, float u2, float v2,
                                float x3, float y3, SDL_Color c3, float u3, float v3) {
    int v = *io_vc;
    int i = *io_ic;
    xy[v * 2 + 0] = x0; xy[v * 2 + 1] = y0; col[v] = c0; uv[v * 2 + 0] = u0; uv[v * 2 + 1] = v0;
    xy[v * 2 + 2] = x1; xy[v * 2 + 3] = y1; col[v + 1] = c1; uv[v * 2 + 2] = u1; uv[v * 2 + 3] = v1;
    xy[v * 2 + 4] = x2; xy[v * 2 + 5] = y2; col[v + 2] = c2; uv[v * 2 + 4] = u2; uv[v * 2 + 5] = v2;
    xy[v * 2 + 6] = x3; xy[v * 2 + 7] = y3; col[v + 3] = c3; uv[v * 2 + 6] = u3; uv[v * 2 + 7] = v3;
    idx[i + 0] = v + 0; idx[i + 1] = v + 1; idx[i + 2] = v + 2;
    idx[i + 3] = v + 1; idx[i + 4] = v + 3; idx[i + 5] = v + 2;
    *io_vc = v + 4;
    *io_ic = i + 6;
}

/* ========================================================================= */
/* ULTRA 3D SKY DOME, AZIMUTH SUN/MOON, VOLUMETRIC CLOUDS & 3D MOUNTAINS     */
/* ========================================================================= */
static void render_hw_sky_and_horizon_3d(const GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;

    uint32_t sky_zen, sky_mid, sky_hor, fog_col, ridge_col;
    get_theme_atmosphere(gs->theme, &sky_zen, &sky_mid, &sky_hor, &fog_col, &ridge_col);

    float hor_y = s_cam.pitch_y_off;
    if (hor_y < 24.0f) hor_y = 24.0f;
    if (hor_y > (float)H - 24.0f) hor_y = (float)H - 24.0f;

    float cam_yaw = atan2f(s_cam.fwd_y, s_cam.fwd_x);
    /* Golden-hour sun / Valkenvania Harvest Moon world azimuth (-1.18 rad = NNW upper-left key light) */
    const float sun_az = -1.18f;
    float su, sv;
    cell_uv(MAT_SOLID, 0.5f, 0.5f, &su, &sv);
    SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_NONE);

    /* 1. Multi-Band Curved Atmospheric Rayleigh + Mie Sky Dome (10 bands x 16 azimuth columns) */
    {
        enum { SKY_ROWS = 10, SKY_COLS = 16 };
        static float     sky_xy[(SKY_ROWS + 2) * (SKY_COLS + 1) * 2];
        static SDL_Color sky_cl[(SKY_ROWS + 2) * (SKY_COLS + 1)];
        static float     sky_uv[(SKY_ROWS + 2) * (SKY_COLS + 1) * 2];
        static int       sky_ix[(SKY_ROWS + 1) * SKY_COLS * 6];

        int stride = SKY_COLS + 1;
        int vc = 0;
        for (int ry = 0; ry <= SKY_ROWS + 1; ++ry) {
            float y_px, t;
            if (ry <= SKY_ROWS) {
                t = (float)ry / (float)SKY_ROWS;
                y_px = t * hor_y;
            } else {
                t = 1.0f;
                y_px = (float)H; /* Base horizon mist skirt covers everything below hor_y */
            }

            uint32_t row_base;
            if (ry > SKY_ROWS) {
                row_base = fog_col;
            } else if (t < 0.52f) {
                int k = (int)((t / 0.52f) * 256.0f);
                row_base = lerp_rgb32(sky_zen, sky_mid, k);
            } else {
                float u2 = (t - 0.52f) / 0.48f;
                int k = (int)(u2 * u2 * (3.0f - 2.0f * u2) * 256.0f);
                row_base = lerp_rgb32(sky_mid, sky_hor, k);
            }

            for (int cx = 0; cx <= SKY_COLS; ++cx) {
                float u_scr = (float)cx / (float)SKY_COLS;
                float x_px = u_scr * (float)W;
                float az = cam_yaw + atanf((u_scr * 2.0f - 1.0f) * s_cam.fov_tan);
                float daz = cosf(az - sun_az);
                uint32_t c = row_base;
                if (daz > 0.15f && ry <= SKY_ROWS) {
                    float mie = powf((daz - 0.15f) / 0.85f, 2.2f) * powf(t, 1.3f);
                    uint32_t glow_c = (gs->theme == THEME_VALKENVANIA) ? pack_argb(148, 176, 232) : pack_argb(255, 232, 172);
                    c = lerp_rgb32(c, glow_c, clamp_i((int)(mie * 145.0f), 0, 155));
                }
                sky_xy[vc * 2 + 0] = x_px;
                sky_xy[vc * 2 + 1] = y_px;
                sky_cl[vc] = argb_to_sdl(c, 255);
                sky_uv[vc * 2 + 0] = su;
                sky_uv[vc * 2 + 1] = sv;
                vc++;
            }
        }

        int ic = 0;
        for (int ry = 0; ry < SKY_ROWS + 1; ++ry) {
            for (int cx = 0; cx < SKY_COLS; ++cx) {
                int v00 = ry * stride + cx;
                int v10 = v00 + 1;
                int v01 = v00 + stride;
                int v11 = v01 + 1;
                sky_ix[ic++] = v00; sky_ix[ic++] = v10; sky_ix[ic++] = v01;
                sky_ix[ic++] = v10; sky_ix[ic++] = v11; sky_ix[ic++] = v01;
            }
        }
        if (s_pfn_geom_raw(r, s_pbr_atlas_tex,
                           sky_xy, (int)(2 * sizeof(float)),
                           sky_cl, (int)sizeof(SDL_Color),
                           sky_uv, (int)(2 * sizeof(float)),
                           vc, sky_ix, ic, (int)sizeof(int)) < 0) {
            /* Backend does not support hardware geometry; switch seamlessly to software fallback! */
            s_pfn_geom_raw = NULL;
            return;
        }
    }

    /* 2. True 3D Azimuth-Tracked Sun / Harvest Moon Disc + Atmospheric Corona */
    {
        float sun_dx = cosf(sun_az), sun_dy = sinf(sun_az);
        float rz = sun_dx * s_cam.fwd_x + sun_dy * s_cam.fwd_y;
        if (rz > 0.12f) {
            float rx = sun_dx * s_cam.rgt_x + sun_dy * s_cam.rgt_y;
            float sun_sx = (float)W * 0.5f + (rx / rz) * s_cam.focal_px;
            float sun_sy = hor_y - (0.24f / rz) * s_cam.focal_px;
            SDL_Texture *glow_tex = gpu_get_glow_texture();
            if (glow_tex && sun_sx > -320.0f && sun_sx < (float)W + 320.0f) {
                if (gs->theme == THEME_VALKENVANIA) SDL_SetTextureColorMod(glow_tex, 186, 208, 255);
                else                                SDL_SetTextureColorMod(glow_tex, 255, 232, 168);
                SDL_SetTextureAlphaMod(glow_tex, 185);
                SDL_Rect halo = { (int)sun_sx - 220, (int)sun_sy - 220, 440, 440 };
                SDL_RenderCopy(r, glow_tex, NULL, &halo);

                SDL_SetTextureColorMod(glow_tex, 255, 250, 232);
                SDL_SetTextureAlphaMod(glow_tex, 240);
                int core_r = (gs->theme == THEME_VALKENVANIA) ? 42 : 54;
                SDL_Rect core = { (int)sun_sx - core_r, (int)sun_sy - core_r, core_r * 2, core_r * 2 };
                SDL_RenderCopy(r, glow_tex, NULL, &core);
            }
        }
    }

    /* 3. 3D Perspective Multi-Puff Volumetric Cumulus Cloud Deck (zero rectangular quad edges!) */
    {
        SDL_Texture *glow_tex = gpu_get_glow_texture();
        if (glow_tex) {
            float drift = (float)rc->tick_count * 0.0045f;
            Uint8 cr_top = (gs->theme == THEME_VALKENVANIA) ? 148 : ((gs->theme == THEME_LA_PLAYA) ? 255 : 252);
            Uint8 cg_top = (gs->theme == THEME_VALKENVANIA) ? 156 : ((gs->theme == THEME_LA_PLAYA) ? 238 : 252);
            Uint8 cb_top = (gs->theme == THEME_VALKENVANIA) ? 210 : ((gs->theme == THEME_LA_PLAYA) ? 214 : 255);
            Uint8 cr_bas = (gs->theme == THEME_VALKENVANIA) ? 72  : ((gs->theme == THEME_LA_PLAYA) ? 214 : 182);
            Uint8 cg_bas = (gs->theme == THEME_VALKENVANIA) ? 76  : ((gs->theme == THEME_LA_PLAYA) ? 184 : 208);
            Uint8 cb_bas = (gs->theme == THEME_VALKENVANIA) ? 124 : ((gs->theme == THEME_LA_PLAYA) ? 164 : 236);

            for (int ci = 0; ci < 44; ++ci) {
                float gx = fmodf((float)(hash_u32(ci, 11) & 4095u) / 14.0f + drift, 290.0f) - 145.0f;
                float gy = fmodf((float)(hash_u32(ci, 37) & 4095u) / 14.0f + drift * 0.4f, 290.0f) - 145.0f;
                float rz = gx * s_cam.fwd_x + gy * s_cam.fwd_y;
                if (rz < 20.0f || rz > 142.0f) continue;
                float rx = gx * s_cam.rgt_x + gy * s_cam.rgt_y;
                float sx = (float)W * 0.5f + (rx / rz) * s_cam.focal_px;
                float alt_tiles = 15.0f + (float)(hash_u32(ci, 73) & 7u) * 1.3f;
                float sy = hor_y - (alt_tiles / rz) * s_cam.focal_px;
                if (sy > hor_y - 16.0f || sy < -110.0f) continue;

                float puff_w = ((20.0f + (float)(hash_u32(ci, 97) & 15u)) / rz) * s_cam.focal_px;
                float puff_h = puff_w * 0.36f;
                if (sx + puff_w < -60.0f || sx - puff_w > (float)W + 60.0f) continue;

                float dist_fade = 1.0f - (rz / 148.0f);
                Uint8 alpha = (Uint8)clamp_i((int)(dist_fade * 118.0f), 16, 115);

                /* Shaded cloud base */
                SDL_SetTextureColorMod(glow_tex, cr_bas, cg_bas, cb_bas);
                SDL_SetTextureAlphaMod(glow_tex, (Uint8)(alpha * 2 / 3));
                SDL_Rect rb = { (int)(sx - puff_w * 0.95f), (int)(sy - puff_h * 0.35f), (int)(puff_w * 1.90f), (int)(puff_h * 1.15f) };
                SDL_RenderCopy(r, glow_tex, NULL, &rb);

                /* Three billowy sunlit cumulus lobes */
                SDL_SetTextureColorMod(glow_tex, cr_top, cg_top, cb_top);
                SDL_SetTextureAlphaMod(glow_tex, alpha);
                SDL_Rect r0 = { (int)(sx - puff_w * 0.85f), (int)(sy - puff_h * 0.72f), (int)(puff_w * 1.10f), (int)(puff_h * 1.15f) };
                SDL_Rect r1 = { (int)(sx - puff_w * 0.42f), (int)(sy - puff_h * 1.05f), (int)(puff_w * 1.05f), (int)(puff_h * 1.35f) };
                SDL_Rect r2 = { (int)(sx + puff_w * 0.05f), (int)(sy - puff_h * 0.68f), (int)(puff_w * 0.95f), (int)(puff_h * 1.08f) };
                SDL_RenderCopy(r, glow_tex, NULL, &r0);
                SDL_RenderCopy(r, glow_tex, NULL, &r1);
                SDL_RenderCopy(r, glow_tex, NULL, &r2);
            }
            SDL_SetTextureColorMod(glow_tex, 255, 255, 255);
        }
    }

    /* 4. Three-Tier Smooth 3D Geometric Mountain, Mesa & Forested Foothill Panorama */
    {
        enum { MTN_SEGS = 112 };
        static float     m_xy[MTN_SEGS * 4 * 2];
        static SDL_Color m_cl[MTN_SEGS * 4];
        static float     m_uv[MTN_SEGS * 4 * 2];
        static int       m_ix[MTN_SEGS * 6];

        float scale_y = (float)H / 1080.0f;
        uint32_t mid_hill = (gs->theme == THEME_LA_PLAYA) ? pack_argb(158, 102, 68) :
                            (gs->theme == THEME_VALKENVANIA ? pack_argb(26, 32, 50) : pack_argb(56, 104, 86));
        uint32_t near_tree = (gs->theme == THEME_LA_PLAYA) ? pack_argb(176, 128, 88) :
                             (gs->theme == THEME_VALKENVANIA ? pack_argb(20, 28, 38) : pack_argb(42, 88, 52));

        for (int layer = 0; layer < 3; ++layer) {
            int vc = 0, ic = 0;
            uint32_t l_col = (layer == 0) ? ridge_col : ((layer == 1) ? mid_hill : near_tree);
            int base_fog = (layer == 0) ? 188 : ((layer == 1) ? 148 : 108);

            for (int s = 0; s < MTN_SEGS; ++s) {
                float u0 = (float)s / (float)MTN_SEGS;
                float u1 = (float)(s + 1) / (float)MTN_SEGS;
                float x0 = u0 * (float)W;
                float x1 = u1 * (float)W;
                float a0 = cam_yaw + atanf((u0 * 2.0f - 1.0f) * s_cam.fov_tan);
                float a1 = cam_yaw + atanf((u1 * 2.0f - 1.0f) * s_cam.fov_tan);

                float h0, h1;
                if (layer == 0) {
                    h0 = 26.0f + fabsf(sinf(a0 * 2.6f) * 34.0f + cosf(a0 * 6.1f + 1.3f) * 18.0f + sinf(a0 * 13.0f) * 8.0f);
                    h1 = 26.0f + fabsf(sinf(a1 * 2.6f) * 34.0f + cosf(a1 * 6.1f + 1.3f) * 18.0f + sinf(a1 * 13.0f) * 8.0f);
                    if (gs->theme == THEME_LA_PLAYA) {
                        /* Flat-topped Monument Valley red-rock mesas! */
                        if (h0 > 54.0f) h0 = 54.0f + (h0 - 54.0f) * 0.18f;
                        if (h1 > 54.0f) h1 = 54.0f + (h1 - 54.0f) * 0.18f;
                    }
                } else if (layer == 1) {
                    h0 = 13.0f + fabsf(sinf(a0 * 4.8f + 2.1f) * 16.0f + cosf(a0 * 11.0f) * 7.5f + sinf(a0 * 23.0f) * 3.0f);
                    h1 = 13.0f + fabsf(sinf(a1 * 4.8f + 2.1f) * 16.0f + cosf(a1 * 11.0f) * 7.5f + sinf(a1 * 23.0f) * 3.0f);
                } else {
                    h0 = 5.5f + fabsf(sinf(a0 * 9.0f + 0.7f) * 6.5f + cosf(a0 * 29.0f) * 2.8f + sinf(a0 * 61.0f) * 1.6f);
                    h1 = 5.5f + fabsf(sinf(a1 * 9.0f + 0.7f) * 6.5f + cosf(a1 * 29.0f) * 2.8f + sinf(a1 * 61.0f) * 1.6f);
                }
                h0 *= scale_y;
                h1 *= scale_y;

                /* Sunlit vs shaded mountain facet based on slope toward sun azimuth */
                float slope = (h1 - h0);
                float sun_side = sinf(((a0 + a1) * 0.5f) - sun_az);
                int facet = clamp_i((int)(slope * sun_side * 5.0f), -22, 26);
                uint32_t peak_c = pack_argb(((int)(l_col >> 16) & 0xFF) + facet,
                                            ((int)(l_col >> 8)  & 0xFF) + facet,
                                            ((int)(l_col)       & 0xFF) + facet / 2);
                if (layer == 0 && gs->theme == THEME_BUSHWOOD && h0 > 54.0f * scale_y) {
                    peak_c = lerp_rgb32(peak_c, pack_argb(226, 236, 246), 78); /* Distant alpine snow crest */
                }
                uint32_t top0 = lerp_rgb32(peak_c, sky_hor, base_fog - 56);
                uint32_t bot0 = lerp_rgb32(peak_c, fog_col, base_fog + 32);

                float mu0, mv0, mu1, mv1;
                cell_uv(MAT_MOUNTAIN, tri_wave01(a0 * 3.5f), 0.12f, &mu0, &mv0);
                cell_uv(MAT_MOUNTAIN, tri_wave01(a1 * 3.5f), 0.88f, &mu1, &mv1);

                emit_hw_quad(m_xy, m_cl, m_uv, m_ix, &vc, &ic,
                             x0, hor_y - h0, argb_to_sdl(top0, 255), mu0, mv0,
                             x1, hor_y - h1, argb_to_sdl(top0, 255), mu1, mv0,
                             x0, hor_y + 3.0f, argb_to_sdl(bot0, 255), mu0, mv1,
                             x1, hor_y + 3.0f, argb_to_sdl(bot0, 255), mu1, mv1);
            }
            s_pfn_geom_raw(r, s_pbr_atlas_tex,
                           m_xy, (int)(2 * sizeof(float)),
                           m_cl, (int)sizeof(SDL_Color),
                           m_uv, (int)(2 * sizeof(float)),
                           vc, m_ix, ic, (int)sizeof(int));
        }
    }
}

/* ========================================================================= */
/* 3D BILLBOARD COLLECTION & 4-DIRECTIONAL CAMERA-RELATIVE RENDERING         */
/* ========================================================================= */
typedef struct {
    float depth;
    float sx, sy;
    float scale;
    SimSpriteId sid;
    int dir4;
    bool shadow;
    int hole_flag_num;
} Billboard3D;

#define MAX_BB_3D 1536
static Billboard3D s_bbs[MAX_BB_3D];

static int cmp_bb_far_to_near(const void *a, const void *b) {
    const Billboard3D *ba = (const Billboard3D *)a;
    const Billboard3D *bb = (const Billboard3D *)b;
    if (ba->depth > bb->depth) return -1;
    if (ba->depth < bb->depth) return 1;
    return 0;
}

static void fill_r(SDL_Renderer *r, int x, int y, int w, int h, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
    SDL_Rect rc = { x, y, w, h };
    SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
    SDL_RenderFillRect(r, &rc);
}

static void border_r(SDL_Renderer *r, int x, int y, int w, int h, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
    SDL_Rect rc = { x, y, w, h };
    SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
    SDL_RenderDrawRect(r, &rc);
}

static void draw_single_billboard_3d(const GpuRenderContext *rc, const GolfState *gs,
                                     const Billboard3D *b, bool is_putting,
                                     Uint8 fog_r, Uint8 fog_g, Uint8 fog_b,
                                     SDL_Texture *shad_tex) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width;

    if (b->hole_flag_num > 0) {
        float sc = b->scale;
        if (sc > 3.2f) sc = 3.2f;
        if (sc < 0.22f) sc = 0.22f;
        int pole_h = (int)(88.0f * sc);
        if (pole_h < 16) pole_h = 16;
        int cup_rx = (int)(10.0f * sc);
        if (cup_rx >= 3) {
            int cup_ry = cup_rx * 38 / 100;
            if (cup_ry < 2) cup_ry = 2;
            int out_rx = cup_rx + 2, out_ry = cup_ry + 1;
            /* Outer white PVC cup liner ellipse (smooth scanline filled) */
            for (int dy = -out_ry; dy <= out_ry; ++dy) {
                float yf = (float)dy / (float)out_ry;
                int hw = (int)(sqrtf(fmaxf(0.0f, 1.0f - yf * yf)) * (float)out_rx + 0.45f);
                fill_r(r, (int)b->sx - hw, (int)b->sy + dy, hw * 2 + 1, 1, 240, 246, 242, 242);
            }
            /* Dark recessed circular cup interior with subtle lip shadow */
            for (int dy = -cup_ry; dy <= cup_ry; ++dy) {
                float yf = (float)dy / (float)cup_ry;
                int hw = (int)(sqrtf(fmaxf(0.0f, 1.0f - yf * yf)) * (float)cup_rx + 0.35f);
                Uint8 shade = (dy < 0) ? 10 : (Uint8)(14 + (dy * 18) / (cup_ry > 0 ? cup_ry : 1));
                fill_r(r, (int)b->sx - hw, (int)b->sy + dy, hw * 2 + 1, 1, shade, (Uint8)(shade + 5), shade, 252);
            }
        }
        bool is_cur = (b->hole_flag_num == gs->current_hole + 1);
        if (is_putting && gs->putt_reverse_cam && is_cur) {
            return;
        }
        SDL_SetRenderDrawColor(r, 12, 24, 14, 95);
        SDL_RenderDrawLine(r, (int)b->sx, (int)b->sy, (int)b->sx + (int)(36.0f * sc), (int)b->sy + (int)(8.0f * sc));
        fill_r(r, (int)b->sx - 1, (int)b->sy - pole_h, 3, pole_h, 248, 248, 252, 255);
        int fw = (int)(26.0f * sc); if (fw < 10) fw = 10; if (fw > 40) fw = 40;
        int fh = (int)(16.0f * sc); if (fh < 7)  fh = 7;  if (fh > 24) fh = 24;
        int wave1 = (int)(sinf((float)rc->tick_count * 0.14f) * 2.0f);
        int wave2 = (int)(cosf((float)rc->tick_count * 0.14f - 1.1f) * 3.0f);
        int seg_w = fw / 3 + 1;
        fill_r(r, (int)b->sx + 2,             (int)b->sy - pole_h,         seg_w, fh,     is_cur ? 238 : 246, is_cur ? 46 : 198, is_cur ? 42 : 60, 248);
        fill_r(r, (int)b->sx + 2 + seg_w,     (int)b->sy - pole_h + wave1, seg_w, fh - 1, is_cur ? 222 : 234, is_cur ? 40 : 186, is_cur ? 36 : 52, 245);
        fill_r(r, (int)b->sx + 2 + seg_w * 2, (int)b->sy - pole_h + wave2, fw - seg_w * 2 + 1, fh - 2, is_cur ? 204 : 220, is_cur ? 34 : 172, is_cur ? 32 : 44, 242);

        if (is_cur) {
            float pin_gz = sample_height_3d(gs, (float)gs->pin_gx + 0.5f, (float)gs->pin_gy + 0.5f);
            float ball_gz = sample_height_3d(gs, (float)gs->ball.x / (float)FIXED_ONE, (float)gs->ball.y / (float)FIXED_ONE);
            char pbuf[64];
            if (is_putting) {
                float pdx = ((float)gs->pin_gx + 0.5f) - ((float)gs->ball.x / (float)FIXED_ONE);
                float pdy = ((float)gs->pin_gy + 0.5f) - ((float)gs->ball.y / (float)FIXED_ONE);
                float total_in = sqrtf(pdx * pdx + pdy * pdy) * 252.0f;
                int ft = (int)(total_in / 12.0f);
                int in_rem = (int)fmodf(total_in, 12.0f);
                int elev_in = (int)roundf((pin_gz - ball_gz) * 1.85f);
                snprintf(pbuf, sizeof(pbuf), "CUP %d FT %d IN (%+d IN)", ft, in_rem, elev_in);
            } else {
                int32_t pin_yds = golf_distance_to_pin_yards(gs);
                int elev_ft = (int)roundf((pin_gz - ball_gz) * 0.75f);
                snprintf(pbuf, sizeof(pbuf), "PIN %d YDS (%+d FT)", pin_yds, elev_ft);
            }
            int32_t tw = 0, th = 0;
            ui_font_measure(UI_FONT_SM, pbuf, &tw, &th);
            int bx0 = (int)b->sx - tw / 2 - 8, by0 = (int)b->sy - pole_h - 30;
            if (by0 > 62 && bx0 > 4 && bx0 + tw + 16 < W - 4) {
                fill_r(r, bx0, by0, tw + 16, 22, 14, 22, 34, 224);
                border_r(r, bx0, by0, tw + 16, 22, 248, 214, 102, 238);
                ui_font_draw(r, UI_FONT_SM, bx0 + 8, by0 + 2, pbuf, 255, 238, 138, 255, true);
            }
        }
        return;
    }

    int32_t sw = 0, sh = 0, sax = 0, say = 0;
    SDL_Texture *tex = gpu_get_sprite_texture_dir(r, b->sid, b->dir4 & 3, &sw, &sh, &sax, &say);
    if (!tex || sw <= 0 || sh <= 0) return;
    float sc = b->scale;
    if (sc > 3.2f) sc = 3.2f;
    int dw = (int)((float)sw * sc);
    int dh = (int)((float)sh * sc);
    if (dw < 3 || dh < 3) return;
    int dx = (int)(b->sx - (float)sax * sc);
    int dy = (int)(b->sy - (float)say * sc);

    if (b->shadow && shad_tex && dw >= 10) {
        int shw = (int)((float)dw * 0.80f);
        int shh = (int)((float)dw * 0.26f);
        SDL_SetTextureAlphaMod(shad_tex, 118);
        SDL_Rect sr = { (int)b->sx - shw / 2 + (int)(2.0f * sc), (int)b->sy - shh / 2 + 2, shw, shh };
        SDL_RenderCopy(r, shad_tex, NULL, &sr);
    }

    float fog_f = 1.0f - expf(-b->depth * 0.0115f);
    if (fog_f > 0.58f) fog_f = 0.58f;
    Uint8 mr = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_r * fog_f);
    Uint8 mg = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_g * fog_f);
    Uint8 mb = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_b * fog_f);
    SDL_SetTextureColorMod(tex, mr, mg, mb);
    SDL_Rect dst = { dx, dy, dw, dh };
    SDL_RenderCopy(r, tex, NULL, &dst);
    SDL_SetTextureColorMod(tex, 255, 255, 255);
}

static int collect_course_billboards_3d(const GpuRenderContext *rc, const GolfState *gs, bool is_putting) {
    int W = rc->width;
    int gw = active_w3d(gs), gh = active_h3d(gs);
    int bb_cnt = 0;

    /* 1. Course Trees, Landmarks, Buildings & Props (with true 4-directional camera-relative view!) */
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            uint8_t feat = gs->grid[gx][gy].feature;
            if (feat == FEAT_NONE) continue;
            if (feat == FEAT_CLUBHOUSE && !(gs->has_clubhouse && gx == gs->clubhouse_gx && gy == gs->clubhouse_gy)) continue;
            float wx = (float)gx + 0.5f;
            float wy = (float)gy + 0.5f;
            if (feat == FEAT_CLUBHOUSE) { wx += 1.2f; wy += 1.0f; }
            float sx, sy, rz;
            if (!project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz)) continue;
            if (rz > 96.0f || rz < 0.75f) continue;
            if (sx < -380.0f || sx > (float)W + 380.0f) continue;
            if (bb_cnt >= MAX_BB_3D) break;

            uint8_t raw_var = gs->grid[gx][gy].variant;
            SimSpriteId sid = gpu_feature_to_sprite((FeatureType)feat, raw_var, gs->theme);
            if (feat == FEAT_WINDMILL) {
                float wf = (float)gs->wind.speed / (float)FIXED_ONE;
                if (wf < 2.0f) wf = 4.5f;
                int wm_step = (int)((rc->tick_count * (3 + (int)(wf * 0.4f))) / 14) & (SIM_SPR_WINDMILL_FRAMES - 1);
                sid = (SimSpriteId)(SIM_SPR_WINDMILL_0 + wm_step);
            }
            uint8_t tile_world_ang = (uint8_t)((int)golf_tile_get_dir4(raw_var) * 64);

            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz;
            b->sx = sx;
            b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 88.0f;
            b->sid = sid;
            b->dir4 = world_angle_to_cam_dir4(tile_world_ang);
            b->shadow = (feat != FEAT_FLOWERS && feat != FEAT_WEEDS && feat != FEAT_FOUNTAIN);
            b->hole_flag_num = 0;
        }
    }

    /* La Playa Burning Man Wooden Effigy Landmark */
    if (gs->theme == THEME_LA_PLAYA && gs->has_festival && bb_cnt < MAX_BB_3D) {
        float wx = (float)gs->festival_gx + 0.5f;
        float wy = (float)gs->festival_gy + 0.5f;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 1.0f && rz < 98.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 76.0f;
            b->sid = SIM_SPR_BURNING_MAN;
            b->dir4 = world_angle_to_cam_dir4(0);
            b->shadow = true; b->hole_flag_num = 0;
        }
    }

    /* 2. Non-active-putting Hole Flagsticks (active putting pin draws right after green contour grid!) */
    int n_holes = (gs->hole_count > 1) ? gs->hole_count : (gs->has_pin ? 1 : 0);
    for (int h = 0; h < n_holes && bb_cnt < MAX_BB_3D; ++h) {
        if (gs->hole_count > 1 && !gs->holes[h].active) continue;
        if (is_putting && h == gs->current_hole) continue;
        float px = (float)((gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx) + 0.5f;
        float py = (float)((gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy) + 0.5f;
        float sx, sy, rz;
        if (project_3d(rc, px, py, sample_height_3d(gs, px, py), &sx, &sy, &rz) && rz < 92.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 88.0f;
            b->sid = SIM_SPR_COUNT;
            b->dir4 = 0;
            b->shadow = false;
            b->hole_flag_num = h + 1;
        }
    }

#if !defined(GBA_BUILD)
    float p_bx = (float)gs->ball.x / (float)FIXED_ONE;
    float p_by = (float)gs->ball.y / (float)FIXED_ONE;

    /* 3. Live Roaming 4-Directional Resort Golf Carts! */
    for (int i = 0; i < MAX_SIM_CARTS && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->sim_carts[i].active) continue;
        float wx = (float)gs->sim_carts[i].x / (float)FIXED_ONE;
        float wy = (float)gs->sim_carts[i].y / (float)FIXED_ONE;
        int cgx = clamp_i((int)wx, 0, gw - 1), cgy = clamp_i((int)wy, 0, gh - 1);
        uint8_t csf = gs->grid[cgx][cgy].surface;
        if (csf == SURF_WATER || csf == SURF_SAND || csf == SURF_GREEN) continue;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 36.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.5f && fwd_d < 18.0f && lat_d < 3.6f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 80.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 138.0f;
            b->sid = (SimSpriteId)(SIM_SPR_GOLF_CART_0 + (gs->sim_carts[i].variant & 31u));
            b->dir4 = world_angle_to_cam_dir4(gs->sim_carts[i].facing_angle);
            b->shadow = true; b->hole_flag_num = 0;
        }
    }

    /* 4. Roaming 4-Directional Beverage / Drink Cart & Marshal Ranger Cart */
    if (gs->bev_cart.active && bb_cnt < MAX_BB_3D) {
        float wx = (float)gs->bev_cart.x / (float)FIXED_ONE;
        float wy = (float)gs->bev_cart.y / (float)FIXED_ONE;
        int cgx = clamp_i((int)wx, 0, gw - 1), cgy = clamp_i((int)wy, 0, gh - 1);
        uint8_t csf = gs->grid[cgx][cgy].surface;
        float ddx = wx - p_bx, ddy = wy - p_by;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (csf != SURF_WATER && csf != SURF_SAND && csf != SURF_GREEN &&
            ddx * ddx + ddy * ddy >= 36.0f && !(fwd_d > -1.5f && fwd_d < 18.0f && lat_d < 3.6f)) {
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 80.0f) {
                Billboard3D *b = &s_bbs[bb_cnt++];
                b->depth = rz; b->sx = sx; b->sy = sy;
                b->scale = (s_cam.focal_px / rz) / 138.0f;
                b->sid = (SimSpriteId)(SIM_SPR_BEV_CART_0 + ((rc->tick_count >> 4) & 3u));
                b->dir4 = world_angle_to_cam_dir4(gs->bev_cart.facing_angle);
                b->shadow = true; b->hole_flag_num = 0;
            }
        }
    }
    if (gs->ranger.active && bb_cnt < MAX_BB_3D) {
        float wx = (float)gs->ranger.x / (float)FIXED_ONE;
        float wy = (float)gs->ranger.y / (float)FIXED_ONE;
        int cgx = clamp_i((int)wx, 0, gw - 1), cgy = clamp_i((int)wy, 0, gh - 1);
        uint8_t csf = gs->grid[cgx][cgy].surface;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (csf != SURF_WATER && ddx * ddx + ddy * ddy >= 25.0f) {
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 80.0f) {
                Billboard3D *b = &s_bbs[bb_cnt++];
                b->depth = rz; b->sx = sx; b->sy = sy;
                b->scale = (s_cam.focal_px / rz) / 138.0f;
                b->sid = SIM_SPR_RANGER;
                b->dir4 = world_angle_to_cam_dir4(gs->ranger.facing_angle);
                b->shadow = true; b->hole_flag_num = 0;
            }
        }
    }

    /* 5. Carl Spackler, SimGolf Guests, Greenskeepers/Marshals, Rivals & Festival Goers */
    if (gs->carl.active && bb_cnt < MAX_BB_3D) {
        float wx = (float)gs->carl.x / (float)FIXED_ONE;
        float wy = (float)gs->carl.y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy >= 28.0f) {
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 4.5f && rz < 70.0f) {
                Billboard3D *b = &s_bbs[bb_cnt++];
                b->depth = rz; b->sx = sx; b->sy = sy;
                b->scale = (s_cam.focal_px / rz) / 94.0f;
                b->sid = (gs->theme == THEME_VALKENVANIA) ? SIM_SPR_ASH :
                         ((gs->theme == THEME_LA_PLAYA) ? SIM_SPR_RANGER :
                          (SimSpriteId)(SIM_SPR_CARL_0 + (gs->carl.anim_frame & 7)));
                b->dir4 = world_angle_to_cam_dir4(gs->carl.facing_angle);
                b->shadow = true; b->hole_flag_num = 0;
            }
        }
    }

    for (int i = 0; i < MAX_SIM_GUESTS && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->guests[i].active) continue;
        float wx = (float)gs->guests[i].x / (float)FIXED_ONE;
        float wy = (float)gs->guests[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 36.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 72.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)(SIM_SPR_GUEST_0 + (gs->guests[i].sprite_idx & 31u));
            b->dir4 = world_angle_to_cam_dir4(gs->guests[i].facing_angle);
            b->shadow = true; b->hole_flag_num = 0;
        }
    }

    for (int i = 0; i < MAX_SIM_STAFF && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->staff[i].active) continue;
        float wx = (float)gs->staff[i].x / (float)FIXED_ONE;
        float wy = (float)gs->staff[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 36.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 72.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)((gs->staff[i].type == STAFF_MARSHAL ? SIM_SPR_STAFF_MARSHAL_0 : SIM_SPR_STAFF_GK_0) +
                                   (gs->staff[i].sprite_variant & 7u));
            b->dir4 = world_angle_to_cam_dir4(gs->staff[i].facing_angle);
            b->shadow = true; b->hole_flag_num = 0;
        }
    }

    for (int i = 0; i < MAX_RIVALS && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->rivals[i].name[0] || !gs->rivals[i].on_course) continue;
        float wx = (float)gs->rivals[i].x / (float)FIXED_ONE;
        float wy = (float)gs->rivals[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 36.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.5f && rz < 75.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)(SIM_SPR_RIVAL_0 + ((i * 3) & 15));
            b->dir4 = world_angle_to_cam_dir4(gs->rivals[i].facing_angle);
            b->shadow = true; b->hole_flag_num = 0;
        }
    }

    if (gs->theme == THEME_LA_PLAYA && gs->has_festival) {
        for (int i = 0; i < MAX_FESTIVAL_GOERS && bb_cnt < MAX_BB_3D; ++i) {
            if (!gs->festival_goers[i].active) continue;
            float wx = (float)gs->festival_goers[i].x / (float)FIXED_ONE;
            float wy = (float)gs->festival_goers[i].y / (float)FIXED_ONE;
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 76.0f) {
                Billboard3D *b = &s_bbs[bb_cnt++];
                b->depth = rz; b->sx = sx; b->sy = sy;
                b->scale = (s_cam.focal_px / rz) / 96.0f;
                b->sid = (SimSpriteId)(SIM_SPR_FESTIVAL_GOER_0 + (i & 15));
                b->dir4 = world_angle_to_cam_dir4(gs->festival_goers[i].facing_angle);
                b->shadow = true; b->hole_flag_num = 0;
            }
        }
    }
#endif

    qsort(s_bbs, (size_t)bb_cnt, sizeof(Billboard3D), cmp_bb_far_to_near);
    return bb_cnt;
}

/* ========================================================================= */
/* HARDWARE-ACCELERATED LOGARITHMIC 3D TERRAIN MESH + INTERLEAVED BILLBOARDS */
/* ========================================================================= */
static void render_hw_terrain_and_billboards_3d(const GpuRenderContext *rc, const GolfState *gs,
                                                int bb_cnt, bool is_putting,
                                                Uint8 fog_r, Uint8 fog_g, Uint8 fog_b,
                                                SDL_Texture *shad_tex) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;

    uint32_t sky_zen, sky_mid, sky_hor, fog_col, ridge_col;
    get_theme_atmosphere(gs->theme, &sky_zen, &sky_mid, &sky_hor, &fog_col, &ridge_col);
    (void)sky_zen; (void)sky_mid; (void)ridge_col;

    float fov_over = s_cam.fov_tan * 1.06f;

    /* 1. Evaluate 3D frustum vertex heightfield & analytical Gouraud lighting */
    for (int iz = 0; iz < L3D_NZ; ++iz) {
        float rz = s_ring_z[iz];
        float base_wx = s_cam.cam_x + s_cam.fwd_x * rz;
        float base_wy = s_cam.cam_y + s_cam.fwd_y * rz;

        for (int ix = 0; ix < L3D_NX; ++ix) {
            float u_norm = ((float)ix / (float)(L3D_NX - 1)) * 2.0f - 1.0f;
            float rx = u_norm * rz * fov_over;
            float wx = base_wx + s_cam.rgt_x * rx;
            float wy = base_wy + s_cam.rgt_y * rx;
            float wz = sample_height_3d(gs, wx, wy);

            float ry_tiles = (wz - s_cam.cam_z) / 30.0f;
            float sx = (float)W * 0.5f + (rx / rz) * s_cam.focal_px;
            float sy = s_cam.pitch_y_off - (ry_tiles / rz) * s_cam.focal_px;

            uint8_t dom_s = SURF_ROUGH, glint = 0;
            uint32_t col32;
            if (iz == L3D_NZ - 1) {
                /* Farthest horizon ring melts 100% seamlessly into atmospheric mist */
                col32 = fog_col;
            } else {
                col32 = shade_terrain_vertex_3d(gs, wx, wy, wz, rz, sky_hor, fog_col,
                                                rc->tick_count, &dom_s, &glint);
            }

            TerrainVert3D *v = &s_vgrid[iz][ix];
            v->wx = wx; v->wy = wy; v->wz = wz;
            v->sx = sx; v->sy = sy;
            v->col = argb_to_sdl(col32, 255);
            v->dom_surf = dom_s;
            v->water_glint = glint;
        }
    }

    /* 2. Back-to-Front Hardware Batched Ring Rendering interleaved with 3D Billboards! */
    static float     ring_xy[(L3D_NX - 1) * 4 * 2 * 2];
    static SDL_Color ring_cl[(L3D_NX - 1) * 4 * 2];
    static float     ring_uv[(L3D_NX - 1) * 4 * 2 * 2];
    static int       ring_ix[(L3D_NX - 1) * 6 * 2];

    float su, sv;
    cell_uv(MAT_SOLID, 0.5f, 0.5f, &su, &sv);

    int bb_idx = 0;
    while (bb_idx < bb_cnt && s_bbs[bb_idx].depth >= s_ring_z[L3D_NZ - 2]) {
        draw_single_billboard_3d(rc, gs, &s_bbs[bb_idx++], is_putting, fog_r, fog_g, fog_b, shad_tex);
    }

    for (int iz = L3D_NZ - 2; iz >= 0; --iz) {
        int vc = 0, ic = 0;
        float z_near = s_ring_z[iz];

        for (int ix = 0; ix < L3D_NX - 1; ++ix) {
            const TerrainVert3D *v00 = &s_vgrid[iz + 1][ix];     /* far-left */
            const TerrainVert3D *v10 = &s_vgrid[iz + 1][ix + 1]; /* far-right */
            const TerrainVert3D *v01 = &s_vgrid[iz][ix];         /* near-left */
            const TerrainVert3D *v11 = &s_vgrid[iz][ix + 1];     /* near-right */

            /* Frustum & hidden-backface cull */
            if (v00->sy > (float)H + 40.0f && v10->sy > (float)H + 40.0f &&
                v01->sy > (float)H + 40.0f && v11->sy > (float)H + 40.0f) continue;
            if (v00->sy > v01->sy + 0.5f && v10->sy > v11->sy + 0.5f) continue;

            PbrMatCell cell = surf_to_mat_cell(gs, v01->dom_surf);
            float uv_freq = (cell == MAT_GREEN) ? 1.55f :
                            ((cell == MAT_SAND || cell == MAT_BRIDGE) ? 1.35f :
                            ((cell == MAT_WATER) ? 0.65f : 1.05f));

            /* Animated UV drift on water caustics */
            float anim = (cell == MAT_WATER) ? ((float)rc->tick_count * 0.004f) : 0.0f;
            float u00, w00, u10, w10, u01, w01, u11, w11;
            cell_uv(cell, tri_wave01(v00->wx * uv_freq + anim), tri_wave01(v00->wy * uv_freq - anim), &u00, &w00);
            cell_uv(cell, tri_wave01(v10->wx * uv_freq + anim), tri_wave01(v10->wy * uv_freq - anim), &u10, &w10);
            cell_uv(cell, tri_wave01(v01->wx * uv_freq + anim), tri_wave01(v01->wy * uv_freq - anim), &u01, &w01);
            cell_uv(cell, tri_wave01(v11->wx * uv_freq + anim), tri_wave01(v11->wy * uv_freq - anim), &u11, &w11);

            emit_hw_quad(ring_xy, ring_cl, ring_uv, ring_ix, &vc, &ic,
                         v00->sx, v00->sy, v00->col, u00, w00,
                         v10->sx, v10->sy, v10->col, u10, w10,
                         v01->sx, v01->sy, v01->col, u01, w01,
                         v11->sx, v11->sy, v11->col, u11, w11);
            (void)su; (void)sv; (void)z_near;
        }

        if (ic > 0) {
            s_pfn_geom_raw(r, s_pbr_atlas_tex,
                           ring_xy, (int)(2 * sizeof(float)),
                           ring_cl, (int)sizeof(SDL_Color),
                           ring_uv, (int)(2 * sizeof(float)),
                           vc, ring_ix, ic, (int)sizeof(int));
        }

        /* Depth-interleave all billboards standing in `[s_ring_z[iz] .. z_far)` so nearer hills occlude valleys! */
        while (bb_idx < bb_cnt && s_bbs[bb_idx].depth >= s_ring_z[iz]) {
            draw_single_billboard_3d(rc, gs, &s_bbs[bb_idx++], is_putting, fog_r, fog_g, fog_b, shad_tex);
        }
    }

    while (bb_idx < bb_cnt) {
        draw_single_billboard_3d(rc, gs, &s_bbs[bb_idx++], is_putting, fog_r, fog_g, fog_b, shad_tex);
    }
}

/* ========================================================================= */
/* LEGACY SOFTWARE 540P FALLBACK (ONLY USED IF SDL < 2.0.18 WITHOUT GPU)     */
/* ========================================================================= */
static void render_sw_fallback_terrain(const GpuRenderContext *rc, const GolfState *gs) {
    uint32_t sky_zen, sky_mid, sky_hor, fog_col, ridge_col;
    get_theme_atmosphere(gs->theme, &sky_zen, &sky_mid, &sky_hor, &fog_col, &ridge_col);
    (void)sky_mid;

    int hor_y = clamp_i((int)((s_cam.pitch_y_off / (float)rc->height) * (float)L3D_SW_H), 32, L3D_SW_H - 32);
    int sky_rows = (hor_y + 2 < L3D_SW_H) ? (hor_y + 2) : L3D_SW_H;
    for (int y = 0; y < sky_rows; ++y) {
        float t = (y <= hor_y) ? ((float)y / (float)(hor_y > 0 ? hor_y : 1)) : 1.0f;
        uint32_t c = (y <= hor_y) ? lerp_rgb32(sky_zen, sky_hor, (int)(t * t * 256.0f)) : fog_col;
        uint32_t *row = &s_sw_px[y * L3D_SW_W];
        for (int x = 0; x < L3D_SW_W; ++x) row[x] = c;
    }

    float cam_yaw = atan2f(s_cam.fwd_y, s_cam.fwd_x);
    for (int x = 0; x < L3D_SW_W; ++x) {
        float u = ((float)x / (float)L3D_SW_W - 0.5f) * 2.0f;
        float ang = cam_yaw + u * 0.62f;
        int r_far = 14 + (int)fabsf(sinf(ang * 2.8f) * 11.0f + cosf(ang * 6.5f + 1.3f) * 6.0f);
        int y_far = clamp_i(hor_y - r_far, 0, hor_y);
        for (int y = y_far; y <= hor_y; ++y) {
            int blend = 115 + ((y - y_far) * 110) / (r_far + 1);
            s_sw_px[y * L3D_SW_W + x] = lerp_rgb32(ridge_col, sky_hor, clamp_i(blend, 0, 220));
        }
    }

    float focal_buf = ((float)L3D_SW_W * 0.5f) / s_cam.fov_tan;
    for (int x = 0; x < L3D_SW_W; ++x) {
        float u = ((float)x - (float)L3D_SW_W * 0.5f) / focal_buf;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;
        int y_bottom = L3D_SW_H;
        float d = 0.45f;
        uint32_t prev_col = fog_col;
        bool has_prev = false;

        while (d < 92.0f && y_bottom > 0) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            float gz = sample_height_3d(gs, wx, wy);
            int sy = clamp_i(hor_y - (int)((((gz - s_cam.cam_z) / 30.0f) / d) * focal_buf), 0, L3D_SW_H);
            if (sy < y_bottom) {
                uint32_t col = shade_terrain_vertex_3d(gs, wx, wy, gz, d, sky_hor, fog_col, rc->tick_count, NULL, NULL);
                if (!has_prev) prev_col = col;
                int span = y_bottom - sy;
                for (int yy = sy; yy < y_bottom; ++yy) {
                    int t256 = (span > 1) ? (((yy - sy) * 256) / span) : 0;
                    s_sw_px[yy * L3D_SW_W + x] = lerp_rgb32(col, prev_col, t256);
                }
                prev_col = col;
                has_prev = true;
                y_bottom = sy;
            }
            d += 0.055f + d * 0.025f;
        }
        for (int yy = hor_y + 1; yy < y_bottom; ++yy) s_sw_px[yy * L3D_SW_W + x] = fog_col;
    }

    SDL_UpdateTexture(s_sw_tex, NULL, s_sw_px, L3D_SW_W * 4);
    SDL_RenderCopy(rc->renderer, s_sw_tex, NULL, NULL);
}

/* ========================================================================= */
/* DYNAMIC 3D TURF DIVOT / BUNKER SAND / WATER SPLASH IMPACT PARTICLES       */
/* ========================================================================= */
static void spawn_impact_burst_3d(float wx, float wy, float wz, SurfaceType surf, int count) {
    for (int n = 0; n < count; ++n) {
        for (int i = 0; i < MAX_IMPACT_PARTICLES; ++i) {
            if (!s_imp_parts[i].active) {
                ImpactParticle3D *p = &s_imp_parts[i];
                uint32_t h = hash_u32(i * 37 + n * 13, (int)(wx * 100.0f) ^ (int)(wy * 100.0f));
                float ang = ((float)(h & 255u) / 256.0f) * 2.0f * (float)M_PI;
                float spd = 0.015f + ((float)((h >> 8) & 63u) / 64.0f) * 0.038f;
                p->active = true;
                p->wx = wx; p->wy = wy; p->wz = wz + 0.6f;
                p->vx = cosf(ang) * spd;
                p->vy = sinf(ang) * spd;
                p->vz = 0.85f + ((float)((h >> 14) & 63u) / 64.0f) * 1.35f;
                p->max_life = 22 + (int)(h & 15u);
                p->life = p->max_life;
                p->size = (surf == SURF_SAND) ? 3.0f : 3.5f;
                if (surf == SURF_SAND) {
                    p->r = 244; p->g = 220; p->b = 166;
                } else if (surf == SURF_WATER) {
                    p->r = 224; p->g = 246; p->b = 255;
                } else {
                    p->r = 68;  p->g = 158; p->b = 52;
                }
                break;
            }
        }
    }
}

static void update_and_draw_impact_particles_3d(const GpuRenderContext *rc, const GolfState *gs) {
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);

    /* Clear any lingering particles once settled back at address */
    if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->has_pending_shot) {
        for (int i = 0; i < MAX_IMPACT_PARTICLES; ++i) s_imp_parts[i].active = false;
    }

    /* Trigger divot/sand spray on club impact (iron/wedge/wood off turf or sand) */
    if (gs->post_impact_ticks == 1 && s_prev_impact_tick != rc->tick_count &&
        gs->current_club != CLUB_PT && gs->ball.current_surf != SURF_TEE && gs->ball.current_surf != SURF_GREEN) {
        s_prev_impact_tick = rc->tick_count;
        float gwx = (float)gs->golfer.x / (float)FIXED_ONE;
        float gwy = (float)gs->golfer.y / (float)FIXED_ONE;
        spawn_impact_burst_3d(gwx, gwy, sample_height_3d(gs, gwx, gwy),
                              gs->ball.current_surf, (gs->ball.current_surf == SURF_SAND) ? 18 : 10);
    }
    /* Trigger bunker sand / water splash spray when flying ball strikes sand or water! */
    if (s_prev_ball_state == BALL_IN_FLIGHT && gs->ball.state != BALL_IN_FLIGHT) {
        int gx = clamp_i((int)bx, 0, active_w3d(gs) - 1);
        int gy = clamp_i((int)by, 0, active_h3d(gs) - 1);
        SurfaceType lsurf = (SurfaceType)gs->grid[gx][gy].surface;
        if (lsurf == SURF_WATER || lsurf == SURF_SAND) {
            spawn_impact_burst_3d(bx, by, bgz, lsurf, 20);
        }
    }
    s_prev_ball_state = gs->ball.state;

    for (int i = 0; i < MAX_IMPACT_PARTICLES; ++i) {
        ImpactParticle3D *p = &s_imp_parts[i];
        if (!p->active) continue;
        p->wx += p->vx;
        p->wy += p->vy;
        p->wz += p->vz;
        p->vz -= 0.11f;
        p->life--;
        float pgz = sample_height_3d(gs, p->wx, p->wy);
        if (p->life <= 0 || p->wz < pgz) { p->active = false; continue; }
        float sx, sy, rz;
        if (project_3d(rc, p->wx, p->wy, p->wz, &sx, &sy, &rz) && rz < 64.0f) {
            int sz = clamp_i((int)((p->size * s_cam.focal_px) / (rz * 240.0f)), 2, 6);
            Uint8 al = (Uint8)clamp_i((p->life * 245) / p->max_life, 20, 245);
            fill_r(rc->renderer, (int)sx - sz / 2, (int)sy - sz / 2, sz, sz, p->r, p->g, p->b, al);
        }
    }
}

/* ========================================================================= */
/* UI BUTTONS, GOLFER BIOMECHANICS & LINKS 2003 PUTT BREAK SIMULATION        */
/* ========================================================================= */
static void draw_btn_3d(SDL_Renderer *r, int x, int y, int w, int h, const char *txt,
                        bool active, Uint8 ar, Uint8 ag, Uint8 ab) {
    fill_r(r, x, y, w, h, active ? ar : 20, active ? ag : 30, active ? ab : 46, active ? 245 : 228);
    fill_r(r, x + 1, y + 1, w - 2, h / 2 - 1, 255, 255, 255, 26);
    border_r(r, x, y, w, h, active ? 250 : 92, active ? 218 : 124, active ? 108 : 160, 235);
    int32_t tw = 0, th = 0;
    ui_font_measure(UI_FONT_SM, txt, &tw, &th);
    ui_font_draw(r, UI_FONT_SM, x + (w - tw) / 2, y + (h - th) / 2, txt,
                 active ? 255 : 230, active ? 252 : 238, active ? 236 : 248, 255, true);
}

static bool s_pip_pin_cam_on = true;

void links3d_toggle_pin_cam(void) {
    s_pip_pin_cam_on = !s_pip_pin_cam_on;
}

static SimSpriteId pick_links_golfer_frame(const GolfState *gs) {
    /*
     * 44-Frame Silky 60fps 3D Golfer Library (DSPK v5):
     *   0..23  (24 frames): Driver / Fairway-Wood Full Tour Swing (top=10, impact=16, finish=23)
     *   24..35 (12 frames): Forged Iron / Wedge Crisp 3/4 Swing   (top=29, impact=32, finish=35)
     *   36..41 ( 6 frames): Silky Pendulum Putting Stroke         (back=38, impact=39, follow=41)
     *   42                : Birdie Fist-Pump Celebration
     *   43                : Composed Fairway Shot-Watch
     */
    bool is_putt = (gs->current_club == CLUB_PT);
    bool is_iron = (gs->current_club >= CLUB_4I && gs->current_club <= CLUB_LW);

    if (gs->hole_completed) {
        return (gs->strokes <= gs->par) ? SIM_SPR_LINKS_GOLFER_42 : SIM_SPR_LINKS_GOLFER_43;
    }
    if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        if (s_was_putt_stroke || is_putt) {
            int pf = 39 + clamp_i(gs->post_impact_ticks / 2, 0, 2);
            return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + pf);
        }
        if (is_iron) {
            int idx = 32 + clamp_i(gs->post_impact_ticks / 3, 0, 3);
            return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + idx);
        }
        int idx = 16 + clamp_i(gs->post_impact_ticks / 2, 0, 7);
        return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + idx);
    }
    if (gs->has_pending_shot && gs->swing_windup_total > 0) {
        int elapsed = gs->swing_windup_total - gs->swing_windup_ticks;
        float u = clamp_f((float)elapsed / (float)gs->swing_windup_total, 0.0f, 1.0f);
        if (is_putt) {
            /* Address(36) -> Smooth Backstroke(37..38) -> Square Impact(39) */
            int idx = (gs->swing_windup_total <= 8)
                      ? (38 + (int)(u * 1.9f))
                      : (36 + clamp_i((int)roundf(u * 3.0f), 0, 3));
            return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + clamp_i(idx, 36, 39));
        }
        if (is_iron) {
            int start_f = (gs->swing_windup_total <= 10) ? 29 : 24;
            int idx = start_f + (int)roundf(u * (float)(32 - start_f));
            return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + clamp_i(idx, 24, 32));
        }
        int start_f = (gs->swing_windup_total <= 10) ? 10 : 0;
        int idx = start_f + (int)roundf(u * (float)(16 - start_f));
        return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + clamp_i(idx, 0, 16));
    }
    if (gs->swing.state == SWING_STATE_POWER) {
        float p = clamp_f((float)gs->swing.cursor_pos / (float)FIXED_ONE, 0.0f, 1.0f);
        if (is_putt) return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + 36 + clamp_i((int)roundf(p * 2.0f), 0, 2));
        if (is_iron) return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + 24 + clamp_i((int)roundf(p * 5.0f), 0, 5));
        return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + clamp_i((int)roundf(p * 10.0f), 0, 10));
    }
    if (gs->swing.state == SWING_STATE_ACCURACY) {
        float p = clamp_f((float)gs->swing.cursor_pos / (float)FIXED_ONE, 0.0f, 1.0f);
        if (is_putt) return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + ((p > 0.35f) ? 38 : 39));
        if (is_iron) {
            int idx = 29 + clamp_i((int)roundf((1.0f - p) * 3.0f), 0, 3);
            return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + idx);
        }
        int idx = 10 + clamp_i((int)roundf((1.0f - p) * 6.0f), 0, 6);
        return (SimSpriteId)(SIM_SPR_LINKS_GOLFER_0 + idx);
    }
    if (is_putt) return SIM_SPR_LINKS_GOLFER_36;
    if (is_iron) return SIM_SPR_LINKS_GOLFER_24;
    return SIM_SPR_LINKS_GOLFER_0;
}

static float compute_links_putt_preview(const GpuRenderContext *rc, const GolfState *gs, bool draw_arc) {
    fixed sim_x = gs->ball.x;
    fixed sim_y = gs->ball.y;
    fixed adx = gs->aim_target_x - sim_x;
    fixed ady = gs->aim_target_y - sim_y;
    fixed aim_d = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
    if (aim_d < (FIXED_ONE / 16)) return 0.0f;
    if (aim_d > TO_FIXED(5)) aim_d = TO_FIXED(5);

    fixed v0 = FMUL(aim_d, 2105) + 825;
    fixed ux = FDIV(adx, aim_d);
    fixed uy = FDIV(ady, aim_d);
    fixed vx = FMUL(v0, ux);
    fixed vy = FMUL(v0, uy);

    float prev_sx = 0.0f, prev_sy = 0.0f;
    bool has_prev = false;
    int gw = active_w3d(gs), gh = active_h3d(gs);

    for (int step = 0; step < 160; ++step) {
        if (draw_arc && (step % 2) == 0) {
            float wx = (float)sim_x / (float)FIXED_ONE;
            float wy = (float)sim_y / (float)FIXED_ONE;
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy) + 0.55f, &sx, &sy, &rz)) {
                if (has_prev) {
                    SDL_SetRenderDrawColor(rc->renderer, 255, 238, 120, (Uint8)(220 - step));
                    SDL_RenderDrawLine(rc->renderer, (int)prev_sx, (int)prev_sy, (int)sx, (int)sy);
                    SDL_RenderDrawLine(rc->renderer, (int)prev_sx + 1, (int)prev_sy, (int)sx + 1, (int)sy);
                }
                prev_sx = sx; prev_sy = sy; has_prev = true;
            }
        }
        vx = FMUL(vx, 63500);
        vy = FMUL(vy, 63500);
        int32_t bgx = FROM_FIXED(sim_x), bgy = FROM_FIXED(sim_y);
        if (bgx > 0 && bgx < gw - 1 && bgy > 0 && bgy < gh - 1) {
            int32_t de_x = gs->grid[bgx + 1][bgy].elevation - gs->grid[bgx - 1][bgy].elevation;
            int32_t de_y = gs->grid[bgx][bgy + 1].elevation - gs->grid[bgx][bgy - 1].elevation;
            vx -= de_x * 300;
            vy -= de_y * 300;
            if (gs->grid[bgx][bgy].surface == SURF_GREEN) {
                fixed eps = FIXED_ONE / 8;
                fixed zx = golf_get_green_undulation_fixed(gs, sim_x + eps, sim_y) -
                           golf_get_green_undulation_fixed(gs, sim_x - eps, sim_y);
                fixed zy = golf_get_green_undulation_fixed(gs, sim_x, sim_y + eps) -
                           golf_get_green_undulation_fixed(gs, sim_x, sim_y - eps);
                fixed spd = fixed_sqrt(FMUL(vx, vx) + FMUL(vy, vy));
                int32_t stic = (spd >= 1400) ? 256 : (int32_t)((spd * 256) / 1400);
                vx -= ((zx / 5200) * stic) >> 8;
                vy -= ((zy / 5200) * stic) >> 8;
            }
        }
        sim_x += vx;
        sim_y += vy;
        fixed spd = fixed_sqrt(FMUL(vx, vx) + FMUL(vy, vy));
        if (spd < 800) break;
    }

    float end_dx = (float)(sim_x - gs->ball.x) / (float)FIXED_ONE;
    float end_dy = (float)(sim_y - gs->ball.y) / (float)FIXED_ONE;
    float uxf = (float)ux / (float)FIXED_ONE;
    float uyf = (float)uy / (float)FIXED_ONE;
    float rxf = -uyf, ryf = uxf;
    float lat_tiles = end_dx * rxf + end_dy * ryf;
    return lat_tiles * 252.0f;
}

/* ========================================================================= */
/* MAIN 3D ULTRA FRAME RENDERER                                              */
/* ========================================================================= */
void links3d_render_frame(GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;
    if (!s_hw_geom_checked) links3d_init(r);
    bool use_hw = renderer_use_hw_geom(r);
    if (use_hw && (!s_pbr_atlas_tex || s_atlas_owner != r)) {
        build_pbr_atlas(r);
    }

    ensure_shadow_map_3d(gs);
    setup_camera_3d(rc, gs);

    int gw = active_w3d(gs), gh = active_h3d(gs);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    float net_putt_break_in = 0.0f;

    uint32_t z_dummy, m_dummy, h_dummy, fog_col, r_dummy;
    get_theme_atmosphere(gs->theme, &z_dummy, &m_dummy, &h_dummy, &fog_col, &r_dummy);
    Uint8 fog_r = (Uint8)((fog_col >> 16) & 0xFFu);
    Uint8 fog_g = (Uint8)((fog_col >> 8)  & 0xFFu);
    Uint8 fog_b = (Uint8)(fog_col         & 0xFFu);

    SDL_Texture *shad_tex = gpu_get_shadow_texture();

    /* Attempt C++14 OpenGL 3.3 / OpenGL ES 2.0 Hardware Z-Buffered GLSL Shader Pipeline First! */
    GlUltraCamera gl_cam;
    gl_cam.cam_x       = s_cam.cam_x;
    gl_cam.cam_y       = s_cam.cam_y;
    gl_cam.cam_z       = s_cam.cam_z;
    gl_cam.fwd_x       = s_cam.fwd_x;
    gl_cam.fwd_y       = s_cam.fwd_y;
    gl_cam.rgt_x       = s_cam.rgt_x;
    gl_cam.rgt_y       = s_cam.rgt_y;
    gl_cam.fov_tan     = s_cam.fov_tan;
    gl_cam.focal_px    = s_cam.focal_px;
    gl_cam.pitch_y_off = s_cam.pitch_y_off;

    bool used_gl_shaders = gl_ultra_render_3d_view(rc, gs, &gl_cam, s_shadow_map, NULL, false);

    if (!used_gl_shaders) {
        int bb_cnt = collect_course_billboards_3d(rc, gs, is_putting);
        if (use_hw && s_pfn_geom_raw && s_pbr_atlas_tex) {
            /* Full Native-Resolution Hardware-Accelerated 3D Triangle Pipeline! */
            render_hw_sky_and_horizon_3d(rc, gs);
            if (s_pfn_geom_raw) {
                render_hw_terrain_and_billboards_3d(rc, gs, bb_cnt, is_putting, fog_r, fog_g, fog_b, shad_tex);
            }
        }
        if (!use_hw || !s_pfn_geom_raw || !s_pbr_atlas_tex) {
            /* Legacy 540p Software Fallback for non-GPU systems (runs 60+ FPS even without 3D drivers!) */
            if (!s_sw_px && !links3d_init(r)) return;
            if (!s_sw_tex) {
                s_sw_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, L3D_SW_W, L3D_SW_H);
            }
            render_sw_fallback_terrain(rc, gs);
            for (int i = 0; i < bb_cnt; ++i) {
                draw_single_billboard_3d(rc, gs, &s_bbs[i], is_putting, fog_r, fog_g, fog_b, shad_tex);
            }
        }
    }

    /* 3D Championship Tee Markers flanking the active tee box when teeing off */
    if (gs->ball.current_surf == SURF_TEE && !is_putting) {
        int tgx = (gs->hole_count > 1) ? gs->holes[gs->current_hole].tee_gx : gs->tee_gx;
        int tgy = (gs->hole_count > 1) ? gs->holes[gs->current_hole].tee_gy : gs->tee_gy;
        float tcx = (float)tgx + 0.5f, tcy = (float)tgy + 0.5f;
        for (int side = -1; side <= 1; side += 2) {
            float mwx = tcx + s_cam.rgt_x * ((float)side * 0.62f) + s_cam.fwd_x * 0.08f;
            float mwy = tcy + s_cam.rgt_y * ((float)side * 0.62f) + s_cam.fwd_y * 0.08f;
            float msx, msy, mrz;
            if (project_3d(rc, mwx, mwy, sample_height_3d(gs, mwx, mwy) + 0.45f, &msx, &msy, &mrz) && mrz < 18.0f) {
                int mr = clamp_i((int)((s_cam.focal_px / mrz) * 0.048f), 4, 14);
                if (shad_tex) {
                    SDL_SetTextureAlphaMod(shad_tex, 130);
                    SDL_Rect sr = { (int)msx - mr, (int)msy - mr / 3, mr * 2 + 2, mr };
                    SDL_RenderCopy(r, shad_tex, NULL, &sr);
                }
                /* Gold-crested Bushwood / Championship spherical tee marker */
                fill_r(r, (int)msx - mr, (int)msy - mr, mr * 2, mr * 2 * 3 / 4 + 2,
                       (gs->theme == THEME_VALKENVANIA) ? 186 : 238,
                       (gs->theme == THEME_VALKENVANIA) ? 52  : 204,
                       (gs->theme == THEME_VALKENVANIA) ? 62  : 86, 255);
                fill_r(r, (int)msx - mr / 2, (int)msy - mr + 1, mr, mr / 2, 255, 248, 220, 220);
            }
        }
    }

    /* Links 2003 3D Putting Contour Mesh (drawn onto green turf, then active hole pin draws right on top!) */
    if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed && is_putting) {
        const int GX_N = 12, GY_N = 18;
        float step_r = 0.28f, step_f = 0.34f;
        float origin_x = gs->putt_reverse_cam ? ((float)gs->pin_gx + 0.5f) : bx;
        float origin_y = gs->putt_reverse_cam ? ((float)gs->pin_gy + 0.5f) : by;
        float t_sec = (float)rc->tick_count / 60.0f;

        for (int iy = 0; iy < GY_N; ++iy) {
            float df = -0.25f + (float)iy * step_f;
            for (int ix = -GX_N / 2; ix <= GX_N / 2; ++ix) {
                float dr = (float)ix * step_r;
                float wx0 = origin_x + s_cam.fwd_x * df + s_cam.rgt_x * dr;
                float wy0 = origin_y + s_cam.fwd_y * df + s_cam.rgt_y * dr;
                int g0x = (int)wx0, g0y = (int)wy0;
                if (g0x < 0 || g0x >= gw || g0y < 0 || g0y >= gh) continue;
                if (gs->grid[g0x][g0y].feature != FEAT_NONE) continue;
                uint8_t sf0 = gs->grid[g0x][g0y].surface;
                if (sf0 != SURF_GREEN && sf0 != SURF_FAIRWAY) continue;
                if (sf0 != SURF_GREEN) {
                    bool adj_grn = ((g0x > 0 && gs->grid[g0x - 1][g0y].surface == SURF_GREEN) ||
                                    (g0x + 1 < gw && gs->grid[g0x + 1][g0y].surface == SURF_GREEN) ||
                                    (g0y > 0 && gs->grid[g0x][g0y - 1].surface == SURF_GREEN) ||
                                    (g0y + 1 < gh && gs->grid[g0x][g0y + 1].surface == SURF_GREEN));
                    if (!adj_grn) continue;
                }

                float wz0 = sample_height_3d(gs, wx0, wy0) + 0.45f;
                float sx0, sy0, d0;
                if (!project_3d(rc, wx0, wy0, wz0, &sx0, &sy0, &d0)) continue;

                if (ix < GX_N / 2) {
                    float wx1 = wx0 + s_cam.rgt_x * step_r;
                    float wy1 = wy0 + s_cam.rgt_y * step_r;
                    int g1x = (int)wx1, g1y = (int)wy1;
                    bool ok1 = (g1x >= 0 && g1x < gw && g1y >= 0 && g1y < gh &&
                                gs->grid[g1x][g1y].feature == FEAT_NONE &&
                                (gs->grid[g1x][g1y].surface == SURF_GREEN || sf0 == SURF_GREEN));
                    float wz1 = sample_height_3d(gs, wx1, wy1) + 0.45f;
                    float sx1, sy1, d1;
                    if (ok1 && project_3d(rc, wx1, wy1, wz1, &sx1, &sy1, &d1)) {
                        float slope = wz0 - wz1;
                        float mag = fabsf(slope);
                        Uint8 cr = (mag > 0.45f) ? 255 : (Uint8)(110 + mag * 310.0f);
                        Uint8 cg = (mag > 0.70f) ? 168 : 246;
                        Uint8 cb = (mag > 0.35f) ? 110 : 206;
                        SDL_SetRenderDrawColor(r, cr, cg, cb, 148);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx1, (int)sy1);

                        if (mag > 0.035f) {
                            float spd = 0.55f + mag * 2.4f;
                            float raw = fmodf(t_sec * spd, 1.0f);
                            float bt = (slope >= 0.0f) ? raw : (1.0f - raw);
                            int bpx = (int)(sx0 + (sx1 - sx0) * bt);
                            int bpy = (int)(sy0 + (sy1 - sy0) * bt);
                            fill_r(r, bpx - 2, bpy - 2, 4, 4, 255, 246, 124, 238);
                        }
                    }
                }
                if (iy + 1 < GY_N) {
                    float wx2 = wx0 + s_cam.fwd_x * step_f;
                    float wy2 = wy0 + s_cam.fwd_y * step_f;
                    int g2x = (int)wx2, g2y = (int)wy2;
                    bool ok2 = (g2x >= 0 && g2x < gw && g2y >= 0 && g2y < gh &&
                                gs->grid[g2x][g2y].feature == FEAT_NONE &&
                                (gs->grid[g2x][g2y].surface == SURF_GREEN || sf0 == SURF_GREEN));
                    float wz2 = sample_height_3d(gs, wx2, wy2) + 0.45f;
                    float sx2, sy2, d2;
                    if (ok2 && project_3d(rc, wx2, wy2, wz2, &sx2, &sy2, &d2)) {
                        float up_slope = wz2 - wz0;
                        Uint8 cr = (up_slope > 0.25f) ? 250 : 108;
                        Uint8 cg = 238;
                        Uint8 cb = (up_slope < -0.25f) ? 255 : 178;
                        SDL_SetRenderDrawColor(r, cr, cg, cb, (ix == 0) ? 228 : 124);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx2, (int)sy2);
                    }
                }
            }
        }
    }

    /* Draw active putting pin right over the putting contour grid so the cup & pole never get crossed by grid lines */
    if (is_putting && gs->has_pin) {
        float px = (float)gs->pin_gx + 0.5f;
        float py = (float)gs->pin_gy + 0.5f;
        float sx, sy, rz;
        if (project_3d(rc, px, py, sample_height_3d(gs, px, py), &sx, &sy, &rz) && rz < 92.0f) {
            Billboard3D pin_bb;
            pin_bb.depth = rz; pin_bb.sx = sx; pin_bb.sy = sy;
            pin_bb.scale = (s_cam.focal_px / rz) / 88.0f;
            pin_bb.sid = SIM_SPR_COUNT; pin_bb.dir4 = 0; pin_bb.shadow = false;
            pin_bb.hole_flag_num = gs->current_hole + 1;
            draw_single_billboard_3d(rc, gs, &pin_bb, is_putting, fog_r, fog_g, fog_b, shad_tex);
        }
    }

    /* Links 2003 Simulated Curved Putt Break Guide OR Hardware 3D Quad Trajectory Ribbon! */
    if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed && is_putting) {
        net_putt_break_in = compute_links_putt_preview(rc, gs, true);
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float tsx, tsy, trz;
        if (project_3d(rc, tx, ty, sample_height_3d(gs, tx, ty) + 0.5f, &tsx, &tsy, &trz)) {
            int rx_px = clamp_i((int)((s_cam.focal_px / trz) * 0.14f), 7, 26);
            border_r(r, (int)tsx - rx_px, (int)tsy - rx_px / 2, rx_px * 2, rx_px, 84, 244, 255, 240);
            fill_r(r, (int)tsx - 1, (int)tsy - 22, 3, 22, 255, 224, 88, 250);
            fill_r(r, (int)tsx - 6, (int)tsy - 25, 13, 6, 255, 224, 88, 250);
        }
    } else if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed) {
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float tgz = sample_height_3d(gs, tx, ty);

        float apex = (gs->shot_shape == SHOT_HIGH_LOB) ? 140.0f :
                     ((gs->shot_shape == SHOT_LOW_PUNCH) ? 40.0f : 84.0f);
        apex *= ((float)gs->target_power_pct / 100.0f);
        float curve_lat = (gs->shot_shape == SHOT_DRAW) ? -1.8f :
                          ((gs->shot_shape == SHOT_FADE) ? 1.8f : 0.0f);

        const int STEPS = 38;
        float prev_sx = 0, prev_sy = 0, prev_gsx = 0, prev_gsy = 0, prev_hw = 2.5f;
        bool has_prev = false;

        static float     rib_xy[40 * 4 * 2];
        static SDL_Color rib_cl[40 * 4];
        static float     rib_uv[40 * 4 * 2];
        static int       rib_ix[40 * 6];
        int rvc = 0, ric = 0;
        float su, sv;
        cell_uv(MAT_SOLID, 0.5f, 0.5f, &su, &sv);

        for (int s = 0; s <= STEPS; ++s) {
            float t = (float)s / (float)STEPS;
            float lat = sinf(t * (float)M_PI) * curve_lat;
            float wx = bx + (tx - bx) * t + s_cam.rgt_x * lat;
            float wy = by + (ty - by) * t + s_cam.rgt_y * lat;
            float g_here = sample_height_3d(gs, wx, wy);
            float wz = bgz * (1.0f - t) + tgz * t + sinf(t * (float)M_PI) * apex + 1.2f;
            float sx, sy, rz, gsx, gsy, grz;
            if (project_3d(rc, wx, wy, wz, &sx, &sy, &rz) &&
                project_3d(rc, wx, wy, g_here + 0.4f, &gsx, &gsy, &grz)) {
                float hw = clamp_i((int)((s_cam.focal_px / rz) * 0.018f), 1, 5) * 0.65f + 0.8f;
                if (has_prev) {
                    SDL_SetRenderDrawColor(r, 12, 22, 16, 86);
                    SDL_RenderDrawLine(r, (int)prev_gsx, (int)prev_gsy, (int)gsx, (int)gsy);
                    if (use_hw && s_pfn_geom_raw && s_pbr_atlas_tex && rvc + 4 <= 40 * 4) {
                        SDL_Color c_arc = { 108, 240, 255, (Uint8)(230 - (int)(t * 85.0f)) };
                        emit_hw_quad(rib_xy, rib_cl, rib_uv, rib_ix, &rvc, &ric,
                                     prev_sx - prev_hw, prev_sy, c_arc, su, sv,
                                     prev_sx + prev_hw, prev_sy, c_arc, su, sv,
                                     sx - hw,           sy,      c_arc, su, sv,
                                     sx + hw,           sy,      c_arc, su, sv);
                    } else {
                        SDL_SetRenderDrawColor(r, 84, 236, 255, 225);
                        SDL_RenderDrawLine(r, (int)prev_sx - 1, (int)prev_sy, (int)sx - 1, (int)sy);
                        SDL_RenderDrawLine(r, (int)prev_sx + 1, (int)prev_sy, (int)sx + 1, (int)sy);
                        SDL_SetRenderDrawColor(r, 255, 246, 148, 245);
                        SDL_RenderDrawLine(r, (int)prev_sx, (int)prev_sy, (int)sx, (int)sy);
                    }
                }
                prev_sx = sx; prev_sy = sy; prev_hw = hw;
                prev_gsx = gsx; prev_gsy = gsy;
                has_prev = true;
            }
        }
        if (ric > 0 && use_hw && s_pfn_geom_raw && s_pbr_atlas_tex) {
            SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_BLEND);
            s_pfn_geom_raw(r, s_pbr_atlas_tex,
                           rib_xy, (int)(2 * sizeof(float)),
                           rib_cl, (int)sizeof(SDL_Color),
                           rib_uv, (int)(2 * sizeof(float)),
                           rvc, rib_ix, ric, (int)sizeof(int));
            SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_NONE);
        }

        float tsx, tsy, trz;
        if (project_3d(rc, tx, ty, tgz + 0.8f, &tsx, &tsy, &trz)) {
            int rx_px = clamp_i((int)((s_cam.focal_px / trz) * 0.85f), 10, 90);
            int ry_px = rx_px / 3 + 2;
            const int ESEG = 32;
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            for (int ring = 0; ring < 2; ++ring) {
                float erx = (ring == 0) ? (float)rx_px : ((float)rx_px * 0.50f);
                float ery = (ring == 0) ? (float)ry_px : ((float)ry_px * 0.50f);
                if (ring == 0) SDL_SetRenderDrawColor(r, 255, 232, 92, 240);
                else           SDL_SetRenderDrawColor(r, 84, 242, 255, 235);
                for (int s = 0; s < ESEG; ++s) {
                    float a0 = (float)s * (2.0f * (float)M_PI / (float)ESEG);
                    float a1 = (float)(s + 1) * (2.0f * (float)M_PI / (float)ESEG);
                    int x0 = (int)(tsx + cosf(a0) * erx), y0 = (int)(tsy + sinf(a0) * ery);
                    int x1 = (int)(tsx + cosf(a1) * erx), y1 = (int)(tsy + sinf(a1) * ery);
                    SDL_RenderDrawLine(r, x0, y0, x1, y1);
                    if (ring == 0) SDL_RenderDrawLine(r, x0, y0 + 1, x1, y1 + 1);
                }
            }
            float roll_tiles = (2.4f - (float)gs->shot_spin * 1.1f);
            float rwx = tx + s_cam.fwd_x * roll_tiles;
            float rwy = ty + s_cam.fwd_y * roll_tiles;
            float rsx, rsy, rrz;
            if (project_3d(rc, rwx, rwy, sample_height_3d(gs, rwx, rwy) + 0.8f, &rsx, &rsy, &rrz)) {
                SDL_SetRenderDrawColor(r, 255, 196, 72, 230);
                SDL_RenderDrawLine(r, (int)tsx, (int)tsy, (int)rsx, (int)rsy);
                fill_r(r, (int)rsx - 3, (int)rsy - 3, 6, 6, 255, 196, 72, 245);
            }
        }
    }

    /* Live 3D Toptracer Flight Trail, Impact Particles & Shaded Round 3D Golf Ball */
    if (gs->ball_trail_len > 1 && gs->ball.state != BALL_IDLE) {
        float psx = 0, psy = 0;
        bool hp = false;
        for (int i = 0; i < gs->ball_trail_len; ++i) {
            float twx = (float)gs->ball_trail_x[i] / (float)FIXED_ONE;
            float twy = (float)gs->ball_trail_y[i] / (float)FIXED_ONE;
            float t_g2d = (float)golf_get_ground_z_fixed(gs, gs->ball_trail_x[i], gs->ball_trail_y[i]) / (float)FIXED_ONE;
            float t_air = ((float)gs->ball_trail_z[i] / (float)FIXED_ONE) - t_g2d;
            if (t_air < 0.0f) t_air = 0.0f;
            float twz = sample_height_3d(gs, twx, twy) + t_air + 0.6f;
            float sx, sy, rz;
            if (project_3d(rc, twx, twy, twz, &sx, &sy, &rz)) {
                if (hp) {
                    SDL_SetRenderDrawColor(r, 255, 96, 68, 228);
                    SDL_RenderDrawLine(r, (int)psx, (int)psy, (int)sx, (int)sy);
                    SDL_RenderDrawLine(r, (int)psx + 1, (int)psy, (int)sx + 1, (int)sy);
                }
                psx = sx; psy = sy; hp = true;
            }
        }
    }

    update_and_draw_impact_particles_3d(rc, gs);

    /* Active pin distance HUD badge drawn ABOVE shot arc so the trajectory line never obscures it */
    if (used_gl_shaders && !is_putting && gs->has_pin) {
        float px = (float)gs->pin_gx + 0.5f;
        float py = (float)gs->pin_gy + 0.5f;
        float pin_gz = sample_height_3d(gs, px, py);
        float tsx, tsy, trz;
        if (project_3d(rc, px, py, pin_gz + 28.0f, &tsx, &tsy, &trz) && trz < 185.0f) {
            float ball_gz = sample_height_3d(gs, bx, by);
            int32_t pin_yds = golf_distance_to_pin_yards(gs);
            int elev_ft = (int)roundf((pin_gz - ball_gz) * 0.75f);
            char pbuf[64];
            snprintf(pbuf, sizeof(pbuf), "PIN %d YDS (%+d FT)", pin_yds, elev_ft);
            int32_t tw = 0, th = 0;
            ui_font_measure(UI_FONT_SM, pbuf, &tw, &th);
            int bx0 = (int)tsx - tw / 2 - 8, by0 = (int)tsy - 34;
            if (by0 > 64 && bx0 > 4 && bx0 + tw + 16 < W - 4) {
                fill_r(r, bx0, by0, tw + 16, 22, 14, 22, 34, 232);
                border_r(r, bx0, by0, tw + 16, 22, 248, 214, 102, 242);
                ui_font_draw(r, UI_FONT_SM, bx0 + 8, by0 + 2, pbuf, 255, 238, 138, 255, true);
            }
        }
    }

    float ball_air = (float)(gs->ball.z - gs->ball.ground_z) / (float)FIXED_ONE;
    if (ball_air < 0.0f) ball_air = 0.0f;
    float ball_wz = bgz + ball_air;
    float bsx = (float)W * 0.5f, bsy = (float)H * 0.78f, brz = 3.0f;
    bool ball_vis = (!gs->hole_completed) && project_3d(rc, bx, by, ball_wz + 0.65f, &bsx, &bsy, &brz);
    int br_px = 6;
    if (ball_vis) {
        br_px = clamp_i((int)((s_cam.focal_px / brz) * 0.036f), 3, 11);
        float gsx, gsy, grz;
        if (project_3d(rc, bx, by, bgz + 0.2f, &gsx, &gsy, &grz)) {
            if (shad_tex) {
                SDL_SetTextureAlphaMod(shad_tex, 160);
                SDL_Rect sdr = { (int)gsx - br_px - 3, (int)gsy - br_px / 2, (br_px + 3) * 2, br_px + 3 };
                SDL_RenderCopy(r, shad_tex, NULL, &sdr);
            } else {
                fill_r(r, (int)gsx - br_px, (int)gsy - br_px / 2, br_px * 2, br_px, 10, 18, 12, 145);
            }
        }
        if (gs->ball.state == BALL_IDLE && gs->ball.current_surf == SURF_TEE) {
            fill_r(r, (int)bsx - 1, (int)bsy + br_px - 1, 3, br_px + 4, 232, 194, 128, 255);
        }
        int bcx = (int)bsx, bcy = (int)bsy;
        float spin_phase = (gs->ball.state == BALL_IDLE) ? 0.0f : ((float)rc->tick_count * 0.65f);
        for (int dy = -br_px; dy <= br_px; ++dy) {
            float yf = (float)dy / (float)br_px;
            int hw = (int)(sqrtf(fmaxf(0.0f, 1.0f - yf * yf)) * (float)br_px + 0.45f);
            int shade = clamp_i(240 - (int)((yf + 0.35f) * 36.0f), 174, 253);
            fill_r(r, bcx - hw, bcy + dy, hw * 2 + 1, 1, (Uint8)(shade - 4), (Uint8)(shade - 2), (Uint8)shade, 255);
            /* Subtle rotating golf-ball dimple relief on medium/close views */
            if (br_px >= 5 && (abs(dy) & 1) == 0) {
                for (int dx = -hw + 2; dx <= hw - 2; dx += 3) {
                    int dimp = ((int)(dx + dy * 2 + (int)(spin_phase * 3.0f))) & 3;
                    if (dimp == 0) {
                        fill_r(r, bcx + dx, bcy + dy, 1, 1, (Uint8)(shade - 24), (Uint8)(shade - 20), (Uint8)(shade - 14), 195);
                    }
                }
            }
        }
        int hl = (br_px >= 7) ? 3 : 2;
        fill_r(r, bcx - br_px / 3 - 1, bcy - br_px / 3 - 1, hl, hl, 255, 255, 255, 255);
    }

    /* Stationary Side-On Links 2003 Golfer Anchored to World Shot Origin */
    bool ball_moving = (gs->ball.state == BALL_IN_FLIGHT ||
                        gs->ball.state == BALL_BOUNCING  ||
                        gs->ball.state == BALL_ROLLING);
    bool rev_putt_view = (is_putting && gs->putt_reverse_cam);
    bool show_fg_golfer = (gs->play_cam_mode != PLAY_CAM_SCOUT_3D) &&
                          !gs->hole_completed &&
                          ((gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0) ||
                           (ball_moving && (s_was_putt_stroke || gs->post_impact_ticks <= 15)));

    if (show_fg_golfer) {
        float gwx = (float)gs->golfer.x / (float)FIXED_ONE;
        float gwy = (float)gs->golfer.y / (float)FIXED_ONE;
        float ggz = sample_height_3d(gs, gwx, gwy);
        float osx = bsx, osy = bsy, orz = brz;
        if (project_3d(rc, gwx, gwy, ggz + 0.65f, &osx, &osy, &orz)) {
            SimSpriteId gid = pick_links_golfer_frame(gs);
            int32_t gw_px = 0, gh_px = 0, gax = 0, gay = 0;
            SDL_Texture *gtex = gpu_get_sprite_texture(r, gid, &gw_px, &gh_px, &gax, &gay);
            if (gtex && gw_px > 0 && gh_px > 0) {
                bool putt_stance = (ball_moving ? s_was_putt_stroke : is_putting);
                bool iron_stance = (!putt_stance && gs->current_club >= CLUB_4I && gs->current_club <= CLUB_LW);
                float club_reach_px = putt_stance ? 76.0f : (iron_stance ? 91.0f : 103.5f);

                if (rev_putt_view) {
                    float g_scale = (s_cam.focal_px / (orz > 1.2f ? orz : 1.2f)) / 540.0f;
                    if (g_scale > 1.15f) g_scale = 1.15f;
                    if (g_scale < 0.14f) g_scale = 0.14f;
                    int dw = (int)((float)gw_px * g_scale);
                    int dh = (int)((float)gh_px * g_scale);
                    int foot_x = (int)(osx + club_reach_px * g_scale) + br_px + 2;
                    int foot_y = (int)(osy + 3.5f * g_scale);
                    if (shad_tex && dw >= 10) {
                        SDL_SetTextureAlphaMod(shad_tex, 128);
                        SDL_Rect sr = { foot_x - (dw * 5) / 12, foot_y - (int)(10.0f * g_scale), (dw * 3) / 4, (int)(20.0f * g_scale) + 4 };
                        SDL_RenderCopy(r, shad_tex, NULL, &sr);
                    }
                    int flip_ax = dw - (int)((float)gax * g_scale);
                    SDL_Rect dst = { foot_x - flip_ax, foot_y - (int)((float)gay * g_scale), dw, dh };
                    SDL_RenderCopyEx(r, gtex, NULL, &dst, 0.0, NULL, SDL_FLIP_HORIZONTAL);
                } else {
                    float g_scale = ((float)H / 1080.0f) * (putt_stance ? 1.16f : 1.24f);
                    int dw = (int)((float)gw_px * g_scale);
                    int dh = (int)((float)gh_px * g_scale);
                    int foot_x = (int)(osx - club_reach_px * g_scale) - br_px - 1;
                    int foot_y = (int)(osy + 3.5f * g_scale);
                    if (foot_y > H - 124) foot_y = H - 124;

                    if (shad_tex) {
                        SDL_SetTextureAlphaMod(shad_tex, 142);
                        SDL_Rect sr = { foot_x - dw / 3, foot_y - 10, (dw * 3) / 4, 26 };
                        SDL_RenderCopy(r, shad_tex, NULL, &sr);
                    }
                    SDL_Rect dst = { foot_x - (int)((float)gax * g_scale), foot_y - (int)((float)gay * g_scale), dw, dh };
                    SDL_RenderCopy(r, gtex, NULL, &dst);
                }
            }
        }
    }

    /* Subtle Broadcast Optical Framing Vignette (before crisp 1080p HUD) */
    if (use_hw && s_pfn_geom_raw && s_pbr_atlas_tex) {
        SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_BLEND);
        float su, sv;
        cell_uv(MAT_SOLID, 0.5f, 0.5f, &su, &sv);
        float vxy[16];
        SDL_Color vcl[8];
        float vuv[16];
        int vix[12];
        int vvc = 0, vic = 0;
        SDL_Color c_dk = { 6, 10, 18, 68 };
        SDL_Color c_tr = { 6, 10, 18, 0 };
        emit_hw_quad(vxy, vcl, vuv, vix, &vvc, &vic,
                     0.0f, 0.0f, c_dk, su, sv, (float)W, 0.0f, c_dk, su, sv,
                     0.0f, 44.0f, c_tr, su, sv, (float)W, 44.0f, c_tr, su, sv);
        emit_hw_quad(vxy, vcl, vuv, vix, &vvc, &vic,
                     0.0f, (float)H - 150.0f, c_tr, su, sv, (float)W, (float)H - 150.0f, c_tr, su, sv,
                     0.0f, (float)H, c_dk, su, sv, (float)W, (float)H, c_dk, su, sv);
        s_pfn_geom_raw(r, s_pbr_atlas_tex,
                       vxy, (int)(2 * sizeof(float)),
                       vcl, (int)sizeof(SDL_Color),
                       vuv, (int)(2 * sizeof(float)),
                       vvc, vix, vic, (int)sizeof(int));
        SDL_SetTextureBlendMode(s_pbr_atlas_tex, SDL_BLENDMODE_NONE);
    }

    /* ========================================================================= */
    /* LINKS 2003 / PGA TOUR 2K BROADCAST HUD & SHOT CONSOLE                     */
    /* ========================================================================= */
    fill_r(r, 14, 12, 504, 52, 12, 18, 28, 228);
    border_r(r, 14, 12, 504, 52, 232, 198, 96, 215);
    draw_btn_3d(r, 22,  20, 210, 36, "<< OVERHEAD: PLACE SHOT", false, 44, 148, 84);
    draw_btn_3d(r, 238, 20, 142, 36, "OVERVIEW / BUILD", false, 48, 112, 168);
    if (is_putting) {
        draw_btn_3d(r, 386, 20, 124, 36,
                    gs->putt_reverse_cam ? "GOLFER CAM" : "REVERSE CAM",
                    gs->putt_reverse_cam, 166, 112, 42);
    } else {
        draw_btn_3d(r, 386, 20, 124, 36,
                    (gs->play_cam_mode == PLAY_CAM_SCOUT_3D) ? "GOLFER CAM" : "SCOUT CAM",
                    gs->play_cam_mode == PLAY_CAM_SCOUT_3D, 166, 112, 42);
    }

    int bug_w = 540, bug_x = W / 2 - bug_w / 2;
    fill_r(r, bug_x, 12, bug_w, 54, 12, 18, 28, 234);
    fill_r(r, bug_x, 12, bug_w, 3, 244, 206, 92, 255);
    border_r(r, bug_x, 12, bug_w, 54, 88, 118, 156, 210);
    char hbuf[128];
    if (is_putting && gs->has_pin) {
        float pdx = ((float)gs->pin_gx + 0.5f) - bx;
        float pdy = ((float)gs->pin_gy + 0.5f) - by;
        float total_in = sqrtf(pdx * pdx + pdy * pdy) * 252.0f;
        int ft = (int)(total_in / 12.0f);
        int in_rem = (int)fmodf(total_in, 12.0f);
        float pgz = sample_height_3d(gs, (float)gs->pin_gx + 0.5f, (float)gs->pin_gy + 0.5f);
        int elev_in = (int)roundf((pgz - bgz) * 1.85f);
        snprintf(hbuf, sizeof(hbuf), "HOLE %d/%d  |  PAR %d  |  PUTT %d FT %d IN  |  STROKE %d",
                 gs->current_hole + 1, gs->hole_count, gs->par, ft, in_rem, gs->strokes + 1);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, 20, hbuf, 250, 252, 255, 255, true);

        int brk_in = (int)roundf(fabsf(net_putt_break_in));
        const char *slope_str = (elev_in > 0) ? "UPHILL" : ((elev_in < 0) ? "DOWNHILL" : "LEVEL");
        if (brk_in <= 1) {
            snprintf(hbuf, sizeof(hbuf), "GREEN READ: %s %+d IN  |  STRAIGHT PUTT", slope_str, elev_in);
        } else {
            snprintf(hbuf, sizeof(hbuf), "GREEN READ: %s %+d IN  |  BREAKS ~%d IN %s",
                     slope_str, elev_in, brk_in, (net_putt_break_in > 0.0f) ? "RIGHT" : "LEFT");
        }
        ui_font_draw_centered(r, UI_FONT_SM, W / 2, 43, hbuf, 142, 248, 196, 255, true);
    } else {
        int32_t pin_yds = golf_distance_to_pin_yards(gs);
        snprintf(hbuf, sizeof(hbuf), "HOLE %d/%d  |  PAR %d  |  %d YDS TO PIN  |  STROKE %d",
                 gs->current_hole + 1, gs->hole_count, gs->par, pin_yds, gs->strokes + 1);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, 20, hbuf, 250, 250, 255, 255, true);
        snprintf(hbuf, sizeof(hbuf), "%s  |  FUN %d%%  |  TREASURY $%d",
                 golf_get_tournament_name(gs->theme), gs->fun_rating, gs->club_funds);
        ui_font_draw_centered(r, UI_FONT_SM, W / 2, 43, hbuf, 198, 220, 242, 255, true);
    }

    int wx_card = W - 248;
    fill_r(r, wx_card, 12, 234, 82, 12, 18, 28, 232);
    border_r(r, wx_card, 12, 234, 82, 88, 118, 156, 210);
    int dial_cx = wx_card + 36, dial_cy = 53;
    border_r(r, dial_cx - 22, dial_cy - 22, 44, 44, 118, 154, 194, 220);
    float w_rad = (((float)gs->wind.angle - (float)gs->aim_angle) / 256.0f) * 2.0f * (float)M_PI - (float)M_PI * 0.5f;
    int tip_x = dial_cx + (int)(cosf(w_rad) * 18.0f);
    int tip_y = dial_cy + (int)(sinf(w_rad) * 18.0f);
    SDL_SetRenderDrawColor(r, 96, 234, 255, 255);
    SDL_RenderDrawLine(r, dial_cx, dial_cy, tip_x, tip_y);
    fill_r(r, tip_x - 3, tip_y - 3, 6, 6, 255, 224, 96, 255);

    char wbuf[48];
    snprintf(wbuf, sizeof(wbuf), "WIND %d MPH", (int)FROM_FIXED(gs->wind.speed));
    ui_font_draw(r, UI_FONT_MD, wx_card + 70, 20, wbuf, 134, 232, 255, 255, true);
    int32_t lie_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
    snprintf(wbuf, sizeof(wbuf), "LIE: %s (%d%%)", golf_get_surface_name(gs->ball.current_surf), lie_pct);
    ui_font_draw(r, UI_FONT_SM, wx_card + 70, 46, wbuf,
                 lie_pct >= 95 ? 136 : 255, lie_pct >= 95 ? 248 : 212, 128, 255, true);
    ui_font_draw(r, UI_FONT_SM, wx_card + 70, 66,
                 is_putting ? "Click green to place aim" : "Click 3D fairway to aim",
                 176, 198, 222, 255, true);

    /* ========================================================================= */
    /* MICROSOFT LINKS 2003 LIVE PICTURE-IN-PICTURE (PiP) PIN / LANDING CAMERA   */
    /* ========================================================================= */
    if (!is_putting && !gs->hole_completed && W >= 800 && gs->has_pin) {
        int pip_x = W - 262;
        int pip_y = 102;
        int pip_w = 248;
        int pip_h = 152;
        if (!s_pip_pin_cam_on) {
            draw_btn_3d(r, pip_x, pip_y, pip_w, 28, "SHOW LIVE PIN CAM [P]", false, 42, 114, 158);
        } else {
            /* Outer Broadcast Bevel & Header Strip */
            fill_r(r, pip_x - 3, pip_y - 3, pip_w + 6, pip_h + 28, 10, 16, 26, 238);
            border_r(r, pip_x - 3, pip_y - 3, pip_w + 6, pip_h + 28, 238, 202, 92, 235);
            fill_r(r, pip_x - 2, pip_y - 2, pip_w + 4, 22, 20, 34, 52, 245);

            float pin_wx = (float)((gs->hole_count > 1) ? gs->holes[gs->current_hole].pin_gx : gs->pin_gx) + 0.5f;
            float pin_wy = (float)((gs->hole_count > 1) ? gs->holes[gs->current_hole].pin_gy : gs->pin_gy) + 0.5f;
            float pin_gz = sample_height_3d(gs, pin_wx, pin_wy);

            /* Position green-side broadcast camera behind/beside the flagstick looking toward incoming shot! */
            float sdx = bx - pin_wx, sdy = by - pin_wy;
            float slen = sqrtf(sdx * sdx + sdy * sdy);
            float dir_x = (slen > 0.2f) ? (sdx / slen) : -s_cam.fwd_x;
            float dir_y = (slen > 0.2f) ? (sdy / slen) : -s_cam.fwd_y;
            float side_x = -dir_y, side_y = dir_x;

            GlUltraCamera pcam;
            pcam.cam_x = pin_wx - dir_x * 4.4f + side_x * 2.3f;
            pcam.cam_y = pin_wy - dir_y * 4.4f + side_y * 2.3f;
            float look_tx = pin_wx + dir_x * 1.1f;
            float look_ty = pin_wy + dir_y * 1.1f;
            float ldx = look_tx - pcam.cam_x, ldy = look_ty - pcam.cam_y;
            float llen = sqrtf(ldx * ldx + ldy * ldy) + 1e-4f;
            pcam.fwd_x = ldx / llen;
            pcam.fwd_y = ldy / llen;
            pcam.rgt_x = -pcam.fwd_y;
            pcam.rgt_y =  pcam.fwd_x;
            pcam.cam_z = fmaxf(pin_gz, sample_height_3d(gs, pcam.cam_x, pcam.cam_y)) + 48.0f;
            pcam.fov_tan = 0.56f;
            pcam.focal_px = ((float)pip_w * 0.5f) / pcam.fov_tan;
            pcam.pitch_y_off = (float)pip_h * 0.34f;

            SDL_Rect pip_vp = { pip_x, pip_y + 21, pip_w, pip_h };
            if (!gl_ultra_render_3d_view(rc, gs, &pcam, s_shadow_map, &pip_vp, true)) {
                /* Clean Non-GL Clipped Broadcast Green/Pin Camera Fallback (Direct3D / Software) */
                SDL_RenderSetClipRect(r, &pip_vp);
                int hor_py = pip_vp.y + (int)pcam.pitch_y_off;
                fill_r(r, pip_vp.x, pip_vp.y, pip_vp.w, hor_py - pip_vp.y,
                       (gs->theme == THEME_VALKENVANIA) ? 26 : 68,
                       (gs->theme == THEME_VALKENVANIA) ? 38 : 138,
                       (gs->theme == THEME_VALKENVANIA) ? 72 : 206, 255);
                fill_r(r, pip_vp.x, hor_py, pip_vp.w, pip_vp.y + pip_vp.h - hor_py,
                       (gs->theme == THEME_VALKENVANIA) ? 38 : ((gs->theme == THEME_LA_PLAYA) ? 148 : 54),
                       (gs->theme == THEME_VALKENVANIA) ? 72 : ((gs->theme == THEME_LA_PLAYA) ? 136 : 132),
                       (gs->theme == THEME_VALKENVANIA) ? 52 : ((gs->theme == THEME_LA_PLAYA) ? 94  : 46), 255);
                /* Sample green/apron/bunker tiles in front of PiP camera */
                for (int gz_i = 16; gz_i >= 1; --gz_i) {
                    float d0 = 1.1f + (float)gz_i * 0.65f;
                    for (int gx_i = -8; gx_i <= 8; ++gx_i) {
                        float rx0 = (float)gx_i * 0.55f;
                        float twx = pcam.cam_x + pcam.fwd_x * d0 + pcam.rgt_x * rx0;
                        float twy = pcam.cam_y + pcam.fwd_y * d0 + pcam.rgt_y * rx0;
                        int igx = (int)floorf(twx), igy = (int)floorf(twy);
                        if (igx < 0 || igx >= gw || igy < 0 || igy >= gh) continue;
                        uint8_t psf = gs->grid[igx][igy].surface;
                        float tgz = sample_height_3d(gs, twx, twy);
                        int psx = pip_vp.x + pip_w / 2 + (int)((rx0 / d0) * pcam.focal_px);
                        int psy = pip_vp.y + (int)(pcam.pitch_y_off - (((tgz - pcam.cam_z) / 30.0f) / d0) * pcam.focal_px);
                        int pw_cell = clamp_i((int)((0.62f / d0) * pcam.focal_px) + 2, 3, 44);
                        int ph_cell = clamp_i(pw_cell / 2 + 2, 2, 24);
                        Uint8 cr = 58, cg = 148, cb = 50;
                        if (psf == SURF_GREEN)      { int st = ((igx + igy) & 1) ? 10 : -8; cr = (Uint8)(92 + st); cg = (Uint8)(202 + st); cb = 74; }
                        else if (psf == SURF_SAND)  { cr = 234; cg = 212; cb = 160; }
                        else if (psf == SURF_WATER) { cr = 38;  cg = 114; cb = 174; }
                        else if (psf == SURF_FAIRWAY) { cr = 74; cg = 172; cb = 58; }
                        fill_r(r, psx - pw_cell / 2, psy - ph_cell / 2, pw_cell, ph_cell, cr, cg, cb, 255);
                    }
                }
                /* Draw Active Flagstick inside PiP fallback */
                float p_dx = pin_wx - pcam.cam_x, p_dy = pin_wy - pcam.cam_y;
                float p_rz = p_dx * pcam.fwd_x + p_dy * pcam.fwd_y;
                float p_rx = p_dx * pcam.rgt_x + p_dy * pcam.rgt_y;
                if (p_rz > 0.4f) {
                    int fsx = pip_vp.x + pip_w / 2 + (int)((p_rx / p_rz) * pcam.focal_px);
                    int fsy = pip_vp.y + (int)(pcam.pitch_y_off - (((pin_gz - pcam.cam_z) / 30.0f) / p_rz) * pcam.focal_px);
                    int fph = clamp_i((int)((0.85f / p_rz) * pcam.focal_px), 24, 72);
                    fill_r(r, fsx - 4, fsy - 2, 9, 4, 24, 30, 24, 240);
                    fill_r(r, fsx - 1, fsy - fph, 2, fph, 246, 248, 252, 255);
                    fill_r(r, fsx + 1, fsy - fph, 16, 10, 238, 48, 44, 255);
                }
                SDL_RenderSetClipRect(r, NULL);
            }

            /* Overlay Live Incoming 3D Golf Ball + Ground Shadow + Aim Ring inside PiP Window! */
            SDL_RenderSetClipRect(r, &pip_vp);
            {
                float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
                float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
                float adx = tx - pcam.cam_x, ady = ty - pcam.cam_y;
                float arz = adx * pcam.fwd_x + ady * pcam.fwd_y;
                float arx = adx * pcam.rgt_x + ady * pcam.rgt_y;
                if (arz > 0.4f && gs->ball.state == BALL_IDLE) {
                    float agz = sample_height_3d(gs, tx, ty);
                    int asx = pip_vp.x + pip_w / 2 + (int)((arx / arz) * pcam.focal_px);
                    int asy = pip_vp.y + (int)(pcam.pitch_y_off - (((agz - pcam.cam_z) / 30.0f) / arz) * pcam.focal_px);
                    border_r(r, asx - 9, asy - 4, 18, 8, 92, 242, 255, 225);
                }

                float bdx = bx - pcam.cam_x, bdy = by - pcam.cam_y;
                float p_brz = bdx * pcam.fwd_x + bdy * pcam.fwd_y;
                float p_brx = bdx * pcam.rgt_x + bdy * pcam.rgt_y;
                if (p_brz > 0.35f && p_brz < 38.0f) {
                    int p_gsx = pip_vp.x + pip_w / 2 + (int)((p_brx / p_brz) * pcam.focal_px);
                    int p_gsy = pip_vp.y + (int)(pcam.pitch_y_off - (((bgz - pcam.cam_z) / 30.0f) / p_brz) * pcam.focal_px);
                    int p_bsx = p_gsx;
                    int p_bsy = pip_vp.y + (int)(pcam.pitch_y_off - (((ball_wz + 0.5f - pcam.cam_z) / 30.0f) / p_brz) * pcam.focal_px);
                    int pr = clamp_i((int)((pcam.focal_px / p_brz) * 0.055f), 2, 7);
                    fill_r(r, p_gsx - pr, p_gsy - 1, pr * 2, 3, 8, 16, 10, 145);
                    fill_r(r, p_bsx - pr, p_bsy - pr, pr * 2 + 1, pr * 2 + 1, 252, 252, 255, 255);
                }
            }
            SDL_RenderSetClipRect(r, NULL);
            border_r(r, pip_vp.x, pip_vp.y, pip_vp.w, pip_vp.h, 96, 134, 174, 210);

            char pip_lbl[64];
            int rem_yds = (int)roundf(sqrtf((bx - pin_wx) * (bx - pin_wx) + (by - pin_wy) * (by - pin_wy)) * 7.0f);
            snprintf(pip_lbl, sizeof(pip_lbl), "LIVE PIN CAM  |  %d YDS  [P]", rem_yds);
            /* Pulsing red live broadcast tally dot */
            if (((rc->tick_count / 20) & 1) == 0) {
                fill_r(r, pip_x + 7, pip_y + 5, 7, 7, 246, 56, 48, 255);
            }
            ui_font_draw(r, UI_FONT_SM, pip_x + 20, pip_y - 1, pip_lbl, 255, 236, 148, 255, true);
        }
    }

    if (gs->banner_timer > 0 && gs->banner_text[0]) {
        int32_t btw = 0, bth = 0;
        ui_font_measure(UI_FONT_MD, gs->banner_text, &btw, &bth);
        int bw = btw + 44, bx0 = W / 2 - bw / 2, by0 = 74;
        fill_r(r, bx0, by0, bw, 36, 14, 22, 34, 236);
        border_r(r, bx0, by0, bw, 36, 248, 214, 102, 240);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, by0 + 7, gs->banner_text, 255, 234, 128, 255, true);
    }

    int dock_h = 114, dock_y = H - dock_h;
    fill_r(r, 10, dock_y - 4, W - 20, dock_h, 12, 18, 28, 238);
    fill_r(r, 10, dock_y - 4, W - 20, 3, 242, 206, 98, 245);
    border_r(r, 10, dock_y - 4, W - 20, dock_h, 82, 112, 148, 215);

    const ClubData *cd = golf_get_club_data(gs->current_club);
    draw_btn_3d(r, 22,  dock_y + 8,  36, 40, "<", false, 48, 120, 176);
    fill_r(r, 62, dock_y + 8, 188, 40, 22, 36, 56, 245);
    border_r(r, 62, dock_y + 8, 188, 40, 122, 158, 198, 225);
    char ctitle[48];
    if (cd && cd->is_putter) snprintf(ctitle, sizeof(ctitle), "PUTTER (75 FT)");
    else                     snprintf(ctitle, sizeof(ctitle), "%s (%dy)", cd ? cd->name : "Driver", cd ? cd->nominal_yards : 260);
    ui_font_draw_centered(r, UI_FONT_MD, 156, dock_y + 17, ctitle, 255, 232, 124, 255, true);
    draw_btn_3d(r, 254, dock_y + 8,  36, 40, ">", false, 48, 120, 176);

    draw_btn_3d(r, 22,  dock_y + 56, 36, 34, "-", false, 52, 98, 146);
    fill_r(r, 62, dock_y + 56, 188, 34, 18, 28, 44, 235);
    border_r(r, 62, dock_y + 56, 188, 34, 92, 122, 156, 200);
    const char *spin_lbl = is_putting ? "STIMP: 11.0 TOUR" :
                           ((gs->shot_spin >= 2) ? "MAX BACKSPIN" :
                            (gs->shot_spin == 1) ? "BACKSPIN +1" :
                            (gs->shot_spin == -1) ? "TOPSPIN -1" :
                            (gs->shot_spin <= -2) ? "MAX TOPSPIN" : "SPIN: NORMAL");
    ui_font_draw_centered(r, UI_FONT_SM, 156, dock_y + 64, spin_lbl, 168, 232, 255, 255, true);
    draw_btn_3d(r, 254, dock_y + 56, 36, 34, "+", false, 52, 98, 146);

    static const char *sh_short[5] = { "NORM", "LOB", "PUNCH", "DRAW", "FADE" };
    for (int s = 0; s < 5; ++s) {
        draw_btn_3d(r, 308 + s * 72, dock_y + 8, 68, 30, sh_short[s],
                    (int)gs->shot_shape == s, 46, 134, 186);
    }

    int sl_x = 350, sl_w = 272, sl_y = dock_y + 58;
    int min_p = (cd && cd->is_putter) ? 3 : 20;
    int max_p = (cd && cd->is_putter) ? 140 : 125;
    draw_btn_3d(r, 308, dock_y + 48, 38, 42, (cd && cd->is_putter) ? "-2FT" : "-5%", false, 52, 98, 146);
    fill_r(r, sl_x, sl_y, sl_w, 16, 22, 32, 48, 255);
    border_r(r, sl_x, sl_y, sl_w, 16, 112, 146, 184, 230);
    int pct = clamp_i(gs->target_power_pct, min_p, max_p);
    int fill_w = ((pct - min_p) * (sl_w - 4)) / (max_p - min_p);
    fill_r(r, sl_x + 2, sl_y + 2, fill_w, 12, 58, 198, 124, 245);
    fill_r(r, sl_x + 2 + fill_w - 3, sl_y - 3, 6, 22, 255, 236, 112, 255);

    char pstr[64];
    if (cd && cd->is_putter) {
        float adx = ((float)gs->aim_target_x - (float)gs->ball.x) / (float)FIXED_ONE;
        float ady = ((float)gs->aim_target_y - (float)gs->ball.y) / (float)FIXED_ONE;
        int putt_ft = (int)roundf(sqrtf(adx * adx + ady * ady) * 21.0f);
        if (putt_ft < 1) putt_ft = 1;
        snprintf(pstr, sizeof(pstr), "PUTT WEIGHT: %d FT  (%d%% SCALE)", putt_ft, pct);
    } else {
        snprintf(pstr, sizeof(pstr), "SET POWER: %d%%  ->  TARGET %d YDS", pct, gs->aim_distance_yds);
    }
    ui_font_draw_centered(r, UI_FONT_SM, sl_x + sl_w / 2, dock_y + 77, pstr, 244, 236, 168, 255, true);
    draw_btn_3d(r, sl_x + sl_w + 4, dock_y + 48, 38, 42, (cd && cd->is_putter) ? "+2FT" : "+5%", false, 52, 98, 146);

    draw_btn_3d(r, 676, dock_y + 8,  78, 30, "<< AIM L", false, 56, 92, 134);
    draw_btn_3d(r, 760, dock_y + 8,  78, 30, "AIM R >>", false, 56, 92, 134);

    if (gs->hole_completed) {
        draw_btn_3d(r, 850, dock_y + 18, W - 874, 72,
                    (gs->hole_count > 1) ? "HOLE COMPLETE!  NEXT HOLE (OVERVIEW) >>" : "HOLE COMPLETE!  OVERVIEW / REPLAY >>",
                    true, 42, 158, 84);
    } else {
        int mx0 = 676, mw = W - mx0 - 178;
        if (mw < 140) mw = 140;
        int my0 = dock_y + 46, mh = 44;
        fill_r(r, mx0, my0, mw, mh, 14, 20, 30, 250);
        border_r(r, mx0, my0, mw, mh, 136, 168, 206, 235);

        float sw_c = (float)gs->swing.sweetspot_center / (float)FIXED_ONE;
        int sw_x = mx0 + 2 + (int)(sw_c * (float)(mw - 4));
        fill_r(r, sw_x - 10, my0 + 3, 20, mh - 6, 64, 224, 248, 145);

        for (int i = 0; i < 36; ++i) {
            int sx = mx0 + 3 + (i * (mw - 6)) / 36;
            int sw = (mw - 6) / 36 + 1;
            float u = (float)i / 36.0f;
            Uint8 cr = (u < 0.20f) ? 64 : ((u < 0.80f) ? (Uint8)(64 + (u - 0.20f) * 300.0f) : 244);
            Uint8 cg = (u < 0.68f) ? 212 : (Uint8)(212 - (u - 0.68f) * 440.0f);
            fill_r(r, sx, my0 + 8, sw, mh - 16, cr, cg, 68, 195);
        }

        float tp_u = (float)(pct - min_p) / (float)(max_p - min_p);
        if (tp_u < 0.05f) tp_u = 0.05f;
        if (tp_u > 1.0f) tp_u = 1.0f;
        int tp_x = mx0 + 3 + (int)(tp_u * (float)(mw - 8));
        fill_r(r, tp_x - 2, my0 - 4, 4, mh + 8, 255, 218, 72, 255);

        float cpos = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        int cur_x = mx0 + 3 + (int)(cpos * (float)(mw - 8));
        fill_r(r, cur_x - 3, my0 - 3, 6, mh + 6, 255, 255, 255, 255);

        const char *m_hint = gs->has_pending_shot                         ? "SWINGING..." :
                             (gs->post_shot_settle_ticks > 0)             ? "BALL SETTLING - SWITCHING TO GOLFER..." :
                             (gs->swing.state == SWING_STATE_READY)       ? "SPACE / CLICK METER: 3-CLICK SWING" :
                             (gs->swing.state == SWING_STATE_POWER)       ? "CLICK AT GOLD PIN FOR TARGET POWER!" :
                             (gs->swing.state == SWING_STATE_ACCURACY)    ? "CLICK AT CYAN SWEETSPOT FOR IMPACT!" :
                                                                            "FOLLOWING BALL FLIGHT...";
        ui_font_draw(r, UI_FONT_SM, 850, dock_y + 14, m_hint, 246, 234, 154, 255, true);

        draw_btn_3d(r, W - 164, dock_y + 12, 142, 78, is_putting ? "STROKE PUTT" : "AUTO-SWING", true, 44, 152, 82);
    }
}

/* ========================================================================= */
/* 3D INTERACTION & SUB-INCH RAYMARCHED AIM PLACEMENT                        */
/* ========================================================================= */
bool links3d_handle_click(GpuRenderContext *rc, GolfState *gs, int32_t mx, int32_t my,
                          bool is_drag, bool *out_switched_overview) {
    if (out_switched_overview) *out_switched_overview = false;
    int W = rc->width, H = rc->height;
    const ClubData *cd = golf_get_club_data(gs->current_club);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);

    if (!is_drag && !is_putting && !gs->hole_completed && W >= 800 && gs->has_pin) {
        int pip_x = W - 262, pip_y = 102, pip_w = 248;
        int hdr_h = s_pip_pin_cam_on ? 24 : 28;
        if (mx >= pip_x - 3 && mx <= pip_x + pip_w + 3 && my >= pip_y - 3 && my <= pip_y + hdr_h) {
            s_pip_pin_cam_on = !s_pip_pin_cam_on;
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            return true;
        }
    }

    if (!is_drag && my >= 12 && my <= 64 && mx >= 14 && mx <= 518) {
        if (mx >= 22 && mx <= 232) {
            golf_enter_overview_place_shot(gs);
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            if (out_switched_overview) *out_switched_overview = true;
            return true;
        }
        if (mx >= 238 && mx <= 380) {
            golf_exit_to_overview_place_tee(gs);
            if (out_switched_overview) *out_switched_overview = true;
            return true;
        }
        if (mx >= 386 && mx <= 510) {
            if (is_putting) {
                gs->putt_reverse_cam = !gs->putt_reverse_cam;
            } else {
                gs->play_cam_mode = (gs->play_cam_mode == PLAY_CAM_SCOUT_3D) ? PLAY_CAM_LINKS_3D : PLAY_CAM_SCOUT_3D;
            }
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            return true;
        }
    }

    int dock_h = 114, dock_y = H - dock_h;
    int sl_x = 350, sl_w = 272;
    int min_p = (cd && cd->is_putter) ? 3 : 20;
    int max_p = (cd && cd->is_putter) ? 140 : 125;

    if (my >= dock_y + 46 && my <= dock_y + 92 && mx >= sl_x && mx <= sl_x + sl_w) {
        int pct = min_p + ((mx - sl_x) * (max_p - min_p)) / sl_w;
        golf_set_target_power_pct(gs, pct);
        return true;
    }
    if (is_drag) return false;

    if (my >= dock_y - 4) {
        if (my >= dock_y + 8 && my <= dock_y + 48) {
            if (mx >= 22 && mx <= 58)   { golf_change_club(gs, 1);  gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 254 && mx <= 290) { golf_change_club(gs, -1); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 62 && mx <= 250)  { golf_change_club(gs, 1);  gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            for (int s = 0; s < 5; ++s) {
                int bx0 = 308 + s * 72;
                if (mx >= bx0 && mx <= bx0 + 68) {
                    golf_set_shot_shape(gs, (ShotShape)s);
                    gs->audio_event = AUDIO_EVT_UI_CLICK;
                    return true;
                }
            }
            if (mx >= 676 && mx <= 754) { golf_nudge_aim_fine(gs, -1, false); return true; }
            if (mx >= 760 && mx <= 838) { golf_nudge_aim_fine(gs,  1, false); return true; }
        }
        if (my >= dock_y + 56 && my <= dock_y + 92) {
            if (mx >= 22 && mx <= 58)   { golf_set_shot_spin(gs, gs->shot_spin - 1); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 254 && mx <= 290) { golf_set_shot_spin(gs, gs->shot_spin + 1); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
        }
        if (my >= dock_y + 48 && my <= dock_y + 92) {
            int step = (cd && cd->is_putter) ? 3 : 5;
            if (mx >= 308 && mx <= 346) { golf_set_target_power_pct(gs, gs->target_power_pct - step); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= sl_x + sl_w + 4 && mx <= sl_x + sl_w + 42) { golf_set_target_power_pct(gs, gs->target_power_pct + step); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
        }
        if (gs->hole_completed && mx >= 850) {
            if (gs->hole_count > 1) golf_advance_to_next_hole(gs);
            else golf_replay_hole(gs);
            gs->mode = MODE_PLAY;
            gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
            gs->shooting_mode = false;
            gs->aim_planted = false;
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            if (out_switched_overview) *out_switched_overview = true;
            return true;
        }
        if (!gs->hole_completed && gs->ball.state == BALL_IDLE && !gs->has_pending_shot &&
            gs->post_shot_settle_ticks == 0 && mx >= W - 164 && mx <= W - 22) {
            golf_execute_shot(gs);
            return true;
        }
        if (!gs->hole_completed && gs->ball.state == BALL_IDLE && !gs->has_pending_shot &&
            gs->post_shot_settle_ticks == 0 && mx >= 676 && mx < W - 170 && my >= dock_y + 44) {
            golf_swing_click(gs);
            return true;
        }
        return true;
    }

    if (gs->ball.state == BALL_IDLE && gs->swing.state == SWING_STATE_READY &&
        !gs->has_pending_shot && gs->post_shot_settle_ticks == 0 && my > 68 && my < dock_y - 6) {
        float u = ((float)mx - (float)W * 0.5f) / s_cam.focal_px;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;
        int gw = active_w3d(gs), gh = active_h3d(gs);
        for (float d = 0.7f; d < 150.0f; d += (is_putting ? 0.08f : 0.22f)) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            if (wx < 0.5f || wy < 0.5f || wx >= (float)gw - 0.5f || wy >= (float)gh - 0.5f) continue;
            float gz = sample_height_3d(gs, wx, wy);
            float sy = s_cam.pitch_y_off - (((gz - s_cam.cam_z) / 30.0f) / d) * s_cam.focal_px;
            if ((float)my >= sy - 10.0f && (float)my <= sy + 14.0f) {
                if (is_putting) gs->has_custom_club = true;
                golf_set_aim_target(gs, (fixed)(wx * (float)FIXED_ONE), (fixed)(wy * (float)FIXED_ONE));
                return true;
            }
        }
    }
    return false;
}
