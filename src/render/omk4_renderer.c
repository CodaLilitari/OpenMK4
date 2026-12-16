/* OpenMK4 OpenGL 3.3 Core Renderer implementation:
 * 3D mesh/skeletal/stage pipeline, lighting, planar ground shadows, 3D billboards,
 * 2D batched UI/HUD/font/ECM-movie pipeline, Classic 4:3 & Enhanced 16:9 modes,
 * hash-based texture dumping & arbitrary-res texture pack overrides, and
 * offscreen FBO framebuffer readback / PNG screenshot capture. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "omk4_renderer.h"
#include "omk4_gl.h"
#include "omk4_png.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#define omk4_mkdir_one(path) _mkdir(path)
#else
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
static int omk4_mkdir_one(const char *path) {
    return mkdir(path, 0755);
}
#endif

#define OMK4_MAX_TEXTURES      2048u
#define OMK4_MAX_MESHES        1024u
#define OMK4_MAX_DUMPED_HASHES 4096u
#define OMK4_BATCH_2D_QUADS    2048u
#define OMK4_STREAM_3D_VERTS   16384u

/* ---------------------------------------------------------------------------
 * Internal structs
 * --------------------------------------------------------------------------- */
typedef struct TexSlot {
    bool            used;
    uint32_t        gen;
    OMK4_GLuint     gl_id;
    Omk4TextureInfo info;
    Omk4TexFilter   filter;
    bool            wrap_repeat;
    bool            is_dynamic;
} TexSlot;

typedef struct MeshSlot {
    bool        used;
    uint32_t    gen;
    OMK4_GLuint vao;
    OMK4_GLuint vbo;
    OMK4_GLuint ebo;
    uint32_t    vertex_count;
    uint32_t    index_count;
} MeshSlot;

typedef struct Vertex2D {
    float    x, y;
    float    u, v;
    uint32_t color;
} Vertex2D;

typedef struct FramebufferTarget {
    OMK4_GLuint fbo;
    OMK4_GLuint color_tex;
    OMK4_GLuint depth_stencil_rbo;
    int         width;
    int         height;
} FramebufferTarget;

struct Omk4Renderer {
    Omk4GL gl;

    Omk4RenderMode mode;
    int            window_w;
    int            window_h;
    bool           scanlines;
    float          scanline_strength;
    bool           integer_scale;
    char           dump_dir[OMK4_MAX_PATH];
    char           pack_dir[OMK4_MAX_PATH];

    FramebufferTarget scene_fb;
    FramebufferTarget output_fb;

    /* 3D shader program & uniform locations */
    OMK4_GLuint prog_3d;
    OMK4_GLint  u3d_model;
    OMK4_GLint  u3d_view_proj;
    OMK4_GLint  u3d_cam_eye;
    OMK4_GLint  u3d_tex;
    OMK4_GLint  u3d_tint;
    OMK4_GLint  u3d_alpha_cutoff;
    OMK4_GLint  u3d_lit;
    OMK4_GLint  u3d_ambient;
    OMK4_GLint  u3d_dir_dir;
    OMK4_GLint  u3d_dir_color;
    OMK4_GLint  u3d_dir_intensity;
    OMK4_GLint  u3d_fog_enabled;
    OMK4_GLint  u3d_fog_color;
    OMK4_GLint  u3d_fog_start;
    OMK4_GLint  u3d_fog_end;
    OMK4_GLint  u3d_point_count;
    OMK4_GLint  u3d_point_pos_rad;
    OMK4_GLint  u3d_point_col_int;

    /* 2D shader program & uniform locations */
    OMK4_GLuint prog_2d;
    OMK4_GLint  u2d_ortho;
    OMK4_GLint  u2d_tex;

    /* Present / post-process shader program & uniforms */
    OMK4_GLuint prog_present;
    OMK4_GLint  upres_tex;
    OMK4_GLint  upres_scanlines;
    OMK4_GLint  upres_scan_strength;
    OMK4_GLint  upres_scene_h;

    /* Streaming 3D VAO/VBO (billboards + immediate triangles) */
    OMK4_GLuint stream3d_vao;
    OMK4_GLuint stream3d_vbo;
    uint32_t    stream3d_cap;

    /* Batched 2D VAO/VBO */
    OMK4_GLuint   batch2d_vao;
    OMK4_GLuint   batch2d_vbo;
    Vertex2D     *batch2d_verts;
    uint32_t      batch2d_vert_count;
    OMK4_GLuint   batch2d_gl_tex;
    Omk4BlendMode batch2d_blend;
    bool          in_2d;
    float         ortho_2d[16];

    /* Empty VAO for attribute-less fullscreen present quad */
    OMK4_GLuint present_vao;

    /* Built-in resources */
    OMK4_GLuint       white_gl_tex;
    Omk4TextureHandle font_tex;

    /* Camera & lighting state */
    Omk4Camera3D camera;
    float        view_mat[16];
    float        proj_mat[16];
    float        view_proj_mat[16];
    Omk4LightEnv light_env;

    /* Resource tables */
    TexSlot  textures[OMK4_MAX_TEXTURES];
    MeshSlot meshes[OMK4_MAX_MESHES];
    uint32_t override_count;

    /* Deduplication table for dumped texture hashes */
    uint64_t dumped_hashes[OMK4_MAX_DUMPED_HASHES];
    uint32_t dumped_hash_count;
};

/* ---------------------------------------------------------------------------
 * Compact clean-room 5x7 ASCII bitmap font (ASCII 32..95, uppercase + symbols)
 * Each character is 7 rows of 5 bits (bit 4 = leftmost pixel).
 * --------------------------------------------------------------------------- */
static const uint8_t k_font5x7[68][7] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' 32 */
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}, /* '!' 33 */
    {0x0A, 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00}, /* '"' 34 */
    {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}, /* '#' 35 */
    {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04}, /* '$' 36 */
    {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03}, /* '%' 37 */
    {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D}, /* '&' 38 */
    {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}, /* '\'' 39 */
    {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}, /* '(' 40 */
    {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}, /* ')' 41 */
    {0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00}, /* '*' 42 */
    {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}, /* '+' 43 */
    {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08}, /* ',' 44 */
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, /* '-' 45 */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06}, /* '.' 46 */
    {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}, /* '/' 47 */
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, /* '0' 48 */
    {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}, /* '1' 49 */
    {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}, /* '2' 50 */
    {0x1F, 0x02, 0x04, 0x06, 0x01, 0x11, 0x0E}, /* '3' 51 */
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, /* '4' 52 */
    {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}, /* '5' 53 */
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, /* '6' 54 */
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}, /* '7' 55 */
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, /* '8' 56 */
    {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}, /* '9' 57 */
    {0x00, 0x06, 0x06, 0x00, 0x06, 0x06, 0x00}, /* ':' 58 */
    {0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08}, /* ';' 59 */
    {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02}, /* '<' 60 */
    {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00}, /* '=' 61 */
    {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08}, /* '>' 62 */
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}, /* '?' 63 */
    {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E}, /* '@' 64 */
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, /* 'A' 65 */
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, /* 'B' 66 */
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, /* 'C' 67 */
    {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}, /* 'D' 68 */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, /* 'E' 69 */
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}, /* 'F' 70 */
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, /* 'G' 71 */
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, /* 'H' 72 */
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, /* 'I' 73 */
    {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}, /* 'J' 74 */
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, /* 'K' 75 */
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, /* 'L' 76 */
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, /* 'M' 77 */
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, /* 'N' 78 */
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, /* 'O' 79 */
    {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}, /* 'P' 80 */
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, /* 'Q' 81 */
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, /* 'R' 82 */
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, /* 'S' 83 */
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, /* 'T' 84 */
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, /* 'U' 85 */
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}, /* 'V' 86 */
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, /* 'W' 87 */
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}, /* 'X' 88 */
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, /* 'Y' 89 */
    {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}, /* 'Z' 90 */
    {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}, /* '[' 91 */
    {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01}, /* '\\' 92 */
    {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}, /* ']' 93 */
    {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00}, /* '^' 94 */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}, /* '_' 95 */
    {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, /* '|' 64 */
    {0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02}, /* '{' 65 */
    {0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08}, /* '}' 66 */
    {0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00}  /* '~' 67 */
};

/* ---------------------------------------------------------------------------
 * GLSL 3.30 Core Shaders
 * --------------------------------------------------------------------------- */
static const char *k_vs_3d =
    "#version 330 core\n"
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec3 aNormal;\n"
    "layout(location = 2) in vec2 aUV;\n"
    "layout(location = 3) in vec4 aColor;\n"
    "uniform mat4 uModel;\n"
    "uniform mat4 uViewProj;\n"
    "uniform vec3 uCamEye;\n"
    "out vec3 vWorldPos;\n"
    "out vec3 vNormal;\n"
    "out vec2 vUV;\n"
    "out vec4 vColor;\n"
    "out float vViewDist;\n"
    "void main() {\n"
    "    vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "    vWorldPos = wp.xyz;\n"
    "    vNormal = mat3(transpose(inverse(uModel))) * aNormal;\n"
    "    vUV = aUV;\n"
    "    vColor = aColor;\n"
    "    vViewDist = length(uCamEye - wp.xyz);\n"
    "    gl_Position = uViewProj * wp;\n"
    "}\n";

static const char *k_fs_3d =
    "#version 330 core\n"
    "in vec3 vWorldPos;\n"
    "in vec3 vNormal;\n"
    "in vec2 vUV;\n"
    "in vec4 vColor;\n"
    "in float vViewDist;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec4 uTint;\n"
    "uniform float uAlphaCutoff;\n"
    "uniform int uLit;\n"
    "uniform vec3 uAmbient;\n"
    "uniform vec3 uDirDir;\n"
    "uniform vec3 uDirColor;\n"
    "uniform float uDirIntensity;\n"
    "uniform int uFogEnabled;\n"
    "uniform vec3 uFogColor;\n"
    "uniform float uFogStart;\n"
    "uniform float uFogEnd;\n"
    "uniform int uPointCount;\n"
    "uniform vec4 uPointPosRad[8];\n"
    "uniform vec4 uPointColInt[8];\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 texel = texture(uTex, vUV);\n"
    "    vec4 base = texel * vColor * uTint;\n"
    "    if (uAlphaCutoff > 0.0) {\n"
    "        if (base.a < uAlphaCutoff) discard;\n"
    "        if (texel.a > 0.001 && texel.a < 0.999) {\n"
    "            base.rgb = clamp(texel.rgb / texel.a, 0.0, 1.0) * vColor.rgb * uTint.rgb;\n"
    "        }\n"
    "    }\n"
    "    vec3 col = base.rgb;\n"
    "    if (uLit != 0) {\n"
    "        float nlen = length(vNormal);\n"
    "        vec3 N = (nlen > 0.0001) ? (vNormal / nlen) : vec3(0.0, 1.0, 0.0);\n"
    "        vec3 L = normalize(uDirDir);\n"
    "        float ndl = max(dot(N, L), 0.0);\n"
    "        float wrap = max(dot(N, L) * 0.5 + 0.5, 0.0);\n"
    "        vec3 light = uAmbient + uDirColor * uDirIntensity * (ndl * 0.78 + wrap * 0.22);\n"
    "        for (int i = 0; i < 8; ++i) {\n"
    "            if (i >= uPointCount) break;\n"
    "            vec3 toL = uPointPosRad[i].xyz - vWorldPos;\n"
    "            float dist = length(toL);\n"
    "            float rad = max(uPointPosRad[i].w, 0.001);\n"
    "            if (dist < rad) {\n"
    "                float att = 1.0 - (dist / rad);\n"
    "                att *= att;\n"
    "                float pndl = max(dot(N, toL / max(dist, 0.0001)), 0.0) * 0.8 + 0.2;\n"
    "                light += uPointColInt[i].rgb * uPointColInt[i].w * att * pndl;\n"
    "            }\n"
    "        }\n"
    "        col *= light;\n"
    "    }\n"
    "    if (uFogEnabled != 0) {\n"
    "        float f = clamp((vViewDist - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);\n"
    "        col = mix(col, uFogColor, f);\n"
    "    }\n"
    "    FragColor = vec4(col, base.a);\n"
    "}\n";

