#ifndef LINKS3D_RENDER_H
#define LINKS3D_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include <SDL2/SDL.h>
#include "golf_core.h"
#include "gpu_render.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Lifecycle */
bool links3d_init(SDL_Renderer *renderer);
void links3d_shutdown(void);

/* Render full Behind-The-Player 3D Perspective Frame (PGA 2K / Microsoft Links style) + HUD */
void links3d_render_frame(GpuRenderContext *rc, const GolfState *gs);

/* Handle mouse clicks & drags in 3D Links View (returns true if consumed; sets *out_switched_overview if exited to overview) */
bool links3d_handle_click(GpuRenderContext *rc, GolfState *gs, int32_t mx, int32_t my, bool is_drag, bool *out_switched_overview);
void links3d_toggle_pin_cam(void);

#ifdef __cplusplus
}
#endif

#endif /* LINKS3D_RENDER_H */
