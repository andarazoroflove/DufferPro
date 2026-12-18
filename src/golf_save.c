#include "golf_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#define MKDIR_DIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define MKDIR_DIR(p) mkdir(p, 0755)
#endif

static void ensure_parent_dir(const char *path) {
    char buf[512];
    strncpy(buf, path, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    for (char *p = buf; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            char c = *p;
            *p = '\0';
            if (buf[0]) MKDIR_DIR(buf);
            *p = c;
        }
    }
}

typedef struct {
    char magic[4];      /* "DUF9" */
    uint32_t version;   /* 2 */
    int32_t grid_w;
    int32_t grid_h;
    int32_t theme;
    int32_t hole_count;
    int32_t current_hole;
    int32_t total_strokes;
    int32_t total_par;
    int32_t tee_gx, tee_gy;
    int32_t pin_gx, pin_gy;
    int32_t clubhouse_gx, clubhouse_gy;
    int32_t has_clubhouse;
    int32_t caddy_shack_gx, caddy_shack_gy;
    int32_t has_caddy_shack;
    int32_t festival_gx, festival_gy;
    int32_t has_festival;
    int32_t club_funds;
    int32_t tournament_purse;
    int32_t tree_scale, bush_scale, rock_scale, water_scale;
    uint32_t current_seed;
    int32_t is_sneak_on;
    int32_t harmonious_build;
    int32_t strokes;
    int32_t par;
    int32_t hole_yards;
    int32_t hole_completed;
    int32_t course_completed;
    HoleInfo holes[MAX_HOLES];
} SaveHeaderV2;

typedef struct {
    uint32_t magic; /* 0x53475459 "SGTY" */
    int32_t green_fee;
    int32_t is_career_mode;
    int32_t skill_power;
    int32_t skill_accuracy;
    int32_t skill_imagination;
    int32_t skill_putting;
    int32_t skill_points;
    int32_t tournaments_won;
} SaveTycoonExt;

bool golf_save_exists(const char *path) {
    if (!path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    char m[4];
    bool ok = (fread(m, 1, 4, fp) == 4 && memcmp(m, "DUF9", 4) == 0);
    fclose(fp);
    return ok;
}

bool golf_save_course(const GolfState *gs, const char *path) {
    if (!gs || !path || !path[0]) return false;
    ensure_parent_dir(path);
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;

    SaveHeaderV2 hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, "DUF9", 4);
    hdr.version = 2;
    hdr.grid_w = gs->grid_w > 0 ? gs->grid_w : MAX_GRID_W;
    hdr.grid_h = gs->grid_h > 0 ? gs->grid_h : MAX_GRID_H;
    hdr.theme = (int32_t)gs->theme;
    hdr.hole_count = gs->hole_count > 0 ? gs->hole_count : 1;
    hdr.current_hole = gs->current_hole;
    hdr.total_strokes = gs->total_strokes;
    hdr.total_par = gs->total_par;
    hdr.tee_gx = gs->tee_gx;
    hdr.tee_gy = gs->tee_gy;
    hdr.pin_gx = gs->pin_gx;
    hdr.pin_gy = gs->pin_gy;
    hdr.clubhouse_gx = gs->clubhouse_gx;
    hdr.clubhouse_gy = gs->clubhouse_gy;
    hdr.has_clubhouse = gs->has_clubhouse ? 1 : 0;
    hdr.caddy_shack_gx = gs->caddy_shack_gx;
    hdr.caddy_shack_gy = gs->caddy_shack_gy;
    hdr.has_caddy_shack = gs->has_caddy_shack ? 1 : 0;
    hdr.festival_gx = gs->festival_gx;
    hdr.festival_gy = gs->festival_gy;
    hdr.has_festival = gs->has_festival ? 1 : 0;
    hdr.club_funds = gs->club_funds;
    hdr.tournament_purse = gs->tournament_purse;
    hdr.tree_scale = gs->tree_scale;
    hdr.bush_scale = gs->bush_scale;
    hdr.rock_scale = gs->rock_scale;
    hdr.water_scale = gs->water_scale;
    hdr.current_seed = gs->current_seed;
    hdr.is_sneak_on = gs->is_sneak_on ? 1 : 0;
    hdr.harmonious_build = gs->harmonious_build ? 1 : 0;
    hdr.strokes = gs->strokes;
    hdr.par = gs->par;
    hdr.hole_yards = gs->hole_yards;
    hdr.hole_completed = gs->hole_completed ? 1 : 0;
    hdr.course_completed = gs->course_completed ? 1 : 0;
    memcpy(hdr.holes, gs->holes, sizeof(hdr.holes));

    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1) {
        fclose(fp);
        return false;
    }
    for (int32_t x = 0; x < hdr.grid_w; ++x) {
        if (fwrite(gs->grid[x], sizeof(GolfTile), (size_t)hdr.grid_h, fp) != (size_t)hdr.grid_h) {
            fclose(fp);
            return false;
        }
    }