static const char *k_vs_2d =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUV;\n"
    "layout(location = 2) in vec4 aColor;\n"
    "uniform mat4 uOrtho;\n"
    "out vec2 vUV;\n"
    "out vec4 vColor;\n"
    "void main() {\n"
    "    vUV = aUV;\n"
    "    vColor = aColor;\n"
    "    gl_Position = uOrtho * vec4(aPos, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs_2d =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "in vec4 vColor;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    FragColor = texture(uTex, vUV) * vColor;\n"
    "}\n";

static const char *k_vs_present =
    "#version 330 core\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,\n"
    "                    (gl_VertexID == 2) ? 3.0 : -1.0);\n"
    "    vUV = pos * 0.5 + 0.5;\n"
    "    gl_Position = vec4(pos, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs_present =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uSceneTex;\n"
    "uniform int uScanlines;\n"
    "uniform float uScanStrength;\n"
    "uniform float uSceneHeight;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec4 c = texture(uSceneTex, vUV);\n"
    "    if (uScanlines != 0) {\n"
    "        float wave = 0.5 + 0.5 * sin(vUV.y * uSceneHeight * 6.2831853);\n"
    "        float mask = mix(1.0 - uScanStrength, 1.0, wave);\n"
    "        c.rgb *= mask;\n"
    "    }\n"
    "    FragColor = vec4(c.rgb, 1.0);\n"
    "}\n";

/* ---------------------------------------------------------------------------
 * Math Helpers (Column-Major OpenGL 4x4 Matrices)
 * --------------------------------------------------------------------------- */
void omk4_mat4_identity(float out[16]) {
    memset(out, 0, sizeof(float) * 16u);
    out[0]  = 1.0f;
    out[5]  = 1.0f;
    out[10] = 1.0f;
    out[15] = 1.0f;
}

void omk4_mat4_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            r[col * 4 + row] = a[0 * 4 + row] * b[col * 4 + 0] +
                               a[1 * 4 + row] * b[col * 4 + 1] +
                               a[2 * 4 + row] * b[col * 4 + 2] +
                               a[3 * 4 + row] * b[col * 4 + 3];
        }
    }
    memcpy(out, r, sizeof(r));
}

void omk4_mat4_translate(float out[16], float x, float y, float z) {
    omk4_mat4_identity(out);
    out[12] = x;
    out[13] = y;
    out[14] = z;
}

void omk4_mat4_scale(float out[16], float x, float y, float z) {
    omk4_mat4_identity(out);
    out[0]  = x;
    out[5]  = y;
    out[10] = z;
}

void omk4_mat4_rotate_x(float out[16], float rad) {
    omk4_mat4_identity(out);
    float c = cosf(rad);
    float s = sinf(rad);
    out[5]  = c;
    out[6]  = s;
    out[9]  = -s;
    out[10] = c;
}

void omk4_mat4_rotate_y(float out[16], float rad) {
    omk4_mat4_identity(out);
    float c = cosf(rad);
    float s = sinf(rad);
    out[0]  = c;
    out[2]  = -s;
    out[8]  = s;
    out[10] = c;
}

void omk4_mat4_rotate_z(float out[16], float rad) {
    omk4_mat4_identity(out);
    float c = cosf(rad);
    float s = sinf(rad);
    out[0]  = c;
    out[1]  = s;
    out[4]  = -s;
    out[5]  = c;
}

void omk4_mat4_trs(float out[16],
                   const float pos[3],
                   const float rot_euler_rad[3],
                   const float scale[3]) {
    float t[16], rx[16], ry[16], rz[16], sc[16], tmp[16];
    omk4_mat4_translate(t, pos ? pos[0] : 0.0f, pos ? pos[1] : 0.0f,
                        pos ? pos[2] : 0.0f);
    omk4_mat4_rotate_y(ry, rot_euler_rad ? rot_euler_rad[1] : 0.0f);
    omk4_mat4_rotate_x(rx, rot_euler_rad ? rot_euler_rad[0] : 0.0f);
    omk4_mat4_rotate_z(rz, rot_euler_rad ? rot_euler_rad[2] : 0.0f);
    omk4_mat4_scale(sc, scale ? scale[0] : 1.0f, scale ? scale[1] : 1.0f,
                    scale ? scale[2] : 1.0f);
    omk4_mat4_mul(tmp, t, ry);
    omk4_mat4_mul(tmp, tmp, rx);
    omk4_mat4_mul(tmp, tmp, rz);
    omk4_mat4_mul(out, tmp, sc);
}

void omk4_mat4_perspective(float out[16],
                           float vfov_rad,
                           float aspect,
                           float z_near,
                           float z_far) {
    memset(out, 0, sizeof(float) * 16u);
    if (aspect < 0.001f) aspect = 4.0f / 3.0f;
    if (z_near < 0.001f) z_near = 0.001f;
    if (z_far <= z_near + 0.001f) z_far = z_near + 100.0f;
    float f = 1.0f / tanf(vfov_rad * 0.5f);
    out[0]  = f / aspect;
    out[5]  = f;
    out[10] = (z_far + z_near) / (z_near - z_far);
    out[11] = -1.0f;
    out[14] = (2.0f * z_far * z_near) / (z_near - z_far);
}

void omk4_mat4_look_at(float out[16],
                       const float eye[3],
                       const float target[3],
                       const float up[3]) {
    float fx = target[0] - eye[0];
    float fy = target[1] - eye[1];
    float fz = target[2] - eye[2];
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl < 0.00001f) {
        fx = 0.0f; fy = 0.0f; fz = -1.0f;
    } else {
        fx /= fl; fy /= fl; fz /= fl;
    }

    /* s = normalize(cross(f, up)) */
    float sx = fy * up[2] - fz * up[1];
    float sy = fz * up[0] - fx * up[2];
    float sz = fx * up[1] - fy * up[0];
    float sl = sqrtf(sx * sx + sy * sy + sz * sz);
    if (sl < 0.00001f) {
        sx = 1.0f; sy = 0.0f; sz = 0.0f;
    } else {
        sx /= sl; sy /= sl; sz /= sl;
    }

    /* u = cross(s, f) */
    float ux = sy * fz - sz * fy;
    float uy = sz * fx - sx * fz;
    float uz = sx * fy - sy * fx;

    omk4_mat4_identity(out);
    out[0]  = sx;  out[4]  = sy;  out[8]  = sz;
    out[1]  = ux;  out[5]  = uy;  out[9]  = uz;
    out[2]  = -fx; out[6]  = -fy; out[10] = -fz;
    out[12] = -(sx * eye[0] + sy * eye[1] + sz * eye[2]);
    out[13] = -(ux * eye[0] + uy * eye[1] + uz * eye[2]);
    out[14] =  (fx * eye[0] + fy * eye[1] + fz * eye[2]);
}

static void mat4_ortho(float out[16],
                       float left,
                       float right,
                       float bottom,
                       float top) {
    memset(out, 0, sizeof(float) * 16u);
    float rl = right - left;
    float tb = top - bottom;
    if (fabsf(rl) < 0.0001f) rl = 1.0f;
    if (fabsf(tb) < 0.0001f) tb = 1.0f;
    out[0]  = 2.0f / rl;
    out[5]  = 2.0f / tb;
    out[10] = -1.0f;
    out[12] = -(right + left) / rl;
    out[13] = -(top + bottom) / tb;
    out[15] = 1.0f;
}

void omk4_camera_compute_matrices(const Omk4Camera3D *cam,
                                  float aspect,
                                  float out_view[16],
                                  float out_proj[16]) {
    Omk4Camera3D c = cam ? *cam : omk4_camera_default();
    if (aspect < 0.1f) aspect = 4.0f / 3.0f;

    float vfov_rad = c.vfov_deg * (OMK4_PI / 180.0f);
    if (vfov_rad < 0.1f) vfov_rad = 0.785398f;

    float eye[3]    = {c.eye[0], c.eye[1], c.eye[2]};
    float target[3] = {c.target[0], c.target[1], c.target[2]};

    /* Hor+ widescreen arena-bounds awareness: keep frustum strictly within
     * [arena_min_x, arena_max_x] at the fight plane so no void gaps show. */
    if (c.use_arena_bounds && c.arena_max_x > c.arena_min_x) {
        float dx = target[0] - eye[0];
        float dy = target[1] - eye[1];
        float dz = target[2] - eye[2];
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist < 0.1f) dist = 1.0f;

        float arena_half = 0.5f * (c.arena_max_x - c.arena_min_x);
        float arena_mid  = 0.5f * (c.arena_max_x + c.arena_min_x);
        float vis_half   = dist * tanf(vfov_rad * 0.5f) * aspect;

        if (vis_half > arena_half && arena_half > 0.1f) {
            /* Narrow FOV gently so the wide edges stay inside arena geometry. */
            float clamped_tan = arena_half / (dist * aspect);
            vfov_rad = 2.0f * atanf(clamped_tan);
            if (vfov_rad < 0.25f) vfov_rad = 0.25f;
            float shift = arena_mid - target[0];
            eye[0]    += shift;
            target[0] += shift;
        } else {
            float min_cx = c.arena_min_x + vis_half;
            float max_cx = c.arena_max_x - vis_half;
            float clamped_x = target[0];
            if (clamped_x < min_cx) clamped_x = min_cx;
            if (clamped_x > max_cx) clamped_x = max_cx;
            float shift = clamped_x - target[0];
            eye[0]    += shift;
            target[0] += shift;
        }
    }

    omk4_mat4_look_at(out_view, eye, target, c.up);
    omk4_mat4_perspective(out_proj, vfov_rad, aspect, c.near_plane, c.far_plane);
}

/* ---------------------------------------------------------------------------
 * Directory & Path Helpers
 * --------------------------------------------------------------------------- */
static void ensure_dir_exists(const char *dir) {
    if (!dir || dir[0] == '\0') {
        return;
    }
    char tmp[OMK4_MAX_PATH];
    size_t len = strlen(dir);
    if (len >= sizeof(tmp)) {
        len = sizeof(tmp) - 1u;
    }
    memcpy(tmp, dir, len);
    tmp[len] = '\0';

    for (size_t i = 1; i < len; ++i) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            if (i == 2 && tmp[1] == ':') {
                continue; /* Preserve Windows drive prefix e.g. C:\ */
            }
            char saved = tmp[i];
            tmp[i] = '\0';
            (void)omk4_mkdir_one(tmp);
            tmp[i] = saved;
        }
    }
    (void)omk4_mkdir_one(tmp);
}

static bool has_dumped_hash(const Omk4Renderer *r, uint64_t hash) {
    for (uint32_t i = 0; i < r->dumped_hash_count; ++i) {
        if (r->dumped_hashes[i] == hash) {
            return true;
        }
    }
    return false;
}

static void record_dumped_hash(Omk4Renderer *r, uint64_t hash) {
    if (r->dumped_hash_count < OMK4_MAX_DUMPED_HASHES) {
        r->dumped_hashes[r->dumped_hash_count++] = hash;
    }
}

/* ---------------------------------------------------------------------------
 * GL Shader & Framebuffer Helpers
 * --------------------------------------------------------------------------- */
static OMK4_GLuint compile_shader(const Omk4GL *gl,
                                  OMK4_GLenum type,
                                  const char *src) {
    OMK4_GLuint sh = gl->CreateShader(type);
    if (!sh) return 0;
    gl->ShaderSource(sh, 1, &src, NULL);
    gl->CompileShader(sh);
    OMK4_GLint status = 0;
    gl->GetShaderiv(sh, OMK4_GL_COMPILE_STATUS, &status);
    if (!status) {
        char log[1024];
        OMK4_GLsizei n = 0;
        gl->GetShaderInfoLog(sh, (OMK4_GLsizei)sizeof(log) - 1, &n, log);
        log[n > 0 ? n : 0] = '\0';
        fprintf(stderr, "[omk4_render] Shader compile error: %s\n", log);
        gl->DeleteShader(sh);
        return 0;
    }
    return sh;
}

