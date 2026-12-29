/* OpenMK4 OpenGL 3.3 Core Renderer implementation:
 * - 3D mesh/skeletal/stage pipeline with smooth normals, Blinn-Phong specular,
 *   Fresnel rim lighting, dynamic point lights, planar ground shadows, 3D billboards
 * - Modern GPU / NVIDIA RTX 5070 Ti pipeline: hardware MSAA (2x/4x/8x), SSAA
 *   internal render scale (100%..200%), hardware Anisotropic Filtering (up to 16x)
 *   with trilinear mipmaps, RGBA16F HDR multi-pass Bloom, FXAA 3.11 High Quality,
 *   Contrast Adaptive Sharpening (CAS), real-time GPU 1998 texture edge-sharpen,
 *   NVIDIA VRAM telemetry (GL_NVX_gpu_memory_info), and 1-frame GPU fence sync
 * - Bulletproof hash-based texture packs (--dump-textures <dir>, --texture-pack <dir>)
 *   with flexible filename matching (<hash>.png, <HASH>.PNG, <name>_<hash>.png, subdirs)
 * - Classic 4:3 (320x240 SW / 640x480 Glide + scanlines) & Enhanced 16:9 widescreen
 * - Offscreen FBO framebuffer readback / PNG screenshot capture */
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
#include <io.h>
#define omk4_mkdir_one(path) _mkdir(path)
#else
#include <dirent.h>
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
#define OMK4_MAX_PACK_ENTRIES  4096u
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
    bool            has_mipmaps;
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

typedef struct PackEntry {
    uint64_t hash;
    char     full_path[OMK4_MAX_PATH];
} PackEntry;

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
    bool        is_hdr;
} FramebufferTarget;

typedef struct MsaaTarget {
    OMK4_GLuint fbo;
    OMK4_GLuint color_rbo;
    OMK4_GLuint depth_stencil_rbo;
    int         width;
    int         height;
    int         samples;
    bool        is_hdr;
} MsaaTarget;

struct Omk4Renderer {
    Omk4GL      gl;
    Omk4GpuInfo gpu_info;

    Omk4RenderMode mode;
    int            window_w;
    int            window_h;
    bool           scanlines;
    float          scanline_strength;
    bool           integer_scale;

    /* Modern GPU / RTX 5070 Ti enhancement controls */
    int            msaa_samples;      /* Requested: 0, 2, 4, 8 */
    bool           fxaa;
    int            anisotropy;        /* 1, 2, 4, 8, 16 */
    int            render_scale_pct;  /* 50 .. 200 */
    bool           bloom;
    float          sharpen_strength;  /* 0.0 .. 1.0 */
    bool           enhanced_lighting;
    bool           texture_upscale;
    bool           low_latency_sync;

    char           dump_dir[OMK4_MAX_PATH];
    char           pack_dir[OMK4_MAX_PATH];

    FramebufferTarget scene_fb;
    MsaaTarget        scene_msaa_fb;
    FramebufferTarget bloom_fb[2];
    FramebufferTarget output_fb;
    bool              drew_3d_this_frame;
    bool              scene_hdr_active;

    /* The 1998 game's own picture */
    OMK4_GLuint screen_prog;
    OMK4_GLuint screen_vao;
    OMK4_GLuint screen_vbo;
    OMK4_GLuint screen_pages; /* one texture, four pages wide */
    OMK4_GLint  uscreen_scale;
    OMK4_GLint  uscreen_pages;
    OMK4_GLint  uscreen_like;
    uint32_t    screen_room; /* vertices */
    OMK4_GLuint piece_prog;
    struct {
        OMK4_GLint scale, turn, place, dark, lamp, lamp_color, color, lit, page, mode, smooth, oily;
    } upiece;
    bool        drew_screen_this_frame;

    /* Low-latency 1-frame GPU fence */
    OMK4_GLsync       frame_fence;

    /* 3D shader program & uniform locations */
    OMK4_GLuint prog_3d;
    OMK4_GLint  u3d_model;
    OMK4_GLint  u3d_view_proj;
    OMK4_GLint  u3d_cam_eye;
    OMK4_GLint  u3d_tex;
    OMK4_GLint  u3d_tex_size;
    OMK4_GLint  u3d_tex_upscale;
    OMK4_GLint  u3d_tint;
    OMK4_GLint  u3d_alpha_cutoff;
    OMK4_GLint  u3d_lit;
    OMK4_GLint  u3d_enhanced_lighting;
    OMK4_GLint  u3d_emissive_boost;
    OMK4_GLint  u3d_spec_power;
    OMK4_GLint  u3d_spec_scale;
    OMK4_GLint  u3d_rim_strength;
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

    /* Bloom shader programs & uniform locations */
    OMK4_GLuint prog_bloom_extract;
    OMK4_GLint  ubext_tex;
    OMK4_GLint  ubext_texel;
    OMK4_GLint  ubext_threshold;
    OMK4_GLint  ubext_knee;

    OMK4_GLuint prog_bloom_blur;
    OMK4_GLint  ubblur_tex;
    OMK4_GLint  ubblur_dir;

    /* Present / post-process shader program & uniforms */
    OMK4_GLuint prog_present;
    OMK4_GLint  upres_tex;
    OMK4_GLint  upres_bloom_tex;
    OMK4_GLint  upres_texel;
    OMK4_GLint  upres_fxaa;
    OMK4_GLint  upres_bloom_enabled;
    OMK4_GLint  upres_bloom_strength;
    OMK4_GLint  upres_sharpen;
    OMK4_GLint  upres_hdr_tonemap;
    OMK4_GLint  upres_vignette;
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

    /* Empty VAO for attribute-less fullscreen quads */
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
    uint32_t total_hash_textures_loaded;
    uint32_t override_count;

    /* Indexed texture-pack entries for flexible filename/case/subdir lookup */
    PackEntry *pack_entries;
    uint32_t   pack_entry_count;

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
    "out float vModelDet;\n"
    "void main() {\n"
    "    vec4 wp = uModel * vec4(aPos, 1.0);\n"
    "    vWorldPos = wp.xyz;\n"
    "    mat3 m3 = mat3(uModel);\n"
    "    vModelDet = dot(cross(m3[0], m3[1]), m3[2]);\n"
    "    vNormal = mat3(transpose(inverse(uModel))) * aNormal;\n"
    "    vUV = aUV;\n"
    "    vColor = aColor;\n"
    "    vViewDist = length(uCamEye - wp.xyz);\n"
    "    gl_Position = uViewProj * wp;\n"
    "}\n";

static const char *k_fs_3d_part1 =
    "#version 330 core\n"
    "in vec3 vWorldPos;\n"
    "in vec3 vNormal;\n"
    "in vec2 vUV;\n"
    "in vec4 vColor;\n"
    "in float vViewDist;\n"
    "in float vModelDet;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uTexSize;\n"
    "uniform int uTexUpscale;\n"
    "uniform vec3 uCamEye;\n"
    "uniform vec4 uTint;\n"
    "uniform float uAlphaCutoff;\n"
    "uniform int uLit;\n"
    "uniform int uEnhancedLighting;\n"
    "uniform float uEmissiveBoost;\n"
    "uniform float uSpecPower;\n"
    "uniform float uSpecScale;\n"
    "uniform float uRimStrength;\n"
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
    "vec4 sampleEnhancedTex(vec2 uv) {\n"
    "    vec4 c = texture(uTex, uv);\n"
    "    if (uTexUpscale == 0 || uTexSize.x < 16.0 || uTexSize.y < 16.0) return c;\n"
    "    vec2 d = 0.65 / uTexSize;\n"
    "    vec4 n = texture(uTex, uv + vec2(0.0, -d.y));\n"
    "    vec4 s = texture(uTex, uv + vec2(0.0,  d.y));\n"
    "    vec4 e = texture(uTex, uv + vec2( d.x, 0.0));\n"
    "    vec4 w = texture(uTex, uv + vec2(-d.x, 0.0));\n"
    "    float minA = min(c.a, min(min(n.a, s.a), min(e.a, w.a)));\n"
    "    if (minA < 0.85) return c;\n"
    "    vec3 avg = 0.25 * (n.rgb + s.rgb + e.rgb + w.rgb);\n"
    "    vec3 detail = c.rgb - avg;\n"
    "    float contrast = clamp(length(detail) * 3.0, 0.0, 1.0);\n"
    "    vec3 sharp = clamp(c.rgb + detail * (0.42 * (1.0 - 0.35 * contrast)), 0.0, 1.0);\n"
    "    return vec4(sharp, c.a);\n"
    "}\n";

static const char *k_fs_3d_part2 =
    "void main() {\n"
    "    vec4 texel = sampleEnhancedTex(vUV);\n"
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
    "        vec3 V = normalize(uCamEye - vWorldPos);\n"
    "        bool front = (vModelDet >= 0.0) ? gl_FrontFacing : !gl_FrontFacing;\n"
    "        if (!front && dot(N, V) < 0.0) N = -N;\n"
    "        vec3 L = normalize(uDirDir);\n"
    "        float ndl = max(dot(N, L), 0.0);\n"
    "        float wrap = max(dot(N, L) * 0.5 + 0.5, 0.0);\n"
    "        vec3 hemi = mix(uAmbient * 0.82, uAmbient * 1.15, clamp(N.y * 0.5 + 0.5, 0.0, 1.0));\n"
    "        vec3 light = (uEnhancedLighting != 0 ? hemi : uAmbient)\n"
    "                   + uDirColor * uDirIntensity * (ndl * 0.78 + wrap * 0.22);\n"
    "        vec3 specAcc = vec3(0.0);\n"
    "        if (uEnhancedLighting != 0 && ndl > 0.0) {\n"
    "            vec3 H = normalize(L + V);\n"
    "            float sp = pow(max(dot(N, H), 0.0), max(uSpecPower, 4.0));\n"
    "            specAcc += uDirColor * uDirIntensity * sp * uSpecScale;\n"
    "        }\n"
    "        for (int i = 0; i < 8; ++i) {\n"
    "            if (i >= uPointCount) break;\n"
    "            vec3 toL = uPointPosRad[i].xyz - vWorldPos;\n"
    "            float dist = length(toL);\n"
    "            float rad = max(uPointPosRad[i].w, 0.001);\n"
    "            if (dist < rad) {\n"
    "                float att = 1.0 - (dist / rad);\n"
    "                att *= att;\n"
    "                vec3 pL = toL / max(dist, 0.0001);\n"
    "                float pndl = max(dot(N, pL), 0.0) * 0.8 + 0.2;\n"
    "                vec3 pcol = uPointColInt[i].rgb * uPointColInt[i].w * att;\n"
    "                light += pcol * pndl;\n"
    "                if (uEnhancedLighting != 0) {\n"
    "                    vec3 pH = normalize(pL + V);\n"
    "                    float psp = pow(max(dot(N, pH), 0.0), max(uSpecPower, 4.0));\n"
    "                    specAcc += pcol * psp * (uSpecScale * 0.85);\n"
    "                }\n"
    "            }\n"
    "        }\n"
    "        col = col * light + specAcc;\n"
    "        if (uEnhancedLighting != 0 && uRimStrength > 0.001) {\n"
    "            float rim = pow(clamp(1.0 - max(dot(N, V), 0.0), 0.0, 1.0), 3.0);\n"
    "            vec3 rimCol = mix(vec3(0.70, 0.78, 0.98), uDirColor, 0.45);\n"
    "            col += rimCol * (rim * uRimStrength * max(0.35, uDirIntensity));\n"
    "        }\n"
    "    }\n"
    "    col *= uEmissiveBoost;\n"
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

static const char *k_fs_bloom_extract =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uSceneTex;\n"
    "uniform vec2 uTexelSize;\n"
    "uniform float uThreshold;\n"
    "uniform float uKnee;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec3 c0 = texture(uSceneTex, vUV + uTexelSize * vec2(-1.0, -1.0)).rgb;\n"
    "    vec3 c1 = texture(uSceneTex, vUV + uTexelSize * vec2( 1.0, -1.0)).rgb;\n"
    "    vec3 c2 = texture(uSceneTex, vUV + uTexelSize * vec2(-1.0,  1.0)).rgb;\n"
    "    vec3 c3 = texture(uSceneTex, vUV + uTexelSize * vec2( 1.0,  1.0)).rgb;\n"
    "    vec3 col = 0.25 * (c0 + c1 + c2 + c3);\n"
    "    float br = max(col.r, max(col.g, col.b));\n"
    "    float rq = clamp(br - uThreshold + uKnee, 0.0, 2.0 * uKnee);\n"
    "    rq = (rq * rq) / max(4.0 * uKnee, 0.0001);\n"
    "    float contrib = max(rq, br - uThreshold) / max(br, 0.0001);\n"
    "    FragColor = vec4(col * max(contrib, 0.0), 1.0);\n"
    "}\n";

static const char *k_fs_bloom_blur =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uSrcTex;\n"
    "uniform vec2 uDir;\n"
    "out vec4 FragColor;\n"
    "void main() {\n"
    "    vec3 sum = texture(uSrcTex, vUV).rgb * 0.227027;\n"
    "    sum += (texture(uSrcTex, vUV + uDir * 1.384615).rgb +\n"
    "            texture(uSrcTex, vUV - uDir * 1.384615).rgb) * 0.316216;\n"
    "    sum += (texture(uSrcTex, vUV + uDir * 3.230769).rgb +\n"
    "            texture(uSrcTex, vUV - uDir * 3.230769).rgb) * 0.070270;\n"
    "    FragColor = vec4(sum, 1.0);\n"
    "}\n";

/* Present / Post-Process Fragment Shader:
 * FXAA 3.11 High Quality -> Contrast Adaptive Sharpening (CAS) ->
 * HDR Bloom Composite -> Filmic Highlight Rolloff -> Vignette -> Scanlines */
static const char *k_fs_present_part1 =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uSceneTex;\n"
    "uniform sampler2D uBloomTex;\n"
    "uniform vec2 uTexelSize;\n"
    "uniform int uFxaa;\n"
    "uniform int uBloomEnabled;\n"
    "uniform float uBloomStrength;\n"
    "uniform float uSharpen;\n"
    "uniform int uHdrTonemap;\n"
    "uniform float uVignette;\n"
    "uniform int uScanlines;\n"
    "uniform float uScanStrength;\n"
    "uniform float uSceneHeight;\n"
    "out vec4 FragColor;\n"
    "float luma(vec3 rgb) {\n"
    "    return dot(rgb, vec3(0.299, 0.587, 0.114));\n"
    "}\n"
    "vec3 sampleFxaa(vec2 uv) {\n"
    "    vec3 rgbM  = texture(uSceneTex, uv).rgb;\n"
    "    if (uFxaa == 0) return rgbM;\n"
    "    vec2 t = uTexelSize;\n"
    "    vec3 rgbNW = texture(uSceneTex, uv + vec2(-t.x, -t.y)).rgb;\n"
    "    vec3 rgbNE = texture(uSceneTex, uv + vec2( t.x, -t.y)).rgb;\n"
    "    vec3 rgbSW = texture(uSceneTex, uv + vec2(-t.x,  t.y)).rgb;\n"
    "    vec3 rgbSE = texture(uSceneTex, uv + vec2( t.x,  t.y)).rgb;\n"
    "    float lM  = luma(rgbM);\n"
    "    float lNW = luma(rgbNW);\n"
    "    float lNE = luma(rgbNE);\n"
    "    float lSW = luma(rgbSW);\n"
    "    float lSE = luma(rgbSE);\n"
    "    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));\n"
    "    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));\n"
    "    float lRange = lMax - lMin;\n"
    "    if (lRange < max(0.0312, lMax * 0.125)) return rgbM;\n"
    "    vec2 dir;\n"
    "    dir.x = -((lNW + lNE) - (lSW + lSE));\n"
    "    dir.y =  ((lNW + lSW) - (lNE + lSE));\n"
    "    float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);\n"
    "    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);\n"
    "    dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * t;\n"
    "    vec3 rgbA = 0.5 * (texture(uSceneTex, uv + dir * (1.0 / 3.0 - 0.5)).rgb +\n"
    "                       texture(uSceneTex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);\n"
    "    vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uSceneTex, uv + dir * -0.5).rgb +\n"
    "                                     texture(uSceneTex, uv + dir *  0.5).rgb);\n"
    "    float lB = luma(rgbB);\n"
    "    return (lB < lMin || lB > lMax) ? rgbA : rgbB;\n"
    "}\n";

static const char *k_fs_present_part2 =
    "vec3 applyCas(vec2 uv, vec3 center) {\n"
    "    if (uSharpen <= 0.001) return center;\n"
    "    vec2 t = uTexelSize;\n"
    "    vec3 n = texture(uSceneTex, uv + vec2( 0.0, -t.y)).rgb;\n"
    "    vec3 s = texture(uSceneTex, uv + vec2( 0.0,  t.y)).rgb;\n"
    "    vec3 e = texture(uSceneTex, uv + vec2( t.x,  0.0)).rgb;\n"
    "    vec3 w = texture(uSceneTex, uv + vec2(-t.x,  0.0)).rgb;\n"
    "    vec3 mn = min(center, min(min(n, s), min(e, w)));\n"
    "    vec3 mx = max(center, max(max(n, s), max(e, w)));\n"
    "    vec3 amp = clamp(min(mn, 2.0 - mx) / max(mx, vec3(0.001)), 0.0, 1.0);\n"
    "    amp = sqrt(amp);\n"
    "    float peak = -1.0 / mix(8.0, 5.0, clamp(uSharpen, 0.0, 1.0));\n"
    "    vec3 wgt = amp * peak;\n"
    "    vec3 outC = (center + (n + s + e + w) * wgt) / (1.0 + 4.0 * wgt);\n"
    "    return mix(center, max(outC, vec3(0.0)), clamp(uSharpen, 0.0, 1.0));\n"
    "}\n"
    "vec3 filmicShoulder(vec3 x) {\n"
    "    vec3 lo = min(x, vec3(0.82));\n"
    "    vec3 hi = max(x - vec3(0.82), vec3(0.0));\n"
    "    return lo + 0.18 * (hi / (hi + vec3(0.24)));\n"
    "}\n"
    "void main() {\n"
    "    vec3 col = sampleFxaa(vUV);\n"
    "    col = applyCas(vUV, col);\n"
    "    if (uBloomEnabled != 0) {\n"
    "        col += texture(uBloomTex, vUV).rgb * uBloomStrength;\n"
    "    }\n"
    "    if (uHdrTonemap != 0) {\n"
    "        col = filmicShoulder(max(col, vec3(0.0)));\n"
    "    }\n"
    "    if (uVignette > 0.001) {\n"
    "        vec2 d = (vUV - vec2(0.5)) * vec2(1.25, 1.0);\n"
    "        float vig = 1.0 - smoothstep(0.58, 1.12, length(d)) * uVignette;\n"
    "        col *= vig;\n"
    "    }\n"
    "    if (uScanlines != 0) {\n"
    "        float wave = 0.5 + 0.5 * sin(vUV.y * uSceneHeight * 6.2831853);\n"
    "        float mask = mix(1.0 - uScanStrength, 1.0, wave);\n"
    "        col *= mask;\n"
    "    }\n"
    "    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);\n"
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

