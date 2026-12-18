#include "golf_render.h"
#include "font8x8.h"
#include "sim_sprites.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifndef COLOR_ARGB
#define COLOR_ARGB(a, r, g, b) (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define COLOR_RGB(r, g, b)     COLOR_ARGB(255, r, g, b)
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/* Procedural Sprite Buffers */
static uint32_t s_tile_rough[4][TILE_W * TILE_H];
static uint32_t s_tile_fairway[16][TILE_W * TILE_H];
static uint32_t s_tile_green[16][TILE_W * TILE_H];
static uint32_t s_tile_sand[16][TILE_W * TILE_H];
static uint32_t s_tile_water[4][TILE_W * TILE_H];
static uint32_t s_tile_cartpath[16][TILE_W * TILE_H];
static uint32_t s_tile_bridge[4][TILE_W * TILE_H];
static uint32_t s_tile_tee[TILE_W * TILE_H];

/* Cliff Strata Textures (up to 6 levels * 12px = 72px) */
static uint32_t s_cliff_sw[64 * 72];
static uint32_t s_cliff_se[64 * 72];

/* Dynamic Scenery Sprites (Mid-2000s High Detail) */
#define SPRITE_PINE_W 44
#define SPRITE_PINE_H 64
static uint32_t s_sprite_pine[SPRITE_PINE_W * SPRITE_PINE_H];

#define SPRITE_OAK_W  52
#define SPRITE_OAK_H  60
static uint32_t s_sprite_oak[SPRITE_OAK_W * SPRITE_OAK_H];

#define SPRITE_PALM_W 46
#define SPRITE_PALM_H 62
static uint32_t s_sprite_palm[SPRITE_PALM_W * SPRITE_PALM_H];

#define SPRITE_FLOWERING_W 48
#define SPRITE_FLOWERING_H 58
static uint32_t s_sprite_flowering[SPRITE_FLOWERING_W * SPRITE_FLOWERING_H];

#define SPRITE_BUSH_W 32
#define SPRITE_BUSH_H 24
static uint32_t s_sprite_bush[SPRITE_BUSH_W * SPRITE_BUSH_H];

#define SPRITE_FLOWERS_W 34
#define SPRITE_FLOWERS_H 20
static uint32_t s_sprite_flowers[SPRITE_FLOWERS_W * SPRITE_FLOWERS_H];

#define SPRITE_ROCK_W 36
#define SPRITE_ROCK_H 26
static uint32_t s_sprite_rock[SPRITE_ROCK_W * SPRITE_ROCK_H];

#define SPRITE_BENCH_W 34
#define SPRITE_BENCH_H 22
static uint32_t s_sprite_bench[SPRITE_BENCH_W * SPRITE_BENCH_H];

#define SPRITE_CART_W 44
#define SPRITE_CART_H 36
static uint32_t s_sprite_cart[SPRITE_CART_W * SPRITE_CART_H];

#define SPRITE_BEV_CART_W 46
#define SPRITE_BEV_CART_H 38
static uint32_t s_sprite_bev_cart[SPRITE_BEV_CART_W * SPRITE_BEV_CART_H];

#define SPRITE_FLAG_W 20
#define SPRITE_FLAG_H 46
static uint32_t s_sprite_flag[4][SPRITE_FLAG_W * SPRITE_FLAG_H];

/* Characters & People */
#define SPRITE_GOLFER_W 28
#define SPRITE_GOLFER_H 38
static uint32_t s_sprite_golfer[SPRITE_GOLFER_W * SPRITE_GOLFER_H];
static uint32_t s_sprite_golfer_walk[6][SPRITE_GOLFER_W * SPRITE_GOLFER_H];
static uint32_t s_sprite_golfer_jump[SPRITE_GOLFER_W * SPRITE_GOLFER_H];
static uint32_t s_sprite_golfer_drink[SPRITE_GOLFER_W * SPRITE_GOLFER_H];

#define SPRITE_CADDY_W 28
#define SPRITE_CADDY_H 38
static uint32_t s_sprite_caddy[SPRITE_CADDY_W * SPRITE_CADDY_H];
static uint32_t s_sprite_caddy_walk[6][SPRITE_CADDY_W * SPRITE_CADDY_H];
static uint32_t s_sprite_caddy_celebrate[SPRITE_CADDY_W * SPRITE_CADDY_H];

#define SPRITE_SPEC_W 20
#define SPRITE_SPEC_H 30
static uint32_t s_sprite_spec[5][4][SPRITE_SPEC_W * SPRITE_SPEC_H]; /* [attire][anim] */

/* Gopher & Gopher Hole (Caddyshack Style) */
#define SPRITE_GOPHER_HOLE_W 28
#define SPRITE_GOPHER_HOLE_H 18
static uint32_t s_sprite_gopher_hole[SPRITE_GOPHER_HOLE_W * SPRITE_GOPHER_HOLE_H];

#define SPRITE_GOPHER_W 26
#define SPRITE_GOPHER_H 28
static uint32_t s_sprite_gopher[4][SPRITE_GOPHER_W * SPRITE_GOPHER_H]; /* [anim_frame] */

/* Carl Spackler Greenskeeper & TNT Blasting Plunger */
#define SPRITE_CARL_W 32
#define SPRITE_CARL_H 40
static uint32_t s_sprite_carl_walk[4][SPRITE_CARL_W * SPRITE_CARL_H];
static uint32_t s_sprite_carl_plant[2][SPRITE_CARL_W * SPRITE_CARL_H];
static uint32_t s_sprite_carl_plunge[2][SPRITE_CARL_W * SPRITE_CARL_H];
static uint32_t s_sprite_carl_hose[2][SPRITE_CARL_W * SPRITE_CARL_H];
static uint32_t s_sprite_carl_celebrate[2][SPRITE_CARL_W * SPRITE_CARL_H];

#define SPRITE_TNT_BOX_W 16
#define SPRITE_TNT_BOX_H 18
static uint32_t s_sprite_tnt_box[2][SPRITE_TNT_BOX_W * SPRITE_TNT_BOX_H];

/* Fast integer hash for procedural micro-texture & noise */
static inline uint32_t fast_hash2d(int32_t x, int32_t y) {
    uint32_t h = (uint32_t)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Fast PRNG for procedural textures */
static uint32_t s_tex_rand = 987654321;
static uint32_t trand(void) {
    s_tex_rand = s_tex_rand * 1664525 + 1013904223;
    return (s_tex_rand >> 16) & 0x7FFF;
}

/* Helper: Check if (px, py) is inside 64x32 diamond */
static inline bool is_in_diamond(int px, int py, int *dist_from_edge) {
    int min_x, max_x;
    if (py < 16) {
        min_x = 31 - (py * 2);
        max_x = 32 + (py * 2);
    } else {
        int r = 31 - py;
        min_x = 31 - (r * 2);
        max_x = 32 + (r * 2);
    }
    
    if (px >= min_x && px <= max_x) {
        if (dist_from_edge) {
            int d1 = px - min_x;
            int d2 = max_x - px;
            *dist_from_edge = (d1 < d2) ? d1 : d2;
        }
        return true;
    }
    return false;
}

/* Color blend helper */
static inline uint32_t blend_color(uint32_t c1, uint32_t c2, int t256) {
    if (t256 <= 0) return c1;
    if (t256 >= 256) return c2;
    int r1 = (c1 >> 16) & 0xFF, g1 = (c1 >> 8) & 0xFF, b1 = c1 & 0xFF;
    int r2 = (c2 >> 16) & 0xFF, g2 = (c2 >> 8) & 0xFF, b2 = c2 & 0xFF;
    int r = r1 + (((r2 - r1) * t256) >> 8);
    int g = g1 + (((g2 - g1) * t256) >> 8);
    int b = b1 + (((b2 - b1) * t256) >> 8);
    return COLOR_RGB(r, g, b);
}

static inline uint32_t shade_color(uint32_t c, float factor) {
    int r = (int)(((c >> 16) & 0xFF) * factor);
    int g = (int)(((c >> 8) & 0xFF) * factor);
    int b = (int)((c & 0xFF) * factor);
    if (r > 255) r = 255; if (r < 0) r = 0;
    if (g > 255) g = 255; if (g < 0) g = 0;
    if (b > 255) b = 255; if (b < 0) b = 0;
    return COLOR_RGB(r, g, b);
}

/* Alpha blend pixel over target */
static inline uint32_t alpha_blend_pixel(uint32_t dst, uint32_t src, uint8_t alpha) {
    int r_d = (dst >> 16) & 0xFF, g_d = (dst >> 8) & 0xFF, b_d = dst & 0xFF;
    int r_s = (src >> 16) & 0xFF, g_s = (src >> 8) & 0xFF, b_s = src & 0xFF;
    int a = alpha;
    int r = (r_s * a + r_d * (255 - a)) / 255;
    int g = (g_s * a + g_d * (255 - a)) / 255;
    int b = (b_s * a + b_d * (255 - a)) / 255;
    return COLOR_RGB(r, g, b);
}

/* Draw a soft elliptical drop shadow on the terrain */
static void draw_drop_shadow(RenderContext *rc, int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint8_t max_alpha) {
    int x0 = cx - rx;
    int x1 = cx + rx;
    int y0 = cy - ry;
    int y1 = cy + ry;
    if (x0 < 0) x0 = 0; if (x1 >= rc->width) x1 = rc->width - 1;
    if (y0 < 0) y0 = 0; if (y1 >= rc->height) y1 = rc->height - 1;
    
    int rx2 = rx * rx;
    int ry2 = ry * ry;
    if (rx2 <= 0 || ry2 <= 0) return;
    
    for (int y = y0; y <= y1; ++y) {
        int dy = y - cy;
        int dy2 = dy * dy * rx2;
        for (int x = x0; x <= x1; ++x) {
            int dx = x - cx;
            int dist2 = dx * dx * ry2 + dy2;
            if (dist2 <= rx2 * ry2) {
                int factor = 255 - (dist2 * 255) / (rx2 * ry2);
                int a = (max_alpha * factor) / 255;
                if (a > 0) {
                    int idx = y * rc->width + x;
                    rc->framebuffer[idx] = alpha_blend_pixel(rc->framebuffer[idx], COLOR_RGB(12, 18, 14), (uint8_t)a);
                }
            }
        }
    }
}

/* Procedural Texture Generation for Duffer-Pro (Mid-2000s Quality) */
static void generate_procedural_graphics_themed(CourseTheme theme) {
    s_tex_rand = 54321;
    
    /* 1. Rough Grass with Multi-Tone Tufting */
    for (int v = 0; v < 4; ++v) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                if (!is_in_diamond(px, py, NULL)) {
                    s_tile_rough[v][idx] = 0;
                    continue;
                }
                int noise = (trand() % 14) - 7;
                int tuft = ((px * 7 + py * 13 + v * 19) % 11 == 0) ? 14 : 0;
                int r, g, b;
                if (theme == THEME_LA_PLAYA) {
                    /* Desert Beige */
                    r = 230 + noise - tuft / 3;
                    g = 215 + noise * 2 / 3;
                    b = 178 + noise / 2;
                } else if (theme == THEME_VALKENVANIA) {
                    /* Transylvania Purple-Grey */
                    r = 68 + noise;
                    g = 58 + noise / 2;
                    b = 82 + noise;
                } else {
                    /* Bushwood Green */
                    r = 52 + noise - (tuft / 2);
                    g = 108 + noise * 2 + tuft;
                    b = 38 + noise / 2;
                }
                if (r < 0) r = 0; if (r > 255) r = 255;
                if (g < 0) g = 0; if (g > 255) g = 255;
                if (b < 0) b = 0; if (b > 255) b = 255;
                s_tile_rough[v][idx] = COLOR_RGB(r, g, b);
            }
        }
    }
    
    /* 2. Championship Fairway with Alternating Mower Stripes & Velvet Sheen */
    for (int m = 0; m < 16; ++m) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                int dist_edge = 0;
                if (!is_in_diamond(px, py, &dist_edge)) {
                    s_tile_fairway[m][idx] = 0;
                    continue;
                }
                int stripe = ((px + py * 2) / 6) & 1;
                int noise = (trand() % 8) - 4;
                int r, g, b;
                if (theme == THEME_LA_PLAYA) {
                    /* Darker beige than background desert rough */
                    r = stripe ? (198 + noise) : (180 + noise);
                    g = stripe ? (174 + noise) : (158 + noise);
                    b = stripe ? (132 + noise) : (120 + noise);
                } else if (theme == THEME_VALKENVANIA) {
                    /* Deep twilight violet grass */
                    r = stripe ? (92 + noise) : (78 + noise);
                    g = stripe ? (72 + noise) : (62 + noise);
                    b = stripe ? (128 + noise) : (112 + noise);
                } else {
                    /* Bushwood Emerald */
                    r = stripe ? (102 + noise) : (84 + noise);
                    g = stripe ? (186 + noise * 2) : (158 + noise * 2);
                    b = stripe ? (46 + noise) : (38 + noise);
                }
                if (r < 0) r = 0; if (r > 255) r = 255;
                if (g < 0) g = 0; if (g > 255) g = 255;
                if (b < 0) b = 0; if (b > 255) b = 255;
                uint32_t fw_col = COLOR_RGB(r, g, b);
                
                if (dist_edge < 6) {
                    bool edge_rough = false;
                    if (py < 16 && px < 32 && !(m & MASK_NW)) edge_rough = true;
                    if (py < 16 && px >= 32 && !(m & MASK_NE)) edge_rough = true;
                    if (py >= 16 && px >= 32 && !(m & MASK_SE)) edge_rough = true;
                    if (py >= 16 && px < 32 && !(m & MASK_SW)) edge_rough = true;
                    if (edge_rough) {
                        int t256 = (dist_edge * 256) / 6;
                        fw_col = blend_color(s_tile_rough[0][idx], fw_col, t256);
                    }
                }
                s_tile_fairway[m][idx] = fw_col;
            }
        }
    }
    
    /* 3. Putting Green (Smooth Bentgrass) */
    for (int m = 0; m < 16; ++m) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                int dist_edge = 0;
                if (!is_in_diamond(px, py, &dist_edge)) {
                    s_tile_green[m][idx] = 0;
                    continue;
                }
                int grain = ((px * 3 + py * 7) & 3) - 1;
                uint32_t gr_col;
                if (theme == THEME_VALKENVANIA) {
                    gr_col = COLOR_RGB(48 + grain, 148 + grain * 2, 92 + grain);
                } else {
                    /* Green and tees are green on Bushwood and La Playa */
                    gr_col = COLOR_RGB(110 + grain, 216 + grain * 2, 66 + grain);
                }
                if (dist_edge < 6) {
                    bool edge_rough = false;
                    if (py < 16 && px < 32 && !(m & MASK_NW)) edge_rough = true;
                    if (py < 16 && px >= 32 && !(m & MASK_NE)) edge_rough = true;
                    if (py >= 16 && px >= 32 && !(m & MASK_SE)) edge_rough = true;
                    if (py >= 16 && px < 32 && !(m & MASK_SW)) edge_rough = true;
                    if (edge_rough) {
                        int t256 = (dist_edge * 256) / 6;
                        gr_col = blend_color(s_tile_rough[1][idx], gr_col, t256);
                    }
                }
                s_tile_green[m][idx] = gr_col;
            }
        }
    }
    
    /* 4. Sand Bunkers */
    for (int m = 0; m < 16; ++m) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                int dist_edge = 0;
                if (!is_in_diamond(px, py, &dist_edge)) {
                    s_tile_sand[m][idx] = 0;
                    continue;
                }
                int wave = (int)(sinf((float)px * 0.45f) * 4.0f);
                int noise = (trand() % 8) - 4;
                uint32_t sand_col;
                if (theme == THEME_LA_PLAYA) {
                    sand_col = COLOR_RGB(246 + noise, 240 + noise, 222 + wave / 2);
                } else if (theme == THEME_VALKENVANIA) {
                    sand_col = COLOR_RGB(125 + noise, 118 + noise, 134 + wave / 2);
                } else {
                    sand_col = COLOR_RGB(232 + wave + noise, 214 + wave + noise, 152 + wave / 2);
                }
                if (dist_edge < 5) {
                    int t256 = (dist_edge * 256) / 5;
                    sand_col = blend_color(COLOR_RGB(110, 95, 60), sand_col, t256);
                }
                s_tile_sand[m][idx] = sand_col;
            }
        }
    }
    
    /* 5. Animated Water */
    for (int v = 0; v < 4; ++v) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                int dist_edge = 0;
                if (!is_in_diamond(px, py, &dist_edge)) {
                    s_tile_water[v][idx] = 0;
                    continue;
                }
                float wave = sinf((float)px * 0.22f + (float)v * 1.57f) * 6.0f +
                             cosf((float)py * 0.35f - (float)v * 1.57f) * 4.0f;
                int r, g, b;
                if (theme == THEME_LA_PLAYA) {
                    /* Creek with foaming rapids! */
                    int creek_mid = 16 + (int)(sinf((float)px * 0.25f + (float)v) * 3.0f);
                    int d_mid = abs(py - creek_mid);
                    if (d_mid <= 3) {
                        r = 240; g = 248; b = 255; /* White foam rapids */
                    } else if (d_mid <= 6) {
                        r = 180 + (int)wave * 2; g = 225 + (int)wave; b = 245;
                    } else {
                        r = 48 + (int)wave; g = 145 + (int)(wave * 1.5f); b = 175 + (int)(wave * 2.0f);
                    }
                } else if (theme == THEME_VALKENVANIA) {
                    /* Very dark abyssal blue, still blue */
                    r = 14 + (int)(wave * 0.5f);
                    g = 26 + (int)(wave * 0.8f);
                    b = 64 + (int)(wave * 1.2f);
                    if (dist_edge < 4) { r += 6; g += 10; b += 18; }
                } else {
                    /* Bushwood Sapphire Blue */
                    r = 36 + (int)wave;
                    g = 120 + (int)(wave * 1.5f);
                    b = 196 + (int)(wave * 2.0f);
                    if (dist_edge < 6) {
                        r += (6 - dist_edge) * 6;
                        g += (6 - dist_edge) * 10;
                        b += (6 - dist_edge) * 4;
                    }
                    if ((px * 13 + py * 17 + v * 31) % 43 == 0) {
                        r = 230; g = 245; b = 255;
                    }
                }
                if (r > 255) r = 255; if (r < 0) r = 0;
                if (g > 255) g = 255; if (g < 0) g = 0;
                if (b > 255) b = 255; if (b < 0) b = 0;
                s_tile_water[v][idx] = COLOR_RGB(r, g, b);
            }
        }
    }
    
    /* 6. Cart Path */
    for (int m = 0; m < 16; ++m) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                int dist_edge = 0;
                if (!is_in_diamond(px, py, &dist_edge)) {
                    s_tile_cartpath[m][idx] = 0;
                    continue;
                }
                int noise = (trand() % 10) - 5;
                int r, g, b;
                if (theme == THEME_LA_PLAYA) {
                    r = 205 + noise; g = 188 + noise; b = 155 + noise;
                } else if (theme == THEME_VALKENVANIA) {
                    r = 75 + noise; g = 70 + noise; b = 80 + noise;
                } else {
                    r = 165 + noise; g = 162 + noise; b = 158 + noise;
                }
                uint32_t col = COLOR_RGB(r, g, b);
                if (dist_edge < 4) {
                    col = blend_color(COLOR_RGB(110, 105, 95), col, (dist_edge * 256) / 4);
                }
                s_tile_cartpath[m][idx] = col;
            }
        }
    }
    
    /* 7. Wooden Bridge */
    for (int v = 0; v < 4; ++v) {
        for (int py = 0; py < TILE_H; ++py) {
            for (int px = 0; px < TILE_W; ++px) {
                int idx = py * TILE_W + px;
                if (!is_in_diamond(px, py, NULL)) {
                    s_tile_bridge[v][idx] = 0;
                    continue;
                }
                int plank_idx = (py / 3) % 2;
                int r = plank_idx ? 142 : 128;
                int g = plank_idx ? 94 : 84;
                int b = plank_idx ? 56 : 48;
                if ((py % 3) == 0) { r -= 35; g -= 28; b -= 20; }
                if (px <= 4 || px >= TILE_W - 5) {
                    r += 30; g += 20; b += 14;
                    if ((py % 6) == 2 && (px == 2 || px == TILE_W - 3)) {
                        r = 230; g = 195; b = 50;
                    }
                }
                s_tile_bridge[v][idx] = COLOR_RGB(r, g, b);
            }
        }
    }
    
    /* 8. Tee Box */
    for (int py = 0; py < TILE_H; ++py) {
        for (int px = 0; px < TILE_W; ++px) {
            int idx = py * TILE_W + px;
            if (!is_in_diamond(px, py, NULL)) {
                s_tile_tee[idx] = 0;
                continue;
            }
            int dither = ((px ^ py) & 1) ? 3 : -3;
            if (theme == THEME_VALKENVANIA) {
                s_tile_tee[idx] = COLOR_RGB(52 + dither, 120 + dither, 88);
            } else {
                s_tile_tee[idx] = COLOR_RGB(94 + dither, 172 + dither, 46);
            }
        }
    }
    
    /* 9. Stratified Cliff Skirts */
    for (int y = 0; y < 72; ++y) {
        for (int x = 0; x < 64; ++x) {
            int idx = y * 64 + x;
            int layer = (y / 6) % 4;
            int r_sw, g_sw, b_sw;
            if (theme == THEME_LA_PLAYA) {
                if (layer == 0) { r_sw = 195; g_sw = 125; b_sw = 82; }
                else if (layer == 1) { r_sw = 175; g_sw = 105; b_sw = 68; }
                else if (layer == 2) { r_sw = 210; g_sw = 140; b_sw = 95; }
                else { r_sw = 155; g_sw = 90; b_sw = 56; }
            } else if (theme == THEME_VALKENVANIA) {
                if (layer == 0) { r_sw = 52; g_sw = 46; b_sw = 60; }
                else if (layer == 1) { r_sw = 42; g_sw = 36; b_sw = 50; }
                else if (layer == 2) { r_sw = 58; g_sw = 52; b_sw = 66; }
                else { r_sw = 36; g_sw = 32; b_sw = 44; }
            } else {
                if (layer == 0) { r_sw = 112; g_sw = 104; b_sw = 88; }
                else if (layer == 1) { r_sw = 90; g_sw = 98; b_sw = 110; }
                else if (layer == 2) { r_sw = 126; g_sw = 120; b_sw = 100; }
                else { r_sw = 75; g_sw = 78; b_sw = 82; }
            }
            int noise = (trand() % 12) - 6;
            r_sw += noise; g_sw += noise; b_sw += noise;
            if ((x * 19 + y * 7) % 29 == 0) {
                r_sw -= 25; g_sw -= 25; b_sw -= 25;
            }
            if (y < 4) { r_sw -= 25; g_sw += 28; b_sw -= 20; }
            s_cliff_sw[idx] = COLOR_RGB(r_sw, g_sw, b_sw);
            s_cliff_se[idx] = COLOR_RGB((r_sw * 66) / 100, (g_sw * 66) / 100, (b_sw * 72) / 100);
        }
    }
}

