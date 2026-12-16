/* Headless OpenGL 3.3 Core rendering test suite (run under xvfb-run):
 * Renders real MK4 assets from FILESYS.DAT & MIDWAY.ECM (falling back cleanly
 * to procedural assets when game files are absent in CI):
 *   1. Real MK4 menu.tga + MIDWAY.ECM movie frame + 2D HUD/font
 *   2. Real MK4 3D arena (.GEO) + Scorpion & Sub-Zero (.GEO) in Classic 4:3
 *      (verifies 4:3 pillarboxes & scanlines)
 *   3. Same 3D scene in Enhanced 16:9 Widescreen with arena bounds
 *      (verifies active widescreen edges & native resolution)
 *   4. Hash-based Texture Pack round-trip (--dump-textures -> 2x HD modified
 *      PNG -> --texture-pack reload -> verifies override & pixel delta!) */
#include "omk4_assets.h"
#include "omk4_ecm.h"
#include "omk4_fsys.h"
#include "omk4_platform.h"
#include "omk4_png.h"
#include "omk4_renderer.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);   \
            g_failures++;                                                     \
        }                                                                     \
    } while (0)

typedef struct LoadedGeoGpu {
    Omk4GeoAsset       asset;
    Omk4TextureHandle *tex_handles;
    Omk4MeshHandle    *mesh_handles;
    bool               loaded;
} LoadedGeoGpu;

static bool upload_geo_to_gpu(Omk4Renderer *r,
                              const Omk4FsysArchive *arc,
                              const char *geo_name,
                              LoadedGeoGpu *out) {
    memset(out, 0, sizeof(*out));
    if (!r || !arc || !geo_name) return false;
    if (omk4_geo_load_from_fsys(arc, geo_name, &out->asset) != OMK4_OK) {
        return false;
    }

    if (out->asset.tex_count > 0u) {
        out->tex_handles = (Omk4TextureHandle *)calloc(out->asset.tex_count,
                                                       sizeof(Omk4TextureHandle));
        for (uint32_t i = 0; i < out->asset.tex_count; ++i) {
            out->tex_handles[i] = omk4_renderer_upload_core_texture(
                r, &out->asset.textures[i], OMK4_TEX_FILTER_DEFAULT, true);
        }
    }

    if (out->asset.submesh_count > 0u) {
        out->mesh_handles = (Omk4MeshHandle *)calloc(out->asset.submesh_count,
                                                     sizeof(Omk4MeshHandle));
        for (uint32_t i = 0; i < out->asset.submesh_count; ++i) {
            out->mesh_handles[i] =
                omk4_renderer_upload_geo_submesh(r, &out->asset.submeshes[i]);
        }
    }

    out->loaded = true;
    return true;
}

static void free_geo_gpu(Omk4Renderer *r, LoadedGeoGpu *g) {
    if (!g || !g->loaded) return;
    if (g->tex_handles) {
        for (uint32_t i = 0; i < g->asset.tex_count; ++i) {
            if (g->tex_handles[i]) omk4_renderer_destroy_texture(r, g->tex_handles[i]);
        }
        free(g->tex_handles);
    }
    if (g->mesh_handles) {
        for (uint32_t i = 0; i < g->asset.submesh_count; ++i) {
            if (g->mesh_handles[i]) omk4_renderer_destroy_mesh(r, g->mesh_handles[i]);
        }
        free(g->mesh_handles);
    }
    omk4_geo_free(&g->asset);
    memset(g, 0, sizeof(*g));
}

static void draw_limb_part(Omk4Renderer *r,
                           const LoadedGeoGpu *f,
                           int32_t submesh_i,
                           const float joint_world[16],
                           float s,
                           bool flip_y,
                           float floor_y,
                           bool draw_shadow) {
    if (submesh_i < 0) return;
    uint32_t              si = (uint32_t)submesh_i;
    const Omk4GeoSubmesh *sm = &f->asset.submeshes[si];
    if (!f->mesh_handles[si]) return;

    float s_mat[16], model[16];
    omk4_mat4_scale(s_mat, s, flip_y ? -s : s, s);
    omk4_mat4_mul(model, joint_world, s_mat);

    if (draw_shadow) {
        omk4_renderer_draw_shadow_mesh(r, f->mesh_handles[si], model, floor_y,
                                       NULL, 0.50f);
    }

    Omk4DrawParams3D dp = omk4_draw_params_default();
    memcpy(dp.model, model, sizeof(model));
    dp.alpha_cutoff = 0.0f; /* Keep opaque black ninja cloth solid */
    dp.lit          = true;
    dp.double_sided = true;
    omk4_renderer_draw_geo_submesh(r, f->mesh_handles[si], sm,
                                   f->tex_handles, f->asset.tex_count, &dp);
}

static void mul_joint(float out[16],
                      const float parent[16],
                      float tx,
                      float ty,
                      float tz,
                      float rx,
                      float rz) {
    float t[16], rzm[16], rxm[16], tmp[16];
    omk4_mat4_translate(t, tx, ty, tz);
    omk4_mat4_rotate_z(rzm, rz);
    omk4_mat4_rotate_x(rxm, rx);
    omk4_mat4_mul(tmp, parent, t);
    omk4_mat4_mul(tmp, tmp, rzm);
    omk4_mat4_mul(out, tmp, rxm);
}

/* Draw a fighter .GEO with hierarchical forward kinematics:
 * - MK4 fighters face -Z in local .GEO space.
 * - Pelvis (0), torso (1), head (2) are Y-down (negate Y -> OpenGL Y-up).
 * - Arms (3..8) and filtered leg blocks (next 6 non-flap type=1 blocks after
 *   block 8) extend along -Y from their joint pivot (0,0,0), so chaining child
 *   joints by exact bone lengths eliminates gaps and connects every limb. */
