#include "gl_ultra.h"
#include "char_anim.h"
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
#define GLU_VERSION                0x1F02
#define GLU_TEXTURE0               0x84C0
#define GLU_TEXTURE1               0x84C1
#define GLU_TEXTURE2               0x84C2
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
#define GLU_RENDERBUFFER_BINDING   0x8CA7
#define GLU_PACK_ROW_LENGTH        0x0D02
#define GLU_PACK_SKIP_ROWS         0x0D03
#define GLU_PACK_SKIP_PIXELS       0x0D04
#define GLU_PACK_ALIGNMENT         0x0D05
#define GLU_UNPACK_ROW_LENGTH      0x0CF2
#define GLU_UNPACK_SKIP_ROWS       0x0CF3
#define GLU_UNPACK_SKIP_PIXELS     0x0CF4
#define GLU_UNPACK_ALIGNMENT       0x0CF5
#define GLU_BLEND_DST_RGB          0x80C8
#define GLU_BLEND_SRC_RGB          0x80C9
#define GLU_BLEND_DST_ALPHA        0x80CA
#define GLU_BLEND_SRC_ALPHA        0x80CB
#define GLU_VERTEX_ARRAY           0x8074
#define GLU_COLOR_ARRAY            0x8076
#define GLU_TEXTURE_COORD_ARRAY    0x8078

namespace {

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

static inline Vec3 lerpv(const Vec3 &a, const Vec3 &b, float t) {
    return Vec3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
}

static inline uint32_t hash2d_u(int32_t x, int32_t y) {
    uint32_t h = (uint32_t)(x * 374761393 + y * 668265263);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float organic_noise2f(float x, float y) {
    int32_t ix = (int32_t)floorf(x);
    int32_t iy = (int32_t)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);
    float n00 = ((float)(hash2d_u(ix,     iy)     & 1023u) / 511.5f) - 1.0f;
    float n10 = ((float)(hash2d_u(ix + 1, iy)     & 1023u) / 511.5f) - 1.0f;
    float n01 = ((float)(hash2d_u(ix,     iy + 1) & 1023u) / 511.5f) - 1.0f;
    float n11 = ((float)(hash2d_u(ix + 1, iy + 1) & 1023u) / 511.5f) - 1.0f;
    float nx0 = n00 + (n10 - n00) * ux;
    float nx1 = n01 + (n11 - n01) * ux;
    return nx0 + (nx1 - nx0) * uy;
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
    void (GL_ULTRA_API *BlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
    void (GL_ULTRA_API *PixelStorei)(GLenum, GLint);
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

/* Cached 8x Curved-SDF Course Textures + 4x Height/Normal Field (rebuilt ONLY on course edit/theme/hole change!) */
static GLuint   s_course_albedo_tex = 0;
static GLuint   s_course_data_tex   = 0;
static uint64_t s_course_cache_hash = 0;
static int      s_cache_gw = 0;
static int      s_cache_gh = 0;
static const int HF_SUB = 4;
static float    s_hfield[(GRID_W * HF_SUB + 1) * (GRID_H * HF_SUB + 1)];
static Vec3     s_nfield[(GRID_W * HF_SUB + 1) * (GRID_H * HF_SUB + 1)];

/* Cached OpenGL RGBA textures for 4-directional HD sprites used in 3D billboards */
static GLuint s_gl_spr_tex[SIM_SPR_COUNT][4];

/* Bounded LRU GL animation strip cache for articulated 3D walking & quirk sprites */
static const int MAX_GL_ANIM_CACHE = 64;
struct GlAnimTexEntry {
    bool         used;
    SimSpriteId  sid;
    int          dir4;
    CharAnimMode mode;
    int          fw, fh, ax, ay, nframes;
    uint32_t     last_use;
    GLuint       tex;
};
static GlAnimTexEntry s_gl_anim_cache[MAX_GL_ANIM_CACHE];
static uint32_t       s_gl_anim_clk = 1;

static GLuint get_gl_anim_strip_tex(SimSpriteId sid, int dir4, CharAnimMode mode,
                                    int32_t *out_fw, int32_t *out_fh,
                                    int32_t *out_ax, int32_t *out_ay, int *out_nf) {
    int d = dir4 & 3;
    int lru = 0;
    uint32_t lru_c = 0xFFFFFFFFu;
    for (int i = 0; i < MAX_GL_ANIM_CACHE; ++i) {
        GlAnimTexEntry &e = s_gl_anim_cache[i];
        if (e.used && e.sid == sid && e.dir4 == d && e.mode == mode && e.tex) {
            e.last_use = ++s_gl_anim_clk;
            if (out_fw) *out_fw = e.fw;
            if (out_fh) *out_fh = e.fh;
            if (out_ax) *out_ax = e.ax;
            if (out_ay) *out_ay = e.ay;
            if (out_nf) *out_nf = e.nframes;
            return e.tex;
        }
        if (!e.used) { lru = i; lru_c = 0; }
        else if (lru_c != 0 && e.last_use < lru_c) { lru_c = e.last_use; lru = i; }
    }
    int fw = 0, fh = 0, ax = 0, ay = 0, nf = 0;
    const uint32_t *px = char_anim_get_pixels_strip(sid, d, mode, &fw, &fh, &ax, &ay, &nf);
    if (!px || fw <= 0 || fh <= 0 || nf <= 0) return 0;
    int tw = fw * nf;
    size_t n = (size_t)tw * (size_t)fh;
    uint8_t *rgba = (uint8_t *)malloc(n * 4);
    if (!rgba) return 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t p = px[i];
        rgba[i * 4 + 0] = (uint8_t)((p >> 16) & 0xFFu);
        rgba[i * 4 + 1] = (uint8_t)((p >> 8)  & 0xFFu);
        rgba[i * 4 + 2] = (uint8_t)(p & 0xFFu);
        rgba[i * 4 + 3] = (uint8_t)((p >> 24) & 0xFFu);
    }
    GlAnimTexEntry &slot = s_gl_anim_cache[lru];
    if (slot.tex) { gl.DeleteTextures(1, &slot.tex); slot.tex = 0; }
    gl.ActiveTexture(GLU_TEXTURE0);
    GLuint tid = 0;
    gl.GenTextures(1, &tid);
    gl.BindTexture(GLU_TEXTURE_2D, tid);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, tw, fh, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, rgba);
    free(rgba);
    slot.used = true;
    slot.sid = sid; slot.dir4 = d; slot.mode = mode;
    slot.fw = fw; slot.fh = fh; slot.ax = ax; slot.ay = ay; slot.nframes = nf;
    slot.last_use = ++s_gl_anim_clk;
    slot.tex = tid;
    if (out_fw) *out_fw = fw;
    if (out_fh) *out_fh = fh;
    if (out_ax) *out_ax = ax;
    if (out_ay) *out_ay = ay;
    if (out_nf) *out_nf = nf;
    return tid;
}

/* Shader Programs */
struct SkyProg {
    GLuint prog;
    GLint a_pos;
    GLint u_cam_fwd;
    GLint u_cam_rgt;
    GLint u_proj;
    GLint u_time;
    GLint u_theme;
    GLint u_is_refl;
    GLint u_sun_dir;
};

struct TerrainProg {
    GLuint prog;
    GLint a_pos;
    GLint a_norm;
    GLint u_cam_pos;
    GLint u_cam_fwd;
    GLint u_cam_rgt;
    GLint u_proj;
    GLint u_time;
    GLint u_theme;
    GLint u_fog_col;
    GLint u_sky_hor;
    GLint u_sun_dir;
    GLint u_grid_size;
    GLint u_course_albedo;
    GLint u_course_data;
    GLint u_refl_tex;
    GLint u_is_refl;
    GLint u_water_z;
};

struct SpriteProg {
    GLuint prog;
    GLint a_clip;
    GLint a_uv;
    GLint a_col;
    GLint u_tex;
    GLint u_fog_col;
    GLint u_fog_amt;
};

static SkyProg     s_sky_prog;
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
        char log[1024];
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
        char log[1024];
        GLsizei len = 0;
        gl.GetProgramInfoLog(p, (GLsizei)sizeof(log) - 1, &len, log);
        log[len] = '\0';
        fprintf(stderr, "[GL_ULTRA] Program link error: %s\n", log);
        gl.DeleteProgram(p);
        return 0;
    }
    return p;
}

/* ========================================================================= */
/* FULL-SCREEN PROCEDURAL SKY, 4-OCTAVE FBM CLOUDS & 3-LAYER MOUNTAINS       */
/* ========================================================================= */
static const char *SKY_VS =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = a_pos * 0.5 + 0.5;\n"
    "    gl_Position = vec4(a_pos, 0.999, 1.0);\n"
    "}\n";

static const char *SKY_FS =
    "uniform vec2 u_cam_fwd;\n"
    "uniform vec2 u_cam_rgt;\n"
    "uniform vec4 u_proj;\n"
    "uniform float u_time;\n"
    "uniform float u_theme;\n"
    "uniform float u_is_refl;\n"
    "uniform vec3 u_sun_dir;\n"
    "varying vec2 v_uv;\n"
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
    "float fbm4(vec2 p) {\n"
    "    float v = 0.0;\n"
    "    float a = 0.52;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        v += a * vnoise(p);\n"
    "        p = vec2(p.x * 1.62 - p.y * 1.21, p.x * 1.21 + p.y * 1.62) + vec2(17.1, 31.7);\n"
    "        a *= 0.5;\n"
    "    }\n"
    "    return v;\n"
    "}\n"
    "float ridged_mtn(vec2 p) {\n"
    "    float v = 0.0;\n"
    "    float a = 0.58;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        float n = 1.0 - abs(vnoise(p) * 2.0 - 1.0);\n"
    "        v += a * n * n;\n"
    "        p = p * 2.07 + vec2(9.3, 4.7);\n"
    "        a *= 0.48;\n"
    "    }\n"
    "    return v;\n"
    "}\n"
    "float mtn_h(float az, float seed, float amp, float freq, float mesa) {\n"
    "    vec2 p = vec2(cos(az), sin(az)) * freq + vec2(seed, seed * 1.7);\n"
    "    float r = ridged_mtn(p);\n"
    "    if (mesa > 0.5) r = min(r, 0.72) + max(0.0, r - 0.72) * 0.16;\n"
    "    return amp * (0.18 + 0.82 * r);\n"
    "}\n"
    "void main() {\n"
    "    float sx = v_uv.x * u_proj.z;\n"
    "    float sy = v_uv.y * u_proj.w;\n"
    "    float rx = (sx - u_proj.z * 0.5) / u_proj.x;\n"
    "    float ry_raw = (u_proj.y - sy) / u_proj.x;\n"
    "    float ry = (u_is_refl > 0.5) ? (-ry_raw) : ry_raw;\n"
    "    vec3 dir = normalize(vec3(u_cam_fwd.x + u_cam_rgt.x * rx, u_cam_fwd.y + u_cam_rgt.y * rx, ry));\n"
    "    float elev = clamp(dir.z, -0.35, 1.0);\n"
    "    float elev_pos = max(0.0, elev);\n"
    "    float az = atan(dir.y, dir.x);\n"
    "\n"
    "    vec3 zen, mid, hor, fog, sun_col, cloud_hi, cloud_lo;\n"
    "    vec3 m_far, m_mid, m_near;\n"
    "    float is_desert = 0.0;\n"
    "    if (u_theme > 1.5) {\n"
    "        zen = vec3(0.03, 0.05, 0.14);\n"
    "        mid = vec3(0.09, 0.13, 0.27);\n"
    "        hor = vec3(0.24, 0.30, 0.44);\n"
    "        fog = vec3(0.18, 0.23, 0.36);\n"
    "        sun_col = vec3(0.84, 0.90, 1.0);\n"
    "        cloud_hi = vec3(0.42, 0.48, 0.64);\n"
    "        cloud_lo = vec3(0.12, 0.16, 0.28);\n"
    "        m_far  = vec3(0.14, 0.18, 0.30);\n"
    "        m_mid  = vec3(0.09, 0.12, 0.22);\n"
    "        m_near = vec3(0.06, 0.09, 0.15);\n"
    "    } else if (u_theme > 0.5) {\n"
    "        zen = vec3(0.09, 0.32, 0.68);\n"
    "        mid = vec3(0.32, 0.58, 0.84);\n"
    "        hor = vec3(0.96, 0.81, 0.59);\n"
    "        fog = vec3(0.92, 0.78, 0.58);\n"
    "        sun_col = vec3(1.0, 0.91, 0.70);\n"
    "        cloud_hi = vec3(1.0, 0.96, 0.88);\n"
    "        cloud_lo = vec3(0.68, 0.64, 0.66);\n"
    "        m_far  = vec3(0.76, 0.56, 0.44);\n"
    "        m_mid  = vec3(0.67, 0.41, 0.28);\n"
    "        m_near = vec3(0.56, 0.34, 0.22);\n"
    "        is_desert = 1.0;\n"
    "    } else {\n"
    "        zen = vec3(0.08, 0.32, 0.70);\n"
    "        mid = vec3(0.28, 0.59, 0.89);\n"
    "        hor = vec3(0.84, 0.91, 0.97);\n"
    "        fog = vec3(0.74, 0.85, 0.94);\n"
    "        sun_col = vec3(1.0, 0.94, 0.78);\n"
    "        cloud_hi = vec3(1.0, 0.98, 0.94);\n"
    "        cloud_lo = vec3(0.60, 0.69, 0.80);\n"
    "        m_far  = vec3(0.46, 0.58, 0.73);\n"
    "        m_mid  = vec3(0.29, 0.44, 0.56);\n"
    "        m_near = vec3(0.18, 0.33, 0.28);\n"
    "    }\n"
    "\n"
    "    float t1 = smoothstep(0.0, 0.30, elev_pos);\n"
    "    float t2 = smoothstep(0.18, 0.82, elev_pos);\n"
    "    vec3 sky = mix(hor, mid, t1);\n"
    "    sky = mix(sky, zen, t2);\n"
    "\n"
    "    /* Subtle twinkling pinpoint starfield on Valkenvania harvest night */\n"
    "    if (u_theme > 1.5 && elev > 0.04) {\n"
    "        vec2 gp = vec2(az * 210.0, elev * 340.0);\n"
    "        vec2 sg = floor(gp);\n"
    "        vec2 gf = fract(gp) - vec2(0.5);\n"
    "        float st = hash12(sg);\n"
    "        if (st > 0.990) {\n"
    "            vec2 off = vec2(hash12(sg + vec2(3.1, 7.2)) - 0.5, hash12(sg + vec2(11.4, 2.7)) - 0.5) * 0.45;\n"
    "            float star_d = length(gf - off);\n"
    "            float pin_pt = smoothstep(0.32, 0.05, star_d);\n"
    "            float tw = 0.55 + 0.45 * sin(u_time * 3.0 + st * 400.0);\n"
    "            sky += vec3(0.84, 0.90, 1.0) * pin_pt * tw * smoothstep(0.04, 0.14, elev) * 0.95;\n"
    "        }\n"
    "    }\n"
    "\n"
    "    /* Golden-Hour Rayleigh/Mie Sun Scatter & Crisp Sun/Moon Disc */\n"
    "    vec3 sdir = normalize(u_sun_dir);\n"
    "    float sdot = max(0.0, dot(dir, sdir));\n"
    "    sky += sun_col * (pow(sdot, 5.0) * 0.26 + pow(sdot, 36.0) * 0.42) * smoothstep(-0.08, 0.08, elev);\n"
    "    float disc = smoothstep(0.9972, 0.9990, sdot);\n"
    "    sky = mix(sky, sun_col * 1.18, disc * 0.95);\n"
    "\n"
    "    /* 4-Octave Volumetric Animated FBM Cumulus Clouds with Directional Sun Self-Shadowing */\n"
    "    if (elev > -0.01) {\n"
    "        vec2 drift = vec2(u_time * 0.010, u_time * 0.004);\n"
    "        vec2 cuv = (dir.xy / (max(elev, 0.025) + 0.165)) * 0.78 + drift;\n"
    "        float c_dens = fbm4(cuv);\n"
    "        float c_sun  = fbm4(cuv + sdir.xy * 0.095);\n"
    "        float c_mask = smoothstep(0.47, 0.79, c_dens) * smoothstep(-0.01, 0.11, elev);\n"
    "        c_mask *= (u_theme > 1.5) ? 0.58 : 0.92;\n"
    "        float lit = clamp(0.55 + (c_dens - c_sun) * 3.1 + 0.24 * pow(sdot, 3.0), 0.0, 1.0);\n"
    "        vec3 c_col = mix(cloud_lo, cloud_hi, lit);\n"
    "        c_col += sun_col * pow(sdot, 10.0) * (1.0 - c_mask * 0.5) * 0.42;\n"
    "        sky = mix(sky, c_col, c_mask * (1.0 - disc * 0.45));\n"
    "    }\n"
    "\n"
    "    /* 3-Layer Seamless Ridged-Noise Panoramic Mountain Ranges (Far Alpine / Mid Ridge / Foothills) */\n"
    "    for (int L = 0; L < 3; L++) {\n"
    "        float seed = (L == 0) ? 3.1 : ((L == 1) ? 14.7 : 29.4);\n"
    "        float amp  = (L == 0) ? 0.21 : ((L == 1) ? 0.145 : 0.088);\n"
    "        float freq = (L == 0) ? 2.4 : ((L == 1) ? 4.2 : 7.0);\n"
    "        float base_off = (L == 0) ? 0.008 : ((L == 1) ? 0.002 : -0.006);\n"
    "        float ph = mtn_h(az, seed, amp, freq, is_desert) + base_off;\n"
    "        if (elev < ph) {\n"
    "            float ph_r = mtn_h(az + 0.016, seed, amp, freq, is_desert) + base_off;\n"
    "            float ph_l = mtn_h(az - 0.016, seed, amp, freq, is_desert) + base_off;\n"
    "            float slope = clamp((ph_r - ph_l) * 16.0, -1.0, 1.0);\n"
    "            vec3 mbase = (L == 0) ? m_far : ((L == 1) ? m_mid : m_near);\n"
    "            float sun_side = 0.72 + 0.28 * slope * sign(-sdir.x);\n"
    "            vec3 mcol = mbase * sun_side;\n"
    "            /* Snow-dusted alpine peaks on Bushwood Far Layer */\n"
    "            if (u_theme < 0.5 && L == 0) {\n"
    "                float snow = smoothstep(0.115, 0.165, elev) * smoothstep(-0.3, 0.6, sun_side);\n"
    "                mcol = mix(mcol, vec3(0.90, 0.94, 0.98), snow * 0.78);\n"
    "            }\n"
    "            /* Subtle atmospheric valley mist at base of each ridge */\n"
    "            float mist_h = (L == 0) ? 0.62 : ((L == 1) ? 0.42 : 0.26);\n"
    "            float mist = smoothstep(ph, base_off - 0.02, elev) * mist_h;\n"
    "            mcol = mix(mcol, fog, mist);\n"
    "            float aa = smoothstep(ph, ph - 0.0035, elev);\n"
    "            sky = mix(sky, mcol, aa);\n"
    "        }\n"
    "    }\n"
    "\n"
    "    if (elev < 0.0) {\n"
    "        sky = mix(sky, fog, smoothstep(0.0, -0.05, elev) * 0.88);\n"
    "    }\n"
    "    gl_FragColor = vec4(clamp(sky, 0.0, 1.0), 1.0);\n"
    "}\n";

