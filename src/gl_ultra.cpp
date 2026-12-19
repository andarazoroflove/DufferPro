#include "gl_ultra.h"
#include "sim_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#if defined(_WIN32)
#define GL_ULTRA_API __stdcall
#else
#define GL_ULTRA_API
#endif

/* Minimal self-contained OpenGL 2.1 / OpenGL ES 2.0 types & constants (loaded 100% dynamically via SDL2) */
typedef unsigned int   GLenum;
typedef unsigned char  GLboolean;
typedef unsigned int   GLbitfield;
typedef int            GLint;
typedef int            GLsizei;
typedef unsigned int   GLuint;
typedef float          GLfloat;
typedef char           GLchar;
typedef unsigned char  GLubyte;
typedef ptrdiff_t      GLsizeiptr;
typedef ptrdiff_t      GLintptr;

#define GLU_FALSE                  0
#define GLU_TRUE                   1
#define GLU_DEPTH_BUFFER_BIT       0x00000100
#define GLU_COLOR_BUFFER_BIT       0x00004000
#define GLU_TRIANGLES              0x0004
#define GLU_DEPTH_TEST             0x0B71
#define GLU_CULL_FACE              0x0B44
#define GLU_BLEND                  0x0BE2
#define GLU_SCISSOR_TEST           0x0C11
#define GLU_VIEWPORT               0x0BA2
#define GLU_LEQUAL                 0x0203
#define GLU_SRC_ALPHA              0x0302
#define GLU_ONE_MINUS_SRC_ALPHA    0x0303
#define GLU_TEXTURE_2D             0x0DE1
#define GLU_TEXTURE_BINDING_2D     0x8069
#define GLU_UNSIGNED_BYTE          0x1401
#define GLU_UNSIGNED_SHORT         0x1403
#define GLU_FLOAT                  0x1406
#define GLU_RGBA                   0x1908
#define GLU_LINEAR                 0x2601
#define GLU_TEXTURE_MAG_FILTER     0x2800
#define GLU_TEXTURE_MIN_FILTER     0x2801
#define GLU_TEXTURE_WRAP_S         0x2802
#define GLU_TEXTURE_WRAP_T         0x2803
#define GLU_CLAMP_TO_EDGE          0x812F
#define GLU_REPEAT                 0x2901
#define GLU_VERSION                0x1F02
#define GLU_TEXTURE0               0x84C0
#define GLU_TEXTURE1               0x84C1
#define GLU_ACTIVE_TEXTURE         0x84E0
#define GLU_ARRAY_BUFFER           0x8892
#define GLU_ELEMENT_ARRAY_BUFFER   0x8893
#define GLU_ARRAY_BUFFER_BINDING   0x8894
#define GLU_ELEMENT_ARRAY_BINDING  0x8895
#define GLU_DYNAMIC_DRAW           0x88E8
#define GLU_FRAGMENT_SHADER        0x8B30
#define GLU_VERTEX_SHADER          0x8B31
#define GLU_COMPILE_STATUS         0x8B81
#define GLU_LINK_STATUS            0x8B82
#define GLU_CURRENT_PROGRAM        0x8B8D
#define GLU_FRAMEBUFFER            0x8D40
#define GLU_RENDERBUFFER           0x8D41
#define GLU_DEPTH_COMPONENT16      0x81A5
#define GLU_COLOR_ATTACHMENT0      0x8CE0
#define GLU_DEPTH_ATTACHMENT       0x8D00
#define GLU_FRAMEBUFFER_COMPLETE   0x8CD5
#define GLU_FRAMEBUFFER_BINDING    0x8CA6