static OMK4_GLuint link_program(const Omk4GL *gl,
                                const char *vs_src,
                                const char *fs_src) {
    OMK4_GLuint vs = compile_shader(gl, OMK4_GL_VERTEX_SHADER, vs_src);
    if (!vs) return 0;
    OMK4_GLuint fs = compile_shader(gl, OMK4_GL_FRAGMENT_SHADER, fs_src);
    if (!fs) {
        gl->DeleteShader(vs);
        return 0;
    }
    OMK4_GLuint prog = gl->CreateProgram();
    gl->AttachShader(prog, vs);
    gl->AttachShader(prog, fs);
    gl->LinkProgram(prog);
    gl->DeleteShader(vs);
    gl->DeleteShader(fs);

    OMK4_GLint status = 0;
    gl->GetProgramiv(prog, OMK4_GL_LINK_STATUS, &status);
    if (!status) {
        char log[1024];
        OMK4_GLsizei n = 0;
        gl->GetProgramInfoLog(prog, (OMK4_GLsizei)sizeof(log) - 1, &n, log);
        log[n > 0 ? n : 0] = '\0';
        fprintf(stderr, "[omk4_render] Program link error: %s\n", log);
        gl->DeleteProgram(prog);
        return 0;
    }
    return prog;
}

static void destroy_fb(const Omk4GL *gl, FramebufferTarget *fb) {
    if (!fb) return;
    if (fb->depth_stencil_rbo) {
        gl->DeleteRenderbuffers(1, &fb->depth_stencil_rbo);
        fb->depth_stencil_rbo = 0;
    }
    if (fb->color_tex) {
        gl->DeleteTextures(1, &fb->color_tex);
        fb->color_tex = 0;
    }
    if (fb->fbo) {
        gl->DeleteFramebuffers(1, &fb->fbo);
        fb->fbo = 0;
    }
    fb->width  = 0;
    fb->height = 0;
}

static bool rebuild_fb(const Omk4GL *gl,
                       FramebufferTarget *fb,
                       int w,
                       int h,
                       bool with_depth_stencil) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (fb->fbo && fb->width == w && fb->height == h) {
        return true;
    }
    destroy_fb(gl, fb);

    gl->GenFramebuffers(1, &fb->fbo);
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, fb->fbo);

    gl->GenTextures(1, &fb->color_tex);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, fb->color_tex);
    gl->TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8, w, h, 0,
                   OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, NULL);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, OMK4_GL_LINEAR);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, OMK4_GL_LINEAR);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, OMK4_GL_CLAMP_TO_EDGE);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, OMK4_GL_CLAMP_TO_EDGE);
    gl->FramebufferTexture2D(OMK4_GL_FRAMEBUFFER, OMK4_GL_COLOR_ATTACHMENT0,
                             OMK4_GL_TEXTURE_2D, fb->color_tex, 0);

    if (with_depth_stencil) {
        gl->GenRenderbuffers(1, &fb->depth_stencil_rbo);
        gl->BindRenderbuffer(OMK4_GL_RENDERBUFFER, fb->depth_stencil_rbo);
        gl->RenderbufferStorage(OMK4_GL_RENDERBUFFER, OMK4_GL_DEPTH24_STENCIL8, w, h);
        gl->FramebufferRenderbuffer(OMK4_GL_FRAMEBUFFER,
                                    OMK4_GL_DEPTH_STENCIL_ATTACHMENT,
                                    OMK4_GL_RENDERBUFFER,
                                    fb->depth_stencil_rbo);
    }

    OMK4_GLenum st = gl->CheckFramebufferStatus(OMK4_GL_FRAMEBUFFER);
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, 0);
    if (st != OMK4_GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "[omk4_render] Incomplete FBO %dx%d (status 0x%x)\n", w, h, st);
        destroy_fb(gl, fb);
        return false;
    }

    fb->width  = w;
    fb->height = h;
    return true;
}

static void compute_internal_dims(const Omk4Renderer *r, int *out_w, int *out_h) {
    switch (r->mode) {
        case OMK4_RENDER_CLASSIC_SW:
            *out_w = 320;
            *out_h = 240;
            break;
        case OMK4_RENDER_CLASSIC_GLIDE:
            *out_w = 640;
            *out_h = 480;
            break;
        case OMK4_RENDER_ENHANCED:
        default:
            *out_w = r->window_w > 0 ? r->window_w : 1280;
            *out_h = r->window_h > 0 ? r->window_h : 720;
            break;
    }
}

static OMK4_GLint resolve_gl_filter(const Omk4Renderer *r, Omk4TexFilter filter) {
    if (filter == OMK4_TEX_FILTER_NEAREST) return OMK4_GL_NEAREST;
    if (filter == OMK4_TEX_FILTER_LINEAR) return OMK4_GL_LINEAR;
    return (r->mode == OMK4_RENDER_CLASSIC_SW) ? OMK4_GL_NEAREST : OMK4_GL_LINEAR;
}

static void refresh_default_texture_filters(Omk4Renderer *r) {
    OMK4_GLint f = resolve_gl_filter(r, OMK4_TEX_FILTER_DEFAULT);
    for (uint32_t i = 0; i < OMK4_MAX_TEXTURES; ++i) {
        if (r->textures[i].used && r->textures[i].filter == OMK4_TEX_FILTER_DEFAULT) {
            r->gl.BindTexture(OMK4_GL_TEXTURE_2D, r->textures[i].gl_id);
            r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, f);
            r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, f);
        }
    }
}

static TexSlot *resolve_tex_slot(Omk4Renderer *r, Omk4TextureHandle h) {
    if (!r || h == 0) return NULL;
    uint32_t idx = (h - 1u) & 0x0FFFu;
    uint32_t gen = (h - 1u) >> 12u;
    if (idx >= OMK4_MAX_TEXTURES) return NULL;
    TexSlot *s = &r->textures[idx];
    if (!s->used || s->gen != gen) return NULL;
    return s;
}

static const TexSlot *resolve_tex_slot_const(const Omk4Renderer *r,
                                             Omk4TextureHandle h) {
    if (!r || h == 0) return NULL;
    uint32_t idx = (h - 1u) & 0x0FFFu;
    uint32_t gen = (h - 1u) >> 12u;
    if (idx >= OMK4_MAX_TEXTURES) return NULL;
    const TexSlot *s = &r->textures[idx];
    if (!s->used || s->gen != gen) return NULL;
    return s;
}

static OMK4_GLuint resolve_gl_tex(const Omk4Renderer *r, Omk4TextureHandle h) {
    const TexSlot *s = resolve_tex_slot_const(r, h);
    return s ? s->gl_id : r->white_gl_tex;
}

static MeshSlot *resolve_mesh_slot(Omk4Renderer *r, Omk4MeshHandle h) {
    if (!r || h == 0) return NULL;
    uint32_t idx = (h - 1u) & 0x0FFFu;
    uint32_t gen = (h - 1u) >> 12u;
    if (idx >= OMK4_MAX_MESHES) return NULL;
    MeshSlot *s = &r->meshes[idx];
    if (!s->used || s->gen != gen) return NULL;
    return s;
}

static void apply_blend_mode(const Omk4GL *gl, Omk4BlendMode blend) {
    switch (blend) {
        case OMK4_BLEND_OPAQUE:
            gl->Disable(OMK4_GL_BLEND);
            break;
        case OMK4_BLEND_ALPHA:
            gl->Enable(OMK4_GL_BLEND);
            gl->BlendFunc(OMK4_GL_SRC_ALPHA, OMK4_GL_ONE_MINUS_SRC_ALPHA);
            break;
        case OMK4_BLEND_ADDITIVE:
            gl->Enable(OMK4_GL_BLEND);
            gl->BlendFunc(OMK4_GL_SRC_ALPHA, OMK4_GL_ONE);
            break;
    }
}

static Omk4TextureHandle build_builtin_font_texture(Omk4Renderer *r) {
    /* 16 cols x 5 rows of 8x8 cells = 128 x 40 RGBA8888 bitmap atlas */
    const uint32_t W = 128u;
    const uint32_t H = 40u;
    uint8_t *rgba = (uint8_t *)calloc((size_t)W * H * 4u, 1u);
    if (!rgba) return 0;

    for (uint32_t ch = 0; ch < 68u; ++ch) {
        uint32_t cx = (ch % 16u) * 8u;
        uint32_t cy = (ch / 16u) * 8u;
        for (uint32_t row = 0; row < 7u; ++row) {
            uint8_t bits = k_font5x7[ch][row];
            for (uint32_t col = 0; col < 5u; ++col) {
                if ((bits & (1u << (4u - col))) != 0u) {
                    uint32_t px  = cx + col + 1u;
                    uint32_t py  = cy + row;
                    size_t   off = ((size_t)py * W + px) * 4u;
                    rgba[off + 0] = 255u;
                    rgba[off + 1] = 255u;
                    rgba[off + 2] = 255u;
                    rgba[off + 3] = 255u;
                }
            }
        }
    }

    /* Upload as dynamic texture so built-in font is never dumped into texture packs */
    Omk4TextureHandle h =
        omk4_renderer_create_dynamic_texture(r, W, H, OMK4_TEX_FILTER_NEAREST);
    if (h != 0) {
        omk4_renderer_update_texture_rgba(r, h, rgba, W, H);
    }
    free(rgba);
    return h;
}

/* ---------------------------------------------------------------------------
 * Default Config / Struct Builders & CLI Parser
 * --------------------------------------------------------------------------- */
Omk4RendererConfig omk4_renderer_default_config(void) {
    Omk4RendererConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode              = OMK4_RENDER_ENHANCED;
    cfg.window_width      = 1280;
    cfg.window_height     = 720;
    cfg.scanlines         = false;
    cfg.scanline_strength = 0.22f;
    cfg.integer_scale     = false;
    cfg.dump_textures_dir = NULL;
    cfg.texture_pack_dir  = NULL;
    return cfg;
}

Omk4RendererConfig omk4_renderer_config_from_core(const Omk4Config *cfg) {
    Omk4RendererConfig r = omk4_renderer_default_config();
    if (!cfg) {
        return r;
    }
    r.window_width  = cfg->video.width > 0 ? (int)cfg->video.width : 1280;
    r.window_height = cfg->video.height > 0 ? (int)cfg->video.height : 720;
    r.scanlines     = cfg->video.scanlines;
    r.integer_scale = cfg->video.integer_scale;
    if (cfg->video.mode == OMK4_VIDEO_CLASSIC_4_3) {
        if (cfg->video.filter_mode == OMK4_FILTER_NEAREST &&
            cfg->video.classic_internal_width <= 320u) {
            r.mode = OMK4_RENDER_CLASSIC_SW;
        } else {
            r.mode = OMK4_RENDER_CLASSIC_GLIDE;
        }
    } else {
        r.mode = OMK4_RENDER_ENHANCED;
    }
    if (cfg->video.dump_textures && cfg->video.dump_textures_dir[0] != '\0') {
        r.dump_textures_dir = cfg->video.dump_textures_dir;
    }
    if (cfg->video.texture_pack_dir[0] != '\0') {
        r.texture_pack_dir = cfg->video.texture_pack_dir;
    }
    return r;
}

Omk4Camera3D omk4_camera_default(void) {
    Omk4Camera3D cam;
    memset(&cam, 0, sizeof(cam));
    cam.eye[0] = 0.0f; cam.eye[1] = 2.5f; cam.eye[2] = 9.0f;
    cam.target[0] = 0.0f; cam.target[1] = 1.8f; cam.target[2] = 0.0f;
    cam.up[0] = 0.0f; cam.up[1] = 1.0f; cam.up[2] = 0.0f;
    cam.vfov_deg         = 45.0f;
    cam.near_plane       = 0.1f;
    cam.far_plane        = 500.0f;
    cam.use_arena_bounds = false;
    cam.arena_min_x      = -10.0f;
    cam.arena_max_x      = 10.0f;
    return cam;
}