/* ========================================================================= */
/* CURVED-SDF PBR TERRAIN + PLANAR WATER REFLECTIONS (235-TILE DRAW DIST)    */
/* ========================================================================= */
static const char *TERRAIN_VS =
    "attribute vec3 a_pos;\n"
    "attribute vec3 a_norm;\n"
    "uniform vec3 u_cam_pos;\n"
    "uniform vec2 u_cam_fwd;\n"
    "uniform vec2 u_cam_rgt;\n"
    "uniform vec4 u_proj;\n"
    "uniform float u_is_refl;\n"
    "uniform float u_water_z;\n"
    "varying vec3 v_world;\n"
    "varying vec3 v_norm;\n"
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
    "    float z_far  = 320.0;\n"
    "    float ndc_z = ((z_far + z_near) / (z_far - z_near)) - (2.0 * z_far * z_near / ((z_far - z_near) * rz));\n"
    "    gl_Position = vec4(ndc_x * rz, ndc_y * rz, ndc_z * rz, rz);\n"
    "    v_world = a_pos;\n"
    "    v_norm = a_norm;\n"
    "    v_rz = rz;\n"
    "    v_screen_uv = vec2(sx / u_proj.z, sy / u_proj.w);\n"
    "}\n";

static const char *TERRAIN_FS =
    "uniform vec3 u_cam_pos;\n"
    "uniform float u_time;\n"
    "uniform float u_theme;\n"
    "uniform vec3 u_fog_col;\n"
    "uniform vec3 u_sky_hor;\n"
    "uniform vec3 u_sun_dir;\n"
    "uniform vec2 u_grid_size;\n"
    "uniform sampler2D u_course_albedo;\n"
    "uniform sampler2D u_course_data;\n"
    "uniform sampler2D u_refl_tex;\n"
    "uniform float u_is_refl;\n"
    "uniform float u_water_z;\n"
    "varying vec3 v_world;\n"
    "varying vec3 v_norm;\n"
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
    "    if (u_is_refl > 0.5 && v_world.z < u_water_z - 0.18) discard;\n"
    "    vec2 wp = v_world.xy;\n"
    "    vec2 uv = wp / u_grid_size;\n"
    "    float edge_dx = min(wp.x, u_grid_size.x - wp.x);\n"
    "    float edge_dy = min(wp.y, u_grid_size.y - wp.y);\n"
    "    float in_course = smoothstep(-0.8, 1.2, min(edge_dx, edge_dy));\n"
    "\n"
    "    vec3 albedo = texture2D(u_course_albedo, clamp(uv, vec2(0.001), vec2(0.999))).rgb;\n"
    "    vec4 cdata  = texture2D(u_course_data,   clamp(uv, vec2(0.001), vec2(0.999)));\n"
    "    float water_w = cdata.r;\n"
    "    float sand_w  = cdata.g;\n"
    "    float turf_w  = cdata.b;\n"
    "    float sh_ao   = cdata.a;\n"
    "\n"
    "    /* Seamless distant out-of-bounds coastal ocean / Mojave dunes / Valkenvania moat */\n"
    "    if (in_course < 0.999) {\n"
    "        vec3 oob_alb;\n"
    "        float oob_w = 0.0, oob_s = 0.0;\n"
    "        if (u_theme > 1.5) {\n"
    "            float rock = smoothstep(-0.8, 2.2, v_world.z);\n"
    "            oob_alb = mix(vec3(0.05, 0.10, 0.20), vec3(0.14, 0.17, 0.20), rock);\n"
    "            oob_w = 1.0 - rock;\n"
    "        } else if (u_theme > 0.5) {\n"
    "            float rip = sin(wp.x * 2.2 + vnoise(wp * 0.6) * 2.0) * 0.04;\n"
    "            float mesa = smoothstep(4.5, 16.0, v_world.z);\n"
    "            oob_alb = mix(vec3(0.79, 0.66, 0.47) + vec3(rip), vec3(0.64, 0.39, 0.26), mesa);\n"
    "            oob_s = 0.45 * (1.0 - mesa);\n"
    "        } else {\n"
    "            float island = smoothstep(-0.2, 1.4, v_world.z);\n"
    "            vec3 isl_col = mix(vec3(0.18, 0.40, 0.17), vec3(0.24, 0.46, 0.20), vnoise(wp * 0.22));\n"
    "            oob_alb = mix(vec3(0.08, 0.30, 0.49), isl_col, island);\n"
    "            oob_w = 1.0 - island;\n"
    "        }\n"
    "        albedo  = mix(oob_alb, albedo, in_course);\n"
    "        water_w = mix(oob_w,   water_w, in_course);\n"
    "        sand_w  = mix(oob_s,   sand_w, in_course);\n"
    "        turf_w  = mix(0.0,     turf_w, in_course);\n"
    "        sh_ao   = mix(1.0,     sh_ao,  in_course);\n"
    "    }\n"
    "\n"
    "    float detail_fade = 1.0 - smoothstep(18.0, 95.0, v_rz);\n"
    "    float micro1 = (vnoise(wp * 16.0) - 0.5) * detail_fade;\n"
    "    float micro2 = (vnoise(wp * 48.0) - 0.5) * detail_fade;\n"
    "    float cloud_sh = 0.88 + 0.15 * vnoise(wp * 0.068 + vec2(u_time * 0.025, u_time * 0.011));\n"
    "\n"
    "    vec3 N = normalize(v_norm + vec3(micro1 * 0.12 + micro2 * 0.07, micro1 * 0.10 - micro2 * 0.07, 0.0));\n"
    "    vec3 L = normalize(vec3(-0.62, -0.48, 0.62));\n"
    "    vec3 V = normalize(vec3(u_cam_pos.xy - wp, max(0.35, (u_cam_pos.z - v_world.z) / 30.0)));\n"
    "\n"
    "    /* Smoothly Weighted Procedural Cross-Mow Stripes, Velvet Sheen, Sand Rake & Rough Fescue */\n"
    "    float spec_str = 0.06;\n"
    "    if (turf_w > 0.05) {\n"
    "        float stripe_f = smoothstep(0.05, 0.55, turf_w);\n"
    "        float m1 = smoothstep(-0.20, 0.20, sin(wp.x * 5.2 + wp.y * 1.4));\n"
    "        float m2 = smoothstep(-0.20, 0.20, sin(wp.y * 5.2 - wp.x * 1.4));\n"
    "        float mow = 0.90 + 0.13 * m1 + 0.06 * m2;\n"
    "        float gmow = 0.93 + 0.11 * smoothstep(-0.15, 0.15, sin((wp.x + wp.y) * 11.2));\n"
    "        float is_grn = smoothstep(0.75, 0.96, turf_w);\n"
    "        albedo *= mix(1.0, mix(mow, gmow, is_grn), stripe_f * (0.45 + 0.55 * detail_fade));\n"
    "        spec_str = mix(spec_str, 0.14, stripe_f);\n"
    "    }\n"
    "    if (sand_w > 0.05) {\n"
    "        float rake = sin((wp.x + wp.y * 1.6) * 38.0) * detail_fade;\n"
    "        N = normalize(N + vec3(rake * 0.13 * sand_w, rake * 0.13 * sand_w, 0.0));\n"
    "        float sparkle = pow(max(0.0, vnoise(wp * 115.0)), 6.5) * 0.32 * detail_fade * sand_w;\n"
    "        albedo = albedo * (1.0 + 0.04 * rake * sand_w) + vec3(sparkle);\n"
    "        spec_str = mix(spec_str, 0.18, sand_w);\n"
    "    }\n"
    "    float rough_w = clamp(1.0 - turf_w - sand_w - water_w * 2.0, 0.0, 1.0);\n"
    "    if (rough_w > 0.05) {\n"
    "        float tuft = vnoise(wp * 7.5);\n"
    "        albedo *= mix(1.0, 0.87 + 0.25 * tuft, rough_w * 0.72);\n"
    "    }\n"
    "    albedo *= (1.0 + micro1 * 0.13 + micro2 * 0.08);\n"
    "\n"
    "    /* Land Lighting (Diffuse + Sky Ambient + Velvet Turf Sheen + Specular) */\n"
    "    float ndotl = clamp(dot(N, L), 0.0, 1.0);\n"
    "    vec3 sun_c = (u_theme > 1.5) ? vec3(0.66, 0.76, 1.04) : ((u_theme > 0.5) ? vec3(1.30, 1.12, 0.88) : vec3(1.24, 1.15, 0.96));\n"
    "    vec3 sky_amb = mix(vec3(0.24, 0.34, 0.46), u_sky_hor * 0.54, 0.55);\n"
    "    vec3 H = normalize(L + V);\n"
    "    float spec = pow(max(0.0, dot(N, H)), 24.0) * spec_str * sh_ao;\n"
    "    float ndotv_land = clamp(dot(N, V), 0.0, 1.0);\n"
    "    float velvet = pow(1.0 - ndotv_land, 3.0) * turf_w * 0.14 * sh_ao;\n"
    "    vec3 land_col = albedo * (sky_amb + sun_c * ndotl * sh_ao * cloud_sh) + sun_c * (spec + velvet);\n"
    "\n"
    "    /* Real-Time Planar Water Reflection + Dual Animated Wave Normals + Curved Shoreline Foam */\n"
    "    vec3 color = land_col;\n"
    "    if (water_w > 0.05 && u_is_refl < 0.5) {\n"
    "        float w1 = sin(wp.x * 4.8 + u_time * 1.9) * cos(wp.y * 4.3 - u_time * 1.5);\n"
    "        float w2 = sin((wp.x - wp.y) * 10.6 - u_time * 2.6);\n"
    "        float wfade = 1.0 - smoothstep(45.0, 180.0, v_rz);\n"
    "        vec3 Nw = normalize(vec3((w1 * 0.08 + w2 * 0.045) * (0.35 + 0.65 * wfade),\n"
    "                                 (-w1 * 0.07 + w2 * 0.045) * (0.35 + 0.65 * wfade), 1.0));\n"
    "        vec2 ruv = clamp(v_screen_uv + Nw.xy * (0.13 / sqrt(max(1.0, v_rz))), vec2(0.004), vec2(0.996));\n"
    "        vec3 refl_col = texture2D(u_refl_tex, ruv).rgb;\n"
    "        vec3 deep_col = (u_theme > 1.5) ? vec3(0.04, 0.09, 0.19) : ((u_theme > 0.5) ? vec3(0.06, 0.30, 0.49) : vec3(0.06, 0.27, 0.46));\n"
    "        vec3 shl_col  = (u_theme > 1.5) ? vec3(0.10, 0.20, 0.32) : vec3(0.15, 0.55, 0.66);\n"
    "        vec3 water_body = mix(shl_col, deep_col, clamp(water_w * 1.35, 0.0, 1.0));\n"
    "        float ndotv = clamp(dot(Nw, V), 0.04, 1.0);\n"
    "        float fresnel = clamp(0.16 + 0.78 * pow(1.0 - ndotv, 3.4), 0.14, 0.90);\n"
    "        vec3 Hw = normalize(L + V);\n"
    "        float sun_glint = pow(max(0.0, dot(Nw, Hw)), 110.0) * 1.45;\n"
    "        vec3 water_col = mix(water_body, refl_col, fresnel) + vec3(1.0, 0.95, 0.82) * sun_glint;\n"
    "        float foam = (1.0 - smoothstep(0.04, 0.30, water_w)) * smoothstep(0.04, 0.12, water_w) *\n"
    "                     (0.62 + 0.38 * sin(u_time * 3.0 + wp.x * 5.2 + wp.y * 3.7));\n"
    "        water_col = mix(water_col, vec3(0.90, 0.96, 1.0), clamp(foam * 0.72, 0.0, 0.78));\n"
    "        float blend_w = smoothstep(0.05, 0.22, water_w);\n"
    "        color = mix(land_col, water_col, blend_w);\n"
    "    }\n"
    "\n"
    "    /* Extended Atmospheric Perspective + Warm Golden-Hour Mie Haze */\n"
    "    vec3 view_dir = normalize(vec3(wp - u_cam_pos.xy, (v_world.z - u_cam_pos.z) / 30.0));\n"
    "    float sun_haze_amt = pow(max(0.0, dot(view_dir, normalize(u_sun_dir))), 4.0) * 0.38;\n"
    "    vec3 fog_c = mix(u_fog_col, (u_theme > 1.5) ? vec3(0.32, 0.38, 0.56) : vec3(1.0, 0.91, 0.76), sun_haze_amt);\n"
    "    float fog_t = clamp((v_rz - 48.0) / 188.0, 0.0, 1.0);\n"
    "    fog_t = fog_t * fog_t * 0.86;\n"
    "    color = mix(aces_tonemap(color * 1.05), fog_c, fog_t);\n"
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
    GLint fbo, rb, prog, active_tex, tex2d, abuf, ebuf;
    GLint unpack_align, pack_align;
    GLint unpack_row_len, unpack_skip_rows, unpack_skip_px;
    GLint pack_row_len, pack_skip_rows, pack_skip_px;
    GLint blend_src_rgb, blend_dst_rgb, blend_src_a, blend_dst_a;
    GLint vp[4];
    GLboolean depth, cull, blend, scissor;
    GLboolean cs_vert, cs_col, cs_tex;
};

