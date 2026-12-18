#include "links3d_render.h"
#include "sim_sprites.h"
#include "ui_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Internal 3D continuous heightfield framebuffer (upscaled smoothly via hardware bilinear filter) */
#define L3D_BUF_W  864
#define L3D_BUF_H  486

static SDL_Texture *s_l3d_tex = NULL;
static uint32_t    *s_l3d_px  = NULL;

/* Cached per-frame 3D camera parameters for mouse unprojection & sprite projection */
typedef struct {
    float cam_x, cam_y, cam_z;   /* World coordinates (x,y in tiles; z in world vertical px) */
    float fwd_x, fwd_y;          /* Horizontal unit forward vector */
    float rgt_x, rgt_y;          /* Horizontal unit right vector */
    float pitch_y_off;           /* Horizon screen-Y in full window coordinates */
    float focal_px;              /* Perspective focal length in full window pixels */
    float fov_tan;               /* Horizontal half-FOV tangent */
} LinksCam3D;

static LinksCam3D s_cam;

static inline uint32_t pack_argb(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t lerp_rgb32(uint32_t c0, uint32_t c1, int t256) {
    if (t256 <= 0) return c0;
    if (t256 >= 256) return c1;
    int inv = 256 - t256;
    int r = ((((int)(c0 >> 16) & 0xFF) * inv) + (((int)(c1 >> 16) & 0xFF) * t256)) >> 8;
    int g = ((((int)(c0 >> 8)  & 0xFF) * inv) + (((int)(c1 >> 8)  & 0xFF) * t256)) >> 8;
    int b = ((((int)c0         & 0xFF) * inv) + (((int)c1         & 0xFF) * t256)) >> 8;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t hash_u32(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline int32_t active_w3d(const GolfState *gs) {
    return (gs && gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
}
static inline int32_t active_h3d(const GolfState *gs) {
    return (gs && gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
}

bool links3d_init(SDL_Renderer *renderer) {
    if (!s_l3d_px) {
        s_l3d_px = (uint32_t *)malloc((size_t)L3D_BUF_W * L3D_BUF_H * sizeof(uint32_t));
        if (!s_l3d_px) return false;
    }
    if (!s_l3d_tex && renderer) {
        s_l3d_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, L3D_BUF_W, L3D_BUF_H);
    }
    return s_l3d_px != NULL;
}

void links3d_shutdown(void) {
    if (s_l3d_tex) {
        SDL_DestroyTexture(s_l3d_tex);
        s_l3d_tex = NULL;
    }
    if (s_l3d_px) {
        free(s_l3d_px);
        s_l3d_px = NULL;
    }
}

/* Smooth continuous height query in world vertical pixels (24 px per elevation tier) */
static float sample_height_3d(const GolfState *gs, float wx, float wy) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        return (gs->theme == THEME_LA_PLAYA) ? 18.0f : -8.0f;
    }
    return (float)golf_get_ground_z_smooth(gs, wx, wy) / (float)FIXED_ONE;
}

/* Compute 3D camera pose behind the golfer (or scouting target / chasing flying ball!) */
static void setup_camera_3d(const GpuRenderContext *rc, const GolfState *gs) {
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    float bz = (float)gs->ball.z / (float)FIXED_ONE;
    if (bz < bgz) bz = bgz;

    float ang_rad = ((float)gs->aim_angle / 256.0f) * 2.0f * (float)M_PI;
    if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        float vx = (float)gs->ball.vx / (float)FIXED_ONE;
        float vy = (float)gs->ball.vy / (float)FIXED_ONE;
        if (vx * vx + vy * vy > 0.0002f) {
            ang_rad = atan2f(vy, vx);
        }
    }

    float fx = cosf(ang_rad);
    float fy = sinf(ang_rad);
    /* Right vector in screen space: looking along +F, right-hand horizontal perpendicular */
    float rx = -fy;
    float ry = fx;

    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);

    if (gs->play_cam_mode == PLAY_CAM_SCOUT_3D && gs->ball.state == BALL_IDLE) {
        /* Scout Landing Zone Camera: hover 5.2 tiles short of landing target looking toward pin */
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float px = (float)gs->pin_gx + 0.5f;
        float py = (float)gs->pin_gy + 0.5f;
        float dx = px - tx, dy = py - ty;
        float dl = sqrtf(dx * dx + dy * dy);
        if (dl > 0.8f) { fx = dx / dl; fy = dy / dl; rx = -fy; ry = fx; }
        float tgz = sample_height_3d(gs, tx, ty);
        s_cam.cam_x = tx - fx * 4.8f;
        s_cam.cam_y = ty - fy * 4.8f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = ((tgz > cgz) ? tgz : cgz) + 64.0f;
        s_cam.pitch_y_off = (float)rc->height * 0.34f;
    } else if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        /* PGA Tour 2K / Toptracer Dynamic Ball-Follow Camera! */
        s_cam.cam_x = bx - fx * 4.4f;
        s_cam.cam_y = by - fy * 4.4f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        float want_z = bz * 0.72f + 44.0f;
        if (want_z < cgz + 28.0f) want_z = cgz + 28.0f;
        s_cam.cam_z = want_z;
        s_cam.pitch_y_off = (float)rc->height * 0.40f;
    } else if (is_putting) {
        /* Low Green-Reading Putting Camera behind ball */
        s_cam.cam_x = bx - fx * 2.55f - rx * 0.16f;
        s_cam.cam_y = by - fy * 2.55f - ry * 0.16f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = bgz + 23.0f;
        if (s_cam.cam_z < cgz + 12.0f) s_cam.cam_z = cgz + 12.0f;
        float extra_z = s_cam.cam_z - (bgz + 23.0f);
        s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.8f;
    } else {
        /* Classic Microsoft Links / PGA 2K Behind-The-Player Tee & Fairway Address View */
        s_cam.cam_x = bx - fx * 3.35f - rx * 0.22f;
        s_cam.cam_y = by - fy * 3.35f - ry * 0.22f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = bgz + 40.0f;
        if (s_cam.cam_z < cgz + 15.0f) s_cam.cam_z = cgz + 15.0f;
        float extra_z = s_cam.cam_z - (bgz + 40.0f);
        s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.4f;
    }

    s_cam.fwd_x = fx;
    s_cam.fwd_y = fy;
    s_cam.rgt_x = rx;
    s_cam.rgt_y = ry;
    s_cam.fov_tan = 0.68f; /* ~68 deg horizontal FOV — realistic broadcast golf lens */
    s_cam.focal_px = ((float)rc->width * 0.5f) / s_cam.fov_tan;
}

/* Project a 3D world point (wx, wy in tiles; wz in vertical px) to full screen coordinates */
static bool project_3d(const GpuRenderContext *rc, float wx, float wy, float wz,
                       float *out_sx, float *out_sy, float *out_depth) {
    float dx = wx - s_cam.cam_x;
    float dy = wy - s_cam.cam_y;
    float rz = dx * s_cam.fwd_x + dy * s_cam.fwd_y;
    if (rz < 0.25f) return false;
    float rx = dx * s_cam.rgt_x + dy * s_cam.rgt_y;
    /* Convert vertical pixels to tile-equivalent units (1 tile = 30.0 visual px in 3D space) */
    float ry_tiles = (wz - s_cam.cam_z) / 30.0f;

    *out_sx = (float)rc->width * 0.5f + (rx / rz) * s_cam.focal_px;
    *out_sy = s_cam.pitch_y_off - (ry_tiles / rz) * s_cam.focal_px;
    if (out_depth) *out_depth = rz;
    return true;
}