Omk4LightEnv omk4_light_env_default(void) {
    Omk4LightEnv env;
    memset(&env, 0, sizeof(env));
    env.ambient[0]    = 0.35f; env.ambient[1]    = 0.35f; env.ambient[2]    = 0.38f;
    env.dir_dir[0]    = 0.4f;  env.dir_dir[1]    = 0.8f;  env.dir_dir[2]    = 0.5f;
    env.dir_color[0]  = 1.0f;  env.dir_color[1]  = 0.96f; env.dir_color[2]  = 0.90f;
    env.dir_intensity = 0.85f;
    env.fog_color[0]  = 0.05f; env.fog_color[1]  = 0.04f; env.fog_color[2]  = 0.07f;
    env.fog_start     = 18.0f;
    env.fog_end       = 60.0f;
    env.fog_enabled   = false;
    return env;
}

Omk4DrawParams3D omk4_draw_params_default(void) {
    Omk4DrawParams3D p;
    memset(&p, 0, sizeof(p));
    omk4_mat4_identity(p.model);
    p.texture      = 0;
    p.tint_rgba    = OMK4_RGBA(255, 255, 255, 255);
    p.blend        = OMK4_BLEND_OPAQUE;
    p.alpha_cutoff = 0.0f;
    p.lit          = true;
    p.depth_test   = true;
    p.depth_write  = true;
    p.double_sided = true; /* MK4 .GEO strips vary winding across blocks */
    return p;
}

bool omk4_renderer_parse_cli_arg(Omk4RendererConfig *cfg,
                                 int argc,
                                 char **argv,
                                 int *index) {
    if (!cfg || !argv || !index || *index < 0 || *index >= argc) {
        return false;
    }
    const char *arg = argv[*index];
    if (strcmp(arg, "--classic") == 0 || strcmp(arg, "--classic-sw") == 0) {
        cfg->mode = OMK4_RENDER_CLASSIC_SW;
        return true;
    }
    if (strcmp(arg, "--glide") == 0 || strcmp(arg, "--classic-glide") == 0) {
        cfg->mode = OMK4_RENDER_CLASSIC_GLIDE;
        return true;
    }
    if (strcmp(arg, "--enhanced") == 0 || strcmp(arg, "--widescreen") == 0) {
        cfg->mode = OMK4_RENDER_ENHANCED;
        return true;
    }
    if (strcmp(arg, "--scanlines") == 0) {
        cfg->scanlines = true;
        return true;
    }
    if (strcmp(arg, "--integer-scale") == 0) {
        cfg->integer_scale = true;
        return true;
    }
    if (strcmp(arg, "--dump-textures") == 0 && *index + 1 < argc) {
        cfg->dump_textures_dir = argv[++(*index)];
        return true;
    }
    if (strcmp(arg, "--texture-pack") == 0 && *index + 1 < argc) {
        cfg->texture_pack_dir = argv[++(*index)];
        return true;
    }
    return false;
}

/* ---------------------------------------------------------------------------
 * Lifecycle
 * --------------------------------------------------------------------------- */
Omk4Renderer *omk4_renderer_create(const Omk4RendererConfig *cfg_in,
                                   void *(*gl_get_proc)(const char *)) {
    Omk4RendererConfig cfg =
        cfg_in ? *cfg_in : omk4_renderer_default_config();
    if (cfg.window_width <= 0) cfg.window_width = 1280;
    if (cfg.window_height <= 0) cfg.window_height = 720;

    Omk4Renderer *r = (Omk4Renderer *)calloc(1, sizeof(*r));
    if (!r) {
        return NULL;
    }

    if (!omk4_gl_load(&r->gl, gl_get_proc)) {
        free(r);
        return NULL;
    }

    r->mode              = cfg.mode;
    r->window_w          = cfg.window_width;
    r->window_h          = cfg.window_height;
    r->scanlines         = cfg.scanlines;
    r->scanline_strength = cfg.scanline_strength > 0.0f ? cfg.scanline_strength : 0.22f;
    r->integer_scale     = cfg.integer_scale;
    if (cfg.dump_textures_dir && cfg.dump_textures_dir[0] != '\0') {
        snprintf(r->dump_dir, sizeof(r->dump_dir), "%s", cfg.dump_textures_dir);
        ensure_dir_exists(r->dump_dir);
    }
    if (cfg.texture_pack_dir && cfg.texture_pack_dir[0] != '\0') {
        snprintf(r->pack_dir, sizeof(r->pack_dir), "%s", cfg.texture_pack_dir);
    }

    /* Compile shaders */
    r->prog_3d      = link_program(&r->gl, k_vs_3d, k_fs_3d);
    r->prog_2d      = link_program(&r->gl, k_vs_2d, k_fs_2d);
    r->prog_present = link_program(&r->gl, k_vs_present, k_fs_present);
    if (!r->prog_3d || !r->prog_2d || !r->prog_present) {
        omk4_renderer_destroy(r);
        return NULL;
    }

    r->u3d_model         = r->gl.GetUniformLocation(r->prog_3d, "uModel");
    r->u3d_view_proj     = r->gl.GetUniformLocation(r->prog_3d, "uViewProj");
    r->u3d_cam_eye       = r->gl.GetUniformLocation(r->prog_3d, "uCamEye");
    r->u3d_tex           = r->gl.GetUniformLocation(r->prog_3d, "uTex");
    r->u3d_tint          = r->gl.GetUniformLocation(r->prog_3d, "uTint");
    r->u3d_alpha_cutoff  = r->gl.GetUniformLocation(r->prog_3d, "uAlphaCutoff");
    r->u3d_lit           = r->gl.GetUniformLocation(r->prog_3d, "uLit");
    r->u3d_ambient       = r->gl.GetUniformLocation(r->prog_3d, "uAmbient");
    r->u3d_dir_dir       = r->gl.GetUniformLocation(r->prog_3d, "uDirDir");
    r->u3d_dir_color     = r->gl.GetUniformLocation(r->prog_3d, "uDirColor");
    r->u3d_dir_intensity = r->gl.GetUniformLocation(r->prog_3d, "uDirIntensity");
    r->u3d_fog_enabled   = r->gl.GetUniformLocation(r->prog_3d, "uFogEnabled");
    r->u3d_fog_color     = r->gl.GetUniformLocation(r->prog_3d, "uFogColor");
    r->u3d_fog_start     = r->gl.GetUniformLocation(r->prog_3d, "uFogStart");
    r->u3d_fog_end       = r->gl.GetUniformLocation(r->prog_3d, "uFogEnd");
    r->u3d_point_count   = r->gl.GetUniformLocation(r->prog_3d, "uPointCount");
    r->u3d_point_pos_rad = r->gl.GetUniformLocation(r->prog_3d, "uPointPosRad");
    r->u3d_point_col_int = r->gl.GetUniformLocation(r->prog_3d, "uPointColInt");

    r->u2d_ortho = r->gl.GetUniformLocation(r->prog_2d, "uOrtho");
    r->u2d_tex   = r->gl.GetUniformLocation(r->prog_2d, "uTex");

    r->upres_tex           = r->gl.GetUniformLocation(r->prog_present, "uSceneTex");
    r->upres_scanlines     = r->gl.GetUniformLocation(r->prog_present, "uScanlines");
    r->upres_scan_strength = r->gl.GetUniformLocation(r->prog_present, "uScanStrength");
    r->upres_scene_h       = r->gl.GetUniformLocation(r->prog_present, "uSceneHeight");

    /* Built-in 1x1 opaque white texture */
    static const uint8_t k_white[4] = {255u, 255u, 255u, 255u};
    r->gl.GenTextures(1, &r->white_gl_tex);
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, r->white_gl_tex);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 1);
    r->gl.TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8, 1, 1, 0,
                     OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, k_white);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, OMK4_GL_NEAREST);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, OMK4_GL_NEAREST);

    /* Streaming 3D VAO/VBO */
    r->stream3d_cap = OMK4_STREAM_3D_VERTS;
    r->gl.GenVertexArrays(1, &r->stream3d_vao);
    r->gl.GenBuffers(1, &r->stream3d_vbo);
    r->gl.BindVertexArray(r->stream3d_vao);
    r->gl.BindBuffer(OMK4_GL_ARRAY_BUFFER, r->stream3d_vbo);
    r->gl.BufferData(OMK4_GL_ARRAY_BUFFER,
                     (OMK4_GLsizeiptr)(r->stream3d_cap * sizeof(Omk4Vertex3D)),
                     NULL,
                     OMK4_GL_STREAM_DRAW);
    r->gl.EnableVertexAttribArray(0);
    r->gl.VertexAttribPointer(0, 3, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, pos));
    r->gl.EnableVertexAttribArray(1);
    r->gl.VertexAttribPointer(1, 3, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, normal));
    r->gl.EnableVertexAttribArray(2);
    r->gl.VertexAttribPointer(2, 2, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, uv));
    r->gl.EnableVertexAttribArray(3);
    r->gl.VertexAttribPointer(3, 4, OMK4_GL_UNSIGNED_BYTE, OMK4_GL_TRUE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, color));

    /* Batched 2D VAO/VBO */
    r->batch2d_verts =
        (Vertex2D *)malloc(OMK4_BATCH_2D_QUADS * 6u * sizeof(Vertex2D));
    if (!r->batch2d_verts) {
        omk4_renderer_destroy(r);
        return NULL;
    }
    r->gl.GenVertexArrays(1, &r->batch2d_vao);
    r->gl.GenBuffers(1, &r->batch2d_vbo);
    r->gl.BindVertexArray(r->batch2d_vao);
    r->gl.BindBuffer(OMK4_GL_ARRAY_BUFFER, r->batch2d_vbo);
    r->gl.BufferData(OMK4_GL_ARRAY_BUFFER,
                     (OMK4_GLsizeiptr)(OMK4_BATCH_2D_QUADS * 6u * sizeof(Vertex2D)),
                     NULL,
                     OMK4_GL_STREAM_DRAW);
    r->gl.EnableVertexAttribArray(0);
    r->gl.VertexAttribPointer(0, 2, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Vertex2D),
                              (const void *)offsetof(Vertex2D, x));
    r->gl.EnableVertexAttribArray(1);
    r->gl.VertexAttribPointer(1, 2, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Vertex2D),
                              (const void *)offsetof(Vertex2D, u));
    r->gl.EnableVertexAttribArray(2);
    r->gl.VertexAttribPointer(2, 4, OMK4_GL_UNSIGNED_BYTE, OMK4_GL_TRUE,
                              (OMK4_GLsizei)sizeof(Vertex2D),
                              (const void *)offsetof(Vertex2D, color));

    /* Present VAO */
    r->gl.GenVertexArrays(1, &r->present_vao);
    r->gl.BindVertexArray(0);

    /* Create internal scene & output FBOs */
    int iw = 0, ih = 0;
    compute_internal_dims(r, &iw, &ih);
    if (!rebuild_fb(&r->gl, &r->scene_fb, iw, ih, true) ||
        !rebuild_fb(&r->gl, &r->output_fb, r->window_w, r->window_h, false)) {
        omk4_renderer_destroy(r);
        return NULL;
    }

    r->font_tex  = build_builtin_font_texture(r);
    r->camera    = omk4_camera_default();
    r->light_env = omk4_light_env_default();
    omk4_renderer_set_camera(r, &r->camera);

    return r;
}

