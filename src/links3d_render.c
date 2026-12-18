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

/* High-Definition 3D Continuous Gouraud Heightfield Framebuffer (16:9 540p Gouraud -> 1080p bilinear, 60+ FPS!) */
#define L3D_BUF_W  960
#define L3D_BUF_H  540

static SDL_Texture *s_l3d_tex = NULL;
static uint32_t    *s_l3d_px  = NULL;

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
    int b = ((((int)c0         & 0xFF) * inv) + (((int)c1          & 0xFF) * t256)) >> 8;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t hash_u32(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Smooth 2D value noise in [-1..+1] for organic fairway/bunker contour splatting & clouds */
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
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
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

/* Smooth continuous height query in world vertical pixels (includes Links 2003 green micro-contours!) */
static float sample_height_3d(const GolfState *gs, float wx, float wy) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        return (gs->theme == THEME_LA_PLAYA) ? 18.0f : -8.0f;
    }
    return (float)golf_get_ground_z_smooth(gs, wx, wy) / (float)FIXED_ONE;
}

static bool is_tree_caster(uint8_t feat) {
    return (feat == FEAT_PINE || feat == FEAT_OAK || feat == FEAT_PALM ||
            feat == FEAT_FLOWERING || feat == FEAT_JOSHUA_TREE || feat == FEAT_CACTUS ||
            feat == FEAT_DESERT_PALM || feat == FEAT_DEAD_TREE || feat == FEAT_AUTUMN_TREE);
}

/* Compute exact sub-degree 3D camera pose:
 * - Stationary Behind-The-Golfer Address & Swing View
 * - Links 2003 Low Green-Reading & Reverse-Cup Putting View
 * - Smooth Cinematic 3D Aerial Ball-Follow & Landing Flyover Camera! */
