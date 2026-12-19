#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <SDL2/SDL.h>

#include "golf_core.h"
#include "golf_save.h"
#include "gpu_render.h"
#include "links3d_render.h"
#include "golf_audio.h"

/* Zoom presets (smoothly interpolated on GPU in Isometric Overview) */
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

static bool is_in_3d_view(void) {
    return (s_gs.mode == MODE_PLAY &&
            (s_gs.play_cam_mode == PLAY_CAM_LINKS_3D || s_gs.play_cam_mode == PLAY_CAM_SCOUT_3D));
}

static void dispatch_audio_events(void) {
    static int s_last_theme = -1;
    if ((int)s_gs.theme != s_last_theme) {
        s_last_theme = (int)s_gs.theme;
        golf_audio_set_theme(s_last_theme);
    }
    if (s_gs.audio_event != AUDIO_EVT_NONE) {
        GolfSfxType sfx = (GolfSfxType)s_gs.audio_event;
        s_gs.audio_event = AUDIO_EVT_NONE;
        float bx = (float)s_gs.ball.x / (float)FIXED_ONE;
        float by = (float)s_gs.ball.y / (float)FIXED_ONE;
        float vel = (float)s_gs.target_power_pct / 100.0f;
        if (vel < 0.55f) vel = 0.55f; else if (vel > 1.25f) vel = 1.25f;

        if (sfx == SFX_SWING_DRIVER || sfx == SFX_SWING_IRON || sfx == SFX_SWING_WEDGE || sfx == SFX_SWING_PUTTER) {
            golf_audio_play_sfx_spatial(sfx, is_in_3d_view() ? -0.08f : 0.0f, 0.0f, vel);
        } else if (sfx == SFX_BALL_BOUNCE || sfx == SFX_WATER_SPLASH || sfx == SFX_SAND_SPLASH ||
                   sfx == SFX_TREE_HIT || sfx == SFX_ROCK_HIT || sfx == SFX_CUP_SINK) {
            golf_audio_play_world_sfx(sfx, bx, by, 1.0f);
        } else if (sfx == SFX_CARL_EXPLOSION || sfx == SFX_CARL_HOSE || sfx == SFX_SHOTGUN) {
            golf_audio_play_world_sfx(sfx, (float)s_gs.carl.x / (float)FIXED_ONE, (float)s_gs.carl.y / (float)FIXED_ONE, 1.05f);
        } else if (sfx == SFX_BEVERAGE_WHISTLE) {
            golf_audio_play_world_sfx(sfx, (float)s_gs.bev_cart.x / (float)FIXED_ONE, (float)s_gs.bev_cart.y / (float)FIXED_ONE, 1.0f);
        } else if (sfx == SFX_FIST_FIGHT || sfx == SFX_GUMBALL_CRASH) {
            golf_audio_play_world_sfx(sfx, (float)s_gs.caddy_shack_gx + 0.5f, (float)s_gs.caddy_shack_gy + 0.5f, 1.0f);
        } else {
            golf_audio_play_sfx(sfx);
        }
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

static void center_on_shot_corridor(void) {
    int32_t bgx = FROM_FIXED(s_gs.ball.x);
    int32_t bgy = FROM_FIXED(s_gs.ball.y);
    int32_t tgx = FROM_FIXED(s_gs.aim_target_x);
    int32_t tgy = FROM_FIXED(s_gs.aim_target_y);
    int32_t gw = (s_gs.grid_w > 0) ? s_gs.grid_w : 32;
    int32_t gh = (s_gs.grid_h > 0) ? s_gs.grid_h : 64;
    int32_t mgx = (bgx * 3 + tgx * 2) / 5;
    int32_t mgy = (bgy * 3 + tgy * 2) / 5;
    if (mgx < 0) mgx = 0; else if (mgx >= gw) mgx = gw - 1;
    if (mgy < 0) mgy = 0; else if (mgy >= gh) mgy = gh - 1;
    gpu_center_camera_on(&s_rc, mgx, mgy, s_gs.grid[mgx][mgy].elevation);
    s_cam_vx = 0.0f;
    s_cam_vy = 0.0f;
    s_free_cam = true;
}

/* All gameplay modes start in SimGolf Isometric Overview so you can inspect, build & edit,
 * then click PLAY HOLE to place your shot target -> smoothly switches to 3D Behind-The-Golfer View! */
static void start_course(int hole_count, bool sneak_on) {
    golf_audio_stop_intro_music();
    uint32_t seed = SDL_GetTicks() ^ ((uint32_t)rand() * 2654435761u);
    if (sneak_on) {
        golf_start_sneak_on(&s_gs);
        set_zoom_idx(2);
    } else if (hole_count == 0) {
        golf_start_simgolf_career(&s_gs, seed);
        set_zoom_idx(2);
    } else if (hole_count == 9) {
        golf_generate_9hole_course(&s_gs, seed);
        set_zoom_idx(2);
    } else {
        golf_generate_hole_keep_theme(&s_gs, seed);
        set_zoom_idx(2);
    }
    s_rc.zoom = s_zoom_presets[s_zoom_idx];
    s_rc.show_minimap = true;
    golf_set_mode(&s_gs, MODE_PLAY);
    s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
    s_gs.shooting_mode = false;
    s_gs.aim_planted = false;
    s_gs.swing.state = SWING_STATE_READY;
    s_gs.swing.cursor_pos = s_gs.swing.sweetspot_center;
    golf_audio_set_theme((int)s_gs.theme);
    center_on_shot_corridor();
    golf_set_banner(&s_gs, "COURSE OVERVIEW: SCROLL & CLICK 'BUILD' TO EDIT, OR 'PLAY HOLE' TO PLACE SHOT!", 180);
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
        s_rc.show_minimap = true;
        center_on_tee();
        golf_set_banner(&s_gs, "COURSE LOADED!", 120);
        golf_audio_play_sfx(SFX_SWEETSPOT);
    } else {
        golf_set_banner(&s_gs, "NO SAVED COURSE FOUND  (Ctrl+S to save)", 120);
    }
}

static void do_play_action(void) {
    if (s_gs.hole_completed) {
        if (s_gs.hole_count > 1) {
            golf_advance_to_next_hole(&s_gs);
        } else {
            golf_replay_hole(&s_gs);
        }
        s_gs.mode = MODE_PLAY;
        s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
        s_gs.shooting_mode = false;
        s_gs.aim_planted = false;
        center_on_shot_corridor();
        golf_audio_play_sfx(SFX_UI_CLICK);
        return;
    }
    if (s_gs.golfer.state == GOLFER_STATE_WALKING || s_gs.golfer.state == GOLFER_STATE_JUMPING) {
        golf_golfer_arrive_at_ball(&s_gs);
        dispatch_audio_events();
        return;
    }
    if (s_gs.ball.state != BALL_IDLE || s_gs.has_pending_shot || s_gs.post_shot_settle_ticks > 0) return;
    if (!is_in_3d_view()) {
        if (!s_gs.shooting_mode) {
            golf_enter_overview_place_shot(&s_gs);
            center_on_shot_corridor();
        } else {
            golf_enter_links_3d_play(&s_gs);
            s_free_cam = false;
        }
        golf_audio_play_sfx(SFX_UI_CLICK);
        dispatch_audio_events();
        return;
    }
    s_free_cam = false;
    s_gs.shooting_mode = true;
    golf_swing_click(&s_gs);
    dispatch_audio_events();
}

static bool is_instant_action_tool(BuildTool bt) {
    return (bt == TOOL_HIRE_GREENSKEEPER || bt == TOOL_HIRE_MARSHAL ||
            bt == TOOL_HIRE_BEV_CART     || bt == TOOL_AUTO_NEXT_HOLE);
}

static bool handle_overview_hud_click(int mx, int my) {
    int W = s_rc.width, H = s_rc.height;
    int ry = 10, rw_p = 258, rx_p = W - rw_p - 12;

    /* Top-right Sid Meier's SimGolf Tycoon Panel */
    if (mx >= rx_p && mx <= rx_p + rw_p && my >= ry && my <= ry + 146) {
        if (my >= ry + 10 && my <= ry + 34) {
            if (mx >= rx_p + 126 && mx <= rx_p + 154) { golf_adjust_green_fee(&s_gs, -5); dispatch_audio_events(); return true; }
            if (mx >= rx_p + 220 && mx <= rx_p + 250) { golf_adjust_green_fee(&s_gs,  5); dispatch_audio_events(); return true; }
        }
        if (my >= ry + 82 && my <= ry + 108) {
            if (mx >= rx_p + 98  && mx <= rx_p + 132) { golf_upgrade_skill(&s_gs, 0); dispatch_audio_events(); return true; }
            if (mx >= rx_p + 136 && mx <= rx_p + 170) { golf_upgrade_skill(&s_gs, 1); dispatch_audio_events(); return true; }
            if (mx >= rx_p + 174 && mx <= rx_p + 208) { golf_upgrade_skill(&s_gs, 2); dispatch_audio_events(); return true; }
            if (mx >= rx_p + 212 && mx <= rx_p + 248) { golf_upgrade_skill(&s_gs, 3); dispatch_audio_events(); return true; }
        }
        if (my >= ry + 112 && my <= ry + 140) {
            if (mx >= rx_p + 10  && mx <= rx_p + 64)  { do_save_course(); return true; }
            if (mx >= rx_p + 68  && mx <= rx_p + 130) {
                golf_set_mode(&s_gs, (s_gs.mode == MODE_BUILD) ? MODE_PLAY : MODE_BUILD);
                s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
                golf_audio_play_sfx(SFX_UI_CLICK);
                return true;
            }
            if (mx >= rx_p + 134 && mx <= rx_p + 198) {
                if (!s_gs.shooting_mode) {
                    golf_enter_overview_place_shot(&s_gs);
                    center_on_shot_corridor();
                } else {
                    golf_enter_links_3d_play(&s_gs);
                }
                golf_audio_play_sfx(SFX_UI_CLICK);
                dispatch_audio_events();
                return true;
            }
            if (mx >= rx_p + 202 && mx <= rx_p + 250) {
                s_gs.setup_hole_count = s_gs.is_career_mode ? 0 : ((s_gs.hole_count > 1) ? 9 : 1);
                s_gs.mode = MODE_SETUP;
                golf_audio_play_sfx(SFX_UI_CLICK);
                return true;
            }
        }
        return true;
    }

    /* Minimap click jumps camera instantly */
    int32_t mgx = 0, mgy = 0;
    if (gpu_minimap_hit_test(&s_rc, &s_gs, mx, my, &mgx, &mgy)) {
        gpu_center_camera_on(&s_rc, mgx, mgy, s_gs.grid[mgx][mgy].elevation);
        s_cam_vx = 0.0f; s_cam_vy = 0.0f;
        s_free_cam = true;
        return true;
    }

    int dock_h = 106, dock_y = H - dock_h;

    /* Category tabs & PLAY 3D button sitting right above Build Dock */
    if (s_gs.mode == MODE_BUILD && my >= dock_y - 36 && my <= dock_y - 2) {
        int cat = gpu_build_cat_at_screen(&s_rc, mx, my);
        if (cat >= 0) {
            golf_set_build_category(&s_gs, (BuildCategory)cat);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (mx >= W - 234 && mx <= W - 20) {
            golf_enter_overview_place_shot(&s_gs);
            center_on_shot_corridor();
            golf_audio_play_sfx(SFX_UI_CLICK);
            dispatch_audio_events();
            return true;
        }
    }

    if (my < dock_y - 4) {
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
        if (mx >= 20 && mx <= 68)   { golf_set_mode(&s_gs, (s_gs.mode == MODE_BUILD) ? MODE_PLAY : MODE_BUILD); s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 72 && mx <= 122)  { s_rc.show_leaderboard = !s_rc.show_leaderboard; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 126 && mx <= 174) { s_rc.show_minimap = !s_rc.show_minimap; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 178 && mx <= 226) { golf_audio_toggle_lounge_music(); s_rc.lounge_music_on = golf_audio_is_lounge_music_on(); return true; }
    }
    if (my >= dock_y + 52 && my <= dock_y + 82) {
        if (mx >= 20 && mx <= 60)   { s_gs.sim_speed = 0; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 64 && mx <= 104)  { s_gs.sim_speed = 1; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 108 && mx <= 148) { s_gs.sim_speed = 2; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 152 && mx <= 186) { set_zoom_idx(s_zoom_idx - 1); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        if (mx >= 190 && mx <= 226) { set_zoom_idx(s_zoom_idx + 1); golf_audio_play_sfx(SFX_UI_CLICK); return true; }
    }

    if (s_gs.mode == MODE_BUILD) {
        int32_t bt = gpu_build_tool_at_screen(&s_rc, &s_gs, mx, my);
        if (bt >= 0) {
            if (is_instant_action_tool((BuildTool)bt)) {
                golf_set_tool(&s_gs, (BuildTool)bt);
                golf_build_apply_tool(&s_gs, s_gs.tee_gx, s_gs.tee_gy);
                dispatch_audio_events();
            } else {
                golf_set_tool(&s_gs, (BuildTool)bt);
                golf_audio_play_sfx(SFX_UI_CLICK);
            }
            return true;
        }
        if (mx >= W - 234 && mx <= W - 88 && my >= dock_y + 10 && my <= dock_y + 40) {
            s_gs.harmonious_build = !s_gs.harmonious_build;
            golf_set_banner(&s_gs, s_gs.harmonious_build ? "HARMONIOUS MIX: ON (32-variant groves!)" : "HARMONIOUS MIX: OFF", 90);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (mx >= W - 84 && mx <= W - 20 && my >= dock_y + 10 && my <= dock_y + 40) {
            golf_rotate_build_dir(&s_gs);
            golf_audio_play_sfx(SFX_UI_CLICK);
            return true;
        }
        if (my >= dock_y + 50 && my <= dock_y + 78) {
            if (mx >= W - 234 && mx <= W - 166) { s_gs.brush_size = 1; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
            if (mx >= W - 161 && mx <= W - 93)  { s_gs.brush_size = 2; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
            if (mx >= W - 88  && mx <= W - 20)  { s_gs.brush_size = 3; golf_audio_play_sfx(SFX_UI_CLICK); return true; }
        }
    } else if (!s_gs.shooting_mode && s_gs.ball.state == BALL_IDLE) {
        int n_vis_h = (s_gs.hole_count > 1) ? s_gs.hole_count : 1;
        if (my >= dock_y + 50 && my <= dock_y + 82) {
            for (int h = 0; h < n_vis_h; ++h) {
                int bx = 248 + h * 46;
                if (mx >= bx && mx <= bx + 42) {
                    if (s_gs.hole_count > 1) golf_select_hole(&s_gs, h);
                    center_on_shot_corridor();
                    golf_audio_play_sfx(SFX_UI_CLICK);
                    return true;
                }
            }
            int next_bx = 256 + n_vis_h * 46;
            if (mx >= next_bx && mx <= next_bx + 126) {
                golf_set_mode(&s_gs, MODE_BUILD);
                s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
                golf_audio_play_sfx(SFX_UI_CLICK);
                return true;
            }
            if (s_gs.is_career_mode && s_gs.hole_count < MAX_HOLES) {
                int nbx = next_bx + 134;
                if (mx >= nbx && mx <= nbx + 148) {
                    golf_auto_route_next_hole(&s_gs);
                    dispatch_audio_events();
                    return true;
                }
            }
        }
        if (mx >= W - 262 && mx <= W - 22 && my >= dock_y + 18 && my <= dock_y + 78) {
            if (s_gs.hole_completed) {
                do_play_action();
            } else {
                golf_enter_overview_place_shot(&s_gs);
                center_on_shot_corridor();
                golf_audio_play_sfx(SFX_UI_CLICK);
            }
            return true;
        }
    } else {
        if (mx >= W - 278 && mx <= W - 116 && my >= dock_y + 18 && my <= dock_y + 78) {
            golf_enter_links_3d_play(&s_gs);
            golf_audio_play_sfx(SFX_UI_CLICK);
            dispatch_audio_events();
            return true;
        }
        if (mx >= W - 108 && mx <= W - 20 && my >= dock_y + 18 && my <= dock_y + 78) {
            s_gs.shooting_mode = false; s_gs.aim_planted = false; s_gs.overview_shot_plant_timer = 0;
            s_gs.swing.state = SWING_STATE_READY;
            s_free_cam = true; golf_audio_play_sfx(SFX_UI_CLICK); return true;
        }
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
    {
        const char *glu = SDL_getenv("DUFFER_GL_ULTRA");
        if (!(glu && glu[0] == '0') && !SDL_getenv("SDL_RENDER_DRIVER")) {
#if defined(_WIN32) || defined(__APPLE__)
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
#else
            SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
#endif
        }
    }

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
    if (!renderer) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "");
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    }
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
                    if (is_in_3d_view()) {
                        golf_set_target_power_pct(&s_gs, s_gs.target_power_pct + ((ev.wheel.y > 0) ? 3 : -3));
                    } else if (s_gs.mode == MODE_PLAY || s_gs.mode == MODE_BUILD) {
                        set_zoom_idx(s_zoom_idx + ((ev.wheel.y > 0) ? 1 : -1));
                    }
                    break;
                case SDL_CONTROLLERAXISMOTION:
                    if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) s_lx = ev.caxis.value;
                    else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) s_ly = ev.caxis.value;
                    break;
                case SDL_CONTROLLERBUTTONDOWN:
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) { running = false; break; }
                    if (s_gs.mode == MODE_SPLASH) { start_course(9, false); break; }
                    if (s_gs.mode == MODE_SETUP)  { start_course(s_gs.setup_hole_count, false); break; }
                    if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_A) do_play_action();
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
                        if (is_in_3d_view()) { golf_enter_overview_place_shot(&s_gs); center_on_shot_corridor(); golf_audio_play_sfx(SFX_UI_CLICK); }
                        else { s_gs.shooting_mode = false; s_gs.aim_planted = false; s_free_cam = true; }
                    } else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_Y) {
                        if (is_in_3d_view()) { golf_exit_to_overview_place_tee(&s_gs); center_on_tee(); dispatch_audio_events(); }
                        else { golf_enter_overview_place_shot(&s_gs); center_on_shot_corridor(); golf_audio_play_sfx(SFX_UI_CLICK); }
                    } else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER)  golf_change_club(&s_gs, 1);
                    else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) golf_change_club(&s_gs, -1);
                    break;
                case SDL_KEYDOWN: {
                    SDL_Keycode sym = ev.key.keysym.sym;
                    Uint16 mod = ev.key.keysym.mod;
                    if (sym == SDLK_ESCAPE) { running = false; break; }
                    if (!s_is_handheld && (sym == SDLK_F11 || ((sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && (mod & KMOD_ALT)))) {
                        toggle_fullscreen(window);
                        break;
                    }
                    if ((mod & KMOD_CTRL) && sym == SDLK_s) { do_save_course(); break; }
                    if ((mod & KMOD_CTRL) && sym == SDLK_l) { do_load_course(); break; }

                    if (s_gs.mode == MODE_SPLASH) {
                        if (sym == SDLK_c) { s_gs.setup_hole_count = 0; s_gs.mode = MODE_SETUP; }
                        else if (sym == SDLK_9 || sym == SDLK_RETURN || sym == SDLK_SPACE) { s_gs.setup_hole_count = 9; s_gs.mode = MODE_SETUP; }
                        else if (sym == SDLK_1) { s_gs.setup_hole_count = 1; s_gs.mode = MODE_SETUP; }
                        else if (sym == SDLK_s) start_course(1, true);
                        break;
                    }
                    if (s_gs.mode == MODE_SETUP) {
                        if (sym == SDLK_RETURN || sym == SDLK_SPACE) start_course(s_gs.setup_hole_count, false);
                        else if (sym == SDLK_c || sym == SDLK_0) s_gs.setup_hole_count = 0;
                        else if (sym == SDLK_1) s_gs.setup_hole_count = 1;
                        else if (sym == SDLK_9) s_gs.setup_hole_count = 9;
                        else if (sym == SDLK_LEFT) golf_set_theme(&s_gs, (CourseTheme)((s_gs.theme + THEME_COUNT - 1) % THEME_COUNT));
                        else if (sym == SDLK_RIGHT) golf_set_theme(&s_gs, (CourseTheme)((s_gs.theme + 1) % THEME_COUNT));
                        break;
                    }
                    if (is_in_3d_view()) {
                        bool is_putt_3d = (s_gs.current_club == CLUB_PT || s_gs.ball.current_surf == SURF_GREEN);
                        switch (sym) {
                            case SDLK_TAB: case SDLK_o: case SDLK_m:
                                golf_enter_overview_place_shot(&s_gs);
                                center_on_shot_corridor();
                                golf_audio_play_sfx(SFX_UI_CLICK);
                                break;
                            case SDLK_v: case SDLK_b: case SDLK_t:
                                golf_exit_to_overview_place_tee(&s_gs);
                                center_on_tee();
                                dispatch_audio_events();
                                break;
                            case SDLK_p:
                                links3d_toggle_pin_cam();
                                golf_audio_play_sfx(SFX_UI_CLICK);
                                break;
                            case SDLK_c:
                                if (is_putt_3d) s_gs.putt_reverse_cam = !s_gs.putt_reverse_cam;
                                else s_gs.play_cam_mode = (s_gs.play_cam_mode == PLAY_CAM_SCOUT_3D) ? PLAY_CAM_LINKS_3D : PLAY_CAM_SCOUT_3D;
                                golf_audio_play_sfx(SFX_UI_CLICK);
                                break;
                            case SDLK_SPACE: case SDLK_RETURN:
                                if (!ev.key.repeat) do_play_action();
                                break;
                            case SDLK_q: golf_change_club(&s_gs, 1);  golf_audio_play_sfx(SFX_UI_CLICK); break;
                            case SDLK_e: golf_change_club(&s_gs, -1); golf_audio_play_sfx(SFX_UI_CLICK); break;
                            case SDLK_z: golf_set_shot_spin(&s_gs, s_gs.shot_spin - 1); golf_audio_play_sfx(SFX_UI_CLICK); break;
                            case SDLK_x: golf_set_shot_spin(&s_gs, s_gs.shot_spin + 1); golf_audio_play_sfx(SFX_UI_CLICK); break;
                            case SDLK_w: case SDLK_UP:   golf_set_target_power_pct(&s_gs, s_gs.target_power_pct + (is_putt_3d ? 2 : 3)); break;
                            case SDLK_s: case SDLK_DOWN: golf_set_target_power_pct(&s_gs, s_gs.target_power_pct - (is_putt_3d ? 2 : 3)); break;
                            case SDLK_a: case SDLK_LEFT:  golf_nudge_aim_fine(&s_gs, -1, (mod & KMOD_SHIFT) != 0); break;
                            case SDLK_d: case SDLK_RIGHT: golf_nudge_aim_fine(&s_gs,  1, (mod & KMOD_SHIFT) != 0); break;
                            case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5:
                                golf_set_shot_shape(&s_gs, (ShotShape)(sym - SDLK_1));
                                golf_audio_play_sfx(SFX_UI_CLICK);
                                break;
                            default: break;
                        }
                        break;
                    }
                    switch (sym) {
                        case SDLK_TAB: case SDLK_b:
                            golf_set_mode(&s_gs, (s_gs.mode == MODE_PLAY) ? MODE_BUILD : MODE_PLAY);
                            s_gs.play_cam_mode = PLAY_CAM_OVERVIEW_ISO;
                            golf_audio_play_sfx(SFX_UI_CLICK);
                            break;
                        case SDLK_p:
                            golf_enter_overview_place_shot(&s_gs);
                            center_on_shot_corridor();
                            golf_audio_play_sfx(SFX_UI_CLICK);
                            break;
                        case SDLK_v:
                            golf_enter_links_3d_play(&s_gs);
                            dispatch_audio_events();
                            break;
                        case SDLK_SPACE: if (!ev.key.repeat) do_play_action(); break;
                        case SDLK_q: golf_change_club(&s_gs, 1); break;
                        case SDLK_e: golf_change_club(&s_gs, -1); break;
                        case SDLK_MINUS: set_zoom_idx(s_zoom_idx - 1); break;
                        case SDLK_EQUALS: set_zoom_idx(s_zoom_idx + 1); break;
                        case SDLK_r:
                            if (s_gs.mode == MODE_BUILD) {
                                golf_rotate_build_dir(&s_gs);
                                golf_audio_play_sfx(SFX_UI_CLICK);
                            }
                            break;
                        case SDLK_h: case SDLK_HOME: center_on_tee(); break;
                        case SDLK_m: s_rc.show_minimap = !s_rc.show_minimap; break;
                        case SDLK_l: s_rc.show_leaderboard = !s_rc.show_leaderboard; break;
                        case SDLK_n: golf_audio_toggle_lounge_music(); s_rc.lounge_music_on = golf_audio_is_lounge_music_on(); break;
                        case SDLK_k: if (s_gs.has_caddy_shack) { golf_click_caddy_shack(&s_gs); dispatch_audio_events(); } break;
                        case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5:
                        case SDLK_6: case SDLK_7: case SDLK_8: case SDLK_9:
                            if (s_gs.mode == MODE_BUILD && sym <= SDLK_5) {
                                golf_set_build_category(&s_gs, (BuildCategory)(sym - SDLK_1));
                            } else if (s_gs.hole_count > 1 && (int)(sym - SDLK_1) < s_gs.hole_count) {
                                golf_select_hole(&s_gs, (int)(sym - SDLK_1));
                                center_on_tee();
                            }
                            break;
                        default: break;
                    }
                    break;
                }
                case SDL_MOUSEMOTION: {
                    s_mouse_moved = true;
                    s_rc.mouse_sx = ev.motion.x;
                    s_rc.mouse_sy = ev.motion.y;
                    if (is_in_3d_view()) {
                        if (s_lbutton_down) {
                            links3d_handle_click(&s_rc, &s_gs, ev.motion.x, ev.motion.y, true, NULL);
                        }
                        if (s_rbutton_down && abs(ev.motion.x - s_prev_mx) > 0) {
                            golf_nudge_aim_fine(&s_gs, (ev.motion.x > s_prev_mx) ? 1 : -1, true);
                        }
                        s_prev_mx = ev.motion.x;
                        s_prev_my = ev.motion.y;
                        break;
                    }
                    if (s_rbutton_down) {
                        s_rc.camera_x += (float)(ev.motion.x - s_prev_mx);
                        s_rc.camera_y += (float)(ev.motion.y - s_prev_my);
                        s_free_cam = true;
                    }
                    s_prev_mx = ev.motion.x;
                    s_prev_my = ev.motion.y;
                    s_rc.mouse_valid = gpu_screen_to_grid(&s_rc, &s_gs, ev.motion.x, ev.motion.y, &s_rc.mouse_gx, &s_rc.mouse_gy);
                    if (s_lbutton_down && s_gs.mode == MODE_BUILD && !is_instant_action_tool(s_gs.current_tool) &&
                        s_rc.mouse_valid && ev.motion.y < s_rc.height - 144) {
                        golf_build_apply_tool(&s_gs, s_rc.mouse_gx, s_rc.mouse_gy);
                        dispatch_audio_events();
                    }
                    break;
                }
                case SDL_MOUSEBUTTONDOWN: {
                    s_mouse_moved = true;
                    int mx = ev.button.x, my = ev.button.y;
                    if (s_gs.mode == MODE_SPLASH) {
                        int cw = 236, ch = 72, gap = 18, sx = s_rc.width / 2 - (cw * 4 + gap * 3) / 2, sy = s_rc.height - 152;
                        for (int i = 0; i < 4; ++i) {
                            int bx = sx + i * (cw + gap);
                            if (mx >= bx && mx <= bx + cw && my >= sy && my <= sy + ch) {
                                if (i == 0)      { s_gs.setup_hole_count = 0; s_gs.mode = MODE_SETUP; }
                                else if (i == 1) { s_gs.setup_hole_count = 9; s_gs.mode = MODE_SETUP; }
                                else if (i == 2) { s_gs.setup_hole_count = 1; s_gs.mode = MODE_SETUP; }
                                else             { start_course(1, true); }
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
                            if (mx >= px + 230 && mx <= px + 444)      s_gs.setup_hole_count = 0;
                            else if (mx >= px + 454 && mx <= px + 638) s_gs.setup_hole_count = 1;
                            else if (mx >= px + 648 && mx <= px + 884) s_gs.setup_hole_count = 9;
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
                                start_course(s_gs.setup_hole_count, false);
                            }
                        }
                        golf_audio_play_sfx(SFX_UI_CLICK);
                        break;
                    }

                    if (ev.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = true; s_rmb_x = mx; s_rmb_y = my; s_prev_mx = mx; s_prev_my = my;
                    } else if (ev.button.button == SDL_BUTTON_LEFT) {
                        s_lbutton_down = true;
                        if (is_in_3d_view()) {
                            bool switched_iso = false;
                            links3d_handle_click(&s_rc, &s_gs, mx, my, false, &switched_iso);
                            if (switched_iso) {
                                if (s_gs.mode == MODE_BUILD) center_on_tee();
                                else center_on_shot_corridor();
                            }
                            dispatch_audio_events();
                            break;
                        }
                        if (!handle_overview_hud_click(mx, my)) {
                            if (s_gs.mode == MODE_BUILD) {
                                int32_t gx = 0, gy = 0;
                                if (gpu_screen_to_grid(&s_rc, &s_gs, mx, my, &gx, &gy)) {
                                    golf_build_apply_tool(&s_gs, gx, gy);
                                    dispatch_audio_events();
                                }
                            } else {
                                int32_t cgx = 0, cgy = 0;
                                if (!s_gs.shooting_mode && s_gs.has_caddy_shack &&
                                    gpu_screen_to_grid(&s_rc, &s_gs, mx, my, &cgx, &cgy) &&
                                    abs(cgx - s_gs.caddy_shack_gx) <= 2 && abs(cgy - s_gs.caddy_shack_gy) <= 2) {
                                    golf_click_caddy_shack(&s_gs);
                                    dispatch_audio_events();
                                } else if (s_gs.shooting_mode && s_gs.ball.state == BALL_IDLE && s_gs.swing.state == SWING_STATE_READY) {
                                    /* In Overhead Shot-Placement Mode: clicking the map plants your shot & enters 3D Golfer View! */
                                    fixed fx = 0, fy = 0;
                                    if (gpu_screen_to_world_fixed(&s_rc, &s_gs, mx, my, &fx, &fy)) {
                                        if (s_gs.has_pin) {
                                            fixed pfx = TO_FIXED(s_gs.pin_gx) + FIXED_HALF;
                                            fixed pfy = TO_FIXED(s_gs.pin_gy) + FIXED_HALF;
                                            if (FABS(fx - pfx) < (FIXED_ONE * 4 / 5) && FABS(fy - pfy) < (FIXED_ONE * 4 / 5)) {
                                                fx = pfx; fy = pfy;
                                            }
                                        }
                                        golf_plant_overview_shot_and_enter_3d(&s_gs, fx, fy);
                                        s_free_cam = false;
                                        dispatch_audio_events();
                                    }
                                } else if (!s_gs.shooting_mode && s_gs.ball.state == BALL_IDLE &&
                                           gpu_screen_to_grid(&s_rc, &s_gs, mx, my, &cgx, &cgy) &&
                                           (s_gs.grid[cgx][cgy].surface == SURF_FAIRWAY || s_gs.grid[cgx][cgy].surface == SURF_GREEN)) {
                                    /* Convenience: clicking a fairway/green in Overview opens Shot-Placement Mode! */
                                    golf_enter_overview_place_shot(&s_gs);
                                    golf_audio_play_sfx(SFX_UI_CLICK);
                                }
                            }
                        }
                    }
                    break;
                }
                case SDL_MOUSEBUTTONUP:
                    if (ev.button.button == SDL_BUTTON_RIGHT) {
                        s_rbutton_down = false;
                        if (abs(ev.button.x - s_rmb_x) < 5 && abs(ev.button.y - s_rmb_y) < 5) {
                            if (is_in_3d_view() && s_gs.ball.state == BALL_IDLE && !s_gs.has_pending_shot) {
                                /* Quick right-click in 3D view pops back to Overhead Shot-Placement! */
                                golf_enter_overview_place_shot(&s_gs);
                                center_on_shot_corridor();
                                golf_audio_play_sfx(SFX_UI_CLICK);
                            } else if (!is_in_3d_view() && s_gs.mode == MODE_PLAY && s_gs.shooting_mode) {
                                s_gs.shooting_mode = false;
                                s_gs.aim_planted = false;
                                s_gs.overview_shot_plant_timer = 0;
                                s_free_cam = true;
                            }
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

        if (!is_in_3d_view() && fabsf(s_rc.zoom - s_zoom_target) > 0.001f) {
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
            if (is_in_3d_view()) {
                float ang = ((float)s_gs.aim_angle / 256.0f) * 2.0f * 3.14159265f;
                float fx = cosf(ang), fy = sinf(ang);
                golf_audio_set_listener((float)ear_x / (float)FIXED_ONE, (float)ear_y / (float)FIXED_ONE, -fy, fx, 0.95f);
            } else {
                fixed cfx = ear_x, cfy = ear_y;
                gpu_screen_to_world_fixed(&s_rc, &s_gs, s_rc.width / 2, s_rc.height / 2, &cfx, &cfy);
                /* Isometric screen right (+sx) corresponds to (+X - Y) direction in grid space! */
                golf_audio_set_listener((float)cfx / (float)FIXED_ONE, (float)cfy / (float)FIXED_ONE, 0.7071f, -0.7071f, s_rc.zoom);
            }
            golf_audio_set_3d_focus(is_in_3d_view());
            golf_audio_set_festival_proximity(golf_get_festival_proximity(&s_gs, ear_x, ear_y));
            golf_audio_update_ambient_pro(s_gs.wind.speed,
                                          golf_get_water_proximity(&s_gs, ear_x, ear_y),
                                          golf_get_clubhouse_proximity(&s_gs, ear_x, ear_y));

            if (is_in_3d_view()) {
                /* Analog stick aim & power adjustment in 3D Links/PGA View */
                static float s_stick_acc = 0.0f;
                s_stick_acc += dt;
                if (s_stick_acc >= 0.05f) {
                    s_stick_acc = 0.0f;
                    if (abs(s_lx) > 9000) golf_nudge_aim_fine(&s_gs, (s_lx > 0) ? 1 : -1, false);
                    if (abs(s_ly) > 9000) golf_set_target_power_pct(&s_gs, s_gs.target_power_pct + ((s_ly < 0) ? 2 : -2));
                }
            } else {
                /* Velvety slow SimGolf edge scrolling + WASD + analog pan in Isometric Overview */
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
