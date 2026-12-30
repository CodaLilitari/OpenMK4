/* OpenMK4 OpenGL 3.3 Core Renderer:
 * - 3D skeletal/rigid mesh renderer for MK4 .GEO fighters, weapons, and arenas
 *   (perspective camera, ambient + directional + up to 8 dynamic point lights,
 *   gouraud vertex colors + textures, alpha test/blend/additive, depth buffer,
 *   planar ground shadow projection, 3D billboards for hit sparks/projectiles)
 * - 2D sprite/UI/HUD/font/menu renderer + dynamic ECM movie texture streaming
 * - Classic 4:3 modes (320x240 SW nearest / 640x480 Glide bilinear + scanlines)
 * - Enhanced native-resolution 16:9 widescreen mode with arena-bound camera awareness
 * - Hash-based texture packs (--dump-textures <dir>, --texture-pack <dir>, any res)
 * - Framebuffer readback and PNG/PPM screenshot capture */
#ifndef OMK4_RENDERER_H
#define OMK4_RENDERER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "omk4_assets.h"
#include "omk4_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_RENDER_MAX_POINT_LIGHTS 8

/* Pack RGBA8888 (little-endian: byte 0 = R, byte 1 = G, byte 2 = B, byte 3 = A). */
#define OMK4_RGBA(r, g, b, a)                                                 \
    (((uint32_t)(uint8_t)(r)) | ((uint32_t)(uint8_t)(g) << 8) |               \
     ((uint32_t)(uint8_t)(b) << 16) | ((uint32_t)(uint8_t)(a) << 24))

typedef struct Omk4Renderer Omk4Renderer;
typedef uint32_t            Omk4TextureHandle; /* 0 = built-in 1x1 white */
typedef uint32_t            Omk4MeshHandle;    /* 0 = invalid */

typedef enum Omk4RenderMode {
    OMK4_RENDER_CLASSIC_SW = 0,    /* 320x240 4:3 internal FBO, nearest scale */
    OMK4_RENDER_CLASSIC_GLIDE = 1, /* 640x480 4:3 internal FBO, bilinear scale */
    OMK4_RENDER_ENHANCED = 2       /* Native resolution, Hor+ widescreen */
} Omk4RenderMode;

typedef enum Omk4BlendMode {
    OMK4_BLEND_OPAQUE = 0,
    OMK4_BLEND_ALPHA = 1,
    OMK4_BLEND_ADDITIVE = 2
} Omk4BlendMode;

typedef enum Omk4TexFilter {
    OMK4_TEX_FILTER_DEFAULT = 0, /* Nearest in Classic SW; linear in Glide/Enhanced */
    OMK4_TEX_FILTER_NEAREST = 1,
    OMK4_TEX_FILTER_LINEAR = 2
} Omk4TexFilter;

typedef struct Omk4RendererConfig {
    Omk4RenderMode mode;
    int            window_width;
    int            window_height;
    bool           scanlines;
    float          scanline_strength; /* 0.0 .. 1.0 (default 0.22) */
    bool           integer_scale;     /* Classic mode integer scaling if possible */
    int            msaa_samples;      /* 0 (OFF), 2, 4, or 8 (clamped to GPU max) */
    bool           fxaa;              /* Post-process FXAA 3.11 High Quality */
    int            anisotropy;        /* 1, 2, 4, 8, or 16 */
    int            render_scale_pct;  /* 100, 125, 150, or 200 (SSAA supersampling) */
    bool           bloom;             /* Multi-pass HDR bloom on fireballs/flames */
    float          sharpen_strength;  /* Contrast Adaptive Sharpening 0.0 .. 1.0 */
    bool           enhanced_lighting; /* Smooth normals + Blinn-Phong + rim + ACES */
    bool           texture_upscale;   /* Real-time GPU edge-aware sharpen on 1998 tex */
    bool           low_latency_sync;  /* 1-frame GPU fence sync for G-Sync / RTX */
    const char    *dump_textures_dir; /* NULL/empty disables texture dumping */
    const char    *texture_pack_dir;  /* NULL/empty disables pack overrides */
} Omk4RendererConfig;

typedef struct Omk4GpuInfo {
    char     vendor[128];
    char     renderer[128];
    char     gl_version[64];
    int      max_msaa_samples;
    int      max_anisotropy;
    int      max_texture_size;
    bool     is_nvidia;
    bool     has_anisotropy;
    bool     has_hdr_fbo;
    bool     has_gpu_sync;
    uint32_t vram_total_mb; /* Non-zero on NVIDIA (GL_NVX_gpu_memory_info) */
    uint32_t vram_avail_mb;
} Omk4GpuInfo;