    float sx = fy * up[2] - fz * up[1];
    float sy = fz * up[0] - fx * up[2];
    float sz = fx * up[1] - fy * up[0];
    float sl = sqrtf(sx * sx + sy * sy + sz * sz);
    if (sl < 0.00001f) {
        sx = 1.0f; sy = 0.0f; sz = 0.0f;
    } else {
        sx /= sl; sy /= sl; sz /= sl;
    }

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
    if (c.proj_yy > 0.0f && c.proj_xx_4x3 > 0.0f) {
        out_proj[0] = c.proj_xx_4x3 * (4.0f / 3.0f) / aspect;
        out_proj[5] = c.proj_yy;
    }
}

/* ---------------------------------------------------------------------------
 * Directory, Texture Pack Indexer & GPU Capability Helpers
 * --------------------------------------------------------------------------- */
static void copy_str_lim(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p != '\0'; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            ++i;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool ends_with_ci(const char *s, const char *suffix) {
    if (!s || !suffix) return false;
    size_t sl = strlen(s);
    size_t tl = strlen(suffix);
    if (sl < tl) return false;
    const char *p = s + (sl - tl);
    for (size_t i = 0; i < tl; ++i) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i])) {
            return false;
        }
    }
    return true;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

/* Extract a 16-hex-digit FNV-1a texture hash from flexible filenames:
 * supports "<hash>.png", "<HASH>.PNG", "<name>_<hash>.png", "<hash>_<name>.png". */
static bool extract_hash_from_filename(const char *filename, uint64_t *out_hash) {
    if (!filename || !out_hash || !ends_with_ci(filename, ".png")) {
        return false;
    }
    size_t len = strlen(filename);
    if (len < 20u) { /* 16 hex + ".png" */
        return false;
    }
    size_t stem_len = len - 4u;
    for (size_t i = 0; i + 16u <= stem_len; ++i) {
        bool left_ok = (i == 0u || hex_val(filename[i - 1u]) < 0);
        bool right_ok = (i + 16u == stem_len || hex_val(filename[i + 16u]) < 0);
        if (!left_ok || !right_ok) continue;

        uint64_t v = 0u;
        bool all_hex = true;
        for (size_t k = 0; k < 16u; ++k) {
            int hv = hex_val(filename[i + k]);
            if (hv < 0) {
                all_hex = false;
                break;
            }
            v = (v << 4u) | (uint64_t)(unsigned)hv;
        }
        if (all_hex) {
            *out_hash = v;
            return true;
        }
    }
    return false;
}

static void add_pack_entry(Omk4Renderer *r, uint64_t hash, const char *full_path) {
    if (!r || !full_path || !full_path[0]) return;
    if (!r->pack_entries) {
        r->pack_entries = (PackEntry *)calloc(OMK4_MAX_PACK_ENTRIES, sizeof(PackEntry));
        if (!r->pack_entries) return;
    }
    for (uint32_t i = 0; i < r->pack_entry_count; ++i) {
        if (r->pack_entries[i].hash == hash) {
            copy_str_lim(r->pack_entries[i].full_path, OMK4_MAX_PATH, full_path);
            return;
        }
    }
    if (r->pack_entry_count < OMK4_MAX_PACK_ENTRIES) {
        PackEntry *e = &r->pack_entries[r->pack_entry_count++];
        e->hash = hash;
        copy_str_lim(e->full_path, OMK4_MAX_PATH, full_path);
    }
}