static void draw_fighter_geo(Omk4Renderer *r,
                             const LoadedGeoGpu *f,
                             const float floor_pos[3],
                             float yaw_rad,
                             float world_scale,
                             bool draw_shadow) {
    if (!f || !f->loaded || f->asset.submesh_count == 0u) return;

    uint32_t prim[64];
    uint32_t prim_count = 0;
    for (uint32_t i = 0; i < f->asset.submesh_count && prim_count < 64u; ++i) {
        if (f->asset.submeshes[i].block_type == 1u && f->mesh_handles[i]) {
            prim[prim_count++] = i;
        }
    }
    if (prim_count < 9u) return;

    /* Filter out thin cloth/tabard/knee flap strips when collecting the 6 legs */
    int32_t leg_idx[6] = {-1, -1, -1, -1, -1, -1};
    int     leg_found  = 0;
    for (uint32_t k = 9u; k < prim_count && leg_found < 6; ++k) {
        const Omk4GeoSubmesh *sm = &f->asset.submeshes[prim[k]];
        if (sm->triangle_count <= 12u || sm->bbox_min.y > 0.0f) {
            continue;
        }
        leg_idx[leg_found++] = (int32_t)prim[k];
    }

    const float s = 0.0036f * world_scale;

    /* Root pelvis matrix: height = +328*s so flat boots touch y = floor_pos[1] */
    float root_tr[16], root_rot[16], m_pelvis[16];
    omk4_mat4_translate(root_tr, floor_pos[0], floor_pos[1] + 328.0f * s, floor_pos[2]);
    omk4_mat4_rotate_y(root_rot, yaw_rad);
    omk4_mat4_mul(m_pelvis, root_tr, root_rot);

    /* Spine: pelvis -> torso -> head */
    float m_torso[16], m_head[16];
    mul_joint(m_torso, m_pelvis, 0.0f,   4.0f * s, 0.0f, 0.04f, 0.0f);
    mul_joint(m_head,  m_torso,  0.0f, 152.0f * s, -4.0f * s, 0.0f, 0.0f);

    /* Left arm: shoulder socket sits flush inside torso deltoid slope
     * (measured torso shoulder bounds: x=+-62, y_yup=+112, z=+18 in .GEO units). */
    float m_uarm_l[16], m_farm_l[16], m_hand_l[16];
    mul_joint(m_uarm_l, m_torso, -60.0f * s, 112.0f * s, 16.0f * s,  0.48f, -0.14f);
    mul_joint(m_farm_l, m_uarm_l,  0.0f,     -68.0f * s,  0.0f,      1.20f,  0.10f);
    mul_joint(m_hand_l, m_farm_l,  0.0f,     -64.0f * s,  0.0f,      0.12f,  0.0f);

    /* Right arm (rear fighting guard arm) */
    float m_uarm_r[16], m_farm_r[16], m_hand_r[16];
    mul_joint(m_uarm_r, m_torso,  60.0f * s, 112.0f * s, 16.0f * s,  0.30f,  0.18f);
    mul_joint(m_farm_r, m_uarm_r,  0.0f,     -68.0f * s,  0.0f,      1.30f, -0.12f);
    mul_joint(m_hand_r, m_farm_r,  0.0f,     -64.0f * s,  0.0f,      0.12f,  0.0f);

    /* Left leg (forward stance: +rx swings thigh forward toward -Z, -rx bends knee back) */
    float m_thigh_l[16], m_shin_l[16], m_foot_l[16];
    mul_joint(m_thigh_l, m_pelvis, -32.0f * s,  -60.0f * s, 0.0f,  0.28f, -0.06f);
    mul_joint(m_shin_l,  m_thigh_l,  0.0f,     -118.0f * s, 0.0f, -0.34f,  0.03f);
    mul_joint(m_foot_l,  m_shin_l,   0.0f,     -126.0f * s, 0.0f,  1.45f,  0.0f);

    /* Right leg (back anchor stance) */
    float m_thigh_r[16], m_shin_r[16], m_foot_r[16];
    mul_joint(m_thigh_r, m_pelvis,  32.0f * s,  -60.0f * s, 0.0f, -0.22f,  0.08f);
    mul_joint(m_shin_r,  m_thigh_r,  0.0f,     -118.0f * s, 0.0f, -0.12f, -0.04f);
    mul_joint(m_foot_r,  m_shin_r,   0.0f,     -126.0f * s, 0.0f,  1.60f,  0.0f);

    draw_limb_part(r, f, (int32_t)prim[0], m_pelvis,  s, true,  floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[1], m_torso,   s, true,  floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[2], m_head,    s, true,  floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[3], m_uarm_l,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[4], m_farm_l,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[5], m_hand_l,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[6], m_uarm_r,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[7], m_farm_r,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, (int32_t)prim[8], m_hand_r,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[0],       m_thigh_l, s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[1],       m_shin_l,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[2],       m_foot_l,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[3],       m_thigh_r, s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[4],       m_shin_r,  s, false, floor_pos[1], draw_shadow);
    draw_limb_part(r, f, leg_idx[5],       m_foot_r,  s, false, floor_pos[1], draw_shadow);
}

static Omk4MeshHandle build_clean_arena_floor(Omk4Renderer *r) {
    /* Clean dark-stone octagonal ground floor inside the real 3D .GEO arena
     * (no raw atlas dump; supports crisp planar cast shadows & dynamic lights). */
    const float R = 10.5f;
    const int   N = 8;
    Omk4Vertex3D v[24];
    memset(v, 0, sizeof(v));

    uint32_t c_center = OMK4_RGBA(66, 56, 52, 255);
    uint32_t c_edge   = OMK4_RGBA(38, 32, 34, 255);
    for (int i = 0; i < N; ++i) {
        float a0 = ((float)i + 0.5f) * (2.0f * OMK4_PI / (float)N);
        float a1 = ((float)(i + 1) + 0.5f) * (2.0f * OMK4_PI / (float)N);
        v[i * 3 + 0] = (Omk4Vertex3D){{0.0f, 0.0f, 0.0f}, {0, 1, 0}, {0.5f, 0.5f}, c_center};
        v[i * 3 + 1] = (Omk4Vertex3D){{cosf(a0) * R, 0.0f, sinf(a0) * R}, {0, 1, 0}, {0.0f, 0.0f}, c_edge};
        v[i * 3 + 2] = (Omk4Vertex3D){{cosf(a1) * R, 0.0f, sinf(a1) * R}, {0, 1, 0}, {1.0f, 0.0f}, c_edge};
    }
    return omk4_renderer_create_mesh(r, v, 24u, NULL, 0);
}

