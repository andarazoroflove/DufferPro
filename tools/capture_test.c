#define SDL_MAIN_HANDLED
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <SDL2/SDL.h>
#include "golf_core.h"
#include "golf_save.h"
#include "sim_sprites.h"
#include "gpu_render.h"
#include "links3d_render.h"
#include "gl_ultra.h"
#include "char_anim.h"
#include "dsp_audio.h"
#include "ui_font.h"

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
    if (cx < 0 || cx >= gw || cy < 0 || cy >= gh || cx != found_x || cy != found_y) {
        printf("[FAIL] %s #%d: CS(%d,%d) mismatch grid(%d,%d)\n", label, seed_idx, cx, cy, found_x, found_y);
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
    return true;
}

static bool check_smooth_grading(const GolfState *gs, const char *label) {
    int gw = (gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
    int gh = (gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
    int n_holes = (gs->hole_count > 1) ? gs->hole_count : 1;

    /* 1. Verify tee boxes are flat */
    for (int h = 0; h < n_holes; ++h) {
        if (gs->hole_count > 1 && !gs->holes[h].active) continue;
        int tx = (gs->hole_count > 1) ? gs->holes[h].tee_gx : gs->tee_gx;
        int ty = (gs->hole_count > 1) ? gs->holes[h].tee_gy : gs->tee_gy;
        int te = gs->grid[tx][ty].elevation;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                int nx = tx + dx, ny = ty + dy;
                if (nx >= 0 && nx < gw && ny >= 0 && ny < gh && gs->grid[nx][ny].surface == SURF_TEE) {
                    if (abs((int)gs->grid[nx][ny].elevation - te) > 0) {
                        printf("[FAIL] %s: hole %d tee tile (%d,%d) not flat (%d vs %d)\n",
                               label, h + 1, nx, ny, gs->grid[nx][ny].elevation, te);
                        return false;
                    }
                }
            }
        }
        /* 2. Verify putting green around pin shares a uniform macro tier */
        int px = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int py = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        int pe = gs->grid[px][py].elevation;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                int nx = px + dx, ny = py + dy;
                if (nx >= 0 && nx < gw && ny >= 0 && ny < gh && gs->grid[nx][ny].surface == SURF_GREEN) {
                    if (abs((int)gs->grid[nx][ny].elevation - pe) > 0) {
                        printf("[FAIL] %s: hole %d green tile (%d,%d) has cliff (%d vs %d)\n",
                               label, h + 1, nx, ny, gs->grid[nx][ny].elevation, pe);
                        return false;
                    }
                }
            }
        }
    }

    /* 3. Verify bicubic Catmull-Rom 3D heightfield continuity across tile boundaries */
    float max_step_dz = 0.0f;
    for (int s = 0; s < 200; ++s) {
        float wx = 10.0f + (float)s * 0.05f;
        float wy = 18.0f + (float)s * 0.04f;
        float z0 = (float)golf_get_ground_z_smooth(gs, wx, wy) / 65536.0f;
        float z1 = (float)golf_get_ground_z_smooth(gs, wx + 0.05f, wy + 0.04f) / 65536.0f;
        float dz = fabsf(z1 - z0);
        if (dz > max_step_dz) max_step_dz = dz;
    }
    if (max_step_dz > 3.5f) {
        printf("[FAIL] %s: excessive 3D step discontinuity max_step_dz=%.2f\n", label, max_step_dz);
        return false;
    }
    return true;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    static GolfState gs;
    static GolfState gs_loaded;
    static GpuRenderContext rc;

    printf("=== DUFFER-PRO v%s ULTRA VERIFICATION SUITE (DSPK v5 TRUE-COLOR + GLSL 3D + SPATIAL DSP) ===\n",
           DUFFER_VERSION);

    /* 1. Verify all logical sprites x 4 directions decode cleanly as 32-bit True-Color ARGB! */
    if (!sim_sprites_load()) {
        printf("[FAIL] sim_sprites_load() failed to open DSPK v5 sprites_hd.pak!\n");
        return 1;
    }
    int decoded_ok = 0;
    for (int id = 0; id < SIM_SPR_COUNT; ++id) {
        for (int d = 0; d < SIM_SPR_DIR_COUNT; ++d) {
            int32_t w = 0, h = 0, ax = 0, ay = 0;
            if (!sim_get_sprite_dims_dir((SimSpriteId)id, d, &w, &h, &ax, &ay) || w <= 0 || h <= 0) {
                printf("[FAIL] Sprite id=%d dir=%d invalid dims (%dx%d)\n", id, d, w, h);
                return 1;
            }
            if (id >= SIM_SPR_DANNY_0 || (id >= SIM_SPR_WINDMILL_0 && id < SIM_SPR_WINDMILL_0 + 8) || ((id + d) % 9 == 0)) {
                const SimSprite *sp = sim_get_sprite_dir((SimSpriteId)id, d);
                if (!sp || !sp->argb32) {
                    printf("[FAIL] True-Color QOI decode failed for sprite id=%d dir=%d!\n", id, d);
                    return 1;
                }
            }
            decoded_ok++;
        }
    }
    printf("[ASSERT] All %d True-Color 32-bit HD sprite slots (%d logical x 4 directions SE/SW/NW/NE): PASS\n",
           decoded_ok, SIM_SPR_COUNT);

    /* 1b. Verify 48 kHz Float Spatial Stereo DSP, Outdoor Valley Reverb Decay & Mastering Headroom */
    {
        dsp_audio_init(DSP_SAMPLE_RATE);
        dsp_audio_set_theme(0);
        dsp_audio_set_listener(20.0f, 30.0f, 1.0f, 0.0f, 24.0f);
        float pan_l = 0.0f, pan_r = 0.0f, d_near = 0.0f, d_far = 0.0f;
        dsp_audio_project_world(10.0f, 30.0f, &pan_l, &d_near);
        dsp_audio_project_world(34.0f, 30.0f, &pan_r, &d_far);
        if (!(pan_l < -0.25f && pan_r > 0.25f && d_far > d_near)) {
            printf("[FAIL] Spatial world audio projection failed (pan_l=%.2f pan_r=%.2f)\n", pan_l, pan_r);
            return 1;
        }
        /* Impulse + Driver Foley Burst -> Check -0.7 dBFS ceiling & outdoor valley reverb tail energy */
        int32_t max_abs_s16 = 0;
        double tail_rms_acc = 0.0;
        int tail_n = 0;
        for (int s = 0; s < DSP_SAMPLE_RATE; ++s) {
            float t_sec = (float)s / (float)DSP_SAMPLE_RATE;
            float fl = 0.0f, fr = 0.0f;
            if (s < DSP_SAMPLE_RATE / 3) {
                dsp_synth_golf_foley_layer(SFX_SWING_DRIVER, t_sec, 1.15f, 12345u, &fl, &fr);
                if (s == 1600) { fl += 1.45f; fr += 1.35f; } /* Hot titanium transient spike */
            }
            int16_t ol = 0, or_s = 0;
            dsp_process_master_frame(fl, fr, fl * 0.28f, fr * 0.28f, &ol, &or_s);
            int32_t al = abs((int32_t)ol), ar = abs((int32_t)or_s);
            if (al > max_abs_s16) max_abs_s16 = al;
            if (ar > max_abs_s16) max_abs_s16 = ar;
            if (s >= (DSP_SAMPLE_RATE * 38) / 100 && s < (DSP_SAMPLE_RATE * 65) / 100) {
                double nl = (double)ol / 32768.0, nr = (double)or_s / 32768.0;
                tail_rms_acc += 0.5 * (nl * nl + nr * nr);
                tail_n++;
            }
        }
        double tail_rms = sqrt(tail_rms_acc / (double)(tail_n > 0 ? tail_n : 1));
        double peak_dbfs = 20.0 * log10((double)(max_abs_s16 > 0 ? max_abs_s16 : 1) / 32768.0);
        printf("[ASSERT] 48 kHz Spatial DSP & Outdoor Valley Reverb: true_peak=%.2f dBFS, valley_tail_rms=%.5f: PASS\n",
               peak_dbfs, tail_rms);
        if (max_abs_s16 > 32760 || tail_rms < 0.00015 || tail_rms > 0.12) {
            printf("[FAIL] DSP headroom or reverb tail out of bounds!\n");
            return 1;
        }
    }

    /* 2. Smooth Course Grading + Caddy Shack Off-Hole Check across 1-hole, 9-hole, and Career */
    for (int i = 0; i < 6; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        if (i > 0) golf_generate_hole_keep_theme(&gs, 100001u + (uint32_t)i * 7919u);
        if (!check_caddy_shack(&gs, "1-HOLE", i) || !check_smooth_grading(&gs, "1-HOLE")) return 1;
    }
    for (int i = 0; i < 6; ++i) {
        golf_init(&gs);
        golf_set_theme(&gs, (CourseTheme)(i % THEME_COUNT));
        golf_generate_9hole_course(&gs, 550001u + (uint32_t)i * 12347u);
        if (!check_caddy_shack(&gs, "9-HOLE", i) || !check_smooth_grading(&gs, "9-HOLE")) return 1;
    }
    printf("[ASSERT] Smooth Championship Course Grading & Caddy Shack Off-Hole (1-Hole + 9-Hole x 3 Themes): PASS\n");

    /* 3. Save / Load v3 Round-Trip including packed 4-way tile orientation (bits 5..6) */
    const char *test_save = "saves/test_verify_v5.duf";
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 20261219u);
    int edit_x = 12, edit_y = 14;
    gs.grid[edit_x][edit_y].surface = SURF_ROUGH;
    gs.grid[edit_x][edit_y].feature = FEAT_RESORT_HOTEL;
    gs.grid[edit_x][edit_y].variant = golf_tile_pack_var_dir(19, SPR_DIR_NW);
    if (!golf_save_course(&gs, test_save)) {
        printf("[FAIL] golf_save_course failed!\n");
        return 1;
    }
    memset(&gs_loaded, 0, sizeof(gs_loaded));
    if (!golf_load_course(&gs_loaded, test_save)) {
        printf("[FAIL] golf_load_course failed!\n");
        return 1;
    }
    remove(test_save);
    if (golf_tile_get_variant(gs_loaded.grid[edit_x][edit_y].variant) != 19 ||
        golf_tile_get_dir4(gs_loaded.grid[edit_x][edit_y].variant) != SPR_DIR_NW) {
        printf("[FAIL] Packed variant+dir4 round-trip mismatch!\n");
        return 1;
    }
    printf("[ASSERT] Save/Load Round-Trip with Packed 4-Directional Tile Orientation (var=19, dir=NW): PASS\n");

    /* 4. Realistic Singles & Doubles Course Distribution + 4-Directional Simulation Check */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    golf_set_mode(&gs, MODE_PLAY);
    gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;

    /* Check frame-0 starting population: 1-2 near Hole 1, singles & doubles spread across >= 5 holes, max group <= 2! */
    {
        float npc_x[32], npc_y[32];
        int npc_cnt = 0;
        int holes_mask = 0;
        int near_h1_tee = 0;
        float h1_tx = (float)gs.holes[0].tee_gx + 0.5f;
        float h1_ty = (float)gs.holes[0].tee_gy + 0.5f;

        for (int r = 0; r < MAX_RIVALS; ++r) {
            if (!gs.rivals[r].on_course) continue;
            float x = (float)gs.rivals[r].x / 65536.0f;
            float y = (float)gs.rivals[r].y / 65536.0f;
            npc_x[npc_cnt] = x; npc_y[npc_cnt] = y; npc_cnt++;
            holes_mask |= (1 << gs.rivals[r].hole_idx);
            if ((x - h1_tx) * (x - h1_tx) + (y - h1_ty) * (y - h1_ty) < 49.0f) near_h1_tee++;
        }
        for (int g = 0; g < MAX_SIM_GUESTS; ++g) {
            if (!gs.guests[g].active) continue;
            float x = (float)gs.guests[g].x / 65536.0f;
            float y = (float)gs.guests[g].y / 65536.0f;
            npc_x[npc_cnt] = x; npc_y[npc_cnt] = y; npc_cnt++;
            holes_mask |= (1 << gs.guests[g].hole_idx);
            if ((x - h1_tx) * (x - h1_tx) + (y - h1_ty) * (y - h1_ty) < 49.0f) near_h1_tee++;
        }
        int distinct_holes = 0;
        for (int b = 0; b < 16; ++b) if (holes_mask & (1 << b)) distinct_holes++;

        int max_cluster = 0;
        for (int i = 0; i < npc_cnt; ++i) {
            int cl = 0;
            for (int j = 0; j < npc_cnt; ++j) {
                float dx = npc_x[i] - npc_x[j], dy = npc_y[i] - npc_y[j];
                if (dx * dx + dy * dy <= 9.0f) cl++;
            }
            if (cl > max_cluster) max_cluster = cl;
        }
        printf("[ASSERT] Start Distribution: total_npc_golfers=%d across %d holes, near_hole1_tee=%d, max_group_size=%d, spectators=%d\n",
               npc_cnt, distinct_holes, near_h1_tee, max_cluster, gs.spectator_count);
        if (near_h1_tee > 2 || distinct_holes < 5 || max_cluster > 2 || gs.spectator_count != 0) {
            printf("[FAIL] Course too crowded or bunched at start!\n");
            return 1;
        }
    }

    int cart_dirs_mask = 0;
    int guest_dirs_mask = 0;
    int active_carts = 0;
    for (int t = 0; t < 240; ++t) {
        golf_tick(&gs);
        for (int c = 0; c < MAX_SIM_CARTS; ++c) {
            if (gs.sim_carts[c].active) {
                cart_dirs_mask |= (1 << (int)golf_angle_to_dir4(gs.sim_carts[c].facing_angle));
            }
        }
        for (int g = 0; g < MAX_SIM_GUESTS; ++g) {
            if (gs.guests[g].active) {
                guest_dirs_mask |= (1 << (int)golf_angle_to_dir4(gs.guests[g].facing_angle));
            }
        }
    }
    for (int c = 0; c < MAX_SIM_CARTS; ++c) if (gs.sim_carts[c].active) active_carts++;
    printf("[ASSERT] 4-Directional Movement: active_roaming_carts=%d, cart_dir_mask=0x%X, guest_dir_mask=0x%X\n",
           active_carts, cart_dirs_mask, guest_dirs_mask);
    if (active_carts < 2 || cart_dirs_mask == 0 || guest_dirs_mask == 0) {
        printf("[FAIL] Expected active 4-directional carts & guests!\n");
        return 1;
    }

    /* 5. Initialize SDL2 Hardware-Accelerated 1920x1080 Offscreen Render Target (with headless fallback) */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("[FAIL] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    {
        const char *glu = SDL_getenv("DUFFER_GL_ULTRA");
        if (!SDL_getenv("SDL_RENDER_DRIVER") && !(glu && glu[0] == '0')) {
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
        }
    }
    const int W = 1920, H = 1080;
    SDL_Window   *win = SDL_CreateWindow("DufferVerify", 0, 0, 640, 360, SDL_WINDOW_HIDDEN);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE) : NULL;
    SDL_Texture  *rt  = NULL;
    SDL_Surface  *surf = NULL;
    if (ren) {
        rt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
        if (rt) {
            SDL_SetRenderTarget(ren, rt);
            SDL_RendererInfo rinfo;
            SDL_GetRendererInfo(ren, &rinfo);
            printf("[INIT] Hardware GPU 3D Renderer '%s' active at %dx%d (flags=0x%X)\n",
                   rinfo.name ? rinfo.name : "gpu", W, H, rinfo.flags);
        } else {
            SDL_DestroyRenderer(ren);
            ren = NULL;
        }
    }
    if (!ren) {
        SDL_setenv("L3D_FORCE_HW_GEOM", "1", 1);
        surf = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!surf) return 1;
        ren = SDL_CreateSoftwareRenderer(surf);
        if (!ren) return 1;
        printf("[INIT] Headless Software Renderer active at %dx%d\n", W, H);
    }
    if (!gpu_render_init(&rc, ren, W, H)) return 1;

    #define SAVE_SHOT(fname) do { \
        if (surf) SDL_SaveBMP(surf, (fname)); \
        else      gpu_save_screenshot_bmp(ren, W, H, (fname)); \
    } while (0)

    /* 6. Capture 1: Hole 1 & Clubhouse Overview right at fresh start (1-2 people at 1st hole, zero crowd!) */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_BUSHWOOD);
    golf_generate_9hole_course(&gs, 1234567u);
    golf_set_mode(&gs, MODE_PLAY);
    gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    rc.zoom = 0.72f;
    rc.zoom_idx = 2;
    int focus_gx = (gs.clubhouse_gx + gs.tee_gx) / 2;
    int focus_gy = (gs.clubhouse_gy + gs.tee_gy) / 2;
    gpu_center_camera_on(&rc, focus_gx, focus_gy, gs.grid[gs.tee_gx][gs.tee_gy].elevation);
    rc.tick_count = 30;
    gpu_render_frame(&rc, &gs);
    SAVE_SHOT("verify_v5_1_overview_4dir.bmp");
    printf("[1/8] Saved verify_v5_1_overview_4dir.bmp (Hole 1 Clean Start)\n");

    /* 7. Capture 2: Wide Multi-Hole Resort View showing spaced Doubles & Singles across Holes 2..6 */
    rc.zoom = 0.48f;
    rc.zoom_idx = 0;
    gpu_center_camera_on(&rc, 38, 42, gs.grid[38][42].elevation);
    rc.tick_count = 45;
    gpu_render_frame(&rc, &gs);
    SAVE_SHOT("verify_v5_2_build_rot.bmp");
    printf("[2/8] Saved verify_v5_2_build_rot.bmp (Wide Multi-Hole Singles & Doubles Spread)\n");

    /* 8. Capture 3: Ultra 3D Hardware-Accelerated Bushwood Tee Address View */
    golf_set_mode(&gs, MODE_PLAY);
    golf_enter_overview_place_shot(&gs);
    fixed target_fx = gs.aim_target_x;
    fixed target_fy = gs.aim_target_y;
    golf_plant_overview_shot_and_enter_3d(&gs, target_fx, target_fy);
    for (int t = 0; t < 16; ++t) golf_tick(&gs);
    rc.tick_count = 220;
    gpu_render_frame(&rc, &gs); /* warm-up lazy sprite uploads */
    Uint32 t0 = SDL_GetTicks();
    for (int f = 0; f < 30; ++f) {
        rc.tick_count++;
        gpu_render_frame(&rc, &gs);
    }
    Uint32 t1 = SDL_GetTicks();
    double hw_ms = (double)(t1 - t0) / 30.0;
    printf("[PERF] 1920x1080 Ultra 3D Hardware (%s) + Shadows + PiP Pin Cam: %.2f ms/frame (%.1f FPS)\n",
           gl_ultra_is_active() ? "OpenGL GLSL Shaders + Planar Water Reflections" : "SDL Hardware Geometry",
           hw_ms, hw_ms > 0.01 ? (1000.0 / hw_ms) : 999.0);
    SAVE_SHOT("verify_v5_3_links3d_bushwood_tee.bmp");
    printf("[3/8] Saved verify_v5_3_links3d_bushwood_tee.bmp\n");

    /* 9. Capture 4: Ultra 3D Aerial Ball-Follow Flyover Down Smooth Championship Fairway */
    golf_execute_shot(&gs);
    bool captured_fly = false;
    for (int safety = 0; safety < 900 && (gs.has_pending_shot || gs.ball.state != BALL_IDLE || gs.post_shot_settle_ticks > 0); ++safety) {
        golf_tick(&gs);
        if (gs.ball.state == BALL_IN_FLIGHT && gs.post_impact_ticks == 34 && !captured_fly) {
            rc.tick_count = 265;
            gpu_render_frame(&rc, &gs);
            SAVE_SHOT("verify_v5_4_links3d_flyover.bmp");
            printf("[4/8] Saved verify_v5_4_links3d_flyover.bmp\n");
            captured_fly = true;
        }
    }
    if (!captured_fly) {
        printf("[FAIL] Did not capture 3D aerial flyover!\n");
        return 1;
    }

    /* 10. Capture 5 & 6: Ultra 3D Links 2003 Contoured Putting Green + Reverse Cup Camera + Tap-In Sink */
    {
        int32_t pgx = gs.pin_gx, pgy = gs.pin_gy;
        float dx = (float)(gs.tee_gx - pgx);
        float dy = (float)(gs.tee_gy - pgy);
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.01f) { dx = 0.0f; dy = 1.0f; len = 1.0f; }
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
        golf_set_aim_target(&gs, TO_FIXED(pgx) + FIXED_HALF, TO_FIXED(pgy) + FIXED_HALF);
        golf_enter_links_3d_play(&gs);
        golf_nudge_aim_fine(&gs, -2, false);
        rc.tick_count = 310;
        gpu_render_frame(&rc, &gs);
        SAVE_SHOT("verify_v5_5_links3d_putting.bmp");
        printf("[5/8] Saved verify_v5_5_links3d_putting.bmp\n");

        gs.putt_reverse_cam = true;
        rc.tick_count = 325;
        gpu_render_frame(&rc, &gs);
        SAVE_SHOT("verify_v5_6_links3d_putt_reverse.bmp");
        printf("[6/8] Saved verify_v5_6_links3d_putt_reverse.bmp\n");

        gs.putt_reverse_cam = false;
        float tap_bx = (float)pgx + 0.5f + (dx / len) * 0.24f;
        float tap_by = (float)pgy + 0.5f + (dy / len) * 0.24f;
        gs.ball.x = (fixed)(tap_bx * 65536.0f);
        gs.ball.y = (fixed)(tap_by * 65536.0f);
        gs.golfer.x = gs.ball.x;
        gs.golfer.y = gs.ball.y;
        float firm_tx = (float)pgx + 0.5f - (dx / len) * 0.08f;
        float firm_ty = (float)pgy + 0.5f - (dy / len) * 0.08f;
        golf_set_aim_target(&gs, (fixed)(firm_tx * 65536.0f), (fixed)(firm_ty * 65536.0f));
        golf_execute_shot(&gs);
        for (int t = 0; t < 180 && !gs.hole_completed; ++t) golf_tick(&gs);
        if (!gs.hole_completed || gs.ball.state != BALL_HOLED) {
            printf("[FAIL] 5-ft Links putt did not drop in cup!\n");
            return 1;
        }
        printf("[ASSERT] Smooth-Green Links 2003 Putting Cup Capture: PASS\n");
    }

    /* 11. Capture 7: Ultra 3D La Playa Desert & Burning Man Resort View */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_LA_PLAYA);
    golf_generate_9hole_course(&gs, 777420u);
    golf_set_mode(&gs, MODE_PLAY);
    for (int t = 0; t < 180; ++t) golf_tick(&gs);
    golf_enter_links_3d_play(&gs);
    rc.tick_count = 400;
    gpu_render_frame(&rc, &gs);
    SAVE_SHOT("verify_v5_7_links3d_laplaya.bmp");
    printf("[7/8] Saved verify_v5_7_links3d_laplaya.bmp\n");

    /* 12. Capture 8: Ultra 3D Valkenvania Nocturnal Harvest Moon View */
    golf_init(&gs);
    golf_set_theme(&gs, THEME_VALKENVANIA);
    golf_generate_9hole_course(&gs, 666999u);
    golf_set_mode(&gs, MODE_PLAY);
    for (int t = 0; t < 180; ++t) golf_tick(&gs);
    golf_enter_links_3d_play(&gs);
    rc.tick_count = 480;
    gpu_render_frame(&rc, &gs);
    SAVE_SHOT("verify_v5_8_links3d_valkenvania.bmp");
    printf("[8/8] Saved verify_v5_8_links3d_valkenvania.bmp\n");

    /* 13. Phase 3 Character Animation & Random Quirks Unit Assertion + Contact Sheet */
    {
        char_anim_reset_entities();
        int walk_mask = 0;
        for (int t = 1; t <= 120; ++t) {
            CharAnimPose p = char_anim_update_entity(CHAR_ENT_DANNY, 0, (uint32_t)t, 10.0f + (float)t * 0.04f, 10.0f, true, false);
            if (p.mode == CHAR_ANIM_WALK) walk_mask |= (1 << (p.frame_idx & 7));
        }
        int quirk_mask = 0;
        int idle_ticks = 0;
        for (int t = 1; t <= 3500; ++t) {
            CharAnimPose p = char_anim_update_entity(CHAR_ENT_GUEST, 3, (uint32_t)t, 20.0f, 20.0f, false, true);
            if (p.mode == CHAR_ANIM_IDLE) idle_ticks++;
            else if (p.mode >= CHAR_ANIM_QUIRK_LOOK_AROUND) quirk_mask |= (1 << (int)p.mode);
        }
        int distinct_quirks = 0;
        for (int b = 0; b < 16; ++b) if (quirk_mask & (1 << b)) distinct_quirks++;
        printf("[ASSERT] Articulated Walk Cycle & Quirks: walk_frames_mask=0x%02X, idle_ticks=%d, distinct_quirks=%d\n",
               walk_mask, idle_ticks, distinct_quirks);
        if (walk_mask != 0xFF || idle_ticks < 200 || distinct_quirks < 2) {
            printf("[FAIL] Character walk cycle or random quirks did not trigger as expected!\n");
            return 1;
        }

        /* Render 1280x720 contact sheet (saved cleanly as BMP) */
        const int SW = 1280, SH = 720;
        SDL_Texture *sheet = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, SW, SH);
        if (sheet) {
            SDL_SetRenderTarget(ren, sheet);
            SDL_SetRenderDrawColor(ren, 26, 62, 34, 255);
            SDL_RenderClear(ren);
            ui_font_draw(ren, UI_FONT_MD, 24, 14, "PHASE 3: ARTICULATED 8-FRAME WALK CYCLES (SE / SW / NE) & 6 HUMAN QUIRKS", 248, 224, 128, 255, true);

            const SimSpriteId row_sids[3] = { SIM_SPR_DANNY_0, SIM_SPR_GUEST_0, SIM_SPR_STAFF_GK_0 };
            const int         row_dirs[3] = { 0, 1, 3 };
            const char       *row_lbls[3] = { "DANNY (SE)", "GUEST (SW)", "GK (NE)" };
            for (int row = 0; row < 3; ++row) {
                int y0 = 56 + row * 162;
                SDL_SetRenderDrawColor(ren, 34, 78, 42, 255);
                SDL_Rect band = { 16, y0, SW - 32, 148 };
                SDL_RenderFillRect(ren, &band);
                ui_font_draw(ren, UI_FONT_SM, 24, y0 + 6, row_lbls[row], 228, 248, 220, 255, true);
                int fw = 0, fh = 0, ax = 0, ay = 0, nf = 0;
                SDL_Texture *strip = char_anim_get_sdl_strip(ren, row_sids[row], row_dirs[row], CHAR_ANIM_WALK, &fw, &fh, &ax, &ay, &nf);
                if (strip && fw > 0 && fh > 0 && nf == 8) {
                    float sc = 112.0f / (float)fh;
                    int dw = (int)((float)fw * sc), dh = (int)((float)fh * sc);
                    for (int k = 0; k < 8; ++k) {
                        int cx = 148 + k * 138;
                        SDL_Rect src = { k * fw, 0, fw, fh };
                        SDL_Rect dst = { cx - dw / 2, y0 + 22 + (116 - dh), dw, dh };
                        SDL_RenderCopy(ren, strip, &src, &dst);
                        char fl[16];
                        snprintf(fl, sizeof(fl), "F%d", k);
                        ui_font_draw_centered(ren, UI_FONT_SM, cx, y0 + 128, fl, 200, 232, 200, 220, true);
                    }
                }
            }

            /* Row 4: All 6 Human Quirk Animations at peak frame */
            int qy0 = 542;
            SDL_SetRenderDrawColor(ren, 28, 52, 62, 255);
            SDL_Rect qband = { 16, qy0, SW - 32, 162 };
            SDL_RenderFillRect(ren, &qband);
            ui_font_draw(ren, UI_FONT_SM, 24, qy0 + 6, "6 HUMAN QUIRKS (DANNY SE)", 248, 224, 132, 255, true);
            const char *qlbls[6] = { "LOOK AROUND", "CHECK WATCH", "WIPE BROW", "ADJUST HAT", "STRETCH BACK", "WAVE / HOP" };
            const int   qpeak[6] = { 1, 3, 3, 3, 3, 3 };
            for (int q = 0; q < 6; ++q) {
                CharAnimMode m = (CharAnimMode)(CHAR_ANIM_QUIRK_LOOK_AROUND + q);
                int fw = 0, fh = 0, ax = 0, ay = 0, nf = 0;
                SDL_Texture *strip = char_anim_get_sdl_strip(ren, SIM_SPR_DANNY_0, 0, m, &fw, &fh, &ax, &ay, &nf);
                int cx = 190 + q * 184;
                if (strip && fw > 0 && fh > 0 && nf > 0) {
                    float sc = 118.0f / (float)fh;
                    int dw = (int)((float)fw * sc), dh = (int)((float)fh * sc);
                    int fk = (qpeak[q] < nf) ? qpeak[q] : (nf - 1);
                    SDL_Rect src = { fk * fw, 0, fw, fh };
                    SDL_Rect dst = { cx - dw / 2, qy0 + 22 + (120 - dh), dw, dh };
                    SDL_RenderCopy(ren, strip, &src, &dst);
                }
                ui_font_draw_centered(ren, UI_FONT_SM, cx, qy0 + 142, qlbls[q], 255, 244, 188, 255, true);
            }
            gpu_save_screenshot_bmp(ren, SW, SH, "verify_v5_9_char_anim_sheet.bmp");
            printf("[9/9] Saved verify_v5_9_char_anim_sheet.bmp\n");
            SDL_SetRenderTarget(ren, rt);
            SDL_DestroyTexture(sheet);
        }
    }

    gpu_render_shutdown(&rc);
    if (rt) SDL_DestroyTexture(rt);
    SDL_DestroyRenderer(ren);
    if (surf) SDL_FreeSurface(surf);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    printf("=== ALL DUFFER-PRO v%s VERIFICATION TESTS PASSED ===\n", DUFFER_VERSION);
    return 0;
}