static SavedGLState save_gl_state() {
    SavedGLState st;
    memset(&st, 0, sizeof(st));
    gl.GetIntegerv(GLU_FRAMEBUFFER_BINDING, &st.fbo);
    gl.GetIntegerv(GLU_RENDERBUFFER_BINDING, &st.rb);
    gl.GetIntegerv(GLU_CURRENT_PROGRAM, &st.prog);
    gl.GetIntegerv(GLU_ACTIVE_TEXTURE, &st.active_tex);
    gl.GetIntegerv(GLU_TEXTURE_BINDING_2D, &st.tex2d);
    gl.GetIntegerv(GLU_ARRAY_BUFFER_BINDING, &st.abuf);
    gl.GetIntegerv(GLU_ELEMENT_ARRAY_BINDING, &st.ebuf);
    gl.GetIntegerv(GLU_VIEWPORT, st.vp);
    gl.GetIntegerv(GLU_UNPACK_ALIGNMENT, &st.unpack_align);
    gl.GetIntegerv(GLU_PACK_ALIGNMENT, &st.pack_align);
    gl.GetIntegerv(GLU_BLEND_SRC_RGB, &st.blend_src_rgb);
    gl.GetIntegerv(GLU_BLEND_DST_RGB, &st.blend_dst_rgb);
    gl.GetIntegerv(GLU_BLEND_SRC_ALPHA, &st.blend_src_a);
    gl.GetIntegerv(GLU_BLEND_DST_ALPHA, &st.blend_dst_a);
    if (!s_is_gles) {
        gl.GetIntegerv(GLU_UNPACK_ROW_LENGTH, &st.unpack_row_len);
        gl.GetIntegerv(GLU_UNPACK_SKIP_ROWS, &st.unpack_skip_rows);
        gl.GetIntegerv(GLU_UNPACK_SKIP_PIXELS, &st.unpack_skip_px);
        gl.GetIntegerv(GLU_PACK_ROW_LENGTH, &st.pack_row_len);
        gl.GetIntegerv(GLU_PACK_SKIP_ROWS, &st.pack_skip_rows);
        gl.GetIntegerv(GLU_PACK_SKIP_PIXELS, &st.pack_skip_px);
    }
    gl.PixelStorei(GLU_UNPACK_ALIGNMENT, 1);
    gl.PixelStorei(GLU_PACK_ALIGNMENT, 1);
    if (!s_is_gles) {
        gl.PixelStorei(GLU_UNPACK_ROW_LENGTH, 0);
        gl.PixelStorei(GLU_UNPACK_SKIP_ROWS, 0);
        gl.PixelStorei(GLU_UNPACK_SKIP_PIXELS, 0);
        gl.PixelStorei(GLU_PACK_ROW_LENGTH, 0);
        gl.PixelStorei(GLU_PACK_SKIP_ROWS, 0);
        gl.PixelStorei(GLU_PACK_SKIP_PIXELS, 0);
    }
    st.depth   = gl.IsEnabled(GLU_DEPTH_TEST);
    st.cull    = gl.IsEnabled(GLU_CULL_FACE);
    st.blend   = gl.IsEnabled(GLU_BLEND);
    st.scissor = gl.IsEnabled(GLU_SCISSOR_TEST);
    if (gl.DisableClientState) {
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
    gl.PixelStorei(GLU_UNPACK_ALIGNMENT, st.unpack_align > 0 ? st.unpack_align : 4);
    gl.PixelStorei(GLU_PACK_ALIGNMENT, st.pack_align > 0 ? st.pack_align : 4);
    if (!s_is_gles) {
        gl.PixelStorei(GLU_UNPACK_ROW_LENGTH, st.unpack_row_len);
        gl.PixelStorei(GLU_UNPACK_SKIP_ROWS, st.unpack_skip_rows);
        gl.PixelStorei(GLU_UNPACK_SKIP_PIXELS, st.unpack_skip_px);
        gl.PixelStorei(GLU_PACK_ROW_LENGTH, st.pack_row_len);
        gl.PixelStorei(GLU_PACK_SKIP_ROWS, st.pack_skip_rows);
        gl.PixelStorei(GLU_PACK_SKIP_PIXELS, st.pack_skip_px);
    }
    gl.BindBuffer(GLU_ARRAY_BUFFER, (GLuint)st.abuf);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, (GLuint)st.ebuf);
    gl.UseProgram((GLuint)st.prog);
    gl.ActiveTexture((GLenum)st.active_tex);
    gl.BindTexture(GLU_TEXTURE_2D, (GLuint)st.tex2d);
    gl.BindRenderbuffer(GLU_RENDERBUFFER, (GLuint)st.rb);
    gl.BindFramebuffer(GLU_FRAMEBUFFER, (GLuint)st.fbo);
    gl.Viewport(st.vp[0], st.vp[1], st.vp[2], st.vp[3]);
    gl.DepthMask(GLU_TRUE);
    if (gl.BlendFuncSeparate) {
        gl.BlendFuncSeparate((GLenum)st.blend_src_rgb, (GLenum)st.blend_dst_rgb,
                             (GLenum)st.blend_src_a, (GLenum)st.blend_dst_a);
    }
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

static void destroy_fbo_gl_objects(FboTarget &t) {
    if (t.fbo)           { gl.DeleteFramebuffers(1, &t.fbo); t.fbo = 0; }
    if (t.depth_rb)      { gl.DeleteRenderbuffers(1, &t.depth_rb); t.depth_rb = 0; }
    if (t.own_color_tex) { gl.DeleteTextures(1, &t.own_color_tex); t.own_color_tex = 0; }
}

static void destroy_fbo_sdl_texture(FboTarget &t) {
    if (t.sdl_tex)       { SDL_DestroyTexture(t.sdl_tex); t.sdl_tex = NULL; }
    t.w = t.h = 0;
    t.direct_sdl_fbo = false;
}

static bool prepare_fbo_sdl_texture(SDL_Renderer *renderer, FboTarget &t, int w, int h, GLuint *out_attach_tex) {
    *out_attach_tex = 0;
    t.w = w; t.h = h;
    t.direct_sdl_fbo = false;

    t.sdl_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t.sdl_tex) {
        float tw = 0.0f, th = 0.0f;
        if (SDL_GL_BindTexture(t.sdl_tex, &tw, &th) == 0 && tw >= 0.98f && tw <= 1.02f && th >= 0.98f && th <= 1.02f) {
            GLint bound = 0;
            gl.GetIntegerv(GLU_TEXTURE_BINDING_2D, &bound);
            SDL_GL_UnbindTexture(t.sdl_tex);
            if (bound > 0) {
                *out_attach_tex = (GLuint)bound;
                t.direct_sdl_fbo = true;
            }
        }
    }
    if (!t.direct_sdl_fbo) {
        if (t.sdl_tex) SDL_DestroyTexture(t.sdl_tex);
        t.sdl_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!t.sdl_tex) {
            t.w = t.h = 0;
            return false;
        }
    }
    SDL_SetTextureBlendMode(t.sdl_tex, SDL_BLENDMODE_NONE);
    return true;
}

static bool build_fbo_gl_objects(FboTarget &t, int w, int h, GLuint attach_tex) {
    if (!t.direct_sdl_fbo) {
        gl.ActiveTexture(GLU_TEXTURE0);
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

    if (gl.CheckFramebufferStatus(GLU_FRAMEBUFFER) != GLU_FRAMEBUFFER_COMPLETE) {
        destroy_fbo_gl_objects(t);
        return false;
    }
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
        gl.ActiveTexture(GLU_TEXTURE0);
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

static inline int active_gw(const GolfState *gs) {
    return (gs->grid_w > 0 && gs->grid_w <= GRID_W) ? gs->grid_w : 32;
}
static inline int active_gh(const GolfState *gs) {
    return (gs->grid_h > 0 && gs->grid_h <= GRID_H) ? gs->grid_h : 64;
}

static inline SurfaceType grid_surf_clamped(const GolfState *gs, int gw, int gh, int x, int y) {
    if (x < 0 || x >= gw || y < 0 || y >= gh) {
        return (gs->theme == THEME_LA_PLAYA) ? SURF_ROUGH : SURF_WATER;
    }
    return (SurfaceType)gs->grid[x][y].surface;
}

static float eval_sdf_density(const GolfState *gs, int gw, int gh,
                              int gx, int gy, float fx, float fy,
                              SurfaceType target, bool include_green_in_fw,
                              float *out_gx_grad, float *out_gy_grad) {
    float sum = 0.0f, wsum = 0.0f, dx_sum = 0.0f, dy_sum = 0.0f;
    const float inv_r = 1.0f / 1.36f;
    for (int oy = -1; oy <= 1; ++oy) {
        int ny = gy + oy;
        float cy = (float)ny + 0.5f;
        float dy = (fy - cy) * inv_r;
        for (int ox = -1; ox <= 1; ++ox) {
            int nx = gx + ox;
            float cx = (float)nx + 0.5f;
            float dx = (fx - cx) * inv_r;
            float r2 = dx * dx + dy * dy;
            if (r2 >= 1.0f) continue;
            float t = 1.0f - r2;
            float w = t * t;
            SurfaceType s = grid_surf_clamped(gs, gw, gh, nx, ny);
            bool match = (s == target) ||
                         (include_green_in_fw && (s == SURF_GREEN || s == SURF_TEE)) ||
                         (target == SURF_WATER && s == SURF_BRIDGE);
            wsum += w;
            if (match) {
                sum += w;
                dx_sum += -4.0f * t * dx * inv_r;
                dy_sum += -4.0f * t * dy * inv_r;
            }
        }
    }
    if (out_gx_grad) *out_gx_grad = (wsum > 1e-4f) ? (dx_sum / wsum) : 0.0f;
    if (out_gy_grad) *out_gy_grad = (wsum > 1e-4f) ? (dy_sum / wsum) : 0.0f;
    return (wsum > 1e-4f) ? (sum / wsum) : 0.0f;
}

static float eval_cartpath_dist(const GolfState *gs, int gw, int gh,
                                int gx, int gy, float fx, float fy) {
    float best_d2 = 99.0f;
    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            int ax = gx + ox, ay = gy + oy;
            SurfaceType sa = grid_surf_clamped(gs, gw, gh, ax, ay);
            if (sa != SURF_CARTPATH && sa != SURF_BRIDGE) continue;
            float p0x = (float)ax + 0.5f, p0y = (float)ay + 0.5f;
            float d0 = (fx - p0x) * (fx - p0x) + (fy - p0y) * (fy - p0y);
            if (d0 < best_d2) best_d2 = d0;
            static const int ndir[4][2] = { {1, 0}, {0, 1}, {1, 1}, {1, -1} };
            for (int k = 0; k < 4; ++k) {
                int bx = ax + ndir[k][0], by = ay + ndir[k][1];
                SurfaceType sb = grid_surf_clamped(gs, gw, gh, bx, by);
                if (sb != SURF_CARTPATH && sb != SURF_BRIDGE) continue;
                if (k >= 2) {
                    SurfaceType c1 = grid_surf_clamped(gs, gw, gh, ax + ndir[k][0], ay);
                    SurfaceType c2 = grid_surf_clamped(gs, gw, gh, ax, ay + ndir[k][1]);
                    if (c1 == SURF_CARTPATH || c2 == SURF_CARTPATH) continue;
                }
                float p1x = (float)bx + 0.5f, p1y = (float)by + 0.5f;
                float vx = p1x - p0x, vy = p1y - p0y;
                float t = ((fx - p0x) * vx + (fy - p0y) * vy) / (vx * vx + vy * vy);
                if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
                float qx = p0x + vx * t, qy = p0y + vy * t;
                float d2 = (fx - qx) * (fx - qx) + (fy - qy) * (fy - qy);
                if (d2 < best_d2) best_d2 = d2;
            }
        }
    }
    return (best_d2 < 90.0f) ? sqrtf(best_d2) : 99.0f;
}

static uint64_t compute_course_hash(const GolfState *gs, const uint8_t *shmap192) {
    uint64_t h = 14695981039346656037ULL;
    auto mix = [&](uint8_t b) { h ^= (uint64_t)b; h *= 1099511628211ULL; };
    int gw = active_gw(gs), gh = active_gh(gs);
    mix((uint8_t)gs->theme);
    mix((uint8_t)gw);
    mix((uint8_t)gh);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            mix(gs->grid[x][y].surface);
            mix((uint8_t)gs->grid[x][y].elevation);
            mix(gs->grid[x][y].feature);
        }
    }
    if (shmap192) {
        for (int i = 0; i < 192 * 192; i += 17) mix(shmap192[i]);
    }
    return h;
}