static void generate_procedural_graphics(void) {
    generate_procedural_graphics_themed(THEME_BUSHWOOD);
    
    /* 10. Scots Pine Sprite (44x64, Volumetric Layered Boughs) */
    memset(s_sprite_pine, 0, sizeof(s_sprite_pine));
    for (int y = 0; y < SPRITE_PINE_H; ++y) {
        for (int x = 0; x < SPRITE_PINE_W; ++x) {
            int idx = y * SPRITE_PINE_W + x;
            int cx = SPRITE_PINE_W / 2;
            /* Trunk */
            if (y >= 44 && abs(x - cx) <= 2) {
                int bark = ((x ^ y) & 1) ? 10 : -10;
                s_sprite_pine[idx] = COLOR_RGB(96 + bark, 66 + bark, 44);
                continue;
            }
            /* 4 Tiers of Pyramidal Pine Needles */
            for (int t = 0; t < 4; ++t) {
                int ty = 4 + t * 11;
                int th = 18;
                if (y >= ty && y < ty + th) {
                    int rel_y = y - ty;
                    int max_w = 4 + rel_y * (t + 1);
                    if (max_w > 19) max_w = 19;
                    if (abs(x - cx) <= max_w) {
                        int highlight = (rel_y < 4 && x < cx) ? 25 : ((rel_y > 10) ? -25 : 0);
                        int r = 32 + highlight;
                        int g = 86 + highlight * 2;
                        int b = 38 + highlight / 2;
                        s_sprite_pine[idx] = COLOR_RGB(r, g, b);
                    }
                }
            }
        }
    }
    
    /* 11. English Oak Sprite (52x60, Lush Deciduous Canopy) */
    memset(s_sprite_oak, 0, sizeof(s_sprite_oak));
    for (int y = 0; y < SPRITE_OAK_H; ++y) {
        for (int x = 0; x < SPRITE_OAK_W; ++x) {
            int idx = y * SPRITE_OAK_W + x;
            int cx = SPRITE_OAK_W / 2;
            /* Trunk and Inner Branches */
            if (y >= 40 && abs(x - cx) <= 3) {
                int bark = (x % 2 == 0) ? 8 : -8;
                s_sprite_oak[idx] = COLOR_RGB(86 + bark, 56 + bark, 34);
                continue;
            }
            /* Volumetric Leaf Clusters (Circle centers) */
            int clusters[5][3] = {
                { cx, 16, 15 },
                { cx - 12, 24, 13 },
                { cx + 12, 23, 14 },
                { cx - 6, 32, 14 },
                { cx + 7, 33, 14 }
            };
            for (int c = 0; c < 5; ++c) {
                int dx = x - clusters[c][0];
                int dy = y - clusters[c][1];
                int rad = clusters[c][2];
                if (dx * dx + dy * dy <= rad * rad) {
                    int light = (dy < -2 && dx < 2) ? 28 : ((dy > 5) ? -22 : 0);
                    int noise = (trand() % 10) - 5;
                    int r = 58 + light + noise;
                    int g = 132 + light * 2 + noise;
                    int b = 44 + light / 2;
                    s_sprite_oak[idx] = COLOR_RGB(r, g, b);
                }
            }
        }
    }
    
    /* 12. Royal Palm Sprite (46x62, Arched Fronds & Coconuts) */
    memset(s_sprite_palm, 0, sizeof(s_sprite_palm));
    for (int y = 0; y < SPRITE_PALM_H; ++y) {
        for (int x = 0; x < SPRITE_PALM_W; ++x) {
            int idx = y * SPRITE_PALM_H + x; /* safeguard */
            idx = y * SPRITE_PALM_W + x;
            int cx = 22;
            /* Curved Ringed Trunk */
            int curve_x = cx + (int)(sinf((float)y * 0.08f) * 4.0f);
            if (y >= 20 && abs(x - curve_x) <= 2) {
                int ring = (y % 4 == 0) ? -16 : 8;
                s_sprite_palm[idx] = COLOR_RGB(158 + ring, 136 + ring, 98 + ring);
                continue;
            }
            /* Coconuts */
            if (y >= 18 && y <= 21 && abs(x - curve_x) <= 4) {
                s_sprite_palm[idx] = COLOR_RGB(92, 60, 32);
                continue;
            }
            /* Arched Palm Fronds */
            for (int a = 0; a < 6; ++a) {
                float ang = (float)a * 1.047f - 2.6f;
                for (int l = 4; l < 22; ++l) {
                    int fx = curve_x + (int)(cosf(ang) * l);
                    int fy = 18 + (int)(sinf(ang) * l * 0.7f + (l * l) * 0.025f);
                    if (abs(x - fx) <= 1 && abs(y - fy) <= 1) {
                        int highlight = (fy < 14) ? 25 : 0;
                        s_sprite_palm[idx] = COLOR_RGB(52 + highlight, 142 + highlight * 2, 42);
                    }
                }
            }
        }
    }
    
    /* 13. Flowering Cherry Blossom (48x58, Pink Sakura Clouds) */
    memset(s_sprite_flowering, 0, sizeof(s_sprite_flowering));
    for (int y = 0; y < SPRITE_FLOWERING_H; ++y) {
        for (int x = 0; x < SPRITE_FLOWERING_W; ++x) {
            int idx = y * SPRITE_FLOWERING_W + x;
            int cx = SPRITE_FLOWERING_W / 2;
            /* Gnarled Dark Trunk */
            if (y >= 38 && abs(x - cx) <= 2) {
                s_sprite_flowering[idx] = COLOR_RGB(68, 45, 34);
                continue;
            }
            /* Sakura Blossom Clusters */
            int clusters[4][3] = {
                { cx, 18, 14 },
                { cx - 11, 24, 12 },
                { cx + 11, 22, 13 },
                { cx, 30, 13 }
            };
            for (int c = 0; c < 4; ++c) {
                int dx = x - clusters[c][0];
                int dy = y - clusters[c][1];
                int rad = clusters[c][2];
                if (dx * dx + dy * dy <= rad * rad) {
                    int light = (dy < 0) ? 22 : -18;
                    int noise = (trand() % 10) - 5;
                    s_sprite_flowering[idx] = COLOR_RGB(246 + noise, 168 + light, 192 + light);
                }
            }
        }
    }
    
    /* 14. Lush Layered Evergreen & Azalea Shrub (32x24) */
    memset(s_sprite_bush, 0, sizeof(s_sprite_bush));
    for (int y = 0; y < SPRITE_BUSH_H; ++y) {
        for (int x = 0; x < SPRITE_BUSH_W; ++x) {
            int idx = y * SPRITE_BUSH_W + x;
            int lobes[4][3] = {
                { 16, 11, 8 },
                { 10, 14, 7 },
                { 22, 14, 7 },
                { 16, 15, 7 }
            };
            bool hit = false;
            int best_d2 = 9999;
            int best_dy = 0;
            for (int l = 0; l < 4; ++l) {
                int ldx = x - lobes[l][0];
                int ldy = y - lobes[l][1];
                int lr = lobes[l][2];
                int d2 = ldx * ldx + ldy * ldy;
                if (d2 <= lr * lr && d2 < best_d2) {
                    hit = true;
                    best_d2 = d2;
                    best_dy = ldy;
                }
            }
            if (hit) {
                int shade = (best_dy < -1) ? 24 : ((best_dy > 2) ? -22 : 0);
                int leaf = (trand() % 14) - 7;
                if (trand() % 23 == 0 && best_dy <= 1) {
                    s_sprite_bush[idx] = COLOR_RGB(242, 105, 165); /* Occasional subtle azalea blossom */
                } else {
                    s_sprite_bush[idx] = COLOR_RGB(38 + shade + leaf, 112 + shade + leaf, 36 + leaf / 2);
                }
            }
        }
    }
    
    /* 15. Wildflower Bed (34x20) */
    memset(s_sprite_flowers, 0, sizeof(s_sprite_flowers));
    for (int y = 0; y < SPRITE_FLOWERS_H; ++y) {
        for (int x = 0; x < SPRITE_FLOWERS_W; ++x) {
            int idx = y * SPRITE_FLOWERS_W + x;
            int dx = x - 17;
            int dy = y - 11;
            if (dx * dx + dy * dy * 3 <= 180) {
                int ftype = (x * 7 + y * 13) % 11;
                if (ftype == 1) s_sprite_flowers[idx] = COLOR_RGB(245, 215, 45);  /* Yellow poppy */
                else if (ftype == 2) s_sprite_flowers[idx] = COLOR_RGB(165, 85, 235); /* Lavender */
                else if (ftype == 3) s_sprite_flowers[idx] = COLOR_RGB(245, 65, 65);  /* Red poppy */
                else if (ftype == 4) s_sprite_flowers[idx] = COLOR_RGB(245, 245, 250);/* Daisy */
                else s_sprite_flowers[idx] = COLOR_RGB(65, 142, 55);                /* Foliage */
            }
        }
    }
    
    /* 16. Granite Boulder (36x26, Multi-Faceted with Lichen) */
    memset(s_sprite_rock, 0, sizeof(s_sprite_rock));
    for (int y = 0; y < SPRITE_ROCK_H; ++y) {
        for (int x = 0; x < SPRITE_ROCK_W; ++x) {
            int idx = y * SPRITE_ROCK_W + x;
            int dx = x - 18;
            int dy = y - 14;
            if (dx * dx + dy * dy * 2 <= 180) {
                int facet = (dx + dy * 2 < -4) ? 35 : ((dx - dy > 4) ? -35 : 0);
                int noise = (trand() % 10) - 5;
                int r = 118 + facet + noise;
                int g = 120 + facet + noise;
                int b = 126 + facet + noise;
                if ((x * 5 + y * 9) % 13 == 0) { r -= 15; g += 18; b -= 15; } /* Lichen */
                s_sprite_rock[idx] = COLOR_RGB(r, g, b);
            }
        }
    }
    
    /* 17. Park Bench (34x22, Cedar Slats & Wrought Iron) */
    memset(s_sprite_bench, 0, sizeof(s_sprite_bench));
    for (int y = 0; y < SPRITE_BENCH_H; ++y) {
        for (int x = 0; x < SPRITE_BENCH_W; ++x) {
            int idx = y * SPRITE_BENCH_W + x;
            /* Cast Iron Legs */
            if (y >= 12 && (x == 4 || x == 10 || x == 23 || x == 29)) {
                s_sprite_bench[idx] = COLOR_RGB(28, 48, 38);
                continue;
            }
            /* Wood Slats */
            if (y >= 4 && y <= 9 && x >= 4 && x <= 29) {
                int slat = (y % 2 == 0) ? -16 : 14;
                s_sprite_bench[idx] = COLOR_RGB(168 + slat, 92 + slat, 46 + slat);
            }
            if (y >= 10 && y <= 13 && x >= 5 && x <= 28) {
                s_sprite_bench[idx] = COLOR_RGB(146, 78, 38);
            }
        }
    }
    
    /* 18. Golf Cart (44x36, Modern Club Car with Canopy & Bags) */
    memset(s_sprite_cart, 0, sizeof(s_sprite_cart));
    for (int y = 0; y < SPRITE_CART_H; ++y) {
        for (int x = 0; x < SPRITE_CART_W; ++x) {
            int idx = y * SPRITE_CART_H + x; /* safeguard */
            idx = y * SPRITE_CART_W + x;
            /* Wheels */
            if (y >= 26 && ((x >= 6 && x <= 12) || (x >= 28 && x <= 34))) {
                s_sprite_cart[idx] = (y == 29 && (x == 9 || x == 31)) ? COLOR_RGB(180, 185, 190) : COLOR_RGB(30, 32, 35);
                continue;
            }
            /* Body (Glossy White) */
            if (y >= 18 && y <= 27 && x >= 4 && x <= 36) {
                int shade = (y > 23) ? -20 : 15;
                s_sprite_cart[idx] = COLOR_RGB(232 + shade, 235 + shade, 240 + shade);
                if (x == 5 && y >= 20 && y <= 22) s_sprite_cart[idx] = COLOR_RGB(255, 235, 140); /* Headlight */
            }
            /* Roll Struts */
            if (y >= 6 && y <= 18 && (x == 8 || x == 24 || x == 32)) {
                s_sprite_cart[idx] = COLOR_RGB(45, 50, 55);
            }
            /* Roof Canopy */
            if (y >= 3 && y <= 6 && x >= 6 && x <= 34) {
                s_sprite_cart[idx] = COLOR_RGB(215, 210, 195);
            }
            /* Windshield with Glare */
            if (y >= 8 && y <= 17 && x >= 8 && x <= 16) {
                s_sprite_cart[idx] = (x + y == 20) ? COLOR_RGB(245, 255, 255) : COLOR_RGB(145, 185, 215);
            }
            /* Dual Golf Bags in rear rack (x = 33..42, y = 14..26) */
            if (y >= 14 && y <= 25 && x >= 33 && x <= 41) {
                s_sprite_cart[idx] = (x < 37) ? COLOR_RGB(185, 42, 42) : COLOR_RGB(35, 75, 145);
            }
            if (y >= 11 && y <= 13 && (x == 35 || x == 39)) {
                s_sprite_cart[idx] = COLOR_RGB(215, 220, 225); /* Irons */
            }
        }
    }
    
    /* 19. Animated Flagstick & Red Pennant */
    for (int f = 0; f < 4; ++f) {
        memset(s_sprite_flag[f], 0, sizeof(s_sprite_flag[0]));
        for (int y = 0; y < SPRITE_FLAG_H; ++y) {
            for (int x = 0; x < SPRITE_FLAG_W; ++x) {
                int idx = y * SPRITE_FLAG_W + x;
                /* Chrome Pole */
                if (x == 4 && y >= 2) s_sprite_flag[f][idx] = COLOR_RGB(225, 230, 235);
                /* Pennant */
                if (x >= 5 && x <= 17 && y >= 2 && y <= 14) {
                    int wave = (int)(sinf((float)x * 0.6f + (float)f * 1.57f) * 1.5f);
                    if (y >= 3 + wave && y <= 13 + wave) {
                        s_sprite_flag[f][idx] = COLOR_RGB(225, 45, 45);
                    }
                }
            }
        }
    }
    
    /* 20. Golfer Character (28x38, Athletic Polo, Visor, Glove & Club in Hand) */
    memset(s_sprite_golfer, 0, sizeof(s_sprite_golfer));
    for (int y = 0; y < SPRITE_GOLFER_H; ++y) {
        for (int x = 0; x < SPRITE_GOLFER_W; ++x) {
            int idx = y * SPRITE_GOLFER_W + x;
            int cx = 13;
            /* White Tour Visor / Cap */
            if (y >= 2 && y <= 5 && abs(x - cx) <= 4) {
                s_sprite_golfer[idx] = (y == 5 && x > cx) ? COLOR_RGB(45, 55, 65) : COLOR_RGB(245, 245, 248);
            }
            /* Face & Sunglasses */
            if (y >= 6 && y <= 9 && abs(x - cx) <= 3) {
                s_sprite_golfer[idx] = (y == 7 && x >= cx - 1 && x <= cx + 2) ? COLOR_RGB(35, 40, 48) : COLOR_RGB(238, 192, 155);
            }
            /* Red Athletic Polo Shirt with Collar */
            if (y >= 10 && y <= 18 && abs(x - cx) <= 5) {
                int fold = (y % 3 == 0) ? -15 : 12;
                s_sprite_golfer[idx] = COLOR_RGB(218 + fold, 42 + fold / 2, 42);
                if (y == 10 && abs(x - cx) <= 2) s_sprite_golfer[idx] = COLOR_RGB(245, 245, 245); /* Collar */
            }
            /* Left White Glove, Right Arm */
            if (y >= 12 && y <= 18) {
                if (x == cx - 6) s_sprite_golfer[idx] = COLOR_RGB(238, 192, 155);
                if (x == cx + 6) s_sprite_golfer[idx] = COLOR_RGB(245, 245, 245); /* White Glove */
            }
            /* Khaki Shorts & Leather Belt */
            if (y >= 19 && y <= 24 && abs(x - cx) <= 4) {
                if (y == 19) {
                    s_sprite_golfer[idx] = (x == cx) ? COLOR_RGB(230, 200, 50) : COLOR_RGB(82, 50, 28); /* Belt */
                } else {
                    int pleat = (x == cx - 2 || x == cx + 2) ? -16 : 8;
                    s_sprite_golfer[idx] = COLOR_RGB(196 + pleat, 170 + pleat, 132 + pleat);
                }
            }
            /* Athletic Calves */
            if (y >= 25 && y <= 31 && (abs(x - (cx - 2)) <= 1 || abs(x - (cx + 2)) <= 1)) {
                s_sprite_golfer[idx] = COLOR_RGB(238, 192, 155);
            }
            /* White Saddle Golf Shoes */
            if (y >= 32 && y <= 35 && (abs(x - (cx - 2)) <= 2 || abs(x - (cx + 2)) <= 2)) {
                s_sprite_golfer[idx] = (x == cx - 2 || x == cx + 2) ? COLOR_RGB(45, 45, 50) : COLOR_RGB(242, 244, 248);
            }
            /* Golf Club Resting on Turf (Chrome Shaft & Titanium Head) */
            if (x == cx + 8 && y >= 16 && y <= 34) {
                s_sprite_golfer[idx] = COLOR_RGB(215, 222, 230);
            }
            if (y >= 33 && y <= 35 && x >= cx + 7 && x <= cx + 10) {
                s_sprite_golfer[idx] = COLOR_RGB(35, 40, 48); /* Driver Head */
            }
        }
    }
    
    /* 6 Smooth Walking Animation Frames for Golfer */
    for (int f = 0; f < 6; ++f) {
        memcpy(s_sprite_golfer_walk[f], s_sprite_golfer, sizeof(s_sprite_golfer));
        /* Leg strides offset */
        int offsets[6] = { 3, 1, -1, -3, -1, 1 };
        int off = offsets[f];
        int bob = (f == 1 || f == 4) ? 1 : 0;
        
        for (int y = 25; y < SPRITE_GOLFER_H; ++y) {
            for (int x = 0; x < SPRITE_GOLFER_W; ++x) {
                s_sprite_golfer_walk[f][y * SPRITE_GOLFER_W + x] = 0;
            }
        }
        int cx = 13;
        for (int y = 25; y <= 31; ++y) {
            int x1 = cx - 2 - off, x2 = cx + 2 + off;
            if (x1 >= 0 && x1 < SPRITE_GOLFER_W) s_sprite_golfer_walk[f][(y + bob) * SPRITE_GOLFER_W + x1] = COLOR_RGB(238, 192, 155);
            if (x2 >= 0 && x2 < SPRITE_GOLFER_W) s_sprite_golfer_walk[f][(y + bob) * SPRITE_GOLFER_W + x2] = COLOR_RGB(238, 192, 155);
        }
        for (int y = 32; y <= 35; ++y) {
            int x1 = cx - 2 - off, x2 = cx + 2 + off;
            for (int dx = -1; dx <= 1; ++dx) {
                if (x1 + dx >= 0 && x1 + dx < SPRITE_GOLFER_W) s_sprite_golfer_walk[f][(y + bob) * SPRITE_GOLFER_W + x1 + dx] = COLOR_RGB(242, 244, 248);
                if (x2 + dx >= 0 && x2 + dx < SPRITE_GOLFER_W) s_sprite_golfer_walk[f][(y + bob) * SPRITE_GOLFER_W + x2 + dx] = COLOR_RGB(242, 244, 248);
            }
        }
    }
    
    /* Jumping Golfer Sprite (Tucked knees, arms poised for athletic leap) */
    memcpy(s_sprite_golfer_jump, s_sprite_golfer, sizeof(s_sprite_golfer));
    for (int y = 20; y < SPRITE_GOLFER_H; ++y) {
        for (int x = 0; x < SPRITE_GOLFER_W; ++x) {
            s_sprite_golfer_jump[y * SPRITE_GOLFER_W + x] = 0;
        }
    }
    {
        int cx = 13;
        /* Athletic jumping legs: bent knees tucked up */
        for (int y = 19; y <= 24; ++y) {
            for (int x = cx - 5; x <= cx + 5; ++x) {
                int pleat = (x == cx - 2 || x == cx + 2) ? -16 : 8;
                s_sprite_golfer_jump[y * SPRITE_GOLFER_W + x] = COLOR_RGB(196 + pleat, 170 + pleat, 132 + pleat);
            }
        }
        /* Tucked athletic calves */
        for (int y = 24; y <= 28; ++y) {
            if (cx - 4 >= 0) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx - 4)] = COLOR_RGB(238, 192, 155);
            if (cx - 3 >= 0) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx - 3)] = COLOR_RGB(238, 192, 155);
            if (cx + 3 < SPRITE_GOLFER_W) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx + 3)] = COLOR_RGB(238, 192, 155);
            if (cx + 4 < SPRITE_GOLFER_W) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx + 4)] = COLOR_RGB(238, 192, 155);
        }
        /* Tucked saddle shoes */
        for (int y = 28; y <= 31; ++y) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (cx - 3 + dx >= 0) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx - 3 + dx)] = COLOR_RGB(242, 244, 248);
                if (cx + 3 + dx < SPRITE_GOLFER_W) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx + 3 + dx)] = COLOR_RGB(242, 244, 248);
            }
        }
        /* Dynamic leaping arms raised up high for balance */
        for (int y = 9; y <= 15; ++y) {
            if (cx - 6 >= 0) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx - 6)] = COLOR_RGB(238, 192, 155);
            if (cx - 7 >= 0) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx - 7)] = COLOR_RGB(238, 192, 155);
            if (cx + 6 < SPRITE_GOLFER_W) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx + 6)] = COLOR_RGB(245, 245, 245);
            if (cx + 7 < SPRITE_GOLFER_W) s_sprite_golfer_jump[y * SPRITE_GOLFER_W + (cx + 7)] = COLOR_RGB(245, 245, 245);
        }
    }

    /* Drinking Golfer Sprite (Tipping head back, raising frosty cold drink can to mouth) */
    memcpy(s_sprite_golfer_drink, s_sprite_golfer, sizeof(s_sprite_golfer));
    {
        int cx = 13;
        /* Frosty cold drink can in right hand up by mouth (x = cx + 4..cx + 7, y = 6..12) */
        for (int y = 6; y <= 12; ++y) {
            for (int x = cx + 4; x <= cx + 7; ++x) {
                if (x < SPRITE_GOLFER_W) {
                    uint32_t can_col = (x == cx + 5) ? COLOR_RGB(220, 240, 255) : COLOR_RGB(40, 110, 220);
                    if (y == 6 || y == 12) can_col = COLOR_RGB(200, 210, 225);
                    s_sprite_golfer_drink[y * SPRITE_GOLFER_W + x] = can_col;
                }
            }
        }
        /* Right hand gripping can */
        for (int y = 9; y <= 11; ++y) {
            if (cx + 3 < SPRITE_GOLFER_W) s_sprite_golfer_drink[y * SPRITE_GOLFER_W + (cx + 3)] = COLOR_RGB(245, 245, 245);
        }
    }
    
    /* 21. Caddy Character (28x38, Tour Bib with Gold #1, Tour Bag with Pom-Poms) */
    memset(s_sprite_caddy, 0, sizeof(s_sprite_caddy));
    for (int y = 0; y < SPRITE_CADDY_H; ++y) {
        for (int x = 0; x < SPRITE_CADDY_W; ++x) {
            int idx = y * SPRITE_CADDY_W + x;
            int cx = 11;
            /* Green PGA Visor */
            if (y >= 2 && y <= 5 && abs(x - cx) <= 3) s_sprite_caddy[idx] = COLOR_RGB(35, 115, 55);
            /* Face */
            if (y >= 6 && y <= 9 && abs(x - cx) <= 3) s_sprite_caddy[idx] = COLOR_RGB(235, 190, 150);
            /* Crisp White Caddy Bib with Gold #1 */
            if (y >= 10 && y <= 18 && abs(x - cx) <= 4) {
                s_sprite_caddy[idx] = (x == cx && y >= 12 && y <= 16) ? COLOR_RGB(235, 195, 45) : COLOR_RGB(245, 246, 250);
            }
            /* Navy Shorts */
            if (y >= 19 && y <= 24 && abs(x - cx) <= 4) s_sprite_caddy[idx] = COLOR_RGB(35, 52, 92);
            /* Legs */
            if (y >= 25 && y <= 31 && (x == cx - 2 || x == cx + 2)) s_sprite_caddy[idx] = COLOR_RGB(235, 190, 150);
            /* Shoes */
            if (y >= 32 && y <= 35 && (abs(x - (cx - 2)) <= 1 || abs(x - (cx + 2)) <= 1)) s_sprite_caddy[idx] = COLOR_RGB(55, 55, 60);
            /* Heavy Leather Tour Staff Bag over right shoulder (x = 18..26, y = 8..28) */
            if (y >= 8 && y <= 27 && x >= 18 && x <= 25) {
                int shade = (x > 22) ? -22 : 12;
                s_sprite_caddy[idx] = COLOR_RGB(146 + shade, 82 + shade, 42 + shade);
                if (y == 12 || y == 22) s_sprite_caddy[idx] = COLOR_RGB(225, 190, 55); /* Brass buckle */
            }
            /* White Tour Towel draped over bag ring */
            if (y >= 18 && y <= 24 && x >= 16 && x <= 18) s_sprite_caddy[idx] = COLOR_RGB(240, 242, 245);
            /* 3 Wood Pom-Pom Headcovers & Chrome Iron Blade protruding */
            if (y >= 5 && y <= 7) {
                if (x == 18) s_sprite_caddy[idx] = COLOR_RGB(215, 42, 42);  /* Red Pom-Pom */
                if (x == 20) s_sprite_caddy[idx] = COLOR_RGB(42, 95, 215);  /* Blue Pom-Pom */
                if (x == 22) s_sprite_caddy[idx] = COLOR_RGB(235, 205, 45); /* Yellow Pom-Pom */
                if (x == 24) s_sprite_caddy[idx] = COLOR_RGB(220, 225, 230);/* Chrome Iron */
            }
        }
    }
    for (int f = 0; f < 6; ++f) memcpy(s_sprite_caddy_walk[f], s_sprite_caddy, sizeof(s_sprite_caddy));
    
    /* Celebration Frame (Fist Pump & Raised Arms) */
    memcpy(s_sprite_caddy_celebrate, s_sprite_caddy, sizeof(s_sprite_caddy));
    for (int y = 4; y <= 11; ++y) {
        int cx = 11;
        s_sprite_caddy_celebrate[y * SPRITE_CADDY_W + (cx - 5)] = COLOR_RGB(235, 190, 150);
        s_sprite_caddy_celebrate[y * SPRITE_CADDY_W + (cx + 5)] = COLOR_RGB(235, 190, 150);
    }
    
    /* 22. Spectators (20x30, 5 Distinct Styles & Cheering/Clapping Frames) */
    uint32_t spec_shirt_colors[5] = {
        COLOR_RGB(235, 205, 55),  /* Yellow Polo */
        COLOR_RGB(45, 105, 215),  /* Royal Blue Rugby */
        COLOR_RGB(235, 95, 85),   /* Coral Polo */
        COLOR_RGB(45, 135, 65),   /* Forest Windshirt */
        COLOR_RGB(242, 244, 248)  /* Crisp White */
    };
    for (int c = 0; c < 5; ++c) {
        for (int f = 0; f < 4; ++f) {
            memset(s_sprite_spec[c][f], 0, sizeof(s_sprite_spec[0][0]));
            for (int y = 0; y < SPRITE_SPEC_H; ++y) {
                for (int x = 0; x < SPRITE_SPEC_W; ++x) {
                    int idx = y * SPRITE_SPEC_W + x;
                    int cx = 10;
                    /* Hats & Hair */
                    if (y >= 2 && y <= 5 && abs(x - cx) <= 3) {
                        s_sprite_spec[c][f][idx] = (c == 0) ? COLOR_RGB(245, 245, 240) : COLOR_RGB(85, 55, 38);
                    }
                    /* Face */
                    if (y >= 6 && y <= 9 && abs(x - cx) <= 2) s_sprite_spec[c][f][idx] = COLOR_RGB(235, 190, 150);
                    /* Colorful Shirt */
                    if (y >= 10 && y <= 17 && abs(x - cx) <= 4) s_sprite_spec[c][f][idx] = spec_shirt_colors[c];
                    /* Arms / Cheering / Clapping */
                    if ((f == 1 || f == 2) && y >= 5 && y <= 11 && (abs(x - (cx - 5)) <= 1 || abs(x - (cx + 5)) <= 1)) {
                        s_sprite_spec[c][f][idx] = COLOR_RGB(235, 190, 150); /* Raised cheering arms */
                        if (y == 5 && x == cx + 5) s_sprite_spec[c][f][idx] = COLOR_RGB(42, 125, 55); /* Masters Cup */
                    } else if (f == 3 && y >= 11 && y <= 13 && abs(x - cx) <= 2) {
                        s_sprite_spec[c][f][idx] = COLOR_RGB(235, 190, 150); /* Clapping hands */
                    }
                    /* Trousers */
                    if (y >= 18 && y <= 24 && abs(x - cx) <= 3) s_sprite_spec[c][f][idx] = COLOR_RGB(55, 65, 82);
                    /* Shoes */
                    if (y >= 25 && y <= 28 && (x == cx - 2 || x == cx + 2)) s_sprite_spec[c][f][idx] = COLOR_RGB(42, 42, 45);
                }
            }
        }
    }
    
    /* 23. Beverage Cart Girl (46x38, Refreshment Cart with Canopy, Cold Drink Cooler & Girl Driver) */
    memset(s_sprite_bev_cart, 0, sizeof(s_sprite_bev_cart));
    for (int y = 0; y < SPRITE_BEV_CART_H; ++y) {
        for (int x = 0; x < SPRITE_BEV_CART_W; ++x) {
            int idx = y * SPRITE_BEV_CART_W + x;
            
            /* Wheels with chrome hubcaps (x = 7..13 and x = 31..37, y = 28..36) */
            if (y >= 28 && ((x >= 7 && x <= 13) || (x >= 31 && x <= 37))) {
                if (y >= 30 && y <= 34 && (x == 10 || x == 34)) {
                    s_sprite_bev_cart[idx] = COLOR_RGB(220, 225, 235); /* Chrome hubcap */
                } else {
                    s_sprite_bev_cart[idx] = COLOR_RGB(28, 30, 32);     /* Rubber tire */
                }
                continue;
            }
            
            /* Front chrome bumper & headlight */
            if (y >= 22 && y <= 25 && x >= 4 && x <= 6) {
                s_sprite_bev_cart[idx] = (y == 23 && x == 5) ? COLOR_RGB(255, 240, 150) : COLOR_RGB(210, 215, 220);
                continue;
            }
            
            /* Cart Body - White chassis with vibrant pink/teal trim */
            if (y >= 19 && y <= 28 && x >= 6 && x <= 39) {
                if (y == 22 || y == 23) {
                    s_sprite_bev_cart[idx] = COLOR_RGB(245, 60, 130); /* Sporty Pink Stripe */
                } else if (y >= 24) {
                    s_sprite_bev_cart[idx] = COLOR_RGB(225, 228, 235); /* Lower body */
                } else {
                    s_sprite_bev_cart[idx] = COLOR_RGB(248, 250, 252); /* Upper glossy white */
                }
            }
            
            /* Windshield (slanted glass with reflection) */
            if (y >= 9 && y <= 18 && x >= 8 && x <= 16) {
                if (x + y == 21 || x + y == 22) {
                    s_sprite_bev_cart[idx] = COLOR_RGB(240, 255, 255); /* Sun reflection */
                } else if (x >= 10 && x <= 14) {
                    s_sprite_bev_cart[idx] = COLOR_RGB(150, 195, 225); /* Tinted glass */
                }
            }
            
            /* Steering column & wheel */
            if (y >= 16 && y <= 20 && x >= 16 && x <= 18) {
                s_sprite_bev_cart[idx] = COLOR_RGB(35, 40, 45);
            }
            
            /* Beverage Girl Driver:
               Blonde Ponytail: x = 24..27, y = 10..15
               Sun Visor: x = 18..24, y = 7..9
               Face: x = 19..23, y = 9..13
               Pink Polo Top: x = 18..24, y = 14..20
               Arms: x = 16..19, y = 16..19
            */
            /* Sun Visor */
            if (y >= 7 && y <= 9 && x >= 18 && x <= 24) {
                s_sprite_bev_cart[idx] = (y == 7) ? COLOR_RGB(250, 250, 255) : COLOR_RGB(245, 60, 130);
            }
            /* Face & Smile */
            if (y >= 10 && y <= 13 && x >= 19 && x <= 23) {
                if (y == 12 && x == 20) s_sprite_bev_cart[idx] = COLOR_RGB(220, 70, 70); /* smile */
                else if (y == 11 && x == 20) s_sprite_bev_cart[idx] = COLOR_RGB(45, 50, 60); /* eye */
                else s_sprite_bev_cart[idx] = COLOR_RGB(255, 205, 170); /* skin */
            }
            /* Golden Blonde Ponytail */
            if (y >= 9 && y <= 15 && x >= 23 && x <= 27) {
                s_sprite_bev_cart[idx] = (y >= 13) ? COLOR_RGB(225, 185, 40) : COLOR_RGB(250, 215, 65);
            }
            /* Pink Polo Shirt */
            if (y >= 14 && y <= 20 && x >= 18 && x <= 24) {
                s_sprite_bev_cart[idx] = COLOR_RGB(245, 60, 130);
            }
            /* Arms holding steering wheel */
            if (y >= 16 && y <= 19 && x >= 16 && x <= 18) {
                s_sprite_bev_cart[idx] = COLOR_RGB(255, 205, 170);
            }
            
            /* Rear Refreshment Cooler Box (x = 28..42, y = 13..27) */
            if (y >= 17 && y <= 27 && x >= 28 && x <= 42) {
                s_sprite_bev_cart[idx] = COLOR_RGB(32, 90, 180); /* Deep royal blue cooler */
                if (x == 35 && (y == 19 || y == 20)) s_sprite_bev_cart[idx] = COLOR_RGB(225, 230, 235); /* Chrome latch */
            }
            /* Sparkling Crushed Ice in open bin (y = 13..16, x = 29..41) */
            if (y >= 13 && y <= 16 && x >= 29 && x <= 41) {
                s_sprite_bev_cart[idx] = ((x + y) % 2 == 0) ? COLOR_RGB(230, 245, 255) : COLOR_RGB(195, 225, 248);
            }
            /* Colorful Cold Beverage Cans & Bottles sitting in ice (y = 10..13) */
            if (y >= 10 && y <= 13) {
                if (x >= 29 && x <= 31) s_sprite_bev_cart[idx] = COLOR_RGB(235, 35, 35);   /* Red Cola Can */
                if (x >= 32 && x <= 34) s_sprite_bev_cart[idx] = COLOR_RGB(40, 160, 245);  /* Blue Sports Drink */
                if (x >= 35 && x <= 37) s_sprite_bev_cart[idx] = COLOR_RGB(45, 210, 65);   /* Green Lemon-Lime */
                if (x >= 38 && x <= 40) s_sprite_bev_cart[idx] = (y == 10) ? COLOR_RGB(245, 210, 45) : COLOR_RGB(155, 85, 25); /* Cold Brew Bottle */
            }
            
            /* Chrome Canopy Support Struts */
            if (y >= 6 && y <= 18 && (x == 9 || x == 26 || x == 40)) {
                s_sprite_bev_cart[idx] = COLOR_RGB(190, 195, 205);
            }
            
            /* Striped Resort Canopy Roof (y = 3..6, x = 7..42) */
            if (y >= 3 && y <= 6 && x >= 7 && x <= 42) {
                bool pink_stripe = ((x / 4) % 2 == 0);
                s_sprite_bev_cart[idx] = pink_stripe ? COLOR_RGB(245, 60, 130) : COLOR_RGB(248, 250, 255);
            }
        }
    }
    
    /* 24. Gopher Hole Dirt Mound (28x18, Caddyshack Burrow Hazard) */
    memset(s_sprite_gopher_hole, 0, sizeof(s_sprite_gopher_hole));
    for (int y = 0; y < SPRITE_GOPHER_HOLE_H; ++y) {
        for (int x = 0; x < SPRITE_GOPHER_HOLE_W; ++x) {
            int idx = y * SPRITE_GOPHER_HOLE_W + x;
            int dx = x - 14;
            int dy = y - 9;
            
            /* Elliptical Dirt Mound Rim */
            if (dx * dx * 2 + dy * dy * 5 <= 13 * 13 * 2) {
                /* Inner subterranean pit opening (dark shadow) */
                if (dx * dx * 2 + dy * dy * 6 <= 6 * 6 * 2) {
                    int pit_shade = (dy < 0) ? 8 : 0;
                    s_sprite_gopher_hole[idx] = COLOR_RGB(16 + pit_shade, 10 + pit_shade, 6 + pit_shade);
                } else {
                    /* Mound excavated earth */
                    int shade = -dx * 2 - dy * 3;
                    int r = 115 + shade;
                    int g = 75 + shade;
                    int b = 42 + shade / 2;
                    /* Crumbly dirt texture */
                    if (((x * 5 + y * 11) % 7) == 0) { r += 20; g += 15; b += 8; }
                    else if (((x * 9 + y * 7) % 5) == 0) { r -= 18; g -= 14; b -= 10; }
                    if (r < 0) r = 0; if (r > 255) r = 255;
                    if (g < 0) g = 0; if (g > 255) g = 255;
                    if (b < 0) b = 0; if (b > 255) b = 255;
                    s_sprite_gopher_hole[idx] = COLOR_RGB(r, g, b);
                }
            }
        }
    }
    
    /* 25. Caddyshack Gopher (26x28, 4 Animation Frames with Buck Teeth & Dancing Paws) */
    for (int f = 0; f < 4; ++f) {
        memset(s_sprite_gopher[f], 0, sizeof(s_sprite_gopher[f]));
        for (int y = 0; y < SPRITE_GOPHER_H; ++y) {
            for (int x = 0; x < SPRITE_GOPHER_W; ++x) {
                int idx = y * SPRITE_GOPHER_W + x;
                
                int head_cx = 13;
                int head_cy = 13;
                int body_shift = 0;
                
                if (f == 0) {
                    /* Frame 0: Peeking (only top of head & ears visible above rim) */
                    if (y < 12 || y > 24) continue;
                    head_cy = 18;
                } else if (f == 1) {
                    /* Frame 1: Alert / Rising (head & paws on mound) */
                    if (y < 6 || y > 25) continue;
                    head_cy = 13;
                } else if (f == 2) {
                    /* Frame 2: Dancing Left (tilted left, paws waving left) */
                    body_shift = -2;
                    head_cx = 11;
                    head_cy = 11;
                } else if (f == 3) {
                    /* Frame 3: Dancing Right (tilted right, paws waving right) */
                    body_shift = 2;
                    head_cx = 15;
                    head_cy = 11;
                }
                
                int dx = x - head_cx;
                int dy = y - head_cy;
                
                /* Round Ears with Pink Insides (dy = -7..-3, dx = -6..-3 and +3..+6) */
                if (dy >= -7 && dy <= -3 && ((dx >= -6 && dx <= -3) || (dx >= 3 && dx <= 6))) {
                    if (dy >= -6 && dy <= -4 && ((dx >= -5 && dx <= -4) || (dx >= 4 && dx <= 5))) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(245, 168, 175); /* Pink ear inside */
                    } else {
                        s_sprite_gopher[f][idx] = COLOR_RGB(145, 85, 45);   /* Fur rim */
                    }
                    continue;
                }
                
                /* Chubby Head & Cheeks */
                if (dx * dx * 2 + dy * dy * 2 <= 7 * 7 * 2 && dy <= 5) {
                    /* Beady Eyes with White Glint (dy = -1, dx = -3, +3) */
                    if (dy == -1 && (dx == -3 || dx == 3)) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(20, 15, 15);
                        continue;
                    }
                    if (dy == -2 && (dx == -3 || dx == 3)) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(255, 255, 255); /* Specular shine */
                        continue;
                    }
                    
                    /* Dark Brown Button Nose (dy = 1, dx = 0) */
                    if (dy == 1 && dx == 0) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(45, 28, 22);
                        continue;
                    }
                    
                    /* Signature Prominent White Buck Teeth! (dy = 3..4, dx = -1..0) */
                    if ((dy == 3 || dy == 4) && (dx == -1 || dx == 1)) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(255, 255, 255); /* Pure White Buck Teeth */
                        continue;
                    }
                    if (dy == 3 && dx == 0) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(40, 20, 15); /* Cleft between teeth */
                        continue;
                    }
                    
                    /* Cream Muzzle / Upper Lip (dy = 1..3, dx = -3..3) */
                    if (dy >= 1 && dy <= 3 && dx >= -3 && dx <= 3) {
                        s_sprite_gopher[f][idx] = COLOR_RGB(242, 224, 188);
                        continue;
                    }
                    
                    /* Light Fur Texture */
                    int shade = (dx < 0) ? 15 : -15;
                    s_sprite_gopher[f][idx] = COLOR_RGB(180 + shade, 118 + shade, 62 + shade / 2);
                    continue;
                }
                
                /* Body & Dancing Paws (only visible when up: f >= 1) */
                if (f >= 1) {
                    /* Torso (y = 16..25) */
                    int b_dx = x - (13 + body_shift);
                    int b_dy = y - 19;
                    if (b_dx * b_dx * 2 + b_dy * b_dy <= 6 * 6 * 2 && y <= 25) {
                        /* Cream Belly */
                        if (b_dx >= -2 && b_dx <= 2 && y >= 17) {
                            s_sprite_gopher[f][idx] = COLOR_RGB(238, 220, 185);
                        } else {
                            s_sprite_gopher[f][idx] = COLOR_RGB(165, 105, 52);
                        }
                    }
                    
                    /* Dancing Paws / Waving Hands */
                    if (f == 1) {
                        /* Alert: paws resting on rim (y = 20..22, x = 7..9 and 17..19) */
                        if (y >= 20 && y <= 22 && ((x >= 7 && x <= 9) || (x >= 17 && x <= 19))) {
                            s_sprite_gopher[f][idx] = COLOR_RGB(230, 185, 140);
                        }
                    } else if (f == 2) {
                        /* Dance Left: Left paw high in air (x = 4..7, y = 7..10), right paw (x = 17..20, y = 14..17) */
                        if ((x >= 4 && x <= 7 && y >= 7 && y <= 10) ||
                            (x >= 17 && x <= 20 && y >= 14 && y <= 17)) {
                            s_sprite_gopher[f][idx] = COLOR_RGB(230, 185, 140);
                        }
                    } else if (f == 3) {
                        /* Dance Right: Right paw high in air (x = 19..22, y = 7..10), left paw (x = 6..9, y = 14..17) */
                        if ((x >= 19 && x <= 22 && y >= 7 && y <= 10) ||
                            (x >= 6 && x <= 9 && y >= 14 && y <= 17)) {
                            s_sprite_gopher[f][idx] = COLOR_RGB(230, 185, 140);
                        }
                    }
                }
            }
        }
    }
    
    /* 26. Carl Spackler Greenskeeper & TNT Detonator Box */
    /* TNT Detonator Box (16x18, Wooden blasting machine with T-bar handle) */
    for (int f = 0; f < 2; ++f) {
        memset(s_sprite_tnt_box[f], 0, sizeof(s_sprite_tnt_box[0]));
        for (int y = 0; y < SPRITE_TNT_BOX_H; ++y) {
            for (int x = 0; x < SPRITE_TNT_BOX_W; ++x) {
                int idx = y * SPRITE_TNT_BOX_W + x;
                
                /* Hardwood Plunger T-Handle (f == 0: Raised up at y = 1..2, f == 1: Slammed flush at y = 6..7) */
                int handle_y = (f == 0) ? 1 : 6;
                if (y >= handle_y && y <= handle_y + 1 && x >= 4 && x <= 11) {
                    s_sprite_tnt_box[f][idx] = (y == handle_y) ? COLOR_RGB(135, 82, 42) : COLOR_RGB(80, 48, 25);
                    continue;
                }
                /* Brass Plunger Rod (Visible only when handle is raised) */
                if (f == 0 && y >= 3 && y <= 7 && (x == 7 || x == 8)) {
                    s_sprite_tnt_box[f][idx] = (x == 7) ? COLOR_RGB(240, 210, 95) : COLOR_RGB(180, 150, 60);
                    continue;
                }
                
                /* Oak Detonator Cabinet (y = 8..17, x = 2..13) */
                if (y >= 8 && y <= 17 && x >= 2 && x <= 13) {
                    /* Heavy Cast Iron Corner Brackets */
                    if ((x <= 3 || x >= 12) || y == 8 || y == 17) {
                        s_sprite_tnt_box[f][idx] = ((x == 3 && y == 9) || (x == 12 && y == 9) ||
                                                    (x == 3 && y == 16) || (x == 12 && y == 16)) ?
                                                    COLOR_RGB(210, 215, 220) /* Silver Rivet */ : COLOR_RGB(45, 48, 52);
                    } else {
                        /* Aged Oak Slats */
                        int wood_shade = ((x + y) % 3 == 0) ? -12 : 8;
                        s_sprite_tnt_box[f][idx] = COLOR_RGB(145 + wood_shade, 92 + wood_shade, 48 + wood_shade / 2);
                        
                        /* Red "TNT" Stencil (y = 11..14, x = 5..10) */
                        if (y >= 11 && y <= 14 && x >= 5 && x <= 10) {
                            if (y == 11 || (x == 5 && y <= 14) || (x == 7 && y <= 14) || (x == 10 && y <= 14)) {
                                s_sprite_tnt_box[f][idx] = COLOR_RGB(225, 40, 40);
                            }
                        }
                    }
                }
            }
        }
    }
    
    /* Helper to draw base Carl Spackler body (Hat, Stubble Face, Utility Vest, Muddy Pants & Boots) */
    for (int pose = 0; pose < 5; ++pose) {
        int max_f = (pose == 0) ? 4 : 2; /* 0: walk(4), 1: plant(2), 2: plunge(2), 3: hose(2), 4: celebrate(2) */
        for (int f = 0; f < max_f; ++f) {
            uint32_t *target_spr = NULL;
            if (pose == 0) target_spr = s_sprite_carl_walk[f];
            else if (pose == 1) target_spr = s_sprite_carl_plant[f];
            else if (pose == 2) target_spr = s_sprite_carl_plunge[f];
            else if (pose == 3) target_spr = s_sprite_carl_hose[f];
            else target_spr = s_sprite_carl_celebrate[f];
            
            memset(target_spr, 0, SPRITE_CARL_W * SPRITE_CARL_H * sizeof(uint32_t));
            
            int cx = 15;
            int head_y_off = 0;
            if (pose == 1) head_y_off = 2; /* crouching to plant */
            else if (pose == 2 && f == 1) head_y_off = 3; /* plunging down */
            
            for (int y = 0; y < SPRITE_CARL_H; ++y) {
                for (int x = 0; x < SPRITE_CARL_W; ++x) {
                    int idx = y * SPRITE_CARL_W + x;
                    
                    /* 1. Carl's Floppy Olive Drab Bucket Hat (Sun Hat with wavy brim) */
                    int hy = y - head_y_off;
                    if (hy >= 2 && hy <= 8 && abs(x - cx) <= 6) {
                        /* Floppy downturned brim (wrinkled and cocked sideways) */
                        if (hy >= 6 && hy <= 8) {
                            if (abs(x - cx) <= 7) {
                                int brim_shade = (x > cx) ? -15 : 12;
                                target_spr[idx] = COLOR_RGB(95 + brim_shade, 110 + brim_shade, 72 + brim_shade / 2);
                            }
                        } else if (hy >= 3 && hy <= 5 && abs(x - cx) <= 5) {
                            /* Crown with indent */
                            int crown_shade = (hy == 4) ? -18 : 8;
                            target_spr[idx] = COLOR_RGB(108 + crown_shade, 122 + crown_shade, 80 + crown_shade / 2);
                        }
                        continue;
                    }
                    
                    /* 2. Carl's Face & Scruffy Stubble */
                    if (hy >= 9 && hy <= 14 && abs(x - cx) <= 4) {
                        /* Bushy furrowed eyebrows */
                        if (hy == 9 && ((x >= cx - 3 && x <= cx - 1) || (x >= cx + 1 && x <= cx + 3))) {
                            target_spr[idx] = COLOR_RGB(65, 50, 35);
                        }
                        /* Squinting eyes */
                        else if (hy == 10 && (x == cx - 2 || x == cx + 2)) {
                            target_spr[idx] = COLOR_RGB(25, 20, 18);
                        }
                        /* Bulbous sunburnt nose */
                        else if (hy == 11 && abs(x - cx) <= 1) {
                            target_spr[idx] = COLOR_RGB(225, 155, 125);
                        }
                        /* 5 O'Clock Stubble & Crooked Bill Murray Scowl/Grin */
                        else if (hy >= 12 && hy <= 14) {
                            if (hy == 13 && x >= cx - 2 && x <= cx + 2) {
                                target_spr[idx] = COLOR_RGB(80, 40, 35); /* Crooked grin */
                            } else {
                                target_spr[idx] = COLOR_RGB(165, 142, 118); /* Scruffy stubble shadow */
                            }
                        } else {
                            target_spr[idx] = COLOR_RGB(228, 185, 145); /* Sun-baked skin */
                        }
                        continue;
                    }
                    
                    /* 3. Utility Work Vest & Dirty Undershirt */
                    if (hy >= 15 && hy <= 23 && abs(x - cx) <= 5) {
                        if (abs(x - cx) <= 2) {
                            /* Grease-stained off-white t-shirt */
                            int stain = ((x * 3 + y * 7) % 5 == 0) ? -28 : 5;
                            target_spr[idx] = COLOR_RGB(202 + stain, 198 + stain, 188 + stain);
                        } else {
                            /* Olive green utility vest with pockets */
                            int vest_shade = ((hy == 18 || hy == 19) && (x == cx - 4 || x == cx + 4)) ? 30 : 0;
                            target_spr[idx] = COLOR_RGB(78 + vest_shade, 95 + vest_shade, 64 + vest_shade / 2);
                        }
                        continue;
                    }
                    
                    /* 4. Arms & Hands depending on pose */
                    if (pose == 4) {
                        /* Celebrating: Both arms raised high in victory! (Cinderella Story!) */
                        int arm_lift = (f == 1) ? 2 : 0;
                        if (y >= 4 - arm_lift && y <= 16 && (abs(x - (cx - 7)) <= 1 || abs(x - (cx + 7)) <= 1)) {
                            target_spr[idx] = (y <= 7 - arm_lift) ? COLOR_RGB(228, 185, 145) : COLOR_RGB(78, 95, 64);
                        }
                    } else if (pose == 2) {
                        /* Plunging: Hands gripping T-handle */
                        if (f == 0) {
                            /* Hands raised up poised on handle */
                            if (y >= 14 && y <= 18 && abs(x - cx) <= 3) {
                                target_spr[idx] = COLOR_RGB(228, 185, 145);
                            }
                        } else {
                            /* Slammed down with full body weight */
                            if (y >= 21 && y <= 25 && abs(x - cx) <= 3) {
                                target_spr[idx] = COLOR_RGB(228, 185, 145);
                            }
                        }
                    } else if (pose == 3) {
                        /* Hose Spray: Holding heavy brass nozzle forward */
                        if (y >= 18 && y <= 23 && x >= cx + 2 && x <= cx + 8) {
                            if (x >= cx + 6) {
                                target_spr[idx] = COLOR_RGB(225, 188, 55); /* Brass Nozzle */
                            } else {
                                target_spr[idx] = COLOR_RGB(228, 185, 145); /* Grasping Hands */
                            }
                        }
                        /* Heavy green hose trailing from behind */
                        if (y >= 24 && y <= 30 && x >= cx - 6 && x <= cx - 2) {
                            target_spr[idx] = COLOR_RGB(35, 115, 52);
                        }
                    } else {
                        /* Stealth Walk / Plant Arms at sides */
                        if (hy >= 16 && hy <= 23 && (abs(x - (cx - 6)) <= 1 || abs(x - (cx + 6)) <= 1)) {
                            target_spr[idx] = (hy >= 21) ? COLOR_RGB(228, 185, 145) : COLOR_RGB(78, 95, 64);
                        }
                    }
                    
                    /* 5. Muddy Work Pants */
                    int py_start = (pose == 1 || (pose == 2 && f == 1)) ? 22 : 24;
                    if (y >= py_start && y <= 33 && abs(x - cx) <= 4) {
                        /* Mud splatters on knees */
                        int mud = (y >= 28 && y <= 31) ? -25 : 0;
                        target_spr[idx] = COLOR_RGB(95 + mud, 85 + mud, 72 + mud / 2);
                        continue;
                    }
                    
                    /* 6. Heavy Oiled Leather Work Boots */
                    if (y >= 34 && y <= 37) {
                        bool boot_pixel = false;
                        if (pose == 0) {
                            /* Walk cycle strides */
                            if (f == 0 && ((x >= cx - 5 && x <= cx - 2 && y <= 36) || (x >= cx + 1 && x <= cx + 4))) boot_pixel = true;
                            else if (f == 1 && (abs(x - (cx - 2)) <= 1 || abs(x - (cx + 2)) <= 1)) boot_pixel = true;
                            else if (f == 2 && ((x >= cx - 4 && x <= cx - 1) || (x >= cx + 2 && x <= cx + 5 && y <= 36))) boot_pixel = true;
                            else if (abs(x - (cx - 2)) <= 1 || abs(x - (cx + 2)) <= 1) boot_pixel = true;
                        } else {
                            if (abs(x - (cx - 3)) <= 1 || abs(x - (cx + 3)) <= 1) boot_pixel = true;
                        }
                        if (boot_pixel) {
                            target_spr[idx] = (y == 37) ? COLOR_RGB(25, 22, 20) : COLOR_RGB(52, 42, 32);
                        }
                    }
                }
            }
        }
    }
}