static void scan_pack_dir_recursive(Omk4Renderer *r, const char *dir, int depth) {
    if (!r || !dir || !dir[0] || depth > 2) return;

#if defined(_WIN32)
    char pattern[OMK4_MAX_PATH + 8];
    snprintf(pattern, sizeof(pattern), "%s/*", dir);
    struct _finddata_t fd;
    intptr_t h = _findfirst(pattern, &fd);
    if (h == -1) return;
    do {
        if (strcmp(fd.name, ".") == 0 || strcmp(fd.name, "..") == 0) continue;
        char full[OMK4_MAX_PATH];
        int wn = snprintf(full, sizeof(full), "%s/%s", dir, fd.name);
        if (wn <= 0 || (size_t)wn >= sizeof(full)) continue;
        if ((fd.attrib & _A_SUBDIR) != 0) {
            scan_pack_dir_recursive(r, full, depth + 1);
        } else {
            uint64_t hash = 0u;
            if (extract_hash_from_filename(fd.name, &hash)) {
                add_pack_entry(r, hash, full);
            }
        }
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
#else
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *ent = NULL;
    while ((ent = readdir(dp)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char full[OMK4_MAX_PATH];
        int wn = snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        if (wn <= 0 || (size_t)wn >= sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_pack_dir_recursive(r, full, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            uint64_t hash = 0u;
            if (extract_hash_from_filename(ent->d_name, &hash)) {
                add_pack_entry(r, hash, full);
            }
        }
    }
    closedir(dp);
#endif
}

static void reindex_texture_pack(Omk4Renderer *r) {
    if (!r) return;
    r->pack_entry_count = 0u;
    if (r->pack_dir[0] != '\0') {
        scan_pack_dir_recursive(r, r->pack_dir, 0);
    }
}

static const char *find_pack_file(const Omk4Renderer *r, uint64_t hash) {
    if (!r || !r->pack_entries) return NULL;
    for (uint32_t i = 0; i < r->pack_entry_count; ++i) {
        if (r->pack_entries[i].hash == hash) {
            return r->pack_entries[i].full_path;
        }
    }
    return NULL;
}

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
                continue;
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

static bool has_gl_extension(const Omk4GL *gl, const char *ext_name) {
    if (!gl || !gl->GetStringi || !ext_name) return false;
    OMK4_GLint n = 0;
    gl->GetIntegerv(OMK4_GL_NUM_EXTENSIONS, &n);
    for (OMK4_GLint i = 0; i < n; ++i) {
        const char *e = (const char *)gl->GetStringi(OMK4_GL_EXTENSIONS, (OMK4_GLuint)i);
        if (e && strcmp(e, ext_name) == 0) {
            return true;
        }
    }
    return false;
}

static void query_gpu_info(const Omk4GL *gl, Omk4GpuInfo *info) {
    memset(info, 0, sizeof(*info));
    const char *v = (const char *)gl->GetString(OMK4_GL_VENDOR);
    const char *rn = (const char *)gl->GetString(OMK4_GL_RENDERER);
    const char *ver = (const char *)gl->GetString(OMK4_GL_VERSION);
    copy_str_lim(info->vendor, sizeof(info->vendor), v ? v : "Unknown");
    copy_str_lim(info->renderer, sizeof(info->renderer), rn ? rn : "OpenGL 3.3 GPU");
    copy_str_lim(info->gl_version, sizeof(info->gl_version), ver ? ver : "3.3");

    info->is_nvidia = contains_ci(info->vendor, "nvidia") ||
                      contains_ci(info->renderer, "nvidia") ||
                      contains_ci(info->renderer, "geforce") ||
                      contains_ci(info->renderer, "rtx");

    OMK4_GLint max_s = 0;
    gl->GetIntegerv(OMK4_GL_MAX_SAMPLES, &max_s);
    if (max_s < 0) max_s = 0;
    if (max_s > 16) max_s = 16;
    info->max_msaa_samples = (int)max_s;

    OMK4_GLint max_tex = 2048;
    gl->GetIntegerv(OMK4_GL_MAX_TEXTURE_SIZE, &max_tex);
    info->max_texture_size = (max_tex >= 512) ? (int)max_tex : 2048;

    info->max_anisotropy = 1;
    if (has_gl_extension(gl, "GL_EXT_texture_filter_anisotropic") ||
        has_gl_extension(gl, "GL_ARB_texture_filter_anisotropic")) {
        OMK4_GLfloat max_af = 1.0f;
        gl->GetFloatv(OMK4_GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &max_af);
        if (max_af >= 2.0f) {
            info->has_anisotropy = true;
            info->max_anisotropy = (int)max_af;
            if (info->max_anisotropy > 16) info->max_anisotropy = 16;
        }
    }

    if (info->is_nvidia && has_gl_extension(gl, "GL_NVX_gpu_memory_info")) {
        OMK4_GLint total_kb = 0, avail_kb = 0;
        gl->GetIntegerv(OMK4_GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &total_kb);
        gl->GetIntegerv(OMK4_GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &avail_kb);
        if (total_kb > 0 && total_kb < (256 * 1024 * 1024)) {
            info->vram_total_mb = (uint32_t)(total_kb / 1024);
            if (avail_kb > 0 && avail_kb <= total_kb) {
                info->vram_avail_mb = (uint32_t)(avail_kb / 1024);
            }
        }
    }

    info->has_hdr_fbo = true;
    info->has_gpu_sync = (gl->FenceSync != NULL && gl->ClientWaitSync != NULL && gl->DeleteSync != NULL);
    /* Clear any benign driver probe error flags */
    while (gl->GetError() != OMK4_GL_NO_ERROR) {}
}

/* ---------------------------------------------------------------------------
 * GL Shader & Framebuffer Helpers
 * --------------------------------------------------------------------------- */
static OMK4_GLuint compile_shader_parts(const Omk4GL *gl,
                                        OMK4_GLenum type,
                                        const char *const *parts,
                                        OMK4_GLsizei part_count) {
    OMK4_GLuint sh = gl->CreateShader(type);
    if (!sh) return 0;
    gl->ShaderSource(sh, part_count, parts, NULL);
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

static OMK4_GLuint link_program_parts(const Omk4GL *gl,
                                      const char *vs_src,
                                      const char *const *fs_parts,
                                      OMK4_GLsizei fs_count) {
    OMK4_GLuint vs = compile_shader_parts(gl, OMK4_GL_VERTEX_SHADER, &vs_src, 1);
    if (!vs) return 0;
    OMK4_GLuint fs = compile_shader_parts(gl, OMK4_GL_FRAGMENT_SHADER, fs_parts, fs_count);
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

static OMK4_GLuint link_program(const Omk4GL *gl,
                                const char *vs_src,
                                const char *fs_src) {
    return link_program_parts(gl, vs_src, &fs_src, 1);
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
    fb->is_hdr = false;
}

static void destroy_msaa_fb(const Omk4GL *gl, MsaaTarget *fb) {
    if (!fb) return;
    if (fb->depth_stencil_rbo) {
        gl->DeleteRenderbuffers(1, &fb->depth_stencil_rbo);
        fb->depth_stencil_rbo = 0;
    }
    if (fb->color_rbo) {
        gl->DeleteRenderbuffers(1, &fb->color_rbo);
        fb->color_rbo = 0;
    }
    if (fb->fbo) {
        gl->DeleteFramebuffers(1, &fb->fbo);
        fb->fbo = 0;
    }
    fb->width   = 0;
    fb->height  = 0;
    fb->samples = 0;
    fb->is_hdr  = false;
}

static bool rebuild_fb_ex(const Omk4GL *gl,
                          FramebufferTarget *fb,
                          int w,
                          int h,
                          bool with_depth_stencil,
                          bool want_hdr) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (fb->fbo && fb->width == w && fb->height == h && fb->is_hdr == want_hdr) {
        return true;
    }
    destroy_fb(gl, fb);

    gl->GenFramebuffers(1, &fb->fbo);
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, fb->fbo);

    gl->GenTextures(1, &fb->color_tex);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, fb->color_tex);
    OMK4_GLint  ifmt = want_hdr ? (OMK4_GLint)OMK4_GL_RGBA16F : (OMK4_GLint)OMK4_GL_RGBA8;
    OMK4_GLenum ptyp = want_hdr ? OMK4_GL_HALF_FLOAT : OMK4_GL_UNSIGNED_BYTE;
    gl->TexImage2D(OMK4_GL_TEXTURE_2D, 0, ifmt, w, h, 0,
                   OMK4_GL_RGBA, ptyp, NULL);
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
        destroy_fb(gl, fb);
        return false;
    }

    fb->width  = w;
    fb->height = h;
    fb->is_hdr = want_hdr;
    return true;
}

static bool rebuild_msaa_fb(const Omk4GL *gl,
                            MsaaTarget *fb,
                            int w,
                            int h,
                            int samples,
                            bool want_hdr) {
    if (samples < 2) {
        destroy_msaa_fb(gl, fb);
        return true;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (fb->fbo && fb->width == w && fb->height == h &&
        fb->samples == samples && fb->is_hdr == want_hdr) {
        return true;
    }
    destroy_msaa_fb(gl, fb);

    gl->GenFramebuffers(1, &fb->fbo);
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, fb->fbo);

    OMK4_GLenum cfmt = want_hdr ? OMK4_GL_RGBA16F : OMK4_GL_RGBA8;
    gl->GenRenderbuffers(1, &fb->color_rbo);
    gl->BindRenderbuffer(OMK4_GL_RENDERBUFFER, fb->color_rbo);
    gl->RenderbufferStorageMultisample(OMK4_GL_RENDERBUFFER, samples, cfmt, w, h);
    gl->FramebufferRenderbuffer(OMK4_GL_FRAMEBUFFER, OMK4_GL_COLOR_ATTACHMENT0,
                                OMK4_GL_RENDERBUFFER, fb->color_rbo);

    gl->GenRenderbuffers(1, &fb->depth_stencil_rbo);
    gl->BindRenderbuffer(OMK4_GL_RENDERBUFFER, fb->depth_stencil_rbo);
    gl->RenderbufferStorageMultisample(OMK4_GL_RENDERBUFFER, samples,
                                       OMK4_GL_DEPTH24_STENCIL8, w, h);
    gl->FramebufferRenderbuffer(OMK4_GL_FRAMEBUFFER,
                                OMK4_GL_DEPTH_STENCIL_ATTACHMENT,
                                OMK4_GL_RENDERBUFFER,
                                fb->depth_stencil_rbo);

    OMK4_GLenum st = gl->CheckFramebufferStatus(OMK4_GL_FRAMEBUFFER);
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, 0);
    if (st != OMK4_GL_FRAMEBUFFER_COMPLETE) {
        destroy_msaa_fb(gl, fb);
        return false;
    }

    fb->width   = w;
    fb->height  = h;
    fb->samples = samples;
    fb->is_hdr  = want_hdr;
    return true;
}

static int effective_msaa_samples(const Omk4Renderer *r) {
    if (!r || r->mode != OMK4_RENDER_ENHANCED) return 0;
    int s = r->msaa_samples;
    if (s < 2) return 0;
    if (r->gpu_info.max_msaa_samples < 2) return 0;
    if (s > r->gpu_info.max_msaa_samples) s = r->gpu_info.max_msaa_samples;
    if (s >= 8) return 8;
    if (s >= 4) return 4;
    return 2;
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
        default: {
            int bw = r->window_w > 0 ? r->window_w : 1280;
            int bh = r->window_h > 0 ? r->window_h : 720;
            int pct = r->render_scale_pct;
            if (pct < 50) pct = 50;
            if (pct > 200) pct = 200;
            int sw = (bw * pct + 50) / 100;
            int sh = (bh * pct + 50) / 100;
            int max_dim = r->gpu_info.max_texture_size > 0 ? r->gpu_info.max_texture_size : 4096;
            if (max_dim > 7680) max_dim = 7680;
            if (sw > max_dim) {
                sh = (int)((int64_t)sh * max_dim / sw);
                sw = max_dim;
            }
            if (sh > max_dim) {
                sw = (int)((int64_t)sw * max_dim / sh);
                sh = max_dim;
            }
            if (sw < 160) sw = 160;
            if (sh < 120) sh = 120;
            *out_w = sw;
            *out_h = sh;
            break;
        }
    }
}

static bool rebuild_all_scene_targets(Omk4Renderer *r) {
    int iw = 0, ih = 0;
    compute_internal_dims(r, &iw, &ih);

    bool want_hdr = (r->mode == OMK4_RENDER_ENHANCED) && r->gpu_info.has_hdr_fbo &&
                    (r->bloom || r->enhanced_lighting);
    if (!rebuild_fb_ex(&r->gl, &r->scene_fb, iw, ih, true, want_hdr)) {
        if (want_hdr) {
            r->gpu_info.has_hdr_fbo = false;
            want_hdr = false;
            if (!rebuild_fb_ex(&r->gl, &r->scene_fb, iw, ih, true, false)) {
                return false;
            }
        } else {
            return false;
        }
    }
    r->scene_hdr_active = r->scene_fb.is_hdr;

    int msaa = effective_msaa_samples(r);
    if (msaa >= 2) {
        if (!rebuild_msaa_fb(&r->gl, &r->scene_msaa_fb, iw, ih, msaa, r->scene_hdr_active)) {
            /* Graceful fallback to single-sample if multisample FBO is unsupported. */
            destroy_msaa_fb(&r->gl, &r->scene_msaa_fb);
        }
    } else {
        destroy_msaa_fb(&r->gl, &r->scene_msaa_fb);
    }

    int bw = iw / 4;
    int bh = ih / 4;
    if (bw < 16) bw = 16;
    if (bh < 16) bh = 16;
    for (int i = 0; i < 2; ++i) {
        if (!rebuild_fb_ex(&r->gl, &r->bloom_fb[i], bw, bh, false, r->scene_hdr_active)) {
            (void)rebuild_fb_ex(&r->gl, &r->bloom_fb[i], bw, bh, false, false);
        }
    }
    return true;
}

static OMK4_GLint resolve_gl_filter(const Omk4Renderer *r, Omk4TexFilter filter) {
    if (filter == OMK4_TEX_FILTER_NEAREST) return OMK4_GL_NEAREST;
    if (filter == OMK4_TEX_FILTER_LINEAR) return OMK4_GL_LINEAR;
    return (r->mode == OMK4_RENDER_CLASSIC_SW) ? OMK4_GL_NEAREST : OMK4_GL_LINEAR;
}

static void apply_tex_sampling(Omk4Renderer *r, const TexSlot *slot) {
    if (!r || !slot || !slot->used || !slot->gl_id) return;
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, slot->gl_id);

    OMK4_GLint mag_f = resolve_gl_filter(r, slot->filter);
    OMK4_GLint min_f = mag_f;
    if (!slot->is_dynamic && slot->has_mipmaps && mag_f == OMK4_GL_LINEAR) {
        min_f = OMK4_GL_LINEAR_MIPMAP_LINEAR;
    }

    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, min_f);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, mag_f);

    if (r->gpu_info.has_anisotropy) {
        float af = 1.0f;
        if (!slot->is_dynamic && slot->has_mipmaps && mag_f == OMK4_GL_LINEAR) {
            int req = (r->mode == OMK4_RENDER_CLASSIC_SW) ? 1 : r->anisotropy;
            if (req < 1) req = 1;
            if (req > r->gpu_info.max_anisotropy) req = r->gpu_info.max_anisotropy;
            af = (float)req;
        }
        r->gl.TexParameterf(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAX_ANISOTROPY_EXT, af);
    }
}