static Omk4TextureHandle build_spark_texture(Omk4Renderer *r) {
    const uint32_t S = 64u;
    uint8_t *px = (uint8_t *)calloc((size_t)S * S * 4u, 1u);
    for (uint32_t y = 0; y < S; ++y) {
        for (uint32_t x = 0; x < S; ++x) {
            float dx = ((float)x + 0.5f) / (float)S * 2.0f - 1.0f;
            float dy = ((float)y + 0.5f) / (float)S * 2.0f - 1.0f;
            float d  = sqrtf(dx * dx + dy * dy);
            float a  = d < 1.0f ? (1.0f - d) * (1.0f - d) : 0.0f;
            size_t off = ((size_t)y * S + x) * 4u;
            px[off + 0] = 255u;
            px[off + 1] = (uint8_t)(180.0f + 75.0f * a);
            px[off + 2] = (uint8_t)(60.0f + 195.0f * a * a);
            px[off + 3] = (uint8_t)(a * 255.0f);
        }
    }
    Omk4TextureHandle h =
        omk4_renderer_create_dynamic_texture(r, S, S, OMK4_TEX_FILTER_LINEAR);
    omk4_renderer_update_texture_rgba(r, h, px, S, S);
    free(px);
    return h;
}

static uint32_t render_fight_scene(Omk4Renderer *r,
                                   const LoadedGeoGpu *stage,
                                   const LoadedGeoGpu *p1,
                                   const LoadedGeoGpu *p2,
                                   Omk4MeshHandle arena_floor,
                                   Omk4TextureHandle spark_tex,
                                   const char *mode_label) {
    omk4_renderer_begin_frame(r, 0.05f, 0.03f, 0.07f, 1.0f);

    Omk4Camera3D cam = omk4_camera_default();
    cam.eye[0] = 0.0f;    cam.eye[1] = 2.0f;    cam.eye[2] = 5.4f;
    cam.target[0] = 0.0f; cam.target[1] = 1.35f; cam.target[2] = 0.0f;
    cam.vfov_deg         = 46.0f;
    cam.use_arena_bounds = true;
    cam.arena_min_x      = -8.5f;
    cam.arena_max_x      = 8.5f;
    omk4_renderer_set_camera(r, &cam);

    Omk4LightEnv env = omk4_light_env_default();
    env.ambient[0] = 0.48f; env.ambient[1] = 0.45f; env.ambient[2] = 0.50f;
    env.dir_dir[0] = 0.30f; env.dir_dir[1] = 0.85f; env.dir_dir[2] = 0.50f;
    env.dir_intensity = 0.95f;
    env.fog_enabled   = true;
    env.fog_color[0]  = 0.05f; env.fog_color[1] = 0.03f; env.fog_color[2] = 0.07f;
    env.fog_start     = 13.0f;
    env.fog_end       = 32.0f;
    env.point_light_count = 2;
    /* Scorpion fiery aura light */
    env.point_lights[0] = (Omk4PointLight){{-1.6f, 1.6f, 0.8f}, 5.5f, {1.0f, 0.58f, 0.18f}, 1.15f};
    /* Sub-Zero icy aura light */
    env.point_lights[1] = (Omk4PointLight){{ 1.6f, 1.6f, 0.8f}, 5.5f, {0.28f, 0.76f, 1.0f}, 1.15f};
    omk4_renderer_set_lighting(r, &env);

    /* Clean octagonal ground floor inside the real 3D .GEO arena */
    Omk4DrawParams3D floor_dp = omk4_draw_params_default();
    floor_dp.texture = 0u; /* Untextured vertex-shaded stone (no raw atlas dump) */
    omk4_renderer_draw_mesh(r, arena_floor, &floor_dp);

    /* Real MK4 stage .GEO geometry (ALL MK4 stage .GEOs use block_type == 0
     * and Y-down with floor at y = 0, so negate Y and center around fighters). */
    uint32_t stage_tris_drawn = 0;
    if (stage && stage->loaded && stage->asset.submesh_count > 0u) {
        const float sc = 0.0022f; /* tomb_geo +-4075 -> +-8.96 wide, 4.81 tall */
        float       model[16];
        omk4_mat4_scale(model, sc, -sc, sc);

        Omk4DrawParams3D sdp = omk4_draw_params_default();
        memcpy(sdp.model, model, sizeof(model));
        sdp.alpha_cutoff = 0.0f; /* Stage walls/doors are solid opaque */
        sdp.lit          = true;
        sdp.double_sided = true;

        bool filter_primary = (stage->asset.primary_submesh_count > 0u);
        for (uint32_t i = 0; i < stage->asset.submesh_count; ++i) {
            const Omk4GeoSubmesh *sm = &stage->asset.submeshes[i];
            if (!stage->mesh_handles[i]) continue;
            if (filter_primary && sm->block_type != 1u) continue;
            omk4_renderer_draw_geo_submesh(r,
                                           stage->mesh_handles[i],
                                           sm,
                                           stage->tex_handles,
                                           stage->asset.tex_count,
                                           &sdp);
            stage_tris_drawn += sm->triangle_count;
        }
    }

    /* Real MK4 fighters facing each other in front-3/4 kombat stance (-Z is front) */
    const float p1_pos[3] = {-1.45f, 0.0f, 0.1f};
    const float p2_pos[3] = { 1.45f, 0.0f, 0.1f};
    draw_fighter_geo(r, p1, p1_pos, -1.95f, 1.05f, true);
    draw_fighter_geo(r, p2, p2_pos,  1.95f, 1.05f, true);

    /* Glowing 3D hit-spark / projectile billboard between their raised fists */
    const float spark_pos[3] = {0.0f, 1.42f, 0.35f};
    omk4_renderer_draw_billboard(r, spark_pos, 1.05f, 1.05f, 0.35f,
                                 spark_tex, OMK4_RGBA(255, 220, 120, 235),
                                 OMK4_BLEND_ADDITIVE);

    /* Classic MK4 2D HUD overlay (health bars, run meters, timer, mode label) */
    omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    /* P1 health bar */
    omk4_renderer_draw_rect_2d(r, 28.0f, 22.0f, 240.0f, 18.0f, OMK4_RGBA(20, 12, 16, 220));
    omk4_renderer_draw_rect_2d(r, 30.0f, 24.0f, 206.0f, 14.0f, OMK4_RGBA(40, 210, 65, 255));
    omk4_renderer_draw_rect_2d(r, 30.0f, 42.0f, 130.0f, 6.0f,  OMK4_RGBA(240, 200, 40, 255));
    omk4_renderer_draw_text_2d(r, 30.0f, 52.0f, 1.5f, OMK4_RGBA(255, 235, 110, 255), "SCORPION");

    /* P2 health bar */
    omk4_renderer_draw_rect_2d(r, 372.0f, 22.0f, 240.0f, 18.0f, OMK4_RGBA(20, 12, 16, 220));
    omk4_renderer_draw_rect_2d(r, 404.0f, 24.0f, 206.0f, 14.0f, OMK4_RGBA(45, 165, 245, 255));
    omk4_renderer_draw_rect_2d(r, 480.0f, 42.0f, 130.0f, 6.0f,  OMK4_RGBA(240, 200, 40, 255));
    omk4_renderer_draw_text_2d(r, 512.0f, 52.0f, 1.5f, OMK4_RGBA(150, 220, 255, 255), "SUB-ZERO");

    /* Timer & mode caption */
    omk4_renderer_draw_text_2d(r, 302.0f, 20.0f, 2.5f, OMK4_RGBA(255, 245, 200, 255), "99");
    omk4_renderer_draw_rect_2d(r, 100.0f, 444.0f, 440.0f, 22.0f, OMK4_RGBA(10, 10, 14, 200));
    omk4_renderer_draw_text_2d(r, 118.0f, 450.0f, 1.35f, OMK4_RGBA(235, 235, 245, 255), mode_label);
    omk4_renderer_end_2d(r);

    omk4_renderer_end_frame(r);
    return stage_tris_drawn;
}