/* Theme sky & horizon colors */
static void get_theme_atmosphere(CourseTheme theme,
                                 uint32_t *zenith, uint32_t *horizon, uint32_t *haze, uint32_t *ridge) {
    if (theme == THEME_LA_PLAYA) {
        *zenith  = pack_argb(34,  98, 178);
        *horizon = pack_argb(238, 198, 146);
        *haze    = pack_argb(228, 192, 148);
        *ridge   = pack_argb(176, 118,  84);
    } else if (theme == THEME_VALKENVANIA) {
        *zenith  = pack_argb(16,  20,  44);
        *horizon = pack_argb(74,  62, 104);
        *haze    = pack_argb(66,  58,  94);
        *ridge   = pack_argb(34,  30,  54);
    } else {
        *zenith  = pack_argb(32,  96, 182);
        *horizon = pack_argb(192, 222, 244);
        *haze    = pack_argb(178, 212, 236);
        *ridge   = pack_argb(86, 126, 146);
    }
}

/* Sample anti-aliased late-2010s PBR turf, mower stripes, bunker lips & reflective water at (wx, wy) */
static uint32_t shade_terrain_point_3d(const GolfState *gs, float wx, float wy, float gz, float dist,
                                       uint32_t sky_hor, uint32_t sky_zen, uint32_t fog_col, uint32_t tick) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        if (gs->theme == THEME_LA_PLAYA) {
            int dune = (int)(sinf(wx * 0.25f + cosf(wy * 0.2f)) * 10.0f);
            uint32_t desert = pack_argb(210 + dune, 182 + dune, 136 + dune / 2);
            int fog_t = (int)(256.0f * (1.0f - expf(-dist * 0.020f)));
            return lerp_rgb32(desert, fog_col, fog_t);
        }
        /* Shimmering surrounding ocean / nocturnal lake */
        float rip = sinf(wx * 3.1f + (float)tick * 0.06f) * cosf(wy * 2.7f - (float)tick * 0.05f);
        uint32_t deep = (gs->theme == THEME_VALKENVANIA) ? pack_argb(22, 34, 64) : pack_argb(32, 96, 156);
        uint32_t refl = lerp_rgb32(deep, sky_hor, 72 + (int)(rip * 26.0f));
        int fog_t = (int)(256.0f * (1.0f - expf(-dist * 0.020f)));
        return lerp_rgb32(refl, fog_col, fog_t);
    }

    int gx = (int)wx;
    int gy = (int)wy;
    if (gx < 0) gx = 0; else if (gx >= gw) gx = gw - 1;
    if (gy < 0) gy = 0; else if (gy >= gh) gy = gh - 1;

    uint8_t surf = gs->grid[gx][gy].surface;
    float fx = wx - (float)gx;
    float fy = wy - (float)gy;

    /* Smooth border transition to neighboring tile surface (eliminates jagged stair-step tile edges!) */
    int n_gx = gx + ((fx > 0.5f) ? 1 : -1);
    int n_gy = gy + ((fy > 0.5f) ? 1 : -1);
    float edge_wx = (fx > 0.5f) ? (fx - 0.68f) : (0.32f - fx);
    float edge_wy = (fy > 0.5f) ? (fy - 0.68f) : (0.32f - fy);
    uint8_t blend_surf = surf;
    float blend_amt = 0.0f;
    if (edge_wx > 0.0f && n_gx >= 0 && n_gx < gw && gs->grid[n_gx][gy].surface != surf) {
        blend_surf = gs->grid[n_gx][gy].surface;
        blend_amt = edge_wx * 1.55f;
    } else if (edge_wy > 0.0f && n_gy >= 0 && n_gy < gh && gs->grid[gx][n_gy].surface != surf) {
        blend_surf = gs->grid[gx][n_gy].surface;
        blend_amt = edge_wy * 1.55f;
    }
    if (blend_amt > 0.5f) blend_amt = 0.5f;

    /* Helper lambda-style color lookup for a surface */
    uint32_t base_col = 0;
    for (int pass = 0; pass < 2; ++pass) {
        uint8_t s = (pass == 0) ? surf : blend_surf;
        if (pass == 1 && blend_amt <= 0.01f) break;
        uint32_t c = 0;
        if (s == SURF_WATER) {
            float rip = sinf(wx * 4.4f + (float)tick * 0.08f) * cosf(wy * 3.8f - (float)tick * 0.06f);
            uint32_t w_base = (gs->theme == THEME_VALKENVANIA) ? pack_argb(26, 42, 78) : pack_argb(34, 114, 174);
            c = lerp_rgb32(w_base, sky_hor, 84 + (int)(rip * 34.0f));
            if (rip > 0.68f) c = lerp_rgb32(c, 0xFFFFFFFFu, 85);
            /* Shoreline shallow turquoise rim */
            if (edge_wx > 0.05f || edge_wy > 0.05f) c = lerp_rgb32(c, pack_argb(96, 196, 206), 70);
        } else if (s == SURF_FAIRWAY || s == SURF_TEE) {
            /* Dual-cut PGA Tour mowed fairway checkerboard stripes! */
            int st_a = ((int)floorf(wx * 1.15f + wy * 0.35f)) & 1;
            int st_b = ((int)floorf(wy * 1.15f - wx * 0.35f)) & 1;
            int stripe = st_a ? 12 : -8;
            if (st_b) stripe += 5;
            if (gs->theme == THEME_VALKENVANIA) c = pack_argb(48 + stripe / 2, 112 + stripe, 68 + stripe / 2);
            else c = pack_argb(72 + stripe, 168 + stripe, 56 + stripe / 2);
        } else if (s == SURF_GREEN) {
            int st = ((int)floorf((wx + wy) * 2.2f)) & 1;
            int stripe = st ? 9 : -6;
            if (gs->theme == THEME_VALKENVANIA) c = pack_argb(66 + stripe / 2, 152 + stripe, 92 + stripe / 2);
            else c = pack_argb(98 + stripe, 208 + stripe, 78 + stripe / 2);
        } else if (s == SURF_SAND) {
            int grain = (int)(hash_u32((int)(wx * 16.0f), (int)(wy * 16.0f)) & 15) - 7;
            /* Sculpted bunker lip AO darkening around perimeter */
            int lip_ao = (edge_wx > 0.06f || edge_wy > 0.06f) ? -28 : 0;
            c = pack_argb(236 + grain + lip_ao, 218 + grain + lip_ao, 168 + grain + lip_ao);
        } else if (s == SURF_CARTPATH) {
            int grain = (int)(hash_u32((int)(wx * 14.0f), (int)(wy * 14.0f)) & 15) - 7;
            c = pack_argb(172 + grain, 168 + grain, 162 + grain);
        } else if (s == SURF_BRIDGE) {
            int plank = ((int)floorf((wx + wy) * 6.0f)) & 1;
            c = plank ? pack_argb(148, 106, 66) : pack_argb(128, 90, 54);
        } else {
            /* Rough / Desert scrub / Haunted heath */
            if (gs->theme == THEME_LA_PLAYA) {
                int d = (int)(sinf(wx * 0.6f) * cosf(wy * 0.6f) * 10.0f);
                c = pack_argb(204 + d, 178 + d, 132 + d / 2);
            } else if (gs->theme == THEME_VALKENVANIA) {
                c = pack_argb(38, 66, 52);
            } else {
                c = pack_argb(48, 114, 44);
            }
        }
        if (pass == 0) base_col = c;
        else base_col = lerp_rgb32(base_col, c, (int)(blend_amt * 256.0f));
    }

    if (surf != SURF_WATER) {
        /* 1. Fine close-up turf micro-texture (fades out cleanly beyond 18 tiles to prevent aliasing) */
        if (dist < 18.0f) {
            int micro = ((int)(hash_u32((int)(wx * 22.0f), (int)(wy * 22.0f)) & 15) - 7);
            int atten = (int)((1.0f - dist / 18.0f) * (float)micro);
            int r = ((int)(base_col >> 16) & 0xFF) + atten;
            int g = ((int)(base_col >> 8)  & 0xFF) + atten;
            int b = ((int)base_col         & 0xFF) + atten / 2;
            base_col = pack_argb(r, g, b);
        }

        /* 2. Real 3D Directional Sun Hillslope Shading (N dot L) */
        float h_dx = sample_height_3d(gs, wx + 0.45f, wy) - gz;
        float h_dy = sample_height_3d(gs, wx, wy + 0.45f) - gz;
        float sun_lit = 1.0f + (h_dx * -0.014f + h_dy * -0.011f);
        if (sun_lit < 0.72f) sun_lit = 0.72f;
        if (sun_lit > 1.24f) sun_lit = 1.24f;

        /* 3. Soft Tree & Building Cast Shadows on the Fairway/Rough */
        int sgx = (int)(wx - 0.55f);
        int sgy = (int)(wy - 0.45f);
        if (sgx >= 0 && sgx < gw && sgy >= 0 && sgy < gh) {
            uint8_t sf = gs->grid[sgx][sgy].feature;
            if (sf != FEAT_NONE && sf != FEAT_FLOWERS && sf != FEAT_WEEDS && sf != FEAT_BALL_WASHER) {
                sun_lit *= 0.76f;
            }
        }

        int mul = (int)(sun_lit * 256.0f);
        int r = (((int)(base_col >> 16) & 0xFF) * mul) >> 8;
        int g = (((int)(base_col >> 8)  & 0xFF) * mul) >> 8;
        int b = (((int)base_col         & 0xFF) * mul) >> 8;
        base_col = pack_argb(r, g, b);
    }

    (void)sky_zen;
    /* 4. Late-2010s Atmospheric Distance Haze */
    int fog_t = (int)(256.0f * (1.0f - expf(-dist * 0.0155f)));
    if (fog_t > 210) fog_t = 210;
    return lerp_rgb32(base_col, fog_col, fog_t);
}