namespace {

struct Vec2 {
    float x, y;
    Vec2() : x(0.0f), y(0.0f) {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Vec3 {
    float x, y, z;
    Vec3() : x(0.0f), y(0.0f), z(0.0f) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3 &o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3 &o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
};

static inline Vec3 normalize3(const Vec3 &v) {
    float L = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    return (L > 1e-6f) ? Vec3(v.x / L, v.y / L, v.z / L) : Vec3(0.0f, 0.0f, 1.0f);
}

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline int clampi(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

struct GLFuncs {
    const GLubyte *(GL_ULTRA_API *GetString)(GLenum);
    void (GL_ULTRA_API *GetIntegerv)(GLenum, GLint *);
    GLboolean (GL_ULTRA_API *IsEnabled)(GLenum);
    void (GL_ULTRA_API *Enable)(GLenum);
    void (GL_ULTRA_API *Disable)(GLenum);
    void (GL_ULTRA_API *DepthFunc)(GLenum);
    void (GL_ULTRA_API *DepthMask)(GLboolean);
    void (GL_ULTRA_API *BlendFunc)(GLenum, GLenum);
    void (GL_ULTRA_API *Viewport)(GLint, GLint, GLsizei, GLsizei);
    void (GL_ULTRA_API *ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    void (GL_ULTRA_API *Clear)(GLbitfield);
    void (GL_ULTRA_API *ActiveTexture)(GLenum);
    void (GL_ULTRA_API *GenTextures)(GLsizei, GLuint *);
    void (GL_ULTRA_API *DeleteTextures)(GLsizei, const GLuint *);
    void (GL_ULTRA_API *BindTexture)(GLenum, GLuint);
    void (GL_ULTRA_API *TexParameteri)(GLenum, GLenum, GLint);
    void (GL_ULTRA_API *TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void (GL_ULTRA_API *ReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);

    void (GL_ULTRA_API *GenBuffers)(GLsizei, GLuint *);
    void (GL_ULTRA_API *DeleteBuffers)(GLsizei, const GLuint *);
    void (GL_ULTRA_API *BindBuffer)(GLenum, GLuint);
    void (GL_ULTRA_API *BufferData)(GLenum, GLsizeiptr, const void *, GLenum);

    GLuint (GL_ULTRA_API *CreateShader)(GLenum);
    void (GL_ULTRA_API *DeleteShader)(GLuint);
    void (GL_ULTRA_API *ShaderSource)(GLuint, GLsizei, const GLchar * const *, const GLint *);
    void (GL_ULTRA_API *CompileShader)(GLuint);
    void (GL_ULTRA_API *GetShaderiv)(GLuint, GLenum, GLint *);
    void (GL_ULTRA_API *GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);

    GLuint (GL_ULTRA_API *CreateProgram)(void);
    void (GL_ULTRA_API *DeleteProgram)(GLuint);
    void (GL_ULTRA_API *AttachShader)(GLuint, GLuint);
    void (GL_ULTRA_API *LinkProgram)(GLuint);
    void (GL_ULTRA_API *GetProgramiv)(GLuint, GLenum, GLint *);
    void (GL_ULTRA_API *GetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
    void (GL_ULTRA_API *UseProgram)(GLuint);
    GLint (GL_ULTRA_API *GetAttribLocation)(GLuint, const GLchar *);
    GLint (GL_ULTRA_API *GetUniformLocation)(GLuint, const GLchar *);
    void (GL_ULTRA_API *EnableVertexAttribArray)(GLuint);
    void (GL_ULTRA_API *DisableVertexAttribArray)(GLuint);
    void (GL_ULTRA_API *VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
    void (GL_ULTRA_API *Uniform1i)(GLint, GLint);
    void (GL_ULTRA_API *Uniform1f)(GLint, GLfloat);
    void (GL_ULTRA_API *Uniform2f)(GLint, GLfloat, GLfloat);
    void (GL_ULTRA_API *Uniform3f)(GLint, GLfloat, GLfloat, GLfloat);
    void (GL_ULTRA_API *Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    void (GL_ULTRA_API *DrawElements)(GLenum, GLsizei, GLenum, const void *);
    void (GL_ULTRA_API *DrawArrays)(GLenum, GLint, GLsizei);

    void (GL_ULTRA_API *GenFramebuffers)(GLsizei, GLuint *);
    void (GL_ULTRA_API *DeleteFramebuffers)(GLsizei, const GLuint *);
    void (GL_ULTRA_API *BindFramebuffer)(GLenum, GLuint);
    void (GL_ULTRA_API *FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    GLenum (GL_ULTRA_API *CheckFramebufferStatus)(GLenum);
    void (GL_ULTRA_API *GenRenderbuffers)(GLsizei, GLuint *);
    void (GL_ULTRA_API *DeleteRenderbuffers)(GLsizei, const GLuint *);
    void (GL_ULTRA_API *BindRenderbuffer)(GLenum, GLuint);
    void (GL_ULTRA_API *RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
    void (GL_ULTRA_API *FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
    void (GL_ULTRA_API *EnableClientState)(GLenum);
    void (GL_ULTRA_API *DisableClientState)(GLenum);
};

static GLFuncs gl;
static bool s_gl_ready = false;
static bool s_is_gles  = false;

struct FboTarget {
    int w, h;
    GLuint fbo;
    GLuint depth_rb;
    GLuint own_color_tex;
    SDL_Texture *sdl_tex;
    bool direct_sdl_fbo;
};

static FboTarget s_main_fbo = {0, 0, 0, 0, 0, NULL, false};
static FboTarget s_pip_fbo  = {0, 0, 0, 0, 0, NULL, false};
static GLuint    s_refl_fbo = 0;
static GLuint    s_refl_rb  = 0;
static GLuint    s_refl_tex = 0;
static const int REFL_W = 512;
static const int REFL_H = 288;

static GLuint s_vbo = 0;
static GLuint s_ibo = 0;
static GLuint s_white_tex = 0;
static GLuint s_soft_glow_tex = 0;

/* Cached OpenGL RGBA textures for 4-directional HD sprites used in 3D billboards */
static GLuint s_gl_spr_tex[SIM_SPR_COUNT][4];

/* Shader Programs */
struct TerrainProg {
    GLuint prog;
    GLint a_pos;      /* vec3: wx, wy, wz */
    GLint a_norm;     /* vec3: nx, ny, nz */
    GLint a_surf;     /* vec4: surf_id, shadow_ao, water_depth, grass_var */
    GLint u_cam_pos;
    GLint u_cam_fwd;
    GLint u_cam_rgt;
    GLint u_proj;     /* vec4: focal_px, pitch_y_off, view_w, view_h */
    GLint u_time;
    GLint u_theme;
    GLint u_fog_col;
    GLint u_sky_hor;
    GLint u_refl_tex;
    GLint u_is_refl;
    GLint u_water_z;
};

struct SpriteProg {
    GLuint prog;
    GLint a_clip;     /* vec4: clip_x, clip_y, clip_z, clip_w */
    GLint a_uv;       /* vec2 */
    GLint a_col;      /* vec4 */
    GLint u_tex;
    GLint u_fog_col;
    GLint u_fog_amt;
};

static TerrainProg s_terr_prog;
static SpriteProg  s_spr_prog;
static uint32_t   *s_readback_buf = NULL;
static size_t      s_readback_cap = 0;

template <typename T>
static bool load_proc(T &fn, const char *name, const char *alt = NULL) {
    void *p = SDL_GL_GetProcAddress(name);
    if (!p && alt) p = SDL_GL_GetProcAddress(alt);
    fn = reinterpret_cast<T>(p);
    return fn != NULL;
}

static GLuint compile_shader(GLenum type, const char *header, const char *body) {
    GLuint sh = gl.CreateShader(type);
    const GLchar *srcs[2] = { header, body };
    gl.ShaderSource(sh, 2, srcs, NULL);
    gl.CompileShader(sh);
    GLint ok = 0;
    gl.GetShaderiv(sh, GLU_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        GLsizei len = 0;
        gl.GetShaderInfoLog(sh, (GLsizei)sizeof(log) - 1, &len, log);
        log[len] = '\0';
        fprintf(stderr, "[GL_ULTRA] Shader compile error: %s\n", log);
        gl.DeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint link_program(const char *vs_body, const char *fs_body) {
    const char *vs_hdr = s_is_gles ? "#version 100\nprecision highp float;\n" : "#version 120\n";
    const char *fs_hdr = s_is_gles ? "#version 100\nprecision highp float;\n" : "#version 120\n";
    GLuint vs = compile_shader(GLU_VERTEX_SHADER, vs_hdr, vs_body);
    GLuint fs = compile_shader(GLU_FRAGMENT_SHADER, fs_hdr, fs_body);
    if (!vs || !fs) {
        if (vs) gl.DeleteShader(vs);
        if (fs) gl.DeleteShader(fs);
        return 0;
    }
    GLuint p = gl.CreateProgram();
    gl.AttachShader(p, vs);
    gl.AttachShader(p, fs);
    gl.LinkProgram(p);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    GLint ok = 0;
    gl.GetProgramiv(p, GLU_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        GLsizei len = 0;
        gl.GetProgramInfoLog(p, (GLsizei)sizeof(log) - 1, &len, log);
        log[len] = '\0';
        fprintf(stderr, "[GL_ULTRA] Program link error: %s\n", log);
        gl.DeleteProgram(p);
        return 0;
    }
    return p;
}

static const char *TERRAIN_VS =
    "attribute vec3 a_pos;\n"
    "attribute vec3 a_norm;\n"
    "attribute vec4 a_surf;\n"
    "uniform vec3 u_cam_pos;\n"
    "uniform vec2 u_cam_fwd;\n"
    "uniform vec2 u_cam_rgt;\n"
    "uniform vec4 u_proj;\n" /* x=focal_px, y=pitch_y_off, z=W, w=H */
    "uniform float u_is_refl;\n"
    "uniform float u_water_z;\n"
    "varying vec3 v_world;\n"
    "varying vec3 v_norm;\n"
    "varying vec4 v_surf;\n"
    "varying float v_rz;\n"
    "varying vec2 v_screen_uv;\n"
    "void main() {\n"
    "    float wz = (u_is_refl > 0.5) ? (2.0 * u_water_z - a_pos.z) : a_pos.z;\n"
    "    vec2 dxy = a_pos.xy - u_cam_pos.xy;\n"
    "    float rz = max(0.18, dot(dxy, u_cam_fwd));\n"
    "    float rx = dot(dxy, u_cam_rgt);\n"
    "    float ry = (wz - u_cam_pos.z) / 30.0;\n"
    "    float sx = u_proj.z * 0.5 + (rx / rz) * u_proj.x;\n"
    "    float sy = u_proj.y - (ry / rz) * u_proj.x;\n"
    "    float ndc_x = (2.0 * sx / u_proj.z) - 1.0;\n"
    "    float ndc_y = (2.0 * sy / u_proj.w) - 1.0;\n"
    "    float z_near = 0.22;\n"
    "    float z_far  = 145.0;\n"
    "    float ndc_z = ((z_far + z_near) / (z_far - z_near)) - (2.0 * z_far * z_near / ((z_far - z_near) * rz));\n"
    "    gl_Position = vec4(ndc_x * rz, ndc_y * rz, ndc_z * rz, rz);\n"
    "    v_world = a_pos;\n"
    "    v_norm = a_norm;\n"
    "    v_surf = a_surf;\n"
    "    v_rz = rz;\n"
    "    v_screen_uv = vec2(sx / u_proj.z, sy / u_proj.w);\n"
    "}\n";

static const char *TERRAIN_FS =
    "uniform vec3 u_cam_pos;\n"
    "uniform float u_time;\n"
    "uniform float u_theme;\n"
    "uniform vec3 u_fog_col;\n"
    "uniform vec3 u_sky_hor;\n"
    "uniform sampler2D u_refl_tex;\n"
    "uniform float u_is_refl;\n"
    "uniform float u_water_z;\n"
    "varying vec3 v_world;\n"
    "varying vec3 v_norm;\n"
    "varying vec4 v_surf;\n"
    "varying float v_rz;\n"
    "varying vec2 v_screen_uv;\n"
    "\n"
    "float hash12(vec2 p) {\n"
    "    vec3 p3 = fract(vec3(p.xyx) * 0.1031);\n"
    "    p3 += dot(p3, p3.yzx + 33.33);\n"
    "    return fract((p3.x + p3.y) * p3.z);\n"
    "}\n"
    "float vnoise(vec2 p) {\n"
    "    vec2 i = floor(p);\n"
    "    vec2 f = fract(p);\n"
    "    vec2 u = f * f * (3.0 - 2.0 * f);\n"
    "    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),\n"
    "               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);\n"
    "}\n"
    "vec3 aces_tonemap(vec3 x) {\n"
    "    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);\n"
    "}\n"
    "void main() {\n"
    "    if (u_is_refl > 0.5 && v_world.z < u_water_z - 0.15) discard;\n"
    "    float sid = floor(v_surf.x + 0.5);\n"
    "    float sh_ao = v_surf.y;\n"
    "    float w_edge = v_surf.z;\n"
    "    vec2 wp = v_world.xy;\n"
    "    float micro1 = vnoise(wp * 18.0) - 0.5;\n"
    "    float micro2 = vnoise(wp * 54.0) - 0.5;\n"
    "    float cloud = 0.90 + 0.14 * vnoise(wp * 0.11 + vec2(u_time * 0.035, u_time * 0.016));\n"
    "\n"
    "    vec3 N = normalize(v_norm + vec3(micro1 * 0.14 + micro2 * 0.08, micro1 * 0.12 - micro2 * 0.08, 0.0));\n"
    "    vec3 L = normalize(vec3(-0.56, -0.44, 0.70));\n"
    "    vec3 V = normalize(vec3(u_cam_pos.xy - wp, max(0.4, (u_cam_pos.z - v_world.z) / 30.0)));\n"
    "\n"
    "    vec3 albedo = vec3(0.20, 0.47, 0.17);\n"
    "    float spec_str = 0.06;\n"
    "    if (u_theme > 1.5) {\n" /* Valkenvania Gothic */
    "        if (sid < 0.5) albedo = vec3(0.15, 0.24, 0.18);\n"
    "        else if (sid < 1.5) albedo = vec3(0.18, 0.39, 0.24);\n"
    "        else if (sid < 2.5) albedo = vec3(0.22, 0.49, 0.29);\n"
    "        else if (sid < 3.5) albedo = vec3(0.56, 0.52, 0.44);\n"
    "        else if (sid < 5.5) albedo = vec3(0.23, 0.44, 0.26);\n"
    "        else albedo = vec3(0.36, 0.35, 0.41);\n"
    "    } else if (u_theme > 0.5) {\n" /* La Playa / Mojave Dunes */
    "        if (sid < 0.5) albedo = vec3(0.76, 0.65, 0.48);\n"
    "        else if (sid < 1.5) albedo = vec3(0.36, 0.60, 0.26);\n"
    "        else if (sid < 2.5) albedo = vec3(0.33, 0.69, 0.29);\n"
    "        else if (sid < 3.5) albedo = vec3(0.91, 0.81, 0.61);\n"
    "        else if (sid < 5.5) albedo = vec3(0.38, 0.63, 0.28);\n"
    "        else albedo = vec3(0.71, 0.65, 0.56);\n"
    "    } else {\n" /* Emerald Championship Links */
    "        if (sid < 0.5) albedo = vec3(0.19, 0.45, 0.16);\n"
    "        else if (sid < 1.5) albedo = vec3(0.28, 0.67, 0.21);\n"
    "        else if (sid < 2.5) albedo = vec3(0.35, 0.78, 0.27);\n"
    "        else if (sid < 3.5) albedo = vec3(0.92, 0.84, 0.64);\n"
    "        else if (sid < 5.5) albedo = vec3(0.32, 0.71, 0.24);\n"
    "        else albedo = vec3(0.66, 0.66, 0.63);\n"
    "    }\n"
    "\n"
    "    /* Championship Cross-Mow Stripes & Raked Silica Bunker Micro-Grooves */\n"
    "    if (sid > 0.5 && sid < 1.5) {\n"
    "        float m1 = smoothstep(-0.18, 0.18, sin(wp.x * 6.28318));\n"
    "        float m2 = smoothstep(-0.18, 0.18, sin(wp.y * 6.28318));\n"
    "        albedo *= (0.91 + 0.13 * m1 + 0.06 * m2);\n"
    "        spec_str = 0.11;\n"
    "    } else if (sid > 1.5 && sid < 2.5) {\n"
    "        float mg = smoothstep(-0.15, 0.15, sin((wp.x + wp.y) * 12.566));\n"
    "        albedo *= (0.93 + 0.11 * mg);\n"
    "        spec_str = 0.14;\n"
    "    } else if (sid > 2.5 && sid < 3.5) {\n"
    "        float rake = sin((wp.x + wp.y * 1.7) * 42.0);\n"
    "        N = normalize(N + vec3(rake * 0.16, rake * 0.16, 0.0));\n"
    "        float sparkle = pow(max(0.0, vnoise(wp * 130.0)), 7.0) * 0.35;\n"
    "        albedo = albedo * (0.95 + 0.05 * rake) + vec3(sparkle);\n"
    "        spec_str = 0.16;\n"
    "    } else if (sid < 0.5) {\n"
    "        float tuft = vnoise(wp * 9.5);\n"
    "        albedo *= (0.84 + 0.30 * tuft);\n"
    "    }\n"
    "    albedo *= (1.0 + micro1 * 0.14 + micro2 * 0.09);\n"
    "\n"
    "    /* Real-Time Planar Water Reflection + Dual Wave Normal Map + Schlick Fresnel! */\n"
    "    vec3 color;\n"
    "    if (sid > 3.5 && sid < 4.5 && u_is_refl < 0.5) {\n"
    "        float w1 = sin(wp.x * 5.2 + u_time * 2.1) * cos(wp.y * 4.6 - u_time * 1.6);\n"
    "        float w2 = sin((wp.x - wp.y) * 11.4 - u_time * 2.8);\n"
    "        vec3 Nw = normalize(vec3(w1 * 0.09 + w2 * 0.05, -w1 * 0.08 + w2 * 0.05, 1.0));\n"
    "        vec2 ruv = clamp(v_screen_uv + Nw.xy * (0.14 / sqrt(max(1.0, v_rz))), vec2(0.004), vec2(0.996));\n"
    "        vec3 refl_col = texture2D(u_refl_tex, ruv).rgb;\n"
    "        vec3 deep_col = (u_theme > 1.5) ? vec3(0.05, 0.11, 0.22) : vec3(0.07, 0.29, 0.48);\n"
    "        vec3 shl_col  = (u_theme > 1.5) ? vec3(0.11, 0.22, 0.34) : vec3(0.18, 0.58, 0.68);\n"
    "        vec3 water_body = mix(shl_col, deep_col, clamp(w_edge * 1.4, 0.0, 1.0));\n"
    "        float ndotv = clamp(dot(Nw, V), 0.05, 1.0);\n"
    "        float fresnel = clamp(0.16 + 0.76 * pow(1.0 - ndotv, 3.6), 0.14, 0.88);\n"
    "        vec3 Hw = normalize(L + V);\n"
    "        float sun_glint = pow(max(0.0, dot(Nw, Hw)), 96.0) * 1.35;\n"
    "        color = mix(water_body, refl_col, fresnel) + vec3(1.0, 0.96, 0.84) * sun_glint;\n"
    "        float foam_band = (1.0 - smoothstep(0.0, 0.24, w_edge)) * (0.65 + 0.35 * sin(u_time * 3.2 + wp.x * 6.0));\n"
    "        color = mix(color, vec3(0.88, 0.95, 0.99), clamp(foam_band * 0.72, 0.0, 0.78));\n"
    "    } else {\n"
    "        float ndotl = clamp(dot(N, L), 0.0, 1.0);\n"
    "        vec3 sun_c = (u_theme > 1.5) ? vec3(0.72, 0.80, 1.05) : vec3(1.26, 1.16, 0.96);\n"
    "        vec3 sky_amb = mix(vec3(0.28, 0.36, 0.46), u_sky_hor * 0.55, 0.5);\n"
    "        vec3 H = normalize(L + V);\n"
    "        float spec = pow(max(0.0, dot(N, H)), 24.0) * spec_str * sh_ao;\n"
    "        color = albedo * (sky_amb + sun_c * ndotl * sh_ao * cloud) + sun_c * spec;\n"
    "    }\n"
    "\n"
    "    float fog_t = clamp((v_rz - 22.0) / 92.0, 0.0, 1.0);\n"
    "    fog_t = fog_t * fog_t * 0.90;\n"
    "    color = mix(aces_tonemap(color * 1.06), u_fog_col, fog_t);\n"
    "    gl_FragColor = vec4(color, 1.0);\n"
    "}\n";

static const char *SPRITE_VS =
    "attribute vec4 a_clip;\n"
    "attribute vec2 a_uv;\n"
    "attribute vec4 a_col;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_col;\n"
    "void main() {\n"
    "    gl_Position = a_clip;\n"
    "    v_uv = a_uv;\n"
    "    v_col = a_col;\n"
    "}\n";

static const char *SPRITE_FS =
    "uniform sampler2D u_tex;\n"
    "uniform vec3 u_fog_col;\n"
    "uniform float u_fog_amt;\n"
    "varying vec2 v_uv;\n"
    "varying vec4 v_col;\n"
    "void main() {\n"
    "    vec4 t = texture2D(u_tex, v_uv) * v_col;\n"
    "    if (t.a < 0.045) discard;\n"
    "    vec3 rgb = mix(t.rgb, u_fog_col, u_fog_amt);\n"
    "    gl_FragColor = vec4(rgb, t.a);\n"
    "}\n";

struct SavedGLState {
    GLint fbo, prog, active_tex, tex2d, abuf, ebuf;
    GLint vp[4];
    GLboolean depth, cull, blend, scissor;
    GLboolean cs_vert, cs_col, cs_tex;
};

#define GLU_VERTEX_ARRAY        0x8074
#define GLU_COLOR_ARRAY         0x8076
#define GLU_TEXTURE_COORD_ARRAY 0x8078

static SavedGLState save_gl_state() {
    SavedGLState st;
    memset(&st, 0, sizeof(st));
    gl.GetIntegerv(GLU_FRAMEBUFFER_BINDING, &st.fbo);
    gl.GetIntegerv(GLU_CURRENT_PROGRAM, &st.prog);
    gl.GetIntegerv(GLU_ACTIVE_TEXTURE, &st.active_tex);
    gl.GetIntegerv(GLU_TEXTURE_BINDING_2D, &st.tex2d);
    gl.GetIntegerv(GLU_ARRAY_BUFFER_BINDING, &st.abuf);
    gl.GetIntegerv(GLU_ELEMENT_ARRAY_BINDING, &st.ebuf);
    gl.GetIntegerv(GLU_VIEWPORT, st.vp);
    st.depth   = gl.IsEnabled(GLU_DEPTH_TEST);
    st.cull    = gl.IsEnabled(GLU_CULL_FACE);
    st.blend   = gl.IsEnabled(GLU_BLEND);
    st.scissor = gl.IsEnabled(GLU_SCISSOR_TEST);
    if (gl.DisableClientState) {
        /* SDL's fixed-function GL renderer leaves client arrays enabled; they would alias our VBO draws */
        st.cs_vert = gl.IsEnabled(GLU_VERTEX_ARRAY);
        st.cs_col  = gl.IsEnabled(GLU_COLOR_ARRAY);
        st.cs_tex  = gl.IsEnabled(GLU_TEXTURE_COORD_ARRAY);
        gl.DisableClientState(GLU_VERTEX_ARRAY);
        gl.DisableClientState(GLU_COLOR_ARRAY);
        gl.DisableClientState(GLU_TEXTURE_COORD_ARRAY);
    }
    return st;
}

static void restore_gl_state(const SavedGLState &st) {
    gl.BindBuffer(GLU_ARRAY_BUFFER, (GLuint)st.abuf);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, (GLuint)st.ebuf);
    gl.UseProgram((GLuint)st.prog);
    gl.ActiveTexture((GLenum)st.active_tex);
    gl.BindTexture(GLU_TEXTURE_2D, (GLuint)st.tex2d);
    gl.BindFramebuffer(GLU_FRAMEBUFFER, (GLuint)st.fbo);
    gl.Viewport(st.vp[0], st.vp[1], st.vp[2], st.vp[3]);
    gl.DepthMask(GLU_TRUE);
    if (st.depth)   gl.Enable(GLU_DEPTH_TEST);   else gl.Disable(GLU_DEPTH_TEST);
    if (st.cull)    gl.Enable(GLU_CULL_FACE);    else gl.Disable(GLU_CULL_FACE);
    if (st.blend)   gl.Enable(GLU_BLEND);        else gl.Disable(GLU_BLEND);
    if (st.scissor) gl.Enable(GLU_SCISSOR_TEST); else gl.Disable(GLU_SCISSOR_TEST);
    if (gl.EnableClientState) {
        if (st.cs_vert) gl.EnableClientState(GLU_VERTEX_ARRAY);
        if (st.cs_col)  gl.EnableClientState(GLU_COLOR_ARRAY);
        if (st.cs_tex)  gl.EnableClientState(GLU_TEXTURE_COORD_ARRAY);
    }
}

static void destroy_fbo_target(FboTarget &t) {
    if (t.fbo)           { gl.DeleteFramebuffers(1, &t.fbo); t.fbo = 0; }
    if (t.depth_rb)      { gl.DeleteRenderbuffers(1, &t.depth_rb); t.depth_rb = 0; }
    if (t.own_color_tex) { gl.DeleteTextures(1, &t.own_color_tex); t.own_color_tex = 0; }
    if (t.sdl_tex)       { SDL_DestroyTexture(t.sdl_tex); t.sdl_tex = NULL; }
    t.w = t.h = 0;
    t.direct_sdl_fbo = false;
}

static bool ensure_fbo_target(SDL_Renderer *renderer, FboTarget &t, int w, int h) {
    if (t.fbo && t.w == w && t.h == h && t.sdl_tex) return true;
    destroy_fbo_target(t);
    t.w = w; t.h = h;

    /* Zero-copy FBO attachment directly to SDL_TEXTUREACCESS_STATIC's underlying GL_TEXTURE_2D! */
    t.sdl_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    GLuint attach_tex = 0;
    if (t.sdl_tex) {
        float tw = 0.0f, th = 0.0f;
        if (SDL_GL_BindTexture(t.sdl_tex, &tw, &th) == 0 && tw >= 0.98f && tw <= 1.02f && th >= 0.98f && th <= 1.02f) {
            GLint bound = 0;
            gl.GetIntegerv(GLU_TEXTURE_BINDING_2D, &bound);
            SDL_GL_UnbindTexture(t.sdl_tex);
            if (bound > 0) {
                attach_tex = (GLuint)bound;
                t.direct_sdl_fbo = true;
            }
        }
    }

    if (!t.direct_sdl_fbo) {
        if (t.sdl_tex) SDL_DestroyTexture(t.sdl_tex);
        t.sdl_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!t.sdl_tex) return false;
        gl.GenTextures(1, &t.own_color_tex);
        gl.BindTexture(GLU_TEXTURE_2D, t.own_color_tex);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
        gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, w, h, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, NULL);
        attach_tex = t.own_color_tex;
    }

    gl.GenFramebuffers(1, &t.fbo);
    gl.BindFramebuffer(GLU_FRAMEBUFFER, t.fbo);
    gl.FramebufferTexture2D(GLU_FRAMEBUFFER, GLU_COLOR_ATTACHMENT0, GLU_TEXTURE_2D, attach_tex, 0);

    gl.GenRenderbuffers(1, &t.depth_rb);
    gl.BindRenderbuffer(GLU_RENDERBUFFER, t.depth_rb);
    gl.RenderbufferStorage(GLU_RENDERBUFFER, GLU_DEPTH_COMPONENT16, w, h);
    gl.FramebufferRenderbuffer(GLU_FRAMEBUFFER, GLU_DEPTH_ATTACHMENT, GLU_RENDERBUFFER, t.depth_rb);

    bool ok = (gl.CheckFramebufferStatus(GLU_FRAMEBUFFER) == GLU_FRAMEBUFFER_COMPLETE);
    if (!ok) {
        destroy_fbo_target(t);
        return false;
    }
    SDL_SetTextureBlendMode(t.sdl_tex, SDL_BLENDMODE_NONE);
    return true;
}

static GLuint get_gl_sprite_tex(SimSpriteId id, int dir4, int32_t *out_w, int32_t *out_h, int32_t *out_ax, int32_t *out_ay) {
    if (id < 0 || id >= SIM_SPR_COUNT) return 0;
    int d = dir4 & 3;
    const SimSprite *sp = sim_get_sprite_dir(id, d);
    if (!sp || sp->w <= 0 || sp->h <= 0 || !sp->argb32) return 0;
    if (out_w)  *out_w  = sp->w;
    if (out_h)  *out_h  = sp->h;
    if (out_ax) *out_ax = sp->anchor_x;
    if (out_ay) *out_ay = sp->anchor_y;
    if (!s_gl_spr_tex[id][d]) {
        size_t n = (size_t)sp->w * (size_t)sp->h;
        uint8_t *rgba = (uint8_t *)malloc(n * 4);
        if (!rgba) return 0;
        for (size_t i = 0; i < n; ++i) {
            uint32_t p = sp->argb32[i];
            rgba[i * 4 + 0] = (uint8_t)((p >> 16) & 0xFFu);
            rgba[i * 4 + 1] = (uint8_t)((p >> 8)  & 0xFFu);
            rgba[i * 4 + 2] = (uint8_t)(p & 0xFFu);
            rgba[i * 4 + 3] = (uint8_t)((p >> 24) & 0xFFu);
        }
        GLuint tid = 0;
        gl.GenTextures(1, &tid);
        gl.BindTexture(GLU_TEXTURE_2D, tid);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
        gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, sp->w, sp->h, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, rgba);
        free(rgba);
        s_gl_spr_tex[id][d] = tid;
    }
    return s_gl_spr_tex[id][d];
}

/* Smooth 3D heightfield matching links3d_render.c sample_height_3d exactly! */
static inline int active_gw(const GolfState *gs) {
    return (gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
}
static inline int active_gh(const GolfState *gs) {
    return (gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
}

static float sample_h3d(const GolfState *gs, float wx, float wy) {
    int gw = active_gw(gs), gh = active_gh(gs);
    if (wx >= 0.0f && wy >= 0.0f && wx <= (float)gw && wy <= (float)gh) {
        return (float)golf_get_ground_z_smooth(gs, wx, wy) / (float)FIXED_ONE;
    }
    float cx = clampf(wx, 0.0f, (float)gw);
    float cy = clampf(wy, 0.0f, (float)gh);
    float edge_h = (float)golf_get_ground_z_smooth(gs, cx, cy) / (float)FIXED_ONE;
    float dx = wx - cx, dy = wy - cy;
    float od = sqrtf(dx * dx + dy * dy);
    if (gs->theme == THEME_LA_PLAYA) {
        float dune = sinf(wx * 0.16f) * cosf(wy * 0.14f) * 9.0f +
                     ((od > 14.0f) ? (od - 14.0f) * 2.1f * (0.6f + 0.4f * sinf(wx * 0.21f + wy * 0.17f)) : 0.0f);
        return edge_h + dune * clampf(od / 5.0f, 0.0f, 1.0f);
    }
    return edge_h * expf(-od * 0.35f) - 2.2f * clampf(od / 3.0f, 0.0f, 1.0f);
}

static Vec3 sample_norm3d(const GolfState *gs, float wx, float wy) {
    const float eps = 0.28f;
    float hL = sample_h3d(gs, wx - eps, wy);
    float hR = sample_h3d(gs, wx + eps, wy);
    float hD = sample_h3d(gs, wx, wy - eps);
    float hU = sample_h3d(gs, wx, wy + eps);
    return normalize3(Vec3((hL - hR) / (2.0f * eps * 30.0f), (hD - hU) / (2.0f * eps * 30.0f), 1.0f));
}

static void theme_colors(CourseTheme theme, Vec3 &zen, Vec3 &mid, Vec3 &hor, Vec3 &fog, Vec3 &ridge) {
    if (theme == THEME_LA_PLAYA) {
        zen   = Vec3(0.11f, 0.35f, 0.67f);
        mid   = Vec3(0.32f, 0.57f, 0.81f);
        hor   = Vec3(0.95f, 0.84f, 0.67f);
        fog   = Vec3(0.91f, 0.80f, 0.65f);
        ridge = Vec3(0.67f, 0.43f, 0.31f);
    } else if (theme == THEME_VALKENVANIA) {
        zen   = Vec3(0.04f, 0.06f, 0.14f);
        mid   = Vec3(0.10f, 0.15f, 0.28f);
        hor   = Vec3(0.24f, 0.32f, 0.46f);
        fog   = Vec3(0.19f, 0.26f, 0.38f);
        ridge = Vec3(0.11f, 0.15f, 0.23f);
    } else {
        zen   = Vec3(0.11f, 0.36f, 0.72f);
        mid   = Vec3(0.33f, 0.61f, 0.87f);
        hor   = Vec3(0.84f, 0.92f, 0.98f);
        fog   = Vec3(0.76f, 0.87f, 0.95f);
        ridge = Vec3(0.33f, 0.46f, 0.60f);
    }
}

struct ClipVert {
    float cx, cy, cz, cw;
    float u, v;
    float r, g, b, a;
};

static inline float rz_to_ndc_z(float rz) {
    const float zn = 0.22f, zf = 145.0f;
    return ((zf + zn) / (zf - zn)) - (2.0f * zf * zn / ((zf - zn) * rz));
}

static bool project_gl(const GlUltraCamera *cam, int W, int H, float wx, float wy, float wz,
                       float *out_sx, float *out_sy, float *out_rz) {
    (void)H;
    float dx = wx - cam->cam_x;
    float dy = wy - cam->cam_y;
    float rz = dx * cam->fwd_x + dy * cam->fwd_y;
    if (rz < 0.24f) return false;
    float rx = dx * cam->rgt_x + dy * cam->rgt_y;
    float ry = (wz - cam->cam_z) / 30.0f;
    *out_sx = (float)W * 0.5f + (rx / rz) * cam->focal_px;
    *out_sy = cam->pitch_y_off - (ry / rz) * cam->focal_px;
    *out_rz = rz;
    return true;
}

static void push_screen_quad(ClipVert *vb, uint16_t *ib, int &vc, int &ic,
                             int W, int H, float x0, float y0, float x1, float y1, float rz,
                             float u0, float v0, float u1, float v1,
                             const Vec3 &c_top, const Vec3 &c_bot, float a_top, float a_bot) {
    float nz = rz_to_ndc_z(rz);
    float nx0 = (2.0f * x0 / (float)W - 1.0f) * rz;
    float nx1 = (2.0f * x1 / (float)W - 1.0f) * rz;
    float ny0 = (2.0f * y0 / (float)H - 1.0f) * rz;
    float ny1 = (2.0f * y1 / (float)H - 1.0f) * rz;
    float cz  = nz * rz;
    uint16_t base = (uint16_t)vc;
    vb[vc++] = { nx0, ny0, cz, rz, u0, v0, c_top.x, c_top.y, c_top.z, a_top };
    vb[vc++] = { nx1, ny0, cz, rz, u1, v0, c_top.x, c_top.y, c_top.z, a_top };
    vb[vc++] = { nx0, ny1, cz, rz, u0, v1, c_bot.x, c_bot.y, c_bot.z, a_bot };
    vb[vc++] = { nx1, ny1, cz, rz, u1, v1, c_bot.x, c_bot.y, c_bot.z, a_bot };
    ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
    ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 3); ib[ic++] = (uint16_t)(base + 2);
}

static void flush_clip_mesh(GLuint tex, const ClipVert *vb, int vc, const uint16_t *ib, int ic,
                            const Vec3 &fog_c, float fog_amt) {
    if (ic <= 0 || vc <= 0) return;
    gl.UseProgram(s_spr_prog.prog);
    gl.ActiveTexture(GLU_TEXTURE0);
    gl.BindTexture(GLU_TEXTURE_2D, tex);
    gl.Uniform1i(s_spr_prog.u_tex, 0);
    gl.Uniform3f(s_spr_prog.u_fog_col, fog_c.x, fog_c.y, fog_c.z);
    gl.Uniform1f(s_spr_prog.u_fog_amt, fog_amt);

    gl.BindBuffer(GLU_ARRAY_BUFFER, s_vbo);
    gl.BufferData(GLU_ARRAY_BUFFER, (GLsizeiptr)(vc * (int)sizeof(ClipVert)), vb, GLU_DYNAMIC_DRAW);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, s_ibo);
    gl.BufferData(GLU_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(ic * (int)sizeof(uint16_t)), ib, GLU_DYNAMIC_DRAW);

    gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_clip);
    gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_uv);
    gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_col);
    gl.VertexAttribPointer((GLuint)s_spr_prog.a_clip, 4, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)0);
    gl.VertexAttribPointer((GLuint)s_spr_prog.a_uv,   2, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)(4 * sizeof(float)));
    gl.VertexAttribPointer((GLuint)s_spr_prog.a_col,  4, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)(6 * sizeof(float)));

    gl.DrawElements(GLU_TRIANGLES, ic, GLU_UNSIGNED_SHORT, (const void *)0);

    gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_clip);
    gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_uv);
    gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_col);
}

static void render_sky_and_mountains_gl(const GolfState *gs, const GlUltraCamera *cam,
                                        int W, int H, float water_z, bool reflected, uint32_t tick) {
    Vec3 zen, mid, hor, fog, ridge;
    theme_colors(gs->theme, zen, mid, hor, fog, ridge);

    static ClipVert vb[1024];
    static uint16_t ib[1536];
    int vc = 0, ic = 0;

    float hor_y = cam->pitch_y_off;
    if (reflected) {
        /* Mirror horizon across water plane at far distance */
        float ry_w = (water_z - cam->cam_z) / 30.0f;
        hor_y = cam->pitch_y_off - (ry_w / 110.0f) * cam->focal_px;
    }

    gl.Disable(GLU_DEPTH_TEST);
    gl.DepthMask(GLU_FALSE);

    /* Sky Dome Gradient */
    if (!reflected) {
        float y_mid = hor_y * 0.54f;
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, 0.0f, (float)W, y_mid, 140.0f, 0, 0, 1, 1, zen, mid, 1.0f, 1.0f);
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, y_mid, (float)W, hor_y + 8.0f, 140.0f, 0, 0, 1, 1, mid, hor, 1.0f, 1.0f);
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, hor_y + 8.0f, (float)W, (float)H, 140.0f, 0, 0, 1, 1, hor, fog, 1.0f, 1.0f);
    } else {
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, 0.0f, (float)W, hor_y, 140.0f, 0, 0, 1, 1, fog, hor, 1.0f, 1.0f);
        float y_mid = hor_y + ((float)H - hor_y) * 0.45f;
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, hor_y, (float)W, y_mid, 140.0f, 0, 0, 1, 1, hor, mid, 1.0f, 1.0f);
        push_screen_quad(vb, ib, vc, ic, W, H, 0.0f, y_mid, (float)W, (float)H, 140.0f, 0, 0, 1, 1, mid, zen, 1.0f, 1.0f);
    }
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog, 0.0f);

    /* Radial Soft Sun / Moon Corona & Volumetric Drifting Cumulus Clouds */
    vc = 0; ic = 0;
    float yaw = atan2f(cam->fwd_y, cam->fwd_x);
    float sun_yaw = -2.25f;
    float d_ang = sun_yaw - yaw;
    while (d_ang >  (float)M_PI) d_ang -= 2.0f * (float)M_PI;
    while (d_ang < -(float)M_PI) d_ang += 2.0f * (float)M_PI;
    float sun_sx = (float)W * 0.5f + tanf(clampf(d_ang, -1.2f, 1.2f)) * cam->focal_px;
    float sun_off_y = (float)H * 0.24f;
    float sun_sy = reflected ? (hor_y + sun_off_y * 0.75f) : (hor_y - sun_off_y);
    Vec3 sun_c = (gs->theme == THEME_VALKENVANIA) ? Vec3(0.84f, 0.91f, 1.0f) : Vec3(1.0f, 0.95f, 0.78f);
    if (fabsf(d_ang) < 1.15f) {
        float r1 = (float)H * 0.22f, r2 = (float)H * 0.055f;
        push_screen_quad(vb, ib, vc, ic, W, H, sun_sx - r1, sun_sy - r1, sun_sx + r1, sun_sy + r1, 139.0f, 0, 0, 1, 1, sun_c, sun_c, 0.34f, 0.34f);
        push_screen_quad(vb, ib, vc, ic, W, H, sun_sx - r2, sun_sy - r2, sun_sx + r2, sun_sy + r2, 139.0f, 0, 0, 1, 1, Vec3(1.0f, 1.0f, 0.97f), sun_c, 0.96f, 0.96f);
    }

    Vec3 cloud_hi = (gs->theme == THEME_VALKENVANIA) ? Vec3(0.42f, 0.50f, 0.66f) : Vec3(1.0f, 0.99f, 0.97f);
    Vec3 cloud_lo = (gs->theme == THEME_VALKENVANIA) ? Vec3(0.24f, 0.30f, 0.44f) : (hor * 0.90f);
    for (int cl = 0; cl < 7; ++cl) {
        float c_ang = -3.0f + (float)cl * 0.92f + (float)tick * 0.00018f - yaw;
        while (c_ang >  (float)M_PI) c_ang -= 2.0f * (float)M_PI;
        while (c_ang < -(float)M_PI) c_ang += 2.0f * (float)M_PI;
        if (fabsf(c_ang) > 1.18f) continue;
        float csx = (float)W * 0.5f + tanf(c_ang) * cam->focal_px;
        float coff = ((0.14f + (float)(cl % 3) * 0.065f) * (float)H);
        float csy = reflected ? (hor_y + coff) : (hor_y - coff);
        float cw = (0.14f + (float)(cl & 1) * 0.05f) * (float)W;
        float ch = cw * 0.36f;
        for (int pf = -1; pf <= 1; ++pf) {
            float px = csx + (float)pf * cw * 0.36f;
            float py = csy + fabsf((float)pf) * ch * 0.16f;
            float pw = cw * (pf == 0 ? 0.68f : 0.52f);
            float ph = ch * (pf == 0 ? 0.72f : 0.54f);
            push_screen_quad(vb, ib, vc, ic, W, H, px - pw, py - ph, px + pw, py + ph, 138.5f, 0, 0, 1, 1,
                             reflected ? cloud_lo : cloud_hi, reflected ? cloud_hi : cloud_lo, 0.55f, 0.42f);
        }
    }
    flush_clip_mesh(s_soft_glow_tex ? s_soft_glow_tex : s_white_tex, vb, vc, ib, ic, fog, 0.0f);

    /* 2-Layer Panoramic 3D Mountain Ranges */
    vc = 0; ic = 0;
    const int SEGS = 64;
    for (int layer = 0; layer < 2; ++layer) {
        Vec3 rc_top = (layer == 0) ? (ridge * 0.92f + hor * 0.25f) : (ridge * 0.78f);
        Vec3 rc_bot = (layer == 0) ? (hor * 0.88f + ridge * 0.12f) : (hor * 0.65f + ridge * 0.35f);
        float h_mul = ((layer == 0) ? 0.135f : 0.082f) * (float)H;
        for (int s = 0; s < SEGS && vc + 4 < 1020; ++s) {
            float x0 = ((float)s / (float)SEGS) * (float)W;
            float x1 = ((float)(s + 1) / (float)SEGS) * (float)W;
            float a0 = yaw + (((float)s / (float)SEGS) - 0.5f) * 1.25f + (float)layer * 1.7f;
            float a1 = yaw + (((float)(s + 1) / (float)SEGS) - 0.5f) * 1.25f + (float)layer * 1.7f;
            float p0 = (0.45f + 0.32f * fabsf(sinf(a0 * 2.7f)) + 0.23f * fabsf(cosf(a0 * 6.1f + 0.8f))) * h_mul;
            float p1 = (0.45f + 0.32f * fabsf(sinf(a1 * 2.7f)) + 0.23f * fabsf(cosf(a1 * 6.1f + 0.8f))) * h_mul;
            uint16_t base = (uint16_t)vc;
            float rz = 136.0f - (float)layer * 2.0f;
            float cz = rz_to_ndc_z(rz) * rz;
            float nx0 = (2.0f * x0 / (float)W - 1.0f) * rz;
            float nx1 = (2.0f * x1 / (float)W - 1.0f) * rz;
            float y_pk0 = reflected ? (hor_y + p0) : (hor_y - p0);
            float y_pk1 = reflected ? (hor_y + p1) : (hor_y - p1);
            float ny_p0 = (2.0f * y_pk0 / (float)H - 1.0f) * rz;
            float ny_p1 = (2.0f * y_pk1 / (float)H - 1.0f) * rz;
            float ny_h  = (2.0f * (hor_y + (reflected ? -2.0f : 4.0f)) / (float)H - 1.0f) * rz;
            vb[vc++] = { nx0, ny_p0, cz, rz, 0, 0, rc_top.x, rc_top.y, rc_top.z, 1.0f };
            vb[vc++] = { nx1, ny_p1, cz, rz, 1, 0, rc_top.x, rc_top.y, rc_top.z, 1.0f };
            vb[vc++] = { nx0, ny_h,  cz, rz, 0, 1, rc_bot.x, rc_bot.y, rc_bot.z, 1.0f };
            vb[vc++] = { nx1, ny_h,  cz, rz, 1, 1, rc_bot.x, rc_bot.y, rc_bot.z, 1.0f };
            ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
            ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 3); ib[ic++] = (uint16_t)(base + 2);
        }
    }

    (void)tick;
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog, 0.0f);
    gl.DepthMask(GLU_TRUE);
    gl.Enable(GLU_DEPTH_TEST);
}

