#ifndef GL_ULTRA_H
#define GL_ULTRA_H

#include <stdint.h>
#include <stdbool.h>
#include <SDL2/SDL.h>
#include "golf_core.h"
#include "gpu_render.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float cam_x;
    float cam_y;
    float cam_z;      /* World elevation units (same scale as sample_height_3d) */
    float fwd_x;
    float fwd_y;
    float rgt_x;
    float rgt_y;
    float fov_tan;
    float focal_px;
    float pitch_y_off;
} GlUltraCamera;

/* Initialize C++14 OpenGL 2.1/3.3 / OpenGL ES 2.0 Shader Pipeline (returns false if renderer is not GL-backed) */
bool gl_ultra_init(SDL_Renderer *renderer);
void gl_ultra_shutdown(void);
bool gl_ultra_is_active(void);

/* Render full hardware Z-buffered GLSL 3D world (planar water reflections, per-pixel PBR turf/sand/water shaders,
 * 3D swaying foreground grass blades, Z-tested billboards, 3D dimpled golf ball & fluttering cloth flag) into an
 * FBO-backed SDL_Texture and composite it onto rc->renderer! */
bool gl_ultra_render_3d_view(const GpuRenderContext *rc,
                             const GolfState *gs,
                             const GlUltraCamera *cam,
                             const uint8_t *shadow_map_192,
                             SDL_Rect *dst_viewport,
                             bool is_pip_pass);

#ifdef __cplusplus
}
#endif

#endif /* GL_ULTRA_H */