/* Initialization & Dynamic Resizing */
void render_init_sized(RenderContext *rc, uint32_t *buffer, int32_t w, int32_t h) {
    if (w < 320) w = 320;
    if (h < 240) h = 240;
    rc->framebuffer = buffer;
    rc->hud_framebuffer = NULL;
    rc->width = w;
    rc->height = h;
    rc->depth_buffer = (int32_t *)malloc((size_t)w * (size_t)h * sizeof(int32_t));
    rc->owns_depth_buffer = true;
    rc->camera_x = 0;
    rc->camera_y = 0;
    rc->mouse_gx = 0;
    rc->mouse_gy = 0;
    rc->mouse_sx = 0;
    rc->mouse_sy = 0;
    rc->mouse_valid = false;
    rc->tick_count = 0;
    rc->show_leaderboard = true;
    rc->show_minimap = false;
    rc->lounge_music_on = false;
    rc->zoom_level = 0;
    
    generate_procedural_graphics();
}

void render_init(RenderContext *rc, uint32_t *buffer) {
    render_init_sized(rc, buffer, SCREEN_W, SCREEN_H);
}

void render_resize(RenderContext *rc, uint32_t *world_buf, uint32_t *hud_buf, int32_t new_w, int32_t new_h) {
    if (new_w < 320) new_w = 320;
    if (new_h < 240) new_h = 240;
    rc->framebuffer = world_buf;
    rc->hud_framebuffer = hud_buf;
    rc->width = new_w;
    rc->height = new_h;
    if (rc->owns_depth_buffer) {
        free(rc->depth_buffer);
    }
    rc->depth_buffer = (int32_t *)malloc((size_t)new_w * (size_t)new_h * sizeof(int32_t));
    rc->owns_depth_buffer = true;
}

#define TERRAIN_CACHE_W   3200
#define TERRAIN_CACHE_H   1760
#define TERRAIN_CACHE_OX  2080
#define TERRAIN_CACHE_OY  128

static uint32_t *s_tcache_fb = NULL;
static int32_t  *s_tcache_db = NULL;
static int32_t   s_tcache_row_x0[TERRAIN_CACHE_H];
static int32_t   s_tcache_row_x1[TERRAIN_CACHE_H];
static uint64_t  s_tcache_hash = 0;
static bool      s_tcache_valid = false;

static uint32_t    s_bg_tile[256 * 512];
static CourseTheme s_bg_tile_theme = (CourseTheme)-1;

void render_free(RenderContext *rc) {
    if (rc->owns_depth_buffer && rc->depth_buffer) {
        free(rc->depth_buffer);
        rc->depth_buffer = NULL;
        rc->owns_depth_buffer = false;
    }
    if (s_tcache_fb) { free(s_tcache_fb); s_tcache_fb = NULL; }
    if (s_tcache_db) { free(s_tcache_db); s_tcache_db = NULL; }
    s_tcache_valid = false;
}

/* Coordinate conversions */
void grid_to_screen(int32_t gx, int32_t gy, int32_t elevation, int32_t cam_x, int32_t cam_y, int32_t *sx, int32_t *sy) {
    *sx = (gx - gy) * TILE_HALF_W + cam_x;
    *sy = (gx + gy) * TILE_HALF_H - (elevation * HEIGHT_STEP_PX) + cam_y;
}

void world_to_screen_fixed(fixed fx, fixed fy, fixed gz, int32_t cam_x, int32_t cam_y, int32_t *sx, int32_t *sy) {
    *sx = FROM_FIXED(FMUL(fx - fy, TO_FIXED(TILE_HALF_W))) + cam_x + TILE_HALF_W;
    *sy = FROM_FIXED(FMUL(fx + fy, TO_FIXED(TILE_HALF_H))) - FROM_FIXED(gz) + cam_y;
}

bool screen_to_world_fixed(const GolfState *gs, int32_t sx, int32_t sy, int32_t cam_x, int32_t cam_y, fixed *out_fx, fixed *out_fy) {
    for (int elev = MAX_ELEVATION_TIER; elev >= 0; --elev) {
        int32_t u = sx - cam_x - TILE_HALF_W;
        int32_t v = sy - cam_y + (elev * HEIGHT_STEP_PX);
        
        fixed fx = (fixed)((u + 2 * v) * 1024);
        fixed fy = (fixed)((2 * v - u) * 1024);
        
        int32_t gx = FROM_FIXED(fx);
        int32_t gy = FROM_FIXED(fy);
        
        if (gx >= 0 && gx < GRID_W && gy >= 0 && gy < GRID_H) {
            if (gs->grid[gx][gy].elevation == elev) {
                *out_fx = fx;
                *out_fy = fy;
                return true;
            }
        }
    }
    
    /* Fallback at elevation 0 */
    int32_t u = sx - cam_x - TILE_HALF_W;
    int32_t v = sy - cam_y;
    fixed fx = (fixed)((u + 2 * v) * 1024);
    fixed fy = (fixed)((2 * v - u) * 1024);
    int32_t gx = FROM_FIXED(fx);
    int32_t gy = FROM_FIXED(fy);
    if (gx >= 0 && gx < GRID_W && gy >= 0 && gy < GRID_H) {
        *out_fx = fx;
        *out_fy = fy;
        return true;
    }
    return false;
}

bool screen_to_grid(const GolfState *gs, int32_t sx, int32_t sy, int32_t cam_x, int32_t cam_y, int32_t *out_gx, int32_t *out_gy) {
    fixed fx, fy;
    if (screen_to_world_fixed(gs, sx, sy, cam_x, cam_y, &fx, &fy)) {
        *out_gx = FROM_FIXED(fx);
        *out_gy = FROM_FIXED(fy);
        return true;
    }
    return false;
}

void render_center_camera_on(RenderContext *rc, int32_t gx, int32_t gy, int32_t elevation) {
    int32_t target_sx = (gx - gy) * TILE_HALF_W;
    int32_t target_sy = (gx + gy) * TILE_HALF_H - (elevation * HEIGHT_STEP_PX);
    rc->camera_x = rc->width / 2 - target_sx - TILE_HALF_W;
    rc->camera_y = rc->height / 2 - target_sy - TILE_HALF_H;
}

void render_pan_camera(RenderContext *rc, int32_t dx, int32_t dy) {
    rc->camera_x += dx;
    rc->camera_y += dy;
}

/* UI Blitting Helpers */
void draw_rect(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    for (int dy = 0; dy < h; ++dy) {
        int py = y + dy;
        if (py < 0 || py >= rc->height) continue;
        for (int dx = 0; dx < w; ++dx) {
            int px = x + dx;
            if (px < 0 || px >= rc->width) continue;
            rc->framebuffer[py * rc->width + px] = color;
        }
    }
}

void draw_rect_alpha(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint8_t alpha) {
    for (int dy = 0; dy < h; ++dy) {
        int py = y + dy;
        if (py < 0 || py >= rc->height) continue;
        for (int dx = 0; dx < w; ++dx) {
            int px = x + dx;
            if (px < 0 || px >= rc->width) continue;
            int idx = py * rc->width + px;
            if (rc->hud_framebuffer != NULL && rc->framebuffer == rc->hud_framebuffer) {
                rc->framebuffer[idx] = COLOR_ARGB(alpha, (color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
            } else {
                rc->framebuffer[idx] = alpha_blend_pixel(rc->framebuffer[idx], color, alpha);
            }
        }
    }
}

void draw_rect_border(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    draw_rect(rc, x, y, w, 1, color);
    draw_rect(rc, x, y + h - 1, w, 1, color);
    draw_rect(rc, x, y, 1, h, color);
    draw_rect(rc, x + w - 1, y, 1, h, color);
}

void draw_text(RenderContext *rc, int32_t x, int32_t y, const char *str, uint32_t color, bool shadow) {
    if (!str) return;
    int cur_x = x;
    while (*str) {
        char ch = *str++;
        if (ch >= 32 && ch <= 126) {
            const uint8_t *glyph = g_font8x8[ch - 32];
            for (int gy = 0; gy < 8; ++gy) {
                uint8_t row = glyph[gy];
                for (int gx = 0; gx < 8; ++gx) {
                    if (row & (0x80 >> gx)) {
                        int px = cur_x + gx;
                        int py = y + gy;
                        if (shadow) {
                            int spx = px + 1;
                            int spy = py + 1;
                            if (spx >= 0 && spx < rc->width && spy >= 0 && spy < rc->height) {
                                rc->framebuffer[spy * rc->width + spx] = COLOR_RGB(10, 15, 20);
                            }
                        }
                        if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                            rc->framebuffer[py * rc->width + px] = color;
                        }
                    }
                }
            }
        }
        cur_x += 8;
    }
}

void draw_text_2x(RenderContext *rc, int32_t x, int32_t y, const char *str, uint32_t color, bool shadow) {
    if (!str) return;
    int cur_x = x;
    while (*str) {
        char ch = *str++;
        if (ch >= 32 && ch <= 126) {
            const uint8_t *glyph = g_font8x8[ch - 32];
            for (int gy = 0; gy < 8; ++gy) {
                uint8_t row = glyph[gy];
                for (int gx = 0; gx < 8; ++gx) {
                    if (row & (0x80 >> gx)) {
                        for (int dy = 0; dy < 2; ++dy) {
                            for (int dx = 0; dx < 2; ++dx) {
                                int px = cur_x + gx * 2 + dx;
                                int py = y + gy * 2 + dy;
                                if (shadow) {
                                    int spx = px + 2;
                                    int spy = py + 2;
                                    if (spx >= 0 && spx < rc->width && spy >= 0 && spy < rc->height) {
                                        rc->framebuffer[spy * rc->width + spx] = COLOR_RGB(10, 15, 20);
                                    }
                                }
                                if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                    rc->framebuffer[py * rc->width + px] = color;
                                }
                            }
                        }
                    }
                }
            }
        }
        cur_x += 16;
    }
}

/* ========================================================================= */
/* SIMGOLF DRAWING PRIMITIVES & HYBRID SPRITE BLITTER                        */
/* ========================================================================= */

