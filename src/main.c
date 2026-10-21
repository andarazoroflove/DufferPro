#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>

#if defined(USE_WIN32_GDI)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <SDL2/SDL.h>
#endif

#include "golf_core.h"
#include "golf_render.h"
#include "golf_audio.h"

#define FPS                60
#define FRAME_DELAY_MS     (1000 / FPS)

/* Global Engine State */
static GolfState s_game_state;
static RenderContext s_render_ctx;
static uint32_t s_framebuffer[SCREEN_W * SCREEN_H];      /* World render buffer */
static uint32_t s_hud_framebuffer[SCREEN_W * SCREEN_H];  /* HUD overlay buffer */

/* Camera zoom state (0 = 1.0x default, 1 = 1.35x close, 2 = 1.75x max close-up) */
static int s_zoom_level = 0;
static bool s_l2_pressed = false;
static bool s_r2_pressed = false;

/* Camera panning state */
static bool s_rbutton_down = false;
static int s_prev_mouse_x = 0;
static int s_prev_mouse_y = 0;
static bool s_lbutton_down = false;
static bool s_free_cam = false;

/* Dispatch procedural audio events immediately */
static void dispatch_audio_events(void) {
    if (s_game_state.audio_event != AUDIO_EVT_NONE) {
        golf_audio_play_sfx((GolfSfxType)s_game_state.audio_event);
        s_game_state.audio_event = AUDIO_EVT_NONE;
    }
}

/* Two-step Camera Zoom controller (L2: zoom out, R2: zoom in) */
static void do_zoom(int dir) {
    int old_z = s_zoom_level;
    s_zoom_level += dir;
    if (s_zoom_level < 0) s_zoom_level = 0;
    if (s_zoom_level > 2) s_zoom_level = 2;
    if (s_zoom_level != old_z) {
        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
        char z_buf[48];
        snprintf(z_buf, sizeof(z_buf), "ZOOM: %s", (s_zoom_level == 0) ? "1.0x (DEFAULT)" : (s_zoom_level == 1) ? "1.35x (STEP 1)" : "1.75x (STEP 2)");
        golf_set_banner(&s_game_state, z_buf, 60);
    }
}

/* Forward declaration for play action */
static void do_play_action(void);

/* Handle bottom tool click in Build Mode */
static bool handle_build_ui_click(GolfState *gs, int mx, int my) {
    int btm_y = SCREEN_H - 76;
    if (my < btm_y) return false;

    /* 1. Left Item Card (x: 12..252): click to toggle between choosing and placing */
    if (mx >= 12 && mx <= 252) {
        gs->edit_phase = (gs->edit_phase == EDIT_PHASE_CHOOSING) ? EDIT_PHASE_PLACING : EDIT_PHASE_CHOOSING;
        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
        return true;
    }

    /* 2. Middle Carousel / Placing Area (x: 260..880) */
    if (mx >= 260 && mx <= 880) {
        if (gs->edit_phase == EDIT_PHASE_CHOOSING) {
            for (int off = -2; off <= 2; ++off) {
                int item_x = 268 + (off + 2) * 120;
                if (mx >= item_x && mx <= item_x + 116 && my >= btm_y + 6 && my <= btm_y + 44) {
                    int t_idx = (gs->current_tool + off + TOOL_COUNT) % TOOL_COUNT;
                    golf_set_tool(gs, (BuildTool)t_idx);
                    gs->edit_phase = EDIT_PHASE_PLACING;
                    golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE);
                    return true;
                }
            }
        } else {
            /* Clicked banner in placing mode: return to choosing */
            gs->edit_phase = EDIT_PHASE_CHOOSING;
            golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
            return true;
        }
    }

    /* 3. Brush Size toggle on right (x: SCREEN_W - 130..SCREEN_W - 12) */
    if (mx >= SCREEN_W - 130 && mx <= SCREEN_W - 12 && my >= btm_y + 6 && my <= btm_y + 70) {
        gs->brush_size = (gs->brush_size == 1) ? 2 : 1;
        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
        return true;
    }

    return true; /* Consumed by UI */
}

/* Handle bottom tool click in Play Mode */
static bool handle_play_ui_click(GolfState *gs, int mx, int my) {
    int btm_y = SCREEN_H - 76;
    if (my < btm_y) return false;

    /* Club Box click: cycle club */
    if (mx >= 12 && mx <= 222 && my >= btm_y + 6 && my <= btm_y + 70) {
        golf_change_club(gs, 1);
        golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
        return true;
    }

    /* Giant Swing Gauge click */
    if (mx >= 232 && mx <= 1012 && my >= btm_y + 6 && my <= btm_y + 70) {
        s_free_cam = false;
        do_play_action();
        return true;
    }

    return true; /* Consumed by UI */
}

#if !defined(USE_WIN32_GDI)

/* Gamepad & Handheld Controller State */
static SDL_GameController *s_controller = NULL;
static SDL_Joystick *s_joystick = NULL;
static int s_splash_choice = 1; /* 0 = SNEAK ON, 1 = PLAY A HOLE */

static void open_controller(void) {
    if (s_controller || s_joystick) return;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            s_controller = SDL_GameControllerOpen(i);
            if (s_controller) {
                printf("[ANBERNIC] Connected GameController: %s\n", SDL_GameControllerName(s_controller));
                return;
            }
        }
    }
    if (SDL_NumJoysticks() > 0) {
        s_joystick = SDL_JoystickOpen(0);
        if (s_joystick) {
            printf("[ANBERNIC] Connected Joystick: %s\n", SDL_JoystickName(s_joystick));
        }
    }
}

static void close_controller(void) {
    if (s_controller) {
        SDL_GameControllerClose(s_controller);
        s_controller = NULL;
    }
    if (s_joystick) {
        SDL_JoystickClose(s_joystick);
        s_joystick = NULL;
    }
}

static void do_splash_select_toggle(void) {
    s_splash_choice = 1 - s_splash_choice;
    s_render_ctx.mouse_sx = (s_splash_choice == 0) ? (240 + 115) : (554 + 115);
    s_render_ctx.mouse_sy = 632 + 23;
    s_render_ctx.mouse_valid = true;
    golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
}

static void do_splash_confirm(void) {
    if (s_splash_choice == 0) {
        golf_audio_stop_intro_music();
        golf_start_sneak_on(&s_game_state);
        s_game_state.swing.state = SWING_STATE_READY;
        s_game_state.swing.cursor_pos = s_game_state.swing.sweetspot_center;
        if (s_game_state.has_tee) {
            render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
            render_pan_camera(&s_render_ctx, 0, 70);
            s_free_cam = false;
        }
    } else {
        s_game_state.mode = MODE_SETUP;
    }
}

static void do_setup_confirm(void) {
    golf_audio_stop_intro_music();
    golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
    golf_set_mode(&s_game_state, MODE_PLAY);
    s_game_state.swing.state = SWING_STATE_READY;
    s_game_state.swing.cursor_pos = s_game_state.swing.sweetspot_center;
    if (s_game_state.has_tee) {
        render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
        render_pan_camera(&s_render_ctx, 0, 70);
        s_free_cam = false;
    }
}

static void do_setup_cycle_theme(int dir) {
    int next_theme = ((int)s_game_state.theme + dir) % THEME_COUNT;
    if (next_theme < 0) next_theme += THEME_COUNT;
    golf_set_theme(&s_game_state, (CourseTheme)next_theme);
    golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
}

static void do_setup_cycle_scale(void) {
    s_game_state.tree_scale = (s_game_state.tree_scale % 5) + 1;
    s_game_state.bush_scale = (s_game_state.bush_scale % 5) + 1;
    s_game_state.rock_scale = (s_game_state.rock_scale % 5) + 1;
    s_game_state.water_scale = (s_game_state.water_scale % 5) + 1;
    golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
}

