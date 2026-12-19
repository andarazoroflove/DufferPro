#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
#include <SDL2/SDL.h>
#endif

typedef struct {
    int32_t w, h, ax, ay;
    uint32_t px_rle_len;
    uint32_t al_rle_len;
    uint32_t *pal;
    uint8_t  *px_rle;
    uint8_t  *al_rle;
    uint8_t  *px_dec;
    uint8_t  *al_dec;
} PackedEntry;

static PackedEntry s_entries[SIM_SPR_TOTAL_SLOTS];
static SimSprite   s_sprites[SIM_SPR_TOTAL_SLOTS];
static bool        s_loaded = false;

static void rle_decode(const uint8_t *src, uint32_t src_len, uint8_t *dst, size_t dst_len) {
    uint32_t si = 0;
    size_t di = 0;
    while (si < src_len && di < dst_len) {
        uint8_t ctrl = src[si++];
        if (ctrl & 0x80u) {
            size_t run = (size_t)(ctrl - 0x80u) + 2u;
            uint8_t val = (si < src_len) ? src[si++] : 0u;
            if (di + run > dst_len) run = dst_len - di;
            memset(dst + di, val, run);
            di += run;
        } else {
            size_t lit = (size_t)ctrl + 1u;
            if (si + lit > src_len) lit = src_len - si;
            if (di + lit > dst_len) lit = dst_len - di;
            memcpy(dst + di, src + si, lit);
            si += (uint32_t)lit;
            di += lit;
        }
    }
    if (di < dst_len) memset(dst + di, 0, dst_len - di);
}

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
    memset(s_entries, 0, sizeof(s_entries));
    memset(s_sprites, 0, sizeof(s_sprites));
    FILE *fp = open_pak();
    if (!fp) {
        fprintf(stderr, "sim_sprites_load: sprites_hd.pak not found!\n");
        return false;
    }
    char magic[4];
    uint32_t ver = 0, count = 0;
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DSPK", 4) != 0 ||
        fread(&ver, 4, 1, fp) != 1 || fread(&count, 4, 1, fp) != 1 ||
        ver != 4 || count != SIM_SPR_TOTAL_SLOTS) {
        fprintf(stderr, "sim_sprites_load: bad header ver=%u count=%u (expected 4 / %u)\n",
                ver, count, (unsigned)SIM_SPR_TOTAL_SLOTS);
        fclose(fp);
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        int32_t hdr[4];
        uint32_t lens[2];
        if (fread(hdr, 4, 4, fp) != 4 || fread(lens, 4, 2, fp) != 2) {
            fclose(fp); sim_sprites_free(); return false;
        }
        PackedEntry *e = &s_entries[i];
        e->w = hdr[0]; e->h = hdr[1]; e->ax = hdr[2]; e->ay = hdr[3];
        e->px_rle_len = lens[0]; e->al_rle_len = lens[1];
        e->pal    = (uint32_t *)malloc(256 * sizeof(uint32_t));
        e->px_rle = (uint8_t *)malloc(e->px_rle_len ? e->px_rle_len : 1);
        e->al_rle = (uint8_t *)malloc(e->al_rle_len ? e->al_rle_len : 1);
        if (!e->pal || !e->px_rle || !e->al_rle ||
            fread(e->pal, 4, 256, fp) != 256 ||
            fread(e->px_rle, 1, e->px_rle_len, fp) != e->px_rle_len ||
            fread(e->al_rle, 1, e->al_rle_len, fp) != e->al_rle_len) {
            fclose(fp); sim_sprites_free(); return false;
        }
        s_sprites[i].w = e->w;
        s_sprites[i].h = e->h;
        s_sprites[i].anchor_x = e->ax;
        s_sprites[i].anchor_y = e->ay;
        s_sprites[i].palette = e->pal;
    }
    fclose(fp);
    s_loaded = true;
    return true;
}

void sim_sprites_free(void) {
    for (int i = 0; i < SIM_SPR_TOTAL_SLOTS; ++i) {
        free(s_entries[i].pal);
        free(s_entries[i].px_rle);
        free(s_entries[i].al_rle);
        free(s_entries[i].px_dec);
        free(s_entries[i].al_dec);
    }
    memset(s_entries, 0, sizeof(s_entries));
    memset(s_sprites, 0, sizeof(s_sprites));
    s_loaded = false;
}

bool sim_get_sprite_dims_dir(SimSpriteId id, int dir4, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay) {
    if (!s_loaded && !sim_sprites_load()) return false;
    if (id < 0 || id >= SIM_SPR_COUNT) return false;
    int slot = ((int)id << 2) | (dir4 & 3);
    if (out_w)  *out_w  = s_entries[slot].w;
    if (out_h)  *out_h  = s_entries[slot].h;
    if (out_ax) *out_ax = s_entries[slot].ax;
    if (out_ay) *out_ay = s_entries[slot].ay;
    return true;
}

bool sim_get_sprite_dims(SimSpriteId id, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay) {
    return sim_get_sprite_dims_dir(id, 0, out_w, out_h, out_ax, out_ay);
}

const SimSprite *sim_get_sprite_dir(SimSpriteId id, int dir4) {
    if (!s_loaded && !sim_sprites_load()) return &s_sprites[0];
    if (id < 0 || id >= SIM_SPR_COUNT) id = (SimSpriteId)0;
    int slot = ((int)id << 2) | (dir4 & 3);
    PackedEntry *e = &s_entries[slot];
    if (!e->px_dec && e->w > 0 && e->h > 0) {
        size_t n = (size_t)e->w * (size_t)e->h;
        e->px_dec = (uint8_t *)malloc(n);
        e->al_dec = (uint8_t *)malloc(n);
        if (e->px_dec && e->al_dec) {
            rle_decode(e->px_rle, e->px_rle_len, e->px_dec, n);
            rle_decode(e->al_rle, e->al_rle_len, e->al_dec, n);
            free(e->px_rle); e->px_rle = NULL; e->px_rle_len = 0;
            free(e->al_rle); e->al_rle = NULL; e->al_rle_len = 0;
            s_sprites[slot].pixels = e->px_dec;
            s_sprites[slot].alphas = e->al_dec;
        }
    }
    return &s_sprites[slot];
}

const SimSprite *sim_get_sprite(SimSpriteId id) {
    return sim_get_sprite_dir(id, 0);
}
