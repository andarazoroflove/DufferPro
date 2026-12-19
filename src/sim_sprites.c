#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(USE_WIN32_GDI) && !defined(GBA_BUILD)
#include <SDL2/SDL.h>
#endif

typedef struct {
    int32_t  w, h, ax, ay;
    uint32_t qoi_len;
    uint8_t  *qoi_data;
    uint32_t *argb_dec;
} PackedEntry;

static PackedEntry s_entries[SIM_SPR_TOTAL_SLOTS];
static SimSprite   s_sprites[SIM_SPR_TOTAL_SLOTS];
static bool        s_loaded = false;

static void qoi_decode_argb(const uint8_t *src, uint32_t src_len, uint32_t *dst, size_t npix) {
    uint32_t index[64];
    memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 0;
    uint32_t prev_key = 0;
    uint32_t prev_argb = 0;
    uint32_t si = 0;
    int run = 0;

    for (size_t di = 0; di < npix; ++di) {
        if (run > 0) {
            run--;
            dst[di] = prev_argb;
            continue;
        }
        if (si >= src_len) {
            dst[di] = prev_argb;
            continue;
        }
        uint8_t b0 = src[si++];
        if (b0 == 0xFEu) {
            if (si + 3 <= src_len) {
                pr = src[si++]; pg = src[si++]; pb = src[si++];
            }
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if (b0 == 0xFFu) {
            if (si + 4 <= src_len) {
                pr = src[si++]; pg = src[si++]; pb = src[si++]; pa = src[si++];
            }
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if ((b0 & 0xC0u) == 0x00u) {
            prev_key = index[b0 & 63u];
            pa = (uint8_t)(prev_key >> 24);
            pr = (uint8_t)((prev_key >> 16) & 63u);
            pg = (uint8_t)((prev_key >> 8) & 63u);
            pb = (uint8_t)(prev_key & 63u);
        } else if ((b0 & 0xC0u) == 0x40u) {
            pr = (uint8_t)((pr + ((int)((b0 >> 4) & 3u) - 2)) & 63);
            pg = (uint8_t)((pg + ((int)((b0 >> 2) & 3u) - 2)) & 63);
            pb = (uint8_t)((pb + ((int)(b0 & 3u) - 2)) & 63);
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else if ((b0 & 0xC0u) == 0x80u) {
            uint8_t b1 = (si < src_len) ? src[si++] : 0u;
            int dg = (int)(b0 & 0x3Fu) - 32;
            pr = (uint8_t)((pr + dg - 8 + (int)((b1 >> 4) & 0x0Fu)) & 63);
            pg = (uint8_t)((pg + dg) & 63);
            pb = (uint8_t)((pb + dg - 8 + (int)(b1 & 0x0Fu)) & 63);
            prev_key = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
            index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_key;
        } else {
            run = (int)(b0 & 0x3Fu);
            dst[di] = prev_argb;
            continue;
        }
        uint32_t r8 = ((uint32_t)pr << 2) | ((uint32_t)pr >> 4);
        uint32_t g8 = ((uint32_t)pg << 2) | ((uint32_t)pg >> 4);
        uint32_t b8 = ((uint32_t)pb << 2) | ((uint32_t)pb >> 4);
        prev_argb = (pa == 0) ? 0u : (((uint32_t)pa << 24) | (r8 << 16) | (g8 << 8) | b8);
        dst[di] = prev_argb;
    }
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
        ver != 5 || count != SIM_SPR_TOTAL_SLOTS) {
        fprintf(stderr, "sim_sprites_load: bad header ver=%u count=%u (expected 5 / %u)\n",
                ver, count, (unsigned)SIM_SPR_TOTAL_SLOTS);
        fclose(fp);
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        int32_t hdr[4];
        uint32_t qlen = 0;
        if (fread(hdr, 4, 4, fp) != 4 || fread(&qlen, 4, 1, fp) != 1) {
            fclose(fp); sim_sprites_free(); return false;
        }
        PackedEntry *e = &s_entries[i];
        e->w = hdr[0]; e->h = hdr[1]; e->ax = hdr[2]; e->ay = hdr[3];
        e->qoi_len = qlen;
        e->qoi_data = (uint8_t *)malloc(qlen ? qlen : 1);
        if (!e->qoi_data || fread(e->qoi_data, 1, qlen, fp) != qlen) {
            fclose(fp); sim_sprites_free(); return false;
        }
        s_sprites[i].w = e->w;
        s_sprites[i].h = e->h;
        s_sprites[i].anchor_x = e->ax;
        s_sprites[i].anchor_y = e->ay;
        s_sprites[i].argb32 = NULL;
    }
    fclose(fp);
    s_loaded = true;
    return true;
}

void sim_sprites_free(void) {
    for (int i = 0; i < SIM_SPR_TOTAL_SLOTS; ++i) {
        free(s_entries[i].qoi_data);
        free(s_entries[i].argb_dec);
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
    if (!e->argb_dec && e->w > 0 && e->h > 0) {
        size_t n = (size_t)e->w * (size_t)e->h;
        e->argb_dec = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (e->argb_dec) {
            qoi_decode_argb(e->qoi_data, e->qoi_len, e->argb_dec, n);
            free(e->qoi_data); e->qoi_data = NULL; e->qoi_len = 0;
            s_sprites[slot].argb32 = e->argb_dec;
        }
    }
    return &s_sprites[slot];
}

const SimSprite *sim_get_sprite(SimSpriteId id) {
    return sim_get_sprite_dir(id, 0);
}