static void setup_camera_3d(const GpuRenderContext *rc, const GolfState *gs) {
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    float bz = (float)gs->ball.z / (float)FIXED_ONE;
    if (bz < bgz) bz = bgz;

    float g_wx = (float)gs->golfer.x / (float)FIXED_ONE;
    float g_wy = (float)gs->golfer.y / (float)FIXED_ONE;
    float g_gz = sample_height_3d(gs, g_wx, g_wy);

    float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
    float ty = (float)gs->aim_target_y / (float)FIXED_ONE;

    /* Exact sub-degree aim vector from ball -> aim_target (zero 8-bit angle snapping!) */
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
        /* Scout Landing Zone Camera: hover 4.8 tiles short of landing target looking toward pin */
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
        s_cam.cam_z = ((tgz > cgz) ? tgz : cgz) + 64.0f;
        s_cam.pitch_y_off = (float)rc->height * 0.35f;
    } else if (ball_moving || gs->post_shot_settle_ticks > 0 || gs->hole_completed) {
        /* Shot in Motion or Post-Landing Flyover Settle */
        if (s_was_putt_stroke && !gs->hole_completed) {
            /* Links 2003 Putting Camera: stay low behind the stationary putter on the green watching the ball curl to the cup! */
            float px = (float)gs->pin_gx + 0.5f;
            float py = (float)gs->pin_gy + 0.5f;
            float pdx = px - g_wx, pdy = py - g_wy;
            float pdl = sqrtf(pdx * pdx + pdy * pdy);
            if (pdl > 0.05f) { fx = pdx / pdl; fy = pdy / pdl; }
            /* Gently pan toward rolling ball so long breaking putts stay centered */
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
            s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.8f;
            s_fly_active = false;
        } else {
            /* Full Shot Choreography:
             * - Ticks 0..15 (~0.25s): Hold behind the stationary golfer on the tee watching his high finish & ball launch!
             * - Ticks 16+ through bounce, roll, and settle: Smoothly fly down the fairway behind & above the ball! */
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
                /* Launch hold behind stationary golfer's follow-through finish! */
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
                /* Smooth Aerial Ball-Follow & Fairway/Green Landing Flyover! */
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
                float base_h = (gs->ball.state == BALL_IN_FLIGHT) ? 54.0f : 38.0f;
                float want_z = bgz + base_h + air_lift;
                if (want_z < cgz + 24.0f) want_z = cgz + 24.0f;
                float want_hor = (gs->ball.state == BALL_IN_FLIGHT) ? 0.42f : 0.35f;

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
            /* Classic Links 2003 Reverse Green-Reading Camera: crouch behind the cup looking back at ball & golfer! */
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
            /* Low Links 2003 Green-Reading Putting Camera behind ball */
            s_cam.cam_x = bx - fx * 2.50f - rx * 0.14f;
            s_cam.cam_y = by - fy * 2.50f - ry * 0.14f;
            float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
            s_cam.cam_z = bgz + 23.0f;
            if (s_cam.cam_z < cgz + 12.0f) s_cam.cam_z = cgz + 12.0f;
            float extra_z = s_cam.cam_z - (bgz + 23.0f);
            s_cam.pitch_y_off = (float)rc->height * 0.38f - extra_z * 2.8f;
        }
    } else {
        /* Classic Microsoft Links 2003 / PGA Tour 2K Behind-The-Golfer Address View */
        s_fly_active = false;
        s_cam.cam_x = bx - fx * 3.65f - rx * 0.18f;
        s_cam.cam_y = by - fy * 3.65f - ry * 0.18f;
        float cgz = sample_height_3d(gs, s_cam.cam_x, s_cam.cam_y);
        s_cam.cam_z = bgz + 37.0f;
        if (s_cam.cam_z < cgz + 15.0f) s_cam.cam_z = cgz + 15.0f;
        float extra_z = s_cam.cam_z - (bgz + 37.0f);
        s_cam.pitch_y_off = (float)rc->height * 0.375f - extra_z * 2.4f;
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

static void get_theme_atmosphere(CourseTheme theme,
                                 uint32_t *zenith, uint32_t *horizon, uint32_t *haze, uint32_t *ridge) {
    if (theme == THEME_LA_PLAYA) {
        *zenith  = pack_argb(28,  92, 174);
        *horizon = pack_argb(242, 202, 152);
        *haze    = pack_argb(232, 194, 148);
        *ridge   = pack_argb(172, 114,  80);
    } else if (theme == THEME_VALKENVANIA) {
        *zenith  = pack_argb(14,  18,  42);
        *horizon = pack_argb(76,  62, 108);
        *haze    = pack_argb(68,  58,  96);
        *ridge   = pack_argb(32,  28,  52);
    } else {
        *zenith  = pack_argb(28,  92, 184);
        *horizon = pack_argb(198, 226, 248);
        *haze    = pack_argb(182, 214, 238);
        *ridge   = pack_argb(78, 118, 140);
    }
}

/* Evaluate base PBR color for a specific golf surface at world (wx, wy) — fast arithmetic stripes! */
static uint32_t eval_single_surf_3d(const GolfState *gs, uint8_t s, float wx, float wy,
                                    uint32_t sky_hor, uint32_t tick) {
    if (s == SURF_WATER) {
        float rip1 = sinf(wx * 5.2f + (float)tick * 0.07f) * cosf(wy * 4.3f - (float)tick * 0.05f);
        float rip2 = sinf((wx + wy) * 8.5f - (float)tick * 0.09f) * 0.5f;
        float rip = rip1 * 0.7f + rip2 * 0.3f;
        uint32_t w_base = (gs->theme == THEME_VALKENVANIA) ? pack_argb(22, 38, 76) : pack_argb(28, 108, 172);
        uint32_t c = lerp_rgb32(w_base, sky_hor, 86 + (int)(rip * 36.0f));
        if (rip > 0.62f) c = lerp_rgb32(c, 0xFFFFFFFFu, (int)((rip - 0.62f) * 320.0f));
        return c;
    }
    if (s == SURF_FAIRWAY || s == SURF_TEE) {
        /* Crisp PGA Tour cross-cut mower stripes (zero-libm integer phase check) */
        int p1 = (int)((wx * 1.18f + wy * 0.36f) * 16.0f + 16384.0f);
        int p2 = (int)((wy * 1.18f - wx * 0.36f) * 16.0f + 16384.0f);
        int stripe = ((p1 & 16) ? -8 : 11) + ((p2 & 16) ? -3 : 5);
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(46 + stripe / 2, 114 + stripe, 68 + stripe / 2);
        if (gs->theme == THEME_LA_PLAYA)    return pack_argb(82 + stripe, 172 + stripe, 62 + stripe / 2);
        return pack_argb(70 + stripe, 172 + stripe, 54 + stripe / 2);
    }
    if (s == SURF_GREEN) {
        /* Tight championship Stimpmeter-11 dual-mowed putting green stripes */
        int pg = (int)((wx + wy) * 2.4f * 16.0f + 16384.0f);
        int stripe = (pg & 16) ? -6 : 8;
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(64 + stripe / 2, 156 + stripe, 92 + stripe / 2);
        return pack_argb(96 + stripe, 212 + stripe, 76 + stripe / 2);
    }
    if (s == SURF_SAND) {
        /* Raked bunker silica sand furrows */
        int pr = (int)((wx * 1.6f + wy * 1.2f) * 9.0f + 16384.0f) & 15;
        int rk = ((pr < 8) ? pr : (15 - pr)) - 4;
        if (gs->theme == THEME_VALKENVANIA) return pack_argb(156 + rk, 144 + rk, 122 + rk);
        return pack_argb(238 + rk, 216 + rk, 164 + rk);
    }
    if (s == SURF_CARTPATH) {
        return (gs->theme == THEME_VALKENVANIA) ? pack_argb(96, 94, 108) : pack_argb(176, 174, 166);
    }
    if (s == SURF_BRIDGE) {
        int plk = (((int)floorf((wx + wy) * 7.0f)) & 1) ? 10 : -10;
        return pack_argb(144 + plk, 102 + plk, 64 + plk / 2);
    }
    /* Deep organic country-club rough with subtle fescue/clover mottling */
    float patch = value_noise_2d(wx * 1.7f, wy * 1.7f);
    int pv = (int)(patch * 12.0f);
    if (gs->theme == THEME_LA_PLAYA)    return pack_argb(198 + pv, 168 + pv, 122 + pv / 2);
    if (gs->theme == THEME_VALKENVANIA) return pack_argb(34 + pv / 2, 66 + pv, 48 + pv / 2);
    return pack_argb(44 + pv / 2, 114 + pv, 38 + pv / 2);
}

static inline int fast_fog_t256(float dist, float k_half) {
    int t = (int)((256.0f * dist) / (dist + k_half));
    return (t > 215) ? 215 : t;
}

/* 4x-Upgraded Bilinear Organic Surface Splatting + First-Cut Collars + Carved Bunker Lips + Canopy Shadows! */
static uint32_t shade_terrain_point_3d(const GolfState *gs, float wx, float wy, float gz, float dist,
                                       uint32_t sky_hor, uint32_t fog_col, uint32_t tick) {
    int gw = active_w3d(gs), gh = active_h3d(gs);
    if (wx < 0.0f || wy < 0.0f || wx >= (float)gw || wy >= (float)gh) {
        int fog_t = fast_fog_t256(dist, 34.0f);
        if (gs->theme == THEME_LA_PLAYA) {
            int dune = (int)(sinf(wx * 0.25f) * 10.0f);
            uint32_t desert = pack_argb(212 + dune, 182 + dune, 136 + dune / 2);
            return lerp_rgb32(desert, fog_col, fog_t);
        }
        float rip = sinf(wx * 3.1f + (float)tick * 0.06f) * cosf(wy * 2.7f - (float)tick * 0.05f);
        uint32_t deep = (gs->theme == THEME_VALKENVANIA) ? pack_argb(20, 32, 62) : pack_argb(28, 92, 154);
        uint32_t refl = lerp_rgb32(deep, sky_hor, 76 + (int)(rip * 28.0f));
        return lerp_rgb32(refl, fog_col, fog_t);
    }

    int cx0 = (int)wx, cy0 = (int)wy;
    /* Check 2x2 neighborhood first: only pay organic boundary warp cost near actual surface transitions! */
    int nx0 = (cx0 > 0) ? (cx0 - 1) : 0;
    int ny0 = (cy0 > 0) ? (cy0 - 1) : 0;
    int nx1 = (cx0 + 1 < gw) ? (cx0 + 1) : (gw - 1);
    int ny1 = (cy0 + 1 < gh) ? (cy0 + 1) : (gh - 1);
    uint8_t sc = gs->grid[cx0][cy0].surface;
    bool near_edge = (gs->grid[nx0][cy0].surface != sc) || (gs->grid[nx1][cy0].surface != sc) ||
                     (gs->grid[cx0][ny0].surface != sc) || (gs->grid[cx0][ny1].surface != sc) ||
                     (gs->grid[nx1][ny1].surface != sc) || (gs->grid[nx0][ny0].surface != sc);

    uint32_t base_col;
    if (!near_edge) {
        base_col = eval_single_surf_3d(gs, sc, wx, wy, sky_hor, tick);
    } else {
        float warp = (dist < 44.0f) ? (value_noise_2d(wx * 1.85f, wy * 1.85f) * 0.22f) : 0.0f;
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
            base_col = eval_single_surf_3d(gs, s00, wx, wy, sky_hor, tick);
        } else {
            float fx = sx - (float)x0;
            float fy = sy - (float)y0;
            fx = fx * fx * (3.0f - 2.0f * fx);
            fy = fy * fy * (3.0f - 2.0f * fy);
            int tx = (int)(fx * 256.0f);
            int ty = (int)(fy * 256.0f);

            uint32_t c00 = eval_single_surf_3d(gs, s00, wx, wy, sky_hor, tick);
            uint32_t c10 = (s10 == s00) ? c00 : eval_single_surf_3d(gs, s10, wx, wy, sky_hor, tick);
            uint32_t c01 = (s01 == s00) ? c00 : eval_single_surf_3d(gs, s01, wx, wy, sky_hor, tick);
            uint32_t c11 = (s11 == s10) ? c10 : eval_single_surf_3d(gs, s11, wx, wy, sky_hor, tick);
            base_col = lerp_rgb32(lerp_rgb32(c00, c10, tx), lerp_rgb32(c01, c11, tx), ty);

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;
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

            if (w_sand > 0.22f && w_sand < 0.72f) {
                float lip = 1.0f - fabsf(w_sand - 0.47f) * 4.0f;
                if (lip > 0.0f) base_col = lerp_rgb32(base_col, pack_argb(42, 64, 34), (int)(lip * 135.0f));
            } else if (w_water > 0.28f && w_water < 0.78f) {
                float foam = 1.0f - fabsf(w_water - 0.54f) * 4.1f;
                if (foam > 0.0f) base_col = lerp_rgb32(base_col, pack_argb(176, 226, 236), (int)(foam * 115.0f));
            } else if (w_mowed > 0.22f && w_rough > 0.22f && gs->theme != THEME_LA_PLAYA) {
                uint32_t collar = (gs->theme == THEME_VALKENVANIA) ? pack_argb(46, 94, 62) : pack_argb(58, 144, 46);
                base_col = lerp_rgb32(base_col, collar, 128);
            }
        }
    }

    /* Fast Grid-Gradient 3D Sun Slope Normal Shading + Soft Dappled Tree Canopy Ground Shadows */
    if (sc != SURF_WATER) {
        int de_x = (int)gs->grid[cx0][cy0].elevation - (int)gs->grid[nx1][cy0].elevation;
        int de_y = (int)gs->grid[cx0][cy0].elevation - (int)gs->grid[cx0][ny1].elevation;
        float slope_sun = ((float)de_x * 0.65f + (float)de_y * 0.45f) * 0.065f;
        if (sc == SURF_SAND) {
            float d_se = (gz - sample_height_3d(gs, wx + 0.45f, wy + 0.35f)) * 0.055f;
            slope_sun += d_se;
        }
        if (slope_sun > 0.26f) slope_sun = 0.26f;
        if (slope_sun < -0.26f) slope_sun = -0.26f;

        float shadow_dim = 0.0f;
        if (dist < 52.0f) {
            int sx_t = (int)(wx - 0.55f);
            int sy_t = (int)(wy - 0.40f);
            if (sx_t >= 0 && sx_t < gw && sy_t >= 0 && sy_t < gh &&
                is_tree_caster(gs->grid[sx_t][sy_t].feature)) {
                float dx_s = (wx - 0.55f) - ((float)sx_t + 0.5f);
                float dy_s = (wy - 0.40f) - ((float)sy_t + 0.5f);
                float d2 = dx_s * dx_s + dy_s * dy_s;
                if (d2 < 0.72f) shadow_dim = (0.72f - d2) * 0.36f;
            }
        }

        if (slope_sun != 0.0f || shadow_dim > 0.0f) {
            float light = 1.0f + slope_sun - shadow_dim;
            int cr = (int)(((base_col >> 16) & 0xFF) * light);
            int cg = (int)(((base_col >> 8)  & 0xFF) * light);
            int cb = (int)(( base_col        & 0xFF) * (light + shadow_dim * 0.14f));
            base_col = pack_argb(cr, cg, cb);
        }
    }

    return lerp_rgb32(base_col, fog_col, fast_fog_t256(dist, 52.0f));
}