static inline void put_pixel_alpha(RenderContext *rc, int32_t px, int32_t py, uint32_t color, uint8_t alpha) {
    if (px < 0 || px >= rc->width || py < 0 || py >= rc->height || alpha == 0) return;
    int idx = py * rc->width + px;
    if (rc->hud_framebuffer != NULL && rc->framebuffer == rc->hud_framebuffer) {
        if (alpha == 255) {
            rc->framebuffer[idx] = COLOR_ARGB(255, (color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
        } else {
            uint32_t prev = rc->framebuffer[idx];
            uint8_t prev_a = (prev >> 24) & 0xFF;
            if (prev_a == 0) {
                rc->framebuffer[idx] = COLOR_ARGB(alpha, (color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
            } else {
                uint32_t blended = alpha_blend_pixel(prev, color, alpha);
                uint8_t out_a = (alpha > prev_a) ? alpha : prev_a;
                rc->framebuffer[idx] = (blended & 0x00FFFFFFu) | ((uint32_t)out_a << 24);
            }
        }
    } else {
        rc->framebuffer[idx] = (alpha == 255) ? color : alpha_blend_pixel(rc->framebuffer[idx], color, alpha);
    }
}

static void draw_circle_filled(RenderContext *rc, int32_t cx, int32_t cy, int32_t r, uint32_t color, uint8_t alpha) {
    int32_t r2 = r * r;
    for (int32_t dy = -r; dy <= r; ++dy) {
        for (int32_t dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                put_pixel_alpha(rc, cx + dx, cy + dy, color, alpha);
            }
        }
    }
}

static void draw_circle_outline(RenderContext *rc, int32_t cx, int32_t cy, int32_t r, uint32_t color) {
    int32_t r2_out = r * r;
    int32_t r2_in = (r - 1) * (r - 1);
    for (int32_t dy = -r; dy <= r; ++dy) {
        for (int32_t dx = -r; dx <= r; ++dx) {
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= r2_out && d2 >= r2_in - 1) {
                put_pixel_alpha(rc, cx + dx, cy + dy, color, 255);
            }
        }
    }
}

static void draw_line_thick(RenderContext *rc, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t color, uint8_t alpha, int32_t radius) {
    int32_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int32_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    int steps = 0;
    while (steps < 1200) {
        steps++;
        for (int32_t oy = -radius; oy <= radius; ++oy) {
            for (int32_t ox = -radius; ox <= radius; ++ox) {
                if (ox * ox + oy * oy <= radius * radius + 1) {
                    put_pixel_alpha(rc, x0 + ox, y0 + oy, color, alpha);
                }
            }
        }
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_beveled_pill(RenderContext *rc, int32_t x, int32_t y, int32_t w, int32_t h,
                              uint32_t fill, uint32_t hi, uint32_t lo, uint8_t alpha) {
    draw_rect_alpha(rc, x, y, w, h, fill, alpha);
    draw_rect(rc, x + 1, y, w - 2, 1, hi);
    draw_rect(rc, x, y + 1, 1, h - 2, hi);
    draw_rect(rc, x + 1, y + h - 1, w - 2, 1, lo);
    draw_rect(rc, x + w - 1, y + 1, 1, h - 2, lo);
}

static void draw_speech_bubble(RenderContext *rc, int32_t cx, int32_t top_y, const char *msg, uint32_t text_col) {
    if (!msg || !msg[0]) return;
    int len = (int)strlen(msg);
    if (len > 36) len = 36;
    int w = len * 8 + 14;
    int h = 18;
    int x = cx - w / 2;
    int y = top_y - h;
    if (x < 4) x = 4;
    if (x + w > rc->width - 4) x = rc->width - 4 - w;
    if (y < 4) y = 4;
    draw_rect_alpha(rc, x, y, w, h, COLOR_RGB(16, 22, 32), 210);
    draw_rect_border(rc, x, y, w, h, COLOR_RGB(120, 145, 180));
    /* Tail notch */
    draw_rect_alpha(rc, cx - 2, y + h, 5, 3, COLOR_RGB(16, 22, 32), 210);
    char buf[40];
    memcpy(buf, msg, (size_t)len);
    buf[len] = '\0';
    draw_text(rc, x + 7, y + 5, buf, text_col, true);
}

static void draw_mood_badge(RenderContext *rc, int32_t cx, int32_t cy, int32_t mood) {
    uint32_t face_col = COLOR_RGB(255, 220, 50); /* Calm/Happy yellow */
    if (mood >= 85) face_col = COLOR_RGB(255, 238, 80);
    else if (mood < 35) face_col = COLOR_RGB(235, 65, 55); /* Steaming red */
    else if (mood < 52) face_col = COLOR_RGB(115, 185, 245); /* Nervous blue */
    draw_circle_filled(rc, cx, cy, 5, COLOR_RGB(18, 22, 28), 255);
    draw_circle_filled(rc, cx, cy, 4, face_col, 255);
    /* Eyes */
    put_pixel_alpha(rc, cx - 2, cy - 1, COLOR_RGB(25, 25, 25), 255);
    put_pixel_alpha(rc, cx + 2, cy - 1, COLOR_RGB(25, 25, 25), 255);
    /* Smile or frown */
    if (mood >= 52) {
        put_pixel_alpha(rc, cx - 2, cy + 1, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx - 1, cy + 2, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx,     cy + 2, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx + 1, cy + 2, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx + 2, cy + 1, COLOR_RGB(25, 25, 25), 255);
    } else {
        put_pixel_alpha(rc, cx - 1, cy + 2, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx,     cy + 1, COLOR_RGB(25, 25, 25), 255);
        put_pixel_alpha(rc, cx + 1, cy + 2, COLOR_RGB(25, 25, 25), 255);
    }
}

/* Hybrid High-Detail SimSprite Blitter with Pre-Clipped Viewport Bounds & Angled SE Shadow */
static void blit_sim_sprite(RenderContext *rc, SimSpriteId id, int32_t foot_sx, int32_t foot_sy,
                            int32_t item_depth, bool cast_shadow) {
    const SimSprite *sp = sim_get_sprite(id);
    if (!sp) return;
    int32_t sx0 = foot_sx - sp->anchor_x;
    int32_t sy0 = foot_sy - sp->anchor_y;
    if (sx0 >= rc->width || sy0 >= rc->height || sx0 + sp->w <= 0 || sy0 + sp->h <= 0) return;

    if (cast_shadow) {
        draw_drop_shadow(rc, foot_sx + sp->w / 7, foot_sy - 2, sp->w / 2 - 4, sp->w / 6 + 3, 115);
    }

    int32_t py_start = (sy0 < 0) ? -sy0 : 0;
    int32_t py_end   = (sy0 + sp->h > rc->height) ? (rc->height - sy0) : sp->h;
    int32_t px_start = (sx0 < 0) ? -sx0 : 0;
    int32_t px_end   = (sx0 + sp->w > rc->width) ? (rc->width - sx0) : sp->w;

    for (int32_t py = py_start; py < py_end; ++py) {
        int32_t row_off = (sy0 + py) * rc->width + sx0;
        uint32_t *fb_row = &rc->framebuffer[row_off];
        int32_t  *db_row = &rc->depth_buffer[row_off];
        const uint8_t *px_row = &sp->pixels[py * sp->w];
        const uint8_t *al_row = &sp->alphas[py * sp->w];
        for (int32_t px = px_start; px < px_end; ++px) {
            uint8_t a = al_row[px];
            if (a == 0) continue;
            uint8_t idx = px_row[px];
            if (idx == 0) continue;
            if (item_depth + 48 >= db_row[px]) {
                uint32_t col = sp->palette[idx];
                if (a >= 245) {
                    fb_row[px] = col;
                } else {
                    fb_row[px] = alpha_blend_pixel(fb_row[px], col, a);
                }
            }
        }
    }
}

/* Sparkling Animated Lake Water Fountain (4-Variant SimSprite Base + Live Plume) */
static void render_fountain(RenderContext *rc, int32_t sx, int32_t sy, uint32_t tick, int32_t depth, int variant) {
    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FOUNTAIN_0 + (variant & 3)), sx, sy + 2, depth, true);

    /* Animated central spire plume rising from upper basin */
    int32_t top_y = sy - 20;
    int plume_h = 16 + ((int)(tick / 3) % 4);
    for (int y = 0; y < plume_h; ++y) {
        int w = (y < 4) ? 2 : ((y < 10) ? 1 : 0);
        for (int dx = -w; dx <= w; ++dx) {
            int px = sx + dx;
            int py = top_y - y;
            if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                int idx = py * rc->width + px;
                if (depth + 56 >= rc->depth_buffer[idx]) {
                    uint8_t sp_a = (abs(dx) == 0) ? 235 : 150;
                    rc->framebuffer[idx] = alpha_blend_pixel(rc->framebuffer[idx], COLOR_RGB(240, 252, 255), sp_a);
                }
            }
        }
    }
    /* Sparkling parabolic spray droplets */
    for (int d = 0; d < 8; ++d) {
        int t = (int)((tick * 2 + d * 7) % 22);
        float tf = (float)t / 22.0f;
        int side = (d % 2 == 0) ? 1 : -1;
        int px = sx + side * (int)(tf * (7 + (d % 4) * 2));
        int py = top_y - (int)(15.0f * (1.0f - (tf - 0.35f) * (tf - 0.35f) * 2.3f));
        put_pixel_alpha(rc, px, py, COLOR_RGB(245, 255, 255), (uint8_t)(220 - t * 6));
    }
}

typedef enum {
    PERSON_POSE_IDLE = 0,
    PERSON_POSE_WALK,
    PERSON_POSE_SWING,
    PERSON_POSE_CELEBRATE,
    PERSON_POSE_DRINK,
    PERSON_POSE_FIGHT,
    PERSON_POSE_DANCE
} SimPersonPose;

/* Articulated Shaded 2.5D SimGolf Character Renderer (Golfers, Caddies, Shack Kids, Ravers) */
static void draw_simgolf_person(RenderContext *rc, int32_t sx, int32_t sy,
                                uint32_t shirt_col, uint32_t pants_col, uint32_t hat_col,
                                uint32_t skin_col, SimPersonPose pose, uint32_t frame,
                                uint8_t facing, bool has_club, bool has_bag,
                                uint32_t glow_col, int32_t item_depth, bool shadow,
                                int32_t scale_pct) {
    if (shadow) {
        draw_drop_shadow(rc, sx, sy, (9 * scale_pct) / 100, (4 * scale_pct) / 100, 128);
    }

    int32_t s = scale_pct;
    int face_dir = (facing >= 128) ? -1 : 1;
    int bob = 0;
    int stride = 0;
    int l_arm_dx = -5, l_arm_dy = -14;
    int r_arm_dx = 5, r_arm_dy = -14;
    int club_tip_dx = 8 * face_dir, club_tip_dy = -2;

    if (pose == PERSON_POSE_WALK) {
        int cyc = (int)(frame % 6);
        int sin_lut[6] = { -3, -1, 2, 3, 1, -2 };
        stride = sin_lut[cyc];
        bob = (cyc == 1 || cyc == 4) ? -2 : 0;
        l_arm_dx = -4 - stride / 2; l_arm_dy = -13 + bob;
        r_arm_dx = 4 + stride / 2;  r_arm_dy = -13 + bob;
    } else if (pose == PERSON_POSE_SWING) {
        int phase = (int)(frame % 4);
        if (phase == 0) {
            /* Backswing coiled high */
            l_arm_dx = -4 * face_dir; l_arm_dy = -22;
            r_arm_dx = -6 * face_dir; r_arm_dy = -21;
            club_tip_dx = -13 * face_dir; club_tip_dy = -34;
        } else if (phase == 1) {
            /* Downswing strike */
            l_arm_dx = 1 * face_dir; l_arm_dy = -12;
            r_arm_dx = 3 * face_dir; r_arm_dy = -12;
            club_tip_dx = 9 * face_dir; club_tip_dy = 0;
        } else {
            /* High follow-through */
            l_arm_dx = 5 * face_dir; l_arm_dy = -23;
            r_arm_dx = 3 * face_dir; r_arm_dy = -24;
            club_tip_dx = -6 * face_dir; club_tip_dy = -36;
        }
    } else if (pose == PERSON_POSE_CELEBRATE) {
        bob = ((frame % 2) == 0) ? -3 : 0;
        l_arm_dx = -6; l_arm_dy = -25 + bob;
        r_arm_dx = 6;  r_arm_dy = -26 + bob;
    } else if (pose == PERSON_POSE_DRINK) {
        l_arm_dx = -4; l_arm_dy = -13;
        r_arm_dx = 3;  r_arm_dy = -21;
    } else if (pose == PERSON_POSE_FIGHT) {
        int jab = (int)(frame % 2);
        bob = jab ? -1 : 0;
        stride = jab ? 2 : -2;
        l_arm_dx = jab ? -9 : -3; l_arm_dy = -18;
        r_arm_dx = jab ? 9 : 4;   r_arm_dy = -17 - jab * 2;
    } else if (pose == PERSON_POSE_DANCE) {
        int beat = (int)((frame / 2) % 4);
        bob = (beat & 1) ? -2 : 0;
        l_arm_dx = -6; l_arm_dy = (beat < 2) ? -24 + bob : -17 + bob;
        r_arm_dx = 6;  r_arm_dy = (beat < 2) ? -17 + bob : -24 + bob;
    }

    int32_t hip_y = sy - (10 * s) / 100 + bob;
    int32_t sh_y  = sy - (20 * s) / 100 + bob;
    int32_t hd_y  = sy - (25 * s) / 100 + bob;

    /* Depth occlusion helper via draw_circle_filled / draw_line_thick */
    (void)item_depth;

    /* Carry golf bag on back if caddying */
    if (has_bag) {
        int bag_x = sx - face_dir * ((5 * s) / 100);
        draw_line_thick(rc, bag_x, sy - (8 * s) / 100 + bob, bag_x - face_dir * 3, sy - (24 * s) / 100 + bob,
                        COLOR_RGB(40, 95, 55), 255, 2);
        put_pixel_alpha(rc, bag_x - face_dir * 3, sy - (26 * s) / 100 + bob, COLOR_RGB(215, 220, 230), 255);
        put_pixel_alpha(rc, bag_x - face_dir * 4, sy - (26 * s) / 100 + bob, COLOR_RGB(230, 80, 70), 255);
    }

    /* Legs & shoes */
    int32_t lx = sx - (3 * s) / 100 - (stride * s) / 180;
    int32_t rx_p = sx + (3 * s) / 100 + (stride * s) / 180;
    draw_line_thick(rc, sx - 2, hip_y, lx, sy - 2, shade_color(pants_col, 0.88f), 255, 1);
    draw_line_thick(rc, sx + 2, hip_y, rx_p, sy - 2, pants_col, 255, 1);
    draw_circle_filled(rc, lx, sy - 1, 2, COLOR_RGB(238, 240, 244), 255);
    draw_circle_filled(rc, rx_p, sy - 1, 2, COLOR_RGB(238, 240, 244), 255);

    /* Shaded polo torso + belt */
    draw_rect(rc, sx - (4 * s) / 100, hip_y - 1, (9 * s) / 100, 2, COLOR_RGB(55, 38, 26));
    for (int ty = sh_y; ty < hip_y; ++ty) {
        int tw = (4 * s) / 100;
        draw_rect(rc, sx - tw, ty, tw + 1, 1, shade_color(shirt_col, 1.08f));
        draw_rect(rc, sx + 1, ty, tw, 1, shade_color(shirt_col, 0.82f));
    }

    /* Arms */
    draw_line_thick(rc, sx - (4 * s) / 100, sh_y + 2, sx + (l_arm_dx * s) / 100, sy + (l_arm_dy * s) / 100 + bob,
                    shade_color(shirt_col, 0.90f), 255, 1);
    draw_circle_filled(rc, sx + (l_arm_dx * s) / 100, sy + (l_arm_dy * s) / 100 + bob, 2, skin_col, 255);

    /* Head + shaded face + visor/cap */
    int32_t hr = (4 * s) / 100;
    if (hr < 3) hr = 3;
    draw_circle_filled(rc, sx, hd_y, hr, COLOR_RGB(30, 25, 22), 255);
    draw_circle_filled(rc, sx, hd_y, hr - 1, skin_col, 255);
    draw_circle_filled(rc, sx, hd_y - hr / 2 - 1, hr, hat_col, 255);
    draw_rect(rc, sx + (face_dir > 0 ? 0 : -hr - 1), hd_y - 2, hr + 2, 2, shade_color(hat_col, 0.78f));

    /* Front arm + prop (club / drink / glowsticks) */
    int32_t r_hx = sx + (r_arm_dx * s) / 100;
    int32_t r_hy = sy + (r_arm_dy * s) / 100 + bob;
    draw_line_thick(rc, sx + (4 * s) / 100, sh_y + 2, r_hx, r_hy, shade_color(shirt_col, 1.05f), 255, 1);
    draw_circle_filled(rc, r_hx, r_hy, 2, skin_col, 255);

    if (has_club) {
        int32_t cx = sx + (club_tip_dx * s) / 100;
        int32_t cy = sy + (club_tip_dy * s) / 100;
        draw_line_thick(rc, r_hx, r_hy, cx, cy, COLOR_RGB(215, 222, 232), 255, 0);
        draw_circle_filled(rc, cx, cy, 2, COLOR_RGB(70, 76, 86), 255);
    }
    if (pose == PERSON_POSE_DRINK) {
        draw_rect(rc, r_hx - 1, r_hy - 4, 3, 4, COLOR_RGB(225, 45, 45));
    }
    if (glow_col != 0) {
        int32_t l_hx = sx + (l_arm_dx * s) / 100;
        int32_t l_hy = sy + (l_arm_dy * s) / 100 + bob;
        draw_circle_filled(rc, l_hx, l_hy - 2, 2, glow_col, 235);
        draw_circle_filled(rc, r_hx, r_hy - 2, 2, COLOR_RGB(255, 65, 210), 235);
    }
    if (pose == PERSON_POSE_FIGHT && (frame % 3 == 0)) {
        draw_text(rc, sx - 16, hd_y - 16, "*POW!*", COLOR_RGB(255, 235, 80), true);
    }
}

/* Smooth 3D Parabolic Trajectory Preview & Live Trail Ribbon (SimGolf Signature!) */
static void render_trajectory_preview(RenderContext *rc, const GolfState *gs) {
    int32_t bsx, bsy;
    world_to_screen_fixed(gs->ball.x, gs->ball.y, gs->ball.ground_z, rc->camera_x, rc->camera_y, &bsx, &bsy);

    fixed gz_aim = golf_get_ground_z_fixed(gs, gs->aim_target_x, gs->aim_target_y);
    int32_t asx, asy;
    world_to_screen_fixed(gs->aim_target_x, gs->aim_target_y, gz_aim, rc->camera_x, rc->camera_y, &asx, &asy);

    const ClubData *cd = golf_get_club_data(gs->current_club);
    float peak_px = 0.0f;
    if (!cd->is_putter) {
        float dist_tiles = (float)gs->aim_distance_yds / (float)YARDS_PER_TILE;
        peak_px = 14.0f + dist_tiles * 3.1f;
        if (peak_px > 125.0f) peak_px = 125.0f;
        if (gs->shot_shape == SHOT_HIGH_LOB) peak_px *= 1.45f;
        else if (gs->shot_shape == SHOT_LOW_PUNCH) peak_px *= 0.45f;
    }

    int32_t prev_ax = bsx, prev_ay = bsy;
    int32_t prev_gx = bsx, prev_gy = bsy;
    const int STEPS = 28;
    for (int i = 1; i <= STEPS; ++i) {
        float t = (float)i / (float)STEPS;
        /* Bezier/sine lateral bend for DRAW / FADE */
        float bend = sinf(t * (float)M_PI);
        float lat_px = 0.0f;
        if (gs->shot_shape == SHOT_DRAW) lat_px = -bend * 18.0f;
        else if (gs->shot_shape == SHOT_FADE) lat_px = bend * 18.0f;

        float dx_s = (float)(asx - bsx);
        float dy_s = (float)(asy - bsy);
        float len_s = sqrtf(dx_s * dx_s + dy_s * dy_s) + 1.0f;
        float nx_s = -dy_s / len_s;
        float ny_s = dx_s / len_s;

        int32_t cur_gx = bsx + (int32_t)(dx_s * t + nx_s * lat_px);
        int32_t cur_gy = bsy + (int32_t)(dy_s * t + ny_s * lat_px);
        int32_t cur_ax = cur_gx;
        int32_t cur_ay = cur_gy - (int32_t)(4.0f * peak_px * t * (1.0f - t));

        if (!cd->is_putter && peak_px > 4.0f && (i & 1) == 0) {
            draw_line_thick(rc, prev_gx, prev_gy, cur_gx, cur_gy, COLOR_RGB(16, 26, 18), 42, 1);
        }
        uint32_t arc_col = (i > STEPS - 5) ? COLOR_RGB(255, 225, 85) : COLOR_RGB(245, 250, 255);
        draw_line_thick(rc, prev_ax, prev_ay, cur_ax, cur_ay, arc_col, 220, 1);
        prev_ax = cur_ax; prev_ay = cur_ay;
        prev_gx = cur_gx; prev_gy = cur_gy;
    }
}

static void render_live_ball_trail(RenderContext *rc, const fixed *tx, const fixed *ty, const fixed *tz,
                                   int32_t count, fixed end_x, fixed end_y, fixed end_z) {
    if (count <= 0) return;
    int32_t px0, py0, px1, py1;
    world_to_screen_fixed(tx[0], ty[0], tz[0], rc->camera_x, rc->camera_y, &px0, &py0);
    for (int i = 1; i < count; ++i) {
        world_to_screen_fixed(tx[i], ty[i], tz[i], rc->camera_x, rc->camera_y, &px1, &py1);
        uint8_t al = (uint8_t)(80 + (i * 170) / (count + 1));
        draw_line_thick(rc, px0, py0, px1, py1, COLOR_RGB(255, 255, 240), al, 1);
        px0 = px1; py0 = py1;
    }
    world_to_screen_fixed(end_x, end_y, end_z, rc->camera_x, rc->camera_y, &px1, &py1);
    draw_line_thick(rc, px0, py0, px1, py1, COLOR_RGB(255, 255, 255), 245, 1);
}

/* Render Georgian Neoclassical Luxury Clubhouse (140x95) */
static void render_clubhouse(RenderContext *rc, int32_t sx, int32_t sy) {
    int b_w = 130;
    int b_h = 85;
    int base_x = sx - 32;
    int base_y = sy - 52;
    
    /* Soft Ground Drop Shadow */
    draw_drop_shadow(rc, base_x + 65, base_y + 68, 58, 24, 150);
    
    /* Main Building Blocks (Colonial clapboard & brick) */
    for (int y = 0; y < b_h; ++y) {
        for (int x = 0; x < b_w; ++x) {
            int px = base_x + x;
            int py = base_y + y;
            if (px < 0 || px >= rc->width || py < 0 || py >= rc->height) continue;
            
            uint32_t col = 0;
            
            /* Slate Roof Gables (Pitched hipped slate roof with dormers) */
            if (y < 34) {
                int peak_x = 65;
                if (abs(x - peak_x) <= (y + 1) * 2) {
                    int shingle = (y % 3 == 0) ? -22 : 12;
                    col = COLOR_RGB(58 + shingle, 68 + shingle, 84 + shingle);
                    /* Dormer windows in roof */
                    if (y >= 14 && y <= 26 && ((x >= 38 && x <= 46) || (x >= 84 && x <= 92))) {
                        col = (x == 42 || x == 88 || y == 20) ? COLOR_RGB(42, 46, 52) : COLOR_RGB(245, 218, 125);
                    }
                }
            }
            /* Twin Brick Chimneys with terracotta flue pots */
            if ((x >= 24 && x <= 32) || (x >= 98 && x <= 106)) {
                if (y >= 8 && y <= 40) {
                    int brick = ((x ^ y) & 2) ? 16 : -16;
                    col = COLOR_RGB(168 + brick, 64 + brick, 46);
                    if (y <= 11) col = COLOR_RGB(215, 125, 65); /* Terracotta pot */
                }
            }
            /* White Weatherboard Walls & Portico */
            if (y >= 34 && y <= 66 && x >= 18 && x <= 112) {
                int board = (y % 4 == 0) ? -18 : 8;
                col = COLOR_RGB(236 + board, 238 + board, 242 + board);
                
                /* Neoclassical Portico Entrance (x = 52..78) */
                if (x >= 52 && x <= 78) {
                    if (y >= 34 && y <= 42) col = COLOR_RGB(248, 250, 252); /* Triangular pediment */
                    if ((x >= 54 && x <= 56) || (x >= 74 && x <= 76)) col = COLOR_RGB(248, 250, 252); /* Columns */
                }
                
                /* Leaded French Windows with Warm Amber Interior Light */
                if (y >= 44 && y <= 58 && ((x >= 28 && x <= 42) || (x >= 88 && x <= 102))) {
                    col = COLOR_RGB(248, 218, 122); /* Warm Amber Glow */
                    if (x == 35 || x == 95 || y == 51) col = COLOR_RGB(45, 50, 56); /* Window Mullion */
                }
                /* Window Flower Boxes with Red Geraniums */
                if (y >= 59 && y <= 62 && ((x >= 26 && x <= 44) || (x >= 86 && x <= 104))) {
                    col = (x % 3 == 0) ? COLOR_RGB(225, 42, 42) : COLOR_RGB(52, 115, 45);
                }
                /* Grand Mahogany Entrance Door */
                if (y >= 50 && y <= 66 && x >= 59 && x <= 71) {
                    col = COLOR_RGB(98, 48, 26);
                }
            }
            /* Stone Terrace Veranda & Steps */
            if (y > 66 && y <= 78 && x >= 12 && x <= 118) {
                col = COLOR_RGB(188, 178, 162);
                if (y == 70 || y == 74 || y == 78) col = COLOR_RGB(125, 115, 102); /* Steps */
            }
            /* Striped Patio Umbrella on Veranda */
            if (y >= 54 && y <= 65 && x >= 105 && x <= 122) {
                int u_dx = x - 114;
                if (abs(u_dx) <= (y - 54) + 1) {
                    col = (u_dx % 4 == 0) ? COLOR_RGB(225, 45, 45) : COLOR_RGB(245, 245, 250);
                }
            }
            
            if (col != 0) {
                rc->framebuffer[py * rc->width + px] = col;
            }
        }
    }
    
    /* Club Pennant Flag on Rooftop Cupola */
    int flag_x = base_x + 65;
    int flag_y = base_y + 4;
    draw_rect(rc, flag_x, flag_y - 14, 1, 16, COLOR_RGB(225, 230, 235));
    draw_rect(rc, flag_x + 1, flag_y - 14, 12, 7, COLOR_RGB(220, 42, 42));
}

/* Modern Minimap Radar (Docked cleanly under Top-Right Metric Pills when enabled) */
static void render_minimap(RenderContext *rc, const GolfState *gs) {
    int mm_x = rc->width - 170;
    int mm_y = 114;
    int mm_w = 156;
    int mm_h = 130;
    
    /* Glass backing */
    draw_rect_alpha(rc, mm_x, mm_y, mm_w, mm_h, COLOR_RGB(18, 26, 34), 215);
    draw_rect_border(rc, mm_x, mm_y, mm_w, mm_h, COLOR_RGB(70, 95, 125));
    draw_text(rc, mm_x + 8, mm_y + 6, "COURSE RADAR", COLOR_RGB(215, 185, 95), true);
    
    int map_x = mm_x + 8;
    int map_y = mm_y + 24;
    int mw = 140;
    int mh = 98;
    
    for (int gy = 0; gy < GRID_H; ++gy) {
        int py = map_y + (gy * mh) / GRID_H;
        for (int gx = 0; gx < GRID_W; ++gx) {
            int px = map_x + (gx * mw) / GRID_W;
            const GolfTile *t = &gs->grid[gx][gy];
            uint32_t c = COLOR_RGB(35, 75, 40); /* rough */
            if (t->surface == SURF_FAIRWAY) c = COLOR_RGB(65, 155, 65);
            else if (t->surface == SURF_GREEN) c = COLOR_RGB(115, 225, 85);
            else if (t->surface == SURF_SAND) c = COLOR_RGB(215, 195, 125);
            else if (t->surface == SURF_WATER) c = COLOR_RGB(45, 115, 195);
            else if (t->surface == SURF_CARTPATH) c = COLOR_RGB(155, 155, 150);
            else if (t->surface == SURF_BRIDGE) c = COLOR_RGB(145, 95, 55);
            else if (t->surface == SURF_TEE) c = COLOR_RGB(95, 185, 55);
            rc->framebuffer[py * rc->width + px] = c;
        }
    }
    
    /* Pin blip (Red) */
    if (gs->has_pin) {
        int px = map_x + (gs->pin_gx * mw) / GRID_W;
        int py = map_y + (gs->pin_gy * mh) / GRID_H;
        draw_rect(rc, px - 1, py - 1, 3, 3, COLOR_RGB(245, 45, 45));
    }
    
    /* Player / Ball blip (Yellow) */
    int bx = map_x + (FROM_FIXED(gs->ball.x) * mw) / GRID_W;
    int by = map_y + (FROM_FIXED(gs->ball.y) * mh) / GRID_H;
    draw_rect(rc, bx - 1, by - 1, 3, 3, COLOR_RGB(255, 235, 45));
}

/* ========================================================================= */
/* DRAWABLE ENTITY LIST & DEPTH-SORTED RENDERING SYSTEM                      */
/* ========================================================================= */

typedef enum {
    DRAWABLE_CLUBHOUSE,
    DRAWABLE_BRIDGE,
    DRAWABLE_FEATURE,
    DRAWABLE_FLAGSTICK,
    DRAWABLE_SPECTATOR,
    DRAWABLE_CADDY,
    DRAWABLE_GOLFER,
    DRAWABLE_RIVAL,
    DRAWABLE_BALL,
    DRAWABLE_RIVAL_BALL,
    DRAWABLE_BEV_CART,
    DRAWABLE_GOPHER_HOLE,
    DRAWABLE_GOPHER,
    DRAWABLE_CARL,
    DRAWABLE_TNT_BOX,
    DRAWABLE_TUMBLEWEED,
    DRAWABLE_SEA_MONSTER,
    DRAWABLE_RANGER,
    DRAWABLE_SHACK_KID,
    DRAWABLE_BURNING_MAN,
    DRAWABLE_FESTIVAL_GOER
} DrawableType;

typedef struct {
    int32_t sort_key;     /* Continuous depth (world fx + fy) */
    DrawableType type;
    int32_t gx, gy;
    int32_t data;         /* feature type or spectator index */
    int32_t foot_sx;      /* Foot anchor screen X */
    int32_t foot_sy;      /* Foot anchor screen Y */
} DrawableItem;

#define MAX_DRAWABLES 4096
static DrawableItem s_drawables[MAX_DRAWABLES];
static int s_drawable_count = 0;

static int compare_drawables(const void *a, const void *b) {
    const DrawableItem *da = (const DrawableItem *)a;
    const DrawableItem *db = (const DrawableItem *)b;
    if (da->sort_key < db->sort_key) return -1;
    if (da->sort_key > db->sort_key) return 1;
    return 0;
}

/* Blit Sprite Pixels with Depth Occlusion Check */
static void blit_sprite_depth(RenderContext *rc, int32_t sp_x, int32_t sp_y, int32_t w, int32_t h,
                              const uint32_t *sprite, int32_t item_depth) {
    for (int py = 0; py < h; ++py) {
        int f_py = sp_y + py;
        if (f_py < 0 || f_py >= rc->height) continue;
        for (int px = 0; px < w; ++px) {
            int f_px = sp_x + px;
            if (f_px < 0 || f_px >= rc->width) continue;
            uint32_t col = sprite[py * w + px];
            if (col == 0) continue;
            
            /* Depth occlusion test: only occluded if a foreground hill/cliff is higher depth */
            int idx = f_py * rc->width + f_px;
            if (item_depth + 48 >= rc->depth_buffer[idx]) {
                rc->framebuffer[idx] = col;
            }
        }
    }
}

/* ========================================================================= */
/* THEMED ENTITIES & SCENERY RENDERERS                                       */
/* ========================================================================= */

/* Procedural fallback cactus & castle removed (replaced by crisp SimSprite art in sim_sprites.h) */

/* Old flat procedural rocks/trees/effigy replaced by 2.5D mid-2000s SimSprites in sim_sprites.h */

static void render_tumbleweed(RenderContext *rc, int32_t sx, int32_t sy, int rot, int32_t depth) {
    int rad = 11;
    draw_drop_shadow(rc, sx, sy, 10, 5, 110);
    
    for (int dy = -rad; dy <= rad; ++dy) {
        int py = sy - rad + dy;
        if (py < 0 || py >= rc->height) continue;
        for (int dx = -rad; dx <= rad; ++dx) {
            int px = sx + dx;
            if (px < 0 || px >= rc->width) continue;
            
            int d2 = dx * dx + dy * dy;
            if (d2 <= rad * rad) {
                float rad_ang = (float)rot * 0.01745f;
                int rx = (int)(cosf(rad_ang) * dx - sinf(rad_ang) * dy);
                int ry = (int)(sinf(rad_ang) * dx + cosf(rad_ang) * dy);
                
                bool is_twig = ((abs(rx * 7 + ry * 13) % 9) <= 2) || (d2 >= (rad - 2) * (rad - 2));
                if (is_twig) {
                    int light = (dy < -2) ? 18 : ((dy > 3) ? -18 : 0);
                    int r = 195 + light;
                    int g = 160 + light;
                    int b = 105 + light;
                    int idx = py * rc->width + px;
                    if (depth >= rc->depth_buffer[idx] - 12) {
                        rc->framebuffer[idx] = COLOR_RGB(r, g, b);
                    }
                }
            }
        }
    }
}

/* Valkenvania & La Playa foliage & monuments now use dedicated SimSprites in sim_sprites.h */

/* Castle Dracula uses SIM_SPR_CASTLE SimSprite */

static void render_raver(RenderContext *rc, int32_t sx, int32_t sy, int32_t pass_out_timer, uint32_t tick_count, int32_t depth) {
    (void)depth;
    if (pass_out_timer > 0) {
        draw_drop_shadow(rc, sx, sy, 14, 6, 120);
        for (int dx = -10; dx <= 10; ++dx) {
            for (int dy = -4; dy <= 2; ++dy) {
                int px = sx + dx, py = sy + dy;
                if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                    uint32_t c = (dx < -4) ? COLOR_RGB(255, 60, 180) : ((dx < 4) ? COLOR_RGB(40, 230, 255) : COLOR_RGB(45, 45, 55));
                    rc->framebuffer[py * rc->width + px] = c;
                }
            }
        }
        draw_rect(rc, sx - 13, sy - 5, 4, 4, COLOR_RGB(255, 230, 40));
        int z_float = (tick_count / 14) % 4;
        draw_text(rc, sx + 4 + z_float, sy - 16 - z_float * 2, "Zzz...", COLOR_RGB(255, 255, 180), true);
        return;
    }
    
    draw_drop_shadow(rc, sx, sy, 10, 5, 120);
    int step = (tick_count / 10) % 2;
    int arm_y = step ? -3 : 2;
    
    draw_rect(rc, sx - 6, sy - 28, 12, 3, COLOR_RGB(255, 235, 40));
    draw_rect(rc, sx - 7, sy - 27, 3, 6, COLOR_RGB(255, 235, 40));
    draw_rect(rc, sx + 5, sy - 27, 3, 6, COLOR_RGB(255, 235, 40));
    
    draw_rect(rc, sx - 4, sy - 25, 8, 7, COLOR_RGB(245, 205, 175));
    draw_rect(rc, sx - 4, sy - 23, 8, 2, COLOR_RGB(20, 20, 25));
    
    draw_rect(rc, sx - 9, sy - 18 + arm_y, 4, 3, COLOR_RGB(0, 255, 220));
    draw_rect(rc, sx + 6, sy - 18 - arm_y, 4, 3, COLOR_RGB(255, 40, 180));
    
    uint32_t shirt_col = (step == 0) ? COLOR_RGB(255, 40, 180) : COLOR_RGB(40, 240, 220);
    draw_rect(rc, sx - 4, sy - 18, 9, 10, shirt_col);
    
    draw_rect(rc, sx - 4, sy - 8, 4, 5, COLOR_RGB(45, 55, 65));
    draw_rect(rc, sx + 1, sy - 8, 4, 5, COLOR_RGB(45, 55, 65));
    draw_rect(rc, sx - 5, sy - 3, 4, 3, COLOR_RGB(255, 255, 255));
    draw_rect(rc, sx + 2, sy - 3, 4, 3, COLOR_RGB(255, 255, 255));
    
    const char *rmsg = "UNCE UNCE!";
    int bub_w = 92, bub_h = 18;
    int bub_x = sx - bub_w / 2;
    int bub_y = sy - 46;
    draw_rect(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(255, 255, 255));
    draw_rect_border(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(40, 40, 45));
    draw_text(rc, bub_x + 6, bub_y + 5, rmsg, COLOR_RGB(220, 20, 140), false);
}

static void render_police_cart(RenderContext *rc, int32_t sx, int32_t sy, uint32_t tick_count, int32_t depth) {
    int w = 44, h = 36;
    int base_x = sx - w / 2;
    int base_y = sy - h + 4;
    draw_drop_shadow(rc, sx, sy, 22, 10, 140);
    
    for (int y = 0; y < h; ++y) {
        int py = base_y + y;
        if (py < 0 || py >= rc->height) continue;
        for (int x = 0; x < w; ++x) {
            int px = base_x + x;
            if (px < 0 || px >= rc->width) continue;
            
            uint32_t col = 0;
            if (y >= 26 && ((x >= 6 && x <= 12) || (x >= 28 && x <= 34))) {
                col = (y == 29 && (x == 9 || x == 31)) ? COLOR_RGB(180, 185, 190) : COLOR_RGB(30, 32, 35);
            }
            else if (y >= 18 && y <= 27 && x >= 4 && x <= 36) {
                col = (x >= 14 && x <= 26) ? COLOR_RGB(245, 248, 252) : COLOR_RGB(28, 56, 138);
                if (x == 5 && y >= 20 && y <= 22) col = COLOR_RGB(255, 235, 140);
            }
            else if (y >= 6 && y <= 9 && x >= 8 && x <= 34) {
                col = COLOR_RGB(240, 245, 250);
            }
            else if ((x == 10 || x == 32) && y >= 9 && y <= 18) {
                col = COLOR_RGB(60, 65, 70);
            }
            else if (y >= 2 && y <= 5 && x >= 17 && x <= 25) {
                bool strobe = ((tick_count / 8) % 2 == 0);
                if (x <= 20) col = strobe ? COLOR_RGB(255, 30, 30) : COLOR_RGB(80, 10, 10);
                else col = strobe ? COLOR_RGB(10, 30, 90) : COLOR_RGB(30, 120, 255);
            }
            
            if (col != 0) {
                int idx = py * rc->width + px;
                if (depth >= rc->depth_buffer[idx] - 12) {
                    rc->framebuffer[idx] = col;
                }
            }
        }
    }
    
    draw_rect(rc, sx - 2, sy - 24, 6, 6, COLOR_RGB(245, 205, 175));
    draw_rect(rc, sx - 3, sy - 26, 8, 3, COLOR_RGB(22, 45, 110));
    draw_rect(rc, sx, sy - 25, 2, 2, COLOR_RGB(255, 215, 60));
    draw_text(rc, sx - 16, sy + 7, "POLICE", COLOR_RGB(255, 225, 90), true);
}

static void render_zombie(RenderContext *rc, int32_t sx, int32_t sy, int anim_f, int32_t depth) {
    (void)depth;
    draw_drop_shadow(rc, sx, sy, 12, 5, 130);
    int step = (anim_f % 2);
    
    draw_rect(rc, sx - 4, sy - 26, 8, 8, COLOR_RGB(95, 138, 85));
    draw_rect(rc, sx - 3, sy - 24, 2, 2, COLOR_RGB(255, 245, 60));
    draw_rect(rc, sx + 1, sy - 24, 2, 2, COLOR_RGB(255, 245, 60));
    draw_rect(rc, sx - 2, sy - 20, 4, 1, COLOR_RGB(45, 25, 25));
    
    draw_rect(rc, sx - 8, sy - 18, 5, 3, COLOR_RGB(95, 138, 85));
    draw_rect(rc, sx + 4, sy - 18, 5, 3, COLOR_RGB(95, 138, 85));
    
    draw_rect(rc, sx - 4, sy - 18, 9, 10, COLOR_RGB(52, 42, 60));
    
    draw_rect(rc, sx - 4, sy - 8, 3, step ? 6 : 4, COLOR_RGB(38, 32, 44));
    draw_rect(rc, sx + 1, sy - 8, 3, step ? 4 : 6, COLOR_RGB(38, 32, 44));
    
    draw_text(rc, sx - 20, sy - 36, "BRAAAINS!", COLOR_RGB(165, 225, 140), true);
}

static void render_ash_williams(RenderContext *rc, int32_t sx, int32_t sy, CarlState state, uint32_t tick_count, int32_t depth) {
    (void)depth;
    draw_drop_shadow(rc, sx, sy, 14, 6, 140);
    
    draw_rect(rc, sx - 4, sy - 28, 8, 4, COLOR_RGB(65, 45, 30));
    draw_rect(rc, sx - 4, sy - 24, 8, 7, COLOR_RGB(245, 205, 175));
    draw_rect(rc, sx + 1, sy - 22, 2, 3, COLOR_RGB(185, 30, 30));
    
    draw_rect(rc, sx - 5, sy - 17, 10, 10, COLOR_RGB(45, 95, 165));
    draw_rect(rc, sx - 4, sy - 16, 2, 8, COLOR_RGB(115, 65, 35));
    draw_rect(rc, sx + 2, sy - 16, 2, 8, COLOR_RGB(115, 65, 35));
    
    draw_rect(rc, sx - 5, sy - 7, 4, 6, COLOR_RGB(95, 75, 50));
    draw_rect(rc, sx + 1, sy - 7, 4, 6, COLOR_RGB(95, 75, 50));
    draw_rect(rc, sx - 6, sy - 1, 5, 3, COLOR_RGB(40, 30, 22));
    draw_rect(rc, sx + 1, sy - 1, 5, 3, COLOR_RGB(40, 30, 22));
    
    draw_rect(rc, sx + 5, sy - 16, 8, 5, COLOR_RGB(215, 35, 30));
    draw_rect(rc, sx + 13, sy - 15, 9, 3, COLOR_RGB(180, 185, 195));
    if ((tick_count / 3) % 2 == 0) {
        draw_rect(rc, sx + 15, sy - 17, 3, 2, COLOR_RGB(255, 235, 120));
    }
    
    draw_rect(rc, sx - 9, sy - 14, 5, 3, COLOR_RGB(115, 65, 35));
    draw_rect(rc, sx - 15, sy - 13, 7, 2, COLOR_RGB(60, 65, 70));
    
    const char *ash_msg = "THIS IS MY BOOMSTICK!";
    if (state == CARL_STATE_CELEBRATING) ash_msg = "GROOVY! LOL";
    int bub_w = (int)strlen(ash_msg) * 8 + 16;
    int bub_h = 20;
    int bub_x = sx - bub_w / 2;
    int bub_y = sy - 56;
    draw_rect(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(255, 255, 255));
    draw_rect_border(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(35, 45, 55));
    draw_text(rc, bub_x + 8, bub_y + 6, ash_msg, COLOR_RGB(30, 45, 75), false);
}

static void render_sea_monster(RenderContext *rc, int32_t sx, int32_t sy, int state, uint32_t tick_count, int32_t depth) {
    (void)depth;
    if (state == 1) {
        for (int r = 8; r <= 16; r += 4) {
            int wave = (int)(sinf((float)tick_count * 0.15f) * 2.0f);
            draw_rect_alpha(rc, sx - r - wave, sy - r / 2, (r + wave) * 2, r, COLOR_RGB(70, 110, 160), 120);
        }
        draw_rect(rc, sx - 6, sy - 8, 12, 6, COLOR_RGB(25, 75, 65));
        draw_rect(rc, sx - 3, sy - 12, 6, 4, COLOR_RGB(20, 65, 55));
        draw_rect(rc, sx - 4, sy - 7, 2, 2, COLOR_RGB(255, 245, 50));
        draw_rect(rc, sx + 2, sy - 7, 2, 2, COLOR_RGB(255, 245, 50));
    } else if (state == 2) {
        int th = 42;
        for (int y = 0; y < th; ++y) {
            int py = sy - y;
            if (py < 0 || py >= rc->height) continue;
            int curve_x = (int)(sinf((float)y * 0.12f) * 9.0f);
            int half_w = 6 - (y * 4 / th);
            if (half_w < 2) half_w = 2;
            for (int dx = -half_w; dx <= half_w; ++dx) {
                int px = sx + curve_x + dx;
                if (px < 0 || px >= rc->width) continue;
                uint32_t col = (dx == half_w) ? COLOR_RGB(240, 220, 200) : COLOR_RGB(75, 35, 95);
                rc->framebuffer[py * rc->width + px] = col;
            }
        }
        for (int i = 0; i < 8; ++i) {
            int sp_x = sx - 12 + (i * 3);
            int sp_y = sy - 2 + (i % 3);
            if (sp_x >= 0 && sp_x < rc->width && sp_y >= 0 && sp_y < rc->height) {
                rc->framebuffer[sp_y * rc->width + sp_x] = COLOR_RGB(240, 248, 255);
            }
        }
        draw_text(rc, sx - 35, sy - th - 14, "LEVIATHAN SWIPE!", COLOR_RGB(165, 225, 255), true);
    }
}

static void render_ranger(RenderContext *rc, const GolfState *gs, int32_t sx, int32_t sy, int32_t depth) {
    int w = 44, h = 36;
    int base_x = sx - w / 2;
    int base_y = sy - h + 4;
    draw_drop_shadow(rc, sx, sy, 22, 10, 140);
    
    for (int y = 0; y < h; ++y) {
        int py = base_y + y;
        if (py < 0 || py >= rc->height) continue;
        for (int x = 0; x < w; ++x) {
            int px = base_x + x;
            if (px < 0 || px >= rc->width) continue;
            
            uint32_t col = 0;
            if (y >= 26 && ((x >= 6 && x <= 12) || (x >= 28 && x <= 34))) {
                col = (y == 29 && (x == 9 || x == 31)) ? COLOR_RGB(180, 185, 190) : COLOR_RGB(30, 32, 35);
            }
            else if (y >= 18 && y <= 27 && x >= 4 && x <= 36) {
                col = COLOR_RGB(185, 160, 120);
                if (x == 5 && y >= 20 && y <= 22) col = COLOR_RGB(255, 235, 140);
            }
            else if (y >= 6 && y <= 9 && x >= 8 && x <= 34) {
                col = COLOR_RGB(45, 75, 45);
            }
            else if ((x == 10 || x == 32) && y >= 9 && y <= 18) {
                col = COLOR_RGB(60, 65, 70);
            }
            
            if (col != 0) {
                int idx = py * rc->width + px;
                if (depth >= rc->depth_buffer[idx] - 12) {
                    rc->framebuffer[idx] = col;
                }
            }
        }
    }
    
    draw_rect(rc, sx - 2, sy - 24, 6, 6, COLOR_RGB(245, 205, 175));
    draw_rect(rc, sx - 5, sy - 27, 12, 3, COLOR_RGB(145, 115, 75));
    draw_rect(rc, sx - 3, sy - 30, 8, 4, COLOR_RGB(130, 100, 60));
    draw_rect(rc, sx - 3, sy - 18, 8, 7, COLOR_RGB(175, 145, 105));
    
    draw_text(rc, sx - 18, sy + 7, "RANGER", COLOR_RGB(255, 235, 90), true);
    
    if (gs->ranger.speech_timer > 0) {
        int bub_w = (int)strlen(gs->ranger.speech_msg) * 8 + 16;
        int bub_h = 22;
        int bub_x = sx - bub_w / 2;
        int bub_y = sy - 52;
        draw_rect(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(255, 255, 255));
        draw_rect_border(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(35, 45, 55));
        draw_text(rc, bub_x + 8, bub_y + 7, gs->ranger.speech_msg, COLOR_RGB(180, 30, 30), false);
    }
}

/* ========================================================================= */
/* WORLD RENDER PASS                                                         */
/* ========================================================================= */

/* ========================================================================= */
/* WORLD RENDER PASS: CONTINUOUS BACKDROP + SMOOTH SLOPED GOURAUD TERRAIN    */
/* ========================================================================= */

static inline uint32_t shade_color_256(uint32_t c, int32_t s256) {
    if (s256 == 256) return c;
    int32_t r = (((int32_t)(c >> 16) & 0xFF) * s256) >> 8;
    int32_t g = (((int32_t)(c >> 8) & 0xFF) * s256) >> 8;
    int32_t b = (((int32_t)c & 0xFF) * s256) >> 8;
    if (r > 255) r = 255; else if (r < 0) r = 0;
    if (g > 255) g = 255; else if (g < 0) g = 0;
    if (b > 255) b = 255; else if (b < 0) b = 0;
    return COLOR_RGB(r, g, b);
}