struct TerrainGLVert {
    float wx, wy, wz;
    float nx, ny, nz;
    float surf_id, shadow_ao, water_depth, grass_var;
};

static const int GL_NZ = 80;
static const int GL_NX = 92;
static TerrainGLVert s_gl_tverts[GL_NZ * GL_NX];
static uint16_t      s_gl_tidx[(GL_NZ - 1) * (GL_NX - 1) * 6];
static float         s_gl_rings[GL_NZ];
static bool          s_gl_mesh_init = false;

static void init_gl_terrain_rings() {
    if (s_gl_mesh_init) return;
    const float z0 = 0.30f, z1 = 122.0f;
    for (int iz = 0; iz < GL_NZ; ++iz) {
        float t = (float)iz / (float)(GL_NZ - 1);
        s_gl_rings[iz] = z0 * powf(z1 / z0, t);
    }
    int k = 0;
    for (int iz = 0; iz < GL_NZ - 1; ++iz) {
        for (int ix = 0; ix < GL_NX - 1; ++ix) {
            uint16_t i00 = (uint16_t)(iz * GL_NX + ix);
            uint16_t i10 = (uint16_t)(iz * GL_NX + ix + 1);
            uint16_t i01 = (uint16_t)((iz + 1) * GL_NX + ix);
            uint16_t i11 = (uint16_t)((iz + 1) * GL_NX + ix + 1);
            s_gl_tidx[k++] = i00; s_gl_tidx[k++] = i10; s_gl_tidx[k++] = i01;
            s_gl_tidx[k++] = i10; s_gl_tidx[k++] = i11; s_gl_tidx[k++] = i01;
        }
    }
    s_gl_mesh_init = true;
}