void omk4_renderer_destroy(Omk4Renderer *r) {
    if (!r) return;

    for (uint32_t i = 0; i < OMK4_MAX_TEXTURES; ++i) {
        if (r->textures[i].used && r->textures[i].gl_id) {
            r->gl.DeleteTextures(1, &r->textures[i].gl_id);
        }
    }
    for (uint32_t i = 0; i < OMK4_MAX_MESHES; ++i) {
        if (r->meshes[i].used) {
            if (r->meshes[i].ebo) r->gl.DeleteBuffers(1, &r->meshes[i].ebo);
            if (r->meshes[i].vbo) r->gl.DeleteBuffers(1, &r->meshes[i].vbo);
            if (r->meshes[i].vao) r->gl.DeleteVertexArrays(1, &r->meshes[i].vao);
        }
    }

    destroy_fb(&r->gl, &r->scene_fb);
    destroy_fb(&r->gl, &r->output_fb);

    if (r->white_gl_tex) r->gl.DeleteTextures(1, &r->white_gl_tex);
    if (r->stream3d_vbo) r->gl.DeleteBuffers(1, &r->stream3d_vbo);
    if (r->stream3d_vao) r->gl.DeleteVertexArrays(1, &r->stream3d_vao);
    if (r->batch2d_vbo) r->gl.DeleteBuffers(1, &r->batch2d_vbo);
    if (r->batch2d_vao) r->gl.DeleteVertexArrays(1, &r->batch2d_vao);
    if (r->present_vao) r->gl.DeleteVertexArrays(1, &r->present_vao);

    if (r->prog_3d) r->gl.DeleteProgram(r->prog_3d);
    if (r->prog_2d) r->gl.DeleteProgram(r->prog_2d);
    if (r->prog_present) r->gl.DeleteProgram(r->prog_present);

    free(r->batch2d_verts);
    free(r);
}

/* ---------------------------------------------------------------------------
 * Mode, Resize, and Texture Pack Configuration
 * --------------------------------------------------------------------------- */
void omk4_renderer_resize(Omk4Renderer *r, int window_width, int window_height) {
    if (!r || window_width <= 0 || window_height <= 0) {
        return;
    }
    r->window_w = window_width;
    r->window_h = window_height;
    rebuild_fb(&r->gl, &r->output_fb, r->window_w, r->window_h, false);
    int iw = 0, ih = 0;
    compute_internal_dims(r, &iw, &ih);
    rebuild_fb(&r->gl, &r->scene_fb, iw, ih, true);
}

void omk4_renderer_set_mode(Omk4Renderer *r, Omk4RenderMode mode) {
    if (!r) return;
    r->mode = mode;
    int iw = 0, ih = 0;
    compute_internal_dims(r, &iw, &ih);
    rebuild_fb(&r->gl, &r->scene_fb, iw, ih, true);
    refresh_default_texture_filters(r);
}

Omk4RenderMode omk4_renderer_get_mode(const Omk4Renderer *r) {
    return r ? r->mode : OMK4_RENDER_ENHANCED;
}

void omk4_renderer_set_scanlines(Omk4Renderer *r, bool enabled, float strength) {
    if (!r) return;
    r->scanlines = enabled;
    if (strength >= 0.0f && strength <= 1.0f) {
        r->scanline_strength = strength;
    }
}

void omk4_renderer_set_integer_scale(Omk4Renderer *r, bool enabled) {
    if (!r) return;
    r->integer_scale = enabled;
}

void omk4_renderer_get_internal_size(const Omk4Renderer *r,
                                     int *out_w,
                                     int *out_h) {
    int w = r ? r->scene_fb.width : 0;
    int h = r ? r->scene_fb.height : 0;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

void omk4_renderer_get_output_size(const Omk4Renderer *r,
                                   int *out_w,
                                   int *out_h) {
    int w = r ? r->output_fb.width : 0;
    int h = r ? r->output_fb.height : 0;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

float omk4_renderer_get_aspect_ratio(const Omk4Renderer *r) {
    if (!r || r->scene_fb.height <= 0) {
        return 4.0f / 3.0f;
    }
    return (float)r->scene_fb.width / (float)r->scene_fb.height;
}

void omk4_renderer_set_dump_dir(Omk4Renderer *r, const char *dir) {
    if (!r) return;
    if (dir && dir[0] != '\0') {
        snprintf(r->dump_dir, sizeof(r->dump_dir), "%s", dir);
        ensure_dir_exists(r->dump_dir);
    } else {
        r->dump_dir[0] = '\0';
    }
}

void omk4_renderer_set_texture_pack_dir(Omk4Renderer *r, const char *dir) {
    if (!r) return;
    if (dir && dir[0] != '\0') {
        snprintf(r->pack_dir, sizeof(r->pack_dir), "%s", dir);
    } else {
        r->pack_dir[0] = '\0';
    }
}

/* ---------------------------------------------------------------------------
 * Texture Management (64-bit Hash Dump & Arbitrary-Resolution Pack Override)
 * --------------------------------------------------------------------------- */
static TexSlot *alloc_tex_slot(Omk4Renderer *r, Omk4TextureHandle *out_handle) {
    for (uint32_t i = 0; i < OMK4_MAX_TEXTURES; ++i) {
        if (!r->textures[i].used) {
            r->textures[i].used = true;
            r->textures[i].gen  = (r->textures[i].gen + 1u) & 0xFFFFFu;
            *out_handle         = ((r->textures[i].gen << 12u) | i) + 1u;
            return &r->textures[i];
        }
    }
    return NULL;
}

Omk4TextureHandle omk4_renderer_create_texture(Omk4Renderer *r,
                                               const uint8_t *rgba,
                                               uint32_t width,
                                               uint32_t height,
                                               const char *name_hint,
                                               Omk4TexFilter filter,
                                               bool wrap_repeat) {
    if (!r || !rgba || width == 0 || height == 0) {
        return 0;
    }

    Omk4TextureHandle handle = 0;
    TexSlot          *slot   = alloc_tex_slot(r, &handle);
    if (!slot) {
        return 0;
    }

    uint64_t hash = omk4_tex_hash_rgba(rgba, width, height);
    char     hex[17];
    omk4_tex_hash_to_hex(hash, hex);

    bool dumped = false;
    if (r->dump_dir[0] != '\0' && !has_dumped_hash(r, hash)) {
        char png_path[OMK4_MAX_PATH + 32];
        snprintf(png_path, sizeof(png_path), "%s/%s.png", r->dump_dir, hex);
        if (omk4_png_write_rgba(png_path, rgba, width, height, width * 4u)) {
            dumped = true;
            record_dumped_hash(r, hash);
            char man_path[OMK4_MAX_PATH + 32];
            snprintf(man_path, sizeof(man_path), "%s/manifest.txt", r->dump_dir);
            FILE *mf = fopen(man_path, "a");
            if (mf) {
                fprintf(mf, "%s %ux%u %s\n", hex, width, height,
                        name_hint ? name_hint : "unnamed");
                fclose(mf);
            }
        }
    }

    const uint8_t *upload_pixels = rgba;
    uint32_t       upload_w      = width;
    uint32_t       upload_h      = height;
    uint8_t       *override_buf  = NULL;
    bool           overridden    = false;

    if (r->pack_dir[0] != '\0') {
        char pack_path[OMK4_MAX_PATH + 32];
        snprintf(pack_path, sizeof(pack_path), "%s/%s.png", r->pack_dir, hex);
        uint32_t ow = 0, oh = 0;
        if (omk4_png_read_rgba(pack_path, &override_buf, &ow, &oh) &&
            override_buf && ow > 0 && oh > 0) {
            upload_pixels = override_buf;
            upload_w      = ow;
            upload_h      = oh;
            overridden    = true;
            r->override_count++;
        }
    }

    OMK4_GLuint gl_id = 0;
    r->gl.GenTextures(1, &gl_id);
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, gl_id);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 1);
    r->gl.TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8,
                     (OMK4_GLsizei)upload_w, (OMK4_GLsizei)upload_h, 0,
                     OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, upload_pixels);

    OMK4_GLint gl_f = resolve_gl_filter(r, filter);
    OMK4_GLint wrap = wrap_repeat ? OMK4_GL_REPEAT : OMK4_GL_CLAMP_TO_EDGE;
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, gl_f);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, gl_f);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, wrap);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, wrap);

    free(override_buf);

    slot->gl_id            = gl_id;
    slot->filter           = filter;
    slot->wrap_repeat      = wrap_repeat;
    slot->is_dynamic       = false;
    slot->info.hash        = hash;
    slot->info.orig_width  = width;
    slot->info.orig_height = height;
    slot->info.width       = upload_w;
    slot->info.height      = upload_h;
    slot->info.overridden  = overridden;
    slot->info.dumped      = dumped;
    return handle;
}

Omk4TextureHandle omk4_renderer_upload_core_texture(Omk4Renderer *r,
                                                    const Omk4Texture *tex,
                                                    Omk4TexFilter filter,
                                                    bool wrap_repeat) {
    if (!r || !tex || !tex->rgba || tex->width == 0 || tex->height == 0) {
        return 0;
    }
    return omk4_renderer_create_texture(r,
                                        tex->rgba,
                                        tex->width,
                                        tex->height,
                                        tex->debug_name[0] ? tex->debug_name : NULL,
                                        filter,
                                        wrap_repeat);
}

Omk4TextureHandle omk4_renderer_create_dynamic_texture(Omk4Renderer *r,
                                                       uint32_t width,
                                                       uint32_t height,
                                                       Omk4TexFilter filter) {
    if (!r || width == 0 || height == 0) {
        return 0;
    }
    Omk4TextureHandle handle = 0;
    TexSlot          *slot   = alloc_tex_slot(r, &handle);
    if (!slot) {
        return 0;
    }

    OMK4_GLuint gl_id = 0;
    r->gl.GenTextures(1, &gl_id);
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, gl_id);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 1);
    r->gl.TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8,
                     (OMK4_GLsizei)width, (OMK4_GLsizei)height, 0,
                     OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, NULL);

    OMK4_GLint gl_f = resolve_gl_filter(r, filter);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, gl_f);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, gl_f);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, OMK4_GL_CLAMP_TO_EDGE);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, OMK4_GL_CLAMP_TO_EDGE);

    slot->gl_id            = gl_id;
    slot->filter           = filter;
    slot->wrap_repeat      = false;
    slot->is_dynamic       = true;
    slot->info.hash        = 0;
    slot->info.orig_width  = width;
    slot->info.orig_height = height;
    slot->info.width       = width;
    slot->info.height      = height;
    slot->info.overridden  = false;
    slot->info.dumped      = false;
    return handle;
}

bool omk4_renderer_update_texture_rgba(Omk4Renderer *r,
                                       Omk4TextureHandle tex,
                                       const uint8_t *rgba,
                                       uint32_t width,
                                       uint32_t height) {
    TexSlot *slot = resolve_tex_slot(r, tex);
    if (!slot || !rgba || width == 0 || height == 0) {
        return false;
    }
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, slot->gl_id);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 1);
    if (width == slot->info.width && height == slot->info.height) {
        r->gl.TexSubImage2D(OMK4_GL_TEXTURE_2D, 0, 0, 0,
                            (OMK4_GLsizei)width, (OMK4_GLsizei)height,
                            OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, rgba);
    } else {
        r->gl.TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8,
                         (OMK4_GLsizei)width, (OMK4_GLsizei)height, 0,
                         OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, rgba);
        slot->info.width  = width;
        slot->info.height = height;
    }
    return true;
}

bool omk4_renderer_update_texture_rgb(Omk4Renderer *r,
                                      Omk4TextureHandle tex,
                                      const uint8_t *rgb,
                                      uint32_t width,
                                      uint32_t height) {
    if (!r || !rgb || width == 0 || height == 0) {
        return false;
    }
    size_t   count = (size_t)width * (size_t)height;
    uint8_t *rgba  = (uint8_t *)malloc(count * 4u);
    if (!rgba) return false;
    for (size_t i = 0; i < count; ++i) {
        rgba[i * 4u + 0u] = rgb[i * 3u + 0u];
        rgba[i * 4u + 1u] = rgb[i * 3u + 1u];
        rgba[i * 4u + 2u] = rgb[i * 3u + 2u];
        rgba[i * 4u + 3u] = 255u;
    }
    bool ok = omk4_renderer_update_texture_rgba(r, tex, rgba, width, height);
    free(rgba);
    return ok;
}

static uint8_t clamp_u8(int v) {
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (uint8_t)v;
}