static void theme_palette(CourseTheme theme, Vec3 &rough_c, Vec3 &collar_c, Vec3 &fw_c,
                          Vec3 &apron_c, Vec3 &green_c, Vec3 &tee_c, Vec3 &sand_c,
                          Vec3 &sod_rim, Vec3 &clay_c, Vec3 &path_c, Vec3 &bridge_c, Vec3 &bank_c) {
    if (theme == THEME_VALKENVANIA) {
        rough_c  = Vec3(0.14f, 0.23f, 0.17f);
        collar_c = Vec3(0.17f, 0.33f, 0.21f);
        fw_c     = Vec3(0.19f, 0.40f, 0.25f);
        apron_c  = Vec3(0.20f, 0.43f, 0.26f);
        green_c  = Vec3(0.23f, 0.50f, 0.30f);
        tee_c    = Vec3(0.22f, 0.44f, 0.27f);
        sand_c   = Vec3(0.58f, 0.54f, 0.46f);
        sod_rim  = Vec3(0.11f, 0.18f, 0.13f);
        clay_c   = Vec3(0.32f, 0.28f, 0.24f);
        path_c   = Vec3(0.38f, 0.37f, 0.42f);
        bridge_c = Vec3(0.33f, 0.24f, 0.18f);
        bank_c   = Vec3(0.23f, 0.24f, 0.26f);
    } else if (theme == THEME_LA_PLAYA) {
        rough_c  = Vec3(0.76f, 0.65f, 0.48f);
        collar_c = Vec3(0.45f, 0.59f, 0.30f);
        fw_c     = Vec3(0.36f, 0.61f, 0.25f);
        apron_c  = Vec3(0.35f, 0.65f, 0.28f);
        green_c  = Vec3(0.33f, 0.70f, 0.29f);
        tee_c    = Vec3(0.39f, 0.64f, 0.28f);
        sand_c   = Vec3(0.92f, 0.82f, 0.62f);
        sod_rim  = Vec3(0.36f, 0.35f, 0.20f);
        clay_c   = Vec3(0.68f, 0.49f, 0.32f);
        path_c   = Vec3(0.72f, 0.66f, 0.56f);
        bridge_c = Vec3(0.55f, 0.39f, 0.25f);
        bank_c   = Vec3(0.60f, 0.51f, 0.38f);
    } else {
        rough_c  = Vec3(0.18f, 0.44f, 0.16f);
        collar_c = Vec3(0.23f, 0.56f, 0.19f);
        fw_c     = Vec3(0.28f, 0.67f, 0.21f);
        apron_c  = Vec3(0.31f, 0.72f, 0.24f);
        green_c  = Vec3(0.35f, 0.78f, 0.27f);
        tee_c    = Vec3(0.32f, 0.71f, 0.24f);
        sand_c   = Vec3(0.92f, 0.84f, 0.64f);
        sod_rim  = Vec3(0.16f, 0.36f, 0.13f);
        clay_c   = Vec3(0.56f, 0.45f, 0.30f);
        path_c   = Vec3(0.67f, 0.67f, 0.64f);
        bridge_c = Vec3(0.55f, 0.38f, 0.23f);
        bank_c   = Vec3(0.42f, 0.40f, 0.33f);
    }
}

static void ensure_course_caches(const GolfState *gs, const uint8_t *shmap192) {
    int gw = active_gw(gs), gh = active_gh(gs);
    uint64_t ch = compute_course_hash(gs, shmap192);
    if (s_course_albedo_tex && s_course_data_tex && s_course_cache_hash == ch && s_cache_gw == gw && s_cache_gh == gh) {
        return;
    }
    s_course_cache_hash = ch;
    s_cache_gw = gw;
    s_cache_gh = gh;

    /* 1. Bake 4x heightfield & smooth normals into CPU cache (turns 110k bicubic taps/frame into O(1) bilinear!) */
    int hw = gw * HF_SUB + 1;
    int hh = gh * HF_SUB + 1;
    const float hstep = 1.0f / (float)HF_SUB;
    for (int iy = 0; iy < hh; ++iy) {
        float wy = clampf((float)iy * hstep, 0.0f, (float)gh);
        for (int ix = 0; ix < hw; ++ix) {
            float wx = clampf((float)ix * hstep, 0.0f, (float)gw);
            s_hfield[iy * hw + ix] = (float)golf_get_ground_z_smooth(gs, wx, wy) / (float)FIXED_ONE;
        }
    }
    const float inv_2dx = 1.0f / (2.0f * hstep * 30.0f);
    for (int iy = 0; iy < hh; ++iy) {
        int ym = (iy > 0) ? (iy - 1) : 0;
        int yp = (iy < hh - 1) ? (iy + 1) : (hh - 1);
        for (int ix = 0; ix < hw; ++ix) {
            int xm = (ix > 0) ? (ix - 1) : 0;
            int xp = (ix < hw - 1) ? (ix + 1) : (hw - 1);
            float hL = s_hfield[iy * hw + xm];
            float hR = s_hfield[iy * hw + xp];
            float hD = s_hfield[ym * hw + ix];
            float hU = s_hfield[yp * hw + ix];
            s_nfield[iy * hw + ix] = normalize3(Vec3((hL - hR) * inv_2dx, (hD - hU) * inv_2dx, 1.0f));
        }
    }

    /* 2. Bake 8x Curved-SDF Course Albedo + Continuous Surface Weight/Shadow GPU Textures */
    const int SUB = 8;
    int tw = gw * SUB;
    int th = gh * SUB;
    size_t npx = (size_t)tw * (size_t)th;
    uint8_t *alb = (uint8_t *)malloc(npx * 4);
    uint8_t *dat = (uint8_t *)malloc(npx * 4);
    if (!alb || !dat) { free(alb); free(dat); return; }

    Vec3 rough_c, collar_c, fw_c, apron_c, green_c, tee_c, sand_c, sod_rim, clay_c, path_c, bridge_c, bank_c;
    theme_palette(gs->theme, rough_c, collar_c, fw_c, apron_c, green_c, tee_c, sand_c, sod_rim, clay_c, path_c, bridge_c, bank_c);

    for (int ty = 0; ty < th; ++ty) {
        float fy = ((float)ty + 0.5f) / (float)SUB;
        int gy = clampi((int)fy, 0, gh - 1);
        float sh_v = (fy / (float)gh) * 191.0f;
        int sy0 = clampi((int)sh_v, 0, 191), sy1 = clampi(sy0 + 1, 0, 191);
        float sft = sh_v - (float)sy0;
        for (int tx = 0; tx < tw; ++tx) {
            float fx = ((float)tx + 0.5f) / (float)SUB;
            int gx = clampi((int)fx, 0, gw - 1);
            SurfaceType tile_surf = (SurfaceType)gs->grid[gx][gy].surface;

            float sh = 1.0f;
            if (shmap192) {
                float sh_u = (fx / (float)gw) * 191.0f;
                int sx0 = clampi((int)sh_u, 0, 191), sx1 = clampi(sx0 + 1, 0, 191);
                float sfs = sh_u - (float)sx0;
                float s00 = (float)shmap192[sy0 * 192 + sx0];
                float s10 = (float)shmap192[sy0 * 192 + sx1];
                float s01 = (float)shmap192[sy1 * 192 + sx0];
                float s11 = (float)shmap192[sy1 * 192 + sx1];
                float s0 = s00 + (s10 - s00) * sfs;
                float s1 = s01 + (s11 - s01) * sfs;
                sh = 1.0f - ((s0 + (s1 - s0) * sft) / 255.0f) * 0.50f;
            }

            float lobe = organic_noise2f(fx * 2.25f + 11.3f, fy * 2.25f + 7.1f) * 0.068f +
                         organic_noise2f(fx * 4.90f + 3.7f,  fy * 4.90f + 19.4f) * 0.028f;

            float water_w = 0.0f, sand_w = 0.0f, turf_w = 0.0f, lip_ao = 1.0f;
            Vec3 c = rough_c;

            /* Fast check for uniform 3x3 non-path tiles */
            bool uniform_3x3 = (tile_surf != SURF_CARTPATH && tile_surf != SURF_BRIDGE && tile_surf != SURF_TEE);
            for (int oy = -1; oy <= 1 && uniform_3x3; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    if (grid_surf_clamped(gs, gw, gh, gx + ox, gy + oy) != tile_surf) {
                        uniform_3x3 = false;
                        break;
                    }
                }
            }

            if (uniform_3x3) {
                if (tile_surf == SURF_WATER)     { c = Vec3(0.06f, 0.27f, 0.46f); water_w = 1.0f; }
                else if (tile_surf == SURF_FAIRWAY) { c = fw_c;    turf_w = 0.57f; }
                else if (tile_surf == SURF_GREEN)   { c = green_c; turf_w = 0.98f; }
                else if (tile_surf == SURF_SAND)    { c = sand_c;  sand_w = 1.0f;  }
                else                                { c = rough_c; turf_w = 0.0f;  }
            } else if (tile_surf == SURF_BRIDGE) {
                float plank = (((int)(fx * 6.0f + fy * 6.0f)) & 1) ? 0.94f : 1.06f;
                c = bridge_c * plank;
                turf_w = 0.0f;
            } else {
                float wg_x = 0.0f, wg_y = 0.0f;
                float d_water = eval_sdf_density(gs, gw, gh, gx, gy, fx, fy, SURF_WATER, false, &wg_x, &wg_y) + lobe * 0.58f - 0.48f;
                if (d_water >= 0.0f) {
                    water_w = clampf(0.10f + d_water * 2.65f, 0.08f, 1.0f);
                    c = bank_c;
                    lip_ao = 0.90f + 0.10f * clampf(d_water * 8.0f, 0.0f, 1.0f);
                } else {
                    /* Soft wet shoreline bank */
                    if (d_water > -0.055f) {
                        float bt = (d_water + 0.055f) / 0.055f;
                        c = lerpv(c, bank_c, bt * 0.72f);
                        lip_ao = 0.86f + 0.14f * (1.0f - bt);
                        if (d_water > -0.025f) {
                            water_w = clampf((d_water + 0.025f) / 0.025f * 0.12f, 0.0f, 0.12f);
                        }
                    }

                    /* Smooth non-scalloped fairway collar & fairway */
                    float d_fw = eval_sdf_density(gs, gw, gh, gx, gy, fx, fy, SURF_FAIRWAY, true, NULL, NULL) + lobe * 0.20f - 0.45f;
                    if (d_fw > -0.095f) {
                        if (d_fw < 0.0f) {
                            float ft = (d_fw + 0.095f) / 0.095f;
                            c = lerpv(c, collar_c, ft * 0.90f);
                            turf_w = ft * 0.26f;
                        } else {
                            float ft = clampf(d_fw / 0.085f, 0.0f, 1.0f);
                            c = lerpv(collar_c, fw_c, ft);
                            turf_w = 0.26f + ft * 0.31f;
                        }
                    }

                    /* Smooth rounded putting green & frog-hair apron */
                    float d_grn = eval_sdf_density(gs, gw, gh, gx, gy, fx, fy, SURF_GREEN, false, NULL, NULL) + lobe * 0.22f - 0.44f;
                    if (d_grn > -0.085f) {
                        if (d_grn < 0.0f) {
                            float gt = (d_grn + 0.085f) / 0.085f;
                            c = lerpv(c, apron_c, gt * 0.92f);
                            turf_w = clampf(turf_w + gt * 0.28f, 0.0f, 0.80f);
                        } else {
                            float gt = clampf(d_grn / 0.065f, 0.0f, 1.0f);
                            c = lerpv(apron_c, green_c, gt);
                            turf_w = 0.72f + gt * 0.26f;
                        }
                    }

                    /* Soft manicured rounded Tee Box deck (NO grey border!) */
                    float d_tee = eval_sdf_density(gs, gw, gh, gx, gy, fx, fy, SURF_TEE, false, NULL, NULL) - 0.44f;
                    if (d_tee > -0.07f) {
                        float tt = clampf((d_tee + 0.07f) / 0.14f, 0.0f, 1.0f);
                        c = lerpv(c, tee_c, tt * 0.96f);
                        turf_w = clampf(turf_w + tt * (0.82f - turf_w), 0.0f, 0.92f);
                    }

                    /* Organic Augusta kidney sand bunkers with recessed 3D sod & clay lip */
                    float sg_x = 0.0f, sg_y = 0.0f;
                    float d_sand = eval_sdf_density(gs, gw, gh, gx, gy, fx, fy, SURF_SAND, false, &sg_x, &sg_y) + lobe * 1.05f - 0.42f;
                    if (d_sand > -0.055f) {
                        if (d_sand < 0.0f) {
                            float rt = (d_sand + 0.055f) / 0.055f;
                            c = lerpv(c, sod_rim, rt * 0.86f);
                            turf_w *= (1.0f - rt * 0.7f);
                            lip_ao *= (1.0f - rt * 0.18f);
                        } else {
                            float sun_wall = (sg_x + sg_y) * 0.707f;
                            float lip_w = (sun_wall > 0.0f) ? 0.145f : 0.060f;
                            Vec3 sc = sand_c;
                            float st = clampf(d_sand / 0.07f, 0.0f, 1.0f);
                            if (d_sand < lip_w) {
                                float lt = d_sand / lip_w;
                                if (sun_wall > 0.04f) {
                                    sc = lerpv(clay_c * 0.74f, sand_c, lt * lt);
                                    lip_ao *= (0.58f + 0.42f * lt);
                                } else {
                                    sc = lerpv(clay_c * 1.06f, sand_c, lt);
                                    lip_ao *= (0.88f + 0.12f * lt);
                                }
                            }
                            c = lerpv(sod_rim, sc, st);
                            sand_w = st;
                            turf_w *= (1.0f - st);
                        }
                    }

                    /* Smooth continuous winding cartpath capsule */
                    float d_path = eval_cartpath_dist(gs, gw, gh, gx, gy, fx, fy);
                    if (d_path < 0.30f) {
                        float edge = 0.24f;
                        if (d_path > edge) {
                            float pt = (0.30f - d_path) / 0.06f;
                            c = lerpv(c, path_c * 0.78f, pt * 0.65f);
                        } else {
                            float pt = clampf((edge - d_path) / 0.04f, 0.0f, 1.0f);
                            c = lerpv(path_c * 0.78f, path_c, pt);
                            turf_w *= (1.0f - pt * 0.95f);
                            sand_w *= (1.0f - pt * 0.95f);
                        }
                    }
                }
            }

            size_t idx = ((size_t)ty * (size_t)tw + (size_t)tx) * 4;
            alb[idx + 0] = (uint8_t)clampi((int)(c.x * 255.0f), 0, 255);
            alb[idx + 1] = (uint8_t)clampi((int)(c.y * 255.0f), 0, 255);
            alb[idx + 2] = (uint8_t)clampi((int)(c.z * 255.0f), 0, 255);
            alb[idx + 3] = 255;

            dat[idx + 0] = (uint8_t)clampi((int)(water_w * 255.0f), 0, 255);
            dat[idx + 1] = (uint8_t)clampi((int)(sand_w  * 255.0f), 0, 255);
            dat[idx + 2] = (uint8_t)clampi((int)(turf_w  * 255.0f), 0, 255);
            dat[idx + 3] = (uint8_t)clampi((int)(clampf(sh * lip_ao, 0.38f, 1.0f) * 255.0f), 0, 255);
        }
    }

    gl.ActiveTexture(GLU_TEXTURE0);
    if (!s_course_albedo_tex) gl.GenTextures(1, &s_course_albedo_tex);
    gl.BindTexture(GLU_TEXTURE_2D, s_course_albedo_tex);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, tw, th, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, alb);

    if (!s_course_data_tex) gl.GenTextures(1, &s_course_data_tex);
    gl.BindTexture(GLU_TEXTURE_2D, s_course_data_tex);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_S, GLU_CLAMP_TO_EDGE);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_WRAP_T, GLU_CLAMP_TO_EDGE);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, tw, th, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, dat);

    free(alb);
    free(dat);
}