static void render_3d_terrain_buffer(const GpuRenderContext *rc, const GolfState *gs) {
    uint32_t sky_zen, sky_hor, fog_col, ridge_col;
    get_theme_atmosphere(gs->theme, &sky_zen, &sky_hor, &fog_col, &ridge_col);

    int hor_y = (int)((s_cam.pitch_y_off / (float)rc->height) * (float)L3D_BUF_H);
    if (hor_y < 32) hor_y = 32;
    if (hor_y > L3D_BUF_H - 32) hor_y = L3D_BUF_H - 32;

    float cam_yaw = atan2f(s_cam.fwd_y, s_cam.fwd_x);

    /* 1. Atmospheric Sky Gradient (only up to hor_y + 2 — terrain fills everything below!) */
    int sky_rows = (hor_y + 2 < L3D_BUF_H) ? (hor_y + 2) : L3D_BUF_H;
    for (int y = 0; y < sky_rows; ++y) {
        uint32_t c;
        if (y <= hor_y) {
            float t = (float)y / (float)(hor_y > 0 ? hor_y : 1);
            float t_curve = t * (0.68f + 0.32f * t);
            c = lerp_rgb32(sky_zen, sky_hor, (int)(t_curve * 256.0f));
        } else {
            c = fog_col;
        }
        uint32_t *row = &s_l3d_px[y * L3D_BUF_W];
        for (int x = 0; x < L3D_BUF_W; ++x) row[x] = c;
    }

    /* Soft drifting cumulus cloud layer across upper sky (4x2 block-interpolated for 8x speed!) */
    float cloud_drift = (float)rc->tick_count * 0.0008f;
    uint32_t cloud_col = (gs->theme == THEME_VALKENVANIA) ? pack_argb(98, 92, 134) : pack_argb(252, 250, 246);
    int cloud_y_max = (hor_y * 82) / 100;
    for (int y = 14; y + 1 < cloud_y_max; y += 2) {
        float vy = (float)y / (float)(hor_y > 1 ? hor_y : 1);
        float inv_p = 1.0f / (1.05f - vy * 0.85f);
        float fade = 4.0f * vy * (1.0f - vy);
        uint32_t *row0 = &s_l3d_px[y * L3D_BUF_W];
        uint32_t *row1 = &s_l3d_px[(y + 1) * L3D_BUF_W];
        for (int x = 0; x < L3D_BUF_W; x += 4) {
            float u = ((float)x / (float)L3D_BUF_W - 0.5f) * 2.0f;
            float cx_w = (cam_yaw * 2.6f + u * 1.45f) * inv_p * 1.4f + cloud_drift;
            float cy_w = inv_p * 1.8f;
            float n = value_noise_2d(cx_w, cy_w) * 0.65f + value_noise_2d(cx_w * 2.3f + 5.1f, cy_w * 2.3f) * 0.35f;
            float cl = (n - 0.14f) * 1.85f * fade;
            if (cl > 0.01f) {
                int alpha256 = (int)(cl * 148.0f);
                if (alpha256 > 158) alpha256 = 158;
                uint32_t b0 = lerp_rgb32(row0[x], cloud_col, alpha256);
                uint32_t b1 = lerp_rgb32(row1[x], cloud_col, alpha256);
                int x_end = (x + 4 <= L3D_BUF_W) ? (x + 4) : L3D_BUF_W;
                for (int xx = x; xx < x_end; ++xx) {
                    row0[xx] = b0;
                    row1[xx] = b1;
                }
            }
        }
    }

    /* Two-Tier Distant Parallax Mountain & Forested Foothill Horizons */
    uint32_t foothill_col = (gs->theme == THEME_LA_PLAYA) ? pack_argb(154, 102, 70) :
                            (gs->theme == THEME_VALKENVANIA ? pack_argb(26, 36, 48) : pack_argb(56, 108, 76));
    for (int x = 0; x < L3D_BUF_W; ++x) {
        float u = ((float)x / (float)L3D_BUF_W - 0.5f) * 2.0f;
        float ang = cam_yaw + u * 0.62f;
        float h_far = sinf(ang * 2.8f) * 11.0f + cosf(ang * 6.5f + 1.3f) * 6.0f + sinf(ang * 13.0f) * 2.8f;
        int r_far = 14 + (int)fabsf(h_far);
        int y_far = hor_y - r_far;
        if (y_far < 0) y_far = 0;
        for (int y = y_far; y <= hor_y; ++y) {
            int blend = 115 + ((y - y_far) * 110) / (r_far + 1);
            s_l3d_px[y * L3D_BUF_W + x] = lerp_rgb32(ridge_col, sky_hor, blend > 218 ? 218 : blend);
        }
        float h_near = sinf(ang * 5.2f + 2.1f) * 5.5f + cosf(ang * 17.0f) * 2.2f + sinf(ang * 41.0f) * 1.1f;
        int r_near = 6 + (int)fabsf(h_near);
        int y_near = hor_y - r_near;
        if (y_near < 0) y_near = 0;
        for (int y = y_near; y <= hor_y; ++y) {
            int blend = 75 + ((y - y_near) * 95) / (r_near + 1);
            s_l3d_px[y * L3D_BUF_W + x] = lerp_rgb32(foothill_col, fog_col, blend > 180 ? 180 : blend);
        }
    }

    /* 2. Front-to-Back Horizon-Culled Continuous 3D Heightfield with Gouraud Vertical Span Interpolation! */
    float focal_buf = ((float)L3D_BUF_W * 0.5f) / s_cam.fov_tan;
    for (int x = 0; x < L3D_BUF_W; ++x) {
        float u = ((float)x - (float)L3D_BUF_W * 0.5f) / focal_buf;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;

        int y_bottom = L3D_BUF_H;
        float d = 0.50f;
        bool has_prev_col = false;
        uint32_t prev_col = 0;

        while (d < 88.0f && y_bottom > 0) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            float gz = sample_height_3d(gs, wx, wy);

            float ry_tiles = (gz - s_cam.cam_z) / 30.0f;
            int sy = hor_y - (int)((ry_tiles / d) * focal_buf);
            if (sy < 0) sy = 0;

            if (sy < y_bottom) {
                uint32_t col = shade_terrain_point_3d(gs, wx, wy, gz, d, sky_hor, fog_col, rc->tick_count);
                if (!has_prev_col) prev_col = col;
                int span = y_bottom - sy;
                int micro_amp = (d < 14.0f) ? (int)((14.0f - d) * 0.55f) : 0;
                for (int yy = sy; yy < y_bottom; ++yy) {
                    int t256 = (span > 1) ? (((yy - sy) * 256) / span) : 0;
                    uint32_t c = lerp_rgb32(col, prev_col, t256);
                    if (micro_amp > 0) {
                        int gr = ((int)(hash_u32(x * 3 + (yy & 1), yy * 5) & 7u) - 3) * micro_amp / 3;
                        if (gr != 0) {
                            c = pack_argb(((int)(c >> 16) & 0xFF) + gr,
                                          ((int)(c >> 8)  & 0xFF) + gr,
                                          ((int)c         & 0xFF) + gr / 2);
                        }
                    }
                    s_l3d_px[yy * L3D_BUF_W + x] = c;
                }
                prev_col = col;
                has_prev_col = true;
                y_bottom = sy;
            } else if (!has_prev_col) {
                prev_col = shade_terrain_point_3d(gs, wx, wy, gz, d, sky_hor, fog_col, rc->tick_count);
                has_prev_col = true;
            }
            d += 0.046f + d * 0.022f;
        }
        if (y_bottom > hor_y + 1) {
            for (int yy = hor_y + 1; yy < y_bottom; ++yy) {
                s_l3d_px[yy * L3D_BUF_W + x] = fog_col;
            }
        }
    }
}