bool omk4_renderer_update_texture_yuv420(Omk4Renderer *r,
                                         Omk4TextureHandle tex,
                                         const uint8_t *y_plane,
                                         const uint8_t *u_plane,
                                         const uint8_t *v_plane,
                                         uint32_t width,
                                         uint32_t height) {
    if (!r || !y_plane || !u_plane || !v_plane || width == 0 || height == 0) {
        return false;
    }
    uint8_t *rgba = (uint8_t *)malloc((size_t)width * (size_t)height * 4u);
    if (!rgba) return false;

    uint32_t uv_w = (width + 1u) / 2u;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            int Y = (int)y_plane[(size_t)y * width + x] - 16;
            int U = (int)u_plane[(size_t)(y / 2u) * uv_w + (x / 2u)] - 128;
            int V = (int)v_plane[(size_t)(y / 2u) * uv_w + (x / 2u)] - 128;
            int C = Y < 0 ? 0 : Y;
            int R = (298 * C + 409 * V + 128) >> 8;
            int G = (298 * C - 100 * U - 208 * V + 128) >> 8;
            int B = (298 * C + 516 * U + 128) >> 8;

            size_t off = ((size_t)y * width + x) * 4u;
            rgba[off + 0u] = clamp_u8(R);
            rgba[off + 1u] = clamp_u8(G);
            rgba[off + 2u] = clamp_u8(B);
            rgba[off + 3u] = 255u;
        }
    }

    bool ok = omk4_renderer_update_texture_rgba(r, tex, rgba, width, height);
    free(rgba);
    return ok;
}

void omk4_renderer_destroy_texture(Omk4Renderer *r, Omk4TextureHandle tex) {
    TexSlot *slot = resolve_tex_slot(r, tex);
    if (!slot) return;
    if (slot->gl_id) {
        r->gl.DeleteTextures(1, &slot->gl_id);
        slot->gl_id = 0;
    }
    slot->used = false;
}

bool omk4_renderer_get_texture_info(const Omk4Renderer *r,
                                    Omk4TextureHandle tex,
                                    Omk4TextureInfo *out_info) {
    const TexSlot *slot = resolve_tex_slot_const(r, tex);
    if (!slot || !out_info) return false;
    *out_info = slot->info;
    return true;
}

uint32_t omk4_renderer_override_count(const Omk4Renderer *r) {
    return r ? r->override_count : 0u;
}

/* ---------------------------------------------------------------------------
 * 3D Mesh Management
 * --------------------------------------------------------------------------- */
Omk4MeshHandle omk4_renderer_create_mesh(Omk4Renderer *r,
                                         const Omk4Vertex3D *vertices,
                                         uint32_t vertex_count,
                                         const uint32_t *indices,
                                         uint32_t index_count) {
    if (!r || !vertices || vertex_count == 0) {
        return 0;
    }
    Omk4MeshHandle handle = 0;
    MeshSlot      *slot   = NULL;
    for (uint32_t i = 0; i < OMK4_MAX_MESHES; ++i) {
        if (!r->meshes[i].used) {
            r->meshes[i].used = true;
            r->meshes[i].gen  = (r->meshes[i].gen + 1u) & 0xFFFFFu;
            handle            = ((r->meshes[i].gen << 12u) | i) + 1u;
            slot              = &r->meshes[i];
            break;
        }
    }
    if (!slot) {
        return 0;
    }

    r->gl.GenVertexArrays(1, &slot->vao);
    r->gl.GenBuffers(1, &slot->vbo);
    r->gl.BindVertexArray(slot->vao);
    r->gl.BindBuffer(OMK4_GL_ARRAY_BUFFER, slot->vbo);
    r->gl.BufferData(OMK4_GL_ARRAY_BUFFER,
                     (OMK4_GLsizeiptr)((size_t)vertex_count * sizeof(Omk4Vertex3D)),
                     vertices,
                     OMK4_GL_STATIC_DRAW);

    r->gl.EnableVertexAttribArray(0);
    r->gl.VertexAttribPointer(0, 3, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, pos));
    r->gl.EnableVertexAttribArray(1);
    r->gl.VertexAttribPointer(1, 3, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, normal));
    r->gl.EnableVertexAttribArray(2);
    r->gl.VertexAttribPointer(2, 2, OMK4_GL_FLOAT, OMK4_GL_FALSE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, uv));
    r->gl.EnableVertexAttribArray(3);
    r->gl.VertexAttribPointer(3, 4, OMK4_GL_UNSIGNED_BYTE, OMK4_GL_TRUE,
                              (OMK4_GLsizei)sizeof(Omk4Vertex3D),
                              (const void *)offsetof(Omk4Vertex3D, color));

    slot->ebo         = 0;
    slot->index_count = 0;
    if (indices && index_count > 0) {
        r->gl.GenBuffers(1, &slot->ebo);
        r->gl.BindBuffer(OMK4_GL_ELEMENT_ARRAY_BUFFER, slot->ebo);
        r->gl.BufferData(OMK4_GL_ELEMENT_ARRAY_BUFFER,
                         (OMK4_GLsizeiptr)((size_t)index_count * sizeof(uint32_t)),
                         indices,
                         OMK4_GL_STATIC_DRAW);
        slot->index_count = index_count;
    }

    r->gl.BindVertexArray(0);
    slot->vertex_count = vertex_count;
    return handle;
}

Omk4MeshHandle omk4_renderer_upload_geo_submesh(Omk4Renderer *r,
                                                const Omk4GeoSubmesh *sub) {
    if (!r || !sub || !sub->vertices || sub->vertex_count == 0) {
        return 0;
    }
    Omk4Vertex3D *verts =
        (Omk4Vertex3D *)malloc((size_t)sub->vertex_count * sizeof(Omk4Vertex3D));
    if (!verts) {
        return 0;
    }
    for (uint32_t i = 0; i < sub->vertex_count; ++i) {
        const Omk4GeoVertex *gv = &sub->vertices[i];
        verts[i].pos[0]    = gv->px;
        verts[i].pos[1]    = gv->py;
        verts[i].pos[2]    = gv->pz;
        verts[i].normal[0] = gv->nx;
        verts[i].normal[1] = gv->ny;
        verts[i].normal[2] = gv->nz;
        verts[i].uv[0]     = gv->u;
        verts[i].uv[1]     = gv->v;
        verts[i].color     = OMK4_RGBA(gv->r, gv->g, gv->b, gv->a);
    }
    Omk4MeshHandle h =
        omk4_renderer_create_mesh(r, verts, sub->vertex_count, NULL, 0);
    free(verts);
    return h;
}

void omk4_renderer_destroy_mesh(Omk4Renderer *r, Omk4MeshHandle mesh) {
    MeshSlot *slot = resolve_mesh_slot(r, mesh);
    if (!slot) return;
    if (slot->ebo) r->gl.DeleteBuffers(1, &slot->ebo);
    if (slot->vbo) r->gl.DeleteBuffers(1, &slot->vbo);
    if (slot->vao) r->gl.DeleteVertexArrays(1, &slot->vao);
    memset(slot, 0, sizeof(*slot));
}

/* ---------------------------------------------------------------------------
 * Frame Lifecycle & 3D Rendering
 * --------------------------------------------------------------------------- */
void omk4_renderer_begin_frame(Omk4Renderer *r,
                               float clear_r,
                               float clear_g,
                               float clear_b,
                               float clear_a) {
    if (!r) return;
    r->in_2d              = false;
    r->batch2d_vert_count = 0;

    r->gl.BindFramebuffer(OMK4_GL_FRAMEBUFFER, r->scene_fb.fbo);
    r->gl.Viewport(0, 0, r->scene_fb.width, r->scene_fb.height);
    r->gl.Disable(OMK4_GL_SCISSOR_TEST);
    r->gl.DepthMask(OMK4_GL_TRUE);
    r->gl.StencilMask(0xFFu);
    r->gl.ClearColor(clear_r, clear_g, clear_b, clear_a);
    r->gl.Clear(OMK4_GL_COLOR_BUFFER_BIT | OMK4_GL_DEPTH_BUFFER_BIT |
                OMK4_GL_STENCIL_BUFFER_BIT);
}

void omk4_renderer_set_camera(Omk4Renderer *r, const Omk4Camera3D *camera) {
    if (!r || !camera) return;
    r->camera = *camera;
    float aspect = omk4_renderer_get_aspect_ratio(r);
    omk4_camera_compute_matrices(&r->camera, aspect, r->view_mat, r->proj_mat);
    omk4_mat4_mul(r->view_proj_mat, r->proj_mat, r->view_mat);
}

void omk4_renderer_set_lighting(Omk4Renderer *r, const Omk4LightEnv *env) {
    if (!r || !env) return;
    r->light_env = *env;
    if (r->light_env.point_light_count < 0) {
        r->light_env.point_light_count = 0;
    }
    if (r->light_env.point_light_count > OMK4_RENDER_MAX_POINT_LIGHTS) {
        r->light_env.point_light_count = OMK4_RENDER_MAX_POINT_LIGHTS;
    }
}

static void bind_3d_state(Omk4Renderer *r, const Omk4DrawParams3D *p) {
    const Omk4GL *gl = &r->gl;
    gl->UseProgram(r->prog_3d);

    gl->UniformMatrix4fv(r->u3d_model, 1, OMK4_GL_FALSE, p->model);
    gl->UniformMatrix4fv(r->u3d_view_proj, 1, OMK4_GL_FALSE, r->view_proj_mat);
    gl->Uniform3f(r->u3d_cam_eye,
                  r->camera.eye[0], r->camera.eye[1], r->camera.eye[2]);

    float tr = (float)(p->tint_rgba & 0xFFu) / 255.0f;
    float tg = (float)((p->tint_rgba >> 8) & 0xFFu) / 255.0f;
    float tb = (float)((p->tint_rgba >> 16) & 0xFFu) / 255.0f;
    float ta = (float)((p->tint_rgba >> 24) & 0xFFu) / 255.0f;
    gl->Uniform4f(r->u3d_tint, tr, tg, tb, ta);
    gl->Uniform1f(r->u3d_alpha_cutoff, p->alpha_cutoff);
    gl->Uniform1i(r->u3d_lit, p->lit ? 1 : 0);

    const Omk4LightEnv *env = &r->light_env;
    gl->Uniform3f(r->u3d_ambient, env->ambient[0], env->ambient[1], env->ambient[2]);
    gl->Uniform3f(r->u3d_dir_dir, env->dir_dir[0], env->dir_dir[1], env->dir_dir[2]);
    gl->Uniform3f(r->u3d_dir_color,
                  env->dir_color[0], env->dir_color[1], env->dir_color[2]);
    gl->Uniform1f(r->u3d_dir_intensity, env->dir_intensity);

    gl->Uniform1i(r->u3d_fog_enabled, env->fog_enabled ? 1 : 0);
    gl->Uniform3f(r->u3d_fog_color,
                  env->fog_color[0], env->fog_color[1], env->fog_color[2]);
    gl->Uniform1f(r->u3d_fog_start, env->fog_start);
    gl->Uniform1f(r->u3d_fog_end, env->fog_end);

    gl->Uniform1i(r->u3d_point_count, env->point_light_count);
    if (env->point_light_count > 0) {
        float pos_rad[OMK4_RENDER_MAX_POINT_LIGHTS * 4];
        float col_int[OMK4_RENDER_MAX_POINT_LIGHTS * 4];
        for (int i = 0; i < env->point_light_count; ++i) {
            pos_rad[i * 4 + 0] = env->point_lights[i].pos[0];
            pos_rad[i * 4 + 1] = env->point_lights[i].pos[1];
            pos_rad[i * 4 + 2] = env->point_lights[i].pos[2];
            pos_rad[i * 4 + 3] = env->point_lights[i].radius;
            col_int[i * 4 + 0] = env->point_lights[i].color[0];
            col_int[i * 4 + 1] = env->point_lights[i].color[1];
            col_int[i * 4 + 2] = env->point_lights[i].color[2];
            col_int[i * 4 + 3] = env->point_lights[i].intensity;
        }
        gl->Uniform4fv(r->u3d_point_pos_rad, env->point_light_count, pos_rad);
        gl->Uniform4fv(r->u3d_point_col_int, env->point_light_count, col_int);
    }

    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, resolve_gl_tex(r, p->texture));
    gl->Uniform1i(r->u3d_tex, 0);

    if (p->depth_test) {
        gl->Enable(OMK4_GL_DEPTH_TEST);
        gl->DepthFunc(OMK4_GL_LEQUAL);
    } else {
        gl->Disable(OMK4_GL_DEPTH_TEST);
    }
    gl->DepthMask(p->depth_write ? OMK4_GL_TRUE : OMK4_GL_FALSE);

    if (p->double_sided) {
        gl->Disable(OMK4_GL_CULL_FACE);
    } else {
        gl->Enable(OMK4_GL_CULL_FACE);
        gl->CullFace(OMK4_GL_BACK);
        gl->FrontFace(OMK4_GL_CCW);
    }

    apply_blend_mode(gl, p->blend);
}