static float map_surf_to_shader_id(SurfaceType s) {
    switch (s) {
        case SURF_FAIRWAY:  return 1.0f;
        case SURF_GREEN:    return 2.0f;
        case SURF_SAND:     return 3.0f;
        case SURF_WATER:    return 4.0f;
        case SURF_TEE:      return 5.0f;
        case SURF_CARTPATH:
        case SURF_BRIDGE:   return 6.0f;
        default:            return 0.0f;
    }
}

static void render_terrain_mesh_gl(const GolfState *gs, const GlUltraCamera *cam,
                                   const uint8_t *shmap192, int W, int H,
                                   float water_z, bool reflected, uint32_t tick) {
    init_gl_terrain_rings();
    int gw = active_gw(gs), gh = active_gh(gs);
    float fov_over = cam->fov_tan * 1.12f;

    for (int iz = 0; iz < GL_NZ; ++iz) {
        float rz = s_gl_rings[iz];
        float bx = cam->cam_x + cam->fwd_x * rz;
        float by = cam->cam_y + cam->fwd_y * rz;
        for (int ix = 0; ix < GL_NX; ++ix) {
            float un = ((float)ix / (float)(GL_NX - 1)) * 2.0f - 1.0f;
            float rx = un * rz * fov_over;
            float wx = bx + cam->rgt_x * rx;
            float wy = by + cam->rgt_y * rx;
            float wz = sample_h3d(gs, wx, wy);
            Vec3 n = sample_norm3d(gs, wx, wy);

            SurfaceType dom = SURF_WATER;
            if (wx >= 0.0f && wy >= 0.0f && wx < (float)gw && wy < (float)gh) {
                dom = (SurfaceType)gs->grid[(int)wx][(int)wy].surface;
            } else if (gs->theme == THEME_LA_PLAYA) {
                dom = SURF_ROUGH;
            }

            float sh = 1.0f;
            if (shmap192 && wx >= 0.0f && wy >= 0.0f && wx < (float)gw && wy < (float)gh) {
                int sx_i = clampi((int)((wx / (float)gw) * 192.0f), 0, 191);
                int sy_i = clampi((int)((wy / (float)gh) * 192.0f), 0, 191);
                sh = 1.0f - ((float)shmap192[sy_i * 192 + sx_i] / 255.0f) * 0.52f;
            }

            /* Estimate shoreline water depth factor for foam & turquoise shelf */
            float w_depth = 0.0f;
            if (dom == SURF_WATER) {
                w_depth = 1.0f;
                int gx = (int)floorf(wx), gy = (int)floorf(wy);
                for (int oy = -1; oy <= 1; ++oy) {
                    for (int ox = -1; ox <= 1; ++ox) {
                        int nx = gx + ox, ny = gy + oy;
                        if (nx >= 0 && nx < gw && ny >= 0 && ny < gh && gs->grid[nx][ny].surface != SURF_WATER) {
                            float dx = wx - ((float)nx + 0.5f), dy = wy - ((float)ny + 0.5f);
                            float d = clampf((sqrtf(dx * dx + dy * dy) - 0.5f) * 1.3f, 0.0f, 1.0f);
                            if (d < w_depth) w_depth = d;
                        }
                    }
                }
            }

            TerrainGLVert &tv = s_gl_tverts[iz * GL_NX + ix];
            tv.wx = wx; tv.wy = wy; tv.wz = wz;
            tv.nx = n.x; tv.ny = n.y; tv.nz = n.z;
            tv.surf_id = map_surf_to_shader_id(dom);
            tv.shadow_ao = sh;
            tv.water_depth = w_depth;
            tv.grass_var = 0.0f;
        }
    }

    Vec3 zen, mid, hor, fog, ridge;
    theme_colors(gs->theme, zen, mid, hor, fog, ridge);

    gl.UseProgram(s_terr_prog.prog);
    gl.Uniform3f(s_terr_prog.u_cam_pos, cam->cam_x, cam->cam_y, cam->cam_z);
    gl.Uniform2f(s_terr_prog.u_cam_fwd, cam->fwd_x, cam->fwd_y);
    gl.Uniform2f(s_terr_prog.u_cam_rgt, cam->rgt_x, cam->rgt_y);
    gl.Uniform4f(s_terr_prog.u_proj, cam->focal_px, cam->pitch_y_off, (float)W, (float)H);
    gl.Uniform1f(s_terr_prog.u_time, (float)tick / 60.0f);
    gl.Uniform1f(s_terr_prog.u_theme, (float)((int)gs->theme));
    gl.Uniform3f(s_terr_prog.u_fog_col, fog.x, fog.y, fog.z);
    gl.Uniform3f(s_terr_prog.u_sky_hor, hor.x, hor.y, hor.z);
    gl.Uniform1f(s_terr_prog.u_is_refl, reflected ? 1.0f : 0.0f);
    gl.Uniform1f(s_terr_prog.u_water_z, water_z);

    gl.ActiveTexture(GLU_TEXTURE1);
    gl.BindTexture(GLU_TEXTURE_2D, s_refl_tex ? s_refl_tex : s_white_tex);
    gl.Uniform1i(s_terr_prog.u_refl_tex, 1);

    gl.BindBuffer(GLU_ARRAY_BUFFER, s_vbo);
    gl.BufferData(GLU_ARRAY_BUFFER, (GLsizeiptr)sizeof(s_gl_tverts), s_gl_tverts, GLU_DYNAMIC_DRAW);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, s_ibo);
    gl.BufferData(GLU_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof(s_gl_tidx), s_gl_tidx, GLU_DYNAMIC_DRAW);

    gl.EnableVertexAttribArray((GLuint)s_terr_prog.a_pos);
    gl.EnableVertexAttribArray((GLuint)s_terr_prog.a_norm);
    gl.EnableVertexAttribArray((GLuint)s_terr_prog.a_surf);
    gl.VertexAttribPointer((GLuint)s_terr_prog.a_pos,  3, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(TerrainGLVert), (const void *)0);
    gl.VertexAttribPointer((GLuint)s_terr_prog.a_norm, 3, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(TerrainGLVert), (const void *)(3 * sizeof(float)));
    gl.VertexAttribPointer((GLuint)s_terr_prog.a_surf, 4, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(TerrainGLVert), (const void *)(6 * sizeof(float)));

    gl.DrawElements(GLU_TRIANGLES, (GL_NZ - 1) * (GL_NX - 1) * 6, GLU_UNSIGNED_SHORT, (const void *)0);

    gl.DisableVertexAttribArray((GLuint)s_terr_prog.a_pos);
    gl.DisableVertexAttribArray((GLuint)s_terr_prog.a_norm);
    gl.DisableVertexAttribArray((GLuint)s_terr_prog.a_surf);
    gl.ActiveTexture(GLU_TEXTURE0);
}