/* Render skybox, distant mountain/coastal silhouette & front-to-back 3D continuous heightfield */
static void render_3d_terrain_buffer(const GpuRenderContext *rc, const GolfState *gs) {
    uint32_t sky_zen, sky_hor, fog_col, ridge_col;
    get_theme_atmosphere(gs->theme, &sky_zen, &sky_hor, &fog_col, &ridge_col);

    int hor_y = (int)((s_cam.pitch_y_off / (float)rc->height) * (float)L3D_BUF_H);
    if (hor_y < 40) hor_y = 40;
    if (hor_y > L3D_BUF_H - 60) hor_y = L3D_BUF_H - 60;

    float cam_yaw = atan2f(s_cam.fwd_y, s_cam.fwd_x);

    /* 1. Atmospheric Sky Gradient + Distant Mountain/Foothill Horizon Ridge */
    for (int y = 0; y < L3D_BUF_H; ++y) {
        uint32_t c;
        if (y <= hor_y) {
            float t = (float)y / (float)(hor_y > 0 ? hor_y : 1);
            t = powf(t, 0.82f);
            c = lerp_rgb32(sky_zen, sky_hor, (int)(t * 256.0f));
        } else {
            c = fog_col;
        }
        uint32_t *row = s_l3d_px + (size_t)y * L3D_BUF_W;
        for (int x = 0; x < L3D_BUF_W; ++x) row[x] = c;
    }

    /* Distant mountain / tree-line ridge along the horizon */
    for (int x = 0; x < L3D_BUF_W; ++x) {
        float u = ((float)x / (float)L3D_BUF_W - 0.5f) * 2.0f;
        float ang = cam_yaw + u * 0.62f;
        float h1 = sinf(ang * 3.0f) * 9.0f + cosf(ang * 7.0f + 1.3f) * 5.0f + sinf(ang * 13.0f) * 2.5f;
        int ridge_h = 12 + (int)fabsf(h1);
        int y0 = hor_y - ridge_h;
        if (y0 < 0) y0 = 0;
        for (int y = y0; y <= hor_y; ++y) {
            int blend = 120 + ((y - y0) * 110) / (ridge_h + 1);
            s_l3d_px[y * L3D_BUF_W + x] = lerp_rgb32(ridge_col, sky_hor, blend > 220 ? 220 : blend);
        }
    }

    /* 2. Front-to-Back Horizon-Culled Continuous 3D Heightfield Columns */
    float focal_buf = ((float)L3D_BUF_W * 0.5f) / s_cam.fov_tan;
    for (int x = 0; x < L3D_BUF_W; ++x) {
        float u = ((float)x - (float)L3D_BUF_W * 0.5f) / focal_buf;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;

        int y_bottom = L3D_BUF_H;
        float d = 0.55f;
        while (d < 88.0f && y_bottom > 0) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            float gz = sample_height_3d(gs, wx, wy);

            float ry_tiles = (gz - s_cam.cam_z) / 30.0f;
            int sy = hor_y - (int)((ry_tiles / d) * focal_buf);
            if (sy < 0) sy = 0;

            if (sy < y_bottom) {
                uint32_t col = shade_terrain_point_3d(gs, wx, wy, gz, d, sky_hor, sky_zen, fog_col, rc->tick_count);
                for (int yy = sy; yy < y_bottom; ++yy) {
                    s_l3d_px[yy * L3D_BUF_W + x] = col;
                }
                y_bottom = sy;
            }
            d += 0.042f + d * 0.021f;
        }
    }
}

/* Map a tile feature to its SimSpriteId (supports all 32 PBR variants & new SimGolf Resort Facilities!) */
SimSpriteId gpu_feature_to_sprite(FeatureType f, uint8_t variant, CourseTheme theme);

typedef struct {
    float depth;
    float sx, sy;
    float scale;
    SimSpriteId sid;
    bool shadow;
    int hole_flag_num; /* >0 if flagstick */
    const char *label;
} Billboard3D;

#define MAX_BB_3D 1024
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

static SimSpriteId pick_links_golfer_frame(const GolfState *gs, uint32_t tick) {
    bool is_putt = (gs->current_club == CLUB_PT);
    bool is_iron = (gs->current_club >= CLUB_4I && gs->current_club <= CLUB_LW);
    if (gs->hole_completed) {
        return (gs->strokes <= gs->par) ? SIM_SPR_LINKS_GOLFER_14 : SIM_SPR_LINKS_GOLFER_15;
    }
    if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        if (is_putt) return SIM_SPR_LINKS_GOLFER_13;
        if (gs->ball.air_ticks < 6 && gs->ball.bounce_count == 0) return SIM_SPR_LINKS_GOLFER_6;
        return is_iron ? SIM_SPR_LINKS_GOLFER_10 : SIM_SPR_LINKS_GOLFER_7;
    }
    if (gs->swing.state == SWING_STATE_POWER) {
        float p = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        if (is_putt) return (p > 0.35f) ? SIM_SPR_LINKS_GOLFER_12 : SIM_SPR_LINKS_GOLFER_11;
        if (p < 0.25f) return SIM_SPR_LINKS_GOLFER_1;
        if (p < 0.60f) return SIM_SPR_LINKS_GOLFER_2;
        return is_iron ? SIM_SPR_LINKS_GOLFER_9 : SIM_SPR_LINKS_GOLFER_3;
    }
    if (gs->swing.state == SWING_STATE_ACCURACY) {
        float p = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        if (is_putt) return SIM_SPR_LINKS_GOLFER_12;
        if (p > 0.45f) return SIM_SPR_LINKS_GOLFER_4;
        return SIM_SPR_LINKS_GOLFER_5;
    }
    if (is_putt) return SIM_SPR_LINKS_GOLFER_11;
    if (is_iron) return SIM_SPR_LINKS_GOLFER_8;
    return ((tick / 45) % 4 == 3) ? SIM_SPR_LINKS_GOLFER_1 : SIM_SPR_LINKS_GOLFER_0;
}