void omk4_renderer_draw_mesh_range(Omk4Renderer *r,
                                   Omk4MeshHandle mesh,
                                   uint32_t first_elem,
                                   uint32_t elem_count,
                                   const Omk4DrawParams3D *params) {
    MeshSlot *slot = resolve_mesh_slot(r, mesh);
    if (!slot) return;
    Omk4DrawParams3D p = params ? *params : omk4_draw_params_default();

    bind_3d_state(r, &p);
    r->gl.BindVertexArray(slot->vao);

    if (slot->index_count > 0) {
        if (first_elem >= slot->index_count) {
            r->gl.BindVertexArray(0);
            return;
        }
        uint32_t avail = slot->index_count - first_elem;
        uint32_t cnt   = (elem_count == 0 || elem_count > avail) ? avail : elem_count;
        r->gl.DrawElements(OMK4_GL_TRIANGLES,
                           (OMK4_GLsizei)cnt,
                           OMK4_GL_UNSIGNED_INT,
                           (const void *)(uintptr_t)(first_elem * sizeof(uint32_t)));
    } else {
        if (first_elem >= slot->vertex_count) {
            r->gl.BindVertexArray(0);
            return;
        }
        uint32_t avail = slot->vertex_count - first_elem;
        uint32_t cnt   = (elem_count == 0 || elem_count > avail) ? avail : elem_count;
        r->gl.DrawArrays(OMK4_GL_TRIANGLES, (OMK4_GLint)first_elem, (OMK4_GLsizei)cnt);
    }

    r->gl.BindVertexArray(0);
}

void omk4_renderer_draw_mesh(Omk4Renderer *r,
                             Omk4MeshHandle mesh,
                             const Omk4DrawParams3D *params) {
    omk4_renderer_draw_mesh_range(r, mesh, 0, 0, params);
}

void omk4_renderer_draw_geo_submesh(Omk4Renderer *r,
                                    Omk4MeshHandle mesh,
                                    const Omk4GeoSubmesh *sub,
                                    const Omk4TextureHandle *geo_textures,
                                    uint32_t geo_texture_count,
                                    const Omk4DrawParams3D *params) {
    if (!r || mesh == 0 || !sub || !sub->vertices || sub->triangle_count == 0) {
        return;
    }
    Omk4DrawParams3D p = params ? *params : omk4_draw_params_default();

    uint32_t tri = 0u;
    while (tri < sub->triangle_count) {
        uint16_t page  = sub->vertices[tri * 3u].tex_page;
        uint32_t start = tri;
        while (tri < sub->triangle_count &&
               sub->vertices[tri * 3u].tex_page == page) {
            tri++;
        }
        p.texture = (geo_textures && page < geo_texture_count)
                        ? geo_textures[page]
                        : 0u;
        omk4_renderer_draw_mesh_range(r,
                                      mesh,
                                      start * 3u,
                                      (tri - start) * 3u,
                                      &p);
    }
}

void omk4_renderer_draw_triangles_3d(Omk4Renderer *r,
                                     const Omk4Vertex3D *vertices,
                                     uint32_t vertex_count,
                                     const Omk4DrawParams3D *params) {
    if (!r || !vertices || vertex_count < 3u) return;
    Omk4DrawParams3D p = params ? *params : omk4_draw_params_default();

    if (vertex_count > r->stream3d_cap) {
        r->stream3d_cap = vertex_count;
        r->gl.BindBuffer(OMK4_GL_ARRAY_BUFFER, r->stream3d_vbo);
        r->gl.BufferData(OMK4_GL_ARRAY_BUFFER,
                         (OMK4_GLsizeiptr)((size_t)r->stream3d_cap * sizeof(Omk4Vertex3D)),
                         NULL,
                         OMK4_GL_STREAM_DRAW);
    }

    r->gl.BindBuffer(OMK4_GL_ARRAY_BUFFER, r->stream3d_vbo);
    r->gl.BufferSubData(OMK4_GL_ARRAY_BUFFER,
                        0,
                        (OMK4_GLsizeiptr)((size_t)vertex_count * sizeof(Omk4Vertex3D)),
                        vertices);

    bind_3d_state(r, &p);
    r->gl.BindVertexArray(r->stream3d_vao);
    r->gl.DrawArrays(OMK4_GL_TRIANGLES, 0, (OMK4_GLsizei)vertex_count);
    r->gl.BindVertexArray(0);
}

void omk4_renderer_draw_shadow_mesh(Omk4Renderer *r,
                                    Omk4MeshHandle mesh,
                                    const float model[16],
                                    float ground_y,
                                    const float light_dir[3],
                                    float shadow_alpha) {
    if (!r || !model) return;
    MeshSlot *slot = resolve_mesh_slot(r, mesh);
    if (!slot) return;

    float lx = light_dir ? light_dir[0] : r->light_env.dir_dir[0];
    float ly = light_dir ? light_dir[1] : r->light_env.dir_dir[1];
    float lz = light_dir ? light_dir[2] : r->light_env.dir_dir[2];
    if (ly < 0.35f) ly = 0.35f;

    float sx = -lx / ly;
    float sz = -lz / ly;
    float gy = ground_y + 0.015f;

    /* Column-major planar shadow projection onto y = ground_y + 0.015 */
    float proj[16];
    omk4_mat4_identity(proj);
    proj[4]  = sx;
    proj[5]  = 0.0f;
    proj[6]  = sz;
    proj[12] = -sx * ground_y;
    proj[13] = gy;
    proj[14] = -sz * ground_y;

    Omk4DrawParams3D p = omk4_draw_params_default();
    omk4_mat4_mul(p.model, proj, model);
    uint8_t a8 = (uint8_t)(shadow_alpha < 0.0f ? 0.0f
                           : (shadow_alpha > 1.0f ? 255.0f : shadow_alpha * 255.0f));
    p.texture      = 0;
    p.tint_rgba    = OMK4_RGBA(0, 0, 0, a8);
    p.blend        = OMK4_BLEND_ALPHA;
    p.lit          = false;
    p.depth_test   = true;
    p.depth_write  = false;
    p.double_sided = true;

    /* Use stencil guard so self-overlapping shadow triangles never double-darken */
    r->gl.Enable(OMK4_GL_STENCIL_TEST);
    r->gl.StencilFunc(OMK4_GL_NOTEQUAL, 1, 0xFFu);
    r->gl.StencilOp(OMK4_GL_KEEP, OMK4_GL_KEEP, OMK4_GL_REPLACE);
    r->gl.Enable(OMK4_GL_POLYGON_OFFSET_FILL);
    r->gl.PolygonOffset(-1.0f, -1.0f);

    omk4_renderer_draw_mesh(r, mesh, &p);

    r->gl.Disable(OMK4_GL_POLYGON_OFFSET_FILL);
    r->gl.Disable(OMK4_GL_STENCIL_TEST);
}

void omk4_renderer_draw_billboard(Omk4Renderer *r,
                                  const float world_pos[3],
                                  float width,
                                  float height,
                                  float rotation_rad,
                                  Omk4TextureHandle tex,
                                  uint32_t color_rgba,
                                  Omk4BlendMode blend) {
    if (!r || !world_pos) return;

    /* Camera right & up vectors directly from row 0 and row 1 of view_mat */
    float rx = r->view_mat[0], ry = r->view_mat[4], rz = r->view_mat[8];
    float ux = r->view_mat[1], uy = r->view_mat[5], uz = r->view_mat[9];

    float c = cosf(rotation_rad);
    float s = sinf(rotation_rad);
    float hw = width * 0.5f;
    float hh = height * 0.5f;

    float rrx = (rx * c + ux * s) * hw;
    float rry = (ry * c + uy * s) * hw;
    float rrz = (rz * c + uz * s) * hw;
    float uux = (-rx * s + ux * c) * hh;
    float uuy = (-ry * s + uy * c) * hh;
    float uuz = (-rz * s + uz * c) * hh;

    Omk4Vertex3D q[6];
    memset(q, 0, sizeof(q));
    float cx = world_pos[0], cy = world_pos[1], cz = world_pos[2];

    /* BL, BR, TR, BL, TR, TL */
    const float sx_t[6] = {-1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f};
    const float sy_t[6] = {-1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f};
    const float u_t[6]  = { 0.0f,  1.0f,  1.0f,  0.0f,  1.0f,  0.0f};
    const float v_t[6]  = { 1.0f,  1.0f,  0.0f,  1.0f,  0.0f,  0.0f};

    for (int i = 0; i < 6; ++i) {
        q[i].pos[0]    = cx + rrx * sx_t[i] + uux * sy_t[i];
        q[i].pos[1]    = cy + rry * sx_t[i] + uuy * sy_t[i];
        q[i].pos[2]    = cz + rrz * sx_t[i] + uuz * sy_t[i];
        q[i].normal[1] = 1.0f;
        q[i].uv[0]     = u_t[i];
        q[i].uv[1]     = v_t[i];
        q[i].color     = color_rgba;
    }

    Omk4DrawParams3D p = omk4_draw_params_default();
    p.texture      = tex;
    p.tint_rgba    = OMK4_RGBA(255, 255, 255, 255);
    p.blend        = blend;
    p.lit          = false;
    p.depth_test   = true;
    p.depth_write  = false;
    p.double_sided = true;

    omk4_renderer_draw_triangles_3d(r, q, 6u, &p);
}

/* ---------------------------------------------------------------------------
 * 2D HUD / Sprite / Font / Movie Rendering
 * --------------------------------------------------------------------------- */
static void flush_2d_batch(Omk4Renderer *r) {
    if (!r || r->batch2d_vert_count == 0) return;
    const Omk4GL *gl = &r->gl;

    gl->UseProgram(r->prog_2d);
    gl->UniformMatrix4fv(r->u2d_ortho, 1, OMK4_GL_FALSE, r->ortho_2d);
    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D,
                    r->batch2d_gl_tex ? r->batch2d_gl_tex : r->white_gl_tex);
    gl->Uniform1i(r->u2d_tex, 0);

    gl->Disable(OMK4_GL_DEPTH_TEST);
    gl->DepthMask(OMK4_GL_FALSE);
    gl->Disable(OMK4_GL_CULL_FACE);
    apply_blend_mode(gl, r->batch2d_blend);

    gl->BindVertexArray(r->batch2d_vao);
    gl->BindBuffer(OMK4_GL_ARRAY_BUFFER, r->batch2d_vbo);
    gl->BufferSubData(OMK4_GL_ARRAY_BUFFER,
                      0,
                      (OMK4_GLsizeiptr)((size_t)r->batch2d_vert_count * sizeof(Vertex2D)),
                      r->batch2d_verts);
    gl->DrawArrays(OMK4_GL_TRIANGLES, 0, (OMK4_GLsizei)r->batch2d_vert_count);
    gl->BindVertexArray(0);

    r->batch2d_vert_count = 0;
}

