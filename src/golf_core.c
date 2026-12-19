#include "golf_core.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* 256-entry Sine Lookup Table (16.16 Fixed Point) */
const int32_t g_sin_lut[256] = {
         0,   1608,   3216,   4821,   6424,   8022,   9616,  11204,
     12785,  14359,  15924,  17479,  19024,  20557,  22078,  23586,
     25080,  26558,  28020,  29466,  30893,  32303,  33692,  35062,
     36410,  37736,  39040,  40320,  41576,  42806,  44011,  45190,
     46341,  47464,  48559,  49624,  50660,  51665,  52639,  53581,
     54491,  55368,  56212,  57022,  57798,  58538,  59244,  59914,
     60547,  61145,  61705,  62228,  62714,  63162,  63572,  63944,
     64277,  64571,  64827,  65043,  65220,  65358,  65457,  65516,
     65536,  65516,  65457,  65358,  65220,  65043,  64827,  64571,
     64277,  63944,  63572,  63162,  62714,  62228,  61705,  61145,
     60547,  59914,  59244,  58538,  57798,  57022,  56212,  55368,
     54491,  53581,  52639,  51665,  50660,  49624,  48559,  47464,
     46341,  45190,  44011,  42806,  41576,  40320,  39040,  37736,
     36410,  35062,  33692,  32303,  30893,  29466,  28020,  26558,
     25080,  23586,  22078,  20557,  19024,  17479,  15924,  14359,
     12785,  11204,   9616,   8022,   6424,   4821,   3216,   1608,
         0,  -1608,  -3216,  -4821,  -6424,  -8022,  -9616, -11204,
    -12785, -14359, -15924, -17479, -19024, -20557, -22078, -23586,
    -25080, -26558, -28020, -29466, -30893, -32303, -33692, -35062,
    -36410, -37736, -39040, -40320, -41576, -42806, -44011, -45190,
    -46341, -47464, -48559, -49624, -50660, -51665, -52639, -53581,
    -54491, -55368, -56212, -57022, -57798, -58538, -59244, -59914,
    -60547, -61145, -61705, -62228, -62714, -63162, -63572, -63944,
    -64277, -64571, -64827, -65043, -65220, -65358, -65457, -65516,
    -65536, -65516, -65457, -65358, -65220, -65043, -64827, -64571,
    -64277, -63944, -63572, -63162, -62714, -62228, -61705, -61145,
    -60547, -59914, -59244, -58538, -57798, -57022, -56212, -55368,
    -54491, -53581, -52639, -51665, -50660, -49624, -48559, -47464,
    -46341, -45190, -44011, -42806, -41576, -40320, -39040, -37736,
    -36410, -35062, -33692, -32303, -30893, -29466, -28020, -26558,
    -25080, -23586, -22078, -20557, -19024, -17479, -15924, -14359,
    -12785, -11204,  -9616,  -8022,  -6424,  -4821,  -3216,  -1608
};

/* Exact 33-entry Octant Atan2 LUT (0..32 binary radians) */
static const uint8_t s_octant_atan2[33] = {
    0, 1, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 25, 25, 26, 27, 28, 29, 29, 30, 31, 31, 32
};

/* Fast, precise binary-radian atan2 */
uint8_t fixed_atan2(fixed dy, fixed dx) {
    if (dx == 0 && dy == 0) return 0;
    
    fixed ax = FABS(dx);
    fixed ay = FABS(dy);
    int32_t angle = 0;
    
    if (ax >= ay) {
        if (ax == 0) return 0;
        int32_t idx = (int32_t)(((int64_t)ay * 32) / ax);
        if (idx > 32) idx = 32;
        angle = s_octant_atan2[idx];
    } else {
        int32_t idx = (int32_t)(((int64_t)ax * 32) / ay);
        if (idx > 32) idx = 32;
        angle = 64 - s_octant_atan2[idx];
    }
    
    if (dx >= 0 && dy >= 0) {
        return (uint8_t)angle;
    } else if (dx < 0 && dy >= 0) {
        return (uint8_t)(128 - angle);
    } else if (dx < 0 && dy < 0) {
        return (uint8_t)(128 + angle);
    } else {
        return (uint8_t)(256 - angle);
    }
}

/* Club Definitions (Descending order of power/distance) */
static const ClubData s_clubs[CLUB_COUNT] = {
    { "DRIVER DR",   "DR", 260, 39500, 180000, 28000, 60500, false }, /* Driver: ~260 yds */
    { "1-WOOD 1W",   "1W", 240, 36000, 185000, 28000, 60293, false }, /* 1 Wood: ~240 yds */
    { "2-WOOD 2W",   "2W", 225, 33000, 192000, 27000, 60000, false }, /* 2 Wood: ~225 yds */
    { "3-WOOD 3W",   "3W", 210, 30000, 200000, 26000, 59637, false }, /* 3 Wood: ~210 yds */
    { "4-IRON 4I",   "4I", 195, 26500, 208000, 24000, 59000, false }, /* 4 Iron: ~195 yds */
    { "5-IRON 5I",   "5I", 180, 23500, 215000, 22000, 58327, false }, /* 5 Iron: ~180 yds */
    { "6-IRON 6I",   "6I", 165, 21000, 220000, 20000, 57600, false }, /* 6 Iron: ~165 yds */
    { "7-IRON 7I",   "7I", 150, 18500, 224000, 18000, 57000, false }, /* 7 Iron: ~150 yds */
    { "8-IRON 8I",   "8I", 135, 16400, 228000, 16000, 56360, false }, /* 8 Iron: ~135 yds */
    { "9-IRON 9I",   "9I", 120, 14300, 232000, 14000, 55400, false }, /* 9 Iron: ~120 yds */
    { "P-WEDGE PW",  "PW", 105, 12200, 236000, 12000, 54400, false }, /* Pitching Wedge: ~105 yds */
    { "S-WEDGE SW",  "SW",  85,  9800, 240000,  8000, 52000, false }, /* Sand Wedge: ~85 yds */
    { "L-WEDGE LW",  "LW",  65,  7500, 244000,  5000, 50000, false }, /* Lob Wedge: ~65 yds */
    { "PUTTER PT",   "PT",  25, 18000,      0,     0, 62259, true  }  /* Putter: up to 25 yds */
};

const ClubData* golf_get_club_data(ClubType club) {
    if (club >= CLUB_COUNT) club = CLUB_DRV;
    return &s_clubs[club];
}

static ClubType recommend_club_for_distance(int32_t yds, SurfaceType surf) {
    if (surf == SURF_GREEN || yds <= 20) return CLUB_PT;
    if (surf == SURF_SAND && yds <= 90) return CLUB_SW;
    if (yds >= 250) return CLUB_DRV;
    if (yds >= 232) return CLUB_1W;
    if (yds >= 217) return CLUB_2W;
    if (yds >= 202) return CLUB_3W;
    if (yds >= 187) return CLUB_4I;
    if (yds >= 172) return CLUB_5I;
    if (yds >= 157) return CLUB_6I;
    if (yds >= 142) return CLUB_7I;
    if (yds >= 127) return CLUB_8I;
    if (yds >= 112) return CLUB_9I;
    if (yds >= 95)  return CLUB_PW;
    if (yds >= 75)  return CLUB_SW;
    return CLUB_LW;
}

/* Fast PRNG */
static uint32_t s_rng_state = 123456789;
static uint32_t core_rand(void) {
    s_rng_state = s_rng_state * 1103515245 + 12345;
    return (s_rng_state >> 16) & 0x7FFF;
}
static void core_srand(uint32_t seed) {
    s_rng_state = seed ? seed : 123456789;
}

/* Physics parameters in 16.16 fixed point */
#define GRAVITY_FIXED        5200   /* ~0.079 pixels/tick^2 downward */
#define AIR_DRAG_FIXED      65405   /* ~0.998 air drag on horizontal velocity */
#define WIND_FACTOR_FIXED        2   /* Wind drift multiplier */
#define SLOPE_ACCEL_FIXED     300   /* Elevation slope acceleration */
#define STOP_SPEED_THRESHOLD  800   /* Threshold to stop rolling */
#define CUP_RADIUS_FIXED    28000   /* Cup capture radius (~0.42 tiles) */
#define CUP_MAX_SPEED       26000   /* Maximum entry speed to sink */

static inline int32_t active_gw(const GolfState *gs) {
#if defined(GBA_BUILD)
    (void)gs;
    return GRID_W;
#else
    return (gs && gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
#endif
}

static inline int32_t active_gh(const GolfState *gs) {
#if defined(GBA_BUILD)
    (void)gs;
    return GRID_H;
#else
    return (gs && gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
#endif
}

#if !defined(GBA_BUILD)
static void rebuild_smooth_elev_cache(GolfState *gs) {
    if (!gs) return;
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    static int16_t s_tmp[GRID_W][GRID_H];

    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            uint8_t s = gs->grid[x][y].surface;
            int32_t q = (int32_t)gs->grid[x][y].elevation * 256;
            if (s == SURF_WATER) q = -96;       /* Calm recessed lake basin */
            else if (s == SURF_SAND) q -= 68;   /* Gently dished carved bunker bowl */
            gs->smooth_elev_q8[x][y] = (int16_t)q;
        }
    }

    /* 5 passes of weighted 3x3 Gaussian relaxation (gentle macro-swells; keeps tees & greens ultra-smooth!) */
    for (int pass = 0; pass < 5; ++pass) {
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                uint8_t s = gs->grid[x][y].surface;
                if (s == SURF_WATER) {
                    s_tmp[x][y] = gs->smooth_elev_q8[x][y];
                    continue;
                }
                int32_t c_w = (s == SURF_TEE || s == SURF_GREEN) ? 10 : 4;
                int32_t sum = (int32_t)gs->smooth_elev_q8[x][y] * c_w;
                int32_t wsum = c_w;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        int nx = x + dx, ny = y + dy;
                        if (nx >= 0 && nx < gw && ny >= 0 && ny < gh) {
                            if (gs->grid[nx][ny].surface == SURF_WATER && (s == SURF_TEE || s == SURF_GREEN || s == SURF_BRIDGE)) {
                                continue;
                            }
                            int32_t w = (dx == 0 || dy == 0) ? 2 : 1;
                            sum += (int32_t)gs->smooth_elev_q8[nx][ny] * w;
                            wsum += w;
                        }
                    }
                }
                s_tmp[x][y] = (int16_t)(sum / wsum);
            }
        }
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                gs->smooth_elev_q8[x][y] = s_tmp[x][y];
            }
        }
    }
}
#endif

/* Championship Golf Course Grading:
 * - Laser-levels Tee Boxes & immediate teeing grounds
 * - Grades Putting Greens & collars to a uniform macro plane (so break comes cleanly from Links micro-contours!)
 * - Grades Fairway corridors smoothly from Tee -> Dogleg -> Green without jarring 1-tile moguls! */
void golf_smooth_course_grading(GolfState *gs) {
    if (!gs) return;
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);

    int32_t n_holes = (gs->hole_count > 1) ? gs->hole_count : ((gs->has_tee && gs->has_pin) ? 1 : 0);
    for (int32_t h = 0; h < n_holes; ++h) {
        if (gs->hole_count > 1 && !gs->holes[h].active) continue;
        int32_t tx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
        int32_t ty = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
        int32_t px = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int32_t py = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        int32_t mx = (gs->hole_count > 1) ? gs->holes[h].dogleg_gx : ((tx + px) / 2);
        int32_t my = (gs->hole_count > 1) ? gs->holes[h].dogleg_gy : ((ty + py) / 2);

        if (tx < 0 || tx >= gw || ty < 0 || ty >= gh) continue;
        if (px < 0 || px >= gw || py < 0 || py >= gh) continue;

        uint8_t tee_e = gs->grid[tx][ty].elevation;
        if (tee_e < ELEV_LOWLAND) tee_e = ELEV_VALLEY;
        if (tee_e > ELEV_RIDGE)   tee_e = ELEV_RIDGE;

        uint8_t pin_e = gs->grid[px][py].elevation;
        if (pin_e < ELEV_LOWLAND) pin_e = ELEV_VALLEY;
        if (pin_e > ELEV_RIDGE)   pin_e = ELEV_RIDGE;
        /* Keep hole-wide elevation differential realistic (at most ±1 macro tier over a hole) */
        if ((int)pin_e > (int)tee_e + 1) pin_e = (uint8_t)(tee_e + 1);
        if ((int)pin_e < (int)tee_e - 1) pin_e = (uint8_t)(tee_e - 1);
        uint8_t mid_e = (uint8_t)(((int)tee_e + (int)pin_e) / 2);

        /* 1. Level Tee Box & 1-tile surround */
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                int x = tx + dx, y = ty + dy;
                if (x >= 0 && x < gw && y >= 0 && y < gh && gs->grid[x][y].surface != SURF_WATER) {
                    if (dx * dx + dy * dy <= 10 || gs->grid[x][y].surface == SURF_TEE) {
                        gs->grid[x][y].elevation = tee_e;
                    }
                }
            }
        }

        /* 2. Level Putting Green & immediate fringe/bunker complex */
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                int x = px + dx, y = py + dy;
                if (x >= 0 && x < gw && y >= 0 && y < gh && gs->grid[x][y].surface != SURF_WATER) {
                    if (dx * dx + dy * dy <= 18 || gs->grid[x][y].surface == SURF_GREEN) {
                        gs->grid[x][y].elevation = pin_e;
                    }
                }
            }
        }

        /* 3. Smoothly grade Fairway from Tee -> Dogleg -> Green */
        for (int seg = 0; seg < 2; ++seg) {
            int x0 = (seg == 0) ? tx : mx;
            int y0 = (seg == 0) ? ty : my;
            int x1 = (seg == 0) ? mx : px;
            int y1 = (seg == 0) ? my : py;
            int e0 = (seg == 0) ? (int)tee_e : (int)mid_e;
            int e1 = (seg == 0) ? (int)mid_e : (int)pin_e;
            int steps = abs(x1 - x0);
            if (abs(y1 - y0) > steps) steps = abs(y1 - y0);
            if (steps < 1) steps = 1;
            for (int s = 0; s <= steps; ++s) {
                int cx = x0 + ((x1 - x0) * s) / steps;
                int cy = y0 + ((y1 - y0) * s) / steps;
                uint8_t want_e = (uint8_t)(e0 + ((e1 - e0) * s + steps / 2) / steps);
                for (int dy = -4; dy <= 4; ++dy) {
                    for (int dx = -4; dx <= 4; ++dx) {
                        if (dx * dx + dy * dy > 18) continue;
                        int x = cx + dx, y = cy + dy;
                        if (x < 0 || x >= gw || y < 0 || y >= gh) continue;
                        uint8_t sf = gs->grid[x][y].surface;
                        if (sf == SURF_WATER || sf == SURF_TEE || sf == SURF_GREEN) continue;
                        gs->grid[x][y].elevation = want_e;
                    }
                }
            }
        }
    }

    /* 4. Gentle global rough-border slope relaxation (eliminates any 2+ tier vertical cliffs anywhere on map) */
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 1; y < gh - 1; ++y) {
            for (int x = 1; x < gw - 1; ++x) {
                uint8_t sf = gs->grid[x][y].surface;
                if (sf == SURF_WATER || sf == SURF_TEE || sf == SURF_GREEN || sf == SURF_FAIRWAY) continue;
                int sum = (int)gs->grid[x][y].elevation * 2 +
                          (int)gs->grid[x - 1][y].elevation + (int)gs->grid[x + 1][y].elevation +
                          (int)gs->grid[x][y - 1].elevation + (int)gs->grid[x][y + 1].elevation;
                uint8_t avg = (uint8_t)((sum + 3) / 6);
                if (avg < ELEV_LOWLAND) avg = ELEV_LOWLAND;
                gs->grid[x][y].elevation = avg;
            }
        }
    }

#if !defined(GBA_BUILD)
    rebuild_smooth_elev_cache(gs);
#endif
}

void golf_rotate_build_dir(GolfState *gs) {
    if (!gs) return;
    gs->build_dir4 = (uint8_t)((gs->build_dir4 + 1u) & 3u);
    static const char *dir_lbls[4] = {
        "ROTATION: SE (FRONT-RIGHT)", "ROTATION: SW (FRONT-LEFT)",
        "ROTATION: NW (BACK-LEFT)",   "ROTATION: NE (BACK-RIGHT)"
    };
    gs->audio_event = AUDIO_EVT_UI_CLICK;
    golf_set_banner(gs, dir_lbls[gs->build_dir4], 90);
}

void golf_mark_chunk_dirty(GolfState *gs, int32_t gx, int32_t gy) {
    if (!gs) return;
    gs->terrain_rev++;
#if !defined(GBA_BUILD)
    rebuild_smooth_elev_cache(gs);
#endif
    int32_t cx = gx / CHUNK_SIZE;
    int32_t cy = gy / CHUNK_SIZE;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int32_t nx = cx + dx, ny = cy + dy;
            if (nx >= 0 && nx < MAX_CHUNKS_X && ny >= 0 && ny < MAX_CHUNKS_Y) {
                if (dx == 0 && dy == 0) gs->chunk_dirty[nx][ny] = 1;
                else {
                    int32_t bx = gx % CHUNK_SIZE, by = gy % CHUNK_SIZE;
                    if ((dx == -1 && bx == 0) || (dx == 1 && bx == CHUNK_SIZE - 1) ||
                        (dy == -1 && by == 0) || (dy == 1 && by == CHUNK_SIZE - 1)) {
                        gs->chunk_dirty[nx][ny] = 1;
                    }
                }
            }
        }
    }
}

void golf_mark_all_chunks_dirty(GolfState *gs) {
    if (!gs) return;
    gs->terrain_rev++;
#if !defined(GBA_BUILD)
    rebuild_smooth_elev_cache(gs);
#endif
    for (int cy = 0; cy < MAX_CHUNKS_Y; ++cy) {
        for (int cx = 0; cx < MAX_CHUNKS_X; ++cx) {
            gs->chunk_dirty[cx][cy] = 1;
        }
    }
}

/* Deterministic fixed-point Links 2003 sub-tile putting green contour undulation (±3.2 vertical px) */
fixed golf_get_green_undulation_fixed(const GolfState *gs, fixed fx, fixed fy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    int32_t gx = FROM_FIXED(fx);
    int32_t gy = FROM_FIXED(fy);
    if (gx < 1 || gx >= gw - 1 || gy < 1 || gy >= gh - 1) return 0;
    if (gs->grid[gx][gy].surface != SURF_GREEN) return 0;

    /* Taper smoothly at green fringe boundary so green merges seamlessly with collar */
    int32_t green_nb = 0;
    if (gs->grid[gx - 1][gy].surface == SURF_GREEN) green_nb++;
    if (gs->grid[gx + 1][gy].surface == SURF_GREEN) green_nb++;
    if (gs->grid[gx][gy - 1].surface == SURF_GREEN) green_nb++;
    if (gs->grid[gx][gy + 1].surface == SURF_GREEN) green_nb++;
    fixed edge_scale = (green_nb == 4) ? FIXED_ONE : ((green_nb >= 2) ? (FIXED_ONE * 3 / 5) : (FIXED_ONE / 4));

    /* Flatten gently right around the 4.25-inch cup rim so stopped tap-ins sit still */
    if (gs->has_pin) {
        fixed pdx = fx - (TO_FIXED(gs->pin_gx) + FIXED_HALF);
        fixed pdy = fy - (TO_FIXED(gs->pin_gy) + FIXED_HALF);
        if (FABS(pdx) < FIXED_ONE && FABS(pdy) < FIXED_ONE) {
            fixed d = fixed_sqrt(FMUL(pdx, pdx) + FMUL(pdy, pdy));
            if (d < (FIXED_ONE / 5)) {
                edge_scale = FMUL(edge_scale, d * 5);
            }
        }
    }

    uint32_t h_seed = gs->current_seed ^ ((uint32_t)gs->pin_gx * 73u) ^ ((uint32_t)gs->pin_gy * 151u);
    uint8_t ph1 = (uint8_t)((h_seed & 0xFFu) + (uint32_t)((fx * 21) >> 16) + (uint32_t)((fy * 14) >> 16));
    uint8_t ph2 = (uint8_t)(((h_seed >> 8) & 0xFFu) + (uint32_t)((fx * 12) >> 16) - (uint32_t)((fy * 23) >> 16));
    fixed wave = FMUL(TO_FIXED(2), g_sin_lut[ph1]) + FMUL((TO_FIXED(5) / 4), g_sin_lut[ph2]);
    return FMUL(wave, edge_scale);
}

#if !defined(GBA_BUILD)
static inline float catmull_rom_1d(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) +
                   (-p0 + p2) * t +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}
#endif

fixed golf_get_ground_z_smooth(const GolfState *gs, float wx, float wy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    if (wx < 0.0f) wx = 0.0f;
    if (wy < 0.0f) wy = 0.0f;
    if (wx > (float)(gw - 1)) wx = (float)(gw - 1);
    if (wy > (float)(gh - 1)) wy = (float)(gh - 1);

    float sx = wx - 0.5f;
    float sy = wy - 0.5f;
    if (sx < 0.0f) sx = 0.0f;
    if (sy < 0.0f) sy = 0.0f;
    int32_t x1 = (int32_t)sx;
    int32_t y1 = (int32_t)sy;
    float fx = sx - (float)x1;
    float fy = sy - (float)y1;

#if !defined(GBA_BUILD)
    /* C1-Continuous Bicubic Catmull-Rom interpolation over Gaussian-relaxed smooth_elev_q8!
     * Scale 11.5 world z-units per tier (~8 ft macro-swell across 6..10 tiles) = realistic Augusta/Links slopes! */
    int32_t xm1 = (x1 > 0) ? (x1 - 1) : 0;
    int32_t xp1 = (x1 + 1 < gw) ? (x1 + 1) : (gw - 1);
    int32_t xp2 = (x1 + 2 < gw) ? (x1 + 2) : (gw - 1);
    int32_t ym1 = (y1 > 0) ? (y1 - 1) : 0;
    int32_t yp1 = (y1 + 1 < gh) ? (y1 + 1) : (gh - 1);
    int32_t yp2 = (y1 + 2 < gh) ? (y1 + 2) : (gh - 1);

    const int32_t ys[4] = { ym1, y1, yp1, yp2 };
    float row_h[4];
    for (int r = 0; r < 4; ++r) {
        int32_t yy = ys[r];
        float p0 = (float)gs->smooth_elev_q8[xm1][yy] * (1.0f / 256.0f);
        float p1 = (float)gs->smooth_elev_q8[x1 ][yy] * (1.0f / 256.0f);
        float p2 = (float)gs->smooth_elev_q8[xp1][yy] * (1.0f / 256.0f);
        float p3 = (float)gs->smooth_elev_q8[xp2][yy] * (1.0f / 256.0f);
        row_h[r] = catmull_rom_1d(p0, p1, p2, p3, fx);
    }
    float h_tiers = catmull_rom_1d(row_h[0], row_h[1], row_h[2], row_h[3], fy);
    float h = h_tiers * 11.5f;
#else
    int32_t x2 = (x1 + 1 < gw) ? (x1 + 1) : x1;
    int32_t y2 = (y1 + 1 < gh) ? (y1 + 1) : y1;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float h00 = (float)gs->grid[x1][y1].elevation;
    float h10 = (float)gs->grid[x2][y1].elevation;
    float h01 = (float)gs->grid[x1][y2].elevation;
    float h11 = (float)gs->grid[x2][y2].elevation;
    float h0 = h00 + (h10 - h00) * fx;
    float h1 = h01 + (h11 - h01) * fx;
    float h  = (h0 + (h1 - h0) * fy) * (float)HEIGHT_STEP_PX;
#endif
    fixed und = golf_get_green_undulation_fixed(gs, (fixed)(wx * (float)FIXED_ONE), (fixed)(wy * (float)FIXED_ONE));
    return (fixed)(h * (float)FIXED_ONE) + und;
}

int32_t golf_get_lie_quality_pct(SurfaceType surf) {
    switch (surf) {
        case SURF_TEE:      return 100;
        case SURF_GREEN:    return 100;
        case SURF_FAIRWAY:  return 98;
        case SURF_CARTPATH: return 92;
        case SURF_BRIDGE:   return 92;
        case SURF_ROUGH:    return 80;
        case SURF_SAND:     return 60;
        case SURF_WATER:    return 30;
        default:            return 85;
    }
}

/* Elevation height step query */
fixed golf_get_ground_z_fixed(const GolfState *gs, fixed fx, fixed fy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    int32_t gx = FROM_FIXED(fx);
    int32_t gy = FROM_FIXED(fy);
    if (gx < 0) gx = 0;
    if (gx >= gw) gx = gw - 1;
    if (gy < 0) gy = 0;
    if (gy >= gh) gy = gh - 1;
    return TO_FIXED(gs->grid[gx][gy].elevation * HEIGHT_STEP_PX);
}

bool golf_is_high_column(const GolfState *gs, int32_t gx, int32_t gy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    if (!gs || gx < 0 || gx >= gw || gy < 0 || gy >= gh) return false;
    uint8_t elev = gs->grid[gx][gy].elevation;
    if (elev >= ELEV_RIDGE) return true; /* Ridge or Plateau (tier 3 or 4) */
    
    /* Also check if it's a raised column / plateau relative to surrounding tiles */
    int32_t neighbors_lower = 0;
    const int dxs[4] = {-1, 1, 0, 0};
    const int dys[4] = {0, 0, -1, 1};
    for (int i = 0; i < 4; ++i) {
        int nx = gx + dxs[i];
        int ny = gy + dys[i];
        if (nx >= 0 && nx < gw && ny >= 0 && ny < gh) {
            if (elev > gs->grid[nx][ny].elevation) {
                neighbors_lower++;
            }
        }
    }
    if (elev >= ELEV_VALLEY && neighbors_lower >= 2) {
        return true;
    }
    return false;
}

SurfaceType golf_get_surface_at(const GolfState *gs, fixed fx, fixed fy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    int32_t gx = FROM_FIXED(fx);
    int32_t gy = FROM_FIXED(fy);
    if (gx < 0 || gx >= gw || gy < 0 || gy >= gh) {
        return SURF_ROUGH;
    }
    return (SurfaceType)gs->grid[gx][gy].surface;
}

int32_t golf_distance_to_pin_yards(const GolfState *gs) {
    if (!gs->has_pin) return 0;
    fixed target_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
    fixed target_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;
    fixed dx = target_x - gs->ball.x;
    fixed dy = target_y - gs->ball.y;
    fixed dist_tiles = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
    return FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
}

void golf_update_autotile_masks(GolfState *gs) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            uint8_t surf = gs->grid[x][y].surface;
            uint8_t mask = 0;
            
            uint8_t nw_surf = (y > 0) ? gs->grid[x][y - 1].surface : surf;
            uint8_t ne_surf = (x < gw - 1) ? gs->grid[x + 1][y].surface : surf;
            uint8_t se_surf = (y < gh - 1) ? gs->grid[x][y + 1].surface : surf;
            uint8_t sw_surf = (x > 0) ? gs->grid[x - 1][y].surface : surf;
            
            if (surf == SURF_FAIRWAY || surf == SURF_TEE) {
                if (nw_surf == SURF_FAIRWAY || nw_surf == SURF_GREEN || nw_surf == SURF_TEE || nw_surf == SURF_BRIDGE) mask |= MASK_NW;
                if (ne_surf == SURF_FAIRWAY || ne_surf == SURF_GREEN || ne_surf == SURF_TEE || ne_surf == SURF_BRIDGE) mask |= MASK_NE;
                if (se_surf == SURF_FAIRWAY || se_surf == SURF_GREEN || se_surf == SURF_TEE || se_surf == SURF_BRIDGE) mask |= MASK_SE;
                if (sw_surf == SURF_FAIRWAY || sw_surf == SURF_GREEN || sw_surf == SURF_TEE || sw_surf == SURF_BRIDGE) mask |= MASK_SW;
            } else if (surf == SURF_GREEN) {
                if (nw_surf == SURF_GREEN) mask |= MASK_NW;
                if (ne_surf == SURF_GREEN) mask |= MASK_NE;
                if (se_surf == SURF_GREEN) mask |= MASK_SE;
                if (sw_surf == SURF_GREEN) mask |= MASK_SW;
            } else if (surf == SURF_SAND) {
                if (nw_surf == SURF_SAND) mask |= MASK_NW;
                if (ne_surf == SURF_SAND) mask |= MASK_NE;
                if (se_surf == SURF_SAND) mask |= MASK_SE;
                if (sw_surf == SURF_SAND) mask |= MASK_SW;
            } else if (surf == SURF_CARTPATH) {
                if (nw_surf == SURF_CARTPATH || nw_surf == SURF_BRIDGE) mask |= MASK_NW;
                if (ne_surf == SURF_CARTPATH || ne_surf == SURF_BRIDGE) mask |= MASK_NE;
                if (se_surf == SURF_CARTPATH || se_surf == SURF_BRIDGE) mask |= MASK_SE;
                if (sw_surf == SURF_CARTPATH || sw_surf == SURF_BRIDGE) mask |= MASK_SW;
            }
            
            gs->grid[x][y].autotile_mask = mask;
        }
    }
}

void golf_recalc_hole_stats(GolfState *gs) {
    if (!gs->has_tee || !gs->has_pin) {
        gs->hole_yards = 0;
        gs->par = 4;
        return;
    }
    
    fixed dx = TO_FIXED(gs->pin_gx - gs->tee_gx);
    fixed dy = TO_FIXED(gs->pin_gy - gs->tee_gy);
    fixed dist_tiles = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
    gs->hole_yards = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
    
    if (gs->hole_yards < 220) {
        gs->par = 3;
    } else if (gs->hole_yards > 430) {
        gs->par = 5;
    } else {
        gs->par = 4;
    }
    
    golf_recalc_course_rating(gs);
}

void golf_recalc_course_rating(GolfState *gs) {
    int32_t scenery_score = 0;
    int32_t water_tiles = 0;
    int32_t sand_tiles = 0;
    int32_t fairway_tiles = 0;
    int32_t bridge_tiles = 0;
    int32_t tree_count = 0;
    int32_t fountain_count = 0;
    int32_t snack_count = 0;
    int32_t landmark_count = 0;
    int32_t resort_count = 0;
    int32_t weed_cnt = 0;
    int32_t elevation_diversity = 0;
    uint8_t elev_seen[MAX_ELEVATION_TIER + 1] = {0};
    
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            uint8_t s = gs->grid[x][y].surface;
            uint8_t f = gs->grid[x][y].feature;
            uint8_t e = gs->grid[x][y].elevation;
            
            if (e <= MAX_ELEVATION_TIER) elev_seen[e] = 1;
            if (s == SURF_WATER) water_tiles++;
            if (s == SURF_SAND) sand_tiles++;
            if (s == SURF_FAIRWAY) fairway_tiles++;
            if (s == SURF_BRIDGE) bridge_tiles++;
            
            if (f == FEAT_WEEDS) {
                weed_cnt++;
            } else if (f == FEAT_PINE || f == FEAT_OAK || f == FEAT_PALM || f == FEAT_FLOWERING ||
                       f == FEAT_JOSHUA_TREE || f == FEAT_DESERT_PALM || f == FEAT_AUTUMN_TREE || f == FEAT_DEAD_TREE) {
                scenery_score += 2;
                tree_count++;
            } else if (f == FEAT_FLOWERS || f == FEAT_BUSH || f == FEAT_DESERT_BUSH || f == FEAT_THORN_BUSH) {
                scenery_score += 3;
            } else if (f == FEAT_BENCH || f == FEAT_CART || f == FEAT_BALL_WASHER) {
                scenery_score += 4;
            } else if (f == FEAT_FOUNTAIN) {
                scenery_score += 8;
                fountain_count++;
            } else if (f == FEAT_SNACK_SHACK || f == FEAT_CADDY_SHACK || f == FEAT_POOL_CABANA) {
                scenery_score += 10;
                snack_count++;
            } else if (f == FEAT_PRO_SHOP || f == FEAT_DRIVING_RANGE || f == FEAT_RESORT_HOTEL ||
                       f == FEAT_TENNIS_COURT || f == FEAT_MARINA || f == FEAT_HELIPAD || f == FEAT_GRANDSTAND) {
                scenery_score += 14;
                resort_count++;
            } else if (f == FEAT_LIGHTHOUSE || f == FEAT_TV_TOWER || f == FEAT_FESTIVAL_TENT ||
                       f == FEAT_WINDMILL || f == FEAT_GAZEBO || f == FEAT_CHAMP_STATUE ||
                       f == FEAT_CHAPEL || f == FEAT_STONEHENGE || f == FEAT_COVERED_BRIDGE || f == FEAT_CLOCK_TOWER) {
                scenery_score += 14;
                landmark_count++;
            } else if (f == FEAT_ROCK || f == FEAT_DESERT_ROCK || f == FEAT_TOMBSTONE) {
                scenery_score += 1;
            }
        }
    }
    
    for (int i = 0; i <= MAX_ELEVATION_TIER; ++i) {
        if (elev_seen[i]) elevation_diversity += 8;
    }
    
    int32_t rating = 25; /* Baseline */
    if (gs->has_clubhouse) rating += 22;
    if (gs->has_tee && gs->has_pin) rating += 10;
    
    rating += (scenery_score > 36) ? 36 : scenery_score;
    rating += (elevation_diversity > 30) ? 30 : elevation_diversity;
    if (water_tiles > 20) rating += 10;
    if (sand_tiles >= 8) rating += 10;
    if (fairway_tiles > 60) rating += 15;
    rating += resort_count * 4 + landmark_count * 3 - weed_cnt * 3;
    
    if (rating > 100) rating = 100;
    if (rating < 10) rating = 10;
    gs->fun_rating = rating;

#if !defined(GBA_BUILD)
    gs->weed_count = weed_cnt;
    int32_t r_len = 42 + (gs->hole_yards > 140 ? (gs->hole_yards / 10) : 12) + (gs->hole_count > 1 ? gs->hole_count * 2 : 0) + resort_count * 4;
    int32_t r_acc = 38 + (sand_tiles > 30 ? 24 : sand_tiles * 3 / 4) + (tree_count > 60 ? 22 : tree_count / 3) + (water_tiles > 30 ? 14 : water_tiles / 3);
    int32_t r_img = 34 + elevation_diversity + bridge_tiles * 4 + landmark_count * 8 + (gs->hole_count > 1 ? 14 : 4);
    int32_t r_scn = 36 + (scenery_score > 48 ? 38 : scenery_score * 3 / 4) + fountain_count * 5 + landmark_count * 5 + resort_count * 4 - weed_cnt * 5;
    if (r_len > 100) r_len = 100; if (r_len < 15) r_len = 15;
    if (r_acc > 100) r_acc = 100; if (r_acc < 15) r_acc = 15;
    if (r_img > 100) r_img = 100; if (r_img < 15) r_img = 15;
    if (r_scn > 100) r_scn = 100; if (r_scn < 10) r_scn = 10;
    gs->rating_length      = r_len;
    gs->rating_accuracy    = r_acc;
    gs->rating_imagination = r_img;
    gs->rating_scenery     = r_scn;
#endif

    /* SimGolf Guest Happiness Rating (0..100) */
    int32_t happy = 52 + (fountain_count * 5) + (snack_count * 7) + (landmark_count * 4) + (resort_count * 5) - (weed_cnt * 4);
    if (gs->has_clubhouse) happy += 12;
    happy += (scenery_score > 20) ? 10 : (scenery_score / 2);
    int32_t rival_sum = 0, rival_cnt = 0;
    for (int i = 0; i < MAX_RIVALS; ++i) {
        if (gs->rivals[i].name[0] != '\0') {
            rival_sum += gs->rivals[i].mood;
            rival_cnt++;
        }
    }
    if (rival_cnt > 0) {
        happy = (happy * 2 + (rival_sum / rival_cnt)) / 3;
    }
    if (happy > 99) happy = 99;
    if (happy < 20) happy = 20;
    gs->happiness_rating = happy;
    
    /* Difficulty Rating (1..10) & SimGolf Challenge Rating (x100, e.g. 174 = 1.74) */
    int32_t diff = 1;
    if (gs->hole_yards > 380) diff += 3;
    else if (gs->hole_yards > 280) diff += 2;
    else diff += 1;
    
    if (water_tiles > 35) diff += 3;
    else if (water_tiles > 10) diff += 2;
    
    if (sand_tiles > 15) diff += 2;
    if (diff > 10) diff = 10;
    gs->difficulty_rating = diff;

    int32_t chal = 105 + (gs->hole_yards / 12) + (water_tiles / 5) + (sand_tiles * 2) + (tree_count / 3);
    if (chal < 100) chal = 100;
    if (chal > 285) chal = 285;
    gs->challenge_rating_x100 = chal;
}

void golf_set_banner(GolfState *gs, const char *msg, int32_t ticks) {
    if (!msg) return;
    strncpy(gs->banner_text, msg, sizeof(gs->banner_text) - 1);
    gs->banner_text[sizeof(gs->banner_text) - 1] = '\0';
    gs->banner_timer = ticks;
}
#define set_banner golf_set_banner

void golf_generate_terrain_scaled(GolfState *gs, uint32_t seed, int trees, int bushes, int rocks, int water) {
    core_srand(seed);
    gs->current_seed = seed;
    
    if (trees < 1) trees = 1; if (trees > 5) trees = 5;
    if (bushes < 1) bushes = 1; if (bushes > 5) bushes = 5;
    if (rocks < 1) rocks = 1; if (rocks > 5) rocks = 5;
    if (water < 1) water = 1; if (water > 5) water = 5;
    
    gs->tree_scale = trees;
    gs->bush_scale = bushes;
    gs->rock_scale = rocks;
    gs->water_scale = water;
    
    /* 1. Broad Macro-Landform Height Generation (0..4 tiers) - static to preserve GBA IWRAM stack */
    static int16_t s_noise[GRID_W][GRID_H];
    static int16_t s_temp[GRID_W][GRID_H];
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    /* Seed coarse 8x8 macro hills + light fine variance so terrain has sweeping golf landforms, not choppy bumps */
    static int16_t s_coarse[16][16];
    for (int cy = 0; cy < 16; ++cy) {
        for (int cx = 0; cx < 16; ++cx) {
            s_coarse[cx][cy] = (int16_t)(core_rand() % 100);
        }
    }
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            int cx0 = (x / 8) & 15, cy0 = (y / 8) & 15;
            int cx1 = (cx0 + 1) & 15, cy1 = (cy0 + 1) & 15;
            int fx = x & 7, fy = y & 7;
            int top = (s_coarse[cx0][cy0] * (8 - fx) + s_coarse[cx1][cy0] * fx) >> 3;
            int bot = (s_coarse[cx0][cy1] * (8 - fx) + s_coarse[cx1][cy1] * fx) >> 3;
            int macro = (top * (8 - fy) + bot * fy) >> 3;
            int fine  = (int)(core_rand() % 44) - 22;
            int v = macro + fine;
            if (v < 0) v = 0;
            if (v > 99) v = 99;
            s_noise[x][y] = (int16_t)v;
        }
    }
    
    /* 6 passes of 3x3 box smoothing for ultra-smooth, realistic championship rolling hills */
    for (int pass = 0; pass < 6; ++pass) {
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                int32_t sum = 0;
                int32_t count = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = x + dx;
                        int ny = y + dy;
                        if (nx >= 0 && nx < gw && ny >= 0 && ny < gh) {
                            sum += s_noise[nx][ny];
                            count++;
                        }
                    }
                }
                s_temp[x][y] = (int16_t)(sum / count);
            }
        }
        memcpy(s_noise, s_temp, sizeof(s_noise));
    }
    
    /* Water threshold based on 1..5 scale (1: minimal water, 5: large water hazards) */
    int32_t water_thresh = 14 + water * 6; /* 20, 26, 32, 38, 44 */
    int32_t tier_step = (100 - water_thresh) / 4;
    if (tier_step < 10) tier_step = 10;
    
    int32_t obstacle_count = 0;
    const int32_t MAX_OBSTACLES = (gw * gh * 70) / 100; /* Hard clamp: max 70% of active map tiles */
    
    /* Map noise to discrete elevation tiers */
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            int32_t v = s_noise[x][y];
            uint8_t elev;
            uint8_t surf;
            
            if (v < water_thresh) {
                elev = ELEV_WATER;
                surf = SURF_WATER;
                obstacle_count++;
            } else if (v < water_thresh + tier_step) {
                elev = ELEV_LOWLAND;
                surf = SURF_ROUGH;
            } else if (v < water_thresh + tier_step * 2) {
                elev = ELEV_VALLEY;
                surf = SURF_ROUGH;
            } else if (v < water_thresh + tier_step * 3) {
                elev = ELEV_RIDGE;
                surf = SURF_ROUGH;
            } else {
                elev = ELEV_PLATEAU;
                surf = SURF_ROUGH;
            }
            
            gs->grid[x][y].elevation = elev;
            gs->grid[x][y].surface = surf;
            gs->grid[x][y].feature = FEAT_NONE;
            gs->grid[x][y].autotile_mask = 0;
            gs->grid[x][y].variant = golf_tile_pack_var_dir((uint8_t)(core_rand() & 31u), (uint8_t)(core_rand() & 3u));
        }
    }
    
    /* Scale feature densities (1..5):
     * Trees: 3% to 15% (trees * 3)
     * Bushes: 3% to 15% (bushes * 3)
     * Rocks: 2% to 10% (rocks * 2)
     * Clamped strictly to MAX_OBSTACLES (70% coverage limit)
     */
    int tree_pct = trees * 3;
    int bush_pct = bushes * 3;
    int rock_pct = rocks * 2;
    
    for (int y = 2; y < active_gh(gs) - 2; ++y) {
        for (int x = 2; x < active_gw(gs) - 2; ++x) {
            if (obstacle_count >= MAX_OBSTACLES) break;
            
            if (gs->grid[x][y].surface == SURF_ROUGH) {
                uint32_t r = core_rand() % 100;
                if ((int)r < tree_pct) {
                    uint32_t tr = core_rand() % 10;
                    if (tr <= 2) gs->grid[x][y].feature = FEAT_PINE;
                    else if (tr <= 4) gs->grid[x][y].feature = FEAT_OAK;
                    else if (tr <= 6) gs->grid[x][y].feature = FEAT_PALM;
                    else if (tr <= 8) gs->grid[x][y].feature = FEAT_FLOWERING;
                    else {
                        /* Subtle seamless cross-board natural accents */
                        if (gs->theme == THEME_LA_PLAYA) gs->grid[x][y].feature = FEAT_JOSHUA_TREE;
                        else if (gs->theme == THEME_VALKENVANIA) gs->grid[x][y].feature = FEAT_FLOWERING;
                        else gs->grid[x][y].feature = (core_rand() & 1) ? FEAT_AUTUMN_TREE : FEAT_JOSHUA_TREE;
                    }
                    obstacle_count++;
                } else if ((int)r < tree_pct + bush_pct) {
                    if ((core_rand() % 7) == 0) {
                        gs->grid[x][y].feature = (gs->theme == THEME_BUSHWOOD) ? FEAT_THORN_BUSH :
                                                 ((gs->theme == THEME_LA_PLAYA) ? FEAT_BUSH : FEAT_DESERT_BUSH);
                    } else {
                        gs->grid[x][y].feature = FEAT_BUSH;
                    }
                    obstacle_count++;
                } else if ((int)r < tree_pct + bush_pct + rock_pct) {
                    if ((core_rand() % 6) == 0 && gs->theme == THEME_BUSHWOOD) {
                        gs->grid[x][y].feature = FEAT_DESERT_ROCK;
                    } else {
                        gs->grid[x][y].feature = FEAT_ROCK;
                    }
                    obstacle_count++;
                }
            }
        }
    }
    
    golf_update_autotile_masks(gs);
}

void golf_generate_terrain(GolfState *gs, uint32_t seed) {
    int t = gs->tree_scale ? gs->tree_scale : 3;
    int b = gs->bush_scale ? gs->bush_scale : 3;
    int r = gs->rock_scale ? gs->rock_scale : 3;
    int w = gs->water_scale ? gs->water_scale : 3;
    golf_generate_terrain_scaled(gs, seed, t, b, r, w);
}

static void adjust_golfer_mood(GolfState *gs, int32_t delta, const char *speech) {
    gs->golfer_mood += delta;
    if (gs->golfer_mood < 5) gs->golfer_mood = 5;
    if (gs->golfer_mood > 100) gs->golfer_mood = 100;
    if (speech && speech[0]) {
        strncpy(gs->golfer_speech, speech, sizeof(gs->golfer_speech) - 1);
        gs->golfer_speech[sizeof(gs->golfer_speech) - 1] = '\0';
        gs->golfer_speech_timer = 150;
    }
}

static void init_rivals(GolfState *gs) {
    static const char *names[MAX_RIVALS] = {
        "Ty Webb", "Judge Smails", "Al Czervik", "Dr. Beeper", "Lacey Underall"
    };
    static const uint32_t shirts[MAX_RIVALS] = {
        0xFFE8EEF5u, /* Ty: Crisp White polo */
        0xFF1E3A6Au, /* Smails: Navy Blazer */
        0xFFE84C88u, /* Al: Loud Pink/Plaid */
        0xFF28969Cu, /* Beeper: Country Club Teal */
        0xFFF27D68u  /* Lacey: Coral Sweater */
    };
    static const uint32_t hats[MAX_RIVALS] = {
        0xFF247838u, /* Bushwood Green visor */
        0xFFCC2828u, /* Red yacht cap */
        0xFFF5D033u, /* Gold loud cap */
        0xFFF2F5F8u, /* White cap */
        0xFFF8E8B8u  /* Cream sunhat */
    };
    static const int skills[MAX_RIVALS] = { 9, 6, 5, 7, 8 };

    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    bool multi = (gs->hole_count > 1);

    for (int i = 0; i < MAX_RIVALS; ++i) {
        RivalGolfer *rv = &gs->rivals[i];
        memset(rv, 0, sizeof(*rv));
        strncpy(rv->name, names[i], sizeof(rv->name) - 1);
        rv->shirt_color = shirts[i];
        rv->hat_color = hats[i];
        rv->skill = skills[i];
        rv->mood = 68 + (i % 3) * 6;

        /* Group into realistic Doubles (twosomes: 0+1, 2+3) and a Single (4)
         * spread out across the course — NEVER bunched at the 1st Tee! */
        fixed pox = 0, poy = 0;
        if (i == 0 || i == 2) { pox = -46000; poy =  26000; } /* ~0.70 tiles left-side partner */
        if (i == 1 || i == 3) { pox =  46000; poy = -26000; } /* ~0.70 tiles right-side partner */
        rv->partner_ox = pox;
        rv->partner_oy = poy;

        fixed start_x, start_y, pin_fx, pin_fy;
        if (multi) {
            /* 9-Hole Resort:
             * - Double #1 (Ty & Smails)   out on Hole 3 mid-fairway
             * - Double #2 (Al & Beeper)   out on Hole 6 early fairway
             * - Single #1 (Lacey)         out on Hole 8 mid-fairway */
            int h_assign = (i < 2) ? 2 : ((i < 4) ? 5 : 7);
            if (h_assign >= gs->hole_count) h_assign = gs->hole_count - 1;
            rv->on_course = true;
            rv->hole_idx = h_assign;
            const HoleInfo *hi = &gs->holes[h_assign];
            if (i >= 2 && i < 4) {
                start_x = TO_FIXED((hi->tee_gx * 2 + hi->dogleg_gx) / 3) + FIXED_HALF + pox;
                start_y = TO_FIXED((hi->tee_gy * 2 + hi->dogleg_gy) / 3) + FIXED_HALF + poy;
                rv->strokes = 1;
            } else {
                start_x = TO_FIXED(hi->dogleg_gx) + FIXED_HALF + pox;
                start_y = TO_FIXED(hi->dogleg_gy) + FIXED_HALF + poy;
                rv->strokes = 1;
            }
            pin_fx = TO_FIXED(hi->pin_gx) + FIXED_HALF;
            pin_fy = TO_FIXED(hi->pin_gy) + FIXED_HALF;
        } else {
            /* 1-Hole Course:
             * - Keep 1st Tee clean (just Danny & his Caddy)!
             * - Double #1 (0 & 1) up near the distant green approach (~76% down hole)
             * - Single #1 (4) solo at mid-fairway (~46% down hole)
             * - Slots 2 & 3 stay off-course (names kept on scoreboard only) */
            rv->hole_idx = 0;
            if (i == 2 || i == 3) {
                rv->on_course = false;
                continue;
            }
            rv->on_course = true;
            int pct = (i < 2) ? 76 : 46;
            int bx = gs->tee_gx + ((gs->pin_gx - gs->tee_gx) * pct) / 100;
            int by = gs->tee_gy + ((gs->pin_gy - gs->tee_gy) * pct) / 100;
            start_x = TO_FIXED(bx) + FIXED_HALF + pox;
            start_y = TO_FIXED(by) + FIXED_HALF + poy;
            rv->strokes = (i < 2) ? 2 : 1;
            pin_fx = TO_FIXED(gs->pin_gx) + FIXED_HALF;
            pin_fy = TO_FIXED(gs->pin_gy) + FIXED_HALF;
        }

        if (start_x < TO_FIXED(2)) start_x = TO_FIXED(2);
        if (start_x > TO_FIXED(gw - 2)) start_x = TO_FIXED(gw - 2);
        if (start_y < TO_FIXED(2)) start_y = TO_FIXED(2);
        if (start_y > TO_FIXED(gh - 2)) start_y = TO_FIXED(gh - 2);

        rv->x = start_x;
        rv->y = start_y;
        rv->current_z = golf_get_ground_z_fixed(gs, rv->x, rv->y);
        rv->ball_x = rv->x;
        rv->ball_y = rv->y;
        rv->ball_ground_z = rv->current_z;
        rv->ball_z = rv->ball_ground_z;
        rv->facing_angle = fixed_atan2(pin_fy - rv->y, pin_fx - rv->x);
        rv->state = RIVAL_STATE_AIMING;
        /* Partners in a double take turns smoothly (~0.8s apart), singles on their own rhythm */
        rv->wait_timer = 55 + ((i & 1) ? 48 : 0) + (i / 2) * 75;
    }
}

static void init_caddy_shack_crew(GolfState *gs) {
    static const uint32_t shirt_cols[MAX_SHACK_KIDS] = {
        0xFFE03030u, 0xFF282C38u, 0xFFF2F2F6u, 0xFFD84038u, 0xFF3A70B8u
    };
    static const uint32_t hat_cols[MAX_SHACK_KIDS] = {
        0xFFC82828u, 0xFF202028u, 0xFFE8D8B0u, 0xFF388048u, 0xFF4060A0u
    };
    gs->gumball_knocked = false;
    gs->gumball_knock_timer = 0;
    gs->shack_fight_cooldown = 2200 + (int32_t)(core_rand() % 1800); /* 36..66s spaced background fights */
    gs->shack_quote_idx = 0;
    gs->shack_quote_timer = 0;
    gs->shack_quote_text[0] = '\0';

    memset(gs->shack_kids, 0, sizeof(gs->shack_kids));
    if (!gs->has_caddy_shack) {
        return;
    }

    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    int32_t cx = gs->caddy_shack_gx;
    int32_t cy = gs->caddy_shack_gy;
    fixed z_home = golf_get_ground_z_fixed(gs, TO_FIXED(cx) + FIXED_HALF, TO_FIXED(cy) + FIXED_HALF);
    /* Only 2 off-duty caddies hanging out by the off-course Caddy Shack (never a 5-person mob!) */
    for (int i = 0; i < 2; ++i) {
        ShackKidEntity *k = &gs->shack_kids[i];
        k->active = true;
        int ox = (i == 0) ? -1 : 1;
        int oy = 1;
        int kx = cx + ox;
        int ky = cy + oy;
        if (kx < 1) kx = 1;
        if (kx >= gw - 1) kx = gw - 2;
        if (ky < 1) ky = 1;
        if (ky >= gh - 1) ky = gh - 2;
        uint8_t ks = gs->grid[kx][ky].surface;
        if (ks == SURF_FAIRWAY || ks == SURF_TEE || ks == SURF_GREEN || ks == SURF_WATER) {
            kx = cx;
            ky = cy;
        }
        k->x = TO_FIXED(kx) + FIXED_HALF;
        k->y = TO_FIXED(ky) + FIXED_HALF;
        k->target_x = k->x;
        k->target_y = k->y;
        k->current_z = z_home;
        k->shirt_color = shirt_cols[i];
        k->hat_color = hat_cols[i];
        k->state = SHACK_KID_IDLE;
        k->timer = 45 + (int32_t)(core_rand() % 90);
        k->anim_frame = i;
        k->partner_idx = -1;
    }
}

static void init_festival_goers(GolfState *gs) {
    static const uint32_t raver_shirts[8] = {
        0xFFFF38B8u, 0xFF38F0FFu, 0xFFFFD830u, 0xFF58FF68u,
        0xFFFF6828u, 0xFFC058FFu, 0xFFFFFFFFu, 0xFFFF4858u
    };
    static const uint32_t raver_glows[6] = {
        0xFF30FFF0u, 0xFFFF40E0u, 0xFF90FF30u, 0xFFFFAA20u, 0xFF60B0FFu, 0xFFFF4848u
    };
    memset(gs->festival_goers, 0, sizeof(gs->festival_goers));
    if (gs->theme != THEME_LA_PLAYA) {
        gs->has_festival = false;
        return;
    }

    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    int32_t fx_base = gs->has_festival ? gs->festival_gx : (gw / 2 + 6);
    int32_t fy_base = gs->has_festival ? gs->festival_gy : (gh / 2 - 4);
    /* Just 5 spaced festival-goers (two doubles + a single) strictly at the Burning Man camp */
    static const int8_t camp_offs[5][2] = {
        { -3, -1 }, { -2,  0 },   /* Pair 1 by left tent */
        {  2, -1 }, {  3,  0 },   /* Pair 2 by right tent */
        {  0,  3 }                /* Solo dancer near effigy */
    };
    for (int i = 0; i < 5; ++i) {
        FestivalGoerEntity *f = &gs->festival_goers[i];
        f->active = true;
        int32_t tx = fx_base + camp_offs[i][0];
        int32_t ty = fy_base + camp_offs[i][1];
        if (tx < 1) tx = 1; if (tx >= gw - 1) tx = gw - 2;
        if (ty < 1) ty = 1; if (ty >= gh - 1) ty = gh - 2;
        f->x = TO_FIXED(tx) + FIXED_HALF;
        f->y = TO_FIXED(ty) + FIXED_HALF;
        f->target_x = f->x;
        f->target_y = f->y;
        f->current_z = golf_get_ground_z_fixed(gs, f->x, f->y);
        f->shirt_color = raver_shirts[i % 8];
        f->hat_color = raver_shirts[(i + 3) % 8];
        f->glow_color = raver_glows[i % 6];
        f->anim_frame = i * 5;
        f->dancing = (i < 4);
        f->wait_timer = 40 + (int32_t)(core_rand() % 90);
    }
}

static bool is_playing_surface(uint8_t s) {
    return (s == SURF_FAIRWAY || s == SURF_TEE || s == SURF_GREEN ||
            s == SURF_SAND || s == SURF_BRIDGE);
}

static bool is_safe_caddy_shack_tile(const GolfState *gs, int csx, int csy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    if (csx < 2 || csx >= gw - 3 || csy < 2 || csy >= gh - 3) return false;
    if (gs->grid[csx][csy].surface != SURF_ROUGH) return false;
    if (gs->grid[csx][csy].feature != FEAT_NONE) return false;

    /* 5x5 playing-surface clearance so Caddy Shack is NEVER on or touching ANY hole */
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            int nx = csx + dx;
            int ny = csy + dy;
            if (nx < 0 || nx >= gw || ny < 0 || ny >= gh) continue;
            if (is_playing_surface(gs->grid[nx][ny].surface)) return false;
        }
    }

    /* 3x3 landmark & water clearance */
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int nx = csx + dx;
            int ny = csy + dy;
            if (nx < 0 || nx >= gw || ny < 0 || ny >= gh) continue;
            uint8_t s = gs->grid[nx][ny].surface;
            uint8_t f = gs->grid[nx][ny].feature;
            if (s == SURF_WATER || f == FEAT_CLUBHOUSE || f == FEAT_SNACK_SHACK) return false;
        }
    }

    /* Check tee-to-pin flight corridor exclusion against active hole AND all 9-hole entries */
    int32_t n_holes = (gs->hole_count > 1) ? gs->hole_count : 1;
    for (int32_t h = 0; h < n_holes; ++h) {
        int32_t tx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
        int32_t ty = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
        int32_t px_h = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int32_t py_h = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        int32_t vx = px_h - tx;
        int32_t vy = py_h - ty;
        int32_t l2 = vx * vx + vy * vy;
        if (l2 > 0) {
            int32_t px = csx - tx;
            int32_t py = csy - ty;
            int32_t dot = px * vx + py * vy;
            int32_t margin = l2 / 12;
            if (dot >= -margin && dot <= l2 + margin) {
                int32_t cross = px * vy - py * vx;
                int32_t cross2 = cross * cross;
                if (cross2 < 36 * l2) return false;
            }
        }
    }
    return true;
}

static void place_course_landmarks(GolfState *gs) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    /* 1. Water Fountains in lakes (up to 3 spread out across water tiles) */
    int fountains_placed = 0;
    for (int y = 6; y < gh - 6 && fountains_placed < 3; y += 9) {
        for (int x = 3; x < gw - 3 && fountains_placed < 3; x += 5) {
            if (gs->grid[x][y].surface == SURF_WATER && gs->grid[x][y].feature == FEAT_NONE) {
                gs->grid[x][y].feature = FEAT_FOUNTAIN;
                fountains_placed++;
            }
        }
    }

    /* 2. Stand-alone Caddy Shack tucked behind/beside Pro Shop, NEVER on the 1st hole */
    gs->has_caddy_shack = false;
    int chx = gs->has_clubhouse ? gs->clubhouse_gx : (gs->tee_gx - 6);
    int chy = gs->has_clubhouse ? gs->clubhouse_gy : (gs->tee_gy - 2);
    int away_dir = (chx < gs->tee_gx) ? -1 : 1;
    int cs_offsets[12][2] = {
        { 0, 4 }, { 1, 4 }, { 2, 4 }, { -1, 4 },
        { 0, 5 }, { 2, 5 }, { away_dir * 3, 2 }, { away_dir * 3, 3 },
        { away_dir * 4, 1 }, { away_dir * 4, 3 }, { away_dir * 3, 0 }, { away_dir * 4, -1 }
    };
    int chosen_x = -1, chosen_y = -1;
    for (int attempt = 0; attempt < 12; ++attempt) {
        int csx = chx + cs_offsets[attempt][0];
        int csy = chy + cs_offsets[attempt][1];
        if (is_safe_caddy_shack_tile(gs, csx, csy)) {
            chosen_x = csx;
            chosen_y = csy;
            break;
        }
    }
    if (chosen_x < 0) {
        /* Scan full map preferring behind tee / near clubhouse compound */
        int best_score = 999999;
        int ref_x = chx + 1;
        int ref_y = chy + 2;
        for (int y = 2; y < gh - 3; ++y) {
            for (int x = 2; x < gw - 3; ++x) {
                if (!is_safe_caddy_shack_tile(gs, x, y)) continue;
                int dist = abs(x - ref_x) + abs(y - ref_y);
                int penalty = (y < gs->tee_gy) ? 20 : 0;
                int score = dist + penalty;
                if (score < best_score) {
                    best_score = score;
                    chosen_x = x;
                    chosen_y = y;
                }
            }
        }
    }
    if (chosen_x < 0) {
        /* Last-resort fallback strictly behind tee/clubhouse, away from hole 1 */
        int csx = chx + 1;
        int csy = chy + 4;
        if (csy < gs->tee_gy + 3) csy = gs->tee_gy + 3;
        if (csx < 2) csx = 2;
        if (csx >= gw - 3) csx = gw - 4;
        if (csy < 2) csy = 2;
        if (csy >= gh - 3) csy = gh - 4;
        if (is_playing_surface(gs->grid[csx][csy].surface)) {
            csx = (away_dir < 0) ? 2 : (gw - 4);
        }
        chosen_x = csx;
        chosen_y = csy;
    }
    if (gs->grid[chosen_x][chosen_y].elevation == 0) gs->grid[chosen_x][chosen_y].elevation = ELEV_LOWLAND;
    gs->grid[chosen_x][chosen_y].surface = SURF_CARTPATH;
    gs->grid[chosen_x][chosen_y].feature = FEAT_CADDY_SHACK;
    if (chosen_x + 1 < gw &&
        !is_playing_surface(gs->grid[chosen_x + 1][chosen_y].surface) &&
        gs->grid[chosen_x + 1][chosen_y].surface != SURF_WATER) {
        if (gs->grid[chosen_x + 1][chosen_y].elevation == 0) {
            gs->grid[chosen_x + 1][chosen_y].elevation = gs->grid[chosen_x][chosen_y].elevation;
        }
        gs->grid[chosen_x + 1][chosen_y].feature = FEAT_NONE;
    }
    gs->caddy_shack_gx = chosen_x;
    gs->caddy_shack_gy = chosen_y;
    gs->has_caddy_shack = true;
    init_caddy_shack_crew(gs);

    /* 3. Expanded Burning Man Festival Plaza & Rave Tents on La Playa */
    gs->has_festival = false;
    if (gs->theme == THEME_LA_PLAYA) {
        int fx = (gs->tee_gx < gw / 2) ? (gw - 8) : 7;
        int fy = (gs->tee_gy + gs->pin_gy) / 2 - 4;
        if (fy < 8) fy = 10;
        if (fy > gh - 10) fy = gh - 10;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                int gx = fx + dx, gy = fy + dy;
                if (gx >= 2 && gx < gw - 2 && gy >= 2 && gy < gh - 2) {
                    if (gs->grid[gx][gy].surface != SURF_GREEN && gs->grid[gx][gy].surface != SURF_TEE) {
                        if (gs->grid[gx][gy].elevation == 0) gs->grid[gx][gy].elevation = ELEV_LOWLAND;
                        gs->grid[gx][gy].surface = SURF_SAND;
                        gs->grid[gx][gy].feature = FEAT_NONE;
                    }
                }
            }
        }
        gs->festival_gx = fx;
        gs->festival_gy = fy;
        gs->has_festival = true;

        static const int tent_offs[3][2] = { { -3, -2 }, { 3, -2 }, { -3, 3 } };
        for (int t = 0; t < 3; ++t) {
            int tx = fx + tent_offs[t][0], ty = fy + tent_offs[t][1];
            if (tx >= 2 && tx < gw - 2 && ty >= 2 && ty < gh - 2) {
                if (gs->grid[tx][ty].surface != SURF_GREEN && gs->grid[tx][ty].surface != SURF_TEE) {
                    gs->grid[tx][ty].feature = FEAT_FESTIVAL_TENT;
                }
            }
        }
    }
    init_festival_goers(gs);

    /* 4. Snack Shack / Halfway House near tee/midway fairway edge */
    bool snack_placed = false;
    int sy_base = (gs->tee_gy + gs->pin_gy) / 2 + 8;
    if (sy_base >= gh - 6) sy_base = gs->tee_gy - 7;
    for (int dx_try = 5; dx_try >= -7 && !snack_placed; --dx_try) {
        int sx = gs->tee_gx + dx_try;
        int sy = sy_base;
        if (sx >= 2 && sx < gw - 3 && sy >= 4 && sy < gh - 4) {
            uint8_t s = gs->grid[sx][sy].surface;
            uint8_t f = gs->grid[sx][sy].feature;
            bool clear_tee_green = true;
            for (int oy = -1; oy <= 1 && clear_tee_green; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    uint8_t ns = gs->grid[sx + ox][sy + oy].surface;
                    if (ns == SURF_TEE || ns == SURF_GREEN) {
                        clear_tee_green = false;
                        break;
                    }
                }
            }
            if (s == SURF_ROUGH && f == FEAT_NONE && clear_tee_green) {
                if (gs->grid[sx][sy].elevation == 0) gs->grid[sx][sy].elevation = ELEV_LOWLAND;
                gs->grid[sx][sy].surface = SURF_CARTPATH;
                gs->grid[sx][sy].feature = FEAT_SNACK_SHACK;
                if (sx + 1 < gw && gs->grid[sx + 1][sy].surface == SURF_ROUGH)
                    gs->grid[sx + 1][sy].surface = SURF_CARTPATH;
                snack_placed = true;
            }
        }
    }

    /* 5. Harbor Lighthouse & Boathouse along coastline overlooking water */
    bool lh_placed = false;
    for (int y = 8; y < gh - 12 && !lh_placed; ++y) {
        for (int x = 2; x < gw - 3 && !lh_placed; ++x) {
            if (gs->grid[x][y].surface == SURF_ROUGH && gs->grid[x][y].feature == FEAT_NONE) {
                bool near_water = (gs->grid[x + 1][y].surface == SURF_WATER || gs->grid[x - 1][y].surface == SURF_WATER ||
                                   gs->grid[x][y + 1].surface == SURF_WATER || gs->grid[x][y - 1].surface == SURF_WATER);
                int dist_to_ch = abs(x - gs->clubhouse_gx) + abs(y - gs->clubhouse_gy);
                if (near_water && dist_to_ch > 8) {
                    gs->grid[x][y].feature = FEAT_LIGHTHOUSE;
                    lh_placed = true;
                }
            }
        }
    }
    if (!lh_placed) {
        int lx = (gs->pin_gx < gw - 7) ? gs->pin_gx + 5 : gs->pin_gx - 6;
        int ly = gs->pin_gy + 6;
        if (lx >= 2 && lx < gw - 2 && ly >= 2 && ly < gh - 2) {
            if (gs->grid[lx][ly].elevation == 0) gs->grid[lx][ly].elevation = ELEV_LOWLAND;
            gs->grid[lx][ly].surface = SURF_ROUGH;
            gs->grid[lx][ly].feature = FEAT_LIGHTHOUSE;
        }
    }

    /* 6. WCKS TV Broadcast Tower overlooking the green */
    int tx = (gs->pin_gx >= 7) ? gs->pin_gx - 5 : gs->pin_gx + 5;
    int ty = gs->pin_gy + 2;
    if (tx >= 2 && tx < gw - 2 && ty >= 2 && ty < gh - 2) {
        if (gs->grid[tx][ty].surface != SURF_GREEN && gs->grid[tx][ty].feature == FEAT_NONE) {
            if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_VALLEY;
            gs->grid[tx][ty].surface = SURF_ROUGH;
            gs->grid[tx][ty].feature = FEAT_TV_TOWER;
        }
    }
}

void golf_place_default_routing(GolfState *gs) {
    /* 1. Tee Box Placement */
    gs->tee_gx = 10;
    gs->tee_gy = 55;
    gs->has_tee = true;
    
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int tx = gs->tee_gx + dx;
            int ty = gs->tee_gy + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_LOWLAND;
                gs->grid[tx][ty].surface = SURF_TEE;
                gs->grid[tx][ty].feature = FEAT_NONE;
            }
        }
    }
    
    /* 2. Green & Cup Placement */
    gs->pin_gx = 16;
    gs->pin_gy = 8;
    gs->has_pin = true;
    
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            if (dx * dx + dy * dy <= 10) {
                int px = gs->pin_gx + dx;
                int py = gs->pin_gy + dy;
                if (px >= 0 && px < GRID_W && py >= 0 && py < GRID_H) {
                    if (gs->grid[px][py].elevation == 0) gs->grid[px][py].elevation = ELEV_VALLEY;
                    gs->grid[px][py].surface = SURF_GREEN;
                    gs->grid[px][py].feature = FEAT_NONE;
                }
            }
        }
    }
    
    /* 3. Fairway Routing corridor */
    int dy_total = (gs->tee_gy - 1) - (gs->pin_gy + 4);
    for (int y = gs->pin_gy + 4; y < gs->tee_gy - 1; ++y) {
        int center_x = (dy_total > 0) ? (gs->pin_gx + ((y - (gs->pin_gy + 4)) * (gs->tee_gx - gs->pin_gx)) / dy_total) : gs->pin_gx;
        int half_w = 2 + (int)((core_rand() % 3));
        
        for (int x = center_x - half_w; x <= center_x + half_w; ++x) {
            if (x >= 1 && x < GRID_W - 1) {
                if (gs->grid[x][y].surface != SURF_GREEN && gs->grid[x][y].surface != SURF_TEE) {
                    if (gs->grid[x][y].elevation == 0) {
                        /* Clean 1-tile SimGolf footbridge at fairway centerline over water */
                        if (x == center_x) {
                            gs->grid[x][y].surface = SURF_BRIDGE;
                        } else {
                            gs->grid[x][y].surface = SURF_WATER;
                        }
                    } else {
                        gs->grid[x][y].surface = SURF_FAIRWAY;
                    }
                    gs->grid[x][y].feature = FEAT_NONE;
                }
            }
        }
    }
    
    /* 4. Strategic Green-side Bunker */
    for (int dy = -1; dy <= 2; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int bx = gs->pin_gx + 4 + dx;
            int by = gs->pin_gy + 1 + dy;
            if (bx >= 0 && bx < GRID_W && by >= 0 && by < GRID_H) {
                if (gs->grid[bx][by].elevation == 0) gs->grid[bx][by].elevation = ELEV_VALLEY;
                gs->grid[bx][by].surface = SURF_SAND;
                gs->grid[bx][by].feature = FEAT_NONE;
            }
        }
    }
    
    /* 5. Cart Path from Clubhouse to Tee */
    for (int y = gs->tee_gy - 4; y <= gs->tee_gy + 2; ++y) {
        int x = gs->tee_gx - 3;
        if (x >= 0 && x < GRID_W && y >= 0 && y < GRID_H) {
            if (gs->grid[x][y].elevation == 0) gs->grid[x][y].elevation = ELEV_LOWLAND;
            gs->grid[x][y].surface = SURF_CARTPATH;
            gs->grid[x][y].feature = FEAT_NONE;
        }
    }
    
    /* 6. Place Stately Golf Clubhouse */
    golf_place_clubhouse(gs, gs->tee_gx - 6, gs->tee_gy - 2);
    
    /* 7. Bench & Golf Cart decor */
    if (gs->tee_gx + 2 < GRID_W) {
        gs->grid[gs->tee_gx + 2][gs->tee_gy].feature = FEAT_BENCH;
    }
    if (gs->tee_gx - 3 >= 0 && gs->tee_gy + 1 < GRID_H) {
        gs->grid[gs->tee_gx - 3][gs->tee_gy + 1].feature = FEAT_CART;
    }
    
    /* 8. Keep tee boxes & greens clean and uncluttered (zero static spectator mobs!) */
    gs->spectator_count = 0;
    
    /* 9. Setup Beverage Cart Girl */
    gs->bev_cart.active = true;
    gs->bev_cart.x = TO_FIXED(gs->tee_gx - 3) + FIXED_HALF;
    gs->bev_cart.y = TO_FIXED(gs->tee_gy + 2) + FIXED_HALF;
    gs->bev_cart.current_z = golf_get_ground_z_fixed(gs, gs->bev_cart.x, gs->bev_cart.y);
    gs->bev_cart.target_x = TO_FIXED(gs->tee_gx) + FIXED_HALF;
    gs->bev_cart.target_y = TO_FIXED(gs->tee_gy - 10) + FIXED_HALF;
    gs->bev_cart.state = BEV_STATE_DRIVING;
    gs->bev_cart.facing_angle = 192;
    gs->bev_cart.speed = 2200; /* gentle cart cruising speed */
    gs->bev_cart.whistle_timer = 2200 + (core_rand() % 1800); /* 36..66s spaced background call */
    gs->bev_cart.speech_timer = 0;
    gs->bev_cart.wait_timer = 0;
    
    /* 10. Setup Gopher Entity & Initial Holes */
    gs->gopher.state = GOPHER_STATE_HIDDEN;
    gs->gopher.timer = 0;
    gs->gopher.anim_frame = 0;
    gs->gopher.pop_cooldown = 5400 + (core_rand() % 3600); /* Rare random pop-up (90-150s) */
    gs->gopher.visible = false;
    gs->gopher.hole_count = 0;
    
    /* Pre-seed 2 gopher hole hazards along the corridor */
    int32_t mid_gx = (gs->tee_gx + gs->pin_gx) / 2;
    int32_t mid_gy = (gs->tee_gy + gs->pin_gy) / 2;
    if (mid_gx >= 2 && mid_gx < GRID_W - 2 && mid_gy >= 2 && mid_gy < GRID_H - 2) {
        GopherHole *h1 = &gs->gopher.holes[gs->gopher.hole_count++];
        h1->gx = mid_gx + 1;
        h1->gy = mid_gy;
        h1->current_z = golf_get_ground_z_fixed(gs, TO_FIXED(h1->gx) + FIXED_HALF, TO_FIXED(h1->gy) + FIXED_HALF);
        h1->active = true;
    }
    int32_t near_green_gx = gs->pin_gx - 2;
    int32_t near_green_gy = gs->pin_gy + 3;
    if (near_green_gx >= 2 && near_green_gx < GRID_W - 2 && near_green_gy >= 2 && near_green_gy < GRID_H - 2) {
        GopherHole *h2 = &gs->gopher.holes[gs->gopher.hole_count++];
        h2->gx = near_green_gx;
        h2->gy = near_green_gy;
        h2->current_z = golf_get_ground_z_fixed(gs, TO_FIXED(h2->gx) + FIXED_HALF, TO_FIXED(h2->gy) + FIXED_HALF);
        h2->active = true;
    }
    
    /* 11. Setup Carl Spackler Greenskeeper Nemesis */
    memset(&gs->carl, 0, sizeof(gs->carl));
    gs->carl.state = CARL_STATE_INACTIVE;
    gs->carl.active = false;
    gs->gopher_encounter_count = 0;
    gs->carl_cooldown = 480; /* ~8 seconds before first possible Carl appearance */
    
    /* 12. Place SimGolf Landmarks (Snack Shack, Fountains, Lighthouse, TV Tower) & Initialize Rivals */
    place_course_landmarks(gs);
    init_rivals(gs);

#if !defined(GBA_BUILD)
    memset(gs->guests, 0, sizeof(gs->guests));
    memset(gs->staff, 0, sizeof(gs->staff));
    memset(gs->cash_floats, 0, sizeof(gs->cash_floats));
    gs->greenskeeper_count = 0;
    gs->marshal_count = 0;
    golf_hire_staff(gs, 0);
    gs->club_funds += 400;
    gs->audio_event = AUDIO_EVT_NONE;
    gs->green_fee = 60;
    gs->guest_spawn_timer = 45;
#endif
    golf_update_autotile_masks(gs);
    golf_mark_all_chunks_dirty(gs);
    golf_recalc_hole_stats(gs);
    golf_reset_ball_to_tee(gs);

    /* Snapshot initial layout for Replay Hole */
    memcpy(gs->initial_grid, gs->grid, sizeof(gs->grid));
    gs->initial_tee_gx = gs->tee_gx;
    gs->initial_tee_gy = gs->tee_gy;
    gs->initial_pin_gx = gs->pin_gx;
    gs->initial_pin_gy = gs->pin_gy;
    gs->initial_ch_gx = gs->clubhouse_gx;
    gs->initial_ch_gy = gs->clubhouse_gy;
    gs->initial_has_ch = gs->has_clubhouse;

    /* Snapshot and lock terrain elevations so they never glitch or pop up mid-hole */
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            gs->locked_elevation[x][y] = gs->grid[x][y].elevation;
        }
    }
    gs->elevation_locked = true;
}

bool golf_place_clubhouse(GolfState *gs, int32_t gx, int32_t gy) {
    if (gx < 0 || gx + 3 >= GRID_W || gy < 0 || gy + 2 >= GRID_H) return false;
    
    /* Level the ground for the clubhouse */
    uint8_t elev = gs->grid[gx][gy].elevation;
    if (elev == 0) elev = ELEV_LOWLAND;
    
    for (int dy = 0; dy <= 2; ++dy) {
        for (int dx = 0; dx <= 3; ++dx) {
            int tx = gx + dx;
            int ty = gy + dy;
            gs->grid[tx][ty].elevation = elev;
            gs->grid[tx][ty].surface = SURF_ROUGH;
            gs->grid[tx][ty].feature = FEAT_CLUBHOUSE;
        }
    }
    
    gs->clubhouse_gx = gx;
    gs->clubhouse_gy = gy;
    gs->has_clubhouse = true;
    golf_recalc_course_rating(gs);
    return true;
}

void golf_remove_clubhouse(GolfState *gs) {
    if (!gs->has_clubhouse) return;
    for (int dy = 0; dy <= 2; ++dy) {
        for (int dx = 0; dx <= 3; ++dx) {
            int tx = gs->clubhouse_gx + dx;
            int ty = gs->clubhouse_gy + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].feature == FEAT_CLUBHOUSE) {
                    gs->grid[tx][ty].feature = FEAT_NONE;
                }
            }
        }
    }
    gs->has_clubhouse = false;
    golf_recalc_course_rating(gs);
}

void golf_generate_hole_keep_theme(GolfState *gs, uint32_t seed) {
    gs->grid_w = 32;
    gs->grid_h = 64;
    gs->hole_count = 1;
    gs->current_hole = 0;
    gs->course_completed = false;
    gs->total_strokes = 0;
    core_srand(seed);
    if (gs->theme >= THEME_COUNT) gs->theme = THEME_BUSHWOOD;
    if (gs->tree_scale < 1 || gs->tree_scale > 5) gs->tree_scale = 3;
    if (gs->bush_scale < 1 || gs->bush_scale > 5) gs->bush_scale = 3;
    if (gs->rock_scale < 1 || gs->rock_scale > 5) gs->rock_scale = 3;
    if (gs->water_scale < 1 || gs->water_scale > 5) gs->water_scale = 3;
    
    golf_generate_terrain_scaled(gs, seed, gs->tree_scale, gs->bush_scale, gs->rock_scale, gs->water_scale);
    
    int32_t gw = active_gw(gs);
    /* Find valid dry land for Pin (upper half rows 6..14) */
    int pin_candidates[32][2];
    int pin_count = 0;
    for (int y = 6; y <= 14; ++y) {
        for (int x = 6; x < gw - 6; ++x) {
            if (gs->grid[x][y].surface != SURF_WATER && gs->grid[x][y].elevation > 0) {
                pin_candidates[pin_count][0] = x;
                pin_candidates[pin_count][1] = y;
                pin_count++;
                if (pin_count >= 32) break;
            }
        }
        if (pin_count >= 32) break;
    }
    
    if (pin_count > 0) {
        int idx = (int)(core_rand() % pin_count);
        gs->pin_gx = pin_candidates[idx][0];
        gs->pin_gy = pin_candidates[idx][1];
    } else {
        gs->pin_gx = 16;
        gs->pin_gy = 8;
    }
    
    /* Find valid dry land for Tee (lower half rows 50..58) */
    int tee_candidates[32][2];
    int tee_count = 0;
    for (int y = 50; y <= 58; ++y) {
        for (int x = 4; x < gw - 4; ++x) {
            if (gs->grid[x][y].surface != SURF_WATER && gs->grid[x][y].elevation > 0) {
                tee_candidates[tee_count][0] = x;
                tee_candidates[tee_count][1] = y;
                tee_count++;
                if (tee_count >= 32) break;
            }
        }
        if (tee_count >= 32) break;
    }
    
    if (tee_count > 0) {
        int idx = (int)(core_rand() % tee_count);
        gs->tee_gx = tee_candidates[idx][0];
        gs->tee_gy = tee_candidates[idx][1];
    } else {
        gs->tee_gx = 10;
        gs->tee_gy = 55;
    }
    
    gs->has_tee = true;
    gs->has_pin = true;
    
    /* Stamp Tee Box over generated terrain */
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int tx = gs->tee_gx + dx;
            int ty = gs->tee_gy + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_LOWLAND;
                gs->grid[tx][ty].surface = SURF_TEE;
                gs->grid[tx][ty].feature = FEAT_NONE;
            }
        }
    }
    
    /* Stamp Putting Green over generated terrain */
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            if (dx * dx + dy * dy <= 10) {
                int px = gs->pin_gx + dx;
                int py = gs->pin_gy + dy;
                if (px >= 0 && px < GRID_W && py >= 0 && py < GRID_H) {
                    if (gs->grid[px][py].elevation == 0) gs->grid[px][py].elevation = ELEV_VALLEY;
                    gs->grid[px][py].surface = SURF_GREEN;
                    gs->grid[px][py].feature = FEAT_NONE;
                }
            }
        }
    }
    
    /* Stamp Fairway Corridor over generated terrain: guarantees playability! */
    int start_y = gs->pin_gy + 4;
    int end_y = gs->tee_gy - 1;
    int dy_span = end_y - start_y;
    for (int y = start_y; y <= end_y; ++y) {
        int center_x = (dy_span > 0) ? (gs->pin_gx + ((y - start_y) * (gs->tee_gx - gs->pin_gx)) / dy_span) : gs->pin_gx;
        int half_w = 2 + (int)(core_rand() % 3);
        
        for (int x = center_x - half_w; x <= center_x + half_w; ++x) {
            if (x >= 1 && x < GRID_W - 1) {
                if (gs->grid[x][y].surface != SURF_GREEN && gs->grid[x][y].surface != SURF_TEE) {
                    if (gs->grid[x][y].elevation == 0) {
                        if (x == center_x) {
                            gs->grid[x][y].surface = SURF_BRIDGE;
                        } else {
                            gs->grid[x][y].surface = SURF_WATER;
                        }
                    } else {
                        gs->grid[x][y].surface = SURF_FAIRWAY;
                    }
                    gs->grid[x][y].feature = FEAT_NONE;
                }
            }
        }
    }
    
    /* Sand Bunkers */
    int bx = gs->pin_gx + 3;
    int by = gs->pin_gy + 2;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int tx = bx + dx;
            int ty = by + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_VALLEY;
                gs->grid[tx][ty].surface = SURF_SAND;
                gs->grid[tx][ty].feature = FEAT_NONE;
            }
        }
    }
    
    /* Clubhouse & SimGolf Landmark Placement */
    int ch_x = (gs->tee_gx >= 8) ? (gs->tee_gx - 6) : (gs->tee_gx + 3);
    int ch_y = gs->tee_gy - 2;
    golf_place_clubhouse(gs, ch_x, ch_y);
    place_course_landmarks(gs);
    golf_smooth_course_grading(gs);
    init_rivals(gs);
    
    /* Setup Theme Entities */
    if (gs->theme == THEME_LA_PLAYA) {
        int32_t gh = active_gh(gs);
        for (int i = 0; i < MAX_TUMBLEWEEDS; ++i) {
            gs->tumbleweeds[i].active = (i < 4);
            gs->tumbleweeds[i].x = TO_FIXED(core_rand() % gw) + FIXED_HALF;
            gs->tumbleweeds[i].y = TO_FIXED(core_rand() % (gh / 2) + 10) + FIXED_HALF;
            gs->tumbleweeds[i].vx = (TO_FIXED(4) / 100) + (core_rand() % 4) * (TO_FIXED(1) / 100);
            gs->tumbleweeds[i].vy = (TO_FIXED(2) / 100) + (core_rand() % 4) * (TO_FIXED(1) / 100);
            gs->tumbleweeds[i].current_z = golf_get_ground_z_fixed(gs, gs->tumbleweeds[i].x, gs->tumbleweeds[i].y);
            gs->tumbleweeds[i].rotation = core_rand() % 360;
            gs->tumbleweeds[i].stuck = false;
        }
    } else {
        for (int i = 0; i < MAX_TUMBLEWEEDS; ++i) gs->tumbleweeds[i].active = false;
    }
    
    gs->sea_monster.active = false;
    gs->sea_monster.state = 0;
    gs->sea_monster.timer = 2400 + (core_rand() % 1800);
    
    if (gs->is_sneak_on) {
        int32_t gh = active_gh(gs);
        gs->ranger.active = true;
        gs->ranger.state = RANGER_STATE_PATROLLING;
        gs->ranger.x = TO_FIXED(4) + FIXED_HALF;
        gs->ranger.y = TO_FIXED(gh / 2) + FIXED_HALF;
        gs->ranger.current_z = golf_get_ground_z_fixed(gs, gs->ranger.x, gs->ranger.y);
        gs->ranger.target_x = TO_FIXED(gw - 6) + FIXED_HALF;
        gs->ranger.target_y = TO_FIXED(4) + FIXED_HALF;
        gs->ranger.facing_angle = 192;
        gs->ranger.speed = 1350;
        gs->ranger.timer = 0;
        gs->ranger.speech_timer = 0;
        gs->ranger.cooldown = 480; /* 8-second grace period on start */
        gs->ranger.speech_msg[0] = '\0';
    } else {
        gs->ranger.active = false;
    }
    
    /* Snapshot initial layout for Replay Hole */
    memcpy(gs->initial_grid, gs->grid, sizeof(gs->grid));
    gs->initial_tee_gx = gs->tee_gx;
    gs->initial_tee_gy = gs->tee_gy;
    gs->initial_pin_gx = gs->pin_gx;
    gs->initial_pin_gy = gs->pin_gy;
    gs->initial_ch_gx = gs->clubhouse_gx;
    gs->initial_ch_gy = gs->clubhouse_gy;
    gs->initial_has_ch = gs->has_clubhouse;
    
#if !defined(GBA_BUILD)
    memset(gs->guests, 0, sizeof(gs->guests));
    memset(gs->staff, 0, sizeof(gs->staff));
    memset(gs->cash_floats, 0, sizeof(gs->cash_floats));
    gs->greenskeeper_count = 0;
    gs->marshal_count = 0;
    golf_hire_staff(gs, 0);
    gs->club_funds += 400;
    gs->audio_event = AUDIO_EVT_NONE;
    gs->green_fee = 60;
    gs->guest_spawn_timer = 45;
#endif
    golf_update_autotile_masks(gs);
    golf_mark_all_chunks_dirty(gs);
    golf_recalc_hole_stats(gs);
    golf_reset_ball_to_tee(gs);
    
    if (gs->theme == THEME_LA_PLAYA) set_banner(gs, "HOLE GENERATED: LA PLAYA (BURNING MAN)", 120);
    else if (gs->theme == THEME_VALKENVANIA) set_banner(gs, "HOLE GENERATED: VALKENVANIA (HAUNTED)", 120);
    else set_banner(gs, "HOLE GENERATED: BUSHWOOD CC", 120);
}

void golf_randomize_hole(GolfState *gs, uint32_t seed) {
    core_srand(seed);
    /* Work in all color schemes: Bushwood (Classic), La Playa (Desert), Valkenvania (Spooky)! */
    gs->theme = (CourseTheme)(core_rand() % THEME_COUNT);
    gs->tree_scale = 1 + (core_rand() % 5);
    gs->bush_scale = 1 + (core_rand() % 5);
    gs->rock_scale = 1 + (core_rand() % 5);
    gs->water_scale = 1 + (core_rand() % 5);
    golf_generate_hole_keep_theme(gs, seed);
}

void golf_replay_hole(GolfState *gs) {
    memcpy(gs->grid, gs->initial_grid, sizeof(gs->grid));
    gs->tee_gx = gs->initial_tee_gx;
    gs->tee_gy = gs->initial_tee_gy;
    gs->pin_gx = gs->initial_pin_gx;
    gs->pin_gy = gs->initial_pin_gy;
    gs->clubhouse_gx = gs->initial_ch_gx;
    gs->clubhouse_gy = gs->initial_ch_gy;
    gs->has_clubhouse = gs->initial_has_ch;
    
    gs->strokes = 0;
    gs->score_rel_par = 0;
    gs->hole_completed = false;
    gs->aim_planted = false;
    gs->shooting_mode = false;
    gs->caddy_eaten = false;
    gs->caddy_eaten_timer = 0;
    gs->raver_passed_out_timer = 0;
    
    gs->gopher.state = GOPHER_STATE_HIDDEN;
    gs->gopher.timer = 0;
    gs->gopher.visible = false;
    gs->gopher.pop_cooldown = 2400 + (core_rand() % 1200);
    gs->gopher_encounter_count = 0;
    gs->carl.active = false;
    gs->carl.state = CARL_STATE_INACTIVE;
    gs->carl_cooldown = 3600;
    gs->sea_monster.active = false;
    gs->sea_monster.state = 0;
    gs->sea_monster.timer = 2400 + (core_rand() % 1800);
    gs->ranger.cooldown = 480;
    
    golf_reset_ball_to_tee(gs);
    golf_golfer_arrive_at_ball(gs);
    
    /* Lock elevations upon replaying hole */
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            gs->locked_elevation[x][y] = gs->grid[x][y].elevation;
        }
    }
    gs->elevation_locked = true;
    golf_mark_all_chunks_dirty(gs);
    
    set_banner(gs, "REPLAYING HOLE", 120);
}

void golf_start_sneak_on(GolfState *gs) {
    gs->is_sneak_on = true;
    gs->tree_scale = 1 + (core_rand() % 5);
    gs->bush_scale = 1 + (core_rand() % 5);
    gs->rock_scale = 1 + (core_rand() % 5);
    gs->water_scale = 1 + (core_rand() % 5);
    gs->theme = (CourseTheme)(core_rand() % THEME_COUNT);
    uint32_t seed = core_rand() | ((uint32_t)core_rand() << 16);
    golf_randomize_hole(gs, seed);
    
    gs->mode = MODE_PLAY;
    set_banner(gs, "SNEAK ON ACTIVE! AVOID THE RANGER!", 180);
}

void golf_set_theme(GolfState *gs, CourseTheme theme) {
    if (theme >= THEME_COUNT) theme = THEME_BUSHWOOD;
    gs->theme = theme;
}

void golf_init(GolfState *gs) {
    memset(gs, 0, sizeof(GolfState));
    
    gs->mode = MODE_SPLASH;
    gs->theme = THEME_BUSHWOOD;
    gs->grid_w = 32;
    gs->grid_h = 64;
    gs->hole_count = 1;
    gs->current_hole = 0;
    gs->setup_hole_count = 1;
    gs->harmonious_build = true;
    gs->tree_scale = 3;
    gs->bush_scale = 3;
    gs->rock_scale = 3;
    gs->water_scale = 3;
    gs->is_sneak_on = false;
    gs->caddy_eaten = false;
    gs->caddy_eaten_timer = 0;
    gs->raver_passed_out_timer = 0;
    gs->build_category = BUILD_CAT_TERRAIN;
    gs->current_tool = TOOL_FAIRWAY;
    gs->edit_phase = EDIT_PHASE_CHOOSING;
    gs->aim_planted = false;
    gs->shooting_mode = false;
    gs->brush_size = 1;
    gs->club_funds = 100000; /* Classic Sid Meier's SimGolf $100,000 starting treasury */
    gs->tournament_purse = 60000;
    gs->sim_speed = 1;
    gs->shot_shape = SHOT_NORMAL;
    gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    gs->target_power_pct = 100;
    gs->shot_spin = 0;
    gs->lie_quality_pct = 100;
    gs->is_career_mode = false;
#if !defined(GBA_BUILD)
    gs->green_fee = 65;
    gs->monthly_upkeep = 420;
    gs->skill_power = 3;
    gs->skill_accuracy = 3;
    gs->skill_imagination = 3;
    gs->skill_putting = 3;
    gs->skill_points = 2; /* Start with 2 SimGolf skill points ready to allocate! */
    gs->weed_spawn_timer = 900;
    gs->upkeep_timer = 1800;
    gs->guest_spawn_timer = 90;
#endif
    gs->golfer_mood = 68;
    gs->golfer_speech[0] = '\0';
    gs->golfer_speech_timer = 0;
    gs->carl_speech[0] = '\0';
    gs->carl_speech_timer = 0;
    gs->ball_trail_len = 0;
    
    golf_generate_terrain(gs, 0x51A601F);
    golf_place_default_routing(gs);
    golf_smooth_course_grading(gs);
    
    /* Swing Gauge defaults */
    gs->swing.state = SWING_STATE_READY;
    gs->swing.cursor_pos = 0;
    gs->swing.cursor_speed = 850; /* Smooth 3-press swing timing */
    gs->swing.locked_power = FIXED_ONE;
    gs->swing.locked_accuracy = 0;
    gs->swing.moving_up = true;
    gs->swing.sweetspot_center = FIXED_ONE / 8;
    gs->swing.sweetspot_width  = 3200;
    
    /* Wind system */
    gs->wind.angle = 64; /* East-South-East */
    gs->wind.speed = 12; /* 12 mph gentle breeze */
    
    gs->current_club = CLUB_DRV;
    gs->strokes = 0;
    gs->score_rel_par = 0;
    gs->hole_completed = false;
    
    /* Caddy initialization */
    gs->caddy.x = gs->golfer.x - TO_FIXED(2);
    gs->caddy.y = gs->golfer.y;
    gs->caddy.current_z = gs->golfer.current_z;
    gs->caddy.state = CADDY_STATE_READY;
    gs->caddy.facing_angle = gs->golfer.facing_angle;
    
    /* Lock elevations at start of game */
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            gs->locked_elevation[x][y] = gs->grid[x][y].elevation;
        }
    }
    gs->elevation_locked = true;

    golf_recalc_course_rating(gs);
    golf_mark_all_chunks_dirty(gs);
    set_banner(gs, "WELCOME TO DUFFER PRO!", 180);
}

void golf_reset_ball_to_tee(GolfState *gs) {
    if (!gs->has_tee) return;
    
    gs->ball.x = TO_FIXED(gs->tee_gx) + FIXED_HALF;
    gs->ball.y = TO_FIXED(gs->tee_gy) + FIXED_HALF;
    gs->ball.ground_z = golf_get_ground_z_fixed(gs, gs->ball.x, gs->ball.y);
    gs->ball.z = gs->ball.ground_z;
    gs->ball.vx = 0;
    gs->ball.vy = 0;
    gs->ball.vz = 0;
    gs->ball.state = BALL_IDLE;
    gs->ball.current_surf = SURF_TEE;
    gs->ball.air_ticks = 0;
    gs->ball.bounce_count = 0;
    
    gs->prev_ball_gx = gs->tee_gx;
    gs->prev_ball_gy = gs->tee_gy;
    gs->shot_origin_gx = -1;
    gs->shot_origin_gy = -1;
    
    /* Setup Golfer */
    gs->golfer.x = gs->ball.x;
    gs->golfer.y = gs->ball.y;
    gs->golfer.current_z = gs->ball.ground_z;
    gs->golfer.target_x = gs->ball.x;
    gs->golfer.target_y = gs->ball.y;
    gs->golfer.state = GOLFER_STATE_READY;
    gs->golfer.walk_ticks = 0;
    gs->golfer.walk_anim_frame = 0;
    gs->golfer.step_timer = 0;
    
    /* Setup Caddy */
    gs->caddy.x = gs->golfer.x - TO_FIXED(2);
    gs->caddy.y = gs->golfer.y;
    gs->caddy.current_z = gs->golfer.current_z;
    gs->caddy.state = CADDY_STATE_READY;
    
    /* Aim toward fairway / pin landing zone */
    if (gs->has_pin) {
        fixed full_dx = (TO_FIXED(gs->pin_gx) + FIXED_HALF) - gs->ball.x;
        fixed full_dy = (TO_FIXED(gs->pin_gy) + FIXED_HALF) - gs->ball.y;
        fixed full_dist_tiles = fixed_sqrt(FMUL(full_dx, full_dx) + FMUL(full_dy, full_dy));
        int32_t pin_yds = FROM_FIXED(FMUL(full_dist_tiles, TO_FIXED(YARDS_PER_TILE)));

        fixed target_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
        fixed target_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;

        if (pin_yds > 120) {
            /* Start flag placement on fairway, randomly between 60% and 80% to green */
            int pct = 60 + (int)(core_rand() % 21); /* 60..80 */
            fixed ratio = (pct * FIXED_ONE) / 100;
            fixed raw_tx = gs->ball.x + FMUL(full_dx, ratio);
            fixed raw_ty = gs->ball.y + FMUL(full_dy, ratio);
            int base_gx = FROM_FIXED(raw_tx);
            int base_gy = FROM_FIXED(raw_ty);

            int best_gx = base_gx;
            int best_gy = base_gy;
            bool found_fairway = false;
            for (int r = 0; r <= 5 && !found_fairway; ++r) {
                for (int dy = -r; dy <= r && !found_fairway; ++dy) {
                    for (int dx = -r; dx <= r && !found_fairway; ++dx) {
                        int test_x = base_gx + dx;
                        int test_y = base_gy + dy;
                        if (test_x >= 1 && test_x < GRID_W - 1 && test_y >= 1 && test_y < GRID_H - 1) {
                            if (gs->grid[test_x][test_y].surface == SURF_FAIRWAY) {
                                best_gx = test_x;
                                best_gy = test_y;
                                found_fairway = true;
                            }
                        }
                    }
                }
            }
            target_x = TO_FIXED(best_gx) + FIXED_HALF;
            target_y = TO_FIXED(best_gy) + FIXED_HALF;
        }

        gs->aim_target_x = target_x;
        gs->aim_target_y = target_y;
        fixed adx = target_x - gs->ball.x;
        fixed ady = target_y - gs->ball.y;
        gs->aim_angle = fixed_atan2(ady, adx);
        fixed dist_tiles = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
        gs->aim_distance_yds = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
        if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;

        gs->has_custom_aim = true;
        gs->golfer.facing_angle = gs->aim_angle;
        gs->caddy.facing_angle = gs->aim_angle;

        /* Club recommendation for this distance */
        gs->current_club = recommend_club_for_distance(gs->aim_distance_yds, SURF_TEE);
        gs->has_custom_club = false;
    }
    
    gs->swing.state = SWING_STATE_READY;
    gs->swing.cursor_pos = gs->swing.sweetspot_center;
    gs->aim_planted = false;
    gs->shooting_mode = false;
    gs->overview_shot_plant_timer = 0;
    gs->has_pending_shot = false;
    gs->swing_windup_ticks = 0;
    gs->swing_windup_total = 0;
    gs->post_impact_ticks = 0;
    gs->post_shot_settle_ticks = 0;
    gs->putt_reverse_cam = false;
    gs->strokes = 0;
    gs->score_rel_par = 0;
    gs->hole_completed = false;
    
    if (!gs->bev_cart.active) {
        gs->bev_cart.active = true;
        gs->bev_cart.x = TO_FIXED(gs->tee_gx - 3) + FIXED_HALF;
        gs->bev_cart.y = TO_FIXED(gs->tee_gy + 2) + FIXED_HALF;
        gs->bev_cart.current_z = golf_get_ground_z_fixed(gs, gs->bev_cart.x, gs->bev_cart.y);
        gs->bev_cart.target_x = TO_FIXED(gs->tee_gx) + FIXED_HALF;
        gs->bev_cart.target_y = TO_FIXED(gs->tee_gy - 8) + FIXED_HALF;
        gs->bev_cart.state = BEV_STATE_DRIVING;
        gs->bev_cart.facing_angle = 192;
        gs->bev_cart.speed = 2200;
        gs->bev_cart.whistle_timer = 200 + (core_rand() % 300);
        gs->bev_cart.speech_timer = 0;
        gs->bev_cart.wait_timer = 0;
    }
}

void golf_set_mode(GolfState *gs, GameMode mode) {
    gs->mode = mode;
    if (mode == MODE_PLAY) {
        gs->aim_planted = false;
        gs->shooting_mode = false;
        set_banner(gs, "BROWSE COURSE - EDGE SCROLL OR CLICK TO AIM SHOT", 120);
    } else if (mode == MODE_BUILD) {
        gs->edit_phase = EDIT_PHASE_CHOOSING;
        gs->shooting_mode = false;
        set_banner(gs, "COURSE ARCHITECT - [L1]/[R1] SELECT ITEM, [A] CONFIRM", 120);
    }
}

void golf_set_tool(GolfState *gs, BuildTool tool) {
    if (tool < TOOL_COUNT) {
        gs->current_tool = tool;
        if (tool <= TOOL_BULLDOZE) {
            gs->build_category = BUILD_CAT_TERRAIN;
        } else if (tool == TOOL_TEE || tool == TOOL_PIN || tool == TOOL_BRIDGE ||
                   tool == TOOL_COVERED_BRIDGE || tool == TOOL_BENCH ||
                   tool == TOOL_BALL_WASHER || tool == TOOL_CART ||
                   tool == TOOL_AUTO_NEXT_HOLE) {
            gs->build_category = BUILD_CAT_COURSE;
        } else if (tool == TOOL_CLUBHOUSE || tool == TOOL_PRO_SHOP ||
                   tool == TOOL_DRIVING_RANGE || tool == TOOL_SNACK_SHACK ||
                   tool == TOOL_RESORT_HOTEL || tool == TOOL_TENNIS_COURT ||
                   tool == TOOL_MARINA || tool == TOOL_POOL_CABANA ||
                   tool == TOOL_GRANDSTAND || tool == TOOL_HELIPAD ||
                   tool == TOOL_CADDY_SHACK) {
            gs->build_category = BUILD_CAT_RESORT;
        } else if (tool == TOOL_WINDMILL || tool == TOOL_CHAPEL ||
                   tool == TOOL_GAZEBO || tool == TOOL_STONEHENGE ||
                   tool == TOOL_CHAMP_STATUE || tool == TOOL_LIGHTHOUSE ||
                   tool == TOOL_CLOCK_TOWER || tool == TOOL_TV_TOWER ||
                   tool == TOOL_HIRE_GREENSKEEPER || tool == TOOL_HIRE_MARSHAL ||
                   tool == TOOL_HIRE_BEV_CART) {
            gs->build_category = BUILD_CAT_LANDMARKS;
        } else {
            gs->build_category = BUILD_CAT_SCENERY;
        }
    }
}

void golf_set_build_category(GolfState *gs, BuildCategory cat) {
    if (cat < BUILD_CAT_COUNT) {
        gs->build_category = cat;
        if (cat == BUILD_CAT_TERRAIN) gs->current_tool = TOOL_FAIRWAY;
        else if (cat == BUILD_CAT_COURSE) gs->current_tool = TOOL_TEE;
        else if (cat == BUILD_CAT_SCENERY) gs->current_tool = TOOL_LANDSCAPE_MIX;
        else if (cat == BUILD_CAT_RESORT) gs->current_tool = TOOL_CLUBHOUSE;
        else if (cat == BUILD_CAT_LANDMARKS) gs->current_tool = TOOL_WINDMILL;
    }
}

bool golf_raise_terrain(GolfState *gs, int32_t gx, int32_t gy, int32_t brush_size) {
    int rad = (brush_size == 2) ? 1 : 0;
    bool changed = false;
    
    for (int dy = -rad; dy <= rad; ++dy) {
        for (int dx = -rad; dx <= rad; ++dx) {
            int tx = gx + dx;
            int ty = gy + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].elevation < MAX_ELEVATION_TIER) {
                    gs->grid[tx][ty].elevation++;
                    if (gs->grid[tx][ty].surface == SURF_WATER) {
                        gs->grid[tx][ty].surface = SURF_ROUGH;
                    }
                    changed = true;
                }
            }
        }
    }
    
    if (changed) {
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int tx = gx + dx;
                int ty = gy + dy;
                if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                    gs->locked_elevation[tx][ty] = gs->grid[tx][ty].elevation;
                }
            }
        }
        gs->audio_event = AUDIO_EVT_TERRAIN_SCULPT;
        gs->club_funds -= 50;
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                golf_mark_chunk_dirty(gs, gx + dx, gy + dy);
            }
        }
        golf_update_autotile_masks(gs);
        golf_recalc_course_rating(gs);
        set_banner(gs, "TERRAIN ELEVATION RAISED", 60);
    }
    return changed;
}

bool golf_lower_terrain(GolfState *gs, int32_t gx, int32_t gy, int32_t brush_size) {
    int rad = (brush_size == 2) ? 1 : 0;
    bool changed = false;
    
    for (int dy = -rad; dy <= rad; ++dy) {
        for (int dx = -rad; dx <= rad; ++dx) {
            int tx = gx + dx;
            int ty = gy + dy;
            if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                if (gs->grid[tx][ty].elevation > 0) {
                    gs->grid[tx][ty].elevation--;
                    if (gs->grid[tx][ty].elevation == 0) {
                        gs->grid[tx][ty].surface = SURF_WATER;
                        gs->grid[tx][ty].feature = FEAT_NONE;
                    }
                    changed = true;
                }
            }
        }
    }
    
    if (changed) {
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                int tx = gx + dx;
                int ty = gy + dy;
                if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                    gs->locked_elevation[tx][ty] = gs->grid[tx][ty].elevation;
                }
            }
        }
        gs->audio_event = AUDIO_EVT_TERRAIN_SCULPT;
        gs->club_funds -= 50;
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                golf_mark_chunk_dirty(gs, gx + dx, gy + dy);
            }
        }
        golf_update_autotile_masks(gs);
        golf_recalc_course_rating(gs);
        set_banner(gs, "TERRAIN ELEVATION LOWERED", 60);
    }
    return changed;
}

static uint8_t pick_harmonious_variant(const GolfState *gs, int32_t gx, int32_t gy) {
    uint32_t used = 0;
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            if (dx == 0 && dy == 0) continue;
            int nx = gx + dx, ny = gy + dy;
            if (nx >= 0 && nx < gw && ny >= 0 && ny < gh && gs->grid[nx][ny].feature != FEAT_NONE) {
                used |= (1u << (gs->grid[nx][ny].variant & 31u));
            }
        }
    }
    uint8_t start = (uint8_t)(core_rand() & 31u);
    for (uint8_t i = 0; i < 32; ++i) {
        uint8_t cand = (uint8_t)((start + i) & 31u);
        if ((used & (1u << cand)) == 0) return cand;
    }
    return start;
}

static FeatureType pick_harmonious_feature(const GolfState *gs, FeatureType base_ft) {
    uint32_t r = core_rand() % 100;
    if (base_ft == FEAT_PINE || base_ft == FEAT_OAK || base_ft == FEAT_FLOWERING || base_ft == FEAT_PALM) {
        if (gs->theme == THEME_LA_PLAYA) {
            if (r < 42) return FEAT_CACTUS;
            if (r < 72) return FEAT_JOSHUA_TREE;
            return FEAT_DESERT_PALM;
        } else if (gs->theme == THEME_VALKENVANIA) {
            if (r < 48) return FEAT_DEAD_TREE;
            return FEAT_AUTUMN_TREE;
        } else {
            if (r < 45) return base_ft;
            if (r < 68) return FEAT_PINE;
            if (r < 88) return FEAT_OAK;
            return FEAT_FLOWERING;
        }
    }
    return base_ft;
}

static void record_hole_score_if_needed(GolfState *gs) {
    if (gs->hole_count > 1 && gs->current_hole >= 0 && gs->current_hole < gs->hole_count) {
        HoleInfo *hi = &gs->holes[gs->current_hole];
        hi->strokes = gs->strokes;
        hi->completed = true;
        int32_t tot = 0;
        bool all_done = true;
        for (int32_t h = 0; h < gs->hole_count; ++h) {
            tot += gs->holes[h].strokes;
            if (!gs->holes[h].completed) all_done = false;
        }
        gs->total_strokes = tot;
        gs->course_completed = all_done;
    }
}

bool golf_build_apply_tool(GolfState *gs, int32_t gx, int32_t gy) {
    int32_t gw = active_gw(gs);
    int32_t gh = active_gh(gs);
    if (gx < 0 || gx >= gw || gy < 0 || gy >= gh) return false;
    
    int rad = (gs->brush_size == 3) ? 2 : ((gs->brush_size == 2) ? 1 : 0);
    bool modified = false;
    
    switch (gs->current_tool) {
        case TOOL_RAISE:
            return golf_raise_terrain(gs, gx, gy, gs->brush_size);
            
        case TOOL_LOWER:
            return golf_lower_terrain(gs, gx, gy, gs->brush_size);
            
        case TOOL_FAIRWAY:
        case TOOL_GREEN:
        case TOOL_SAND:
        case TOOL_ROUGH:
        case TOOL_WATER:
        case TOOL_CARTPATH:
        case TOOL_BRIDGE: {
            SurfaceType st = SURF_ROUGH;
            if (gs->current_tool == TOOL_FAIRWAY) st = SURF_FAIRWAY;
            else if (gs->current_tool == TOOL_GREEN) st = SURF_GREEN;
            else if (gs->current_tool == TOOL_SAND) st = SURF_SAND;
            else if (gs->current_tool == TOOL_WATER) st = SURF_WATER;
            else if (gs->current_tool == TOOL_CARTPATH) st = SURF_CARTPATH;
            else if (gs->current_tool == TOOL_BRIDGE) st = SURF_BRIDGE;
            
            for (int dy = -rad; dy <= rad; ++dy) {
                for (int dx = -rad; dx <= rad; ++dx) {
                    int tx = gx + dx;
                    int ty = gy + dy;
                    if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                        gs->grid[tx][ty].surface = st;
                        if (st == SURF_WATER) {
                            gs->grid[tx][ty].elevation = 0;
                            gs->grid[tx][ty].feature = FEAT_NONE;
                        } else if (gs->grid[tx][ty].elevation == 0) {
                            gs->grid[tx][ty].elevation = ELEV_LOWLAND;
                        }
                        modified = true;
                    }
                }
            }
            gs->audio_event = AUDIO_EVT_BUILD_PLACE;
            break;
        }
        
        case TOOL_BULLDOZE: {
            for (int dy = -rad; dy <= rad; ++dy) {
                for (int dx = -rad; dx <= rad; ++dx) {
                    int tx = gx + dx;
                    int ty = gy + dy;
                    if (tx >= 0 && tx < GRID_W && ty >= 0 && ty < GRID_H) {
                        if (gs->grid[tx][ty].feature == FEAT_CLUBHOUSE) {
                            golf_remove_clubhouse(gs);
                        }
                        gs->grid[tx][ty].feature = FEAT_NONE;
                        if (gs->grid[tx][ty].surface != SURF_WATER) {
                            gs->grid[tx][ty].surface = SURF_ROUGH;
                        }
                        modified = true;
                    }
                }
            }
            gs->audio_event = AUDIO_EVT_BUILD_PLACE;
            break;
        }
        
        case TOOL_TEE: {
            gs->tee_gx = gx;
            gs->tee_gy = gy;
            gs->has_tee = true;
            if (gs->hole_count >= 1 && gs->current_hole >= 0 && gs->current_hole < gs->hole_count) {
                gs->holes[gs->current_hole].tee_gx = gx;
                gs->holes[gs->current_hole].tee_gy = gy;
                gs->holes[gs->current_hole].active = true;
            }
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int tx = gx + dx;
                    int ty = gy + dy;
                    if (tx >= 0 && tx < gw && ty >= 0 && ty < gh) {
                        if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_LOWLAND;
                        gs->grid[tx][ty].surface = SURF_TEE;
                        gs->grid[tx][ty].feature = FEAT_NONE;
                    }
                }
            }
            golf_recalc_hole_stats(gs);
            if (gs->hole_count >= 1 && gs->current_hole >= 0 && gs->current_hole < gs->hole_count) {
                gs->holes[gs->current_hole].par = gs->par;
                gs->holes[gs->current_hole].yards = gs->hole_yards;
            }
            golf_reset_ball_to_tee(gs);
            gs->audio_event = AUDIO_EVT_BUILD_PLACE;
            set_banner(gs, "TEE BOX PLACED! CLICK 'PLAY HOLE (3D)' TO TEE OFF", 120);
            modified = true;
            break;
        }
        
        case TOOL_PIN: {
            gs->pin_gx = gx;
            gs->pin_gy = gy;
            gs->has_pin = true;
            if (gs->hole_count >= 1 && gs->current_hole >= 0 && gs->current_hole < gs->hole_count) {
                gs->holes[gs->current_hole].pin_gx = gx;
                gs->holes[gs->current_hole].pin_gy = gy;
                gs->holes[gs->current_hole].active = true;
            }
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    int tx = gx + dx;
                    int ty = gy + dy;
                    if (tx >= 0 && tx < gw && ty >= 0 && ty < gh) {
                        if (gs->grid[tx][ty].elevation == 0) gs->grid[tx][ty].elevation = ELEV_VALLEY;
                        gs->grid[tx][ty].surface = SURF_GREEN;
                        gs->grid[tx][ty].feature = FEAT_NONE;
                    }
                }
            }
            golf_recalc_hole_stats(gs);
            if (gs->hole_count >= 1 && gs->current_hole >= 0 && gs->current_hole < gs->hole_count) {
                gs->holes[gs->current_hole].par = gs->par;
                gs->holes[gs->current_hole].yards = gs->hole_yards;
            }
            gs->audio_event = AUDIO_EVT_BUILD_PLACE;
            modified = true;
            break;
        }

        case TOOL_HIRE_GREENSKEEPER:
            return golf_hire_staff(gs, 0);
        case TOOL_HIRE_MARSHAL:
            return golf_hire_staff(gs, 1);
        case TOOL_HIRE_BEV_CART:
            return golf_hire_staff(gs, 2);
        case TOOL_AUTO_NEXT_HOLE:
            return golf_auto_route_next_hole(gs);
        
        case TOOL_PINE:
        case TOOL_OAK:
        case TOOL_PALM:
        case TOOL_FLOWERING:
        case TOOL_BUSH:
        case TOOL_FLOWERS:
        case TOOL_ROCK:
        case TOOL_BENCH:
        case TOOL_CART:
        case TOOL_SNACK_SHACK:
        case TOOL_LIGHTHOUSE:
        case TOOL_TV_TOWER:
        case TOOL_CADDY_SHACK:
        case TOOL_FESTIVAL_TENT:
        case TOOL_JOSHUA_TREE:
        case TOOL_CACTUS:
        case TOOL_DESERT_PALM:
        case TOOL_DESERT_ROCK:
        case TOOL_DESERT_BUSH:
        case TOOL_DEAD_TREE:
        case TOOL_AUTUMN_TREE:
        case TOOL_TOMBSTONE:
        case TOOL_THORN_BUSH:
        case TOOL_PRO_SHOP:
        case TOOL_DRIVING_RANGE:
        case TOOL_RESORT_HOTEL:
        case TOOL_TENNIS_COURT:
        case TOOL_MARINA:
        case TOOL_POOL_CABANA:
        case TOOL_WINDMILL:
        case TOOL_GAZEBO:
        case TOOL_CHAMP_STATUE:
        case TOOL_CHAPEL:
        case TOOL_STONEHENGE:
        case TOOL_COVERED_BRIDGE:
        case TOOL_CLOCK_TOWER:
        case TOOL_HELIPAD:
        case TOOL_GRANDSTAND:
        case TOOL_BALL_WASHER: {
            FeatureType ft = FEAT_PINE;
            if (gs->current_tool == TOOL_OAK) ft = FEAT_OAK;
            else if (gs->current_tool == TOOL_PALM) ft = FEAT_PALM;
            else if (gs->current_tool == TOOL_FLOWERING) ft = FEAT_FLOWERING;
            else if (gs->current_tool == TOOL_BUSH) ft = FEAT_BUSH;
            else if (gs->current_tool == TOOL_FLOWERS) ft = FEAT_FLOWERS;
            else if (gs->current_tool == TOOL_ROCK) ft = FEAT_ROCK;
            else if (gs->current_tool == TOOL_BENCH) ft = FEAT_BENCH;
            else if (gs->current_tool == TOOL_CART) ft = FEAT_CART;
            else if (gs->current_tool == TOOL_SNACK_SHACK) ft = FEAT_SNACK_SHACK;
            else if (gs->current_tool == TOOL_LIGHTHOUSE) ft = FEAT_LIGHTHOUSE;
            else if (gs->current_tool == TOOL_TV_TOWER) ft = FEAT_TV_TOWER;
            else if (gs->current_tool == TOOL_CADDY_SHACK) ft = FEAT_CADDY_SHACK;
            else if (gs->current_tool == TOOL_FESTIVAL_TENT) ft = FEAT_FESTIVAL_TENT;
            else if (gs->current_tool == TOOL_JOSHUA_TREE) ft = FEAT_JOSHUA_TREE;
            else if (gs->current_tool == TOOL_CACTUS) ft = FEAT_CACTUS;
            else if (gs->current_tool == TOOL_DESERT_PALM) ft = FEAT_DESERT_PALM;
            else if (gs->current_tool == TOOL_DESERT_ROCK) ft = FEAT_DESERT_ROCK;
            else if (gs->current_tool == TOOL_DESERT_BUSH) ft = FEAT_DESERT_BUSH;
            else if (gs->current_tool == TOOL_DEAD_TREE) ft = FEAT_DEAD_TREE;
            else if (gs->current_tool == TOOL_AUTUMN_TREE) ft = FEAT_AUTUMN_TREE;
            else if (gs->current_tool == TOOL_TOMBSTONE) ft = FEAT_TOMBSTONE;
            else if (gs->current_tool == TOOL_THORN_BUSH) ft = FEAT_THORN_BUSH;
            else if (gs->current_tool == TOOL_PRO_SHOP) ft = FEAT_PRO_SHOP;
            else if (gs->current_tool == TOOL_DRIVING_RANGE) ft = FEAT_DRIVING_RANGE;
            else if (gs->current_tool == TOOL_RESORT_HOTEL) ft = FEAT_RESORT_HOTEL;
            else if (gs->current_tool == TOOL_TENNIS_COURT) ft = FEAT_TENNIS_COURT;
            else if (gs->current_tool == TOOL_MARINA) ft = FEAT_MARINA;
            else if (gs->current_tool == TOOL_POOL_CABANA) ft = FEAT_POOL_CABANA;
            else if (gs->current_tool == TOOL_WINDMILL) ft = FEAT_WINDMILL;
            else if (gs->current_tool == TOOL_GAZEBO) ft = FEAT_GAZEBO;
            else if (gs->current_tool == TOOL_CHAMP_STATUE) ft = FEAT_CHAMP_STATUE;
            else if (gs->current_tool == TOOL_CHAPEL) ft = FEAT_CHAPEL;
            else if (gs->current_tool == TOOL_STONEHENGE) ft = FEAT_STONEHENGE;
            else if (gs->current_tool == TOOL_COVERED_BRIDGE) ft = FEAT_COVERED_BRIDGE;
            else if (gs->current_tool == TOOL_CLOCK_TOWER) ft = FEAT_CLOCK_TOWER;
            else if (gs->current_tool == TOOL_HELIPAD) ft = FEAT_HELIPAD;
            else if (gs->current_tool == TOOL_GRANDSTAND) ft = FEAT_GRANDSTAND;
            else if (gs->current_tool == TOOL_BALL_WASHER) ft = FEAT_BALL_WASHER;

            bool allow_water = (ft == FEAT_MARINA || ft == FEAT_COVERED_BRIDGE);
            if ((allow_water || gs->grid[gx][gy].surface != SURF_WATER) &&
                gs->grid[gx][gy].surface != SURF_TEE && gs->grid[gx][gy].surface != SURF_GREEN) {
                if (ft == FEAT_COVERED_BRIDGE) {
                    gs->grid[gx][gy].surface = SURF_BRIDGE;
                    if (gs->grid[gx][gy].elevation == 0) gs->grid[gx][gy].elevation = ELEV_LOWLAND;
                }
                int32_t cost = golf_get_tool_cost(gs->current_tool);
                bool is_scenery_mixable = (ft == FEAT_PINE || ft == FEAT_OAK || ft == FEAT_PALM ||
                                           ft == FEAT_FLOWERING || ft == FEAT_BUSH || ft == FEAT_FLOWERS ||
                                           ft == FEAT_ROCK || ft == FEAT_JOSHUA_TREE || ft == FEAT_CACTUS ||
                                           ft == FEAT_DESERT_PALM || ft == FEAT_DESERT_ROCK || ft == FEAT_DESERT_BUSH ||
                                           ft == FEAT_DEAD_TREE || ft == FEAT_AUTUMN_TREE || ft == FEAT_TOMBSTONE ||
                                           ft == FEAT_THORN_BUSH);
                if (gs->harmonious_build && is_scenery_mixable) {
                    ft = pick_harmonious_feature(gs, ft);
                    uint8_t v32 = pick_harmonious_variant(gs, gx, gy) & 31u;
                    gs->grid[gx][gy].variant = golf_tile_pack_var_dir(v32, gs->build_dir4);
                    /* Natural ground-cover accent on an adjacent empty rough tile (~30%) */
                    if ((core_rand() % 10) < 3) {
                        int ax = gx + ((int)(core_rand() % 3) - 1);
                        int ay = gy + ((int)(core_rand() % 3) - 1);
                        if (ax >= 0 && ax < gw && ay >= 0 && ay < gh &&
                            gs->grid[ax][ay].surface == SURF_ROUGH && gs->grid[ax][ay].feature == FEAT_NONE) {
                            if (gs->theme == THEME_LA_PLAYA)
                                gs->grid[ax][ay].feature = (core_rand() & 1) ? FEAT_DESERT_BUSH : FEAT_DESERT_ROCK;
                            else if (gs->theme == THEME_VALKENVANIA)
                                gs->grid[ax][ay].feature = (core_rand() & 1) ? FEAT_THORN_BUSH : FEAT_TOMBSTONE;
                            else
                                gs->grid[ax][ay].feature = (core_rand() & 1) ? FEAT_FLOWERS : FEAT_BUSH;
                            gs->grid[ax][ay].variant = golf_tile_pack_var_dir(pick_harmonious_variant(gs, ax, ay) & 31u, (uint8_t)(core_rand() & 3u));
                        }
                    }
                } else {
                    uint8_t v32 = gs->grid[gx][gy].variant & 31u;
                    gs->grid[gx][gy].variant = golf_tile_pack_var_dir(v32, gs->build_dir4);
                }
                gs->grid[gx][gy].feature = ft;
                if (ft == FEAT_CADDY_SHACK) {
                    gs->caddy_shack_gx = gx;
                    gs->caddy_shack_gy = gy;
                    gs->has_caddy_shack = true;
                    init_caddy_shack_crew(gs);
                }
                gs->audio_event = AUDIO_EVT_CASH_REGISTER;
                gs->club_funds -= cost;
                if (gs->club_funds < 0) set_banner(gs, "SMAILS: 'OVER BUDGET! PUT IT ON MY TAB!'", 90);
                modified = true;
            }
            break;
        }

        case TOOL_LANDSCAPE_MIX: {
            for (int dy = -rad; dy <= rad; ++dy) {
                for (int dx = -rad; dx <= rad; ++dx) {
                    int tx = gx + dx, ty = gy + dy;
                    if (tx < 0 || tx >= gw || ty < 0 || ty >= gh) continue;
                    if (gs->grid[tx][ty].surface != SURF_ROUGH) continue;
                    if (rad > 0 && (core_rand() % 100) < 38) continue; /* airy organic grove spacing */
                    uint32_t r = core_rand() % 100;
                    FeatureType mft = FEAT_PINE;
                    if (gs->theme == THEME_LA_PLAYA) {
                        if (r < 28) mft = FEAT_DESERT_PALM;
                        else if (r < 52) mft = FEAT_JOSHUA_TREE;
                        else if (r < 72) mft = FEAT_CACTUS;
                        else if (r < 86) mft = FEAT_DESERT_BUSH;
                        else mft = FEAT_DESERT_ROCK;
                    } else if (gs->theme == THEME_VALKENVANIA) {
                        if (r < 34) mft = FEAT_DEAD_TREE;
                        else if (r < 62) mft = FEAT_AUTUMN_TREE;
                        else if (r < 82) mft = FEAT_THORN_BUSH;
                        else mft = FEAT_TOMBSTONE;
                    } else {
                        if (r < 28) mft = FEAT_PINE;
                        else if (r < 52) mft = FEAT_OAK;
                        else if (r < 66) mft = FEAT_FLOWERING;
                        else if (r < 80) mft = FEAT_BUSH;
                        else if (r < 92) mft = FEAT_FLOWERS;
                        else mft = FEAT_ROCK;
                    }
                    gs->grid[tx][ty].feature = mft;
                    gs->grid[tx][ty].variant = pick_harmonious_variant(gs, tx, ty);
                    gs->club_funds -= 30;
                    modified = true;
                }
            }
            if (modified) gs->audio_event = AUDIO_EVT_BUILD_PLACE;
            break;
        }

        case TOOL_FOUNTAIN: {
            if (gs->grid[gx][gy].surface != SURF_TEE && gs->grid[gx][gy].surface != SURF_GREEN) {
                gs->grid[gx][gy].surface = SURF_WATER;
                gs->grid[gx][gy].elevation = 0;
                gs->grid[gx][gy].feature = FEAT_FOUNTAIN;
                gs->audio_event = AUDIO_EVT_CASH_REGISTER;
                gs->club_funds -= golf_get_tool_cost(TOOL_FOUNTAIN);
                modified = true;
            }
            break;
        }
        
        case TOOL_CLUBHOUSE: {
            if (golf_place_clubhouse(gs, gx, gy)) {
                gs->audio_event = AUDIO_EVT_BUILD_PLACE;
                gs->club_funds -= 1500;
                modified = true;
            }
            break;
        }
        
        default:
            break;
    }
    
    if (modified) {
        int32_t gw = active_gw(gs);
        int32_t gh = active_gh(gs);
        for (int dy = -rad - 1; dy <= rad + 1; ++dy) {
            for (int dx = -rad - 1; dx <= rad + 1; ++dx) {
                int tx = gx + dx, ty = gy + dy;
                if (tx >= 0 && tx < gw && ty >= 0 && ty < gh) {
                    gs->locked_elevation[tx][ty] = gs->grid[tx][ty].elevation;
                    golf_mark_chunk_dirty(gs, tx, ty);
                }
            }
        }
        golf_update_autotile_masks(gs);
        golf_recalc_course_rating(gs);
    }
    return modified;
}

void golf_select_club(GolfState *gs, ClubType club) {
    if (club < CLUB_COUNT) {
        if (gs->has_custom_aim) {
            int32_t tgx = FROM_FIXED(gs->aim_target_x);
            int32_t tgy = FROM_FIXED(gs->aim_target_y);
            if (golf_is_high_column(gs, tgx, tgy)) {
                gs->current_club = CLUB_LW;
                set_banner(gs, "HIGH COLUMN TARGET: ONLY LOB WEDGE ALLOWED!", 60);
                return;
            }
        }
        gs->current_club = club;
        gs->has_custom_club = true;
        const ClubData *cd = golf_get_club_data(gs->current_club);
        int32_t pct = (gs->target_power_pct >= 25 && gs->target_power_pct <= 105) ? gs->target_power_pct : 100;
        int32_t p_bonus = 100;
#if !defined(GBA_BUILD)
        p_bonus = 96 + gs->skill_power * 2;
#endif
        gs->aim_distance_yds = (cd->nominal_yards * pct * p_bonus) / 10000;
        if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;
        fixed dist_tiles = FDIV(TO_FIXED(gs->aim_distance_yds), TO_FIXED(YARDS_PER_TILE));
        gs->aim_target_x = gs->ball.x + FMUL(dist_tiles, fixed_cos(gs->aim_angle));
        gs->aim_target_y = gs->ball.y + FMUL(dist_tiles, fixed_sin(gs->aim_angle));
        gs->lie_quality_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
    }
}

void golf_change_club(GolfState *gs, int delta) {
    int next = (int)gs->current_club + delta;
    if (next < 0) next = CLUB_COUNT - 1;
    if (next >= CLUB_COUNT) next = 0;
    golf_select_club(gs, (ClubType)next);
}

void golf_adjust_aim(GolfState *gs, int delta_angle) {
    gs->aim_angle = (uint8_t)(gs->aim_angle + delta_angle);
    gs->golfer.facing_angle = gs->aim_angle;
    gs->has_custom_aim = true;
    
    const ClubData *club = golf_get_club_data(gs->current_club);
    int32_t pct = (gs->target_power_pct >= 25 && gs->target_power_pct <= 105) ? gs->target_power_pct : 100;
    int32_t p_bonus = 100;
#if !defined(GBA_BUILD)
    p_bonus = 96 + gs->skill_power * 2;
#endif
    gs->aim_distance_yds = (club->nominal_yards * pct * p_bonus) / 10000;
    if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;
    fixed dist_tiles = FDIV(TO_FIXED(gs->aim_distance_yds), TO_FIXED(YARDS_PER_TILE));
    gs->aim_target_x = gs->ball.x + FMUL(dist_tiles, fixed_cos(gs->aim_angle));
    gs->aim_target_y = gs->ball.y + FMUL(dist_tiles, fixed_sin(gs->aim_angle));
}

void golf_set_target_power_pct(GolfState *gs, int32_t pct) {
    if (!gs) return;
    const ClubData *club = golf_get_club_data(gs->current_club);
    int32_t min_pct = (club && club->is_putter) ? 3 : 20;
    int32_t max_pct = (club && club->is_putter) ? 140 : 125;
    if (pct < min_pct) pct = min_pct;
    if (pct > max_pct) pct = max_pct;
    gs->target_power_pct = pct;
    int32_t p_bonus = 100;
#if !defined(GBA_BUILD)
    p_bonus = 96 + gs->skill_power * 2;
#endif
    /* Preserve exact sub-degree aim vector direction while scaling target distance */
    fixed adx = gs->aim_target_x - gs->ball.x;
    fixed ady = gs->aim_target_y - gs->ball.y;
    fixed cur_d = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
    fixed new_tiles = FDIV(TO_FIXED(club->nominal_yards) * pct / 100, TO_FIXED(YARDS_PER_TILE));
    if (!club->is_putter) new_tiles = (new_tiles * p_bonus) / 100;
    if (new_tiles < (FIXED_ONE / 12)) new_tiles = FIXED_ONE / 12;
    gs->aim_distance_yds = FROM_FIXED_ROUND(FMUL(new_tiles, TO_FIXED(YARDS_PER_TILE)));
    if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;
    if (cur_d > 512) {
        gs->aim_target_x = gs->ball.x + FMUL(FDIV(adx, cur_d), new_tiles);
        gs->aim_target_y = gs->ball.y + FMUL(FDIV(ady, cur_d), new_tiles);
    } else {
        gs->aim_target_x = gs->ball.x + FMUL(new_tiles, fixed_cos(gs->aim_angle));
        gs->aim_target_y = gs->ball.y + FMUL(new_tiles, fixed_sin(gs->aim_angle));
    }
    gs->has_custom_aim = true;
}

void golf_nudge_aim_fine(GolfState *gs, int32_t dir, bool fine) {
    if (!gs || dir == 0) return;
    fixed dx = gs->aim_target_x - gs->ball.x;
    fixed dy = gs->aim_target_y - gs->ball.y;
    fixed d = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
    if (d < 1024) {
        golf_adjust_aim(gs, dir * 2);
        return;
    }
    /* Right-hand perpendicular vector in world space: (-dy/d, +dx/d) */
    fixed rx = -FDIV(dy, d);
    fixed ry =  FDIV(dx, d);
    bool is_putt = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);
    /* Sub-inch putting precision (~1.5 in fine / ~3 in normal) vs smooth angular step on full shots */
    fixed step = is_putt ? (fine ? 380 : 780) : (d / (fine ? 48 : 24));
    if (step < 320) step = 320;
    fixed nx = dx + rx * (dir > 0 ? 1 : -1) * step / FIXED_ONE * FIXED_ONE;
    fixed ny = dy + ry * (dir > 0 ? 1 : -1) * step / FIXED_ONE * FIXED_ONE;
    nx = dx + FMUL(rx, step) * (dir > 0 ? 1 : -1);
    ny = dy + FMUL(ry, step) * (dir > 0 ? 1 : -1);
    /* Preserve exact aim distance d along rotated vector */
    fixed nd = fixed_sqrt(FMUL(nx, nx) + FMUL(ny, ny));
    if (nd > 512) {
        gs->aim_target_x = gs->ball.x + FMUL(FDIV(nx, nd), d);
        gs->aim_target_y = gs->ball.y + FMUL(FDIV(ny, nd), d);
    }
    gs->aim_angle = fixed_atan2(gs->aim_target_y - gs->ball.y, gs->aim_target_x - gs->ball.x);
    gs->golfer.facing_angle = gs->aim_angle;
    gs->has_custom_aim = true;
}

void golf_set_shot_spin(GolfState *gs, int32_t spin) {
    if (!gs) return;
    if (spin < -2) spin = -2;
    if (spin > 2) spin = 2;
    gs->shot_spin = spin;
}

void golf_enter_overview_place_shot(GolfState *gs) {
    if (!gs) return;
    if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(gs);
    }
    gs->mode = MODE_PLAY;
    gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    gs->shooting_mode = true;
    gs->aim_planted = false;
    gs->overview_shot_plant_timer = 0;
    gs->has_pending_shot = false;
    gs->swing_windup_ticks = 0;
    gs->swing.state = SWING_STATE_READY;
    set_banner(gs, "PLACE YOUR SHOT: CLICK TARGET ON COURSE TO SWITCH TO 3D GOLFER VIEW", 180);
}

void golf_plant_overview_shot_and_enter_3d(GolfState *gs, fixed target_fx, fixed target_fy) {
    if (!gs) return;
    if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(gs);
    }
    gs->has_custom_club = false;
    golf_set_aim_target(gs, target_fx, target_fy);
    gs->mode = MODE_PLAY;
    gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    gs->shooting_mode = true;
    gs->aim_planted = true;
    gs->overview_shot_plant_timer = 15; /* Linger ~0.25s on planted flag, then switch cleanly to 3D behind golfer! */
    gs->audio_event = AUDIO_EVT_BUILD_PLACE;
    set_banner(gs, "SHOT TARGET LOCKED - SWITCHING TO 3D GOLFER VIEW...", 45);
}

void golf_enter_links_3d_play(GolfState *gs) {
    if (!gs) return;
    if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(gs);
    }
    gs->mode = MODE_PLAY;
    gs->play_cam_mode = PLAY_CAM_LINKS_3D;
    gs->shooting_mode = true;
    gs->aim_planted = true;
    gs->overview_shot_plant_timer = 0;
    gs->post_shot_settle_ticks = 0;
    gs->putt_reverse_cam = false;
    gs->golfer.x = gs->ball.x;
    gs->golfer.y = gs->ball.y;
    gs->golfer.current_z = gs->ball.ground_z;
    gs->golfer.state = GOLFER_STATE_READY;
    gs->lie_quality_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
    if (gs->ball.current_surf == SURF_GREEN && !gs->has_custom_club) {
        gs->current_club = CLUB_PT;
    }
    const ClubData *cd = golf_get_club_data(gs->current_club);
    fixed adx = gs->aim_target_x - gs->ball.x;
    fixed ady = gs->aim_target_y - gs->ball.y;
    fixed dist_t = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
    fixed exact_yds_fx = FMUL(dist_t, TO_FIXED(YARDS_PER_TILE));
    if (cd && cd->nominal_yards > 0 && exact_yds_fx > 0) {
        int32_t min_pct = cd->is_putter ? 3 : 20;
        int32_t max_pct = cd->is_putter ? 140 : 125;
        int32_t pct = FROM_FIXED_ROUND((exact_yds_fx * 100) / cd->nominal_yards);
        if (pct < min_pct) pct = min_pct;
        if (pct > max_pct) pct = max_pct;
        gs->target_power_pct = pct;
    } else {
        gs->target_power_pct = 100;
    }
    set_banner(gs, (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN)
               ? "LINKS 3D PUTTING - READ GREEN BREAK, SET WEIGHT & STROKE!"
               : "3D BEHIND GOLFER - FINE-TUNE AIM/POWER OR SWING! [TAB: OVERHEAD AIM]", 110);
}

void golf_exit_to_overview_place_tee(GolfState *gs) {
    if (!gs) return;
    gs->play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    gs->shooting_mode = false;
    gs->aim_planted = false;
    gs->swing.state = SWING_STATE_READY;
    gs->mode = MODE_BUILD;
    gs->build_category = BUILD_CAT_COURSE;
    gs->current_tool = TOOL_TEE;
    gs->brush_size = 1;
    gs->audio_event = AUDIO_EVT_UI_CLICK;
    set_banner(gs, "OVERVIEW MODE: CLICK TO PLACE TEE  |  CLICK '3D PLAY' TO TEE OFF", 180);
}

void golf_set_aim_target(GolfState *gs, fixed target_fx, fixed target_fy) {
    gs->aim_target_x = target_fx;
    gs->aim_target_y = target_fy;
    gs->has_custom_aim = true;
    
    fixed dx = target_fx - gs->ball.x;
    fixed dy = target_fy - gs->ball.y;
    gs->aim_angle = fixed_atan2(dy, dx);
    gs->golfer.facing_angle = gs->aim_angle;
    
    fixed dist_tiles = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
    gs->aim_distance_yds = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
    if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;
    
    int32_t tgx = FROM_FIXED(target_fx);
    int32_t tgy = FROM_FIXED(target_fy);
    if (golf_is_high_column(gs, tgx, tgy)) {
        gs->current_club = CLUB_LW;
        set_banner(gs, "LOB WEDGE SELECTED - HIGH COLUMN TARGET!", 90);
    } else if (!gs->has_custom_club) {
        /* Auto-select optimal club unless player manually picked one */
        gs->current_club = recommend_club_for_distance(gs->aim_distance_yds, gs->ball.current_surf);
    }
    const ClubData *cd_aim = golf_get_club_data(gs->current_club);
    if (cd_aim && cd_aim->nominal_yards > 0) {
        int32_t min_pct = cd_aim->is_putter ? 3 : 20;
        int32_t max_pct = cd_aim->is_putter ? 140 : 125;
        fixed exact_yds_fx = FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE));
        int32_t pct = FROM_FIXED_ROUND((exact_yds_fx * 100) / cd_aim->nominal_yards);
        if (pct < min_pct) pct = min_pct;
        if (pct > max_pct) pct = max_pct;
        gs->target_power_pct = pct;
    }
    gs->lie_quality_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
}

static void launch_player_shot(GolfState *gs, fixed pwr, fixed acc) {
    const ClubData *club = golf_get_club_data(gs->current_club);
    gs->strokes++;
    gs->prev_ball_gx = FROM_FIXED(gs->ball.x);
    gs->prev_ball_gy = FROM_FIXED(gs->ball.y);
    gs->shot_origin_gx = gs->prev_ball_gx;
    gs->shot_origin_gy = gs->prev_ball_gy;
    gs->ball_trail_len = 0;
    gs->post_impact_ticks = 0;
    gs->post_shot_settle_ticks = 0;

    if (club->is_putter) {
        gs->audio_event = AUDIO_EVT_SWING_PUTTER;
    } else if (gs->current_club == CLUB_DRV || gs->current_club == CLUB_1W) {
        gs->audio_event = AUDIO_EVT_SWING_DRIVER;
    } else if (gs->current_club >= CLUB_PW && gs->current_club <= CLUB_LW) {
        gs->audio_event = AUDIO_EVT_SWING_WEDGE;
    } else {
        gs->audio_event = AUDIO_EVT_SWING_IRON;
    }

    if (gs->ball.current_surf == SURF_ROUGH) {
        pwr = FMUL(pwr, 52428); /* 80% from rough */
    } else if (gs->ball.current_surf == SURF_SAND) {
        pwr = FMUL(pwr, 36044); /* 55% from sand */
    }

    fixed dist_scale = FIXED_ONE;
    fixed root_scale = FIXED_ONE;
    if (club->nominal_yards > 0 && gs->aim_distance_yds > 0) {
        if (gs->aim_distance_yds < club->nominal_yards) {
            dist_scale = FDIV(TO_FIXED(gs->aim_distance_yds), TO_FIXED(club->nominal_yards));
            if (dist_scale < TO_FIXED(1) / 5) dist_scale = TO_FIXED(1) / 5;
            root_scale = fixed_sqrt(dist_scale);
        }
    }

#if !defined(GBA_BUILD)
    /* Apply SimGolf Player Skill bonuses + Shot Spin */
    pwr = (pwr * (96 + gs->skill_power * 2)) / 100;
    int32_t eff_sweet = gs->swing.sweetspot_width + gs->skill_accuracy * 260;
#else
    int32_t eff_sweet = gs->swing.sweetspot_width;
#endif
    int32_t angle_dev = 0;
    if (FABS(acc) > eff_sweet) {
        fixed dev = (acc > 0) ? (acc - eff_sweet) : (acc + eff_sweet);
        angle_dev = FROM_FIXED(FMUL(dev, TO_FIXED(10)));
    }
    uint8_t final_angle = (uint8_t)(gs->aim_angle + angle_dev);
    gs->ball.spin_rate = TO_FIXED(gs->shot_spin);

    if (club->is_putter) {
        /* Exact sub-inch Links 2003 16.16 putting vector & geometric roll calibration! */
        fixed adx = gs->aim_target_x - gs->ball.x;
        fixed ady = gs->aim_target_y - gs->ball.y;
        fixed aim_dist_fx = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
        if (aim_dist_fx < (FIXED_ONE / 16)) aim_dist_fx = FIXED_ONE / 16;
        if (aim_dist_fx > TO_FIXED(5)) aim_dist_fx = TO_FIXED(5);

        /* Calibrated to SURF_GREEN fric=63500 & STOP_SPEED_THRESHOLD=800 so pwr=1.0 rolls exact aim_dist_fx */
        fixed base_v0 = FMUL(aim_dist_fx, 2105) + 825;
        fixed roll_speed = FMUL(base_v0, pwr);
        if (roll_speed < 920) roll_speed = 920;

        fixed ux = FDIV(adx, aim_dist_fx);
        fixed uy = FDIV(ady, aim_dist_fx);
        if (angle_dev != 0) {
            /* Subtle lateral deflection when missing putter sweetspot */
            fixed lat = (angle_dev * 1150); /* ~1 deg per unit */
            fixed nx = ux - FMUL(uy, lat);
            fixed ny = uy + FMUL(ux, lat);
            fixed nl = fixed_sqrt(FMUL(nx, nx) + FMUL(ny, ny));
            if (nl > 1024) { ux = FDIV(nx, nl); uy = FDIV(ny, nl); }
        }
        gs->ball.vx = FMUL(roll_speed, ux);
        gs->ball.vy = FMUL(roll_speed, uy);
        gs->ball.vz = 0;
        gs->ball.state = BALL_ROLLING;
    } else {
        fixed horiz_spd = FMUL(FMUL(club->launch_speed_h, pwr), root_scale);
        fixed vert_spd  = FMUL(FMUL(club->launch_speed_v, pwr), root_scale);

        /* Apply SimGolf Shot-Shaping modifiers */
        if (gs->shot_shape == SHOT_HIGH_LOB) {
            vert_spd = (vert_spd * 132) / 100;
            horiz_spd = (horiz_spd * 86) / 100;
        } else if (gs->shot_shape == SHOT_LOW_PUNCH) {
            vert_spd = (vert_spd * 58) / 100;
            horiz_spd = (horiz_spd * 108) / 100;
        } else if (gs->shot_shape == SHOT_DRAW) {
            final_angle = (uint8_t)(final_angle + 8); /* Start slightly right to bend back left */
        } else if (gs->shot_shape == SHOT_FADE) {
            final_angle = (uint8_t)(final_angle - 8); /* Start slightly left to bend back right */
        }

        gs->ball.vx = FMUL(horiz_spd, fixed_cos(final_angle));
        gs->ball.vy = FMUL(horiz_spd, fixed_sin(final_angle));
        gs->ball.vz = vert_spd;
        gs->ball.state = BALL_IN_FLIGHT;
        gs->ball.air_ticks = 0;
        gs->ball.bounce_count = 0;
        gs->ball_trail_x[0] = gs->ball.x;
        gs->ball_trail_y[0] = gs->ball.y;
        gs->ball_trail_z[0] = gs->ball.z;
        gs->ball_trail_len = 1;
    }
}

void golf_execute_shot(GolfState *gs) {
    if (gs->mode != MODE_PLAY) return;
    if (gs->golfer.state == GOLFER_STATE_WALKING || gs->golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(gs);
        return;
    }
    if (gs->golfer.state == GOLFER_STATE_DRINKING) return;
    if (gs->ball.state != BALL_IDLE || gs->has_pending_shot) return;

    bool in_3d = (gs->play_cam_mode == PLAY_CAM_LINKS_3D || gs->play_cam_mode == PLAY_CAM_SCOUT_3D);
    if (in_3d) {
        /* Play full stationary Links 2003 backswing -> downswing -> impact animation before ball leaves tee! */
        gs->play_cam_mode = PLAY_CAM_LINKS_3D;
        gs->golfer.state = GOLFER_STATE_SWINGING;
        gs->swing.state = SWING_STATE_RESOLVED;
        gs->has_pending_shot = true;
        gs->pending_shot_pwr = FIXED_ONE;
        gs->pending_shot_acc = 0;
        gs->swing_windup_total = (gs->current_club == CLUB_PT) ? 18 : 26;
        gs->swing_windup_ticks = gs->swing_windup_total;
        return;
    }

    gs->golfer.state = GOLFER_STATE_WATCHING;
    gs->swing.state = SWING_STATE_RESOLVED;
    launch_player_shot(gs, FIXED_ONE, 0);
    set_banner(gs, "BALL STRUCK! BE THE BALL!", 90);
}

void golf_swing_click(GolfState *gs) {
    if (gs->mode != MODE_PLAY) return;
    
    /* If golfer is currently walking to the ball, click/space immediately arrives */
    if (gs->golfer.state == GOLFER_STATE_WALKING) {
        golf_golfer_arrive_at_ball(gs);
        return;
    }
    
    if (gs->ball.state != BALL_IDLE) return;
    
    switch (gs->swing.state) {
        case SWING_STATE_READY: {
            /* Calibrate swing difficulty by golfer Attitude */
            GolferAttitude att = golf_get_attitude(gs);
            if (att == ATTITUDE_IN_THE_ZONE) {
                gs->swing.sweetspot_width = 4100;
                gs->swing.cursor_speed = 760;
            } else if (att == ATTITUDE_HAPPY) {
                gs->swing.sweetspot_width = 3600;
                gs->swing.cursor_speed = 810;
            } else if (att == ATTITUDE_CALM) {
                gs->swing.sweetspot_width = 3200;
                gs->swing.cursor_speed = 850;
            } else if (att == ATTITUDE_NERVOUS) {
                gs->swing.sweetspot_width = 2700;
                gs->swing.cursor_speed = 920;
            } else {
                gs->swing.sweetspot_width = 2300;
                gs->swing.cursor_speed = 1000;
            }
            /* Press 1: Start power gauge oscillation toward 100% */
            gs->swing.state = SWING_STATE_POWER;
            gs->swing.cursor_pos = 0;
            gs->swing.moving_up = true;
            gs->golfer.state = GOLFER_STATE_SWINGING;
            break;
        }
            
        case SWING_STATE_POWER:
            /* Press 2: Lock shot power and reverse toward sweetspot */
            gs->swing.locked_power = gs->swing.cursor_pos;
            if (gs->swing.locked_power < TO_FIXED(1) / 10) {
                gs->swing.locked_power = TO_FIXED(1) / 10;
            }
            gs->swing.state = SWING_STATE_ACCURACY;
            gs->swing.moving_up = false;
            break;
            
        case SWING_STATE_ACCURACY: {
            /* Press 2 (if auto-bounced at 100%) or Press 3: Lock accuracy & strike ball */
            gs->swing.locked_accuracy = gs->swing.cursor_pos - gs->swing.sweetspot_center;
            gs->swing.state = SWING_STATE_RESOLVED;
            gs->aim_planted = false;

            if (FABS(gs->swing.locked_accuracy) <= gs->swing.sweetspot_width) {
                set_banner(gs, "CRACK! SWEET SPOT! 'BE THE BALL!'", 90);
                adjust_golfer_mood(gs, 6, (core_rand() % 2 == 0) ? "Be the ball!" : "Clean and shiny!");
            } else if (gs->swing.locked_accuracy < 0) {
                set_banner(gs, "HOOK / DRAW!", 90);
                adjust_golfer_mood(gs, -2, "Whoa, hook city!");
            } else {
                set_banner(gs, "SLICE / FADE!", 90);
                adjust_golfer_mood(gs, -2, "Fore right!!");
            }

            if (gs->play_cam_mode == PLAY_CAM_LINKS_3D || gs->play_cam_mode == PLAY_CAM_SCOUT_3D) {
                gs->play_cam_mode = PLAY_CAM_LINKS_3D;
                gs->golfer.state = GOLFER_STATE_SWINGING;
                gs->has_pending_shot = true;
                gs->pending_shot_pwr = gs->swing.locked_power;
                gs->pending_shot_acc = gs->swing.locked_accuracy;
                gs->swing_windup_total = (gs->current_club == CLUB_PT) ? 6 : 8;
                gs->swing_windup_ticks = gs->swing_windup_total;
            } else {
                gs->golfer.state = GOLFER_STATE_WATCHING;
                launch_player_shot(gs, gs->swing.locked_power, gs->swing.locked_accuracy);
            }
            break;
        }
            
        case SWING_STATE_RESOLVED:
            break;
    }
}

/* Check ball collision with active gopher or gopher holes */
static bool check_gopher_collision(GolfState *gs) {
    if (gs->mode != MODE_PLAY) return false;
    
    int hit_gx = -1;
    int hit_gy = -1;
    bool direct_gopher_hit = false;
    
    /* 1. Direct hit on visible Gopher */
    if (gs->gopher.visible) {
        fixed dx = gs->ball.x - gs->gopher.x;
        fixed dy = gs->ball.y - gs->gopher.y;
        fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
        if (dist < TO_FIXED(1) * 75 / 100) {
            hit_gx = gs->gopher.gx;
            hit_gy = gs->gopher.gy;
            direct_gopher_hit = true;
        }
    }
    
    /* 2. Ball rolling or landing into any active Gopher Hole */
    if (hit_gx == -1) {
        for (int i = 0; i < gs->gopher.hole_count; ++i) {
            if (!gs->gopher.holes[i].active) continue;
            fixed hx = TO_FIXED(gs->gopher.holes[i].gx) + FIXED_HALF;
            fixed hy = TO_FIXED(gs->gopher.holes[i].gy) + FIXED_HALF;
            fixed dx = gs->ball.x - hx;
            fixed dy = gs->ball.y - hy;
            fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
            if (dist < TO_FIXED(1) * 60 / 100) {
                hit_gx = gs->gopher.holes[i].gx;
                hit_gy = gs->gopher.holes[i].gy;
                break;
            }
        }
    }
    
    if (hit_gx != -1) {
        /* Ball vanishes into subterranean gopher burrow! */
        gs->ball.vx = 0;
        gs->ball.vy = 0;
        gs->ball.vz = 0;
        gs->audio_event = direct_gopher_hit ? AUDIO_EVT_GOPHER_CHUCKLE : AUDIO_EVT_GOPHER_GULP;
        
        /* Gopher pops up right at this burrow to dance and taunt! */
        gs->gopher.gx = hit_gx;
        gs->gopher.gy = hit_gy;
        gs->gopher.x = TO_FIXED(hit_gx) + FIXED_HALF;
        gs->gopher.y = TO_FIXED(hit_gy) + FIXED_HALF;
        gs->gopher.current_z = golf_get_ground_z_fixed(gs, gs->gopher.x, gs->gopher.y);
        gs->gopher.state = GOPHER_STATE_TAUNTING;
        gs->gopher.visible = true;
        gs->gopher.timer = 0;
        gs->gopher_encounter_count++;
        
        /* Drop ball at lip of burrow on safe ground */
        gs->ball.x = TO_FIXED(hit_gx) + FIXED_HALF + 24000;
        gs->ball.y = TO_FIXED(hit_gy) + FIXED_HALF + 24000;
        gs->ball.ground_z = golf_get_ground_z_fixed(gs, gs->ball.x, gs->ball.y);
        gs->ball.z = gs->ball.ground_z;
        gs->ball.state = BALL_IDLE;
        gs->ball.current_surf = SURF_ROUGH;
        
        if (direct_gopher_hit) {
            set_banner(gs, "DIRECT HIT ON GOPHER! Ball vanished down burrow lol", 220);
        } else {
            set_banner(gs, "GOPHER HOLE! Ball swallowed! Free relief at burrow lip lol", 220);
        }
        
        /* Golfer walks to drop location */
        fixed gdx = gs->ball.x - gs->golfer.x;
        fixed gdy = gs->ball.y - gs->golfer.y;
        fixed gdist = fixed_sqrt(FMUL(gdx, gdx) + FMUL(gdy, gdy));
        if (gdist > TO_FIXED(1) / 2) {
            gs->golfer.state = GOLFER_STATE_WALKING;
            gs->golfer.target_x = gs->ball.x;
            gs->golfer.target_y = gs->ball.y;
            gs->golfer.facing_angle = fixed_atan2(gdy, gdx);
            gs->golfer.walk_ticks = 0;
            gs->golfer.step_timer = 0;
            gs->caddy.state = CADDY_STATE_FOLLOWING;
        } else {
            golf_golfer_arrive_at_ball(gs);
        }
        
        gs->swing.state = SWING_STATE_READY;
        gs->swing.cursor_pos = gs->swing.sweetspot_center;
        
        if (gs->has_pin) {
            gs->aim_target_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
            gs->aim_target_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;
            fixed adx = gs->aim_target_x - gs->ball.x;
            fixed ady = gs->aim_target_y - gs->ball.y;
            gs->aim_angle = fixed_atan2(ady, adx);
            fixed dist_tiles = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
            gs->aim_distance_yds = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
            gs->has_custom_aim = false;
        }
        return true;
    }
    return false;
}

/* Update living AI Rival Golfers & Tournament Leaderboard (SimGolf simulation loop) */
static void update_rivals(GolfState *gs) {
    if (gs->mode != MODE_PLAY || gs->sim_speed <= 0 || !gs->has_pin || !gs->has_tee) return;

    int32_t steps = (gs->sim_speed >= 2) ? 2 : 1;
    bool multi = (gs->hole_count > 1);

    for (int step = 0; step < steps; ++step) {
        for (int i = 0; i < MAX_RIVALS; ++i) {
            RivalGolfer *rv = &gs->rivals[i];
            if (!rv->on_course) continue;
            if (rv->speech_timer > 0) rv->speech_timer--;

            int h_cur = (multi && rv->hole_idx >= 0 && rv->hole_idx < gs->hole_count && gs->holes[rv->hole_idx].active)
                        ? rv->hole_idx : 0;
            int32_t h_tx = multi ? gs->holes[h_cur].tee_gx : gs->tee_gx;
            int32_t h_ty = multi ? gs->holes[h_cur].tee_gy : gs->tee_gy;
            int32_t h_px = multi ? gs->holes[h_cur].pin_gx : gs->pin_gx;
            int32_t h_py = multi ? gs->holes[h_cur].pin_gy : gs->pin_gy;
            int32_t h_par = multi ? gs->holes[h_cur].par : gs->par;
            fixed pin_x = TO_FIXED(h_px) + FIXED_HALF;
            fixed pin_y = TO_FIXED(h_py) + FIXED_HALF;

            switch (rv->state) {
                case RIVAL_STATE_WAITING:
                    if (rv->wait_timer > 0) {
                        rv->wait_timer--;
                    } else {
                        if (multi) {
                            /* Advance doubles (0+1, 2+3) and single (4) to next open hole, keeping 1st Tee clear! */
                            int next_h;
                            if ((i == 1 || i == 3) && gs->rivals[i - 1].on_course) {
                                next_h = gs->rivals[i - 1].hole_idx;
                            } else {
                                next_h = (h_cur + 1) % gs->hole_count;
                                if (next_h == gs->current_hole && gs->hole_count > 2) {
                                    next_h = (next_h + 1) % gs->hole_count;
                                }
                            }
                            rv->hole_idx = next_h;
                            h_tx = gs->holes[next_h].tee_gx;
                            h_ty = gs->holes[next_h].tee_gy;
                            rv->strokes = 0;
                            rv->ball_x = TO_FIXED(h_tx) + FIXED_HALF + rv->partner_ox;
                            rv->ball_y = TO_FIXED(h_ty) + FIXED_HALF + rv->partner_oy;
                        } else {
                            /* 1-Hole: start partway down the fairway (~38% to pin) so 1st Tee never gets crowded! */
                            int bx = h_tx + ((h_px - h_tx) * 38) / 100;
                            int by = h_ty + ((h_py - h_ty) * 38) / 100;
                            rv->strokes = 1;
                            rv->ball_x = TO_FIXED(bx) + FIXED_HALF + rv->partner_ox;
                            rv->ball_y = TO_FIXED(by) + FIXED_HALF + rv->partner_oy;
                        }
                        rv->ball_ground_z = golf_get_ground_z_fixed(gs, rv->ball_x, rv->ball_y);
                        rv->ball_z = rv->ball_ground_z;
                        rv->x = rv->ball_x;
                        rv->y = rv->ball_y;
                        rv->current_z = rv->ball_ground_z;
                        rv->ball_in_flight = false;
                        rv->trail_len = 0;
                        rv->state = RIVAL_STATE_AIMING;
                        rv->wait_timer = 55 + ((i & 1) ? 45 : 0);
                    }
                    break;

                case RIVAL_STATE_AIMING:
                    if (rv->wait_timer > 0) {
                        rv->wait_timer--;
                    } else {
                        /* Aim toward pin with skill-based slight dispersion */
                        fixed dx = pin_x - rv->ball_x;
                        fixed dy = pin_y - rv->ball_y;
                        fixed dist_tiles = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                        int32_t rem_yds = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));

                        uint8_t base_ang = fixed_atan2(dy, dx);
                        int32_t err_range = (12 - rv->skill) * 2;
                        int32_t ang_err = (int32_t)(core_rand() % (err_range * 2 + 1)) - err_range;
                        uint8_t shot_ang = (uint8_t)(base_ang + ang_err);
                        rv->facing_angle = shot_ang;

                        rv->strokes++;
                        rv->trail_len = 0;
                        rv->trail_x[0] = rv->ball_x;
                        rv->trail_y[0] = rv->ball_y;
                        rv->trail_z[0] = rv->ball_z;
                        rv->trail_len = 1;

                        fixed target_tiles = dist_tiles;
                        if (rem_yds > 220) {
                            target_tiles = FDIV(TO_FIXED(185 + (int32_t)(core_rand() % 35)), TO_FIXED(YARDS_PER_TILE));
                        }
                        /* Solve simple ballistic arc (~36..58 ticks air time) */
                        int32_t air_ticks = (rem_yds < 25) ? 18 : ((rem_yds < 90) ? 32 : 48);
                        rv->ball_vx = target_tiles / air_ticks;
                        rv->ball_vx = FMUL(rv->ball_vx, fixed_cos(shot_ang));
                        rv->ball_vy = FMUL(target_tiles / air_ticks, fixed_sin(shot_ang));
                        rv->ball_vz = (air_ticks * GRAVITY_FIXED) / 2;
                        rv->ball_in_flight = true;
                        rv->state = RIVAL_STATE_WATCHING;
                        rv->wait_timer = 0;
                    }
                    break;

                case RIVAL_STATE_WATCHING:
                    if (rv->ball_in_flight) {
                        rv->wait_timer++;
                        rv->ball_vz -= GRAVITY_FIXED;
                        rv->ball_x += rv->ball_vx;
                        rv->ball_y += rv->ball_vy;
                        rv->ball_z += rv->ball_vz;

                        if ((rv->wait_timer % 4) == 0 && rv->trail_len < RIVAL_TRAIL_LEN) {
                            rv->trail_x[rv->trail_len] = rv->ball_x;
                            rv->trail_y[rv->trail_len] = rv->ball_y;
                            rv->trail_z[rv->trail_len] = rv->ball_z;
                            rv->trail_len++;
                        }

                        if (rv->ball_x < TO_FIXED(1)) rv->ball_x = TO_FIXED(1);
                        if (rv->ball_x >= TO_FIXED(GRID_W - 1)) rv->ball_x = TO_FIXED(GRID_W - 2);
                        if (rv->ball_y < TO_FIXED(1)) rv->ball_y = TO_FIXED(1);
                        if (rv->ball_y >= TO_FIXED(GRID_H - 1)) rv->ball_y = TO_FIXED(GRID_H - 2);

                        fixed gz = golf_get_ground_z_fixed(gs, rv->ball_x, rv->ball_y);
                        rv->ball_ground_z = gz;

                        if (rv->ball_z <= gz) {
                            rv->ball_z = gz;
                            rv->ball_in_flight = false;
                            SurfaceType surf = golf_get_surface_at(gs, rv->ball_x, rv->ball_y);
                            if (surf == SURF_WATER) {
                                /* Drop near safe fairway edge */
                                rv->strokes++;
                                rv->ball_x = TO_FIXED((FROM_FIXED(rv->ball_x) + gs->pin_gx) / 2) + FIXED_HALF;
                                rv->ball_y = TO_FIXED((FROM_FIXED(rv->ball_y) + gs->pin_gy) / 2) + FIXED_HALF;
                                rv->ball_ground_z = golf_get_ground_z_fixed(gs, rv->ball_x, rv->ball_y);
                                rv->ball_z = rv->ball_ground_z;
                                rv->mood -= 10;
                                if (rv->mood < 15) rv->mood = 15;
                                strncpy(rv->speech_text, (i == 1) ? "I see a ton of water!" : "Gambling is illegal at Bushwood!", sizeof(rv->speech_text) - 1);
                                rv->speech_timer = 140;
                            } else if (surf == SURF_SAND) {
                                rv->mood -= 5;
                                if (rv->mood < 15) rv->mood = 15;
                                strncpy(rv->speech_text, "Trap city! Ugh!", sizeof(rv->speech_text) - 1);
                                rv->speech_timer = 110;
                            } else {
                                rv->mood += 3;
                                if (rv->mood > 99) rv->mood = 99;
                            }

                            /* Check if close to pin to hole out or walk */
                            fixed pdx = pin_x - rv->ball_x;
                            fixed pdy = pin_y - rv->ball_y;
                            fixed pdist = fixed_sqrt(FMUL(pdx, pdx) + FMUL(pdy, pdy));
                            if (pdist < TO_FIXED(2) && rv->strokes >= 2) {
                                /* Hole out cleanly */
                                rv->total_rel_par += (rv->strokes - h_par);
                                rv->holes_finished++;
                                rv->state = RIVAL_STATE_FINISHED;
                                rv->wait_timer = multi ? (90 + ((i & 1) ? 30 : 0)) : (360 + (core_rand() % 180));
                                /* Pay green fees to club treasury */
                                int32_t fee = 65 + (gs->happiness_rating / 2);
                                gs->club_funds += fee;
                                if (gs->audio_event == AUDIO_EVT_NONE) gs->audio_event = AUDIO_EVT_CASH_REGISTER;
                                if (rv->strokes <= h_par) {
                                    rv->mood += 8;
                                    if (rv->mood > 99) rv->mood = 99;
                                    strncpy(rv->speech_text, (i == 0) ? "Nice hole! Thanks!" : "Top notch course!", sizeof(rv->speech_text) - 1);
                                } else {
                                    strncpy(rv->speech_text, "Well? We're waiting!", sizeof(rv->speech_text) - 1);
                                }
                                rv->speech_timer = 150;
                            } else {
                                rv->state = RIVAL_STATE_WALKING;
                                rv->target_x = rv->ball_x + rv->partner_ox / 3;
                                rv->target_y = rv->ball_y + rv->partner_oy / 3;
                            }
                        }
                    }
                    break;

                case RIVAL_STATE_WALKING: {
                    fixed dx = rv->target_x - rv->x;
                    fixed dy = rv->target_y - rv->y;
                    fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                    fixed spd = 4600;
                    if (dist <= spd) {
                        rv->x = rv->target_x;
                        rv->y = rv->target_y;
                        rv->current_z = golf_get_ground_z_fixed(gs, rv->x, rv->y);
                        rv->state = RIVAL_STATE_AIMING;
                        rv->wait_timer = 40 + (core_rand() % 60);

                        /* Check nearby Snack Shack / Fountains for delight & snack revenue! */
                        int rgx = FROM_FIXED(rv->x), rgy = FROM_FIXED(rv->y);
                        for (int oy = -4; oy <= 4; ++oy) {
                            for (int ox = -4; ox <= 4; ++ox) {
                                int cx = rgx + ox, cy = rgy + oy;
                                if (cx >= 0 && cx < GRID_W && cy >= 0 && cy < GRID_H) {
                                    if (gs->grid[cx][cy].feature == FEAT_SNACK_SHACK && (core_rand() % 3 == 0)) {
                                        gs->club_funds += 25;
                                        rv->mood += 6;
                                        if (rv->mood > 99) rv->mood = 99;
                                        strncpy(rv->speech_text, "Great hot dog! ($25)", sizeof(rv->speech_text) - 1);
                                        rv->speech_timer = 130;
                                    } else if (gs->grid[cx][cy].feature == FEAT_FOUNTAIN && (core_rand() % 4 == 0)) {
                                        rv->mood += 4;
                                        if (rv->mood > 99) rv->mood = 99;
                                        strncpy(rv->speech_text, "Clean and shiny!", sizeof(rv->speech_text) - 1);
                                        rv->speech_timer = 120;
                                    }
                                }
                            }
                        }
                    } else {
                        rv->facing_angle = fixed_atan2(dy, dx);
                        rv->x += FMUL(spd, fixed_cos(rv->facing_angle));
                        rv->y += FMUL(spd, fixed_sin(rv->facing_angle));
                        rv->current_z = golf_get_ground_z_fixed(gs, rv->x, rv->y);
                        rv->walk_frame = (rv->walk_frame + 1) % 6;
                    }
                    break;
                }

                case RIVAL_STATE_FINISHED:
                    if (rv->wait_timer > 0) {
                        rv->wait_timer--;
                    } else {
                        /* Start a fresh loop from the tee! */
                        rv->state = RIVAL_STATE_WAITING;
                        rv->wait_timer = 60 + (core_rand() % 120);
                    }
                    break;
            }
        }
    }
}

/* Physics and Simulation Tick (60 Hz) */
static void update_caddy_shack(GolfState *gs) {
    if (!gs->has_caddy_shack) return;
    if (gs->shack_quote_timer > 0) gs->shack_quote_timer--;
    if (gs->gumball_knocked) {
        if (gs->gumball_knock_timer > 0) gs->gumball_knock_timer--;
        if (gs->gumball_knock_timer == 0) gs->gumball_knocked = false;
    }

    int32_t steps = (gs->sim_speed >= 2) ? 2 : 1;
    for (int st = 0; st < steps; ++st) {
        if (gs->shack_fight_cooldown > 0) {
            gs->shack_fight_cooldown--;
        } else if (gs->shack_kids[0].active && gs->shack_kids[1].active) {
            int k0 = 0;
            int k1 = 1;
            gs->shack_kids[k0].state = SHACK_KID_FIGHTING;
            gs->shack_kids[k0].timer = 110;
            gs->shack_kids[k0].partner_idx = k1;
            gs->shack_kids[k1].state = SHACK_KID_FIGHTING;
            gs->shack_kids[k1].timer = 110;
            gs->shack_kids[k1].partner_idx = k0;
            gs->shack_kids[k1].x = gs->shack_kids[k0].x + TO_FIXED(1) / 2;
            gs->shack_kids[k1].y = gs->shack_kids[k0].y;
            strncpy(gs->shack_kids[k0].speech_text, "*POW!* PICK UP THAT BLOOD!", sizeof(gs->shack_kids[k0].speech_text) - 1);
            gs->shack_kids[k0].speech_timer = 110;
            strncpy(gs->shack_kids[k1].speech_text, "YOU AIN'T GETTIN' NO COKE!", sizeof(gs->shack_kids[k1].speech_text) - 1);
            gs->shack_kids[k1].speech_timer = 110;

            if (!gs->gumball_knocked) {
                gs->gumball_knocked = true;
                gs->gumball_knock_timer = 360;
                gs->audio_event = AUDIO_EVT_GUMBALL_CRASH;
            } else {
                gs->audio_event = AUDIO_EVT_FIST_FIGHT;
            }
            gs->shack_fight_cooldown = 2200 + (int32_t)(core_rand() % 1800); /* 36..66s spaced */
        }

        for (int i = 0; i < MAX_SHACK_KIDS; ++i) {
            ShackKidEntity *k = &gs->shack_kids[i];
            if (!k->active) continue;
            if (k->speech_timer > 0) k->speech_timer--;
            k->anim_frame++;

            if (k->state == SHACK_KID_FIGHTING) {
                if (k->partner_idx >= 0 && k->partner_idx < MAX_SHACK_KIDS) {
                    fixed pdx = gs->shack_kids[k->partner_idx].x - k->x;
                    fixed pdy = gs->shack_kids[k->partner_idx].y - k->y;
                    if (pdx != 0 || pdy != 0) k->facing_angle = fixed_atan2(pdy, pdx);
                }
                k->timer--;
                if (k->timer <= 0) {
                    k->state = SHACK_KID_IDLE;
                    k->timer = 60 + (int32_t)(core_rand() % 80);
                }
            } else if (k->state == SHACK_KID_WALKING) {
                fixed dx = k->target_x - k->x;
                fixed dy = k->target_y - k->y;
                fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                fixed spd = 900;
                if (dist <= spd || dist == 0) {
                    k->x = k->target_x;
                    k->y = k->target_y;
                    k->state = SHACK_KID_IDLE;
                    k->timer = 50 + (int32_t)(core_rand() % 110);
                } else {
                    k->facing_angle = fixed_atan2(dy, dx);
                    k->x += FDIV(FMUL(dx, spd), dist);
                    k->y += FDIV(FMUL(dy, spd), dist);
                }
                k->current_z = golf_get_ground_z_fixed(gs, k->x, k->y);
            } else {
                k->timer--;
                if (k->timer <= 0) {
                    int gw = active_gw(gs), gh = active_gh(gs);
                    int nx = gs->caddy_shack_gx + (int)(core_rand() % 5) - 2;
                    int ny = gs->caddy_shack_gy + (int)(core_rand() % 4) - 1;
                    if (nx < 1) nx = 1; if (nx >= gw - 1) nx = gw - 2;
                    if (ny < 1) ny = 1; if (ny >= gh - 1) ny = gh - 2;
                    uint8_t ns = gs->grid[nx][ny].surface;
                    if (ns != SURF_WATER && ns != SURF_FAIRWAY && ns != SURF_TEE && ns != SURF_GREEN) {
                        k->target_x = TO_FIXED(nx) + (int32_t)(core_rand() % FIXED_ONE);
                        k->target_y = TO_FIXED(ny) + (int32_t)(core_rand() % FIXED_ONE);
                        k->state = SHACK_KID_WALKING;
                    } else {
                        k->timer = 40;
                    }
                }
            }
        }
    }
}

static void update_festival_goers(GolfState *gs) {
    if (gs->theme != THEME_LA_PLAYA) return;
    static const char *fest_lines[5] = {
        "FAR OUT!", "BURN BABY BURN!", "BASS DROP IN THE DUNES!", "FREE FRESCAS!", "KEEP THE VIBE ALIVE!"
    };
    int32_t steps = (gs->sim_speed >= 2) ? 2 : 1;
    for (int st = 0; st < steps; ++st) {
        for (int i = 0; i < MAX_FESTIVAL_GOERS; ++i) {
            FestivalGoerEntity *f = &gs->festival_goers[i];
            if (!f->active) continue;
            f->anim_frame++;
            if (f->speech_timer > 0) f->speech_timer--;

            if (f->wait_timer > 0) {
                f->wait_timer--;
                if (f->wait_timer == 0) {
                    int nx = gs->festival_gx + (int)(core_rand() % 9) - 4;
                    int ny = gs->festival_gy + (int)(core_rand() % 9) - 4;
                    int gw = active_gw(gs), gh = active_gh(gs);
                    if (nx < 2) nx = 2; if (nx >= gw - 2) nx = gw - 3;
                    if (ny < 3) ny = 3; if (ny >= gh - 3) ny = gh - 4;
                    if (gs->grid[nx][ny].surface != SURF_WATER) {
                        f->target_x = TO_FIXED(nx) + FIXED_HALF;
                        f->target_y = TO_FIXED(ny) + FIXED_HALF;
                        f->dancing = false;
                    } else {
                        f->wait_timer = 45;
                    }
                } else if (f->dancing && (f->anim_frame % 45 == 0)) {
                    f->facing_angle = (uint8_t)(f->facing_angle + 64);
                }
            } else {
                fixed dx = f->target_x - f->x;
                fixed dy = f->target_y - f->y;
                fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                fixed spd = 950;
                if (dist <= spd || dist == 0) {
                    f->x = f->target_x;
                    f->y = f->target_y;
                    f->dancing = true;
                    f->wait_timer = 70 + (int32_t)(core_rand() % 120);
                    if ((core_rand() % 6) == 0) {
                        strncpy(f->speech_text, fest_lines[core_rand() % 5], sizeof(f->speech_text) - 1);
                        f->speech_timer = 110;
                    }
                } else {
                    f->facing_angle = fixed_atan2(dy, dx);
                    f->x += FDIV(FMUL(dx, spd), dist);
                    f->y += FDIV(FMUL(dy, spd), dist);
                }
                f->current_z = golf_get_ground_z_fixed(gs, f->x, f->y);
            }
        }
    }
}

#if !defined(GBA_BUILD)
static void update_simgolf_tycoon(GolfState *gs);
#endif

void golf_tick(GolfState *gs) {
    if (gs->banner_timer > 0) gs->banner_timer--;
    if (gs->golfer_speech_timer > 0) gs->golfer_speech_timer--;
    if (gs->carl_speech_timer > 0) gs->carl_speech_timer--;

    /* 0a. Overhead Shot-Placement Plant Linger -> Automatic Smooth Switch into 3D Behind-The-Golfer View */
    if (gs->mode == MODE_PLAY && gs->overview_shot_plant_timer > 0) {
        gs->overview_shot_plant_timer--;
        if (gs->overview_shot_plant_timer == 0) {
            golf_enter_links_3d_play(gs);
        }
    }

    /* 0b. Stationary 3D Golfer Downswing-to-Impact Release */
    if (gs->mode == MODE_PLAY && gs->has_pending_shot) {
        if (gs->swing_windup_ticks > 0) {
            gs->swing_windup_ticks--;
        }
        if (gs->swing_windup_ticks <= 0) {
            gs->has_pending_shot = false;
            gs->golfer.state = GOLFER_STATE_WATCHING;
            launch_player_shot(gs, gs->pending_shot_pwr, gs->pending_shot_acc);
        }
    }

    /* 0c. Continuous Post-Impact Flight/Roll Timer + 3D Flyover Landing Settle -> Snap Golfer to Ball */
    if (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_BOUNCING || gs->ball.state == BALL_ROLLING) {
        gs->post_impact_ticks++;
    } else if (gs->mode == MODE_PLAY && gs->post_shot_settle_ticks > 0) {
        gs->post_shot_settle_ticks--;
        if (gs->post_shot_settle_ticks == 0 && gs->ball.state == BALL_IDLE && !gs->hole_completed) {
            golf_golfer_arrive_at_ball(gs);
            if (gs->play_cam_mode == PLAY_CAM_LINKS_3D || gs->play_cam_mode == PLAY_CAM_SCOUT_3D) {
                golf_enter_links_3d_play(gs);
            }
        }
    }
    
    /* Enforce locked terrain elevations during Play Mode so elevations never glitch or pop up mid-hole */
    if (gs->mode == MODE_PLAY && gs->elevation_locked) {
        for (int y = 0; y < GRID_H; ++y) {
            for (int x = 0; x < GRID_W; ++x) {
                gs->grid[x][y].elevation = gs->locked_elevation[x][y];
            }
        }
    }
    
    /* 1. Update Swing Gauge */
    if (gs->mode == MODE_PLAY && gs->ball.state == BALL_IDLE &&
        gs->golfer.state != GOLFER_STATE_WALKING &&
        gs->golfer.state != GOLFER_STATE_JUMPING &&
        gs->golfer.state != GOLFER_STATE_DRINKING) {
        if (gs->swing.state == SWING_STATE_POWER) {
            gs->swing.cursor_pos += gs->swing.cursor_speed;
            if (gs->swing.cursor_pos >= FIXED_ONE) {
                /* Far side auto-bounce: locks 100% power and reverses back down */
                gs->swing.cursor_pos = FIXED_ONE;
                gs->swing.locked_power = FIXED_ONE;
                gs->swing.state = SWING_STATE_ACCURACY;
                gs->swing.moving_up = false;
            }
        } else if (gs->swing.state == SWING_STATE_ACCURACY) {
            gs->swing.cursor_pos -= (gs->swing.cursor_speed * 11) / 10;
            if (gs->swing.cursor_pos <= 0) {
                /* Needle reached bottom without player press: NEVER auto-fire!
                   Reset swing meter so player can try again */
                gs->swing.cursor_pos = 0;
                gs->swing.state = SWING_STATE_READY;
                gs->golfer.state = GOLFER_STATE_READY;
                set_banner(gs, "SWING TIMED OUT - PRESS SPACE TO SWING", 120);
            }
        }
    }
    
    /* 2. Ball Simulation */
    if (gs->ball.state == BALL_IN_FLIGHT) {
        gs->ball.air_ticks++;
        gs->ball.vz -= GRAVITY_FIXED;
        
        fixed wx = FMUL(gs->wind.speed, fixed_cos(gs->wind.angle));
        fixed wy = FMUL(gs->wind.speed, fixed_sin(gs->wind.angle));
        int32_t wind_mul = WIND_FACTOR_FIXED;
        if (gs->shot_shape == SHOT_HIGH_LOB) wind_mul = (WIND_FACTOR_FIXED * 7) / 5;
        else if (gs->shot_shape == SHOT_LOW_PUNCH) wind_mul = (WIND_FACTOR_FIXED * 9) / 20;
        gs->ball.vx += FMUL(wx, wind_mul);
        gs->ball.vy += FMUL(wy, wind_mul);

        /* Lateral curve for Draw / Fade */
        if (gs->shot_shape == SHOT_DRAW) {
            gs->ball.vx += gs->ball.vy / 68;
            gs->ball.vy -= gs->ball.vx / 68;
        } else if (gs->shot_shape == SHOT_FADE) {
            gs->ball.vx -= gs->ball.vy / 68;
            gs->ball.vy += gs->ball.vx / 68;
        }
        
        gs->ball.vx = FMUL(gs->ball.vx, AIR_DRAG_FIXED);
        gs->ball.vy = FMUL(gs->ball.vy, AIR_DRAG_FIXED);
        
        gs->ball.x += gs->ball.vx;
        gs->ball.y += gs->ball.vy;
        gs->ball.z += gs->ball.vz;

        if ((gs->ball.air_ticks % 3) == 0 && gs->ball_trail_len < PLAYER_TRAIL_LEN) {
            gs->ball_trail_x[gs->ball_trail_len] = gs->ball.x;
            gs->ball_trail_y[gs->ball_trail_len] = gs->ball.y;
            gs->ball_trail_z[gs->ball_trail_len] = gs->ball.z;
            gs->ball_trail_len++;
        }
        
        /* Boundary check */
        if (gs->ball.x < 0 || gs->ball.x >= TO_FIXED(GRID_W) ||
            gs->ball.y < 0 || gs->ball.y >= TO_FIXED(GRID_H)) {
            gs->ball.state = BALL_WATER;
            gs->strokes++;
            set_banner(gs, "OUT OF BOUNDS! (+1 PENALTY)", 120);
            return;
        }
        
        /* Tree / Object Collision */
        int32_t bgx = FROM_FIXED(gs->ball.x);
        int32_t bgy = FROM_FIXED(gs->ball.y);
        
        /* Only collide if ball strikes obstacle from outside the square where it was struck */
        bool is_launch_square = (bgx == gs->shot_origin_gx && bgy == gs->shot_origin_gy);
        
        if (!is_launch_square && bgx >= 0 && bgx < GRID_W && bgy >= 0 && bgy < GRID_H) {
            uint8_t feat = gs->grid[bgx][bgy].feature;
            fixed ground_z = TO_FIXED(gs->grid[bgx][bgy].elevation * HEIGHT_STEP_PX);
            
            if (feat == FEAT_PINE || feat == FEAT_OAK || feat == FEAT_PALM || feat == FEAT_FLOWERING || feat == FEAT_BUSH || feat == FEAT_JOSHUA_TREE) {
                if (gs->ball.z >= ground_z + TO_FIXED(4) && gs->ball.z <= ground_z + TO_FIXED(36)) {
                    gs->ball.vz = -FABS(gs->ball.vz) / 2 - TO_FIXED(1);
                    gs->ball.vx = gs->ball.vx / 3;
                    gs->ball.vy = gs->ball.vy / 3;
                    gs->audio_event = AUDIO_EVT_TREE_HIT;
                    adjust_golfer_mood(gs, -6, "Right in the lumberyard!");
                    set_banner(gs, "THWACK! STRUCK TREE BRANCHES!", 90);
                }
            } else if (feat == FEAT_ROCK) {
                if (gs->ball.z <= ground_z + TO_FIXED(10)) {
                    gs->ball.vz = FABS(gs->ball.vz) + TO_FIXED(2);
                    gs->ball.vx = -gs->ball.vx / 2;
                    gs->ball.vy = -gs->ball.vy / 2;
                    gs->audio_event = AUDIO_EVT_ROCK_HIT;
                    adjust_golfer_mood(gs, -5, "Don't sell yourself short, Judge!");
                    set_banner(gs, "CLANG! STRUCK BOULDER!", 90);
                }
            }
        }
        
        fixed gz = golf_get_ground_z_fixed(gs, gs->ball.x, gs->ball.y);
        gs->ball.ground_z = gz;
        
        /* Ascending launch clearance: allow ascending ball to clear terrace lips without getting stuck behind a tile */
        if (gs->ball.air_ticks < 30 && gs->ball.vz > 0 && gs->ball.z < gz) {
            if (gz - gs->ball.z <= TO_FIXED(HEIGHT_STEP_PX * 3)) {
                gs->ball.z = gz + TO_FIXED(1);
            }
        }
        
        if (gs->ball.z <= gz) {
            gs->ball.z = gz;
            
            SurfaceType surf = golf_get_surface_at(gs, gs->ball.x, gs->ball.y);
            if (surf == SURF_WATER) {
                gs->ball.state = BALL_WATER;
                gs->strokes++;
                gs->audio_event = AUDIO_EVT_WATER_SPLASH;
                gs->caddy.state = CADDY_STATE_DISAPPOINTED;
                adjust_golfer_mood(gs, -12, "Double turds!!");
                set_banner(gs, "SPLASH! WATER HAZARD (+1 PENALTY)", 120);
                return;
            }
            
            /* Direct dunk / cup capture check */
            if (gs->has_pin) {
                fixed pin_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
                fixed pin_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;
                fixed dx = pin_x - gs->ball.x;
                fixed dy = pin_y - gs->ball.y;
                fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                if (dist < CUP_RADIUS_FIXED) {
                    fixed speed = fixed_sqrt(FMUL(gs->ball.vx, gs->ball.vx) + FMUL(gs->ball.vy, gs->ball.vy));
                    if (speed < CUP_MAX_SPEED) {
                        gs->ball.x = pin_x;
                        gs->ball.y = pin_y;
                        gs->ball.vx = 0;
                        gs->ball.vy = 0;
                        gs->ball.vz = 0;
                        gs->ball.state = BALL_HOLED;
                        gs->hole_completed = true;
                        record_hole_score_if_needed(gs);
                        gs->caddy.state = CADDY_STATE_CELEBRATING;
                        
                        int32_t rel = gs->strokes - gs->par;
                        if (gs->strokes == 1) {
                            gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                            adjust_golfer_mood(gs, 25, "It's in the hole! Cinderella story!");
                            set_banner(gs, "*** HOLE IN ONE! LEGENDARY! ***", 300);
                            gs->club_funds += 25000;
                        } else if (rel <= -2) {
                            gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                            adjust_golfer_mood(gs, 20, "It's in the hole!");
                            set_banner(gs, "*** EAGLE! MAGNIFICENT! ***", 300);
                            gs->club_funds += 10000;
                        } else if (rel == -1) {
                            gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                            adjust_golfer_mood(gs, 15, "So I got that goin' for me!");
                            set_banner(gs, "** BIRDIE! EXCELLENT SHOT! **", 300);
                            gs->club_funds += 5000;
                        } else if (rel == 0) {
                            gs->audio_event = AUDIO_EVT_CUP_SINK;
                            adjust_golfer_mood(gs, 6, "Clean and shiny!");
                            set_banner(gs, "* PAR! SOLID GOLF! *", 240);
                            gs->club_funds += 1000;
                        } else {
                            gs->audio_event = AUDIO_EVT_SAD_TROMBONE;
                            adjust_golfer_mood(gs, -6, "Noonan...!");
                            set_banner(gs, "HOLED OUT!", 200);
                        }
                        return;
                    }
                }
            }
            
            /* Check if ball landed on gopher or into gopher hole */
            if (check_gopher_collision(gs)) {
                adjust_golfer_mood(gs, -10, "A varmint ate my Titleist!");
                return;
            }
            
            /* Ground Restitution & Friction */
            fixed rest = 26214;   /* ~0.40 Fairway */
            fixed fric = 60293;   /* ~0.92 Fairway */
            
            if (surf == SURF_GREEN) {
                rest = 32768; fric = 62914;
            } else if (surf == SURF_ROUGH) {
                rest = 9830;  fric = 52428;
            } else if (surf == SURF_SAND) {
                rest = 3276;  fric = 36044;
                if (gs->ball.bounce_count == 0) {
                    adjust_golfer_mood(gs, -6, "Rats! Trap city!");
                }
            } else if (surf == SURF_BRIDGE || surf == SURF_CARTPATH) {
                rest = 28000; fric = 62000;
            }

            if (gs->shot_shape == SHOT_HIGH_LOB) {
                rest = (rest * 65) / 100;
                fric = (fric * 75) / 100;
            } else if (gs->shot_shape == SHOT_LOW_PUNCH) {
                fric = (fric * 105) / 100;
                if (fric > 64200) fric = 64200;
            }
            /* PGA 2K / Links Topspin (-2..-1) vs Backspin (+1..+2) bite on bounce */
            int32_t sp_lvl = FROM_FIXED(gs->ball.spin_rate);
            if (sp_lvl > 0 && (surf == SURF_GREEN || surf == SURF_FAIRWAY)) {
                fric = (fric * (100 - sp_lvl * 22)) / 100;
                rest = (rest * (100 - sp_lvl * 15)) / 100;
            } else if (sp_lvl < 0) {
                fric = (fric * (100 + (-sp_lvl) * 4)) / 100;
                if (fric > 64400) fric = 64400;
            }
            
            int32_t land_gx = FROM_FIXED(gs->ball.x);
            int32_t land_gy = FROM_FIXED(gs->ball.y);
            if (golf_is_high_column(gs, land_gx, land_gy)) {
                /* High vertical column level top soft landing: stick landing without bouncing away */
                rest = 1200;  /* Very low bounce restitution (~0.018) */
                fric = 22000; /* High friction bite (~0.33) to stick the landing */
            }
            
            gs->ball.vz = -FMUL(gs->ball.vz, rest);
            gs->ball.vx = FMUL(gs->ball.vx, fric);
            gs->ball.vy = FMUL(gs->ball.vy, fric);
            gs->ball.bounce_count++;
            if (gs->ball.bounce_count <= 2) {
                gs->audio_event = (surf == SURF_SAND && gs->ball.bounce_count == 1) ? AUDIO_EVT_SAND_SPLASH : AUDIO_EVT_BALL_BOUNCE;
            }
            
            if (FABS(gs->ball.vz) < TO_FIXED(1) / 2 || gs->ball.bounce_count > 4) {
                gs->ball.vz = 0;
                gs->ball.state = BALL_ROLLING;
            }
        }
    } else if (gs->ball.state == BALL_ROLLING) {
        SurfaceType surf = golf_get_surface_at(gs, gs->ball.x, gs->ball.y);
        if (surf == SURF_WATER) {
            gs->ball.state = BALL_WATER;
            gs->strokes++;
            gs->audio_event = AUDIO_EVT_WATER_SPLASH;
            gs->caddy.state = CADDY_STATE_DISAPPOINTED;
            set_banner(gs, "SPLASH! ROLLED INTO WATER (+1 PENALTY)", 120);
            return;
        }
        
        fixed fric = 60293;
        if (surf == SURF_GREEN) fric = 63500;
        else if (surf == SURF_ROUGH) fric = 50000;
        else if (surf == SURF_SAND) fric = 32000;
        else if (surf == SURF_BRIDGE || surf == SURF_CARTPATH) fric = 62000;
        
        int32_t bgx = FROM_FIXED(gs->ball.x);
        int32_t bgy = FROM_FIXED(gs->ball.y);
        if (golf_is_high_column(gs, bgx, bgy)) {
            fric = 28000; /* High friction bite so ball stays on column top without rolling off */
        }
        
        gs->ball.vx = FMUL(gs->ball.vx, fric);
        gs->ball.vy = FMUL(gs->ball.vy, fric);
        
        /* Slope vector acceleration (+ Links 2003 sub-tile green contour break on putting greens!) */
        if (bgx > 0 && bgx < GRID_W - 1 && bgy > 0 && bgy < GRID_H - 1) {
            int32_t de_x = gs->grid[bgx + 1][bgy].elevation - gs->grid[bgx - 1][bgy].elevation;
            int32_t de_y = gs->grid[bgx][bgy + 1].elevation - gs->grid[bgx][bgy - 1].elevation;
            gs->ball.vx -= de_x * SLOPE_ACCEL_FIXED;
            gs->ball.vy -= de_y * SLOPE_ACCEL_FIXED;
            if (surf == SURF_GREEN) {
                fixed eps = FIXED_ONE / 8;
                fixed zx = golf_get_green_undulation_fixed(gs, gs->ball.x + eps, gs->ball.y) -
                           golf_get_green_undulation_fixed(gs, gs->ball.x - eps, gs->ball.y);
                fixed zy = golf_get_green_undulation_fixed(gs, gs->ball.x, gs->ball.y + eps) -
                           golf_get_green_undulation_fixed(gs, gs->ball.x, gs->ball.y - eps);
                fixed cur_spd = fixed_sqrt(FMUL(gs->ball.vx, gs->ball.vx) + FMUL(gs->ball.vy, gs->ball.vy));
                /* Smooth stiction taper near stop threshold so dying putts settle cleanly without creeping backward */
                int32_t stic = (cur_spd >= 1400) ? 256 : (int32_t)((cur_spd * 256) / 1400);
                gs->ball.vx -= ((zx / 5200) * stic) >> 8;
                gs->ball.vy -= ((zy / 5200) * stic) >> 8;
            }
        }
        
        gs->ball.x += gs->ball.vx;
        gs->ball.y += gs->ball.vy;
        
        /* Tree / Boulder Collision during roll */
        int32_t r_bgx = FROM_FIXED(gs->ball.x);
        int32_t r_bgy = FROM_FIXED(gs->ball.y);
        bool is_launch_square = (r_bgx == gs->shot_origin_gx && r_bgy == gs->shot_origin_gy);
        if (!is_launch_square && r_bgx >= 0 && r_bgx < GRID_W && r_bgy >= 0 && r_bgy < GRID_H) {
            uint8_t feat = gs->grid[r_bgx][r_bgy].feature;
            if (feat == FEAT_PINE || feat == FEAT_OAK || feat == FEAT_PALM || feat == FEAT_FLOWERING || feat == FEAT_BUSH || feat == FEAT_JOSHUA_TREE) {
                gs->ball.vx = gs->ball.vx / 3;
                gs->ball.vy = gs->ball.vy / 3;
                gs->audio_event = AUDIO_EVT_TREE_HIT;
                set_banner(gs, "THWACK! STRUCK TREE TRUNK!", 90);
            } else if (feat == FEAT_ROCK) {
                gs->ball.vx = -gs->ball.vx / 2;
                gs->ball.vy = -gs->ball.vy / 2;
                gs->audio_event = AUDIO_EVT_ROCK_HIT;
                set_banner(gs, "CLANG! STRUCK BOULDER!", 90);
            }
        }
        
        /* Check if ball rolled into gopher hole or hit gopher */
        if (check_gopher_collision(gs)) return;
        
        if (gs->ball.x < 0 || gs->ball.x >= TO_FIXED(GRID_W) ||
            gs->ball.y < 0 || gs->ball.y >= TO_FIXED(GRID_H)) {
            gs->ball.state = BALL_WATER;
            gs->strokes++;
            set_banner(gs, "OUT OF BOUNDS! (+1 PENALTY)", 120);
            return;
        }
        
        gs->ball.ground_z = golf_get_ground_z_fixed(gs, gs->ball.x, gs->ball.y);
        gs->ball.z = gs->ball.ground_z;
        
        /* Cup capture */
        if (gs->has_pin) {
            fixed pin_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
            fixed pin_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;
            fixed dx = pin_x - gs->ball.x;
            fixed dy = pin_y - gs->ball.y;
            fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
            
            if (dist < CUP_RADIUS_FIXED) {
                fixed speed = fixed_sqrt(FMUL(gs->ball.vx, gs->ball.vx) + FMUL(gs->ball.vy, gs->ball.vy));
                if (speed < CUP_MAX_SPEED) {
                    gs->ball.x = pin_x;
                    gs->ball.y = pin_y;
                    gs->ball.vx = 0;
                    gs->ball.vy = 0;
                    gs->ball.state = BALL_HOLED;
                    gs->hole_completed = true;
                    record_hole_score_if_needed(gs);
                    gs->caddy.state = CADDY_STATE_CELEBRATING;
                    
                    int32_t rel = gs->strokes - gs->par;
                    if (gs->strokes == 1) {
                        gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                        adjust_golfer_mood(gs, 25, "It's in the hole! Cinderella story!");
                        set_banner(gs, "*** HOLE IN ONE! +$25,000 & +3 SKILL PTS! ***", 300);
                        gs->club_funds += 25000;
#if !defined(GBA_BUILD)
                        gs->skill_points += 3;
                        gs->tournaments_won++;
#endif
                    } else if (rel <= -2) {
                        gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                        adjust_golfer_mood(gs, 20, "It's in the hole!");
                        set_banner(gs, "*** EAGLE! +$10,000 & +2 SKILL PTS! ***", 300);
                        gs->club_funds += 10000;
#if !defined(GBA_BUILD)
                        gs->skill_points += 2;
#endif
                    } else if (rel == -1) {
                        gs->audio_event = AUDIO_EVT_BIRDIE_FANFARE;
                        adjust_golfer_mood(gs, 15, "So I got that goin' for me!");
                        set_banner(gs, "** BIRDIE! +$5,000 & +1 SKILL PT! **", 300);
                        gs->club_funds += 5000;
#if !defined(GBA_BUILD)
                        gs->skill_points += 1;
#endif
                    } else if (rel == 0) {
                        gs->audio_event = AUDIO_EVT_CUP_SINK;
                        adjust_golfer_mood(gs, 6, "Clean and shiny!");
                        set_banner(gs, "* PAR! SOLID GOLF! *", 240);
                        gs->club_funds += 1000;
                    } else {
                        gs->audio_event = AUDIO_EVT_SAD_TROMBONE;
                        adjust_golfer_mood(gs, -6, "Noonan...!");
                        set_banner(gs, "HOLED OUT!", 200);
                    }
                    return;
                } else {
                    set_banner(gs, "LIPPED OUT!", 60);
                }
            }
        }
        
        /* Stop threshold check */
        fixed speed = fixed_sqrt(FMUL(gs->ball.vx, gs->ball.vx) + FMUL(gs->ball.vy, gs->ball.vy));
        if (speed < STOP_SPEED_THRESHOLD) {
            gs->ball.vx = 0;
            gs->ball.vy = 0;
            gs->ball.state = BALL_IDLE;
            gs->aim_planted = false;
            gs->ball.current_surf = golf_get_surface_at(gs, gs->ball.x, gs->ball.y);
            
            /* Check gallery applause & SimGolf Skill Shot rewards when ball settles */
            if (gs->has_pin) {
                fixed pdx = (TO_FIXED(gs->pin_gx) + FIXED_HALF) - gs->ball.x;
                fixed pdy = (TO_FIXED(gs->pin_gy) + FIXED_HALF) - gs->ball.y;
                fixed pdist = fixed_sqrt(FMUL(pdx, pdx) + FMUL(pdy, pdy));
                if (pdist < TO_FIXED(3)) {
                    gs->audio_event = AUDIO_EVT_APPLAUSE_GOLF;
#if !defined(GBA_BUILD)
                    int32_t sdx = FROM_FIXED(gs->ball.x) - gs->shot_origin_gx;
                    int32_t sdy = FROM_FIXED(gs->ball.y) - gs->shot_origin_gy;
                    if (sdx * sdx + sdy * sdy >= 144) {
                        gs->skill_points++;
                        gs->club_funds += 750;
                        set_banner(gs, "SKILL SHOT: PIN-SEEKER APPROACH! (+$750 & +1 SKILL PT)", 150);
                    }
#endif
                }
            }
#if !defined(GBA_BUILD)
            if (gs->ball.current_surf == SURF_FAIRWAY) {
                int32_t sdx = FROM_FIXED(gs->ball.x) - gs->shot_origin_gx;
                int32_t sdy = FROM_FIXED(gs->ball.y) - gs->shot_origin_gy;
                if (sdx * sdx + sdy * sdy >= 1156) { /* >= 34 tiles (~240+ yds) bombed down the fairway! */
                    gs->skill_points++;
                    gs->club_funds += 500;
                    set_banner(gs, "SKILL SHOT: CRUSHED FAIRWAY DRIVE! (+$500 & +1 SKILL PT)", 150);
                }
            }
#endif
            
            /* In 3D Links View: linger camera on resting ball (~0.60s), then switch straight to golfer at ball!
             * In 2D Isometric Overview: let golfer walk across the fairway as before. */
            if (gs->play_cam_mode == PLAY_CAM_LINKS_3D || gs->play_cam_mode == PLAY_CAM_SCOUT_3D) {
                gs->post_shot_settle_ticks = (gs->ball.current_surf == SURF_GREEN) ? 24 : 38;
                gs->golfer.state = GOLFER_STATE_WATCHING;
            } else {
                fixed gdx = gs->ball.x - gs->golfer.x;
                fixed gdy = gs->ball.y - gs->golfer.y;
                fixed gdist = fixed_sqrt(FMUL(gdx, gdx) + FMUL(gdy, gdy));
                if (gdist > TO_FIXED(1) / 2) {
                    gs->golfer.state = GOLFER_STATE_WALKING;
                    gs->golfer.target_x = gs->ball.x;
                    gs->golfer.target_y = gs->ball.y;
                    gs->golfer.facing_angle = fixed_atan2(gdy, gdx);
                    gs->golfer.walk_ticks = 0;
                    gs->golfer.step_timer = 0;
                    gs->caddy.state = CADDY_STATE_FOLLOWING;
                } else {
                    golf_golfer_arrive_at_ball(gs);
                }
            }
            
            /* Aim toward pin / fairway */
            if (gs->has_pin) {
                fixed full_dx = (TO_FIXED(gs->pin_gx) + FIXED_HALF) - gs->ball.x;
                fixed full_dy = (TO_FIXED(gs->pin_gy) + FIXED_HALF) - gs->ball.y;
                fixed full_dist_tiles = fixed_sqrt(FMUL(full_dx, full_dx) + FMUL(full_dy, full_dy));
                int32_t pin_yds = FROM_FIXED(FMUL(full_dist_tiles, TO_FIXED(YARDS_PER_TILE)));

                fixed target_x = TO_FIXED(gs->pin_gx) + FIXED_HALF;
                fixed target_y = TO_FIXED(gs->pin_gy) + FIXED_HALF;

                if (pin_yds > 210) {
                    /* If still far out (par 5 second shot), start flag on fairway between 60% and 80% to green */
                    int pct = 60 + (int)(core_rand() % 21);
                    fixed ratio = (pct * FIXED_ONE) / 100;
                    fixed raw_tx = gs->ball.x + FMUL(full_dx, ratio);
                    fixed raw_ty = gs->ball.y + FMUL(full_dy, ratio);
                    int base_gx = FROM_FIXED(raw_tx);
                    int base_gy = FROM_FIXED(raw_ty);
                    int best_gx = base_gx;
                    int best_gy = base_gy;
                    bool found_fairway = false;
                    for (int r = 0; r <= 5 && !found_fairway; ++r) {
                        for (int dy = -r; dy <= r && !found_fairway; ++dy) {
                            for (int dx = -r; dx <= r && !found_fairway; ++dx) {
                                int test_x = base_gx + dx;
                                int test_y = base_gy + dy;
                                if (test_x >= 1 && test_x < GRID_W - 1 && test_y >= 1 && test_y < GRID_H - 1) {
                                    if (gs->grid[test_x][test_y].surface == SURF_FAIRWAY) {
                                        best_gx = test_x;
                                        best_gy = test_y;
                                        found_fairway = true;
                                    }
                                }
                            }
                        }
                    }
                    target_x = TO_FIXED(best_gx) + FIXED_HALF;
                    target_y = TO_FIXED(best_gy) + FIXED_HALF;
                }

                gs->aim_target_x = target_x;
                gs->aim_target_y = target_y;
                fixed adx = target_x - gs->ball.x;
                fixed ady = target_y - gs->ball.y;
                gs->aim_angle = fixed_atan2(ady, adx);
                fixed dist_tiles = fixed_sqrt(FMUL(adx, adx) + FMUL(ady, ady));
                gs->aim_distance_yds = FROM_FIXED(FMUL(dist_tiles, TO_FIXED(YARDS_PER_TILE)));
                if (gs->aim_distance_yds < 1) gs->aim_distance_yds = 1;
                gs->has_custom_aim = true;
                gs->golfer.facing_angle = gs->aim_angle;
                gs->caddy.facing_angle = gs->aim_angle;

                gs->current_club = recommend_club_for_distance(gs->aim_distance_yds, gs->ball.current_surf);
                gs->has_custom_club = false;
            }
            
            gs->swing.state = SWING_STATE_READY;
            gs->swing.cursor_pos = gs->swing.sweetspot_center;
        }
    } else if (gs->ball.state == BALL_WATER) {
        if (gs->prev_ball_gx < 0) gs->prev_ball_gx = 0;
        if (gs->prev_ball_gx >= GRID_W) gs->prev_ball_gx = GRID_W - 1;
        if (gs->prev_ball_gy < 0) gs->prev_ball_gy = 0;
        if (gs->prev_ball_gy >= GRID_H) gs->prev_ball_gy = GRID_H - 1;
        
        gs->ball.x = TO_FIXED(gs->prev_ball_gx) + FIXED_HALF;
        gs->ball.y = TO_FIXED(gs->prev_ball_gy) + FIXED_HALF;
        gs->ball.ground_z = golf_get_ground_z_fixed(gs, gs->ball.x, gs->ball.y);
        gs->ball.z = gs->ball.ground_z;
        gs->ball.vx = 0;
        gs->ball.vy = 0;
        gs->ball.vz = 0;
        gs->ball.state = BALL_IDLE;
        gs->aim_planted = false;
        gs->ball.current_surf = golf_get_surface_at(gs, gs->ball.x, gs->ball.y);
        gs->swing.state = SWING_STATE_READY;
        gs->swing.cursor_pos = gs->swing.sweetspot_center;
    }
    
    /* 3. Golfer Walking, Jumping & Footsteps */
    if (gs->mode == MODE_PLAY && gs->golfer.state == GOLFER_STATE_WALKING) {
        fixed gdx = gs->golfer.target_x - gs->golfer.x;
        fixed gdy = gs->golfer.target_y - gs->golfer.y;
        fixed gdist = fixed_sqrt(FMUL(gdx, gdx) + FMUL(gdy, gdy));
        fixed walk_spd = 5200;
        
        int32_t bgx = FROM_FIXED(gs->golfer.target_x);
        int32_t bgy = FROM_FIXED(gs->golfer.target_y);
        fixed ball_gz = gs->ball.ground_z;
        bool ball_on_column = golf_is_high_column(gs, bgx, bgy) || (ball_gz > gs->golfer.current_z + TO_FIXED(HEIGHT_STEP_PX * 2));
        
        if (ball_on_column && gdist <= TO_FIXED(2) && ball_gz > gs->golfer.current_z + TO_FIXED(8)) {
            /* Animate golfer jumping up to the top of the column to take his shot! */
            gs->golfer.state = GOLFER_STATE_JUMPING;
            gs->golfer.jump_timer = 0;
            gs->golfer.jump_duration = 34; /* ~0.57s arc */
            gs->golfer.jump_start_z = gs->golfer.current_z;
            gs->audio_event = AUDIO_EVT_GOLFER_JUMP;
            set_banner(gs, "SUPER LEAP TO COLUMN TOP!", 60);
        } else if (gdist <= walk_spd || gdist < TO_FIXED(1) / 3) {
            golf_golfer_arrive_at_ball(gs);
        } else {
            gs->golfer.facing_angle = fixed_atan2(gdy, gdx);
            gs->golfer.x += FMUL(walk_spd, fixed_cos(gs->golfer.facing_angle));
            gs->golfer.y += FMUL(walk_spd, fixed_sin(gs->golfer.facing_angle));
            gs->golfer.walk_ticks++;
            gs->golfer.walk_anim_frame = (gs->golfer.walk_ticks / 7) % 6;
            
            fixed target_gz = golf_get_ground_z_fixed(gs, gs->golfer.x, gs->golfer.y);
            /* Responsive elevation tracking so feet stay firmly planted on turf */
            fixed z_diff = target_gz - gs->golfer.current_z;
            fixed z_step = TO_FIXED(3); /* Responsive 3 px per tick */
            if (z_diff > z_step) gs->golfer.current_z += z_step;
            else if (z_diff < -z_step) gs->golfer.current_z -= z_step;
            else gs->golfer.current_z = target_gz;
            
            gs->golfer.step_timer++;
            if (gs->golfer.step_timer >= 18) {
                gs->golfer.step_timer = 0;
                SurfaceType surf = golf_get_surface_at(gs, gs->golfer.x, gs->golfer.y);
                if (surf == SURF_BRIDGE) gs->audio_event = AUDIO_EVT_FOOTSTEP_WOOD;
                else if (surf == SURF_SAND) gs->audio_event = AUDIO_EVT_FOOTSTEP_SAND;
                else if (surf == SURF_ROUGH) gs->audio_event = AUDIO_EVT_FOOTSTEP_ROUGH;
                else gs->audio_event = AUDIO_EVT_FOOTSTEP_GRASS;
            }
        }
    } else if (gs->mode == MODE_PLAY && gs->golfer.state == GOLFER_STATE_JUMPING) {
        gs->golfer.jump_timer++;
        int32_t t_rem = gs->golfer.jump_duration - gs->golfer.jump_timer;
        if (t_rem <= 0) {
            golf_golfer_arrive_at_ball(gs);
        } else {
            gs->golfer.x += (gs->golfer.target_x - gs->golfer.x) / (t_rem + 1);
            gs->golfer.y += (gs->golfer.target_y - gs->golfer.y) / (t_rem + 1);
            
            fixed t_fixed = (gs->golfer.jump_timer * FIXED_ONE) / gs->golfer.jump_duration;
            int sin_idx = (gs->golfer.jump_timer * 128) / gs->golfer.jump_duration;
            if (sin_idx > 128) sin_idx = 128;
            fixed leap_arc = FMUL(TO_FIXED(22), g_sin_lut[sin_idx]);
            gs->golfer.current_z = gs->golfer.jump_start_z + FMUL(gs->ball.ground_z - gs->golfer.jump_start_z, t_fixed) + leap_arc;
        }
    }
    
    /* 4. Caddy Companion Simulation */
    if (gs->mode == MODE_PLAY) {
        if (gs->caddy.state == CADDY_STATE_FOLLOWING) {
            fixed c_target_x = gs->golfer.x - FMUL(TO_FIXED(2), fixed_cos(gs->golfer.facing_angle));
            fixed c_target_y = gs->golfer.y - FMUL(TO_FIXED(2), fixed_sin(gs->golfer.facing_angle));
            fixed cdx = c_target_x - gs->caddy.x;
            fixed cdy = c_target_y - gs->caddy.y;
            fixed cdist = fixed_sqrt(FMUL(cdx, cdx) + FMUL(cdy, cdy));
            fixed c_spd = 5300;
            
            if (cdist > TO_FIXED(1) / 2) {
                gs->caddy.facing_angle = fixed_atan2(cdy, cdx);
                gs->caddy.x += FMUL(c_spd, fixed_cos(gs->caddy.facing_angle));
                gs->caddy.y += FMUL(c_spd, fixed_sin(gs->caddy.facing_angle));
                gs->caddy.walk_anim_frame = (gs->golfer.walk_ticks / 7) % 6;
            } else if (gs->golfer.state != GOLFER_STATE_WALKING && gs->golfer.state != GOLFER_STATE_JUMPING) {
                gs->caddy.state = CADDY_STATE_READY;
                gs->caddy.facing_angle = gs->golfer.facing_angle;
            }
            fixed c_target_gz = golf_get_ground_z_fixed(gs, gs->caddy.x, gs->caddy.y);
            fixed cz_diff = c_target_gz - gs->caddy.current_z;
            fixed cz_step = TO_FIXED(3);
            if (cz_diff > cz_step) gs->caddy.current_z += cz_step;
            else if (cz_diff < -cz_step) gs->caddy.current_z -= cz_step;
            else gs->caddy.current_z = c_target_gz;
        }
    }
    
    /* 5. Spectator Gallery Simulation */
    for (int i = 0; i < gs->spectator_count; ++i) {
        SpectatorEntity *sp = &gs->spectators[i];
        if (!sp->active) continue;
        
        sp->timer++;
        if (gs->ball.state == BALL_IN_FLIGHT) {
            /* Heads turn to follow ball */
            fixed sdx = gs->ball.x - (TO_FIXED(sp->gx) + FIXED_HALF);
            fixed sdy = gs->ball.y - (TO_FIXED(sp->gy) + FIXED_HALF);
            sp->facing_angle = fixed_atan2(sdy, sdx);
            sp->state = SPEC_STATE_WATCHING;
        } else if (gs->hole_completed) {
            sp->state = SPEC_STATE_CHEERING;
            sp->anim_frame = (sp->timer / 12) % 2;
        } else if (sp->state == SPEC_STATE_WATCHING && gs->ball.state == BALL_IDLE) {
            sp->state = SPEC_STATE_IDLE;
        }
    }
    
    /* 6. Beverage Cart Simulation */
    if (gs->bev_cart.active) {
        if (gs->bev_cart.speech_timer > 0) {
            gs->bev_cart.speech_timer--;
        }
        
        if (gs->bev_cart.interaction_cooldown > 0) {
            gs->bev_cart.interaction_cooldown--;
        }
        
        if (gs->bev_cart.whistle_timer > 0) {
            gs->bev_cart.whistle_timer--;
            if (gs->bev_cart.whistle_timer == 0) {
                /* Alternate whistle OR voice line every 45..80s — never both overlapping! */
                if (core_rand() & 1) gs->audio_event = AUDIO_EVT_BEV_WHISTLE;
                else gs->voice_cue = 103;
                gs->bev_cart.speech_timer = 150;
                gs->bev_cart.whistle_timer = 2700 + (core_rand() % 2100);
            }
        }
        
        /* Proximity trigger with golfer (2-square radius): Cart girl brings cold drinks! */
        if (gs->mode == MODE_PLAY && gs->bev_cart.interaction_cooldown == 0 &&
            gs->bev_cart.state != BEV_STATE_APPROACHING_PLAYER &&
            gs->bev_cart.state != BEV_STATE_DRINKING &&
            gs->bev_cart.state != BEV_STATE_BURPING &&
            gs->golfer.state != GOLFER_STATE_JUMPING) {
            fixed cdx = gs->bev_cart.x - gs->golfer.x;
            fixed cdy = gs->bev_cart.y - gs->golfer.y;
            fixed pdist = fixed_sqrt(FMUL(cdx, cdx) + FMUL(cdy, cdy));
            if (pdist <= TO_FIXED(2)) {
                gs->bev_cart.state = BEV_STATE_APPROACHING_PLAYER;
                gs->bev_cart.speed = 3400;
                gs->bev_cart.target_x = gs->golfer.x + FMUL(TO_FIXED(3) / 4, fixed_cos(gs->golfer.facing_angle + 64));
                gs->bev_cart.target_y = gs->golfer.y + FMUL(TO_FIXED(3) / 4, fixed_sin(gs->golfer.facing_angle + 64));
                set_banner(gs, "BEVERAGE CART GIRL: 'ICE COLD DRINK, HONEY?'", 120);
            }
        }
        
        if (gs->bev_cart.state == BEV_STATE_APPROACHING_PLAYER) {
            fixed dx = gs->bev_cart.target_x - gs->bev_cart.x;
            fixed dy = gs->bev_cart.target_y - gs->bev_cart.y;
            fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
            
            if (dist < TO_FIXED(1) / 2) {
                /* Arrived right by the player! Player takes a refreshing drink */
                gs->bev_cart.state = BEV_STATE_DRINKING;
                gs->bev_cart.interaction_timer = 90;
                gs->golfer.state = GOLFER_STATE_DRINKING;
                gs->golfer.drink_timer = 90;
                gs->audio_event = AUDIO_EVT_FIZZ_POUR;
                adjust_golfer_mood(gs, 12, "Ah, hits the spot!");
                set_banner(gs, "GLUG... GLUG... GLUG... REFRESHING!", 90);
            } else {
                uint8_t base_a = fixed_atan2(dy, dx);
                static const int8_t steer_offs[5] = { 0, 32, -32, 64, -64 };
                bool moved = false;
                for (int si = 0; si < 5; ++si) {
                    uint8_t try_a = (uint8_t)(base_a + steer_offs[si]);
                    fixed nx = gs->bev_cart.x + FMUL(gs->bev_cart.speed, fixed_cos(try_a));
                    fixed ny = gs->bev_cart.y + FMUL(gs->bev_cart.speed, fixed_sin(try_a));
                    int gx_n = FROM_FIXED(nx), gy_n = FROM_FIXED(ny);
                    if (gx_n >= 1 && gx_n < active_gw(gs) - 1 && gy_n >= 1 && gy_n < active_gh(gs) - 1) {
                        uint8_t sf = gs->grid[gx_n][gy_n].surface;
                        if (sf != SURF_WATER && sf != SURF_SAND && sf != SURF_GREEN) {
                            gs->bev_cart.facing_angle = try_a;
                            gs->bev_cart.x = nx;
                            gs->bev_cart.y = ny;
                            moved = true;
                            break;
                        }
                    }
                }
                if (!moved) {
                    gs->bev_cart.state = BEV_STATE_SERVICING;
                    gs->bev_cart.wait_timer = 45;
                }
                
                fixed target_gz = golf_get_ground_z_fixed(gs, gs->bev_cart.x, gs->bev_cart.y);
                fixed z_diff = target_gz - gs->bev_cart.current_z;
                fixed z_step = TO_FIXED(3);
                if (z_diff > z_step) gs->bev_cart.current_z += z_step;
                else if (z_diff < -z_step) gs->bev_cart.current_z -= z_step;
                else gs->bev_cart.current_z = target_gz;
            }
        } else if (gs->bev_cart.state == BEV_STATE_DRINKING) {
            if (gs->bev_cart.interaction_timer > 0) {
                gs->bev_cart.interaction_timer--;
                gs->golfer.drink_timer = gs->bev_cart.interaction_timer;
            } else {
                /* Finished drink -> epic burp! */
                gs->bev_cart.state = BEV_STATE_BURPING;
                gs->bev_cart.interaction_timer = 60;
                gs->audio_event = AUDIO_EVT_BURP;
                set_banner(gs, "*BUUURRRRRP!* 'EXCUSE ME!'", 90);
            }
        } else if (gs->bev_cart.state == BEV_STATE_BURPING) {
            if (gs->bev_cart.interaction_timer > 0) {
                gs->bev_cart.interaction_timer--;
            } else {
                /* Burp finished! Player resumes address so shot continues */
                gs->golfer.state = GOLFER_STATE_READY;
                gs->bev_cart.state = BEV_STATE_DRIVING;
                gs->bev_cart.speed = 2200;
                gs->bev_cart.interaction_cooldown = 1800; /* 30-second cooldown */
                /* Cart drives away toward clubhouse or tee */
                int dest_gx = (gs->has_clubhouse) ? gs->clubhouse_gx : gs->tee_gx;
                int dest_gy = (gs->has_clubhouse) ? gs->clubhouse_gy : gs->tee_gy;
                gs->bev_cart.target_x = TO_FIXED(dest_gx) + FIXED_HALF;
                gs->bev_cart.target_y = TO_FIXED(dest_gy) + FIXED_HALF;
                set_banner(gs, "BEVERAGE CART DRIVES AWAY! PLAY ON!", 90);
            }
        } else if (gs->bev_cart.state == BEV_STATE_DRIVING) {
            fixed dx = gs->bev_cart.target_x - gs->bev_cart.x;
            fixed dy = gs->bev_cart.target_y - gs->bev_cart.y;
            fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
            
            if (dist < TO_FIXED(1)) {
                /* Arrived at waypoint! Pause to service golfers/spectators */
                gs->bev_cart.state = BEV_STATE_SERVICING;
                gs->bev_cart.wait_timer = 120 + (core_rand() % 120); /* 2-4 seconds pause */
            } else {
                uint8_t base_a = fixed_atan2(dy, dx);
                static const int8_t steer_offs[5] = { 0, 32, -32, 64, -64 };
                bool moved = false;
                for (int si = 0; si < 5; ++si) {
                    uint8_t try_a = (uint8_t)(base_a + steer_offs[si]);
                    fixed nx = gs->bev_cart.x + FMUL(gs->bev_cart.speed, fixed_cos(try_a));
                    fixed ny = gs->bev_cart.y + FMUL(gs->bev_cart.speed, fixed_sin(try_a));
                    int gx_n = FROM_FIXED(nx), gy_n = FROM_FIXED(ny);
                    if (gx_n >= 1 && gx_n < active_gw(gs) - 1 && gy_n >= 1 && gy_n < active_gh(gs) - 1) {
                        uint8_t sf = gs->grid[gx_n][gy_n].surface;
                        if (sf != SURF_WATER && sf != SURF_SAND && sf != SURF_GREEN) {
                            gs->bev_cart.facing_angle = try_a;
                            gs->bev_cart.x = nx;
                            gs->bev_cart.y = ny;
                            moved = true;
                            break;
                        }
                    }
                }
                if (!moved) {
                    gs->bev_cart.state = BEV_STATE_SERVICING;
                    gs->bev_cart.wait_timer = 30;
                }
                
                fixed target_gz = golf_get_ground_z_fixed(gs, gs->bev_cart.x, gs->bev_cart.y);
                fixed z_diff = target_gz - gs->bev_cart.current_z;
                fixed z_step = TO_FIXED(3);
                if (z_diff > z_step) gs->bev_cart.current_z += z_step;
                else if (z_diff < -z_step) gs->bev_cart.current_z -= z_step;
                else gs->bev_cart.current_z = target_gz;
            }
        } else if (gs->bev_cart.state == BEV_STATE_SERVICING) {
            if (gs->bev_cart.wait_timer > 0) {
                gs->bev_cart.wait_timer--;
            } else {
                /* Pick new destination waypoint across the course */
                int way_choice = core_rand() % 4;
                int dest_gx = gs->tee_gx;
                int dest_gy = gs->tee_gy;
                
                if (way_choice == 0) {
                    /* Near tee box */
                    dest_gx = gs->tee_gx + ((int)(core_rand() % 5) - 2);
                    dest_gy = gs->tee_gy + ((int)(core_rand() % 5) - 2);
                } else if (way_choice == 1) {
                    /* Mid-fairway corridor */
                    dest_gx = (gs->tee_gx + gs->pin_gx) / 2 + ((int)(core_rand() % 7) - 3);
                    dest_gy = (gs->tee_gy + gs->pin_gy) / 2 + ((int)(core_rand() % 7) - 3);
                } else if (way_choice == 2) {
                    /* Near putting green */
                    dest_gx = gs->pin_gx + 3 + ((int)(core_rand() % 4) - 2);
                    dest_gy = gs->pin_gy + 3 + ((int)(core_rand() % 4) - 2);
                } else {
                    /* Near clubhouse */
                    if (gs->has_clubhouse) {
                        dest_gx = gs->clubhouse_gx + 2 + ((int)(core_rand() % 3));
                        dest_gy = gs->clubhouse_gy + 3 + ((int)(core_rand() % 3));
                    } else {
                        dest_gx = gs->tee_gx - 3;
                        dest_gy = gs->tee_gy - 4;
                    }
                }
                
                if (dest_gx < 2) dest_gx = 2;
                if (dest_gx >= GRID_W - 2) dest_gx = GRID_W - 3;
                if (dest_gy < 2) dest_gy = 2;
                if (dest_gy >= GRID_H - 2) dest_gy = GRID_H - 3;
                
                /* Avoid water hazard */
                if (gs->grid[dest_gx][dest_gy].surface != SURF_WATER) {
                    gs->bev_cart.target_x = TO_FIXED(dest_gx) + FIXED_HALF;
                    gs->bev_cart.target_y = TO_FIXED(dest_gy) + FIXED_HALF;
                    gs->bev_cart.state = BEV_STATE_DRIVING;
                }
            }
        }
    }
    
    /* 7. Gopher / Raver / Zombie Entity Simulation */
    if (gs->mode == MODE_PLAY) {
        if (gs->gopher.state == GOPHER_STATE_HIDDEN) {
            if (gs->gopher.pop_cooldown > 0) {
                gs->gopher.pop_cooldown--;
            }
            if (gs->gopher.pop_cooldown <= 0) {
                int gx = 0, gy = 0;
                bool found = false;
                for (int attempts = 0; attempts < 30; ++attempts) {
                    int t_step = core_rand() % 100;
                    int cand_gx = gs->tee_gx + ((gs->pin_gx - gs->tee_gx) * t_step) / 100 + ((int)(core_rand() % 9) - 4);
                    int cand_gy = gs->tee_gy + ((gs->pin_gy - gs->tee_gy) * t_step) / 100 + ((int)(core_rand() % 9) - 4);
                    
                    if (cand_gx >= 2 && cand_gx < GRID_W - 2 && cand_gy >= 2 && cand_gy < GRID_H - 2) {
                        SurfaceType s = gs->grid[cand_gx][cand_gy].surface;
                        FeatureType f = gs->grid[cand_gx][cand_gy].feature;
                        if ((s == SURF_FAIRWAY || s == SURF_ROUGH || s == SURF_GREEN) &&
                            f != FEAT_CLUBHOUSE && f != FEAT_ROCK && gs->grid[cand_gx][cand_gy].elevation > 0) {
                            gx = cand_gx;
                            gy = cand_gy;
                            found = true;
                            break;
                        }
                    }
                }
                
                if (found) {
                    gs->gopher.gx = gx;
                    gs->gopher.gy = gy;
                    gs->gopher.x = TO_FIXED(gx) + FIXED_HALF;
                    gs->gopher.y = TO_FIXED(gy) + FIXED_HALF;
                    gs->gopher.current_z = golf_get_ground_z_fixed(gs, gs->gopher.x, gs->gopher.y);
                    gs->gopher.state = GOPHER_STATE_POPPING_UP;
                    gs->gopher.visible = true;
                    gs->gopher.anim_frame = 0;
                    gs->gopher.timer = 0;
                    gs->gopher_encounter_count++;
                    
                    if (gs->theme == THEME_VALKENVANIA) {
                        gs->audio_event = AUDIO_EVT_ZOMBIE;
                        set_banner(gs, "A ZOMBIE CLAWS ITS WAY UP FROM THE GRAVE!", 180);
                    } else if (gs->theme == THEME_LA_PLAYA) {
                        gs->audio_event = AUDIO_EVT_GOPHER_CHUCKLE;
                        gs->grid[gx][gy].surface = SURF_SAND; /* Raver tramples ground to dirt */
                        set_banner(gs, "A DANCING RAVER APPEARS AND TRAMPLES THE GROUND TO DIRT!", 180);
                    } else {
                        gs->audio_event = AUDIO_EVT_GOPHER_CHUCKLE;
                    }
                    
                    /* Leave a permanent gopher hole hazard at this spot for Bushwood */
                    if (gs->theme == THEME_BUSHWOOD) {
                        bool already_has_hole = false;
                        for (int i = 0; i < gs->gopher.hole_count; ++i) {
                            if (gs->gopher.holes[i].gx == gx && gs->gopher.holes[i].gy == gy) {
                                already_has_hole = true;
                                break;
                            }
                        }
                        if (!already_has_hole) {
                            int h_idx = gs->gopher.hole_count;
                            if (h_idx >= MAX_GOPHER_HOLES) {
                                h_idx = core_rand() % MAX_GOPHER_HOLES;
                            } else {
                                gs->gopher.hole_count++;
                            }
                            gs->gopher.holes[h_idx].gx = gx;
                            gs->gopher.holes[h_idx].gy = gy;
                            gs->gopher.holes[h_idx].current_z = gs->gopher.current_z;
                            gs->gopher.holes[h_idx].active = true;
                        }
                    }
                } else {
                    gs->gopher.pop_cooldown = 600;
                }
            }
        } else if (gs->gopher.state == GOPHER_STATE_POPPING_UP) {
            gs->gopher.timer++;
            gs->gopher.anim_frame = (gs->gopher.timer / 10);
            if (gs->gopher.timer >= 20) {
                gs->gopher.state = GOPHER_STATE_TAUNTING;
                gs->gopher.timer = 0;
            }
        } else if (gs->gopher.state == GOPHER_STATE_TAUNTING) {
            gs->gopher.timer++;
            gs->gopher.anim_frame = (gs->gopher.timer / 10) % 4;
            
            if (gs->theme == THEME_LA_PLAYA) {
                /* Raver dancing, tramples current square */
                int rgx = gs->gopher.gx;
                int rgy = gs->gopher.gy;
                if (rgx >= 0 && rgx < GRID_W && rgy >= 0 && rgy < GRID_H) {
                    if (gs->grid[rgx][rgy].surface == SURF_FAIRWAY || gs->grid[rgx][rgy].surface == SURF_ROUGH) {
                        gs->grid[rgx][rgy].surface = SURF_SAND;
                    }
                }
                
                if (gs->gopher.timer >= 160 && gs->raver_passed_out_timer == 0) {
                    gs->raver_passed_out_timer = 180; /* Raver passes out! Zzz */
                }
                if (gs->raver_passed_out_timer > 0) {
                    gs->raver_passed_out_timer--;
                    if (gs->raver_passed_out_timer == 1) {
                        /* Wakes up and tramples another square! */
                        int n_gx = rgx + (int)(core_rand() % 3) - 1;
                        int n_gy = rgy + (int)(core_rand() % 3) - 1;
                        if (n_gx >= 2 && n_gx < GRID_W - 2 && n_gy >= 2 && n_gy < GRID_H - 2) {
                            gs->gopher.gx = n_gx;
                            gs->gopher.gy = n_gy;
                            gs->gopher.x = TO_FIXED(n_gx) + FIXED_HALF;
                            gs->gopher.y = TO_FIXED(n_gy) + FIXED_HALF;
                            gs->grid[n_gx][n_gy].surface = SURF_SAND;
                            set_banner(gs, "RAVER WAKES UP & TRAMPLES ANOTHER SQUARE!", 180);
                        }
                        gs->gopher.state = GOPHER_STATE_RETREATING;
                        gs->gopher.timer = 0;
                    }
                }
            } else if (gs->theme == THEME_VALKENVANIA) {
                /* Zombie wanders and chases caddy if hit */
                if (gs->gopher.timer % 30 == 0) {
                    int w_dx = (int)(core_rand() % 3) - 1;
                    int w_dy = (int)(core_rand() % 3) - 1;
                    gs->gopher.x += w_dx * 9830;
                    gs->gopher.y += w_dy * 9830;
                    gs->gopher.gx = FROM_FIXED(gs->gopher.x);
                    gs->gopher.gy = FROM_FIXED(gs->gopher.y);
                    gs->gopher.current_z = golf_get_ground_z_fixed(gs, gs->gopher.x, gs->gopher.y);
                }
                
                fixed bdx = gs->ball.x - gs->gopher.x;
                fixed bdy = gs->ball.y - gs->gopher.y;
                fixed bdist2 = FMUL(bdx, bdx) + FMUL(bdy, bdy);
                
                fixed pdx = gs->golfer.x - gs->gopher.x;
                fixed pdy = gs->golfer.y - gs->gopher.y;
                fixed pdist2 = FMUL(pdx, pdx) + FMUL(pdy, pdy);
                
                bool ball_touch = (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_ROLLING || gs->ball.state == BALL_BOUNCING) && (bdist2 < TO_FIXED(2));
                bool player_touch = (pdist2 < (TO_FIXED(15) / 10));
                
                if (ball_touch || player_touch) {
                    fixed cdx = gs->caddy.x - gs->gopher.x;
                    fixed cdy = gs->caddy.y - gs->gopher.y;
                    fixed cdist = fixed_sqrt(FMUL(cdx, cdx) + FMUL(cdy, cdy));
                    if (cdist < (TO_FIXED(6) / 10)) {
                        gs->caddy_eaten = true;
                        gs->caddy_eaten_timer = 360;
                        gs->audio_event = AUDIO_EVT_ZOMBIE;
                        set_banner(gs, "THE ZOMBIE ATE YOUR CADDY! NO CLUB ADVICE!", 240);
                        gs->gopher.state = GOPHER_STATE_RETREATING;
                        gs->gopher.timer = 0;
                    } else if (cdist > 0) {
                        gs->gopher.x += FDIV(FMUL(cdx, TO_FIXED(8) / 100), cdist);
                        gs->gopher.y += FDIV(FMUL(cdy, TO_FIXED(8) / 100), cdist);
                        gs->gopher.current_z = golf_get_ground_z_fixed(gs, gs->gopher.x, gs->gopher.y);
                    }
                }
                
                if (gs->gopher.timer >= 240) {
                    gs->gopher.state = GOPHER_STATE_RETREATING;
                    gs->gopher.timer = 0;
                }
            } else {
                /* Bushwood Gopher */
                if (gs->gopher.timer >= 180) {
                    gs->gopher.state = GOPHER_STATE_RETREATING;
                    gs->gopher.timer = 0;
                }
            }
        } else if (gs->gopher.state == GOPHER_STATE_RETREATING) {
            gs->gopher.timer++;
            gs->gopher.anim_frame = 1 - (gs->gopher.timer / 10);
            if (gs->gopher.timer >= 20) {
                gs->gopher.state = GOPHER_STATE_HIDDEN;
                gs->gopher.visible = false;
                gs->gopher.timer = 0;
                gs->gopher.pop_cooldown = 3600 + (core_rand() % 2400); /* 60 to 100 seconds */
            }
        }
    }
    
    /* 8. Carl / Police Cop / Ash Williams Nemesis Simulation */
    if (gs->mode == MODE_PLAY) {
        if (gs->carl_cooldown > 0) {
            gs->carl_cooldown--;
        }
        
        if (!gs->carl.active && gs->carl_cooldown <= 0 && (core_rand() % 20 == 0) &&
            gs->gopher.state >= GOPHER_STATE_POPPING_UP && gs->gopher.state <= GOPHER_STATE_RETREATING) {
            
            int tgx = gs->gopher.gx;
            int tgy = gs->gopher.gy;
            
            bool safe_from_tee = (abs(tgx - gs->tee_gx) >= 4 || abs(tgy - gs->tee_gy) >= 4);
            bool safe_from_pin = (abs(tgx - gs->pin_gx) >= 4 || abs(tgy - gs->pin_gy) >= 4);
            bool safe_from_bounds = (tgx >= 3 && tgx < GRID_W - 3 && tgy >= 3 && tgy < GRID_H - 3);
            
            if (safe_from_tee && safe_from_pin && safe_from_bounds) {
                gs->carl.active = true;
                gs->carl.target_gx = tgx;
                gs->carl.target_gy = tgy;
                gs->carl.triggered_effect = false;
                gs->carl.timer = 0;
                gs->carl.anim_frame = 0;
                gs->gopher_encounter_count = 0;
                gs->carl_cooldown = 3600; /* 60 seconds */
                
                if (gs->theme == THEME_LA_PLAYA) {
                    gs->carl.attack_type = CARL_ATTACK_HOSE;
                    gs->audio_event = AUDIO_EVT_SIREN;
                } else {
                    gs->carl.attack_type = (core_rand() % 2 == 0) ? CARL_ATTACK_DYNAMITE : CARL_ATTACK_HOSE;
                }
                
                int off_x = (tgx < GRID_W / 2) ? 3 : -3;
                int off_y = (tgy < GRID_H / 2) ? 3 : -3;
                gs->carl.start_x = TO_FIXED(tgx + off_x) + FIXED_HALF;
                gs->carl.start_y = TO_FIXED(tgy + off_y) + FIXED_HALF;
                gs->carl.x = gs->carl.start_x;
                gs->carl.y = gs->carl.start_y;
                gs->carl.current_z = golf_get_ground_z_fixed(gs, gs->carl.x, gs->carl.y);
                
                gs->carl.plunger_x = TO_FIXED(tgx) + FIXED_HALF + TO_FIXED(off_x * 6 / 10);
                gs->carl.plunger_y = TO_FIXED(tgy) + FIXED_HALF + TO_FIXED(off_y * 6 / 10);
                
                gs->carl.state = CARL_STATE_APPROACHING;
            }
        }
        
        if (gs->carl.active) {
            gs->carl.timer++;
            
            switch (gs->carl.state) {
                case CARL_STATE_APPROACHING: {
                    fixed dest_x = TO_FIXED(gs->carl.target_gx) + FIXED_HALF;
                    fixed dest_y = TO_FIXED(gs->carl.target_gy) + FIXED_HALF;
                    fixed dx = dest_x - gs->carl.x;
                    fixed dy = dest_y - gs->carl.y;
                    fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                    fixed step = (gs->theme == THEME_LA_PLAYA) ? (TO_FIXED(8) / 100) : (TO_FIXED(5) / 100);
                    
                    if (dist <= step || gs->carl.timer >= 120) {
                        gs->carl.x = dest_x;
                        gs->carl.y = dest_y;
                        gs->carl.timer = 0;
                        
                        if (gs->theme == THEME_LA_PLAYA) {
                            /* Cop catches Raver! */
                            gs->gopher.state = GOPHER_STATE_HIDDEN;
                            gs->gopher.visible = false;
                            gs->audio_event = AUDIO_EVT_SIREN;
                            set_banner(gs, "OFFICER: 'PARTY OVER!' RAVER ARRESTED ON POLICE GOLF CART!", 240);
                            gs->carl.state = CARL_STATE_LEAVING;
                        } else if (gs->theme == THEME_VALKENVANIA) {
                            /* Ash Williams attacks Zombie */
                            gs->gopher.state = GOPHER_STATE_HIDDEN;
                            gs->gopher.visible = false;
                            if (core_rand() % 2 == 0) {
                                gs->audio_event = AUDIO_EVT_SHOTGUN;
                                set_banner(gs, "ASH: 'THIS IS MY BOOMSTICK!' ZOMBIE ANNIHILATED!", 240);
                            } else {
                                gs->audio_event = AUDIO_EVT_CHAINSAW;
                                set_banner(gs, "ASH: 'GROOVY!' ZOMBIE CHAINSAWED IN HALF!", 240);
                            }
                            gs->carl.state = CARL_STATE_CELEBRATING;
                        } else {
                            if (gs->carl.attack_type == CARL_ATTACK_DYNAMITE) {
                                gs->carl.state = CARL_STATE_DYNAMITE_PLANT;
                            } else {
                                gs->carl.state = CARL_STATE_HOSE_SPRAY;
                                gs->audio_event = AUDIO_EVT_CARL_HOSE;
                            }
                        }
                    } else {
                        gs->carl.facing_angle = fixed_atan2(dy, dx);
                        gs->carl.x += FDIV(FMUL(dx, step), dist);
                        gs->carl.y += FDIV(FMUL(dy, step), dist);
                        gs->carl.current_z = golf_get_ground_z_fixed(gs, gs->carl.x, gs->carl.y);
                        gs->carl.anim_frame = (gs->carl.timer / 8) % 4;
                    }
                    break;
                }
                
                case CARL_STATE_DYNAMITE_PLANT: {
                    gs->carl.anim_frame = (gs->carl.timer / 15) % 2;
                    if (gs->carl.timer >= 35) {
                        gs->carl.state = CARL_STATE_DYNAMITE_PLUNGE;
                        gs->carl.timer = 0;
                    }
                    break;
                }
                
                case CARL_STATE_DYNAMITE_PLUNGE: {
                    gs->carl.anim_frame = (gs->carl.timer < 14) ? 0 : 1;
                    if (gs->carl.timer == 14 && !gs->carl.triggered_effect) {
                        gs->carl.triggered_effect = true;
                        gs->audio_event = AUDIO_EVT_CARL_EXPLOSION;
                        gs->voice_cue = 100 + (int32_t)(core_rand() % 3);
                        strncpy(gs->carl_speech, "Cinderella story! BOOM!", sizeof(gs->carl_speech) - 1);
                        gs->carl_speech_timer = 160;
                        int tgx = gs->carl.target_gx;
                        int tgy = gs->carl.target_gy;
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                int cx = tgx + dx, cy = tgy + dy;
                                if (cx >= 1 && cx < GRID_W - 1 && cy >= 1 && cy < GRID_H - 1) {
                                    if (abs(cx - gs->tee_gx) <= 2 && abs(cy - gs->tee_gy) <= 2) continue;
                                    if (abs(cx - gs->pin_gx) <= 2 && abs(cy - gs->pin_gy) <= 2) continue;
                                    if (gs->grid[cx][cy].surface == SURF_GREEN || gs->grid[cx][cy].surface == SURF_TEE) continue;
                                    if (gs->grid[cx][cy].feature == FEAT_CLUBHOUSE) continue;
                                    gs->grid[cx][cy].feature = FEAT_NONE;
                                    gs->grid[cx][cy].surface = (dx == 0 && dy == 0) ? SURF_SAND : SURF_ROUGH;
                                }
                            }
                        }
                        golf_update_autotile_masks(gs);
                        set_banner(gs, "CARL SPACKLER: 'CINDERELLA STORY!' DYNAMITE CRATER CREATED! lol", 240);
                    }
                    if (gs->carl.timer >= 70) {
                        gs->carl.state = CARL_STATE_CELEBRATING;
                        gs->carl.timer = 0;
                    }
                    break;
                }
                
                case CARL_STATE_HOSE_SPRAY: {
                    gs->carl.anim_frame = (gs->carl.timer / 6) % 2;
                    if (gs->carl.timer == 45) gs->audio_event = AUDIO_EVT_CARL_HOSE;
                    if (gs->carl.timer == 50 && !gs->carl.triggered_effect) {
                        gs->carl.triggered_effect = true;
                        int tgx = gs->carl.target_gx;
                        int tgy = gs->carl.target_gy;
                        for (int dy = -1; dy <= 1; ++dy) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                int cx = tgx + dx, cy = tgy + dy;
                                if (cx >= 1 && cx < GRID_W - 1 && cy >= 1 && cy < GRID_H - 1) {
                                    if (abs(cx - gs->tee_gx) <= 2 && abs(cy - gs->tee_gy) <= 2) continue;
                                    if (abs(cx - gs->pin_gx) <= 2 && abs(cy - gs->pin_gy) <= 2) continue;
                                    if (gs->grid[cx][cy].surface == SURF_GREEN || gs->grid[cx][cy].surface == SURF_TEE) continue;
                                    if (gs->grid[cx][cy].feature == FEAT_CLUBHOUSE) continue;
                                    gs->grid[cx][cy].feature = FEAT_NONE;
                                    if (abs(dx) + abs(dy) <= 1) gs->grid[cx][cy].surface = SURF_WATER;
                                }
                            }
                        }
                        golf_update_autotile_masks(gs);
                        set_banner(gs, "CARL SPACKLER: 'IN THE HOLE!' HOSE FLOODED A WATER HAZARD! lol", 240);
                    }
                    if (gs->carl.timer >= 95) {
                        gs->carl.state = CARL_STATE_CELEBRATING;
                        gs->carl.timer = 0;
                    }
                    break;
                }
                
                case CARL_STATE_CELEBRATING: {
                    gs->carl.anim_frame = (gs->carl.timer / 12) % 2;
                    if (gs->carl.timer >= 85) {
                        gs->carl.state = CARL_STATE_LEAVING;
                        gs->carl.timer = 0;
                    }
                    break;
                }
                
                case CARL_STATE_LEAVING: {
                    fixed dest_x = gs->carl.start_x;
                    fixed dest_y = gs->carl.start_y;
                    fixed dx = dest_x - gs->carl.x;
                    fixed dy = dest_y - gs->carl.y;
                    fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                    fixed step = (TO_FIXED(7) / 100);
                    if (dist <= step || gs->carl.timer >= 100) {
                        gs->carl.state = CARL_STATE_INACTIVE;
                        gs->carl.active = false;
                        gs->carl.timer = 0;
                    } else {
                        gs->carl.facing_angle = fixed_atan2(dy, dx);
                        gs->carl.x += FDIV(FMUL(dx, step), dist);
                        gs->carl.y += FDIV(FMUL(dy, step), dist);
                        gs->carl.current_z = golf_get_ground_z_fixed(gs, gs->carl.x, gs->carl.y);
                        gs->carl.anim_frame = (gs->carl.timer / 8) % 4;
                    }
                    break;
                }
                
                default:
                    gs->carl.state = CARL_STATE_INACTIVE;
                    gs->carl.active = false;
                    break;
            }
        }
    }
    
    /* 9. Tumbleweeds Simulation for La Playa Theme */
    if (gs->mode == MODE_PLAY && gs->theme == THEME_LA_PLAYA) {
        int32_t gw = active_gw(gs), gh = active_gh(gs);
        for (int i = 0; i < MAX_TUMBLEWEEDS; ++i) {
            TumbleweedEntity *tw = &gs->tumbleweeds[i];
            if (!tw->active) {
                if (core_rand() % 1200 == 0) {
                    tw->active = true;
                    tw->x = 0;
                    tw->y = TO_FIXED(core_rand() % gh) + FIXED_HALF;
                    tw->vx = (TO_FIXED(4) / 100) + (core_rand() % 4) * (TO_FIXED(1) / 100);
                    tw->vy = (TO_FIXED(1) / 100) + (core_rand() % 3) * (TO_FIXED(1) / 100);
                    tw->current_z = golf_get_ground_z_fixed(gs, tw->x, tw->y);
                    tw->rotation = 0;
                    tw->stuck = false;
                }
            } else if (!tw->stuck) {
                tw->x += tw->vx;
                tw->y += tw->vy;
                tw->rotation = (tw->rotation + 8) % 360;
                
                if (tw->x >= TO_FIXED(gw) || tw->y >= TO_FIXED(gh)) {
                    tw->active = false;
                } else {
                    int tgx = FROM_FIXED(tw->x);
                    int tgy = FROM_FIXED(tw->y);
                    if (tgx >= 0 && tgx < gw && tgy >= 0 && tgy < gh) {
                        FeatureType f = gs->grid[tgx][tgy].feature;
                        if (f == FEAT_PINE || f == FEAT_OAK || f == FEAT_PALM || f == FEAT_ROCK) {
                            tw->stuck = true; /* Piled up on tree or boulder! */
                        }
                    }
                }
            }
        }
    }
    
    /* 10. Sea Monster Simulation for Nocturnal Green Theme */
    if (gs->mode == MODE_PLAY && gs->theme == THEME_VALKENVANIA) {
        int32_t gw = active_gw(gs), gh = active_gh(gs);
        if (gs->sea_monster.timer > 0) {
            gs->sea_monster.timer--;
        }
        if (gs->sea_monster.timer == 0) {
            int found_wx = -1, found_wy = -1;
            for (int a = 0; a < 20; ++a) {
                int wx = core_rand() % gw;
                int wy = 10 + (core_rand() % (gh - 20));
                if (gs->grid[wx][wy].surface == SURF_WATER) {
                    found_wx = wx; found_wy = wy;
                    break;
                }
            }
            if (found_wx >= 0) {
                gs->sea_monster.active = true;
                gs->sea_monster.state = 1; /* Eyes and head peeking out */
                gs->sea_monster.x = TO_FIXED(found_wx) + FIXED_HALF;
                gs->sea_monster.y = TO_FIXED(found_wy) + FIXED_HALF;
                gs->sea_monster.current_z = golf_get_ground_z_fixed(gs, gs->sea_monster.x, gs->sea_monster.y);
                gs->sea_monster.timer = 180;
            } else {
                gs->sea_monster.timer = 600;
            }
        } else if (gs->sea_monster.state == 1 && gs->sea_monster.timer <= 1) {
            gs->sea_monster.active = false;
            gs->sea_monster.state = 0;
            gs->sea_monster.timer = 2400 + (core_rand() % 1800);
        }
        
        /* Rare sea monster appendage swipe: ONLY when ball came to rest right at water's edge */
        if (gs->ball.state == BALL_IDLE && gs->sea_monster.state == 0 && gs->strokes > 0) {
            int bgx = FROM_FIXED(gs->ball.x);
            int bgy = FROM_FIXED(gs->ball.y);
            bool near_water = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    int wx = bgx + dx, wy = bgy + dy;
                    if (wx >= 0 && wx < GRID_W && wy >= 0 && wy < GRID_H) {
                        if (gs->grid[wx][wy].surface == SURF_WATER) near_water = true;
                    }
                }
            }
            if (near_water && (core_rand() % 20 == 0)) {
                gs->sea_monster.active = true;
                gs->sea_monster.state = 2; /* Tentacle swipe! */
                gs->sea_monster.x = gs->ball.x;
                gs->sea_monster.y = gs->ball.y;
                gs->sea_monster.current_z = gs->ball.ground_z;
                gs->sea_monster.timer = 90;
                gs->ball.state = BALL_WATER;
                gs->strokes++;
                gs->audio_event = AUDIO_EVT_SEAMONSTER;
                set_banner(gs, "A LOCH NESS LEVIATHAN SWIPES YOUR BALL INTO THE DEPTHS!", 240);
            }
        } else if (gs->sea_monster.state == 2) {
            if (gs->sea_monster.timer > 0) gs->sea_monster.timer--;
            else {
                gs->sea_monster.state = 0;
                gs->sea_monster.active = false;
                gs->sea_monster.timer = 2400 + (core_rand() % 1800);
            }
        }
    }
    
    /* 11. Ranger Patrol & Scolding Simulation for Sneak On Mode */
    if (gs->mode == MODE_PLAY && gs->is_sneak_on && gs->ranger.active) {
        if (gs->ranger.cooldown > 0) {
            gs->ranger.cooldown--;
        }
        
        if (gs->ranger.state == RANGER_STATE_PATROLLING) {
            fixed rdx = gs->ranger.target_x - gs->ranger.x;
            fixed rdy = gs->ranger.target_y - gs->ranger.y;
            fixed rdist = fixed_sqrt(FMUL(rdx, rdx) + FMUL(rdy, rdy));
            if (rdist < FIXED_HALF) {
                /* Pick a patrol waypoint along outer perimeters / rough edges */
                int32_t gw = active_gw(gs), gh = active_gh(gs);
                int side = core_rand() % 4;
                int rgx = 4, rgy = 4;
                if (side == 0) { rgx = 3 + (core_rand() % 6); rgy = 6 + (core_rand() % (gh - 12)); }
                else if (side == 1) { rgx = gw - 9 + (core_rand() % 6); rgy = 6 + (core_rand() % (gh - 12)); }
                else if (side == 2) { rgx = 6 + (core_rand() % (gw - 12)); rgy = 3 + (core_rand() % 6); }
                else { rgx = 6 + (core_rand() % (gw - 12)); rgy = gh - 9 + (core_rand() % 6); }
                
                gs->ranger.target_x = TO_FIXED(rgx) + FIXED_HALF;
                gs->ranger.target_y = TO_FIXED(rgy) + FIXED_HALF;
                gs->ranger.facing_angle = fixed_atan2(gs->ranger.target_y - gs->ranger.y, gs->ranger.target_x - gs->ranger.x);
            } else {
                fixed step = gs->ranger.speed;
                gs->ranger.x += FDIV(FMUL(rdx, step), rdist);
                gs->ranger.y += FDIV(FMUL(rdy, step), rdist);
                gs->ranger.facing_angle = fixed_atan2(rdy, rdx);
                gs->ranger.current_z = golf_get_ground_z_fixed(gs, gs->ranger.x, gs->ranger.y);
            }
            
            fixed bdx = gs->ball.x - gs->ranger.x;
            fixed bdy = gs->ball.y - gs->ranger.y;
            fixed bdist = fixed_sqrt(FMUL(bdx, bdx) + FMUL(bdy, bdy));
            
            fixed gdx = gs->golfer.x - gs->ranger.x;
            fixed gdy = gs->golfer.y - gs->ranger.y;
            fixed gdist = fixed_sqrt(FMUL(gdx, gdx) + FMUL(gdy, gdy));
            
            bool ball_hit = (gs->ball.state == BALL_IN_FLIGHT || gs->ball.state == BALL_ROLLING || gs->ball.state == BALL_BOUNCING) && (bdist < (TO_FIXED(9) / 10));
            bool golfer_hit = (gdist < (TO_FIXED(9) / 10));
            
            if (gs->ranger.cooldown <= 0 && (ball_hit || golfer_hit)) {
                /* User request: catch only ~1 in 20 times (5%) */
                if (core_rand() % 20 == 0) {
                    golf_reset_ball_to_tee(gs);
                    golf_golfer_arrive_at_ball(gs);
                    gs->ranger.state = RANGER_STATE_SCOLDING;
                    gs->ranger.speech_timer = 180;
                    gs->ranger.cooldown = 1800; /* 30 seconds immunity */
                    
                    /* Send ranger driving away from the tee */
                    gs->ranger.target_x = TO_FIXED(GRID_W - 6) + FIXED_HALF;
                    gs->ranger.target_y = TO_FIXED(GRID_H - 6) + FIXED_HALF;
                    
                    const char *r_msgs[3] = {
                        "RANGER: 'HEY! NO SNEAKING ON BUSHWOOD! BACK TO TEE #1!'",
                        "RANGER: 'MEMBERS ONLY! YOU GET OFF MY COURSE!'",
                        "RANGER: 'CAUGHT YOU! TEE OFF LEGALLY OR GET ESCORTED OFF!'"
                    };
                    strncpy(gs->ranger.speech_msg, r_msgs[core_rand() % 3], sizeof(gs->ranger.speech_msg) - 1);
                    set_banner(gs, gs->ranger.speech_msg, 240);
                } else {
                    /* 95%: Ranger doesn't catch you, just drives by with warning shout */
                    gs->ranger.cooldown = 900; /* 15 seconds immunity */
                    const char *warn_msgs[3] = {
                        "RANGER: 'KEEP PACE! 4 HOURS OR LESS!'",
                        "RANGER: 'WATCH OUT FOR MY CART!'",
                        "RANGER: 'KEEP THOSE TIRES OFF THE GREEN!'"
                    };
                    strncpy(gs->ranger.speech_msg, warn_msgs[core_rand() % 3], sizeof(gs->ranger.speech_msg) - 1);
                    gs->ranger.speech_timer = 90;
                }
            }
        } else if (gs->ranger.state == RANGER_STATE_SCOLDING) {
            if (gs->ranger.speech_timer > 0) {
                gs->ranger.speech_timer--;
            } else {
                gs->ranger.state = RANGER_STATE_PATROLLING;
            }
        }
    }

    /* 12. Update Living AI Rival Golfers, Caddy Shack Crew, Festival Crowd & SimGolf Resort Tycoon */
    update_rivals(gs);
    if ((gs->mode == MODE_PLAY || gs->mode == MODE_BUILD) && gs->sim_speed > 0) {
        if (gs->mode == MODE_PLAY) {
            update_caddy_shack(gs);
            update_festival_goers(gs);
        }
#if !defined(GBA_BUILD)
        update_simgolf_tycoon(gs);
#endif
    }
}

void golf_golfer_arrive_at_ball(GolfState *gs) {
    gs->golfer.x = gs->ball.x;
    gs->golfer.y = gs->ball.y;
    gs->golfer.current_z = gs->ball.ground_z;
    gs->golfer.target_x = gs->ball.x;
    gs->golfer.target_y = gs->ball.y;
    gs->golfer.state = GOLFER_STATE_READY;
    gs->golfer.walk_anim_frame = 0;
    gs->golfer.facing_angle = gs->aim_angle;
    gs->lie_quality_pct = golf_get_lie_quality_pct(gs->ball.current_surf);
    const ClubData *cd = golf_get_club_data(gs->current_club);
    if (cd && cd->nominal_yards > 0 && gs->aim_distance_yds > 0) {
        int32_t pct = (gs->aim_distance_yds * 100) / cd->nominal_yards;
        if (pct < 25) pct = 25;
        if (pct > 105) pct = 105;
        gs->target_power_pct = pct;
    }
    /* Stay in 3D Behind-The-Player Links mode across shots until hole completion or explicit Overview exit! */
    if (gs->play_cam_mode == PLAY_CAM_LINKS_3D && !gs->hole_completed) {
        gs->shooting_mode = true;
        gs->aim_planted = true;
    } else {
        gs->shooting_mode = false;
        gs->aim_planted = false;
    }

    gs->caddy.state = CADDY_STATE_READY;
    gs->caddy.facing_angle = gs->aim_angle;
}

int golf_get_water_proximity(const GolfState *gs, fixed view_x, fixed view_y) {
    int32_t cx = FROM_FIXED(view_x);
    int32_t cy = FROM_FIXED(view_y);
    int min_dist_sq = 999999;
    
    for (int dy = -10; dy <= 10; ++dy) {
        for (int dx = -10; dx <= 10; ++dx) {
            int gx = cx + dx;
            int gy = cy + dy;
            if (gx >= 0 && gx < GRID_W && gy >= 0 && gy < GRID_H) {
                if (gs->grid[gx][gy].surface == SURF_WATER) {
                    int d2 = dx * dx + dy * dy;
                    if (d2 < min_dist_sq) min_dist_sq = d2;
                }
            }
        }
    }
    
    if (min_dist_sq >= 100) return 0;
    int dist = 0;
    while ((dist + 1) * (dist + 1) <= min_dist_sq) dist++;
    int pct = 100 - dist * 10;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

int golf_get_clubhouse_proximity(const GolfState *gs, fixed view_x, fixed view_y) {
    if (!gs->has_clubhouse) return 0;
    int32_t cx = FROM_FIXED(view_x);
    int32_t cy = FROM_FIXED(view_y);
    int32_t dx = cx - (gs->clubhouse_gx + 1);
    int32_t dy = cy - (gs->clubhouse_gy + 1);
    int d2 = dx * dx + dy * dy;
    if (d2 >= 64) return 0;
    int dist = 0;
    while ((dist + 1) * (dist + 1) <= d2) dist++;
    int pct = 100 - dist * 12;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

bool golf_click_caddy_shack(GolfState *gs) {
    if (!gs->has_caddy_shack) return false;
    static const char *caddy_quotes[8] = {
        "Well, then you ain't gettin' no Coke!",
        "I ain't paying fifty cents for no Coke!",
        "Hey! Pick up that blood!",
        "You'll get nothing and like it!",
        "How 'bout a Fresca?!",
        "A flute with no holes is not a flute!",
        "Miss it Noonan! Miss it!",
        "Judge, you're a tremendous slouch!"
    };
    int q = gs->shack_quote_idx % 8;
    gs->shack_quote_idx = (q + 1) % 8;
    strncpy(gs->shack_quote_text, caddy_quotes[q], sizeof(gs->shack_quote_text) - 1);
    gs->shack_quote_text[sizeof(gs->shack_quote_text) - 1] = '\0';
    gs->shack_quote_timer = 210;
    gs->voice_cue = 1 + q;
    set_banner(gs, gs->shack_quote_text, 160);
    return true;
}

int golf_get_festival_proximity(const GolfState *gs, fixed view_x, fixed view_y) {
    if (gs->theme != THEME_LA_PLAYA || !gs->has_festival) return 0;
    int32_t cx = FROM_FIXED(view_x);
    int32_t cy = FROM_FIXED(view_y);
    int32_t dx = cx - gs->festival_gx;
    int32_t dy = cy - gs->festival_gy;
    int d2 = dx * dx + dy * dy;
    if (d2 >= 256) return 15;
    int dist = 0;
    while ((dist + 1) * (dist + 1) <= d2) dist++;
    int pct = 100 - dist * 5;
    if (pct < 15) pct = 15;
    if (pct > 100) pct = 100;
    return pct;
}

const char *golf_get_tool_name(BuildTool tool) {
    static const char *names[TOOL_COUNT] = {
        "FAIRWAY", "GREEN", "SAND TRAP", "ROUGH", "WATER HAZARD",
        "CART PATH", "RAISE TILE (+)", "LOWER TILE (-)", "BULLDOZE",
        "TEE BOX", "PIN & CUP", "WOOD BRIDGE", "BENCH", "GOLF CART",
        "PINE TREE", "OAK TREE", "PALM TREE", "CHERRY BLOSSOM",
        "FLOWERING BUSH", "WILDFLOWERS", "BOULDER ROCK", "FOUNTAIN",
        "SNACK SHACK", "LIGHTHOUSE", "WCKS TV TOWER", "CLUBHOUSE",
        "CADDY SHACK", "FESTIVAL TENT", "JOSHUA TREE", "SAGUARO CACTUS",
        "DESERT PALM", "RED SANDSTONE", "AGAVE SCRUB", "GNARLED OAK",
        "AUTUMN MAPLE", "TOMBSTONE", "THORN BRAMBLE", "HARMONIOUS MIX",
        "PRO SHOP & PUTT", "DRIVING RANGE", "RESORT HOTEL", "TENNIS COURT",
        "MARINA & YACHT", "POOL CABANA", "LINKS WINDMILL", "GARDEN GAZEBO",
        "CHAMP STATUE", "STONE CHAPEL", "STONEHENGE", "COVERED BRIDGE",
        "CLOCK TOWER", "VIP HELIPAD", "GRANDSTAND", "BALL WASHER",
        "HIRE GREENSKPR", "HIRE MARSHAL", "HIRE DRINK CART", "AUTO NEXT HOLE"
    };
    if (tool >= 0 && tool < TOOL_COUNT) return names[tool];
    return "UNKNOWN";
}

const char *golf_get_tool_category_name(BuildTool tool) {
    if (tool <= TOOL_BULLDOZE) return "TERRAIN";
    if (tool <= TOOL_CART || tool == TOOL_COVERED_BRIDGE || tool == TOOL_BALL_WASHER || tool == TOOL_AUTO_NEXT_HOLE) return "COURSE";
    if (tool == TOOL_PRO_SHOP || tool == TOOL_DRIVING_RANGE || tool == TOOL_RESORT_HOTEL ||
        tool == TOOL_TENNIS_COURT || tool == TOOL_MARINA || tool == TOOL_POOL_CABANA ||
        tool == TOOL_CLUBHOUSE || tool == TOOL_SNACK_SHACK || tool == TOOL_CADDY_SHACK ||
        tool == TOOL_HELIPAD || tool == TOOL_GRANDSTAND) return "RESORT";
    if (tool == TOOL_LIGHTHOUSE || tool == TOOL_WINDMILL || tool == TOOL_GAZEBO ||
        tool == TOOL_CHAMP_STATUE || tool == TOOL_CHAPEL || tool == TOOL_STONEHENGE ||
        tool == TOOL_CLOCK_TOWER || tool == TOOL_TV_TOWER ||
        tool >= TOOL_HIRE_GREENSKEEPER) return "LANDMARKS";
    return "SCENERY";
}

int32_t golf_get_tool_cost(BuildTool tool) {
    switch (tool) {
        case TOOL_RESORT_HOTEL:       return 8500;
        case TOOL_MARINA:             return 5500;
        case TOOL_HELIPAD:            return 5000;
        case TOOL_CHAPEL:             return 4500;
        case TOOL_STONEHENGE:         return 4800;
        case TOOL_LIGHTHOUSE:         return 4000;
        case TOOL_WINDMILL:           return 3600;
        case TOOL_AUTO_NEXT_HOLE:     return 3500;
        case TOOL_DRIVING_RANGE:      return 3200;
        case TOOL_TV_TOWER:           return 3000;
        case TOOL_TENNIS_COURT:       return 2800;
        case TOOL_POOL_CABANA:        return 2600;
        case TOOL_CLUBHOUSE:          return 2500;
        case TOOL_PRO_SHOP:           return 2200;
        case TOOL_GRANDSTAND:         return 1900;
        case TOOL_GAZEBO:             return 1600;
        case TOOL_SNACK_SHACK:        return 1500;
        case TOOL_CHAMP_STATUE:       return 1400;
        case TOOL_CLOCK_TOWER:        return 1200;
        case TOOL_CADDY_SHACK:        return 900;
        case TOOL_FESTIVAL_TENT:      return 800;
        case TOOL_COVERED_BRIDGE:     return 650;
        case TOOL_FOUNTAIN:           return 600;
        case TOOL_HIRE_MARSHAL:       return 500;
        case TOOL_HIRE_BEV_CART:      return 450;
        case TOOL_HIRE_GREENSKEEPER:  return 400;
        case TOOL_BRIDGE:             return 250;
        case TOOL_CART:               return 150;
        case TOOL_BALL_WASHER:        return 90;
        case TOOL_BENCH:              return 75;
        case TOOL_LANDSCAPE_MIX:      return 45;
        case TOOL_BULLDOZE:           return 10;
        default:                      return 25;
    }
}

void golf_set_shot_shape(GolfState *gs, ShotShape shape) {
    if (shape >= 0 && shape < SHOT_SHAPE_COUNT) {
        gs->shot_shape = shape;
        gs->audio_event = AUDIO_EVT_UI_CLICK;
    }
}

const char *golf_get_shot_shape_name(ShotShape shape) {
    static const char *names[SHOT_SHAPE_COUNT] = {
        "NORMAL", "HIGH LOB", "PUNCH", "DRAW", "FADE"
    };
    if (shape >= 0 && shape < SHOT_SHAPE_COUNT) return names[shape];
    return "NORMAL";
}

GolferAttitude golf_get_attitude(const GolfState *gs) {
    if (gs->golfer_mood >= 85) return ATTITUDE_IN_THE_ZONE;
    if (gs->golfer_mood >= 72) return ATTITUDE_HAPPY;
    if (gs->golfer_mood >= 48) return ATTITUDE_CALM;
    if (gs->golfer_mood >= 30) return ATTITUDE_NERVOUS;
    return ATTITUDE_STEAMING;
}

const char *golf_get_attitude_name(GolferAttitude att) {
    switch (att) {
        case ATTITUDE_IN_THE_ZONE: return "in the zone";
        case ATTITUDE_HAPPY:       return "happy";
        case ATTITUDE_CALM:        return "calm";
        case ATTITUDE_NERVOUS:     return "nervous";
        case ATTITUDE_STEAMING:    return "steaming";
        default:                   return "calm";
    }
}

const char *golf_get_tournament_name(CourseTheme theme) {
    switch (theme) {
        case THEME_LA_PLAYA:    return "LA PLAYA BURN OPEN";
        case THEME_VALKENVANIA: return "VALKENVANIA OPEN";
        default:                return "BUSHWOOD CLASSIC";
    }
}

const char *golf_get_surface_name(SurfaceType surf) {
    switch (surf) {
        case SURF_FAIRWAY: return "FAIRWAY";
        case SURF_GREEN: return "GREEN";
        case SURF_TEE: return "TEE";
        case SURF_SAND: return "SAND";
        case SURF_ROUGH: return "ROUGH";
        case SURF_WATER: return "WATER";
        case SURF_CARTPATH: return "PATH";
        case SURF_BRIDGE: return "BRIDGE";
        default: return "ROUGH";
    }
}

void golf_select_hole(GolfState *gs, int32_t hole_idx) {
#if defined(GBA_BUILD)
    (void)gs; (void)hole_idx;
#else
    if (!gs || gs->hole_count <= 1) return;
    if (hole_idx < 0 || hole_idx >= gs->hole_count) return;
    HoleInfo *hi = &gs->holes[hole_idx];
    if (!hi->active) return;
    gs->current_hole = hole_idx;
    gs->tee_gx = hi->tee_gx;
    gs->tee_gy = hi->tee_gy;
    gs->pin_gx = hi->pin_gx;
    gs->pin_gy = hi->pin_gy;
    gs->has_tee = true;
    gs->has_pin = true;
    gs->par = hi->par;
    gs->hole_yards = hi->yards;
    gs->strokes = hi->completed ? hi->strokes : 0;
    gs->hole_completed = hi->completed;
    gs->shooting_mode = false;
    gs->aim_planted = false;
    golf_reset_ball_to_tee(gs);
#endif
}

void golf_advance_to_next_hole(GolfState *gs) {
#if defined(GBA_BUILD)
    (void)gs;
#else
    if (!gs || gs->hole_count <= 1) return;
    record_hole_score_if_needed(gs);
    if (gs->current_hole + 1 < gs->hole_count) {
        golf_select_hole(gs, gs->current_hole + 1);
        set_banner(gs, "NEXT HOLE - GOOD LUCK!", 120);
    } else {
        gs->course_completed = true;
        set_banner(gs, "9-HOLE CHAMPIONSHIP COMPLETE!", 240);
    }
#endif
}

#if !defined(GBA_BUILD)
static void stamp_disc(GolfState *gs, int cx, int cy, int rad, uint8_t surf, bool clear_feat, uint8_t min_elev) {
    int gw = gs->grid_w, gh = gs->grid_h;
    int r2 = rad * rad;
    for (int dy = -rad; dy <= rad; ++dy) {
        for (int dx = -rad; dx <= rad; ++dx) {
            if (dx * dx + dy * dy <= r2) {
                int x = cx + dx, y = cy + dy;
                if (x >= 1 && x < gw - 1 && y >= 1 && y < gh - 1) {
                    if (gs->grid[x][y].elevation < min_elev) gs->grid[x][y].elevation = min_elev;
                    gs->grid[x][y].surface = surf;
                    if (clear_feat) gs->grid[x][y].feature = FEAT_NONE;
                }
            }
        }
    }
}

static void stamp_corridor_segment(GolfState *gs, int x0, int y0, int x1, int y1, int half_w, uint8_t surf, bool bridge_water) {
    int steps = abs(x1 - x0);
    if (abs(y1 - y0) > steps) steps = abs(y1 - y0);
    if (steps < 1) steps = 1;
    int gw = gs->grid_w, gh = gs->grid_h;
    for (int s = 0; s <= steps; ++s) {
        int cx = x0 + ((x1 - x0) * s) / steps;
        int cy = y0 + ((y1 - y0) * s) / steps;
        for (int dy = -half_w; dy <= half_w; ++dy) {
            for (int dx = -half_w; dx <= half_w; ++dx) {
                if (dx * dx + dy * dy > half_w * half_w + 1) continue;
                int x = cx + dx, y = cy + dy;
                if (x < 1 || x >= gw - 1 || y < 1 || y >= gh - 1) continue;
                uint8_t cur = gs->grid[x][y].surface;
                if (cur == SURF_GREEN || cur == SURF_TEE) continue;
                if (cur == SURF_WATER) {
                    if (bridge_water && dx == 0 && dy == 0) {
                        gs->grid[x][y].surface = SURF_BRIDGE;
                        gs->grid[x][y].elevation = ELEV_LOWLAND;
                        gs->grid[x][y].feature = FEAT_NONE;
                    }
                } else {
                    gs->grid[x][y].surface = surf;
                    if (gs->grid[x][y].elevation == 0) gs->grid[x][y].elevation = ELEV_LOWLAND;
                    gs->grid[x][y].feature = FEAT_NONE;
                }
            }
        }
    }
}

void golf_generate_9hole_course(GolfState *gs, uint32_t seed) {
    CourseTheme theme = (gs->theme < THEME_COUNT) ? gs->theme : THEME_BUSHWOOD;
    int32_t t_sc = (gs->tree_scale >= 1 && gs->tree_scale <= 5) ? gs->tree_scale : 3;
    int32_t b_sc = (gs->bush_scale >= 1 && gs->bush_scale <= 5) ? gs->bush_scale : 3;
    int32_t r_sc = (gs->rock_scale >= 1 && gs->rock_scale <= 5) ? gs->rock_scale : 3;
    int32_t w_sc = (gs->water_scale >= 1 && gs->water_scale <= 5) ? gs->water_scale : 3;

    gs->grid_w = 96;
    gs->grid_h = 96;
    gs->theme = theme;
    gs->hole_count = 9;
    gs->setup_hole_count = 9;
    gs->current_hole = 0;
    gs->total_strokes = 0;
    gs->total_par = 0;
    gs->course_completed = false;
    gs->is_sneak_on = false;
    gs->shooting_mode = false;
    gs->aim_planted = false;
    memset(gs->holes, 0, sizeof(gs->holes));

    golf_generate_terrain_scaled(gs, seed, t_sc, b_sc, r_sc, w_sc);
    core_srand(seed ^ 0x9E3779B9u);

    /* Guarantee lush walkable interior (soften deep ocean edges gently) */
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) {
            bool border = (x < 3 || x >= 93 || y < 3 || y >= 93);
            if (border && w_sc >= 2 && (x < 2 || x >= 94 || y < 2 || y >= 94)) {
                gs->grid[x][y].elevation = ELEV_WATER;
                gs->grid[x][y].surface = SURF_WATER;
                gs->grid[x][y].feature = FEAT_NONE;
            }
        }
    }

    /* 3x3 macro-sector routing loop around the 96x96 estate (clockwise or CCW randomly!) */
    static const int8_t cw_sectors[9][2] = {
        {0, 2}, {0, 1}, {0, 0}, {1, 0}, {2, 0}, {2, 1}, {2, 2}, {1, 2}, {1, 1}
    };
    static const int8_t ccw_sectors[9][2] = {
        {2, 2}, {2, 1}, {2, 0}, {1, 0}, {0, 0}, {0, 1}, {0, 2}, {1, 2}, {1, 1}
    };
    const int8_t (*order)[2] = (core_rand() & 1) ? cw_sectors : ccw_sectors;

    /* Balanced Par 36: 2 Par 3s, 5 Par 4s, 2 Par 5s shuffled */
    int pars[9] = { 4, 3, 5, 4, 4, 3, 5, 4, 4 };
    for (int i = 8; i > 0; --i) {
        int j = (int)(core_rand() % (uint32_t)(i + 1));
        int tmp = pars[i]; pars[i] = pars[j]; pars[j] = tmp;
    }

    for (int h = 0; h < 9; ++h) {
        int sx = order[h][0];
        int sy = order[h][1];
        int nx = (h < 8) ? order[h + 1][0] : 1;
        int ny = (h < 8) ? order[h + 1][1] : 2;
        int base_x = sx * 30 + 3;
        int base_y = sy * 30 + 3;

        /* Direction vector toward next sector for natural flow */
        int dx_dir = nx - sx;
        int dy_dir = ny - sy;
        int jx = (int)(core_rand() % 5) - 2;
        int jy = (int)(core_rand() % 5) - 2;

        int tx, ty, px, py;
        if (abs(dx_dir) >= abs(dy_dir)) {
            tx = (dx_dir >= 0) ? (base_x + 4) : (base_x + 24);
            px = (dx_dir >= 0) ? (base_x + 24) : (base_x + 4);
            ty = base_y + 14 + jy;
            py = base_y + 14 - jy;
        } else {
            tx = base_x + 14 + jx;
            px = base_x + 14 - jx;
            ty = (dy_dir >= 0) ? (base_y + 4) : (base_y + 24);
            py = (dy_dir >= 0) ? (base_y + 24) : (base_y + 4);
        }

        /* Tune length by Par target */
        if (pars[h] == 3) {
            px = (tx + px * 2) / 3;
            py = (ty + py * 2) / 3;
        } else if (pars[h] == 5) {
            if (abs(px - tx) > abs(py - ty)) {
                px += (px > tx) ? 3 : -3;
            } else {
                py += (py > ty) ? 3 : -3;
            }
        }
        if (tx < 6) tx = 6; if (tx > 89) tx = 89;
        if (ty < 6) ty = 6; if (ty > 89) ty = 89;
        if (px < 6) px = 6; if (px > 89) px = 89;
        if (py < 6) py = 6; if (py > 89) py = 89;

        /* Dogleg bend midpoint */
        int bend = (pars[h] == 3) ? 0 : (((int)(core_rand() % 3) - 1) * 5);
        int mx = (tx + px) / 2;
        int my = (ty + py) / 2;
        if (abs(px - tx) > abs(py - ty)) my += bend;
        else mx += bend;
        if (mx < 6) mx = 6; if (mx > 89) mx = 89;
        if (my < 6) my = 6; if (my > 89) my = 89;

        HoleInfo *hi = &gs->holes[h];
        hi->tee_gx = tx; hi->tee_gy = ty;
        hi->pin_gx = px; hi->pin_gy = py;
        hi->dogleg_gx = mx; hi->dogleg_gy = my;
        hi->par = pars[h];
        fixed fdx = TO_FIXED(px - tx), fdy = TO_FIXED(py - ty);
        hi->yards = FROM_FIXED(FMUL(fixed_sqrt(FMUL(fdx, fdx) + FMUL(fdy, fdy)), TO_FIXED(YARDS_PER_TILE)));
        if (hi->par == 3 && hi->yards < 120) hi->yards = 148;
        if (hi->par == 4 && hi->yards < 240) hi->yards = 325;
        if (hi->par == 5 && hi->yards < 410) hi->yards = 475;
        hi->strokes = 0;
        hi->completed = false;
        hi->active = true;
        gs->total_par += hi->par;

        /* Stamp Tee, Dogleg Fairway, Green & Green-side Bunkers */
        stamp_corridor_segment(gs, tx, ty, mx, my, (pars[h] == 3) ? 2 : 3, SURF_FAIRWAY, true);
        stamp_corridor_segment(gs, mx, my, px, py, (pars[h] == 3) ? 2 : 3, SURF_FAIRWAY, true);
        stamp_disc(gs, tx, ty, 2, SURF_TEE, true, ELEV_LOWLAND);
        stamp_disc(gs, px, py, 3, SURF_GREEN, true, ELEV_VALLEY);

        /* Strategic greenside sand bunker */
        int b_ox = (core_rand() & 1) ? 4 : -4;
        int b_oy = (core_rand() & 1) ? 2 : -2;
        stamp_disc(gs, px + b_ox, py + b_oy, 2, SURF_SAND, true, ELEV_LOWLAND);
        if (pars[h] >= 4) {
            stamp_disc(gs, mx + ((core_rand() & 1) ? 3 : -3), my, 1, SURF_SAND, true, ELEV_LOWLAND);
        }

        /* Scenic cart path linking previous green to this tee */
        if (h > 0) {
            stamp_corridor_segment(gs, gs->holes[h - 1].pin_gx, gs->holes[h - 1].pin_gy, tx, ty, 0, SURF_CARTPATH, true);
        }
    }

    /* Set active hole = Hole 1 */
    gs->tee_gx = gs->holes[0].tee_gx;
    gs->tee_gy = gs->holes[0].tee_gy;
    gs->pin_gx = gs->holes[0].pin_gx;
    gs->pin_gy = gs->holes[0].pin_gy;
    gs->has_tee = true;
    gs->has_pin = true;
    gs->par = gs->holes[0].par;
    gs->hole_yards = gs->holes[0].yards;
    gs->strokes = 0;
    gs->hole_completed = false;

    /* Grand Clubhouse / Castle near Tee #1 */
    int ch_x = (gs->tee_gx >= 9) ? (gs->tee_gx - 7) : (gs->tee_gx + 4);
    int ch_y = (gs->tee_gy < 86) ? (gs->tee_gy + 2) : (gs->tee_gy - 5);
    if (ch_x < 3) ch_x = 3; if (ch_x > 88) ch_x = 88;
    if (ch_y < 3) ch_y = 3; if (ch_y > 88) ch_y = 88;
    golf_place_clubhouse(gs, ch_x, ch_y);

    /* Place exactly 1 Caddy Shack strictly off ALL 9 holes */
    gs->has_caddy_shack = false;
    int csx = -1, csy = -1, best_d = 999999;
    for (int y = 4; y < 92; ++y) {
        for (int x = 4; x < 92; ++x) {
            if (!is_safe_caddy_shack_tile(gs, x, y)) continue;
            int d = abs(x - (ch_x + 2)) + abs(y - (ch_y + 2));
            if (d < best_d) { best_d = d; csx = x; csy = y; }
        }
    }
    if (csx < 0) { csx = 6; csy = 89; }
    if (gs->grid[csx][csy].elevation == 0) gs->grid[csx][csy].elevation = ELEV_LOWLAND;
    gs->grid[csx][csy].surface = SURF_CARTPATH;
    gs->grid[csx][csy].feature = FEAT_CADDY_SHACK;
    gs->caddy_shack_gx = csx;
    gs->caddy_shack_gy = csy;
    gs->has_caddy_shack = true;
    init_caddy_shack_crew(gs);

    /* Extra 9-Hole Resort Landmarks: 6 Fountains, 2 Halfway Snack Shacks, Lighthouse, TV Tower */
    int f_cnt = 0;
    for (int y = 10; y < 86 && f_cnt < 6; y += 13) {
        for (int x = 10; x < 86 && f_cnt < 6; x += 14) {
            if (gs->grid[x][y].surface == SURF_WATER && gs->grid[x][y].feature == FEAT_NONE) {
                gs->grid[x][y].feature = FEAT_FOUNTAIN;
                f_cnt++;
            }
        }
    }
    int sn_placed = 0;
    int sn_holes[2] = { 2, 6 };
    for (int k = 0; k < 2; ++k) {
        int sx = gs->holes[sn_holes[k]].dogleg_gx + 5;
        int sy = gs->holes[sn_holes[k]].dogleg_gy + 4;
        if (sx >= 4 && sx < 92 && sy >= 4 && sy < 92 &&
            gs->grid[sx][sy].surface == SURF_ROUGH && gs->grid[sx][sy].feature == FEAT_NONE) {
            gs->grid[sx][sy].surface = SURF_CARTPATH;
            gs->grid[sx][sy].feature = FEAT_SNACK_SHACK;
            sn_placed++;
        }
    }
    (void)sn_placed;

    int lhx = gs->holes[4].pin_gx + 6, lhy = gs->holes[4].pin_gy;
    if (lhx < 92 && gs->grid[lhx][lhy].surface == SURF_ROUGH) gs->grid[lhx][lhy].feature = FEAT_LIGHTHOUSE;
    int tvx = gs->holes[8].pin_gx - 6, tvy = gs->holes[8].pin_gy;
    if (tvx > 3 && gs->grid[tvx][tvy].surface == SURF_ROUGH) gs->grid[tvx][tvy].feature = FEAT_TV_TOWER;

    /* Expanded Burning Man Festival Plaza on La Playa */
    gs->has_festival = false;
    if (gs->theme == THEME_LA_PLAYA) {
        int fx = 48, fy = 78;
        stamp_disc(gs, fx, fy, 4, SURF_SAND, true, ELEV_LOWLAND);
        gs->festival_gx = fx;
        gs->festival_gy = fy;
        gs->has_festival = true;
        static const int toffs[3][2] = { { -3, -2 }, { 3, -2 }, { 0, 3 } };
        for (int t = 0; t < 3; ++t) {
            int tx2 = fx + toffs[t][0], ty2 = fy + toffs[t][1];
            if (gs->grid[tx2][ty2].surface != SURF_GREEN && gs->grid[tx2][ty2].surface != SURF_TEE) {
                gs->grid[tx2][ty2].feature = FEAT_FESTIVAL_TENT;
            }
        }
    }
    init_festival_goers(gs);
    init_rivals(gs);

    /* Keep Tee #1 and Clubhouse clean (zero artificial spectator mobs!) */
    gs->spectator_count = 0;

    /* Beverage Cart roaming near Hole 1 */
    gs->bev_cart.active = true;
    gs->bev_cart.x = TO_FIXED(gs->tee_gx + 2) + FIXED_HALF;
    gs->bev_cart.y = TO_FIXED(gs->tee_gy - 4) + FIXED_HALF;
    gs->bev_cart.current_z = golf_get_ground_z_fixed(gs, gs->bev_cart.x, gs->bev_cart.y);
    gs->bev_cart.target_x = TO_FIXED(gs->holes[0].dogleg_gx) + FIXED_HALF;
    gs->bev_cart.target_y = TO_FIXED(gs->holes[0].dogleg_gy) + FIXED_HALF;
    gs->bev_cart.state = BEV_STATE_DRIVING;
    gs->bev_cart.speed = 2200;
    gs->bev_cart.whistle_timer = 2600;

    /* Gopher holes along Hole 1 & Hole 5 */
    gs->gopher.hole_count = 0;
    for (int g_i = 0; g_i < 2; ++g_i) {
        int hi_idx = (g_i == 0) ? 0 : 4;
        GopherHole *gh = &gs->gopher.holes[gs->gopher.hole_count++];
        gh->gx = gs->holes[hi_idx].dogleg_gx;
        gh->gy = gs->holes[hi_idx].dogleg_gy;
        gh->current_z = golf_get_ground_z_fixed(gs, TO_FIXED(gh->gx) + FIXED_HALF, TO_FIXED(gh->gy) + FIXED_HALF);
        gh->active = true;
    }

    /* Place Authentic Sid Meier's SimGolf Country-Club Village & Landmarks */
    {
        static const uint8_t village_feats[10] = {
            FEAT_PRO_SHOP, FEAT_DRIVING_RANGE, FEAT_RESORT_HOTEL, FEAT_TENNIS_COURT,
            FEAT_POOL_CABANA, FEAT_CLOCK_TOWER, FEAT_WINDMILL, FEAT_CHAPEL,
            FEAT_GAZEBO, FEAT_CHAMP_STATUE
        };
        int v_placed = 0;
        for (int pass = 0; pass < 2 && v_placed < 10; ++pass) {
            int r_min = (pass == 0) ? 4 : 12;
            int r_max = (pass == 0) ? 14 : 42;
            for (int y = 5; y < 91 && v_placed < 10; y += 4) {
                for (int x = 5; x < 91 && v_placed < 10; x += 4) {
                    int d = abs(x - gs->clubhouse_gx) + abs(y - gs->clubhouse_gy);
                    if (d < r_min || d > r_max) continue;
                    if (abs(x - gs->caddy_shack_gx) <= 2 && abs(y - gs->caddy_shack_gy) <= 2) continue;
                    if (gs->grid[x][y].surface != SURF_ROUGH || gs->grid[x][y].feature != FEAT_NONE) continue;
                    bool clear3 = true;
                    for (int dy = -1; dy <= 1 && clear3; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            uint8_t ns = gs->grid[x + dx][y + dy].surface;
                            if (ns == SURF_TEE || ns == SURF_GREEN || ns == SURF_FAIRWAY || ns == SURF_WATER) {
                                clear3 = false;
                                break;
                            }
                        }
                    }
                    if (!clear3) continue;
                    gs->grid[x][y].feature = village_feats[v_placed++];
                }
            }
        }
        /* Grandstand behind Hole 9 Championship Green & Ball Washers at Tees */
        int g9x = gs->holes[8].pin_gx, g9y = gs->holes[8].pin_gy - 4;
        if (g9x >= 4 && g9x < 92 && g9y >= 4 && g9y < 92 &&
            gs->grid[g9x][g9y].surface == SURF_ROUGH && gs->grid[g9x][g9y].feature == FEAT_NONE) {
            gs->grid[g9x][g9y].feature = FEAT_GRANDSTAND;
        }
        for (int h = 0; h < 9; ++h) {
            int bwx = gs->holes[h].tee_gx + 3, bwy = gs->holes[h].tee_gy;
            if (bwx >= 2 && bwx < 94 && bwy >= 2 && bwy < 94 &&
                gs->grid[bwx][bwy].surface == SURF_ROUGH && gs->grid[bwx][bwy].feature == FEAT_NONE) {
                if (abs(bwx - gs->caddy_shack_gx) > 2 || abs(bwy - gs->caddy_shack_gy) > 2) {
                    gs->grid[bwx][bwy].feature = (h % 2 == 0) ? FEAT_BENCH : FEAT_BALL_WASHER;
                }
            }
        }
    }

    /* Initialize SimGolf Resort Staff, Sparse Roaming Carts & Pre-Spread Singles/Doubles! */
    memset(gs->guests, 0, sizeof(gs->guests));
    memset(gs->staff, 0, sizeof(gs->staff));
    memset(gs->sim_carts, 0, sizeof(gs->sim_carts));
    memset(gs->cash_floats, 0, sizeof(gs->cash_floats));

    /* Only 3 well-spaced roaming golf carts out on Holes 3, 6 & 8 (none crowding Hole 1!) */
    static const int cart_holes[3] = { 2, 5, 7 };
    for (int ci = 0; ci < 3; ++ci) {
        SimCartEntity *ct = &gs->sim_carts[ci];
        int h_idx = cart_holes[ci] % gs->hole_count;
        int sx = gs->holes[h_idx].dogleg_gx + 2;
        int sy = gs->holes[h_idx].dogleg_gy;
        if (sx < 2) sx = 2; if (sx >= 94) sx = 93;
        if (sy < 2) sy = 2; if (sy >= 94) sy = 93;
        ct->active = true;
        ct->hole_idx = h_idx;
        ct->x = TO_FIXED(sx) + FIXED_HALF;
        ct->y = TO_FIXED(sy) + FIXED_HALF;
        ct->current_z = golf_get_ground_z_fixed(gs, ct->x, ct->y);
        ct->target_x = TO_FIXED(gs->holes[h_idx].pin_gx + 2) + FIXED_HALF;
        ct->target_y = TO_FIXED(gs->holes[h_idx].pin_gy + 2) + FIXED_HALF;
        ct->facing_angle = fixed_atan2(ct->target_y - ct->y, ct->target_x - ct->x);
        ct->speed = 2350 + ci * 200;
        ct->variant = (uint8_t)((ci * 5 + 1) & 31);
        ct->wait_timer = ci * 35;
    }

    gs->greenskeeper_count = 0;
    gs->marshal_count = 0;
    golf_hire_staff(gs, 0); /* 1 starter Greenskeeper out on mid-course rough */
    gs->club_funds += 400;  /* Refund starter Greenskeeper sign-on */
    gs->audio_event = AUDIO_EVT_NONE;
    gs->green_fee = 85;
    gs->guest_spawn_timer = 480;
    gs->weed_spawn_timer = 720;
    gs->upkeep_timer = 1800;

    /* Pre-seed 1 Double (on Hole 5) + 2 Singles (on Hole 2 & mid-Hole 1 fairway) so the course
     * starts immediately with realistic spaced singles & doubles instead of a clump at Tee #1! */
    {
        static const char *init_gnames[4] = { "A. Palmer", "J. Nick", "F. Couples", "A. Sorenstam" };
        static const int   init_gholes[4] = { 4, 4, 1, 0 }; /* Double on Hole 5, Single on Hole 2, Single ahead on Hole 1 */
        static const fixed init_pox[4]    = { -44000, 44000, 0, 0 };
        static const fixed init_poy[4]    = {  24000,-24000, 0, 0 };
        for (int gi = 0; gi < 4; ++gi) {
            SimGuest *g = &gs->guests[gi];
            int h = init_gholes[gi] % gs->hole_count;
            memset(g, 0, sizeof(*g));
            g->active = true;
            strncpy(g->name, init_gnames[gi], sizeof(g->name) - 1);
            g->hole_idx = h;
            g->partner_ox = init_pox[gi];
            g->partner_oy = init_poy[gi];
            g->state = GUEST_PLAYING_HOLE;
            int sx = (h == 0) ? ((gs->holes[0].tee_gx + gs->holes[0].dogleg_gx * 2) / 3) : gs->holes[h].dogleg_gx;
            int sy = (h == 0) ? ((gs->holes[0].tee_gy + gs->holes[0].dogleg_gy * 2) / 3) : gs->holes[h].dogleg_gy;
            g->x = TO_FIXED(sx) + FIXED_HALF + g->partner_ox;
            g->y = TO_FIXED(sy) + FIXED_HALF + g->partner_oy;
            g->current_z = golf_get_ground_z_fixed(gs, g->x, g->y);
            g->target_x = TO_FIXED(gs->holes[h].pin_gx) + FIXED_HALF + g->partner_ox;
            g->target_y = TO_FIXED(gs->holes[h].pin_gy) + FIXED_HALF + g->partner_oy;
            g->facing_angle = fixed_atan2(g->target_y - g->y, g->target_x - g->x);
            g->energy = 88;
            g->thirst = 22;
            g->happiness = 78;
            g->wallet = 220;
            g->skill_len = 6; g->skill_acc = 6; g->skill_imag = 6;
            g->sprite_idx = (uint8_t)((gi * 5 + 3) & 31u);
            g->timer = 35 + gi * 30;
        }
    }

    /* Smooth championship grading across all 9 holes, lock elevations & snapshot */
    golf_smooth_course_grading(gs);
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) {
            gs->locked_elevation[x][y] = gs->grid[x][y].elevation;
        }
    }
    gs->elevation_locked = true;
    golf_update_autotile_masks(gs);
    golf_recalc_course_rating(gs);
    golf_mark_all_chunks_dirty(gs);
    golf_reset_ball_to_tee(gs);
    memcpy(gs->initial_grid, gs->grid, sizeof(gs->grid));
    gs->initial_tee_gx = gs->tee_gx;
    gs->initial_tee_gy = gs->tee_gy;
    gs->initial_pin_gx = gs->pin_gx;
    gs->initial_pin_gy = gs->pin_gy;
    gs->initial_ch_gx = gs->clubhouse_gx;
    gs->initial_ch_gy = gs->clubhouse_gy;
    gs->initial_has_ch = gs->has_clubhouse;
    set_banner(gs, "9-HOLE SIMGOLF RESORT READY! PAR 36", 180);
}

/* ========================================================================= */
/* 1:1 SID MEIER'S SIMGOLF RESORT TYCOON SIMULATION ENGINE                   */
/* ========================================================================= */
static void spawn_cash_float(GolfState *gs, fixed fx, fixed fy, int32_t amount, const char *label) {
    int slot = 0;
    int32_t min_t = 99999;
    for (int i = 0; i < MAX_CASH_FLOATS; ++i) {
        if (!gs->cash_floats[i].active) { slot = i; break; }
        if (gs->cash_floats[i].timer < min_t) { min_t = gs->cash_floats[i].timer; slot = i; }
    }
    CashFloat *cf = &gs->cash_floats[slot];
    cf->active = true;
    cf->x = fx;
    cf->y = fy;
    cf->z = golf_get_ground_z_fixed(gs, fx, fy) + TO_FIXED(34);
    cf->amount = amount;
    strncpy(cf->label, label ? label : "RESORT", sizeof(cf->label) - 1);
    cf->label[sizeof(cf->label) - 1] = '\0';
    cf->timer = 95;
}

static bool find_feature_near(const GolfState *gs, uint8_t feat, int cx, int cy, int max_r, int *out_x, int *out_y) {
    int gw = active_gw(gs), gh = active_gh(gs);
    int best_d = 999999;
    bool found = false;
    for (int y = 1; y < gh - 1; ++y) {
        for (int x = 1; x < gw - 1; ++x) {
            if (gs->grid[x][y].feature == feat) {
                int d = abs(x - cx) + abs(y - cy);
                if (d <= max_r && d < best_d) {
                    best_d = d;
                    *out_x = x;
                    *out_y = y;
                    found = true;
                }
            }
        }
    }
    return found;
}

bool golf_hire_staff(GolfState *gs, int32_t staff_type) {
    if (!gs) return false;
    if (staff_type == 2) {
        gs->bev_cart.active = true;
        gs->club_funds -= 450;
        gs->expenses_today += 450;
        gs->audio_event = AUDIO_EVT_CASH_REGISTER;
        set_banner(gs, "HIRED DRINK CART ATTENDANT (-$450)", 120);
        return true;
    }
    for (int i = 0; i < MAX_SIM_STAFF; ++i) {
        if (!gs->staff[i].active) {
            SimStaff *st = &gs->staff[i];
            memset(st, 0, sizeof(*st));
            st->active = true;
            st->type = (staff_type == 1) ? STAFF_MARSHAL : STAFF_GREENSKEEPER;
            int sx, sy;
            if (gs->hole_count > 3) {
                int sh = (3 + i * 2) % gs->hole_count;
                sx = gs->holes[sh].dogleg_gx + 3;
                sy = gs->holes[sh].dogleg_gy;
            } else {
                sx = (gs->tee_gx + gs->pin_gx) / 2 + 4;
                sy = (gs->tee_gy + gs->pin_gy) / 2;
            }
            if (sx < 2) sx = 2; if (sx >= active_gw(gs) - 1) sx = active_gw(gs) - 2;
            if (sy < 2) sy = 2; if (sy >= active_gh(gs) - 1) sy = active_gh(gs) - 2;
            st->x = TO_FIXED(sx) + FIXED_HALF;
            st->y = TO_FIXED(sy) + FIXED_HALF;
            st->current_z = golf_get_ground_z_fixed(gs, st->x, st->y);
            st->target_x = st->x;
            st->target_y = st->y;
            st->target_gx = -1;
            st->target_gy = -1;
            st->sprite_variant = (uint8_t)(i & 7);
            if (st->type == STAFF_MARSHAL) {
                gs->marshal_count++;
                gs->club_funds -= 500;
                gs->expenses_today += 500;
                set_banner(gs, "HIRED COURSE MARSHAL (-$500) - FASTER PACE OF PLAY!", 120);
            } else {
                gs->greenskeeper_count++;
                gs->club_funds -= 400;
                gs->expenses_today += 400;
                set_banner(gs, "HIRED GREENSKEEPER (-$400) - TRIMS COURSE WEEDS!", 120);
            }
            gs->monthly_upkeep = 260 + gs->greenskeeper_count * 120 + gs->marshal_count * 150;
            gs->audio_event = AUDIO_EVT_CASH_REGISTER;
            return true;
        }
    }
    set_banner(gs, "MAX COURSE STAFF ROSTER REACHED!", 90);
    return false;
}

void golf_adjust_green_fee(GolfState *gs, int32_t delta) {
    if (!gs) return;
    gs->green_fee += delta;
    if (gs->green_fee < 20) gs->green_fee = 20;
    if (gs->green_fee > 250) gs->green_fee = 250;
    gs->audio_event = AUDIO_EVT_UI_CLICK;
}

bool golf_upgrade_skill(GolfState *gs, int32_t skill_idx) {
    if (!gs || gs->skill_points <= 0) return false;
    int32_t *target = NULL;
    const char *msg = NULL;
    if (skill_idx == 0 && gs->skill_power < 10) { target = &gs->skill_power; msg = "POWER UPGRADED! LONGER DRIVES!"; }
    else if (skill_idx == 1 && gs->skill_accuracy < 10) { target = &gs->skill_accuracy; msg = "ACCURACY UPGRADED! WIDER SWEETSPOT!"; }
    else if (skill_idx == 2 && gs->skill_imagination < 10) { target = &gs->skill_imagination; msg = "IMAGINATION UPGRADED! SHARPER SHOT SHAPING!"; }
    else if (skill_idx == 3 && gs->skill_putting < 10) { target = &gs->skill_putting; msg = "PUTTING UPGRADED! TRUE ROLL!"; }
    if (!target) return false;
    (*target)++;
    gs->skill_points--;
    gs->audio_event = AUDIO_EVT_SWEETSPOT;
    set_banner(gs, msg, 120);
    return true;
}

void golf_start_simgolf_career(GolfState *gs, uint32_t seed) {
    /* Authentic 1:1 Sid Meier's SimGolf Career Start:
     * 96x96 lush estate, $100,000 capital, Clubhouse, Pro Shop, Caddy Shack,
     * 1 starter Greenskeeper, and Hole #1 open for paying guests — expand up to 9 holes! */
    golf_generate_9hole_course(gs, seed);
    gs->is_career_mode = true;
    gs->club_funds = 100000;
    gs->green_fee = 55;
    gs->revenue_today = 0;
    gs->expenses_today = 0;
    gs->guests_served = 0;
    /* Keep Hole 1 built & active; clear Holes 2..9 to scenic rough ready for expansion! */
    HoleInfo h0 = gs->holes[0];
    int gw = gs->grid_w, gh = gs->grid_h;
    for (int y = 2; y < gh - 2; ++y) {
        for (int x = 2; x < gw - 2; ++x) {
            int d_t = abs(x - h0.tee_gx) + abs(y - h0.tee_gy);
            int d_m = abs(x - h0.dogleg_gx) + abs(y - h0.dogleg_gy);
            int d_p = abs(x - h0.pin_gx) + abs(y - h0.pin_gy);
            int d_c = abs(x - gs->clubhouse_gx) + abs(y - gs->clubhouse_gy);
            int d_s = abs(x - gs->caddy_shack_gx) + abs(y - gs->caddy_shack_gy);
            if (d_t > 12 && d_m > 11 && d_p > 11 && d_c > 12 && d_s > 4) {
                uint8_t s = gs->grid[x][y].surface;
                if (s == SURF_FAIRWAY || s == SURF_GREEN || s == SURF_TEE || s == SURF_SAND || s == SURF_CARTPATH) {
                    gs->grid[x][y].surface = SURF_ROUGH;
                }
            }
        }
    }
    for (int h = 1; h < MAX_HOLES; ++h) {
        gs->holes[h].active = false;
        gs->holes[h].completed = false;
    }
    gs->hole_count = 1;
    gs->current_hole = 0;
    gs->total_par = h0.par;
    memset(gs->guests, 0, sizeof(gs->guests));
    memset(gs->sim_carts, 0, sizeof(gs->sim_carts));
    gs->guest_spawn_timer = 35; /* First single/double arrives shortly to pay Hole 1 Green Fee */
    init_rivals(gs);
    golf_smooth_course_grading(gs);
    golf_update_autotile_masks(gs);
    golf_recalc_course_rating(gs);
    golf_mark_all_chunks_dirty(gs);
    golf_reset_ball_to_tee(gs);
    set_banner(gs, "SIMGOLF CAREER: BUILD HOLES, SET GREEN FEES & HOST TOURNAMENTS!", 220);
}

bool golf_auto_route_next_hole(GolfState *gs) {
    if (!gs || gs->grid_w < 64) return false;
    if (gs->hole_count >= MAX_HOLES) {
        set_banner(gs, "ALL 9 CHAMPIONSHIP HOLES ARE ALREADY OPEN!", 120);
        return false;
    }
    int h = gs->hole_count;
    static const int8_t sectors[9][2] = {
        {0, 2}, {0, 1}, {0, 0}, {1, 0}, {2, 0}, {2, 1}, {2, 2}, {1, 2}, {1, 1}
    };
    int sx = sectors[h][0], sy = sectors[h][1];
    int base_x = sx * 30 + 5, base_y = sy * 30 + 5;
    int tx = base_x + 3, ty = base_y + 18;
    int px = base_x + 21, py = base_y + 5;
    int mx = (tx + px) / 2 + ((h & 1) ? 4 : -4);
    int my = (ty + py) / 2;
    /* Keep clear of Caddy Shack */
    if (abs(tx - gs->caddy_shack_gx) < 6 && abs(ty - gs->caddy_shack_gy) < 6) ty -= 8;
    if (abs(px - gs->caddy_shack_gx) < 6 && abs(py - gs->caddy_shack_gy) < 6) py -= 8;
    if (tx < 6) tx = 6; if (tx > 89) tx = 89;
    if (ty < 6) ty = 6; if (ty > 89) ty = 89;
    if (px < 6) px = 6; if (px > 89) px = 89;
    if (py < 6) py = 6; if (py > 89) py = 89;

    int par = (h % 3 == 1) ? 3 : ((h % 4 == 2) ? 5 : 4);
    stamp_corridor_segment(gs, tx, ty, mx, my, (par == 3) ? 2 : 3, SURF_FAIRWAY, true);
    stamp_corridor_segment(gs, mx, my, px, py, (par == 3) ? 2 : 3, SURF_FAIRWAY, true);
    stamp_disc(gs, tx, ty, 2, SURF_TEE, true, ELEV_LOWLAND);
    stamp_disc(gs, px, py, 3, SURF_GREEN, true, ELEV_VALLEY);
    stamp_disc(gs, px + 4, py + 2, 2, SURF_SAND, true, ELEV_LOWLAND);
    if (h > 0) {
        stamp_corridor_segment(gs, gs->holes[h - 1].pin_gx, gs->holes[h - 1].pin_gy, tx, ty, 0, SURF_CARTPATH, true);
    }

    HoleInfo *hi = &gs->holes[h];
    hi->tee_gx = tx; hi->tee_gy = ty;
    hi->pin_gx = px; hi->pin_gy = py;
    hi->dogleg_gx = mx; hi->dogleg_gy = my;
    hi->par = par;
    fixed fdx = TO_FIXED(px - tx), fdy = TO_FIXED(py - ty);
    hi->yards = FROM_FIXED(FMUL(fixed_sqrt(FMUL(fdx, fdx) + FMUL(fdy, fdy)), TO_FIXED(YARDS_PER_TILE)));
    if (hi->yards < 135) hi->yards = 165;
    hi->strokes = 0;
    hi->completed = false;
    hi->active = true;

    gs->hole_count++;
    gs->total_par = 0;
    for (int i = 0; i < gs->hole_count; ++i) gs->total_par += gs->holes[i].par;
    gs->club_funds -= 3500;
    gs->expenses_today += 3500;
    spawn_cash_float(gs, TO_FIXED(px), TO_FIXED(py), -3500, "NEW HOLE BUILT");
    golf_smooth_course_grading(gs);
    golf_update_autotile_masks(gs);
    golf_recalc_course_rating(gs);
    golf_mark_all_chunks_dirty(gs);
    gs->audio_event = AUDIO_EVT_CASH_REGISTER;
    set_banner(gs, "NEW CHAMPIONSHIP HOLE OPENED FOR GUESTS! (-$3,500)", 160);
    return true;
}

static void update_simgolf_tycoon(GolfState *gs) {
    static const char *guest_names[16] = {
        "Gary Golf", "Sid M.", "B. Hogan", "A. Palmer", "P. Mickel", "N. Lopez",
        "S. Seve", "J. Nick", "L. Trevino", "M. Wie", "F. Couples", "T. Watson",
        "C. Montgomery", "V. Singh", "E. Els", "A. Sorenstam"
    };
    int gw = active_gw(gs), gh = active_gh(gs);
    int steps = (gs->sim_speed >= 2) ? 2 : 1;

    /* 1. Float cash popups upward */
    for (int i = 0; i < MAX_CASH_FLOATS; ++i) {
        if (gs->cash_floats[i].active) {
            gs->cash_floats[i].z += TO_FIXED(1) / 2;
            if (--gs->cash_floats[i].timer <= 0) gs->cash_floats[i].active = false;
        }
    }

    for (int st_iter = 0; st_iter < steps; ++st_iter) {
        /* 2. Periodic Weed Sprouting on Rough Edges (SimGolf Course Maintenance!) */
        if (--gs->weed_spawn_timer <= 0) {
            gs->weed_spawn_timer = 780 + (int32_t)(core_rand() % 620);
            if (gs->weed_count < 18) {
                for (int tries = 0; tries < 24; ++tries) {
                    int wx = 3 + (int)(core_rand() % (gw - 6));
                    int wy = 3 + (int)(core_rand() % (gh - 6));
                    if (gs->grid[wx][wy].surface == SURF_ROUGH && gs->grid[wx][wy].feature == FEAT_NONE) {
                        if (abs(wx - gs->caddy_shack_gx) <= 2 && abs(wy - gs->caddy_shack_gy) <= 2) continue;
                        gs->grid[wx][wy].feature = FEAT_WEEDS;
                        gs->weed_count++;
                        golf_mark_chunk_dirty(gs, wx, wy);
                        break;
                    }
                }
            }
        }

        /* 3. Monthly / Daily Staff Upkeep Tick */
        if (--gs->upkeep_timer <= 0) {
            gs->upkeep_timer = 3600; /* Every ~60s of sim time */
            int32_t upk = 120 + gs->greenskeeper_count * 75 + gs->marshal_count * 90;
            gs->monthly_upkeep = upk;
            gs->club_funds -= upk;
            gs->expenses_today += upk;
            if (gs->has_clubhouse) {
                spawn_cash_float(gs, TO_FIXED(gs->clubhouse_gx), TO_FIXED(gs->clubhouse_gy), -upk, "UPKEEP");
            }
        }

        /* 4. Update Hired Greenskeepers (trim weeds!) & Course Marshals */
        for (int i = 0; i < MAX_SIM_STAFF; ++i) {
            SimStaff *sf = &gs->staff[i];
            if (!sf->active) continue;
            sf->anim_frame++;
            if (sf->speech_timer > 0) sf->speech_timer--;

            if (sf->type == STAFF_GREENSKEEPER) {
                if (sf->target_gx < 0 || gs->grid[sf->target_gx][sf->target_gy].feature != FEAT_WEEDS) {
                    int wx = -1, wy = -1;
                    if (find_feature_near(gs, FEAT_WEEDS, FROM_FIXED(sf->x), FROM_FIXED(sf->y), 140, &wx, &wy)) {
                        sf->target_gx = wx;
                        sf->target_gy = wy;
                        sf->target_x = TO_FIXED(wx) + FIXED_HALF;
                        sf->target_y = TO_FIXED(wy) + FIXED_HALF;
                    } else if (--sf->timer <= 0) {
                        sf->timer = 160 + (int32_t)(core_rand() % 160);
                        int rx = 4 + (int)(core_rand() % (gw - 8));
                        int ry = 4 + (int)(core_rand() % (gh - 8));
                        sf->target_x = TO_FIXED(rx) + FIXED_HALF;
                        sf->target_y = TO_FIXED(ry) + FIXED_HALF;
                    }
                }
                fixed dx = sf->target_x - sf->x, dy = sf->target_y - sf->y;
                fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                fixed spd = 1900;
                if (dist <= spd || dist == 0) {
                    sf->x = sf->target_x;
                    sf->y = sf->target_y;
                    if (sf->target_gx >= 0 && gs->grid[sf->target_gx][sf->target_gy].feature == FEAT_WEEDS) {
                        gs->grid[sf->target_gx][sf->target_gy].feature = FEAT_NONE;
                        if (gs->weed_count > 0) gs->weed_count--;
                        golf_mark_chunk_dirty(gs, sf->target_gx, sf->target_gy);
                        golf_recalc_course_rating(gs);
                        strncpy(sf->speech_text, "Weeds trimmed!", sizeof(sf->speech_text) - 1);
                        sf->speech_timer = 90;
                    }
                    sf->target_gx = -1;
                    sf->target_gy = -1;
                } else {
                    sf->facing_angle = fixed_atan2(dy, dx);
                    sf->x += FDIV(FMUL(dx, spd), dist);
                    sf->y += FDIV(FMUL(dy, spd), dist);
                }
                sf->current_z = golf_get_ground_z_fixed(gs, sf->x, sf->y);
            } else {
                /* Course Marshal patrols active tees & fairways */
                if (--sf->timer <= 0) {
                    sf->timer = 200 + (int32_t)(core_rand() % 160);
                    int h = (gs->hole_count > 1) ? (int)(core_rand() % gs->hole_count) : 0;
                    int tx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
                    int ty = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
                    sf->target_x = TO_FIXED(tx + 2) + FIXED_HALF;
                    sf->target_y = TO_FIXED(ty) + FIXED_HALF;
                    if ((core_rand() % 4) == 0) {
                        strncpy(sf->speech_text, "Keep up the pace, folks!", sizeof(sf->speech_text) - 1);
                        sf->speech_timer = 95;
                    }
                }
                fixed dx = sf->target_x - sf->x, dy = sf->target_y - sf->y;
                fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
                fixed spd = 2400;
                if (dist > spd) {
                    sf->facing_angle = fixed_atan2(dy, dx);
                    sf->x += FDIV(FMUL(dx, spd), dist);
                    sf->y += FDIV(FMUL(dy, spd), dist);
                }
                sf->current_z = golf_get_ground_z_fixed(gs, sf->x, sf->y);
            }
        }

        /* 4b. Update Live 4-Directional Roaming Resort Golf Carts */
        for (int ci = 0; ci < MAX_SIM_CARTS; ++ci) {
            SimCartEntity *ct = &gs->sim_carts[ci];
            if (!ct->active) {
                if (ci < 2 && gs->has_tee) {
                    int h0 = (gs->hole_count > 1 && ci < gs->hole_count) ? ci : 0;
                    int sx = (gs->hole_count > 1) ? gs->holes[h0].dogleg_gx : ((gs->tee_gx + gs->pin_gx) / 2);
                    int sy = (gs->hole_count > 1) ? gs->holes[h0].dogleg_gy : ((gs->tee_gy + gs->pin_gy) / 2);
                    int found_x = -1, found_y = -1;
                    for (int r = 0; r <= 6 && found_x < 0; ++r) {
                        for (int dy = -r; dy <= r && found_x < 0; ++dy) {
                            for (int dx = -r; dx <= r; ++dx) {
                                int tx = sx + dx, ty = sy + dy;
                                if (tx >= 2 && tx < gw - 2 && ty >= 2 && ty < gh - 2) {
                                    uint8_t sf = gs->grid[tx][ty].surface;
                                    if (sf == SURF_CARTPATH || sf == SURF_ROUGH || sf == SURF_FAIRWAY) {
                                        found_x = tx; found_y = ty; break;
                                    }
                                }
                            }
                        }
                    }
                    if (found_x >= 0) {
                        ct->active = true;
                        ct->hole_idx = h0;
                        ct->x = TO_FIXED(found_x) + FIXED_HALF;
                        ct->y = TO_FIXED(found_y) + FIXED_HALF;
                        int px = (gs->hole_count > 1) ? gs->holes[h0].pin_gx : gs->pin_gx;
                        int py = (gs->hole_count > 1) ? gs->holes[h0].pin_gy : gs->pin_gy;
                        ct->target_x = TO_FIXED(px) + FIXED_HALF;
                        ct->target_y = TO_FIXED(py) + FIXED_HALF;
                        ct->facing_angle = fixed_atan2(ct->target_y - ct->y, ct->target_x - ct->x);
                        ct->speed = 2400 + ci * 200;
                        ct->variant = (uint8_t)((ci * 7) & 31);
                    }
                }
                continue;
            }
            if (ct->wait_timer > 0) {
                ct->wait_timer--;
                continue;
            }
            fixed cdx = ct->target_x - ct->x;
            fixed cdy = ct->target_y - ct->y;
            fixed cdist = fixed_sqrt(FMUL(cdx, cdx) + FMUL(cdy, cdy));
            if (cdist <= ct->speed || cdist == 0) {
                ct->wait_timer = 55 + (int32_t)(core_rand() % 90);
                int h = (gs->hole_count > 1) ? ((ct->hole_idx + 1) % gs->hole_count) : 0;
                ct->hole_idx = h;
                int leg = (int)(core_rand() % 4);
                int wx = gs->tee_gx, wy = gs->tee_gy;
                if (gs->hole_count > 1 && gs->holes[h].active) {
                    if (leg == 0)      { wx = gs->holes[h].tee_gx + 3;    wy = gs->holes[h].tee_gy; }
                    else if (leg == 1) { wx = gs->holes[h].dogleg_gx + 2; wy = gs->holes[h].dogleg_gy; }
                    else if (leg == 2) { wx = gs->holes[h].pin_gx + 3;    wy = gs->holes[h].pin_gy + 2; }
                    else if (gs->has_clubhouse) { wx = gs->clubhouse_gx + 2; wy = gs->clubhouse_gy + 3; }
                } else {
                    if (leg == 0)      { wx = gs->tee_gx - 3; wy = gs->tee_gy; }
                    else if (leg == 1) { wx = (gs->tee_gx + gs->pin_gx) / 2 + 2; wy = (gs->tee_gy + gs->pin_gy) / 2; }
                    else if (leg == 2) { wx = gs->pin_gx + 3; wy = gs->pin_gy + 2; }
                    else if (gs->has_clubhouse) { wx = gs->clubhouse_gx + 2; wy = gs->clubhouse_gy + 3; }
                }
                if (wx < 2) wx = 2; if (wx >= gw - 2) wx = gw - 3;
                if (wy < 2) wy = 2; if (wy >= gh - 2) wy = gh - 3;
                uint8_t dest_sf = gs->grid[wx][wy].surface;
                if (dest_sf != SURF_WATER && dest_sf != SURF_SAND && dest_sf != SURF_GREEN) {
                    ct->target_x = TO_FIXED(wx) + FIXED_HALF;
                    ct->target_y = TO_FIXED(wy) + FIXED_HALF;
                    ct->facing_angle = fixed_atan2(ct->target_y - ct->y, ct->target_x - ct->x);
                }
            } else {
                uint8_t base_a = fixed_atan2(cdy, cdx);
                static const int8_t steer_offs[5] = { 0, 32, -32, 64, -64 };
                bool moved = false;
                for (int si = 0; si < 5; ++si) {
                    uint8_t try_a = (uint8_t)(base_a + steer_offs[si]);
                    fixed nx = ct->x + FMUL(ct->speed, fixed_cos(try_a));
                    fixed ny = ct->y + FMUL(ct->speed, fixed_sin(try_a));
                    int gx_n = FROM_FIXED(nx), gy_n = FROM_FIXED(ny);
                    if (gx_n >= 1 && gx_n < gw - 1 && gy_n >= 1 && gy_n < gh - 1) {
                        uint8_t sf = gs->grid[gx_n][gy_n].surface;
                        if (sf != SURF_WATER && sf != SURF_SAND && sf != SURF_GREEN) {
                            ct->facing_angle = try_a;
                            ct->x = nx;
                            ct->y = ny;
                            moved = true;
                            break;
                        }
                    }
                }
                if (!moved) {
                    ct->target_x = ct->x;
                    ct->target_y = ct->y;
                    ct->wait_timer = 20;
                }
            }
            ct->current_z = golf_get_ground_z_fixed(gs, ct->x, ct->y);
        }

        /* 5. Spawn & Simulate Paying SimGolf Resort Guests (Realistic Singles & Doubles with Tee-Time Spacing!) */
        int max_active_guests = (gs->hole_count <= 1) ? 2 : (2 + (gs->hole_count + 1) / 2);
        if (max_active_guests > 7) max_active_guests = 7;
        if (--gs->guest_spawn_timer <= 0) {
            int cur_g = 0;
            bool hole1_busy = false;
            int free_slots[2] = { -1, -1 };
            int free_cnt = 0;
            for (int i = 0; i < MAX_SIM_GUESTS; ++i) {
                if (gs->guests[i].active) {
                    cur_g++;
                    if (gs->guests[i].hole_idx == 0 &&
                        (gs->guests[i].state == GUEST_WALK_TO_TEE || gs->guests[i].state == GUEST_TEEING_OFF)) {
                        hole1_busy = true;
                    }
                } else if (free_cnt < 2) {
                    free_slots[free_cnt++] = i;
                }
            }

            if (hole1_busy) {
                /* Starter holds next tee time until Hole 1 tee is clear — zero crowding! */
                gs->guest_spawn_timer = 150;
            } else {
                gs->guest_spawn_timer = 480 + (int32_t)(core_rand() % 360);
                if (cur_g < max_active_guests && free_cnt > 0 && gs->has_tee) {
                    /* Spawn either a Single (1 golfer) or a Double (2 golfers side-by-side) */
                    int group_sz = ((core_rand() % 100) < 48 && free_cnt >= 2 && cur_g + 2 <= max_active_guests) ? 2 : 1;
                    int hx = -1, hy = -1;
                    bool has_vip_facility = find_feature_near(gs, FEAT_HELIPAD, 48, 48, 120, &hx, &hy) ||
                                            find_feature_near(gs, FEAT_RESORT_HOTEL, 48, 48, 120, &hx, &hy);
                    int start_x = gs->has_clubhouse ? (gs->clubhouse_gx + 2) : gs->tee_gx;
                    int start_y = gs->has_clubhouse ? (gs->clubhouse_gy + 2) : gs->tee_gy;
                    if (start_x >= gw - 1) start_x = gw - 2;
                    if (start_y >= gh - 1) start_y = gh - 2;
                    int t0x = (gs->hole_count > 1) ? gs->holes[0].tee_gx : gs->tee_gx;
                    int t0y = (gs->hole_count > 1) ? gs->holes[0].tee_gy : gs->tee_gy;

                    for (int m = 0; m < group_sz; ++m) {
                        SimGuest *g = &gs->guests[free_slots[m]];
                        memset(g, 0, sizeof(*g));
                        g->active = true;
                        g->is_vip = has_vip_facility && ((core_rand() % 3) == 0);
                        strncpy(g->name, guest_names[core_rand() % 16], sizeof(g->name) - 1);
                        g->state = GUEST_WALK_TO_TEE;
                        g->hole_idx = 0;
                        g->partner_ox = (group_sz == 2) ? ((m == 0) ? -44000 : 44000) : 0;
                        g->partner_oy = (group_sz == 2) ? ((m == 0) ?  24000 :-24000) : 0;
                        g->x = TO_FIXED(start_x) + FIXED_HALF + g->partner_ox;
                        g->y = TO_FIXED(start_y) + FIXED_HALF + g->partner_oy;
                        g->current_z = golf_get_ground_z_fixed(gs, g->x, g->y);
                        g->target_x = TO_FIXED(t0x) + FIXED_HALF + g->partner_ox;
                        g->target_y = TO_FIXED(t0y) + FIXED_HALF + g->partner_oy;
                        g->facing_angle = fixed_atan2(g->target_y - g->y, g->target_x - g->x);
                        g->energy = 85 + (int32_t)(core_rand() % 15);
                        g->thirst = 15 + (int32_t)(core_rand() % 25);
                        g->happiness = 74;
                        g->wallet = g->is_vip ? 450 : 180;
                        g->skill_len  = 3 + (int32_t)(core_rand() % 7);
                        g->skill_acc  = 3 + (int32_t)(core_rand() % 7);
                        g->skill_imag = 3 + (int32_t)(core_rand() % 7);
                        g->sprite_idx = (uint8_t)(core_rand() & 31u);
                        g->timer = m * 18;
                    }
                }
            }
        }

        for (int i = 0; i < MAX_SIM_GUESTS; ++i) {
            SimGuest *g = &gs->guests[i];
            if (!g->active) continue;
            g->anim_frame++;
            if (g->thought_timer > 0) g->thought_timer--;

            fixed dx = g->target_x - g->x, dy = g->target_y - g->y;
            fixed dist = fixed_sqrt(FMUL(dx, dx) + FMUL(dy, dy));
            fixed spd = 1850 + gs->marshal_count * 260;

            if (dist > spd) {
                g->facing_angle = fixed_atan2(dy, dx);
                g->x += FDIV(FMUL(dx, spd), dist);
                g->y += FDIV(FMUL(dy, spd), dist);
                g->current_z = golf_get_ground_z_fixed(gs, g->x, g->y);
                continue;
            }
            g->x = g->target_x;
            g->y = g->target_y;
            g->current_z = golf_get_ground_z_fixed(gs, g->x, g->y);

            if (g->timer > 0) {
                g->timer--;
                continue;
            }

            if (g->state == GUEST_WALK_TO_TEE) {
                if (g->hole_idx == 0) {
                    /* Pay Green Fee at 1st Tee! */
                    int32_t fair_fee = 35 + (gs->fun_rating * 3) / 4 + gs->hole_count * 8;
                    if (gs->green_fee > fair_fee + 45 && !g->is_vip) {
                        strncpy(g->thought, "Green fee is too steep! I'm leaving!", sizeof(g->thought) - 1);
                        g->thought_timer = 140;
                        g->happiness -= 25;
                        g->state = GUEST_LEAVING;
                        g->timer = 90;
                        continue;
                    }
                    int32_t fee = g->is_vip ? (gs->green_fee + 40) : gs->green_fee;
                    gs->club_funds += fee;
                    gs->revenue_today += fee;
                    gs->guests_served++;
                    spawn_cash_float(gs, g->x, g->y, fee, g->is_vip ? "VIP GREEN FEE" : "GREEN FEE");
                    if (gs->green_fee <= fair_fee) {
                        strncpy(g->thought, "Great value green fee! Let's play!", sizeof(g->thought) - 1);
                        g->happiness += 8;
                    } else {
                        strncpy(g->thought, "Pricey round, hope the course delivers!", sizeof(g->thought) - 1);
                    }
                    g->thought_timer = 120;
                }
                /* Check for bench on tee to restore energy */
                int bx = 0, by = 0;
                if (g->energy < 55 && find_feature_near(gs, FEAT_BENCH, FROM_FIXED(g->x), FROM_FIXED(g->y), 5, &bx, &by)) {
                    g->energy = 95;
                    g->happiness += 8;
                    strncpy(g->thought, "Nice bench by the tee — feeling rested!", sizeof(g->thought) - 1);
                    g->thought_timer = 110;
                }
                g->state = GUEST_TEEING_OFF;
                g->timer = 45;
            } else if (g->state == GUEST_TEEING_OFF) {
                int h = g->hole_idx;
                int mx = (gs->hole_count > 1) ? gs->holes[h].dogleg_gx : ((gs->tee_gx + gs->pin_gx) / 2);
                int my = (gs->hole_count > 1) ? gs->holes[h].dogleg_gy : ((gs->tee_gy + gs->pin_gy) / 2);
                g->target_x = TO_FIXED(mx) + FIXED_HALF + g->partner_ox;
                g->target_y = TO_FIXED(my) + FIXED_HALF + g->partner_oy;
                g->state = GUEST_PLAYING_HOLE;
                g->timer = 45;
            } else if (g->state == GUEST_PLAYING_HOLE) {
                int h = g->hole_idx;
                int px = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
                int py = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
                if (abs(FROM_FIXED(g->x) - px) > 2 || abs(FROM_FIXED(g->y) - py) > 2) {
                    /* Approach green while keeping partner side-by-side spacing */
                    g->target_x = TO_FIXED(px) + FIXED_HALF + g->partner_ox;
                    g->target_y = TO_FIXED(py) + FIXED_HALF + g->partner_oy;
                    g->timer = 50;
                } else {
                    /* Finished hole! Evaluate SimGolf hole design & resort amenities */
                    g->energy -= 14;
                    g->thirst += 18;
                    int fx = 0, fy = 0;
                    if (gs->weed_count > 8 && (core_rand() % 3) == 0) {
                        strncpy(g->thought, "Too many weeds! Hire a greenskeeper!", sizeof(g->thought) - 1);
                        g->happiness -= 8;
                    } else if (g->thirst > 60 && find_feature_near(gs, FEAT_SNACK_SHACK, px, py, 18, &fx, &fy)) {
                        gs->club_funds += 18;
                        gs->revenue_today += 18;
                        g->thirst = 10;
                        g->happiness += 10;
                        spawn_cash_float(gs, g->x, g->y, 18, "SNACK BAR");
                        strncpy(g->thought, "Cold burger & drink at the Snack Bar!", sizeof(g->thought) - 1);
                    } else if (g->thirst > 70) {
                        strncpy(g->thought, "I'm thirsty — needs a Snack Shack!", sizeof(g->thought) - 1);
                        g->happiness -= 6;
                    } else if (gs->rating_imagination >= 72 && (core_rand() & 1)) {
                        strncpy(g->thought, "Brilliant risk-reward hole design!", sizeof(g->thought) - 1);
                        g->happiness += 7;
                    } else if (gs->rating_scenery >= 75) {
                        strncpy(g->thought, "Gorgeous trees and landmarks!", sizeof(g->thought) - 1);
                        g->happiness += 7;
                    } else if (g->energy < 35) {
                        strncpy(g->thought, "Getting tired — could use more benches!", sizeof(g->thought) - 1);
                    } else {
                        strncpy(g->thought, "Fun hole! Ready for the next tee!", sizeof(g->thought) - 1);
                    }
                    g->thought_timer = 130;
                    if (g->happiness > 100) g->happiness = 100;
                    if (g->happiness < 10) g->happiness = 10;

                    if (g->hole_idx + 1 < gs->hole_count && gs->holes[g->hole_idx + 1].active) {
                        g->hole_idx++;
                        g->target_x = TO_FIXED(gs->holes[g->hole_idx].tee_gx) + FIXED_HALF + g->partner_ox;
                        g->target_y = TO_FIXED(gs->holes[g->hole_idx].tee_gy) + FIXED_HALF + g->partner_oy;
                        g->state = GUEST_WALK_TO_TEE;
                        g->timer = 45;
                    } else {
                        /* Visit Pro Shop / Hotel / Marina before departing! */
                        g->state = GUEST_VISITING_FACILITY;
                        if (find_feature_near(gs, FEAT_PRO_SHOP, px, py, 95, &fx, &fy)) {
                            g->target_x = TO_FIXED(fx) + FIXED_HALF;
                            g->target_y = TO_FIXED(fy) + FIXED_HALF;
                        } else if (gs->has_clubhouse) {
                            g->target_x = TO_FIXED(gs->clubhouse_gx + 1) + FIXED_HALF;
                            g->target_y = TO_FIXED(gs->clubhouse_gy + 2) + FIXED_HALF;
                        }
                        g->timer = 35;
                    }
                }
            } else if (g->state == GUEST_VISITING_FACILITY) {
                int fx = 0, fy = 0;
                int32_t spend = 0;
                const char *lbl = "PRO SHOP";
                if (find_feature_near(gs, FEAT_RESORT_HOTEL, FROM_FIXED(g->x), FROM_FIXED(g->y), 30, &fx, &fy) && (core_rand() & 1)) {
                    spend = g->is_vip ? 220 : 135;
                    lbl = "RESORT HOTEL";
                    strncpy(g->thought, "Booked a suite at the Resort Hotel!", sizeof(g->thought) - 1);
                } else if (find_feature_near(gs, FEAT_PRO_SHOP, FROM_FIXED(g->x), FROM_FIXED(g->y), 20, &fx, &fy)) {
                    spend = g->is_vip ? 85 : 42;
                    lbl = "PRO SHOP";
                    strncpy(g->thought, "Picked up new clubs at the Pro Shop!", sizeof(g->thought) - 1);
                } else if (find_feature_near(gs, FEAT_MARINA, FROM_FIXED(g->x), FROM_FIXED(g->y), 40, &fx, &fy)) {
                    spend = 95;
                    lbl = "MARINA";
                    strncpy(g->thought, "Chartering a sunset sail at the Marina!", sizeof(g->thought) - 1);
                }
                if (spend > 0) {
                    gs->club_funds += spend;
                    gs->revenue_today += spend;
                    spawn_cash_float(gs, g->x, g->y, spend, lbl);
                    g->thought_timer = 120;
                }
                g->state = GUEST_LEAVING;
                g->timer = 60;
            } else {
                g->active = false;
            }
        }
    }
}
#else
void golf_start_simgolf_career(GolfState *gs, uint32_t seed) { golf_generate_hole_keep_theme(gs, seed); }
bool golf_auto_route_next_hole(GolfState *gs) { (void)gs; return false; }
bool golf_hire_staff(GolfState *gs, int32_t staff_type) { (void)gs; (void)staff_type; return false; }
void golf_adjust_green_fee(GolfState *gs, int32_t delta) { (void)gs; (void)delta; }
bool golf_upgrade_skill(GolfState *gs, int32_t skill_idx) { (void)gs; (void)skill_idx; return false; }
void golf_generate_9hole_course(GolfState *gs, uint32_t seed) {
    golf_generate_hole_keep_theme(gs, seed);
}
#endif