typedef struct {
    float depth;
    float sx, sy;
    float scale;
    SimSpriteId sid;
    bool shadow;
    int hole_flag_num;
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

/* Rock-solid Links 2003 / PGA Tour 2K Golfer Frame Selector:
 * - ZERO involuntary idle movement at address!
 * - Smooth biomechanical progression during 3-Click Meter OR Auto-Swing windup -> Impact -> High Finish! */
static SimSpriteId pick_links_golfer_frame(const GolfState *gs) {
    bool is_putt = (gs->current_club == CLUB_PT);
    bool is_iron = (gs->current_club >= CLUB_4I && gs->current_club <= CLUB_LW);

    if (gs->hole_completed) {
        return (gs->strokes <= gs->par) ? SIM_SPR_LINKS_GOLFER_14 : SIM_SPR_LINKS_GOLFER_15;
    }

    /* Post-impact follow-through & balanced finish while golfer stands planted on tee/green! */
    if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        if (s_was_putt_stroke || is_putt) return SIM_SPR_LINKS_GOLFER_13;
        if (gs->post_impact_ticks <= 2) return SIM_SPR_LINKS_GOLFER_5;  /* Impact flash */
        if (gs->post_impact_ticks <= 7) return SIM_SPR_LINKS_GOLFER_6;  /* Extension down target line */
        return is_iron ? SIM_SPR_LINKS_GOLFER_10 : SIM_SPR_LINKS_GOLFER_7; /* Balanced PGA high finish! */
    }

    /* Pre-impact Auto-Swing or 3rd-Click Downswing-to-Impact Windup */
    if (gs->has_pending_shot && gs->swing_windup_total > 0) {
        int elapsed = gs->swing_windup_total - gs->swing_windup_ticks;
        float u = (float)elapsed / (float)gs->swing_windup_total;
        if (is_putt) {
            if (gs->swing_windup_total <= 8) return (u < 0.65f) ? SIM_SPR_LINKS_GOLFER_12 : SIM_SPR_LINKS_GOLFER_11;
            if (u < 0.25f) return SIM_SPR_LINKS_GOLFER_11;
            if (u < 0.72f) return SIM_SPR_LINKS_GOLFER_12;
            return SIM_SPR_LINKS_GOLFER_11;
        }
        if (gs->swing_windup_total <= 10) {
            /* 3-Click final downswing snap from coiled top -> lag -> square impact */
            if (u < 0.45f) return is_iron ? SIM_SPR_LINKS_GOLFER_9 : SIM_SPR_LINKS_GOLFER_3;
            if (u < 0.82f) return SIM_SPR_LINKS_GOLFER_4;
            return SIM_SPR_LINKS_GOLFER_5;
        }
        /* Full 26-tick Auto-Swing biomechanical sequence! */
        if (u < 0.16f) return SIM_SPR_LINKS_GOLFER_1;
        if (u < 0.34f) return SIM_SPR_LINKS_GOLFER_2;
        if (u < 0.64f) return is_iron ? SIM_SPR_LINKS_GOLFER_9 : SIM_SPR_LINKS_GOLFER_3;
        if (u < 0.86f) return SIM_SPR_LINKS_GOLFER_4;
        return SIM_SPR_LINKS_GOLFER_5;
    }

    /* Interactive 3-Click Meter Backswing & Downswing */
    if (gs->swing.state == SWING_STATE_POWER) {
        float p = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        if (is_putt) return (p > 0.25f) ? SIM_SPR_LINKS_GOLFER_12 : SIM_SPR_LINKS_GOLFER_11;
        if (p < 0.22f) return SIM_SPR_LINKS_GOLFER_1;
        if (p < 0.56f) return SIM_SPR_LINKS_GOLFER_2;
        return is_iron ? SIM_SPR_LINKS_GOLFER_9 : SIM_SPR_LINKS_GOLFER_3;
    }
    if (gs->swing.state == SWING_STATE_ACCURACY) {
        float p = (float)gs->swing.cursor_pos / (float)FIXED_ONE;
        if (is_putt) return SIM_SPR_LINKS_GOLFER_12;
        if (p > 0.48f) return is_iron ? SIM_SPR_LINKS_GOLFER_9 : SIM_SPR_LINKS_GOLFER_3;
        return SIM_SPR_LINKS_GOLFER_4;
    }

    /* Composed, 100% Stationary Athletic Address Stance behind the ball! */
    if (is_putt) return SIM_SPR_LINKS_GOLFER_11;
    if (is_iron) return SIM_SPR_LINKS_GOLFER_8;
    return SIM_SPR_LINKS_GOLFER_0;
}