/* O(1) bilinear cached heightfield sampling inside course + scenic out-of-bounds vista terrain */
static float fast_sample_h3d(const GolfState *gs, float wx, float wy) {
    int gw = s_cache_gw, gh = s_cache_gh;
    if (wx >= 0.0f && wy >= 0.0f && wx <= (float)gw && wy <= (float)gh) {
        int hw = gw * HF_SUB + 1;
        float gx = wx * (float)HF_SUB;
        float gy = wy * (float)HF_SUB;
        int x0 = clampi((int)gx, 0, gw * HF_SUB - 1);
        int y0 = clampi((int)gy, 0, gh * HF_SUB - 1);
        float fx = gx - (float)x0, fy = gy - (float)y0;
        float h00 = s_hfield[y0 * hw + x0];
        float h10 = s_hfield[y0 * hw + x0 + 1];
        float h01 = s_hfield[(y0 + 1) * hw + x0];
        float h11 = s_hfield[(y0 + 1) * hw + x0 + 1];
        float h0 = h00 + (h10 - h00) * fx;
        float h1 = h01 + (h11 - h01) * fx;
        return h0 + (h1 - h0) * fy;
    }
    float cx = clampf(wx, 0.0f, (float)gw);
    float cy = clampf(wy, 0.0f, (float)gh);
    int hw = gw * HF_SUB + 1;
    int ix = clampi((int)(cx * (float)HF_SUB + 0.5f), 0, gw * HF_SUB);
    int iy = clampi((int)(cy * (float)HF_SUB + 0.5f), 0, gh * HF_SUB);
    float edge_h = s_hfield[iy * hw + ix];
    float dx = wx - cx, dy = wy - cy;
    float od = sqrtf(dx * dx + dy * dy);
    if (gs->theme == THEME_LA_PLAYA) {
        float dune = sinf(wx * 0.14f) * cosf(wy * 0.12f) * 8.5f +
                     ((od > 18.0f) ? (od - 18.0f) * 1.4f * (0.55f + 0.45f * sinf(wx * 0.11f + wy * 0.09f)) : 0.0f);
        return edge_h + dune * clampf(od / 6.0f, 0.0f, 1.0f);
    }
    if (gs->theme == THEME_VALKENVANIA) {
        float moat = edge_h * expf(-od * 0.30f) - 2.4f * clampf(od / 3.5f, 0.0f, 1.0f);
        if (od > 26.0f) {
            float cliff = (od - 26.0f) * 0.65f * (0.35f + 0.65f * fabsf(sinf(wx * 0.08f) * cosf(wy * 0.07f)));
            moat += cliff;
        }
        return moat;
    }
    /* Bushwood: open coastal bay + distant scenic emerald coastal bluffs/islands beyond 42 tiles */
    float ocean = edge_h * expf(-od * 0.32f) - 2.2f * clampf(od / 3.5f, 0.0f, 1.0f);
    if (od > 42.0f) {
        float island = (sinf(wx * 0.055f + 0.8f) * cosf(wy * 0.048f - 0.5f) - 0.18f);
        if (island > 0.0f) {
            float ramp = clampf((od - 42.0f) / 28.0f, 0.0f, 1.0f);
            ocean += island * 26.0f * ramp;
        }
    }
    return ocean;
}

static Vec3 fast_sample_norm3d(const GolfState *gs, float wx, float wy) {
    int gw = s_cache_gw, gh = s_cache_gh;
    if (wx >= 0.0f && wy >= 0.0f && wx <= (float)gw && wy <= (float)gh) {
        int hw = gw * HF_SUB + 1;
        float gx = wx * (float)HF_SUB;
        float gy = wy * (float)HF_SUB;
        int x0 = clampi((int)gx, 0, gw * HF_SUB - 1);
        int y0 = clampi((int)gy, 0, gh * HF_SUB - 1);
        float fx = gx - (float)x0, fy = gy - (float)y0;
        const Vec3 &n00 = s_nfield[y0 * hw + x0];
        const Vec3 &n10 = s_nfield[y0 * hw + x0 + 1];
        const Vec3 &n01 = s_nfield[(y0 + 1) * hw + x0];
        const Vec3 &n11 = s_nfield[(y0 + 1) * hw + x0 + 1];
        return normalize3(lerpv(lerpv(n00, n10, fx), lerpv(n01, n11, fx), fy));
    }
    const float eps = 1.2f;
    float hL = fast_sample_h3d(gs, wx - eps, wy);
    float hR = fast_sample_h3d(gs, wx + eps, wy);
    float hD = fast_sample_h3d(gs, wx, wy - eps);
    float hU = fast_sample_h3d(gs, wx, wy + eps);
    return normalize3(Vec3((hL - hR) / (2.0f * eps * 30.0f), (hD - hU) / (2.0f * eps * 30.0f), 1.0f));
}

static void theme_fog_hor_sun(CourseTheme theme, Vec3 &hor, Vec3 &fog, Vec3 &sun_dir) {
    if (theme == THEME_LA_PLAYA) {
        hor = Vec3(0.96f, 0.81f, 0.59f);
        fog = Vec3(0.92f, 0.78f, 0.58f);
        sun_dir = normalize3(Vec3(-0.62f, -0.48f, 0.34f));
    } else if (theme == THEME_VALKENVANIA) {
        hor = Vec3(0.24f, 0.30f, 0.44f);
        fog = Vec3(0.18f, 0.23f, 0.36f);
        sun_dir = normalize3(Vec3(-0.58f, -0.46f, 0.30f));
    } else {
        hor = Vec3(0.84f, 0.91f, 0.97f);
        fog = Vec3(0.74f, 0.85f, 0.94f);
        sun_dir = normalize3(Vec3(-0.62f, -0.48f, 0.34f));
    }
}

struct ClipVert {
    float cx, cy, cz, cw;
    float u, v;
    float r, g, b, a;
};

static inline float rz_to_ndc_z(float rz) {
    const float zn = 0.22f, zf = 320.0f;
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

    if (s_spr_prog.a_clip >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_clip);
        gl.VertexAttribPointer((GLuint)s_spr_prog.a_clip, 4, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)0);
    }
    if (s_spr_prog.a_uv >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_uv);
        gl.VertexAttribPointer((GLuint)s_spr_prog.a_uv,   2, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)(4 * sizeof(float)));
    }
    if (s_spr_prog.a_col >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_spr_prog.a_col);
        gl.VertexAttribPointer((GLuint)s_spr_prog.a_col,  4, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(ClipVert), (const void *)(6 * sizeof(float)));
    }

    gl.DrawElements(GLU_TRIANGLES, ic, GLU_UNSIGNED_SHORT, (const void *)0);

    if (s_spr_prog.a_clip >= 0) gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_clip);
    if (s_spr_prog.a_uv >= 0)   gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_uv);
    if (s_spr_prog.a_col >= 0)  gl.DisableVertexAttribArray((GLuint)s_spr_prog.a_col);
}

static void render_sky_and_mountains_gl(const GolfState *gs, const GlUltraCamera *cam,
                                        int W, int H, bool reflected, uint32_t tick) {
    Vec3 hor, fog, sun_dir;
    theme_fog_hor_sun(gs->theme, hor, fog, sun_dir);

    gl.Disable(GLU_DEPTH_TEST);
    gl.DepthMask(GLU_FALSE);

    static const float quad_xy[8] = { -1.0f, -1.0f,  1.0f, -1.0f,  -1.0f, 1.0f,  1.0f, 1.0f };
    static const uint16_t quad_ib[6] = { 0, 1, 2, 1, 3, 2 };

    gl.UseProgram(s_sky_prog.prog);
    gl.Uniform2f(s_sky_prog.u_cam_fwd, cam->fwd_x, cam->fwd_y);
    gl.Uniform2f(s_sky_prog.u_cam_rgt, cam->rgt_x, cam->rgt_y);
    gl.Uniform4f(s_sky_prog.u_proj, cam->focal_px, cam->pitch_y_off, (float)W, (float)H);
    gl.Uniform1f(s_sky_prog.u_time, (float)tick / 60.0f);
    gl.Uniform1f(s_sky_prog.u_theme, (float)((int)gs->theme));
    gl.Uniform1f(s_sky_prog.u_is_refl, reflected ? 1.0f : 0.0f);
    gl.Uniform3f(s_sky_prog.u_sun_dir, sun_dir.x, sun_dir.y, sun_dir.z);

    gl.BindBuffer(GLU_ARRAY_BUFFER, s_vbo);
    gl.BufferData(GLU_ARRAY_BUFFER, (GLsizeiptr)sizeof(quad_xy), quad_xy, GLU_DYNAMIC_DRAW);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, s_ibo);
    gl.BufferData(GLU_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)sizeof(quad_ib), quad_ib, GLU_DYNAMIC_DRAW);

    if (s_sky_prog.a_pos >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_sky_prog.a_pos);
        gl.VertexAttribPointer((GLuint)s_sky_prog.a_pos, 2, GLU_FLOAT, GLU_FALSE, (GLsizei)(2 * sizeof(float)), (const void *)0);
    }
    gl.DrawElements(GLU_TRIANGLES, 6, GLU_UNSIGNED_SHORT, (const void *)0);
    if (s_sky_prog.a_pos >= 0) gl.DisableVertexAttribArray((GLuint)s_sky_prog.a_pos);

    gl.DepthMask(GLU_TRUE);
    gl.Enable(GLU_DEPTH_TEST);
}

struct TerrainGLVert {
    float wx, wy, wz;
    float nx, ny, nz;
};

static const int GL_MAIN_NZ = 96;
static const int GL_MAIN_NX = 104;
static const int GL_REFL_NZ = 48;
static const int GL_REFL_NX = 52;

static TerrainGLVert s_main_tverts[GL_MAIN_NZ * GL_MAIN_NX];
static uint16_t      s_main_tidx[(GL_MAIN_NZ - 1) * (GL_MAIN_NX - 1) * 6];
static float         s_main_rings[GL_MAIN_NZ];

static TerrainGLVert s_refl_tverts[GL_REFL_NZ * GL_REFL_NX];
static uint16_t      s_refl_tidx[(GL_REFL_NZ - 1) * (GL_REFL_NX - 1) * 6];
static float         s_refl_rings[GL_REFL_NZ];
static bool          s_gl_mesh_init = false;

static void init_gl_terrain_rings() {
    if (s_gl_mesh_init) return;
    {
        const float z0 = 0.28f, z1 = 235.0f;
        for (int iz = 0; iz < GL_MAIN_NZ; ++iz) {
            float t = (float)iz / (float)(GL_MAIN_NZ - 1);
            s_main_rings[iz] = z0 * powf(z1 / z0, t);
        }
        int k = 0;
        for (int iz = 0; iz < GL_MAIN_NZ - 1; ++iz) {
            for (int ix = 0; ix < GL_MAIN_NX - 1; ++ix) {
                uint16_t i00 = (uint16_t)(iz * GL_MAIN_NX + ix);
                uint16_t i10 = (uint16_t)(iz * GL_MAIN_NX + ix + 1);
                uint16_t i01 = (uint16_t)((iz + 1) * GL_MAIN_NX + ix);
                uint16_t i11 = (uint16_t)((iz + 1) * GL_MAIN_NX + ix + 1);
                s_main_tidx[k++] = i00; s_main_tidx[k++] = i10; s_main_tidx[k++] = i01;
                s_main_tidx[k++] = i10; s_main_tidx[k++] = i11; s_main_tidx[k++] = i01;
            }
        }
    }
    {
        const float z0 = 0.35f, z1 = 150.0f;
        for (int iz = 0; iz < GL_REFL_NZ; ++iz) {
            float t = (float)iz / (float)(GL_REFL_NZ - 1);
            s_refl_rings[iz] = z0 * powf(z1 / z0, t);
        }
        int k = 0;
        for (int iz = 0; iz < GL_REFL_NZ - 1; ++iz) {
            for (int ix = 0; ix < GL_REFL_NX - 1; ++ix) {
                uint16_t i00 = (uint16_t)(iz * GL_REFL_NX + ix);
                uint16_t i10 = (uint16_t)(iz * GL_REFL_NX + ix + 1);
                uint16_t i01 = (uint16_t)((iz + 1) * GL_REFL_NX + ix);
                uint16_t i11 = (uint16_t)((iz + 1) * GL_REFL_NX + ix + 1);
                s_refl_tidx[k++] = i00; s_refl_tidx[k++] = i10; s_refl_tidx[k++] = i01;
                s_refl_tidx[k++] = i10; s_refl_tidx[k++] = i11; s_refl_tidx[k++] = i01;
            }
        }
    }
    s_gl_mesh_init = true;
}

static void render_terrain_mesh_gl(const GolfState *gs, const GlUltraCamera *cam,
                                   int W, int H, float water_z, bool reflected,
                                   bool low_res, uint32_t tick) {
    init_gl_terrain_rings();
    int gw = s_cache_gw, gh = s_cache_gh;
    float fov_over = cam->fov_tan * 1.14f;

    int nz = low_res ? GL_REFL_NZ : GL_MAIN_NZ;
    int nx = low_res ? GL_REFL_NX : GL_MAIN_NX;
    TerrainGLVert *tverts = low_res ? s_refl_tverts : s_main_tverts;
    uint16_t      *tidx   = low_res ? s_refl_tidx   : s_main_tidx;
    const float   *rings  = low_res ? s_refl_rings  : s_main_rings;

    for (int iz = 0; iz < nz; ++iz) {
        float rz = rings[iz];
        float bx = cam->cam_x + cam->fwd_x * rz;
        float by = cam->cam_y + cam->fwd_y * rz;
        for (int ix = 0; ix < nx; ++ix) {
            float un = ((float)ix / (float)(nx - 1)) * 2.0f - 1.0f;
            float rx = un * rz * fov_over;
            float wx = bx + cam->rgt_x * rx;
            float wy = by + cam->rgt_y * rx;
            float wz = fast_sample_h3d(gs, wx, wy);
            Vec3 n = fast_sample_norm3d(gs, wx, wy);

            TerrainGLVert &tv = tverts[iz * nx + ix];
            tv.wx = wx; tv.wy = wy; tv.wz = wz;
            tv.nx = n.x; tv.ny = n.y; tv.nz = n.z;
        }
    }

    Vec3 hor, fog, sun_dir;
    theme_fog_hor_sun(gs->theme, hor, fog, sun_dir);

    gl.UseProgram(s_terr_prog.prog);
    gl.Uniform3f(s_terr_prog.u_cam_pos, cam->cam_x, cam->cam_y, cam->cam_z);
    gl.Uniform2f(s_terr_prog.u_cam_fwd, cam->fwd_x, cam->fwd_y);
    gl.Uniform2f(s_terr_prog.u_cam_rgt, cam->rgt_x, cam->rgt_y);
    gl.Uniform4f(s_terr_prog.u_proj, cam->focal_px, cam->pitch_y_off, (float)W, (float)H);
    gl.Uniform1f(s_terr_prog.u_time, (float)tick / 60.0f);
    gl.Uniform1f(s_terr_prog.u_theme, (float)((int)gs->theme));
    gl.Uniform3f(s_terr_prog.u_fog_col, fog.x, fog.y, fog.z);
    gl.Uniform3f(s_terr_prog.u_sky_hor, hor.x, hor.y, hor.z);
    gl.Uniform3f(s_terr_prog.u_sun_dir, sun_dir.x, sun_dir.y, sun_dir.z);
    gl.Uniform2f(s_terr_prog.u_grid_size, (float)gw, (float)gh);
    gl.Uniform1f(s_terr_prog.u_is_refl, reflected ? 1.0f : 0.0f);
    gl.Uniform1f(s_terr_prog.u_water_z, water_z);

    gl.ActiveTexture(GLU_TEXTURE0);
    gl.BindTexture(GLU_TEXTURE_2D, s_course_albedo_tex ? s_course_albedo_tex : s_white_tex);
    gl.Uniform1i(s_terr_prog.u_course_albedo, 0);

    gl.ActiveTexture(GLU_TEXTURE1);
    gl.BindTexture(GLU_TEXTURE_2D, s_refl_tex ? s_refl_tex : s_white_tex);
    gl.Uniform1i(s_terr_prog.u_refl_tex, 1);

    gl.ActiveTexture(GLU_TEXTURE2);
    gl.BindTexture(GLU_TEXTURE_2D, s_course_data_tex ? s_course_data_tex : s_white_tex);
    gl.Uniform1i(s_terr_prog.u_course_data, 2);

    gl.BindBuffer(GLU_ARRAY_BUFFER, s_vbo);
    gl.BufferData(GLU_ARRAY_BUFFER, (GLsizeiptr)((size_t)(nz * nx) * sizeof(TerrainGLVert)), tverts, GLU_DYNAMIC_DRAW);
    gl.BindBuffer(GLU_ELEMENT_ARRAY_BUFFER, s_ibo);
    gl.BufferData(GLU_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)((nz - 1) * (nx - 1) * 6) * sizeof(uint16_t)), tidx, GLU_DYNAMIC_DRAW);

    if (s_terr_prog.a_pos >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_terr_prog.a_pos);
        gl.VertexAttribPointer((GLuint)s_terr_prog.a_pos,  3, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(TerrainGLVert), (const void *)0);
    }
    if (s_terr_prog.a_norm >= 0) {
        gl.EnableVertexAttribArray((GLuint)s_terr_prog.a_norm);
        gl.VertexAttribPointer((GLuint)s_terr_prog.a_norm, 3, GLU_FLOAT, GLU_FALSE, (GLsizei)sizeof(TerrainGLVert), (const void *)(3 * sizeof(float)));
    }

    gl.DrawElements(GLU_TRIANGLES, (nz - 1) * (nx - 1) * 6, GLU_UNSIGNED_SHORT, (const void *)0);

    if (s_terr_prog.a_pos >= 0)  gl.DisableVertexAttribArray((GLuint)s_terr_prog.a_pos);
    if (s_terr_prog.a_norm >= 0) gl.DisableVertexAttribArray((GLuint)s_terr_prog.a_norm);
    gl.ActiveTexture(GLU_TEXTURE0);
}