static void refresh_all_texture_sampling(Omk4Renderer *r) {
    for (uint32_t i = 0; i < OMK4_MAX_TEXTURES; ++i) {
        if (r->textures[i].used) {
            apply_tex_sampling(r, &r->textures[i]);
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

    Omk4TextureHandle h =
        omk4_renderer_create_dynamic_texture(r, W, H, OMK4_TEX_FILTER_NEAREST);
    if (h != 0) {
        omk4_renderer_update_texture_rgba(r, h, rgba, W, H);
    }
    free(rgba);
    return h;
}

/* ---------------------------------------------------------------------------
 * Smooth Vertex Normal Utility (Eliminates Hard Polygon Facets on Fighters)
 * --------------------------------------------------------------------------- */
void omk4_renderer_smooth_mesh_normals(Omk4Vertex3D *vertices,
                                       uint32_t vertex_count,
                                       float crease_cos) {
    if (!vertices || vertex_count < 3u || vertex_count > 4096u) {
        return;
    }
    uint32_t tri_count = vertex_count / 3u;
    float *face_n = (float *)malloc((size_t)tri_count * 3u * sizeof(float));
    float *accum  = (float *)calloc((size_t)vertex_count * 3u, sizeof(float));
    if (!face_n || !accum) {
        free(face_n);
        free(accum);
        return;
    }

    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    for (uint32_t i = 0u; i < vertex_count; ++i) {
        cx += vertices[i].pos[0];
        cy += vertices[i].pos[1];
        cz += vertices[i].pos[2];
    }
    cx /= (float)vertex_count;
    cy /= (float)vertex_count;
    cz /= (float)vertex_count;

    for (uint32_t t = 0u; t < tri_count; ++t) {
        const float *p0 = vertices[t * 3u + 0u].pos;
        const float *p1 = vertices[t * 3u + 1u].pos;
        const float *p2 = vertices[t * 3u + 2u].pos;
        float e1[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
        float e2[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
        float nx = e1[1] * e2[2] - e1[2] * e2[1];
        float ny = e1[2] * e2[0] - e1[0] * e2[2];
        float nz = e1[0] * e2[1] - e1[1] * e2[0];
        float len = sqrtf(nx * nx + ny * ny + nz * nz);
        if (len > 1e-5f) {
            /* Align face orientation with average authored MK4 normal (or outward from centroid) */
            float ax = vertices[t * 3u + 0u].normal[0] + vertices[t * 3u + 1u].normal[0] + vertices[t * 3u + 2u].normal[0];
            float ay = vertices[t * 3u + 0u].normal[1] + vertices[t * 3u + 1u].normal[1] + vertices[t * 3u + 2u].normal[1];
            float az = vertices[t * 3u + 0u].normal[2] + vertices[t * 3u + 1u].normal[2] + vertices[t * 3u + 2u].normal[2];
            float alen = ax * ax + ay * ay + az * az;
            float ref_dot;
            if (alen > 1e-4f) {
                ref_dot = nx * ax + ny * ay + nz * az;
            } else {
                float mx = (p0[0] + p1[0] + p2[0]) * (1.0f / 3.0f) - cx;
                float my = (p0[1] + p1[1] + p2[1]) * (1.0f / 3.0f) - cy;
                float mz = (p0[2] + p1[2] + p2[2]) * (1.0f / 3.0f) - cz;
                ref_dot = nx * mx + ny * my + nz * mz;
            }
            if (ref_dot < 0.0f) {
                nx = -nx; ny = -ny; nz = -nz;
            }
            face_n[t * 3u + 0u] = nx / len;
            face_n[t * 3u + 1u] = ny / len;
            face_n[t * 3u + 2u] = nz / len;
        } else {
            face_n[t * 3u + 0u] = vertices[t * 3u].normal[0];
            face_n[t * 3u + 1u] = vertices[t * 3u].normal[1];
            face_n[t * 3u + 2u] = vertices[t * 3u].normal[2];
        }
    }

    for (uint32_t i = 0u; i < tri_count * 3u; ++i) {
        uint32_t ti = i / 3u;
        const float *pi = vertices[i].pos;
        const float *ni = &face_n[ti * 3u];
        float sx = ni[0], sy = ni[1], sz = ni[2];

        for (uint32_t j = 0u; j < tri_count * 3u; ++j) {
            if (i == j) continue;
            const float *pj = vertices[j].pos;
            float dx = fabsf(pi[0] - pj[0]);
            if (dx > 1.5f) continue;
            float dy = fabsf(pi[1] - pj[1]);
            if (dy > 1.5f) continue;
            float dz = fabsf(pi[2] - pj[2]);
            if (dz > 1.5f) continue;
            const float *nj = &face_n[(j / 3u) * 3u];
            float d = ni[0] * nj[0] + ni[1] * nj[1] + ni[2] * nj[2];
            if (d >= crease_cos) {
                sx += nj[0];
                sy += nj[1];
                sz += nj[2];
            }
        }
        float sl = sqrtf(sx * sx + sy * sy + sz * sz);
        if (sl > 1e-5f) {
            accum[i * 3u + 0u] = sx / sl;
            accum[i * 3u + 1u] = sy / sl;
            accum[i * 3u + 2u] = sz / sl;
        } else {
            accum[i * 3u + 0u] = ni[0];
            accum[i * 3u + 1u] = ni[1];
            accum[i * 3u + 2u] = ni[2];
        }
    }

    for (uint32_t i = 0u; i < tri_count * 3u; ++i) {
        vertices[i].normal[0] = accum[i * 3u + 0u];
        vertices[i].normal[1] = accum[i * 3u + 1u];
        vertices[i].normal[2] = accum[i * 3u + 2u];
    }

    free(face_n);
    free(accum);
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
    cfg.msaa_samples      = 4;
    cfg.fxaa              = true;
    cfg.anisotropy        = 16;
    cfg.render_scale_pct  = 100;
    cfg.bloom             = true;
    cfg.sharpen_strength  = 0.35f;
    cfg.enhanced_lighting = true;
    cfg.texture_upscale   = true;
    cfg.low_latency_sync  = true;
    cfg.dump_textures_dir = NULL;
    cfg.texture_pack_dir  = NULL;
    return cfg;
}

Omk4RendererConfig omk4_renderer_config_from_core(const Omk4Config *cfg) {
    Omk4RendererConfig r = omk4_renderer_default_config();
    if (!cfg) {
        return r;
    }
    r.window_width      = cfg->video.width > 0 ? (int)cfg->video.width : 1920;
    r.window_height     = cfg->video.height > 0 ? (int)cfg->video.height : 1080;
    r.scanlines         = cfg->video.scanlines;
    r.integer_scale     = cfg->video.integer_scale;
    r.msaa_samples      = (int)cfg->video.msaa_samples;
    r.fxaa              = cfg->video.fxaa;
    r.anisotropy        = cfg->video.anisotropy > 0 ? (int)cfg->video.anisotropy : 16;
    r.render_scale_pct  = cfg->video.render_scale_pct >= 50u ? (int)cfg->video.render_scale_pct : 100;
    r.bloom             = cfg->video.bloom;
    r.sharpen_strength  = (float)cfg->video.sharpen_pct / 100.0f;
    r.enhanced_lighting = cfg->video.enhanced_lighting;
    r.texture_upscale   = cfg->video.texture_upscale;
    r.low_latency_sync  = cfg->video.low_latency_sync;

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
    p.texture        = 0;
    p.tint_rgba      = OMK4_RGBA(255, 255, 255, 255);
    p.blend          = OMK4_BLEND_OPAQUE;
    p.alpha_cutoff   = 0.0f;
    p.lit            = true;
    p.depth_test     = true;
    p.depth_write    = true;
    p.double_sided   = true;
    p.emissive_boost = 1.0f;
    p.specular_power = 36.0f;
    p.specular_scale = 0.24f;
    p.rim_strength   = 0.20f;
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
    if (strcmp(arg, "--msaa") == 0 && *index + 1 < argc) {
        cfg->msaa_samples = atoi(argv[++(*index)]);
        return true;
    }
    if (strcmp(arg, "--no-fxaa") == 0) {
        cfg->fxaa = false;
        return true;
    }
    if (strcmp(arg, "--fxaa") == 0) {
        cfg->fxaa = true;
        return true;
    }
    if (strcmp(arg, "--anisotropy") == 0 && *index + 1 < argc) {
        cfg->anisotropy = atoi(argv[++(*index)]);
        return true;
    }
    if (strcmp(arg, "--render-scale") == 0 && *index + 1 < argc) {
        cfg->render_scale_pct = atoi(argv[++(*index)]);
        return true;
    }
    if (strcmp(arg, "--no-bloom") == 0) {
        cfg->bloom = false;
        return true;
    }
    if (strcmp(arg, "--bloom") == 0) {
        cfg->bloom = true;
        return true;
    }
    if (strcmp(arg, "--sharpen") == 0 && *index + 1 < argc) {
        cfg->sharpen_strength = (float)atoi(argv[++(*index)]) / 100.0f;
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
    query_gpu_info(&r->gl, &r->gpu_info);

    r->mode              = cfg.mode;
    r->window_w          = cfg.window_width;
    r->window_h          = cfg.window_height;
    r->scanlines         = cfg.scanlines;
    r->scanline_strength = cfg.scanline_strength > 0.0f ? cfg.scanline_strength : 0.22f;
    r->integer_scale     = cfg.integer_scale;
    r->msaa_samples      = cfg.msaa_samples;
    r->fxaa              = cfg.fxaa;
    r->anisotropy        = cfg.anisotropy > 0 ? cfg.anisotropy : 16;
    r->render_scale_pct  = cfg.render_scale_pct >= 50 ? cfg.render_scale_pct : 100;
    r->bloom             = cfg.bloom;
    r->sharpen_strength  = cfg.sharpen_strength;
    if (r->sharpen_strength < 0.0f) r->sharpen_strength = 0.0f;
    if (r->sharpen_strength > 1.0f) r->sharpen_strength = 1.0f;
    r->enhanced_lighting = cfg.enhanced_lighting;
    r->texture_upscale   = cfg.texture_upscale;
    r->low_latency_sync  = cfg.low_latency_sync;

    if (cfg.dump_textures_dir && cfg.dump_textures_dir[0] != '\0') {
        snprintf(r->dump_dir, sizeof(r->dump_dir), "%s", cfg.dump_textures_dir);
        ensure_dir_exists(r->dump_dir);
    }
    if (cfg.texture_pack_dir && cfg.texture_pack_dir[0] != '\0') {
        snprintf(r->pack_dir, sizeof(r->pack_dir), "%s", cfg.texture_pack_dir);
        reindex_texture_pack(r);
    }

    /* Compile shaders */
    const char *fs3d_parts[2]   = { k_fs_3d_part1, k_fs_3d_part2 };
    const char *fspres_parts[2] = { k_fs_present_part1, k_fs_present_part2 };
    r->prog_3d            = link_program_parts(&r->gl, k_vs_3d, fs3d_parts, 2);
    r->prog_2d            = link_program(&r->gl, k_vs_2d, k_fs_2d);
    r->prog_bloom_extract = link_program(&r->gl, k_vs_present, k_fs_bloom_extract);
    r->prog_bloom_blur    = link_program(&r->gl, k_vs_present, k_fs_bloom_blur);
    r->prog_present       = link_program_parts(&r->gl, k_vs_present, fspres_parts, 2);
    if (!r->prog_3d || !r->prog_2d || !r->prog_bloom_extract ||
        !r->prog_bloom_blur || !r->prog_present) {
        omk4_renderer_destroy(r);
        return NULL;
    }

    r->u3d_model             = r->gl.GetUniformLocation(r->prog_3d, "uModel");
    r->u3d_view_proj         = r->gl.GetUniformLocation(r->prog_3d, "uViewProj");
    r->u3d_cam_eye           = r->gl.GetUniformLocation(r->prog_3d, "uCamEye");
    r->u3d_tex               = r->gl.GetUniformLocation(r->prog_3d, "uTex");
    r->u3d_tex_size          = r->gl.GetUniformLocation(r->prog_3d, "uTexSize");
    r->u3d_tex_upscale       = r->gl.GetUniformLocation(r->prog_3d, "uTexUpscale");
    r->u3d_tint              = r->gl.GetUniformLocation(r->prog_3d, "uTint");
    r->u3d_alpha_cutoff      = r->gl.GetUniformLocation(r->prog_3d, "uAlphaCutoff");
    r->u3d_lit               = r->gl.GetUniformLocation(r->prog_3d, "uLit");
    r->u3d_enhanced_lighting = r->gl.GetUniformLocation(r->prog_3d, "uEnhancedLighting");
    r->u3d_emissive_boost    = r->gl.GetUniformLocation(r->prog_3d, "uEmissiveBoost");
    r->u3d_spec_power        = r->gl.GetUniformLocation(r->prog_3d, "uSpecPower");
    r->u3d_spec_scale        = r->gl.GetUniformLocation(r->prog_3d, "uSpecScale");
    r->u3d_rim_strength      = r->gl.GetUniformLocation(r->prog_3d, "uRimStrength");
    r->u3d_ambient           = r->gl.GetUniformLocation(r->prog_3d, "uAmbient");
    r->u3d_dir_dir           = r->gl.GetUniformLocation(r->prog_3d, "uDirDir");
    r->u3d_dir_color         = r->gl.GetUniformLocation(r->prog_3d, "uDirColor");
    r->u3d_dir_intensity     = r->gl.GetUniformLocation(r->prog_3d, "uDirIntensity");
    r->u3d_fog_enabled       = r->gl.GetUniformLocation(r->prog_3d, "uFogEnabled");
    r->u3d_fog_color         = r->gl.GetUniformLocation(r->prog_3d, "uFogColor");
    r->u3d_fog_start         = r->gl.GetUniformLocation(r->prog_3d, "uFogStart");
    r->u3d_fog_end           = r->gl.GetUniformLocation(r->prog_3d, "uFogEnd");
    r->u3d_point_count       = r->gl.GetUniformLocation(r->prog_3d, "uPointCount");
    r->u3d_point_pos_rad     = r->gl.GetUniformLocation(r->prog_3d, "uPointPosRad");
    r->u3d_point_col_int     = r->gl.GetUniformLocation(r->prog_3d, "uPointColInt");

    r->u2d_ortho = r->gl.GetUniformLocation(r->prog_2d, "uOrtho");
    r->u2d_tex   = r->gl.GetUniformLocation(r->prog_2d, "uTex");

    r->ubext_tex       = r->gl.GetUniformLocation(r->prog_bloom_extract, "uSceneTex");
    r->ubext_texel     = r->gl.GetUniformLocation(r->prog_bloom_extract, "uTexelSize");
    r->ubext_threshold = r->gl.GetUniformLocation(r->prog_bloom_extract, "uThreshold");
    r->ubext_knee      = r->gl.GetUniformLocation(r->prog_bloom_extract, "uKnee");

    r->ubblur_tex = r->gl.GetUniformLocation(r->prog_bloom_blur, "uSrcTex");
    r->ubblur_dir = r->gl.GetUniformLocation(r->prog_bloom_blur, "uDir");

    r->upres_tex            = r->gl.GetUniformLocation(r->prog_present, "uSceneTex");
    r->upres_bloom_tex      = r->gl.GetUniformLocation(r->prog_present, "uBloomTex");
    r->upres_texel          = r->gl.GetUniformLocation(r->prog_present, "uTexelSize");
    r->upres_fxaa           = r->gl.GetUniformLocation(r->prog_present, "uFxaa");
    r->upres_bloom_enabled  = r->gl.GetUniformLocation(r->prog_present, "uBloomEnabled");
    r->upres_bloom_strength = r->gl.GetUniformLocation(r->prog_present, "uBloomStrength");
    r->upres_sharpen        = r->gl.GetUniformLocation(r->prog_present, "uSharpen");
    r->upres_hdr_tonemap    = r->gl.GetUniformLocation(r->prog_present, "uHdrTonemap");
    r->upres_vignette       = r->gl.GetUniformLocation(r->prog_present, "uVignette");
    r->upres_scanlines      = r->gl.GetUniformLocation(r->prog_present, "uScanlines");
    r->upres_scan_strength  = r->gl.GetUniformLocation(r->prog_present, "uScanStrength");
    r->upres_scene_h        = r->gl.GetUniformLocation(r->prog_present, "uSceneHeight");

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

    /* Create internal scene, MSAA, bloom & output FBOs */
    if (!rebuild_all_scene_targets(r) ||
        !rebuild_fb_ex(&r->gl, &r->output_fb, r->window_w, r->window_h, false, false)) {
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

    if (r->frame_fence && r->gl.DeleteSync) {
        r->gl.DeleteSync(r->frame_fence);
        r->frame_fence = NULL;
    }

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

    destroy_msaa_fb(&r->gl, &r->scene_msaa_fb);
    destroy_fb(&r->gl, &r->scene_fb);
    destroy_fb(&r->gl, &r->bloom_fb[0]);
    destroy_fb(&r->gl, &r->bloom_fb[1]);
    destroy_fb(&r->gl, &r->output_fb);

    if (r->white_gl_tex) r->gl.DeleteTextures(1, &r->white_gl_tex);
    if (r->stream3d_vbo) r->gl.DeleteBuffers(1, &r->stream3d_vbo);
    if (r->stream3d_vao) r->gl.DeleteVertexArrays(1, &r->stream3d_vao);
    if (r->batch2d_vbo) r->gl.DeleteBuffers(1, &r->batch2d_vbo);
    if (r->batch2d_vao) r->gl.DeleteVertexArrays(1, &r->batch2d_vao);
    if (r->present_vao) r->gl.DeleteVertexArrays(1, &r->present_vao);

    if (r->screen_pages) r->gl.DeleteTextures(1, &r->screen_pages);
    if (r->screen_vbo) r->gl.DeleteBuffers(1, &r->screen_vbo);
    if (r->screen_vao) r->gl.DeleteVertexArrays(1, &r->screen_vao);
    if (r->screen_prog) r->gl.DeleteProgram(r->screen_prog);
    if (r->piece_prog) r->gl.DeleteProgram(r->piece_prog);
    if (r->prog_3d) r->gl.DeleteProgram(r->prog_3d);
    if (r->prog_2d) r->gl.DeleteProgram(r->prog_2d);
    if (r->prog_bloom_extract) r->gl.DeleteProgram(r->prog_bloom_extract);
    if (r->prog_bloom_blur) r->gl.DeleteProgram(r->prog_bloom_blur);
    if (r->prog_present) r->gl.DeleteProgram(r->prog_present);

    free(r->pack_entries);
    free(r->batch2d_verts);
    free(r);
}

/* ---------------------------------------------------------------------------
 * Mode, Resize, GPU Enhancements, and Texture Pack Configuration
 * --------------------------------------------------------------------------- */
void omk4_renderer_resize(Omk4Renderer *r, int window_width, int window_height) {
    if (!r || window_width <= 0 || window_height <= 0) {
        return;
    }
    r->window_w = window_width;
    r->window_h = window_height;
    (void)rebuild_fb_ex(&r->gl, &r->output_fb, r->window_w, r->window_h, false, false);
    (void)rebuild_all_scene_targets(r);
}

void omk4_renderer_set_mode(Omk4Renderer *r, Omk4RenderMode mode) {
    if (!r) return;
    r->mode = mode;
    (void)rebuild_all_scene_targets(r);
    refresh_all_texture_sampling(r);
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

void omk4_renderer_set_msaa(Omk4Renderer *r, int samples) {
    if (!r) return;
    if (samples >= 8) samples = 8;
    else if (samples >= 4) samples = 4;
    else if (samples >= 2) samples = 2;
    else samples = 0;
    if (r->msaa_samples != samples) {
        r->msaa_samples = samples;
        (void)rebuild_all_scene_targets(r);
    }
}

int omk4_renderer_get_msaa(const Omk4Renderer *r) {
    return r ? r->msaa_samples : 0;
}

void omk4_renderer_set_fxaa(Omk4Renderer *r, bool enabled) {
    if (r) r->fxaa = enabled;
}

bool omk4_renderer_get_fxaa(const Omk4Renderer *r) {
    return r ? r->fxaa : false;
}

void omk4_renderer_set_anisotropy(Omk4Renderer *r, int level) {
    if (!r) return;
    if (level >= 16) level = 16;
    else if (level >= 8) level = 8;
    else if (level >= 4) level = 4;
    else if (level >= 2) level = 2;
    else level = 1;
    r->anisotropy = level;
    refresh_all_texture_sampling(r);
}

int omk4_renderer_get_anisotropy(const Omk4Renderer *r) {
    return r ? r->anisotropy : 1;
}

void omk4_renderer_set_render_scale(Omk4Renderer *r, int scale_pct) {
    if (!r) return;
    if (scale_pct < 50) scale_pct = 50;
    if (scale_pct > 200) scale_pct = 200;
    if (r->render_scale_pct != scale_pct) {
        r->render_scale_pct = scale_pct;
        (void)rebuild_all_scene_targets(r);
    }
}

int omk4_renderer_get_render_scale(const Omk4Renderer *r) {
    return r ? r->render_scale_pct : 100;
}

void omk4_renderer_set_bloom(Omk4Renderer *r, bool enabled) {
    if (!r) return;
    if (r->bloom != enabled) {
        r->bloom = enabled;
        (void)rebuild_all_scene_targets(r);
    }
}

bool omk4_renderer_get_bloom(const Omk4Renderer *r) {
    return r ? r->bloom : false;
}

void omk4_renderer_set_sharpen(Omk4Renderer *r, float strength) {
    if (!r) return;
    if (strength < 0.0f) strength = 0.0f;
    if (strength > 1.0f) strength = 1.0f;
    r->sharpen_strength = strength;
}

float omk4_renderer_get_sharpen(const Omk4Renderer *r) {
    return r ? r->sharpen_strength : 0.0f;
}

void omk4_renderer_set_enhanced_lighting(Omk4Renderer *r, bool enabled) {
    if (!r) return;
    if (r->enhanced_lighting != enabled) {
        r->enhanced_lighting = enabled;
        (void)rebuild_all_scene_targets(r);
    }
}

bool omk4_renderer_get_enhanced_lighting(const Omk4Renderer *r) {
    return r ? r->enhanced_lighting : false;
}

void omk4_renderer_set_texture_upscale(Omk4Renderer *r, bool enabled) {
    if (r) r->texture_upscale = enabled;
}

bool omk4_renderer_get_texture_upscale(const Omk4Renderer *r) {
    return r ? r->texture_upscale : false;
}

void omk4_renderer_set_low_latency_sync(Omk4Renderer *r, bool enabled) {
    if (r) r->low_latency_sync = enabled;
}

bool omk4_renderer_get_low_latency_sync(const Omk4Renderer *r) {
    return r ? r->low_latency_sync : false;
}

void omk4_renderer_get_gpu_info(const Omk4Renderer *r, Omk4GpuInfo *out_info) {
    if (!out_info) return;
    if (!r) {
        memset(out_info, 0, sizeof(*out_info));
        return;
    }
    *out_info = r->gpu_info;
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
        reindex_texture_pack(r);
    } else {
        r->pack_dir[0] = '\0';
        r->pack_entry_count = 0u;
    }
}

/* ---------------------------------------------------------------------------
 * Texture Management (64-bit Hash Dump & Flexible HD Pack Override + Mipmaps/AF)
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
        /* 1. Try indexed pack entry (handles uppercase hex, prefixes/suffixes, subdirs) */
        const char *matched_path = find_pack_file(r, hash);
        char direct_path[OMK4_MAX_PATH + 32];
        if (!matched_path) {
            snprintf(direct_path, sizeof(direct_path), "%s/%s.png", r->pack_dir, hex);
            matched_path = direct_path;
        }
        uint32_t ow = 0, oh = 0;
        if (omk4_png_read_rgba(matched_path, &override_buf, &ow, &oh) &&
            override_buf && ow > 0 && oh > 0) {
            upload_pixels = override_buf;
            upload_w      = ow;
            upload_h      = oh;
            overridden    = true;
            r->override_count++;
        } else if (matched_path == direct_path) {
            /* Also try uppercase hex fallback if pack dir was populated after startup */
            char hex_up[17];
            for (int k = 0; k < 16; ++k) hex_up[k] = (char)toupper((unsigned char)hex[k]);
            hex_up[16] = '\0';
            snprintf(direct_path, sizeof(direct_path), "%s/%s.png", r->pack_dir, hex_up);
            if (omk4_png_read_rgba(direct_path, &override_buf, &ow, &oh) &&
                override_buf && ow > 0 && oh > 0) {
                upload_pixels = override_buf;
                upload_w      = ow;
                upload_h      = oh;
                overridden    = true;
                r->override_count++;
            }
        }
    }

    OMK4_GLuint gl_id = 0;
    r->gl.GenTextures(1, &gl_id);
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, gl_id);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 1);
    r->gl.TexImage2D(OMK4_GL_TEXTURE_2D, 0, OMK4_GL_RGBA8,
                     (OMK4_GLsizei)upload_w, (OMK4_GLsizei)upload_h, 0,
                     OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, upload_pixels);

    bool gen_mips = (upload_w >= 8u && upload_h >= 8u);
    if (gen_mips) {
        r->gl.GenerateMipmap(OMK4_GL_TEXTURE_2D);
    }

    OMK4_GLint wrap = wrap_repeat ? OMK4_GL_REPEAT : OMK4_GL_CLAMP_TO_EDGE;
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, wrap);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, wrap);

    free(override_buf);

    slot->gl_id            = gl_id;
    slot->filter           = filter;
    slot->wrap_repeat      = wrap_repeat;
    slot->is_dynamic       = false;
    slot->has_mipmaps      = gen_mips;
    slot->info.hash        = hash;
    slot->info.orig_width  = width;
    slot->info.orig_height = height;
    slot->info.width       = upload_w;
    slot->info.height      = upload_h;
    slot->info.overridden  = overridden;
    slot->info.dumped      = dumped;
    apply_tex_sampling(r, slot);

    r->total_hash_textures_loaded++;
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

    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, OMK4_GL_CLAMP_TO_EDGE);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, OMK4_GL_CLAMP_TO_EDGE);

    slot->gl_id            = gl_id;
    slot->filter           = filter;
    slot->wrap_repeat      = false;
    slot->is_dynamic       = true;
    slot->has_mipmaps      = false;
    slot->info.hash        = 0;
    slot->info.orig_width  = width;
    slot->info.orig_height = height;
    slot->info.width       = width;
    slot->info.height      = height;
    slot->info.overridden  = false;
    slot->info.dumped      = false;
    apply_tex_sampling(r, slot);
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