static inline uint32_t eval_surface_base(CourseTheme theme, SurfaceType surf,
                                         int32_t gx, int32_t gy, int32_t u256, int32_t v256,
                                         uint32_t hsh, uint32_t tick) {
    int32_t fine = (int32_t)(hsh & 7) - 4;
    if (surf == SURF_FAIRWAY) {
        int32_t stripe = (((gx - gy) * 256 + (u256 - v256)) >> 7) & 1;
        if (theme == THEME_LA_PLAYA) {
            return stripe ? COLOR_RGB(124 + fine, 142 + fine, 68) : COLOR_RGB(112 + fine, 130 + fine, 60);
        } else if (theme == THEME_VALKENVANIA) {
            return stripe ? COLOR_RGB(56 + fine, 112 + fine, 72) : COLOR_RGB(48 + fine, 98 + fine, 64);
        }
        return stripe ? COLOR_RGB(78 + fine, 188 + fine, 68) : COLOR_RGB(62 + fine, 166 + fine, 58);
    } else if (surf == SURF_GREEN) {
        int32_t stripe = ((gx * 256 + u256) >> 6) & 1;
        if (theme == THEME_LA_PLAYA) {
            return stripe ? COLOR_RGB(116 + fine, 182 + fine, 72) : COLOR_RGB(104 + fine, 168 + fine, 64);
        } else if (theme == THEME_VALKENVANIA) {
            return stripe ? COLOR_RGB(72 + fine, 142 + fine, 98) : COLOR_RGB(64 + fine, 128 + fine, 88);
        }
        return stripe ? COLOR_RGB(98 + fine, 210 + fine, 82) : COLOR_RGB(86 + fine, 196 + fine, 74);
    } else if (surf == SURF_TEE) {
        int32_t stripe = ((gy * 256 + v256) >> 6) & 1;
        return stripe ? COLOR_RGB(86 + fine, 195 + fine, 72) : COLOR_RGB(72 + fine, 178 + fine, 62);
    } else if (surf == SURF_SAND) {
        int32_t dune = ((u256 + v256) >> 5) & 1;
        int32_t grain = (int32_t)(hsh & 15) - 7;
        if (theme == THEME_VALKENVANIA) {
            return COLOR_RGB(154 + grain, 148 + grain, 134 + grain);
        }
        return dune ? COLOR_RGB(232 + grain / 2, 214 + grain / 2, 162 + grain / 2)
                    : COLOR_RGB(220 + grain / 2, 200 + grain / 2, 148 + grain / 2);
    } else if (surf == SURF_CARTPATH) {
        int32_t cob = (int32_t)(hsh & 31) - 15;
        return COLOR_RGB(168 + cob / 2, 168 + cob / 2, 162 + cob / 2);
    } else if (surf == SURF_WATER) {
        int32_t wave = ((gx * 128 + u256 / 2 + gy * 64 + (int32_t)(tick * 2)) >> 5) & 7;
        if (theme == THEME_LA_PLAYA) {
            return (wave == 0 && (hsh & 7) == 0) ? COLOR_RGB(108, 188, 212) : COLOR_RGB(52 + fine, 132 + fine, 162);
        } else if (theme == THEME_VALKENVANIA) {
            return (wave == 0 && (hsh & 7) == 0) ? COLOR_RGB(68, 86, 136) : COLOR_RGB(24 + fine / 2, 34 + fine / 2, 66);
        }
        return (wave == 0 && (hsh & 7) == 0) ? COLOR_RGB(115, 195, 235) : COLOR_RGB(38 + fine, 102 + fine, 152 + fine);
    }
    /* SURF_ROUGH */
    int32_t patch = (int32_t)(fast_hash2d((gx * 4 + (u256 >> 6)), (gy * 4 + (v256 >> 6))) & 15) - 7;
    if (theme == THEME_LA_PLAYA) {
        return COLOR_RGB(186 + patch + fine, 152 + patch + fine, 102 + fine);
    } else if (theme == THEME_VALKENVANIA) {
        return COLOR_RGB(48 + patch + fine, 62 + patch + fine, 56 + fine);
    }
    return COLOR_RGB(56 + patch + fine, 128 + patch + fine, 44 + fine);
}

static inline uint32_t shade_organic_tile_pixel(const GolfState *gs, int32_t gx, int32_t gy,
                                                SurfaceType surf, SurfaceType nN, SurfaceType nE, SurfaceType nS, SurfaceType nW,
                                                int32_t u256, int32_t v256, int32_t shade256, uint32_t tick) {
    uint32_t hsh = fast_hash2d((gx << 4) + (u256 >> 4), (gy << 4) + (v256 >> 4));
    int32_t jit = ((int32_t)(fast_hash2d((gx << 3) + (u256 >> 5), (gy << 3) + (v256 >> 5)) & 31) - 16);
    int32_t up = u256 + jit;
    int32_t vp = v256 + jit;
    if (up < 0) up = 0; else if (up > 255) up = 255;
    if (vp < 0) vp = 0; else if (vp > 255) vp = 255;

    SurfaceType eff = surf;
    int32_t collar_tint = 0;
    int32_t rim_darken = 0;

    if (surf == SURF_BRIDGE) {
        /* Bridge sits above water: render shimmering water + dark shadow underneath bridge span */
        eff = SURF_WATER;
        if (vp > 55 && vp < 200) rim_darken = 95;
    } else if (surf == SURF_WATER) {
        /* Feathered sandy shoreline bank where water touches land */
        int32_t min_d = 999;
        if (nN != SURF_WATER && nN != SURF_BRIDGE && vp < min_d) min_d = vp;
        if (nS != SURF_WATER && nS != SURF_BRIDGE && (255 - vp) < min_d) min_d = 255 - vp;
        if (nW != SURF_WATER && nW != SURF_BRIDGE && up < min_d) min_d = up;
        if (nE != SURF_WATER && nE != SURF_BRIDGE && (255 - up) < min_d) min_d = 255 - up;
        uint32_t wc = eval_surface_base(gs->theme, SURF_WATER, gx, gy, u256, v256, hsh, tick);
        if (min_d < 22) {
            uint32_t bank = COLOR_RGB(192, 182, 134);
            wc = blend_color(bank, wc, (min_d * 256) / 22);
        } else if (min_d < 56) {
            uint32_t shallow = (gs->theme == THEME_VALKENVANIA) ? COLOR_RGB(48, 66, 98) : COLOR_RGB(78, 172, 198);
            wc = blend_color(shallow, wc, ((min_d - 22) * 256) / 34);
        }
        return shade_color_256(wc, shade256);
    } else {
        /* Curved corner & edge neighbor organic blending */
        if (surf == SURF_SAND) {
            if ((nN != SURF_SAND && vp < 46) || (nW != SURF_SAND && up < 46)) {
                rim_darken = 56; /* Sunken NW sand bunker lip shadow */
            }
            /* Round outer corners back toward neighboring turf */
            if (nN != SURF_SAND && nW != SURF_SAND && up * up + vp * vp < 120 * 120) eff = nN;
            else if (nN != SURF_SAND && nE != SURF_SAND && (255 - up) * (255 - up) + vp * vp < 120 * 120) eff = nN;
            else if (nS != SURF_SAND && nW != SURF_SAND && up * up + (255 - vp) * (255 - vp) < 120 * 120) eff = nS;
            else if (nS != SURF_SAND && nE != SURF_SAND && (255 - up) * (255 - up) + (255 - vp) * (255 - vp) < 120 * 120) eff = nS;
        } else if (surf == SURF_ROUGH) {
            /* Fairway / Green / Cartpath curved extensions into rough */
            if (nN == SURF_GREEN && vp < 48) { eff = SURF_FAIRWAY; collar_tint = 1; }
            else if (nS == SURF_GREEN && vp > 208) { eff = SURF_FAIRWAY; collar_tint = 1; }
            else if (nW == SURF_GREEN && up < 48) { eff = SURF_FAIRWAY; collar_tint = 1; }
            else if (nE == SURF_GREEN && up > 208) { eff = SURF_FAIRWAY; collar_tint = 1; }
            else if (nN == SURF_FAIRWAY && nW == SURF_FAIRWAY && up + vp < 175) eff = SURF_FAIRWAY;
            else if (nN == SURF_FAIRWAY && nE == SURF_FAIRWAY && (255 - up) + vp < 175) eff = SURF_FAIRWAY;
            else if (nS == SURF_FAIRWAY && nW == SURF_FAIRWAY && up + (255 - vp) < 175) eff = SURF_FAIRWAY;
            else if (nS == SURF_FAIRWAY && nE == SURF_FAIRWAY && (255 - up) + (255 - vp) < 175) eff = SURF_FAIRWAY;
            else if (nN == SURF_FAIRWAY && vp < 54) eff = SURF_FAIRWAY;
            else if (nS == SURF_FAIRWAY && vp > 202) eff = SURF_FAIRWAY;
            else if (nW == SURF_FAIRWAY && up < 54) eff = SURF_FAIRWAY;
            else if (nE == SURF_FAIRWAY && up > 202) eff = SURF_FAIRWAY;
        } else if (surf == SURF_CARTPATH) {
            /* Keep center gravel path clean, feather outer edges into rough */
            int32_t dist_mid_u = abs(u256 - 128);
            int32_t dist_mid_v = abs(v256 - 128);
            bool path_n = (nN == SURF_CARTPATH || nN == SURF_TEE || nN == SURF_BRIDGE);
            bool path_s = (nS == SURF_CARTPATH || nS == SURF_TEE || nS == SURF_BRIDGE);
            bool path_w = (nW == SURF_CARTPATH || nW == SURF_TEE || nW == SURF_BRIDGE);
            bool path_e = (nE == SURF_CARTPATH || nE == SURF_TEE || nE == SURF_BRIDGE);
            bool in_path = (dist_mid_u < 72 && dist_mid_v < 72) ||
                           (path_n && dist_mid_u < 68 && v256 <= 128) ||
                           (path_s && dist_mid_u < 68 && v256 >= 128) ||
                           (path_w && dist_mid_v < 68 && u256 <= 128) ||
                           (path_e && dist_mid_v < 68 && u256 >= 128);
            if (!in_path) eff = SURF_ROUGH;
        }
    }

    uint32_t col = eval_surface_base(gs->theme, eff, gx, gy, u256, v256, hsh, tick);
    if (collar_tint) col = shade_color_256(col, 272);
    if (rim_darken > 0) col = shade_color_256(col, 256 - rim_darken);
    return shade_color_256(col, shade256);
}

typedef struct {
    int32_t sx, sy;
    int32_t u256, v256;
    int32_t shade256;
} TerrainVert;

static void rasterize_iso_tri(RenderContext *rc, const GolfState *gs, int32_t gx, int32_t gy,
                              SurfaceType surf, SurfaceType nN, SurfaceType nE, SurfaceType nS, SurfaceType nW,
                              TerrainVert v0, TerrainVert v1, TerrainVert v2, int32_t tile_depth) {
    int32_t min_x = v0.sx; if (v1.sx < min_x) min_x = v1.sx; if (v2.sx < min_x) min_x = v2.sx;
    int32_t max_x = v0.sx; if (v1.sx > max_x) max_x = v1.sx; if (v2.sx > max_x) max_x = v2.sx;
    int32_t min_y = v0.sy; if (v1.sy < min_y) min_y = v1.sy; if (v2.sy < min_y) min_y = v2.sy;
    int32_t max_y = v0.sy; if (v1.sy > max_y) max_y = v1.sy; if (v2.sy > max_y) max_y = v2.sy;

    if (min_x < 0) min_x = 0;
    if (max_x >= rc->width) max_x = rc->width - 1;
    if (min_y < 0) min_y = 0;
    if (max_y >= rc->height) max_y = rc->height - 1;
    if (min_x > max_x || min_y > max_y) return;

    int32_t area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v1.sy - v0.sy) * (v2.sx - v0.sx);
    if (area == 0) return;

    int32_t sign = (area > 0) ? 1 : -1;
    int64_t abs_area = (int64_t)(area * sign);

    int32_t a12 = (v1.sy - v2.sy) * sign, b12 = (v2.sx - v1.sx) * sign;
    int32_t a20 = (v2.sy - v0.sy) * sign, b20 = (v0.sx - v2.sx) * sign;
    int32_t a01 = (v0.sy - v1.sy) * sign, b01 = (v1.sx - v0.sx) * sign;

    int32_t w0_row = ((v2.sx - v1.sx) * (min_y - v1.sy) - (v2.sy - v1.sy) * (min_x - v1.sx)) * sign;
    int32_t w1_row = ((v0.sx - v2.sx) * (min_y - v2.sy) - (v0.sy - v2.sy) * (min_x - v2.sx)) * sign;
    int32_t w2_row = ((v1.sx - v0.sx) * (min_y - v0.sy) - (v1.sy - v0.sy) * (min_x - v0.sx)) * sign;

    /* Precompute 16.16 fixed-point affine gradients once per triangle (zero inner-loop divides!) */
    int64_t u_row = (((int64_t)w0_row * v0.u256 + (int64_t)w1_row * v1.u256 + (int64_t)w2_row * v2.u256) << 16) / abs_area;
    int64_t v_row = (((int64_t)w0_row * v0.v256 + (int64_t)w1_row * v1.v256 + (int64_t)w2_row * v2.v256) << 16) / abs_area;
    int64_t s_row = (((int64_t)w0_row * v0.shade256 + (int64_t)w1_row * v1.shade256 + (int64_t)w2_row * v2.shade256) << 16) / abs_area;

    int32_t du_dx = (int32_t)((((int64_t)a12 * v0.u256 + (int64_t)a20 * v1.u256 + (int64_t)a01 * v2.u256) << 16) / abs_area);
    int32_t dv_dx = (int32_t)((((int64_t)a12 * v0.v256 + (int64_t)a20 * v1.v256 + (int64_t)a01 * v2.v256) << 16) / abs_area);
    int32_t ds_dx = (int32_t)((((int64_t)a12 * v0.shade256 + (int64_t)a20 * v1.shade256 + (int64_t)a01 * v2.shade256) << 16) / abs_area);

    int32_t du_dy = (int32_t)((((int64_t)b12 * v0.u256 + (int64_t)b20 * v1.u256 + (int64_t)b01 * v2.u256) << 16) / abs_area);
    int32_t dv_dy = (int32_t)((((int64_t)b12 * v0.v256 + (int64_t)b20 * v1.v256 + (int64_t)b01 * v2.v256) << 16) / abs_area);
    int32_t ds_dy = (int32_t)((((int64_t)b12 * v0.shade256 + (int64_t)b20 * v1.shade256 + (int64_t)b01 * v2.shade256) << 16) / abs_area);

    for (int32_t py = min_y; py <= max_y; ++py) {
        int32_t w0 = w0_row, w1 = w1_row, w2 = w2_row;
        int32_t u16 = (int32_t)u_row, v16 = (int32_t)v_row, s16 = (int32_t)s_row;
        uint32_t *fb_row = &rc->framebuffer[py * rc->width];
        int32_t *db_row = &rc->depth_buffer[py * rc->width];
        bool entered = false;
        for (int32_t px = min_x; px <= max_x; ++px) {
            if ((w0 | w1 | w2) >= 0) {
                entered = true;
                int32_t u256 = u16 >> 16; if (u256 < 0) u256 = 0; else if (u256 > 255) u256 = 255;
                int32_t v256 = v16 >> 16; if (v256 < 0) v256 = 0; else if (v256 > 255) v256 = 255;
                int32_t s256 = s16 >> 16;
                int32_t p_depth = tile_depth + ((u256 + v256) >> 4);
                if (p_depth >= db_row[px]) {
                    fb_row[px] = shade_organic_tile_pixel(gs, gx, gy, surf, nN, nE, nS, nW, u256, v256, s256, rc->tick_count);
                    db_row[px] = p_depth;
                }
            } else if (entered) {
                break; /* Convex triangle scanline exited */
            }
            w0 += a12; w1 += a20; w2 += a01;
            u16 += du_dx; v16 += dv_dx; s16 += ds_dx;
        }
        w0_row += b12; w1_row += b20; w2_row += b01;
        u_row += du_dy; v_row += dv_dy; s_row += ds_dy;
    }
}

static uint64_t compute_terrain_hash(const GolfState *gs) {
    uint64_t h = 14695981039346656037ULL;
    h = (h ^ (uint64_t)gs->theme) * 1099511628211ULL;
    h = (h ^ (uint64_t)(gs->tee_gx + 1) ^ ((uint64_t)(gs->tee_gy + 1) << 8)) * 1099511628211ULL;
    h = (h ^ (uint64_t)(gs->pin_gx + 1) ^ ((uint64_t)(gs->pin_gy + 1) << 8) ^ ((uint64_t)gs->has_pin << 16)) * 1099511628211ULL;
    for (int x = 0; x < GRID_W; ++x) {
        for (int y = 0; y < GRID_H; ++y) {
            uint64_t v = (uint64_t)gs->grid[x][y].surface | ((uint64_t)gs->grid[x][y].elevation << 8);
            h = (h ^ v) * 1099511628211ULL;
        }
    }
    return h;
}

static void rebuild_backdrop_tile(CourseTheme theme) {
    for (int32_t y = 0; y < 256; ++y) {
        uint32_t base_row;
        if (theme == THEME_LA_PLAYA) {
            base_row = COLOR_RGB(128, 101, 68);
        } else if (theme == THEME_VALKENVANIA) {
            base_row = COLOR_RGB(20, 27, 52);
        } else {
            base_row = COLOR_RGB(35, 89, 138);
        }
        uint32_t *row = &s_bg_tile[y * 512];
        for (int32_t x = 0; x < 512; ++x) {
            uint32_t hsh = fast_hash2d(x >> 2, y >> 2);
            if (theme == THEME_LA_PLAYA) {
                int32_t ripple = ((x + y * 2) >> 4) & 3;
                int32_t delta = (ripple == 0) ? 5 : ((int32_t)(hsh & 7) - 3);
                row[x] = shade_color_256(base_row, 256 + delta);
            } else {
                int32_t wave = ((x + (y * 3)) >> 4) & 7;
                if (wave == 0 && (hsh & 15) == 0) {
                    row[x] = (theme == THEME_VALKENVANIA) ? COLOR_RGB(60, 74, 118) : COLOR_RGB(78, 148, 198);
                } else {
                    int32_t s = 250 + (int32_t)((wave == 1) ? 10 : ((hsh & 7) - 3));
                    row[x] = shade_color_256(base_row, s);
                }
            }
        }
    }
    s_bg_tile_theme = theme;
}

static void render_terrain_mesh_pass(RenderContext *rc, const GolfState *gs) {
    /* Pass 1: Smooth Vertex-Sloped Gouraud Terrain Mesh (into rc target or terrain cache) */
    for (int d = 0; d < GRID_W + GRID_H - 1; ++d) {
        for (int x = 0; x <= d; ++x) {
            int y = d - x;
            if (x >= GRID_W || y >= GRID_H) continue;

            const GolfTile *tile = &gs->grid[x][y];
            int32_t base_sx = (x - y) * TILE_HALF_W + rc->camera_x;
            int32_t base_sy = (x + y) * TILE_HALF_H + rc->camera_y;
            int32_t t_elev = (tile->elevation > MAX_ELEVATION_TIER) ? MAX_ELEVATION_TIER : tile->elevation;
            int32_t sx = base_sx;
            int32_t sy = base_sy - (t_elev * HEIGHT_STEP_PX);

            if (sx < -160 || sx > rc->width + 160 || sy < -160 || sy > rc->height + 160) {
                continue;
            }

            int32_t tile_base_depth = (x + y) * 32;

            int32_t corner_h[4];
            int32_t corner_s[4];
            static const int32_t c_dx[4] = { 0, 1, 1, 0 };
            static const int32_t c_dy[4] = { 0, 0, 1, 1 };
            for (int c = 0; c < 4; ++c) {
                int32_t vx = x + c_dx[c];
                int32_t vy = y + c_dy[c];
                if (t_elev == 0) {
                    corner_h[c] = 0;
                    corner_s[c] = 256;
                } else {
                    int32_t sum_h = t_elev * HEIGHT_STEP_PX;
                    int32_t cnt = 1;
                    for (int oy = -1; oy <= 0; ++oy) {
                        for (int ox = -1; ox <= 0; ++ox) {
                            int32_t nx = vx + ox, ny = vy + oy;
                            if (nx == x && ny == y) continue;
                            if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H) {
                                int32_t ne = gs->grid[nx][ny].elevation;
                                if (ne > MAX_ELEVATION_TIER) ne = MAX_ELEVATION_TIER;
                                if (abs(ne - t_elev) <= 1) {
                                    sum_h += ne * HEIGHT_STEP_PX;
                                    cnt++;
                                }
                            }
                        }
                    }
                    corner_h[c] = sum_h / cnt;
                    int32_t e_nw = (vx > 0 && vy > 0) ? gs->grid[vx - 1][vy - 1].elevation : t_elev;
                    int32_t e_se = (vx < GRID_W && vy < GRID_H) ? gs->grid[vx][vy].elevation : t_elev;
                    int32_t e_ne = (vx < GRID_W && vy > 0) ? gs->grid[vx][vy - 1].elevation : t_elev;
                    int32_t e_sw = (vx > 0 && vy < GRID_H) ? gs->grid[vx - 1][vy].elevation : t_elev;
                    int32_t light = 256 + (e_se - e_nw) * 16 + (e_ne - e_sw) * 8;
                    if (light < 204) light = 204;
                    if (light > 304) light = 304;
                    corner_s[c] = light;
                }
            }

            /* Cliff Skirt Walls */
            int32_t sw_elev = (y < GRID_H - 1) ? ((gs->grid[x][y + 1].elevation > MAX_ELEVATION_TIER) ? MAX_ELEVATION_TIER : gs->grid[x][y + 1].elevation) : 0;
            if (t_elev - sw_elev >= 2) {
                int drop_h = (t_elev - sw_elev) * HEIGHT_STEP_PX;
                int32_t cliff_depth = tile_base_depth + 16;
                for (int dy = 0; dy < drop_h; ++dy) {
                    for (int dx = 0; dx < TILE_HALF_W; ++dx) {
                        int r_py = 16 + (dx / 2) + dy;
                        int px = sx + dx;
                        int py = sy + r_py;
                        if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                            int idx = py * rc->width + px;
                            rc->framebuffer[idx] = s_cliff_sw[(dy % 72) * 64 + dx];
                            rc->depth_buffer[idx] = cliff_depth;
                        }
                    }
                }
            }

            int32_t se_elev = (x < GRID_W - 1) ? ((gs->grid[x + 1][y].elevation > MAX_ELEVATION_TIER) ? MAX_ELEVATION_TIER : gs->grid[x + 1][y].elevation) : 0;
            if (t_elev - se_elev >= 2) {
                int drop_h = (t_elev - se_elev) * HEIGHT_STEP_PX;
                int32_t cliff_depth = tile_base_depth + 16;
                for (int dy = 0; dy < drop_h; ++dy) {
                    for (int dx = 0; dx < TILE_HALF_W; ++dx) {
                        int r_py = 31 - (dx / 2) + dy;
                        int px = sx + TILE_HALF_W + dx;
                        int py = sy + r_py;
                        if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                            int idx = py * rc->width + px;
                            rc->framebuffer[idx] = s_cliff_se[(dy % 72) * 64 + dx];
                            rc->depth_buffer[idx] = cliff_depth;
                        }
                    }
                }
            }

            TerrainVert vN = { base_sx + TILE_HALF_W, base_sy - corner_h[0],              0,   0,   corner_s[0] };
            TerrainVert vE = { base_sx + TILE_W,      base_sy + TILE_HALF_H - corner_h[1], 255, 0,   corner_s[1] };
            TerrainVert vS = { base_sx + TILE_HALF_W, base_sy + TILE_H - corner_h[2],      255, 255, corner_s[2] };
            TerrainVert vW = { base_sx,               base_sy + TILE_HALF_H - corner_h[3], 0,   255, corner_s[3] };

            SurfaceType surf = (SurfaceType)tile->surface;
            SurfaceType nN = (y > 0)          ? (SurfaceType)gs->grid[x][y - 1].surface : SURF_WATER;
            SurfaceType nE = (x < GRID_W - 1) ? (SurfaceType)gs->grid[x + 1][y].surface : SURF_WATER;
            SurfaceType nS = (y < GRID_H - 1) ? (SurfaceType)gs->grid[x][y + 1].surface : SURF_WATER;
            SurfaceType nW = (x > 0)          ? (SurfaceType)gs->grid[x - 1][y].surface : SURF_WATER;

            rasterize_iso_tri(rc, gs, x, y, surf, nN, nE, nS, nW, vN, vE, vS, tile_base_depth);
            rasterize_iso_tri(rc, gs, x, y, surf, nN, nE, nS, nW, vN, vS, vW, tile_base_depth);

            if (x == gs->tee_gx && y == gs->tee_gy) {
                int32_t tsx = (vN.sx + vS.sx) / 2;
                int32_t tsy = (vN.sy + vS.sy) / 2;
                draw_rect(rc, tsx - 12, tsy - 3, 4, 4, COLOR_RGB(250, 250, 252));
                draw_rect(rc, tsx + 9,  tsy - 3, 4, 4, COLOR_RGB(250, 250, 252));
            }

            if (gs->has_pin && x == gs->pin_gx && y == gs->pin_gy) {
                int cup_x = (vN.sx + vS.sx) / 2;
                int cup_y = (vN.sy + vS.sy) / 2;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -3; dx <= 3; ++dx) {
                        if (dx * dx * 2 + dy * dy * 5 <= 16) {
                            int px = cup_x + dx;
                            int py = cup_y + dy;
                            if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                uint32_t col = (dy == -2) ? COLOR_RGB(245, 248, 252) : COLOR_RGB(16, 22, 18);
                                rc->framebuffer[py * rc->width + px] = col;
                            }
                        }
                    }
                }
            }
        }
    }
}

static bool rebuild_terrain_cache(const GolfState *gs, uint64_t hsh) {
    size_t n = (size_t)TERRAIN_CACHE_W * (size_t)TERRAIN_CACHE_H;
    if (!s_tcache_fb) s_tcache_fb = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (!s_tcache_db) s_tcache_db = (int32_t *)malloc(n * sizeof(int32_t));
    if (!s_tcache_fb || !s_tcache_db) return false;

    for (size_t i = 0; i < n; ++i) s_tcache_db[i] = -999999;

    RenderContext trc;
    memset(&trc, 0, sizeof(trc));
    trc.framebuffer = s_tcache_fb;
    trc.depth_buffer = s_tcache_db;
    trc.width = TERRAIN_CACHE_W;
    trc.height = TERRAIN_CACHE_H;
    trc.camera_x = TERRAIN_CACHE_OX;
    trc.camera_y = TERRAIN_CACHE_OY;
    trc.tick_count = 0;

    render_terrain_mesh_pass(&trc, gs);

    for (int32_t y = 0; y < TERRAIN_CACHE_H; ++y) {
        const int32_t *db = &s_tcache_db[y * TERRAIN_CACHE_W];
        int32_t x0 = TERRAIN_CACHE_W;
        int32_t x1 = -1;
        for (int32_t x = 0; x < TERRAIN_CACHE_W; ++x) {
            if (db[x] > -999999) { x0 = x; break; }
        }
        if (x0 <= TERRAIN_CACHE_W - 1) {
            for (int32_t x = TERRAIN_CACHE_W - 1; x >= x0; --x) {
                if (db[x] > -999999) { x1 = x; break; }
            }
        }
        s_tcache_row_x0[y] = x0;
        s_tcache_row_x1[y] = x1;
    }

    s_tcache_hash = hsh;
    s_tcache_valid = true;
    return true;
}