typedef struct Omk4Vertex3D {
    float    pos[3];
    float    normal[3];
    float    uv[2];
    uint32_t color; /* OMK4_RGBA(r, g, b, a) */
} Omk4Vertex3D;

typedef struct Omk4Camera3D {
    float eye[3];
    float target[3];
    float up[3];
    float vfov_deg;        /* Vertical FOV in degrees (default 45.0) */
    float near_plane;      /* Default 0.1f */
    float far_plane;       /* Default 500.0f */
    bool  use_arena_bounds;/* Clamp Hor+ widescreen pan/FOV inside arena walls */
    float arena_min_x;
    float arena_max_x;
    /* Retail MK4 projection (0 = use vfov_deg). MK4.EXE's ProjectVertex uses
     * fixed focal lengths of 819.2 x 960 px at 640x480 (non-square), i.e.
     * P[0][0] = 2.56 and P[1][1] = 4.0 for a 4:3 frame. proj_xx_4x3 is
     * P[0][0] for a 4:3 frame; wider frames keep the vertical framing and the
     * retail horizontal proportions and simply see more (P[0][0] scaled by
     * (4/3) / aspect). */
    float proj_xx_4x3;
    float proj_yy;
} Omk4Camera3D;

typedef struct Omk4PointLight {
    float pos[3];
    float radius;
    float color[3];
    float intensity;
} Omk4PointLight;

typedef struct Omk4LightEnv {
    float          ambient[3];
    float          dir_dir[3];       /* Direction TOWARD the light source */
    float          dir_color[3];
    float          dir_intensity;
    float          fog_color[3];
    float          fog_start;
    float          fog_end;
    bool           fog_enabled;
    int            point_light_count;
    Omk4PointLight point_lights[OMK4_RENDER_MAX_POINT_LIGHTS];
} Omk4LightEnv;

typedef struct Omk4DrawParams3D {
    float             model[16];    /* Column-major 4x4 transform */
    Omk4TextureHandle texture;      /* 0 = solid white */
    uint32_t          tint_rgba;    /* Multiplied with vertex & texture color */
    Omk4BlendMode     blend;
    float             alpha_cutoff; /* Discard if alpha < cutoff (0 = disabled) */
    bool              lit;          /* Apply directional + point + ambient light */
    bool              depth_test;
    bool              depth_write;
    bool              double_sided;   /* Disable backface culling when true */
    float             emissive_boost; /* HDR intensity multiplier (0 = default 1.0) */
    float             specular_power; /* Override specular shininess (0 = default 36) */
    float             specular_scale; /* Specular highlight weight (0 = default 0.26) */
    float             rim_strength;   /* Fresnel rim light weight (0 = default 0.20) */
} Omk4DrawParams3D;

typedef struct Omk4Rect {
    float x;
    float y;
    float w;
    float h;
} Omk4Rect;

typedef struct Omk4TextureInfo {
    uint64_t hash;
    uint32_t orig_width;
    uint32_t orig_height;
    uint32_t width;      /* Effective uploaded width (may be HD override) */
    uint32_t height;     /* Effective uploaded height */
    bool     overridden; /* True if loaded from --texture-pack */
    bool     dumped;     /* True if exported to --dump-textures */
} Omk4TextureInfo;

/* Default config/struct builders. */
Omk4RendererConfig omk4_renderer_default_config(void);
Omk4RendererConfig omk4_renderer_config_from_core(const Omk4Config *cfg);
Omk4Camera3D       omk4_camera_default(void);
Omk4LightEnv       omk4_light_env_default(void);
Omk4DrawParams3D   omk4_draw_params_default(void);

/* Parse renderer CLI args (--classic, --glide, --enhanced, --scanlines,
 * --dump-textures <dir>, --texture-pack <dir>). Returns true if consumed. */
bool omk4_renderer_parse_cli_arg(Omk4RendererConfig *cfg,
                                 int argc,
                                 char **argv,
                                 int *index);

/* Create/destroy renderer (requires an active OpenGL 3.3 Core context). */
Omk4Renderer *omk4_renderer_create(const Omk4RendererConfig *cfg,
                                   void *(*gl_get_proc)(const char *));
void          omk4_renderer_destroy(Omk4Renderer *renderer);

/* Resize output surface (window or headless target). */
void omk4_renderer_resize(Omk4Renderer *renderer, int window_width, int window_height);