/* Hardware Z-Buffered 3D Swaying Foreground Grass Blades & Rough Fescue Tufts! */
static void render_foreground_grass_blades_gl(const GolfState *gs, const GlUltraCamera *cam,
                                              int W, int H, uint32_t tick) {
    int gw = active_gw(gs), gh = active_gh(gs);
    Vec3 zen, mid, hor, fog, ridge;
    theme_colors(gs->theme, zen, mid, hor, fog, ridge);

    static ClipVert vb[1800];
    static uint16_t ib[1800];
    int vc = 0, ic = 0;

    float t_sec = (float)tick / 60.0f;
    float wind_mph = (float)gs->wind.speed / (float)FIXED_ONE;
    float gust = 0.04f + clampf(wind_mph * 0.005f, 0.0f, 0.11f);

    int c_gx = (int)floorf(cam->cam_x), c_gy = (int)floorf(cam->cam_y);
    for (int dy = -8; dy <= 8; ++dy) {
        for (int dx = -8; dx <= 8; ++dx) {
            int gx = c_gx + dx, gy = c_gy + dy;
            if (gx < 0 || gx >= gw || gy < 0 || gy >= gh) continue;
            SurfaceType sf = (SurfaceType)gs->grid[gx][gy].surface;
            if (sf != SURF_ROUGH && sf != SURF_FAIRWAY) continue;
            int blades = (sf == SURF_ROUGH) ? 9 : 3;
            for (int b = 0; b < blades && vc + 3 < 1790; ++b) {
                uint32_t h = (uint32_t)(gx * 73856093 ^ gy * 19349663 ^ b * 83492791);
                float ox = ((float)(h & 255u) / 255.0f);
                float oy = ((float)((h >> 8) & 255u) / 255.0f);
                float wx = (float)gx + ox;
                float wy = (float)gy + oy;
                float pdx = wx - cam->cam_x, pdy = wy - cam->cam_y;
                float rz = pdx * cam->fwd_x + pdy * cam->fwd_y;
                if (rz < 0.45f || rz > 7.8f) continue;
                float rx = pdx * cam->rgt_x + pdy * cam->rgt_y;
                if (fabsf(rx) > rz * cam->fov_tan * 1.05f) continue;

                float gz = sample_h3d(gs, wx, wy);
                float bh = (sf == SURF_ROUGH) ? (2.2f + ((float)((h >> 16) & 31u) / 31.0f) * 2.4f) : 0.95f;
                float sway = sinf(t_sec * 2.6f + wx * 1.9f + wy * 1.4f) * gust * ((sf == SURF_ROUGH) ? 1.0f : 0.35f);

                float sx0, sy0, rz0, sx1, sy1, rz1;
                if (!project_gl(cam, W, H, wx, wy, gz, &sx0, &sy0, &rz0)) continue;
                if (!project_gl(cam, W, H, wx + cam->rgt_x * sway, wy + cam->rgt_y * sway, gz + bh, &sx1, &sy1, &rz1)) continue;

                float hw = clampf((cam->focal_px / rz0) * ((sf == SURF_ROUGH) ? 0.014f : 0.009f), 1.0f, 4.5f);
                Vec3 c_base, c_tip;
                if (gs->theme == THEME_LA_PLAYA) {
                    c_base = (sf == SURF_ROUGH) ? Vec3(0.46f, 0.43f, 0.25f) : Vec3(0.28f, 0.50f, 0.20f);
                    c_tip  = (sf == SURF_ROUGH) ? Vec3(0.76f, 0.69f, 0.42f) : Vec3(0.44f, 0.70f, 0.30f);
                } else if (gs->theme == THEME_VALKENVANIA) {
                    c_base = Vec3(0.11f, 0.19f, 0.14f);
                    c_tip  = Vec3(0.25f, 0.40f, 0.29f);
                } else {
                    c_base = (sf == SURF_ROUGH) ? Vec3(0.13f, 0.34f, 0.11f) : Vec3(0.22f, 0.55f, 0.17f);
                    c_tip  = (sf == SURF_ROUGH) ? Vec3(0.38f, 0.66f, 0.24f) : Vec3(0.42f, 0.80f, 0.30f);
                }
                float fade = 1.0f - clampf((rz0 - 5.2f) / 2.6f, 0.0f, 1.0f);
                float cz = rz_to_ndc_z(rz0) * rz0;
                uint16_t base = (uint16_t)vc;
                vb[vc++] = { (2.0f * (sx0 - hw) / (float)W - 1.0f) * rz0, (2.0f * sy0 / (float)H - 1.0f) * rz0, cz, rz0, 0, 1, c_base.x, c_base.y, c_base.z, fade };
                vb[vc++] = { (2.0f * (sx0 + hw) / (float)W - 1.0f) * rz0, (2.0f * sy0 / (float)H - 1.0f) * rz0, cz, rz0, 1, 1, c_base.x, c_base.y, c_base.z, fade };
                vb[vc++] = { (2.0f * sx1 / (float)W - 1.0f) * rz0,        (2.0f * sy1 / (float)H - 1.0f) * rz0, cz, rz0, 0.5f, 0, c_tip.x, c_tip.y, c_tip.z, fade };
                ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
            }
        }
    }
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog, 0.0f);
}