/* Lush Clustered 3D Rough Fescue Tufts & Sunlit Wildflower Tips (DepthMask OFF) */
static void render_foreground_grass_blades_gl(const GolfState *gs, const GlUltraCamera *cam,
                                              int W, int H, uint32_t tick) {
    int gw = active_gw(gs), gh = active_gh(gs);
    Vec3 hor, fog, sun_dir;
    theme_fog_hor_sun(gs->theme, hor, fog, sun_dir);

    static ClipVert vb[6000];
    static uint16_t ib[6000];
    int vc = 0, ic = 0;

    float t_sec = (float)tick / 60.0f;
    float wind_mph = (float)gs->wind.speed / (float)FIXED_ONE;
    float gust = 0.055f + clampf(wind_mph * 0.006f, 0.0f, 0.13f);

    gl.DepthMask(GLU_FALSE);
    int c_gx = (int)floorf(cam->cam_x), c_gy = (int)floorf(cam->cam_y);
    for (int dy = -13; dy <= 13; ++dy) {
        for (int dx = -13; dx <= 13; ++dx) {
            int gx = c_gx + dx, gy = c_gy + dy;
            if (gx < 0 || gx >= gw || gy < 0 || gy >= gh) continue;
            if ((SurfaceType)gs->grid[gx][gy].surface != SURF_ROUGH) continue;
            const int clumps = 4;
            for (int c = 0; c < clumps && vc + 15 < 5990; ++c) {
                uint32_t h = (uint32_t)(gx * 73856093 ^ gy * 19349663 ^ c * 83492791);
                float ox = (float)(h & 255u) / 255.0f;
                float oy = (float)((h >> 8) & 255u) / 255.0f;
                float wx = (float)gx + ox;
                float wy = (float)gy + oy;
                float pdx = wx - cam->cam_x, pdy = wy - cam->cam_y;
                float rz = pdx * cam->fwd_x + pdy * cam->fwd_y;
                if (rz < 0.55f || rz > 13.5f) continue;
                float rx = pdx * cam->rgt_x + pdy * cam->rgt_y;
                if (fabsf(rx) > rz * cam->fov_tan * 1.08f) continue;

                float gz = fast_sample_h3d(gs, wx, wy);
                float sx0, sy0, rz0;
                if (!project_gl(cam, W, H, wx, wy, gz, &sx0, &sy0, &rz0)) continue;
                float fade = 1.0f - clampf((rz0 - 9.0f) / 4.5f, 0.0f, 1.0f);
                if (fade <= 0.04f) continue;

                float wave = sinf(t_sec * 2.4f + wx * 1.45f + wy * 1.15f) * gust;
                float base_h = 2.6f + ((float)((h >> 16) & 31u) / 31.0f) * 2.8f;
                float hw = clampf((cam->focal_px / rz0) * 0.015f, 1.0f, 4.2f);
                float cz = rz_to_ndc_z(rz0) * rz0;
                bool wildflower = (gs->theme == THEME_BUSHWOOD) && ((h % 9u) == 0u);

                Vec3 c_base, c_tip;
                if (gs->theme == THEME_LA_PLAYA) {
                    c_base = Vec3(0.45f, 0.40f, 0.22f);
                    c_tip  = Vec3(0.80f, 0.72f, 0.42f);
                } else if (gs->theme == THEME_VALKENVANIA) {
                    c_base = Vec3(0.09f, 0.16f, 0.12f);
                    c_tip  = Vec3(0.24f, 0.38f, 0.28f);
                } else {
                    c_base = Vec3(0.11f, 0.30f, 0.10f);
                    c_tip  = Vec3(0.44f, 0.69f, 0.25f);
                }

                for (int b = 0; b < 3; ++b) {
                    float fan = (float)(b - 1) * 0.11f;
                    float bh = base_h * (b == 1 ? 1.15f : 0.88f);
                    float sx1, sy1, rz1;
                    float twx = wx + cam->rgt_x * (fan + wave);
                    float twy = wy + cam->rgt_y * (fan + wave);
                    if (!project_gl(cam, W, H, twx, twy, gz + bh, &sx1, &sy1, &rz1)) continue;
                    Vec3 tc = (wildflower && b == 1) ? Vec3(0.98f, 0.88f, 0.42f) : c_tip;
                    uint16_t base = (uint16_t)vc;
                    vb[vc++] = { (2.0f * (sx0 - hw) / (float)W - 1.0f) * rz0, (2.0f * sy0 / (float)H - 1.0f) * rz0, cz, rz0, 0.0f, 1.0f, c_base.x, c_base.y, c_base.z, fade };
                    vb[vc++] = { (2.0f * (sx0 + hw) / (float)W - 1.0f) * rz0, (2.0f * sy0 / (float)H - 1.0f) * rz0, cz, rz0, 1.0f, 1.0f, c_base.x, c_base.y, c_base.z, fade };
                    vb[vc++] = { (2.0f * sx1 / (float)W - 1.0f) * rz0,        (2.0f * sy1 / (float)H - 1.0f) * rz0, cz, rz0, 0.5f, 0.0f, tc.x, tc.y, tc.z, fade };
                    ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
                }
            }
        }
    }
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog, 0.0f);
    gl.DepthMask(GLU_TRUE);
}

static int world_ang_to_cam_dir4(const GlUltraCamera *cam, uint8_t world_angle) {
    float rad = ((float)world_angle / 256.0f) * 2.0f * (float)M_PI;
    float wx = cosf(rad), wy = sinf(rad);
    float df = wx * cam->fwd_x + wy * cam->fwd_y;
    float dr = wx * cam->rgt_x + wy * cam->rgt_y;
    if (df < 0.0f) return (dr >= 0.0f) ? 0 : 1;
    return (dr < 0.0f) ? 2 : 3;
}

struct GlBillboardItem {
    SimSpriteId sid;
    int   dir4;
    float wx, wy, wz;
    float sx, sy, rz;
    float denom;
    float sway_px;
    bool  cast_shadow;
    bool  is_fountain;
    int   gx_seed;
    GLuint  custom_tex;
    int32_t custom_w, custom_h, custom_ax, custom_ay;
    float   u0, u1;
    float   shadow_scale;
};

static const int MAX_GL_BB = 1200;
static GlBillboardItem s_gl_bbs[MAX_GL_BB];

static int cmp_gl_bb_far_to_near(const void *a, const void *b) {
    const GlBillboardItem *ba = (const GlBillboardItem *)a;
    const GlBillboardItem *bb = (const GlBillboardItem *)b;
    if (ba->rz > bb->rz) return -1;
    if (ba->rz < bb->rz) return  1;
    return 0;
}

static void draw_gl_billboard_item(const GolfState *gs, const GlUltraCamera *cam, int W, int H,
                                   const GlBillboardItem &it, bool reflected, float water_z,
                                   const Vec3 &fog_c, float anim_t) {
    int32_t sw = 0, sh = 0, sax = 0, say = 0;
    GLuint tex = 0;
    float u0 = 0.0f, u1 = 1.0f;
    if (it.custom_tex) {
        tex = it.custom_tex;
        sw = it.custom_w; sh = it.custom_h;
        sax = it.custom_ax; say = it.custom_ay;
        u0 = it.u0; u1 = it.u1;
    } else {
        tex = get_gl_sprite_tex(it.sid, it.dir4, &sw, &sh, &sax, &say);
    }
    if (!tex || sw <= 0 || sh <= 0) return;

    float scale = (cam->focal_px / it.rz) / it.denom;
    float dw = (float)sw * scale;
    float dh = (float)sh * scale;
    float x0 = it.sx - (float)sax * scale;
    float x1 = x0 + dw;
    float y0, y1;
    if (!reflected) {
        y0 = it.sy - (float)say * scale;
        y1 = y0 + dh;
    } else {
        y0 = it.sy;
        y1 = it.sy + dh * 0.88f;
    }
    if (x1 < -48.0f || x0 > (float)W + 48.0f || y1 < -48.0f || y0 > (float)H + 48.0f) return;

    /* Soft elliptical ground contact shadow elongated away from golden-hour sun */
    if (!reflected && it.cast_shadow && s_soft_glow_tex && it.rz < 95.0f && dw >= 10.0f) {
        float sh_rz = fmaxf(0.25f, it.rz + 0.03f);
        float shw = dw * 0.48f * (it.shadow_scale > 0.2f ? it.shadow_scale : 1.0f);
        float shh = dw * 0.14f * (it.shadow_scale > 0.2f ? it.shadow_scale : 1.0f);
        float shx = it.sx + dw * 0.08f;
        float shy = it.sy;
        ClipVert svb[4];
        uint16_t sib[6] = { 0, 1, 2, 1, 3, 2 };
        int svc = 0, sic = 0;
        float sa = clampf(0.42f * (1.0f - it.rz / 110.0f), 0.10f, 0.42f);
        push_screen_quad(svb, sib, svc, sic, W, H, shx - shw, shy - shh, shx + shw, shy + shh,
                         sh_rz, 0.0f, 0.0f, 1.0f, 1.0f, Vec3(0.05f, 0.09f, 0.07f), Vec3(0.05f, 0.09f, 0.07f), sa, sa);
        flush_clip_mesh(s_soft_glow_tex, svb, svc, sib, sic, fog_c, 0.0f);
    }

    float fog_t = clampf((it.rz - 48.0f) / 188.0f, 0.0f, 0.84f);
    fog_t *= fog_t;

    Vec3 c_top = (gs->theme == THEME_VALKENVANIA) ? Vec3(0.84f, 0.89f, 1.02f) :
                 ((gs->theme == THEME_LA_PLAYA)   ? Vec3(1.04f, 0.99f, 0.92f) : Vec3(1.02f, 1.01f, 0.97f));
    Vec3 c_bot = c_top * 0.84f;

    ClipVert vb[4];
    uint16_t ib[6] = { 0, 1, 2, 1, 3, 2 };
    float cz = rz_to_ndc_z(it.rz) * it.rz;
    float nx0_top = (2.0f * (x0 + it.sway_px) / (float)W - 1.0f) * it.rz;
    float nx1_top = (2.0f * (x1 + it.sway_px) / (float)W - 1.0f) * it.rz;
    float nx0_bot = (2.0f * x0 / (float)W - 1.0f) * it.rz;
    float nx1_bot = (2.0f * x1 / (float)W - 1.0f) * it.rz;
    float ny0 = (2.0f * y0 / (float)H - 1.0f) * it.rz;
    float ny1 = (2.0f * y1 / (float)H - 1.0f) * it.rz;
    float v_top = reflected ? 1.0f : 0.0f;
    float v_bot = reflected ? 0.0f : 1.0f;
    float alpha = reflected ? 0.82f : 1.0f;

    vb[0] = { nx0_top, ny0, cz, it.rz, u0, v_top, c_top.x, c_top.y, c_top.z, alpha };
    vb[1] = { nx1_top, ny0, cz, it.rz, u1, v_top, c_top.x, c_top.y, c_top.z, alpha };
    vb[2] = { nx0_bot, ny1, cz, it.rz, u0, v_bot, c_bot.x, c_bot.y, c_bot.z, alpha };
    vb[3] = { nx1_bot, ny1, cz, it.rz, u1, v_bot, c_bot.x, c_bot.y, c_bot.z, alpha };
    flush_clip_mesh(tex, vb, 4, ib, 6, fog_c, fog_t);

    if (!reflected && it.is_fountain && s_soft_glow_tex) {
        float fsx, fsy, frz;
        if (project_gl(cam, W, H, it.wx, it.wy, it.wz + 8.0f, &fsx, &fsy, &frz) && frz < 110.0f) {
            ClipVert fvb[8]; uint16_t fib[12]; int fvc = 0, fic = 0;
            float pr = clampf((cam->focal_px / frz) * 0.26f, 4.0f, 58.0f);
            float ph = pr * (1.55f + 0.22f * sinf(anim_t * 2.4f + (float)it.gx_seed));
            push_screen_quad(fvb, fib, fvc, fic, W, H, fsx - pr * 0.35f, fsy - ph, fsx + pr * 0.35f, fsy,
                             fmaxf(0.25f, frz - 0.05f), 0.0f, 0.0f, 1.0f, 1.0f, Vec3(0.92f, 0.98f, 1.0f), Vec3(0.78f, 0.94f, 1.0f), 0.85f, 0.45f);
            push_screen_quad(fvb, fib, fvc, fic, W, H, fsx - pr, fsy - ph * 0.55f, fsx + pr, fsy + pr * 0.25f,
                             fmaxf(0.25f, frz - 0.04f), 0.0f, 0.0f, 1.0f, 1.0f, Vec3(0.88f, 0.97f, 1.0f), Vec3(0.82f, 0.95f, 1.0f), 0.42f, 0.20f);
            flush_clip_mesh(s_soft_glow_tex, fvb, fvc, fib, fic, fog_c, clampf((frz - 48.0f) / 188.0f, 0.0f, 0.78f));
        }
    }
    (void)water_z;
}