/* Simulate exact Links 2003 green break trajectory for putting read & curved preview arc!
 * Outputs net lateral break in inches (+right / -left relative to ball->pin line) */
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

    /* Measure perpendicular break relative to initial aim line in inches (1 tile = 7 yds = 252 inches!) */
    float end_dx = (float)(sim_x - gs->ball.x) / (float)FIXED_ONE;
    float end_dy = (float)(sim_y - gs->ball.y) / (float)FIXED_ONE;
    float uxf = (float)ux / (float)FIXED_ONE;
    float uyf = (float)uy / (float)FIXED_ONE;
    float rxf = -uyf, ryf = uxf;
    float lat_tiles = end_dx * rxf + end_dy * ryf;
    return lat_tiles * 252.0f;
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

    /* Golden Sun / Harvest Moon Atmospheric Bloom in 3D Sky */
    SDL_Texture *glow_tex = gpu_get_glow_texture();
    SDL_Texture *shad_tex = gpu_get_shadow_texture();
    if (glow_tex) {
        int sun_y = (int)s_cam.pitch_y_off - (int)(H * 0.17f);
        int sun_x = (int)(W * 0.27f);
        if (gs->theme == THEME_VALKENVANIA) SDL_SetTextureColorMod(glow_tex, 210, 224, 255);
        else SDL_SetTextureColorMod(glow_tex, 255, 238, 174);
        SDL_SetTextureAlphaMod(glow_tex, 170);
        SDL_Rect sr = { sun_x - 165, sun_y - 165, 330, 330 };
        SDL_RenderCopy(r, glow_tex, NULL, &sr);
    }

    /* 3. Links 2003 3D Putting Contour Mesh (drawn directly onto green turf BEFORE billboards so trees/pins naturally occlude!) */
    int gw = active_w3d(gs), gh = active_h3d(gs);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);
    float bx = (float)gs->ball.x / (float)FIXED_ONE;
    float by = (float)gs->ball.y / (float)FIXED_ONE;
    float bgz = sample_height_3d(gs, bx, by);
    float net_putt_break_in = 0.0f;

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
                        SDL_SetRenderDrawColor(r, cr, cg, cb, 145);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx1, (int)sy1);

                        if (mag > 0.035f) {
                            float spd = 0.55f + mag * 2.4f;
                            float raw = fmodf(t_sec * spd, 1.0f);
                            float bt = (slope >= 0.0f) ? raw : (1.0f - raw);
                            int bpx = (int)(sx0 + (sx1 - sx0) * bt);
                            int bpy = (int)(sy0 + (sy1 - sy0) * bt);
                            fill_r(r, bpx - 2, bpy - 2, 4, 4, 255, 246, 124, 235);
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
                        SDL_SetRenderDrawColor(r, cr, cg, cb, (ix == 0) ? 225 : 122);
                        SDL_RenderDrawLine(r, (int)sx0, (int)sy0, (int)sx2, (int)sy2);
                    }
                }
            }
        }
    }

    /* 3b. Collect & Depth-Sort All Visible 3D Course Billboards */
    int bb_cnt = 0;
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            uint8_t feat = gs->grid[gx][gy].feature;
            if (feat == FEAT_NONE) continue;
            if (feat == FEAT_CLUBHOUSE && !(gs->has_clubhouse && gx == gs->clubhouse_gx && gy == gs->clubhouse_gy)) continue;
            float wx = (float)gx + 0.5f;
            float wy = (float)gy + 0.5f;
            float sx, sy, rz;
            if (!project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz)) continue;
            if (rz > 84.0f || rz < 0.8f) continue;
            if (sx < -340.0f || sx > (float)W + 340.0f) continue;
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
        }
    }

    /* Active Pin Flagsticks */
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
        }
    }