static int world_ang_to_cam_dir4(const GlUltraCamera *cam, uint8_t world_angle) {
    float rad = ((float)world_angle / 256.0f) * 2.0f * (float)M_PI;
    float wx = cosf(rad), wy = sinf(rad);
    float df = wx * cam->fwd_x + wy * cam->fwd_y;
    float dr = wx * cam->rgt_x + wy * cam->rgt_y;
    if (df < 0.0f) return (dr >= 0.0f) ? 0 : 1;
    return (dr < 0.0f) ? 2 : 3;
}

static void draw_single_gl_billboard(const GlUltraCamera *cam, int W, int H,
                                     SimSpriteId sid, int dir4,
                                     float wx, float wy, float wz, float denom,
                                     float sway_px, bool reflected, float water_z,
                                     const Vec3 &fog_c) {
    if (reflected && wz < water_z - 0.5f) return;
    float draw_wz = reflected ? (2.0f * water_z - wz) : wz;
    float sx, sy, rz;
    if (!project_gl(cam, W, H, wx, wy, draw_wz, &sx, &sy, &rz)) return;
    if (rz > 96.0f) return;

    int32_t sw = 0, sh = 0, sax = 0, say = 0;
    GLuint tex = get_gl_sprite_tex(sid, dir4, &sw, &sh, &sax, &say);
    if (!tex || sw <= 0 || sh <= 0) return;

    float scale = (cam->focal_px / rz) / denom;
    float dw = (float)sw * scale;
    float dh = (float)sh * scale;
    float x0 = sx - (float)sax * scale;
    float x1 = x0 + dw;
    float y0, y1;
    if (!reflected) {
        y0 = sy - (float)say * scale;
        y1 = y0 + dh;
    } else {
        /* Upside-down mirror reflection below water surface! */
        y1 = sy + (float)say * scale;
        y0 = y1 - dh;
        y0 = sy; y1 = sy + dh * 0.88f;
    }
    if (x1 < -32.0f || x0 > (float)W + 32.0f || y1 < -32.0f || y0 > (float)H + 32.0f) return;

    float fog_t = clampf((rz - 24.0f) / 86.0f, 0.0f, 0.86f);
    fog_t *= fog_t;

    ClipVert vb[4];
    uint16_t ib[6] = { 0, 1, 2, 1, 3, 2 };
    float cz = rz_to_ndc_z(rz) * rz;
    float nx0_top = (2.0f * (x0 + sway_px) / (float)W - 1.0f) * rz;
    float nx1_top = (2.0f * (x1 + sway_px) / (float)W - 1.0f) * rz;
    float nx0_bot = (2.0f * x0 / (float)W - 1.0f) * rz;
    float nx1_bot = (2.0f * x1 / (float)W - 1.0f) * rz;
    float ny0 = (2.0f * y0 / (float)H - 1.0f) * rz;
    float ny1 = (2.0f * y1 / (float)H - 1.0f) * rz;
    float v_top = reflected ? 1.0f : 0.0f;
    float v_bot = reflected ? 0.0f : 1.0f;
    float alpha = reflected ? 0.82f : 1.0f;

    vb[0] = { nx0_top, ny0, cz, rz, 0.0f, v_top, 1.0f, 1.0f, 1.0f, alpha };
    vb[1] = { nx1_top, ny0, cz, rz, 1.0f, v_top, 1.0f, 1.0f, 1.0f, alpha };
    vb[2] = { nx0_bot, ny1, cz, rz, 0.0f, v_bot, 0.94f, 0.95f, 0.96f, alpha };
    vb[3] = { nx1_bot, ny1, cz, rz, 1.0f, v_bot, 0.94f, 0.95f, 0.96f, alpha };

    flush_clip_mesh(tex, vb, 4, ib, 6, fog_c, fog_t);
}

/* Hardware Z-Buffered 3D Fluttering Cloth Flagstick & Recessed White Cup! */
static void render_3d_flagstick_gl(const GolfState *gs, const GlUltraCamera *cam,
                                   int W, int H, int pgx, int pgy, bool active_hole,
                                   uint32_t tick, const Vec3 &fog_c) {
    float wx = (float)pgx + 0.5f;
    float wy = (float)pgy + 0.5f;
    float gz = sample_h3d(gs, wx, wy);
    float sx, sy, rz;
    if (!project_gl(cam, W, H, wx, wy, gz, &sx, &sy, &rz) || rz > 96.0f) return;

    ClipVert vb[32];
    uint16_t ib[48];
    int vc = 0, ic = 0;

    float pole_h_w = active_hole ? 28.0f : 22.0f;
    float tsx, tsy, trz;
    if (!project_gl(cam, W, H, wx, wy, gz + pole_h_w, &tsx, &tsy, &trz)) return;

    /* Recessed dark cup interior + white PVC cup liner ellipse */
    float cup_rx = clampf((cam->focal_px / rz) * 0.058f, 2.0f, 24.0f);
    float cup_ry = cup_rx * 0.42f;
    push_screen_quad(vb, ib, vc, ic, W, H, sx - cup_rx, sy - cup_ry, sx + cup_rx, sy + cup_ry,
                     fmaxf(0.25f, rz - 0.02f), 0, 0, 1, 1, Vec3(0.92f, 0.95f, 0.98f), Vec3(0.08f, 0.11f, 0.09f), 0.95f, 0.95f);

    /* Tapered fiberglass pole */
    float pw = clampf((cam->focal_px / rz) * 0.015f, 1.2f, 5.0f);
    push_screen_quad(vb, ib, vc, ic, W, H, sx - pw, tsy, sx + pw, sy,
                     fmaxf(0.25f, rz - 0.03f), 0, 0, 1, 1, Vec3(0.97f, 0.97f, 0.99f), Vec3(0.84f, 0.86f, 0.90f), 1.0f, 1.0f);

    /* 4-Segment Vertex-Wave Fluttering Cloth Pennant! */
    float fw = clampf((sy - tsy) * 0.44f, 7.0f, 74.0f);
    float fh = clampf((sy - tsy) * 0.25f, 5.0f, 42.0f);
    float t_sec = (float)tick / 60.0f;
    Vec3 fc_hi = active_hole ? Vec3(0.96f, 0.20f, 0.18f) : Vec3(0.96f, 0.78f, 0.22f);
    Vec3 fc_lo = active_hole ? Vec3(0.72f, 0.10f, 0.10f) : Vec3(0.76f, 0.58f, 0.12f);
    float rzf = fmaxf(0.25f, rz - 0.04f);
    float cz  = rz_to_ndc_z(rzf) * rzf;
    for (int s = 0; s < 4; ++s) {
        float u0 = (float)s * 0.25f, u1 = (float)(s + 1) * 0.25f;
        float w0 = sinf(t_sec * 7.5f - u0 * 4.5f) * (u0 * fh * 0.24f);
        float w1 = sinf(t_sec * 7.5f - u1 * 4.5f) * (u1 * fh * 0.24f);
        float shade = 0.88f + 0.14f * cosf(t_sec * 7.5f - u0 * 4.5f);
        Vec3 c0 = fc_hi * shade, c1 = fc_lo * shade;
        float x_a = sx + pw + fw * u0, x_b = sx + pw + fw * u1;
        float y_t0 = tsy + 2.0f + w0 + u0 * fh * 0.12f;
        float y_b0 = tsy + 2.0f + fh * (1.0f - u0 * 0.18f) + w0;
        float y_t1 = tsy + 2.0f + w1 + u1 * fh * 0.12f;
        float y_b1 = tsy + 2.0f + fh * (1.0f - u1 * 0.18f) + w1;
        uint16_t base = (uint16_t)vc;
        vb[vc++] = { (2.0f * x_a / (float)W - 1.0f) * rzf, (2.0f * y_t0 / (float)H - 1.0f) * rzf, cz, rzf, u0, 0, c0.x, c0.y, c0.z, 0.98f };
        vb[vc++] = { (2.0f * x_b / (float)W - 1.0f) * rzf, (2.0f * y_t1 / (float)H - 1.0f) * rzf, cz, rzf, u1, 0, c0.x, c0.y, c0.z, 0.98f };
        vb[vc++] = { (2.0f * x_a / (float)W - 1.0f) * rzf, (2.0f * y_b0 / (float)H - 1.0f) * rzf, cz, rzf, u0, 1, c1.x, c1.y, c1.z, 0.98f };
        vb[vc++] = { (2.0f * x_b / (float)W - 1.0f) * rzf, (2.0f * y_b1 / (float)H - 1.0f) * rzf, cz, rzf, u1, 1, c1.x, c1.y, c1.z, 0.98f };
        ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
        ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 3); ib[ic++] = (uint16_t)(base + 2);
    }

    float fog_t = clampf((rz - 26.0f) / 88.0f, 0.0f, 0.80f);
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog_c, fog_t * fog_t);
}