void links3d_render_frame(GpuRenderContext *rc, const GolfState *gs) {
    SDL_Renderer *r = rc->renderer;
    int W = rc->width, H = rc->height;
    if (!s_l3d_px && !links3d_init(r)) return;
    if (!s_l3d_tex) {
        s_l3d_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
                                      SDL_TEXTUREACCESS_STREAMING, L3D_BUF_W, L3D_BUF_H);
    }

    setup_camera_3d(rc, gs);
    render_3d_terrain_buffer(rc, gs);

    SDL_UpdateTexture(s_l3d_tex, NULL, s_l3d_px, L3D_BUF_W * 4);
    SDL_RenderCopy(r, s_l3d_tex, NULL, NULL);

    /* Golden Sun / Harvest Moon Bloom in 3D Sky */
    SDL_Texture *glow_tex = gpu_get_glow_texture();
    SDL_Texture *shad_tex = gpu_get_shadow_texture();
    if (glow_tex) {
        int sun_y = (int)s_cam.pitch_y_off - (int)(H * 0.16f);
        int sun_x = (int)(W * 0.28f);
        if (gs->theme == THEME_VALKENVANIA) SDL_SetTextureColorMod(glow_tex, 210, 224, 255);
        else SDL_SetTextureColorMod(glow_tex, 255, 236, 168);
        SDL_SetTextureAlphaMod(glow_tex, 165);
        SDL_Rect sr = { sun_x - 150, sun_y - 150, 300, 300 };
        SDL_RenderCopy(r, glow_tex, NULL, &sr);
    }

    /* 3. Collect & Depth-Sort All Visible 3D Course Billboards (Trees, Facilities, Guests, Flags) */
    int bb_cnt = 0;
    int gw = active_w3d(gs), gh = active_h3d(gs);
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            uint8_t feat = gs->grid[gx][gy].feature;
            if (feat == FEAT_NONE) continue;
            if (feat == FEAT_CLUBHOUSE && !(gs->has_clubhouse && gx == gs->clubhouse_gx && gy == gs->clubhouse_gy)) continue;
            float wx = (float)gx + 0.5f;
            float wy = (float)gy + 0.5f;
            float sx, sy, rz;
            if (!project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz)) continue;
            if (rz > 82.0f || rz < 0.8f) continue;
            if (sx < -320.0f || sx > (float)W + 320.0f) continue;
            if (bb_cnt >= MAX_BB_3D) break;

            SimSpriteId sid = gpu_feature_to_sprite((FeatureType)feat, gs->grid[gx][gy].variant, gs->theme);
            if (feat == FEAT_CLUBHOUSE) {
                wx += 1.2f; wy += 1.0f;
                project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz);
            }
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz;
            b->sx = sx;
            b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 88.0f;
            b->sid = sid;
            b->shadow = (feat != FEAT_FLOWERS && feat != FEAT_WEEDS && feat != FEAT_FOUNTAIN);
            b->hole_flag_num = 0;
            b->label = NULL;
        }
    }

    /* Active Pin Flagsticks (all holes!) */
    int n_holes = (gs->hole_count > 1) ? gs->hole_count : (gs->has_pin ? 1 : 0);
    for (int h = 0; h < n_holes && bb_cnt < MAX_BB_3D; ++h) {
        if (gs->hole_count > 1 && !gs->holes[h].active) continue;
        float px = (float)((gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx) + 0.5f;
        float py = (float)((gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy) + 0.5f;
        float sx, sy, rz;
        if (project_3d(rc, px, py, sample_height_3d(gs, px, py), &sx, &sy, &rz) && rz < 86.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz;
            b->sx = sx;
            b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 88.0f;
            b->sid = SIM_SPR_COUNT;
            b->shadow = false;
            b->hole_flag_num = h + 1;
            b->label = NULL;
        }
    }

#if !defined(GBA_BUILD)
    /* Paying SimGolf Guests, Staff & Rivals visible in 3D down the fairway (kept clear of player's stance!) */
    float p_bx = (float)gs->ball.x / (float)FIXED_ONE;
    float p_by = (float)gs->ball.y / (float)FIXED_ONE;
    for (int i = 0; i < MAX_SIM_GUESTS && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->guests[i].active) continue;
        float wx = (float)gs->guests[i].x / (float)FIXED_ONE;
        float wy = (float)gs->guests[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 14.0f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 3.5f && rz < 65.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 92.0f;
            b->sid = (SimSpriteId)(SIM_SPR_GUEST_0 + (gs->guests[i].sprite_idx & 31u));
            b->shadow = true; b->hole_flag_num = 0; b->label = NULL;
        }
    }
    for (int i = 0; i < MAX_SIM_STAFF && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->staff[i].active) continue;
        float wx = (float)gs->staff[i].x / (float)FIXED_ONE;
        float wy = (float)gs->staff[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 14.0f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 3.5f && rz < 65.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 92.0f;
            b->sid = (SimSpriteId)((gs->staff[i].type == STAFF_MARSHAL ? SIM_SPR_STAFF_MARSHAL_0 : SIM_SPR_STAFF_GK_0) +
                                   (gs->staff[i].sprite_variant & 7u));
            b->shadow = true; b->hole_flag_num = 0; b->label = NULL;
        }
    }
    for (int i = 0; i < MAX_RIVALS && bb_cnt < MAX_BB_3D; ++i) {
        float wx = (float)gs->rivals[i].x / (float)FIXED_ONE;
        float wy = (float)gs->rivals[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 20.0f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 4.5f && rz < 70.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 92.0f;
            b->sid = (SimSpriteId)(SIM_SPR_RIVAL_0 + ((i * 3) & 15));
            b->shadow = true; b->hole_flag_num = 0; b->label = NULL;
        }
    }
