#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <SDL2/SDL.h>

#include "golf_core.h"
#include "golf_save.h"
#include "gpu_render.h"
#include "golf_audio.h"

/* Zoom presets (smoothly interpolated on GPU) */
static const float s_zoom_presets[5] = { 0.42f, 0.56f, 0.72f, 0.94f, 1.22f };

static GolfState s_gs;
static GpuRenderContext s_rc;
static bool s_is_handheld = false;
static bool s_is_fullscreen = true;
static int s_zoom_idx = 2;
static float s_zoom_target = 0.72f;

/* Velvety slow edge-scroll camera state */
static float s_cam_vx = 0.0f;
static float s_cam_vy = 0.0f;
static bool s_free_cam = true;
static bool s_mouse_moved = false;
static bool s_rbutton_down = false;
static bool s_lbutton_down = false;
static int s_rmb_x = 0, s_rmb_y = 0;
static int s_prev_mx = 0, s_prev_my = 0;

/* Gamepad / Anbernic RG-353V */
static SDL_GameController *s_ctrl = NULL;
static int16_t s_lx = 0, s_ly = 0;

static void dispatch_audio_events(void) {
    static int s_last_theme = -1;
    if ((int)s_gs.theme != s_last_theme) {
        s_last_theme = (int)s_gs.theme;
        golf_audio_set_theme(s_last_theme);
    }
    if (s_gs.audio_event != AUDIO_EVT_NONE) {
        golf_audio_play_sfx((GolfSfxType)s_gs.audio_event);
        s_gs.audio_event = AUDIO_EVT_NONE;
    }
    if (s_gs.voice_cue != 0) {
        int cue = s_gs.voice_cue;
        s_gs.voice_cue = 0;
        if (cue >= 1 && cue <= 8) golf_audio_play_caddy_quote(cue - 1);
        else if (cue >= 100) golf_audio_play_voice_quote((GolfVoiceQuoteId)(cue - 100));
    }
}