static void push_2d_quad(Omk4Renderer *r,
                         OMK4_GLuint gl_tex,
                         Omk4BlendMode blend,
                         float x0, float y0, float x1, float y1,
                         float u0, float v0, float u1, float v1,
                         uint32_t color) {
    if (!r->in_2d) return;
    if (r->batch2d_vert_count > 0 &&
        (r->batch2d_gl_tex != gl_tex || r->batch2d_blend != blend ||
         r->batch2d_vert_count + 6u > OMK4_BATCH_2D_QUADS * 6u)) {
        flush_2d_batch(r);
    }
    r->batch2d_gl_tex = gl_tex;
    r->batch2d_blend  = blend;

    Vertex2D *v = &r->batch2d_verts[r->batch2d_vert_count];
    v[0].x = x0; v[0].y = y0; v[0].u = u0; v[0].v = v0; v[0].color = color;
    v[1].x = x1; v[1].y = y0; v[1].u = u1; v[1].v = v0; v[1].color = color;
    v[2].x = x1; v[2].y = y1; v[2].u = u1; v[2].v = v1; v[2].color = color;
    v[3].x = x0; v[3].y = y0; v[3].u = u0; v[3].v = v0; v[3].color = color;
    v[4].x = x1; v[4].y = y1; v[4].u = u1; v[4].v = v1; v[4].color = color;
    v[5].x = x0; v[5].y = y1; v[5].u = u0; v[5].v = v1; v[5].color = color;
    r->batch2d_vert_count += 6u;
}

void omk4_renderer_begin_2d(Omk4Renderer *r,
                            float virtual_w,
                            float virtual_h,
                            bool preserve_4x3_center) {
    if (!r) return;
    if (virtual_w <= 0.0f) virtual_w = 640.0f;
    if (virtual_h <= 0.0f) virtual_h = 480.0f;

    float left   = 0.0f;
    float right  = virtual_w;
    float top    = 0.0f;
    float bottom = virtual_h;

    if (preserve_4x3_center && r->scene_fb.height > 0) {
        float fb_aspect   = (float)r->scene_fb.width / (float)r->scene_fb.height;
        float virt_aspect = virtual_w / virtual_h;
        if (fb_aspect > virt_aspect + 0.01f) {
            float eff_w = virtual_h * fb_aspect;
            float pad   = 0.5f * (eff_w - virtual_w);
            left  -= pad;
            right += pad;
        }
    }

    mat4_ortho(r->ortho_2d, left, right, bottom, top);
    r->in_2d              = true;
    r->batch2d_vert_count = 0;
    r->batch2d_gl_tex     = r->white_gl_tex;
    r->batch2d_blend      = OMK4_BLEND_ALPHA;
}

void omk4_renderer_draw_rect_2d(Omk4Renderer *r,
                                float x,
                                float y,
                                float w,
                                float h,
                                uint32_t color_rgba) {
    if (!r || !r->in_2d) return;
    push_2d_quad(r, r->white_gl_tex, OMK4_BLEND_ALPHA,
                 x, y, x + w, y + h,
                 0.0f, 0.0f, 1.0f, 1.0f, color_rgba);
}

void omk4_renderer_draw_sprite_2d(Omk4Renderer *r,
                                  Omk4TextureHandle tex,
                                  const Omk4Rect *src_uv,
                                  Omk4Rect dst_rect,
                                  uint32_t color_rgba,
                                  bool flip_x,
                                  bool flip_y,
                                  Omk4BlendMode blend) {
    if (!r || !r->in_2d) return;
    float u0 = src_uv ? src_uv->x : 0.0f;
    float v0 = src_uv ? src_uv->y : 0.0f;
    float u1 = src_uv ? (src_uv->x + src_uv->w) : 1.0f;
    float v1 = src_uv ? (src_uv->y + src_uv->h) : 1.0f;
    if (flip_x) { float t = u0; u0 = u1; u1 = t; }
    if (flip_y) { float t = v0; v0 = v1; v1 = t; }

    push_2d_quad(r, resolve_gl_tex(r, tex), blend,
                 dst_rect.x, dst_rect.y,
                 dst_rect.x + dst_rect.w, dst_rect.y + dst_rect.h,
                 u0, v0, u1, v1, color_rgba);
}

void omk4_renderer_draw_text_2d(Omk4Renderer *r,
                                float x,
                                float y,
                                float scale,
                                uint32_t color_rgba,
                                const char *text) {
    if (!r || !r->in_2d || !text || r->font_tex == 0) return;
    if (scale <= 0.0f) scale = 1.0f;

    OMK4_GLuint gl_tex = resolve_gl_tex(r, r->font_tex);
    float       cx     = x;
    float       cy     = y;
    float       gw     = 8.0f * scale;
    float       gh     = 8.0f * scale;
    float       adv    = 6.5f * scale;

    for (const char *p = text; *p != '\0'; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == '\n') {
            cx = x;
            cy += gh + 2.0f * scale;
            continue;
        }
        uint32_t idx;
        if (c == '|') {
            idx = 64u;
        } else if (c == '{') {
            idx = 65u;
        } else if (c == '}') {
            idx = 66u;
        } else if (c == '~') {
            idx = 67u;
        } else {
            if (c >= 'a' && c <= 'z') {
                c = (unsigned char)(c - 'a' + 'A');
            }
            if (c < 32u || c > 95u) {
                c = '?';
            }
            idx = (uint32_t)(c - 32u);
        }
        float    u0  = (float)((idx % 16u) * 8u) / 128.0f;
        float    v0  = (float)((idx / 16u) * 8u) / 40.0f;
        float    u1  = u0 + 8.0f / 128.0f;
        float    v1  = v0 + 8.0f / 40.0f;

        push_2d_quad(r, gl_tex, OMK4_BLEND_ALPHA,
                     cx, cy, cx + gw, cy + gh,
                     u0, v0, u1, v1, color_rgba);
        cx += adv;
    }
}

void omk4_renderer_end_2d(Omk4Renderer *r) {
    if (!r || !r->in_2d) return;
    flush_2d_batch(r);
    r->in_2d = false;
}

/* ---------------------------------------------------------------------------
 * Present Composite & Framebuffer Readback
 * --------------------------------------------------------------------------- */
static void compute_present_rect(const Omk4Renderer *r,
                                 int *out_x,
                                 int *out_y,
                                 int *out_w,
                                 int *out_h) {
    int ow = r->output_fb.width;
    int oh = r->output_fb.height;
    if (r->mode == OMK4_RENDER_ENHANCED) {
        *out_x = 0; *out_y = 0; *out_w = ow; *out_h = oh;
        return;
    }

    int sw = r->scene_fb.width;
    int sh = r->scene_fb.height;
    if (r->integer_scale && ow >= sw && oh >= sh) {
        int sx = ow / sw;
        int sy = oh / sh;
        int s  = sx < sy ? sx : sy;
        if (s < 1) s = 1;
        *out_w = sw * s;
        *out_h = sh * s;
        *out_x = (ow - *out_w) / 2;
        *out_y = (oh - *out_h) / 2;
        return;
    }

    float target_aspect = 4.0f / 3.0f;
    float out_aspect    = (float)ow / (float)(oh > 0 ? oh : 1);
    if (out_aspect > target_aspect) {
        *out_h = oh;
        *out_w = (int)floorf((float)oh * target_aspect + 0.5f);
        if (*out_w > ow) *out_w = ow;
        *out_x = (ow - *out_w) / 2;
        *out_y = 0;
    } else {
        *out_w = ow;
        *out_h = (int)floorf((float)ow / target_aspect + 0.5f);
        if (*out_h > oh) *out_h = oh;
        *out_x = 0;
        *out_y = (oh - *out_h) / 2;
    }
}

static void draw_present_pass(Omk4Renderer *r,
                              OMK4_GLuint target_fbo,
                              int target_w,
                              int target_h,
                              int vx,
                              int vy,
                              int vw,
                              int vh) {
    const Omk4GL *gl = &r->gl;
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, target_fbo);
    gl->Viewport(0, 0, target_w, target_h);
    gl->Disable(OMK4_GL_DEPTH_TEST);
    gl->Disable(OMK4_GL_BLEND);
    gl->Disable(OMK4_GL_CULL_FACE);
    gl->ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl->Clear(OMK4_GL_COLOR_BUFFER_BIT);

    gl->Viewport(vx, vy, vw, vh);
    gl->UseProgram(r->prog_present);
    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, r->scene_fb.color_tex);

    OMK4_GLint f = (r->mode == OMK4_RENDER_CLASSIC_SW) ? OMK4_GL_NEAREST : OMK4_GL_LINEAR;
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, f);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, f);

    gl->Uniform1i(r->upres_tex, 0);
    gl->Uniform1i(r->upres_scanlines, r->scanlines ? 1 : 0);
    gl->Uniform1f(r->upres_scan_strength, r->scanline_strength);
    gl->Uniform1f(r->upres_scene_h, (float)r->scene_fb.height);

    gl->BindVertexArray(r->present_vao);
    gl->DrawArrays(OMK4_GL_TRIANGLES, 0, 3);
    gl->BindVertexArray(0);
}

void omk4_renderer_end_frame(Omk4Renderer *r) {
    if (!r) return;
    if (r->in_2d) {
        omk4_renderer_end_2d(r);
    }

    int vx = 0, vy = 0, vw = 0, vh = 0;
    compute_present_rect(r, &vx, &vy, &vw, &vh);

    /* Composite into output_fb (authoritative capture target, immune to hidden
     * window occlusion in headless Xvfb) AND into default backbuffer 0. */
    draw_present_pass(r, r->output_fb.fbo, r->output_fb.width, r->output_fb.height,
                      vx, vy, vw, vh);
    draw_present_pass(r, 0, r->window_w, r->window_h, vx, vy, vw, vh);
}

bool omk4_renderer_capture_rgba(Omk4Renderer *r,
                                uint8_t **out_rgba,
                                uint32_t *out_width,
                                uint32_t *out_height) {
    if (!r || !out_rgba || !out_width || !out_height ||
        !r->output_fb.fbo || r->output_fb.width <= 0 || r->output_fb.height <= 0) {
        return false;
    }

    uint32_t w         = (uint32_t)r->output_fb.width;
    uint32_t h         = (uint32_t)r->output_fb.height;
    size_t   row_bytes = (size_t)w * 4u;
    uint8_t *raw       = (uint8_t *)malloc(row_bytes * h);
    uint8_t *flipped   = (uint8_t *)malloc(row_bytes * h);
    if (!raw || !flipped) {
        free(raw);
        free(flipped);
        return false;
    }

    r->gl.BindFramebuffer(OMK4_GL_FRAMEBUFFER, r->output_fb.fbo);
    r->gl.PixelStorei(OMK4_GL_PACK_ALIGNMENT, 1);
    r->gl.ReadPixels(0, 0, (OMK4_GLsizei)w, (OMK4_GLsizei)h,
                     OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, raw);
    r->gl.BindFramebuffer(OMK4_GL_FRAMEBUFFER, 0);

    for (uint32_t y = 0; y < h; ++y) {
        memcpy(flipped + (size_t)y * row_bytes,
               raw + (size_t)(h - 1u - y) * row_bytes,
               row_bytes);
    }
    free(raw);

    *out_rgba   = flipped;
    *out_width  = w;
    *out_height = h;
    return true;
}

bool omk4_renderer_save_screenshot_png(Omk4Renderer *r, const char *path) {
    if (!r || !path) return false;
    uint8_t *rgba = NULL;
    uint32_t w = 0, h = 0;
    if (!omk4_renderer_capture_rgba(r, &rgba, &w, &h)) {
        return false;
    }
    bool ok = omk4_png_write_rgba(path, rgba, w, h, w * 4u);
    free(rgba);
    return ok;
}

bool omk4_renderer_save_screenshot_ppm(Omk4Renderer *r, const char *path) {
    if (!r || !path) return false;
    uint8_t *rgba = NULL;
    uint32_t w = 0, h = 0;
    if (!omk4_renderer_capture_rgba(r, &rgba, &w, &h)) {
        return false;
    }
    bool ok = omk4_ppm_write_rgba(path, rgba, w, h, w * 4u);
    free(rgba);
    return ok;
}
