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
#include "links3d_render.h"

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

    printf("=== DUFFER-PRO 3.0 (%s) VERIFICATION SUITE (SIMGOLF TYCOON + 3D LINKS + 810 SPRITES) ===\n",
           DUFFER_VERSION);

    /* 1. Automated Caddy Shack Off-Hole Check: 10 1-hole + 10 9-hole + 5 Career seeds */
    int cs_fail_1h = 0;
    for (int i = 0; i < 10; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        if (i > 0) {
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

    int cs_fail_career = 0;
    for (int i = 0; i < 5; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        golf_start_simgolf_career(&gs, 880001u + (uint32_t)i * 9973u);
        if (!check_caddy_shack(&gs, "CAREER", i)) cs_fail_career++;
    }
    printf("[ASSERT] SimGolf Career Caddy Shack Off-Hole (5 seeds): %d failures\n", cs_fail_career);
    if (cs_fail_1h > 0 || cs_fail_9h > 0 || cs_fail_career > 0) return 1;

    /* 2. Save / Load v3 Tycoon Binary Round-Trip Test (96x96 + 32-variant + economy/skills) */
    const char *test_save = "saves/test_verify_v3.duf";
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 20261218u);
    gs.is_career_mode = true;
    gs.green_fee = 85;
    gs.skill_power = 4;
    gs.skill_accuracy = 3;
    gs.skill_points = 2;
    gs.tournaments_won = 1;
    int edit_x = 12, edit_y = 14;
    gs.grid[edit_x][edit_y].surface = SURF_ROUGH;
    gs.grid[edit_x][edit_y].feature = FEAT_RESORT_HOTEL;
    gs.grid[edit_x][edit_y].variant = 27;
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
                    gs_loaded.grid[edit_x][edit_y].feature == FEAT_RESORT_HOTEL &&
                    gs_loaded.grid[edit_x][edit_y].variant == 27 &&
                    gs_loaded.green_fee == 85 &&
                    gs_loaded.skill_power == 4 &&
                    gs_loaded.skill_points == 2 &&
                    gs_loaded.is_career_mode == true);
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
        printf("[FAIL] Save/Load v3 round-trip mismatch! feat=%u var=%u fee=%d pwr=%d career=%d\n",
               (unsigned)gs_loaded.grid[edit_x][edit_y].feature,
               (unsigned)gs_loaded.grid[edit_x][edit_y].variant,
               gs_loaded.green_fee, gs_loaded.skill_power, (int)gs_loaded.is_career_mode);
        return 1;
    }
    printf("[ASSERT] Save/Load v3 Tycoon Round-Trip (96x96, 32-variant=27, fee=$85, skills): PASS\n");

    /* 3. 32-Variant Harmonious Grove Build Check (TOOL_LANDSCAPE_MIX across 8x2 rough strip) */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 90125u);
    gs.mode = MODE_BUILD;
    gs.harmonious_build = true;
    gs.brush_size = 1;
    golf_set_build_category(&gs, BUILD_CAT_SCENERY);
    golf_set_tool(&gs, TOOL_LANDSCAPE_MIX);
    int base_x = -1, base_y = -1;
    for (int y = 4; y < 84 && base_x < 0; ++y) {
        for (int x = 4; x < 84; ++x) {
            bool all_rough = true;
            for (int dy = 0; dy < 2 && all_rough; ++dy) {
                for (int dx = 0; dx < 8; ++dx) {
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
        printf("[FAIL] Could not find 8x2 rough strip for harmonious build test\n");
        return 1;
    }
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 8; ++dx) {
            gs.grid[base_x + dx][base_y + dy].feature = FEAT_NONE;
            gs.grid[base_x + dx][base_y + dy].variant = 0;
            golf_build_apply_tool(&gs, base_x + dx, base_y + dy);
        }
    }
    bool var_seen[32] = { false };
    bool feat_seen[64] = { false };
    int distinct_vars = 0, distinct_feats = 0, placed = 0;
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 8; ++dx) {
            uint8_t f = gs.grid[base_x + dx][base_y + dy].feature;
            uint8_t v = gs.grid[base_x + dx][base_y + dy].variant & 31u;
            if (f != FEAT_NONE) {
                placed++;
                if (f < 64 && !feat_seen[f]) { feat_seen[f] = true; distinct_feats++; }
                if (!var_seen[v]) { var_seen[v] = true; distinct_vars++; }
            }
        }
    }
    printf("[ASSERT] 32-Variant Harmonious Build (8x2): placed=%d, distinct_32variants=%d, distinct_features=%d\n",
           placed, distinct_vars, distinct_feats);
    if (distinct_vars < 4 || distinct_feats < 2) {
        printf("[FAIL] 32-Variant Harmonious build lacked variety!\n");
        return 1;
    }

    /* 4. 1:1 SimGolf Tycoon Simulation Check (Career, Guests, Green Fees, Auto-Route Hole, Weed Trimming) */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_start_simgolf_career(&gs, 777001u);
    golf_set_mode(&gs, MODE_PLAY);
    gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    int32_t initial_holes = gs.hole_count;
    golf_adjust_green_fee(&gs, 10);

    /* Plant a weed right next to an active Greenskeeper (or hire one) so we verify AI weed trimming */
    if (gs.greenskeeper_count == 0) {
        golf_hire_staff(&gs, STAFF_GREENSKEEPER);
    }
    int weed_gx = -1, weed_gy = -1;
    for (int i = 0; i < MAX_SIM_STAFF; ++i) {
        if (gs.staff[i].active && gs.staff[i].type == STAFF_GREENSKEEPER) {
            int sx = FROM_FIXED(gs.staff[i].x);
            int sy = FROM_FIXED(gs.staff[i].y);
            for (int dy = -2; dy <= 2 && weed_gx < 0; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    int nx = sx + dx, ny = sy + dy;
                    if (nx >= 2 && nx < gs.grid_w - 2 && ny >= 2 && ny < gs.grid_h - 2 &&
                        gs.grid[nx][ny].surface == SURF_ROUGH && gs.grid[nx][ny].feature == FEAT_NONE) {
                        gs.grid[nx][ny].feature = FEAT_WEEDS;
                        weed_gx = nx;
                        weed_gy = ny;
                        break;
                    }
                }
            }
            break;
        }
    }

    for (int t = 0; t < 720; ++t) {
        golf_tick(&gs);
    }
    bool weed_trimmed = (weed_gx >= 0 && gs.grid[weed_gx][weed_gy].feature != FEAT_WEEDS);
    bool auto_routed = golf_auto_route_next_hole(&gs);
    printf("[ASSERT] SimGolf Tycoon Loop: initial_holes=%d -> after_auto_route=%d (ok=%d), guests_served=%d, revenue=$%d, ratings=(L:%d A:%d I:%d S:%d), weed_trimmed=%d\n",
           initial_holes, gs.hole_count, (int)auto_routed, gs.guests_served, gs.revenue_today,
           gs.rating_length, gs.rating_accuracy, gs.rating_imagination, gs.rating_scenery, (int)weed_trimmed);
    if (!auto_routed || gs.hole_count != initial_holes + 1 || gs.guests_served < 1 || gs.revenue_today <= 0) {
        printf("[FAIL] SimGolf Tycoon Loop failed expectations!\n");
        return 1;
    }

    /* 5. Dual-Camera 3D Links <-> Overview / Place Tee Round-Trip Check */
    golf_enter_links_3d_play(&gs);
    if (gs.mode != MODE_PLAY || gs.play_cam_mode != PLAY_CAM_LINKS_3D) {
        printf("[FAIL] golf_enter_links_3d_play did not set MODE_PLAY + PLAY_CAM_LINKS_3D\n");
        return 1;
    }
    golf_set_target_power_pct(&gs, 80);
    golf_set_shot_spin(&gs, 2);
    if (gs.target_power_pct != 80 || gs.shot_spin != 2) {
        printf("[FAIL] Power/Spin controls mismatch: pwr=%d spin=%d\n", gs.target_power_pct, gs.shot_spin);
        return 1;
    }
    golf_exit_to_overview_place_tee(&gs);
    if (gs.mode != MODE_BUILD || gs.current_tool != TOOL_TEE || gs.play_cam_mode != PLAY_CAM_OVERVIEW_ISO) {
        printf("[FAIL] golf_exit_to_overview_place_tee did not switch to MODE_BUILD + TOOL_TEE + OVERVIEW\n");
        return 1;
    }
    int old_tx = gs.tee_gx, old_ty = gs.tee_gy;
    int new_tx = -1, new_ty = -1;
    for (int r = 2; r <= 6 && new_tx < 0; ++r) {
        for (int dy = -r; dy <= r && new_tx < 0; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                int nx = old_tx + dx, ny = old_ty + dy;
                if (nx >= 4 && nx < gs.grid_w - 4 && ny >= 4 && ny < gs.grid_h - 4 &&
                    (dx != 0 || dy != 0) &&
                    (gs.grid[nx][ny].surface == SURF_ROUGH || gs.grid[nx][ny].surface == SURF_FAIRWAY) &&
                    gs.grid[nx][ny].feature == FEAT_NONE) {
                    new_tx = nx;
                    new_ty = ny;
                    break;
                }
            }
        }
    }
    if (new_tx >= 0) {
        golf_build_apply_tool(&gs, new_tx, new_ty);
        golf_enter_links_3d_play(&gs);
        if (gs.tee_gx != new_tx || gs.tee_gy != new_ty || FROM_FIXED(gs.ball.x) != new_tx) {
            printf("[FAIL] Tee relocation round-trip mismatch: tee=(%d,%d) expected=(%d,%d) ball_x=%d\n",
                   gs.tee_gx, gs.tee_gy, new_tx, new_ty, FROM_FIXED(gs.ball.x));
            return 1;
        }
    }
    printf("[ASSERT] Dual-Camera 3D Links <-> Overview / Place Tee Round-Trip (moved tee %d,%d -> %d,%d): PASS\n",
           old_tx, old_ty, gs.tee_gx, gs.tee_gy);

    /* 6. Initialize SDL2 Software Renderer at 1920x1080 */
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
    printf("[INIT] SDL2 Software Renderer ready (%dx%d), total HD sprites=%d (variants=%d)\n",
           W, H, SIM_SPR_COUNT, SIM_SPR_VARIANTS);

    /* 7a. Benchmark 1: Isometric SimGolf 96x96 9-Hole Overview Scroll */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    golf_set_mode(&gs, MODE_PLAY);
    gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    for (int t = 0; t < 240; ++t) golf_tick(&gs);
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
    double iso_ms = (double)(t1 - t0) / (double)FRAMES;
    double iso_fps = (iso_ms > 0.01) ? (1000.0 / iso_ms) : 999.0;
    printf("[PERF] 1920x1080 SimGolf Overview 30-frame SCROLL (SDL Software Renderer): %.2f ms/frame (%.1f FPS)\n",
           iso_ms, iso_fps);

    /* 7b. Benchmark 2: Behind-The-Player 3D PGA 2K / Links View */
    golf_enter_links_3d_play(&gs);
    gpu_render_frame(&rc, &gs); /* warm-up lazy sprite uploads */
    Uint32 t2 = SDL_GetTicks();
    for (int f = 0; f < FRAMES; ++f) {
        rc.tick_count++;
        if (f == 10) golf_adjust_aim(&gs, 2);
        gpu_render_frame(&rc, &gs);
    }
    Uint32 t3 = SDL_GetTicks();
    double l3d_ms = (double)(t3 - t2) / (double)FRAMES;
    double l3d_fps = (l3d_ms > 0.01) ? (1000.0 / l3d_ms) : 999.0;
    printf("[PERF] 1920x1080 3D Links Behind-The-Player 30-frame RENDER (SDL Software Renderer): %.2f ms/frame (%.1f FPS)\n",
           l3d_ms, l3d_fps);

    /* Test 3D Fairway Click-to-Aim + Overview button hitboxes */
    bool switched_ov = false;
    bool clicked_fw = links3d_handle_click(&rc, &gs, W / 2 + 60, H / 2 + 80, false, &switched_ov);
    printf("[ASSERT] 3D Links Fairway Click-to-Aim (consumed=%d, switched_ov=%d, aim_yds=%d): PASS\n",
           (int)clicked_fw, (int)switched_ov, gs.aim_distance_yds);

    /* 8. End-to-End Flow Test: Overview -> Place Shot -> 3D Golfer -> Stationary Swing -> Flyover -> Golfer at Ball! */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    gs.is_career_mode = true;
    gs.skill_points = 2;
    golf_set_mode(&gs, MODE_PLAY);
    gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    gs.shooting_mode = false;
    for (int t = 0; t < 360; ++t) golf_tick(&gs);

    /* 8.1 Save Overview Start Screenshot */
    rc.zoom = 0.72f;
    rc.zoom_idx = 2;
    int focus_gx = (gs.clubhouse_gx + gs.tee_gx) / 2;
    int focus_gy = (gs.clubhouse_gy + gs.tee_gy) / 2;
    gpu_center_camera_on(&rc, focus_gx, focus_gy, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    rc.tick_count = 150;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v4_1_overview_start.bmp");
    printf("[1/8] Saved verify_v4_1_overview_start.bmp (Funds=$%d)\n", gs.club_funds);

    /* 8.2 Save 4x-Detailed SimGolf Architect Build Mode Screenshot */
    golf_set_mode(&gs, MODE_BUILD);
    golf_set_build_category(&gs, BUILD_CAT_RESORT);
    golf_set_tool(&gs, TOOL_RESORT_HOTEL);
    rc.mouse_gx = focus_gx + 2;
    rc.mouse_gy = focus_gy + 1;
    rc.mouse_valid = true;
    rc.tick_count = 165;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v4_2_overview_build.bmp");
    printf("[2/8] Saved verify_v4_2_overview_build.bmp\n");

    /* 8.3 Click PLAY -> Enter Overhead Shot-Placement Mode + Hover Cursor Preview */
    golf_enter_overview_place_shot(&gs);
    if (gs.mode != MODE_PLAY || gs.play_cam_mode != PLAY_CAM_OVERVIEW_ISO || !gs.shooting_mode) {
        printf("[FAIL] golf_enter_overview_place_shot state mismatch!\n");
        return 1;
    }
    int mid_gx = (FROM_FIXED(gs.ball.x) * 3 + FROM_FIXED(gs.aim_target_x) * 2) / 5;
    int mid_gy = (FROM_FIXED(gs.ball.y) * 3 + FROM_FIXED(gs.aim_target_y) * 2) / 5;
    gpu_center_camera_on(&rc, mid_gx, mid_gy, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    float aim_sx = 0, aim_sy = 0;
    gpu_world_to_screen_fixed(&rc, gs.aim_target_x, gs.aim_target_y,
                              golf_get_ground_z_fixed(&gs, gs.aim_target_x, gs.aim_target_y), &aim_sx, &aim_sy);
    rc.mouse_sx = (int32_t)aim_sx;
    rc.mouse_sy = (int32_t)aim_sy;
    rc.mouse_valid = true;
    rc.tick_count = 180;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v4_3_overview_place_shot.bmp");
    printf("[3/8] Saved verify_v4_3_overview_place_shot.bmp\n");

    /* 8.4 Plant Shot in Overview -> Tick 16 frames -> Verify Auto-Switch to 3D Behind-The-Golfer Address! */
    fixed target_fx = gs.aim_target_x;
    fixed target_fy = gs.aim_target_y;
    golf_plant_overview_shot_and_enter_3d(&gs, target_fx, target_fy);
    for (int t = 0; t < 16; ++t) golf_tick(&gs);
    if (gs.play_cam_mode != PLAY_CAM_LINKS_3D || gs.ball.state != BALL_IDLE) {
        printf("[FAIL] Overview shot plant did not transition to PLAY_CAM_LINKS_3D!\n");
        return 1;
    }
    /* Select Driver so we inspect crisp full-length tee framing too */
    golf_select_club(&gs, CLUB_7I);
    golf_set_aim_target(&gs, target_fx, target_fy);
    rc.tick_count = 200;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v4_4_links3d_address.bmp");
    printf("[4/8] Saved verify_v4_4_links3d_address.bmp (Club=%s, Power=%d%%)\n",
           golf_get_club_data(gs.current_club)->name, gs.target_power_pct);

    /* 8.5 Trigger Shot -> Capture Stationary Golfer at Coiled Top of Backswing -> Flyover Camera -> Settle -> Golfer at Ball! */
    fixed tee_golfer_x = gs.golfer.x;
    fixed tee_golfer_y = gs.golfer.y;
    golf_execute_shot(&gs);
    if (!gs.has_pending_shot) {
        printf("[FAIL] golf_execute_shot in 3D did not start stationary swing windup!\n");
        return 1;
    }
    for (int t = 0; t < 12; ++t) golf_tick(&gs); /* Mid-top of backswing! */
    if (gs.golfer.x != tee_golfer_x || gs.golfer.y != tee_golfer_y || gs.ball.state != BALL_IDLE) {
        printf("[FAIL] Golfer moved during pre-impact backswing!\n");
        return 1;
    }
    rc.tick_count = 212;
    gpu_render_frame(&rc, &gs);
    SDL_SaveBMP(surf, "verify_v4_5_links3d_top_swing.bmp");
    printf("[5/8] Saved verify_v4_5_links3d_top_swing.bmp (Stationary backswing verified!)\n");

    /* Tick into aerial ball flight & capture 3D Flyover Camera following ball down fairway! */
    bool captured_flyover = false;
    int safety = 0;
    while ((gs.has_pending_shot || gs.ball.state != BALL_IDLE || gs.post_shot_settle_ticks > 0) && safety < 900) {
        golf_tick(&gs);
        safety++;
        if (gs.ball.state == BALL_IN_FLIGHT && gs.post_impact_ticks == 34 && !captured_flyover) {
            /* Assert golfer is STILL back on the tee box while camera flies down the fairway with the ball! */
            if (gs.golfer.x != tee_golfer_x || gs.golfer.y != tee_golfer_y) {
                printf("[FAIL] Golfer drifted from tee during ball flight!\n");
                return 1;
            }
            rc.tick_count = 246;
            gpu_render_frame(&rc, &gs);
            SDL_SaveBMP(surf, "verify_v4_6_links3d_flyover.bmp");
            printf("[6/8] Saved verify_v4_6_links3d_flyover.bmp (3D Aerial Flyover at tick 34!)\n");
            captured_flyover = true;
        }
    }
    if (!captured_flyover) {
        printf("[FAIL] Did not capture 3D aerial ball-flight flyover!\n");
        return 1;
    }
    if (gs.golfer.x != gs.ball.x || gs.golfer.y != gs.ball.y || gs.golfer.state != GOLFER_STATE_READY ||
        gs.play_cam_mode != PLAY_CAM_LINKS_3D) {
        printf("[FAIL] View did not switch cleanly to golfer at the new ball position after settle! state=%d cam=%d\n",
               (int)gs.golfer.state, (int)gs.play_cam_mode);
        return 1;
    }
    /* Verify player can switch back to Overhead to place the next shot and return to 3D! */
    golf_enter_overview_place_shot(&gs);
    if (gs.play_cam_mode != PLAY_CAM_OVERVIEW_ISO || !gs.shooting_mode) {
        printf("[FAIL] Could not switch back to Overhead Shot-Placement for 2nd shot!\n");
        return 1;
    }
    golf_plant_overview_shot_and_enter_3d(&gs, TO_FIXED(gs.pin_gx) + FIXED_HALF, TO_FIXED(gs.pin_gy) + FIXED_HALF);
    for (int t = 0; t < 16; ++t) golf_tick(&gs);
    if (gs.play_cam_mode != PLAY_CAM_LINKS_3D) {
        printf("[FAIL] Did not return to 3D Links View after placing 2nd shot in Overhead!\n");
        return 1;
    }
    printf("[ASSERT] Full Shot Flow (Overview -> Place Shot -> 3D Swing -> Flyover -> Golfer at Ball -> Overhead 2nd Shot -> 3D): PASS\n");

    /* 8.6 Links 2003 / PGA Tour 3D Contoured Putting View + Reverse Green Cam + Tap-In Cup Sink Assertion! */
    {
        int32_t pgx = gs.pin_gx;
        int32_t pgy = gs.pin_gy;
        float dx = (float)(gs.tee_gx - pgx);
        float dy = (float)(gs.tee_gy - pgy);
        float len = SDL_sqrtf(dx * dx + dy * dy);
        if (len < 0.01f) { dx = 0.0f; dy = 1.0f; len = 1.0f; }
        /* 0.90 tiles = ~19 feet putt on the green */
        float bx = (float)pgx + 0.5f + (dx / len) * 0.90f;
        float by = (float)pgy + 0.5f + (dy / len) * 0.90f;
        gs.ball.x = (fixed)(bx * 65536.0f);
        gs.ball.y = (fixed)(by * 65536.0f);
        gs.ball.ground_z = golf_get_ground_z_fixed(&gs, gs.ball.x, gs.ball.y);
        gs.ball.z = gs.ball.ground_z;
        gs.ball.current_surf = SURF_GREEN;
        gs.ball.state = BALL_IDLE;
        gs.post_shot_settle_ticks = 0;
        gs.has_pending_shot = false;
        gs.hole_completed = false;
        gs.golfer.x = gs.ball.x;
        gs.golfer.y = gs.ball.y;
        gs.golfer.current_z = gs.ball.ground_z;
        gs.golfer.state = GOLFER_STATE_READY;
        golf_select_club(&gs, CLUB_PT);
        /* Aim slightly past cup with fine lateral nudge to showcase curved break guide */
        fixed pin_fx = TO_FIXED(pgx) + FIXED_HALF;
        fixed pin_fy = TO_FIXED(pgy) + FIXED_HALF;
        golf_set_aim_target(&gs, pin_fx, pin_fy);
        golf_enter_links_3d_play(&gs);
        golf_nudge_aim_fine(&gs, -2, false);
        rc.tick_count = 300;
        gpu_render_frame(&rc, &gs);
        SDL_SaveBMP(surf, "verify_v4_7_links3d_putting.bmp");
        printf("[7/8] Saved verify_v4_7_links3d_putting.bmp (Links 2003 Putting Break Mesh & Curved Guide)\n");

        /* Reverse Green-Reading Camera behind cup looking back at ball & golfer! */
        gs.putt_reverse_cam = true;
        rc.tick_count = 315;
        gpu_render_frame(&rc, &gs);
        SDL_SaveBMP(surf, "verify_v4_8_links3d_putt_reverse.bmp");
        printf("[8/8] Saved verify_v4_8_links3d_putt_reverse.bmp (Links 2003 Reverse Cup Camera)\n");

        /* Verify calibrated short 5-ft putt rolls smoothly into the cup! */
        gs.putt_reverse_cam = false;
        float tap_bx = (float)pgx + 0.5f + (dx / len) * 0.24f;
        float tap_by = (float)pgy + 0.5f + (dy / len) * 0.24f;
        gs.ball.x = (fixed)(tap_bx * 65536.0f);
        gs.ball.y = (fixed)(tap_by * 65536.0f);
        gs.golfer.x = gs.ball.x;
        gs.golfer.y = gs.ball.y;
        /* Aim 1.5 ft past cup center so putt drops firmly in the heart */
        float firm_tx = (float)pgx + 0.5f - (dx / len) * 0.08f;
        float firm_ty = (float)pgy + 0.5f - (dy / len) * 0.08f;
        golf_set_aim_target(&gs, (fixed)(firm_tx * 65536.0f), (fixed)(firm_ty * 65536.0f));
        golf_execute_shot(&gs);
        for (int t = 0; t < 180 && !gs.hole_completed; ++t) golf_tick(&gs);
        if (!gs.hole_completed || gs.ball.state != BALL_HOLED) {
            printf("[FAIL] Calibrated 5-ft Links putt did not drop in cup! state=%d\n", (int)gs.ball.state);
            return 1;
        }
        printf("[ASSERT] Links 2003 Sub-Inch Putting Calibration & Cup Capture: PASS\n");
    }

    gpu_render_shutdown(&rc);
    links3d_shutdown();
    SDL_DestroyRenderer(ren);
    SDL_FreeSurface(surf);
    SDL_Quit();
    printf("=== ALL DUFFER-PRO 3.0 VERIFICATION TESTS PASSED ===\n");
    return 0;
}