/* Mode & presentation settings. */
void           omk4_renderer_set_mode(Omk4Renderer *renderer, Omk4RenderMode mode);
Omk4RenderMode omk4_renderer_get_mode(const Omk4Renderer *renderer);
void           omk4_renderer_set_scanlines(Omk4Renderer *renderer,
                                           bool enabled,
                                           float strength);
void           omk4_renderer_set_integer_scale(Omk4Renderer *renderer, bool enabled);

/* Modern GPU / RTX 5070 Ti graphics enhancements runtime controls. */
void           omk4_renderer_set_msaa(Omk4Renderer *renderer, int samples);
int            omk4_renderer_get_msaa(const Omk4Renderer *renderer);
void           omk4_renderer_set_fxaa(Omk4Renderer *renderer, bool enabled);
bool           omk4_renderer_get_fxaa(const Omk4Renderer *renderer);
void           omk4_renderer_set_anisotropy(Omk4Renderer *renderer, int level);
int            omk4_renderer_get_anisotropy(const Omk4Renderer *renderer);
void           omk4_renderer_set_render_scale(Omk4Renderer *renderer, int scale_pct);
int            omk4_renderer_get_render_scale(const Omk4Renderer *renderer);
void           omk4_renderer_set_bloom(Omk4Renderer *renderer, bool enabled);
bool           omk4_renderer_get_bloom(const Omk4Renderer *renderer);
void           omk4_renderer_set_sharpen(Omk4Renderer *renderer, float strength);
float          omk4_renderer_get_sharpen(const Omk4Renderer *renderer);
void           omk4_renderer_set_enhanced_lighting(Omk4Renderer *renderer, bool enabled);
bool           omk4_renderer_get_enhanced_lighting(const Omk4Renderer *renderer);
void           omk4_renderer_set_texture_upscale(Omk4Renderer *renderer, bool enabled);
bool           omk4_renderer_get_texture_upscale(const Omk4Renderer *renderer);
void           omk4_renderer_set_low_latency_sync(Omk4Renderer *renderer, bool enabled);
bool           omk4_renderer_get_low_latency_sync(const Omk4Renderer *renderer);
void           omk4_renderer_get_gpu_info(const Omk4Renderer *renderer, Omk4GpuInfo *out_info);

/* Smooth shared vertex normals in-place across triangles within crease angle (cos threshold). */
void           omk4_renderer_smooth_mesh_normals(Omk4Vertex3D *vertices,
                                                 uint32_t vertex_count,
                                                 float crease_cos);
void           omk4_renderer_get_internal_size(const Omk4Renderer *renderer,
                                               int *out_w,
                                               int *out_h);
void           omk4_renderer_get_output_size(const Omk4Renderer *renderer,
                                             int *out_w,
                                             int *out_h);
float          omk4_renderer_get_aspect_ratio(const Omk4Renderer *renderer);

/* Texture pack & dump directory runtime control. */
void omk4_renderer_set_dump_dir(Omk4Renderer *renderer, const char *dir);
void omk4_renderer_set_texture_pack_dir(Omk4Renderer *renderer, const char *dir);

/* Upload RGBA8888 texture; computes deterministic 64-bit FNV-1a hash, dumps to
 * dump_textures_dir if set, and automatically loads replacement PNG of any
 * resolution from texture_pack_dir if <hash>.png exists. */
Omk4TextureHandle omk4_renderer_create_texture(Omk4Renderer *renderer,
                                               const uint8_t *rgba,
                                               uint32_t width,
                                               uint32_t height,
                                               const char *name_hint,
                                               Omk4TexFilter filter,
                                               bool wrap_repeat);

/* Convenience bridge: upload an Omk4Texture decoded by omk4_assets. */
Omk4TextureHandle omk4_renderer_upload_core_texture(Omk4Renderer *renderer,
                                                    const Omk4Texture *tex,
                                                    Omk4TexFilter filter,
                                                    bool wrap_repeat);

/* Convenience bridge: upload an Omk4GeoSubmesh decoded by omk4_assets. */
Omk4MeshHandle omk4_renderer_upload_geo_submesh(Omk4Renderer *renderer,
                                                const Omk4GeoSubmesh *submesh);

/* Draw an uploaded .GEO submesh, binding the exact texture page from
 * geo_textures[0..geo_texture_count-1] for each contiguous triangle run. */