void omk4_renderer_get_pack_stats(const Omk4Renderer *r,
                                  uint32_t *out_total_loaded,
                                  uint32_t *out_overridden,
                                  uint32_t *out_pack_files_indexed) {
    if (out_total_loaded) *out_total_loaded = r ? r->total_hash_textures_loaded : 0u;
    if (out_overridden) *out_overridden = r ? r->override_count : 0u;
    if (out_pack_files_indexed) *out_pack_files_indexed = r ? r->pack_entry_count : 0u;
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
    if (sub->block_type == 1u) {
        omk4_renderer_smooth_mesh_normals(verts, sub->vertex_count, 0.45f);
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
static OMK4_GLuint active_scene_fbo(const Omk4Renderer *r) {
    return r->scene_msaa_fb.fbo ? r->scene_msaa_fb.fbo : r->scene_fb.fbo;
}

void omk4_renderer_begin_frame(Omk4Renderer *r,
                               float clear_r,
                               float clear_g,
                               float clear_b,
                               float clear_a) {
    if (!r) return;

    /* Low-latency 1-frame GPU fence: wait for previous frame to finish before
     * queueing new GPU work so RTX 5070 Ti / G-Sync never builds a multi-frame queue. */
    if (r->low_latency_sync && r->frame_fence && r->gl.ClientWaitSync && r->gl.DeleteSync) {
        (void)r->gl.ClientWaitSync(r->frame_fence,
                                   OMK4_GL_SYNC_FLUSH_COMMANDS_BIT,
                                   50000000ULL); /* 50 ms safety cap */
        r->gl.DeleteSync(r->frame_fence);
        r->frame_fence = NULL;
    }

    r->in_2d              = false;
    r->batch2d_vert_count = 0;
    r->drew_3d_this_frame = false;
    r->drew_screen_this_frame = false;

    r->gl.BindFramebuffer(OMK4_GL_FRAMEBUFFER, active_scene_fbo(r));
    r->gl.Viewport(0, 0, r->scene_fb.width, r->scene_fb.height);
    if (r->scene_msaa_fb.fbo) {
        r->gl.Enable(OMK4_GL_MULTISAMPLE);
    } else {
        r->gl.Disable(OMK4_GL_MULTISAMPLE);
    }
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
    r->drew_3d_this_frame = true;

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

    bool enh_lit = (r->mode == OMK4_RENDER_ENHANCED) && r->enhanced_lighting;
    gl->Uniform1i(r->u3d_enhanced_lighting, enh_lit ? 1 : 0);
    float em = (p->emissive_boost > 0.0f) ? p->emissive_boost : 1.0f;
    if (!r->scene_hdr_active && em > 1.25f) em = 1.25f;
    gl->Uniform1f(r->u3d_emissive_boost, em);
    gl->Uniform1f(r->u3d_spec_power, p->specular_power > 0.0f ? p->specular_power : 36.0f);
    gl->Uniform1f(r->u3d_spec_scale, p->specular_scale > 0.0f ? p->specular_scale : 0.24f);
    gl->Uniform1f(r->u3d_rim_strength, p->rim_strength >= 0.0f ? p->rim_strength : 0.20f);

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

    const TexSlot *ts = resolve_tex_slot_const(r, p->texture);
    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, ts ? ts->gl_id : r->white_gl_tex);
    gl->Uniform1i(r->u3d_tex, 0);

    float tw = ts ? (float)ts->info.width : 1.0f;
    float th = ts ? (float)ts->info.height : 1.0f;
    gl->Uniform2f(r->u3d_tex_size, tw, th);
    /* Enable real-time GPU micro-sharpen only on non-overridden 1998 textures <= 256px */
    bool do_up = (r->mode == OMK4_RENDER_ENHANCED) && r->texture_upscale &&
                 ts != NULL && !ts->info.overridden && !ts->is_dynamic &&
                 ts->info.width <= 256u && ts->info.height <= 256u;
    gl->Uniform1i(r->u3d_tex_upscale, do_up ? 1 : 0);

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

    if (r->scene_msaa_fb.fbo && p->alpha_cutoff > 0.0f && p->blend == OMK4_BLEND_OPAQUE) {
        gl->Enable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
    } else {
        gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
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
    float gy = ground_y + 0.018f;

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

    r->gl.Enable(OMK4_GL_STENCIL_TEST);
    r->gl.StencilFunc(OMK4_GL_NOTEQUAL, 1, 0xFFu);
    r->gl.StencilOp(OMK4_GL_KEEP, OMK4_GL_KEEP, OMK4_GL_REPLACE);
    r->gl.Enable(OMK4_GL_POLYGON_OFFSET_FILL);
    r->gl.PolygonOffset(-1.5f, -1.5f);

    omk4_renderer_draw_mesh(r, mesh, &p);

    r->gl.Disable(OMK4_GL_POLYGON_OFFSET_FILL);
    r->gl.Disable(OMK4_GL_STENCIL_TEST);
}

void omk4_renderer_draw_billboard_uv(Omk4Renderer *r,
                                     const float world_pos[3],
                                     float width,
                                     float height,
                                     float rotation_rad,
                                     Omk4TextureHandle tex,
                                     const Omk4Rect *src_uv,
                                     uint32_t color_rgba,
                                     Omk4BlendMode blend) {
    if (!r || !world_pos) return;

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

    float u0 = src_uv ? src_uv->x : 0.0f;
    float v0 = src_uv ? src_uv->y : 0.0f;
    float u1 = src_uv ? (src_uv->x + src_uv->w) : 1.0f;
    float v1 = src_uv ? (src_uv->y + src_uv->h) : 1.0f;

    Omk4Vertex3D q[6];
    memset(q, 0, sizeof(q));
    float cx = world_pos[0], cy = world_pos[1], cz = world_pos[2];

    const float sx_t[6] = {-1.0f,  1.0f,  1.0f, -1.0f,  1.0f, -1.0f};
    const float sy_t[6] = {-1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f};
    const float u_t[6]  = { u0, u1, u1, u0, u1, u0 };
    const float v_t[6]  = { v1, v1, v0, v1, v0, v0 };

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
    p.texture        = tex;
    p.tint_rgba      = OMK4_RGBA(255, 255, 255, 255);
    p.blend          = blend;
    p.lit            = false;
    p.depth_test     = true;
    p.depth_write    = false;
    p.double_sided   = true;
    p.emissive_boost = (blend == OMK4_BLEND_ADDITIVE) ? 1.55f : 1.0f;

    omk4_renderer_draw_triangles_3d(r, q, 6u, &p);
}

void omk4_renderer_draw_billboard(Omk4Renderer *r,
                                  const float world_pos[3],
                                  float width,
                                  float height,
                                  float rotation_rad,
                                  Omk4TextureHandle tex,
                                  uint32_t color_rgba,
                                  Omk4BlendMode blend) {
    omk4_renderer_draw_billboard_uv(r, world_pos, width, height, rotation_rad,
                                    tex, NULL, color_rgba, blend);
}

/* ---------------------------------------------------------------------------
 * 2D HUD / Sprite / Font / Movie Rendering
 * --------------------------------------------------------------------------- */
static void flush_2d_batch(Omk4Renderer *r) {
    if (!r || r->batch2d_vert_count == 0) return;
    const Omk4GL *gl = &r->gl;

    gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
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

void omk4_renderer_draw_quad_2d(Omk4Renderer *r,
                                float x0, float y0,
                                float x1, float y1,
                                float x2, float y2,
                                float x3, float y3,
                                uint32_t color_rgba) {
    if (!r || !r->in_2d) return;
    OMK4_GLuint gl_tex = r->white_gl_tex;
    Omk4BlendMode blend = OMK4_BLEND_ALPHA;
    if (r->batch2d_vert_count > 0 &&
        (r->batch2d_gl_tex != gl_tex || r->batch2d_blend != blend ||
         r->batch2d_vert_count + 6u > OMK4_BATCH_2D_QUADS * 6u)) {
        flush_2d_batch(r);
    }
    r->batch2d_gl_tex = gl_tex;
    r->batch2d_blend  = blend;

    Vertex2D *v = &r->batch2d_verts[r->batch2d_vert_count];
    v[0].x = x0; v[0].y = y0; v[0].u = 0.0f; v[0].v = 0.0f; v[0].color = color_rgba;
    v[1].x = x1; v[1].y = y1; v[1].u = 1.0f; v[1].v = 0.0f; v[1].color = color_rgba;
    v[2].x = x2; v[2].y = y2; v[2].u = 1.0f; v[2].v = 1.0f; v[2].color = color_rgba;
    v[3].x = x0; v[3].y = y0; v[3].u = 0.0f; v[3].v = 0.0f; v[3].color = color_rgba;
    v[4].x = x2; v[4].y = y2; v[4].u = 1.0f; v[4].v = 1.0f; v[4].color = color_rgba;
    v[5].x = x3; v[5].y = y3; v[5].u = 0.0f; v[5].v = 1.0f; v[5].color = color_rgba;
    r->batch2d_vert_count += 6u;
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
        /* Inset cell UVs cleanly inside each 5x7 glyph so MSAA subpixel samples
         * never bleed into the top row of the glyph directly below in the atlas. */
        float    u0  = ((float)((idx % 16u) * 8u) + 0.25f) / 128.0f;
        float    v0  = ((float)((idx / 16u) * 8u) + 0.15f) / 40.0f;
        float    u1  = ((float)((idx % 16u) * 8u) + 7.75f) / 128.0f;
        float    v1  = ((float)((idx / 16u) * 8u) + 7.15f) / 40.0f;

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
 * MSAA Resolve, HDR Bloom, FXAA/CAS Present Composite & Framebuffer Readback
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

static bool run_hdr_bloom_pass(Omk4Renderer *r) {
    if (r->mode != OMK4_RENDER_ENHANCED || !r->bloom || !r->drew_3d_this_frame ||
        !r->bloom_fb[0].fbo || !r->bloom_fb[1].fbo) {
        return false;
    }
    const Omk4GL *gl = &r->gl;
    int bw = r->bloom_fb[0].width;
    int bh = r->bloom_fb[0].height;

    gl->Disable(OMK4_GL_DEPTH_TEST);
    gl->Disable(OMK4_GL_BLEND);
    gl->Disable(OMK4_GL_CULL_FACE);
    gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);

    /* Pass 1: Bright-extract HDR highlights into quarter-res bloom_fb[0] */
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, r->bloom_fb[0].fbo);
    gl->Viewport(0, 0, bw, bh);
    gl->UseProgram(r->prog_bloom_extract);
    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, r->scene_fb.color_tex);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, OMK4_GL_LINEAR);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, OMK4_GL_LINEAR);
    gl->Uniform1i(r->ubext_tex, 0);
    gl->Uniform2f(r->ubext_texel,
                  1.0f / (float)r->scene_fb.width,
                  1.0f / (float)r->scene_fb.height);
    /* In RGBA16F HDR, UI stays <= 1.0 while additive flames/fireballs hit 1.5..3.0 */
    gl->Uniform1f(r->ubext_threshold, r->scene_hdr_active ? 1.04f : 0.88f);
    gl->Uniform1f(r->ubext_knee, 0.25f);
    gl->BindVertexArray(r->present_vao);
    gl->DrawArrays(OMK4_GL_TRIANGLES, 0, 3);

    /* Pass 2 & 3: 2x Separable 9-tap Gaussian blur H -> V */
    gl->UseProgram(r->prog_bloom_blur);
    gl->Uniform1i(r->ubblur_tex, 0);
    for (int iter = 0; iter < 2; ++iter) {
        /* Horizontal: bloom_fb[0] -> bloom_fb[1] */
        gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, r->bloom_fb[1].fbo);
        gl->BindTexture(OMK4_GL_TEXTURE_2D, r->bloom_fb[0].color_tex);
        gl->Uniform2f(r->ubblur_dir, 1.0f / (float)bw, 0.0f);
        gl->DrawArrays(OMK4_GL_TRIANGLES, 0, 3);

        /* Vertical: bloom_fb[1] -> bloom_fb[0] */
        gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, r->bloom_fb[0].fbo);
        gl->BindTexture(OMK4_GL_TEXTURE_2D, r->bloom_fb[1].color_tex);
        gl->Uniform2f(r->ubblur_dir, 0.0f, 1.0f / (float)bh);
        gl->DrawArrays(OMK4_GL_TRIANGLES, 0, 3);
    }

    gl->BindVertexArray(0);
    return true;
}