#if !defined(GBA_BUILD)
    float p_bx = (float)gs->ball.x / (float)FIXED_ONE;
    float p_by = (float)gs->ball.y / (float)FIXED_ONE;
    for (int i = 0; i < MAX_SIM_GUESTS && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->guests[i].active) continue;
        float wx = (float)gs->guests[i].x / (float)FIXED_ONE;
        float wy = (float)gs->guests[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 38.0f) continue;
        /* Keep immediate forward tee-box launch corridor clear of waiting queue guests! */
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 65.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)(SIM_SPR_GUEST_0 + (gs->guests[i].sprite_idx & 31u));
            b->shadow = true; b->hole_flag_num = 0;
        }
    }
    for (int i = 0; i < MAX_SIM_STAFF && bb_cnt < MAX_BB_3D; ++i) {
        if (!gs->staff[i].active) continue;
        float wx = (float)gs->staff[i].x / (float)FIXED_ONE;
        float wy = (float)gs->staff[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 38.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.0f && rz < 65.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)((gs->staff[i].type == STAFF_MARSHAL ? SIM_SPR_STAFF_MARSHAL_0 : SIM_SPR_STAFF_GK_0) +
                                   (gs->staff[i].sprite_variant & 7u));
            b->shadow = true; b->hole_flag_num = 0;
        }
    }
    for (int i = 0; i < MAX_RIVALS && bb_cnt < MAX_BB_3D; ++i) {
        float wx = (float)gs->rivals[i].x / (float)FIXED_ONE;
        float wy = (float)gs->rivals[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 38.0f) continue;
        float fwd_d = ddx * s_cam.fwd_x + ddy * s_cam.fwd_y;
        float lat_d = fabsf(ddx * s_cam.rgt_x + ddy * s_cam.rgt_y);
        if (fwd_d > -1.0f && fwd_d < 15.0f && lat_d < 2.8f) continue;
        float sx, sy, rz;
        if (project_3d(rc, wx, wy, sample_height_3d(gs, wx, wy), &sx, &sy, &rz) && rz > 5.5f && rz < 70.0f) {
            Billboard3D *b = &s_bbs[bb_cnt++];
            b->depth = rz; b->sx = sx; b->sy = sy;
            b->scale = (s_cam.focal_px / rz) / 96.0f;
            b->sid = (SimSpriteId)(SIM_SPR_RIVAL_0 + ((i * 3) & 15));
            b->shadow = true; b->hole_flag_num = 0;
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
            float sc = b->scale;
            if (sc > 3.2f) sc = 3.2f;
            if (sc < 0.22f) sc = 0.22f;
            int pole_h = (int)(88.0f * sc);
            if (pole_h < 16) pole_h = 16;
            int cup_rx = (int)(10.0f * sc);
            if (cup_rx >= 3) {
                /* White painted cup liner rim + dark deep hole */
                fill_r(r, (int)b->sx - cup_rx - 1, (int)b->sy - cup_rx / 3 - 1, cup_rx * 2 + 2, cup_rx * 2 / 3 + 3, 236, 242, 238, 235);
                fill_r(r, (int)b->sx - cup_rx, (int)b->sy - cup_rx / 3, cup_rx * 2, cup_rx * 2 / 3 + 1, 14, 20, 14, 248);
            }
            bool is_cur = (b->hole_flag_num == gs->current_hole + 1);
            /* Caddie pulls the pin when crouching right behind the open cup in Links 2003 Reverse Green Cam! */
            if (is_putting && gs->putt_reverse_cam && is_cur) {
                continue;
            }
            /* Flagstick shadow on green */
            SDL_SetRenderDrawColor(r, 12, 24, 14, 95);
            SDL_RenderDrawLine(r, (int)b->sx, (int)b->sy, (int)b->sx + (int)(36.0f * sc), (int)b->sy + (int)(8.0f * sc));
            fill_r(r, (int)b->sx - 1, (int)b->sy - pole_h, 3, pole_h, 248, 248, 250, 255);
            int fw = (int)(26.0f * sc); if (fw < 10) fw = 10; if (fw > 38) fw = 38;
            int fh = (int)(16.0f * sc); if (fh < 7)  fh = 7;  if (fh > 23) fh = 23;
            /* Fluttering two-tone Links championship cloth pennant */
            int wave = (int)(sinf((float)rc->tick_count * 0.14f) * 2.0f);
            fill_r(r, (int)b->sx + 2, (int)b->sy - pole_h, fw / 2 + 1, fh,
                   is_cur ? 236 : 246, is_cur ? 46 : 198, is_cur ? 42 : 60, 245);
            fill_r(r, (int)b->sx + 2 + fw / 2, (int)b->sy - pole_h + wave, fw - fw / 2, fh - 1,
                   is_cur ? 208 : 226, is_cur ? 36 : 178, is_cur ? 34 : 48, 242);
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
                    fill_r(r, bx0, by0, tw + 16, 22, 14, 22, 34, 222);
                    border_r(r, bx0, by0, tw + 16, 22, 248, 214, 102, 235);
                    ui_font_draw(r, UI_FONT_SM, bx0 + 8, by0 + 2, pbuf, 255, 238, 138, 255, true);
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
            int shw = (int)((float)dw * 0.78f);
            int shh = (int)((float)dw * 0.25f);
            SDL_SetTextureAlphaMod(shad_tex, 112);
            SDL_Rect sr = { (int)b->sx - shw / 2, (int)b->sy - shh / 2 + 2, shw, shh };
            SDL_RenderCopy(r, shad_tex, NULL, &sr);
        }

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

    /* 4. Links 2003 Simulated Curved Putt Break Guide OR 3D Trajectory Ribbon! */
    if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed && is_putting) {
        /* Draw Links 2003 Simulated Curved Putt Break Line + Draggable/Clickable 3D Gold Aim Stake! */
        net_putt_break_in = compute_links_putt_preview(rc, gs, true);
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float tsx, tsy, trz;
        if (project_3d(rc, tx, ty, sample_height_3d(gs, tx, ty) + 0.5f, &tsx, &tsy, &trz)) {
            int rx_px = (int)((s_cam.focal_px / trz) * 0.14f);
            if (rx_px < 7) rx_px = 7;
            if (rx_px > 26) rx_px = 26;
            border_r(r, (int)tsx - rx_px, (int)tsy - rx_px / 2, rx_px * 2, rx_px, 84, 244, 255, 240);
            fill_r(r, (int)tsx - 1, (int)tsy - 22, 3, 22, 255, 224, 88, 250);
            fill_r(r, (int)tsx - 6, (int)tsy - 25, 13, 6, 255, 224, 88, 250);
        }
    } else if (gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0 && !gs->hole_completed) {
        /* 3D Glowing PGA 2K Shot Trajectory Preview Ribbon + 3D Landing Zone Ring! */
        float tx = (float)gs->aim_target_x / (float)FIXED_ONE;
        float ty = (float)gs->aim_target_y / (float)FIXED_ONE;
        float tgz = sample_height_3d(gs, tx, ty);

        float apex = (gs->shot_shape == SHOT_HIGH_LOB) ? 145.0f :
                     ((gs->shot_shape == SHOT_LOW_PUNCH) ? 42.0f : 88.0f);
        apex *= ((float)gs->target_power_pct / 100.0f);
        float curve_lat = (gs->shot_shape == SHOT_DRAW) ? -1.8f :
                          ((gs->shot_shape == SHOT_FADE) ? 1.8f : 0.0f);

        const int STEPS = 36;
        float prev_sx = 0, prev_sy = 0, prev_gsx = 0, prev_gsy = 0;
        bool has_prev = false;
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
                if (has_prev) {
                    SDL_SetRenderDrawColor(r, 12, 22, 16, 92);
                    SDL_RenderDrawLine(r, (int)prev_gsx, (int)prev_gsy, (int)gsx, (int)gsy);
                    SDL_SetRenderDrawColor(r, 84, 236, 255, 225);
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

        float tsx, tsy, trz;
        if (project_3d(rc, tx, ty, tgz + 0.8f, &tsx, &tsy, &trz)) {
            int rx_px = (int)((s_cam.focal_px / trz) * 0.85f);
            if (rx_px < 10) rx_px = 10;
            if (rx_px > 90) rx_px = 90;
            int ry_px = rx_px / 3 + 2;
            border_r(r, (int)tsx - rx_px, (int)tsy - ry_px, rx_px * 2, ry_px * 2, 255, 232, 92, 245);
            border_r(r, (int)tsx - rx_px / 2, (int)tsy - ry_px / 2, rx_px, ry_px, 84, 242, 255, 235);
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

    /* 5. Live 3D Toptracer Flight Trail & Shaded Round 3D Golf Ball */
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
                    SDL_SetRenderDrawColor(r, 255, 96, 68, 228);
                    SDL_RenderDrawLine(r, (int)psx, (int)psy, (int)sx, (int)sy);
                    SDL_RenderDrawLine(r, (int)psx + 1, (int)psy, (int)sx + 1, (int)sy);
                }
                psx = sx; psy = sy; hp = true;
            }
        }
    }

    float ball_wz = (float)gs->ball.z / (float)FIXED_ONE;
    if (ball_wz < bgz) ball_wz = bgz;
    float bsx = (float)W * 0.5f, bsy = (float)H * 0.78f, brz = 3.0f;
    bool ball_vis = (!gs->hole_completed) && project_3d(rc, bx, by, ball_wz + 0.65f, &bsx, &bsy, &brz);
    int br_px = 6;
    if (ball_vis) {
        br_px = (int)((s_cam.focal_px / brz) * 0.036f);
        if (br_px < 3) br_px = 3;
        if (br_px > 11) br_px = 11;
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
        if (gs->ball.state == BALL_IDLE && gs->ball.current_surf == SURF_TEE) {
            fill_r(r, (int)bsx - 1, (int)bsy + br_px - 1, 3, br_px + 4, 232, 194, 128, 255);
        }
        int bcx = (int)bsx, bcy = (int)bsy;
        for (int dy = -br_px; dy <= br_px; ++dy) {
            float yf = (float)dy / (float)br_px;
            int hw = (int)(sqrtf(fmaxf(0.0f, 1.0f - yf * yf)) * (float)br_px + 0.45f);
            int shade = 238 - (int)((yf + 0.35f) * 34.0f);
            if (shade < 176) shade = 176;
            if (shade > 252) shade = 252;
            fill_r(r, bcx - hw, bcy + dy, hw * 2 + 1, 1, (Uint8)(shade - 4), (Uint8)(shade - 2), (Uint8)shade, 255);
        }
        int hl = (br_px >= 7) ? 3 : 2;
        fill_r(r, bcx - br_px / 3 - 1, bcy - br_px / 3 - 1, hl, hl, 255, 255, 255, 255);
    }

    /* 6. Stationary Side-On Links 2003 Golfer Anchored to World Shot Origin (NEVER drifts with flying ball!) */
    bool ball_moving = (gs->ball.state == BALL_IN_FLIGHT ||
                        gs->ball.state == BALL_BOUNCING  ||
                        gs->ball.state == BALL_ROLLING);
    bool rev_putt_view = (is_putting && gs->putt_reverse_cam);
    bool show_fg_golfer = (gs->play_cam_mode != PLAY_CAM_SCOUT_3D) &&
                          !gs->hole_completed &&
                          ((gs->ball.state == BALL_IDLE && gs->post_shot_settle_ticks == 0) ||
                           (ball_moving && (s_was_putt_stroke || gs->post_impact_ticks <= 15)));

    if (show_fg_golfer) {
        /* Project stationary golfer's world origin (gs->golfer.x, gs->golfer.y), NOT the flying ball! */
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
                    /* Reverse Green Cam (behind cup looking back at ball): true perspective scale + mirrored facing LEFT across ball! */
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

                    /* Pixel-exact clubface-behind-ball alignment (Driver=+103.5px, Iron=+91px, Putter=+76px from foot anchor) */
                    int foot_x = (int)(osx - club_reach_px * g_scale) - br_px - 1;
                    int foot_y = (int)(osy + 3.5f * g_scale);
                    if (foot_y > H - 124) foot_y = H - 124;

                    if (shad_tex) {
                        SDL_SetTextureAlphaMod(shad_tex, 138);
                        SDL_Rect sr = { foot_x - dw / 3, foot_y - 10, (dw * 3) / 4, 26 };
                        SDL_RenderCopy(r, shad_tex, NULL, &sr);
                    }
                    SDL_Rect dst = { foot_x - (int)((float)gax * g_scale), foot_y - (int)((float)gay * g_scale), dw, dh };
                    SDL_RenderCopy(r, gtex, NULL, &dst);
                }
            }
        }
    }

    /* ========================================================================= */
    /* 7. LINKS 2003 / PGA TOUR 2K BROADCAST HUD & SHOT CONSOLE                  */
    /* ========================================================================= */

    /* Top-Left: Seamless SimGolf Overhead Aiming <-> Overview/Build <-> Green/Scout Camera Bar */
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

    /* Top-Center: PGA Tour / Links 2003 Broadcast Hole & Green-Read Bug */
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

    /* Top-Right: 3D Wind Compass & Lie Efficiency Card */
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

    /* Center Banner Toast */
    if (gs->banner_timer > 0 && gs->banner_text[0]) {
        int32_t btw = 0, bth = 0;
        ui_font_measure(UI_FONT_MD, gs->banner_text, &btw, &bth);
        int bw = btw + 44, bx0 = W / 2 - bw / 2, by0 = 74;
        fill_r(r, bx0, by0, bw, 36, 14, 22, 34, 236);
        border_r(r, bx0, by0, bw, 36, 248, 214, 102, 240);
        ui_font_draw_centered(r, UI_FONT_MD, W / 2, by0 + 7, gs->banner_text, 255, 234, 128, 255, true);
    }

    /* Bottom PGA 2K / Microsoft Links 2003 Shot Console */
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

    /* B. Shot Shape Pills + Target Distance / Putting Weight Slider */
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
    int pct = gs->target_power_pct;
    if (pct < min_p) pct = min_p;
    if (pct > max_p) pct = max_p;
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

    /* C. Fine Sub-Inch / Degree Aim Buttons + Links 2003 / PGA Tempo Swing Meter */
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