#endif

    qsort(s_bbs, (size_t)bb_cnt, sizeof(Billboard3D), cmp_bb_far_to_near);

    uint32_t z_dummy, h_dummy, fog_col, r_dummy;
    get_theme_atmosphere(gs->theme, &z_dummy, &h_dummy, &fog_col, &r_dummy);
    Uint8 fog_r = (Uint8)((fog_col >> 16) & 0xFF);
    Uint8 fog_g = (Uint8)((fog_col >> 8)  & 0xFF);
    Uint8 fog_b = (Uint8)(fog_col         & 0xFF);

    for (int i = 0; i < bb_cnt; ++i) {
        const Billboard3D *b = &s_bbs[i];
        if (b->hole_flag_num > 0) {
            /* 3D Perspective Championship Pin, Cup & Yardage Callout */
            float sc = b->scale;
            if (sc > 2.8f) sc = 2.8f;
            if (sc < 0.22f) sc = 0.22f;
            int pole_h = (int)(86.0f * sc);
            if (pole_h < 16) pole_h = 16;
            int cup_rx = (int)(9.0f * sc);
            if (cup_rx >= 3) {
                fill_r(r, (int)b->sx - cup_rx, (int)b->sy - cup_rx / 3, cup_rx * 2, cup_rx * 2 / 3 + 2, 18, 24, 18, 235);
            }
            fill_r(r, (int)b->sx - 1, (int)b->sy - pole_h, 3, pole_h, 248, 248, 250, 255);
            bool is_cur = (b->hole_flag_num == gs->current_hole + 1);
            int fw = (int)(30.0f * sc); if (fw < 10) fw = 10;
            int fh = (int)(18.0f * sc); if (fh < 7) fh = 7;
            fill_r(r, (int)b->sx + 2, (int)b->sy - pole_h, fw, fh,
                   is_cur ? 242 : 248, is_cur ? 52 : 202, is_cur ? 46 : 64, 245);
            if (is_cur) {
                int32_t pin_yds = golf_distance_to_pin_yards(gs);
                float pin_gz = sample_height_3d(gs, (float)gs->pin_gx + 0.5f, (float)gs->pin_gy + 0.5f);
                float ball_gz = sample_height_3d(gs, (float)gs->ball.x / (float)FIXED_ONE, (float)gs->ball.y / (float)FIXED_ONE);
                int elev_ft = (int)roundf((pin_gz - ball_gz) * 0.75f);
                char pbuf[48];
                snprintf(pbuf, sizeof(pbuf), "PIN %d YDS (%+d FT)", pin_yds, elev_ft);
                int32_t tw = 0, th = 0;
                ui_font_measure(UI_FONT_SM, pbuf, &tw, &th);
                int bx = (int)b->sx - tw / 2 - 8, by = (int)b->sy - pole_h - 30;
                if (by > 62 && bx > 4 && bx + tw + 16 < W - 4) {
                    fill_r(r, bx, by, tw + 16, 22, 14, 22, 34, 218);
                    border_r(r, bx, by, tw + 16, 22, 248, 214, 102, 230);
                    ui_font_draw(r, UI_FONT_SM, bx + 8, by + 2, pbuf, 255, 238, 138, 255, true);
                }
            }
            continue;
        }

        int32_t sw = 0, sh = 0, sax = 0, say = 0;
        SDL_Texture *tex = gpu_get_sprite_texture(r, b->sid, &sw, &sh, &sax, &say);
        if (!tex || sw <= 0 || sh <= 0) continue;
        float sc = b->scale;
        if (sc > 3.2f) sc = 3.2f;
        int dw = (int)((float)sw * sc);
        int dh = (int)((float)sh * sc);
        if (dw < 3 || dh < 3) continue;
        int dx = (int)(b->sx - (float)sax * sc);
        int dy = (int)(b->sy - (float)say * sc);

        if (b->shadow && shad_tex && dw >= 10) {
            int shw = (int)((float)dw * 0.75f);
            int shh = (int)((float)dw * 0.24f);
            SDL_SetTextureAlphaMod(shad_tex, 105);
            SDL_Rect sr = { (int)b->sx - shw / 2, (int)b->sy - shh / 2 + 2, shw, shh };
            SDL_RenderCopy(r, shad_tex, NULL, &sr);
        }

        /* Subtle distance atmospheric color mod */
        float fog_f = 1.0f - expf(-b->depth * 0.011f);
        if (fog_f > 0.55f) fog_f = 0.55f;
        Uint8 mr = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_r * fog_f);
        Uint8 mg = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_g * fog_f);
        Uint8 mb = (Uint8)(255.0f * (1.0f - fog_f) + (float)fog_b * fog_f);
        SDL_SetTextureColorMod(tex, mr, mg, mb);
        SDL_Rect dst = { dx, dy, dw, dh };
        SDL_RenderCopy(r, tex, NULL, &dst);
        SDL_SetTextureColorMod(tex, 255, 255, 255);
    }

    /* 4. 3D Putting Green Contour & Slope-Break Bead Grid OR 3D PGA 2K Trajectory Preview Ribbon! */
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);

    if (gs->ball.state == BALL_IDLE && is_putting) {
        /* 3D Perspective Contoured Putting Grid with Moving Break Beads (Links / PGA 2K style!) */
        const int GX_N = 9, GY_N = 14;
        float step_r = 0.42f, step_f = 0.52f;
        float phase = (float)(rc->tick_count % 60) / 60.0f;
        for (int iy = 0; iy < GY_N; ++iy) {
            float df = 0.35f + (float)iy * step_f;
            for (int ix = -GX_N / 2; ix <= GX_N / 2; ++ix) {
                float dr = (float)ix * step_r;
                float wx0 = bx + s_cam.fwd_x * df + s_cam.rgt_x * dr;
                float wy0 = by + s_cam.fwd_y * df + s_cam.rgt_y * dr;
                float wz0 = sample_height_3d(gs, wx0, wy0) + 0.6f;
                float sx0, sy0, d0;
                if (!project_3d(rc, wx0, wy0, wz0, &sx0, &sy0, &d0)) continue;

                if (ix < GX_N / 2) {
                    float wx1 = wx0 + s_cam.rgt_x * step_r;
                    float wy1 = wy0 + s_cam.rgt_y * step_r;
                    float wz1 = sample_height_3d(gs, wx1, wy1) + 0.6f;
                    float sx1, sy1, d1;
                    if (project_3d(rc, wx1, wy1, wz1, &sx1, &sy1, &d1)) {
                        SDL_SetRenderDrawColor(r, 150, 255, 196, 130);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx1, (int)sy1);
                        /* Animated break bead drifting toward lower side! */
                        float slope = (wz0 - wz1) * 0.35f;
                        float bt = fmodf(phase * (slope >= 0.0f ? 1.0f : -1.0f) + 4.0f, 1.0f);
                        if (fabsf(slope) > 0.03f) {
                            int bpx = (int)(sx0 + (sx1 - sx0) * bt);
                            int bpy = (int)(sy0 + (sy1 - sy0) * bt);
                            fill_r(r, bpx - 2, bpy - 2, 4, 4, 255, 248, 128, 220);
                        }
                    }
                }
                if (iy + 1 < GY_N) {
                    float wx2 = wx0 + s_cam.fwd_x * step_f;
                    float wy2 = wy0 + s_cam.fwd_y * step_f;
                    float wz2 = sample_height_3d(gs, wx2, wy2) + 0.6f;
                    float sx2, sy2, d2;
                    if (project_3d(rc, wx2, wy2, wz2, &sx2, &sy2, &d2)) {
                        SDL_SetRenderDrawColor(r, 130, 238, 184, (ix == 0) ? 225 : 115);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx2, (int)sy2);
                    }
                }
            }
        }
    } else if (gs->ball.state == BALL_IDLE) {
        /* 3D Glowing PGA 2K Shot Trajectory Preview Ribbon + 3D Landing Zone Ring! */
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float tgz = sample_height_3d(gs, tx, ty);

        float apex = (gs->shot_shape == SHOT_HIGH_LOB) ? 145.0f :
                     ((gs->shot_shape == SHOT_LOW_PUNCH) ? 42.0f : 88.0f);
        apex *= ((float)gs->target_power_pct / 100.0f);
        float curve_lat = (gs->shot_shape == SHOT_DRAW) ? -1.8f :
                          ((gs->shot_shape == SHOT_FADE) ? 1.8f : 0.0f);

        const int STEPS = 34;
        float prev_sx = 0, prev_sy = 0, prev_gsx = 0, prev_gsy = 0;
        bool has_prev = false;
        for (int s = 0; s <= STEPS; ++s) {
            float t = (float)s / (float)STEPS;
            float lat = sinf(t * (float)M_PI) * curve_lat;
            float wx = bx + (tx - bx) * t + s_cam.rgt_x * lat;
            float wy = by + (ty - by) * t + s_cam.rgt_y * lat;
            float g_here = sample_height_3d(gs, wx, wy);
            float wz = bgz * (1.0f - t) + tgz * t + sinf(t * (float)M_PI) * apex + 1.5f;
            float sx, sy, rz, gsx, gsy, grz;
            if (project_3d(rc, wx, wy, wz, &sx, &sy, &rz) &&
                project_3d(rc, wx, wy, g_here + 0.4f, &gsx, &gsy, &grz)) {
                if (has_prev) {
                    /* Ground shadow line */
                    SDL_SetRenderDrawColor(r, 12, 22, 16, 90);
                    SDL_RenderDrawLine(r, (int)prev_gsx, (int)prev_gsy, (int)gsx, (int)gsy);
                    /* Thick glowing cyan/gold 3D trajectory ribbon */
                    SDL_SetRenderDrawColor(r, 84, 236, 255, 220);
                    SDL_RenderDrawLine(r, (int)prev_sx - 1, (int)prev_sy, (int)sx - 1, (int)sy);
                    SDL_RenderDrawLine(r, (int)prev_sx + 1, (int)prev_sy, (int)sx + 1, (int)sy);
                    SDL_SetRenderDrawColor(r, 255, 246, 148, 245);
                    SDL_RenderDrawLine(r, (int)prev_sx, (int)prev_sy, (int)sx, (int)sy);
                }
                prev_sx = sx; prev_sy = sy;
                prev_gsx = gsx; prev_gsy = gsy;
                has_prev = true;
            }
        }

        /* 3D Perspective Landing Target Ring + Spin Rollout Preview Line */
        float tsx, tsy, trz;
        if (project_3d(rc, tx, ty, tgz + 0.8f, &tsx, &tsy, &trz)) {
            int rx_px = (int)((s_cam.focal_px / trz) * 0.85f);
            if (rx_px < 10) rx_px = 10;
            if (rx_px > 90) rx_px = 90;
            int ry_px = rx_px / 3 + 2;
            border_r(r, (int)tsx - rx_px, (int)tsy - ry_px, rx_px * 2, ry_px * 2, 255, 232, 92, 245);
            border_r(r, (int)tsx - rx_px / 2, (int)tsy - ry_px / 2, rx_px, ry_px, 84, 242, 255, 235);
            /* Rollout preview vector scaled by shot_spin */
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

    /* 5. Live 3D Toptracer Ball Trail & 3D Golf Ball! */
    if (gs->ball_trail_len > 1 && gs->ball.state != BALL_IDLE) {
        float psx = 0, psy = 0;
        bool hp = false;
        for (int i = 0; i < gs->ball_trail_len; ++i) {
            float twx = (float)gs->ball_trail_x[i] / (float)FIXED_ONE;
            float twy = (float)gs->ball_trail_y[i] / (float)FIXED_ONE;
            float twz = (float)gs->ball_trail_z[i] / (float)FIXED_ONE;
            float sx, sy, rz;
            if (project_3d(rc, twx, twy, twz, &sx, &sy, &rz)) {
                if (hp) {
                    SDL_SetRenderDrawColor(r, 255, 92, 68, 225);
                    SDL_RenderDrawLine(r, (int)psx, (int)psy, (int)sx, (int)sy);
                    SDL_RenderDrawLine(r, (int)psx + 1, (int)psy, (int)sx + 1, (int)sy);
                }
                psx = sx; psy = sy; hp = true;
            }
        }
    }

    float ball_wz = (float)gs->ball.z / (float)FIXED_ONE;
    if (ball_wz < bgz) ball_wz = bgz;
    float bsx, bsy, brz;
    if (project_3d(rc, bx, by, ball_wz + 0.7f, &bsx, &bsy, &brz)) {
        int br_px = (int)((s_cam.focal_px / brz) * 0.036f);
        if (br_px < 4) br_px = 4;
        if (br_px > 11) br_px = 11;
        /* Soft elliptical ground shadow */
        float gsx, gsy, grz;
        if (project_3d(rc, bx, by, bgz + 0.2f, &gsx, &gsy, &grz)) {
            if (shad_tex) {
                SDL_SetTextureAlphaMod(shad_tex, 155);
                SDL_Rect sdr = { (int)gsx - br_px - 3, (int)gsy - br_px / 2, (br_px + 3) * 2, br_px + 3 };
                SDL_RenderCopy(r, shad_tex, NULL, &sdr);
            } else {
                fill_r(r, (int)gsx - br_px, (int)gsy - br_px / 2, br_px * 2, br_px, 10, 18, 12, 145);
            }
        }
        /* Wooden tee peg under ball on tee box */
        if (gs->ball.state == BALL_IDLE && gs->ball.current_surf == SURF_TEE) {
            fill_r(r, (int)bsx - 1, (int)bsy + br_px - 1, 3, br_px + 4, 232, 194, 128, 255);
        }
        /* Crisp round 3D shaded sphere scanlines + specular highlight */
        int bcx = (int)bsx, bcy = (int)bsy;
        for (int dy = -br_px; dy <= br_px; ++dy) {
            float yf = (float)dy / (float)br_px;
            int hw = (int)(sqrtf(fmaxf(0.0f, 1.0f - yf * yf)) * (float)br_px + 0.45f);
            int shade = 236 - (int)((yf + 0.35f) * 34.0f);
            if (shade < 176) shade = 176;
            if (shade > 252) shade = 252;
            fill_r(r, bcx - hw, bcy + dy, hw * 2 + 1, 1, (Uint8)(shade - 4), (Uint8)(shade - 2), (Uint8)shade, 255);
        }
        int hl = (br_px >= 7) ? 3 : 2;
        fill_r(r, bcx - br_px / 3 - 1, bcy - br_px / 3 - 1, hl, hl, 255, 255, 255, 255);
    }

    /* 6. Foreground Over-The-Shoulder 3D Golfer (PGA 2K / Microsoft Links framing!) */
    if (gs->play_cam_mode != PLAY_CAM_SCOUT_3D &&
        (gs->ball.state == BALL_IDLE || gs->ball.air_ticks < 55)) {
        SimSpriteId gid = pick_links_golfer_frame(gs, rc->tick_count);
        int32_t gw_px = 0, gh_px = 0, gax = 0, gay = 0;
        SDL_Texture *gtex = gpu_get_sprite_texture(r, gid, &gw_px, &gh_px, &gax, &gay);
        if (gtex && gw_px > 0 && gh_px > 0) {
            float g_scale = ((float)H / 1080.0f) * (is_putting ? 1.16f : 1.28f);
            int dw = (int)((float)gw_px * g_scale);
            int dh = (int)((float)gh_px * g_scale);
            int foot_x = (int)(bsx - (float)W * (is_putting ? 0.080f : 0.092f));
            int foot_y = (int)(bsy + (float)H * 0.026f);
            if (foot_y > H - 114) foot_y = H - 114;
            if (foot_y < H - 224) foot_y = H - 224;
            if (shad_tex) {
                SDL_SetTextureAlphaMod(shad_tex, 130);
                SDL_Rect sr = { foot_x - dw / 2, foot_y - 14, dw, 28 };
                SDL_RenderCopy(r, shad_tex, NULL, &sr);
            }
            SDL_Rect dst = { foot_x - (int)((float)gax * g_scale), foot_y - (int)((float)gay * g_scale), dw, dh };
            SDL_RenderCopy(r, gtex, NULL, &dst);
        }
    }

    /* ========================================================================= */
    /* 7. LATE-2010S PGA 2K / MICROSOFT LINKS BROADCAST HUD & SHOT CONSOLE       */
    /* ========================================================================= */

    /* Top-Left: Prominent [ << OVERVIEW / PLACE TEE ] + [ OVERVIEW ] + [ SCOUT TARGET ] */
    fill_r(r, 14, 12, 468, 52, 12, 18, 28, 224);
    border_r(r, 14, 12, 468, 52, 232, 198, 96, 215);
    draw_btn_3d(r, 22,  20, 206, 36, "<< OVERVIEW / PLACE TEE", false, 44, 148, 84);
    draw_btn_3d(r, 236, 20, 114, 36, "ISO RESORT", false, 48, 112, 168);
    draw_btn_3d(r, 358, 20, 116, 36,
                (gs->play_cam_mode == PLAY_CAM_SCOUT_3D) ? "BACK TO 3D" : "SCOUT CAM",
                gs->play_cam_mode == PLAY_CAM_SCOUT_3D, 166, 112, 42);

    /* Top-Center: PGA Tour Broadcast Hole & Pin Bug */
    int bug_w = 520, bug_x = W / 2 - bug_w / 2;
    fill_r(r, bug_x, 12, bug_w, 54, 12, 18, 28, 232);
    fill_r(r, bug_x, 12, bug_w, 3, 244, 206, 92, 255);
    border_r(r, bug_x, 12, bug_w, 54, 88, 118, 156, 210);
    char hbuf[112];
    int32_t pin_yds = golf_distance_to_pin_yards(gs);
    snprintf(hbuf, sizeof(hbuf), "HOLE %d/%d  |  PAR %d  |  %d YDS TO PIN  |  STROKE %d",
             gs->current_hole + 1, gs->hole_count, gs->par, pin_yds, gs->strokes + 1);
    ui_font_draw_centered(r, UI_FONT_MD, W / 2, 21, hbuf, 250, 250, 255, 255, true);
    snprintf(hbuf, sizeof(hbuf), "%s  |  FUN %d%%  |  TREASURY $%d",
             golf_get_tournament_name(gs->theme), gs->fun_rating, gs->club_funds);
    ui_font_draw_centered(r, UI_FONT_SM, W / 2, 44, hbuf, 198, 220, 242, 255, true);

    /* Top-Right: 3D Wind Compass & Ball Lie Efficiency Card */
    int wx_card = W - 246;
    fill_r(r, wx_card, 12, 232, 82, 12, 18, 28, 232);
    border_r(r, wx_card, 12, 232, 82, 88, 118, 156, 210);
    /* Wind compass dial */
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
    ui_font_draw(r, UI_FONT_MD, wx_card + 72, 20, wbuf, 134, 232, 255, 255, true);
    int32_t lie_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
    snprintf(wbuf, sizeof(wbuf), "LIE: %s (%d%%)", golf_get_surface_name(gs->ball.current_surf), lie_pct);
    ui_font_draw(r, UI_FONT_SM, wx_card + 72, 46, wbuf,
                 lie_pct >= 95 ? 136 : 255, lie_pct >= 95 ? 248 : 212, 128, 255, true);
    ui_font_draw(r, UI_FONT_SM, wx_card + 72, 66, "Click 3D fairway to aim", 176, 198, 222, 255, true);

    /* Center Banner Toast */
    if (gs->banner_timer > 0 && gs->banner_text[0]) {
        int32_t btw = 0, bth = 0;
        ui_font_measure(UI_FONT_MD, gs->banner_text, &btw, &bth);
        int bw = btw + 44, bx0 = W / 2 - bw / 2, by0 = 76;
        fill_r(r, bx0, by0, bw, 36, 14, 22, 34, 236);
        border_r(r, bx0, by0, bw, 36, 248, 214, 102, 240);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, by0 + 7, gs->banner_text, 255, 234, 128, 255, true);
    }

    /* Bottom PGA 2K / Microsoft Links Shot Console */
    int dock_h = 114, dock_y = H - dock_h;
    fill_r(r, 10, dock_y - 4, W - 20, dock_h, 12, 18, 28, 238);
    fill_r(r, 10, dock_y - 4, W - 20, 3, 242, 206, 98, 245);
    border_r(r, 10, dock_y - 4, W - 20, dock_h, 82, 112, 148, 215);

    /* A. Club Selector & Spin Box (Left: x = 22..294) */
    const ClubData *cd = golf_get_club_data(gs->current_club);
    draw_btn_3d(r, 22,  dock_y + 8,  36, 40, "<", false, 48, 120, 176);
    fill_r(r, 62, dock_y + 8, 188, 40, 22, 36, 56, 245);
    border_r(r, 62, dock_y + 8, 188, 40, 122, 158, 198, 225);
    char ctitle[48];
    snprintf(ctitle, sizeof(ctitle), "%s (%dy)", cd ? cd->name : "Driver", cd ? cd->nominal_yards : 260);
    ui_font_draw_centered(r, UI_FONT_MD, 156, dock_y + 17, ctitle, 255, 232, 124, 255, true);
    draw_btn_3d(r, 254, dock_y + 8,  36, 40, ">", false, 48, 120, 176);

    /* Spin Control & Aim Nudge Buttons */
    draw_btn_3d(r, 22,  dock_y + 56, 36, 34, "-", false, 52, 98, 146);
    fill_r(r, 62, dock_y + 56, 188, 34, 18, 28, 44, 235);
    border_r(r, 62, dock_y + 56, 188, 34, 92, 122, 156, 200);
    const char *spin_lbl = (gs->shot_spin >= 2) ? "MAX BACKSPIN" :
                           (gs->shot_spin == 1) ? "BACKSPIN +1" :
                           (gs->shot_spin == -1) ? "TOPSPIN -1" :
                           (gs->shot_spin <= -2) ? "MAX TOPSPIN" : "SPIN: NORMAL";
    ui_font_draw_centered(r, UI_FONT_SM, 156, dock_y + 64, spin_lbl, 168, 232, 255, 255, true);
    draw_btn_3d(r, 254, dock_y + 56, 36, 34, "+", false, 52, 98, 146);

    /* B. Shot Shape Pills + Target Distance / Power % Slider (Center-Left: x = 310..670) */
    static const char *sh_short[5] = { "NORM", "LOB", "PUNCH", "DRAW", "FADE" };
    for (int s = 0; s < 5; ++s) {
        draw_btn_3d(r, 308 + s * 72, dock_y + 8, 68, 30, sh_short[s],
                    (int)gs->shot_shape == s, 46, 134, 186);
    }

    /* Interactive Distance & Power % Slider (25%..105%) */
    int sl_x = 350, sl_w = 272, sl_y = dock_y + 58;
    draw_btn_3d(r, 308, dock_y + 48, 38, 42, "-5%", false, 52, 98, 146);
    fill_r(r, sl_x, sl_y, sl_w, 16, 22, 32, 48, 255);
    border_r(r, sl_x, sl_y, sl_w, 16, 112, 146, 184, 230);
    int pct = (gs->target_power_pct >= 25 && gs->target_power_pct <= 105) ? gs->target_power_pct : 100;
    int fill_w = ((pct - 25) * (sl_w - 4)) / 80;
    fill_r(r, sl_x + 2, sl_y + 2, fill_w, 12, 58, 198, 124, 245);
    fill_r(r, sl_x + 2 + fill_w - 3, sl_y - 3, 6, 22, 255, 236, 112, 255);
    char pstr[64];
    snprintf(pstr, sizeof(pstr), "SET POWER: %d%%  ->  TARGET %d YDS", pct, gs->aim_distance_yds);
    ui_font_draw_centered(r, UI_FONT_SM, sl_x + sl_w / 2, dock_y + 77, pstr, 244, 236, 168, 255, true);
    draw_btn_3d(r, sl_x + sl_w + 4, dock_y + 48, 38, 42, "+5%", false, 52, 98, 146);

    /* C. Aim Left/Right + PGA 2K / Links Precision Tempo Swing Meter (Right: x = 680..W-24) */
    draw_btn_3d(r, 676, dock_y + 8,  78, 30, "<< AIM L", false, 56, 92, 134);
    draw_btn_3d(r, 760, dock_y + 8,  78, 30, "AIM R >>", false, 56, 92, 134);

    if (gs->hole_completed) {
        draw_btn_3d(r, 850, dock_y + 18, W - 874, 72,
                    (gs->hole_count > 1) ? "HOLE COMPLETE!  NEXT HOLE >>" : "HOLE COMPLETE!  REPLAY / NEW >>",
                    true, 42, 158, 84);
    } else {
        int mx0 = 676, mw = W - mx0 - 178;
        if (mw < 140) mw = 140;
        int my0 = dock_y + 46, mh = 44;
        fill_r(r, mx0, my0, mw, mh, 14, 20, 30, 250);
        border_r(r, mx0, my0, mw, mh, 136, 168, 206, 235);

        /* Sweetspot zone (left) + Target Power Pin (right) */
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

        /* Gold Target Power Pin matching your chosen SET POWER %! */
        float tp_u = (float)pct / 105.0f;
        if (tp_u > 1.0f) tp_u = 1.0f;
        int tp_x = mx0 + 3 + (int)(tp_u * (float)(mw - 8));
        fill_r(r, tp_x - 2, my0 - 4, 4, mh + 8, 255, 218, 72, 255);

        /* Live Swing Cursor */
        float cpos = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        int cur_x = mx0 + 3 + (int)(cpos * (float)(mw - 8));
        fill_r(r, cur_x - 3, my0 - 3, 6, mh + 6, 255, 255, 255, 255);

        const char *m_hint = (gs->swing.state == SWING_STATE_READY)    ? "SPACE / CLICK: START SWING" :
                             (gs->swing.state == SWING_STATE_POWER)    ? "CLICK AT GOLD PIN FOR POWER!" :
                             (gs->swing.state == SWING_STATE_ACCURACY) ? "CLICK AT CYAN ZONE FOR IMPACT!" :
                                                                         "SHOT IN FLIGHT...";
        ui_font_draw(r, UI_FONT_SM, 850, dock_y + 14, m_hint, 246, 234, 154, 255, true);

        /* 1-Click Auto-Swing at Set Power button (classic Links convenience!) */
        draw_btn_3d(r, W - 164, dock_y + 12, 142, 78, "AUTO-SWING", true, 44, 152, 82);
    }
}