/* 16-Segment Circular Perspective Cup + White PVC Liner + Soft Shadow + 6-Segment Fluttering Flagstick */
static void render_3d_flagstick_gl(const GolfState *gs, const GlUltraCamera *cam,
                                   int W, int H, int pgx, int pgy, bool active_hole,
                                   uint32_t tick, const Vec3 &fog_c) {
    float wx = (float)pgx + 0.5f;
    float wy = (float)pgy + 0.5f;
    float gz = fast_sample_h3d(gs, wx, wy);
    float sx, sy, rz;
    if (!project_gl(cam, W, H, wx, wy, gz, &sx, &sy, &rz) || rz > 185.0f) return;

    static ClipVert vb[256];
    static uint16_t ib[384];
    int vc = 0, ic = 0;

    float pole_h_w = active_hole ? 28.0f : 22.0f;
    float tsx, tsy, trz;
    if (!project_gl(cam, W, H, wx, wy, gz + pole_h_w, &tsx, &tsy, &trz)) return;

    const int CSEG = 16;
    float rzc = fmaxf(0.25f, rz - 0.02f);
    float czc = rz_to_ndc_z(rzc) * rzc;
    auto push_ellipse = [&](float rx_p, float ry_p, const Vec3 &cc, float ca) {
        uint16_t ctr = (uint16_t)vc;
        vb[vc++] = { (2.0f * sx / (float)W - 1.0f) * rzc, (2.0f * sy / (float)H - 1.0f) * rzc, czc, rzc, 0.5f, 0.5f, cc.x, cc.y, cc.z, ca };
        for (int s = 0; s < CSEG; ++s) {
            float a = (float)s * (2.0f * (float)M_PI / (float)CSEG);
            float ex = sx + cosf(a) * rx_p;
            float ey = sy + sinf(a) * ry_p;
            vb[vc++] = { (2.0f * ex / (float)W - 1.0f) * rzc, (2.0f * ey / (float)H - 1.0f) * rzc, czc, rzc, 0.5f, 0.5f, cc.x, cc.y, cc.z, ca };
        }
        for (int s = 0; s < CSEG; ++s) {
            uint16_t n0 = (uint16_t)(ctr + 1 + s);
            uint16_t n1 = (uint16_t)(ctr + 1 + ((s + 1) % CSEG));
            ib[ic++] = ctr; ib[ic++] = n0; ib[ic++] = n1;
        }
    };

    float cup_rx = clampf((cam->focal_px / rz) * 0.062f, 2.2f, 24.0f);
    float cup_ry = cup_rx * 0.38f;
    push_ellipse(cup_rx + 1.8f, cup_ry + 1.0f, Vec3(0.94f, 0.96f, 0.95f), 0.96f);
    push_ellipse(cup_rx, cup_ry, Vec3(0.05f, 0.08f, 0.06f), 0.98f);

    /* Grounded pole shadow on putting green */
    float sh_len = (sy - tsy) * 0.42f;
    float sh_y   = (sy - tsy) * 0.09f;
    {
        uint16_t b = (uint16_t)vc;
        float spw = 1.6f;
        vb[vc++] = { (2.0f * sx / (float)W - 1.0f) * rzc, (2.0f * (sy - spw) / (float)H - 1.0f) * rzc, czc, rzc, 0, 0, 0.04f, 0.08f, 0.05f, 0.36f };
        vb[vc++] = { (2.0f * (sx + sh_len) / (float)W - 1.0f) * rzc, (2.0f * (sy + sh_y - spw) / (float)H - 1.0f) * rzc, czc, rzc, 1, 0, 0.04f, 0.08f, 0.05f, 0.14f };
        vb[vc++] = { (2.0f * sx / (float)W - 1.0f) * rzc, (2.0f * (sy + spw) / (float)H - 1.0f) * rzc, czc, rzc, 0, 1, 0.04f, 0.08f, 0.05f, 0.36f };
        vb[vc++] = { (2.0f * (sx + sh_len) / (float)W - 1.0f) * rzc, (2.0f * (sy + sh_y + spw) / (float)H - 1.0f) * rzc, czc, rzc, 1, 1, 0.04f, 0.08f, 0.05f, 0.14f };
        ib[ic++] = b; ib[ic++] = (uint16_t)(b + 1); ib[ic++] = (uint16_t)(b + 2);
        ib[ic++] = (uint16_t)(b + 1); ib[ic++] = (uint16_t)(b + 3); ib[ic++] = (uint16_t)(b + 2);
    }

    /* Tapered fiberglass pole */
    float pw = clampf((cam->focal_px / rz) * 0.015f, 1.2f, 5.0f);
    push_screen_quad(vb, ib, vc, ic, W, H, sx - pw, tsy, sx + pw, sy,
                     fmaxf(0.25f, rz - 0.03f), 0.0f, 0.0f, 1.0f, 1.0f, Vec3(0.98f, 0.98f, 1.0f), Vec3(0.84f, 0.86f, 0.90f), 1.0f, 1.0f);

    /* 6-Segment Sunlit Fluttering Cloth Pennant */
    float fw = clampf((sy - tsy) * 0.46f, 8.0f, 76.0f);
    float fh = clampf((sy - tsy) * 0.25f, 5.0f, 42.0f);
    float t_sec = (float)tick / 60.0f;
    Vec3 fc_hi = active_hole ? Vec3(0.96f, 0.20f, 0.18f) : Vec3(0.96f, 0.78f, 0.22f);
    Vec3 fc_lo = active_hole ? Vec3(0.72f, 0.10f, 0.10f) : Vec3(0.76f, 0.58f, 0.12f);
    float rzf = fmaxf(0.25f, rz - 0.04f);
    float cz  = rz_to_ndc_z(rzf) * rzf;
    const int FSEG = 6;
    for (int s = 0; s < FSEG; ++s) {
        float u0 = (float)s / (float)FSEG, u1 = (float)(s + 1) / (float)FSEG;
        float w0 = sinf(t_sec * 7.5f - u0 * 4.8f) * (u0 * fh * 0.24f);
        float w1 = sinf(t_sec * 7.5f - u1 * 4.8f) * (u1 * fh * 0.24f);
        float shade = 0.86f + 0.18f * cosf(t_sec * 7.5f - u0 * 4.8f);
        Vec3 c0 = fc_hi * shade, c1 = fc_lo * shade;
        float x_a = sx + pw + fw * u0, x_b = sx + pw + fw * u1;
        float y_t0 = tsy + 2.0f + w0 + u0 * fh * 0.12f;
        float y_b0 = tsy + 2.0f + fh * (1.0f - u0 * 0.18f) + w0;
        float y_t1 = tsy + 2.0f + w1 + u1 * fh * 0.12f;
        float y_b1 = tsy + 2.0f + fh * (1.0f - u1 * 0.18f) + w1;
        uint16_t base = (uint16_t)vc;
        vb[vc++] = { (2.0f * x_a / (float)W - 1.0f) * rzf, (2.0f * y_t0 / (float)H - 1.0f) * rzf, cz, rzf, u0, 0.0f, c0.x, c0.y, c0.z, 0.99f };
        vb[vc++] = { (2.0f * x_b / (float)W - 1.0f) * rzf, (2.0f * y_t1 / (float)H - 1.0f) * rzf, cz, rzf, u1, 0.0f, c0.x, c0.y, c0.z, 0.99f };
        vb[vc++] = { (2.0f * x_a / (float)W - 1.0f) * rzf, (2.0f * y_b0 / (float)H - 1.0f) * rzf, cz, rzf, u0, 1.0f, c1.x, c1.y, c1.z, 0.99f };
        vb[vc++] = { (2.0f * x_b / (float)W - 1.0f) * rzf, (2.0f * y_b1 / (float)H - 1.0f) * rzf, cz, rzf, u1, 1.0f, c1.x, c1.y, c1.z, 0.99f };
        ib[ic++] = base; ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 2);
        ib[ic++] = (uint16_t)(base + 1); ib[ic++] = (uint16_t)(base + 3); ib[ic++] = (uint16_t)(base + 2);
    }

    float fog_t = clampf((rz - 48.0f) / 188.0f, 0.0f, 0.80f);
    flush_clip_mesh(s_white_tex, vb, vc, ib, ic, fog_c, fog_t * fog_t);
}

static void render_scene_entities_gl(const GolfState *gs, const GlUltraCamera *cam,
                                     int W, int H, float water_z, bool reflected,
                                     bool is_pip_pass, uint32_t tick) {
    int gw = active_gw(gs), gh = active_gh(gs);
    Vec3 hor, fog, sun_dir;
    theme_fog_hor_sun(gs->theme, hor, fog, sun_dir);

    float anim_t = (float)tick * 0.045f;
    float wind_f = (float)gs->wind.speed / (float)FIXED_ONE;
    if (wind_f < 2.0f) wind_f = 4.5f;
    float max_d = reflected ? 110.0f : 185.0f;

    int bbc = 0;
    auto push_bb = [&](SimSpriteId sid, int dir4, float wx, float wy, float denom,
                       float sway_px, bool cast_shadow, bool is_fountain, int gx_seed) {
        if (bbc >= MAX_GL_BB) return;
        float wz = fast_sample_h3d(gs, wx, wy);
        if (reflected && wz < water_z - 0.5f) return;
        float draw_wz = reflected ? (2.0f * water_z - wz) : wz;
        float sx, sy, rz;
        if (!project_gl(cam, W, H, wx, wy, draw_wz, &sx, &sy, &rz)) return;
        if (rz < 0.7f || rz > max_d) return;
        GlBillboardItem &it = s_gl_bbs[bbc++];
        it.sid = sid; it.dir4 = dir4;
        it.wx = wx; it.wy = wy; it.wz = wz;
        it.sx = sx; it.sy = sy; it.rz = rz;
        it.denom = denom; it.sway_px = sway_px;
        it.cast_shadow = cast_shadow;
        it.is_fountain = is_fountain;
        it.gx_seed = gx_seed;
        it.custom_tex = 0;
        it.custom_w = it.custom_h = it.custom_ax = it.custom_ay = 0;
        it.u0 = 0.0f; it.u1 = 1.0f;
        it.shadow_scale = 1.0f;
    };
    auto push_anim_bb = [&](CharAnimEntityKind kind, int ent_idx, SimSpriteId sid, int dir4,
                            float wx, float wy, float denom, bool is_walking) {
        if (bbc >= MAX_GL_BB) return;
        float wz = fast_sample_h3d(gs, wx, wy);
        float sx, sy, rz;
        if (!project_gl(cam, W, H, wx, wy, wz, &sx, &sy, &rz)) return;
        if (rz < 0.7f || rz > max_d) return;
        CharAnimPose pose = char_anim_update_entity(kind, ent_idx, tick, wx, wy, is_walking, true);
        GlBillboardItem &it = s_gl_bbs[bbc++];
        it.sid = sid; it.dir4 = dir4;
        it.wx = wx; it.wy = wy; it.wz = wz;
        it.sx = sx; it.sy = sy; it.rz = rz;
        it.denom = denom; it.sway_px = 0.0f;
        it.cast_shadow = true; it.is_fountain = false; it.gx_seed = ent_idx;
        it.custom_tex = 0;
        it.custom_w = it.custom_h = it.custom_ax = it.custom_ay = 0;
        it.u0 = 0.0f; it.u1 = 1.0f;
        it.shadow_scale = pose.shadow_scale;
        if (pose.mode != CHAR_ANIM_IDLE) {
            int32_t fw = 0, fh = 0, ax = 0, ay = 0;
            int nf = 0;
            GLuint stex = get_gl_anim_strip_tex(sid, dir4, pose.mode, &fw, &fh, &ax, &ay, &nf);
            if (stex && nf > 0) {
                int f = clampi(pose.frame_idx, 0, nf - 1);
                it.custom_tex = stex;
                it.custom_w = fw; it.custom_h = fh;
                it.custom_ax = ax; it.custom_ay = ay;
                it.u0 = (float)f / (float)nf;
                it.u1 = (float)(f + 1) / (float)nf;
            }
        }
    };

    bool ch_drawn = false;
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            FeatureType f = (FeatureType)gs->grid[gx][gy].feature;
            if (f == FEAT_NONE) continue;
            float wx = (float)gx + 0.5f, wy = (float)gy + 0.5f;
            float dx = wx - cam->cam_x, dy = wy - cam->cam_y;
            float rz_est = dx * cam->fwd_x + dy * cam->fwd_y;
            if (rz_est < 0.7f || rz_est > max_d) continue;

            if (f == FEAT_CLUBHOUSE) {
                if (ch_drawn) continue;
                ch_drawn = true;
                float cwx = (float)gs->clubhouse_gx + 1.5f;
                float cwy = (float)gs->clubhouse_gy + 1.5f;
                int cdir = world_ang_to_cam_dir4(cam, (uint8_t)(golf_tile_get_dir4(gs->grid[gs->clubhouse_gx][gs->clubhouse_gy].variant) * 64));
                push_bb((gs->theme == THEME_VALKENVANIA) ? SIM_SPR_CASTLE : SIM_SPR_CLUBHOUSE,
                        cdir, cwx, cwy, 72.0f, 0.0f, true, false, gx);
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
            push_bb(sid, dir4, wx, wy, denom, sway_px, true, (f == FEAT_FOUNTAIN), gx);
        }
    }

    if (gs->theme == THEME_LA_PLAYA && gs->has_festival) {
        push_bb(SIM_SPR_BURNING_MAN, 0, (float)gs->festival_gx + 0.5f, (float)gs->festival_gy + 0.5f,
                68.0f, 0.0f, true, false, gs->festival_gx);
    }

#if !defined(GBA_BUILD)
    if (!reflected) {
        float p_bx = (float)gs->ball.x / (float)FIXED_ONE;
        float p_by = (float)gs->ball.y / (float)FIXED_ONE;
        if (gs->carl.active) {
            float wx = (float)gs->carl.x / (float)FIXED_ONE, wy = (float)gs->carl.y / (float)FIXED_ONE;
            float ddx = wx - p_bx, ddy = wy - p_by;
            if (ddx * ddx + ddy * ddy >= 28.0f) {
                bool cw = (gs->carl.state == CARL_STATE_APPROACHING || gs->carl.state == CARL_STATE_LEAVING);
                if (gs->theme == THEME_VALKENVANIA) {
                    push_anim_bb(CHAR_ENT_CARL, 0, SIM_SPR_ASH, world_ang_to_cam_dir4(cam, gs->carl.facing_angle), wx, wy, 94.0f, cw);
                } else if (gs->theme == THEME_LA_PLAYA) {
                    push_bb(SIM_SPR_RANGER, world_ang_to_cam_dir4(cam, gs->carl.facing_angle), wx, wy, 94.0f, 0.0f, true, false, 0);
                } else {
                    push_anim_bb(CHAR_ENT_CARL, 0, SIM_SPR_CARL_0, world_ang_to_cam_dir4(cam, gs->carl.facing_angle), wx, wy, 94.0f, cw);
                }
            }
        }
        for (int i = 0; i < MAX_SIM_GUESTS; ++i) {
            if (!gs->guests[i].active) continue;
            float wx = (float)gs->guests[i].x / (float)FIXED_ONE, wy = (float)gs->guests[i].y / (float)FIXED_ONE;
            float ddx = wx - p_bx, ddy = wy - p_by;
            if (ddx * ddx + ddy * ddy < 25.0f) continue;
            if (ddx * cam->fwd_x + ddy * cam->fwd_y < 14.0f && fabsf(ddx * cam->rgt_x + ddy * cam->rgt_y) < 2.8f) continue;
            bool moving = (gs->guests[i].state == GUEST_WALK_TO_TEE || gs->guests[i].state == GUEST_PLAYING_HOLE || gs->guests[i].state == GUEST_LEAVING);
            push_anim_bb(CHAR_ENT_GUEST, i, (SimSpriteId)(SIM_SPR_GUEST_0 + (gs->guests[i].sprite_idx & 31u)),
                         world_ang_to_cam_dir4(cam, gs->guests[i].facing_angle), wx, wy, 96.0f, moving);
        }
        for (int i = 0; i < MAX_SIM_STAFF; ++i) {
            if (!gs->staff[i].active) continue;
            float wx = (float)gs->staff[i].x / (float)FIXED_ONE, wy = (float)gs->staff[i].y / (float)FIXED_ONE;
            float ddx = wx - p_bx, ddy = wy - p_by;
            if (ddx * ddx + ddy * ddy < 25.0f) continue;
            if (ddx * cam->fwd_x + ddy * cam->fwd_y < 14.0f && fabsf(ddx * cam->rgt_x + ddy * cam->rgt_y) < 2.8f) continue;
            SimSpriteId ssid = (SimSpriteId)((gs->staff[i].type == STAFF_MARSHAL ? SIM_SPR_STAFF_MARSHAL_0 : SIM_SPR_STAFF_GK_0) +
                                             (gs->staff[i].sprite_variant & 7u));
            int sdir = world_ang_to_cam_dir4(cam, gs->staff[i].facing_angle);
            if (gs->staff[i].type == STAFF_MARSHAL) {
                push_bb(ssid, sdir, wx, wy, 96.0f, 0.0f, true, false, i);
            } else {
                push_anim_bb(CHAR_ENT_STAFF, i, ssid, sdir, wx, wy, 96.0f, true);
            }
        }
        for (int i = 0; i < MAX_SIM_CARTS; ++i) {
            if (!gs->sim_carts[i].active) continue;
            float wx = (float)gs->sim_carts[i].x / (float)FIXED_ONE, wy = (float)gs->sim_carts[i].y / (float)FIXED_ONE;
            float ddx = wx - p_bx, ddy = wy - p_by;
            if (ddx * ddx + ddy * ddy < 36.0f) continue;
            push_bb((SimSpriteId)(SIM_SPR_GOLF_CART_0 + (gs->sim_carts[i].variant & 31u)),
                    world_ang_to_cam_dir4(cam, gs->sim_carts[i].facing_angle), wx, wy, 138.0f, 0.0f, true, false, i);
        }
    }