void render_world(RenderContext *rc, const GolfState *gs) {
    static CourseTheme s_last_rendered_theme = (CourseTheme)-1;
    if (gs->theme != s_last_rendered_theme) {
        generate_procedural_graphics_themed(gs->theme);
        s_last_rendered_theme = gs->theme;
    }
    if (s_bg_tile_theme != gs->theme) {
        rebuild_backdrop_tile(gs->theme);
    }

    /* 1. Fast Seamless Tiled Backdrop Blit + Full-Map Cached Isometric Terrain Copy */
    int32_t w = rc->width;
    int32_t h = rc->height;
    int32_t ripple_shift = (gs->theme == THEME_LA_PLAYA) ? 0 : (int32_t)(rc->tick_count / 4);
    int32_t start_bx = (ripple_shift - rc->camera_x) & 511;

    uint64_t thash = compute_terrain_hash(gs);
    bool have_cache = (s_tcache_valid && thash == s_tcache_hash) || rebuild_terrain_cache(gs, thash);

    int32_t dx_off = rc->camera_x - TERRAIN_CACHE_OX;
    int32_t dy_off = rc->camera_y - TERRAIN_CACHE_OY;

    for (int32_t y = 0; y < h; ++y) {
        uint32_t *fb_row = &rc->framebuffer[y * w];
        int32_t  *db_row = &rc->depth_buffer[y * w];

        const uint32_t *bg_row = &s_bg_tile[((y - rc->camera_y) & 255) * 512];
        int32_t rem = w;
        int32_t dst_x = 0;
        int32_t src_x = start_bx;
        while (rem > 0) {
            int32_t chunk = 512 - src_x;
            if (chunk > rem) chunk = rem;
            memcpy(&fb_row[dst_x], &bg_row[src_x], (size_t)chunk * sizeof(uint32_t));
            dst_x += chunk;
            rem -= chunk;
            src_x = 0;
        }
        for (int32_t x = 0; x < w; ++x) db_row[x] = -999999;

        if (have_cache) {
            int32_t cy = y - dy_off;
            if (cy >= 0 && cy < TERRAIN_CACHE_H) {
                int32_t x0 = s_tcache_row_x0[cy];
                int32_t x1 = s_tcache_row_x1[cy];
                if (x0 <= x1) {
                    int32_t sx0 = x0 + dx_off;
                    int32_t sx1 = x1 + dx_off;
                    if (sx0 < 0) sx0 = 0;
                    if (sx1 >= w) sx1 = w - 1;
                    if (sx0 <= sx1) {
                        const uint32_t *cfb = &s_tcache_fb[cy * TERRAIN_CACHE_W - dx_off];
                        const int32_t  *cdb = &s_tcache_db[cy * TERRAIN_CACHE_W - dx_off];
                        for (int32_t sx = sx0; sx <= sx1; ++sx) {
                            int32_t d = cdb[sx];
                            if (d > -999999) {
                                fb_row[sx] = cfb[sx];
                                db_row[sx] = d;
                            }
                        }
                    }
                }
            }
        }
    }

    if (!have_cache) {
        render_terrain_mesh_pass(rc, gs);
    }

    /* Build Mode Brush Highlight Overlay */
    if (gs->mode == MODE_BUILD && rc->mouse_valid) {
        int rad = (gs->brush_size == 2) ? 1 : 0;
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int tx = rc->mouse_gx + dx;
                int ty = rc->mouse_gy + dy;
                if (tx < 0 || tx >= GRID_W || ty < 0 || ty >= GRID_H) continue;
                int32_t t_elev = gs->grid[tx][ty].elevation;
                if (t_elev > MAX_ELEVATION_TIER) t_elev = MAX_ELEVATION_TIER;
                int32_t hsx = 0, hsy = 0;
                grid_to_screen(tx, ty, t_elev, rc->camera_x, rc->camera_y, &hsx, &hsy);
                for (int py = 0; py < TILE_H; ++py) {
                    int f_py = hsy + py;
                    if (f_py < 0 || f_py >= h) continue;
                    for (int px = 0; px < TILE_W; ++px) {
                        int f_px = hsx + px;
                        if (f_px < 0 || f_px >= w) continue;
                        if (is_in_diamond(px, py, NULL)) {
                            int idx = f_py * w + f_px;
                            rc->framebuffer[idx] = alpha_blend_pixel(rc->framebuffer[idx], COLOR_RGB(255, 235, 90), 95);
                        }
                    }
                }
            }
        }
    }
    
    /* ===================================================================== */
    /* PASS 2: COLLECT & DEPTH-SORT ALL DRAWABLES (Scenery, Characters, Props) */
    /* ===================================================================== */
    s_drawable_count = 0;
    
    /* 1. Scenery Features, Buildings, Landmarks & Bridges (with frustum culling) */
    bool clubhouse_added = false;
    for (int y = 0; y < GRID_H; ++y) {
        for (int x = 0; x < GRID_W; ++x) {
            const GolfTile *tile = &gs->grid[x][y];
            int32_t fsx = 0, fsy = 0;
            if (tile->surface == SURF_BRIDGE && s_drawable_count < MAX_DRAWABLES) {
                grid_to_screen(x, y, tile->elevation, rc->camera_x, rc->camera_y, &fsx, &fsy);
                fsx += TILE_HALF_W;
                fsy += TILE_HALF_H;
                if (fsx >= -140 && fsx <= rc->width + 140 && fsy >= -120 && fsy <= rc->height + 160) {
                    DrawableItem *bitem = &s_drawables[s_drawable_count++];
                    bitem->type = DRAWABLE_BRIDGE;
                    bitem->gx = x;
                    bitem->gy = y;
                    bitem->sort_key = (x + y) * 32 + 12;
                    bitem->foot_sx = fsx;
                    bitem->foot_sy = fsy;
                }
            }
            if (tile->feature == FEAT_NONE) continue;
            
            if (tile->feature == FEAT_CLUBHOUSE) {
                if (!clubhouse_added && gs->has_clubhouse) {
                    if (s_drawable_count < MAX_DRAWABLES) {
                        grid_to_screen(gs->clubhouse_gx + 1, gs->clubhouse_gy + 1,
                                       gs->grid[gs->clubhouse_gx][gs->clubhouse_gy].elevation,
                                       rc->camera_x, rc->camera_y, &fsx, &fsy);
                        fsx += TILE_HALF_W;
                        fsy += TILE_HALF_H + 8;
                        if (fsx >= -220 && fsx <= rc->width + 220 && fsy >= -220 && fsy <= rc->height + 240) {
                            DrawableItem *item = &s_drawables[s_drawable_count++];
                            item->type = DRAWABLE_CLUBHOUSE;
                            item->gx = gs->clubhouse_gx;
                            item->gy = gs->clubhouse_gy;
                            item->sort_key = (gs->clubhouse_gx + gs->clubhouse_gy + 2) * 32 + 18;
                            item->foot_sx = fsx;
                            item->foot_sy = fsy;
                        }
                    }
                    clubhouse_added = true;
                }
            } else if (s_drawable_count < MAX_DRAWABLES) {
                grid_to_screen(x, y, tile->elevation, rc->camera_x, rc->camera_y, &fsx, &fsy);
                fsx += TILE_HALF_W;
                fsy += TILE_HALF_H;
                if (fsx >= -180 && fsx <= rc->width + 180 && fsy >= -160 && fsy <= rc->height + 220) {
                    DrawableItem *item = &s_drawables[s_drawable_count++];
                    item->type = DRAWABLE_FEATURE;
                    item->gx = x;
                    item->gy = y;
                    item->data = tile->feature;
                    item->sort_key = (x + y) * 32 + 16;
                    item->foot_sx = fsx;
                    item->foot_sy = fsy;
                }
            }
        }
    }
    
    /* 2. Pin Flagstick */
    if (gs->has_pin && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_FLAGSTICK;
        item->gx = gs->pin_gx;
        item->gy = gs->pin_gy;
        item->sort_key = (gs->pin_gx + gs->pin_gy) * 32 + 16;
        grid_to_screen(gs->pin_gx, gs->pin_gy, gs->grid[gs->pin_gx][gs->pin_gy].elevation,
                       rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
        item->foot_sx += TILE_HALF_W;
        item->foot_sy += TILE_HALF_H;
    }
    
    /* 3. Spectators */
    for (int i = 0; i < gs->spectator_count; ++i) {
        const SpectatorEntity *sp = &gs->spectators[i];
        if (!sp->active) continue;
        if (s_drawable_count < MAX_DRAWABLES) {
            DrawableItem *item = &s_drawables[s_drawable_count++];
            item->type = DRAWABLE_SPECTATOR;
            item->gx = sp->gx;
            item->gy = sp->gy;
            item->data = i;
            item->sort_key = (sp->gx + sp->gy) * 32 + 16;
            grid_to_screen(sp->gx, sp->gy, gs->grid[sp->gx][sp->gy].elevation,
                           rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            item->foot_sx += TILE_HALF_W;
            item->foot_sy += TILE_HALF_H;
        }
    }
    
    /* 4. Caddy */
    if (gs->mode == MODE_PLAY && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_CADDY;
        item->sort_key = FROM_FIXED(FMUL(gs->caddy.x + gs->caddy.y, TO_FIXED(32)));
        world_to_screen_fixed(gs->caddy.x, gs->caddy.y, gs->caddy.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 5. Golfer */
    if (gs->mode == MODE_PLAY && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_GOLFER;
        item->sort_key = FROM_FIXED(FMUL(gs->golfer.x + gs->golfer.y, TO_FIXED(32)));
        world_to_screen_fixed(gs->golfer.x, gs->golfer.y, gs->golfer.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 6. Ball & Living AI Rival Golfers + Rival Balls */
    if (gs->mode == MODE_PLAY && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_BALL;
        item->sort_key = FROM_FIXED(FMUL(gs->ball.x + gs->ball.y, TO_FIXED(32)));
        world_to_screen_fixed(gs->ball.x, gs->ball.y, gs->ball.ground_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }

    if (gs->mode == MODE_PLAY) {
        for (int i = 0; i < MAX_RIVALS; ++i) {
            const RivalGolfer *rv = &gs->rivals[i];
            if (rv->name[0] == '\0') continue;
            if (s_drawable_count < MAX_DRAWABLES) {
                DrawableItem *item = &s_drawables[s_drawable_count++];
                item->type = DRAWABLE_RIVAL;
                item->data = i;
                item->sort_key = FROM_FIXED(FMUL(rv->x + rv->y, TO_FIXED(32))) + 2;
                world_to_screen_fixed(rv->x, rv->y, rv->current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            }
            if (rv->state != RIVAL_STATE_WAITING && s_drawable_count < MAX_DRAWABLES) {
                DrawableItem *item = &s_drawables[s_drawable_count++];
                item->type = DRAWABLE_RIVAL_BALL;
                item->data = i;
                item->sort_key = FROM_FIXED(FMUL(rv->ball_x + rv->ball_y, TO_FIXED(32)));
                world_to_screen_fixed(rv->ball_x, rv->ball_y, rv->ball_ground_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            }
        }
    }
    
    /* 7. Beverage Cart Girl */
    if (gs->bev_cart.active && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_BEV_CART;
        item->sort_key = FROM_FIXED(FMUL(gs->bev_cart.x + gs->bev_cart.y, TO_FIXED(32)));
        world_to_screen_fixed(gs->bev_cart.x, gs->bev_cart.y, gs->bev_cart.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 8. Gopher Holes (Caddyshack Hazards) */
    for (int i = 0; i < gs->gopher.hole_count; ++i) {
        if (!gs->gopher.holes[i].active) continue;
        if (s_drawable_count < MAX_DRAWABLES) {
            DrawableItem *item = &s_drawables[s_drawable_count++];
            item->type = DRAWABLE_GOPHER_HOLE;
            item->gx = gs->gopher.holes[i].gx;
            item->gy = gs->gopher.holes[i].gy;
            item->data = i;
            item->sort_key = (item->gx + item->gy) * 32 + 8;
            grid_to_screen(item->gx, item->gy, gs->grid[item->gx][item->gy].elevation,
                           rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            item->foot_sx += TILE_HALF_W;
            item->foot_sy += TILE_HALF_H;
        }
    }
    
    /* 9. Active Caddyshack Gopher */
    if (gs->mode == MODE_PLAY && gs->gopher.visible && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_GOPHER;
        item->gx = gs->gopher.gx;
        item->gy = gs->gopher.gy;
        item->data = gs->gopher.anim_frame;
        item->sort_key = FROM_FIXED(FMUL(gs->gopher.x + gs->gopher.y, TO_FIXED(32))) + 12;
        world_to_screen_fixed(gs->gopher.x, gs->gopher.y, gs->gopher.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 10. Carl Spackler Greenskeeper */
    if (gs->mode == MODE_PLAY && gs->carl.active && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_CARL;
        item->gx = FROM_FIXED(gs->carl.x);
        item->gy = FROM_FIXED(gs->carl.y);
        item->data = (int32_t)gs->carl.state;
        item->sort_key = FROM_FIXED(FMUL(gs->carl.x + gs->carl.y, TO_FIXED(32))) + 14;
        world_to_screen_fixed(gs->carl.x, gs->carl.y, gs->carl.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 11. Carl's TNT Plunger Box */
    if (gs->mode == MODE_PLAY && gs->carl.active &&
        (gs->carl.state == CARL_STATE_DYNAMITE_PLANT || gs->carl.state == CARL_STATE_DYNAMITE_PLUNGE ||
         (gs->carl.state == CARL_STATE_CELEBRATING && gs->carl.attack_type == CARL_ATTACK_DYNAMITE)) &&
        s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_TNT_BOX;
        item->gx = FROM_FIXED(gs->carl.plunger_x);
        item->gy = FROM_FIXED(gs->carl.plunger_y);
        item->data = (gs->carl.state == CARL_STATE_DYNAMITE_PLUNGE && gs->carl.timer >= 14) || gs->carl.state == CARL_STATE_CELEBRATING ? 1 : 0;
        item->sort_key = FROM_FIXED(FMUL(gs->carl.plunger_x + gs->carl.plunger_y, TO_FIXED(32))) + 10;
        world_to_screen_fixed(gs->carl.plunger_x, gs->carl.plunger_y,
                              golf_get_ground_z_fixed(gs, gs->carl.plunger_x, gs->carl.plunger_y),
                              rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 12. Tumbleweeds in La Playa */
    if (gs->theme == THEME_LA_PLAYA) {
        for (int t = 0; t < MAX_TUMBLEWEEDS; ++t) {
            const TumbleweedEntity *tw = &gs->tumbleweeds[t];
            if (!tw->active) continue;
            if (s_drawable_count < MAX_DRAWABLES) {
                DrawableItem *item = &s_drawables[s_drawable_count++];
                item->type = DRAWABLE_TUMBLEWEED;
                item->data = tw->rotation;
                item->sort_key = FROM_FIXED(FMUL(tw->x + tw->y, TO_FIXED(32))) + 8;
                world_to_screen_fixed(tw->x, tw->y, tw->current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            }
        }
    }
    
    /* 13. Sea Monster in Valkenvania */
    if (gs->theme == THEME_VALKENVANIA && gs->sea_monster.active && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_SEA_MONSTER;
        item->data = gs->sea_monster.state;
        item->sort_key = FROM_FIXED(FMUL(gs->sea_monster.x + gs->sea_monster.y, TO_FIXED(32))) + 10;
        world_to_screen_fixed(gs->sea_monster.x, gs->sea_monster.y, gs->sea_monster.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }
    
    /* 14. Course Ranger in Sneak On Mode */
    if (gs->is_sneak_on && gs->ranger.active && s_drawable_count < MAX_DRAWABLES) {
        DrawableItem *item = &s_drawables[s_drawable_count++];
        item->type = DRAWABLE_RANGER;
        item->sort_key = FROM_FIXED(FMUL(gs->ranger.x + gs->ranger.y, TO_FIXED(32))) + 12;
        world_to_screen_fixed(gs->ranger.x, gs->ranger.y, gs->ranger.current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
    }

    /* 15. Dedicated Caddy Shack Kids */
    if (gs->has_caddy_shack) {
        for (int k = 0; k < MAX_SHACK_KIDS; ++k) {
            if (s_drawable_count >= MAX_DRAWABLES) break;
            const ShackKidEntity *kid = &gs->shack_kids[k];
            DrawableItem *item = &s_drawables[s_drawable_count++];
            item->type = DRAWABLE_SHACK_KID;
            item->data = k;
            item->sort_key = FROM_FIXED(FMUL(kid->x + kid->y, TO_FIXED(32))) + 6;
            world_to_screen_fixed(kid->x, kid->y, kid->current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
        }
    }

    /* 16. La Playa Burning Man Effigy Plaza & Wandering Festival Crowd */
    if (gs->theme == THEME_LA_PLAYA && gs->has_festival) {
        if (s_drawable_count < MAX_DRAWABLES) {
            DrawableItem *item = &s_drawables[s_drawable_count++];
            item->type = DRAWABLE_BURNING_MAN;
            item->gx = gs->festival_gx;
            item->gy = gs->festival_gy;
            item->sort_key = (gs->festival_gx + gs->festival_gy) * 32 + 20;
            grid_to_screen(gs->festival_gx, gs->festival_gy,
                           gs->grid[gs->festival_gx][gs->festival_gy].elevation,
                           rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
            item->foot_sx += TILE_HALF_W;
            item->foot_sy += TILE_HALF_H + 6;
        }
        for (int f = 0; f < MAX_FESTIVAL_GOERS; ++f) {
            if (s_drawable_count >= MAX_DRAWABLES) break;
            const FestivalGoerEntity *fg = &gs->festival_goers[f];
            DrawableItem *item = &s_drawables[s_drawable_count++];
            item->type = DRAWABLE_FESTIVAL_GOER;
            item->data = f;
            item->sort_key = FROM_FIXED(FMUL(fg->x + fg->y, TO_FIXED(32))) + 4;
            world_to_screen_fixed(fg->x, fg->y, fg->current_z, rc->camera_x, rc->camera_y, &item->foot_sx, &item->foot_sy);
        }
    }
    
    /* Sort all drawables back-to-front by sort_key */
    qsort(s_drawables, s_drawable_count, sizeof(DrawableItem), compare_drawables);
    
    /* ===================================================================== */
    /* PASS 3: RENDER SORTED DRAWABLES WITH DEPTH OCCLUSION                  */
    /* ===================================================================== */
    for (int i = 0; i < s_drawable_count; ++i) {
        const DrawableItem *item = &s_drawables[i];
        
        switch (item->type) {
            case DRAWABLE_CLUBHOUSE: {
                if (gs->theme == THEME_VALKENVANIA) {
                    blit_sim_sprite(rc, SIM_SPR_CASTLE, item->foot_sx, item->foot_sy, item->sort_key, true);
                } else {
                    blit_sim_sprite(rc, SIM_SPR_CLUBHOUSE, item->foot_sx, item->foot_sy, item->sort_key, true);
                }
                break;
            }
            case DRAWABLE_BURNING_MAN: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                int pulse = (int)((rc->tick_count / 10) % 3);
                uint32_t aura = (pulse == 0) ? COLOR_RGB(255, 130, 30) :
                                ((pulse == 1) ? COLOR_RGB(40, 235, 255) : COLOR_RGB(255, 55, 185));
                draw_circle_filled(rc, fx, fy - 42, 34, aura, 34);
                blit_sim_sprite(rc, SIM_SPR_BURNING_MAN, fx, fy, item->sort_key, true);
                draw_text(rc, fx - 54, fy + 8, "THE MAN BURNS!", COLOR_RGB(255, 220, 75), true);
                break;
            }
            case DRAWABLE_BRIDGE: {
                blit_sim_sprite(rc, SIM_SPR_BRIDGE, item->foot_sx, item->foot_sy + 4, item->sort_key, false);
                break;
            }
            case DRAWABLE_FEATURE: {
                int feat = item->data;
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                int v = (int)((fast_hash2d(item->gx * 17 + 3, item->gy * 31 + 7) >> 4) & 3);
                
                if (feat == FEAT_FOUNTAIN) {
                    render_fountain(rc, fx, fy, rc->tick_count + (uint32_t)(item->gx * 13), item->sort_key, v);
                    break;
                } else if (feat == FEAT_SNACK_SHACK) {
                    blit_sim_sprite(rc, SIM_SPR_SNACK_SHACK, fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_LIGHTHOUSE) {
                    blit_sim_sprite(rc, SIM_SPR_LIGHTHOUSE, fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_TV_TOWER) {
                    blit_sim_sprite(rc, SIM_SPR_TV_TOWER, fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_CADDY_SHACK) {
                    blit_sim_sprite(rc, SIM_SPR_CADDY_SHACK, fx, fy, item->sort_key, true);
                    blit_sim_sprite(rc, gs->gumball_knocked ? SIM_SPR_GUMBALL_DOWN : SIM_SPR_GUMBALL_UP,
                                    fx + 26, fy + 6, item->sort_key + 6, true);
                    draw_text(rc, fx - 42, fy + 12, "CADDY SHACK", COLOR_RGB(255, 225, 115), true);
                    if (gs->shack_quote_timer > 0 && gs->shack_quote_text[0]) {
                        draw_speech_bubble(rc, fx, fy - 84, gs->shack_quote_text, COLOR_RGB(255, 238, 145));
                    }
                    break;
                } else if (feat == FEAT_FESTIVAL_TENT) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FESTIVAL_TENT_0 + v), fx, fy, item->sort_key, true);
                    uint32_t strobe = ((rc->tick_count / 9 + item->gx) % 2 == 0) ? COLOR_RGB(255, 45, 190) : COLOR_RGB(40, 245, 225);
                    draw_circle_filled(rc, fx, fy - 34, 4, strobe, 175);
                    break;
                } else if (feat == FEAT_JOSHUA_TREE) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_JOSHUA_TREE_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_CACTUS) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_CACTUS_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_DESERT_PALM) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_DESERT_ROCK) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_ROCK_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_DESERT_BUSH) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_BUSH_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_DEAD_TREE) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_DEAD_TREE_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_AUTUMN_TREE) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_AUTUMN_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_TOMBSTONE) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_TOMBSTONE_0 + v), fx, fy, item->sort_key, true);
                    break;
                } else if (feat == FEAT_THORN_BUSH) {
                    blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_BUSH_0 + v), fx, fy, item->sort_key, true);
                    break;
                }

                if (gs->theme == THEME_LA_PLAYA) {
                    if (feat == FEAT_PINE) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_CACTUS_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_OAK) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_JOSHUA_TREE_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_PALM || feat == FEAT_FLOWERING) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BUSH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_BUSH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_ROCK) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_ROCK_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_FLOWERS) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FLOWERS_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BENCH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_BENCH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_CART) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_GOLF_CART_0 + v), fx, fy, item->sort_key, true);
                    }
                } else if (gs->theme == THEME_VALKENVANIA) {
                    if (feat == FEAT_PINE) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_DEAD_TREE_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_OAK || feat == FEAT_PALM || feat == FEAT_FLOWERING) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_AUTUMN_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BUSH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_BUSH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_ROCK) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_VALK_TOMBSTONE_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_FLOWERS) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FLOWERS_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BENCH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_BENCH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_CART) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_GOLF_CART_0 + v), fx, fy, item->sort_key, true);
                    }
                } else {
                    /* Bushwood Theme - 4-Variant High-Detail SimSprite Foliage & Props */
                    if (feat == FEAT_PINE) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_PINE_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_OAK) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_OAK_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_PALM) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_DESERT_PALM_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_FLOWERING) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FLOWERING_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BUSH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_BUSH_LUSH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_FLOWERS) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_FLOWERS_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_ROCK) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_ROCK_GRANITE_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_BENCH) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_BENCH_0 + v), fx, fy, item->sort_key, true);
                    } else if (feat == FEAT_CART) {
                        blit_sim_sprite(rc, (SimSpriteId)(SIM_SPR_GOLF_CART_0 + v), fx, fy, item->sort_key, true);
                    }
                }
                break;
            }
            case DRAWABLE_FLAGSTICK: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                int anim_f = (rc->tick_count / 10) % 4;
                blit_sprite_depth(rc, fx - 4, fy - SPRITE_FLAG_H + 4,
                                  SPRITE_FLAG_W, SPRITE_FLAG_H, s_sprite_flag[anim_f], item->sort_key);
                break;
            }
            case DRAWABLE_SPECTATOR: {
                int s_idx = item->data;
                const SpectatorEntity *sp = &gs->spectators[s_idx];
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                uint32_t spec_shirts[5] = {
                    COLOR_RGB(220, 70, 65), COLOR_RGB(60, 125, 225), COLOR_RGB(240, 195, 55),
                    COLOR_RGB(165, 85, 210), COLOR_RGB(65, 190, 130)
                };
                SimPersonPose sp_pose = (sp->state == SPEC_STATE_CHEERING || sp->state == SPEC_STATE_CLAPPING)
                    ? PERSON_POSE_CELEBRATE : PERSON_POSE_IDLE;
                draw_simgolf_person(rc, fx, fy, spec_shirts[sp->shirt_color_idx % 5],
                                    COLOR_RGB(85, 90, 105), COLOR_RGB(240, 242, 245),
                                    COLOR_RGB(238, 196, 160), sp_pose, (uint32_t)sp->anim_frame,
                                    sp->facing_angle, false, false, 0, item->sort_key, true, 92);
                break;
            }
            case DRAWABLE_CADDY: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                if (gs->caddy_eaten) {
                    draw_drop_shadow(rc, fx, fy, 10, 5, 120);
                    draw_rect(rc, fx - 6, fy - 18, 12, 18, COLOR_RGB(120, 125, 135));
                    draw_rect(rc, fx - 4, fy - 14, 8, 2, COLOR_RGB(55, 60, 70));
                    draw_rect(rc, fx - 1, fy - 16, 2, 6, COLOR_RGB(55, 60, 70));
                    draw_text(rc, fx - 18, fy - 28, "RIP CADDY", COLOR_RGB(255, 120, 120), true);
                } else {
                    SimPersonPose c_pose = PERSON_POSE_IDLE;
                    if (gs->caddy.state == CADDY_STATE_FOLLOWING) c_pose = PERSON_POSE_WALK;
                    else if (gs->caddy.state == CADDY_STATE_CELEBRATING) c_pose = PERSON_POSE_CELEBRATE;
                    draw_simgolf_person(rc, fx, fy, COLOR_RGB(232, 236, 242), COLOR_RGB(115, 105, 88),
                                        COLOR_RGB(40, 115, 65), COLOR_RGB(235, 192, 155),
                                        c_pose, (uint32_t)gs->caddy.walk_anim_frame, gs->caddy.facing_angle,
                                        false, true, 0, item->sort_key, true, 96);
                }
                break;
            }
            case DRAWABLE_GOLFER: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                SimPersonPose g_pose = PERSON_POSE_IDLE;
                uint32_t g_frame = (uint32_t)gs->golfer.walk_anim_frame;
                if (gs->golfer.state == GOLFER_STATE_WALKING) {
                    g_pose = PERSON_POSE_WALK;
                } else if (gs->golfer.state == GOLFER_STATE_JUMPING) {
                    g_pose = PERSON_POSE_CELEBRATE;
                } else if (gs->golfer.state == GOLFER_STATE_DRINKING) {
                    g_pose = PERSON_POSE_DRINK;
                } else if (gs->golfer.state == GOLFER_STATE_SWINGING) {
                    g_pose = PERSON_POSE_SWING;
                    g_frame = (rc->tick_count / 5) % 4;
                }

                /* For jumping golfer, drop shadow stays grounded on terrain below */
                int shadow_sx = fx, shadow_sy = fy;
                if (gs->golfer.state == GOLFER_STATE_JUMPING) {
                    fixed ground_z = golf_get_ground_z_fixed(gs, gs->golfer.x, gs->golfer.y);
                    world_to_screen_fixed(gs->golfer.x, gs->golfer.y, ground_z, rc->camera_x, rc->camera_y, &shadow_sx, &shadow_sy);
                    draw_drop_shadow(rc, shadow_sx, shadow_sy, 9, 4, 130);
                }
                draw_simgolf_person(rc, fx, fy, COLOR_RGB(215, 52, 48), COLOR_RGB(218, 202, 165),
                                    COLOR_RGB(246, 248, 252), COLOR_RGB(242, 198, 162),
                                    g_pose, g_frame, gs->golfer.facing_angle,
                                    (g_pose != PERSON_POSE_DRINK), false, 0, item->sort_key,
                                    (gs->golfer.state != GOLFER_STATE_JUMPING), 104);
                draw_text(rc, fx - 24, fy + 6, "Danny", COLOR_RGB(140, 255, 160), true);
                draw_mood_badge(rc, fx, fy - 34, gs->golfer_mood);
                if (gs->golfer_speech_timer > 0) {
                    draw_speech_bubble(rc, fx, fy - 42, gs->golfer_speech, COLOR_RGB(255, 255, 255));
                }
                break;
            }
            case DRAWABLE_RIVAL: {
                const RivalGolfer *rv = &gs->rivals[item->data];
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                SimPersonPose r_pose = PERSON_POSE_IDLE;
                if (rv->state == RIVAL_STATE_WALKING) r_pose = PERSON_POSE_WALK;
                else if (rv->state == RIVAL_STATE_AIMING) r_pose = PERSON_POSE_SWING;
                draw_simgolf_person(rc, fx, fy, rv->shirt_color, COLOR_RGB(198, 185, 152),
                                    rv->hat_color, COLOR_RGB(238, 194, 158),
                                    r_pose, (uint32_t)rv->walk_frame, rv->facing_angle,
                                    true, false, 0, item->sort_key, true, 100);
                if (fx >= 20 && fx < rc->width - 20 && fy >= 40 && fy < rc->height - 40) {
                    draw_mood_badge(rc, fx, fy - 34, rv->mood);
                    if (rv->speech_timer > 0) {
                        draw_speech_bubble(rc, fx, fy - 42, rv->speech_text, COLOR_RGB(255, 240, 175));
                    }
                }
                break;
            }
            case DRAWABLE_BALL: {
                int bsx = item->foot_sx;
                int bsy = item->foot_sy;
                if (gs->ball.state == BALL_IN_FLIGHT && gs->ball_trail_len > 0) {
                    render_live_ball_trail(rc, gs->ball_trail_x, gs->ball_trail_y, gs->ball_trail_z,
                                           gs->ball_trail_len, gs->ball.x, gs->ball.y, gs->ball.z);
                }
                
                /* Ground Drop Shadow */
                draw_drop_shadow(rc, bsx, bsy, 3, 2, 140);
                
                /* Elevated Ball */
                int ball_screen_y = bsy - FROM_FIXED(gs->ball.z - gs->ball.ground_z);
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (dx * dx + dy * dy <= 4) {
                            int px = bsx + dx;
                            int py = ball_screen_y + dy;
                            if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                uint32_t bcol = (dx == -1 && dy == -1) ? COLOR_RGB(255, 255, 255) : COLOR_RGB(220, 225, 230);
                                rc->framebuffer[py * rc->width + px] = bcol;
                            }
                        }
                    }
                }
                break;
            }
            case DRAWABLE_RIVAL_BALL: {
                const RivalGolfer *rv = &gs->rivals[item->data];
                if (rv->ball_in_flight && rv->trail_len > 0) {
                    render_live_ball_trail(rc, rv->trail_x, rv->trail_y, rv->trail_z,
                                           rv->trail_len, rv->ball_x, rv->ball_y, rv->ball_z);
                }
                int bsx = item->foot_sx;
                int bsy = item->foot_sy;
                int ball_sy = bsy - FROM_FIXED(rv->ball_z - rv->ball_ground_z);
                draw_drop_shadow(rc, bsx, bsy, 2, 1, 110);
                draw_circle_filled(rc, bsx, ball_sy, 2, COLOR_RGB(250, 250, 255), 255);
                break;
            }
            case DRAWABLE_BEV_CART: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                draw_drop_shadow(rc, fx, fy, 22, 10, 140);
                blit_sprite_depth(rc, fx - SPRITE_BEV_CART_W / 2, fy - SPRITE_BEV_CART_H + 4,
                                  SPRITE_BEV_CART_W, SPRITE_BEV_CART_H, s_sprite_bev_cart, item->sort_key);
                
                /* Floating speech bubble when whistling or selling drinks */
                if (gs->bev_cart.speech_timer > 0) {
                    const char *bmsg = "COLD DRINKS!";
                    int bub_w = 124;
                    int bub_h = 22;
                    int bub_x = fx - bub_w / 2;
                    int bub_y = fy - SPRITE_BEV_CART_H - 26;
                    /* White speech bubble with dark border */
                    draw_rect(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(255, 255, 255));
                    draw_rect_border(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(35, 45, 55));
                    /* Speech pointer downward to cart */
                    for (int dy = 0; dy < 5; ++dy) {
                        draw_rect(rc, fx - 2 + dy / 2, bub_y + bub_h + dy, 5 - dy, 1, COLOR_RGB(255, 255, 255));
                    }
                    int b_tx = bub_x + (bub_w - (int)strlen(bmsg) * 8) / 2;
                    draw_text(rc, b_tx, bub_y + 7, bmsg, COLOR_RGB(220, 20, 70), false);
                }
                break;
            }
            case DRAWABLE_GOPHER_HOLE: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                blit_sprite_depth(rc, fx - SPRITE_GOPHER_HOLE_W / 2, fy - SPRITE_GOPHER_HOLE_H / 2,
                                  SPRITE_GOPHER_HOLE_W, SPRITE_GOPHER_HOLE_H, s_sprite_gopher_hole, item->sort_key);
                break;
            }
            case DRAWABLE_GOPHER: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                if (gs->theme == THEME_LA_PLAYA) {
                    render_raver(rc, fx, fy, gs->raver_passed_out_timer, rc->tick_count, item->sort_key);
                } else if (gs->theme == THEME_VALKENVANIA) {
                    render_zombie(rc, fx, fy, item->data, item->sort_key);
                } else {
                    int anim_f = item->data % 4;
                    blit_sprite_depth(rc, fx - SPRITE_GOPHER_W / 2, fy - SPRITE_GOPHER_H + 4,
                                      SPRITE_GOPHER_W, SPRITE_GOPHER_H, s_sprite_gopher[anim_f], item->sort_key);
                    if (gs->gopher.state == GOPHER_STATE_TAUNTING) {
                        int note_y = fy - SPRITE_GOPHER_H - 4 - (int)((rc->tick_count / 10) % 4);
                        draw_text(rc, fx - 24, note_y, "HEE HEE!", COLOR_RGB(255, 235, 95), true);
                    }
                }
                break;
            }
            case DRAWABLE_TNT_BOX: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                int plunger_down = item->data;
                
                draw_drop_shadow(rc, fx, fy, 8, 4, 120);
                blit_sprite_depth(rc, fx - SPRITE_TNT_BOX_W / 2, fy - SPRITE_TNT_BOX_H + 2,
                                  SPRITE_TNT_BOX_W, SPRITE_TNT_BOX_H, s_sprite_tnt_box[plunger_down], item->sort_key);
                
                int hole_sx = FROM_FIXED(FMUL(TO_FIXED(gs->carl.target_gx) - TO_FIXED(gs->carl.target_gy), TO_FIXED(TILE_HALF_W))) + rc->camera_x + TILE_HALF_W;
                int hole_sy = FROM_FIXED(FMUL(TO_FIXED(gs->carl.target_gx) + TO_FIXED(gs->carl.target_gy), TO_FIXED(TILE_HALF_H))) -
                              FROM_FIXED(golf_get_ground_z_fixed(gs, TO_FIXED(gs->carl.target_gx) + FIXED_HALF, TO_FIXED(gs->carl.target_gy) + FIXED_HALF)) + rc->camera_y + TILE_HALF_H;
                
                int steps = 24;
                for (int s = 0; s <= steps; ++s) {
                    float t = (float)s / (float)steps;
                    int wx = (int)(fx + t * (hole_sx - fx));
                    int wy = (int)(fy + t * (hole_sy - fy) + sinf(t * (float)M_PI) * 4.0f);
                    if (wx >= 0 && wx < rc->width && wy >= 0 && wy < rc->height) {
                        rc->framebuffer[wy * rc->width + wx] = ((s & 3) == 0) ? COLOR_RGB(220, 45, 45) : COLOR_RGB(30, 25, 25);
                    }
                }
                break;
            }
            case DRAWABLE_CARL: {
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                if (gs->theme == THEME_LA_PLAYA) {
                    render_police_cart(rc, fx, fy, rc->tick_count, item->sort_key);
                } else if (gs->theme == THEME_VALKENVANIA) {
                    render_ash_williams(rc, fx, fy, gs->carl.state, rc->tick_count, item->sort_key);
                } else {
                    const uint32_t *carl_spr = s_sprite_carl_walk[gs->carl.anim_frame % 4];
                    
                    switch (gs->carl.state) {
                        case CARL_STATE_APPROACHING:
                        case CARL_STATE_LEAVING:
                            carl_spr = s_sprite_carl_walk[gs->carl.anim_frame % 4];
                            break;
                        case CARL_STATE_DYNAMITE_PLANT:
                            carl_spr = s_sprite_carl_plant[gs->carl.anim_frame % 2];
                            break;
                        case CARL_STATE_DYNAMITE_PLUNGE:
                            carl_spr = s_sprite_carl_plunge[gs->carl.anim_frame % 2];
                            break;
                        case CARL_STATE_HOSE_SPRAY:
                            carl_spr = s_sprite_carl_hose[gs->carl.anim_frame % 2];
                            break;
                        case CARL_STATE_CELEBRATING:
                            carl_spr = s_sprite_carl_celebrate[gs->carl.anim_frame % 2];
                            break;
                        default:
                            break;
                    }
                    
                    draw_drop_shadow(rc, fx, fy, 10, 5, 135);
                    blit_sprite_depth(rc, fx - SPRITE_CARL_W / 2, fy - SPRITE_CARL_H + 4,
                                      SPRITE_CARL_W, SPRITE_CARL_H, carl_spr, item->sort_key);
                    
                    int hole_sx = FROM_FIXED(FMUL(TO_FIXED(gs->carl.target_gx) - TO_FIXED(gs->carl.target_gy), TO_FIXED(TILE_HALF_W))) + rc->camera_x + TILE_HALF_W;
                    int hole_sy = FROM_FIXED(FMUL(TO_FIXED(gs->carl.target_gx) + TO_FIXED(gs->carl.target_gy), TO_FIXED(TILE_HALF_H))) -
                                  FROM_FIXED(golf_get_ground_z_fixed(gs, TO_FIXED(gs->carl.target_gx) + FIXED_HALF, TO_FIXED(gs->carl.target_gy) + FIXED_HALF)) + rc->camera_y + TILE_HALF_H;
                    
                    if (gs->carl.state == CARL_STATE_HOSE_SPRAY) {
                        int nozzle_sx = fx + 7;
                        int nozzle_sy = fy - 18;
                        for (int stream = -1; stream <= 1; ++stream) {
                            int steps = 30;
                            for (int s = 0; s <= steps; ++s) {
                                float t = (float)s / (float)steps;
                                int wx = (int)(nozzle_sx + t * (hole_sx - nozzle_sx) + stream * (1.0f - t) * 1.5f);
                                int wy = (int)(nozzle_sy + t * (hole_sy - nozzle_sy) - sinf(t * (float)M_PI) * 12.0f);
                                if (wx >= 0 && wx < rc->width && wy >= 0 && wy < rc->height) {
                                    uint32_t wcol = ((s + rc->tick_count * 2) % 4 == 0) ? COLOR_RGB(255, 255, 255) : COLOR_RGB(80, 185, 245);
                                    rc->framebuffer[wy * rc->width + wx] = wcol;
                                    if (wy + 1 < rc->height && (s % 2 == 0)) {
                                        rc->framebuffer[(wy + 1) * rc->width + wx] = COLOR_RGB(45, 140, 215);
                                    }
                                }
                            }
                        }
                        for (int sp = 0; sp < 12; ++sp) {
                            int f_dx = ((sp * 7 + rc->tick_count * 5) % 25) - 12;
                            int f_dy = ((sp * 11 + rc->tick_count * 3) % 15) - 7;
                            int px = hole_sx + f_dx;
                            int py = hole_sy + f_dy;
                            if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                rc->framebuffer[py * rc->width + px] = (sp % 2 == 0) ? COLOR_RGB(255, 255, 255) : COLOR_RGB(130, 220, 255);
                            }
                        }
                    }
                    
                    if (gs->carl.state == CARL_STATE_DYNAMITE_PLUNGE && gs->carl.timer >= 14 && gs->carl.timer <= 48) {
                        int blast_t = gs->carl.timer - 14;
                        int max_rad = 12 + blast_t * 2;
                        if (max_rad > 38) max_rad = 38;
                        
                        for (int dy = -max_rad; dy <= max_rad; ++dy) {
                            for (int dx = -max_rad; dx <= max_rad; ++dx) {
                                int r2 = dx * dx + dy * dy;
                                if (r2 <= max_rad * max_rad) {
                                    int px = hole_sx + dx;
                                    int py = hole_sy - 12 + dy;
                                    if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                        int dist = (int)sqrtf((float)r2);
                                        if (dist < max_rad / 3) {
                                            rc->framebuffer[py * rc->width + px] = COLOR_RGB(255, 250, 190);
                                        } else if (dist < (max_rad * 2) / 3) {
                                            rc->framebuffer[py * rc->width + px] = COLOR_RGB(255, 140, 25);
                                        } else {
                                            if (((dx * 7 + dy * 13 + blast_t) & 3) != 0) {
                                                rc->framebuffer[py * rc->width + px] = COLOR_RGB(75, 68, 62);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        for (int p = 0; p < 16; ++p) {
                            float angle = (float)p * 0.3926f + (float)blast_t * 0.1f;
                            float spd = 4.0f + (float)(p % 5) * 2.5f;
                            int clod_x = hole_sx + (int)(cosf(angle) * spd * (float)blast_t * 0.7f);
                            int clod_y = hole_sy - 12 + (int)(sinf(angle) * spd * (float)blast_t * 0.4f + 0.35f * blast_t * blast_t);
                            for (int cdy = 0; cdy <= 1; ++cdy) {
                                for (int cdx = 0; cdx <= 1; ++cdx) {
                                    int px = clod_x + cdx;
                                    int py = clod_y + cdy;
                                    if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                        rc->framebuffer[py * rc->width + px] = COLOR_RGB(55, 38, 25);
                                    }
                                }
                            }
                        }
                    }
                    
                    const char *cmsg = NULL;
                    if (gs->carl_speech_timer > 0) {
                        cmsg = gs->carl_speech;
                    } else if (gs->carl.state == CARL_STATE_DYNAMITE_PLUNGE) {
                        cmsg = "DIE GOPHER!";
                    } else if (gs->carl.state == CARL_STATE_HOSE_SPRAY) {
                        cmsg = "HAVE SOME WATER!";
                    } else if (gs->carl.state == CARL_STATE_CELEBRATING) {
                        cmsg = (gs->carl.attack_type == CARL_ATTACK_DYNAMITE) ? "CINDERELLA STORY!" : "IN THE HOLE!";
                    }
                    
                    if (cmsg != NULL) {
                        draw_speech_bubble(rc, fx, fy - SPRITE_CARL_H - 6, cmsg, COLOR_RGB(255, 240, 140));
                    }
                }
                break;
            }
            case DRAWABLE_TUMBLEWEED: {
                render_tumbleweed(rc, item->foot_sx, item->foot_sy, item->data, item->sort_key);
                break;
            }
            case DRAWABLE_SEA_MONSTER: {
                render_sea_monster(rc, item->foot_sx, item->foot_sy, item->data, rc->tick_count, item->sort_key);
                break;
            }
            case DRAWABLE_RANGER: {
                render_ranger(rc, gs, item->foot_sx, item->foot_sy, item->sort_key);
                break;
            }
            case DRAWABLE_SHACK_KID: {
                const ShackKidEntity *kid = &gs->shack_kids[item->data];
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                SimPersonPose k_pose = PERSON_POSE_IDLE;
                if (kid->state == SHACK_KID_WALKING) k_pose = PERSON_POSE_WALK;
                else if (kid->state == SHACK_KID_FIGHTING) k_pose = PERSON_POSE_FIGHT;
                else if (kid->state == SHACK_KID_PICKING_UP) k_pose = PERSON_POSE_CELEBRATE;
                draw_simgolf_person(rc, fx, fy, kid->shirt_color, COLOR_RGB(95, 100, 118),
                                    kid->hat_color, COLOR_RGB(238, 196, 160),
                                    k_pose, (uint32_t)kid->anim_frame, 64,
                                    false, false, 0, item->sort_key, true, 88);
                if (gs->shack_quote_timer <= 0 && kid->speech_timer > 0 && kid->speech_text[0]) {
                    draw_speech_bubble(rc, fx, fy - 34, kid->speech_text, COLOR_RGB(255, 235, 165));
                }
                break;
            }
            case DRAWABLE_FESTIVAL_GOER: {
                const FestivalGoerEntity *fg = &gs->festival_goers[item->data];
                int fx = item->foot_sx;
                int fy = item->foot_sy;
                SimPersonPose f_pose = fg->dancing ? PERSON_POSE_DANCE : PERSON_POSE_WALK;
                draw_simgolf_person(rc, fx, fy, fg->shirt_color, COLOR_RGB(70, 72, 88),
                                    fg->hat_color, COLOR_RGB(236, 192, 154),
                                    f_pose, (uint32_t)fg->anim_frame, 64,
                                    false, false, fg->glow_color, item->sort_key, true, 92);
                if (fg->speech_timer > 0 && fg->speech_text[0]) {
                    draw_speech_bubble(rc, fx, fy - 36, fg->speech_text, COLOR_RGB(210, 255, 235));
                }
                break;
            }
        }
    }
    
    /* 3. SimGolf 3D Parabolic Trajectory Ribbon + High-Visibility Aim Reticle & Flag (Shooting Mode only) */
    if (gs->mode == MODE_PLAY && gs->shooting_mode && (gs->ball.state == BALL_IDLE || !gs->aim_planted)) {
        fixed gz_aim = golf_get_ground_z_fixed(gs, gs->aim_target_x, gs->aim_target_y);
        int asx, asy;
        world_to_screen_fixed(gs->aim_target_x, gs->aim_target_y, gz_aim, rc->camera_x, rc->camera_y, &asx, &asy);
        
        /* 1. Glowing 3D Parabolic Shot Arc + Ground Shadow */
        render_trajectory_preview(rc, gs);
        
        /* 2. Soft Ground Shadow at landing point */
        draw_drop_shadow(rc, asx, asy, 22, 10, 140);
        
        /* 3. Concentric Isometric Reticle Rings (2:1 aspect ratio) */
        int rad_out_x = 24, rad_out_y = 12;
        int rad_in_x = 12, rad_in_y = 6;
        
        /* Outer ring */
        for (int a = 0; a < 256; a += 8) {
            int rx = asx + FROM_FIXED(FMUL(TO_FIXED(rad_out_x), fixed_cos((uint8_t)a)));
            int ry = asy + FROM_FIXED(FMUL(TO_FIXED(rad_out_y), fixed_sin((uint8_t)a)));
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int px = rx + dx, py = ry + dy;
                    if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                        rc->framebuffer[py * rc->width + px] = (dx == 0 && dy == 0) ? COLOR_RGB(255, 235, 60) : COLOR_RGB(20, 20, 20);
                    }
                }
            }
        }
        
        /* Inner ring */
        for (int a = 0; a < 256; a += 12) {
            int rx = asx + FROM_FIXED(FMUL(TO_FIXED(rad_in_x), fixed_cos((uint8_t)a)));
            int ry = asy + FROM_FIXED(FMUL(TO_FIXED(rad_in_y), fixed_sin((uint8_t)a)));
            if (rx >= 0 && rx < rc->width && ry >= 0 && ry < rc->height) {
                rc->framebuffer[ry * rc->width + rx] = COLOR_RGB(255, 255, 255);
            }
        }
        
        /* 4 Cardinal Crosshair Ticks */
        draw_rect(rc, asx - 32, asy - 1, 8, 2, COLOR_RGB(255, 235, 60));
        draw_rect(rc, asx + 24, asy - 1, 8, 2, COLOR_RGB(255, 235, 60));
        draw_rect(rc, asx - 1, asy - 18, 2, 6, COLOR_RGB(255, 235, 60));
        draw_rect(rc, asx - 1, asy + 12, 2, 6, COLOR_RGB(255, 235, 60));
        
        /* 4. Large Flagstick & Animated Waving Pennant */
        int pole_h = 36;
        int pole_top_y = asy - pole_h;
        for (int y = pole_top_y; y <= asy; ++y) {
            uint32_t stripe = ((asy - y) / 5 % 2 == 0) ? COLOR_RGB(245, 245, 250) : COLOR_RGB(225, 45, 45);
            draw_rect(rc, asx - 1, y, 2, 1, stripe);
            draw_rect(rc, asx + 1, y, 1, 1, COLOR_RGB(30, 30, 30));
        }
        /* Golden Finial Ball at top */
        draw_rect(rc, asx - 2, pole_top_y - 3, 4, 4, COLOR_RGB(255, 220, 50));
        draw_rect_border(rc, asx - 2, pole_top_y - 3, 4, 4, COLOR_RGB(130, 90, 20));
        
        /* Waving Pennant Triangular Flag */
        int wave_shift = ((rc->tick_count / 8) % 4);
        for (int dy = 0; dy < 14; ++dy) {
            int flag_w = 22 - (dy * 20) / 14 + (dy < 6 ? wave_shift : 0);
            int fy = pole_top_y + 2 + dy;
            draw_rect(rc, asx + 2, fy, flag_w, 1, (dy % 4 < 2) ? COLOR_RGB(235, 40, 40) : COLOR_RGB(255, 65, 65));
            draw_rect(rc, asx + 2 + flag_w, fy, 1, 1, COLOR_RGB(120, 20, 20));
        }
        
        /* 5. Yardage & Surface Badge (Large high-contrast pill box) */
        SurfaceType surf = golf_get_surface_at(gs, gs->aim_target_x, gs->aim_target_y);
        const char *surf_name = golf_get_surface_name(surf);
        char badge_text[64];
        snprintf(badge_text, sizeof(badge_text), "%d YDS  %s", gs->aim_distance_yds, surf_name);
        int badge_tw = (int)strlen(badge_text) * 8;
        int badge_w = badge_tw + 20;
        int badge_h = 24;
        int badge_x = asx - badge_w / 2;
        int badge_y = pole_top_y - 28;
        draw_rect_alpha(rc, badge_x, badge_y, badge_w, badge_h, COLOR_RGB(16, 24, 32), 225);
        draw_rect_border(rc, badge_x, badge_y, badge_w, badge_h, gs->aim_planted ? COLOR_RGB(95, 225, 125) : COLOR_RGB(255, 215, 65));
        draw_text(rc, badge_x + 10, badge_y + 8, badge_text, COLOR_RGB(255, 255, 255), true);
        
        /* Aim Status Tag */
        if (gs->aim_planted) {
            draw_rect_alpha(rc, asx - 44, asy + 14, 88, 18, COLOR_RGB(20, 55, 30), 225);
            draw_rect_border(rc, asx - 44, asy + 14, 88, 18, COLOR_RGB(80, 235, 120));
            draw_text(rc, asx - 36, asy + 19, "AIM LOCKED", COLOR_RGB(140, 255, 160), true);
        } else {
            /* Bouncing prompt arrow */
            int bounce_y = ((rc->tick_count / 6) % 6);
            draw_text(rc, asx - 22, badge_y - 12 - bounce_y, "[A] LOCK", COLOR_RGB(255, 235, 90), true);
        }
    }
}