void omk4_renderer_draw_geo_submesh(Omk4Renderer *renderer,
                                    Omk4MeshHandle mesh,
                                    const Omk4GeoSubmesh *submesh,
                                    const Omk4TextureHandle *geo_textures,
                                    uint32_t geo_texture_count,
                                    const Omk4DrawParams3D *params);

/* Create a dynamic texture (e.g. ECM movie frame stream; skips pack hashing). */
Omk4TextureHandle omk4_renderer_create_dynamic_texture(Omk4Renderer *renderer,
                                                       uint32_t width,
                                                       uint32_t height,
                                                       Omk4TexFilter filter);

/* Update a dynamic texture with RGBA8888 or tightly-packed RGB888 pixels. */
bool omk4_renderer_update_texture_rgba(Omk4Renderer *renderer,
                                       Omk4TextureHandle tex,
                                       const uint8_t *rgba,
                                       uint32_t width,
                                       uint32_t height);
bool omk4_renderer_update_texture_rgb(Omk4Renderer *renderer,
                                      Omk4TextureHandle tex,
                                      const uint8_t *rgb,
                                      uint32_t width,
                                      uint32_t height);

/* Update a dynamic texture from planar YUV420 (or YUV444) movie frames. */
bool omk4_renderer_update_texture_yuv420(Omk4Renderer *renderer,
                                         Omk4TextureHandle tex,
                                         const uint8_t *y_plane,
                                         const uint8_t *u_plane,
                                         const uint8_t *v_plane,
                                         uint32_t width,
                                         uint32_t height);

void omk4_renderer_destroy_texture(Omk4Renderer *renderer, Omk4TextureHandle tex);
bool omk4_renderer_get_texture_info(const Omk4Renderer *renderer,
                                    Omk4TextureHandle tex,
                                    Omk4TextureInfo *out_info);
uint32_t omk4_renderer_override_count(const Omk4Renderer *renderer);
void     omk4_renderer_get_pack_stats(const Omk4Renderer *renderer,
                                      uint32_t *out_total_loaded,
                                      uint32_t *out_overridden,
                                      uint32_t *out_pack_files_indexed);

/* Static 3D mesh GPU upload/destroy (indices optional; NULL uses vertex order). */
Omk4MeshHandle omk4_renderer_create_mesh(Omk4Renderer *renderer,
                                         const Omk4Vertex3D *vertices,
                                         uint32_t vertex_count,
                                         const uint32_t *indices,
                                         uint32_t index_count);
void           omk4_renderer_destroy_mesh(Omk4Renderer *renderer,
                                          Omk4MeshHandle mesh);

/* Frame lifecycle:
 * 1. begin_frame() binds internal scene FBO and clears color/depth/stencil.
 * 2. Issue 3D draws (set_camera, set_lighting, draw_mesh, draw_shadow, draw_billboard).
 * 3. Issue 2D draws (begin_2d, draw_rect_2d, draw_sprite_2d, draw_text_2d, end_2d).
 * 4. end_frame() composites internal FBO -> final output FBO (applying 4:3 pillarbox,
 *    nearest/bilinear filter, scanlines) and blits to the default backbuffer. */
void omk4_renderer_begin_frame(Omk4Renderer *renderer,
                               float clear_r,
                               float clear_g,
                               float clear_b,
                               float clear_a);

void omk4_renderer_set_camera(Omk4Renderer *renderer, const Omk4Camera3D *camera);
void omk4_renderer_set_lighting(Omk4Renderer *renderer, const Omk4LightEnv *env);

/* 3D geometry drawing. */
void omk4_renderer_draw_mesh(Omk4Renderer *renderer,
                             Omk4MeshHandle mesh,
                             const Omk4DrawParams3D *params);
void omk4_renderer_draw_mesh_range(Omk4Renderer *renderer,
                                   Omk4MeshHandle mesh,
                                   uint32_t first_elem,
                                   uint32_t elem_count,
                                   const Omk4DrawParams3D *params);
void omk4_renderer_draw_triangles_3d(Omk4Renderer *renderer,
                                     const Omk4Vertex3D *vertices,
                                     uint32_t vertex_count,
                                     const Omk4DrawParams3D *params);

/* Planar cast ground shadow projection of a 3D mesh onto plane y = ground_y. */
void omk4_renderer_draw_shadow_mesh(Omk4Renderer *renderer,
                                    Omk4MeshHandle mesh,
                                    const float model[16],
                                    float ground_y,
                                    const float light_dir[3],
                                    float shadow_alpha);