static void toggle_fullscreen(SDL_Window *win) {
    if (s_is_handheld || !win) return;
    s_is_fullscreen = !s_is_fullscreen;
    if (s_is_fullscreen) {
        SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    } else {
        SDL_SetWindowFullscreen(win, 0);
        SDL_SetWindowSize(win, DEFAULT_SCREEN_W, DEFAULT_SCREEN_H);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

static void set_zoom_idx(int idx) {
    if (idx < 0) idx = 0;
    if (idx > 4) idx = 4;
    s_zoom_idx = idx;
    s_zoom_target = s_zoom_presets[idx];
    s_rc.zoom_idx = idx;
}

static void center_on_tee(void) {
    if (!s_gs.has_tee) return;
    int32_t elev = s_gs.grid[s_gs.tee_gx][s_gs.tee_gy].elevation;
    gpu_center_camera_on(&s_rc, s_gs.tee_gx, s_gs.tee_gy, elev);
    s_cam_vx = 0.0f;
    s_cam_vy = 0.0f;
    s_free_cam = true;
}

static void start_course(int hole_count, bool sneak_on) {
    golf_audio_stop_intro_music();
    uint32_t seed = SDL_GetTicks() ^ ((uint32_t)rand() * 2654435761u);
    if (sneak_on) {
        golf_start_sneak_on(&s_gs);
        set_zoom_idx(2);
        s_rc.show_minimap = false;
    } else if (hole_count == 9) {
        golf_generate_9hole_course(&s_gs, seed);
        set_zoom_idx(1);
        s_rc.zoom = s_zoom_presets[1];
        s_rc.show_minimap = true;
    } else {
        golf_generate_hole_keep_theme(&s_gs, seed);
        set_zoom_idx(2);
        s_rc.zoom = s_zoom_presets[2];
        s_rc.show_minimap = false;
    }
    golf_set_mode(&s_gs, MODE_PLAY);
    s_gs.shooting_mode = false;
    s_gs.aim_planted = false;
    s_gs.swing.state = SWING_STATE_READY;
    s_gs.swing.cursor_pos = s_gs.swing.sweetspot_center;
    golf_audio_set_theme((int)s_gs.theme);
    center_on_tee();
    golf_audio_play_sfx(SFX_UI_CLICK);
}

static void do_save_course(void) {
    if (golf_save_course(&s_gs, DEFAULT_SAVE_PATH)) {
        golf_set_banner(&s_gs, "COURSE SAVED  (saves/duffer_course.duf)", 130);
        golf_audio_play_sfx(SFX_SWEETSPOT);
    } else {
        golf_set_banner(&s_gs, "SAVE FAILED!", 120);
    }
}

static void do_load_course(void) {
    if (golf_load_course(&s_gs, DEFAULT_SAVE_PATH)) {
        golf_audio_stop_intro_music();
        golf_audio_set_theme((int)s_gs.theme);
        set_zoom_idx(s_gs.hole_count > 1 ? 1 : 2);
        s_rc.zoom = s_zoom_target;
        s_rc.show_minimap = (s_gs.hole_count > 1);
        center_on_tee();
        golf_set_banner(&s_gs, "COURSE LOADED!", 120);
        golf_audio_play_sfx(SFX_SWEETSPOT);
    } else {
        golf_set_banner(&s_gs, "NO SAVED COURSE FOUND  (Ctrl+S to save)", 120);
    }
}

static void do_play_action(void) {
    if (s_gs.hole_completed && s_gs.hole_count > 1) {
        golf_advance_to_next_hole(&s_gs);
        center_on_tee();
        golf_audio_play_sfx(SFX_UI_CLICK);
        return;
    }
    if (s_gs.golfer.state == GOLFER_STATE_WALKING || s_gs.golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(&s_gs);
        dispatch_audio_events();
        return;
    }
    if (s_gs.ball.state != BALL_IDLE) return;
    if (!s_gs.shooting_mode) {
        s_gs.shooting_mode = true;
        s_gs.aim_planted = true;
        s_free_cam = false;
        golf_audio_play_sfx(SFX_UI_CLICK);
        return;
    }
    s_free_cam = false;
    golf_swing_click(&s_gs);
    dispatch_audio_events();
}

static bool handle_hud_click(int mx, int my) {
    int W = s_rc.width, H = s_rc.height;
    int ry = 10;

    /* Top-right SAVE / BUILD / NEW strip */
    if (my >= ry + 62 && my <= ry + 86) {
        if (mx >= W - 206 && mx <= W - 148) { do_save_course(); return true; }
        if (mx >= W - 142 && mx <= W - 80) {
            golf_set_mode(&s_gs, (s_gs.mode == MODE_BUILD) ? MODE_PLAY : MODE_BUILD);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (mx >= W - 74 && mx <= W - 22) {
            s_gs.setup_hole_count = (s_gs.hole_count > 1) ? 9 : 1;
            s_gs.mode = MODE_SETUP;
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
    }
    if (mx >= W - 216 && my <= ry + 94) return true;

    /* Minimap click jumps camera instantly */
    int32_t mgx = 0, mgy = 0;
    if (gpu_minimap_hit_test(&s_rc, &s_gs, mx, my, &mgx, &mgy)) {
        gpu_center_camera_on(&s_rc, mgx, mgy, s_gs.grid[mgx][mgy].elevation);
        s_cam_vx = 0.0f; s_cam_vy = 0.0f;
        s_free_cam = true;
        return true;
    }

    int dock_h = 102, dock_y = H - dock_h;
    if (my < dock_y - 4) {
        /* Shot-shape pills above dock in Shooting Mode */
        if (s_gs.mode == MODE_PLAY && s_gs.shooting_mode && my >= dock_y - 36 && my <= dock_y - 6) {
            for (int s = 0; s < SHOT_SHAPE_COUNT; ++s) {
                int sx = 244 + s * 98;
                if (mx >= sx && mx <= sx + 92) {
                    golf_set_shot_shape(&s_gs, (ShotShape)s);
                    golf_audio_play_sfx(SFX_UI_CLICK);
                    return true;
                }
            }
        }
        return false;
    }

    /* Left command buttons */
    if (my >= dock_y + 10 && my <= dock_y + 42) {
        if (mx >= 20 && mx <= 68) { golf_set_mode(&s_gs, (s_gs.mode == MODE_BUILD) ? MODE_PLAY : MODE_BUILD); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 72 && mx <= 122) { s_rc.show_leaderboard = !s_rc.show_leaderboard; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 126 && mx <= 174) { s_rc.show_minimap = !s_rc.show_minimap; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 178 && mx <= 226) { golf_audio_toggle_lounge_music(); s_rc.lounge_music_on = golf_audio_is_lounge_music_on(); return true; }
    }
    if (my >= dock_y + 50 && my <= dock_y + 78) {
        if (mx >= 20 && mx <= 60) { s_gs.sim_speed = 0; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 64 && mx <= 104) { s_gs.sim_speed = 1; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 108 && mx <= 148) { s_gs.sim_speed = 2; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 152 && mx <= 186) { set_zoom_idx(s_zoom_idx - 1); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 190 && mx <= 226) { set_zoom_idx(s_zoom_idx + 1); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
    }

    if (s_gs.mode == MODE_BUILD) {
        int32_t bt = gpu_build_tool_at_screen(&s_rc, &s_gs, mx, my);
        if (bt >= 0) {
            golf_set_tool(&s_gs, (BuildTool)bt);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (mx >= W - 234 && mx <= W - 20 && my >= dock_y + 12 && my <= dock_y + 42) {
            s_gs.harmonious_build = !s_gs.harmonious_build;
            golf_set_banner(&s_gs, s_gs.harmonious_build ? "HARMONIOUS MIX: ON (Natural groves!)" : "HARMONIOUS MIX: OFF", 90);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (my >= dock_y + 50 && my <= dock_y + 78) {
            if (mx >= W - 234 && mx <= W - 166) { s_gs.brush_size = 1; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
            if (mx >= W - 161 && mx <= W - 93)  { s_gs.brush_size = 2; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
            if (mx >= W - 88  && mx <= W - 20)  { s_gs.brush_size = 3; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        }
    } else if (!s_gs.shooting_mode && s_gs.ball.state == BALL_IDLE) {
        if (s_gs.hole_count > 1 && my >= dock_y + 50 && my <= dock_y + 78) {
            for (int h = 0; h < 9; ++h) {
                int bx = 248 + h * 46;
                if (mx >= bx && mx <= bx + 42) {
                    golf_select_hole(&s_gs, h);
                    center_on_tee();
                    golf_audio_play_sfx(SFX_UI_CLICK);
                    return true;
                }
            }
        }
        if (mx >= W - 196 && mx <= W - 22 && my >= dock_y + 20 && my <= dock_y + 72) {
            do_play_action();
            return true;
        }
    } else {
        if (mx >= 244 && mx <= 454) { golf_change_club(&s_gs, 1); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= W - 106 && mx <= W - 18) {
            s_gs.shooting_mode = false; s_gs.aim_planted = false; s_gs.swing.state = SWING_STATE_READY;
            s_free_cam = true; golf_audio_play_sfx(SFX_UI_CLICK); return true;
        }
        if (mx >= 468 && mx < W - 110) { do_play_action(); return true; }
    }
    return true;
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init Error: %s\n", SDL_GetError());
        return 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "best");
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    int win_w = DEFAULT_SCREEN_W, win_h = DEFAULT_SCREEN_H;
    Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_RESIZABLE;
#if !defined(_WIN32) && !defined(__APPLE__)
    const char *vdrv = getenv("SDL_VIDEODRIVER");
    SDL_DisplayMode dm;
    if ((vdrv && (strcmp(vdrv, "kmsdrm") == 0 || strcmp(vdrv, "fbcon") == 0)) ||
        (SDL_GetCurrentDisplayMode(0, &dm) == 0 && (dm.w <= 1024 || dm.h <= 768))) {
        s_is_handheld = true;
        flags = SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN;
        win_w = SCREEN_W; win_h = SCREEN_H;
    }
#endif

    SDL_Window *window = SDL_CreateWindow("Duffer Pro v" DUFFER_VERSION,
                                          SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          win_w, win_h, flags);
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow Error: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (!s_is_handheld) {
        SDL_SetWindowMinimumSize(window, 800, 600);
        SDL_GetWindowSize(window, &win_w, &win_h);
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) {
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    if (s_is_handheld) SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H);

    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) { s_ctrl = SDL_GameControllerOpen(i); break; }
    }

    golf_init(&s_gs);
    gpu_render_init(&s_rc, renderer, win_w, win_h);
    golf_audio_init();
    golf_audio_set_theme((int)s_gs.theme);
    golf_audio_start_intro_music();
    center_on_tee();

    bool running = true;
    SDL_Event ev;
    uint64_t freq = SDL_GetPerformanceFrequency();
    uint64_t prev = SDL_GetPerformanceCounter();

    while (running) {
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_WINDOWEVENT:
                    if (!s_is_handheld && (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
                        gpu_render_resize(&s_rc, ev.window.data1, ev.window.data2);
                    }
                    break;
                case SDL_MOUSEWHEEL:
                    if (s_gs.mode == MODE_PLAY || s_gs.mode == MODE_BUILD) {
                        set_zoom_idx(s_zoom_idx + ((ev.wheel.y > 0) ? 1 : -1));
                    }
                    break;
                case SDL_CONTROLLERAXISMOTION:
                    if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) s_lx = ev.caxis.value;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) s_ly = ev.caxis.value;
                    break;
                case SDL_CONTROLLERBUTTONDOWN:
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) { running = false; break; }
                    if (s_gs.mode == MODE_SPLASH) { start_course(1, false); break; }
                    if (s_gs.mode == MODE_SETUP) { start_course(s_gs.setup_hole_count == 9 ? 9 : 1, false); break; }
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A) do_play_action();
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B) { s_gs.shooting_mode = false; s_free_cam = true; }
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) golf_change_club(&s_gs, -1);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) golf_change_club(&s_gs, 1);
                    break;
                case SDL_KEYDOWN: {
                    SDL_Keycode sym = ev.key.keysym.sym;
                    Uint16 mod = ev.key.keysym.mod;
                    if (sym == SDLK_ESCAPE) { running = false; break; } /* Clean quit on Esc */
                    if (!s_is_handheld && (sym == SDLK_F11 || ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && (mod & KMOD_ALT)))) {
                        toggle_fullscreen(window);
                        break;
                    }
                    if ((mod & KMOD_CTRL) && sym == SDLK_s) { do_save_course(); break; }
                    if ((mod & KMOD_CTRL) && sym == SDLK_l) { do_load_course(); break; }

                    if (s_gs.mode == MODE_SPLASH) {
                        if (sym == SDLK_1 || sym == SDLK_RETURN || sym == SDLK_SPACE) { s_gs.setup_hole_count = 1; s_gs.mode = MODE_SETUP; }
                        else if (sym == SDLK_9) { s_gs.setup_hole_count = 9; s_gs.mode = MODE_SETUP; }
                        else if (sym == SDLK_s) start_course(1, true);
                        break;
                    }
                    if (s_gs.mode == MODE_SETUP) {
                        if (sym == SDLK_RETURN || sym == SDLK_SPACE) start_course(s_gs.setup_hole_count == 9 ? 9 : 1, false);
                        else if (sym == SDLK_1) s_gs.setup_hole_count = 1;
                        else if (sym == SDLK_9) s_gs.setup_hole_count = 9;
                        else if (sym == SDLK_LEFT) golf_set_theme(&s_gs, (CourseTheme)((s_gs.theme + THEME_COUNT - 1) % THEME_COUNT));
                        else if (sym == SDLK_RIGHT) golf_set_theme(&s_gs, (CourseTheme)((s_gs.theme + 1) % THEME_COUNT));
                        break;
                    }
                    switch (sym) {
                        case SDLK_TAB: golf_set_mode(&s_gs, (s_gs.mode == MODE_PLAY) ? MODE_BUILD : MODE_PLAY); break;
                        case SDLK_SPACE: if (!ev.key.repeat) do_play_action(); break;
                        case SDLK_q: golf_change_club(&s_gs, -1); break;
                        case SDLK_e: golf_change_club(&s_gs, 1); break;
                        case SDLK_MINUS: set_zoom_idx(s_zoom_idx - 1); break;
                        case SDLK_EQUALS: set_zoom_idx(s_zoom_idx + 1); break;
                        case SDLK_h: case SDLK_HOME: center_on_tee(); break;
                        case SDLK_m: s_rc.show_minimap = !s_rc.show_minimap; break;
                        case SDLK_l: s_rc.show_leaderboard = !s_rc.show_leaderboard; break;
                        case SDLK_n: golf_audio_toggle_lounge_music(); s_rc.lounge_music_on = golf_audio_is_lounge_music_on(); break;
                        case SDLK_k: if (s_gs.has_caddy_shack) { golf_click_caddy_shack(&s_gs); dispatch_audio_events(); } break;
                        case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5:
                        case SDLK_6: case SDLK_7: case SDLK_8: case SDLK_9:
                            if (s_gs.hole_count > 1) { golf_select_hole(&s_gs, (int)(sym - SDLK_1)); center_on_tee(); }
                            else if (sym <= SDLK_5) golf_set_shot_shape(&s_gs, (ShotShape)(sym - SDLK_1));
                            break;
                        default: break;
                    }
                    break;
                }
                case SDL_MOUSEMOTION: {
                    s_mouse_moved = true;
                    s_rc.mouse_sx = ev.motion.x;
                    s_rc.mouse_sy = ev.motion.y;
                    if (s_rbutton_down) {
                        s_rc.camera_x += (float)(ev.motion.x - s_prev_mx);
                        s_rc.camera_y += (float)(ev.motion.y - s_prev_my);
                        s_free_cam = true;
                    }
                    s_prev_mx = ev.motion.x;
                    s_prev_my = ev.motion.y;
                    s_rc.mouse_valid = gpu_screen_to_grid(&s_rc, &s_gs, ev.motion.x, ev.motion.y, &s_rc.mouse_gx, &s_rc.mouse_gy);
                    if (s_lbutton_down && s_gs.mode == MODE_BUILD && s_rc.mouse_valid && ev.motion.y < s_rc.height - 108) {
                        golf_build_apply_tool(&s_gs, s_rc.mouse_gx, s_rc.mouse_gy);
                        dispatch_audio_events();
                    }
                    break;
                }
                case SDL_MOUSEBUTTONDOWN: {
                    s_mouse_moved = true;
                    int mx = ev.button.x, my = ev.button.y;
                    if (s_gs.mode == MODE_SPLASH) {
                        int cw = 248, ch = 68, gap = 22, sx = s_rc.width / 2 - (cw * 3 + gap * 2) / 2, sy = s_rc.height - 148;
                        for (int i = 0; i < 3; ++i) {
                            int bx = sx + i * (cw + gap);
                            if (mx >= bx && mx <= bx + cw && my >= sy && my <= sy + ch) {
                                if (i == 0) { s_gs.setup_hole_count = 1; s_gs.mode = MODE_SETUP; }
                                else if (i == 1) { s_gs.setup_hole_count = 9; s_gs.mode = MODE_SETUP; }
                                else { start_course(1, true); }
                                golf_audio_play_sfx(SFX_UI_CLICK);
                                break;
                            }
                        }
                        break;
                    }
                    if (s_gs.mode == MODE_SETUP) {
                        int pw = 920, ph = 668, px = s_rc.width / 2 - pw / 2, py = s_rc.height / 2 - ph / 2;
                        if (py < 12) py = 12;
                        if (my >= py + 66 && my <= py + 104) {
                            if (mx >= px + 240 && mx <= px + 440) s_gs.setup_hole_count = 1;
                            else if (mx >= px + 456 && mx <= px + 696) s_gs.setup_hole_count = 9;
                        }
                        for (int i = 0; i < 4; ++i) {
                            int ry = py + 132 + i * 48;
                            if (my >= ry && my <= ry + 36) {
                                for (int v = 1; v <= 5; ++v) {
                                    int cx = px + 280 + (v - 1) * 116;
                                    if (abs(mx - cx) <= 22) {
                                        if (i == 0) s_gs.tree_scale = v;
                                        else if (i == 1) s_gs.bush_scale = v;
                                        else if (i == 2) s_gs.rock_scale = v;
                                        else s_gs.water_scale = v;
                                    }
                                }
                            }
                        }
                        if (my >= py + 344 && my <= py + 554) {
                            for (int t = 0; t < 3; ++t) {
                                int tx = px + 36 + t * 288;
                                if (mx >= tx && mx <= tx + 272) golf_set_theme(&s_gs, (CourseTheme)t);
                            }
                        }
                        int by = py + 584;
                        if (my >= by && my <= by + 52) {
                            if (mx >= px + 36 && mx <= px + 184) s_gs.mode = MODE_SPLASH;
                            else if (mx >= px + 200 && mx <= px + 378) {
                                s_gs.tree_scale = 1 + (rand() % 5); s_gs.bush_scale = 1 + (rand() % 5);
                                s_gs.rock_scale = 1 + (rand() % 5); s_gs.water_scale = 1 + (rand() % 5);
                                golf_set_theme(&s_gs, (CourseTheme)(rand() % THEME_COUNT));
                            } else if (mx >= px + 394 && mx <= px + 578 && golf_save_exists(DEFAULT_SAVE_PATH)) {
                                do_load_course();
                            } else if (mx >= px + 594 && mx <= px + 884) {
                                start_course(s_gs.setup_hole_count == 9 ? 9 : 1, false);
                            }
                        }
                        golf_audio_play_sfx(SFX_UI_CLICK);
                        break;
                    }

                    if (ev.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = true; s_rmb_x = mx; s_rmb_y = my; s_prev_mx = mx; s_prev_my = my;
                    } else if (ev.button.button == SDL_BUTTON_LEFT) {
                        s_lbutton_down = true;
                        if (!handle_hud_click(mx, my)) {
                            if (s_gs.mode == MODE_BUILD) {
                                int32_t gx = 0, gy = 0;
                                if (gpu_screen_to_grid(&s_rc, &s_gs, mx, my, &gx, &gy)) {
                                    golf_build_apply_tool(&s_gs, gx, gy);
                                    dispatch_audio_events();
                                }
                            } else {
                                int32_t cgx = 0, cgy = 0;
                                if (s_gs.has_caddy_shack && gpu_screen_to_grid(&s_rc, &s_gs, mx, my, &cgx, &cgy) &&
                                    abs(cgx - s_gs.caddy_shack_gx) <= 2 && abs(cgy - s_gs.caddy_shack_gy) <= 2) {
                                    golf_click_caddy_shack(&s_gs);
                                    dispatch_audio_events();
                                } else if (s_gs.ball.state == BALL_IDLE && s_gs.swing.state == SWING_STATE_READY) {
                                    fixed fx = 0, fy = 0;
                                    if (gpu_screen_to_world_fixed(&s_rc, &s_gs, mx, my, &fx, &fy)) {
                                        s_gs.shooting_mode = true;
                                        s_gs.aim_planted = true;
                                        s_free_cam = false;
                                        golf_set_aim_target(&s_gs, fx, fy);
                                        golf_audio_play_sfx(SFX_UI_CLICK);
                                    }
                                } else {
                                    do_play_action();
                                }
                            }
                        }
                    }
                    break;
                }
                case SDL_MOUSEBUTTONUP:
                    if (ev.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = false;
                        if (s_gs.mode == MODE_PLAY && s_gs.shooting_mode &&
                            abs(ev.button.x - s_rmb_x) < 5 && abs(ev.button.y - s_rmb_y) < 5) {
                            s_gs.shooting_mode = false; s_gs.aim_planted = false; s_free_cam = true;
                        }
                    } else if (ev.button.button == SDL_BUTTON_LEFT) {
                        s_lbutton_down = false;
                    }
                    break;
                default: break;
            }
        }

        uint64_t now = SDL_GetPerformanceCounter();
        float dt = (freq > 0) ? (float)(now - prev) / (float)freq : (1.0f / 60.0f);
        prev = now;
        if (dt < 0.001f) dt = 0.001f;
        if (dt > 0.05f) dt = 0.05f;

        /* Smooth GPU zoom interpolation anchored at screen center */
        if (fabsf(s_rc.zoom - s_zoom_target) > 0.001f) {
            float old_z = s_rc.zoom;
            float new_z = old_z + (s_zoom_target - old_z) * (1.0f - expf(-10.0f * dt));
            float cx = (float)s_rc.width * 0.5f, cy = (float)s_rc.height * 0.5f;
            float wx = (cx - s_rc.camera_x) / old_z;
            float wy = (cy - s_rc.camera_y) / old_z;
            s_rc.zoom = new_z;
            s_rc.camera_x = cx - wx * new_z;
            s_rc.camera_y = cy - wy * new_z;
        }

        golf_tick(&s_gs);
        dispatch_audio_events();

        if (s_gs.mode == MODE_PLAY || s_gs.mode == MODE_BUILD) {
            fixed ear_x = (s_gs.golfer.state == GOLFER_STATE_WALKING) ? s_gs.golfer.x : s_gs.ball.x;
            fixed ear_y = (s_gs.golfer.state == GOLFER_STATE_WALKING) ? s_gs.golfer.y : s_gs.ball.y;
            golf_audio_set_festival_proximity(golf_get_festival_proximity(&s_gs, ear_x, ear_y));
            golf_audio_update_ambient_pro(s_gs.wind.speed,
                                          golf_get_water_proximity(&s_gs, ear_x, ear_y),
                                          golf_get_clubhouse_proximity(&s_gs, ear_x, ear_y));

            /* Nice slow velvety edge scrolling + WASD + analog pan */
            bool in_action = (s_gs.ball.state == BALL_IN_FLIGHT || s_gs.ball.state == BALL_ROLLING ||
                              s_gs.golfer.state == GOLFER_STATE_WALKING || s_gs.swing.state != SWING_STATE_READY);
            float tvx = 0.0f, tvy = 0.0f;
            const int EDGE_PX = 48;
            if (!s_is_handheld && !in_action && s_mouse_moved && !s_rbutton_down &&
                (SDL_GetWindowFlags(window) & (SDL_WINDOW_MOUSE_FOCUS | SDL_WINDOW_INPUT_FOCUS))) {
                int mx = 0, my = 0;
                SDL_GetMouseState(&mx, &my);
                if (mx >= 0 && mx < s_rc.width && my >= 0 && my < s_rc.height) {
                    if (mx < EDGE_PX) {
                        float t = (float)(EDGE_PX - mx) / (float)EDGE_PX;
                        tvx += 90.0f + 370.0f * t * t;
                    } else if (mx > s_rc.width - 1 - EDGE_PX) {
                        float t = (float)(mx - (s_rc.width - 1 - EDGE_PX)) / (float)EDGE_PX;
                        tvx -= 90.0f + 370.0f * t * t;
                    }
                    if (my < EDGE_PX) {
                        float t = (float)(EDGE_PX - my) / (float)EDGE_PX;
                        tvy += 90.0f + 370.0f * t * t;
                    } else if (my > s_rc.height - 1 - EDGE_PX) {
                        float t = (float)(my - (s_rc.height - 1 - EDGE_PX)) / (float)EDGE_PX;
                        tvy -= 90.0f + 370.0f * t * t;
                    }
                }
            }
            if (!s_is_handheld) {
                const Uint8 *k = SDL_GetKeyboardState(NULL);
                if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT])  tvx += 420.0f;
                if (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT]) tvx -= 420.0f;
                if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])    tvy += 420.0f;
                if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])  tvy -= 420.0f;
            }
            if (abs(s_lx) > 7000) tvx -= ((float)s_lx / 32768.0f) * 380.0f;
            if (abs(s_ly) > 7000) tvy -= ((float)s_ly / 32768.0f) * 380.0f;

            if (fabsf(tvx) > 1.0f || fabsf(tvy) > 1.0f) s_free_cam = true;
            float rate = (fabsf(tvx) > fabsf(s_cam_vx) || fabsf(tvy) > fabsf(s_cam_vy)) ? 7.5f : 9.0f;
            float k_lerp = 1.0f - expf(-rate * dt);
            s_cam_vx += (tvx - s_cam_vx) * k_lerp;
            s_cam_vy += (tvy - s_cam_vy) * k_lerp;
            if (in_action) {
                float tx, ty;
                fixed fx = (s_gs.golfer.state == GOLFER_STATE_WALKING) ? s_gs.golfer.x : s_gs.ball.x;
                fixed fy = (s_gs.golfer.state == GOLFER_STATE_WALKING) ? s_gs.golfer.y : s_gs.ball.y;
                fixed fz = (s_gs.golfer.state == GOLFER_STATE_WALKING) ? s_gs.golfer.current_z : s_gs.ball.ground_z;
                float orig_x = s_rc.camera_x, orig_y = s_rc.camera_y;
                s_rc.camera_x = 0; s_rc.camera_y = 0;
                gpu_world_to_screen_fixed(&s_rc, fx, fy, fz, &tx, &ty);
                s_rc.camera_x = orig_x + (((float)s_rc.width * 0.5f - tx) - orig_x) * (1.0f - expf(-8.0f * dt));
                s_rc.camera_y = orig_y + (((float)s_rc.height * 0.5f - ty) - orig_y) * (1.0f - expf(-8.0f * dt));
            } else if (fabsf(s_cam_vx) > 0.5f || fabsf(s_cam_vy) > 0.5f) {
                s_rc.camera_x += s_cam_vx * dt;
                s_rc.camera_y += s_cam_vy * dt;
            }
        }

        gpu_render_frame(&s_rc, &s_gs);
        SDL_RenderPresent(renderer);
    }

    if (s_ctrl) SDL_GameControllerClose(s_ctrl);
    golf_audio_shutdown();
    gpu_render_shutdown(&s_rc);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