static void draw_present_pass(Omk4Renderer *r,
                              OMK4_GLuint target_fbo,
                              int target_w,
                              int target_h,
                              int vx,
                              int vy,
                              int vw,
                              int vh,
                              bool bloom_ready) {
    const Omk4GL *gl = &r->gl;
    gl->BindFramebuffer(OMK4_GL_FRAMEBUFFER, target_fbo);
    gl->Viewport(0, 0, target_w, target_h);
    gl->Disable(OMK4_GL_DEPTH_TEST);
    gl->Disable(OMK4_GL_BLEND);
    gl->Disable(OMK4_GL_CULL_FACE);
    gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
    gl->ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl->Clear(OMK4_GL_COLOR_BUFFER_BIT);

    gl->Viewport(vx, vy, vw, vh);
    gl->UseProgram(r->prog_present);

    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, r->scene_fb.color_tex);
    OMK4_GLint f = (r->mode == OMK4_RENDER_CLASSIC_SW) ? OMK4_GL_NEAREST : OMK4_GL_LINEAR;
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, f);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, f);

    gl->ActiveTexture(OMK4_GL_TEXTURE1);
    gl->BindTexture(OMK4_GL_TEXTURE_2D,
                    bloom_ready ? r->bloom_fb[0].color_tex : r->white_gl_tex);

    bool is_enh = (r->mode == OMK4_RENDER_ENHANCED);
    gl->Uniform1i(r->upres_tex, 0);
    gl->Uniform1i(r->upres_bloom_tex, 1);
    gl->Uniform2f(r->upres_texel,
                  1.0f / (float)(r->scene_fb.width > 0 ? r->scene_fb.width : 1),
                  1.0f / (float)(r->scene_fb.height > 0 ? r->scene_fb.height : 1));
    gl->Uniform1i(r->upres_fxaa, (is_enh && r->fxaa) ? 1 : 0);
    gl->Uniform1i(r->upres_bloom_enabled, bloom_ready ? 1 : 0);
    gl->Uniform1f(r->upres_bloom_strength, r->scene_hdr_active ? 0.52f : 0.24f);
    gl->Uniform1f(r->upres_sharpen, is_enh ? r->sharpen_strength : 0.0f);
    gl->Uniform1i(r->upres_hdr_tonemap,
                  (is_enh && r->scene_hdr_active && !r->drew_screen_this_frame) ? 1 : 0);
    gl->Uniform1f(r->upres_vignette, (is_enh && r->enhanced_lighting && r->drew_3d_this_frame) ? 0.16f : 0.0f);
    gl->Uniform1i(r->upres_scanlines, r->scanlines ? 1 : 0);
    gl->Uniform1f(r->upres_scan_strength, r->scanline_strength);
    gl->Uniform1f(r->upres_scene_h, (float)r->scene_fb.height);

    gl->BindVertexArray(r->present_vao);
    gl->DrawArrays(OMK4_GL_TRIANGLES, 0, 3);
    gl->BindVertexArray(0);
    gl->ActiveTexture(OMK4_GL_TEXTURE0);
}

/* ---------------------------------------------------------------------------
 * The 1998 game's own picture
 * --------------------------------------------------------------------------- */
/* What is `away` from the camera hides what is farther. Nothing nearer than a 32nd of the game's units is drawn. */
#define SCREEN_NEAR "const float closest = 8.0;\n"
static const char *k_vs_screen =
    "#version 330 core\n"
    "layout(location = 0) in vec3 aPlace;\n"
    "layout(location = 1) in vec3 aTexel;\n"
    "layout(location = 2) in vec4 aColor;\n"
    "layout(location = 3) in vec4 aKind;\n"
    "uniform vec2 uScale;\n"
    "out vec2 vTexel;\n"
    "out vec3 vColor;\n"
    "flat out vec2 vKind;\n"
    SCREEN_NEAR
    "void main() {\n"
    "    vTexel = aTexel.xy;\n"
    "    vColor = aColor.rgb * (aColor.a * 255.0 / 128.0);\n"
    "    vKind = aKind.xy;\n"
    "    vec2 at = vec2(aPlace.x - 320.0, 240.0 - aPlace.y) * uScale;\n"
    "    float behind = aTexel.z < 0.0 ? 1.0 : 1.0 - 2.0 * closest / max(aTexel.z, closest);\n"
    "    gl_Position = vec4(at * aPlace.z, behind * aPlace.z, aPlace.z);\n"
    "}\n";