static void do_setup_randomize(void) {
    s_game_state.tree_scale = 1 + (rand() % 5);
    s_game_state.bush_scale = 1 + (rand() % 5);
    s_game_state.rock_scale = 1 + (rand() % 5);
    s_game_state.water_scale = 1 + (rand() % 5);
    golf_set_theme(&s_game_state, (CourseTheme)(rand() % THEME_COUNT));
    golf_audio_play_sfx(AUDIO_EVT_GOPHER_CHUCKLE);
}

static void do_play_action(void) {
    if (s_game_state.golfer.state == GOLFER_STATE_WALKING || s_game_state.golfer.state == GOLFER_STATE_JUMPING) {
        s_free_cam = false;
        golf_golfer_arrive_at_ball(&s_game_state);
        dispatch_audio_events();
        return;
    }
    if (s_game_state.ball.state != BALL_IDLE) return;

    if (!s_game_state.aim_planted) {
        /* Game Boy Aim Flow 1: Plant flag to lock aim target */
        s_game_state.aim_planted = true;
        golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE); /* Confirmation chime */
        golf_set_banner(&s_game_state, "AIM LOCKED! PRESS [A] TO SWING", 90);

        /* Pop camera back to golfer / ball for shot */
        s_free_cam = false;
        render_center_camera_on(&s_render_ctx, FROM_FIXED(s_game_state.ball.x), FROM_FIXED(s_game_state.ball.y), FROM_FIXED(s_game_state.ball.ground_z));
    } else {
        /* Game Boy Aim Flow 2: 3-Click Swing Gauge */
        s_free_cam = false;
        golf_swing_click(&s_game_state);
        dispatch_audio_events();
    }
}

static void do_play_cancel(void) {
    if (s_game_state.swing.state != SWING_STATE_READY) {
        s_game_state.swing.state = SWING_STATE_READY;
    } else if (s_game_state.aim_planted) {
        /* Unplant flag and return camera to reticle to adjust aim */
        s_game_state.aim_planted = false;
        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
        s_free_cam = false;
        fixed gz_aim = golf_get_ground_z_fixed(&s_game_state, s_game_state.aim_target_x, s_game_state.aim_target_y);
        render_center_camera_on(&s_render_ctx, FROM_FIXED(s_game_state.aim_target_x), FROM_FIXED(s_game_state.aim_target_y), FROM_FIXED(gz_aim));
    } else {
        s_free_cam = false;
        render_center_camera_on(&s_render_ctx, FROM_FIXED(s_game_state.ball.x), FROM_FIXED(s_game_state.ball.y), FROM_FIXED(s_game_state.ball.ground_z));
    }
}

/* D-Pad jumps one square at a time on the map */
static void do_dpad_step(int screen_dx, int screen_dy) {
    if (s_game_state.mode == MODE_SPLASH) {
        do_splash_select_toggle();
        return;
    }
    if (s_game_state.mode == MODE_SETUP) {
        if (screen_dx < 0) do_setup_cycle_theme(-1);
        else if (screen_dx > 0) do_setup_cycle_theme(1);
        else do_setup_cycle_scale();
        return;
    }
    if (s_game_state.mode == MODE_BUILD) {
        if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
            /* D-Pad cycles items in continuous carousel */
            if (screen_dx < 0 || screen_dy < 0) {
                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + TOOL_COUNT - 1) % TOOL_COUNT);
                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
            } else if (screen_dx > 0 || screen_dy > 0) {
                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + 1) % TOOL_COUNT);
                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
            }
            return;
        }

        /* Placing Phase: Discrete isometric tile jump */
        if (!s_render_ctx.mouse_valid || (s_render_ctx.mouse_gx == 0 && s_render_ctx.mouse_gy == 0)) {
            s_render_ctx.mouse_gx = s_game_state.has_tee ? s_game_state.tee_gx : (GRID_W / 2);
            s_render_ctx.mouse_gy = s_game_state.has_tee ? s_game_state.tee_gy : (GRID_H / 2);
        }
        int tgx = s_render_ctx.mouse_gx;
        int tgy = s_render_ctx.mouse_gy;

        /* Map screen direction to isometric tile:
           Up    (dy = -1): gx - 1, gy - 1  (moves UP on screen)
           Down  (dy = +1): gx + 1, gy + 1  (moves DOWN on screen)
           Left  (dx = -1): gx - 1, gy + 1  (moves LEFT on screen)
           Right (dx = +1): gx + 1, gy - 1  (moves RIGHT on screen) */
        if (screen_dy < 0) { tgx -= 1; tgy -= 1; }
        else if (screen_dy > 0) { tgx += 1; tgy += 1; }

        if (screen_dx < 0) { tgx -= 1; tgy += 1; }
        else if (screen_dx > 0) { tgx += 1; tgy -= 1; }

        if (tgx < 0) tgx = 0;
        if (tgx >= GRID_W) tgx = GRID_W - 1;
        if (tgy < 0) tgy = 0;
        if (tgy >= GRID_H) tgy = GRID_H - 1;

        s_render_ctx.mouse_gx = tgx;
        s_render_ctx.mouse_gy = tgy;
        s_render_ctx.mouse_valid = true;

        int elev = s_game_state.grid[tgx][tgy].elevation;
        int32_t tsx, tsy;
        grid_to_screen(tgx, tgy, elev, s_render_ctx.camera_x, s_render_ctx.camera_y, &tsx, &tsy);
        s_render_ctx.mouse_sx = tsx + TILE_HALF_W;
        s_render_ctx.mouse_sy = tsy + TILE_HALF_H;

        /* Keep cursor in view */
        if (s_render_ctx.mouse_sx < 120) {
            s_render_ctx.camera_x += 64;
            s_render_ctx.mouse_sx += 64;
            s_free_cam = true;
        } else if (s_render_ctx.mouse_sx > SCREEN_W - 120) {
            s_render_ctx.camera_x -= 64;
            s_render_ctx.mouse_sx -= 64;
            s_free_cam = true;
        }
        if (s_render_ctx.mouse_sy < 80) {
            s_render_ctx.camera_y += 32;
            s_render_ctx.mouse_sy += 32;
            s_free_cam = true;
        } else if (s_render_ctx.mouse_sy > SCREEN_H - 100) {
            s_render_ctx.camera_y -= 32;
            s_render_ctx.mouse_sy -= 32;
            s_free_cam = true;
        }

        golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
    } else if (s_game_state.mode == MODE_PLAY) {
        if (s_game_state.aim_planted) {
            s_game_state.aim_planted = false;
        }

        /* Jump target reticle one square at a time on the map */
        int tgx = FROM_FIXED(s_game_state.aim_target_x);
        int tgy = FROM_FIXED(s_game_state.aim_target_y);

        if (tgx <= 0 && tgy <= 0) {
            tgx = s_game_state.pin_gx;
            tgy = s_game_state.pin_gy;
        }

        if (screen_dy < 0) { tgx -= 1; tgy -= 1; }
        else if (screen_dy > 0) { tgx += 1; tgy += 1; }

        if (screen_dx < 0) { tgx -= 1; tgy += 1; }
        else if (screen_dx > 0) { tgx += 1; tgy -= 1; }

        if (tgx < 0) tgx = 0;
        if (tgx >= GRID_W) tgx = GRID_W - 1;
        if (tgy < 0) tgy = 0;
        if (tgy >= GRID_H) tgy = GRID_H - 1;

        golf_set_aim_target(&s_game_state, TO_FIXED(tgx) + TO_FIXED(1)/2, TO_FIXED(tgy) + TO_FIXED(1)/2);
        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);

        /* Center camera on aim target */
        fixed gz_aim = golf_get_ground_z_fixed(&s_game_state, s_game_state.aim_target_x, s_game_state.aim_target_y);
        render_center_camera_on(&s_render_ctx, tgx, tgy, FROM_FIXED(gz_aim));
    }
}

