#define SDL_MAIN_HANDLED
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL2/SDL.h>
#include "golf_core.h"
#include "golf_save.h"
#include "sim_sprites.h"
#include "gpu_render.h"

static bool is_playing_surf(uint8_t s) {
    return (s == SURF_FAIRWAY || s == SURF_TEE || s == SURF_GREEN ||
            s == SURF_SAND || s == SURF_BRIDGE);
}

static bool check_caddy_shack(const GolfState *gs, const char *label, int seed_idx) {
    int gw = (gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
    int gh = (gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
    if (!gs->has_caddy_shack) {
        printf("[FAIL] %s #%d: has_caddy_shack is false\n", label, seed_idx);
        return false;
    }
    int cs_count = 0;
    int found_x = -1, found_y = -1;
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            if (gs->grid[x][y].feature == FEAT_CADDY_SHACK) {
                cs_count++;
                found_x = x;
                found_y = y;
            }
        }
    }
    if (cs_count != 1) {
        printf("[FAIL] %s #%d: expected 1 FEAT_CADDY_SHACK in %dx%d, got %d\n",
               label, seed_idx, gw, gh, cs_count);
        return false;
    }
    int cx = gs->caddy_shack_gx;
    int cy = gs->caddy_shack_gy;
    if (cx < 0 || cx >= gw || cy < 0 || cy >= gh) {
        printf("[FAIL] %s #%d: CS(%d,%d) out of active bounds %dx%d\n",
               label, seed_idx, cx, cy, gw, gh);
        return false;
    }
    if (cx != found_x || cy != found_y) {
        printf("[FAIL] %s #%d: CS coords(%d,%d) != grid tile(%d,%d)\n",
               label, seed_idx, cx, cy, found_x, found_y);
        return false;
    }
    for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
            int nx = cx + dx, ny = cy + dy;
            if (nx < 0 || nx >= gw || ny < 0 || ny >= gh) continue;
            uint8_t s = gs->grid[nx][ny].surface;
            if (is_playing_surf(s)) {
                printf("[FAIL] %s #%d: CS(%d,%d) touches playing surf=%u at (%d,%d)\n",
                       label, seed_idx, cx, cy, (unsigned)s, nx, ny);
                return false;
            }
        }
    }
    int n_holes = (gs->hole_count > 1) ? gs->hole_count : 1;
    for (int h = 0; h < n_holes; ++h) {
        int32_t tx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
        int32_t ty = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
        int32_t px_h = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int32_t py_h = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        int32_t vx = px_h - tx;
        int32_t vy = py_h - ty;
        int32_t l2 = vx * vx + vy * vy;
        if (l2 > 0) {
            int32_t px = cx - tx;
            int32_t py = cy - ty;
            int32_t dot = px * vx + py * vy;
            int32_t margin = l2 / 12;
            if (dot >= -margin && dot <= l2 + margin) {
                int32_t cross = px * vy - py * vx;
                if ((int64_t)cross * (int64_t)cross < 36LL * (int64_t)l2) {
                    printf("[FAIL] %s #%d: CS(%d,%d) inside hole %d corridor tee(%d,%d)->pin(%d,%d)\n",
                           label, seed_idx, cx, cy, h + 1, tx, ty, px_h, py_h);
                    return false;
                }
            }
        }
    }
    return true;
}