/* A picture of blood, but it is oil: black, and what is bright in the picture gleams a little. */
#define OIL \
    "vec3 oil(vec3 blood) {\n" \
    "    float bright = smoothstep(0.25, 1.0, max(blood.r, max(blood.g, blood.b)));\n" \
    "    return vec3(0.010, 0.010, 0.013) + vec3(0.120, 0.125, 0.145) * bright;\n" \
    "}\n"
/* All ways to mix use the same blending: what is there keeps 1 - alpha, and the colour is added. uLike is the renderer's mode:
 * 0 as the original's software renderer, 1 as with 3dfx, where what is transparent still darkens the edge, and 2 with clean edges. */
static const char *k_fs_screen =
    "#version 330 core\n"
    "in vec2 vTexel;\n"
    "in vec3 vColor;\n"
    "flat in vec2 vKind;\n"
    "uniform sampler2D uPages;\n"
    "uniform int uLike;\n"
    "out vec4 FragColor;\n"
    "vec4 texel(vec2 at) {\n"
    "    ivec2 on = ivec2(at) & 255;\n"
    "    int page = int(vKind.x + 0.5);\n"
    "    return texelFetch(uPages, on + 256 * ivec2(page & 3, page >> 2), 0);\n"
    "}\n"
    OIL
    "void main() {\n"
    "    vec4 color;\n"
    "    if (uLike == 0) {\n"
    "        color = texel(floor(vTexel));\n"
    "    } else {\n"
    "        vec2 at = floor(vTexel - 0.5);\n"
    "        vec2 part = vTexel - 0.5 - at;\n"
    "        color = mix(mix(texel(at), texel(at + vec2(1.0, 0.0)), part.x),\n"
    "                    mix(texel(at + vec2(0.0, 1.0)), texel(at + vec2(1.0, 1.0)), part.x), part.y);\n"
    "        if (uLike == 1 && color.a > 0.0) color.a = 1.0;\n"
    "    }\n"
    "    if (color.a < 0.004) discard;\n"
    "    int mixing = int(vKind.y + 0.5);\n"
    "    if (mixing >= 4) {\n"
    "        color.rgb = oil(color.rgb) * color.a;\n"
    "        mixing -= 4;\n"
    "    }\n"
    "    color.rgb *= vColor;\n"
    "    if (mixing == 3) {\n"
    "        color *= 0.5;\n"
    "    } else if (mixing == 2 && uLike == 0) {\n"
    "        if (((int(gl_FragCoord.x) + int(gl_FragCoord.y)) & 1) != 0) discard;\n"
    "    } else if (mixing != 0) {\n"
    "        color.a = 0.0;\n"
    "    }\n"
    "    FragColor = color;\n"
    "}\n";

/* The camera's lens is that of the 1998 game. */
static const char *k_vs_piece =
    "#version 330 core\n"
    "layout(location = 0) in vec3 aNormal;\n"
    "layout(location = 1) in vec3 aPlace;\n"
    "layout(location = 2) in vec2 aTexel;\n"
    "uniform vec2 uScale;\n"
    "uniform vec3 uTurn[3];\n"
    "uniform vec3 uPlace;\n"
    "uniform vec3 uDark;\n"
    "uniform vec3 uLamp[2];\n"
    "uniform vec3 uLampColor[2];\n"
    "uniform vec3 uColor;\n"
    "uniform int uLit;\n"
    "out vec2 vTexel;\n"
    "out vec3 vColor;\n"
    SCREEN_NEAR
    "vec3 turned(vec3 v) { return vec3(dot(uTurn[0], v), dot(uTurn[1], v), dot(uTurn[2], v)); }\n"
    "void main() {\n"
    "    vTexel = aTexel;\n"
    "    vec3 light = vec3(1.0);\n"
    "    if (uLit != 0) {\n"
    "        vec3 n = normalize(turned(aNormal) + vec3(0.0, 0.0, 1e-6));\n"
    "        light = uDark + uLampColor[0] * max(dot(uLamp[0], n), 0.0) + uLampColor[1] * max(dot(uLamp[1], n), 0.0);\n"
    "    }\n"
    "    vColor = min(light, vec3(1.0)) * uColor;\n"
    "    vec3 at = turned(aPlace) + uPlace;\n"
    "    gl_Position = vec4(at.x * 819.2 * uScale.x, -at.y * 960.0 * uScale.y, at.z - 2.0 * closest, at.z);\n"
    "}\n";
static const char *k_fs_piece =
    "#version 330 core\n"
    "in vec2 vTexel;\n"
    "in vec3 vColor;\n"
    "uniform sampler2D uPage;\n"
    "uniform int uMode;\n"
    "uniform int uSmooth;\n" /* the edge of what is cut out goes over several samples of a pixel */
    "uniform int uOily;\n"
    "out vec4 FragColor;\n"
    OIL
    "void main() {\n"
    "    vec4 color = texture(uPage, vTexel);\n"
    "    if (uOily != 0) color.rgb = oil(color.rgb);\n"
    "    if (uMode == 2) {\n"
    "        FragColor = vec4(color.rgb * vColor * color.a, 0.0);\n"
    "        return;\n"
    "    }\n"
    "    if (uMode == 5) {\n"
    "        FragColor = vec4(0.0, 0.0, 0.0, color.r * color.a * vColor.r);\n"
    "        return;\n"
    "    }\n"
    "    if (uMode >= 3) {\n"
    "        float there = uMode == 3 ? color.a : 1.0;\n"
    "        FragColor = vec4(color.rgb * vColor * there, there);\n"
    "        return;\n"
    "    }\n"
    "    float there = 1.0;\n"
    "    if (uMode == 1) {\n"
    "        if (uSmooth != 0) there = clamp((color.a - 0.5) / max(fwidth(color.a), 0.001) + 0.5, 0.0, 1.0);\n"
    "        else there = color.a < 0.5 ? 0.0 : 1.0;\n"
    "        if (there <= 0.0) discard;\n"
    "    }\n"
    "    FragColor = vec4(color.rgb * vColor, there);\n"
    "}\n";

enum { SCREEN_PAGES_ACROSS = 4 };

static bool screen_ready(Omk4Renderer *r) {
    if (r->screen_prog) return true;
    const Omk4GL *gl = &r->gl;
    r->screen_prog = link_program(gl, k_vs_screen, k_fs_screen);
    if (!r->screen_prog) return false;
    r->uscreen_scale   = gl->GetUniformLocation(r->screen_prog, "uScale");
    r->uscreen_pages   = gl->GetUniformLocation(r->screen_prog, "uPages");
    r->uscreen_like    = gl->GetUniformLocation(r->screen_prog, "uLike");

    gl->GenTextures(1, &r->screen_pages);
    gl->BindTexture(OMK4_GL_TEXTURE_2D, r->screen_pages);
    gl->TexImage2D(OMK4_GL_TEXTURE_2D, 0, (OMK4_GLint)OMK4_GL_RGBA8,
                   SCREEN_PAGES_ACROSS * OMK4_SCREEN_PAGE_SIDE,
                   OMK4_SCREEN_PAGES / SCREEN_PAGES_ACROSS * OMK4_SCREEN_PAGE_SIDE,
                   0, OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, NULL);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER, OMK4_GL_NEAREST);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, OMK4_GL_NEAREST);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, OMK4_GL_CLAMP_TO_EDGE);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, OMK4_GL_CLAMP_TO_EDGE);

    gl->GenVertexArrays(1, &r->screen_vao);
    gl->GenBuffers(1, &r->screen_vbo);
    gl->BindVertexArray(r->screen_vao);
    gl->BindBuffer(OMK4_GL_ARRAY_BUFFER, r->screen_vbo);
    OMK4_GLsizei stride = (OMK4_GLsizei)sizeof(Omk4ScreenVertex);
    static const struct { OMK4_GLint count; OMK4_GLenum type; OMK4_GLboolean normalized; size_t at; } parts[4] = {
        {3, OMK4_GL_FLOAT, OMK4_GL_FALSE, offsetof(Omk4ScreenVertex, x)},
        {3, OMK4_GL_FLOAT, OMK4_GL_FALSE, offsetof(Omk4ScreenVertex, u)},
        {4, OMK4_GL_UNSIGNED_BYTE, OMK4_GL_TRUE, offsetof(Omk4ScreenVertex, color)},
        {4, OMK4_GL_UNSIGNED_BYTE, OMK4_GL_FALSE, offsetof(Omk4ScreenVertex, page)}};
    for (OMK4_GLuint i = 0; i < 4; ++i) {
        gl->EnableVertexAttribArray(i);
        gl->VertexAttribPointer(i, parts[i].count, parts[i].type, parts[i].normalized, stride, (const void *)parts[i].at);
    }
    gl->BindVertexArray(0);
    return true;
}

void omk4_renderer_screen_page(Omk4Renderer *r, int page, const uint16_t *texels) {
    if (!r || !texels || page < 0 || page >= OMK4_SCREEN_PAGES || !screen_ready(r)) return;
    static uint8_t rgba[OMK4_SCREEN_PAGE_SIDE * OMK4_SCREEN_PAGE_SIDE * 4];
    for (size_t i = 0; i < OMK4_SCREEN_PAGE_SIDE * OMK4_SCREEN_PAGE_SIDE; ++i) {
        uint32_t texel = texels[i];
        for (int channel = 0; channel < 3; ++channel) {
            uint32_t five = texel >> (10 - 5 * channel) & 31u;
            rgba[4 * i + (size_t)channel] = (uint8_t)(five << 3 | five >> 2);
        }
        rgba[4 * i + 3] = texel ? 255 : 0;
    }
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, r->screen_pages);
    r->gl.PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 4);
    r->gl.TexSubImage2D(OMK4_GL_TEXTURE_2D, 0,
                        page % SCREEN_PAGES_ACROSS * OMK4_SCREEN_PAGE_SIDE,
                        page / SCREEN_PAGES_ACROSS * OMK4_SCREEN_PAGE_SIDE,
                        OMK4_SCREEN_PAGE_SIDE, OMK4_SCREEN_PAGE_SIDE,
                        OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, rgba);
}

/* Pixels to a point. The 640 by 480 fit into the scene, whatever its shape is. */
static float screen_pixels(const Omk4Renderer *r) {
    float across = (float)r->scene_fb.width / 640.0f, down = (float)r->scene_fb.height / 480.0f;
    return across < down ? across : down;
}
float omk4_renderer_screen_beside(const Omk4Renderer *r) {
    if (!r || r->scene_fb.width <= 0 || r->scene_fb.height <= 0) return 0.0f;
    return (float)r->scene_fb.width / screen_pixels(r) / 2.0f - 320.0f;
}

struct Omk4ScreenModel {
    OMK4_GLuint vao, corners, indices;
    struct { OMK4_GLuint texture; int look; } page[OMK4_SCREEN_MODEL_PAGES]; /* look: the renderer's mode it is set up for, and 1 more */
};
static bool pieces_ready(Omk4Renderer *r) {
    if (r->piece_prog) return true;
    const Omk4GL *gl = &r->gl;
    r->piece_prog = link_program(gl, k_vs_piece, k_fs_piece);
    if (!r->piece_prog) return false;
    const struct { OMK4_GLint *to; const char *name; } all[] = {
        {&r->upiece.scale, "uScale"}, {&r->upiece.turn, "uTurn"}, {&r->upiece.place, "uPlace"}, {&r->upiece.dark, "uDark"},
        {&r->upiece.lamp, "uLamp"}, {&r->upiece.lamp_color, "uLampColor"}, {&r->upiece.color, "uColor"}, {&r->upiece.lit, "uLit"},
        {&r->upiece.page, "uPage"}, {&r->upiece.mode, "uMode"}, {&r->upiece.smooth, "uSmooth"},
        {&r->upiece.oily, "uOily"}};
    for (size_t i = 0; i < sizeof all / sizeof *all; ++i) *all[i].to = gl->GetUniformLocation(r->piece_prog, all[i].name);
    return true;
}

Omk4ScreenModel *omk4_renderer_screen_model(Omk4Renderer *r, const Omk4ScreenCorner *corners, uint32_t corner_count,
                                            const uint32_t *indices, uint32_t index_count) {
    if (!r || !corners || !indices || !pieces_ready(r)) return NULL;
    Omk4ScreenModel *m = (Omk4ScreenModel *)calloc(1, sizeof *m);
    if (!m) return NULL;
    const Omk4GL *gl = &r->gl;
    gl->GenVertexArrays(1, &m->vao);
    gl->GenBuffers(1, &m->corners);
    gl->GenBuffers(1, &m->indices);
    gl->BindVertexArray(m->vao);
    gl->BindBuffer(OMK4_GL_ARRAY_BUFFER, m->corners);
    gl->BufferData(OMK4_GL_ARRAY_BUFFER, (OMK4_GLsizeiptr)(corner_count * sizeof *corners), corners, OMK4_GL_STATIC_DRAW);
    gl->BindBuffer(OMK4_GL_ELEMENT_ARRAY_BUFFER, m->indices);
    gl->BufferData(OMK4_GL_ELEMENT_ARRAY_BUFFER, (OMK4_GLsizeiptr)(index_count * sizeof *indices), indices, OMK4_GL_STATIC_DRAW);
    static const struct { OMK4_GLint count; size_t at; } parts[3] = {
        {3, offsetof(Omk4ScreenCorner, normal)}, {3, offsetof(Omk4ScreenCorner, place)}, {2, offsetof(Omk4ScreenCorner, u)}};
    for (OMK4_GLuint i = 0; i < 3; ++i) {
        gl->EnableVertexAttribArray(i);
        gl->VertexAttribPointer(i, parts[i].count, OMK4_GL_FLOAT, OMK4_GL_FALSE, (OMK4_GLsizei)sizeof *corners, (const void *)parts[i].at);
    }
    gl->BindVertexArray(0);
    return m;
}