static Sint16 s_stick_lx = 0;
static Sint16 s_stick_ly = 0;
static Sint16 s_stick_rx = 0;
static Sint16 s_stick_ry = 0;
static int s_stick_choose_debounce = 0;
static float s_mouse_sub_x = 0.0f;
static float s_mouse_sub_y = 0.0f;
static float s_aim_sub_x = 0.0f;
static float s_aim_sub_y = 0.0f;

/* Per-frame 60 FPS analog stick update: smooth 360-degree ("fully around") movement with slowed-down, controllable speed */
static void update_analog_sticks(void) {
    /* 1. Left Analog Stick (D-pad side): Smooth 360-degree aiming / building */
    float lx = (float)s_stick_lx / 32768.0f;
    float ly = (float)s_stick_ly / 32768.0f;
    float l_mag = sqrtf(lx * lx + ly * ly);
    const float DEADZONE = 0.18f; /* ~5900 raw integer deadzone */

    if (l_mag > DEADZONE) {
        float norm = (l_mag - DEADZONE) / (1.0f - DEADZONE);
        if (norm > 1.0f) norm = 1.0f;
        /* Quadratic response curve: delicate micro-precision near center, smooth ramp to full speed */
        float curved = norm * norm;
        float dir_x = lx / l_mag;
        float dir_y = ly / l_mag;

        if (s_game_state.mode == MODE_PLAY) {
            /* Any stick input unplants flag so player can smoothly re-aim */
            if (s_game_state.aim_planted) {
                s_game_state.aim_planted = false;
            }

            /* Screen speed: slowed down to a pleasant, controllable rate (~1.5 px/frame max = ~3.0 tiles/sec) */
            float screen_spd = curved * 1.5f;
            float vx = dir_x * screen_spd;
            float vy = dir_y * screen_spd;

            /* Convert screen velocity (vx, vy) to 2:1 isometric grid coordinates:
               sx = (gx - gy)*16,  sy = (gx + gy)*8
               => dgx = (vx + 2*vy) / 32
               => dgy = (2*vy - vx) / 32 */
            s_aim_sub_x += ((vx + 2.0f * vy) / 32.0f);
            s_aim_sub_y += ((2.0f * vy - vx) / 32.0f);

            fixed delta_x = (fixed)(s_aim_sub_x * 65536.0f);
            fixed delta_y = (fixed)(s_aim_sub_y * 65536.0f);

            if (delta_x != 0 || delta_y != 0) {
                s_aim_sub_x -= (float)delta_x / 65536.0f;
                s_aim_sub_y -= (float)delta_y / 65536.0f;

                fixed ntx = s_game_state.aim_target_x + delta_x;
                fixed nty = s_game_state.aim_target_y + delta_y;
                if (ntx < TO_FIXED(1)) ntx = TO_FIXED(1);
                if (ntx > TO_FIXED(GRID_W - 2)) ntx = TO_FIXED(GRID_W - 2);
                if (nty < TO_FIXED(1)) nty = TO_FIXED(1);
                if (nty > TO_FIXED(GRID_H - 2)) nty = TO_FIXED(GRID_H - 2);

                golf_set_aim_target(&s_game_state, ntx, nty);

                /* Camera smoothly tracks aim target */
                fixed gz_aim = golf_get_ground_z_fixed(&s_game_state, ntx, nty);
                render_center_camera_on(&s_render_ctx, FROM_FIXED(ntx), FROM_FIXED(nty), FROM_FIXED(gz_aim));
                s_free_cam = false;
            }
        } else if (s_game_state.mode == MODE_BUILD) {
            if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
                if (s_stick_choose_debounce <= 0) {
                    if (lx > 0.45f) {
                        s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + 1) % TOOL_COUNT);
                        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                        s_stick_choose_debounce = 14;
                    } else if (lx < -0.45f) {
                        s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + TOOL_COUNT - 1) % TOOL_COUNT);
                        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                        s_stick_choose_debounce = 14;
                    }
                }
            } else {
                /* Placing phase: smooth cursor movement across map */
                float build_spd = curved * 3.0f;
                s_mouse_sub_x += dir_x * build_spd;
                s_mouse_sub_y += dir_y * build_spd;

                int step_x = (int)s_mouse_sub_x;
                int step_y = (int)s_mouse_sub_y;
                if (step_x != 0 || step_y != 0) {
                    s_mouse_sub_x -= (float)step_x;
                    s_mouse_sub_y -= (float)step_y;

                    s_render_ctx.mouse_sx += step_x;
                    s_render_ctx.mouse_sy += step_y;
                    if (s_render_ctx.mouse_sx < 12) s_render_ctx.mouse_sx = 12;
                    if (s_render_ctx.mouse_sx >= SCREEN_W - 12) s_render_ctx.mouse_sx = SCREEN_W - 12;
                    if (s_render_ctx.mouse_sy < 48) s_render_ctx.mouse_sy = 48;
                    if (s_render_ctx.mouse_sy >= SCREEN_H - 72) s_render_ctx.mouse_sy = SCREEN_H - 72;

                    s_render_ctx.mouse_valid = screen_to_grid(&s_game_state, s_render_ctx.mouse_sx, s_render_ctx.mouse_sy, s_render_ctx.camera_x, s_render_ctx.camera_y, &s_render_ctx.mouse_gx, &s_render_ctx.mouse_gy);
                }
            }
        }
    } else {
        s_aim_sub_x = 0.0f;
        s_aim_sub_y = 0.0f;
        s_mouse_sub_x = 0.0f;
        s_mouse_sub_y = 0.0f;
    }

    if (s_stick_choose_debounce > 0) s_stick_choose_debounce--;

    /* 2. Right Analog Stick: Camera pan with deadzone */
    float rx = (float)s_stick_rx / 32768.0f;
    float ry = (float)s_stick_ry / 32768.0f;
    float r_mag = sqrtf(rx * rx + ry * ry);
    if (r_mag > 0.35f) {
        float r_norm = (r_mag - 0.35f) / (1.0f - 0.35f);
        if (r_norm > 1.0f) r_norm = 1.0f;
        float r_speed = r_norm * 4.0f;
        int pan_dx = (int)(- (rx / r_mag) * r_speed);
        int pan_dy = (int)(- (ry / r_mag) * r_speed);
        if (pan_dx != 0 || pan_dy != 0) {
            render_pan_camera(&s_render_ctx, pan_dx, pan_dy);
            s_free_cam = true;
        }
    }
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init Error: %s\n", SDL_GetError());
        return 1;
    }

    /* Load GameController DB mappings for handhelds */
    SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    SDL_GameControllerAddMappingsFromFile("ports/Duffer/gamecontrollerdb.txt");
    open_controller();

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    int win_w = SCREEN_W;
    int win_h = SCREEN_H;
    Uint32 window_flags = SDL_WINDOW_SHOWN;

#if !defined(_WIN32) && !defined(__APPLE__)
    const char *vdriver = getenv("SDL_VIDEODRIVER");
    SDL_DisplayMode dm;
    if ((vdriver && (strcmp(vdriver, "kmsdrm") == 0 || strcmp(vdriver, "fbcon") == 0)) ||
        (SDL_GetCurrentDisplayMode(0, &dm) == 0 && (dm.w <= 1024 || dm.h <= 768))) {
        window_flags |= SDL_WINDOW_FULLSCREEN;
        if (SDL_GetCurrentDisplayMode(0, &dm) == 0 && dm.w > 0 && dm.h > 0) {
            win_w = dm.w;
            win_h = dm.h;
        }
    }