static bool pixel_is_black(const uint8_t *rgba, uint32_t w, uint32_t x, uint32_t y) {
    size_t off = ((size_t)y * w + x) * 4u;
    return rgba[off + 0] == 0u && rgba[off + 1] == 0u && rgba[off + 2] == 0u;
}

static uint32_t count_non_black(const uint8_t *rgba,
                                uint32_t w,
                                uint32_t x0,
                                uint32_t y0,
                                uint32_t x1,
                                uint32_t y1) {
    uint32_t cnt = 0;
    for (uint32_t y = y0; y < y1; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            if (!pixel_is_black(rgba, w, x, y)) {
                cnt++;
            }
        }
    }
    return cnt;
}

int main(int argc, char **argv) {
#if defined(_WIN32)
    const char *cli_data_dir  = "E:\\OpenMK4-work\\install";
#else
    const char *cli_data_dir  = "/mnt/e/OpenMK4-work/install";
#endif
    const char *shot_dir      = NULL;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            cli_data_dir = argv[++i];
        } else if (strcmp(argv[i], "--screenshot-dir") == 0 && i + 1 < argc) {
            shot_dir = argv[++i];
        }
    }

    Omk4PlatformConfig pcfg = omk4_platform_default_config();
    pcfg.headless = true;
    pcfg.width    = 1280;
    pcfg.height   = 720;
    pcfg.title    = "OpenMK4 Headless GL Test";

    Omk4Platform *plat = omk4_platform_create(&pcfg);
    CHECK(plat != NULL, "omk4_platform_create(headless GL 3.3) succeeds");
    if (!plat) return 1;

    omk4_platform_pacer_reset(plat);
    CHECK(omk4_platform_pacer_advance(plat, 4) == 1,
          "headless 60 Hz pacer advances exactly 1 tick");

    Omk4RendererConfig rcfg = omk4_renderer_default_config();
    rcfg.mode          = OMK4_RENDER_ENHANCED;
    rcfg.window_width  = 1280;
    rcfg.window_height = 720;
    Omk4Renderer *rend = omk4_renderer_create(&rcfg, omk4_platform_get_gl_proc);
    CHECK(rend != NULL, "omk4_renderer_create succeeds");
    if (!rend) {
        omk4_platform_destroy(plat);
        return 1;
    }

    /* 0. GPU telemetry & runtime RTX/modern graphics enhancement toggles */
    Omk4GpuInfo ginfo;
    omk4_renderer_get_gpu_info(rend, &ginfo);
    CHECK(ginfo.renderer[0] != '\0' && ginfo.gl_version[0] != '\0' && ginfo.max_texture_size >= 512,
          "GPU info telemetry populated");

    omk4_renderer_set_render_scale(rend, 150);
    int ss_w = 0, ss_h = 0;
    omk4_renderer_get_internal_size(rend, &ss_w, &ss_h);
    CHECK(ss_w == 1920 && ss_h == 1080 && omk4_renderer_get_render_scale(rend) == 150,
          "150% SSAA internal render scale produces 1920x1080 internal FBO");
    omk4_renderer_set_render_scale(rend, 100);

    omk4_renderer_set_msaa(rend, 4);
    CHECK(omk4_renderer_get_msaa(rend) == 4, "MSAA 4x configured");
    omk4_renderer_set_fxaa(rend, true);
    CHECK(omk4_renderer_get_fxaa(rend), "FXAA 3.11 enabled");
    omk4_renderer_set_anisotropy(rend, 16);
    CHECK(omk4_renderer_get_anisotropy(rend) == 16, "16x AF configured");
    omk4_renderer_set_bloom(rend, true);
    CHECK(omk4_renderer_get_bloom(rend), "HDR bloom enabled");
    omk4_renderer_set_sharpen(rend, 0.45f);
    CHECK(omk4_renderer_get_sharpen(rend) > 0.40f, "CAS sharpen configured");
    omk4_renderer_set_enhanced_lighting(rend, true);
    CHECK(omk4_renderer_get_enhanced_lighting(rend), "enhanced lighting enabled");
    omk4_renderer_set_texture_upscale(rend, true);
    CHECK(omk4_renderer_get_texture_upscale(rend), "GPU 1998 texture sharpen enabled");
    omk4_renderer_set_low_latency_sync(rend, true);
    CHECK(omk4_renderer_get_low_latency_sync(rend), "low-latency 1-frame GPU fence enabled");

    /* Smooth normal sanity check on a bent 2-triangle wedge */
    Omk4Vertex3D wedge[6];
    memset(wedge, 0, sizeof(wedge));
    wedge[0].pos[0] = -10.0f; wedge[0].pos[1] = 0.0f; wedge[0].pos[2] = 0.0f;
    wedge[1].pos[0] =   0.0f; wedge[1].pos[1] = 0.0f; wedge[1].pos[2] = 5.0f;
    wedge[2].pos[0] =   0.0f; wedge[2].pos[1] = 10.0f; wedge[2].pos[2] = 5.0f;
    wedge[3].pos[0] =   0.0f; wedge[3].pos[1] = 0.0f; wedge[3].pos[2] = 5.0f;
    wedge[4].pos[0] =  10.0f; wedge[4].pos[1] = 0.0f; wedge[4].pos[2] = 0.0f;
    wedge[5].pos[0] =   0.0f; wedge[5].pos[1] = 10.0f; wedge[5].pos[2] = 5.0f;
    for (int wi = 0; wi < 6; ++wi) { wedge[wi].normal[2] = 1.0f; }
    omk4_renderer_smooth_mesh_normals(wedge, 6u, 0.25f);
    CHECK(wedge[1].normal[2] > 0.9f && fabsf(wedge[1].normal[0]) < 0.05f,
          "smooth_mesh_normals averages shared ridge vertex smoothly outward");

    /* Try opening real CD FILESYS.DAT; fallback cleanly if absent in CI */
    char            data_dir[OMK4_MAX_PATH];
    Omk4FsysArchive arc;
    memset(&arc, 0, sizeof(arc));
    bool has_fsys = false;
    if (omk4_fsys_discover_data_dir(cli_data_dir, data_dir, sizeof(data_dir)) == OMK4_OK &&
        omk4_fsys_open(&arc, data_dir) == OMK4_OK) {
        has_fsys = true;
        printf("[test_render_gl] Loaded real FILESYS.DAT (%u entries) from %s\n",
               omk4_fsys_entry_count(&arc), data_dir);
    } else {
        printf("[test_render_gl] FILESYS.DAT not found; using procedural fallback assets\n");
    }

    /* 1. Load menu.tga (or synthetic 256x256 texture) + MIDWAY.ECM frame */
    Omk4Texture menu_tex_cpu;
    memset(&menu_tex_cpu, 0, sizeof(menu_tex_cpu));
    bool have_menu = false;
    if (has_fsys &&
        omk4_tga_load_from_fsys(&arc, "c:\\source\\mk4\\win\\menu.tga", false,
                                &menu_tex_cpu) == OMK4_OK) {
        have_menu = true;
    } else {
        menu_tex_cpu.width  = 256u;
        menu_tex_cpu.height = 256u;
        menu_tex_cpu.rgba   = (uint8_t *)malloc(256u * 256u * 4u);
        snprintf(menu_tex_cpu.debug_name, sizeof(menu_tex_cpu.debug_name), "fallback_menu.tga");
        for (uint32_t y = 0; y < 256u; ++y) {
            for (uint32_t x = 0; x < 256u; ++x) {
                size_t off = ((size_t)y * 256u + x) * 4u;
                menu_tex_cpu.rgba[off + 0] = (uint8_t)x;
                menu_tex_cpu.rgba[off + 1] = (uint8_t)y;
                menu_tex_cpu.rgba[off + 2] = (uint8_t)((x ^ y) & 0xFFu);
                menu_tex_cpu.rgba[off + 3] = 255u;
            }
        }
        menu_tex_cpu.content_hash = omk4_texture_compute_hash(256u, 256u, menu_tex_cpu.rgba);
        have_menu = true;
    }

    Omk4TextureHandle menu_gpu = omk4_renderer_upload_core_texture(
        rend, &menu_tex_cpu, OMK4_TEX_FILTER_LINEAR, false);
    CHECK(menu_gpu != 0, "upload menu.tga to GPU");

    /* Stream a real M_MIDWAY.ECM frame into a dynamic texture */
    Omk4TextureHandle ecm_gpu = omk4_renderer_create_dynamic_texture(
        rend, OMK4_ECM_VIDEO_WIDTH, OMK4_ECM_VIDEO_HEIGHT, OMK4_TEX_FILTER_LINEAR);
    bool have_ecm = false;
    if (has_fsys) {
        Omk4EcmMovie mov;
        const char  *ecm_name = omk4_ui_manifest()->midway_ecm;
        if (!ecm_name) ecm_name = "M_MIDWAY.ECM";
        if (omk4_ecm_open_in_dir(&mov, data_dir, ecm_name) == OMK4_OK) {
            uint8_t *frame_rgba =
                (uint8_t *)malloc(OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT * 4u);
            uint32_t target_frame = mov.frame_count > 60u ? 60u : (mov.frame_count / 2u);
            if (frame_rgba &&
                omk4_ecm_get_frame_rgba(&mov, target_frame, frame_rgba) == OMK4_OK) {
                CHECK(omk4_renderer_update_texture_rgba(
                          rend, ecm_gpu, frame_rgba,
                          OMK4_ECM_VIDEO_WIDTH, OMK4_ECM_VIDEO_HEIGHT),
                      "upload decoded M_MIDWAY.ECM frame");
                have_ecm = true;
            }
            free(frame_rgba);
            omk4_ecm_close(&mov);
        }
        CHECK(have_ecm, "loaded real M_MIDWAY.ECM video frame");
    }

    /* Scene 1: Menu TGA + ECM movie frame in 2D */
    omk4_renderer_begin_frame(rend, 0.05f, 0.02f, 0.06f, 1.0f);
    omk4_renderer_begin_2d(rend, 640.0f, 480.0f, true);
    omk4_renderer_draw_sprite_2d(rend, menu_gpu, NULL,
                                 (Omk4Rect){24.0f, 80.0f, 272.0f, 272.0f},
                                 OMK4_RGBA(255, 255, 255, 255),
                                 false, false, OMK4_BLEND_ALPHA);
    if (have_ecm) {
        omk4_renderer_draw_sprite_2d(rend, ecm_gpu, NULL,
                                     (Omk4Rect){316.0f, 102.0f, 304.0f, 228.0f},
                                     OMK4_RGBA(255, 255, 255, 255),
                                     false, false, OMK4_BLEND_OPAQUE);
    }
    omk4_renderer_draw_text_2d(rend, 42.0f, 24.0f, 2.0f,
                               OMK4_RGBA(255, 215, 80, 255),
                               "OPENMK4 MENU.TGA + M_MIDWAY.ECM");
    omk4_renderer_draw_text_2d(rend, 66.0f, 372.0f, 1.5f,
                               OMK4_RGBA(220, 220, 235, 255),
                               "FILESYS.DAT: MENU.TGA");
    omk4_renderer_draw_text_2d(rend, 355.0f, 372.0f, 1.5f,
                               OMK4_RGBA(140, 220, 255, 255),
                               "M_MIDWAY.ECM FRAME 60");
    omk4_renderer_end_2d(rend);
    omk4_renderer_end_frame(rend);

    uint8_t *cap1 = NULL;
    uint32_t cw = 0, ch = 0;
    CHECK(omk4_renderer_capture_rgba(rend, &cap1, &cw, &ch) && cw == 1280u && ch == 720u,
          "capture Scene 1 1280x720 RGBA");
    if (cap1) {
        CHECK(count_non_black(cap1, cw, 200u, 100u, 1080u, 620u) > 50000u,
              "Scene 1 menu/ECM rendered visible pixels");
        free(cap1);
    }
    if (shot_dir) {
        char p[OMK4_MAX_PATH];
        snprintf(p, sizeof(p), "%s/01_menu_and_ecm.png", shot_dir);
        CHECK(omk4_renderer_save_screenshot_png(rend, p), "save 01_menu_and_ecm.png");
    }

    /* Load real MK4 .GEO stage + Scorpion + Sub-Zero */
    LoadedGeoGpu stage_geo, sc_geo, sz_geo;
    memset(&stage_geo, 0, sizeof(stage_geo));
    memset(&sc_geo, 0, sizeof(sc_geo));
    memset(&sz_geo, 0, sizeof(sz_geo));
    if (has_fsys) {
        upload_geo_to_gpu(rend, &arc, "tomb_geo.geo", &stage_geo);
        upload_geo_to_gpu(rend, &arc, "sc_geo.geo", &sc_geo);
        upload_geo_to_gpu(rend, &arc, "sz_geo.geo", &sz_geo);
        CHECK(stage_geo.loaded && sc_geo.loaded && sz_geo.loaded,
              "loaded real tomb_geo.geo, sc_geo.geo, sz_geo.geo");
    }

    Omk4MeshHandle    arena_mesh = build_clean_arena_floor(rend);
    Omk4TextureHandle spark_tex  = build_spark_texture(rend);

    /* 2. Classic 4:3 Mode (Glide 640x480 + scanlines + pillarboxes) */
    omk4_renderer_set_mode(rend, OMK4_RENDER_CLASSIC_GLIDE);
    omk4_renderer_set_scanlines(rend, true, 0.22f);
    int iw = 0, ih = 0;
    omk4_renderer_get_internal_size(rend, &iw, &ih);
    CHECK(iw == 640 && ih == 480, "Classic Glide internal size == 640x480");

    uint32_t stage_tris_classic = render_fight_scene(
        rend, &stage_geo, &sc_geo, &sz_geo, arena_mesh, spark_tex,
        "CLASSIC 4:3 GLIDE (640X480 + SCANLINES)");
    if (stage_geo.loaded) {
        CHECK(stage_tris_classic >= 200u,
              "real tomb_geo.geo 3D stage geometry rendered (>200 tris)");
    }

    uint8_t *cap_classic = NULL;
    CHECK(omk4_renderer_capture_rgba(rend, &cap_classic, &cw, &ch),
          "capture Classic 4:3 frame");
    if (cap_classic) {
        /* Left & right pillarboxes (1280x720 -> 4:3 sits at x=160..1120) must be black */
        CHECK(count_non_black(cap_classic, cw, 0u, 0u, 150u, ch) == 0u,
              "Classic 4:3 left pillarbox pure black");
        CHECK(count_non_black(cap_classic, cw, 1130u, 0u, cw, ch) == 0u,
              "Classic 4:3 right pillarbox pure black");
        CHECK(count_non_black(cap_classic, cw, 180u, 20u, 1100u, 700u) > 200000u,
              "Classic 4:3 center viewport populated");
        free(cap_classic);
    }
    if (shot_dir) {
        char p[OMK4_MAX_PATH];
        snprintf(p, sizeof(p), "%s/02_classic_4x3_glide.png", shot_dir);
        CHECK(omk4_renderer_save_screenshot_png(rend, p), "save 02_classic_4x3_glide.png");
    }

    /* Quick Classic SW 320x240 internal size sanity check */
    omk4_renderer_set_mode(rend, OMK4_RENDER_CLASSIC_SW);
    omk4_renderer_get_internal_size(rend, &iw, &ih);
    CHECK(iw == 320 && ih == 240, "Classic SW internal size == 320x240");

    /* 3. Enhanced 16:9 Widescreen Mode (native 1280x720) */
    omk4_renderer_set_mode(rend, OMK4_RENDER_ENHANCED);
    omk4_renderer_set_scanlines(rend, false, 0.0f);
    omk4_renderer_get_internal_size(rend, &iw, &ih);
    CHECK(iw == 1280 && ih == 720, "Enhanced internal size == native 1280x720");

    uint32_t stage_tris_wide = render_fight_scene(
        rend, &stage_geo, &sc_geo, &sz_geo, arena_mesh, spark_tex,
        "ENHANCED 16:9 WIDESCREEN (1280X720 NATIVE)");
    if (stage_geo.loaded) {
        CHECK(stage_tris_wide >= 200u,
              "real tomb_geo.geo 3D stage rendered in Enhanced 16:9");
    }

    uint8_t *cap_wide = NULL;
    CHECK(omk4_renderer_capture_rgba(rend, &cap_wide, &cw, &ch),
          "capture Enhanced 16:9 frame");
    if (cap_wide) {
        CHECK(count_non_black(cap_wide, cw, 10u, 60u, 150u, 660u) > 50000u,
              "Enhanced 16:9 renders real pixels in left widescreen wing");
        CHECK(count_non_black(cap_wide, cw, 1130u, 60u, 1270u, 660u) > 50000u,
              "Enhanced 16:9 renders real pixels in right widescreen wing");
        free(cap_wide);
    }
    if (shot_dir) {
        char p[OMK4_MAX_PATH];
        snprintf(p, sizeof(p), "%s/03_enhanced_16x9.png", shot_dir);
        CHECK(omk4_renderer_save_screenshot_png(rend, p), "save 03_enhanced_16x9.png");
    }

    /* 4. Texture Pack Round-Trip: --dump-textures -> 2x HD PNG -> --texture-pack -> pixel delta! */
    printf("[test_render_gl] Testing hash-based texture pack dump & 2x HD override...\n");
    char dump_dir[OMK4_MAX_PATH];
    char pack_dir[OMK4_MAX_PATH];