bool links3d_handle_click(GpuRenderContext *rc, GolfState *gs, int32_t mx, int32_t my,
                          bool is_drag, bool *out_switched_overview) {
    if (out_switched_overview) *out_switched_overview = false;
    int W = rc->width, H = rc->height;
    const ClubData *cd = golf_get_club_data(gs->current_club);
    bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);

    /* Top-left Navigation Bar: [ << OVERHEAD: PLACE SHOT ] | [ OVERVIEW / BUILD ] | [ REVERSE / SCOUT CAM ] */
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

    /* Dragging or clicking the Target Distance / Putt Weight Slider */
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
            /* Return to SimGolf Overview on new hole so player can inspect/build or click Play to place tee shot! */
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

    /* Clicking directly on the 3D Fairway / Putting Green raymarches to place exact sub-inch 3D Aim Target! */
    if (gs->ball.state == BALL_IDLE && gs->swing.state == SWING_STATE_READY &&
        !gs->has_pending_shot && gs->post_shot_settle_ticks == 0 && my > 68 && my < dock_y - 6) {
        float u = ((float)mx - (float)W * 0.5f) / s_cam.focal_px;
        float rdx = s_cam.fwd_x + u * s_cam.rgt_x;
        float rdy = s_cam.fwd_y + u * s_cam.rgt_y;
        int gw = active_w3d(gs), gh = active_h3d(gs);
        for (float d = 0.7f; d < 84.0f; d += (is_putting ? 0.08f : 0.22f)) {
            float wx = s_cam.cam_x + rdx * d;
            float wy = s_cam.cam_y + rdy * d;
            if (wx < 0.5f || wy < 0.5f || wx >= (float)gw - 0.5f || wy >= (float)gh - 0.5f) continue;
            float gz = sample_height_3d(gs, wx, wy);
            float sy = s_cam.pitch_y_off - (((gz - s_cam.cam_z) / 30.0f) / d) * s_cam.focal_px;
            if ((float)my >= sy - 10.0f && (float)my <= sy + 14.0f) {
                if (is_putting) gs->has_custom_club = true; /* keep putter when clicking green! */
                golf_set_aim_target(gs, (fixed)(wx * (float)FIXED_ONE), (fixed)(wy * (float)FIXED_ONE));
                return true;
            }
        }
    }
    return false;
}