int main(void) {
    static GolfState gs;
    static GolfState gs_loaded;
    static GpuRenderContext rc;

    printf("=== DUFFER-PRO 2.0 VERIFICATION SUITE (1920x1080 GPU RENDER + 9-HOLE) ===\n");

    /* 1. Automated Caddy Shack Off-Hole Check: 10 1-hole seeds + 10 9-hole seeds */
    int cs_fail_1h = 0;
    for (int i = 0; i < 10; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        if (i == 0) {
            /* Default Bushwood hole */
        } else {
            golf_generate_hole_keep_theme(&gs, 100001u + (uint32_t)i * 7919u);
        }
        if (!check_caddy_shack(&gs, "1-HOLE", i)) cs_fail_1h++;
    }
    printf("[ASSERT] 1-Hole Caddy Shack Off-Hole (10 seeds, 3 themes): %d failures\n", cs_fail_1h);

    int cs_fail_9h = 0;
    for (int i = 0; i < 10; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        golf_generate_9hole_course(&gs, 550001u + (uint32_t)i * 12347u);
        if (!check_caddy_shack(&gs, "9-HOLE", i)) cs_fail_9h++;
    }
    printf("[ASSERT] 9-Hole Caddy Shack Off-Hole (10 seeds, 3 themes): %d failures\n", cs_fail_9h);
    if (cs_fail_1h > 0 || cs_fail_9h > 0) return 1;

    /* 2. Save / Load Binary Round-Trip Test (9-hole 96x96 course) */
    const char *test_save = "saves/test_verify.duf";
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 20261218u);
    int edit_x = 12, edit_y = 14;
    gs.grid[edit_x][edit_y].surface = SURF_ROUGH;
    gs.grid[edit_x][edit_y].feature = FEAT_FLOWERING;
    gs.grid[edit_x][edit_y].variant = 5;
    if (!golf_save_course(&gs, test_save)) {
        printf("[FAIL] golf_save_course failed to write %s\n", test_save);
        return 1;
    }
    memset(&gs_loaded, 0, sizeof(gs_loaded));
    if (!golf_load_course(&gs_loaded, test_save)) {
        printf("[FAIL] golf_load_course failed to read %s\n", test_save);
        return 1;
    }
    bool save_ok = (gs_loaded.grid_w == 96 &&
                    gs_loaded.grid_h == 96 &&
                    gs_loaded.hole_count == 9 &&
                    gs_loaded.grid[edit_x][edit_y].feature == FEAT_FLOWERING &&
                    gs_loaded.grid[edit_x][edit_y].variant == 5);
    for (int h = 0; h < 9 && save_ok; ++h) {
        if (gs_loaded.holes[h].tee_gx != gs.holes[h].tee_gx ||
            gs_loaded.holes[h].tee_gy != gs.holes[h].tee_gy ||
            gs_loaded.holes[h].pin_gx != gs.holes[h].pin_gx ||
            gs_loaded.holes[h].pin_gy != gs.holes[h].pin_gy ||
            gs_loaded.holes[h].par != gs.holes[h].par) {
            save_ok = false;
        }
    }
    remove(test_save);
    if (!save_ok) {
        printf("[FAIL] Save/Load round-trip mismatch! gw=%d gh=%d holes=%d feat=%u var=%u\n",
               gs_loaded.grid_w, gs_loaded.grid_h, gs_loaded.hole_count,
               (unsigned)gs_loaded.grid[edit_x][edit_y].feature,
               (unsigned)gs_loaded.grid[edit_x][edit_y].variant);
        return 1;
    }
    printf("[ASSERT] Save/Load Round-Trip (96x96, 9 holes + edited tile): PASS\n");

    /* 3. Harmonious Build Mode Check (TOOL_LANDSCAPE_MIX across 6x2 rough strip) */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 90125u);
    gs.mode = MODE_BUILD;
    gs.harmonious_build = true;
    gs.brush_size = 1;
    golf_set_build_category(&gs, BUILD_CAT_SCENERY);
    golf_set_tool(&gs, TOOL_LANDSCAPE_MIX);
    int base_x = -1, base_y = -1;
    for (int y = 4; y < 86 && base_x < 0; ++y) {
        for (int x = 4; x < 86; ++x) {
            bool all_rough = true;
            for (int dy = 0; dy < 2 && all_rough; ++dy) {
                for (int dx = 0; dx < 6; ++dx) {
                    if (gs.grid[x + dx][y + dy].surface != SURF_ROUGH) {
                        all_rough = false;
                        break;
                    }
                }
            }
            if (all_rough) { base_x = x; base_y = y; break; }
        }
    }
    if (base_x < 0) {
        printf("[FAIL] Could not find 6x2 rough strip for harmonious build test\n");
        return 1;
    }
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 6; ++dx) {
            gs.grid[base_x + dx][base_y + dy].feature = FEAT_NONE;
            gs.grid[base_x + dx][base_y + dy].variant = 0;
        }
    }
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 6; ++dx) {
            golf_build_apply_tool(&gs, base_x + dx, base_y + dy);
        }
    }
    bool var_seen[8] = { false };
    bool feat_seen[64] = { false };
    int distinct_vars = 0, distinct_feats = 0, placed = 0;
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 6; ++dx) {
            uint8_t f = gs.grid[base_x + dx][base_y + dy].feature;
            uint8_t v = gs.grid[base_x + dx][base_y + dy].variant & 7u;
            if (f != FEAT_NONE) {
                placed++;
                if (f < 64 && !feat_seen[f]) { feat_seen[f] = true; distinct_feats++; }
                if (!var_seen[v]) { var_seen[v] = true; distinct_vars++; }
            }
        }
    }
    printf("[ASSERT] Harmonious Build (TOOL_LANDSCAPE_MIX 6x2): placed=%d, distinct_variants=%d, distinct_features=%d\n",
           placed, distinct_vars, distinct_feats);
    if (distinct_vars < 3 && distinct_feats < 3) {
        printf("[FAIL] Harmonious build lacked variety!\n");
        return 1;
    }

    /* 4. Initialize SDL2 Software Renderer at 1920x1080 */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("[FAIL] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    const int W = 1920, H = 1080;
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) {
        printf("[FAIL] SDL_CreateRGBSurfaceWithFormat failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_Renderer *ren = SDL_CreateSoftwareRenderer(surf);
    if (!ren) {
        printf("[FAIL] SDL_CreateSoftwareRenderer failed: %s\n", SDL_GetError());
        SDL_FreeSurface(surf);
        SDL_Quit();
        return 1;
    }
    if (!gpu_render_init(&rc, ren, W, H)) {
        printf("[FAIL] gpu_render_init failed!\n");
        SDL_DestroyRenderer(ren);
        SDL_FreeSurface(surf);
        SDL_Quit();
        return 1;
    }
    printf("[INIT] SDL2 Software Renderer ready (%dx%d), sprites=%d\n", W, H, SIM_SPR_COUNT);

    /* 5. Scroll FPS Benchmark on 96x96 9-hole board (software renderer!) */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    golf_set_mode(&gs, MODE_PLAY);
    for (int t = 0; t < 180; ++t) golf_tick(&gs);
    rc.zoom = 0.72f;
    rc.zoom_idx = 2;
    gpu_center_camera_on(&rc, gs.tee_gx, gs.tee_gy, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    rc.tick_count = 1;
    gpu_render_frame(&rc, &gs); /* warm-up chunk cache */

    Uint32 t0 = SDL_GetTicks();
    const int FRAMES = 30;
    for (int f = 0; f < FRAMES; ++f) {
        rc.camera_x -= 14.0f;
        rc.camera_y += 7.0f;
        rc.tick_count++;
        gpu_render_frame(&rc, &gs);
    }
    Uint32 t1 = SDL_GetTicks();
    double avg_ms = (double)(t1 - t0) / (double)FRAMES;
    double est_fps = (avg_ms > 0.01) ? (1000.0 / avg_ms) : 999.0;
    printf("[PERF] 1920x1080 96x96 9-Hole 30-frame SCROLL (SDL Software Renderer): %.2f ms/frame (%.1f FPS)\n",
           avg_ms, est_fps);

    /* 6. Capture all 6 1920x1080 screenshots */
    /* 6a. Splash */
    gs.mode = MODE_SPLASH;
    rc.tick_count = 45;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_splash.bmp");
    printf("[1/6] Saved verify_v2_splash.bmp\n");

    /* 6b. Setup (9-hole selected) */
    gs.mode = MODE_SETUP;
    gs.setup_hole_count = 9;
    rc.tick_count = 60;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_setup.bmp");
    printf("[2/6] Saved verify_v2_setup.bmp\n");

    /* 6c. 9-Hole Bushwood Play (Tee 1 / Clubhouse / Danny / Caddy / Rivals / HUD / Radar) */
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    golf_set_mode(&gs, MODE_PLAY);
    for (int t = 0; t < 90; ++t) golf_tick(&gs);
    rc.zoom = 0.72f;
    rc.zoom_idx = 2;
    gpu_center_camera_on(&rc, gs.tee_gx, gs.tee_gy - 2, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    rc.tick_count = 120;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_9hole_bushwood.bmp");
    printf("[3/6] Saved verify_v2_9hole_bushwood.bmp (Par=%d, Tee=%d,%d, CH=%d,%d, CS=%d,%d)\n",
           gs.total_par, gs.tee_gx, gs.tee_gy, gs.clubhouse_gx, gs.clubhouse_gy, gs.caddy_shack_gx, gs.caddy_shack_gy);

    /* 6d. 9-Hole Bushwood Build Mode (Scenery / Harmonious Mix dock + HD thumbnails) */
    golf_set_mode(&gs, MODE_BUILD);
    golf_set_build_category(&gs, BUILD_CAT_SCENERY);
    golf_set_tool(&gs, TOOL_LANDSCAPE_MIX);
    gs.harmonious_build = true;
    rc.mouse_gx = gs.tee_gx + 3;
    rc.mouse_gy = gs.tee_gy - 4;
    rc.mouse_valid = true;
    rc.tick_count = 140;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_9hole_build.bmp");
    printf("[4/6] Saved verify_v2_9hole_build.bmp\n");

    /* 6e. 9-Hole La Playa (Burning Man festival / Hole 1) */
    golf_set_theme(&gs, THEME_LA_PLAYA);
    golf_generate_9hole_course(&gs, 777123u);
    golf_set_mode(&gs, MODE_PLAY);
    for (int t = 0; t < 90; ++t) golf_tick(&gs);
    int lx = gs.has_festival ? gs.festival_gx : gs.tee_gx;
    int ly = gs.has_festival ? gs.festival_gy : gs.tee_gy;
    rc.zoom = 0.68f;
    rc.zoom_idx = 2;
    gpu_center_camera_on(&rc, lx, ly, gs.grid[lx][ly].elevation);
    rc.tick_count = 180;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_laplaya.bmp");
    printf("[5/6] Saved verify_v2_laplaya.bmp (Festival=%d,%d, CS=%d,%d)\n",
           lx, ly, gs.caddy_shack_gx, gs.caddy_shack_gy);

    /* 6f. 9-Hole Valkenvania (Castle + Off-Hole Caddy Shack) */
    golf_set_theme(&gs, THEME_VALKENVANIA);
    golf_generate_9hole_course(&gs, 999321u);
    golf_set_mode(&gs, MODE_PLAY);
    golf_click_caddy_shack(&gs);
    for (int t = 0; t < 60; ++t) golf_tick(&gs);
    int vx = gs.has_caddy_shack ? (gs.clubhouse_gx + gs.caddy_shack_gx) / 2 : gs.tee_gx;
    int vy = gs.has_caddy_shack ? (gs.clubhouse_gy + gs.caddy_shack_gy) / 2 : gs.tee_gy;
    rc.zoom = 0.68f;
    rc.zoom_idx = 2;
    gpu_center_camera_on(&rc, vx, vy, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    rc.tick_count = 210;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v2_valkenvania.bmp");
    printf("[6/6] Saved verify_v2_valkenvania.bmp (CH=%d,%d, CS=%d,%d)\n",
           gs.clubhouse_gx, gs.clubhouse_gy, gs.caddy_shack_gx, gs.caddy_shack_gy);

    gpu_render_shutdown(&rc);
    SDL_DestroyRenderer(ren);
    SDL_FreeSurface(surf);
    SDL_Quit();
    printf("=== ALL DUFFER-PRO 2.0 VERIFICATION TESTS PASSED ===\n");
    return 0;
}
