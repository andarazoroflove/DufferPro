#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
#include <SDL2/SDL.h>
#endif

static SimSprite s_sprites[SIM_SPR_COUNT];
static uint32_t *s_pal_buf[SIM_SPR_COUNT];
static uint8_t  *s_px_buf[SIM_SPR_COUNT];
static uint8_t  *s_al_buf[SIM_SPR_COUNT];
static bool      s_loaded = false;

static FILE *open_pak(void) {
    FILE *fp = fopen("assets/sprites/sprites_hd.pak", "rb");
    if (fp) return fp;
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
    char *base = SDL_GetBasePath();
    if (base) {
        char p[1024];
        snprintf(p, sizeof(p), "%sassets/sprites/sprites_hd.pak", base);
        fp = fopen(p, "rb");
        if (!fp) {
            snprintf(p, sizeof(p), "%s../Resources/assets/sprites/sprites_hd.pak", base);
            fp = fopen(p, "rb");
        }
        SDL_free(base);
        if (fp) return fp;
    }
#endif
    return fopen("ports/Duffer/assets/sprites/sprites_hd.pak", "rb");
}

bool sim_sprites_load(void) {
    if (s_loaded) return true;
    FILE *fp = open_pak();
    if (!fp) {
        fprintf(stderr, "sim_sprites_load: sprites_hd.pak not found!\n");
        return false;
    }
    char magic[4];
    uint32_t ver = 0, count = 0;
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DSPK", 4) != 0 ||
        fread(&ver, 4, 1, fp) != 1 || fread(&count, 4, 1, fp) != 1 ||
        ver != 2 || count != SIM_SPR_COUNT) {
        fprintf(stderr, "sim_sprites_load: bad header ver=%u count=%u (expected %u)\n", ver, count, (unsigned)SIM_SPR_COUNT);
        fclose(fp);
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        int32_t hdr[4];
        if (fread(hdr, 4, 4, fp) != 4) { fclose(fp); sim_sprites_free(); return false; }
        int32_t w = hdr[0], h = hdr[1], ax = hdr[2], ay = hdr[3];
        size_t n = (size_t)w * (size_t)h;
        s_pal_buf[i] = (uint32_t *)malloc(256 * sizeof(uint32_t));
        s_px_buf[i]  = (uint8_t *)malloc(n);
        s_al_buf[i]  = (uint8_t *)malloc(n);
        if (!s_pal_buf[i] || !s_px_buf[i] || !s_al_buf[i] ||
            fread(s_pal_buf[i], 4, 256, fp) != 256 ||
            fread(s_px_buf[i], 1, n, fp) != n ||
            fread(s_al_buf[i], 1, n, fp) != n) {
            fclose(fp);
            sim_sprites_free();
            return false;
        }
        s_sprites[i].w = w;
        s_sprites[i].h = h;
        s_sprites[i].anchor_x = ax;
        s_sprites[i].anchor_y = ay;
        s_sprites[i].palette = s_pal_buf[i];
        s_sprites[i].pixels  = s_px_buf[i];
        s_sprites[i].alphas  = s_al_buf[i];
    }
    fclose(fp);
    s_loaded = true;
    return true;
}

void sim_sprites_free(void) {
    for (int i = 0; i < SIM_SPR_COUNT; ++i) {
        free(s_pal_buf[i]); s_pal_buf[i] = NULL;
        free(s_px_buf[i]);  s_px_buf[i]  = NULL;
        free(s_al_buf[i]);  s_al_buf[i]  = NULL;
        memset(&s_sprites[i], 0, sizeof(SimSprite));
    }
    s_loaded = false;
}

const SimSprite *sim_get_sprite(SimSpriteId id) {
    if (!s_loaded) sim_sprites_load();
    if (id < 0 || id >= SIM_SPR_COUNT) return &s_sprites[0];
    return &s_sprites[id];
}