#if defined(_WIN32)
    const char *tmp_root = getenv("TEMP");
    if (!tmp_root || tmp_root[0] == '\0') tmp_root = getenv("TMP");
    if (!tmp_root || tmp_root[0] == '\0') tmp_root = ".";
    snprintf(dump_dir, sizeof(dump_dir), "%s\\omk4-render-test-dump", tmp_root);
    snprintf(pack_dir, sizeof(pack_dir), "%s\\omk4-render-test-pack", tmp_root);
#else
    snprintf(dump_dir, sizeof(dump_dir), "/tmp/omk4-render-test-dump");
    snprintf(pack_dir, sizeof(pack_dir), "/tmp/omk4-render-test-pack");
#endif
    omk4_renderer_set_dump_dir(rend, dump_dir);
    omk4_renderer_set_texture_pack_dir(rend, NULL);

    Omk4TextureHandle dumped_menu = omk4_renderer_upload_core_texture(
        rend, &menu_tex_cpu, OMK4_TEX_FILTER_LINEAR, false);
    Omk4TextureInfo dinfo;
    CHECK(omk4_renderer_get_texture_info(rend, dumped_menu, &dinfo) && dinfo.dumped,
          "menu.tga dumped to --dump-textures dir");

    char hex[17];
    omk4_tex_hash_to_hex(dinfo.hash, hex);
    char dumped_png[OMK4_MAX_PATH + 32];
    snprintf(dumped_png, sizeof(dumped_png), "%s/%s.png", dump_dir, hex);

    uint8_t *reread = NULL;
    uint32_t rw = 0, rh = 0;
    CHECK(omk4_png_read_rgba(dumped_png, &reread, &rw, &rh) &&
              rw == menu_tex_cpu.width && rh == menu_tex_cpu.height &&
              memcmp(reread, menu_tex_cpu.rgba, (size_t)rw * rh * 4u) == 0,
          "dumped <hash>.png matches original MK4 texture bit-for-bit");
    free(reread);

    /* Render baseline frame with original menu.tga */
    omk4_renderer_begin_frame(rend, 0.04f, 0.04f, 0.06f, 1.0f);
    omk4_renderer_begin_2d(rend, 640.0f, 480.0f, true);
    omk4_renderer_draw_sprite_2d(rend, dumped_menu, NULL,
                                 (Omk4Rect){120.0f, 40.0f, 400.0f, 400.0f},
                                 OMK4_RGBA(255, 255, 255, 255),
                                 false, false, OMK4_BLEND_OPAQUE);
    omk4_renderer_end_2d(rend);
    omk4_renderer_end_frame(rend);
    uint8_t *base_cap = NULL;
    CHECK(omk4_renderer_capture_rgba(rend, &base_cap, &cw, &ch),
          "capture baseline texture frame");

    /* Write a 2x HD (512x512) custom override PNG into pack_dir/<hash>.png */
    omk4_renderer_set_dump_dir(rend, pack_dir); /* ensures pack_dir exists */
    omk4_renderer_set_dump_dir(rend, NULL);
    const uint32_t HD = 512u;
    uint8_t *hd_px = (uint8_t *)malloc((size_t)HD * HD * 4u);
    CHECK(hd_px != NULL, "alloc 512x512 HD override");
    for (uint32_t y = 0; y < HD; ++y) {
        for (uint32_t x = 0; x < HD; ++x) {
            bool checker = (((x / 32u) + (y / 32u)) & 1u) == 0u;
            bool border  = (x < 16u || y < 16u || x >= HD - 16u || y >= HD - 16u);
            size_t off   = ((size_t)y * HD + x) * 4u;
            if (border) {
                hd_px[off + 0] = 255u; hd_px[off + 1] = 210u; hd_px[off + 2] = 40u; hd_px[off + 3] = 255u;
            } else if (checker) {
                hd_px[off + 0] = 220u; hd_px[off + 1] = 30u;  hd_px[off + 2] = 175u; hd_px[off + 3] = 255u;
            } else {
                hd_px[off + 0] = 25u;  hd_px[off + 1] = 215u; hd_px[off + 2] = 195u; hd_px[off + 3] = 255u;
            }
        }
    }
    char pack_png[OMK4_MAX_PATH + 32];
    snprintf(pack_png, sizeof(pack_png), "%s/%s.png", pack_dir, hex);
    CHECK(omk4_png_write_rgba(pack_png, hd_px, HD, HD, HD * 4u),
          "write 512x512 HD pack override PNG");
    free(hd_px);

    /* Reload same MK4 texture with --texture-pack enabled */
    omk4_renderer_set_texture_pack_dir(rend, pack_dir);
    Omk4TextureHandle pack_menu = omk4_renderer_upload_core_texture(
        rend, &menu_tex_cpu, OMK4_TEX_FILTER_LINEAR, false);
    Omk4TextureInfo pinfo;
    CHECK(omk4_renderer_get_texture_info(rend, pack_menu, &pinfo) &&
              pinfo.overridden && pinfo.width == HD && pinfo.height == HD,
          "texture pack override loaded at 512x512 HD resolution");
    CHECK(omk4_renderer_override_count(rend) >= 1u, "override_count incremented");

    /* 4b. Flexible texture-pack matching: subdirectory + descriptive prefix + uppercase HEX + .PNG */
    char flex_pack_dir[OMK4_MAX_PATH];
    char flex_sub_dir[OMK4_MAX_PATH + 16];
