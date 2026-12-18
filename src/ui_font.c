#include "ui_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_CH 32
#define LAST_CH  126
#define NUM_CH   (LAST_CH - FIRST_CH + 1)

#pragma pack(push, 1)
typedef struct {
    uint16_t x, y, w, h;
    int16_t  xoff, yoff;
    uint16_t xadvance;
} BakedGlyph;
#pragma pack(pop)

typedef struct {
    SDL_Texture *tex;
    uint32_t w, h;
    int32_t line_h;
    BakedGlyph glyphs[NUM_CH];
} FontAtlas;

static FontAtlas s_fonts[UI_FONT_COUNT];
static bool s_ready = false;

static FILE *open_font_pak(void) {
    FILE *fp = fopen("assets/sprites/fonts_hd.pak", "rb");
    if (fp) return fp;
    char *base = SDL_GetBasePath();
    if (base) {
        char p[1024];
        snprintf(p, sizeof(p), "%sassets/sprites/fonts_hd.pak", base);
        fp = fopen(p, "rb");
        if (!fp) {
            snprintf(p, sizeof(p), "%s../Resources/assets/sprites/fonts_hd.pak", base);
            fp = fopen(p, "rb");
        }
        SDL_free(base);
        if (fp) return fp;
    }
    return fopen("ports/Duffer/assets/sprites/fonts_hd.pak", "rb");
}

bool ui_font_init(SDL_Renderer *renderer) {
    if (s_ready) return true;
    memset(s_fonts, 0, sizeof(s_fonts));
    FILE *fp = open_font_pak();
    if (!fp) {
        fprintf(stderr, "ui_font_init: fonts_hd.pak not found!\n");
        return false;
    }
    char magic[4];
    uint32_t ver = 0, count = 0;
    if (fread(magic, 1, 4, fp) != 4 || memcmp(magic, "DFNT", 4) != 0 ||
        fread(&ver, 4, 1, fp) != 1 || fread(&count, 4, 1, fp) != 1 ||
        ver != 1 || count != UI_FONT_COUNT) {
        fclose(fp);
        return false;
    }
    static const int32_t line_hs[UI_FONT_COUNT] = { 18, 22, 30, 60 };
    for (int f = 0; f < UI_FONT_COUNT; ++f) {
        uint32_t aw = 0, ah = 0;
        if (fread(&aw, 4, 1, fp) != 1 || fread(&ah, 4, 1, fp) != 1 ||
            fread(s_fonts[f].glyphs, sizeof(BakedGlyph), NUM_CH, fp) != NUM_CH) {
            fclose(fp);
            ui_font_shutdown();
            return false;
        }
        size_t n = (size_t)aw * (size_t)ah;
        uint8_t *alpha = (uint8_t *)malloc(n);
        uint32_t *argb = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (!alpha || !argb || fread(alpha, 1, n, fp) != n) {
            free(alpha); free(argb);
            fclose(fp);
            ui_font_shutdown();
            return false;
        }
        for (size_t i = 0; i < n; ++i) {
            argb[i] = ((uint32_t)alpha[i] << 24) | 0x00FFFFFFu;
        }
        free(alpha);

        SDL_Texture *tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STATIC, (int)aw, (int)ah);
        if (!tex) {
            free(argb);
            fclose(fp);
            ui_font_shutdown();
            return false;
        }
        SDL_UpdateTexture(tex, NULL, argb, (int)(aw * sizeof(uint32_t)));
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        free(argb);

        s_fonts[f].tex = tex;
        s_fonts[f].w = aw;
        s_fonts[f].h = ah;
        s_fonts[f].line_h = line_hs[f];
    }
    fclose(fp);
    s_ready = true;
    return true;
}

void ui_font_shutdown(void) {
    for (int f = 0; f < UI_FONT_COUNT; ++f) {
        if (s_fonts[f].tex) {
            SDL_DestroyTexture(s_fonts[f].tex);
            s_fonts[f].tex = NULL;
        }
    }
    s_ready = false;
}

void ui_font_measure(UiFontId font_id, const char *text, int32_t *out_w, int32_t *out_h) {
    if (!out_w && !out_h) return;
    if (!s_ready || font_id < 0 || font_id >= UI_FONT_COUNT || !text) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    const FontAtlas *fa = &s_fonts[font_id];
    int32_t w = 0;
    for (const char *p = text; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c >= FIRST_CH && c <= LAST_CH) w += fa->glyphs[c - FIRST_CH].xadvance;
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = fa->line_h;
}

static void draw_pass(SDL_Renderer *renderer, const FontAtlas *fa, int32_t x, int32_t y,
                      const char *text, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetTextureColorMod(fa->tex, r, g, b);
    SDL_SetTextureAlphaMod(fa->tex, a);
    int32_t cx = x;
    for (const char *p = text; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c < FIRST_CH || c > LAST_CH) continue;
        const BakedGlyph *gl = &fa->glyphs[c - FIRST_CH];
        if (gl->w > 0 && gl->h > 0) {
            SDL_Rect src = { gl->x, gl->y, gl->w, gl->h };
            SDL_Rect dst = { cx + gl->xoff, y + gl->yoff, gl->w, gl->h };
            SDL_RenderCopy(renderer, fa->tex, &src, &dst);
        }
        cx += gl->xadvance;
    }
}

void ui_font_draw(SDL_Renderer *renderer, UiFontId font_id, int32_t x, int32_t y,
                  const char *text, Uint8 r, Uint8 g, Uint8 b, Uint8 a, bool shadow) {
    if (!s_ready || !renderer || !text || !text[0] || font_id < 0 || font_id >= UI_FONT_COUNT) return;
    const FontAtlas *fa = &s_fonts[font_id];
    if (!fa->tex) return;
    if (shadow) {
        int32_t off = (font_id == UI_FONT_TITLE) ? 3 : 1;
        draw_pass(renderer, fa, x + off, y + off, text, 6, 10, 16, (Uint8)((a * 195) / 255));
    }
    draw_pass(renderer, fa, x, y, text, r, g, b, a);
}

void ui_font_draw_centered(SDL_Renderer *renderer, UiFontId font_id, int32_t cx, int32_t y,
                           const char *text, Uint8 r, Uint8 g, Uint8 b, Uint8 a, bool shadow) {
    int32_t w = 0, h = 0;
    ui_font_measure(font_id, text, &w, &h);
    ui_font_draw(renderer, font_id, cx - w / 2, y, text, r, g, b, a, shadow);
}
