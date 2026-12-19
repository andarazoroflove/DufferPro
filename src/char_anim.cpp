#include "char_anim.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

static const int WALK_FRAMES  = 8;
static const int QUIRK_FRAMES = 6;
static const int MAX_ENT_PER_KIND = 40;
static const int PAD_X = 12; /* -> +24px width */
static const int PAD_TOP = 10;
static const int PAD_BOT = 4; /* -> +14px height */

static const int MAX_STRIP_CACHE = 128;

struct EntityState {
    bool         init;
    uint32_t     last_tick;
    float        prev_wx, prev_wy;
    float        walk_phase;       /* 0..1 repeating across 8 frames */
    uint32_t     rng;
    int32_t      quirk_cooldown;   /* ticks until next random quirk */
    CharAnimMode active_quirk;
    int32_t      quirk_elapsed;
    int32_t      quirk_duration;
    CharAnimPose last_pose;
};

static EntityState s_ents[CHAR_ENT_KIND_COUNT][MAX_ENT_PER_KIND];

static uint32_t xorshift32(uint32_t &s) {
    if (s == 0u) s = 0x9E3779B9u;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

static inline int clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/* ========================================================================= */
/* AUTOMATIC CHARACTER ANATOMY ANALYSIS                                      */
/* ========================================================================= */
struct CharAnatomy {
    int   w, h;
    int   y_top, y_bot;
    float body_h;
    float cx;
    float torso_hw;
    float y_neck, y_shoulder, y_hip, y_knee;
    float x_split;
    float face_sign; /* +1 right (SE, NE), -1 left (SW, NW) */
    bool  has_wide_prop; /* golf club / rake / stick extending outside torso width */
};

static inline uint32_t pix_at(const uint32_t *px, int w, int h, int x, int y) {
    if (x < 0 || x >= w || y < 0 || y >= h) return 0u;
    return px[y * w + x];
}

static CharAnatomy analyze_char_anatomy(const SimSprite *sp, int dir4) {
    CharAnatomy a;
    memset(&a, 0, sizeof(a));
    a.w = sp->w;
    a.h = sp->h;
    a.face_sign = (dir4 == 0 || dir4 == 3) ? 1.0f : -1.0f;

    int y_min = sp->h, y_max = -1;
    for (int y = 0; y < sp->h; ++y) {
        const uint32_t *row = sp->argb32 + y * sp->w;
        for (int x = 0; x < sp->w; ++x) {
            if (((row[x] >> 24) & 0xFFu) >= 24u) {
                if (y < y_min) y_min = y;
                if (y > y_max) y_max = y;
            }
        }
    }
    if (y_max <= y_min + 6) {
        y_min = 0;
        y_max = sp->h - 1;
    }

    a.y_top = y_min;
    a.y_bot = y_max;
    a.body_h = (float)(y_max - y_min + 1);
    a.y_neck     = (float)y_min + a.body_h * 0.23f;
    a.y_shoulder = (float)y_min + a.body_h * 0.28f;
    a.y_hip      = (float)y_min + a.body_h * 0.56f;
    a.y_knee     = (float)y_min + a.body_h * 0.77f;

    /* Weighted torso center & half-width over chest/waist band */
    int ty0 = clampi((int)a.y_shoulder, y_min, y_max);
    int ty1 = clampi((int)a.y_hip, y_min, y_max);
    double sum_w = 0.0, sum_x = 0.0;
    int width_samples = 0;
    double sum_hw = 0.0;
    for (int y = ty0; y <= ty1; ++y) {
        const uint32_t *row = sp->argb32 + y * sp->w;
        int lx = sp->w, rx = -1;
        for (int x = 0; x < sp->w; ++x) {
            uint32_t al = (row[x] >> 24) & 0xFFu;
            if (al >= 32u) {
                sum_w += (double)al;
                sum_x += (double)al * (double)x;
                if (x < lx) lx = x;
                if (x > rx) rx = x;
            }
        }
        if (rx > lx) {
            sum_hw += (double)(rx - lx) * 0.5;
            width_samples++;
        }
    }
    a.cx = (sum_w > 1.0) ? (float)(sum_x / sum_w) : ((float)sp->w * 0.5f);
    a.torso_hw = (width_samples > 0) ? clampf((float)(sum_hw / (double)width_samples), 6.0f, (float)sp->w * 0.42f)
                                     : clampf((float)sp->w * 0.24f, 6.0f, 32.0f);

    /* Find natural leg split seam column in lower body */
    int sx0 = clampi((int)(a.cx - a.torso_hw * 0.35f), 1, sp->w - 2);
    int sx1 = clampi((int)(a.cx + a.torso_hw * 0.35f), sx0, sp->w - 2);
    int ly0 = clampi((int)a.y_hip + 4, y_min, y_max);
    int ly1 = y_max - 2;
    if (ly1 < ly0) ly1 = ly0;
    if (ly1 > y_max) ly1 = y_max;
    float best_e = 1e30f;
    float best_x = a.cx;
    for (int x = sx0; x <= sx1; ++x) {
        float e = 0.0f;
        for (int y = ly0; y <= ly1; ++y) {
            uint32_t p = sp->argb32[y * sp->w + x];
            float al = (float)((p >> 24) & 0xFFu);
            float r  = (float)((p >> 16) & 0xFFu);
            float g  = (float)((p >> 8)  & 0xFFu);
            float b  = (float)(p & 0xFFu);
            float luma = 0.299f * r + 0.587f * g + 0.114f * b;
            e += al + luma * 0.25f;
        }
        /* Gentle bias toward torso center so off-center background gaps don't hijack split */
        float d = ((float)x - a.cx) / (a.torso_hw + 1.0f);
        e *= (1.0f + 0.22f * d * d);
        if (e < best_e) {
            best_e = e;
            best_x = (float)x;
        }
    }
    a.x_split = best_x;

    /* Detect held golf clubs / rakes / sticks extending outside the leg silhouette */
    int wide_px = 0;
    int py0 = clampi((int)a.y_hip, y_min, y_max);
    int py1 = y_max - 3;
    if (py1 < py0) py1 = py0;
    if (py1 > y_max) py1 = y_max;
    float outer_x = a.torso_hw * 1.12f;
    for (int y = py0; y <= py1; ++y) {
        const uint32_t *row = sp->argb32 + y * sp->w;
        for (int x = 0; x < sp->w; ++x) {
            if (((row[x] >> 24) & 0xFFu) >= 48u && fabsf((float)x - a.cx) > outer_x) {
                wide_px++;
            }
        }
    }
    a.has_wide_prop = (wide_px >= 12);
    return a;
}

/* ========================================================================= */
/* PREMULTIPLIED BILINEAR SAMPLING & PORTER-DUFF COMPOSITING                 */
/* ========================================================================= */
struct RgbaF {
    float r, g, b, a; /* straight alpha in 0..255 */
};

static inline RgbaF sample_argb_bilinear(const SimSprite *sp, float sx, float sy) {
    RgbaF out = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (sx < -0.5f || sy < -0.5f || sx > (float)sp->w - 0.5f || sy > (float)sp->h - 0.5f) {
        return out;
    }
    int x0 = (int)floorf(sx);
    int y0 = (int)floorf(sy);
    float fx = sx - (float)x0;
    float fy = sy - (float)y0;
    float w00 = (1.0f - fx) * (1.0f - fy);
    float w10 = fx * (1.0f - fy);
    float w01 = (1.0f - fx) * fy;
    float w11 = fx * fy;

    uint32_t p00 = pix_at(sp->argb32, sp->w, sp->h, x0,     y0);
    uint32_t p10 = pix_at(sp->argb32, sp->w, sp->h, x0 + 1, y0);
    uint32_t p01 = pix_at(sp->argb32, sp->w, sp->h, x0,     y0 + 1);
    uint32_t p11 = pix_at(sp->argb32, sp->w, sp->h, x0 + 1, y0 + 1);

    float a00 = (float)((p00 >> 24) & 0xFFu) / 255.0f;
    float a10 = (float)((p10 >> 24) & 0xFFu) / 255.0f;
    float a01 = (float)((p01 >> 24) & 0xFFu) / 255.0f;
    float a11 = (float)((p11 >> 24) & 0xFFu) / 255.0f;

    float pa = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
    if (pa < 0.015f) return out;

    float pr = ((float)((p00 >> 16) & 0xFFu) * a00 * w00 +
                (float)((p10 >> 16) & 0xFFu) * a10 * w10 +
                (float)((p01 >> 16) & 0xFFu) * a01 * w01 +
                (float)((p11 >> 16) & 0xFFu) * a11 * w11);
    float pg = ((float)((p00 >> 8)  & 0xFFu) * a00 * w00 +
                (float)((p10 >> 8)  & 0xFFu) * a10 * w10 +
                (float)((p01 >> 8)  & 0xFFu) * a01 * w01 +
                (float)((p11 >> 8)  & 0xFFu) * a11 * w11);
    float pb = ((float)(p00 & 0xFFu) * a00 * w00 +
                (float)(p10 & 0xFFu) * a10 * w10 +
                (float)(p01 & 0xFFu) * a01 * w01 +
                (float)(p11 & 0xFFu) * a11 * w11);

    float inv_a = 1.0f / pa;
    out.r = clampf(pr * inv_a, 0.0f, 255.0f);
    out.g = clampf(pg * inv_a, 0.0f, 255.0f);
    out.b = clampf(pb * inv_a, 0.0f, 255.0f);
    out.a = clampf(pa * 255.0f, 0.0f, 255.0f);
    return out;
}

static inline void blend_pixel(uint32_t *frame, int fw, int fh, int dx, int dy, RgbaF src, float shade) {
    if (dx < 0 || dx >= fw || dy < 0 || dy >= fh || src.a < 2.0f) return;
    float sa = src.a / 255.0f;
    float sr = clampf(src.r * shade, 0.0f, 255.0f);
    float sg = clampf(src.g * shade, 0.0f, 255.0f);
    float sb = clampf(src.b * shade, 0.0f, 255.0f);

    uint32_t dst = frame[dy * fw + dx];
    float da = (float)((dst >> 24) & 0xFFu) / 255.0f;
    float dr = (float)((dst >> 16) & 0xFFu);
    float dg = (float)((dst >> 8)  & 0xFFu);
    float db = (float)(dst & 0xFFu);

    float oa = sa + da * (1.0f - sa);
    if (oa < 1e-4f) return;
    float inv = 1.0f / oa;
    int rr = clampi((int)((sr * sa + dr * da * (1.0f - sa)) * inv + 0.5f), 0, 255);
    int gg = clampi((int)((sg * sa + dg * da * (1.0f - sa)) * inv + 0.5f), 0, 255);
    int bb = clampi((int)((sb * sa + db * da * (1.0f - sa)) * inv + 0.5f), 0, 255);
    int aa = clampi((int)(oa * 255.0f + 0.5f), 0, 255);
    frame[dy * fw + dx] = ((uint32_t)aa << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
}

static inline void draw_dot(uint32_t *frame, int fw, int fh, int cx, int cy, int r, uint32_t argb) {
    float sa = (float)((argb >> 24) & 0xFFu) / 255.0f;
    RgbaF s = { (float)((argb >> 16) & 0xFFu), (float)((argb >> 8) & 0xFFu), (float)(argb & 0xFFu), sa * 255.0f };
    for (int oy = -r; oy <= r; ++oy) {
        for (int ox = -r; ox <= r; ++ox) {
            if (ox * ox + oy * oy <= r * r + 1) {
                blend_pixel(frame, fw, fh, cx + ox, cy + oy, s, 1.0f);
            }
        }
    }
}

/* Rotate inverse-mapped point (px, py) around (ox, oy) by -ang */
static inline void inv_rot(float px, float py, float ox, float oy, float c, float s, float &rx, float &ry) {
    float dx = px - ox;
    float dy = py - oy;
    rx = ox + dx * c + dy * s;
    ry = oy - dx * s + dy * c;
}

/* Helper: composite articulated leg layer (thigh rotates by thigh_ang around hip, calf adds knee_bend around knee) */
static void draw_leg_layer(const SimSprite *sp, const CharAnatomy &an, uint32_t *dst, int fw, int fh,
                           bool is_left, float hip_dy, float thigh_ang, float knee_bend, float foot_lift, float shade) {
    float hip_x = is_left ? (an.x_split - an.torso_hw * 0.28f) : (an.x_split + an.torso_hw * 0.28f);
    float hip_y = an.y_hip;
    float ct = cosf(thigh_ang), st = sinf(thigh_ang);
    float ck = cosf(knee_bend), sk = sinf(knee_bend);

    /* Forward-transformed knee pivot in source frame space */
    float ky_rel = an.y_knee - hip_y;
    float knee_fx = hip_x - ky_rel * st;
    float knee_fy = hip_y + ky_rel * ct;

    int dy0 = clampi((int)(an.y_hip + PAD_TOP - 8 + hip_dy - foot_lift), 0, fh - 1);
    int dy1 = fh - 1;
    for (int dy = dy0; dy <= dy1; ++dy) {
        float py_base = (float)(dy - PAD_TOP) - hip_dy + foot_lift;
        for (int dx = 0; dx < fw; ++dx) {
            float px_base = (float)(dx - PAD_X);
            float sx, sy;
            if (py_base > knee_fy) {
                float lx, ly;
                inv_rot(px_base, py_base, knee_fx, knee_fy, ck, sk, lx, ly);
                inv_rot(lx, ly, hip_x, hip_y, ct, st, sx, sy);
            } else {
                inv_rot(px_base, py_base, hip_x, hip_y, ct, st, sx, sy);
            }
            if (sy < an.y_hip - 3.5f || sy > (float)sp->h) continue;
            /* Keep held clubs/rakes extending past the leg silhouette out of the leg layer */
            if (fabsf(sx - an.cx) > an.torso_hw * 1.15f) continue;
            /* 4px soft overlap across x_split prevents gaps during stride crossover */
            float side_mask = 1.0f;
            if (is_left) {
                if (sx > an.x_split + 4.0f) continue;
                if (sx > an.x_split - 1.0f) side_mask = 1.0f - (sx - (an.x_split - 1.0f)) / 5.0f;
            } else {
                if (sx < an.x_split - 4.0f) continue;
                if (sx < an.x_split + 1.0f) side_mask = (sx - (an.x_split - 4.0f)) / 5.0f;
            }
            float hip_mask = clampf((sy - (an.y_hip - 3.5f)) / 5.0f, 0.0f, 1.0f);
            RgbaF col = sample_argb_bilinear(sp, sx, sy);
            col.a *= clampf(side_mask, 0.0f, 1.0f) * hip_mask;
            blend_pixel(dst, fw, fh, dx, dy, col, shade);
        }
    }
}

/* Helper: composite outer arm flank layer pivoted cleanly inside shoulder socket */
static void draw_arm_layer(const SimSprite *sp, const CharAnatomy &an, uint32_t *dst, int fw, int fh,
                           bool is_left, float body_dx, float body_dy, float arm_ang,
                           float extra_shift_x, float extra_shift_y, float shade) {
    float sh_x = is_left ? (an.cx - an.torso_hw * 0.56f) : (an.cx + an.torso_hw * 0.56f);
    float sh_y = an.y_shoulder + 2.0f;
    float ca = cosf(arm_ang), sa = sinf(arm_ang);
    float inner_cut = an.torso_hw * 0.46f;
    float y_arm_end = an.has_wide_prop ? (float)an.y_bot : (an.y_hip + 5.0f);

    for (int dy = 0; dy < fh; ++dy) {
        float py = (float)(dy - PAD_TOP) - body_dy - extra_shift_y;
        for (int dx = 0; dx < fw; ++dx) {
            float px = (float)(dx - PAD_X) - body_dx - extra_shift_x;
            float sx, sy;
            inv_rot(px, py, sh_x, sh_y, ca, sa, sx, sy);
            if (sy < an.y_shoulder - 4.0f || sy > y_arm_end) continue;
            float off_c = sx - an.cx;
            float mask = 0.0f;
            if (is_left) {
                /* Below hip, only pick up pixels belonging to a wide held prop (never grab the left leg) */
                if (sy > an.y_hip + 3.0f && off_c > -an.torso_hw * 1.10f) continue;
                if (off_c > -inner_cut + 2.0f) continue;
                mask = clampf((-inner_cut + 2.0f - off_c) / 4.5f, 0.0f, 1.0f);
            } else {
                if (sy > an.y_hip + 3.0f && off_c < an.torso_hw * 1.10f) continue;
                if (off_c < inner_cut - 2.0f) continue;
                mask = clampf((off_c - (inner_cut - 2.0f)) / 4.5f, 0.0f, 1.0f);
            }
            /* Soft rounded shoulder cap so raised arms stay glued to the torso */
            float top_m = clampf((sy - (an.y_shoulder - 4.0f)) / 5.5f, 0.0f, 1.0f);
            float bot_m = an.has_wide_prop ? 1.0f : clampf(((an.y_hip + 5.0f) - sy) / 4.0f, 0.0f, 1.0f);
            RgbaF col = sample_argb_bilinear(sp, sx, sy);
            col.a *= mask * top_m * bot_m;
            blend_pixel(dst, fw, fh, dx, dy, col, shade);
        }
    }
}

/* Helper: composite upright torso core (excludes outer swinging arms & legs) */
static void draw_torso_core(const SimSprite *sp, const CharAnatomy &an, uint32_t *dst, int fw, int fh,
                            float body_dx, float body_dy, float torso_tilt_ang, float forward_lean_px,
                            bool exclude_left_arm, bool exclude_right_arm) {
    float piv_x = an.cx;
    float piv_y = an.y_hip;
    float ct = cosf(torso_tilt_ang), st = sinf(torso_tilt_ang);
    float inner_cut = an.torso_hw * 0.50f;

    for (int dy = 0; dy < fh; ++dy) {
        float py = (float)(dy - PAD_TOP) - body_dy;
        for (int dx = 0; dx < fw; ++dx) {
            float px = (float)(dx - PAD_X) - body_dx;
            float sx, sy;
            inv_rot(px, py, piv_x, piv_y, ct, st, sx, sy);
            float lean_t = clampf((an.y_hip - sy) / (an.y_hip - an.y_shoulder + 1.0f), 0.0f, 1.0f);
            sx -= forward_lean_px * lean_t;
            if (sy < an.y_neck - 2.0f || sy > an.y_hip + 2.5f) continue;

            float off_c = sx - an.cx;
            float arm_keep = 1.0f;
            if (sy >= an.y_shoulder - 1.0f && sy <= an.y_hip + 3.0f) {
                if (exclude_left_arm && off_c < -inner_cut + 2.0f) {
                    arm_keep = clampf((off_c - (-inner_cut - 2.0f)) / 4.0f, 0.0f, 1.0f);
                } else if (exclude_right_arm && off_c > inner_cut - 2.0f) {
                    arm_keep = clampf(((inner_cut + 2.0f) - off_c) / 4.0f, 0.0f, 1.0f);
                }
            }
            if (arm_keep <= 0.01f) continue;
            float top_m = clampf((sy - (an.y_neck - 2.0f)) / 3.5f, 0.0f, 1.0f);
            float bot_m = clampf(((an.y_hip + 2.5f) - sy) / 4.0f, 0.0f, 1.0f);
            RgbaF col = sample_argb_bilinear(sp, sx, sy);
            col.a *= arm_keep * top_m * bot_m;
            blend_pixel(dst, fw, fh, dx, dy, col, 1.0f);
        }
    }
}

/* Helper: composite stabilized head & hat/visor layer */
static void draw_head_layer(const SimSprite *sp, const CharAnatomy &an, uint32_t *dst, int fw, int fh,
                            float head_dx, float head_dy, float head_ang) {
    float hx = an.cx;
    float hy = an.y_neck;
    float ch = cosf(head_ang), sh = sinf(head_ang);
    int dy1 = clampi((int)(an.y_neck + PAD_TOP + 6 + head_dy), 0, fh - 1);
    for (int dy = 0; dy <= dy1; ++dy) {
        float py = (float)(dy - PAD_TOP) - head_dy;
        for (int dx = 0; dx < fw; ++dx) {
            float px = (float)(dx - PAD_X) - head_dx;
            float sx, sy;
            inv_rot(px, py, hx, hy, ch, sh, sx, sy);
            if (sy < 0.0f || sy > an.y_neck + 3.0f) continue;
            float bot_m = clampf(((an.y_neck + 3.0f) - sy) / 4.0f, 0.0f, 1.0f);
            RgbaF col = sample_argb_bilinear(sp, sx, sy);
            col.a *= bot_m;
            blend_pixel(dst, fw, fh, dx, dy, col, 1.0f);
        }
    }
}

/* Synthesize complete horizontal animation strip (0xAARRGGBB) */
static uint32_t *synthesize_strip_pixels(const SimSprite *sp, int dir4, CharAnimMode mode,
                                         int *out_fw, int *out_fh, int *out_ax, int *out_ay, int *out_nframes) {
    CharAnatomy an = analyze_char_anatomy(sp, dir4);
    int fw = sp->w + PAD_X * 2;
    int fh = sp->h + PAD_TOP + PAD_BOT;
    int ax = sp->anchor_x + PAD_X;
    int ay = sp->anchor_y + PAD_TOP;
    int nframes = (mode == CHAR_ANIM_WALK) ? WALK_FRAMES : QUIRK_FRAMES;

    uint32_t *strip = (uint32_t *)calloc((size_t)(fw * nframes) * (size_t)fh, sizeof(uint32_t));
    uint32_t *frame = (uint32_t *)malloc((size_t)fw * (size_t)fh * sizeof(uint32_t));
    if (!strip || !frame) {
        free(strip);
        free(frame);
        return NULL;
    }

    bool lead_is_right = (an.face_sign >= 0.0f);

    for (int k = 0; k < nframes; ++k) {
        memset(frame, 0, (size_t)fw * (size_t)fh * sizeof(uint32_t));

        if (mode == CHAR_ANIM_WALK) {
            float theta = ((float)k / (float)WALK_FRAMES) * (2.0f * (float)M_PI);
            float pelvis_dy = -cosf(2.0f * theta) * (an.body_h * 0.024f);
            float lean_px = 1.25f * an.face_sign;

            float l_ph = theta;
            float r_ph = theta + (float)M_PI;

            float l_thigh = sinf(l_ph) * 0.34f * an.face_sign;
            float l_knee  = fmaxf(0.0f, cosf(l_ph)) * 0.42f * an.face_sign;
            float l_lift  = fmaxf(0.0f, cosf(l_ph)) * (an.body_h * 0.055f);

            float r_thigh = sinf(r_ph) * 0.34f * an.face_sign;
            float r_knee  = fmaxf(0.0f, cosf(r_ph)) * 0.42f * an.face_sign;
            float r_lift  = fmaxf(0.0f, cosf(r_ph)) * (an.body_h * 0.055f);

            float arm_amp = an.has_wide_prop ? 0.16f : 0.34f;
            float l_arm = sinf(r_ph) * arm_amp * an.face_sign;
            float r_arm = sinf(l_ph) * arm_amp * an.face_sign;

            /* Far/back leg first (subtle depth shade 0.90), then near/front leg (1.00) */
            bool left_in_back = (cosf(l_ph) > cosf(r_ph));
            if (left_in_back) {
                draw_leg_layer(sp, an, frame, fw, fh, true,  pelvis_dy, l_thigh, l_knee, l_lift, 0.90f);
                draw_leg_layer(sp, an, frame, fw, fh, false, pelvis_dy, r_thigh, r_knee, r_lift, 1.00f);
            } else {
                draw_leg_layer(sp, an, frame, fw, fh, false, pelvis_dy, r_thigh, r_knee, r_lift, 0.90f);
                draw_leg_layer(sp, an, frame, fw, fh, true,  pelvis_dy, l_thigh, l_knee, l_lift, 1.00f);
            }

            /* Back arm behind torso */
            if (lead_is_right) {
                draw_arm_layer(sp, an, frame, fw, fh, true,  lean_px * 0.8f, pelvis_dy, l_arm, 0.0f, 0.0f, 0.92f);
            } else {
                draw_arm_layer(sp, an, frame, fw, fh, false, lean_px * 0.8f, pelvis_dy, r_arm, 0.0f, 0.0f, 0.92f);
            }

            draw_torso_core(sp, an, frame, fw, fh, 0.0f, pelvis_dy, 0.0f, lean_px, true, true);
            draw_head_layer(sp, an, frame, fw, fh, lean_px, pelvis_dy * 0.88f, 0.0f);

            /* Lead arm in front of torso */
            if (lead_is_right) {
                draw_arm_layer(sp, an, frame, fw, fh, false, lean_px * 0.8f, pelvis_dy, r_arm, 0.0f, 0.0f, 1.00f);
            } else {
                draw_arm_layer(sp, an, frame, fw, fh, true,  lean_px * 0.8f, pelvis_dy, l_arm, 0.0f, 0.0f, 1.00f);
            }
        } else {
            float u = ((float)k + 0.5f) / (float)nframes;
            float env = sinf(u * (float)M_PI); /* smooth ease-in -> peak -> ease-out */
            float sgn = an.face_sign;

            float head_dx = 0.0f, head_dy = 0.0f, head_ang = 0.0f;
            float torso_dy = 0.0f, torso_tilt = 0.0f;
            float l_arm = 0.0f, r_arm = 0.0f;
            float l_ex = 0.0f, l_ey = 0.0f, r_ex = 0.0f, r_ey = 0.0f;
            float hop_y = 0.0f;

            switch (mode) {
                case CHAR_ANIM_QUIRK_LOOK_AROUND: {
                    float sw = sinf(u * 2.0f * (float)M_PI);
                    head_dx  = sw * 3.8f;
                    head_ang = sw * 0.14f;
                    break;
                }
                case CHAR_ANIM_QUIRK_CHECK_WATCH: {
                    if (lead_is_right) { r_arm = -0.68f * env; r_ex = -0.6f * env; r_ey = -0.8f * env; }
                    else               { l_arm =  0.68f * env; l_ex =  0.6f * env; l_ey = -0.8f * env; }
                    head_ang = 0.14f * env * sgn;
                    head_dy  = 1.4f * env;
                    break;
                }
                case CHAR_ANIM_QUIRK_WIPE_BROW: {
                    float wipe = sinf(u * 4.0f * (float)M_PI) * 1.4f * env;
                    if (lead_is_right) { r_arm = -1.28f * env; r_ex = -1.0f * env + wipe; r_ey = -1.2f * env; }
                    else               { l_arm =  1.28f * env; l_ex =  1.0f * env + wipe; l_ey = -1.2f * env; }
                    head_ang = -0.10f * env * sgn;
                    break;
                }
                case CHAR_ANIM_QUIRK_ADJUST_HAT: {
                    if (lead_is_right) { r_arm = -1.42f * env; r_ex = -0.8f * env; r_ey = -1.4f * env; }
                    else               { l_arm =  1.42f * env; l_ex =  0.8f * env; l_ey = -1.4f * env; }
                    head_ang = ((k == 3 || k == 4) ? 0.12f : 0.04f) * env * sgn;
                    head_dy  = ((k == 3) ? 1.5f : 0.0f);
                    break;
                }
                case CHAR_ANIM_QUIRK_STRETCH_BACK: {
                    torso_tilt = -0.11f * env * sgn;
                    torso_dy   = -2.2f * env;
                    head_dy    = -2.2f * env;
                    head_ang   = -0.09f * env * sgn;
                    l_arm      =  0.44f * env;
                    r_arm      = -0.44f * env;
                    break;
                }
                case CHAR_ANIM_QUIRK_WAVE_OR_HOP: {
                    float wave = sinf(u * 4.0f * (float)M_PI) * 0.24f * env;
                    if (lead_is_right) { r_arm = -1.52f * env + wave; r_ey = -0.8f * env; }
                    else               { l_arm =  1.52f * env + wave; l_ey = -0.8f * env; }
                    hop_y = (k == 2 || k == 3) ? -3.8f : 0.0f;
                    torso_dy = hop_y;
                    head_dy  = hop_y;
                    break;
                }
                default: break;
            }

            /* Legs stay grounded (except mini-hop on wave) */
            draw_leg_layer(sp, an, frame, fw, fh, true,  hop_y * 0.85f, 0.0f, 0.0f, 0.0f, 0.98f);
            draw_leg_layer(sp, an, frame, fw, fh, false, hop_y * 0.85f, 0.0f, 0.0f, 0.0f, 1.00f);
            if (lead_is_right) {
                draw_arm_layer(sp, an, frame, fw, fh, true, 0.0f, torso_dy, l_arm, l_ex, l_ey, 0.96f);
            } else {
                draw_arm_layer(sp, an, frame, fw, fh, false, 0.0f, torso_dy, r_arm, r_ex, r_ey, 0.96f);
            }
            draw_torso_core(sp, an, frame, fw, fh, 0.0f, torso_dy, torso_tilt, 0.0f, true, true);
            draw_head_layer(sp, an, frame, fw, fh, head_dx, head_dy, head_ang);
            if (lead_is_right) {
                draw_arm_layer(sp, an, frame, fw, fh, false, 0.0f, torso_dy, r_arm, r_ex, r_ey, 1.00f);
            } else {
                draw_arm_layer(sp, an, frame, fw, fh, true, 0.0f, torso_dy, l_arm, l_ex, l_ey, 1.00f);
            }

            /* Crisp subtle micro-props for Watch Glint & Sweat Droplets */
            if (mode == CHAR_ANIM_QUIRK_CHECK_WATCH && (k == 2 || k == 3)) {
                int gx = (int)(an.cx + PAD_X + sgn * an.torso_hw * 0.42f);
                int gy = (int)(an.y_shoulder + PAD_TOP + an.body_h * 0.14f);
                draw_dot(frame, fw, fh, gx, gy, 1, 0xFFF2FAFFu);
                draw_dot(frame, fw, fh, gx + 1, gy - 1, 0, 0xFFFFF8C8u);
            } else if (mode == CHAR_ANIM_QUIRK_WIPE_BROW && k >= 3) {
                int ddx = (int)(an.cx + PAD_X + sgn * (an.torso_hw * 0.65f + (float)(k - 2) * 3.5f));
                int ddy = (int)(an.y_top + PAD_TOP + an.body_h * 0.16f + (float)(k - 3) * 3.0f);
                draw_dot(frame, fw, fh, ddx, ddy, 1, 0xE67CE8FFu);
                draw_dot(frame, fw, fh, ddx + (int)(sgn * 4.0f), ddy + 3, 1, 0xC85AD8FFu);
            }
        }

        /* Blit frame into horizontal strip */
        for (int y = 0; y < fh; ++y) {
            memcpy(strip + (size_t)y * (size_t)(fw * nframes) + (size_t)(k * fw),
                   frame + (size_t)y * (size_t)fw,
                   (size_t)fw * sizeof(uint32_t));
        }
    }

    free(frame);
    if (out_fw) *out_fw = fw;
    if (out_fh) *out_fh = fh;
    if (out_ax) *out_ax = ax;
    if (out_ay) *out_ay = ay;
    if (out_nframes) *out_nframes = nframes;
    return strip;
}

/* ========================================================================= */
/* BOUNDED LRU STRIP CACHE (SDL_TEXTURE + RAW ARGB32 PIXELS FOR GLSL 3D)     */
/* ========================================================================= */
struct StripCacheEntry {
    bool         used;
    SimSpriteId  sid;
    int          dir4;
    CharAnimMode mode;
    int          fw, fh, ax, ay, nframes;
    uint32_t     last_use;
    uint32_t    *argb32;
    SDL_Texture *sdl_tex;
};

static StripCacheEntry s_cache[MAX_STRIP_CACHE];
static SDL_Renderer   *s_cache_ren = NULL;
static uint32_t        s_cache_clk = 1;

static void clear_entry(StripCacheEntry &e) {
    if (e.sdl_tex) { SDL_DestroyTexture(e.sdl_tex); e.sdl_tex = NULL; }
    free(e.argb32);
    e.argb32 = NULL;
    e.used = false;
}

static StripCacheEntry *find_or_build_entry(SimSpriteId sid, int dir4, CharAnimMode mode) {
    if (sid < 0 || sid >= SIM_SPR_COUNT || mode <= CHAR_ANIM_IDLE || mode >= CHAR_ANIM_KIND_COUNT) {
        return NULL;
    }
    int d = dir4 & 3;
    int lru_idx = 0;
    uint32_t lru_clk = 0xFFFFFFFFu;
    for (int i = 0; i < MAX_STRIP_CACHE; ++i) {
        StripCacheEntry &e = s_cache[i];
        if (e.used && e.sid == sid && e.dir4 == d && e.mode == mode) {
            e.last_use = ++s_cache_clk;
            return &e;
        }
        if (!e.used) {
            lru_idx = i;
            lru_clk = 0;
        } else if (lru_clk != 0 && e.last_use < lru_clk) {
            lru_clk = e.last_use;
            lru_idx = i;
        }
    }

    const SimSprite *sp = sim_get_sprite_dir(sid, d);
    if (!sp || !sp->argb32 || sp->w <= 0 || sp->h <= 0) return NULL;

    int fw = 0, fh = 0, ax = 0, ay = 0, nf = 0;
    uint32_t *pix = synthesize_strip_pixels(sp, d, mode, &fw, &fh, &ax, &ay, &nf);
    if (!pix) return NULL;

    StripCacheEntry &slot = s_cache[lru_idx];
    clear_entry(slot);
    slot.used = true;
    slot.sid = sid;
    slot.dir4 = d;
    slot.mode = mode;
    slot.fw = fw; slot.fh = fh;
    slot.ax = ax; slot.ay = ay;
    slot.nframes = nf;
    slot.last_use = ++s_cache_clk;
    slot.argb32 = pix;
    slot.sdl_tex = NULL;
    return &slot;
}

} /* anonymous namespace */

extern "C" void char_anim_shutdown(void) {
    for (int i = 0; i < MAX_STRIP_CACHE; ++i) {
        clear_entry(s_cache[i]);
    }
    s_cache_ren = NULL;
}

extern "C" void char_anim_reset_entities(void) {
    memset(s_ents, 0, sizeof(s_ents));
}

extern "C" CharAnimPose char_anim_update_entity(CharAnimEntityKind kind, int entity_idx,
                                                uint32_t tick, float world_x, float world_y,
                                                bool is_walking_state, bool allow_quirks) {
    CharAnimPose idle_pose = { CHAR_ANIM_IDLE, 0, 1.0f, 0.0f };
    if (kind < 0 || kind >= CHAR_ENT_KIND_COUNT) return idle_pose;
    int idx = clampi(entity_idx, 0, MAX_ENT_PER_KIND - 1);
    EntityState &es = s_ents[kind][idx];

    if (!es.init) {
        es.init = true;
        es.last_tick = tick;
        es.prev_wx = world_x;
        es.prev_wy = world_y;
        es.rng = 0xA3C59AC3u ^ ((uint32_t)(kind + 1) * 2654435761u) ^ ((uint32_t)(idx + 1) * 2246822519u);
        es.walk_phase = (float)(xorshift32(es.rng) & 1023u) / 1024.0f;
        /* Staggered initial cooldown so characters never quirk simultaneously */
        es.quirk_cooldown = 180 + (int32_t)(xorshift32(es.rng) % 620u);
        es.active_quirk = CHAR_ANIM_IDLE;
        es.last_pose = idle_pose;
        return is_walking_state ? CharAnimPose{ CHAR_ANIM_WALK, (int)(es.walk_phase * WALK_FRAMES) % WALK_FRAMES, 1.0f, 0.0f } : idle_pose;
    }

    if (tick == es.last_tick) {
        return es.last_pose;
    }
    es.last_tick = tick;

    float dx = world_x - es.prev_wx;
    float dy = world_y - es.prev_wy;
    es.prev_wx = world_x;
    es.prev_wy = world_y;
    float dist = sqrtf(dx * dx + dy * dy);
    if (dist > 2.5f) dist = 0.0f; /* ignore teleports / hole transitions */

    bool walking = is_walking_state || (dist > 0.008f);

    /* Advance walk phase proportional to real ground movement (zero ice-skating!) */
    if (walking) {
        float adv = dist * 2.35f;
        if (is_walking_state && adv < 0.016f) adv = 0.016f;
        if (adv > 0.085f) adv = 0.085f;
        es.walk_phase = fmodf(es.walk_phase + adv, 1.0f);
    }

    /* Update independent random human quirk scheduler */
    if (allow_quirks) {
        if (es.active_quirk != CHAR_ANIM_IDLE) {
            es.quirk_elapsed++;
            if (es.quirk_elapsed >= es.quirk_duration) {
                es.active_quirk = CHAR_ANIM_IDLE;
                es.quirk_cooldown = 360 + (int32_t)(xorshift32(es.rng) % 600u); /* 6..16 sec */
            }
        } else if (--es.quirk_cooldown <= 0) {
            uint32_t r = xorshift32(es.rng);
            if (walking) {
                static const CharAnimMode walk_quirks[4] = {
                    CHAR_ANIM_QUIRK_LOOK_AROUND,
                    CHAR_ANIM_QUIRK_WIPE_BROW,
                    CHAR_ANIM_QUIRK_ADJUST_HAT,
                    CHAR_ANIM_QUIRK_WAVE_OR_HOP
                };
                es.active_quirk = walk_quirks[r & 3u];
            } else {
                es.active_quirk = (CharAnimMode)(CHAR_ANIM_QUIRK_LOOK_AROUND + (r % 6u));
            }
            es.quirk_elapsed = 0;
            es.quirk_duration = 78 + (int32_t)((r >> 8) % 60u); /* 1.3..2.3 sec */
        }
    } else {
        es.active_quirk = CHAR_ANIM_IDLE;
    }

    CharAnimPose pose;
    if (es.active_quirk != CHAR_ANIM_IDLE) {
        int f = (es.quirk_elapsed * QUIRK_FRAMES) / (es.quirk_duration > 0 ? es.quirk_duration : 1);
        pose.mode = es.active_quirk;
        pose.frame_idx = clampi(f, 0, QUIRK_FRAMES - 1);
        pose.shadow_scale = (es.active_quirk == CHAR_ANIM_QUIRK_WAVE_OR_HOP && (pose.frame_idx == 2 || pose.frame_idx == 3)) ? 0.88f : 1.0f;
        pose.foot_lift_px = 0.0f;
    } else if (walking) {
        int f = (int)(es.walk_phase * (float)WALK_FRAMES) % WALK_FRAMES;
        float th = es.walk_phase * 2.0f * (float)M_PI;
        pose.mode = CHAR_ANIM_WALK;
        pose.frame_idx = clampi(f, 0, WALK_FRAMES - 1);
        pose.shadow_scale = 1.0f + 0.13f * fabsf(sinf(th));
        pose.foot_lift_px = 0.0f;
    } else {
        pose = idle_pose;
    }
    es.last_pose = pose;
    return pose;
}

extern "C" SDL_Texture *char_anim_get_sdl_strip(SDL_Renderer *renderer, SimSpriteId sid, int dir4,
                                                CharAnimMode mode,
                                                int *out_frame_w, int *out_frame_h,
                                                int *out_ax, int *out_ay, int *out_num_frames) {
    if (!renderer) return NULL;
    if (s_cache_ren != renderer) {
        for (int i = 0; i < MAX_STRIP_CACHE; ++i) {
            if (s_cache[i].sdl_tex) {
                SDL_DestroyTexture(s_cache[i].sdl_tex);
                s_cache[i].sdl_tex = NULL;
            }
        }
        s_cache_ren = renderer;
    }

    StripCacheEntry *e = find_or_build_entry(sid, dir4, mode);
    if (!e || !e->argb32) return NULL;

    if (!e->sdl_tex) {
        int tw = e->fw * e->nframes;
        e->sdl_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, tw, e->fh);
        if (e->sdl_tex) {
            SDL_SetTextureBlendMode(e->sdl_tex, SDL_BLENDMODE_BLEND);
            SDL_UpdateTexture(e->sdl_tex, NULL, e->argb32, tw * 4);
        }
    }
    if (out_frame_w)    *out_frame_w    = e->fw;
    if (out_frame_h)    *out_frame_h    = e->fh;
    if (out_ax)         *out_ax         = e->ax;
    if (out_ay)         *out_ay         = e->ay;
    if (out_num_frames) *out_num_frames = e->nframes;
    return e->sdl_tex;
}

extern "C" const uint32_t *char_anim_get_pixels_strip(SimSpriteId sid, int dir4, CharAnimMode mode,
                                                      int *out_frame_w, int *out_frame_h,
                                                      int *out_ax, int *out_ay, int *out_num_frames) {
    StripCacheEntry *e = find_or_build_entry(sid, dir4, mode);
    if (!e || !e->argb32) return NULL;
    if (out_frame_w)    *out_frame_w    = e->fw;
    if (out_frame_h)    *out_frame_h    = e->fh;
    if (out_ax)         *out_ax         = e->ax;
    if (out_ay)         *out_ay         = e->ay;
    if (out_num_frames) *out_num_frames = e->nframes;
    return e->argb32;
}