/* The next smaller picture. A colour counts as much as there is of it, so that what is transparent does not darken the rest. */
static void page_halve(const uint8_t *from, uint32_t width, uint32_t height, uint8_t *to) {
    for (uint32_t y = 0; y < height / 2; ++y) {
        for (uint32_t x = 0; x < width / 2; ++x, to += 4) {
            const uint8_t *four[4];
            uint32_t there = 0;
            for (uint32_t i = 0; i < 4; ++i) {
                four[i] = from + 4 * ((size_t)(2 * y + (i >> 1)) * width + 2 * x + (i & 1));
                there += four[i][3];
            }
            for (int c = 0; c < 3; ++c) {
                uint32_t sum = 0;
                for (int i = 0; i < 4; ++i) sum += four[i][c] * (there ? four[i][3] : 1u);
                to[c] = (uint8_t)(sum / (there ? there : 4u));
            }
            to[3] = (uint8_t)(there / 4);
        }
    }
}
void omk4_renderer_screen_model_page(Omk4Renderer *r, Omk4ScreenModel *m, int page, uint32_t width, uint32_t height, const uint8_t *rgba) {
    enum { SMALLER = 4 }; /* any smaller, and what lies side by side on the page flows together */
    if (!r || !m || page < 0 || page >= OMK4_SCREEN_MODEL_PAGES || !rgba || !width || !height) return;
    const Omk4GL *gl = &r->gl;
    uint8_t *small = (uint8_t *)malloc((size_t)width * height * 2);
    if (!small) return;
    if (!m->page[page].texture) gl->GenTextures(1, &m->page[page].texture);
    m->page[page].look = 0;
    gl->BindTexture(OMK4_GL_TEXTURE_2D, m->page[page].texture);
    gl->PixelStorei(OMK4_GL_UNPACK_ALIGNMENT, 4);
    const uint8_t *now = rgba;
    uint8_t *next = small;
    OMK4_GLint level = 0;
    for (;; ++level) {
        gl->TexImage2D(OMK4_GL_TEXTURE_2D, level, (OMK4_GLint)OMK4_GL_RGBA8, (OMK4_GLsizei)width, (OMK4_GLsizei)height, 0,
                       OMK4_GL_RGBA, OMK4_GL_UNSIGNED_BYTE, now);
        if (level == SMALLER || width < 2 || height < 2 || (width | height) & 1u) break;
        page_halve(now, width, height, next);
        now = next;
        width /= 2;
        height /= 2;
        next += (size_t)width * height * 4;
    }
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAX_LEVEL, level);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_S, OMK4_GL_REPEAT);
    gl->TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_WRAP_T, OMK4_GL_REPEAT);
    free(small);
}
void omk4_renderer_screen_model_free(Omk4Renderer *r, Omk4ScreenModel *m) {
    if (!r || !m) return;
    for (int i = 0; i < OMK4_SCREEN_MODEL_PAGES; ++i) if (m->page[i].texture) r->gl.DeleteTextures(1, &m->page[i].texture);
    r->gl.DeleteBuffers(1, &m->corners);
    r->gl.DeleteBuffers(1, &m->indices);
    r->gl.DeleteVertexArrays(1, &m->vao);
    free(m);
}

/* Points as they are, smoothed, or smoothed at any distance: as the renderer's mode is. */
static void piece_page_use(Omk4Renderer *r, Omk4ScreenModel *m, int page) {
    r->gl.BindTexture(OMK4_GL_TEXTURE_2D, m->page[page].texture);
    int look = (int)r->mode + 1 + 16 * r->anisotropy;
    if (m->page[page].look == look) return;
    m->page[page].look = look;
    bool sharp = r->mode == OMK4_RENDER_CLASSIC_SW, enhanced = r->mode == OMK4_RENDER_ENHANCED;
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAG_FILTER, sharp ? OMK4_GL_NEAREST : OMK4_GL_LINEAR);
    r->gl.TexParameteri(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MIN_FILTER,
                        sharp ? OMK4_GL_NEAREST : enhanced ? OMK4_GL_LINEAR_MIPMAP_LINEAR : OMK4_GL_LINEAR);
    if (r->gpu_info.max_anisotropy > 1) {
        int most = enhanced ? r->anisotropy : 1;
        if (most > r->gpu_info.max_anisotropy) most = r->gpu_info.max_anisotropy;
        r->gl.TexParameterf(OMK4_GL_TEXTURE_2D, OMK4_GL_TEXTURE_MAX_ANISOTROPY_EXT, most < 1 ? 1.0f : (float)most);
    }
}
static void piece_draw(Omk4Renderer *r, const Omk4ScreenPiece *p) {
    const Omk4GL *gl = &r->gl;
    Omk4ScreenModel *m = (Omk4ScreenModel *)p->model;
    if (!m || !p->count || p->page >= OMK4_SCREEN_MODEL_PAGES || !m->page[p->page].texture) return;
    piece_page_use(r, m, p->page);
    gl->BindVertexArray(m->vao);
    gl->Uniform3fv(r->upiece.turn, 3, p->turn);
    gl->Uniform3fv(r->upiece.place, 1, p->place);
    gl->Uniform3fv(r->upiece.color, 1, p->color);
    gl->Uniform1i(r->upiece.lit, p->lit);
    gl->Uniform1i(r->upiece.mode, p->mode);
    gl->Uniform1i(r->upiece.oily, p->oily);
    if (p->lit) {
        gl->Uniform3fv(r->upiece.dark, 1, p->dark);
        gl->Uniform3fv(r->upiece.lamp, 2, p->lamp[0]);
        gl->Uniform3fv(r->upiece.lamp_color, 2, p->lamp_color[0]);
    }
    if (p->fronts) {
        gl->Enable(OMK4_GL_CULL_FACE);
        gl->CullFace(OMK4_GL_BACK);
        gl->FrontFace(OMK4_GL_CCW);
    }
    gl->DrawElements(OMK4_GL_TRIANGLES, (OMK4_GLsizei)p->count, OMK4_GL_UNSIGNED_INT, (const void *)(p->first * sizeof(uint32_t)));
    if (p->fronts) gl->Disable(OMK4_GL_CULL_FACE);
}

/* What is drawn from now on is seen only between so many points beside the 640. */
static void screen_seen(Omk4Renderer *r, float beside) {
    const float pixels = screen_pixels(r);
    const int w = (int)((640.0f + 2.0f * beside) * pixels + 0.5f), h = (int)(480.0f * pixels + 0.5f);
    r->gl.Scissor((r->scene_fb.width - w) / 2, (r->scene_fb.height - h) / 2, w, h);
}
void omk4_renderer_draw_screen(Omk4Renderer *r, const Omk4ScreenVertex *vertices, uint32_t count, const Omk4ScreenPiece *pieces,
                               uint32_t piece_count, float beside) {
    if (!r || (count && !vertices) || !screen_ready(r)) return;
    if (!pieces || (piece_count && !pieces_ready(r))) piece_count = 0;
    if (!count && !piece_count) return;
    const Omk4GL *gl = &r->gl;
    const float pixels = screen_pixels(r), wide = (float)r->scene_fb.width, high = (float)r->scene_fb.height;
    const float scale[2] = {2.0f * pixels / wide, 2.0f * pixels / high};
    r->drew_screen_this_frame = true;

    gl->BindVertexArray(r->screen_vao);
    gl->BindBuffer(OMK4_GL_ARRAY_BUFFER, r->screen_vbo);
    if (count > r->screen_room) r->screen_room = count + count / 2;
    if (r->screen_room) gl->BufferData(OMK4_GL_ARRAY_BUFFER, (OMK4_GLsizeiptr)(r->screen_room * sizeof *vertices), NULL, OMK4_GL_STREAM_DRAW);
    if (count) gl->BufferSubData(OMK4_GL_ARRAY_BUFFER, 0, (OMK4_GLsizeiptr)(count * sizeof *vertices), vertices);

    gl->ActiveTexture(OMK4_GL_TEXTURE0);
    gl->Disable(OMK4_GL_CULL_FACE);
    gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
    gl->Enable(OMK4_GL_SCISSOR_TEST);
    screen_seen(r, beside);
    gl->BlendFunc(OMK4_GL_ONE, OMK4_GL_ONE_MINUS_SRC_ALPHA);
    if (piece_count) {
        const bool samples = r->scene_msaa_fb.fbo && r->mode == OMK4_RENDER_ENHANCED;
        gl->Enable(OMK4_GL_DEPTH_TEST);
        gl->DepthFunc(OMK4_GL_LEQUAL);
        gl->DepthMask(OMK4_GL_TRUE);
        gl->Disable(OMK4_GL_BLEND);
        gl->UseProgram(r->piece_prog);
        gl->Uniform1i(r->upiece.page, 0);
        gl->Uniform1i(r->upiece.smooth, samples);
        gl->Uniform2f(r->upiece.scale, scale[0], scale[1]);
        for (int backdrop = 1; backdrop >= 0; --backdrop) {
            for (int mode = OMK4_PIECE_SOLID; mode <= OMK4_PIECE_CUT_OUT; ++mode) {
                if (samples && mode == OMK4_PIECE_CUT_OUT) gl->Enable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
                for (uint32_t i = 0; i < piece_count; ++i) {
                    if (pieces[i].mode == mode && pieces[i].backdrop == backdrop) piece_draw(r, &pieces[i]);
                }
            }
            gl->Disable(OMK4_GL_SAMPLE_ALPHA_TO_COVERAGE);
            if (backdrop) gl->Clear(OMK4_GL_DEPTH_BUFFER_BIT);
        }
    } else {
        gl->Disable(OMK4_GL_DEPTH_TEST);
    }

    /* The triangles are in their order, so none hides another by its distance, and only the solid pieces do. */
    gl->DepthMask(OMK4_GL_FALSE);
    gl->Enable(OMK4_GL_BLEND);
    uint32_t done = 0;
    for (uint32_t i = 0; done < count || i < piece_count;) {
        uint32_t until = count;
        while (i < piece_count && pieces[i].mode < OMK4_PIECE_ADDED) ++i;
        if (i < piece_count && pieces[i].after < count) until = pieces[i].after;
        if (until > done) {
            gl->UseProgram(r->screen_prog);
            gl->BindVertexArray(r->screen_vao);
            gl->BindTexture(OMK4_GL_TEXTURE_2D, r->screen_pages);
            gl->Uniform1i(r->uscreen_pages, 0);
            gl->Uniform2f(r->uscreen_scale, scale[0], scale[1]);
            gl->Uniform1i(r->uscreen_like, (int)r->mode);
            gl->DrawArrays(OMK4_GL_TRIANGLES, (OMK4_GLint)done, (OMK4_GLsizei)(until - done));
            done = until;
        }
        if (i >= piece_count) continue;
        gl->UseProgram(r->piece_prog);
        for (; i < piece_count && (pieces[i].mode < OMK4_PIECE_ADDED || pieces[i].after <= done || done == count); ++i) {
            if (pieces[i].mode < OMK4_PIECE_ADDED) continue;
            if (pieces[i].framed) screen_seen(r, 0.0f);
            piece_draw(r, &pieces[i]);
            if (pieces[i].framed) screen_seen(r, beside);
        }
    }
    gl->Disable(OMK4_GL_DEPTH_TEST);
    gl->Disable(OMK4_GL_SCISSOR_TEST);
    gl->BindVertexArray(0);
    gl->BlendFunc(OMK4_GL_SRC_ALPHA, OMK4_GL_ONE_MINUS_SRC_ALPHA);
}

void omk4_renderer_end_frame(Omk4Renderer *r) {
    if (!r) return;
    if (r->in_2d) {
        omk4_renderer_end_2d(r);
    }

    /* 1. Hardware MSAA resolve (scene_msaa_fb -> scene_fb) */
    if (r->scene_msaa_fb.fbo) {
        r->gl.BindFramebuffer(OMK4_GL_READ_FRAMEBUFFER, r->scene_msaa_fb.fbo);
        r->gl.BindFramebuffer(OMK4_GL_DRAW_FRAMEBUFFER, r->scene_fb.fbo);
        r->gl.BlitFramebuffer(0, 0, r->scene_msaa_fb.width, r->scene_msaa_fb.height,
                              0, 0, r->scene_fb.width, r->scene_fb.height,
                              OMK4_GL_COLOR_BUFFER_BIT, OMK4_GL_NEAREST);
        r->gl.BindFramebuffer(OMK4_GL_FRAMEBUFFER, 0);
    }

    /* 2. Optional multi-pass HDR bloom */
    bool bloom_ready = run_hdr_bloom_pass(r);

    /* 3. Post-process composite (FXAA + CAS + Bloom + Filmic + Vignette + Scanlines) */
    int vx = 0, vy = 0, vw = 0, vh = 0;
    compute_present_rect(r, &vx, &vy, &vw, &vh);

    draw_present_pass(r, r->output_fb.fbo, r->output_fb.width, r->output_fb.height,
                      vx, vy, vw, vh, bloom_ready);
    draw_present_pass(r, 0, r->window_w, r->window_h, vx, vy, vw, vh, bloom_ready);

    /* 4. Insert 1-frame low-latency sync fence if enabled */
    if (r->low_latency_sync && r->gl.FenceSync && r->gl.DeleteSync) {
        if (r->frame_fence) {
            r->gl.DeleteSync(r->frame_fence);
        }
        r->frame_fence = r->gl.FenceSync(OMK4_GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
    }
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