/* ========================================================================= */
/* HUD & UI RENDER PASS                                                      */
/* ========================================================================= */

void render_hud(RenderContext *rc, const GolfState *gs) {
    /* 1. Optional Minimap Radar */
    if (rc->show_minimap) {
        render_minimap(rc, gs);
    }

    /* 2. Top-Left Tournament Leaderboard (matches SimGolf layout) */
    if (rc->show_leaderboard) {
        int lb_x = 12, lb_y = 10, lb_w = 240, lb_h = 122;
        draw_beveled_pill(rc, lb_x, lb_y, lb_w, lb_h,
                          COLOR_RGB(14, 22, 34), COLOR_RGB(90, 115, 150), COLOR_RGB(8, 12, 18), 210);
        draw_text(rc, lb_x + 8, lb_y + 7, golf_get_tournament_name(gs->theme), COLOR_RGB(255, 228, 115), true);
        char purse_buf[64];
        snprintf(purse_buf, sizeof(purse_buf), "$%d PURSE  H1/PAR %d", gs->tournament_purse, gs->par);
        draw_text(rc, lb_x + 8, lb_y + 20, purse_buf, COLOR_RGB(200, 215, 230), false);
        draw_rect(rc, lb_x + 6, lb_y + 32, lb_w - 12, 1, COLOR_RGB(65, 85, 115));

        typedef struct {
            const char *name;
            int score;
            bool is_player;
        } LbRow;
        LbRow rows[1 + MAX_RIVALS];
        rows[0].name = "Danny Noonan";
        rows[0].score = gs->strokes - gs->par;
        rows[0].is_player = true;
        int row_count = 1;
        for (int r = 0; r < MAX_RIVALS; ++r) {
            if (gs->rivals[r].name[0] != '\0') {
                rows[row_count].name = gs->rivals[r].name;
                rows[row_count].score = gs->rivals[r].total_rel_par;
                rows[row_count].is_player = false;
                row_count++;
            }
        }
        /* Insertion sort ascending by score to par */
        for (int i = 1; i < row_count; ++i) {
            LbRow key = rows[i];
            int j = i - 1;
            while (j >= 0 && rows[j].score > key.score) {
                rows[j + 1] = rows[j];
                j--;
            }
            rows[j + 1] = key;
        }
        for (int i = 0; i < row_count && i < 6; ++i) {
            char sc_str[16];
            if (rows[i].score == 0) snprintf(sc_str, sizeof(sc_str), "(E)");
            else if (rows[i].score > 0) snprintf(sc_str, sizeof(sc_str), "(+%d)", rows[i].score);
            else snprintf(sc_str, sizeof(sc_str), "(%d)", rows[i].score);

            char line_buf[64];
            snprintf(line_buf, sizeof(line_buf), "%d. %-14.14s %s", i + 1, rows[i].name, sc_str);
            uint32_t col = rows[i].is_player ? COLOR_RGB(85, 255, 110) : COLOR_RGB(220, 228, 238);
            draw_text(rc, lb_x + 8, lb_y + 37 + i * 13, line_buf, col, rows[i].is_player);
        }
    }

    /* 3. Top-Center Hole / Pin / Wind Pill */
    {
        int inf_x = rc->show_leaderboard ? 260 : 12;
        int right_limit = rc->width - 456;
        int inf_w = right_limit - inf_x;
        if (inf_w > 340) inf_w = 340;
        if (inf_w >= 210) {
            draw_beveled_pill(rc, inf_x, 10, inf_w, 34,
                              COLOR_RGB(16, 24, 36), COLOR_RGB(95, 120, 155), COLOR_RGB(8, 12, 18), 210);
            char top1[64], top2[64];
            snprintf(top1, sizeof(top1), "HOLE 1  PAR %d  %d YDS", gs->par, gs->hole_yards);
            snprintf(top2, sizeof(top2), "STK:%d  PIN:%dY  WIND:%dMPH",
                     gs->strokes, golf_distance_to_pin_yards(gs), gs->wind.speed);
            draw_text(rc, inf_x + 10, 14, top1, COLOR_RGB(255, 235, 95), true);
            draw_text(rc, inf_x + 10, 27, top2, COLOR_RGB(160, 225, 255), true);
        }
    }

    /* 4. Top-Right Action Strip (compact pills left of metrics) */
    int btn_replay_x = rc->width - 446;
    draw_beveled_pill(rc, btn_replay_x, 12, 80, 28,
                      COLOR_RGB(32, 68, 56), COLOR_RGB(100, 185, 145), COLOR_RGB(16, 36, 28), 220);
    draw_text(rc, btn_replay_x + 16, 22, "REPLAY", COLOR_RGB(255, 255, 255), true);

    int btn_rand_x = rc->width - 360;
    draw_beveled_pill(rc, btn_rand_x, 12, 80, 28,
                      COLOR_RGB(32, 54, 80), COLOR_RGB(95, 145, 195), COLOR_RGB(16, 28, 44), 220);
    draw_text(rc, btn_rand_x + 16, 22, "RANDOM", COLOR_RGB(255, 255, 255), true);

    int btn_mode_x = rc->width - 274;
    uint32_t mfill = (gs->mode == MODE_PLAY) ? COLOR_RGB(42, 128, 62) : COLOR_RGB(168, 108, 32);
    uint32_t mhi   = (gs->mode == MODE_PLAY) ? COLOR_RGB(120, 225, 145) : COLOR_RGB(240, 185, 95);
    draw_beveled_pill(rc, btn_mode_x, 12, 88, 28, mfill, mhi, COLOR_RGB(18, 24, 30), 230);
    draw_text(rc, btn_mode_x + 18, 22, (gs->mode == MODE_PLAY) ? "DESIGN" : "PLAY", COLOR_RGB(255, 255, 255), true);

    /* 5. Top-Right SimGolf 3-Metric Pill Stack (Funds, Happiness, Challenge) */
    {
        int rx = rc->width - 178;
        int rw = 166;
        /* Pill 1: Club Funds */
        draw_beveled_pill(rc, rx, 12, rw, 28,
                          COLOR_RGB(16, 24, 36), COLOR_RGB(115, 140, 185), COLOR_RGB(8, 12, 20), 225);
        char fbuf[32];
        snprintf(fbuf, sizeof(fbuf), "%d", gs->club_funds);
        draw_text_2x(rc, rx + 12, 18, fbuf, COLOR_RGB(88, 255, 120), true);
        draw_circle_filled(rc, rx + 148, 26, 12, COLOR_RGB(118, 130, 188), 255);
        draw_circle_outline(rc, rx + 148, 26, 12, COLOR_RGB(215, 225, 255));
        draw_text(rc, rx + 145, 22, "$", COLOR_RGB(255, 245, 150), true);

        /* Pill 2: Course Happiness */
        draw_beveled_pill(rc, rx, 44, rw, 28,
                          COLOR_RGB(16, 24, 36), COLOR_RGB(115, 140, 185), COLOR_RGB(8, 12, 20), 225);
        char hbuf[32];
        snprintf(hbuf, sizeof(hbuf), "%d", gs->happiness_rating);
        draw_text_2x(rc, rx + 42, 50, hbuf, COLOR_RGB(255, 216, 80), true);
        draw_circle_filled(rc, rx + 148, 58, 12, COLOR_RGB(118, 130, 188), 255);
        draw_circle_outline(rc, rx + 148, 58, 12, COLOR_RGB(215, 225, 255));
        draw_mood_badge(rc, rx + 148, 58, gs->happiness_rating);

        /* Pill 3: Challenge Rating (e.g. 1.74) */
        draw_beveled_pill(rc, rx, 76, rw, 28,
                          COLOR_RGB(16, 24, 36), COLOR_RGB(115, 140, 185), COLOR_RGB(8, 12, 20), 225);
        char cbuf[32];
        snprintf(cbuf, sizeof(cbuf), "%d.%02d", gs->challenge_rating_x100 / 100, gs->challenge_rating_x100 % 100);
        draw_text_2x(rc, rx + 36, 82, cbuf, COLOR_RGB(112, 232, 255), true);
        draw_circle_filled(rc, rx + 148, 90, 12, COLOR_RGB(118, 130, 188), 255);
        draw_circle_outline(rc, rx + 148, 90, 12, COLOR_RGB(215, 225, 255));
        draw_circle_filled(rc, rx + 148, 90, 5, COLOR_RGB(248, 250, 255), 255);
        draw_rect(rc, rx + 148, 82, 2, 7, COLOR_RGB(235, 55, 55));
    }

    /* 6. Bottom-Left Sculpted SimGolf Command Pod */
    {
        int pod_x = 8, pod_y = rc->height - 94, pod_w = 216, pod_h = 88;
        draw_beveled_pill(rc, pod_x, pod_y, pod_w, pod_h,
                          COLOR_RGB(95, 108, 152), COLOR_RGB(175, 188, 232), COLOR_RGB(35, 42, 68), 240);
        draw_beveled_pill(rc, pod_x + 4, pod_y + 4, pod_w - 8, pod_h - 8,
                          COLOR_RGB(62, 74, 112), COLOR_RGB(40, 48, 76), COLOR_RGB(145, 160, 210), 235);

        /* Top 5 circular buttons: Mode, Leaderboard, Minimap, Music, Sneak */
        const char *circ_lbl[5] = {
            (gs->mode == MODE_BUILD) ? "PLY" : "BLD",
            "LB", "MAP", "MUS", "SNK"
        };
        bool circ_on[5] = {
            (gs->mode == MODE_BUILD),
            rc->show_leaderboard,
            rc->show_minimap,
            rc->lounge_music_on,
            gs->is_sneak_on
        };
        for (int i = 0; i < 5; ++i) {
            int cx = 30 + i * 42;
            int cy = pod_y + 24;
            uint32_t cfill = circ_on[i] ? COLOR_RGB(60, 145, 95) : COLOR_RGB(46, 56, 92);
            if (i == 4 && gs->is_sneak_on) cfill = COLOR_RGB(185, 65, 50);
            uint32_t cedg = circ_on[i] ? COLOR_RGB(255, 225, 95) : COLOR_RGB(175, 190, 235);
            draw_circle_filled(rc, cx, cy, 16, cfill, 255);
            draw_circle_outline(rc, cx, cy, 16, cedg);
            int lx = cx - ((int)strlen(circ_lbl[i]) * 8) / 2;
            draw_text(rc, lx, cy - 4, circ_lbl[i], COLOR_RGB(255, 255, 255), true);
        }

        /* Bottom row speed (||, 1x, 2x) and zoom (Z-, Z+) pills */
        int spd_x[3] = { 16, 54, 92 };
        const char *spd_lbl[3] = { "||", "1x", "2x" };
        for (int i = 0; i < 3; ++i) {
            bool act = (gs->sim_speed == i);
            draw_beveled_pill(rc, spd_x[i], pod_y + 54, 34, 24,
                              act ? COLOR_RGB(65, 155, 85) : COLOR_RGB(40, 48, 78),
                              act ? COLOR_RGB(165, 245, 175) : COLOR_RGB(120, 135, 185),
                              COLOR_RGB(20, 24, 42), 245);
            int tx = spd_x[i] + (34 - (int)strlen(spd_lbl[i]) * 8) / 2;
            draw_text(rc, tx, pod_y + 62, spd_lbl[i], act ? COLOR_RGB(255, 250, 160) : COLOR_RGB(220, 230, 245), true);
        }
        draw_beveled_pill(rc, 132, pod_y + 54, 38, 24,
                          COLOR_RGB(42, 62, 96), COLOR_RGB(125, 155, 205), COLOR_RGB(20, 28, 46), 245);
        draw_text(rc, 143, pod_y + 62, "Z-", COLOR_RGB(220, 238, 255), true);

        draw_beveled_pill(rc, 174, pod_y + 54, 38, 24,
                          COLOR_RGB(42, 62, 96), COLOR_RGB(125, 155, 205), COLOR_RGB(20, 28, 46), 245);
        draw_text(rc, 185, pod_y + 62, "Z+", COLOR_RGB(220, 238, 255), true);
    }

    /* 7. Bottom-Center Deck (Mode-specific) */
    if (gs->mode == MODE_BUILD) {
        int btm_y = rc->height - 88;
        int btm_h = 80;
        /* Selected Item Card */
        int card_x = 232, card_w = 210;
        draw_beveled_pill(rc, card_x, btm_y, card_w, btm_h,
                          COLOR_RGB(24, 36, 54),
                          (gs->edit_phase == EDIT_PHASE_PLACING) ? COLOR_RGB(95, 225, 125) : COLOR_RGB(255, 215, 65),
                          COLOR_RGB(10, 14, 22), 235);
        char cat_str[64];
        snprintf(cat_str, sizeof(cat_str), "[%s %d/%d] $%d",
                 golf_get_tool_category_name(gs->current_tool),
                 gs->current_tool + 1, TOOL_COUNT,
                 golf_get_tool_cost(gs->current_tool));
        draw_text(rc, card_x + 8, btm_y + 8, cat_str, COLOR_RGB(150, 215, 245), true);
        const char *tname = golf_get_tool_name(gs->current_tool);
        if ((int)strlen(tname) <= 12) {
            draw_text_2x(rc, card_x + 8, btm_y + 24, tname, COLOR_RGB(255, 235, 90), true);
        } else {
            draw_text(rc, card_x + 8, btm_y + 29, tname, COLOR_RGB(255, 235, 90), true);
            draw_text(rc, card_x + 9, btm_y + 29, tname, COLOR_RGB(255, 235, 90), false);
        }
        if (gs->edit_phase == EDIT_PHASE_CHOOSING) {
            draw_text(rc, card_x + 8, btm_y + 56, "[A] CONFIRM CHOICE", COLOR_RGB(120, 245, 130), true);
        } else {
            draw_text(rc, card_x + 8, btm_y + 56, "PLACING | [B] BACK", COLOR_RGB(255, 215, 65), true);
        }

        /* Middle Dynamic Carousel / Placing Prompt */
        int mid_x = 450, mid_w = rc->width - 588;
        if (mid_w < 240) mid_w = 240;
        if (gs->edit_phase == EDIT_PHASE_CHOOSING) {
            draw_beveled_pill(rc, mid_x, btm_y, mid_w, btm_h,
                              COLOR_RGB(20, 28, 42), COLOR_RGB(85, 115, 155), COLOR_RGB(10, 14, 22), 235);
            int slots = (mid_w - 16) / 118;
            if ((slots & 1) == 0) slots--;
            if (slots < 3) slots = 3;
            int half = slots / 2;
            int strip_w = slots * 118 - 4;
            int start_x = mid_x + (mid_w - strip_w) / 2;
            for (int off = -half; off <= half; ++off) {
                int t_idx = ((int)gs->current_tool + off + TOOL_COUNT * 4) % TOOL_COUNT;
                int item_x = start_x + (off + half) * 118;
                int item_y = btm_y + 8;
                bool is_sel = (off == 0);
                draw_beveled_pill(rc, item_x, item_y, 114, 44,
                                  is_sel ? COLOR_RGB(45, 115, 75) : COLOR_RGB(28, 40, 56),
                                  is_sel ? COLOR_RGB(255, 235, 90) : COLOR_RGB(75, 95, 125),
                                  COLOR_RGB(14, 18, 26), 235);
                char cost_tag[32];
                snprintf(cost_tag, sizeof(cost_tag), "%s $%d",
                         golf_get_tool_category_name((BuildTool)t_idx),
                         golf_get_tool_cost((BuildTool)t_idx));
                draw_text(rc, item_x + 5, item_y + 6, cost_tag,
                          is_sel ? COLOR_RGB(255, 245, 150) : COLOR_RGB(140, 175, 205), false);
                char slot_lbl[14];
                snprintf(slot_lbl, 13, "%s", golf_get_tool_name((BuildTool)t_idx));
                draw_text(rc, item_x + 5, item_y + 22, slot_lbl,
                          is_sel ? COLOR_RGB(255, 255, 255) : COLOR_RGB(205, 220, 235), true);
            }
            draw_text(rc, mid_x + 14, btm_y + 60, "[L1] PREV  |  [R1] NEXT  |  [A] CONFIRM  |  [B] PLACE",
                      COLOR_RGB(200, 220, 245), true);
        } else {
            draw_beveled_pill(rc, mid_x, btm_y, mid_w, btm_h,
                              COLOR_RGB(20, 38, 28), COLOR_RGB(85, 185, 115), COLOR_RGB(10, 20, 14), 235);
            draw_text_2x(rc, mid_x + 18, btm_y + 10, "[A] PLACE / PAINT TILE", COLOR_RGB(255, 255, 255), true);
            draw_text(rc, mid_x + 18, btm_y + 36, "[B] FINISH & PICK ITEM", COLOR_RGB(255, 215, 65), true);
            draw_text(rc, mid_x + 18, btm_y + 56, "D-PAD: STEP  |  STICK/MOUSE: GLIDE  |  L1/R1: CYCLE",
                      COLOR_RGB(185, 220, 245), false);
        }

        /* Brush Size Card */
        int brush_x = rc->width - 130;
        draw_beveled_pill(rc, brush_x, btm_y, 120, btm_h,
                          COLOR_RGB(35, 55, 78), COLOR_RGB(105, 145, 185), COLOR_RGB(16, 24, 36), 235);
        draw_text(rc, brush_x + 16, btm_y + 10, "BRUSH SIZE", COLOR_RGB(185, 215, 245), true);
        draw_text_2x(rc, brush_x + 26, btm_y + 28, (gs->brush_size == 1) ? "1 x 1" : "3 x 3", COLOR_RGB(255, 235, 90), true);
        draw_text(rc, brush_x + 22, btm_y + 58, "[X] TOGGLE", COLOR_RGB(120, 205, 255), false);
    } else if (!gs->shooting_mode && gs->ball.state == BALL_IDLE) {
        /* PLAY BROWSE MODE HUD: Clean SimGolf Course Inspection Bar */
        int btm_x = 232, btm_y = rc->height - 88, btm_w = rc->width - 242, btm_h = 80;
        if (btm_w < 320) btm_w = 320;
        draw_beveled_pill(rc, btm_x, btm_y, btm_w, btm_h,
                          COLOR_RGB(28, 42, 68), COLOR_RGB(145, 165, 225), COLOR_RGB(14, 20, 34), 238);
        draw_text_2x(rc, btm_x + 16, btm_y + 12, "BROWSE COURSE  |  CLICK FAIRWAY TO AIM SHOT", COLOR_RGB(255, 238, 120), true);
        draw_text(rc, btm_x + 16, btm_y + 44,
                  "SCROLL MOUSE TO SCREEN EDGES OR DRAG RIGHT-BUTTON TO PAN  |  WHEEL / Z+ ZOOM  |  [K] CADDY SHACK",
                  COLOR_RGB(190, 220, 248), true);
        int aim_x = rc->width - 188;
        draw_beveled_pill(rc, aim_x, btm_y + 14, 170, 52,
                          COLOR_RGB(48, 138, 72), COLOR_RGB(125, 240, 145), COLOR_RGB(18, 52, 28), 245);
        draw_text_2x(rc, aim_x + 22, btm_y + 28, "AIM SHOT", COLOR_RGB(255, 255, 255), true);
    } else {
        /* PLAY SHOOTING MODE HUD */
        /* 5 Oval Shot-Shaping Tabs above Bottom Card */
        int tab_y = rc->height - 118;
        const char *shape_lbl[SHOT_SHAPE_COUNT] = { "NORM", "LOB", "PNCH", "DRAW", "FADE" };
        for (int i = 0; i < SHOT_SHAPE_COUNT; ++i) {
            int tx = 234 + i * 92;
            if (tx + 88 > rc->width - 8) break;
            bool sel = ((int)gs->shot_shape == i);
            draw_beveled_pill(rc, tx, tab_y, 88, 26,
                              sel ? COLOR_RGB(142, 165, 235) : COLOR_RGB(62, 74, 114),
                              sel ? COLOR_RGB(220, 245, 255) : COLOR_RGB(125, 140, 190),
                              COLOR_RGB(25, 30, 50), 235);
            /* Mini green trajectory arc preview inside tab */
            int ax = tx + 8, ay = tab_y + 17;
            uint32_t acol = sel ? COLOR_RGB(40, 245, 110) : COLOR_RGB(120, 215, 145);
            if (i == SHOT_NORMAL) {
                draw_line_thick(rc, ax, ay, ax + 14, ay - 9, acol, 255, 1);
                draw_line_thick(rc, ax + 14, ay - 9, ax + 26, ay - 2, acol, 255, 1);
            } else if (i == SHOT_HIGH_LOB) {
                draw_line_thick(rc, ax, ay, ax + 13, ay - 12, acol, 255, 1);
                draw_line_thick(rc, ax + 13, ay - 12, ax + 25, ay, acol, 255, 1);
            } else if (i == SHOT_LOW_PUNCH) {
                draw_line_thick(rc, ax, ay, ax + 14, ay - 4, acol, 255, 1);
                draw_line_thick(rc, ax + 14, ay - 4, ax + 26, ay - 1, acol, 255, 1);
            } else if (i == SHOT_DRAW) {
                draw_line_thick(rc, ax, ay, ax + 16, ay - 10, acol, 255, 1);
                draw_line_thick(rc, ax + 16, ay - 10, ax + 22, ay - 6, COLOR_RGB(255, 235, 90), 255, 1);
            } else {
                draw_line_thick(rc, ax, ay, ax + 10, ay - 10, acol, 255, 1);
                draw_line_thick(rc, ax + 10, ay - 10, ax + 24, ay - 2, COLOR_RGB(255, 185, 90), 255, 1);
            }
            draw_text(rc, tx + 42, tab_y + 9, shape_lbl[i], sel ? COLOR_RGB(18, 24, 58) : COLOR_RGB(230, 238, 255), !sel);
        }

        /* SimGolf Periwinkle Golfer Card */
        int card_x = 232, card_y = rc->height - 88, card_w = 216, card_h = 80;
        draw_beveled_pill(rc, card_x, card_y, card_w, card_h,
                          COLOR_RGB(158, 170, 226), COLOR_RGB(218, 228, 255), COLOR_RGB(55, 65, 108), 242);
        const ClubData *cdata = golf_get_club_data(gs->current_club);
        SurfaceType ball_surf = golf_get_surface_at(gs, gs->ball.x, gs->ball.y);
        char l1[48], l2[48], l3[48], l4[48];
        snprintf(l1, sizeof(l1), "Attitude: %s", golf_get_attitude_name(golf_get_attitude(gs)));
        snprintf(l2, sizeof(l2), "Club: %s", cdata->name);
        snprintf(l3, sizeof(l3), "Target:%dY [L1/R1]", gs->aim_distance_yds);
        snprintf(l4, sizeof(l4), "Lie: %s", golf_get_surface_name(ball_surf));
        draw_text(rc, card_x + 10, card_y + 9,  l1, COLOR_RGB(18, 24, 62), false);
        draw_text(rc, card_x + 10, card_y + 26, l2, COLOR_RGB(18, 24, 62), false);
        draw_text(rc, card_x + 10, card_y + 43, l3, COLOR_RGB(28, 36, 86), false);
        draw_text(rc, card_x + 10, card_y + 60, l4, COLOR_RGB(18, 24, 62), false);

        /* Giant Clean Dynamic Swing Gauge + BROWSE pill */
        int br_w = 84;
        int sg_x = 456, sg_y = rc->height - 88, sg_w = rc->width - 466 - br_w - 6, sg_h = 80;
        if (sg_w < 160) sg_w = 160;
        draw_beveled_pill(rc, sg_x, sg_y, sg_w, sg_h,
                          COLOR_RGB(30, 42, 68), COLOR_RGB(145, 160, 220), COLOR_RGB(14, 20, 34), 240);

        int trk_x = sg_x + 14;
        int trk_w = sg_w - 28;
        int trk_h = 32;
        int trk_y = sg_y + (sg_h - trk_h) / 2;
        draw_rect(rc, trk_x, trk_y, trk_w, trk_h, COLOR_RGB(22, 30, 44));
        draw_rect_border(rc, trk_x, trk_y, trk_w, trk_h, COLOR_RGB(95, 115, 155));

        int sw_x = trk_x + (trk_w * gs->swing.sweetspot_center) / FIXED_ONE;
        int sw_w = (trk_w * gs->swing.sweetspot_width * 2) / FIXED_ONE;
        if (sw_w < 20) sw_w = 20;
        draw_rect(rc, sw_x - sw_w / 2, trk_y + 2, sw_w, trk_h - 4, COLOR_RGB(245, 210, 45));
        draw_rect_border(rc, sw_x - sw_w / 2, trk_y + 1, sw_w, trk_h - 2, COLOR_RGB(255, 245, 120));

        if (gs->swing.state >= SWING_STATE_ACCURACY) {
            int fill_w = (trk_w * gs->swing.locked_power) / FIXED_ONE;
            draw_rect_alpha(rc, trk_x + 1, trk_y + 2, fill_w, trk_h - 4, COLOR_RGB(60, 195, 90), 185);
        }

        int needle_x = trk_x + (trk_w * gs->swing.cursor_pos) / FIXED_ONE;
        draw_rect(rc, needle_x - 2, trk_y - 4, 5, trk_h + 8, COLOR_RGB(255, 255, 255));
        draw_rect_border(rc, needle_x - 3, trk_y - 5, 7, trk_h + 10, COLOR_RGB(20, 20, 20));

        int br_x = rc->width - 94;
        draw_beveled_pill(rc, br_x, sg_y, br_w, sg_h,
                          COLOR_RGB(78, 52, 42), COLOR_RGB(215, 155, 115), COLOR_RGB(34, 20, 16), 240);
        draw_text(rc, br_x + 16, sg_y + 24, "BROWSE", COLOR_RGB(255, 235, 180), true);
        draw_text(rc, br_x + 18, sg_y + 44, "[RMB]", COLOR_RGB(205, 190, 160), true);
    }

    /* 8. Floating Notification Banner */
    if (gs->banner_timer > 0) {
        int ban_w = 520, ban_h = 34;
        int ban_x = rc->width / 2 - ban_w / 2;
        int ban_y = 52;
        draw_beveled_pill(rc, ban_x, ban_y, ban_w, ban_h,
                          COLOR_RGB(15, 25, 36), COLOR_RGB(255, 215, 65), COLOR_RGB(10, 14, 20), 235);
        int text_len = (int)strlen(gs->banner_text);
        int tx = ban_x + (ban_w - text_len * 8) / 2;
        draw_text(rc, tx, ban_y + 13, gs->banner_text, COLOR_RGB(255, 245, 120), true);
    }
}