#endif

    if (bbc > 1) qsort(s_gl_bbs, (size_t)bbc, sizeof(GlBillboardItem), cmp_gl_bb_far_to_near);

    gl.DepthMask(GLU_FALSE);
    for (int i = 0; i < bbc; ++i) {
        draw_gl_billboard_item(gs, cam, W, H, s_gl_bbs[i], reflected, water_z, fog, anim_t);
    }

    if (!reflected) {
        bool is_putting = (gs->current_club == CLUB_PT || gs->ball.current_surf == SURF_GREEN);
        int n_h = (gs->hole_count > 1) ? gs->hole_count : 1;
        for (int h = 0; h < n_h; ++h) {
            int pgx = (gs->hole_count > 1) ? gs->holes[h].pin_gx : gs->pin_gx;
            int pgy = (gs->hole_count > 1) ? gs->holes[h].pin_gy : gs->pin_gy;
            if (pgx < 0 || pgx >= gw || pgy < 0 || pgy >= gh) continue;
            bool is_act = (gs->hole_count <= 1) || (h == gs->current_hole);
            /* Avoid double flagstick when putting: links3d_render.c draws active putting pin on top of grid! */
            if (!is_pip_pass && is_putting && is_act) continue;
            render_3d_flagstick_gl(gs, cam, W, H, pgx, pgy, is_act, tick, fog);
        }
    }
    gl.DepthMask(GLU_TRUE);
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
            s_disabled = (ev && ev[0] == '0');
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
    ok = ok && load_proc(gl.PixelStorei,             "glPixelStorei");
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

    gl.BlendFuncSeparate = NULL;
    load_proc(gl.BlendFuncSeparate, "glBlendFuncSeparate", "glBlendFuncSeparateEXT");

    gl.EnableClientState = NULL;
    gl.DisableClientState = NULL;
    if (strncmp(info.name, "opengles", 8) != 0) {
        load_proc(gl.EnableClientState,  "glEnableClientState");
        load_proc(gl.DisableClientState, "glDisableClientState");
    }

    const char *ver_str = reinterpret_cast<const char *>(gl.GetString(GLU_VERSION));
    s_is_gles = (ver_str && (strstr(ver_str, "OpenGL ES") != NULL)) || (strncmp(info.name, "opengles", 8) == 0);

    SavedGLState saved = save_gl_state();

    s_sky_prog.prog  = link_program(SKY_VS, SKY_FS);
    s_terr_prog.prog = link_program(TERRAIN_VS, TERRAIN_FS);
    s_spr_prog.prog  = link_program(SPRITE_VS, SPRITE_FS);
    if (!s_sky_prog.prog || !s_terr_prog.prog || !s_spr_prog.prog) {
        if (s_sky_prog.prog)  { gl.DeleteProgram(s_sky_prog.prog);  s_sky_prog.prog = 0; }
        if (s_terr_prog.prog) { gl.DeleteProgram(s_terr_prog.prog); s_terr_prog.prog = 0; }
        if (s_spr_prog.prog)  { gl.DeleteProgram(s_spr_prog.prog);  s_spr_prog.prog = 0; }
        restore_gl_state(saved);
        return false;
    }

    s_sky_prog.a_pos      = gl.GetAttribLocation(s_sky_prog.prog,  "a_pos");
    s_sky_prog.u_cam_fwd  = gl.GetUniformLocation(s_sky_prog.prog, "u_cam_fwd");
    s_sky_prog.u_cam_rgt  = gl.GetUniformLocation(s_sky_prog.prog, "u_cam_rgt");
    s_sky_prog.u_proj     = gl.GetUniformLocation(s_sky_prog.prog, "u_proj");
    s_sky_prog.u_time     = gl.GetUniformLocation(s_sky_prog.prog, "u_time");
    s_sky_prog.u_theme    = gl.GetUniformLocation(s_sky_prog.prog, "u_theme");
    s_sky_prog.u_is_refl  = gl.GetUniformLocation(s_sky_prog.prog, "u_is_refl");
    s_sky_prog.u_sun_dir  = gl.GetUniformLocation(s_sky_prog.prog, "u_sun_dir");

    s_terr_prog.a_pos           = gl.GetAttribLocation(s_terr_prog.prog,  "a_pos");
    s_terr_prog.a_norm          = gl.GetAttribLocation(s_terr_prog.prog,  "a_norm");
    s_terr_prog.u_cam_pos       = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_pos");
    s_terr_prog.u_cam_fwd       = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_fwd");
    s_terr_prog.u_cam_rgt       = gl.GetUniformLocation(s_terr_prog.prog, "u_cam_rgt");
    s_terr_prog.u_proj          = gl.GetUniformLocation(s_terr_prog.prog, "u_proj");
    s_terr_prog.u_time          = gl.GetUniformLocation(s_terr_prog.prog, "u_time");
    s_terr_prog.u_theme         = gl.GetUniformLocation(s_terr_prog.prog, "u_theme");
    s_terr_prog.u_fog_col       = gl.GetUniformLocation(s_terr_prog.prog, "u_fog_col");
    s_terr_prog.u_sky_hor       = gl.GetUniformLocation(s_terr_prog.prog, "u_sky_hor");
    s_terr_prog.u_sun_dir       = gl.GetUniformLocation(s_terr_prog.prog, "u_sun_dir");
    s_terr_prog.u_grid_size     = gl.GetUniformLocation(s_terr_prog.prog, "u_grid_size");
    s_terr_prog.u_course_albedo = gl.GetUniformLocation(s_terr_prog.prog, "u_course_albedo");
    s_terr_prog.u_course_data   = gl.GetUniformLocation(s_terr_prog.prog, "u_course_data");
    s_terr_prog.u_refl_tex      = gl.GetUniformLocation(s_terr_prog.prog, "u_refl_tex");
    s_terr_prog.u_is_refl       = gl.GetUniformLocation(s_terr_prog.prog, "u_is_refl");
    s_terr_prog.u_water_z       = gl.GetUniformLocation(s_terr_prog.prog, "u_water_z");

    s_spr_prog.a_clip    = gl.GetAttribLocation(s_spr_prog.prog,  "a_clip");
    s_spr_prog.a_uv      = gl.GetAttribLocation(s_spr_prog.prog,  "a_uv");
    s_spr_prog.a_col     = gl.GetAttribLocation(s_spr_prog.prog,  "a_col");
    s_spr_prog.u_tex     = gl.GetUniformLocation(s_spr_prog.prog, "u_tex");
    s_spr_prog.u_fog_col = gl.GetUniformLocation(s_spr_prog.prog, "u_fog_col");
    s_spr_prog.u_fog_amt = gl.GetUniformLocation(s_spr_prog.prog, "u_fog_amt");

    if (s_sky_prog.a_pos < 0 || s_terr_prog.a_pos < 0 || s_terr_prog.a_norm < 0 ||
        s_spr_prog.a_clip < 0 || s_spr_prog.a_uv < 0 || s_spr_prog.a_col < 0) {
        fprintf(stderr, "[GL_ULTRA] Missing shader attribute location (sky=%d terr=%d,%d spr=%d,%d,%d)\n",
                s_sky_prog.a_pos, s_terr_prog.a_pos, s_terr_prog.a_norm,
                s_spr_prog.a_clip, s_spr_prog.a_uv, s_spr_prog.a_col);
        gl.DeleteProgram(s_sky_prog.prog);  s_sky_prog.prog = 0;
        gl.DeleteProgram(s_terr_prog.prog); s_terr_prog.prog = 0;
        gl.DeleteProgram(s_spr_prog.prog);  s_spr_prog.prog = 0;
        restore_gl_state(saved);
        return false;
    }

    gl.GenBuffers(1, &s_vbo);
    gl.GenBuffers(1, &s_ibo);

    gl.ActiveTexture(GLU_TEXTURE0);
    uint32_t white_px = 0xFFFFFFFFu;
    gl.GenTextures(1, &s_white_tex);
    gl.BindTexture(GLU_TEXTURE_2D, s_white_tex);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MIN_FILTER, GLU_LINEAR);
    gl.TexParameteri(GLU_TEXTURE_2D, GLU_TEXTURE_MAG_FILTER, GLU_LINEAR);
    gl.TexImage2D(GLU_TEXTURE_2D, 0, GLU_RGBA, 1, 1, 0, GLU_RGBA, GLU_UNSIGNED_BYTE, &white_px);

    /* 64x64 Soft Radial Puff Texture for Contact Shadows & Fountain Mist */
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

    s_course_cache_hash = 0;
    memset(s_gl_spr_tex, 0, sizeof(s_gl_spr_tex));
    memset(s_gl_anim_cache, 0, sizeof(s_gl_anim_cache));
    restore_gl_state(saved);
    s_gl_ready = true;
    return true;
}

extern "C" void gl_ultra_shutdown(void) {
    if (!s_gl_ready) return;
    SavedGLState saved = save_gl_state();
    destroy_fbo_gl_objects(s_main_fbo);
    destroy_fbo_gl_objects(s_pip_fbo);
    if (s_refl_fbo)          { gl.DeleteFramebuffers(1, &s_refl_fbo); s_refl_fbo = 0; }
    if (s_refl_rb)           { gl.DeleteRenderbuffers(1, &s_refl_rb); s_refl_rb = 0; }
    if (s_refl_tex)          { gl.DeleteTextures(1, &s_refl_tex); s_refl_tex = 0; }
    if (s_course_albedo_tex) { gl.DeleteTextures(1, &s_course_albedo_tex); s_course_albedo_tex = 0; }
    if (s_course_data_tex)   { gl.DeleteTextures(1, &s_course_data_tex); s_course_data_tex = 0; }
    s_course_cache_hash = 0;
    for (int i = 0; i < MAX_GL_ANIM_CACHE; ++i) {
        if (s_gl_anim_cache[i].tex) {
            gl.DeleteTextures(1, &s_gl_anim_cache[i].tex);
            s_gl_anim_cache[i].tex = 0;
        }
        s_gl_anim_cache[i].used = false;
    }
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
    if (s_vbo)           { gl.DeleteBuffers(1, &s_vbo); s_vbo = 0; }
    if (s_ibo)           { gl.DeleteBuffers(1, &s_ibo); s_ibo = 0; }
    if (s_sky_prog.prog)  { gl.DeleteProgram(s_sky_prog.prog);  s_sky_prog.prog = 0; }
    if (s_terr_prog.prog) { gl.DeleteProgram(s_terr_prog.prog); s_terr_prog.prog = 0; }
    if (s_spr_prog.prog)  { gl.DeleteProgram(s_spr_prog.prog);  s_spr_prog.prog = 0; }
    free(s_readback_buf); s_readback_buf = NULL; s_readback_cap = 0;
    restore_gl_state(saved);
    destroy_fbo_sdl_texture(s_main_fbo);
    destroy_fbo_sdl_texture(s_pip_fbo);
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

    FboTarget &target = is_pip_pass ? s_pip_fbo : s_main_fbo;
    bool need_fbo_rebuild = (!target.fbo || target.w != W || target.h != H || !target.sdl_tex);
    GLuint attach_tex = 0;
    if (need_fbo_rebuild) {
        if (target.fbo || target.depth_rb || target.own_color_tex) {
            SavedGLState ds = save_gl_state();
            destroy_fbo_gl_objects(target);
            restore_gl_state(ds);
        }
        destroy_fbo_sdl_texture(target);
        if (!prepare_fbo_sdl_texture(rc->renderer, target, W, H, &attach_tex)) {
            return false;
        }
    }

    SavedGLState saved = save_gl_state();
    if (need_fbo_rebuild) {
        if (!build_fbo_gl_objects(target, W, H, attach_tex)) {
            restore_gl_state(saved);
            destroy_fbo_sdl_texture(target);
            return false;
        }
    }

    ensure_course_caches(gs, shadow_map_192);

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

        render_sky_and_mountains_gl(gs, &rcam, REFL_W, REFL_H, true, rc->tick_count);
        render_terrain_mesh_gl(gs, &rcam, REFL_W, REFL_H, water_z, true, true, rc->tick_count);
        render_scene_entities_gl(gs, &rcam, REFL_W, REFL_H, water_z, true, true, rc->tick_count);
    }

    /* Pass 2: Main Hardware Z-Buffered 1080p GLSL World + Lush Rough Grass + Depth-Sorted Billboards */
    gl.BindFramebuffer(GLU_FRAMEBUFFER, target.fbo);
    gl.Viewport(0, 0, W, H);
    gl.ClearColor(0.18f, 0.36f, 0.62f, 1.0f);
    gl.Clear(GLU_COLOR_BUFFER_BIT | GLU_DEPTH_BUFFER_BIT);

    render_sky_and_mountains_gl(gs, cam, W, H, false, rc->tick_count);
    render_terrain_mesh_gl(gs, cam, W, H, water_z, false, is_pip_pass, rc->tick_count);
    if (!is_pip_pass) {
        render_foreground_grass_blades_gl(gs, cam, W, H, rc->tick_count);
    }
    render_scene_entities_gl(gs, cam, W, H, water_z, false, is_pip_pass, rc->tick_count);

    bool do_readback_upload = false;
    if (!target.direct_sdl_fbo) {
        size_t need = (size_t)W * (size_t)H;
        if (need > s_readback_cap) {
            free(s_readback_buf);
            s_readback_cap = need;
            s_readback_buf = (uint32_t *)malloc(need * sizeof(uint32_t));
        }
        if (s_readback_buf) {
            gl.ReadPixels(0, 0, W, H, GLU_RGBA, GLU_UNSIGNED_BYTE, s_readback_buf);
            do_readback_upload = true;
        }
    }

    restore_gl_state(saved);
    if (do_readback_upload) {
        SDL_UpdateTexture(target.sdl_tex, NULL, s_readback_buf, W * 4);
    }
    SDL_RenderCopy(rc->renderer, target.sdl_tex, NULL, dst_viewport);
    return true;
}