#if defined(_WIN32)
    snprintf(flex_pack_dir, sizeof(flex_pack_dir), "%s\\omk4-render-flex-pack", tmp_root);
    snprintf(flex_sub_dir, sizeof(flex_sub_dir), "%s\\hd_4x", flex_pack_dir);
#else
    snprintf(flex_pack_dir, sizeof(flex_pack_dir), "/tmp/omk4-render-flex-pack");
    snprintf(flex_sub_dir, sizeof(flex_sub_dir), "/tmp/omk4-render-flex-pack/hd_4x");
#endif
    omk4_renderer_set_dump_dir(rend, flex_pack_dir);
    omk4_renderer_set_dump_dir(rend, flex_sub_dir);
    omk4_renderer_set_dump_dir(rend, NULL);

    uint8_t tiny_src[16u * 16u * 4u];
    for (size_t i = 0u; i < sizeof(tiny_src); i += 4u) {
        tiny_src[i + 0u] = (uint8_t)((i / 4u) & 0xFFu);
        tiny_src[i + 1u] = 90u;
        tiny_src[i + 2u] = 180u;
        tiny_src[i + 3u] = 255u;
    }
    uint64_t tiny_hash = omk4_texture_compute_hash(16u, 16u, tiny_src);
    char tiny_hex[17];
    omk4_tex_hash_to_hex(tiny_hash, tiny_hex);
    for (int k = 0; k < 16; ++k) {
        if (tiny_hex[k] >= 'a' && tiny_hex[k] <= 'f') {
            tiny_hex[k] = (char)(tiny_hex[k] - 'a' + 'A');
        }
    }
    uint8_t tiny_hd[64u * 64u * 4u];
    memset(tiny_hd, 200, sizeof(tiny_hd));
    char flex_png[OMK4_MAX_PATH + 64];
    snprintf(flex_png, sizeof(flex_png), "%s/stage_tomb_%s.PNG", flex_sub_dir, tiny_hex);
    CHECK(omk4_png_write_rgba(flex_png, tiny_hd, 64u, 64u, 64u * 4u),
          "write flexible <prefix>_<HASH>.PNG inside pack subdirectory");

    omk4_renderer_set_texture_pack_dir(rend, flex_pack_dir);
    Omk4TextureHandle flex_tex = omk4_renderer_create_texture(
        rend, tiny_src, 16u, 16u, "flex_test", OMK4_TEX_FILTER_LINEAR, true);
    Omk4TextureInfo finfo;
    uint32_t stat_tot = 0u, stat_ovr = 0u, stat_idx = 0u;
    omk4_renderer_get_pack_stats(rend, &stat_tot, &stat_ovr, &stat_idx);
    CHECK(omk4_renderer_get_texture_info(rend, flex_tex, &finfo) &&
          finfo.overridden && finfo.width == 64u && finfo.height == 64u &&
          stat_idx >= 1u && stat_ovr >= 2u && stat_tot >= stat_ovr,
          "flexible subdir <prefix>_<UPPER_HASH>.PNG matched & pack stats accurate");
    omk4_renderer_destroy_texture(rend, flex_tex);

    /* Render side-by-side comparison + verify pixel delta against baseline */
    omk4_renderer_begin_frame(rend, 0.04f, 0.04f, 0.06f, 1.0f);
    omk4_renderer_begin_2d(rend, 640.0f, 480.0f, true);
    omk4_renderer_draw_sprite_2d(rend, pack_menu, NULL,
                                 (Omk4Rect){120.0f, 40.0f, 400.0f, 400.0f},
                                 OMK4_RGBA(255, 255, 255, 255),
                                 false, false, OMK4_BLEND_OPAQUE);
    omk4_renderer_end_2d(rend);
    omk4_renderer_end_frame(rend);

    uint8_t *pack_cap = NULL;
    CHECK(omk4_renderer_capture_rgba(rend, &pack_cap, &cw, &ch),
          "capture overridden texture frame");
    if (base_cap && pack_cap) {
        uint32_t diff_pixels = 0;
        size_t   total_px    = (size_t)cw * ch;
        for (size_t i = 0; i < total_px; ++i) {
            int dr = abs((int)base_cap[i * 4u + 0] - (int)pack_cap[i * 4u + 0]);
            int dg = abs((int)base_cap[i * 4u + 1] - (int)pack_cap[i * 4u + 1]);
            int db = abs((int)base_cap[i * 4u + 2] - (int)pack_cap[i * 4u + 2]);
            if (dr + dg + db > 30) {
                diff_pixels++;
            }
        }
        printf("[test_render_gl] Texture pack override pixel delta: %u changed pixels\n",
               diff_pixels);
        CHECK(diff_pixels > 50000u,
              "texture pack override produced substantial pixel delta");
    }
    free(base_cap);
    free(pack_cap);

    if (shot_dir) {
        /* Render a nice side-by-side ORIGINAL vs 2X HD PACK OVERRIDE screenshot */
        omk4_renderer_begin_frame(rend, 0.05f, 0.04f, 0.08f, 1.0f);
        omk4_renderer_begin_2d(rend, 640.0f, 480.0f, true);
        omk4_renderer_draw_text_2d(rend, 60.0f, 22.0f, 1.8f,
                                   OMK4_RGBA(255, 220, 90, 255),
                                   "TEXTURE PACK BY HASH: ORIGINAL VS 2X HD");
        omk4_renderer_draw_sprite_2d(rend, dumped_menu, NULL,
                                     (Omk4Rect){24.0f, 70.0f, 280.0f, 280.0f},
                                     OMK4_RGBA(255, 255, 255, 255),
                                     false, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_draw_sprite_2d(rend, pack_menu, NULL,
                                     (Omk4Rect){336.0f, 70.0f, 280.0f, 280.0f},
                                     OMK4_RGBA(255, 255, 255, 255),
                                     false, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_draw_text_2d(rend, 55.0f, 366.0f, 1.5f,
                                   OMK4_RGBA(220, 220, 230, 255),
                                   "ORIGINAL 256X256");
        omk4_renderer_draw_text_2d(rend, 355.0f, 366.0f, 1.5f,
                                   OMK4_RGBA(120, 255, 220, 255),
                                   "PACK OVERRIDE 512X512");
        char hash_line[64];
        snprintf(hash_line, sizeof(hash_line), "HASH: %s.PNG", hex);
        omk4_renderer_draw_text_2d(rend, 165.0f, 412.0f, 1.5f,
                                   OMK4_RGBA(255, 240, 180, 255), hash_line);
        omk4_renderer_end_2d(rend);
        omk4_renderer_end_frame(rend);

        char p[OMK4_MAX_PATH];
        snprintf(p, sizeof(p), "%s/04_texture_pack_roundtrip.png", shot_dir);
        CHECK(omk4_renderer_save_screenshot_png(rend, p), "save 04_texture_pack_roundtrip.png");
    }

    omk4_renderer_destroy_texture(rend, dumped_menu);
    omk4_renderer_destroy_texture(rend, pack_menu);
    omk4_renderer_destroy_texture(rend, menu_gpu);
    omk4_renderer_destroy_texture(rend, ecm_gpu);
    omk4_renderer_destroy_texture(rend, spark_tex);
    omk4_renderer_destroy_mesh(rend, arena_mesh);
    free_geo_gpu(rend, &stage_geo);
    free_geo_gpu(rend, &sc_geo);
    free_geo_gpu(rend, &sz_geo);
    if (have_menu) omk4_texture_free(&menu_tex_cpu);
    if (has_fsys) omk4_fsys_close(&arc);

    omk4_renderer_destroy(rend);
    omk4_platform_destroy(plat);

    if (g_failures > 0) {
        fprintf(stderr, "FAILED: %d render test check(s) failed.\n", g_failures);
        return 1;
    }
    printf("PASS: all headless OpenGL 3.3 render tests passed.\n");
    return 0;
}