/* ========================================================================= */
/* MAIN RENDER ENTRYPOINT                                                    */
/* ========================================================================= */

void render_frame(RenderContext *rc, const GolfState *gs) {
    rc->tick_count++;

    if (gs->mode == MODE_SPLASH) {
        if (rc->hud_framebuffer != NULL) {
            memset(rc->hud_framebuffer, 0, (size_t)rc->width * (size_t)rc->height * sizeof(uint32_t));
        }
        render_splash_screen(rc, rc->tick_count);
        return;
    }
    if (gs->mode == MODE_SETUP) {
        if (rc->hud_framebuffer != NULL) {
            memset(rc->hud_framebuffer, 0, (size_t)rc->width * (size_t)rc->height * sizeof(uint32_t));
        }
        render_setup_screen(rc, gs, rc->tick_count);
        return;
    }

    render_world(rc, gs);

    if (rc->hud_framebuffer != NULL) {
        memset(rc->hud_framebuffer, 0, (size_t)rc->width * (size_t)rc->height * sizeof(uint32_t));
        uint32_t *orig_fb = rc->framebuffer;
        rc->framebuffer = rc->hud_framebuffer;
        render_hud(rc, gs);
        rc->framebuffer = orig_fb;
    } else {
        render_hud(rc, gs);
    }
}

static void draw_text_scaled(RenderContext *rc, int32_t x, int32_t y, const char *str, uint32_t color, int scale, bool shadow) {
    if (!str || scale <= 0) return;
    int cur_x = x;
    while (*str) {
        char ch = *str++;
        if (ch >= 32 && ch <= 126) {
            const uint8_t *glyph = g_font8x8[ch - 32];
            for (int gy = 0; gy < 8; ++gy) {
                uint8_t row = glyph[gy];
                for (int gx = 0; gx < 8; ++gx) {
                    if (row & (0x80 >> gx)) {
                        int px0 = cur_x + gx * scale;
                        int py0 = y + gy * scale;
                        if (shadow) {
                            for (int dy = 0; dy < scale; ++dy) {
                                for (int dx = 0; dx < scale; ++dx) {
                                    int spx = px0 + dx + scale;
                                    int spy = py0 + dy + scale;
                                    if (spx >= 0 && spx < rc->width && spy >= 0 && spy < rc->height) {
                                        rc->framebuffer[spy * rc->width + spx] = COLOR_RGB(15, 12, 18);
                                    }
                                }
                            }
                        }
                        for (int dy = 0; dy < scale; ++dy) {
                            for (int dx = 0; dx < scale; ++dx) {
                                int px = px0 + dx;
                                int py = py0 + dy;
                                if (px >= 0 && px < rc->width && py >= 0 && py < rc->height) {
                                    rc->framebuffer[py * rc->width + px] = color;
                                }
                            }
                        }
                    }
                }
            }
        }
        cur_x += 8 * scale;
    }
}

/* Native High-Definition Responsive Splash Screen Renderer */
void render_splash_screen(RenderContext *rc, uint32_t tick_count) {
    int cx = rc->width / 2;
    int sky_h = (rc->height * 57) / 100;
    if (sky_h < 320) sky_h = 320;
    int horizon_shift = sky_h - 440;
    int x_off = cx - 512;

    /* 1. Golden Hour Sunset Sky Gradient (y = 0..sky_h) */
    for (int y = 0; y < sky_h && y < rc->height; ++y) {
        float t = (float)y / (float)sky_h;
        int r, g, b;
        if (t < 0.40f) {
            float f = t / 0.40f;
            r = (int)(20.0f * (1.0f - f) + 95.0f * f);
            g = (int)(32.0f * (1.0f - f) + 55.0f * f);
            b = (int)(75.0f * (1.0f - f) + 88.0f * f);
        } else if (t < 0.75f) {
            float f = (t - 0.40f) / 0.35f;
            r = (int)(95.0f * (1.0f - f) + 215.0f * f);
            g = (int)(55.0f * (1.0f - f) + 105.0f * f);
            b = (int)(88.0f * (1.0f - f) + 55.0f * f);
        } else {
            float f = (t - 0.75f) / 0.25f;
            r = (int)(215.0f * (1.0f - f) + 255.0f * f);
            g = (int)(105.0f * (1.0f - f) + 195.0f * f);
            b = (int)(55.0f * (1.0f - f) + 90.0f * f);
        }
        uint32_t col = COLOR_RGB(r, g, b);
        for (int x = 0; x < rc->width; ++x) {
            rc->framebuffer[y * rc->width + x] = col;
        }
    }

    /* 2. Setting Sun Orb & Glowing Corona */
    int sun_cx = x_off + 780;
    int sun_cy = horizon_shift + 230;
    for (int dy = -75; dy <= 75; ++dy) {
        int py = sun_cy + dy;
        if (py < 0 || py >= rc->height) continue;
        for (int dx = -75; dx <= 75; ++dx) {
            int px = sun_cx + dx;
            if (px < 0 || px >= rc->width) continue;
            int d2 = dx * dx + dy * dy;
            if (d2 <= 50 * 50) {
                rc->framebuffer[py * rc->width + px] = COLOR_RGB(255, 252, 215);
            } else if (d2 <= 75 * 75) {
                int a = 200 - ((d2 - 50 * 50) * 200) / (75 * 75 - 50 * 50);
                rc->framebuffer[py * rc->width + px] = alpha_blend_pixel(rc->framebuffer[py * rc->width + px], COLOR_RGB(255, 210, 95), (uint8_t)a);
            }
        }
    }

    /* Subtle Golden Clouds */
    for (int cy = 160; cy <= 280; cy += 50) {
        int py0 = cy + horizon_shift;
        for (int x = 0; x < rc->width; ++x) {
            int cloud = (int)(sinf((float)(x + cy * 7) * 0.015f) * 12.0f);
            if (cloud > 4) {
                int py = py0 + cloud;
                if (py >= 0 && py < rc->height) {
                    rc->framebuffer[py * rc->width + x] = alpha_blend_pixel(rc->framebuffer[py * rc->width + x], COLOR_RGB(245, 175, 120), 80);
                }
            }
        }
    }

    /* 3. Distant Purple Mountain Ridge */
    for (int x = 0; x < rc->width; ++x) {
        int my = sky_h - 110 + (int)(sinf((float)x * 0.008f) * 36.0f + cosf((float)x * 0.021f) * 16.0f);
        if (my < 0) my = 0;
        for (int y = my; y < sky_h && y < rc->height; ++y) {
            int light = (y - my < 10) ? 22 : 0;
            rc->framebuffer[y * rc->width + x] = COLOR_RGB(65 + light, 48 + light, 78 + light);
        }
    }

    /* 4. Pine Foothills Silhouette */
    for (int x = 0; x < rc->width; ++x) {
        int fy = sky_h - 65 + (int)(sinf((float)x * 0.018f) * 20.0f + cosf((float)x * 0.045f) * 10.0f);
        if (fy < 0) fy = 0;
        for (int y = fy; y < sky_h && y < rc->height; ++y) {
            rc->framebuffer[y * rc->width + x] = COLOR_RGB(38, 55, 48);
        }
    }

    /* 5. Rolling Emerald Fairway Turf & Course Landscape */
    int turf_start = sky_h - 70;
    if (turf_start < 0) turf_start = 0;
    for (int y = turf_start; y < rc->height; ++y) {
        float t = (float)(y - turf_start) / (float)(rc->height - turf_start);
        for (int x = 0; x < rc->width; ++x) {
            int hill_offset = (int)(sinf((float)x * 0.007f) * 20.0f + cosf((float)x * 0.016f) * 10.0f);
            if (y < sky_h - 45 + hill_offset) continue;

            int stripe = ((x + y) / 24) & 1;
            int r = stripe ? (int)(55.0f * (1.0f - t) + 42.0f * t) : (int)(45.0f * (1.0f - t) + 34.0f * t);
            int g = stripe ? (int)(155.0f * (1.0f - t) + 115.0f * t) : (int)(135.0f * (1.0f - t) + 98.0f * t);
            int b = stripe ? (int)(45.0f * (1.0f - t) + 32.0f * t) : (int)(38.0f * (1.0f - t) + 26.0f * t);
            rc->framebuffer[y * rc->width + x] = COLOR_RGB(r, g, b);
        }
    }

    /* 6. Grand Georgian Clubhouse on High Bluff */
    render_clubhouse(rc, x_off + 205, horizon_shift + 420);

    /* 6c. Weathered Caddyshack Building with Caddy Kids */
    int shack_x = x_off + 95;
    int shack_y = horizon_shift + 445;
    draw_drop_shadow(rc, shack_x + 35, shack_y + 40, 36, 14, 140);
    for (int y = 14; y <= 40; ++y) {
        for (int x = 6; x <= 64; ++x) {
            int plank = (y % 3 == 0) ? -16 : 8;
            draw_rect(rc, shack_x + x, shack_y + y, 1, 1, COLOR_RGB(110 + plank, 95 + plank, 78 + plank));
        }
    }
    for (int y = 0; y <= 14; ++y) {
        for (int x = 2; x <= 68; ++x) {
            if (x >= 2 + (14 - y) && x <= 68 - (14 - y)) {
                int tin = (x % 4 == 0) ? 18 : -14;
                draw_rect(rc, shack_x + x, shack_y + y, 1, 1, COLOR_RGB(85 + tin, 88 + tin, 92 + tin));
            }
        }
    }
    draw_rect(rc, shack_x + 28, shack_y + 20, 14, 20, COLOR_RGB(28, 22, 18));
    draw_rect(rc, shack_x + 16, shack_y + 15, 40, 8, COLOR_RGB(65, 48, 35));
    draw_text(rc, shack_x + 18, shack_y + 15, "CADDY", COLOR_RGB(255, 225, 120), false);

    /* 3 Caddy Kids hanging around in white pants and red & black shirts */
    draw_rect(rc, shack_x + 18, shack_y + 24, 5, 5, COLOR_RGB(245, 205, 175));
    draw_rect(rc, shack_x + 17, shack_y + 29, 7, 7, COLOR_RGB(220, 35, 35));
    draw_rect(rc, shack_x + 17, shack_y + 36, 7, 6, COLOR_RGB(245, 248, 252));

    draw_rect(rc, shack_x + 48, shack_y + 22, 5, 5, COLOR_RGB(245, 205, 175));
    draw_rect(rc, shack_x + 47, shack_y + 27, 7, 8, COLOR_RGB(32, 32, 38));
    draw_rect(rc, shack_x + 47, shack_y + 35, 7, 7, COLOR_RGB(245, 248, 252));
    draw_rect(rc, shack_x + 55, shack_y + 26, 4, 16, COLOR_RGB(95, 55, 35));
    draw_rect(rc, shack_x + 56, shack_y + 22, 2, 4, COLOR_RGB(190, 195, 205));

    draw_rect(rc, shack_x + 72, shack_y + 32, 5, 5, COLOR_RGB(245, 205, 175));
    draw_rect(rc, shack_x + 71, shack_y + 37, 7, 6, COLOR_RGB(200, 30, 30));
    draw_rect(rc, shack_x + 70, shack_y + 43, 9, 4, COLOR_RGB(245, 248, 252));

    /* Water Hazard Lake down on lower left */
    for (int dy = -20; dy <= 20; ++dy) {
        int py = horizon_shift + 565 + dy;
        for (int dx = -75; dx <= 75; ++dx) {
            int px = x_off + 95 + dx;
            if (dx * dx * 2 + dy * dy * 18 <= 75 * 75 * 2) {
                int wave = (int)(sinf((float)px * 0.1f + (float)tick_count * 0.08f) * 1.5f);
                int wy = py + wave;
                if (px >= 0 && px < rc->width && wy >= 0 && wy < rc->height) {
                    rc->framebuffer[wy * rc->width + px] = COLOR_RGB(42, 95, 165);
                }
            }
        }
    }

    /* White Sand Bunker Guarding Putting Green */
    for (int dy = -16; dy <= 16; ++dy) {
        int py = horizon_shift + 465 + dy;
        if (py < 0 || py >= rc->height) continue;
        for (int dx = -36; dx <= 36; ++dx) {
            int px = x_off + 800 + dx;
            if (px < 0 || px >= rc->width) continue;
            if (dx * dx * 2 + dy * dy * 10 <= 36 * 36 * 2) {
                int shade = (dy < -8) ? -28 : 12;
                rc->framebuffer[py * rc->width + px] = COLOR_RGB(225 + shade, 210 + shade, 160 + shade);
            }
        }
    }

    /* Flagstick on Putting Green */
    draw_rect(rc, x_off + 840, horizon_shift + 415, 2, 35, COLOR_RGB(230, 235, 240));
    draw_rect(rc, x_off + 842, horizon_shift + 415, 14, 8, COLOR_RGB(225, 45, 45));

    /* Trees along ridge */
    blit_sprite_depth(rc, x_off + 40,  horizon_shift + 390, SPRITE_PINE_W, SPRITE_PINE_H, s_sprite_pine, 999999);
    blit_sprite_depth(rc, x_off + 280, horizon_shift + 400, SPRITE_OAK_W, SPRITE_OAK_H, s_sprite_oak, 999999);
    blit_sprite_depth(rc, x_off + 910, horizon_shift + 420, SPRITE_PALM_W, SPRITE_PALM_H, s_sprite_palm, 999999);
    blit_sprite_depth(rc, x_off + 870, horizon_shift + 450, SPRITE_FLOWERING_W, SPRITE_FLOWERING_H, s_sprite_flowering, 999999);

    /* 6b. Carved Wooden "Bushwood" Sign */
    int sign_x = x_off + 338;
    int sign_y = horizon_shift + 436;
    draw_rect(rc, sign_x + 6, sign_y + 12, 3, 16, COLOR_RGB(78, 52, 34));
    draw_rect(rc, sign_x + 62, sign_y + 12, 3, 16, COLOR_RGB(78, 52, 34));
    draw_rect(rc, sign_x, sign_y, 72, 18, COLOR_RGB(145, 96, 56));
    draw_rect_border(rc, sign_x, sign_y, 72, 18, COLOR_RGB(68, 42, 24));
    draw_rect(rc, sign_x + 2, sign_y + 2, 2, 2, COLOR_RGB(220, 195, 60));
    draw_rect(rc, sign_x + 68, sign_y + 2, 2, 2, COLOR_RGB(220, 195, 60));
    draw_text(rc, sign_x + 5, sign_y + 5, "BUSHWOOD", COLOR_RGB(255, 235, 140), true);

    /* 7. Foreground Golfer on Left */
    draw_drop_shadow(rc, x_off + 284, horizon_shift + 555, 14, 6, 140);
    blit_sprite_depth(rc, x_off + 270, horizon_shift + 520, SPRITE_GOLFER_W, SPRITE_GOLFER_H, s_sprite_golfer, 999999);
    draw_text(rc, x_off + 252, horizon_shift + 563, "CHAMPION", COLOR_RGB(255, 235, 110), true);

    /* 8. Foreground Beverage Cart Girl on Right */
    draw_drop_shadow(rc, x_off + 733, horizon_shift + 556, 26, 10, 140);
    blit_sprite_depth(rc, x_off + 710, horizon_shift + 520, SPRITE_BEV_CART_W, SPRITE_BEV_CART_H, s_sprite_bev_cart, 999999);

    const char *bev_msg = "COLD DRINKS!";
    int bub_w = 126, bub_h = 22;
    int bub_x = x_off + 647, bub_y = horizon_shift + 485;
    draw_rect(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(255, 255, 255));
    draw_rect_border(rc, bub_x, bub_y, bub_w, bub_h, COLOR_RGB(35, 45, 55));
    for (int dy = 0; dy < 6; ++dy) {
        draw_rect(rc, bub_x + 60 + dy / 2, bub_y + bub_h + dy, 6 - dy, 1, COLOR_RGB(255, 255, 255));
    }
    int b_tx = bub_x + (bub_w - (int)strlen(bev_msg) * 8) / 2;
    draw_text(rc, b_tx, bub_y + 7, bev_msg, COLOR_RGB(220, 20, 80), false);

    /* 8b. Foreground Caddyshack Gopher Dancing in Center */
    int goph_x = x_off + 490;
    int goph_y = horizon_shift + 525;
    draw_drop_shadow(rc, goph_x + 14, goph_y + 24, 20, 8, 150);
    blit_sprite_depth(rc, goph_x, goph_y + 16, SPRITE_GOPHER_HOLE_W, SPRITE_GOPHER_HOLE_H, s_sprite_gopher_hole, 999999);
    int g_dance_frame = 2 + ((tick_count / 14) % 2);
    blit_sprite_depth(rc, goph_x + 1, goph_y, SPRITE_GOPHER_W, SPRITE_GOPHER_H, s_sprite_gopher[g_dance_frame], 999999);
    draw_text(rc, goph_x - 10, goph_y + 38, "CADDY GOPHER", COLOR_RGB(255, 235, 110), true);

    const char *goph_msg = "I'M ALRIGHT!";
    int gbub_w = 120, gbub_h = 22;
    int gbub_x = goph_x - 44, gbub_y = goph_y - 32;
    draw_rect(rc, gbub_x, gbub_y, gbub_w, gbub_h, COLOR_RGB(255, 255, 255));
    draw_rect_border(rc, gbub_x, gbub_y, gbub_w, gbub_h, COLOR_RGB(35, 45, 55));
    for (int dy = 0; dy < 6; ++dy) {
        draw_rect(rc, gbub_x + 55 + dy / 2, gbub_y + gbub_h + dy, 6 - dy, 1, COLOR_RGB(255, 255, 255));
    }
    int gbtx = gbub_x + (gbub_w - (int)strlen(goph_msg) * 8) / 2;
    draw_text(rc, gbtx, gbub_y + 7, goph_msg, COLOR_RGB(220, 120, 20), false);

    /* 9. Hero Title Logo: "DUFFER PRO" */
    int title_y = (horizon_shift / 2) + 65;
    if (title_y < 40) title_y = 40;
    const char *title_text = "DUFFER PRO";
    int title_scale = 4;
    int title_w = (int)strlen(title_text) * 8 * title_scale;
    int title_x = cx - title_w / 2;

    draw_text_scaled(rc, title_x + 4, title_y + 4, title_text, COLOR_RGB(20, 15, 10), title_scale, false);
    draw_text_scaled(rc, title_x + 2, title_y + 2, title_text, COLOR_RGB(45, 30, 15), title_scale, false);
    draw_text_scaled(rc, title_x - 1, title_y - 1, title_text, COLOR_RGB(255, 255, 235), title_scale, false);
    draw_text_scaled(rc, title_x, title_y, title_text, COLOR_RGB(255, 215, 65), title_scale, false);

    const char *ribbon_text = "*  CHAMPIONSHIP RESORT GOLF  *";
    int r_tx = cx - (int)strlen(ribbon_text) * 8 / 2;
    draw_text(rc, r_tx, title_y + 42, ribbon_text, COLOR_RGB(255, 240, 140), true);

    const char *sub_text = "The Definitive Isometric Country Club Simulation";
    int s_tx = cx - (int)strlen(sub_text) * 8 / 2;
    draw_text(rc, s_tx, title_y + 58, sub_text, COLOR_RGB(255, 225, 145), true);

    /* 10. Interactive Dual Mode Buttons: [ SNEAK ON ] and [ PLAY A HOLE ] */
    int btn_w = 230;
    int btn_h = 46;
    int btn_y = rc->height - 136;

    int btn_sneak_x = cx - 250;
    bool sneak_hover = (rc->mouse_sx >= btn_sneak_x && rc->mouse_sx <= btn_sneak_x + btn_w &&
                        rc->mouse_sy >= btn_y && rc->mouse_sy <= btn_y + btn_h);
    draw_rect_alpha(rc, btn_sneak_x, btn_y, btn_w, btn_h, sneak_hover ? COLOR_RGB(35, 90, 50) : COLOR_RGB(25, 60, 35), 235);
    draw_rect_border(rc, btn_sneak_x, btn_y, btn_w, btn_h, sneak_hover ? COLOR_RGB(255, 255, 255) : COLOR_RGB(255, 215, 65));
    if (sneak_hover) {
        draw_rect_border(rc, btn_sneak_x - 3, btn_y - 3, btn_w + 6, btn_h + 6, COLOR_RGB(255, 230, 80));
    }
    draw_text_2x(rc, btn_sneak_x + 51, btn_y + 15, "SNEAK ON", COLOR_RGB(255, 255, 255), true);

    int btn_play_x = cx + 20;
    bool play_hover = (rc->mouse_sx >= btn_play_x && rc->mouse_sx <= btn_play_x + btn_w &&
                       rc->mouse_sy >= btn_y && rc->mouse_sy <= btn_y + btn_h);
    draw_rect_alpha(rc, btn_play_x, btn_y, btn_w, btn_h, play_hover ? COLOR_RGB(35, 75, 120) : COLOR_RGB(25, 45, 80), 235);
    draw_rect_border(rc, btn_play_x, btn_y, btn_w, btn_h, play_hover ? COLOR_RGB(255, 255, 255) : COLOR_RGB(255, 215, 65));
    if (play_hover) {
        draw_rect_border(rc, btn_play_x - 3, btn_y - 3, btn_w + 6, btn_h + 6, COLOR_RGB(255, 230, 80));
    }
    draw_text_2x(rc, btn_play_x + 27, btn_y + 15, "PLAY A HOLE", COLOR_RGB(255, 255, 255), true);

    const char *note_text = "Handheld: D-PAD Select | [A] / ENTER Confirm | [X] Sneak On | [Y] Random Hole";
    int ntx = cx - (int)strlen(note_text) * 8 / 2;
    draw_text(rc, ntx, rc->height - 74, note_text, COLOR_RGB(255, 225, 130), true);

    const char *keys_hint = "In Game: D-PAD / L-Stick Aim | L1/R1 Clubs | [A] Swing | [1-5] Shape | SELECT Build";
    int ktx = cx - (int)strlen(keys_hint) * 8 / 2;
    draw_text(rc, ktx, rc->height - 54, keys_hint, COLOR_RGB(165, 195, 215), false);
    draw_text(rc, rc->width - 120, rc->height - 18, "v" DUFFER_VERSION, COLOR_RGB(135, 165, 195), false);

    draw_rect_border(rc, 0, 0, rc->width, rc->height, COLOR_RGB(35, 45, 55));
}

/* Championship Setup Screen Renderer */
void render_setup_screen(RenderContext *rc, const GolfState *gs, uint32_t tick_count) {
    for (int y = 0; y < rc->height; ++y) {
        float t = (float)y / (float)rc->height;
        int r = (int)(22.0f * (1.0f - t) + 12.0f * t);
        int g = (int)(32.0f * (1.0f - t) + 18.0f * t);
        int b = (int)(46.0f * (1.0f - t) + 26.0f * t);
        uint32_t c = COLOR_RGB(r, g, b);
        for (int x = 0; x < rc->width; ++x) {
            rc->framebuffer[y * rc->width + x] = c;
        }
    }

    int pan_w = 824, pan_h = 660;
    int pan_x = (rc->width - pan_w) / 2;
    int pan_y = (rc->height - pan_h) / 2;
    if (pan_x < 8) pan_x = 8;
    if (pan_y < 8) pan_y = 8;
    draw_rect_alpha(rc, pan_x, pan_y, pan_w, pan_h, COLOR_RGB(18, 26, 36), 235);
    draw_rect_border(rc, pan_x, pan_y, pan_w, pan_h, COLOR_RGB(75, 115, 165));
    
    /* Top Title Header */
    draw_text_2x(rc, pan_x + 30, pan_y + 24, "COURSE SETUP & TEE CUSTOMIZATION", COLOR_RGB(255, 215, 65), true);
    draw_text(rc, pan_x + 32, pan_y + 54, "Select natural obstacle scales (1-5) and environmental course theme", COLOR_RGB(180, 205, 230), false);
    draw_rect(rc, pan_x + 30, pan_y + 74, pan_w - 60, 1, COLOR_RGB(60, 85, 115));
    
    /* 3. Obstacle Density Radio Buttons */
    const char *row_names[4] = { "TREES:", "BUSHES:", "ROCKS:", "WATER:" };
    int scales[4] = { gs->tree_scale, gs->bush_scale, gs->rock_scale, gs->water_scale };
    int row_y_starts[4] = { pan_y + 105, pan_y + 155, pan_y + 205, pan_y + 255 };
    
    for (int r = 0; r < 4; ++r) {
        int ry = row_y_starts[r];
        draw_text_2x(rc, pan_x + 40, ry - 4, row_names[r], COLOR_RGB(240, 245, 250), true);
        
        for (int v = 1; v <= 5; ++v) {
            int cx = pan_x + 280 + (v - 1) * 65;
            int cy = ry + 4;
            bool active = (scales[r] == v);
            
            for (int dy = -10; dy <= 10; ++dy) {
                for (int dx = -10; dx <= 10; ++dx) {
                    int d2 = dx * dx + dy * dy;
                    int spx = cx + dx;
                    int spy = cy + dy;
                    if (spx >= 0 && spx < rc->width && spy >= 0 && spy < rc->height) {
                        if (d2 <= 100 && d2 >= 64) {
                            rc->framebuffer[spy * rc->width + spx] = active ? COLOR_RGB(255, 220, 75) : COLOR_RGB(100, 120, 145);
                        }
                        if (active && d2 <= 36) {
                            rc->framebuffer[spy * rc->width + spx] = COLOR_RGB(255, 215, 60);
                        }
                    }
                }
            }
            char num_str[4];
            snprintf(num_str, sizeof(num_str), "%d", v);
            draw_text(rc, cx - 4, cy + 15, num_str, active ? COLOR_RGB(255, 235, 90) : COLOR_RGB(165, 175, 190), true);
        }
        
        const char *desc[5] = { "1: Very Light", "2: Light", "3: Medium (Default)", "4: Heavy", "5: Maximum" };
        int cur_val = scales[r];
        if (cur_val < 1) cur_val = 1; if (cur_val > 5) cur_val = 5;
        draw_text(rc, pan_x + 630, ry + 2, desc[cur_val - 1], COLOR_RGB(145, 215, 175), true);
    }
    
    /* Playability Guarantee Banner */
    int g_y = pan_y + 305;
    draw_rect_alpha(rc, pan_x + 35, g_y, pan_w - 70, 32, COLOR_RGB(25, 45, 35), 200);
    draw_rect_border(rc, pan_x + 35, g_y, pan_w - 70, 32, COLOR_RGB(65, 155, 95));
    draw_text(rc, pan_x + 50, g_y + 10, "[OK] FAIRWAY OVERLAY ACTIVE: Map obstacles hard-capped at 70% coverage. 100% playable!", COLOR_RGB(180, 245, 190), true);
    
    /* 4. Course Theme Selector Cards */
    draw_text_2x(rc, pan_x + 40, pan_y + 355, "COURSE THEME:", COLOR_RGB(255, 215, 65), true);
    
    struct {
        CourseTheme theme;
        const char *title;
        const char *sub1;
        const char *sub2;
        int x;
        uint32_t color;
    } theme_cards[3] = {
        { THEME_BUSHWOOD, "BUSHWOOD", "Classic Country Club Greens", "Gopher & Carl Spackler", pan_x + 34, COLOR_RGB(45, 140, 75) },
        { THEME_LA_PLAYA, "LA PLAYA", "Desert Sands & Saguaro Cactus", "Burning Man & Raver vs Cop", pan_x + 288, COLOR_RGB(195, 145, 65) },
        { THEME_VALKENVANIA, "VALKENVANIA", "Haunted Autumn & Tombstones", "Zombies & Ash vs Monster", pan_x + 542, COLOR_RGB(115, 65, 165) }
    };
    
    for (int t = 0; t < 3; ++t) {
        int tx = theme_cards[t].x;
        int ty = pan_y + 390;
        int tw = 248, th = 115;
        bool sel = (gs->theme == theme_cards[t].theme);
        
        draw_rect_alpha(rc, tx, ty, tw, th, sel ? COLOR_RGB(35, 55, 75) : COLOR_RGB(24, 32, 42), 230);
        draw_rect_border(rc, tx, ty, tw, th, sel ? COLOR_RGB(255, 215, 65) : COLOR_RGB(70, 85, 105));
        if (sel) {
            draw_rect_border(rc, tx + 1, ty + 1, tw - 2, th - 2, COLOR_RGB(255, 235, 120));
        }
        
        draw_rect(rc, tx + 8, ty + 8, 12, 12, theme_cards[t].color);
        if (strlen(theme_cards[t].title) > 10) {
            draw_text(rc, tx + 25, ty + 10, theme_cards[t].title, sel ? COLOR_RGB(255, 235, 90) : COLOR_RGB(230, 235, 240), true);
            draw_text(rc, tx + 26, ty + 10, theme_cards[t].title, sel ? COLOR_RGB(255, 235, 90) : COLOR_RGB(230, 235, 240), false);
        } else {
            draw_text_2x(rc, tx + 26, ty + 8, theme_cards[t].title, sel ? COLOR_RGB(255, 235, 90) : COLOR_RGB(230, 235, 240), true);
        }
        draw_text(rc, tx + 8, ty + 42, theme_cards[t].sub1, COLOR_RGB(190, 205, 220), false);
        draw_text(rc, tx + 8, ty + 62, theme_cards[t].sub2, COLOR_RGB(165, 185, 205), false);
        draw_text(rc, tx + 8, ty + 90, sel ? "[ SELECTED ACTIVE ]" : "Click to Select", sel ? COLOR_RGB(255, 215, 65) : COLOR_RGB(120, 140, 160), true);
    }
    
    /* 5. Bottom Action Buttons */
    int btn_action_y = pan_y + 535;
    
    /* Back Button */
    int b_back_x = pan_x + 40;
    draw_rect_alpha(rc, b_back_x, btn_action_y, 160, 48, COLOR_RGB(45, 55, 65), 220);
    draw_rect_border(rc, b_back_x, btn_action_y, 160, 48, COLOR_RGB(105, 125, 145));
    draw_text_2x(rc, b_back_x + 22, btn_action_y + 14, "< BACK", COLOR_RGB(220, 230, 240), true);
    
    /* Randomize Button */
    int b_rand_x = pan_x + 220;
    draw_rect_alpha(rc, b_rand_x, btn_action_y, 180, 48, COLOR_RGB(35, 65, 85), 220);
    draw_rect_border(rc, b_rand_x, btn_action_y, 180, 48, COLOR_RGB(85, 145, 185));
    draw_text_2x(rc, b_rand_x + 14, btn_action_y + 14, "RANDOMIZE", COLOR_RGB(220, 240, 255), true);
    
    /* Start Play Button */
    int b_play_x = pan_x + 420;
    int b_play_w = pan_w - 460;
    bool pulse = ((tick_count / 20) % 2 == 0);
    uint32_t pcol = pulse ? COLOR_RGB(55, 155, 85) : COLOR_RGB(45, 135, 75);
    draw_rect_alpha(rc, b_play_x, btn_action_y, b_play_w, 48, pcol, 240);
    draw_rect_border(rc, b_play_x, btn_action_y, b_play_w, 48, COLOR_RGB(255, 235, 90));
    draw_text_2x(rc, b_play_x + 50, btn_action_y + 14, ">> START PLAY <<", COLOR_RGB(255, 255, 255), true);
}

/* BMP Screenshot Saver (1024x768) */
bool render_save_bmp(const RenderContext *rc, const char *filename) {
    FILE *f = fopen(filename, "wb");
    if (!f) return false;
    
    uint16_t bfType = 0x4D42;
    uint32_t bfSize = 54 + (rc->width * rc->height * 3);
    uint32_t bfReserved = 0;
    uint32_t bfOffBits = 54;
    
    fwrite(&bfType, 2, 1, f);
    fwrite(&bfSize, 4, 1, f);
    fwrite(&bfReserved, 4, 1, f);
    fwrite(&bfOffBits, 4, 1, f);
    
    uint32_t biSize = 40;
    int32_t biWidth = rc->width;
    int32_t biHeight = rc->height;
    uint16_t biPlanes = 1;
    uint16_t biBitCount = 24;
    uint32_t biCompression = 0;
    uint32_t biSizeImage = rc->width * rc->height * 3;
    int32_t biXPelsPerMeter = 2835;
    int32_t biYPelsPerMeter = 2835;
    uint32_t biClrUsed = 0;
    uint32_t biClrImportant = 0;
    
    fwrite(&biSize, 4, 1, f);
    fwrite(&biWidth, 4, 1, f);
    fwrite(&biHeight, 4, 1, f);
    fwrite(&biPlanes, 2, 1, f);
    fwrite(&biBitCount, 2, 1, f);
    fwrite(&biCompression, 4, 1, f);
    fwrite(&biSizeImage, 4, 1, f);
    fwrite(&biXPelsPerMeter, 4, 1, f);
    fwrite(&biYPelsPerMeter, 4, 1, f);
    fwrite(&biClrUsed, 4, 1, f);
    fwrite(&biClrImportant, 4, 1, f);
    
    for (int y = rc->height - 1; y >= 0; --y) {
        for (int x = 0; x < rc->width; ++x) {
            uint32_t p = rc->framebuffer[y * rc->width + x];
            uint8_t b = p & 0xFF;
            uint8_t g = (p >> 8) & 0xFF;
            uint8_t r = (p >> 16) & 0xFF;
            fputc(b, f);
            fputc(g, f);
            fputc(r, f);
        }
    }
    
    fclose(f);
    return true;
}