static void render_scene_entities_gl(const GolfState *gs, const GlUltraCamera *cam,
                                     int W, int H, float water_z, bool reflected, uint32_t tick) {
    int gw = active_gw(gs), gh = active_gh(gs);
    Vec3 zen, mid, hor, fog, ridge;
    theme_colors(gs->theme, zen, mid, hor, fog, ridge);

    float anim_t = (float)tick * 0.045f;
    float wind_f = (float)gs->wind.speed / (float)FIXED_ONE;
    if (wind_f < 2.0f) wind_f = 4.5f;

    bool ch_drawn = false, bm_drawn = false;
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            FeatureType f = (FeatureType)gs->grid[gx][gy].feature;
            if (f == FEAT_NONE) continue;

            /* In reflection pass, only reflect shoreline landmarks & tall trees within 55 tiles */
            float wx = (float)gx + 0.5f, wy = (float)gy + 0.5f;
            float dx = wx - cam->cam_x, dy = wy - cam->cam_y;
            float rz_est = dx * cam->fwd_x + dy * cam->fwd_y;
            if (rz_est < 0.7f || rz_est > (reflected ? 62.0f : 94.0f)) continue;

            if (f == FEAT_CLUBHOUSE) {
                if (ch_drawn) continue;
                ch_drawn = true;
                float cwx = (float)gs->clubhouse_gx + 1.5f;
                float cwy = (float)gs->clubhouse_gy + 1.5f;
                int cdir = world_ang_to_cam_dir4(cam, (uint8_t)(golf_tile_get_dir4(gs->grid[gs->clubhouse_gx][gs->clubhouse_gy].variant) * 64));
                draw_single_gl_billboard(cam, W, H, (gs->theme == THEME_VALKENVANIA) ? SIM_SPR_CASTLE : SIM_SPR_CLUBHOUSE,
                                         cdir, cwx, cwy, sample_h3d(gs, cwx, cwy), 72.0f, 0.0f, reflected, water_z, fog);
                continue;
            }

            uint8_t raw_v = gs->grid[gx][gy].variant;
            SimSpriteId sid = gpu_feature_to_sprite(f, raw_v, gs->theme);
            if (f == FEAT_WINDMILL) {
                int wm_step = (int)((tick * (3 + (int)(wind_f * 0.4f))) / 14) & (SIM_SPR_WINDMILL_FRAMES - 1);
                sid = (SimSpriteId)(SIM_SPR_WINDMILL_0 + wm_step);
            }
            int dir4 = world_ang_to_cam_dir4(cam, (uint8_t)(golf_tile_get_dir4(raw_v) * 64));
            float denom = (f == FEAT_RESORT_HOTEL || f == FEAT_DRIVING_RANGE || f == FEAT_TENNIS_COURT ||
                           f == FEAT_MARINA || f == FEAT_GRANDSTAND) ? 78.0f :
                          ((f == FEAT_PRO_SHOP || f == FEAT_CADDY_SHACK || f == FEAT_SNACK_SHACK ||
                            f == FEAT_POOL_CABANA || f == FEAT_CHAPEL || f == FEAT_STONEHENGE ||
                            f == FEAT_LIGHTHOUSE || f == FEAT_TV_TOWER || f == FEAT_WINDMILL ||
                            f == FEAT_FESTIVAL_TENT) ? 84.0f :
                           ((f == FEAT_CART) ? 138.0f : 92.0f));

            float sway_px = 0.0f;
            if (!reflected && (f == FEAT_PINE || f == FEAT_OAK || f == FEAT_PALM || f == FEAT_FLOWERING ||
                               f == FEAT_DESERT_PALM || f == FEAT_JOSHUA_TREE || f == FEAT_DEAD_TREE || f == FEAT_AUTUMN_TREE)) {
                sway_px = sinf(anim_t * 1.15f + (float)gx * 0.42f + (float)gy * 0.31f) * (2.6f / fmaxf(1.0f, rz_est * 0.14f));
            }
            draw_single_gl_billboard(cam, W, H, sid, dir4, wx, wy, sample_h3d(gs, wx, wy),
                                     denom, sway_px, reflected, water_z, fog);
            if (!reflected && f == FEAT_FOUNTAIN && s_soft_glow_tex) {
                float fsx, fsy, frz;
                float fgz = sample_h3d(gs, wx, wy);
                if (project_gl(cam, W, H, wx, wy, fgz + 8.0f, &fsx, &fsy, &frz) && frz < 75.0f) {
                    ClipVert fvb[8]; uint16_t fib[12]; int fvc = 0, fic = 0;
                    float pr = clampf((cam->focal_px / frz) * 0.26f, 4.0f, 56.0f);
                    float ph = pr * (1.55f + 0.22f * sinf(anim_t * 2.4f + (float)gx));
                    push_screen_quad(fvb, fib, fvc, fic, W, H, fsx - pr * 0.35f, fsy - ph, fsx + pr * 0.35f, fsy,
                                     fmaxf(0.25f, frz - 0.05f), 0, 0, 1, 1, Vec3(0.92f, 0.98f, 1.0f), Vec3(0.78f, 0.94f, 1.0f), 0.85f, 0.45f);
                    push_screen_quad(fvb, fib, fvc, fic, W, H, fsx - pr, fsy - ph * 0.55f, fsx + pr, fsy + pr * 0.25f,
                                     fmaxf(0.25f, frz - 0.04f), 0, 0, 1, 1, Vec3(0.88f, 0.97f, 1.0f), Vec3(0.82f, 0.95f, 1.0f), 0.42f, 0.20f);
                    flush_clip_mesh(s_soft_glow_tex, fvb, fvc, fib, fic, fog, clampf((frz - 24.0f) / 86.0f, 0.0f, 0.8f));
                }
            }
        }
    }

    if (gs->theme == THEME_LA_PLAYA && gs->has_festival && !bm_drawn) {
        float bwx = (float)gs->festival_gx + 0.5f, bwy = (float)gs->festival_gy + 0.5f;
        draw_single_gl_billboard(cam, W, H, SIM_SPR_BURNING_MAN, 0, bwx, bwy, sample_h3d(gs, bwx, bwy),
                                 68.0f, 0.0f, reflected, water_z, fog);
    }

    if (reflected) return;

    /* Hole 1..N 3D Flagsticks with Fluttering Cloth Pennants */
    int n_h = (gs->hole_count > 1) ? gs->hole_count : 1;
    for (int h = 0; h < n_h; ++h) {
        int pgx = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
        int pgy = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
        if (pgx < 0 || pgx >= gw || pgy < 0 || pgy >= gh) continue;
        bool is_act = (gs->hole_count <= 1) || (h == gs->current_hole);
        render_3d_flagstick_gl(gs, cam, W, H, pgx, pgy, is_act, tick, fog);
    }

#if !defined(GBA_BUILD)
    float p_bx = (float)gs->ball.x / (float)FIXED_ONE;
    float p_by = (float)gs->ball.y / (float)FIXED_ONE;
    for (int i = 0; i < MAX_SIM_GUESTS; ++i) {
        if (!gs->guests[i].active) continue;
        float wx = (float)gs->guests[i].x / (float)FIXED_ONE;
        float wy = (float)gs->guests[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 25.0f) continue;
        if (ddx * cam->fwd_x + ddy * cam->fwd_y < 14.0f && fabsf(ddx * cam->rgt_x + ddy * cam->rgt_y) < 2.8f) continue;
        draw_single_gl_billboard(cam, W, H, (SimSpriteId)(SIM_SPR_GUEST_0 + (gs->guests[i].sprite_idx & 31u)),
                                 world_ang_to_cam_dir4(cam, gs->guests[i].facing_angle),
                                 wx, wy, sample_h3d(gs, wx, wy), 96.0f, 0.0f, false, water_z, fog);
    }
    for (int i = 0; i < MAX_SIM_CARTS; ++i) {
        if (!gs->sim_carts[i].active) continue;
        float wx = (float)gs->sim_carts[i].x / (float)FIXED_ONE;
        float wy = (float)gs->sim_carts[i].y / (float)FIXED_ONE;
        float ddx = wx - p_bx, ddy = wy - p_by;
        if (ddx * ddx + ddy * ddy < 36.0f) continue;
        draw_single_gl_billboard(cam, W, H, (SimSpriteId)(SIM_SPR_GOLF_CART_0 + (gs->sim_carts[i].variant & 31u)),
                                 world_ang_to_cam_dir4(cam, gs->sim_carts[i].facing_angle),
                                 wx, wy, sample_h3d(gs, wx, wy), 138.0f, 0.0f, false, water_z, fog);
    }
#endif
}

} /* anonymous namespace */