#endif

    SDL_Window *window = SDL_CreateWindow(
        "Duffer Pro v" DUFFER_VERSION,
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        win_w,
        win_h,
        window_flags
    );

    if (!window) {
        fprintf(stderr, "SDL_CreateWindow Error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(
        window,
        -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }

    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer Error: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    /* Auto-scale logical canvas to fit screen resolution (pixel-perfect 4:3 scaling) */
    SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H);

    SDL_Texture *world_texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        SCREEN_W,
        SCREEN_H
    );
    SDL_Texture *hud_texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        SCREEN_W,
        SCREEN_H
    );
    if (hud_texture) {
        SDL_SetTextureBlendMode(hud_texture, SDL_BLENDMODE_BLEND);
    }

    if (!world_texture || !hud_texture) {
        fprintf(stderr, "SDL_CreateTexture Error: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    /* Initialize Game, Renderer & Audio */
    golf_init(&s_game_state);
    render_init(&s_render_ctx, s_framebuffer);
    s_render_ctx.hud_framebuffer = s_hud_framebuffer;
    golf_audio_init();
    golf_audio_start_intro_music();

    /* Default initial hover on Play A Hole */
    s_render_ctx.mouse_sx = 554 + 115;
    s_render_ctx.mouse_sy = 632 + 23;
    s_render_ctx.mouse_valid = true;

    /* Center camera on Tee */
    if (s_game_state.has_tee) {
        render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
        render_pan_camera(&s_render_ctx, 0, 70);
    }

    bool running = true;
    SDL_Event event;
    uint32_t last_time = SDL_GetTicks();

    while (running) {
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
                case SDL_QUIT:
                    running = false;
                    break;

                case SDL_CONTROLLERDEVICEADDED:
                case SDL_JOYDEVICEADDED:
                    open_controller();
                    break;

                case SDL_CONTROLLERDEVICEREMOVED:
                case SDL_JOYDEVICEREMOVED:
                    close_controller();
                    open_controller();
                    break;

                case SDL_CONTROLLERBUTTONDOWN: {
                    SDL_GameControllerButton btn = (SDL_GameControllerButton)event.cbutton.button;
                    if (s_game_state.mode == MODE_SPLASH) {
                        if (btn == SDL_CONTROLLER_BUTTON_DPAD_LEFT || btn == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ||
                            btn == SDL_CONTROLLER_BUTTON_DPAD_UP || btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                            do_splash_select_toggle();
                        } else if (btn == SDL_CONTROLLER_BUTTON_A || btn == SDL_CONTROLLER_BUTTON_START) {
                            do_splash_confirm();
                        } else if (btn == SDL_CONTROLLER_BUTTON_X || btn == SDL_CONTROLLER_BUTTON_Y) {
                            s_splash_choice = 0;
                            do_splash_confirm();
                        } else if (btn == SDL_CONTROLLER_BUTTON_B || btn == SDL_CONTROLLER_BUTTON_BACK) {
                            running = false;
                        }
                        break;
                    }
                    if (s_game_state.mode == MODE_SETUP) {
                        if (btn == SDL_CONTROLLER_BUTTON_DPAD_LEFT) {
                            do_setup_cycle_theme(-1);
                        } else if (btn == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                            do_setup_cycle_theme(1);
                        } else if (btn == SDL_CONTROLLER_BUTTON_DPAD_UP || btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
                            do_setup_cycle_scale();
                        } else if (btn == SDL_CONTROLLER_BUTTON_Y) {
                            do_setup_randomize();
                        } else if (btn == SDL_CONTROLLER_BUTTON_A || btn == SDL_CONTROLLER_BUTTON_START) {
                            do_setup_confirm();
                        } else if (btn == SDL_CONTROLLER_BUTTON_B || btn == SDL_CONTROLLER_BUTTON_BACK) {
                            s_game_state.mode = MODE_SPLASH;
                        }
                        break;
                    }
                    /* In Game Mode: Play or Build */
                    switch (btn) {
                        case SDL_CONTROLLER_BUTTON_A:
                            if (s_game_state.mode == MODE_PLAY) {
                                do_play_action();
                            } else {
                                if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
                                    s_game_state.edit_phase = EDIT_PHASE_PLACING;
                                    golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE);
                                    golf_set_banner(&s_game_state, "ITEM SELECTED! [A] PLACE ON MAP  [B] CHOOSE ITEM", 90);
                                } else {
                                    if (s_render_ctx.mouse_valid) {
                                        golf_build_apply_tool(&s_game_state, s_render_ctx.mouse_gx, s_render_ctx.mouse_gy);
                                        dispatch_audio_events();
                                    }
                                }
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_B:
                            if (s_game_state.mode == MODE_PLAY) {
                                do_play_cancel();
                            } else {
                                s_game_state.edit_phase = EDIT_PHASE_CHOOSING;
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_X:
                            if (s_game_state.mode == MODE_BUILD) {
                                s_game_state.brush_size = (s_game_state.brush_size == 1) ? 2 : 1;
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            } else {
                                s_game_state.is_sneak_on = !s_game_state.is_sneak_on;
                                golf_set_banner(&s_game_state, s_game_state.is_sneak_on ? "SNEAK ON ACTIVE! RANGER PURSUIT!" : "STANDARD PLAY", 120);
                                golf_audio_play_sfx(AUDIO_EVT_BEV_WHISTLE);
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_Y:
                            golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
                            if (s_game_state.has_tee) {
                                render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                render_pan_camera(&s_render_ctx, 0, 70);
                                s_free_cam = false;
                            }
                            golf_audio_play_sfx(AUDIO_EVT_GOPHER_CHUCKLE);
                            break;

                        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
                            do_dpad_step(-1, 0);
                            break;

                        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
                            do_dpad_step(1, 0);
                            break;

                        case SDL_CONTROLLER_BUTTON_DPAD_UP:
                            do_dpad_step(0, -1);
                            break;

                        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                            do_dpad_step(0, 1);
                            break;

                        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                            if (s_game_state.mode == MODE_PLAY) {
                                golf_change_club(&s_game_state, -1);
                                golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
                            } else {
                                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + TOOL_COUNT - 1) % TOOL_COUNT);
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                            if (s_game_state.mode == MODE_PLAY) {
                                golf_change_club(&s_game_state, 1);
                                golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
                            } else {
                                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + 1) % TOOL_COUNT);
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_START:
                            golf_replay_hole(&s_game_state);
                            if (s_game_state.has_tee) {
                                render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                render_pan_camera(&s_render_ctx, 0, 70);
                                s_free_cam = false;
                            }
                            break;

                        case SDL_CONTROLLER_BUTTON_BACK:
                            /* SELECT button cleanly exits game */
                            running = false;
                            break;

                        default: break;
                    }
                    break;
                }

                case SDL_CONTROLLERAXISMOTION: {
                    SDL_GameControllerAxis axis = (SDL_GameControllerAxis)event.caxis.axis;
                    Sint16 val = event.caxis.value;

                    if (axis == SDL_CONTROLLER_AXIS_LEFTX) {
                        s_stick_lx = val;
                    } else if (axis == SDL_CONTROLLER_AXIS_LEFTY) {
                        s_stick_ly = val;
                    } else if (axis == SDL_CONTROLLER_AXIS_RIGHTX) {
                        s_stick_rx = val;
                    } else if (axis == SDL_CONTROLLER_AXIS_RIGHTY) {
                        s_stick_ry = val;
                    } else if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                        if (val > 16000 && !s_l2_pressed) {
                            s_l2_pressed = true;
                            do_zoom(-1);
                        } else if (val < 8000) {
                            s_l2_pressed = false;
                        }
                    } else if (axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                        if (val > 16000 && !s_r2_pressed) {
                            s_r2_pressed = true;
                            do_zoom(1);
                        } else if (val < 8000) {
                            s_r2_pressed = false;
                        }
                    }
                    break;
                }

                case SDL_JOYAXISMOTION: {
                    if (!s_controller) {
                        if (event.jaxis.axis == 0) s_stick_lx = event.jaxis.value;
                        else if (event.jaxis.axis == 1) s_stick_ly = event.jaxis.value;
                        else if (event.jaxis.axis == 2) s_stick_rx = event.jaxis.value;
                        else if (event.jaxis.axis == 3) s_stick_ry = event.jaxis.value;
                    }
                    break;
                }

                case SDL_JOYBUTTONDOWN: {
                    if (s_controller == NULL) {
                        /* Fallback direct joystick buttons */
                        Uint8 btn = event.jbutton.button;
                        if (s_game_state.mode == MODE_SPLASH) {
                            if (btn == 0 || btn == 9) do_splash_confirm();
                            else if (btn == 2 || btn == 3) { s_splash_choice = 0; do_splash_confirm(); }
                            else if (btn == 1 || btn == 8) running = false;
                        } else if (s_game_state.mode == MODE_SETUP) {
                            if (btn == 0 || btn == 9) do_setup_confirm();
                            else if (btn == 1 || btn == 8) s_game_state.mode = MODE_SPLASH;
                            else if (btn == 3) do_setup_randomize();
                        } else {
                            if (btn == 0) {
                                if (s_game_state.mode == MODE_PLAY) do_play_action();
                                else {
                                    if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
                                        s_game_state.edit_phase = EDIT_PHASE_PLACING;
                                        golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE);
                                    } else {
                                        if (s_render_ctx.mouse_valid) {
                                            golf_build_apply_tool(&s_game_state, s_render_ctx.mouse_gx, s_render_ctx.mouse_gy);
                                            dispatch_audio_events();
                                        }
                                    }
                                }
                            } else if (btn == 1) {
                                if (s_game_state.mode == MODE_PLAY) do_play_cancel();
                                else {
                                    s_game_state.edit_phase = EDIT_PHASE_CHOOSING;
                                    golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                                }
                            } else if (btn == 2) {
                                if (s_game_state.mode == MODE_BUILD) s_game_state.brush_size = (s_game_state.brush_size == 1) ? 2 : 1;
                            } else if (btn == 3) {
                                golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
                                if (s_game_state.has_tee) {
                                    render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                    render_pan_camera(&s_render_ctx, 0, 70);
                                    s_free_cam = false;
                                }
                            } else if (btn == 4) {
                                if (s_game_state.mode == MODE_PLAY) { golf_change_club(&s_game_state, -1); golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT); }
                                else { s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + TOOL_COUNT - 1) % TOOL_COUNT); golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE); }
                            } else if (btn == 5) {
                                if (s_game_state.mode == MODE_PLAY) { golf_change_club(&s_game_state, 1); golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT); }
                                else { s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + 1) % TOOL_COUNT); golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE); }
                            } else if (btn == 6) {
                                do_zoom(-1);
                            } else if (btn == 7) {
                                do_zoom(1);
                            } else if (btn == 8) {
                                running = false; /* Clean SELECT exit */
                            } else if (btn == 9) {
                                golf_replay_hole(&s_game_state);
                                if (s_game_state.has_tee) {
                                    render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                    render_pan_camera(&s_render_ctx, 0, 70);
                                    s_free_cam = false;
                                }
                            }
                        }
                    }
                    break;
                }

                case SDL_JOYHATMOTION: {
                    if (s_controller == NULL) {
                        Uint8 hat = event.jhat.value;
                        if (hat & SDL_HAT_LEFT) do_dpad_step(-1, 0);
                        else if (hat & SDL_HAT_RIGHT) do_dpad_step(1, 0);
                        else if (hat & SDL_HAT_UP) do_dpad_step(0, -1);
                        else if (hat & SDL_HAT_DOWN) do_dpad_step(0, 1);
                    }
                    break;
                }

                case SDL_KEYDOWN:
                    if (s_game_state.mode == MODE_SPLASH) {
                        if (event.key.keysym.sym == SDLK_LEFT || event.key.keysym.sym == SDLK_RIGHT ||
                            event.key.keysym.sym == SDLK_UP || event.key.keysym.sym == SDLK_DOWN) {
                            do_splash_select_toggle();
                        } else if (event.key.keysym.sym == SDLK_s) {
                            s_splash_choice = 0;
                            do_splash_confirm();
                        } else if (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER || event.key.keysym.sym == SDLK_SPACE) {
                            do_splash_confirm();
                        } else if (event.key.keysym.sym == SDLK_ESCAPE) {
                            running = false;
                        }
                        break;
                    }
                    if (s_game_state.mode == MODE_SETUP) {
                        if (event.key.keysym.sym == SDLK_ESCAPE) {
                            s_game_state.mode = MODE_SPLASH;
                        } else if (event.key.keysym.sym == SDLK_LEFT) {
                            do_setup_cycle_theme(-1);
                        } else if (event.key.keysym.sym == SDLK_RIGHT) {
                            do_setup_cycle_theme(1);
                        } else if (event.key.keysym.sym == SDLK_UP || event.key.keysym.sym == SDLK_DOWN) {
                            do_setup_cycle_scale();
                        } else if (event.key.keysym.sym == SDLK_g) {
                            do_setup_randomize();
                        } else if (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER || event.key.keysym.sym == SDLK_SPACE) {
                            do_setup_confirm();
                        }
                        break;
                    }
                    switch (event.key.keysym.sym) {
                        case SDLK_ESCAPE:
                            running = false;
                            break;

                        case SDLK_TAB:
                            golf_set_mode(&s_game_state, (s_game_state.mode == MODE_PLAY) ? MODE_BUILD : MODE_PLAY);
                            break;

                        case SDLK_MINUS:
                        case SDLK_UNDERSCORE:
                            do_zoom(-1);
                            break;

                        case SDLK_EQUALS:
                        case SDLK_PLUS:
                            do_zoom(1);
                            break;

                        case SDLK_SPACE:
                            if (event.key.repeat) break;
                            if (s_game_state.mode == MODE_PLAY) {
                                do_play_action();
                            } else {
                                if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
                                    s_game_state.edit_phase = EDIT_PHASE_PLACING;
                                    golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE);
                                } else {
                                    if (s_render_ctx.mouse_valid) {
                                        golf_build_apply_tool(&s_game_state, s_render_ctx.mouse_gx, s_render_ctx.mouse_gy);
                                        dispatch_audio_events();
                                    }
                                }
                            }
                            break;

                        case SDLK_h:
                        case SDLK_HOME:
                            s_free_cam = false;
                            break;

                        case SDLK_LEFT:
                            do_dpad_step(-1, 0);
                            break;

                        case SDLK_RIGHT:
                            do_dpad_step(1, 0);
                            break;

                        case SDLK_UP:
                            do_dpad_step(0, -1);
                            break;

                        case SDLK_DOWN:
                            do_dpad_step(0, 1);
                            break;

                        case SDLK_a:
                            render_pan_camera(&s_render_ctx, 24, 0);
                            s_free_cam = true;
                            break;

                        case SDLK_d:
                            render_pan_camera(&s_render_ctx, -24, 0);
                            s_free_cam = true;
                            break;

                        case SDLK_w:
                            render_pan_camera(&s_render_ctx, 0, 24);
                            s_free_cam = true;
                            break;

                        case SDLK_s:
                            render_pan_camera(&s_render_ctx, 0, -24);
                            s_free_cam = true;
                            break;

                        case SDLK_q:
                        case SDLK_LEFTBRACKET:
                            if (s_game_state.mode == MODE_PLAY) {
                                golf_change_club(&s_game_state, -1);
                                golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
                            } else {
                                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + TOOL_COUNT - 1) % TOOL_COUNT);
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDLK_e:
                        case SDLK_RIGHTBRACKET:
                            if (s_game_state.mode == MODE_PLAY) {
                                golf_change_club(&s_game_state, 1);
                                golf_audio_play_sfx(AUDIO_EVT_TERRAIN_SCULPT);
                            } else {
                                s_game_state.current_tool = (BuildTool)((s_game_state.current_tool + 1) % TOOL_COUNT);
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDLK_c:
                            if (s_game_state.mode == MODE_PLAY) golf_change_club(&s_game_state, 1);
                            break;

                        case SDLK_b:
                            if (s_game_state.mode == MODE_PLAY) {
                                do_play_cancel();
                            } else if (s_game_state.mode == MODE_BUILD) {
                                s_game_state.edit_phase = EDIT_PHASE_CHOOSING;
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            }
                            break;

                        case SDLK_x:
                            if (s_game_state.mode == MODE_BUILD) {
                                s_game_state.brush_size = (s_game_state.brush_size == 1) ? 2 : 1;
                                golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                            } else {
                                s_game_state.is_sneak_on = !s_game_state.is_sneak_on;
                                golf_set_banner(&s_game_state, s_game_state.is_sneak_on ? "SNEAK ON ACTIVE! RANGER PURSUIT!" : "STANDARD PLAY", 120);
                                golf_audio_play_sfx(AUDIO_EVT_BEV_WHISTLE);
                            }
                            break;

                        case SDLK_r:
                            golf_replay_hole(&s_game_state);
                            if (s_game_state.has_tee) {
                                render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                render_pan_camera(&s_render_ctx, 0, 70);
                                s_free_cam = false;
                            }
                            break;

                        case SDLK_F12:
                            render_save_bmp(&s_render_ctx, "duffer_pro.bmp");
                            break;

                        case SDLK_y:
                        case SDLK_g:
                            golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
                            if (s_game_state.has_tee) {
                                render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                s_free_cam = false;
                            }
                            break;

                        case SDLK_1: golf_set_build_category(&s_game_state, BUILD_CAT_TERRAIN); break;
                        case SDLK_2: golf_set_build_category(&s_game_state, BUILD_CAT_COURSE); break;
                        case SDLK_3: golf_set_build_category(&s_game_state, BUILD_CAT_SCENERY); break;
                        default: break;
                    }
                    break;
                case SDL_MOUSEMOTION:
                    {
                        int mx = event.motion.x;
                        int my = event.motion.y;

                        s_render_ctx.mouse_sx = mx;
                        s_render_ctx.mouse_sy = my;

                        /* Right button drag pans camera */
                        if (s_rbutton_down) {
                            int dx = mx - s_prev_mouse_x;
                            int dy = my - s_prev_mouse_y;
                            render_pan_camera(&s_render_ctx, dx, dy);
                            s_free_cam = true;
                        }

                        s_prev_mouse_x = mx;
                        s_prev_mouse_y = my;

                        /* Hover calculation */
                        s_render_ctx.mouse_valid = screen_to_grid(
                            &s_game_state,
                            mx, my,
                            s_render_ctx.camera_x,
                            s_render_ctx.camera_y,
                            &s_render_ctx.mouse_gx,
                            &s_render_ctx.mouse_gy
                        );

                        /* Continuous brush painting on left-drag */
                        if (s_lbutton_down && s_game_state.mode == MODE_BUILD && s_render_ctx.mouse_valid && my < SCREEN_H - 70 && my > 48) {
                            golf_build_apply_tool(&s_game_state, s_render_ctx.mouse_gx, s_render_ctx.mouse_gy);
                            dispatch_audio_events();
                        }

                        /* Drag-aiming in Play Mode */
                        if (s_lbutton_down && s_game_state.mode == MODE_PLAY && s_game_state.swing.state == SWING_STATE_READY && my < SCREEN_H - 70 && my > 48) {
                            fixed target_fx, target_fy;
                            if (screen_to_world_fixed(&s_game_state, mx, my, s_render_ctx.camera_x, s_render_ctx.camera_y, &target_fx, &target_fy)) {
                                golf_set_aim_target(&s_game_state, target_fx, target_fy);
                            }
                        }
                    }
                    break;

                case SDL_MOUSEBUTTONDOWN:
                    if (s_game_state.mode == MODE_SPLASH) {
                        int mx = event.button.x;
                        int my = event.button.y;
                        if (mx >= 240 && mx <= 470 && my >= 630 && my <= 682) {
                            golf_audio_stop_intro_music();
                            golf_start_sneak_on(&s_game_state);
                            s_game_state.swing.state = SWING_STATE_READY;
                            s_game_state.swing.cursor_pos = s_game_state.swing.sweetspot_center;
                            if (s_game_state.has_tee) {
                                render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                render_pan_camera(&s_render_ctx, 0, 70);
                                s_free_cam = false;
                            }
                        } else if ((mx >= 554 && mx <= 784 && my >= 630 && my <= 682) || my >= 620) {
                            s_game_state.mode = MODE_SETUP;
                        }
                        break;
                    }
                    if (s_game_state.mode == MODE_SETUP) {
                        int mx = event.button.x;
                        int my = event.button.y;
                        int pan_x = 100, pan_y = 50, pan_w = 824;

                        int row_y_starts[4] = { pan_y + 105, pan_y + 155, pan_y + 205, pan_y + 255 };
                        for (int r = 0; r < 4; ++r) {
                            int ry = row_y_starts[r];
                            if (my >= ry - 15 && my <= ry + 25) {
                                for (int v = 1; v <= 5; ++v) {
                                    int cx = pan_x + 280 + (v - 1) * 65;
                                    if (abs(mx - cx) <= 25) {
                                        if (r == 0) s_game_state.tree_scale = v;
                                        else if (r == 1) s_game_state.bush_scale = v;
                                        else if (r == 2) s_game_state.rock_scale = v;
                                        else if (r == 3) s_game_state.water_scale = v;
                                        break;
                                    }
                                }
                            }
                        }

                        if (my >= pan_y + 390 && my <= pan_y + 505) {
                            if (mx >= pan_x + 34 && mx <= pan_x + 282) {
                                golf_set_theme(&s_game_state, THEME_BUSHWOOD);
                            } else if (mx >= pan_x + 288 && mx <= pan_x + 536) {
                                golf_set_theme(&s_game_state, THEME_LA_PLAYA);
                            } else if (mx >= pan_x + 542 && mx <= pan_x + 790) {
                                golf_set_theme(&s_game_state, THEME_NOCTURNAL_GREEN);
                            }
                        }

                        int btn_action_y = pan_y + 535;
                        if (my >= btn_action_y && my <= btn_action_y + 48) {
                            if (mx >= pan_x + 40 && mx <= pan_x + 200) {
                                s_game_state.mode = MODE_SPLASH;
                            } else if (mx >= pan_x + 220 && mx <= pan_x + 400) {
                                s_game_state.tree_scale = 1 + (rand() % 5);
                                s_game_state.bush_scale = 1 + (rand() % 5);
                                s_game_state.rock_scale = 1 + (rand() % 5);
                                s_game_state.water_scale = 1 + (rand() % 5);
                                golf_set_theme(&s_game_state, (CourseTheme)(rand() % THEME_COUNT));
                            } else if (mx >= pan_x + 420 && mx <= pan_x + pan_w - 40) {
                                golf_audio_stop_intro_music();
                                golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
                                golf_set_mode(&s_game_state, MODE_PLAY);
                                s_game_state.swing.state = SWING_STATE_READY;
                                s_game_state.swing.cursor_pos = s_game_state.swing.sweetspot_center;
                                if (s_game_state.has_tee) {
                                    render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                    render_pan_camera(&s_render_ctx, 0, 70);
                                    s_free_cam = false;
                                }
                            }
                        }
                        break;
                    }
                    if (event.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = true;
                        s_prev_mouse_x = event.button.x;
                        s_prev_mouse_y = event.button.y;
                    } else if (event.button.button == SDL_BUTTON_LEFT) {
                        s_lbutton_down = true;
                        int mx = event.button.x;
                        int my = event.button.y;

                        /* Top bar clicks */
                        if (my <= 46) {
                            int btn_replay_x = SCREEN_W - 390;
                            if (mx >= btn_replay_x && mx <= btn_replay_x + 115) {
                                golf_replay_hole(&s_game_state);
                                if (s_game_state.has_tee) {
                                    render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                    render_pan_camera(&s_render_ctx, 0, 70);
                                    s_free_cam = false;
                                }
                                break;
                            }
                            int btn_rand_x = SCREEN_W - 265;
                            if (mx >= btn_rand_x && mx <= btn_rand_x + 115) {
                                golf_randomize_hole(&s_game_state, SDL_GetTicks() ^ (uint32_t)rand());
                                if (s_game_state.has_tee) {
                                    render_center_camera_on(&s_render_ctx, s_game_state.tee_gx, s_game_state.tee_gy, s_game_state.grid[s_game_state.tee_gx][s_game_state.tee_gy].elevation);
                                    render_pan_camera(&s_render_ctx, 0, 70);
                                }
                                golf_audio_play_sfx(AUDIO_EVT_GOPHER_CHUCKLE);
                                break;
                            }
                            int btn_mode_x = SCREEN_W - 140;
                            if (mx >= btn_mode_x && mx <= btn_mode_x + 125) {
                                golf_set_mode(&s_game_state, (s_game_state.mode == MODE_PLAY) ? MODE_BUILD : MODE_PLAY);
                                break;
                            }
                        }

                        /* Bottom UI click */
                        bool handled = false;
                        if (s_game_state.mode == MODE_BUILD) {
                            handled = handle_build_ui_click(&s_game_state, mx, my);
                        } else {
                            handled = handle_play_ui_click(&s_game_state, mx, my);
                        }

                        /* World click (handling zoom transform) */
                        if (!handled && my > 48 && my < SCREEN_H - 76) {
                            int wmx = mx, wmy = my;
                            if (s_zoom_level > 0) {
                                int src_w = (s_zoom_level == 1) ? 758 : 585;
                                int src_h = (s_zoom_level == 1) ? 568 : 438;
                                int focus_sx = SCREEN_W / 2, focus_sy = SCREEN_H / 2;
                                if (s_game_state.mode == MODE_PLAY) {
                                    if (!s_game_state.aim_planted && s_game_state.ball.state == BALL_IDLE) {
                                        fixed gz_aim = golf_get_ground_z_fixed(&s_game_state, s_game_state.aim_target_x, s_game_state.aim_target_y);
                                        world_to_screen_fixed(s_game_state.aim_target_x, s_game_state.aim_target_y, gz_aim, s_render_ctx.camera_x, s_render_ctx.camera_y, &focus_sx, &focus_sy);
                                    } else {
                                        fixed fx = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.x : s_game_state.ball.x;
                                        fixed fy = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.y : s_game_state.ball.y;
                                        fixed fz = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.current_z : s_game_state.ball.ground_z;
                                        world_to_screen_fixed(fx, fy, fz, s_render_ctx.camera_x, s_render_ctx.camera_y, &focus_sx, &focus_sy);
                                    }
                                } else if (s_game_state.mode == MODE_BUILD) {
                                    if (s_render_ctx.mouse_valid) {
                                        focus_sx = s_render_ctx.mouse_sx;
                                        focus_sy = s_render_ctx.mouse_sy;
                                    }
                                }
                                int sx0 = focus_sx - src_w / 2;
                                int sy0 = focus_sy - src_h / 2;
                                if (sx0 < 0) sx0 = 0;
                                if (sx0 > SCREEN_W - src_w) sx0 = SCREEN_W - src_w;
                                if (sy0 < 0) sy0 = 0;
                                if (sy0 > SCREEN_H - src_h) sy0 = SCREEN_H - src_h;
                                wmx = sx0 + (mx * src_w) / SCREEN_W;
                                wmy = sy0 + (my * src_h) / SCREEN_H;
                            }

                            if (s_game_state.mode == MODE_BUILD) {
                                if (s_game_state.edit_phase == EDIT_PHASE_CHOOSING) {
                                    s_game_state.edit_phase = EDIT_PHASE_PLACING;
                                    golf_audio_play_sfx(AUDIO_EVT_BUILD_PLACE);
                                } else {
                                    int gx, gy;
                                    if (screen_to_grid(&s_game_state, wmx, wmy, s_render_ctx.camera_x, s_render_ctx.camera_y, &gx, &gy)) {
                                        golf_build_apply_tool(&s_game_state, gx, gy);
                                        dispatch_audio_events();
                                    }
                                }
                            } else {
                                /* Play Mode */
                                if (s_game_state.golfer.state == GOLFER_STATE_WALKING || s_game_state.golfer.state == GOLFER_STATE_JUMPING) {
                                    s_free_cam = false;
                                    golf_golfer_arrive_at_ball(&s_game_state);
                                    dispatch_audio_events();
                                } else if (s_game_state.swing.state == SWING_STATE_READY) {
                                    fixed target_fx, target_fy;
                                    if (screen_to_world_fixed(&s_game_state, wmx, wmy, s_render_ctx.camera_x, s_render_ctx.camera_y, &target_fx, &target_fy)) {
                                        s_game_state.aim_planted = false;
                                        golf_set_aim_target(&s_game_state, target_fx, target_fy);
                                        golf_audio_play_sfx(AUDIO_EVT_BALL_BOUNCE);
                                    }
                                } else {
                                    s_free_cam = false;
                                    golf_swing_click(&s_game_state);
                                    dispatch_audio_events();
                                }
                            }
                        }
                    }
                    break;

                case SDL_MOUSEBUTTONUP:
                    if (event.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = false;
                    } else if (event.button.button == SDL_BUTTON_LEFT) {
                        s_lbutton_down = false;
                    }
                    break;
            }
        }

        /* (Edge scrolling removed to prevent phantom camera drift on handhelds & platforms without physical mouse) */

        /* Per-frame 60 FPS analog stick update (smooth 360-degree aiming / building) */
        update_analog_sticks();

        /* Simulation Tick */
        golf_tick(&s_game_state);

        /* Audio SFX Dispatch */
        dispatch_audio_events();

        /* Audio Ambient Soundscape (Wind + Water + Clubhouse Proximity) */
        if (s_game_state.mode == MODE_PLAY || s_game_state.mode == MODE_BUILD) {
            fixed ear_x = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.x : s_game_state.ball.x;
            fixed ear_y = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.y : s_game_state.ball.y;
            int water_prox = golf_get_water_proximity(&s_game_state, ear_x, ear_y);
            int club_prox = golf_get_clubhouse_proximity(&s_game_state, ear_x, ear_y);
            golf_audio_update_ambient_pro(s_game_state.wind.speed, water_prox, club_prox);
        } else {
            golf_audio_update_ambient_pro(0, 0, 0);
        }

        /* Camera Tracking in Play Mode */
        if (s_game_state.mode == MODE_PLAY) {
            bool in_action = (s_game_state.ball.state == BALL_IN_FLIGHT ||
                              s_game_state.ball.state == BALL_ROLLING ||
                              s_game_state.golfer.state == GOLFER_STATE_WALKING ||
                              s_game_state.golfer.state == GOLFER_STATE_JUMPING ||
                              s_game_state.swing.state != SWING_STATE_READY);
            if (in_action) {
                s_free_cam = false;
            }

            if (!s_free_cam) {
                fixed focus_x, focus_y, focus_gz;
                if (s_game_state.golfer.state == GOLFER_STATE_WALKING || s_game_state.golfer.state == GOLFER_STATE_JUMPING) {
                    focus_x = s_game_state.golfer.x;
                    focus_y = s_game_state.golfer.y;
                    focus_gz = (s_game_state.golfer.current_z > 0) ? s_game_state.golfer.current_z : golf_get_ground_z_fixed(&s_game_state, focus_x, focus_y);
                    if (focus_gz < TO_FIXED(HEIGHT_STEP_PX)) focus_gz = TO_FIXED(HEIGHT_STEP_PX);
                } else if (!s_game_state.aim_planted && s_game_state.ball.state == BALL_IDLE) {
                    focus_x = s_game_state.aim_target_x;
                    focus_y = s_game_state.aim_target_y;
                    focus_gz = golf_get_ground_z_fixed(&s_game_state, focus_x, focus_y);
                } else {
                    focus_x = s_game_state.ball.x;
                    focus_y = s_game_state.ball.y;
                    focus_gz = s_game_state.ball.ground_z;
                }

                int32_t target_sx, target_sy;
                world_to_screen_fixed(focus_x, focus_y, focus_gz, 0, 0, &target_sx, &target_sy);

                int32_t desired_cam_x = SCREEN_W / 2 - target_sx;
                int32_t desired_cam_y = SCREEN_H / 2 - target_sy;

                int smooth_factor = in_action ? 4 : 6;
                s_render_ctx.camera_x += (desired_cam_x - s_render_ctx.camera_x) / smooth_factor;
                s_render_ctx.camera_y += (desired_cam_y - s_render_ctx.camera_y) / smooth_factor;
            }
        }

        /* Clamp camera to keep course bounded */
        if (s_render_ctx.camera_x < -1800) s_render_ctx.camera_x = -1800;
        if (s_render_ctx.camera_x > 2200)  s_render_ctx.camera_x = 2200;
        if (s_render_ctx.camera_y < -1500) s_render_ctx.camera_y = -1500;
        if (s_render_ctx.camera_y > 600)   s_render_ctx.camera_y = 600;

        /* Render Frame */
        render_frame(&s_render_ctx, &s_game_state);

        /* Blit World Framebuffer to world_texture */
        void *w_pixels = NULL;
        int w_pitch = 0;
        if (SDL_LockTexture(world_texture, NULL, &w_pixels, &w_pitch) == 0) {
            if (w_pitch == SCREEN_W * (int)sizeof(uint32_t)) {
                memcpy(w_pixels, s_framebuffer, sizeof(s_framebuffer));
            } else {
                uint8_t *dst = (uint8_t *)w_pixels;
                const uint8_t *src = (const uint8_t *)s_framebuffer;
                int row_bytes = SCREEN_W * (int)sizeof(uint32_t);
                for (int y = 0; y < SCREEN_H; ++y) {
                    memcpy(dst + y * w_pitch, src + y * row_bytes, row_bytes);
                }
            }
            SDL_UnlockTexture(world_texture);
        }

        /* Blit HUD Framebuffer to hud_texture */
        void *h_pixels = NULL;
        int h_pitch = 0;
        if (SDL_LockTexture(hud_texture, NULL, &h_pixels, &h_pitch) == 0) {
            if (h_pitch == SCREEN_W * (int)sizeof(uint32_t)) {
                memcpy(h_pixels, s_hud_framebuffer, sizeof(s_hud_framebuffer));
            } else {
                uint8_t *dst = (uint8_t *)h_pixels;
                const uint8_t *src = (const uint8_t *)s_hud_framebuffer;
                int row_bytes = SCREEN_W * (int)sizeof(uint32_t);
                for (int y = 0; y < SCREEN_H; ++y) {
                    memcpy(dst + y * h_pitch, src + y * row_bytes, row_bytes);
                }
            }
            SDL_UnlockTexture(hud_texture);
        }

        /* Compute Zoom Source Rect for World */
        SDL_Rect srcrect;
        if (s_zoom_level == 0) {
            srcrect.x = 0;
            srcrect.y = 0;
            srcrect.w = SCREEN_W;
            srcrect.h = SCREEN_H;
        } else {
            int src_w = (s_zoom_level == 1) ? 758 : 585;
            int src_h = (s_zoom_level == 1) ? 568 : 438;
            int focus_sx = SCREEN_W / 2, focus_sy = SCREEN_H / 2;
            if (s_game_state.mode == MODE_PLAY) {
                if (!s_game_state.aim_planted && s_game_state.ball.state == BALL_IDLE) {
                    fixed gz_aim = golf_get_ground_z_fixed(&s_game_state, s_game_state.aim_target_x, s_game_state.aim_target_y);
                    world_to_screen_fixed(s_game_state.aim_target_x, s_game_state.aim_target_y, gz_aim, s_render_ctx.camera_x, s_render_ctx.camera_y, &focus_sx, &focus_sy);
                } else {
                    fixed fx = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.x : s_game_state.ball.x;
                    fixed fy = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.y : s_game_state.ball.y;
                    fixed fz = (s_game_state.golfer.state == GOLFER_STATE_WALKING) ? s_game_state.golfer.current_z : s_game_state.ball.ground_z;
                    world_to_screen_fixed(fx, fy, fz, s_render_ctx.camera_x, s_render_ctx.camera_y, &focus_sx, &focus_sy);
                }
            } else if (s_game_state.mode == MODE_BUILD) {
                if (s_render_ctx.mouse_valid) {
                    focus_sx = s_render_ctx.mouse_sx;
                    focus_sy = s_render_ctx.mouse_sy;
                }
            }
            srcrect.x = focus_sx - src_w / 2;
            srcrect.y = focus_sy - src_h / 2;
            if (srcrect.x < 0) srcrect.x = 0;
            if (srcrect.x > SCREEN_W - src_w) srcrect.x = SCREEN_W - src_w;
            if (srcrect.y < 0) srcrect.y = 0;
            if (srcrect.y > SCREEN_H - src_h) srcrect.y = SCREEN_H - src_h;
            srcrect.w = src_w;
            srcrect.h = src_h;
        }

        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, world_texture, &srcrect, NULL);
        SDL_RenderCopy(renderer, hud_texture, NULL, NULL);
        SDL_RenderPresent(renderer);

        /* Frame Rate Limiting */
        uint32_t current_time = SDL_GetTicks();
        uint32_t elapsed = current_time - last_time;
        if (elapsed < 12) {
            SDL_Delay(1);
        }
        last_time = current_time;
    }

    /* Cleanup */
    golf_audio_shutdown();
    render_free(&s_render_ctx);
    SDL_DestroyTexture(world_texture);
    SDL_DestroyTexture(hud_texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

#endif /* !USE_WIN32_GDI */
