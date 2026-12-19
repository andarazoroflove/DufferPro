#ifndef UI_FONT_H
#define UI_FONT_H

#include <stdint.h>
#include <stdbool.h>
#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UI_FONT_SM = 0,
    UI_FONT_MD = 1,
    UI_FONT_LG = 2,
    UI_FONT_TITLE = 3,
    UI_FONT_COUNT = 4
} UiFontId;

bool ui_font_init(SDL_Renderer *renderer);
void ui_font_shutdown(void);
void ui_font_measure(UiFontId font_id, const char *text, int32_t *out_w, int32_t *out_h);
void ui_font_draw(SDL_Renderer *renderer, UiFontId font_id, int32_t x, int32_t y,
                  const char *text, Uint8 r, Uint8 g, Uint8 b, Uint8 a, bool shadow);
void ui_font_draw_centered(SDL_Renderer *renderer, UiFontId font_id, int32_t cx, int32_t y,
                           const char *text, Uint8 r, Uint8 g, Uint8 b, Uint8 a, bool shadow);

#ifdef __cplusplus
}
#endif

#endif /* UI_FONT_H */