extern "C" bool gl_ultra_init(SDL_Renderer *renderer) {
    if (s_gl_ready) return true;
    if (!renderer) return false;
    {
        static bool s_disabled_checked = false, s_disabled = false;
        if (!s_disabled_checked) {
            s_disabled_checked = true;
            const char *ev = SDL_getenv("DUFFER_GL_ULTRA");
            s_disabled = !(ev && ev[0] == '1'); /* Experimental GLSL path: opt-in only */
        }
        if (s_disabled) return false;
    }

    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(renderer, &info) != 0 || !info.name) return false;
    if (strncmp(info.name, "opengl", 6) != 0) return false;
    if (!SDL_GL_GetCurrentContext()) return false;

    bool ok = true;
    ok = ok && load_proc(gl.GetString,               "glGetString");
    ok = ok && load_proc(gl.GetIntegerv,             "glGetIntegerv");
    ok = ok && load_proc(gl.IsEnabled,               "glIsEnabled");
    ok = ok && load_proc(gl.Enable,                  "glEnable");
    ok = ok && load_proc(gl.Disable,                 "glDisable");
    ok = ok && load_proc(gl.DepthFunc,               "glDepthFunc");
    ok = ok && load_proc(gl.DepthMask,               "glDepthMask");
    ok = ok && load_proc(gl.BlendFunc,               "glBlendFunc");
    ok = ok && load_proc(gl.Viewport,                "glViewport");
    ok = ok && load_proc(gl.ClearColor,              "glClearColor");
    ok = ok && load_proc(gl.Clear,                   "glClear");
    ok = ok && load_proc(gl.ActiveTexture,           "glActiveTexture", "glActiveTextureARB");
    ok = ok && load_proc(gl.GenTextures,             "glGenTextures");
    ok = ok && load_proc(gl.DeleteTextures,          "glDeleteTextures");
    ok = ok && load_proc(gl.BindTexture,             "glBindTexture");
    ok = ok && load_proc(gl.TexParameteri,           "glTexParameteri");
    ok = ok && load_proc(gl.TexImage2D,              "glTexImage2D");
    ok = ok && load_proc(gl.ReadPixels,              "glReadPixels");
    ok = ok && load_proc(gl.GenBuffers,              "glGenBuffers", "glGenBuffersARB");
    ok = ok && load_proc(gl.DeleteBuffers,           "glDeleteBuffers", "glDeleteBuffersARB");
    ok = ok && load_proc(gl.BindBuffer,              "glBindBuffer", "glBindBufferARB");
    ok = ok && load_proc(gl.BufferData,              "glBufferData", "glBufferDataARB");
    ok = ok && load_proc(gl.CreateShader,            "glCreateShader");
    ok = ok && load_proc(gl.DeleteShader,            "glDeleteShader");
    ok = ok && load_proc(gl.ShaderSource,            "glShaderSource");
    ok = ok && load_proc(gl.CompileShader,           "glCompileShader");
    ok = ok && load_proc(gl.GetShaderiv,             "glGetShaderiv");
    ok = ok && load_proc(gl.GetShaderInfoLog,        "glGetShaderInfoLog");
    ok = ok && load_proc(gl.CreateProgram,           "glCreateProgram");
    ok = ok && load_proc(gl.DeleteProgram,           "glDeleteProgram");
    ok = ok && load_proc(gl.AttachShader,            "glAttachShader");
    ok = ok && load_proc(gl.LinkProgram,             "glLinkProgram");
    ok = ok && load_proc(gl.GetProgramiv,            "glGetProgramiv");
    ok = ok && load_proc(gl.GetProgramInfoLog,       "glGetProgramInfoLog");
    ok = ok && load_proc(gl.UseProgram,              "glUseProgram");
    ok = ok && load_proc(gl.GetAttribLocation,       "glGetAttribLocation");
    ok = ok && load_proc(gl.GetUniformLocation,      "glGetUniformLocation");
    ok = ok && load_proc(gl.EnableVertexAttribArray, "glEnableVertexAttribArray");
    ok = ok && load_proc(gl.DisableVertexAttribArray,"glDisableVertexAttribArray");
    ok = ok && load_proc(gl.VertexAttribPointer,     "glVertexAttribPointer");
    ok = ok && load_proc(gl.Uniform1i,               "glUniform1i");
    ok = ok && load_proc(gl.Uniform1f,               "glUniform1f");
    ok = ok && load_proc(gl.Uniform2f,               "glUniform2f");
    ok = ok && load_proc(gl.Uniform3f,               "glUniform3f");
    ok = ok && load_proc(gl.Uniform4f,               "glUniform4f");
    ok = ok && load_proc(gl.DrawElements,            "glDrawElements");
    ok = ok && load_proc(gl.DrawArrays,              "glDrawArrays");
    ok = ok && load_proc(gl.GenFramebuffers,         "glGenFramebuffers", "glGenFramebuffersEXT");
    ok = ok && load_proc(gl.DeleteFramebuffers,      "glDeleteFramebuffers", "glDeleteFramebuffersEXT");
    ok = ok && load_proc(gl.BindFramebuffer,         "glBindFramebuffer", "glBindFramebufferEXT");
    ok = ok && load_proc(gl.FramebufferTexture2D,    "glFramebufferTexture2D", "glFramebufferTexture2DEXT");
    ok = ok && load_proc(gl.CheckFramebufferStatus,  "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
    ok = ok && load_proc(gl.GenRenderbuffers,        "glGenRenderbuffers", "glGenRenderbuffersEXT");
    ok = ok && load_proc(gl.DeleteRenderbuffers,     "glDeleteRenderbuffers", "glDeleteRenderbuffersEXT");
    ok = ok && load_proc(gl.BindRenderbuffer,        "glBindRenderbuffer", "glBindRenderbufferEXT");
    ok = ok && load_proc(gl.RenderbufferStorage,     "glRenderbufferStorage", "glRenderbufferStorageEXT");
    ok = ok && load_proc(gl.FramebufferRenderbuffer, "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT");
    if (!ok) return false;

    gl.EnableClientState = NULL;
    gl.DisableClientState = NULL;
    if (strncmp(info.name, "opengles", 8) != 0) {
        load_proc(gl.EnableClientState,  "glEnableClientState");
        load_proc(gl.DisableClientState, "glDisableClientState");
    }

    const char *ver_str = reinterpret_cast<const char *>(gl.GetString(GLU_VERSION));
    s_is_gles = (ver_str && (strstr(ver_str, "OpenGL ES") != NULL)) || (strncmp(info.name, "opengles", 8) == 0);

    SavedGLState saved = save_gl_state();

    s_terr_prog.prog = link_program(TERRAIN_VS, TERRAIN_FS);
    s_spr_prog.prog  = link_program(SPRITE_VS, SPRITE_FS);
    if (!s_terr_prog.prog || !s_spr_prog.prog) {
        if (s_terr_prog.prog) gl.DeleteProgram(s_terr_prog.prog);
        if (s_spr_prog.prog)  gl.DeleteProgram(s_spr_prog.prog);
        restore_gl_state(saved);
        return false;
    }

    s_terr_prog.a_pos       = gl.GetAttribLocation(s_terr_prog.prog,  "a_pos");
    s_terr_prog.a_norm      = gl.GetAttribLocation(s_terr_prog.prog,  "a_norm");
    s_terr_prog.a_surf      = gl.GetAttribLocation(s_terr_prog.prog,  "a_surf");
    s_terr_prog.u_cam_pos   = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_pos");
    s_terr_prog.u_cam_fwd   = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_fwd");
    s_terr_prog.u_cam_rgt   = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_rgt");
    s_terr_prog.u_proj      = gl.GetUniformLocation(s_terr_prog.prog, "u_proj");
    s_terr_prog.u_time      = gl.GetUniformLocation(s_terr_prog.prog, "u_time");
    s_terr_prog.u_theme     = gl.GetUniformLocation(s_terr_prog.prog, "u_theme");
    s_terr_prog.u_fog_col   = gl.GetUniformLocation(s_terr_prog.prog, "u_fog_col");
    s_terr_prog.u_sky_hor   = gl.GetUniformLocation(s_terr_prog.prog, "u_sky_hor");
    s_terr_prog.u_refl_tex  = gl.GetUniformLocation(s_terr_prog.prog, "u_refl_tex");
    s_terr_prog.u_is_refl   = gl.GetUniformLocation(s_terr_prog.prog, "u_is_refl");
    s_terr_prog.u_water_z   = gl.GetUniformLocation(s_terr_prog.prog, "u_water_z");

    s_spr_prog.a_clip       = gl.GetAttribLocation(s_spr_prog.prog,  "a_clip");
    s_spr_prog.a_uv         = gl.GetAttribLocation(s_spr_prog.prog,  "a_uv");
    s_spr_prog.a_col        = gl.GetAttribLocation(s_spr_prog.prog,  "a_col");
    s_spr_prog.u_tex        = gl.GetUniformLocation(s_spr_prog.prog, "u_tex");
    s_spr_prog.u_fog_col    = gl.GetUniformLocation(s_spr_prog.prog, "u_fog_col");
    s_spr_prog.u_fog_amt    = gl.GetUniformLocation(s_spr_prog.prog, "u_fog_amt");

    gl.GenBuffers(1, &s_vbo);
    gl.GenBuffers(1, &s_ibo);

    uint32_t white_px = 0xFFFFFFFFu;
    gl.GenTextures(1, &s_white_tex);
    gl.BindTexture(GLU_TEXTURE_2D, s_white_tex);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, 1, 1, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, &white_px);

    /* 64x64 Soft Radial Puff Texture for Sun Corona, Volumetric Cumulus Clouds & Fountain Mist */
    {
        uint8_t gpx[64 * 64 * 4];
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) {
                float dx = ((float)x - 31.5f) / 31.5f;
                float dy = ((float)y - 31.5f) / 31.5f;
                float d = sqrtf(dx * dx + dy * dy);
                float a = (d >= 1.0f) ? 0.0f : powf(1.0f - d, 1.85f);
                int idx = (y * 64 + x) * 4;
                gpx[idx + 0] = 255; gpx[idx + 1] = 255; gpx[idx + 2] = 255;
                gpx[idx + 3] = (uint8_t)(a * 255.0f);
            }
        }
        gl.GenTextures(1, &s_soft_glow_tex);
        gl.BindTexture(GLU_TEXTURE_2D, s_soft_glow_tex);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
        gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
        gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, 64, 64, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, gpx);
    }

    /* Planar Water Reflection FBO (512x288) */
    gl.GenTextures(1, &s_refl_tex);
    gl.BindTexture(GLU_TEXTURE_2D, s_refl_tex);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, REFL_W, REFL_H, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, NULL);

    gl.GenFramebuffers(1, &s_refl_fbo);
    gl.BindFramebuffer(GLU_FRAMEBUFFER, s_refl_fbo);
    gl.FramebufferTexture2D(GLU_FRAMEBUFFER, GLU_COLOR_ATTACHMENT0, GLU_TEXTURE_2D, s_refl_tex, 0);
    gl.GenRenderbuffers(1, &s_refl_rb);
    gl.BindRenderbuffer(GLU_RENDERBUFFER, s_refl_rb);
    gl.RenderbufferStorage(GLU_RENDERBUFFER, GLU_DEPTH_COMPONENT16, REFL_W, REFL_H);
    gl.FramebufferRenderbuffer(GLU_FRAMEBUFFER, GLU_DEPTH_ATTACHMENT, GLU_RENDERBUFFER, s_refl_rb);
    if (gl.CheckFramebufferStatus(GLU_FRAMEBUFFER) != GLU_FRAMEBUFFER_COMPLETE) {
        gl.DeleteFramebuffers(1, &s_refl_fbo); s_refl_fbo = 0;
    }

    memset(s_gl_spr_tex, 0, sizeof(s_gl_spr_tex));
    restore_gl_state(saved);
    s_gl_ready = true;
    return true;
}

extern "C" void gl_ultra_shutdown(void) {
    if (!s_gl_ready) return;
    SavedGLState saved = save_gl_state();
    destroy_fbo_target(s_main_fbo);
    destroy_fbo_target(s_pip_fbo);
    if (s_refl_fbo) { gl.DeleteFramebuffers(1, &s_refl_fbo); s_refl_fbo = 0; }
    if (s_refl_rb)  { gl.DeleteRenderbuffers(1, &s_refl_rb); s_refl_rb = 0; }
    if (s_refl_tex) { gl.DeleteTextures(1, &s_refl_tex); s_refl_tex = 0; }
    for (int i = 0; i < SIM_SPR_COUNT; ++i) {
        for (int d = 0; d < 4; ++d) {
            if (s_gl_spr_tex[i][d]) {
                gl.DeleteTextures(1, &s_gl_spr_tex[i][d]);
                s_gl_spr_tex[i][d] = 0;
            }
        }
    }
    if (s_soft_glow_tex) { gl.DeleteTextures(1, &s_soft_glow_tex); s_soft_glow_tex = 0; }
    if (s_white_tex)     { gl.DeleteTextures(1, &s_white_tex); s_white_tex = 0; }
    if (s_vbo)       { gl.DeleteBuffers(1, &s_vbo); s_vbo = 0; }
    if (s_ibo)       { gl.DeleteBuffers(1, &s_ibo); s_ibo = 0; }
    if (s_terr_prog.prog) { gl.DeleteProgram(s_terr_prog.prog); s_terr_prog.prog = 0; }
    if (s_spr_prog.prog)  { gl.DeleteProgram(s_spr_prog.prog);  s_spr_prog.prog  = 0; }
    free(s_readback_buf); s_readback_buf = NULL; s_readback_cap = 0;
    restore_gl_state(saved);
    s_gl_ready = false;
}

extern "C" bool gl_ultra_is_active(void) {
    return s_gl_ready;
}

extern "C" bool gl_ultra_render_3d_view(const GpuRenderContext *rc,
                                        const GolfState *gs,
                                        const GlUltraCamera *cam,
                                        const uint8_t *shadow_map_192,
                                        SDL_Rect *dst_viewport,
                                        bool is_pip_pass) {
    if (!s_gl_ready && !gl_ultra_init(rc->renderer)) return false;

    int W = dst_viewport ? dst_viewport->w : rc->width;
    int H = dst_viewport ? dst_viewport->h : rc->height;
    if (W < 64 || H < 64) return false;

#if SDL_VERSION_ATLEAST(2, 0, 10)
    SDL_RenderFlush(rc->renderer);
#endif

    SavedGLState saved = save_gl_state();
    FboTarget &target = is_pip_pass ? s_pip_fbo : s_main_fbo;
    if (!ensure_fbo_target(rc->renderer, target, W, H)) {
        restore_gl_state(saved);
        return false;
    }

    gl.Disable(GLU_SCISSOR_TEST);
    gl.Disable(GLU_CULL_FACE);
    gl.Enable(GLU_BLEND);
    gl.BlendFunc(GLU_SRC_ALPHA, GLU_ONE_MINUS_SRC_ALPHA);
    gl.Enable(GLU_DEPTH_TEST);
    gl.DepthFunc(GLU_LEQUAL);
    gl.DepthMask(GLU_TRUE);

    const float water_z = 0.0f;

    /* Pass 1: Real-Time Planar Water Reflection FBO (512x288) on Main View */
    if (!is_pip_pass && s_refl_fbo) {
        GlUltraCamera rcam = *cam;
        float sx_scale = (float)REFL_W / (float)W;
        float sy_scale = (float)REFL_H / (float)H;
        rcam.focal_px    = cam->focal_px * sx_scale;
        rcam.pitch_y_off = cam->pitch_y_off * sy_scale;

        gl.BindFramebuffer(GLU_FRAMEBUFFER, s_refl_fbo);
        gl.Viewport(0, 0, REFL_W, REFL_H);
        gl.ClearColor(0.35f, 0.55f, 0.78f, 1.0f);
        gl.Clear(GLU_COLOR_BUFFER_BIT | GLU_DEPTH_BUFFER_BIT);

        render_sky_and_mountains_gl(gs, &rcam, REFL_W, REFL_H, water_z, true, rc->tick_count);
        render_terrain_mesh_gl(gs, &rcam, shadow_map_192, REFL_W, REFL_H, water_z, true, rc->tick_count);
        render_scene_entities_gl(gs, &rcam, REFL_W, REFL_H, water_z, true, rc->tick_count);
    }

    /* Pass 2: Main Hardware Z-Buffered 1080p GLSL World + Swaying 3D Grass + Entities */
    gl.BindFramebuffer(GLU_FRAMEBUFFER, target.fbo);
    gl.Viewport(0, 0, W, H);
    gl.ClearColor(0.18f, 0.36f, 0.62f, 1.0f);
    gl.Clear(GLU_COLOR_BUFFER_BIT | GLU_DEPTH_BUFFER_BIT);

    render_sky_and_mountains_gl(gs, cam, W, H, water_z, false, rc->tick_count);
    render_terrain_mesh_gl(gs, cam, shadow_map_192, W, H, water_z, false, rc->tick_count);
    if (!is_pip_pass) {
        render_foreground_grass_blades_gl(gs, cam, W, H, rc->tick_count);
    }
    render_scene_entities_gl(gs, cam, W, H, water_z, false, rc->tick_count);

    /* If driver lacked direct SDL_TEXTUREACCESS_TARGET attachment, transfer FBO texture cleanly */
    if (!target.direct_sdl_fbo) {
        size_t need = (size_t)W * (size_t)H;
        if (need > s_readback_cap) {
            free(s_readback_buf);
            s_readback_cap = need;
            s_readback_buf = (uint32_t *)malloc(need * sizeof(uint32_t));
        }
        if (s_readback_buf) {
            gl.ReadPixels(0, 0, W, H, GLU_RGBA, GLU_UNSIGNED_BYTE, s_readback_buf);
            SDL_UpdateTexture(target.sdl_tex, NULL, s_readback_buf, W * 4);
        }
    }

    restore_gl_state(saved);
    SDL_RenderCopy(rc->renderer, target.sdl_tex, NULL, dst_viewport);
    return true;
}