#if !defined(GBA_BUILD)
    SaveTycoonExt ext;
    memset(&ext, 0, sizeof(ext));
    ext.magic = 0x53475459u;
    ext.green_fee = gs->green_fee;
    ext.is_career_mode = gs->is_career_mode ? 1 : 0;
    ext.skill_power = gs->skill_power;
    ext.skill_accuracy = gs->skill_accuracy;
    ext.skill_imagination = gs->skill_imagination;
    ext.skill_putting = gs->skill_putting;
    ext.skill_points = gs->skill_points;
    ext.tournaments_won = gs->tournaments_won;
    fwrite(&ext, sizeof(ext), 1, fp);
#endif
    fclose(fp);
    return true;
}

bool golf_load_course(GolfState *gs, const char *path) {
    if (!gs || !path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    SaveHeaderV2 hdr;
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1 ||
        memcmp(hdr.magic, "DUF9", 4) != 0 ||
        hdr.version != 2 ||
        hdr.grid_w < 16 || hdr.grid_w > MAX_GRID_W ||
        hdr.grid_h < 16 || hdr.grid_h > MAX_GRID_H ||
        hdr.hole_count < 1 || hdr.hole_count > MAX_HOLES) {
        fclose(fp);
        return false;
    }

    golf_init(gs);
    gs->grid_w = hdr.grid_w;
    gs->grid_h = hdr.grid_h;
    gs->theme = (CourseTheme)(hdr.theme >= 0 && hdr.theme < THEME_COUNT ? hdr.theme : 0);
    gs->hole_count = hdr.hole_count;
    gs->setup_hole_count = hdr.hole_count;
    gs->current_hole = (hdr.current_hole >= 0 && hdr.current_hole < hdr.hole_count) ? hdr.current_hole : 0;
    gs->total_strokes = hdr.total_strokes;
    gs->total_par = hdr.total_par;
    gs->tee_gx = hdr.tee_gx;
    gs->tee_gy = hdr.tee_gy;
    gs->has_tee = true;
    gs->pin_gx = hdr.pin_gx;
    gs->pin_gy = hdr.pin_gy;
    gs->has_pin = true;
    gs->clubhouse_gx = hdr.clubhouse_gx;
    gs->clubhouse_gy = hdr.clubhouse_gy;
    gs->has_clubhouse = hdr.has_clubhouse != 0;
    gs->caddy_shack_gx = hdr.caddy_shack_gx;
    gs->caddy_shack_gy = hdr.caddy_shack_gy;
    gs->has_caddy_shack = hdr.has_caddy_shack != 0;
    gs->festival_gx = hdr.festival_gx;
    gs->festival_gy = hdr.festival_gy;
    gs->has_festival = hdr.has_festival != 0;
    gs->club_funds = hdr.club_funds;
    gs->tournament_purse = hdr.tournament_purse;
    gs->tree_scale = hdr.tree_scale;
    gs->bush_scale = hdr.bush_scale;
    gs->rock_scale = hdr.rock_scale;
    gs->water_scale = hdr.water_scale;
    gs->current_seed = hdr.current_seed;
    gs->is_sneak_on = hdr.is_sneak_on != 0;
    gs->harmonious_build = hdr.harmonious_build != 0;
    gs->strokes = hdr.strokes;
    gs->par = hdr.par;
    gs->hole_yards = hdr.hole_yards;
    gs->hole_completed = hdr.hole_completed != 0;
    gs->course_completed = hdr.course_completed != 0;
    memcpy(gs->holes, hdr.holes, sizeof(gs->holes));

    for (int32_t x = 0; x < hdr.grid_w; ++x) {
        if (fread(gs->grid[x], sizeof(GolfTile), (size_t)hdr.grid_h, fp) != (size_t)hdr.grid_h) {
            fclose(fp);
            return false;
        }
        for (int32_t y = 0; y < hdr.grid_h; ++y) {
            gs->locked_elevation[x][y] = gs->grid[x][y].elevation;
        }
    }
#if !defined(GBA_BUILD)
    SaveTycoonExt ext;
    if (fread(&ext, sizeof(ext), 1, fp) == 1 && ext.magic == 0x53475459u) {
        gs->green_fee = ext.green_fee;
        gs->is_career_mode = ext.is_career_mode != 0;
        gs->skill_power = ext.skill_power;
        gs->skill_accuracy = ext.skill_accuracy;
        gs->skill_imagination = ext.skill_imagination;
        gs->skill_putting = ext.skill_putting;
        gs->skill_points = ext.skill_points;
        gs->tournaments_won = ext.tournaments_won;
    }
#endif
    fclose(fp);

    golf_update_autotile_masks(gs);
    golf_recalc_course_rating(gs);
    golf_mark_all_chunks_dirty(gs);
    golf_reset_ball_to_tee(gs);
    gs->mode = MODE_PLAY;
    gs->shooting_mode = false;
    gs->aim_planted = false;
    return true;
}