/* Camera-facing 3D billboard quad (hit sparks, blood, fireballs, lightning, frost mist). */
void omk4_renderer_draw_billboard_uv(Omk4Renderer *renderer,
                                     const float world_pos[3],
                                     float width,
                                     float height,
                                     float rotation_rad,
                                     Omk4TextureHandle tex,
                                     const Omk4Rect *src_uv, /* NULL = full 0..1 */
                                     uint32_t color_rgba,
                                     Omk4BlendMode blend);
void omk4_renderer_draw_billboard(Omk4Renderer *renderer,
                                  const float world_pos[3],
                                  float width,
                                  float height,
                                  float rotation_rad,
                                  Omk4TextureHandle tex,
                                  uint32_t color_rgba,
                                  Omk4BlendMode blend);

/* 2D HUD / sprite / menu / movie rendering pass.
 * virtual_w/virtual_h define the 2D coordinate space (e.g. 640x480).
 * If preserve_4x3_center is true in Enhanced widescreen mode, the 640x480 HUD
 * stays centered without horizontal stretching while extra margins remain open. */
void omk4_renderer_begin_2d(Omk4Renderer *renderer,
                            float virtual_w,
                            float virtual_h,
                            bool preserve_4x3_center);
void omk4_renderer_draw_rect_2d(Omk4Renderer *renderer,
                                float x,
                                float y,
                                float w,
                                float h,
                                uint32_t color_rgba);
/* Draw an arbitrary 4-corner solid 2D quad (TL, TR, BR, BL) — e.g. angled MK4 health bars. */
void omk4_renderer_draw_quad_2d(Omk4Renderer *renderer,
                                float x0, float y0,
                                float x1, float y1,
                                float x2, float y2,
                                float x3, float y3,
                                uint32_t color_rgba);
void omk4_renderer_draw_sprite_2d(Omk4Renderer *renderer,
                                  Omk4TextureHandle tex,
                                  const Omk4Rect *src_uv, /* NULL = full 0..1 */
                                  Omk4Rect dst_rect,
                                  uint32_t color_rgba,
                                  bool flip_x,
                                  bool flip_y,
                                  Omk4BlendMode blend);
void omk4_renderer_draw_text_2d(Omk4Renderer *renderer,
                                float x,
                                float y,
                                float scale,
                                uint32_t color_rgba,
                                const char *text);
void omk4_renderer_end_2d(Omk4Renderer *renderer);

/* The 1998 game's own picture (src/port/engine.h): triangles on a screen of 640 by 480, drawn one over the other as they come. Their
 * textures are on pages of 256 by 256 texels, 5 bits for each colour, where 0 is nothing at all. */
enum { OMK4_SCREEN_PAGES = 32, OMK4_SCREEN_PAGE_SIDE = 256 };
typedef enum Omk4ScreenMixing {
    OMK4_SCREEN_OPAQUE = 0,
    OMK4_SCREEN_ADDED = 1,
    OMK4_SCREEN_CHECKED = 2, /* every other pixel in Classic SW, and added in the other modes, as with 3dfx */
    OMK4_SCREEN_HALF = 3,
    OMK4_SCREEN_OILY = 4 /* with one of the others: a picture of blood is drawn as oil */
} Omk4ScreenMixing;
typedef struct Omk4ScreenVertex {
    float   x, y;     /* 0, 0 is the upper left corner */
    float   away;     /* how far away, for textures in perspective. The same for all three corners lays them flat */
    float   u, v;     /* texels on the page. The middle of the first one is at 0.5 */
    float   behind;   /* how far away, for what hides it: pieces (below) that are nearer. 0 is before them all, and below 0 behind */
    uint8_t color[4]; /* red, green and blue, and the light on them: 128 leaves them as they are, 255 is almost twice as bright */
    uint8_t page, mixing, unused[2];
} Omk4ScreenVertex;
void omk4_renderer_screen_page(Omk4Renderer *renderer, int page, const uint16_t *texels);

/* Models with more corners than the 1998 game's, and larger textures (core/omk4_gold.h). They are kept on the graphics card. */
typedef struct Omk4ScreenCorner {
    float normal[3];
    float place[3]; /* x to the right, y down, z away */
    float u, v;     /* 0 to 1 */
} Omk4ScreenCorner;
typedef struct Omk4ScreenModel Omk4ScreenModel;
enum { OMK4_SCREEN_MODEL_PAGES = 3 };
Omk4ScreenModel *omk4_renderer_screen_model(Omk4Renderer           *renderer,
                                            const Omk4ScreenCorner *corners,
                                            uint32_t                corner_count,
                                            const uint32_t         *indices, /* three for each triangle */
                                            uint32_t                index_count);