bool links3d_handle_click(GpuRenderContext *rc, GolfState *gs, int32_t mx, int32_t my,
                          bool is_drag, bool *out_switched_overview) {
    if (out_switched_overview) *out_switched_overview = false;
    int W = rc->width, H = rc->height;

    /* Top-left Camera & Place-Tee Escape Bar */
    if (!is_drag && my >= 12 && my <= 64 && mx >= 14 && mx <= 482) {
        if (mx >= 22 && mx <= 228) {
            golf_exit_to_overview_place_tee(gs);
            if (out_switched_overview) *out_switched_overview = true;
            return true;
        }
        if (mx >= 236 && mx <= 350) {
            gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
            gs->shooting_mode = false;
            gs->aim_planted = false;
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            if (out_switched_overview) *out_switched_overview = true;
            return true;
        }
        if (mx >= 358 && mx <= 474) {
            gs->play_cam_mode = (gs->play_cam_mode == PLAY_CAM_SCOUT_3D) ? PLAY_CAM_LINKS_3D : PLAY_CAM_SCOUT_3D;
            gs->audio_event = AUDIO_EVT_UI_CLICK;
            return true;
        }
    }

    int dock_h = 114, dock_y = H - dock_h;

    /* Dragging or clicking the Target Power % Slider */
    int sl_x = 350, sl_w = 272;
    if (my >= dock_y + 46 && my <= dock_y + 92 && mx >= sl_x && mx <= sl_x + sl_w) {
        int pct = 25 + ((mx - sl_x) * 80) / sl_w;
        golf_set_target_power_pct(gs, pct);
        return true;
    }
    if (is_drag) return false;

    if (my >= dock_y - 4) {
        /* Club < / > */
        if (my >= dock_y + 8 && my <= dock_y + 48) {
            if (mx >= 22 && mx <= 58)   { golf_change_club(gs, 1);  gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 254 && mx <= 290) { golf_change_club(gs, -1); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 62 && mx <= 250)  { golf_change_club(gs, 1);  gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            for (int s = 0; s < 5; ++s) {
                int bx = 308 + s * 72;
                if (mx >= bx && mx <= bx + 68) {
                    golf_set_shot_shape(gs, (ShotShape)s);
                    return true;
                }
            }
            if (mx >= 676 && mx <= 754) { golf_adjust_aim(gs, -3); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= 760 && mx <= 838) { golf_adjust_aim(gs,  3); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
        }
        /* Spin - / + */
        if (my >= dock_y + 56 && my <= dock_y + 92) {
            if (mx >= 22 && mx <= 58)   { golf_set_shot_spin(gs, gs->shot_spin - 1); return true; }
            if (mx >= 254 && mx <= 290) { golf_set_shot_spin(gs, gs->shot_spin + 1); return true; }
        }
        /* Power -5% / +5% */
        if (my >= dock_y + 48 && my <= dock_y + 92) {
            if (mx >= 308 && mx <= 346) { golf_set_target_power_pct(gs, gs->target_power_pct - 5); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
            if (mx >= sl_x + sl_w + 4 && mx <= sl_x + sl_w + 42) { golf_set_target_power_pct(gs, gs->target_power_pct + 5); gs->audio_event = AUDIO_EVT_UI_CLICK; return true; }
        }
        /* Hole complete next hole button */
        if (gs->hole_completed && mx >= 850) {
            if (gs->hole_count > 1) golf_advance_to_next_hole(gs);
            else golf_replay_hole(gs);
            golf_enter_links_3d_play(gs);
            return true;
        }
        /* 1-Click AUTO-SWING at exact Set Power %! */
        if (!gs->hole_completed && gs->ball.state == BALL_IDLE && mx >= W - 164 && mx <= W - 22) {
            if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
                golf_golfer_arrive_at_ball(gs);
            }
            gs->swing.locked_power = (gs->target_power_pct * FIXED_ONE) / 100;
            gs->swing.locked_accuracy = 0;
            gs->swing.state = SWING_STATE_READY;
            golf_execute_shot(gs);
            return true;
        }
        /* 3-Click Swing Meter area */
        if (!gs->hole_completed && mx >= 676 && mx < W - 168 && my >= dock_y + 42) {
            if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
                golf_golfer_arrive_at_ball(gs);
                return true;
            }
            if (gs->ball.state == BALL_IDLE) {
                gs->shooting_mode = true;
                golf_swing_click(gs);
            }
            return true;
        }
        return true;
    }

    /* Clicking directly on the 3D Fairway / Green Viewport aims & sets distance to that 3D ground point! */
    if (gs->ball.state == BALL_IDLE && gs->swing.state == SWING_STATE_READY && my > (int)s_cam.pitch_y_off + 6) {
        setup_camera_3d(rc, gs);
        float u = ((float)mx - (float)W * 0.5f) / s_cam.focal_px;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;
        int gw = active_w3d(gs), gh = active_h3d(gs);
        /* Raymarch along column to intersect 3D heightfield at clicked screen Y */
        for (float d = 1.2f; d < 84.0f; d += 0.25f) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            if (wx < 0.5f || wy < 0.5f || wx >= (float)gw - 0.5f || wy >= (float)gh - 0.5f) continue;
            float gz = sample_height_3d(gs, wx, wy);
            float sx, sy, rz;
            if (project_3d(rc, wx, wy, gz, &sx, &sy, &rz) && (float)my >= sy - 8.0f && (float)my <= sy + 14.0f) {
                /* Wait: ray moves from bottom of screen upward as d increases, so pick closest match */
                golf_set_aim_target(gs, (fixed)(wx * (float)FIXED_ONE), (fixed)(wy * (float)FIXED_ONE));
                gs->audio_event = AUDIO_EVT_UI_CLICK;
                return true;
            }
        }
    }
    return false;
}