/* `rgba` has alpha 0 where nothing is, and 255 elsewhere. */
void omk4_renderer_screen_model_page(Omk4Renderer *renderer, Omk4ScreenModel *model, int page, uint32_t width, uint32_t height, const uint8_t *rgba);
void omk4_renderer_screen_model_free(Omk4Renderer *renderer, Omk4ScreenModel *model);

typedef enum Omk4ScreenPieceMode {
    OMK4_PIECE_SOLID = 0, OMK4_PIECE_CUT_OUT = 1,
    /* These have their place among the triangles, and hide nothing by being nearer: added to what is there, flat pictures, cut out or solid,
     * and shadows, which make it darker. */
    OMK4_PIECE_ADDED = 2, OMK4_PIECE_PICTURE = 3, OMK4_PIECE_SOLID_PICTURE = 4, OMK4_PIECE_SHADOW = 5
} Omk4ScreenPieceMode;
/* A part of a model in the picture. Pieces hide one another and the triangles, and triangles hide pieces, all by how far away each
 * point is. */
typedef struct Omk4ScreenPiece {
    const Omk4ScreenModel *model;
    uint32_t first, count;  /* indices */
    uint8_t  page, mode;
    bool     lit;
    bool     fronts;        /* without those of its triangles that look away from the camera */
    bool     backdrop;      /* it hides nothing, however near it is */
    bool     framed;        /* a wide screen does not show more of it than the 640 */
    bool     oily;          /* as OMK4_SCREEN_OILY */
    float    turn[9];       /* to how the camera sees it, row by row, in the vertices' `away`: 256 for each of the game's units */
    float    place[3];
    float    dark[3];       /* 0 to 1, where no lamp shines */
    float    lamp[2][3];    /* the way from there to it, 1 long */
    float    lamp_color[2][3];
    float    color[3];      /* all of it is multiplied by this */
    uint32_t after;         /* one that is ADDED or a picture comes after so many vertices. The others come first */
    uint32_t number;        /* not for the renderer: which of them it was before they were put in order */
} Omk4ScreenPiece;

/* On a wide screen there is room for so many points beside the 640, on each side. */
float omk4_renderer_screen_beside(const Omk4Renderer *renderer);
/* `beside`: so many of them are to be seen. */
void omk4_renderer_draw_screen(Omk4Renderer *renderer,
                               const Omk4ScreenVertex *vertices,
                               uint32_t vertex_count,
                               const Omk4ScreenPiece *pieces,
                               uint32_t piece_count,
                               float beside);

/* Composite scene target to output framebuffer (window & capture buffer). */
void omk4_renderer_end_frame(Omk4Renderer *renderer);

/* Read back the last composited output frame (top-to-bottom tightly-packed
 * RGBA8888; caller frees *out_rgba with free()). Works cleanly in headless mode! */
bool omk4_renderer_capture_rgba(Omk4Renderer *renderer,
                                uint8_t **out_rgba,
                                uint32_t *out_width,
                                uint32_t *out_height);
bool omk4_renderer_save_screenshot_png(Omk4Renderer *renderer, const char *path);
bool omk4_renderer_save_screenshot_ppm(Omk4Renderer *renderer, const char *path);

/* Lightweight column-major 4x4 matrix helpers for 3D transforms & cameras. */
void omk4_mat4_identity(float out[16]);
void omk4_mat4_mul(float out[16], const float a[16], const float b[16]);
void omk4_mat4_translate(float out[16], float x, float y, float z);
void omk4_mat4_scale(float out[16], float x, float y, float z);
void omk4_mat4_rotate_x(float out[16], float rad);
void omk4_mat4_rotate_y(float out[16], float rad);
void omk4_mat4_rotate_z(float out[16], float rad);
void omk4_mat4_trs(float out[16],
                   const float pos[3],
                   const float rot_euler_rad[3],
                   const float scale[3]);
void omk4_mat4_perspective(float out[16],
                           float vfov_rad,
                           float aspect,
                           float z_near,
                           float z_far);
void omk4_mat4_look_at(float out[16],
                       const float eye[3],
                       const float target[3],
                       const float up[3]);

/* Compute arena-bounded view & projection matrices for Classic or Hor+ widescreen. */
void omk4_camera_compute_matrices(const Omk4Camera3D *cam,
                                  float aspect,
                                  float out_view[16],
                                  float out_proj[16]);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_RENDERER_H */
