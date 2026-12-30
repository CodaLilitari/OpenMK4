/*
 * OpenMK4 — Standalone Game Application
 *
 * Ties together:
 *   - omk4_core     (FILESYS.DAT, ESF, ECM, GEO/TGA/AP0+AP1 assets, config, CD-DA)
 *   - omk4_platform (SDL3 window/GL3.3/headless, 60 Hz pacer, rebindable input, 32-voice audio)
 *   - omk4_render   (OpenGL 3.3 Core Classic/Glide/Enhanced renderer + hash texture packs)
 *   - omk4_sim      (100% deterministic 64-bit MK4 simulation + trace replay/dumper)
 *   - omk4_net      (Deterministic controller-only UDP rollback netcode)
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_game.h"
#include "omk4_port_game.h"
#include "port/engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OMK4_BUILD_IDENTITY  UINT64_C(0x4F4D4B3450483401) /* "OMK4PH4\x01" */
#define OMK4_ESF_CACHE_SIZE  2200u
#define OMK4_GEO_MAX_BATCHES 64u
#define OMK4_FP_TO_F(v)      ((float)(v) / 65536.0f)

typedef struct Omk4GpuBatch {
    Omk4MeshHandle mesh;
    uint16_t       tex_page;
    uint16_t       submesh_idx;
    uint16_t       block_type;
    uint16_t       anim_group_id;
    uint16_t       anim_frame_idx;
    uint16_t       anim_group_len;
    uint32_t       tri_count;
    Omk4Vec3       bbox_min;
    Omk4Vec3       bbox_max;
} Omk4GpuBatch;

typedef struct Omk4GpuGeo {
    bool               loaded;
    bool               attempted;
    char               filename[64];
    uint32_t           tex_count;
    Omk4TextureHandle *textures;
    bool               has_native_floor;
    uint16_t           floor_tex_page;
    float              floor_uv[4]; /* u0, v0, u1, v1 inside textures[floor_tex_page] */
    Omk4MeshHandle     fallback_floor_mesh;
    uint32_t           batch_count;
    Omk4GpuBatch      *batches;
    uint32_t           submesh_count;
    uint32_t           primary_submesh_count;
    Omk4Vec3           bbox_min;
    Omk4Vec3           bbox_max;
    /* Measured MK4-space joint sockets (derived from Pelvis/Torso vertices). */
    bool               sockets_valid;
    Omk4Vec3           neck_pos;
    Omk4Vec3           shoulder_l_pos;
    Omk4Vec3           hip_l_pos;
    /* 2D sprite blocks copied from the .GEO (Omk4GeoSprite, block-table order). */
    uint32_t           sprite_count;
    Omk4GeoSprite     *sprites;
} Omk4GpuGeo;

typedef struct Omk4VfxTrail {
    float    l_hand[12][3];
    float    r_hand[12][3];
    float    waist[12][3];
    uint32_t count;
    uint32_t head;
    uint32_t last_frame;
    int32_t  last_fighter_id;
} Omk4VfxTrail;

struct Omk4Game {
    Omk4GameLaunchOpts opts;
    Omk4Config         cfg;
    char               cfg_path[OMK4_MAX_PATH];
    char               pref_dir[OMK4_MAX_PATH];

    /* Core data sources */
    Omk4FsysArchive    fsys;
    bool               has_fsys;
    Omk4AnimPack       anim_pack;
    bool               has_anim_pack;
    Omk4CdMusic        cd_music;
    bool               has_cd_music;

    /* Asset Setup GUI & Graphics Settings GUI state (application layer;
     * never touches deterministic Omk4SimState hashes). */
    bool               asset_setup_open;
    bool               asset_setup_manual_edit;
    int                asset_setup_cursor;
    bool               graphics_menu_open;
    int                graphics_menu_cursor;
    uint32_t           prev_gfx_menu_mask;
    uint32_t           prev_mouse_buttons;
    uint32_t           prev_setup_menu_mask;
    Omk4ImportProbe    setup_probe;
    char               setup_manual_buf[OMK4_MAX_PATH];
    char               setup_status_msg[256];
    bool               setup_status_is_error;
    bool               setup_dialog_pending;
    bool               gold_dialog_pending, prototype_dialog_pending;

    Omk4Thread        *import_thread;
    Omk4Mutex         *import_mutex;
    bool               import_active;
    bool               import_cancel_requested;
    bool               import_finished;
    Omk4Result         import_result;
    uint32_t           import_files_done;
    uint32_t           import_files_total;
    uint64_t           import_bytes_done;
    uint64_t           import_bytes_total;
    char               import_cur_file[64];
    char               import_src_path[OMK4_MAX_PATH];
    char               import_dest_dir[OMK4_MAX_PATH];
    char               import_out_data_dir[OMK4_MAX_PATH];
    char               import_out_cue_path[OMK4_MAX_PATH];
    Omk4ImportProbe    import_out_probe;

    /* Platform & Renderer */
    Omk4Platform      *platform;
    Omk4Input         *input;
    Omk4Audio         *audio;
    Omk4Renderer      *renderer;

    /* Deterministic simulation */
    Omk4SimState       sim;
    uint64_t           last_hash;

    /* Rollback netcode */
    Omk4NetSession    *net;
    bool               rollback_in_progress;

    /* Trace replay & dumper */
    Omk4TraceReplay    replay;
    bool               has_replay;
    uint32_t           trace_mismatches;
    Omk4TraceDumper    dumper;
    bool               has_dumper;

    /* Audio state */
    Omk4SoundHandle    esf_cache[OMK4_ESF_CACHE_SIZE];
    uint8_t            esf_tried[OMK4_ESF_CACHE_SIZE];
    int32_t            playing_cd_track;

    /* ECM movie streaming state */
    Omk4EcmMovie       ecm;
    bool               ecm_open;
    char               ecm_loaded_name[32];
    int32_t            ecm_last_decoded_frame;
    int32_t            ecm_last_audio_group;
    Omk4TextureHandle  movie_tex;
    uint8_t           *movie_rgba_buf;

    /* Cached GPU assets decoded from real FILESYS.DAT */
    Omk4TextureHandle  menu_bg_tex;
    Omk4GpuGeo         skbgnd_geo;
    Omk4GpuGeo         shared_geo;
    Omk4GpuGeo         share2_geo;
    Omk4GpuGeo         mk4font_geo;
    Omk4GpuGeo         cliff_geo;
    Omk4GpuGeo         logo_geo;
    Omk4GpuGeo         select_geo;
    Omk4GpuGeo         vs_geo;
    Omk4GpuGeo         ladder_geo;
    Omk4GpuGeo         stage_geos[OMK4_STAGE_COUNT];
    Omk4GpuGeo         fighter_geos[OMK4_FIGHTER_COUNT][3];
    Omk4GpuGeo         portrait_geos[OMK4_FIGHTER_COUNT];

    /* Purely visual renderer-side fighter motion trails (Sub-Zero frost vapor, etc.;
     * never read by Omk4SimState so determinism hashes stay bit-identical). */
    Omk4VfxTrail       vfx_trails[2];

    /* Shared primitive GPU meshes & procedural soft VFX sprite textures */
    Omk4MeshHandle     floor_mesh;
    Omk4MeshHandle     box_mesh;
    Omk4MeshHandle     rock_mesh;
    Omk4TextureHandle  vfx_glow_tex;
    Omk4TextureHandle  vfx_spark_tex;
    Omk4TextureHandle  vfx_blood_tex;

    /* The 1998 game itself, ported. While it plays, `sim` stands still. */
    Omk4PortGame      *port;
    uint64_t           port_frames;
    bool               port_enter; /* --port-keys holds the Enter key */
    bool               late;       /* more frames are due, so this one need not be drawn */
    char               port_kept[OMK4_MAX_PATH];

    /* Runtime UI toggles */
    bool               show_debug_hud;
    bool               screenshot_saved;
    uint64_t           frames_rendered;
};

/* ---- GPU .GEO Upload & Free ---- */

static void gpu_geo_destroy(Omk4Renderer *r, Omk4GpuGeo *g)
{
    if (!g) return;
    if (r) {
        for (uint32_t i = 0u; i < g->tex_count; i++) {
            if (g->textures[i]) omk4_renderer_destroy_texture(r, g->textures[i]);
        }
        if (g->fallback_floor_mesh) {
            omk4_renderer_destroy_mesh(r, g->fallback_floor_mesh);
        }
        for (uint32_t i = 0u; i < g->batch_count; i++) {
            if (g->batches[i].mesh) omk4_renderer_destroy_mesh(r, g->batches[i].mesh);
        }
    }
    free(g->textures);
    free(g->batches);
    free(g->sprites);
    memset(g, 0, sizeof(*g));
}

/* Locate the cleanest stone/ground 64x64 UV sub-rectangle inside a stage .GEO's real
 * texture pages WITHOUT creating any synthetic cropped texture! That way overriding the
 * original .GEO texture pages in a hash texture pack automatically upgrades 100% of the
 * stage (walls, props, AND fallback floor) with ZERO unmatched synthetic hashes. */
static bool find_stage_floor_uv_rect(const Omk4GeoAsset *geo,
                                     const char *geo_filename,
                                     uint16_t *out_page,
                                     float out_uv[4])
{
    if (!geo || geo->tex_count == 0u || !geo->textures) return false;

    uint32_t best_page = 0u;
    uint32_t best_x = 0u;
    uint32_t best_y = 0u;
    bool found = false;

    if (strcmp(geo_filename, "tomb_geo.geo") == 0 && geo->tex_count > 2u &&
        geo->textures[2].rgba && geo->textures[2].width >= 204u && geo->textures[2].height >= 76u) {
        best_page = 2u;
        best_x = 136u;
        best_y = 10u;
        found = true;
    } else {
        double best_score = -1e18;
        for (uint32_t p = 0u; p < geo->tex_count; p++) {
            const Omk4Texture *tx = &geo->textures[p];
            if (!tx->rgba || tx->width < 64u || tx->height < 64u) continue;
            for (uint32_t y0 = 0u; y0 + 64u <= tx->height; y0 += 32u) {
                for (uint32_t x0 = 0u; x0 + 64u <= tx->width; x0 += 32u) {
                    uint32_t transp = 0u;
                    uint32_t magenta = 0u;
                    uint32_t bright_fx = 0u;
                    double sum_l = 0.0;
                    double sum_l2 = 0.0;
                    double sum_sat = 0.0;
                    for (uint32_t dy = 0u; dy < 64u; dy += 2u) {
                        for (uint32_t dx = 0u; dx < 64u; dx += 2u) {
                            const uint8_t *px = &tx->rgba[((size_t)(y0 + dy) * tx->width + (size_t)(x0 + dx)) * 4u];
                            if (px[3] < 128u || (px[0] < 6u && px[1] < 6u && px[2] < 6u)) {
                                transp++;
                                continue;
                            }
                            double lum = 0.299 * px[0] + 0.587 * px[1] + 0.114 * px[2];
                            int mx = px[0] > px[1] ? (px[0] > px[2] ? px[0] : px[2])
                                                   : (px[1] > px[2] ? px[1] : px[2]);
                            int mn = px[0] < px[1] ? (px[0] < px[2] ? px[0] : px[2])
                                                   : (px[1] < px[2] ? px[1] : px[2]);
                            sum_l += lum;
                            sum_l2 += lum * lum;
                            sum_sat += (double)(mx - mn);
                            if (px[0] > 75u && px[2] > 75u && px[1] + 40u < px[0] && px[1] + 40u < px[2]) {
                                magenta++;
                            }
                            if (lum > 195.0) {
                                bright_fx++;
                            }
                        }
                    }
                    uint32_t samples = 32u * 32u;
                    uint32_t valid = samples - transp;
                    if (valid < (samples * 9u) / 10u) continue;
                    double mean_l = sum_l / (double)valid;
                    double var_l = (sum_l2 / (double)valid) - (mean_l * mean_l);
                    double std_l = (var_l > 0.0) ? sqrt(var_l) : 0.0;
                    double mean_sat = sum_sat / (double)valid;
                    double score = 100.0
                                 - fabs(mean_l - 80.0) * 0.75
                                 + (std_l > 35.0 ? 35.0 : std_l) * 1.1
                                 - mean_sat * 1.05
                                 - (double)transp * 4.0
                                 - (double)magenta * 8.0
                                 - (double)bright_fx * 3.5;
                    if (score > best_score) {
                        best_score = score;
                        best_page = p;
                        best_x = x0;
                        best_y = y0;
                        found = true;
                    }
                }
            }
        }
    }

    if (!found) return false;
    const Omk4Texture *src = &geo->textures[best_page];
    float inv_w = 1.0f / (float)src->width;
    float inv_h = 1.0f / (float)src->height;
    /* Inset by 1.5 texels so linear/mipmap filtering never bleeds outside the stone tile. */
    *out_page = (uint16_t)best_page;
    out_uv[0] = ((float)best_x + 1.5f) * inv_w;
    out_uv[1] = ((float)best_y + 1.5f) * inv_h;
    out_uv[2] = ((float)(best_x + 64u) - 1.5f) * inv_w;
    out_uv[3] = ((float)(best_y + 64u) - 1.5f) * inv_h;
    return true;
}

/* Build a tiled 10x8 arena floor mesh whose each quad maps directly into [u0..u1, v0..v1]
 * on the stage's real .GEO texture page (used only for stages lacking a native type-64 floor). */
static Omk4MeshHandle build_uv_tiled_floor_mesh(Omk4Renderer *r, const float uv[4])
{
    const int nx = 10;
    const int nz = 8;
    const float x0 = -11.0f, x1 = 11.0f;
    const float z0 = -10.0f, z1 = 10.0f;
    const float dx = (x1 - x0) / (float)nx;
    const float dz = (z1 - z0) / (float)nz;
    const uint32_t col = OMK4_RGBA(215, 205, 195, 255);

    uint32_t total_verts = (uint32_t)(nx * nz * 6);
    Omk4Vertex3D *verts = (Omk4Vertex3D *)calloc(total_verts, sizeof(*verts));
    if (!verts) return 0u;

    uint32_t vi = 0u;
    for (int iz = 0; iz < nz; iz++) {
        float za = z0 + (float)iz * dz;
        float zb = za + dz;
        bool flip_v = ((iz & 1) != 0);
        float va = flip_v ? uv[3] : uv[1];
        float vb = flip_v ? uv[1] : uv[3];
        for (int ix = 0; ix < nx; ix++) {
            float xa = x0 + (float)ix * dx;
            float xb = xa + dx;
            bool flip_u = ((ix & 1) != 0);
            float ua = flip_u ? uv[2] : uv[0];
            float ub = flip_u ? uv[0] : uv[2];

            Omk4Vertex3D quad[6] = {
                { {xa, 0.0f, za}, {0.0f, 1.0f, 0.0f}, {ua, va}, col },
                { {xa, 0.0f, zb}, {0.0f, 1.0f, 0.0f}, {ua, vb}, col },
                { {xb, 0.0f, zb}, {0.0f, 1.0f, 0.0f}, {ub, vb}, col },
                { {xa, 0.0f, za}, {0.0f, 1.0f, 0.0f}, {ua, va}, col },
                { {xb, 0.0f, zb}, {0.0f, 1.0f, 0.0f}, {ub, vb}, col },
                { {xb, 0.0f, za}, {0.0f, 1.0f, 0.0f}, {ub, va}, col }
            };
            memcpy(&verts[vi], quad, sizeof(quad));
            vi += 6u;
        }
    }

    Omk4MeshHandle mh = omk4_renderer_create_mesh(r, verts, total_verts, NULL, 0u);
    free(verts);
    return mh;
}

static bool submesh_bbox_matches(const Omk4GeoSubmesh *a, const Omk4GeoSubmesh *b)
{
    if (!a || !b || a->block_type != b->block_type) return false;
    const float eps = 12.0f;
    return fabsf(a->bbox_min.x - b->bbox_min.x) <= eps &&
           fabsf(a->bbox_max.x - b->bbox_max.x) <= eps &&
           fabsf(a->bbox_min.y - b->bbox_min.y) <= eps &&
           fabsf(a->bbox_max.y - b->bbox_max.y) <= eps &&
           fabsf(a->bbox_min.z - b->bbox_min.z) <= eps &&
           fabsf(a->bbox_max.z - b->bbox_max.z) <= eps;
}

static bool gpu_geo_load_ex(Omk4Game *game, const char *geo_filename, Omk4GpuGeo *out, bool is_stage)
{
    if (!game || !game->renderer || !game->has_fsys || !geo_filename || !geo_filename[0]) {
        return false;
    }
    if (out->loaded && strcmp(out->filename, geo_filename) == 0) {
        return true;
    }
    if (out->attempted && strcmp(out->filename, geo_filename) == 0) {
        return out->loaded;
    }

    gpu_geo_destroy(game->renderer, out);
    out->attempted = true;
    snprintf(out->filename, sizeof(out->filename), "%s", geo_filename);

    Omk4GeoAsset geo;
    memset(&geo, 0, sizeof(geo));
    if (omk4_geo_load_from_fsys(&game->fsys, geo_filename, &geo) != OMK4_OK) {
        return false;
    }

    if (geo.tex_count > 0u) {
        out->textures = (Omk4TextureHandle *)calloc(geo.tex_count, sizeof(Omk4TextureHandle));
        if (out->textures) {
            bool clamp_atlas = (strcmp(geo_filename, "mk4font_.geo") == 0 ||
                                strcmp(geo_filename, "shared_g.geo") == 0);
            out->tex_count = geo.tex_count;
            for (uint32_t t = 0u; t < geo.tex_count; t++) {
                if (geo.textures[t].rgba && geo.textures[t].width > 0u && geo.textures[t].height > 0u) {
                    out->textures[t] = omk4_renderer_upload_core_texture(
                        game->renderer, &geo.textures[t], OMK4_TEX_FILTER_DEFAULT, !clamp_atlas);
                }
            }
        }
    }

    /* Detect consecutive identical-bbox animated stage frame groups (flames, tree faces,
     * Elder Gods, Well of Souls vortex, Shaolin candles, Reptile's Lair eyes, Skull portal). */
    uint16_t *sub_grp_id  = NULL;
    uint16_t *sub_grp_idx = NULL;
    uint16_t *sub_grp_len = NULL;
    if (is_stage && geo.submesh_count > 0u) {
        sub_grp_id  = (uint16_t *)calloc(geo.submesh_count, sizeof(uint16_t));
        sub_grp_idx = (uint16_t *)calloc(geo.submesh_count, sizeof(uint16_t));
        sub_grp_len = (uint16_t *)calloc(geo.submesh_count, sizeof(uint16_t));
        if (sub_grp_id && sub_grp_idx && sub_grp_len) {
            uint16_t next_gid = 1u;
            uint32_t s = 0u;
            while (s < geo.submesh_count) {
                uint32_t e = s + 1u;
                while (e < geo.submesh_count &&
                       geo.submeshes[s].block_type != 64u &&
                       submesh_bbox_matches(&geo.submeshes[s], &geo.submeshes[e])) {
                    e++;
                }
                uint16_t len = (uint16_t)(e - s);
                for (uint32_t k = s; k < e; k++) {
                    sub_grp_id[k]  = (len > 1u) ? next_gid : 0u;
                    sub_grp_idx[k] = (uint16_t)(k - s);
                    sub_grp_len[k] = len;
                }
                if (len > 1u) next_gid++;
                s = e;
            }
        }
    }

    /* Count submesh/tex_page batches cleanly so each triangle uses its exact texture page. */
    uint32_t batch_cap = (geo.submesh_count > 0u ? geo.submesh_count * 4u : 8u);
    if (batch_cap < 16u) batch_cap = 16u;
    out->batches = (Omk4GpuBatch *)calloc(batch_cap, sizeof(Omk4GpuBatch));
    out->submesh_count = geo.submesh_count;
    out->primary_submesh_count = geo.primary_submesh_count;
    out->bbox_min = geo.bbox_min;
    out->bbox_max = geo.bbox_max;

    if (out->batches) {
        for (uint32_t s = 0u; s < geo.submesh_count; s++) {
            const Omk4GeoSubmesh *sm = &geo.submeshes[s];
            if (sm->vertex_count < 3u || !sm->vertices) continue;
            if (sm->block_type == 64u) {
                out->has_native_floor = true;
            }

            /* Collect distinct tex_pages referenced inside this submesh (max 32). */
            uint16_t pages[32];
            uint32_t page_count = 0u;
            for (uint32_t v = 0u; v < sm->vertex_count; v += 3u) {
                uint16_t tp = sm->vertices[v].tex_page;
                bool seen = false;
                for (uint32_t p = 0u; p < page_count; p++) {
                    if (pages[p] == tp) {
                        seen = true;
                        break;
                    }
                }
                if (!seen && page_count < 32u) {
                    pages[page_count++] = tp;
                }
            }

            for (uint32_t p = 0u; p < page_count; p++) {
                uint16_t tp = pages[p];
                uint32_t vcount = 0u;
                for (uint32_t v = 0u; v + 2u < sm->vertex_count; v += 3u) {
                    if (sm->vertices[v].tex_page == tp) vcount += 3u;
                }
                if (vcount < 3u) continue;

                Omk4Vertex3D *verts = (Omk4Vertex3D *)malloc(vcount * sizeof(*verts));
                if (!verts) continue;
                uint32_t dst = 0u;
                for (uint32_t v = 0u; v + 2u < sm->vertex_count; v += 3u) {
                    if (sm->vertices[v].tex_page != tp) continue;
                    for (uint32_t k = 0u; k < 3u; k++) {
                        const Omk4GeoVertex *gv = &sm->vertices[v + k];
                        Omk4Vertex3D *ov = &verts[dst++];
                        ov->pos[0] = gv->px;
                        ov->pos[1] = gv->py;
                        ov->pos[2] = gv->pz;
                        ov->normal[0] = gv->nx;
                        ov->normal[1] = gv->ny;
                        ov->normal[2] = gv->nz;
                        ov->uv[0] = gv->u;
                        ov->uv[1] = gv->v;
                        ov->color = OMK4_RGBA(gv->r, gv->g, gv->b, gv->a);
                    }
                }

                /* MK4 .GEO vertices carry authentic 1.12 fixed-point smooth Gouraud
                 * normals in (nz=+6, nx=+8, ny=+10) order (decoded by omk4_geo_decode),
                 * so we preserve Midway's sculpted shading directly without faceting. */

                if (out->batch_count >= batch_cap) {
                    batch_cap *= 2u;
                    Omk4GpuBatch *nb = (Omk4GpuBatch *)realloc(
                        out->batches, batch_cap * sizeof(*nb));
                    if (!nb) {
                        free(verts);
                        break;
                    }
                    out->batches = nb;
                }

                Omk4MeshHandle mh = omk4_renderer_create_mesh(game->renderer, verts, dst, NULL, 0u);
                free(verts);
                if (mh) {
                    Omk4GpuBatch *b = &out->batches[out->batch_count++];
                    b->mesh = mh;
                    b->tex_page = tp;
                    b->submesh_idx = (uint16_t)s;
                    b->block_type = sm->block_type;
                    b->anim_group_id  = (sub_grp_id  != NULL) ? sub_grp_id[s]  : 0u;
                    b->anim_frame_idx = (sub_grp_idx != NULL) ? sub_grp_idx[s] : 0u;
                    b->anim_group_len = (sub_grp_len != NULL) ? sub_grp_len[s] : 1u;
                    b->tri_count = dst / 3u;
                    b->bbox_min = sm->bbox_min;
                    b->bbox_max = sm->bbox_max;
                }
            }
        }
    }

    free(sub_grp_id);
    free(sub_grp_idx);
    free(sub_grp_len);

    if (is_stage) {
        if (find_stage_floor_uv_rect(&geo, geo_filename, &out->floor_tex_page, out->floor_uv)) {
            if (!out->has_native_floor) {
                out->fallback_floor_mesh = build_uv_tiled_floor_mesh(game->renderer, out->floor_uv);
            }
        } else {
            out->floor_tex_page = 0u;
            out->floor_uv[0] = 0.0f; out->floor_uv[1] = 0.0f;
            out->floor_uv[2] = 1.0f; out->floor_uv[3] = 1.0f;
        }
    } else if (geo.submesh_count >= 2u &&
               geo.submeshes[0].block_type == 1u &&
               geo.submeshes[1].block_type == 1u &&
               geo.submeshes[0].vertices != NULL &&
               geo.submeshes[1].vertices != NULL) {
        /* Measure exact anatomical neck, shoulder, and hip sockets in MK4 units
         * directly from Pelvis (sub[0]) and Torso (sub[1]) vertex centroids. */
        const Omk4GeoSubmesh *pel = &geo.submeshes[0];
        const Omk4GeoSubmesh *tor = &geo.submeshes[1];
        double ny = 0.0, nz = 0.0;
        uint32_t nc = 0u;
        double sx = 0.0, sy = 0.0, sz = 0.0;
        uint32_t sc = 0u;
        for (uint32_t vi = 0u; vi < tor->vertex_count; vi++) {
            const Omk4GeoVertex *v = &tor->vertices[vi];
            if (v->py < tor->bbox_min.y + 18.0f && fabsf(v->px) < 28.0f) {
                ny += (double)v->py;
                nz += (double)v->pz;
                nc++;
            }
            if (v->px > tor->bbox_max.x - 16.0f) {
                sx += (double)v->px;
                sy += (double)v->py;
                sz += (double)v->pz;
                sc++;
            }
        }
        double hx = 0.0, hy = 0.0, hz = 0.0;
        uint32_t hc = 0u;
        for (uint32_t vi = 0u; vi < pel->vertex_count; vi++) {
            const Omk4GeoVertex *v = &pel->vertices[vi];
            if (v->px > pel->bbox_max.x * 0.35f && v->py > pel->bbox_max.y * 0.45f) {
                hx += (double)v->px;
                hy += (double)v->py;
                hz += (double)v->pz;
                hc++;
            }
        }
        if (nc > 0u && sc > 0u && hc > 0u) {
            float avg_sx = (float)(sx / (double)sc) * 0.86f;
            float max_sx = (tor->bbox_max.x > 82.0f) ? 80.0f : 68.0f;
            if (avg_sx > max_sx) avg_sx = max_sx;
            out->neck_pos.x = 0.0f;
            out->neck_pos.y = (float)(ny / (double)nc) - 2.0f;
            out->neck_pos.z = (float)(nz / (double)nc);
            out->shoulder_l_pos.x = avg_sx;
            out->shoulder_l_pos.y = (float)(sy / (double)sc);
            out->shoulder_l_pos.z = (float)(sz / (double)sc);
            out->hip_l_pos.x = (float)(hx / (double)hc) * 0.86f;
            out->hip_l_pos.y = (float)(hy / (double)hc) * 0.90f;
            out->hip_l_pos.z = (float)(hz / (double)hc);
            out->sockets_valid = true;
        }
    }

    if (geo.sprite_count > 0u && geo.sprites) {
        out->sprites = (Omk4GeoSprite *)malloc((size_t)geo.sprite_count * sizeof(Omk4GeoSprite));
        if (out->sprites) {
            memcpy(out->sprites, geo.sprites, (size_t)geo.sprite_count * sizeof(Omk4GeoSprite));
            out->sprite_count = geo.sprite_count;
        }
    }

    omk4_geo_free(&geo);
    out->loaded = (out->tex_count > 0u || out->batch_count > 0u);
    return out->loaded;
}

static bool gpu_geo_load(Omk4Game *game, const char *geo_filename, Omk4GpuGeo *out)
{
    return gpu_geo_load_ex(game, geo_filename, out, false);
}

static Omk4TextureHandle geo_tex_handle(const Omk4GpuGeo *g, uint16_t page)
{
    if (!g || g->tex_count == 0u || !g->textures) return 0u;
    if ((uint32_t)page < g->tex_count && g->textures[page]) {
        return g->textures[page];
    }
    return g->textures[0];
}

/* Retail 2D sprite space -> 640x480 virtual pixels. MK4.EXE projects screen
 * nodes at depth 1.0 through ProjectVertex: sx = 320 + 1.6*x, sy = 240 + 1.875*y
 * (focal 819.2/960 px over a 512 Q8 depth), so a 400x256 sprite space centred
 * on the screen fills 640x480. Sprite sizes scale by the same factors. */
#define OMK4_RETAIL_SX(x) (320.0f + 1.6f * (x))
#define OMK4_RETAIL_SY(y) (240.0f + 1.875f * (y))

/* Look up a sprite record by its block-table index (as MK4.EXE's sprite
 * descriptors do: "sprite record index into the .geo's 16-byte table"). */
static const Omk4GeoSprite *geo_sprite_by_block(const Omk4GpuGeo *g, uint32_t block_index)
{
    if (!g || !g->sprites) return NULL;
    for (uint32_t i = 0u; i < g->sprite_count; i++) {
        if (g->sprites[i].block_index == block_index) return &g->sprites[i];
    }
    return NULL;
}

/* Draw .GEO sprite block `block_index` with its node origin at retail 2D
 * coordinates (x, y) and uniform scale (1/depth; 1.0 for HUD nodes), into the
 * current 640x480 2D pass. flip_x mirrors about the node origin, as MK4.EXE
 * does for the P2 health frame. Returns the drawn width in retail units. */
static float draw_geo_sprite(Omk4Renderer *r, const Omk4GpuGeo *g, uint32_t block_index,
                             float x, float y, float scale, uint32_t tint,
                             bool flip_x, Omk4BlendMode blend)
{
    const Omk4GeoSprite *sp = geo_sprite_by_block(g, block_index);
    if (!r || !sp) return 0.0f;
    Omk4TextureHandle tex = geo_tex_handle(g, sp->tex_page);
    if (!tex) return 0.0f;
    float w = (float)sp->width * scale;
    float h = (float)sp->height * scale;
    float left = flip_x ? (x - ((float)sp->x0 + (float)sp->width) * scale)
                        : (x + (float)sp->x0 * scale);
    float top = y + (float)sp->y0 * scale;
    Omk4Rect uv = { (float)sp->u0 / 256.0f, (float)sp->v0 / 256.0f,
                    (float)sp->du / 256.0f, (float)sp->dv / 256.0f };
    Omk4Rect dst = { OMK4_RETAIL_SX(left), OMK4_RETAIL_SY(top), w * 1.6f, h * 1.875f };
    omk4_renderer_draw_sprite_2d(r, tex, &uv, dst, tint, flip_x, false, blend);
    return w;
}

static void create_shared_primitives(Omk4Game *game)
{
    /* Arena ground quad: X in [-10..10], Z in [-6..6], Y = 0 */
    const uint32_t c_floor = OMK4_RGBA(210, 200, 190, 255);
    Omk4Vertex3D floor_v[6] = {
        { {-10.0f, 0.0f, -6.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}, c_floor },
        { {-10.0f, 0.0f,  6.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 4.0f}, c_floor },
        { { 10.0f, 0.0f,  6.0f}, {0.0f, 1.0f, 0.0f}, {6.0f, 4.0f}, c_floor },
        { {-10.0f, 0.0f, -6.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}, c_floor },
        { { 10.0f, 0.0f,  6.0f}, {0.0f, 1.0f, 0.0f}, {6.0f, 4.0f}, c_floor },
        { { 10.0f, 0.0f, -6.0f}, {0.0f, 1.0f, 0.0f}, {6.0f, 0.0f}, c_floor }
    };
    game->floor_mesh = omk4_renderer_create_mesh(game->renderer, floor_v, 6u, NULL, 0u);

    /* Unit cube [-0.5..+0.5] for weapons, arena rocks/skulls, fallback limbs */
    static const float pos[8][3] = {
        {-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f},
        { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f},
        {-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f},
        { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}
    };
    static const int faces[6][4] = {
        {4, 5, 6, 7}, /* +Z */
        {1, 0, 3, 2}, /* -Z */
        {5, 1, 2, 6}, /* +X */
        {0, 4, 7, 3}, /* -X */
        {7, 6, 2, 3}, /* +Y */
        {0, 1, 5, 4}  /* -Y */
    };
    static const float norms[6][3] = {
        { 0, 0, 1}, { 0, 0,-1}, { 1, 0, 0},
        {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0}
    };
    static const float uvs[4][2] = { {0,1}, {1,1}, {1,0}, {0,0} };
    Omk4Vertex3D box_v[36];
    uint32_t vi = 0u;
    for (int f = 0; f < 6; f++) {
        int tri[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 6; k++) {
            int idx = faces[f][tri[k]];
            Omk4Vertex3D *v = &box_v[vi++];
            v->pos[0] = pos[idx][0];
            v->pos[1] = pos[idx][1];
            v->pos[2] = pos[idx][2];
            v->normal[0] = norms[f][0];
            v->normal[1] = norms[f][1];
            v->normal[2] = norms[f][2];
            v->uv[0] = uvs[tri[k]][0];
            v->uv[1] = uvs[tri[k]][1];
            v->color = OMK4_RGBA(255, 255, 255, 255);
        }
    }
    game->box_mesh = omk4_renderer_create_mesh(game->renderer, box_v, 36u, NULL, 0u);

    /* Faceted 20-triangle sculpted 3D boulder (displaced icosahedron) for throwable arena rocks */
    {
        static const float k_ico_v[12][3] = {
            {-0.5257f,  0.8507f,  0.0000f}, { 0.5257f,  0.8507f,  0.0000f},
            {-0.5257f, -0.8507f,  0.0000f}, { 0.5257f, -0.8507f,  0.0000f},
            { 0.0000f, -0.5257f,  0.8507f}, { 0.0000f,  0.5257f,  0.8507f},
            { 0.0000f, -0.5257f, -0.8507f}, { 0.0000f,  0.5257f, -0.8507f},
            { 0.8507f,  0.0000f, -0.5257f}, { 0.8507f,  0.0000f,  0.5257f},
            {-0.8507f,  0.0000f, -0.5257f}, {-0.8507f,  0.0000f,  0.5257f}
        };
        static const float k_bump[12] = {
            1.08f, 0.92f, 0.86f, 0.94f, 1.05f, 1.12f,
            0.90f, 1.04f, 1.10f, 0.95f, 0.96f, 1.07f
        };
        static const int k_ico_f[20][3] = {
            {0,11,5}, {0,5,1}, {0,1,7}, {0,7,10}, {0,10,11},
            {1,5,9},  {5,11,4}, {11,10,2}, {10,7,6}, {7,1,8},
            {3,9,4},  {3,4,2}, {3,2,6}, {3,6,8}, {3,8,9},
            {4,9,5},  {2,4,11}, {6,2,10}, {8,6,7}, {9,8,1}
        };
        Omk4Vertex3D rock_v[60];
        uint32_t rvi = 0u;
        for (int f = 0; f < 20; f++) {
            float p[3][3];
            for (int k = 0; k < 3; k++) {
                int idx = k_ico_f[f][k];
                float b = k_bump[idx];
                p[k][0] = k_ico_v[idx][0] * b * 1.12f;
                p[k][1] = k_ico_v[idx][1] * b * 0.78f; /* slightly flatter boulder resting on floor */
                p[k][2] = k_ico_v[idx][2] * b * 1.02f;
            }
            float e1[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
            float e2[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
            float n[3] = {
                e1[1] * e2[2] - e1[2] * e2[1],
                e1[2] * e2[0] - e1[0] * e2[2],
                e1[0] * e2[1] - e1[1] * e2[0]
            };
            float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (nl > 1e-5f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; }
            for (int k = 0; k < 3; k++) {
                Omk4Vertex3D *v = &rock_v[rvi++];
                v->pos[0] = p[k][0];
                v->pos[1] = p[k][1];
                v->pos[2] = p[k][2];
                v->normal[0] = n[0];
                v->normal[1] = n[1];
                v->normal[2] = n[2];
                v->uv[0] = 0.5f + p[k][0] * 0.42f;
                v->uv[1] = 0.5f + (p[k][2] + p[k][1]) * 0.35f;
                v->color = OMK4_RGBA(225, 220, 212, 255);
            }
        }
        game->rock_mesh = omk4_renderer_create_mesh(game->renderer, rock_v, 60u, NULL, 0u);
    }

    /* Procedural soft radial VFX sprite textures (dynamic so never dumped into texture packs):
     * replaces flat solid square billboards with glowing energy orbs, crisp hit sparks, and
     * organic blood droplets! */
    {
        const uint32_t S = 64u;
        uint8_t *buf = (uint8_t *)calloc((size_t)S * S * 4u, 1u);
        if (buf) {
            /* 1. Soft radial energy orb glow (fireballs, ice, lightning, aura) */
            for (uint32_t y = 0u; y < S; y++) {
                float ny = ((float)y + 0.5f) / (float)S * 2.0f - 1.0f;
                for (uint32_t x = 0u; x < S; x++) {
                    float nx = ((float)x + 0.5f) / (float)S * 2.0f - 1.0f;
                    float r2 = nx * nx + ny * ny;
                    float dist = sqrtf(r2);
                    float fall = (dist < 1.0f) ? (1.0f - dist) : 0.0f;
                    float core = expf(-r2 * 5.2f);
                    float a = fall * fall * 0.72f + core * 0.45f;
                    if (a > 1.0f) a = 1.0f;
                    float br = 0.65f + 0.35f * core;
                    size_t o = ((size_t)y * S + x) * 4u;
                    buf[o + 0] = (uint8_t)(br * 255.0f);
                    buf[o + 1] = (uint8_t)(br * 255.0f);
                    buf[o + 2] = (uint8_t)(br * 255.0f);
                    buf[o + 3] = (uint8_t)(a * 255.0f);
                }
            }
            game->vfx_glow_tex = omk4_renderer_create_dynamic_texture(
                game->renderer, S, S, OMK4_TEX_FILTER_LINEAR);
            if (game->vfx_glow_tex) {
                (void)omk4_renderer_update_texture_rgba(game->renderer, game->vfx_glow_tex, buf, S, S);
            }

            /* 2. Sharp 8-point radial starburst hit spark */
            for (uint32_t y = 0u; y < S; y++) {
                float ny = ((float)y + 0.5f) / (float)S * 2.0f - 1.0f;
                for (uint32_t x = 0u; x < S; x++) {
                    float nx = ((float)x + 0.5f) / (float)S * 2.0f - 1.0f;
                    float dist = sqrtf(nx * nx + ny * ny);
                    float ang = atan2f(ny, nx);
                    float rays = powf(0.5f + 0.5f * cosf(ang * 8.0f), 4.0f);
                    float env = (dist < 1.0f) ? (1.0f - dist) : 0.0f;
                    float core = expf(-dist * dist * 12.0f);
                    float a = core + rays * env * env * 0.85f;
                    if (a > 1.0f) a = 1.0f;
                    size_t o = ((size_t)y * S + x) * 4u;
                    buf[o + 0] = 255u;
                    buf[o + 1] = 255u;
                    buf[o + 2] = 255u;
                    buf[o + 3] = (uint8_t)(a * 255.0f);
                }
            }
            game->vfx_spark_tex = omk4_renderer_create_dynamic_texture(
                game->renderer, S, S, OMK4_TEX_FILTER_LINEAR);
            if (game->vfx_spark_tex) {
                (void)omk4_renderer_update_texture_rgba(game->renderer, game->vfx_spark_tex, buf, S, S);
            }

            /* 3. Organic multi-droplet splatter (blood / dust) */
            static const float k_blobs[5][3] = {
                {  0.00f,  0.00f, 0.44f },
                { -0.28f, -0.18f, 0.24f },
                {  0.30f,  0.14f, 0.22f },
                {  0.12f, -0.34f, 0.18f },
                { -0.18f,  0.32f, 0.19f }
            };
            for (uint32_t y = 0u; y < S; y++) {
                float ny = ((float)y + 0.5f) / (float)S * 2.0f - 1.0f;
                for (uint32_t x = 0u; x < S; x++) {
                    float nx = ((float)x + 0.5f) / (float)S * 2.0f - 1.0f;
                    float dens = 0.0f;
                    for (int b = 0; b < 5; b++) {
                        float dx = (nx - k_blobs[b][0]) / k_blobs[b][2];
                        float dy = (ny - k_blobs[b][1]) / k_blobs[b][2];
                        float d2 = dx * dx + dy * dy;
                        if (d2 < 1.0f) {
                            float v = 1.0f - d2;
                            dens += v * v;
                        }
                    }
                    float a = (dens > 0.15f) ? ((dens - 0.15f) / 0.35f) : 0.0f;
                    if (a > 1.0f) a = 1.0f;
                    float shade = 0.72f + 0.28f * (dens > 1.0f ? 1.0f : dens);
                    size_t o = ((size_t)y * S + x) * 4u;
                    buf[o + 0] = (uint8_t)(shade * 255.0f);
                    buf[o + 1] = (uint8_t)(shade * 255.0f);
                    buf[o + 2] = (uint8_t)(shade * 255.0f);
                    buf[o + 3] = (uint8_t)(a * 255.0f);
                }
            }
            game->vfx_blood_tex = omk4_renderer_create_dynamic_texture(
                game->renderer, S, S, OMK4_TEX_FILTER_LINEAR);
            if (game->vfx_blood_tex) {
                (void)omk4_renderer_update_texture_rgba(game->renderer, game->vfx_blood_tex, buf, S, S);
            }
            free(buf);
        }
    }
}

static Omk4GpuGeo *ensure_fighter_geo(Omk4Game *game, int32_t fighter_id, int32_t costume)
{
    if (fighter_id < 0 || fighter_id >= (int32_t)OMK4_FIGHTER_COUNT) fighter_id = 0;
    if (costume < 0 || costume > 2) costume = 0;
    Omk4GpuGeo *slot = &game->fighter_geos[fighter_id][costume];
    if (slot->attempted) {
        if (slot->loaded) return slot;
        if (costume != 0) return ensure_fighter_geo(game, fighter_id, 0);
        return slot;
    }
    const Omk4FighterInfo *fi = omk4_fighter_by_id((Omk4FighterId)fighter_id);
    if (!fi) return slot;
    const char *geo_name = fi->geo_base;
    if (costume == 1 && fi->geo_alt) geo_name = fi->geo_alt;
    else if (costume == 2 && fi->geo_third) geo_name = fi->geo_third;
    (void)gpu_geo_load(game, geo_name, slot);
    if (!slot->loaded && costume != 0 && fi->geo_base) {
        (void)gpu_geo_load(game, fi->geo_base, &game->fighter_geos[fighter_id][0]);
        return &game->fighter_geos[fighter_id][0];
    }
    return slot;
}

static Omk4GpuGeo *ensure_portrait_geo(Omk4Game *game, int32_t fighter_id)
{
    if (fighter_id < 0 || fighter_id >= (int32_t)OMK4_FIGHTER_COUNT) fighter_id = 0;
    Omk4GpuGeo *slot = &game->portrait_geos[fighter_id];
    if (slot->attempted) return slot;
    const Omk4FighterInfo *fi = omk4_fighter_by_id((Omk4FighterId)fighter_id);
    if (fi && fi->geo_vs_portrait) {
        (void)gpu_geo_load(game, fi->geo_vs_portrait, slot);
    } else {
        slot->attempted = true;
    }
    return slot;
}

static Omk4GpuGeo *ensure_stage_geo(Omk4Game *game, int32_t stage_id)
{
    if (stage_id < 0 || stage_id >= (int32_t)OMK4_STAGE_COUNT) stage_id = 0;
    Omk4GpuGeo *slot = &game->stage_geos[stage_id];
    if (slot->attempted) return slot;
    const Omk4StageInfo *si = omk4_stage_by_id((Omk4StageId)stage_id);
    if (si && si->geo_file) {
        (void)gpu_geo_load_ex(game, si->geo_file, slot, true);
    } else {
        slot->attempted = true;
    }
    return slot;
}

/* ---- ESF Sound, CD-DA Music, and ECM Movie Streaming ---- */

static void play_esf_cue(Omk4Game *game, const Omk4SoundEvent *ev)
{
    if (!game || !game->audio || !game->has_fsys || ev->esf_id == 0u ||
        ev->esf_id >= OMK4_ESF_CACHE_SIZE) {
        return;
    }
    if (!game->esf_tried[ev->esf_id]) {
        game->esf_tried[ev->esf_id] = 1u;
        Omk4PcmBuffer pcm;
        memset(&pcm, 0, sizeof(pcm));
        if (omk4_esf_load_from_fsys(&game->fsys, ev->esf_id, &pcm) == OMK4_OK) {
            game->esf_cache[ev->esf_id] = omk4_audio_register_pcm_buffer(game->audio, &pcm);
            omk4_pcm_free(&pcm);
        }
    }
    Omk4SoundHandle sh = game->esf_cache[ev->esf_id];
    if (sh) {
        Omk4AudioPlayParams p = omk4_audio_default_play_params();
        p.volume = OMK4_FP_TO_F(ev->volume_fp);
        p.pan = OMK4_FP_TO_F(ev->pan_fp);
        p.pitch = OMK4_FP_TO_F(ev->pitch_fp);
        (void)omk4_audio_play_sound(game->audio, sh, &p);
    }
}

static void sync_audio_and_movies(Omk4Game *game)
{
    const Omk4SimState *sim = &game->sim;

    /* 1. Play ESF sound cues emitted this tick */
    for (uint32_t i = 0u; i < sim->sound_event_count; i++) {
        play_esf_cue(game, &sim->sound_events[i]);
    }

    /* 2. Sync CD-DA music track */
    if (game->audio && game->has_cd_music) {
        if (sim->movie_playing) {
            if (game->playing_cd_track != 0) {
                omk4_audio_music_stop(game->audio);
                game->playing_cd_track = 0;
            }
        } else if (sim->desired_cd_track != game->playing_cd_track) {
            if (sim->desired_cd_track >= 2) {
                (void)omk4_audio_music_play_track(game->audio, sim->desired_cd_track, true);
            } else {
                omk4_audio_music_stop(game->audio);
            }
            game->playing_cd_track = sim->desired_cd_track;
        }
    }

    /* 3. Sync ECM movie playback */
    if (!sim->movie_playing || !sim->movie_filename[0]) {
        if (game->ecm_open) {
            omk4_ecm_close(&game->ecm);
            game->ecm_open = false;
            game->ecm_loaded_name[0] = '\0';
            if (game->audio) omk4_audio_movie_stop(game->audio);
        }
        return;
    }

    if (!game->ecm_open || strcmp(game->ecm_loaded_name, sim->movie_filename) != 0) {
        if (game->ecm_open) {
            omk4_ecm_close(&game->ecm);
            game->ecm_open = false;
            if (game->audio) omk4_audio_movie_stop(game->audio);
        }
        snprintf(game->ecm_loaded_name, sizeof(game->ecm_loaded_name), "%s", sim->movie_filename);
        game->ecm_last_decoded_frame = -1;
        game->ecm_last_audio_group = -1;
        if (game->cfg.data_dir[0] &&
            omk4_ecm_open_in_dir(&game->ecm, game->cfg.data_dir, sim->movie_filename) == OMK4_OK) {
            game->ecm_open = true;
            if (game->audio) {
                omk4_audio_movie_begin(game->audio, (int)OMK4_ECM_AUDIO_RATE, 1);
            }
        }
    }

    if (game->ecm_open && game->movie_rgba_buf) {
        uint32_t total = omk4_ecm_frame_count(&game->ecm);
        uint32_t fi = (uint32_t)(sim->movie_frame >= 0 ? sim->movie_frame : 0);
        if (total > 0u && fi >= total) {
            omk4_sim_notify_movie_finished(&game->sim);
            return;
        }
        if ((int32_t)fi != game->ecm_last_decoded_frame) {
            if (omk4_ecm_get_frame_rgba(&game->ecm, fi, game->movie_rgba_buf) == OMK4_OK) {
                if (game->renderer && game->movie_tex) {
                    (void)omk4_renderer_update_texture_rgba(
                        game->renderer, game->movie_tex,
                        game->movie_rgba_buf,
                        OMK4_ECM_VIDEO_WIDTH, OMK4_ECM_VIDEO_HEIGHT);
                }
            }
            game->ecm_last_decoded_frame = (int32_t)fi;
        }
        int32_t grp = (int32_t)(fi / OMK4_ECM_FRAMES_PER_GROUP);
        if (grp != game->ecm_last_audio_group &&
            (uint32_t)grp < omk4_ecm_group_count(&game->ecm)) {
            int16_t pcm_grp[OMK4_ECM_AUDIO_SAMPLES_PER_GROUP];
            if (omk4_ecm_decode_group_audio(&game->ecm, (uint32_t)grp, pcm_grp) == OMK4_OK) {
                if (game->audio) {
                    (void)omk4_audio_movie_push_s16(game->audio, pcm_grp,
                                                    OMK4_ECM_AUDIO_SAMPLES_PER_GROUP);
                }
            }
            game->ecm_last_audio_group = grp;
        }
    }
}

static void sync_options_to_subsystems(Omk4Game *game)
{
    Omk4SimState *sim = &game->sim;
    if (sim->options_dirty) {
        sim->options_dirty = 0;
        game->cfg.video.mode = (sim->options.video_mode == 2)
                                   ? OMK4_VIDEO_ENHANCED_16_9
                                   : OMK4_VIDEO_CLASSIC_4_3;
        game->cfg.video.scanlines = (sim->options.scanlines != 0);
        game->cfg.audio.sfx_volume = (uint32_t)sim->options.sfx_volume;
        game->cfg.audio.music_volume = (uint32_t)sim->options.music_volume;
        game->cfg.difficulty = (uint32_t)sim->options.difficulty;
        game->cfg.round_time_sec = (uint32_t)sim->options.round_time_sec;
        game->cfg.net.input_delay = (uint32_t)sim->options.net_input_delay;

        if (game->renderer) {
            omk4_renderer_set_mode(game->renderer, (Omk4RenderMode)sim->options.video_mode);
            omk4_renderer_set_scanlines(game->renderer, sim->options.scanlines != 0, 0.22f);
        }
        if (game->audio) {
            omk4_audio_apply_config(game->audio, &game->cfg);
        }
        if (game->cfg_path[0]) {
            if (game->input) omk4_input_write_config(game->input, &game->cfg);
            (void)omk4_config_save(&game->cfg, game->cfg_path);
        }
    }

    if (sim->rebind_request_player >= 0 && game->input) {
        omk4_input_begin_rebind(game->input,
                                sim->rebind_request_player,
                                (Omk4ActionSlot)sim->rebind_request_slot);
    }
    if (game->input && omk4_input_rebind_just_completed(game->input) && game->cfg_path[0]) {
        omk4_input_write_config(game->input, &game->cfg);
        (void)omk4_config_save(&game->cfg, game->cfg_path);
    }
}

/* ---- Asset Setup GUI, Live Asset Hot-Reload & Background Disk-Image Extraction ---- */

static void draw_centered_text(Omk4Renderer *r, float cx, float y, float scale,
                               uint32_t rgba, const char *text);
static void draw_menu_backdrop(Omk4Game *game);

static void copy_str_safe(char *dst, size_t cap, const char *src)
{
    if (!dst || cap == 0u) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool file_exists_simple(const char *path)
{
    if (!path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    fclose(fp);
    return true;
}

static void save_game_config(Omk4Game *game)
{
    if (!game || !game->cfg_path[0]) return;
    /* Ensure parent directory exists (e.g., per-user pref dir). */
    char parent[OMK4_MAX_PATH];
    copy_str_safe(parent, sizeof(parent), game->cfg_path);
    size_t len = strlen(parent);
    while (len > 0u && parent[len - 1u] != '/' && parent[len - 1u] != '\\') {
        --len;
    }
    if (len > 1u) {
        parent[len - 1u] = '\0';
        (void)omk4_importer_mkdir_p(parent);
    }
    if (game->input) {
        omk4_input_write_config(game->input, &game->cfg);
    }
    (void)omk4_config_save(&game->cfg, game->cfg_path);
}

static void clear_loaded_gpu_and_audio_caches(Omk4Game *game)
{
    if (!game) return;
    if (game->ecm_open) {
        omk4_ecm_close(&game->ecm);
        game->ecm_open = false;
        game->ecm_loaded_name[0] = '\0';
        game->ecm_last_decoded_frame = -1;
        game->ecm_last_audio_group = -1;
    }
    if (game->audio) {
        omk4_audio_movie_stop(game->audio);
        omk4_audio_music_stop(game->audio);
        omk4_audio_music_set_provider(game->audio, NULL, NULL, 44100, NULL);
    }
    game->playing_cd_track = 0;
    memset(game->esf_tried, 0, sizeof(game->esf_tried));
    memset(game->esf_cache, 0, sizeof(game->esf_cache));

    if (game->renderer) {
        if (game->menu_bg_tex) {
            omk4_renderer_destroy_texture(game->renderer, game->menu_bg_tex);
            game->menu_bg_tex = 0u;
        }
        gpu_geo_destroy(game->renderer, &game->shared_geo);
        gpu_geo_destroy(game->renderer, &game->share2_geo);
        gpu_geo_destroy(game->renderer, &game->mk4font_geo);
        gpu_geo_destroy(game->renderer, &game->cliff_geo);
        gpu_geo_destroy(game->renderer, &game->skbgnd_geo);
        gpu_geo_destroy(game->renderer, &game->logo_geo);
        gpu_geo_destroy(game->renderer, &game->select_geo);
        gpu_geo_destroy(game->renderer, &game->vs_geo);
        gpu_geo_destroy(game->renderer, &game->ladder_geo);
        for (int i = 0; i < (int)OMK4_STAGE_COUNT; i++) {
            gpu_geo_destroy(game->renderer, &game->stage_geos[i]);
        }
        for (int i = 0; i < (int)OMK4_FIGHTER_COUNT; i++) {
            gpu_geo_destroy(game->renderer, &game->portrait_geos[i]);
            for (int c = 0; c < 3; c++) {
                gpu_geo_destroy(game->renderer, &game->fighter_geos[i][c]);
            }
        }
    }
}

static void upload_core_ui_assets(Omk4Game *game)
{
    if (!game || !game->renderer || !game->has_fsys) return;
    const Omk4UiManifest *ui = omk4_ui_manifest();
    Omk4Texture tga;
    memset(&tga, 0, sizeof(tga));
    if (ui && ui->menu_tga &&
        omk4_tga_load_from_fsys(&game->fsys, ui->menu_tga, false, &tga) == OMK4_OK) {
        game->menu_bg_tex = omk4_renderer_upload_core_texture(
            game->renderer, &tga, OMK4_TEX_FILTER_DEFAULT, false);
        omk4_texture_free(&tga);
    }
    if (ui && ui->mk_logo_geo) (void)gpu_geo_load(game, ui->mk_logo_geo, &game->logo_geo);
    (void)gpu_geo_load(game, "skbgnd_g.geo", &game->skbgnd_geo);
    (void)gpu_geo_load(game, "shared_g.geo", &game->shared_geo);
    (void)gpu_geo_load(game, "share2_g.geo", &game->share2_geo);
    (void)gpu_geo_load(game, "mk4font_.geo", &game->mk4font_geo);
    (void)gpu_geo_load(game, "cliff_ge.geo", &game->cliff_geo);
}

static void port_begin(Omk4Game *game);

static bool reload_game_assets(Omk4Game *game, const char *data_dir, const char *cue_path)
{
    if (!game || !data_dir || !data_dir[0]) return false;

    Omk4FsysArchive new_fsys;
    memset(&new_fsys, 0, sizeof(new_fsys));
    if (omk4_fsys_open(&new_fsys, data_dir) != OMK4_OK) {
        return false;
    }

    omk4_port_game_destroy(game->port);
    game->port = NULL;
    clear_loaded_gpu_and_audio_caches(game);

    if (game->has_cd_music) {
        omk4_cdmusic_shutdown(&game->cd_music);
        game->has_cd_music = false;
    }
    if (game->has_anim_pack) {
        omk4_anim_pack_free(&game->anim_pack);
        game->has_anim_pack = false;
    }
    if (game->has_fsys) {
        omk4_fsys_close(&game->fsys);
        game->has_fsys = false;
    }

    game->fsys = new_fsys;
    game->has_fsys = true;
    copy_str_safe(game->cfg.data_dir, sizeof(game->cfg.data_dir), game->fsys.data_dir);
    if (cue_path && cue_path[0]) {
        copy_str_safe(game->cfg.cd_cue_path, sizeof(game->cfg.cd_cue_path), cue_path);
    } else if (cue_path != NULL) {
        game->cfg.cd_cue_path[0] = '\0';
    }
    if (game->cfg.override_dir[0]) {
        omk4_fsys_set_override_dir(&game->fsys, game->cfg.override_dir);
    }
    if (omk4_anim_pack_load(&game->fsys, &game->anim_pack) == OMK4_OK) {
        game->has_anim_pack = true;
    }
    if (omk4_cdmusic_init(&game->cd_music,
                          game->cfg.data_dir[0] ? game->cfg.data_dir : NULL,
                          game->cfg.cd_cue_path[0] ? game->cfg.cd_cue_path : NULL) == OMK4_OK) {
        game->has_cd_music = true;
        if (game->audio) {
            omk4_audio_attach_cdmusic(game->audio, &game->cd_music);
        }
    }

    upload_core_ui_assets(game);
    (void)omk4_importer_probe(game->cfg.data_dir, &game->setup_probe);
    if (game->cfg.cd_cue_path[0] && !game->setup_probe.resolved_cue_path[0]) {
        copy_str_safe(game->setup_probe.resolved_cue_path,
                      sizeof(game->setup_probe.resolved_cue_path),
                      game->cfg.cd_cue_path);
        if (game->has_cd_music && game->setup_probe.music_track_count == 0u) {
            game->setup_probe.music_track_count = omk4_cdmusic_track_count(&game->cd_music);
        }
    }
    save_game_config(game);
    port_begin(game);
    return true;
}

static bool import_progress_trampoline(uint32_t files_done,
                                       uint32_t files_total,
                                       uint64_t bytes_done,
                                       uint64_t bytes_total,
                                       const char *current_file,
                                       void *userdata)
{
    Omk4Game *game = (Omk4Game *)userdata;
    if (!game) return false;
    bool cont = true;
    if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
    game->import_files_done = files_done;
    game->import_files_total = files_total;
    game->import_bytes_done = bytes_done;
    game->import_bytes_total = bytes_total;
    copy_str_safe(game->import_cur_file, sizeof(game->import_cur_file),
                  current_file ? current_file : "");
    cont = !game->import_cancel_requested;
    if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);
    return cont;
}

static int import_worker_thread_fn(void *userdata)
{
    Omk4Game *game = (Omk4Game *)userdata;
    if (!game) return 1;

    char out_dir[OMK4_MAX_PATH] = {0};
    char out_cue[OMK4_MAX_PATH] = {0};
    Omk4ImportProbe pr;
    memset(&pr, 0, sizeof(pr));

    Omk4Result res = omk4_importer_import(game->import_src_path,
                                          game->import_dest_dir,
                                          import_progress_trampoline,
                                          game,
                                          out_dir, sizeof(out_dir),
                                          out_cue, sizeof(out_cue),
                                          &pr);

    if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
    game->import_result = res;
    copy_str_safe(game->import_out_data_dir, sizeof(game->import_out_data_dir), out_dir);
    copy_str_safe(game->import_out_cue_path, sizeof(game->import_out_cue_path), out_cue);
    game->import_out_probe = pr;
    game->import_finished = true;
    if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);
    return (res == OMK4_OK) ? 0 : 1;
}

static void get_default_extract_dir(const Omk4Game *game, char *out, size_t cap)
{
    if (game && game->pref_dir[0]) {
        int wn = snprintf(out, cap, "%s/assets", game->pref_dir);
        if (wn > 0 && (size_t)wn < cap) {
            return;
        }
    }
    copy_str_safe(out, cap, "./assets");
}

static void start_asset_source_selection(Omk4Game *game, const char *path)
{
    if (!game || !path || !path[0]) return;
    if (game->import_active) return;

    Omk4ImportProbe pr;
    Omk4Result res = omk4_importer_probe(path, &pr);
    if (res != OMK4_OK || !pr.valid) {
        copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                      pr.error_msg[0] ? pr.error_msg : "Invalid MK4 install folder or disk image.");
        game->setup_status_is_error = true;
        return;
    }

    if (pr.kind == OMK4_SRC_CD_INSTALL ||
        pr.kind == OMK4_SRC_GOG_INSTALL ||
        pr.kind == OMK4_SRC_CD_FOLDER) {
        if (reload_game_assets(game, pr.resolved_data_dir, pr.resolved_cue_path)) {
            snprintf(game->setup_status_msg, sizeof(game->setup_status_msg),
                     "LOADED %s! CONFIG SAVED.", omk4_import_source_kind_name(pr.kind));
            game->setup_status_is_error = false;
            game->asset_setup_cursor = 4; /* Highlight PLAY button */
        } else {
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "Failed to open FILESYS.DAT from selected folder.");
            game->setup_status_is_error = true;
        }
        return;
    }

    /* Disk image (.cue / .iso / .bin): launch background extraction thread so UI stays responsive. */
    if (!game->import_mutex) {
        game->import_mutex = omk4_platform_mutex_create();
    }
    copy_str_safe(game->import_src_path, sizeof(game->import_src_path), path);
    get_default_extract_dir(game, game->import_dest_dir, sizeof(game->import_dest_dir));
    game->import_active = true;
    game->import_cancel_requested = false;
    game->import_finished = false;
    game->import_result = OMK4_OK;
    game->import_files_done = 0u;
    game->import_files_total = 1u + pr.ecm_count;
    game->import_bytes_done = 0u;
    game->import_bytes_total = pr.total_extract_bytes;
    copy_str_safe(game->import_cur_file, sizeof(game->import_cur_file), "FILESYS.DAT");
    snprintf(game->setup_status_msg, sizeof(game->setup_status_msg),
             "EXTRACTING ASSETS FROM %s...", omk4_import_source_kind_name(pr.kind));
    game->setup_status_is_error = false;

    game->import_thread = omk4_platform_thread_create(import_worker_thread_fn,
                                                      "omk4_import",
                                                      game);
    if (!game->import_thread) {
        /* Fallback synchronous import if thread creation fails. */
        (void)import_worker_thread_fn(game);
    }
}

static void poll_background_import(Omk4Game *game)
{
    if (!game || !game->import_active) return;

    bool finished = false;
    Omk4Result res = OMK4_OK;
    char out_dir[OMK4_MAX_PATH] = {0};
    char out_cue[OMK4_MAX_PATH] = {0};
    Omk4ImportProbe out_pr;
    memset(&out_pr, 0, sizeof(out_pr));

    if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
    finished = game->import_finished;
    if (finished) {
        res = game->import_result;
        copy_str_safe(out_dir, sizeof(out_dir), game->import_out_data_dir);
        copy_str_safe(out_cue, sizeof(out_cue), game->import_out_cue_path);
        out_pr = game->import_out_probe;
    }
    if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);

    if (!finished) return;

    if (game->import_thread) {
        (void)omk4_platform_thread_wait(game->import_thread);
        game->import_thread = NULL;
    }
    game->import_active = false;

    if (res == OMK4_OK && out_dir[0] && reload_game_assets(game, out_dir, out_cue)) {
        snprintf(game->setup_status_msg, sizeof(game->setup_status_msg),
                 "IMPORT COMPLETE (%u ECM + %u CD TRACKS)! CONFIG SAVED.",
                 out_pr.ecm_count, out_pr.music_track_count);
        game->setup_status_is_error = false;
        game->asset_setup_cursor = 4; /* Highlight PLAY button */
    } else {
        copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                      out_pr.error_msg[0] ? out_pr.error_msg : "Disk image import failed.");
        game->setup_status_is_error = true;
    }
}

static bool map_window_mouse_to_virtual_640x480(const Omk4Game *game,
                                                float mx, float my,
                                                float *out_vx, float *out_vy)
{
    int ww = 1280, wh = 720;
    omk4_platform_get_window_size(game->platform, &ww, &wh);
    if (ww <= 0 || wh <= 0) return false;

    /* Match omk4_renderer_begin_2d(r, 640, 480, pillarbox_4_3=true). */
    float win_aspect = (float)ww / (float)wh;
    float target_aspect = 4.0f / 3.0f;
    float vx = 0.0f, vy = 0.0f, vw = (float)ww, vh = (float)wh;
    if (win_aspect > target_aspect) {
        vw = (float)wh * target_aspect;
        vx = ((float)ww - vw) * 0.5f;
    } else if (win_aspect < target_aspect) {
        vh = (float)ww / target_aspect;
        vy = ((float)wh - vh) * 0.5f;
    }
    if (vw <= 1.0f || vh <= 1.0f) return false;
    *out_vx = (mx - vx) * (640.0f / vw);
    *out_vy = (my - vy) * (480.0f / vh);
    return true;
}

static void truncate_middle(const char *src, char *dst, size_t dst_cap, size_t max_chars)
{
    if (!dst || dst_cap == 0u) return;
    if (!src || !src[0]) { dst[0] = '\0'; return; }
    size_t len = strlen(src);
    if (max_chars >= dst_cap) max_chars = dst_cap - 1u;
    if (len <= max_chars || max_chars < 10u) {
        copy_str_safe(dst, dst_cap, src);
        return;
    }
    size_t head = (max_chars - 3u) / 2u;
    size_t tail = max_chars - 3u - head;
    memcpy(dst, src, head);
    memcpy(dst + head, "...", 3u);
    memcpy(dst + head + 3u, src + (len - tail), tail);
    dst[head + 3u + tail] = '\0';
}

static void activate_asset_setup_button(Omk4Game *game, int idx)
{
    if (!game || game->import_active) return;
    const char *def_loc = game->cfg.data_dir[0] ? game->cfg.data_dir : NULL;
    switch (idx) {
    case 0: /* Browse Install Folder */
        if (omk4_platform_show_folder_dialog(game->platform, def_loc)) {
            game->setup_dialog_pending = true;
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "WAITING FOR OS FOLDER PICKER...");
            game->setup_status_is_error = false;
        } else {
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "OS dialog unavailable; use Manual Path or Drag & Drop.");
            game->setup_status_is_error = true;
        }
        break;
    case 1: /* Browse Disk Image (.cue / .iso / .bin) */
        if (omk4_platform_show_disk_image_dialog(game->platform, def_loc)) {
            game->setup_dialog_pending = true;
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "WAITING FOR OS DISK IMAGE PICKER (.CUE/.ISO/.BIN)...");
            game->setup_status_is_error = false;
        } else {
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "OS dialog unavailable; use Manual Path or Drag & Drop.");
            game->setup_status_is_error = true;
        }
        break;
    case 2: /* Manual path entry / clipboard paste */
        game->asset_setup_manual_edit = true;
        if (!game->setup_manual_buf[0] && game->cfg.data_dir[0]) {
            copy_str_safe(game->setup_manual_buf, sizeof(game->setup_manual_buf), game->cfg.data_dir);
        }
        omk4_platform_set_text_input(game->platform, true);
        copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                      "TYPE OR CTRL+V A FOLDER / .CUE / .ISO PATH, THEN PRESS ENTER.");
        game->setup_status_is_error = false;
        break;
    case 3: { /* Auto-detect */
        Omk4ImportProbe pr;
        if (omk4_importer_autodetect(game->pref_dir, &pr) == OMK4_OK && pr.valid) {
            start_asset_source_selection(game, pr.input_path[0] ? pr.input_path : pr.resolved_data_dir);
        } else {
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "No local/GOG install auto-detected. Browse or Drag & Drop.");
            game->setup_status_is_error = true;
        }
        break;
    }
    case 4: /* Play / Close or Exit */
        if (game->has_fsys) {
            game->asset_setup_open = false;
            game->asset_setup_manual_edit = false;
            omk4_platform_set_text_input(game->platform, false);
            if (game->sim.screen == OMK4_SCREEN_BOOT_MOVIE && !game->ecm_open) {
                omk4_sim_enter_screen(&game->sim, OMK4_SCREEN_MAIN_MENU);
            }
        } else {
            omk4_platform_request_quit(game->platform);
        }
        break;
    default:
        break;
    }
}

static void update_asset_setup_gui(Omk4Game *game)
{
    if (!game || !game->asset_setup_open) return;

    poll_background_import(game);

    /* 1. Check native OS file/folder dialog callback completion */
    char dlg_path[OMK4_MAX_PATH] = {0};
    char dlg_err[256] = {0};
    Omk4DialogResult dr = omk4_platform_poll_dialog(game->platform,
                                                    dlg_path, sizeof(dlg_path),
                                                    dlg_err, sizeof(dlg_err));
    if (dr == OMK4_DIALOG_SELECTED) {
        game->setup_dialog_pending = false;
        copy_str_safe(game->setup_manual_buf, sizeof(game->setup_manual_buf), dlg_path);
        start_asset_source_selection(game, dlg_path);
    } else if (dr == OMK4_DIALOG_CANCELLED) {
        game->setup_dialog_pending = false;
        copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                      "Selection cancelled.");
        game->setup_status_is_error = false;
    } else if (dr == OMK4_DIALOG_ERROR) {
        game->setup_dialog_pending = false;
        copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                      dlg_err[0] ? dlg_err : "File dialog error. Use Manual Path or Drag & Drop.");
        game->setup_status_is_error = true;
    }

    /* 2. Check Drag & Drop onto window */
    char drop_path[OMK4_MAX_PATH] = {0};
    if (omk4_platform_pop_dropped_path(game->platform, drop_path, sizeof(drop_path))) {
        if (game->asset_setup_manual_edit) {
            game->asset_setup_manual_edit = false;
            omk4_platform_set_text_input(game->platform, false);
        }
        copy_str_safe(game->setup_manual_buf, sizeof(game->setup_manual_buf), drop_path);
        start_asset_source_selection(game, drop_path);
    }

    /* 3. While importing, allow ESC to cancel */
    uint32_t menu_cur = game->input ? omk4_input_get_menu_mask(game->input) : 0u;
    uint32_t menu_edge = menu_cur & ~game->prev_setup_menu_mask;
    game->prev_setup_menu_mask = menu_cur;

    if (game->import_active) {
        if (menu_edge & OMK4_MENU_CANCEL) {
            if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
            game->import_cancel_requested = true;
            if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);
            copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                          "CANCELLING EXTRACTION...");
        }
        return;
    }

    /* 4. Manual text-entry mode */
    if (game->asset_setup_manual_edit) {
        char chunk[256];
        if (omk4_platform_pop_text_input(game->platform, chunk, sizeof(chunk)) > 0u) {
            size_t cur_len = strlen(game->setup_manual_buf);
            size_t add_len = strlen(chunk);
            if (cur_len + add_len >= sizeof(game->setup_manual_buf)) {
                add_len = (sizeof(game->setup_manual_buf) - 1u) - cur_len;
            }
            if (add_len > 0u) {
                memcpy(game->setup_manual_buf + cur_len, chunk, add_len);
                game->setup_manual_buf[cur_len + add_len] = '\0';
            }
        }
        bool bs = false, ent = false, esc = false, paste = false;
        if (omk4_platform_pop_text_keys(game->platform, &bs, &ent, &esc, &paste)) {
            if (bs) {
                size_t cur_len = strlen(game->setup_manual_buf);
                if (cur_len > 0u) game->setup_manual_buf[cur_len - 1u] = '\0';
            }
            if (paste) {
                char clip[OMK4_MAX_PATH];
                if (omk4_platform_get_clipboard_text(clip, sizeof(clip))) {
                    copy_str_safe(game->setup_manual_buf, sizeof(game->setup_manual_buf), clip);
                }
            }
            if (esc) {
                game->asset_setup_manual_edit = false;
                omk4_platform_set_text_input(game->platform, false);
                copy_str_safe(game->setup_status_msg, sizeof(game->setup_status_msg),
                              "Manual path entry cancelled.");
                game->setup_status_is_error = false;
            } else if (ent) {
                game->asset_setup_manual_edit = false;
                omk4_platform_set_text_input(game->platform, false);
                start_asset_source_selection(game, game->setup_manual_buf);
            }
        }
        return;
    }

    /* 5. Mouse hover & left-click hit-testing on the 5 action buttons */
    if (game->input) {
        float mx = 0.0f, my = 0.0f;
        uint32_t mbtn = 0u;
        omk4_input_get_mouse(game->input, &mx, &my, &mbtn);
        bool left_click = ((mbtn & 1u) != 0u) && ((game->prev_mouse_buttons & 1u) == 0u);
        game->prev_mouse_buttons = mbtn;

        float vx = 0.0f, vy = 0.0f;
        if (map_window_mouse_to_virtual_640x480(game, mx, my, &vx, &vy)) {
            for (int i = 0; i < 5; i++) {
                float by = 186.0f + (float)i * 40.0f;
                if (vx >= 82.0f && vx <= 558.0f && vy >= by && vy <= by + 32.0f) {
                    game->asset_setup_cursor = i;
                    if (left_click) {
                        activate_asset_setup_button(game, i);
                        return;
                    }
                }
            }
        }
    }

    /* 6. Keyboard / Gamepad navigation */
    if (menu_edge & OMK4_MENU_UP) {
        game->asset_setup_cursor = (game->asset_setup_cursor + 4) % 5;
    } else if (menu_edge & OMK4_MENU_DOWN) {
        game->asset_setup_cursor = (game->asset_setup_cursor + 1) % 5;
    } else if (menu_edge & OMK4_MENU_CONFIRM) {
        activate_asset_setup_button(game, game->asset_setup_cursor);
    } else if (menu_edge & OMK4_MENU_CANCEL) {
        if (game->has_fsys) {
            game->asset_setup_open = false;
        }
    }
}

static void render_asset_setup_screen(Omk4Game *game)
{
    Omk4Renderer *r = game->renderer;
    if (!r) return;

    omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    if (game->has_fsys) {
        draw_menu_backdrop(game);
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(8, 5, 12, 185));
    } else {
        /* Gothic dark-crimson framed backdrop when first-run without game files yet. */
        omk4_renderer_end_2d(r);
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, false);
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(14, 8, 16, 255));
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 8.0f, OMK4_RGBA(140, 24, 20, 255));
        omk4_renderer_draw_rect_2d(r, 0.0f, 472.0f, 640.0f, 8.0f, OMK4_RGBA(140, 24, 20, 255));
        omk4_renderer_end_2d(r);
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    }

    /* Header */
    draw_centered_text(r, 320.0f, 20.0f, 2.0f, OMK4_RGBA(255, 198, 42, 255),
                       "MORTAL KOMBAT 4 - ASSET SETUP");
    draw_centered_text(r, 320.0f, 48.0f, 0.95f, OMK4_RGBA(220, 205, 180, 235),
                       "SELECT YOUR ORIGINAL PC INSTALL FOLDER OR CD DISK IMAGE (.CUE/.ISO/.BIN)");

    /* Status Card */
    uint32_t accent = game->import_active
                          ? OMK4_RGBA(70, 205, 255, 255)
                          : (game->has_fsys ? OMK4_RGBA(60, 225, 95, 255)
                                            : OMK4_RGBA(225, 70, 50, 255));
    omk4_renderer_draw_rect_2d(r, 42.0f, 68.0f, 556.0f, 102.0f, OMK4_RGBA(18, 12, 24, 242));
    omk4_renderer_draw_rect_2d(r, 42.0f, 68.0f, 556.0f, 2.0f, OMK4_RGBA(205, 165, 55, 210));
    omk4_renderer_draw_rect_2d(r, 42.0f, 168.0f, 556.0f, 2.0f, OMK4_RGBA(205, 165, 55, 170));
    omk4_renderer_draw_rect_2d(r, 42.0f, 68.0f, 6.0f, 102.0f, accent);

    char line1[128];
    if (game->has_fsys) {
        snprintf(line1, sizeof(line1), "STATUS: READY   |   SOURCE: %s",
                 omk4_import_source_kind_name(game->setup_probe.kind != OMK4_SRC_NONE
                                                  ? game->setup_probe.kind
                                                  : OMK4_SRC_CD_INSTALL));
    } else {
        snprintf(line1, sizeof(line1), "STATUS: GAME ASSETS REQUIRED (NO GAME FILES ARE BUNDLED)");
    }
    omk4_renderer_draw_text_2d(r, 58.0f, 78.0f, 1.0f, accent, line1);

    char short_dir[64];
    truncate_middle(game->cfg.data_dir[0] ? game->cfg.data_dir : "NOT CONFIGURED",
                    short_dir, sizeof(short_dir), 54u);
    char line2[96];
    snprintf(line2, sizeof(line2), "DATA: %s", short_dir);
    omk4_renderer_draw_text_2d(r, 58.0f, 98.0f, 0.95f, OMK4_RGBA(235, 228, 218, 245), line2);

    char line3[128];
    if (game->has_fsys) {
        snprintf(line3, sizeof(line3),
                 "FILESYS: %.1f MB (%u ITEMS)  |  MOVIES: %u ECM  |  MUSIC: %u TRACKS",
                 (double)game->fsys.file_size / (1024.0 * 1024.0),
                 game->fsys.entry_count,
                 game->setup_probe.ecm_count,
                 game->has_cd_music ? omk4_cdmusic_track_count(&game->cd_music) : 0u);
    } else {
        snprintf(line3, sizeof(line3),
                 "SUPPORTS: 1998 PC CD INSTALL, GOG INSTALL, .CUE/.BIN, .ISO");
    }
    omk4_renderer_draw_text_2d(r, 58.0f, 118.0f, 0.90f, OMK4_RGBA(190, 210, 235, 240), line3);

    char line4[128];
    if (game->setup_status_msg[0]) {
        truncate_middle(game->setup_status_msg, line4, sizeof(line4), 64u);
    } else if (game->has_fsys) {
        snprintf(line4, sizeof(line4), "%s",
                 game->port ? "MK4.EXE: FROM THE 1998 CD. THE ORIGINAL GAME PLAYS"
                            : "MK4.EXE: NOT THE 1998 CD'S. CHOOSE THE CD FOR THE ORIGINAL GAME");
    } else if (game->cfg.cd_cue_path[0]) {
        char scue[54];
        truncate_middle(game->cfg.cd_cue_path, scue, sizeof(scue), 52u);
        snprintf(line4, sizeof(line4), "CD-DA: %s", scue);
    } else {
        char scfg[54];
        truncate_middle(game->cfg_path[0] ? game->cfg_path : "openmk4.cfg", scfg, sizeof(scfg), 52u);
        snprintf(line4, sizeof(line4), "CONFIG: %s", scfg);
    }
    uint32_t l4_col = game->setup_status_is_error
                          ? OMK4_RGBA(255, 115, 95, 255)
                          : OMK4_RGBA(255, 218, 95, 240);
    omk4_renderer_draw_text_2d(r, 58.0f, 142.0f, 0.90f, l4_col, line4);

    /* Action Buttons (5 rows, clickable & keyboard-navigable) */
    const char *btn_labels[5];
    btn_labels[0] = "BROWSE INSTALL FOLDER...  (CD / GOG / MOUNTED DISC)";
    btn_labels[1] = "BROWSE DISK IMAGE...  (.CUE / .ISO / .BIN / FILESYS)";
    btn_labels[2] = "ENTER OR PASTE PATH MANUALLY  (CTRL+V)";
    btn_labels[3] = "AUTO-DETECT LOCAL / GOG INSTALL";
    btn_labels[4] = game->has_fsys ? "SAVE & PLAY MORTAL KOMBAT 4" : "EXIT OPENMK4";

    for (int i = 0; i < 5; i++) {
        float by = 186.0f + (float)i * 40.0f;
        bool sel = (!game->asset_setup_manual_edit && !game->import_active &&
                    game->asset_setup_cursor == i);
        uint32_t bg = OMK4_RGBA(28, 20, 36, 232);
        uint32_t border = OMK4_RGBA(110, 92, 75, 215);
        uint32_t fg = OMK4_RGBA(235, 226, 214, 245);

        if (i == 4 && game->has_fsys) {
            bg = sel ? OMK4_RGBA(34, 138, 62, 245) : OMK4_RGBA(22, 82, 42, 235);
            border = sel ? OMK4_RGBA(140, 255, 155, 255) : OMK4_RGBA(70, 175, 95, 230);
            fg = OMK4_RGBA(255, 255, 225, 255);
        } else if (sel) {
            bg = OMK4_RGBA(168, 30, 24, 240);
            border = OMK4_RGBA(255, 210, 75, 255);
            fg = OMK4_RGBA(255, 238, 105, 255);
        }

        omk4_renderer_draw_rect_2d(r, 80.0f, by - 2.0f, 480.0f, 36.0f, border);
        omk4_renderer_draw_rect_2d(r, 82.0f, by, 476.0f, 32.0f, bg);
        draw_centered_text(r, 320.0f, by + 11.0f, 1.05f, fg, btn_labels[i]);
    }

    /* Optional Manual Path Editor Overlay */
    if (game->asset_setup_manual_edit) {
        omk4_renderer_draw_rect_2d(r, 56.0f, 392.0f, 528.0f, 56.0f, OMK4_RGBA(12, 16, 28, 250));
        omk4_renderer_draw_rect_2d(r, 56.0f, 392.0f, 528.0f, 2.0f, OMK4_RGBA(100, 210, 255, 255));
        omk4_renderer_draw_rect_2d(r, 56.0f, 446.0f, 528.0f, 2.0f, OMK4_RGBA(100, 210, 255, 255));
        char shown[64];
        size_t mlen = strlen(game->setup_manual_buf);
        const char *tail = (mlen > 56u) ? (game->setup_manual_buf + (mlen - 56u)) : game->setup_manual_buf;
        snprintf(shown, sizeof(shown), "> %.56s%s", tail, (((game->frames_rendered / 20u) & 1u) == 0u) ? "_" : "");
        omk4_renderer_draw_text_2d(r, 68.0f, 404.0f, 1.0f, OMK4_RGBA(255, 255, 255, 255), shown);
        draw_centered_text(r, 320.0f, 428.0f, 0.85f, OMK4_RGBA(155, 225, 255, 240),
                           "ENTER: APPLY PATH   |   CTRL+V: PASTE CLIPBOARD   |   ESC: CANCEL");
    } else if (game->import_active) {
        /* Live Disk-Image Extraction Progress Bar */
        uint32_t fdone = 0u, ftotal = 1u;
        uint64_t bdone = 0u, btotal = 1u;
        char curf[64] = {0};
        if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
        fdone = game->import_files_done;
        ftotal = game->import_files_total ? game->import_files_total : 1u;
        bdone = game->import_bytes_done;
        btotal = game->import_bytes_total ? game->import_bytes_total : 1u;
        copy_str_safe(curf, sizeof(curf), game->import_cur_file);
        if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);

        float frac = (float)((double)bdone / (double)btotal);
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        omk4_renderer_draw_rect_2d(r, 62.0f, 396.0f, 516.0f, 48.0f, OMK4_RGBA(14, 10, 22, 245));
        omk4_renderer_draw_rect_2d(r, 76.0f, 406.0f, 488.0f, 16.0f, OMK4_RGBA(42, 32, 48, 255));
        omk4_renderer_draw_rect_2d(r, 78.0f, 408.0f, 484.0f * frac, 12.0f, OMK4_RGBA(60, 215, 115, 255));
        char pbuf[112];
        snprintf(pbuf, sizeof(pbuf), "EXTRACTING %s (%u/%u)  %d%%  [ESC: CANCEL]",
                 curf[0] ? curf : "ASSETS", fdone, ftotal, (int)(frac * 100.0f));
        draw_centered_text(r, 320.0f, 428.0f, 0.85f, OMK4_RGBA(240, 235, 200, 255), pbuf);
    } else {
        draw_centered_text(r, 320.0f, 402.0f, 0.90f, OMK4_RGBA(175, 215, 245, 230),
                           "TIP: DRAG & DROP AN INSTALL FOLDER OR .CUE/.ISO ONTO THIS WINDOW");
        draw_centered_text(r, 320.0f, 424.0f, 0.90f, OMK4_RGBA(215, 200, 170, 220),
                           "CLICK ANY BUTTON OR USE UP/DOWN + ENTER   |   F6: TOGGLE SETUP");
    }

    omk4_renderer_end_2d(r);
}

/* ---- Rollback Netcode Callbacks ---- */

static size_t net_cb_save(void *ud, void *dst, size_t max_bytes)
{
    Omk4Game *game = (Omk4Game *)ud;
    return omk4_sim_save(&game->sim, dst, max_bytes);
}

static bool net_cb_load(void *ud, const void *src, size_t size)
{
    Omk4Game *game = (Omk4Game *)ud;
    return omk4_sim_load(&game->sim, src, size);
}

static void net_cb_step(void *ud, uint64_t frame,
                        const Omk4NetInput inputs[OMK4_NET_MAX_PLAYERS],
                        bool is_rollback)
{
    (void)frame;
    Omk4Game *game = (Omk4Game *)ud;
    game->rollback_in_progress = is_rollback;
    omk4_sim_step(&game->sim, inputs[0].buttons, inputs[1].buttons);
    game->last_hash = omk4_sim_hash(&game->sim);
    if (!is_rollback) {
        sync_audio_and_movies(game);
    }
    game->rollback_in_progress = false;
}

static uint64_t net_cb_hash(void *ud)
{
    Omk4Game *game = (Omk4Game *)ud;
    return omk4_sim_hash(&game->sim);
}

/* ---- 3D Stage & Fighter Rendering ---- */

typedef struct Omk4StageMood {
    float scale;
    float sky_rgb[3];
    float ambient_rgb[3];
    float dir_rgb[3];
    float dir_intensity;
    float fog_rgb[3];
    float fog_start;
    float fog_end;
    float torch_rgb[3];
    float torch_intensity;
} Omk4StageMood;

static const Omk4StageMood k_stage_moods[OMK4_STAGE_COUNT] = {
    /* 0: The Tomb (warm amber torches, sandstone tomb) */
    { 0.0034f, {0.06f, 0.04f, 0.06f}, {0.42f, 0.36f, 0.34f}, {1.00f, 0.90f, 0.76f}, 0.92f,
      {0.07f, 0.04f, 0.05f}, 12.0f, 34.0f, {1.00f, 0.56f, 0.18f}, 1.35f },
    /* 1: The Prison (cold industrial steel-blue + harsh cellblock light) */
    { 0.0032f, {0.04f, 0.06f, 0.09f}, {0.38f, 0.43f, 0.50f}, {0.92f, 0.96f, 1.00f}, 0.95f,
      {0.05f, 0.07f, 0.10f}, 13.0f, 34.0f, {0.72f, 0.84f, 1.00f}, 1.05f },
    /* 2: Living Forest (eerie moonlit emerald mist) */
    { 0.0031f, {0.03f, 0.08f, 0.07f}, {0.34f, 0.44f, 0.40f}, {0.82f, 0.96f, 0.90f}, 0.88f,
      {0.04f, 0.09f, 0.08f}, 14.0f, 42.0f, {0.45f, 0.95f, 0.65f}, 0.95f },
    /* 3: Well of Souls (eldritch green soul-vortex glow) */
    { 0.0034f, {0.03f, 0.09f, 0.06f}, {0.35f, 0.45f, 0.36f}, {0.86f, 1.00f, 0.82f}, 0.90f,
      {0.04f, 0.09f, 0.06f}, 14.0f, 48.0f, {0.35f, 1.00f, 0.42f}, 1.25f },
    /* 4: Elder Gods (regal celestial indigo & golden torchlight) */
    { 0.0034f, {0.05f, 0.05f, 0.12f}, {0.40f, 0.38f, 0.48f}, {0.98f, 0.92f, 0.82f}, 0.94f,
      {0.06f, 0.05f, 0.13f}, 13.0f, 36.0f, {0.88f, 0.72f, 1.00f}, 1.15f },
    /* 5: Goro's Lair (deep dungeon torchlight) */
    { 0.0032f, {0.05f, 0.03f, 0.04f}, {0.38f, 0.34f, 0.32f}, {1.00f, 0.86f, 0.70f}, 0.92f,
      {0.06f, 0.04f, 0.04f}, 14.0f, 38.0f, {1.00f, 0.52f, 0.16f}, 1.40f },
    /* 6: Ice Pit (crisp glacial cyan & frosty moonlight) */
    { 0.0031f, {0.06f, 0.12f, 0.18f}, {0.46f, 0.52f, 0.60f}, {0.92f, 0.97f, 1.00f}, 0.96f,
      {0.08f, 0.14f, 0.21f}, 14.0f, 38.0f, {0.55f, 0.85f, 1.00f}, 1.05f },
    /* 7: Shaolin Temple (golden dusk & crimson temple lanterns) */
    { 0.0040f, {0.09f, 0.05f, 0.04f}, {0.45f, 0.39f, 0.34f}, {1.00f, 0.88f, 0.72f}, 0.95f,
      {0.10f, 0.05f, 0.04f}, 12.0f, 34.0f, {1.00f, 0.62f, 0.22f}, 1.30f },
    /* 8: Reptile's Lair (serpent shrine jade & violet shadows) */
    { 0.0030f, {0.04f, 0.07f, 0.06f}, {0.38f, 0.44f, 0.38f}, {0.92f, 0.98f, 0.86f}, 0.90f,
      {0.04f, 0.07f, 0.06f}, 13.0f, 36.0f, {0.42f, 0.96f, 0.55f}, 1.20f },
    /* 9: Wind World (high mountain twilight azure & violet clouds) */
    { 0.0034f, {0.08f, 0.11f, 0.19f}, {0.48f, 0.49f, 0.56f}, {0.96f, 0.95f, 1.00f}, 0.96f,
      {0.10f, 0.13f, 0.22f}, 18.0f, 68.0f, {0.70f, 0.82f, 1.00f}, 0.95f },
    /* 10: The Skull (hellfire crimson cavern) */
    { 0.0036f, {0.09f, 0.03f, 0.03f}, {0.44f, 0.34f, 0.30f}, {1.00f, 0.86f, 0.72f}, 0.94f,
      {0.10f, 0.03f, 0.03f}, 12.0f, 32.0f, {1.00f, 0.44f, 0.14f}, 1.45f },
    /* 11: Shinnok's Spire (Netherrealm crimson-violet abyss) */
    { 0.0036f, {0.08f, 0.03f, 0.09f}, {0.44f, 0.35f, 0.46f}, {1.00f, 0.86f, 0.94f}, 0.95f,
      {0.09f, 0.03f, 0.10f}, 12.0f, 34.0f, {0.96f, 0.32f, 0.48f}, 1.35f }
};

static const Omk4StageMood *get_stage_mood(int32_t stage_id)
{
    if (stage_id < 0 || stage_id >= (int32_t)OMK4_STAGE_COUNT) stage_id = 0;
    return &k_stage_moods[stage_id];
}

static void render_stage_3d(Omk4Game *game, int32_t stage_id, float darken, float cam_eye_z)
{
    (void)cam_eye_z;
    Omk4GpuGeo *sg = ensure_stage_geo(game, stage_id);
    Omk4Renderer *r = game->renderer;
    const Omk4StageMood *mood = get_stage_mood(stage_id);
    float sc = mood->scale;
    uint32_t anim_tick = (uint32_t)(game->sim.frame / 5u);

    uint8_t shade = (uint8_t)(255.0f * (1.0f - 0.72f * darken));
    uint32_t stage_tint = OMK4_RGBA(shade, shade, shade, 255);

    /* Special Stage 11 (Shinnok's Spire): combine cliff_ge.geo precipice + rocky spire
     * plateau floor + ped_geo.geo sculpted Shinnok monument positioned cleanly behind the arena! */
    if (stage_id == (int32_t)OMK4_STAGE_SHINNOKS_SPIRE) {
        if (game->cliff_geo.loaded && game->cliff_geo.batch_count > 0u) {
            float rx[16], s0[16], tr[16], m1[16], model[16];
            omk4_mat4_rotate_x(rx, OMK4_PI);
            omk4_mat4_scale(s0, 0.0046f, 0.0046f, 0.0046f);
            omk4_mat4_translate(tr, 0.0f, -0.05f, -0.5f);
            omk4_mat4_mul(m1, rx, s0);
            omk4_mat4_mul(model, tr, m1);

            Omk4DrawParams3D dp = omk4_draw_params_default();
            memcpy(dp.model, model, sizeof(model));
            dp.tint_rgba = stage_tint;
            dp.lit = true;
            dp.double_sided = true;
            dp.specular_scale = 0.10f;
            dp.rim_strength = 0.08f;
            for (uint32_t i = 0u; i < game->cliff_geo.batch_count; i++) {
                dp.texture = geo_tex_handle(&game->cliff_geo, game->cliff_geo.batches[i].tex_page);
                omk4_renderer_draw_mesh(r, game->cliff_geo.batches[i].mesh, &dp);
            }
        }
        if (sg && sg->loaded && sg->batch_count > 0u) {
            float rx[16], ry[16], s0[16], tr[16], m1[16], m2[16], model[16];
            omk4_mat4_rotate_x(rx, OMK4_PI);
            omk4_mat4_rotate_y(ry, 0.12f * sinf((float)game->sim.frame * 0.012f));
            omk4_mat4_scale(s0, 0.0042f, 0.0042f, 0.0042f);
            omk4_mat4_translate(tr, 0.0f, 2.35f, -7.8f);
            omk4_mat4_mul(m1, rx, s0);
            omk4_mat4_mul(m2, ry, m1);
            omk4_mat4_mul(model, tr, m2);

            Omk4DrawParams3D dp = omk4_draw_params_default();
            memcpy(dp.model, model, sizeof(model));
            dp.tint_rgba = stage_tint;
            dp.lit = true;
            dp.double_sided = true;
            dp.alpha_cutoff = 0.1f;
            dp.specular_scale = 0.22f;
            dp.rim_strength = 0.25f;
            for (uint32_t i = 0u; i < sg->batch_count; i++) {
                dp.texture = geo_tex_handle(sg, sg->batches[i].tex_page);
                omk4_renderer_draw_mesh(r, sg->batches[i].mesh, &dp);
            }
        }
    } else if (sg && sg->loaded && sg->batch_count > 0u) {
        float rx[16], s0[16], base_model[16];
        omk4_mat4_rotate_x(rx, OMK4_PI);
        omk4_mat4_scale(s0, sc, sc, sc);
        omk4_mat4_mul(base_model, rx, s0);

        for (int pass = 0; pass < 2; pass++) {
            bool additive_pass = (pass == 1);
            for (uint32_t i = 0u; i < sg->batch_count; i++) {
                const Omk4GpuBatch *b = &sg->batches[i];
                bool is_vfx = (b->block_type == 256u);
                if (is_vfx != additive_pass) continue;

                if (b->anim_group_len > 1u) {
                    uint32_t active_idx = (anim_tick + (uint32_t)b->anim_group_id * 3u) %
                                          (uint32_t)b->anim_group_len;
                    if (b->anim_frame_idx != active_idx) continue;
                }

                float span_x = b->bbox_max.x - b->bbox_min.x;
                float span_y = b->bbox_max.y - b->bbox_min.y;
                float span_z = b->bbox_max.z - b->bbox_min.z;
                float sub_cx = 0.5f * (b->bbox_min.x + b->bbox_max.x);
                float sub_cz = 0.5f * (b->bbox_min.z + b->bbox_max.z);
                bool is_prison_fan = (stage_id == (int32_t)OMK4_STAGE_PRISON && b->submesh_idx == 2u);
                if (!is_prison_fan && b->block_type != 64u &&
                    fabsf(sub_cx) < 160.0f && fabsf(sub_cz) < 160.0f &&
                    span_x < 360.0f && span_z < 360.0f) {
                    continue;
                }

                float world_z = -sub_cz * sc;
                bool is_floor = (b->block_type == 64u);
                bool is_low_curb = (span_y < 420.0f && b->bbox_min.y > -420.0f && b->bbox_max.y >= -40.0f);
                if (!is_prison_fan && !is_floor && !is_low_curb && world_z > 1.55f) {
                    continue;
                }

                Omk4DrawParams3D dp = omk4_draw_params_default();
                if (is_prison_fan) {
                    float f_rz[16], f_rx[16], f_sc[16], f_tr[16], m1[16], m2[16];
                    omk4_mat4_rotate_z(f_rz, (float)game->sim.frame * 0.048f);
                    omk4_mat4_rotate_x(f_rx, OMK4_PI);
                    omk4_mat4_scale(f_sc, sc, sc, sc);
                    omk4_mat4_translate(f_tr, -0.14f, 3.82f, -9.45f);
                    omk4_mat4_mul(m1, f_rx, f_sc);
                    omk4_mat4_mul(m2, f_rz, m1);
                    omk4_mat4_mul(dp.model, f_tr, m2);
                } else {
                    memcpy(dp.model, base_model, sizeof(base_model));
                }

                dp.texture = geo_tex_handle(sg, b->tex_page);
                dp.double_sided = true;
                if (additive_pass) {
                    dp.blend = OMK4_BLEND_ADDITIVE;
                    dp.lit = false;
                    dp.depth_write = false;
                    dp.alpha_cutoff = 0.02f;
                    dp.tint_rgba = OMK4_RGBA(255, 225, 175, 235);
                    dp.emissive_boost = 2.15f * (1.0f - 0.45f * darken);
                } else {
                    dp.blend = OMK4_BLEND_OPAQUE;
                    dp.lit = true;
                    dp.depth_write = true;
                    dp.alpha_cutoff = is_floor ? 0.0f : 0.12f;
                    dp.tint_rgba = stage_tint;
                    dp.specular_scale = (stage_id == (int32_t)OMK4_STAGE_ICE_PIT && is_floor) ? 0.40f : 0.12f;
                    dp.specular_power = (stage_id == (int32_t)OMK4_STAGE_ICE_PIT && is_floor) ? 48.0f : 24.0f;
                    dp.rim_strength = 0.06f;
                }
                omk4_renderer_draw_mesh(r, b->mesh, &dp);
            }
        }
    }

    if (!sg || !sg->loaded || !sg->has_native_floor) {
        Omk4MeshHandle fmesh = (sg && sg->loaded && sg->fallback_floor_mesh)
                                   ? sg->fallback_floor_mesh
                                   : game->floor_mesh;
        if (fmesh) {
            Omk4DrawParams3D dp = omk4_draw_params_default();
            omk4_mat4_translate(dp.model, 0.0f, -0.01f, 0.0f);
            dp.texture = (sg && sg->loaded) ? geo_tex_handle(sg, sg->floor_tex_page) : 0u;
            uint8_t fs = (uint8_t)(215.0f * (1.0f - 0.7f * darken));
            dp.tint_rgba = OMK4_RGBA(fs, (uint8_t)(fs * 95 / 100), (uint8_t)(fs * 90 / 100), 255);
            dp.lit = true;
            dp.double_sided = true;
            dp.specular_scale = 0.14f;
            dp.rim_strength = 0.05f;
            omk4_renderer_draw_mesh(r, fmesh, &dp);
        }
    }
}

typedef struct Omk4FighterRigMap {
    int8_t limb[15];       /* Primary submesh indices for the 15 humanoid bones */
    int8_t head_acc;       /* Optional head accessory (hat / hair / ponytail), -1 if none */
    int8_t pelvis_acc;     /* Optional pelvis accessory (front loincloth/tabard/sash), -1 if none */
    int8_t extra_acc_sub[2];  /* Optional bilateral limb accessories (Sub-Zero knee pads, Reiko hand guards) */
    int8_t extra_acc_bone[2]; /* Parent humanoid bone indices (0..14) for extra_acc_sub, -1 if unused */
    bool   has_extra_arms; /* Goro's second pair of arms */
    int8_t extra_arm[6];   /* Lower L_arm (3) + Lower R_arm (3) primary submesh indices */
} Omk4FighterRigMap;

/* Verified per-fighter primary (block_type==1) submesh mapping across all 18 MK4 kombatants
 * (cross-verified directly against MK4.EXE skeleton descriptor table 0x004DAE60..0x004DB158).
 * Bone order: 0:Pelvis, 1:Torso, 2:Head,
 *   3..5:L_Arm(+X side: upper/fore/hand), 6..8:R_Arm(-X side: upper/fore/hand),
 *   9..11:L_Leg(+X side: thigh/shin/foot), 12..14:R_Leg(-X side: thigh/shin/foot). */
static const Omk4FighterRigMap k_fighter_rigs[OMK4_FIGHTER_COUNT] = {
    /* 0: Kai (me_geo.geo, 17 prim; skips 2-tri markers 3 & 10) */
    { { 0, 1, 2,  4, 5, 6,  7, 8, 9, 11,12,13, 14,15,16 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 1: Raiden (ra_geo.geo, 17 prim; sub[3]=straw hat, sub[16]=front sash) */
    { { 0, 1, 2,  4, 5, 6,  7, 8, 9, 10,11,12, 13,14,15 },  3, 16, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 2: Shinnok (sh_geo.geo, 15 prim; feet are 17 tris) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8,  9,10,11, 12,13,14 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 3: Liu Kang (lk_geo.geo, 16 prim; sub[3]=hair/headband) */
    { { 0, 1, 2,  4, 5, 6,  7, 8, 9, 10,11,12, 13,14,15 },  3, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 4: Reptile (re_geo.geo, 18 prim; sub[2..5]=4 head variants) */
    { { 0, 1, 2,  6, 7, 8,  9,10,11, 12,13,14, 15,16,17 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 5: Scorpion (sc_geo.geo, 21 prim; sub[9]=front loincloth) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8, 15,16,17, 18,19,20 }, -1,  9, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 6: Jax (jx_geo.geo, 15 prim) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8,  9,10,11, 12,13,14 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 7: Reiko (ns_geo.geo, 18 prim; sub[11]=front tabard, sub[6,10]=L/R hand guards) */
    { { 0, 1, 2,  3, 4, 5,  7, 8, 9, 12,13,14, 15,16,17 }, -1, 11, { 6,10}, { 5, 8}, false, {-1,-1,-1,-1,-1,-1} },
    /* 8: Johnny Cage (jc_geo.geo, 15 prim) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8,  9,10,11, 12,13,14 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 9: Jarek (ja_geo.geo, 15 prim) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8,  9,10,11, 12,13,14 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 10: Tanya (ta_geo.geo, 16 prim; UNIQUE: L_arm=2..4, Head=5, Ponytail=6, R_arm=7..9) */
    { { 0, 1, 5,  2, 3, 4,  7, 8, 9, 10,11,12, 13,14,15 },  6, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 11: Fujin (wg_geo.geo, 27 prim; sub[3..14]=flowing hair sway frames, neutral=3) */
    { { 0, 1, 2, 15,16,17, 18,19,20, 21,22,23, 24,25,26 },  3, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 12: Sub-Zero (sz_geo.geo, 18 prim; sub[9]=front tabard, sub[13,17]=L/R blue knee pads) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8, 10,11,12, 14,15,16 }, -1,  9, {13,17}, {10,13}, false, {-1,-1,-1,-1,-1,-1} },
    /* 13: Quan Chi (qc_geo.geo, 15 prim) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8,  9,10,11, 12,13,14 }, -1, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 14: Sonya (sb_geo.geo, 27 prim; sub[3..14]=ponytail sway frames, centered neutral=4) */
    { { 0, 1, 2, 15,16,17, 18,19,20, 21,22,23, 24,25,26 },  4, -1, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 15: Goro (go_geo.geo, 22 prim; sub[3]=ponytail, 4..9=upper arms, 10..15=lower arms!) */
    { { 0, 1, 2,  4, 5, 6,  7, 8, 9, 16,17,18, 19,20,21 },  3, -1, {-1,-1}, {-1,-1}, true,  {10,11,12, 13,14,15} },
    /* 16: Noob Saibot (nns_geo.geo, 16 prim; sub[9]=front tabard) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8, 10,11,12, 13,14,15 }, -1,  9, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
    /* 17: Meat (sc_g_geo.geo, 21 prim; sub[9]=front loincloth) */
    { { 0, 1, 2,  3, 4, 5,  6, 7, 8, 15,16,17, 18,19,20 }, -1,  9, {-1,-1}, {-1,-1}, false, {-1,-1,-1,-1,-1,-1} },
};

/* Exact per-fighter MK4.EXE joint offset tables (in native MK4 .GEO units = raw_s32 / 256.0f),
 * extracted verbatim from 1998 US CD MK4.EXE skeleton descriptor blocks (0x004DAE60..0x004DB158).
 * Right-side limbs mirror the X component (-x, +y, +z) exactly as in MK4.EXE. */
typedef struct Omk4FighterJoints {
    float torso[3];        /* Pelvis -> Torso */
    float head[3];         /* Torso  -> Head */
    float sh_l[3];         /* Torso  -> L_UpperArm (+X) */
    float el_l[3];         /* L_UArm -> L_Forearm */
    float wr_l[3];         /* L_FArm -> L_Hand */
    float hip_l[3];        /* Pelvis -> L_Thigh (+X) */
    float kn_l[3];         /* L_Thigh-> L_Shin */
    float an_l[3];         /* L_Shin -> L_Foot */
    float head_acc_off[3]; /* Head   -> Head accessory (Raiden hat, Sonya ponytail) */
} Omk4FighterJoints;

static const Omk4FighterJoints k_fighter_joints[OMK4_FIGHTER_COUNT] = {
    /*  0: Kai (me_geo.geo) */
    { {0.0f, -8.33f, 0.0f},  {0.0f, -149.72f, 20.29f},
      {56.58f, -86.82f, 20.16f}, { 0.54f, -80.77f, 3.36f}, {1.34f, -78.22f, -1.48f},
      {23.92f,  36.96f,  0.67f}, {-1.75f,-116.20f, 1.64f}, {13.17f,-132.38f,  9.41f},
      {0.0f, 0.0f, 0.0f} },
    /*  1: Raiden (ra_geo.geo; straw hat at (0, -32.00, -2.56)) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -147.20f, 18.81f},
      {61.05f, -76.80f, 20.22f}, {-5.12f, -87.17f, 0.77f}, {5.76f, -71.04f,  0.00f},
      {24.32f,  43.52f, -6.65f}, {-5.38f,-120.57f, 0.00f}, {15.36f,-129.28f,  5.12f},
      {0.0f, -32.00f, -2.56f} },
    /*  2: Shinnok (sh_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -149.63f, 21.25f},
      {60.16f, -88.32f, 21.12f}, { 0.00f, -80.64f, 6.40f}, {1.28f, -74.24f, -1.28f},
      {26.24f,  42.24f, 11.52f}, { 2.56f,-119.04f, 5.12f}, {12.80f,-134.40f,  8.96f},
      {0.0f, 0.0f, 0.0f} },
    /*  3: Liu Kang (lk_geo.geo) */
    { {0.0f, -8.33f, -3.34f}, {0.0f, -149.72f, 20.29f},
      {56.58f, -86.82f, 20.16f}, { 0.54f, -80.77f, 3.36f}, {1.34f, -78.22f, -1.48f},
      {27.95f,  36.96f,  0.67f}, {-1.75f,-116.20f, 1.64f}, {11.15f,-132.38f,  9.41f},
      {0.0f, 0.0f, 0.0f} },
    /*  4: Reptile (re_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -149.63f, 21.25f},
      {60.16f, -84.48f, 19.84f}, { 0.00f, -81.92f, 5.12f}, {2.56f, -79.36f,  0.00f},
      {26.24f,  39.68f, 11.52f}, { 2.56f,-121.60f, 5.12f}, {13.44f,-134.40f,  8.96f},
      {0.0f, 0.0f, 0.0f} },
    /*  5: Scorpion (sc_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.09f, 22.04f},
      {63.36f, -81.88f, 24.24f}, {-8.06f, -80.89f, 2.69f}, {4.35f, -64.64f, -0.77f},
      {22.96f,  51.43f, -2.25f}, {-7.22f,-119.52f, 5.79f}, {17.92f,-127.31f,  7.04f},
      {0.0f, 0.0f, 0.0f} },
    /*  6: Jax (jx_geo.geo) */
    { {0.0f, -6.53f, 0.0f},  {0.0f, -142.31f, 30.81f},
      {58.75f, -82.25f, 29.38f}, {-7.83f, -84.86f, 1.30f}, {2.61f, -75.72f,  0.00f},
      {24.15f,  40.47f, 11.75f}, {-7.31f,-122.46f, 5.88f}, {15.14f,-137.09f, 10.96f},
      {0.0f, 0.0f, 0.0f} },
    /*  7: Reiko (ns_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.11f, 22.31f},
      {63.36f, -81.89f, 24.24f}, {-8.19f, -80.38f, 0.00f}, {4.35f, -64.64f,  0.00f},
      {22.97f,  51.43f, -0.96f}, {-7.22f,-119.57f, 5.79f}, {14.72f,-129.66f,  7.04f},
      {0.0f, 0.0f, 0.0f} },
    /*  8: Johnny Cage (jc_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.11f, 28.93f},
      {57.60f, -80.64f, 28.80f}, {-7.68f, -83.20f, 0.64f}, {2.56f, -74.36f,  0.00f},
      {21.76f,  37.12f, 11.52f}, {-4.48f,-121.60f, 5.12f}, {14.72f,-132.48f,  1.92f},
      {0.0f, 0.0f, 0.0f} },
    /*  9: Jarek (ja_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -149.63f, 28.93f},
      {57.60f, -80.64f, 28.80f}, {-7.68f, -83.20f, 1.28f}, {2.56f, -74.24f,  0.00f},
      {26.24f,  39.68f, 11.52f}, { 2.56f,-121.60f, 5.12f}, {13.44f,-134.40f,  7.68f},
      {0.0f, 0.0f, 0.0f} },
    /* 10: Tanya (ta_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.24f,  5.12f},
      {41.60f, -89.60f, 19.84f}, { 3.84f, -72.32f, 0.00f}, {0.00f, -65.92f,  0.00f},
      {24.32f,  37.25f, 10.88f}, { 1.28f,-117.12f, 0.00f}, {11.52f,-120.32f,  8.32f},
      {0.0f, 0.0f, 0.0f} },
    /* 11: Fujin (wg_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -149.63f, 21.25f},
      {62.85f, -87.17f, 23.04f}, { 0.51f, -77.57f, 4.48f}, {2.56f, -74.49f, -1.41f},
      {26.62f,  46.08f,  0.64f}, {-1.66f,-114.58f, 5.40f}, {11.90f,-135.68f,  8.96f},
      {0.0f, 0.0f, 0.0f} },
    /* 12: Sub-Zero (sz_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.11f, 22.31f},
      {63.36f, -81.89f, 24.24f}, {-8.19f, -80.38f, 0.00f}, {4.35f, -64.64f,  0.00f},
      {22.97f,  51.43f, -0.96f}, {-7.22f,-119.57f, 5.79f}, {17.92f,-129.66f,  7.04f},
      {0.0f, 0.0f, 0.0f} },
    /* 13: Quan Chi (qc_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -140.16f, 18.81f},
      {62.34f, -73.60f, 25.34f}, {-0.64f, -91.01f,-1.15f}, {1.28f, -78.72f,  3.20f},
      {20.09f,  68.48f,  1.02f}, {-5.38f,-117.38f,-8.96f}, {12.16f,-122.88f,  8.96f},
      {0.0f, 0.0f, 0.0f} },
    /* 14: Sonya (sb_geo.geo; ponytail at (0, -16.12, +24.86)) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -137.76f, 13.44f},
      {43.01f, -92.20f, 23.52f}, { 2.02f, -84.27f, 1.34f}, {0.00f, -66.93f,  0.54f},
      {25.94f,  30.78f, 10.48f}, { 0.00f,-123.64f, 3.36f}, {16.93f,-128.21f, 12.77f},
      {0.0f, -16.12f, 24.86f} },
    /* 15: Goro (go_geo.geo; lower shoulders at (+/-55.93, -73.60, +20.61)) */
    { {0.0f,  0.0f,  2.21f}, {0.0f, -186.06f, 26.76f},
      {68.45f,-119.23f, 33.12f}, {-8.83f, -95.68f, 1.47f}, {2.94f, -85.38f,  0.00f},
      {27.23f,  42.69f,  9.57f}, {-5.15f,-139.84f,10.89f}, {16.93f,-152.35f,  2.21f},
      {0.0f, 0.0f, 0.0f} },
    /* 16: Noob Saibot (nns_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.11f, 22.31f},
      {63.36f, -81.89f, 24.24f}, {-8.19f, -80.38f, 0.00f}, {4.35f, -64.64f,  0.00f},
      {22.97f,  51.43f, -0.96f}, {-7.22f,-119.57f, 5.79f}, {14.72f,-129.66f,  7.04f},
      {0.0f, 0.0f, 0.0f} },
    /* 17: Meat (sc_g_geo.geo) */
    { {0.0f,  0.0f,  0.0f},  {0.0f, -138.09f, 22.04f},
      {63.36f, -81.88f, 24.24f}, {-8.06f, -80.89f, 2.69f}, {4.35f, -64.64f, -0.77f},
      {22.96f,  51.43f, -2.25f}, {-7.22f,-119.52f, 5.79f}, {17.92f,-127.31f,  7.04f},
      {0.0f, 0.0f, 0.0f} },
};

/* Verified per-fighter MK4.EXE (.AP0/.AP1) idle stance and walk clip IDs
 * (extracted directly from MK4.EXE animation dispatch tables 0x004db67c..0x004db7ec). */
typedef struct Omk4FighterAnimIds {
    uint16_t idle;
    uint16_t walk_fwd;
    uint16_t walk_back;
} Omk4FighterAnimIds;

static const Omk4FighterAnimIds k_fighter_anim_ids[OMK4_FIGHTER_COUNT] = {
    { 288u, 265u, 270u }, /*  0: Kai */
    { 291u, 267u, 272u }, /*  1: Raiden */
    { 283u, 267u, 272u }, /*  2: Shinnok */
    { 287u, 266u, 271u }, /*  3: Liu Kang */
    { 289u, 268u, 273u }, /*  4: Reptile (authentic low predatory stance) */
    { 290u, 269u, 274u }, /*  5: Scorpion */
    { 284u, 265u, 270u }, /*  6: Jax */
    { 284u, 267u, 272u }, /*  7: Reiko */
    { 291u, 267u, 272u }, /*  8: Johnny Cage */
    { 284u, 267u, 272u }, /*  9: Jarek */
    { 439u, 267u, 272u }, /* 10: Tanya */
    { 291u, 267u, 272u }, /* 11: Fujin */
    { 292u, 267u, 272u }, /* 12: Sub-Zero */
    { 283u, 267u, 272u }, /* 13: Quan Chi */
    { 439u, 267u, 272u }, /* 14: Sonya */
    { 587u, 590u, 589u }, /* 15: Goro (24-node 4-armed clips) */
    { 284u, 267u, 272u }, /* 16: Noob Saibot */
    { 283u, 267u, 272u }, /* 17: Meat */
};

/* MK4.EXE BuildRotMatrix_OrderC (0x4b2bc0) with Direct BAM angle negation:
 *   M = Rx(-e.x) * Ry(-e.y) * Rz(-e.z)
 * Used for the Pelvis root bone (anim bone b02). */
static void mat4_mk4_rot_c(float out[16], Omk4Vec3 e)
{
    float rx[16], ry[16], rz[16], tmp[16];
    omk4_mat4_rotate_x(rx, -e.x);
    omk4_mat4_rotate_y(ry, -e.y);
    omk4_mat4_rotate_z(rz, -e.z);
    omk4_mat4_mul(tmp, rx, ry);
    omk4_mat4_mul(out, tmp, rz);
}

/* MK4.EXE BuildRotMatrix_OrderB (0x4b2e40) with Direct BAM angle negation:
 *   M = Rz(-e.z) * Ry(-e.y) * Rx(-e.x)
 * Used for all child bones (torso, head, arms, legs, and Goro lower arms). */
static void mat4_mk4_rot_b(float out[16], Omk4Vec3 e)
{
    float rx[16], ry[16], rz[16], tmp[16];
    omk4_mat4_rotate_z(rz, -e.z);
    omk4_mat4_rotate_y(ry, -e.y);
    omk4_mat4_rotate_x(rx, -e.x);
    omk4_mat4_mul(tmp, rz, ry);
    omk4_mat4_mul(out, tmp, rx);
}

/* Gimbal-lock-free rotation matrix blend between adjacent 30fps mocap frames using
 * linear column interpolation + Gram-Schmidt orthonormalization. Prevents 180-degree
 * Euler flip pops when the Pelvis sits near ry = +/-90 deg. */
static void mat4_blend_rot_orthonormal(float out[16],
                                       const float a[16],
                                       const float b[16],
                                       float t)
{
    if (t <= 0.001f) {
        memcpy(out, a, 16u * sizeof(float));
        return;
    }
    if (t >= 0.999f) {
        memcpy(out, b, 16u * sizeof(float));
        return;
    }
    float u = 1.0f - t;
    float c0[3] = {
        a[0] * u + b[0] * t,
        a[1] * u + b[1] * t,
        a[2] * u + b[2] * t
    };
    float c1[3] = {
        a[4] * u + b[4] * t,
        a[5] * u + b[5] * t,
        a[6] * u + b[6] * t
    };
    float len0 = sqrtf(c0[0] * c0[0] + c0[1] * c0[1] + c0[2] * c0[2]);
    if (len0 < 1e-5f) {
        memcpy(out, a, 16u * sizeof(float));
        return;
    }
    c0[0] /= len0; c0[1] /= len0; c0[2] /= len0;

    float d01 = c0[0] * c1[0] + c0[1] * c1[1] + c0[2] * c1[2];
    c1[0] -= c0[0] * d01;
    c1[1] -= c0[1] * d01;
    c1[2] -= c0[2] * d01;
    float len1 = sqrtf(c1[0] * c1[0] + c1[1] * c1[1] + c1[2] * c1[2]);
    if (len1 < 1e-5f) {
        memcpy(out, a, 16u * sizeof(float));
        return;
    }
    c1[0] /= len1; c1[1] /= len1; c1[2] /= len1;

    /* Right-handed third axis c2 = c0 x c1 */
    float c2[3] = {
        c0[1] * c1[2] - c0[2] * c1[1],
        c0[2] * c1[0] - c0[0] * c1[2],
        c0[0] * c1[1] - c0[1] * c1[0]
    };

    omk4_mat4_identity(out);
    out[0] = c0[0]; out[1] = c0[1]; out[2]  = c0[2];
    out[4] = c1[0]; out[5] = c1[1]; out[6]  = c1[2];
    out[8] = c2[0]; out[9] = c2[1]; out[10] = c2[2];
}

static void mat4_transform_pt(const float m[16], const float p[3], float out[3])
{
    out[0] = m[0] * p[0] + m[4] * p[1] + m[8]  * p[2] + m[12];
    out[1] = m[1] * p[0] + m[5] * p[1] + m[9]  * p[2] + m[13];
    out[2] = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14];
}

/* Select the authentic MK4 .AP0/.AP1 animation clip ID and playback policy
 * for a fighter's current combat state and active move. */
static uint16_t select_mk4_anim_clip(int32_t fighter_id,
                                     const Omk4FighterSim *f,
                                     bool *out_loop,
                                     bool *out_sync_duration,
                                     bool *out_hold_end)
{
    int32_t fid = (fighter_id >= 0 && fighter_id < (int32_t)OMK4_FIGHTER_COUNT) ? fighter_id : 0;
    const Omk4FighterAnimIds *ids = &k_fighter_anim_ids[fid];
    bool is_goro = (fid == (int32_t)OMK4_FIGHTER_GORO);

    *out_loop = true;
    *out_sync_duration = false;
    *out_hold_end = false;

    if (!f) {
        return ids->idle;
    }

    switch ((Omk4FighterAction)f->state) {
    case OMK4_FSTATE_IDLE:
    case OMK4_FSTATE_SIDESTEP:
    case OMK4_FSTATE_FROZEN:
        return ids->idle;
    case OMK4_FSTATE_WALK_FWD:
        return ids->walk_fwd;
    case OMK4_FSTATE_WALK_BACK:
        return ids->walk_back;
    case OMK4_FSTATE_RUN:
        return is_goro ? 590u : 295u;
    case OMK4_FSTATE_CROUCH:
        return is_goro ? 602u : 219u;
    case OMK4_FSTATE_BLOCK_HIGH:
        return is_goro ? 587u : 211u;
    case OMK4_FSTATE_BLOCK_LOW:
        return is_goro ? 603u : 221u;
    case OMK4_FSTATE_JUMP:
        *out_loop = false;
        *out_hold_end = true;
        return is_goro ? 591u : 249u;
    case OMK4_FSTATE_ATTACK:
    case OMK4_FSTATE_SPECIAL:
    case OMK4_FSTATE_THROW:
    case OMK4_FSTATE_WEAPON_DRAW:
    case OMK4_FSTATE_PROP_PICKUP:
    case OMK4_FSTATE_FATALITY_ACT:
        *out_loop = false;
        *out_sync_duration = true;
        if (f->state == OMK4_FSTATE_THROW || f->active_move == OMK4_MOVE_THROW) {
            return is_goro ? 596u : 227u;
        }
        if (f->state == OMK4_FSTATE_SPECIAL) {
            return is_goro ? 596u : 238u;
        }
        switch ((Omk4MoveId)f->active_move) {
        case OMK4_MOVE_UPPERCUT:
        case OMK4_MOVE_COMBO_LAUNCHER:
            return is_goro ? 600u : 293u;
        case OMK4_MOVE_HIGH_KICK:
            return is_goro ? 598u : 64u;
        case OMK4_MOVE_LOW_KICK:
        case OMK4_MOVE_CROUCH_KICK:
            return is_goro ? 598u : 61u;
        case OMK4_MOVE_SWEEP:
            return is_goro ? 598u : 62u;
        case OMK4_MOVE_ROUNDHOUSE:
        case OMK4_MOVE_COMBO_FINISHER:
            return is_goro ? 598u : 313u;
        case OMK4_MOVE_JUMP_KICK:
            return is_goro ? 598u : 55u;
        case OMK4_MOVE_JUMP_PUNCH:
            return is_goro ? 593u : 59u;
        case OMK4_MOVE_LOW_PUNCH:
        case OMK4_MOVE_CROUCH_PUNCH:
            return is_goro ? 592u : 242u;
        case OMK4_MOVE_HIGH_PUNCH:
        case OMK4_MOVE_WEAPON_LIGHT:
        case OMK4_MOVE_WEAPON_HEAVY:
        case OMK4_MOVE_PROP_THROW:
        default:
            return is_goro ? 593u : 233u;
        }
    case OMK4_FSTATE_HITSTUN:
    case OMK4_FSTATE_BLOCKSTUN:
    case OMK4_FSTATE_THROWN:
        *out_loop = false;
        *out_sync_duration = true;
        return is_goro ? 605u : 262u;
    case OMK4_FSTATE_LAUNCHED:
        *out_loop = false;
        *out_sync_duration = true;
        return is_goro ? 601u : 186u;
    case OMK4_FSTATE_KNOCKDOWN:
    case OMK4_FSTATE_KO:
        *out_loop = false;
        *out_sync_duration = (f->state == OMK4_FSTATE_KNOCKDOWN);
        *out_hold_end = true;
        return is_goro ? 601u : 183u;
    case OMK4_FSTATE_GETUP:
        *out_loop = false;
        *out_sync_duration = true;
        return is_goro ? 602u : 219u;
    case OMK4_FSTATE_DIZZY:
    case OMK4_FSTATE_FATALITY_VICTIM:
        return is_goro ? 608u : 116u;
    case OMK4_FSTATE_VICTORY:
        *out_loop = false;
        *out_hold_end = true;
        return is_goro ? 609u : 111u;
    default:
        return ids->idle;
    }
}

/* Fallback MK4-space skeletal pose used only if FILESYS.DAT / .AP0+.AP1 are absent
 * (e.g., headless CI unit tests without retail assets). Matches MK4's exact OrderC/OrderB
 * bone conventions with feet flat on the ground and fists raised in guard. */
static void make_fallback_mk4_pose(Omk4AnimPose *out_pose)
{
    static const float d2r = OMK4_PI / 180.0f;
    memset(out_pose, 0, sizeof(*out_pose));
    out_pose->bone_count = 15u;
    /* b02: Pelvis (OrderC: open 3/4 stance facing +Z_mk4 with chest toward +X_mk4) */
    out_pose->bone_euler_rad[2].x = -175.0f * d2r;
    out_pose->bone_euler_rad[2].y =   75.0f * d2r;
    out_pose->bone_euler_rad[2].z =  175.0f * d2r;
    /* b01: Torso open toward camera; b00: Head turned toward opponent */
    out_pose->bone_euler_rad[1].y =  -10.0f * d2r;
    out_pose->bone_euler_rad[0].y =  -55.0f * d2r;
    /* b03/b05: Left arm (+X) guard; b04/b06: Right arm (-X) guard */
    out_pose->bone_euler_rad[3].x =  -25.0f * d2r;
    out_pose->bone_euler_rad[3].z = -150.0f * d2r;
    out_pose->bone_euler_rad[5].x =  -85.0f * d2r;
    out_pose->bone_euler_rad[4].x =  -35.0f * d2r;
    out_pose->bone_euler_rad[4].z =  150.0f * d2r;
    out_pose->bone_euler_rad[6].x =  -95.0f * d2r;
    /* b09..b14: Wide martial-arts stance legs with flat soles */
    out_pose->bone_euler_rad[9].x  =  -20.0f * d2r;
    out_pose->bone_euler_rad[9].z  = -170.0f * d2r;
    out_pose->bone_euler_rad[11].x =   30.0f * d2r;
    out_pose->bone_euler_rad[13].x =  -95.0f * d2r;
    out_pose->bone_euler_rad[10].x =   10.0f * d2r;
    out_pose->bone_euler_rad[10].z =  170.0f * d2r;
    out_pose->bone_euler_rad[12].x =   25.0f * d2r;
    out_pose->bone_euler_rad[14].x =  -95.0f * d2r;
}

static void draw_submesh_batches(Omk4Renderer *r,
                                 const Omk4GpuGeo *fg,
                                 uint16_t target_sub,
                                 const float model[16],
                                 Omk4DrawParams3D *dp,
                                 bool draw_shadow,
                                 const float shadow_light[3])
{
    memcpy(dp->model, model, sizeof(dp->model));
    for (uint32_t i = 0u; i < fg->batch_count; i++) {
        const Omk4GpuBatch *gb = &fg->batches[i];
        if (gb->submesh_idx != target_sub) continue;
        dp->texture = geo_tex_handle(fg, gb->tex_page);
        omk4_renderer_draw_mesh(r, gb->mesh, dp);
        if (draw_shadow) {
            omk4_renderer_draw_shadow_mesh(r, gb->mesh, model, 0.01f, shadow_light, 0.44f);
        }
    }
}

static void render_fighter_3d(Omk4Game *game,
                              int32_t fighter_id,
                              int32_t costume,
                              const Omk4FighterSim *f,
                              const float override_pos[3],
                              float override_yaw,
                              float scale_mult,
                              bool draw_shadow)
{
    Omk4Renderer *r = game->renderer;
    Omk4GpuGeo *fg = ensure_fighter_geo(game, fighter_id, costume);
    const Omk4FighterCombatProfile *prof = omk4_fighter_combat_profile((Omk4FighterId)fighter_id);

    float pos[3];
    float facing_sign = 1.0f;
    float extra_yaw = override_yaw;
    /* MK4.EXE renders .GEO vertices (Q8) at 1/256 world units per unit for
     * fighters and arenas alike (RenderSceneNode shifts 16.16 by 8). */
    float mk_scale = (1.0f / 256.0f) * scale_mult;

    uint32_t tint = OMK4_RGBA(255, 255, 255, 255);
    Omk4BlendMode blend = OMK4_BLEND_OPAQUE;

    if (f) {
        pos[0] = OMK4_FP_TO_F(f->x);
        pos[1] = OMK4_FP_TO_F(f->y);
        pos[2] = OMK4_FP_TO_F(f->z);
        facing_sign = (f->facing >= 0) ? 1.0f : -1.0f;
        extra_yaw = 0.0f;

        if ((f->state == OMK4_FSTATE_HITSTUN || f->state == OMK4_FSTATE_BLOCKSTUN) &&
            (f->state_frame & 2) != 0) {
            tint = OMK4_RGBA(255, 165, 165, 255);
        } else if (f->state == OMK4_FSTATE_FROZEN) {
            tint = OMK4_RGBA(95, 215, 255, 255);
        } else if (f->state == OMK4_FSTATE_FATALITY_VICTIM) {
            tint = OMK4_RGBA(255, 85, 85, 255);
        } else if (f->state == OMK4_FSTATE_VICTORY) {
            /* Turn winning fighter proudly toward the camera. */
            extra_yaw = (f->facing >= 0) ? -0.62f : 0.62f;
        }
        if (f->invisible_frames > 0) {
            tint = OMK4_RGBA(150, 255, 170, 55);
            blend = OMK4_BLEND_ALPHA;
        }
    } else if (override_pos) {
        pos[0] = override_pos[0];
        pos[1] = override_pos[1];
        pos[2] = override_pos[2];
        /* On Character Select, P1 stands on the left facing right-3/4 (+1) and
         * P2 stands on the right facing left-3/4 (-1), both opening toward camera. */
        facing_sign = (pos[0] > 0.0f) ? -1.0f : 1.0f;
    } else {
        pos[0] = pos[1] = pos[2] = 0.0f;
    }

    const float shadow_light[3] = { 0.25f, 1.0f, 0.35f };
    bool do_shadow = draw_shadow && (!f || f->invisible_frames == 0);
    bool have_hand_world = false;
    float hand_r_world[16];
    omk4_mat4_identity(hand_r_world);

    if (fg && fg->loaded && fg->batch_count > 0u) {
        /* Collect unique primary (block_type==1) submeshes with exact 3D bounding boxes. */
        uint16_t prim_ids[32];
        uint32_t prim_tris[32];
        float    prim_minx[32], prim_maxx[32];
        float    prim_miny[32], prim_maxy[32];
        float    prim_minz[32], prim_maxz[32];
        uint32_t prim_cnt = 0u;
        bool has_primary = (fg->primary_submesh_count > 0u);
        for (uint32_t i = 0u; i < fg->batch_count; i++) {
            const Omk4GpuBatch *gb = &fg->batches[i];
            if (has_primary && gb->block_type != 1u) continue;
            uint32_t slot = prim_cnt;
            for (uint32_t k = 0u; k < prim_cnt; k++) {
                if (prim_ids[k] == gb->submesh_idx) { slot = k; break; }
            }
            if (slot == prim_cnt) {
                if (prim_cnt >= 32u) continue;
                prim_ids[prim_cnt]  = gb->submesh_idx;
                prim_tris[prim_cnt] = gb->tri_count;
                prim_minx[prim_cnt] = gb->bbox_min.x;
                prim_maxx[prim_cnt] = gb->bbox_max.x;
                prim_miny[prim_cnt] = gb->bbox_min.y;
                prim_maxy[prim_cnt] = gb->bbox_max.y;
                prim_minz[prim_cnt] = gb->bbox_min.z;
                prim_maxz[prim_cnt] = gb->bbox_max.z;
                prim_cnt++;
            } else {
                prim_tris[slot] += gb->tri_count;
                if (gb->bbox_min.x < prim_minx[slot]) prim_minx[slot] = gb->bbox_min.x;
                if (gb->bbox_max.x > prim_maxx[slot]) prim_maxx[slot] = gb->bbox_max.x;
                if (gb->bbox_min.y < prim_miny[slot]) prim_miny[slot] = gb->bbox_min.y;
                if (gb->bbox_max.y > prim_maxy[slot]) prim_maxy[slot] = gb->bbox_max.y;
                if (gb->bbox_min.z < prim_minz[slot]) prim_minz[slot] = gb->bbox_min.z;
                if (gb->bbox_max.z > prim_maxz[slot]) prim_maxz[slot] = gb->bbox_max.z;
            }
        }

        /* Resolve exact 15 humanoid limbs + optional accessories + Goro lower arms. */
        uint16_t limb_sub[15];
        uint32_t limb_slot[15];
        uint32_t limb_count = 0u;
        int32_t  head_acc_sub = -1;
        int32_t  pelvis_acc_sub = -1;
        int32_t  extra_acc_sub[2] = { -1, -1 };
        int8_t   extra_acc_bone[2] = { -1, -1 };
        float    head_acc_off[3] = { 0.0f, 0.0f, 0.0f };
        bool     has_extra_arms = false;
        uint16_t extra_arm_sub[6] = {0};

        const Omk4FighterRigMap *rig = (fighter_id >= 0 && fighter_id < (int32_t)OMK4_FIGHTER_COUNT)
                                           ? &k_fighter_rigs[fighter_id]
                                           : NULL;
        const Omk4FighterJoints *jnt = (fighter_id >= 0 && fighter_id < (int32_t)OMK4_FIGHTER_COUNT)
                                           ? &k_fighter_joints[fighter_id]
                                           : NULL;
        bool rig_fits = (rig != NULL && prim_cnt >= 15u);
        if (rig_fits) {
            for (uint32_t k = 0u; k < 15u; k++) {
                if (rig->limb[k] < 0 || (uint32_t)rig->limb[k] >= prim_cnt) {
                    rig_fits = false;
                    break;
                }
            }
        }

        if (rig_fits) {
            for (uint32_t k = 0u; k < 15u; k++) {
                uint32_t ps = (uint32_t)rig->limb[k];
                limb_slot[k] = ps;
                limb_sub[k]  = prim_ids[ps];
            }
            limb_count = 15u;
            if (rig->head_acc >= 0 && (uint32_t)rig->head_acc < prim_cnt) {
                head_acc_sub = (int32_t)prim_ids[rig->head_acc];
                if (jnt) {
                    head_acc_off[0] = jnt->head_acc_off[0];
                    head_acc_off[1] = jnt->head_acc_off[1];
                    head_acc_off[2] = jnt->head_acc_off[2];
                }
            }
            if (rig->pelvis_acc >= 0 && (uint32_t)rig->pelvis_acc < prim_cnt) {
                pelvis_acc_sub = (int32_t)prim_ids[rig->pelvis_acc];
            }
            for (int ea = 0; ea < 2; ea++) {
                if (rig->extra_acc_sub[ea] >= 0 &&
                    (uint32_t)rig->extra_acc_sub[ea] < prim_cnt &&
                    rig->extra_acc_bone[ea] >= 0 &&
                    rig->extra_acc_bone[ea] < 15) {
                    extra_acc_sub[ea]  = (int32_t)prim_ids[rig->extra_acc_sub[ea]];
                    extra_acc_bone[ea] = rig->extra_acc_bone[ea];
                }
            }
            if (rig->has_extra_arms) {
                bool extra_ok = true;
                for (uint32_t k = 0u; k < 6u; k++) {
                    if (rig->extra_arm[k] < 0 || (uint32_t)rig->extra_arm[k] >= prim_cnt) {
                        extra_ok = false;
                        break;
                    }
                    extra_arm_sub[k] = prim_ids[rig->extra_arm[k]];
                }
                has_extra_arms = extra_ok;
            }
        } else {
            uint32_t cursor = 0u;
            while (cursor < prim_cnt && limb_count < 3u) {
                limb_slot[limb_count] = cursor;
                limb_sub[limb_count++] = prim_ids[cursor++];
            }
            if (cursor < prim_cnt && prim_miny[cursor] > -65.0f) {
                if (prim_tris[cursor] >= 10u) {
                    head_acc_sub = (int32_t)prim_ids[cursor];
                    if ((prim_maxx[cursor] - prim_minx[cursor]) > 80.0f) {
                        head_acc_off[1] = -32.0f;
                        head_acc_off[2] = -2.56f;
                    }
                }
                cursor++;
            }
            while (cursor < prim_cnt && limb_count < 15u) {
                if (prim_tris[cursor] >= 16u && prim_miny[cursor] < -15.0f) {
                    limb_slot[limb_count] = cursor;
                    limb_sub[limb_count++] = prim_ids[cursor];
                }
                cursor++;
            }
        }

        /* Decode authentic MK4 .AP0/.AP1 motion-capture clip (two adjacent frames blended
         * smoothly via orthonormal matrix interpolation to run at 60 Hz without gimbal pops). */
        Omk4AnimPose pose0, pose1;
        float blend_t = 0.0f;
        bool has_anim = false;
        if (game->has_anim_pack && game->anim_pack.clip_count > 0u) {
            bool loop_clip = true;
            bool sync_dur = false;
            bool hold_end = false;
            uint16_t clip_id = select_mk4_anim_clip(fighter_id, f, &loop_clip, &sync_dur, &hold_end);
            const Omk4AnimClipInfo *ci = omk4_anim_clip_info(&game->anim_pack, clip_id);
            if (!ci || ci->frame_count == 0u) {
                clip_id = k_fighter_anim_ids[0].idle;
                ci = omk4_anim_clip_info(&game->anim_pack, clip_id);
            }
            if (ci && ci->frame_count > 0u) {
                uint32_t fcnt = ci->frame_count;
                float fpos = 0.0f;
                if (!f) {
                    /* Character Select idle breathing (~30fps mocap); offset P2 phase slightly */
                    uint32_t phase_off = (facing_sign < 0.0f) ? 14u : 0u;
                    fpos = (float)(game->sim.frame + phase_off) * 0.45f;
                } else if (f->state == OMK4_FSTATE_FROZEN) {
                    fpos = 0.0f;
                } else if (sync_dur && f->state_duration > 0) {
                    float u = (float)f->state_frame / (float)f->state_duration;
                    if (u < 0.0f) u = 0.0f;
                    if (u > 1.0f) u = 1.0f;
                    fpos = u * (float)(fcnt > 1u ? (fcnt - 1u) : 0u);
                } else {
                    float rate = (f->state == OMK4_FSTATE_RUN) ? 0.65f : 0.48f;
                    int32_t tick = loop_clip ? f->anim_frame : f->state_frame;
                    if (tick < 0) tick = 0;
                    fpos = (float)tick * rate;
                }

                uint32_t fr0 = 0u;
                uint32_t fr1 = 0u;
                if (fcnt > 1u) {
                    if (loop_clip) {
                        float wrapped = fmodf(fpos, (float)fcnt);
                        if (wrapped < 0.0f) wrapped += (float)fcnt;
                        fr0 = (uint32_t)floorf(wrapped) % fcnt;
                        fr1 = (fr0 + 1u) % fcnt;
                        blend_t = wrapped - floorf(wrapped);
                    } else if (hold_end) {
                        float max_f = (float)(fcnt - 1u);
                        if (fpos >= max_f) {
                            fr0 = fr1 = fcnt - 1u;
                            blend_t = 0.0f;
                        } else {
                            fr0 = (uint32_t)floorf(fpos);
                            fr1 = (fr0 + 1u < fcnt) ? (fr0 + 1u) : fr0;
                            blend_t = fpos - floorf(fpos);
                        }
                    } else {
                        float max_f = (float)(fcnt - 1u);
                        if (fpos > max_f) fpos = max_f;
                        fr0 = (uint32_t)floorf(fpos);
                        fr1 = (fr0 + 1u < fcnt) ? (fr0 + 1u) : fr0;
                        blend_t = fpos - floorf(fpos);
                    }
                }

                if (omk4_anim_decode_frame(&game->anim_pack, clip_id, fr0, &pose0) == OMK4_OK) {
                    if (fr1 == fr0 ||
                        omk4_anim_decode_frame(&game->anim_pack, clip_id, fr1, &pose1) != OMK4_OK) {
                        pose1 = pose0;
                        blend_t = 0.0f;
                    }
                    has_anim = true;
                }
            }
        }
        if (!has_anim) {
            make_fallback_mk4_pose(&pose0);
            pose1 = pose0;
            blend_t = 0.0f;
        }

        /* MK4 skeleton hierarchy & EXACT MK4.EXE animation bone mapping (bid = anim_bone + 2):
         *   Limb 0(Pelvis) <- b02 (bid 0x004, OrderC, root)
         *   Limb 1(Torso)  <- b01 (bid 0x003, OrderB, parent Pelvis)
         *   Limb 2(Head)   <- b00 (bid 0x002, OrderB, parent Torso)
         *   Limb 3..5(L_Arm, +X) <- b03, b05, b07 (bid 0x005/7/9, OrderB)
         *   Limb 6..8(R_Arm, -X) <- b04, b06, b08 (bid 0x006/8/a, OrderB)
         *   Limb 9..11(L_Leg, +X) <- b09, b11, b13 (bid 0x00b/d/f, OrderB)
         *   Limb 12..14(R_Leg, -X) <- b10, b12, b14 (bid 0x00c/e/10, OrderB) */
        static const int8_t k_parent[15] = {
            -1,  0,  1,   1,  3,  4,   1,  6,  7,   0,  9, 10,   0, 12, 13
        };
        static const uint8_t k_anim_bone[15] = {
             2u, 1u, 0u,  3u, 5u, 7u,  4u, 6u, 8u,  9u,11u,13u, 10u,12u,14u
        };

        /* Use exact MK4.EXE per-fighter 3D joint offsets (fallback to .GEO sockets if unknown). */
        const Omk4FighterJoints *use_jnt = jnt ? jnt : &k_fighter_joints[5];
        float joff[15][3] = {
            {  0.0f,               0.0f,               0.0f              }, /* 0: Pelvis root */
            {  use_jnt->torso[0],  use_jnt->torso[1],  use_jnt->torso[2] }, /* 1: Torso */
            {  use_jnt->head[0],   use_jnt->head[1],   use_jnt->head[2]  }, /* 2: Head */
            {  use_jnt->sh_l[0],   use_jnt->sh_l[1],   use_jnt->sh_l[2]  }, /* 3: L_UpperArm (+X) */
            {  use_jnt->el_l[0],   use_jnt->el_l[1],   use_jnt->el_l[2]  }, /* 4: L_Forearm */
            {  use_jnt->wr_l[0],   use_jnt->wr_l[1],   use_jnt->wr_l[2]  }, /* 5: L_Hand */
            { -use_jnt->sh_l[0],   use_jnt->sh_l[1],   use_jnt->sh_l[2]  }, /* 6: R_UpperArm (-X) */
            { -use_jnt->el_l[0],   use_jnt->el_l[1],   use_jnt->el_l[2]  }, /* 7: R_Forearm */
            { -use_jnt->wr_l[0],   use_jnt->wr_l[1],   use_jnt->wr_l[2]  }, /* 8: R_Hand */
            {  use_jnt->hip_l[0],  use_jnt->hip_l[1],  use_jnt->hip_l[2] }, /* 9: L_Thigh (+X) */
            {  use_jnt->kn_l[0],   use_jnt->kn_l[1],   use_jnt->kn_l[2]  }, /* 10: L_Shin */
            {  use_jnt->an_l[0],   use_jnt->an_l[1],   use_jnt->an_l[2]  }, /* 11: L_Foot */
            { -use_jnt->hip_l[0],  use_jnt->hip_l[1],  use_jnt->hip_l[2] }, /* 12: R_Thigh (-X) */
            { -use_jnt->kn_l[0],   use_jnt->kn_l[1],   use_jnt->kn_l[2]  }, /* 13: R_Shin */
            { -use_jnt->an_l[0],   use_jnt->an_l[1],   use_jnt->an_l[2]  }  /* 14: R_Foot */
        };

        /* 1. Compute full MK4 forward kinematics in native MK4 coordinates. */
        float bone_mk4[15][16];
        for (int bi = 0; bi < 15; bi++) {
            uint32_t ab = (uint32_t)k_anim_bone[bi];
            Omk4Vec3 e0 = (ab < pose0.bone_count) ? pose0.bone_euler_rad[ab] : (Omk4Vec3){0.0f, 0.0f, 0.0f};
            Omk4Vec3 e1 = (ab < pose1.bone_count) ? pose1.bone_euler_rad[ab] : e0;
            float r0[16], r1[16], r_blend[16], t_loc[16], m_loc[16];
            if (bi == 0) {
                mat4_mk4_rot_c(r0, e0);
                mat4_mk4_rot_c(r1, e1);
            } else {
                mat4_mk4_rot_b(r0, e0);
                mat4_mk4_rot_b(r1, e1);
            }
            mat4_blend_rot_orthonormal(r_blend, r0, r1, blend_t);
            omk4_mat4_translate(t_loc, joff[bi][0], joff[bi][1], joff[bi][2]);
            omk4_mat4_mul(m_loc, t_loc, r_blend);
            if (k_parent[bi] < 0) {
                memcpy(bone_mk4[bi], m_loc, sizeof(bone_mk4[bi]));
            } else {
                omk4_mat4_mul(bone_mk4[bi], bone_mk4[k_parent[bi]], m_loc);
            }
        }

        /* 2. Build MK4-mocap -> OpenGL world orientation basis (det=+1 for P1, horizontal
         *    mirror on X for P2 so both fighters open their fighting stance toward camera):
         *      X_gl = facing_sign * Z_mk4  (Fight Forward -> +/-X toward opponent)
         *      Y_gl = -Y_mk4               (MK4 -Y up -> OpenGL +Y up)
         *      Z_gl = +X_mk4               (Open chest/guard -> +Z toward camera) */
        float m_basis[16];
        omk4_mat4_identity(m_basis);
        m_basis[0] = 0.0f;        m_basis[1] =  0.0f; m_basis[2]  = 1.0f;
        m_basis[4] = 0.0f;        m_basis[5] = -1.0f; m_basis[6]  = 0.0f;
        m_basis[8] = facing_sign; m_basis[9] =  0.0f; m_basis[10] = 0.0f;

        float m_scale[16], m_yaw[16], m_orient[16], m_orient_s[16];
        omk4_mat4_scale(m_scale, mk_scale, mk_scale, mk_scale);
        omk4_mat4_rotate_y(m_yaw, extra_yaw);
        omk4_mat4_mul(m_orient, m_yaw, m_basis);
        omk4_mat4_mul(m_orient_s, m_orient, m_scale);

        /* 3. Exact sole-to-floor grounding: transform the lowest vertex bounds of both feet
         *    (or the entire body for knockdown/KO/launched) into OpenGL Y so every fighter's
         *    planted foot sits flush on Y = pos[1] with zero floating or floor clipping. */
        bool ground_full_body = (f != NULL && (f->state == OMK4_FSTATE_KNOCKDOWN ||
                                               f->state == OMK4_FSTATE_KO ||
                                               f->state == OMK4_FSTATE_LAUNCHED));
        float min_gl_y = 1e9f;
        for (uint32_t bi = 0u; bi < limb_count; bi++) {
            if (!ground_full_body && bi != 11u && bi != 14u) continue;
            uint32_t ps = limb_slot[bi];
            float m_test[16];
            omk4_mat4_mul(m_test, m_orient_s, bone_mk4[bi]);
            float xs[2] = { prim_minx[ps], prim_maxx[ps] };
            float ys[2] = { prim_miny[ps], prim_maxy[ps] };
            float zs[2] = { prim_minz[ps], prim_maxz[ps] };
            for (int ix = 0; ix < 2; ix++) {
                for (int iy = 0; iy < 2; iy++) {
                    for (int iz = 0; iz < 2; iz++) {
                        float corner[3] = { xs[ix], ys[iy], zs[iz] };
                        float out_p[3];
                        mat4_transform_pt(m_test, corner, out_p);
                        if (out_p[1] < min_gl_y) min_gl_y = out_p[1];
                    }
                }
            }
        }
        if (min_gl_y > 1e8f) {
            min_gl_y = -0.95f * scale_mult;
        }
        float pelvis_gl_y = pos[1] - min_gl_y;

        float m_trans[16], m_root[16];
        omk4_mat4_translate(m_trans, pos[0], pelvis_gl_y, pos[2]);
        omk4_mat4_mul(m_root, m_trans, m_orient_s);

        float bone_world[15][16];
        for (uint32_t bi = 0u; bi < 15u; bi++) {
            omk4_mat4_mul(bone_world[bi], m_root, bone_mk4[bi]);
        }
        memcpy(hand_r_world, bone_world[8], sizeof(hand_r_world));
        have_hand_world = true;

        Omk4DrawParams3D dp = omk4_draw_params_default();
        dp.tint_rgba = tint;
        dp.blend = blend;
        dp.lit = true;
        dp.double_sided = true;
        dp.alpha_cutoff = 0.1f;
        dp.specular_power = 36.0f;
        dp.specular_scale = 0.14f;
        dp.rim_strength = 0.14f;

        for (uint32_t bi = 0u; bi < limb_count; bi++) {
            draw_submesh_batches(r, fg, limb_sub[bi], bone_world[bi], &dp, do_shadow, shadow_light);
        }

        /* Goro's iconic lower pair of arms driven by exact MK4.EXE lower-shoulder sockets
         * and real 24-node .AP0/.AP1 bones b15..b20! */
        if (has_extra_arms && limb_count >= 9u) {
            const float l_sh_x = 55.93f;
            const float l_sh_y = -73.60f;
            const float l_sh_z = 20.61f;
            for (int side = 0; side < 2; side++) {
                float sign = (side == 0) ? 1.0f : -1.0f;
                uint32_t eb0 = (side == 0) ? 15u : 18u;
                uint32_t fb_u = (side == 0) ? 3u : 4u;
                uint32_t fb_f = (side == 0) ? 5u : 6u;
                uint32_t fb_h = (side == 0) ? 7u : 8u;
                bool has_lower_bones = (pose0.bone_count >= 21u && pose1.bone_count >= 21u);

                Omk4Vec3 eu0 = has_lower_bones ? pose0.bone_euler_rad[eb0 + 0u] : pose0.bone_euler_rad[fb_u];
                Omk4Vec3 eu1 = has_lower_bones ? pose1.bone_euler_rad[eb0 + 0u] : pose1.bone_euler_rad[fb_u];
                Omk4Vec3 ef0 = has_lower_bones ? pose0.bone_euler_rad[eb0 + 1u] : pose0.bone_euler_rad[fb_f];
                Omk4Vec3 ef1 = has_lower_bones ? pose1.bone_euler_rad[eb0 + 1u] : pose1.bone_euler_rad[fb_f];
                Omk4Vec3 eh0 = has_lower_bones ? pose0.bone_euler_rad[eb0 + 2u] : pose0.bone_euler_rad[fb_h];
                Omk4Vec3 eh1 = has_lower_bones ? pose1.bone_euler_rad[eb0 + 2u] : pose1.bone_euler_rad[fb_h];

                float ra[16], rb[16], r_bl[16], t_l[16], m_l[16];
                float u_mk4[16], f_mk4[16], h_mk4[16], m_w[16];

                mat4_mk4_rot_b(ra, eu0); mat4_mk4_rot_b(rb, eu1);
                mat4_blend_rot_orthonormal(r_bl, ra, rb, blend_t);
                omk4_mat4_translate(t_l, sign * l_sh_x, l_sh_y, l_sh_z);
                omk4_mat4_mul(m_l, t_l, r_bl);
                omk4_mat4_mul(u_mk4, bone_mk4[1], m_l);

                mat4_mk4_rot_b(ra, ef0); mat4_mk4_rot_b(rb, ef1);
                mat4_blend_rot_orthonormal(r_bl, ra, rb, blend_t);
                omk4_mat4_translate(t_l, sign * use_jnt->el_l[0], use_jnt->el_l[1], use_jnt->el_l[2]);
                omk4_mat4_mul(m_l, t_l, r_bl);
                omk4_mat4_mul(f_mk4, u_mk4, m_l);

                mat4_mk4_rot_b(ra, eh0); mat4_mk4_rot_b(rb, eh1);
                mat4_blend_rot_orthonormal(r_bl, ra, rb, blend_t);
                omk4_mat4_translate(t_l, sign * use_jnt->wr_l[0], use_jnt->wr_l[1], use_jnt->wr_l[2]);
                omk4_mat4_mul(m_l, t_l, r_bl);
                omk4_mat4_mul(h_mk4, f_mk4, m_l);

                omk4_mat4_mul(m_w, m_root, u_mk4);
                draw_submesh_batches(r, fg, extra_arm_sub[side * 3 + 0], m_w, &dp, do_shadow, shadow_light);
                omk4_mat4_mul(m_w, m_root, f_mk4);
                draw_submesh_batches(r, fg, extra_arm_sub[side * 3 + 1], m_w, &dp, do_shadow, shadow_light);
                omk4_mat4_mul(m_w, m_root, h_mk4);
                draw_submesh_batches(r, fg, extra_arm_sub[side * 3 + 2], m_w, &dp, do_shadow, shadow_light);
            }
        }

        /* Attach head accessory (Raiden's straw hat, Liu Kang's hair, Tanya/Sonya/Fujin/Goro ponytail) */
        if (head_acc_sub >= 0 && limb_count >= 3u) {
            float acc_mat[16];
            if (head_acc_off[0] != 0.0f || head_acc_off[1] != 0.0f || head_acc_off[2] != 0.0f) {
                float lift[16];
                omk4_mat4_translate(lift, head_acc_off[0], head_acc_off[1], head_acc_off[2]);
                omk4_mat4_mul(acc_mat, bone_world[2], lift);
            } else {
                memcpy(acc_mat, bone_world[2], sizeof(acc_mat));
            }
            draw_submesh_batches(r, fg, (uint16_t)head_acc_sub, acc_mat, &dp, false, shadow_light);
        }

        /* Attach front loincloth/tabard/sash directly to Pelvis root (0,0,0) */
        if (pelvis_acc_sub >= 0 && limb_count >= 1u) {
            draw_submesh_batches(r, fg, (uint16_t)pelvis_acc_sub, bone_world[0], &dp, false, shadow_light);
        }

        /* Attach bilateral limb accessories (Sub-Zero blue knee pads bisecting the Thigh/Shin
         * bend just like MK4.EXE 0xffc/0xffd helper bones; Reiko spiked hand guards on L/R Hand). */
        for (int ea = 0; ea < 2; ea++) {
            if (extra_acc_sub[ea] >= 0 && extra_acc_bone[ea] >= 0 && (uint32_t)extra_acc_bone[ea] < limb_count) {
                int8_t bidx = extra_acc_bone[ea];
                if ((bidx == 10 || bidx == 13) && k_parent[bidx] >= 0) {
                    /* Knee-pad bisector: sit at Shin origin with 50% orthonormal blend between
                     * Thigh and Shin rotations so knee pads hug the kneecap during deep bends. */
                    float r_bis[16], acc_mk4[16], acc_world[16];
                    mat4_blend_rot_orthonormal(r_bis, bone_mk4[k_parent[bidx]], bone_mk4[bidx], 0.5f);
                    memcpy(acc_mk4, r_bis, sizeof(acc_mk4));
                    acc_mk4[12] = bone_mk4[bidx][12];
                    acc_mk4[13] = bone_mk4[bidx][13];
                    acc_mk4[14] = bone_mk4[bidx][14];
                    omk4_mat4_mul(acc_world, m_root, acc_mk4);
                    draw_submesh_batches(r, fg, (uint16_t)extra_acc_sub[ea],
                                         acc_world, &dp, false, shadow_light);
                } else {
                    draw_submesh_batches(r, fg, (uint16_t)extra_acc_sub[ea],
                                         bone_world[bidx], &dp, false, shadow_light);
                }
            }
        }

        /* Signature MK4 fighter ambient & trail VFX (Sub-Zero icy frost vapor mist,
         * Raiden crackling blue lightning arcs, Reptile acid vapor, Scorpion hellfire glow). */
        if (limb_count >= 9u && (!f || f->invisible_frames == 0)) {
            const float lh_pos[3] = { bone_world[5][12], bone_world[5][13], bone_world[5][14] };
            const float rh_pos[3] = { bone_world[8][12], bone_world[8][13], bone_world[8][14] };
            const float lf_pos[3] = { bone_world[4][12], bone_world[4][13], bone_world[4][14] };
            const float rf_pos[3] = { bone_world[7][12], bone_world[7][13], bone_world[7][14] };
            const float wa_pos[3] = { bone_world[0][12], bone_world[0][13], bone_world[0][14] };

            /* Update renderer-side motion trail ring buffer for active fight slots */
            int trail_slot = -1;
            if (f == &game->sim.fighters[0]) trail_slot = 0;
            else if (f == &game->sim.fighters[1]) trail_slot = 1;
            if (trail_slot >= 0) {
                Omk4VfxTrail *tr = &game->vfx_trails[trail_slot];
                if (tr->last_fighter_id != fighter_id || game->sim.frame < tr->last_frame ||
                    (game->sim.frame - tr->last_frame) > 8u) {
                    tr->count = 0u;
                    tr->head = 0u;
                    tr->last_fighter_id = fighter_id;
                }
                if (tr->count == 0u || game->sim.frame != tr->last_frame) {
                    uint32_t idx = tr->head % 12u;
                    memcpy(tr->l_hand[idx], lh_pos, sizeof(lh_pos));
                    memcpy(tr->r_hand[idx], rh_pos, sizeof(rh_pos));
                    memcpy(tr->waist[idx],  wa_pos, sizeof(wa_pos));
                    tr->head = (idx + 1u) % 12u;
                    if (tr->count < 12u) tr->count++;
                    tr->last_frame = game->sim.frame;
                }
            }

            if (fighter_id == (int32_t)OMK4_FIGHTER_SUB_ZERO) {
                /* Authentic MK4 Sub-Zero billowing frost mist & vapor trail around hands,
                 * forearms, waist, and upper thighs using shared_g.geo#2's 21 blue mist frames! */
                static const uint16_t k_frost_xy[21][2] = {
                    {105,131},{129,131},{153,131},{177,131},{201,131},{225,131},
                    {  1,157},{ 25,157},{ 49,157},{ 73,157},{ 97,157},{121,157},
                    {145,157},{169,157},{193,157},{217,157},
                    {  1,183},{ 25,183},{ 49,183},{ 73,183},{ 97,183}
                };
                Omk4TextureHandle mist_tex = (game->shared_geo.loaded && game->shared_geo.tex_count >= 3u)
                                                 ? game->shared_geo.textures[2]
                                                 : 0u;
                float t_now = (float)game->sim.frame * 0.026f;

                /* 1. Continuous translucent icy frost plumes around forearms, hands, and outer flanks
                 *    (matches retail MK4's wispy cyan mist without blowing out his belt/tabard) */
                for (int k = 0; k < 10; k++) {
                    float phase = fmodf(t_now + (float)k * 0.1f, 1.0f);
                    float env = sinf(phase * OMK4_PI);
                    const float *anc;
                    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
                    switch (k % 5) {
                    case 0: anc = lh_pos; ox =  0.04f; oy = -0.03f; oz =  0.06f; break;
                    case 1: anc = rh_pos; ox = -0.05f; oy = -0.02f; oz =  0.06f; break;
                    case 2: anc = wa_pos; ox =  0.28f * facing_sign; oy = -0.06f; oz =  0.02f; break;
                    case 3: anc = wa_pos; ox = -0.28f * facing_sign; oy = -0.08f; oz =  0.02f; break;
                    default: anc = (k & 1) ? lf_pos : rf_pos; ox = ((k & 1) ? 0.08f : -0.08f); oy = -0.06f; oz = 0.04f; break;
                    }
                    float drift_x = sinf((float)k * 2.13f + phase * 3.1f) * 0.14f;
                    float drift_y = -0.18f * phase + cosf((float)k * 1.47f) * 0.05f;
                    float ppos[3] = {
                        anc[0] + ox + drift_x,
                        anc[1] + oy + drift_y,
                        anc[2] + oz + sinf((float)k * 1.7f) * 0.04f
                    };
                    float sz = (0.30f + 0.30f * phase) * scale_mult;
                    float rot = sinf((float)k * 1.3f + phase * 1.8f) * 0.35f;

                    /* Subtle cool cyan vapor haze */
                    if (game->vfx_glow_tex) {
                        uint8_t ga = (uint8_t)(env * 38.0f);
                        omk4_renderer_draw_billboard(r, ppos, sz * 1.15f, sz * 1.25f, rot,
                                                     game->vfx_glow_tex,
                                                     OMK4_RGBA(80, 185, 240, ga),
                                                     OMK4_BLEND_ALPHA);
                    }
                    /* Authentic billowing MK4 blue mist cloud sprite from shared_g.geo#2 */
                    if (mist_tex) {
                        uint32_t fi = (uint32_t)(phase * 20.99f) % 21u;
                        Omk4Rect uv = {
                            ((float)k_frost_xy[fi][0] + 0.5f) / 256.0f,
                            ((float)k_frost_xy[fi][1] + 0.5f) / 256.0f,
                            21.0f / 256.0f,
                            23.0f / 256.0f
                        };
                        uint8_t ma = (uint8_t)(env * 96.0f);
                        omk4_renderer_draw_billboard_uv(r, ppos, sz, sz * 1.15f, rot,
                                                        mist_tex, &uv,
                                                        OMK4_RGBA(120, 212, 255, ma),
                                                        OMK4_BLEND_ADDITIVE);
                    }
                }

                /* 2. Motion-lagging frost vapor trail behind moving hands & torso */
                if (trail_slot >= 0 && game->vfx_trails[trail_slot].count >= 3u) {
                    const Omk4VfxTrail *tr = &game->vfx_trails[trail_slot];
                    for (uint32_t age = 2u; age < tr->count && age < 10u; age += 2u) {
                        uint32_t idx = (tr->head + 12u - 1u - age) % 12u;
                        float fade = 1.0f - (float)age / 10.0f;
                        float dx = tr->waist[idx][0] - wa_pos[0];
                        float dy = tr->waist[idx][1] - wa_pos[1];
                        float moving = sqrtf(dx * dx + dy * dy);
                        if (moving > 0.03f && game->vfx_glow_tex) {
                            float tpos[3] = {
                                tr->l_hand[idx][0], tr->l_hand[idx][1] - 0.04f * (float)age,
                                tr->l_hand[idx][2] + 0.10f
                            };
                            uint8_t ta = (uint8_t)(fade * 105.0f);
                            omk4_renderer_draw_billboard(r, tpos, 0.42f * scale_mult, 0.48f * scale_mult,
                                                         (float)age * 0.4f, game->vfx_glow_tex,
                                                         OMK4_RGBA(115, 220, 255, ta),
                                                         OMK4_BLEND_ADDITIVE);
                        }
                    }
                }
            } else if (fighter_id == (int32_t)OMK4_FIGHTER_RAIDEN) {
                /* Raiden's intermittent electric blue lightning crackle around hands/forearms */
                uint32_t pulse = (game->sim.frame + (facing_sign < 0.0f ? 29u : 0u)) % 46u;
                if (pulse < 14u && game->shared_geo.loaded && game->shared_geo.tex_count >= 1u) {
                    static const uint16_t k_bolt_x[3] = { 1u, 26u, 51u };
                    uint32_t bi_f = (game->sim.frame / 2u) % 3u;
                    Omk4Rect uv = {
                        ((float)k_bolt_x[bi_f] + 0.5f) / 256.0f,
                        69.5f / 256.0f,
                        22.0f / 256.0f,
                        50.0f / 256.0f
                    };
                    float env = sinf(((float)pulse / 14.0f) * OMK4_PI);
                    const float *hand = ((game->sim.frame / 7u) & 1u) ? lh_pos : rh_pos;
                    float bpos[3] = { hand[0], hand[1] + 0.06f, hand[2] + 0.14f };
                    omk4_renderer_draw_billboard_uv(r, bpos, 0.28f * scale_mult, 0.52f * scale_mult,
                                                    ((float)pulse - 7.0f) * 0.18f,
                                                    game->shared_geo.textures[0], &uv,
                                                    OMK4_RGBA(140, 215, 255, (uint8_t)(env * 220.0f)),
                                                    OMK4_BLEND_ADDITIVE);
                }
            } else if (fighter_id == (int32_t)OMK4_FIGHTER_REPTILE &&
                       game->shared_geo.loaded && game->shared_geo.tex_count >= 3u) {
                /* Reptile's subtle toxic acid vapor mist off his hands (shared_g.geo#2 green row) */
                float t_now = (float)game->sim.frame * 0.022f;
                for (int k = 0; k < 4; k++) {
                    float phase = fmodf(t_now + (float)k * 0.25f, 1.0f);
                    float env = sinf(phase * OMK4_PI);
                    const float *hand = (k & 1) ? lh_pos : rh_pos;
                    float gpos[3] = { hand[0], hand[1] - 0.10f * phase, hand[2] + 0.12f };
                    uint32_t fi = (uint32_t)(phase * 9.99f) % 10u;
                    Omk4Rect uv = {
                        ((float)(1u + fi * 24u) + 0.5f) / 256.0f,
                        209.5f / 256.0f,
                        21.0f / 256.0f,
                        23.0f / 256.0f
                    };
                    omk4_renderer_draw_billboard_uv(r, gpos, 0.26f * scale_mult, 0.30f * scale_mult,
                                                    phase * 0.6f, game->shared_geo.textures[2], &uv,
                                                    OMK4_RGBA(115, 240, 95, (uint8_t)(env * 135.0f)),
                                                    OMK4_BLEND_ADDITIVE);
                }
            }
        }
    } else if (game->box_mesh) {
        /* Fallback stylized 3D fighter silhouette (only if FILESYS.DAT absent in unit tests) */
        Omk4DrawParams3D dp = omk4_draw_params_default();
        float h = 1.90f * scale_mult;
        float tr[3] = { pos[0], pos[1] + h * 0.5f, pos[2] };
        float rot[3] = { 0.0f, extra_yaw, 0.0f };
        float sc[3] = { 0.55f, h, 0.42f };
        omk4_mat4_trs(dp.model, tr, rot, sc);
        dp.tint_rgba = prof->accent_rgba;
        dp.lit = true;
        omk4_renderer_draw_mesh(r, game->box_mesh, &dp);
        if (do_shadow) {
            omk4_renderer_draw_shadow_mesh(r, game->box_mesh, dp.model, 0.01f, shadow_light, 0.45f);
        }
    }

    /* Render fighter's drawn signature weapon anchored directly in the right hand bone! */
    if (f && f->weapon_drawn) {
        Omk4DrawParams3D wp = omk4_draw_params_default();
        if (game->share2_geo.loaded && game->share2_geo.batch_count > 0u) {
            if (have_hand_world) {
                float w_off[16], w_rot[16], w_loc[16];
                omk4_mat4_translate(w_off, 0.0f, -18.0f, -6.0f);
                omk4_mat4_rotate_x(w_rot, -1.35f);
                omk4_mat4_mul(w_loc, w_off, w_rot);
                omk4_mat4_mul(wp.model, hand_r_world, w_loc);
            } else {
                float wpos[3] = { pos[0] + facing_sign * 0.50f, pos[1] + 1.08f * scale_mult, pos[2] + 0.14f };
                float wrot[3] = { 0.0f, extra_yaw, -facing_sign * 0.5f };
                float wsc[3] = { 0.0034f, 0.0034f, 0.0034f };
                omk4_mat4_trs(wp.model, wpos, wrot, wsc);
            }
            wp.tint_rgba = prof->weapon_color_rgba;
            wp.lit = true;
            wp.double_sided = true;
            for (uint32_t i = 0u; i < game->share2_geo.batch_count; i++) {
                if (game->share2_geo.batches[i].submesh_idx != 2u) continue;
                wp.texture = geo_tex_handle(&game->share2_geo, game->share2_geo.batches[i].tex_page);
                omk4_renderer_draw_mesh(r, game->share2_geo.batches[i].mesh, &wp);
            }
        } else if (game->box_mesh) {
            float wpos[3] = { pos[0] + facing_sign * 0.50f, pos[1] + 1.08f * scale_mult, pos[2] + 0.14f };
            float wrot[3] = { 0.0f, extra_yaw, -facing_sign * 0.5f };
            float wsc[3] = { 0.09f, 1.05f, 0.08f };
            omk4_mat4_trs(wp.model, wpos, wrot, wsc);
            wp.tint_rgba = prof->weapon_color_rgba;
            wp.lit = true;
            omk4_renderer_draw_mesh(r, game->box_mesh, &wp);
        }
    }
}







static void render_fight_scene_3d(Omk4Game *game)
{
    const Omk4SimState *sim = &game->sim;
    Omk4Renderer *r = game->renderer;
    float darken = OMK4_FP_TO_F(sim->sky_darken_fp);

    /* Camera with deterministic impact shake */
    Omk4Camera3D cam = omk4_camera_default();
    float sx = 0.0f, sy = 0.0f;
    if (sim->cam_shake_frames > 0) {
        float m = OMK4_FP_TO_F(sim->cam_shake_mag);
        sx = ((sim->frame & 1u) ? m : -m);
        sy = ((sim->frame & 2u) ? m * 0.6f : -m * 0.6f);
    }
    cam.eye[0] = OMK4_FP_TO_F(sim->cam_x) + sx;
    cam.eye[1] = OMK4_FP_TO_F(sim->cam_y) + sy;
    cam.eye[2] = OMK4_FP_TO_F(sim->cam_z);
    cam.target[0] = OMK4_FP_TO_F(sim->cam_target_x) + sx;
    cam.target[1] = OMK4_FP_TO_F(sim->cam_target_y) + sy;
    cam.target[2] = OMK4_FP_TO_F(sim->cam_target_z);
    /* Retail projection: 819.2 x 960 px focal lengths at 640x480. */
    cam.proj_xx_4x3 = 819.2f / 320.0f;
    cam.proj_yy = 960.0f / 240.0f;
    cam.near_plane = 0.05f;
    cam.far_plane = 500.0f;
    cam.use_arena_bounds = false;
    omk4_renderer_set_camera(r, &cam);

    /* Dynamic MK4 lighting (stage-specific mood + flickering torches + projectile glow) */
    const Omk4StageMood *mood = get_stage_mood(sim->selected_stage);
    Omk4LightEnv env = omk4_light_env_default();
    float amb_mul = 1.0f - 0.78f * darken;
    env.ambient[0] = mood->ambient_rgb[0] * amb_mul;
    env.ambient[1] = mood->ambient_rgb[1] * amb_mul;
    env.ambient[2] = mood->ambient_rgb[2] * amb_mul;
    env.dir_dir[0] = 0.35f;
    env.dir_dir[1] = 0.85f;
    env.dir_dir[2] = 0.45f;
    env.dir_color[0] = mood->dir_rgb[0];
    env.dir_color[1] = mood->dir_rgb[1];
    env.dir_color[2] = mood->dir_rgb[2];
    env.dir_intensity = mood->dir_intensity * amb_mul;
    env.fog_enabled = true;
    env.fog_color[0] = mood->fog_rgb[0] * amb_mul;
    env.fog_color[1] = mood->fog_rgb[1] * amb_mul;
    env.fog_color[2] = mood->fog_rgb[2] * amb_mul;
    env.fog_start = mood->fog_start;
    env.fog_end = mood->fog_end;

    float flicker = 0.88f + 0.14f * sinf((float)sim->frame * 0.21f);
    env.point_lights[0].pos[0] = -4.2f;
    env.point_lights[0].pos[1] = 2.8f;
    env.point_lights[0].pos[2] = -2.0f;
    env.point_lights[0].radius = 8.5f;
    env.point_lights[0].color[0] = mood->torch_rgb[0];
    env.point_lights[0].color[1] = mood->torch_rgb[1];
    env.point_lights[0].color[2] = mood->torch_rgb[2];
    env.point_lights[0].intensity = mood->torch_intensity * flicker;

    env.point_lights[1].pos[0] = 4.2f;
    env.point_lights[1].pos[1] = 2.8f;
    env.point_lights[1].pos[2] = -2.0f;
    env.point_lights[1].radius = 8.5f;
    env.point_lights[1].color[0] = mood->torch_rgb[0];
    env.point_lights[1].color[1] = mood->torch_rgb[1];
    env.point_lights[1].color[2] = mood->torch_rgb[2];
    env.point_lights[1].intensity = mood->torch_intensity * flicker;
    env.point_light_count = 2;

    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES && env.point_light_count < OMK4_RENDER_MAX_POINT_LIGHTS; i++) {
        const Omk4ProjectileSim *pr = &sim->projectiles[i];
        if (!pr->active) continue;
        Omk4PointLight *pl = &env.point_lights[env.point_light_count++];
        pl->pos[0] = OMK4_FP_TO_F(pr->x);
        pl->pos[1] = OMK4_FP_TO_F(pr->y);
        pl->pos[2] = OMK4_FP_TO_F(pr->z);
        pl->radius = 5.0f;
        pl->color[0] = (float)(pr->color_rgba & 0xFFu) / 255.0f;
        pl->color[1] = (float)((pr->color_rgba >> 8) & 0xFFu) / 255.0f;
        pl->color[2] = (float)((pr->color_rgba >> 16) & 0xFFu) / 255.0f;
        pl->intensity = 1.85f;
    }
    omk4_renderer_set_lighting(r, &env);

    /* Stage + Fighters */
    render_stage_3d(game, sim->selected_stage, darken, cam.eye[2]);
    render_fighter_3d(game, sim->fighters[0].fighter_id, sim->fighters[0].costume_idx,
                      &sim->fighters[0], NULL, 0.0f, 1.0f, true);
    render_fighter_3d(game, sim->fighters[1].fighter_id, sim->fighters[1].costume_idx,
                      &sim->fighters[1], NULL, 0.0f, 1.0f, true);

    /* Floor props (real 3D MK4 share2_g.geo skull sub[6], dropped sword sub[2], and sculpted
     * stage-stone 3D arena boulder using the stage's real .GEO texture page) */
    const Omk4GpuGeo *cur_sg = ensure_stage_geo(game, sim->selected_stage);
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROPS; i++) {
        const Omk4ArenaPropSim *pr = &sim->props[i];
        if (!pr->active) continue;
        Omk4DrawParams3D dp = omk4_draw_params_default();
        dp.lit = true;
        dp.double_sided = true;

        if (pr->kind == OMK4_PROP_ROCK && game->rock_mesh) {
            float ppos[3] = { OMK4_FP_TO_F(pr->x), OMK4_FP_TO_F(pr->y) + 0.12f, OMK4_FP_TO_F(pr->z) };
            float prot[3] = { 0.12f, omk4_bam_to_rad(pr->rot_bam) + 0.6f, 0.08f };
            float psc[3] = { 0.17f, 0.16f, 0.17f };
            omk4_mat4_trs(dp.model, ppos, prot, psc);
            dp.texture = (cur_sg && cur_sg->loaded) ? geo_tex_handle(cur_sg, cur_sg->floor_tex_page) : 0u;
            dp.tint_rgba = OMK4_RGBA(190, 180, 170, 255);
            omk4_renderer_draw_mesh(r, game->rock_mesh, &dp);
        } else if (game->share2_geo.loaded && game->share2_geo.batch_count > 0u) {
            uint16_t sub_id = (pr->kind == OMK4_PROP_SKULL) ? 6u : 2u;
            float sc = (pr->kind == OMK4_PROP_SKULL) ? 0.0052f : 0.0032f;
            float y_off = (pr->kind == OMK4_PROP_SKULL) ? 0.14f : 0.06f;
            float ppos[3] = { OMK4_FP_TO_F(pr->x), OMK4_FP_TO_F(pr->y) + y_off, OMK4_FP_TO_F(pr->z) };
            float prot[3] = { OMK4_PI, omk4_bam_to_rad(pr->rot_bam) + 0.5f,
                              (pr->kind == OMK4_PROP_DROPPED_WEAPON) ? (OMK4_PI * 0.5f) : 0.0f };
            float psc[3] = { sc, sc, sc };
            omk4_mat4_trs(dp.model, ppos, prot, psc);
            if (pr->kind == OMK4_PROP_DROPPED_WEAPON) {
                const Omk4FighterCombatProfile *wp =
                    omk4_fighter_combat_profile((Omk4FighterId)pr->owner_fighter_id);
                dp.tint_rgba = wp->weapon_color_rgba;
            } else {
                dp.tint_rgba = OMK4_RGBA(235, 225, 200, 255);
            }
            for (uint32_t b = 0u; b < game->share2_geo.batch_count; b++) {
                if (game->share2_geo.batches[b].submesh_idx != sub_id) continue;
                dp.texture = geo_tex_handle(&game->share2_geo, game->share2_geo.batches[b].tex_page);
                omk4_renderer_draw_mesh(r, game->share2_geo.batches[b].mesh, &dp);
            }
        } else if (game->box_mesh) {
            float ppos[3] = { OMK4_FP_TO_F(pr->x), OMK4_FP_TO_F(pr->y) + 0.09f, OMK4_FP_TO_F(pr->z) };
            float prot[3] = { 0.15f, omk4_bam_to_rad(pr->rot_bam) + 0.4f, 0.1f };
            float psc[3] = { 0.18f, 0.14f, 0.18f };
            omk4_mat4_trs(dp.model, ppos, prot, psc);
            dp.tint_rgba = (pr->kind == OMK4_PROP_SKULL) ? OMK4_RGBA(225, 215, 190, 255)
                                                         : OMK4_RGBA(140, 130, 120, 255);
            omk4_renderer_draw_mesh(r, game->box_mesh, &dp);
        }
    }

    /* Projectiles (soft radial glowing energy orbs + incandescent HDR core) */
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES; i++) {
        const Omk4ProjectileSim *pr = &sim->projectiles[i];
        if (!pr->active) continue;
        float wpos[3] = { OMK4_FP_TO_F(pr->x), OMK4_FP_TO_F(pr->y), OMK4_FP_TO_F(pr->z) };
        omk4_renderer_draw_billboard(r, wpos, 0.95f, 0.95f,
                                     (float)sim->frame * 0.25f, game->vfx_glow_tex,
                                     pr->color_rgba, OMK4_BLEND_ADDITIVE);
        omk4_renderer_draw_billboard(r, wpos, 0.46f, 0.46f,
                                     -(float)sim->frame * 0.35f, game->vfx_spark_tex,
                                     OMK4_RGBA(255, 252, 235, 240), OMK4_BLEND_ADDITIVE);
    }

    /* Blood droplets / Hit Sparks / Elemental Particles (soft organic sprites, ZERO flat squares!) */
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PARTICLES; i++) {
        const Omk4ParticleSim *p = &sim->particles[i];
        if (!p->active) continue;
        float wpos[3] = { OMK4_FP_TO_F(p->x), OMK4_FP_TO_F(p->y), OMK4_FP_TO_F(p->z) };
        float sz = OMK4_FP_TO_F(p->size_fp) * 1.45f;
        Omk4BlendMode bm = (p->kind == OMK4_PART_BLOOD || p->kind == OMK4_PART_DUST || p->kind == OMK4_PART_BONE_GORE)
                               ? OMK4_BLEND_ALPHA : OMK4_BLEND_ADDITIVE;
        Omk4TextureHandle vtex = (p->kind == OMK4_PART_BLOOD || p->kind == OMK4_PART_DUST || p->kind == OMK4_PART_BONE_GORE)
                                     ? game->vfx_blood_tex
                                     : ((p->kind == OMK4_PART_HIT_SPARK ||
                                         p->kind == OMK4_PART_BLOCK_SPARK ||
                                         p->kind == OMK4_PART_LIGHTNING)
                                            ? game->vfx_spark_tex
                                            : game->vfx_glow_tex);
        float rot = (float)((i * 37u) % 628u) * 0.01f + (float)sim->frame * 0.08f;
        omk4_renderer_draw_billboard(r, wpos, sz, sz, rot, vtex, p->color_rgba, bm);
    }
}

/* ---- 2D HUD & Menu Screens ---- */

static void draw_centered_text(Omk4Renderer *r, float cx, float y, float scale,
                               uint32_t rgba, const char *text)
{
    if (!text || !text[0]) return;
    float w = (float)strlen(text) * 6.5f * scale;
    /* Drop shadow for crisp readability over 3D arenas */
    omk4_renderer_draw_text_2d(r, cx - w * 0.5f + 1.5f, y + 1.5f, scale,
                               OMK4_RGBA(0, 0, 0, 220), text);
    omk4_renderer_draw_text_2d(r, cx - w * 0.5f, y, scale, rgba, text);
}

static void draw_menu_backdrop(Omk4Game *game)
{
    Omk4Renderer *r = game->renderer;
    /* Full-bleed edge-to-edge MK4 skull backdrop: crop skbgnd_g.geo#0 to non-black region
     * (x=0..199 -> u=0..0.775, y=0..209 -> v=0..0.82) so mirrored halves meet with ZERO seam! */
    omk4_renderer_end_2d(r);
    omk4_renderer_begin_2d(r, 640.0f, 480.0f, false);
    if (game->skbgnd_geo.loaded && game->skbgnd_geo.tex_count > 0u && game->skbgnd_geo.textures[0]) {
        Omk4Rect uv_crop = { 0.0f, 0.0f, 0.775f, 0.815f };
        Omk4Rect left_dst = { 0.0f, 0.0f, 320.0f, 480.0f };
        Omk4Rect right_dst = { 320.0f, 0.0f, 320.0f, 480.0f };
        omk4_renderer_draw_sprite_2d(r, game->skbgnd_geo.textures[0], &uv_crop, left_dst,
                                     OMK4_RGBA(150, 125, 145, 255),
                                     false, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_draw_sprite_2d(r, game->skbgnd_geo.textures[0], &uv_crop, right_dst,
                                     OMK4_RGBA(150, 125, 145, 255),
                                     true, false, OMK4_BLEND_OPAQUE);
    } else {
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(16, 10, 20, 255));
    }
    omk4_renderer_end_2d(r);
    omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    /* Centered full 1:1 MK Dragon Medallion from menu.tga (u,v in 0.496..0.992), cleanly framed
     * inside the center panel bounds so no blue box edge protrudes! */
    if (game->menu_bg_tex) {
        Omk4Rect medallion_uv = { 0.496f, 0.496f, 0.496f, 0.496f };
        Omk4Rect medallion_dst = { 186.0f, 145.0f, 268.0f, 268.0f };
        omk4_renderer_draw_rect_2d(r, 170.0f, 142.0f, 300.0f, 274.0f, OMK4_RGBA(10, 6, 14, 210));
        omk4_renderer_draw_sprite_2d(r, game->menu_bg_tex, &medallion_uv, medallion_dst,
                                     OMK4_RGBA(180, 205, 245, 125),
                                     false, false, OMK4_BLEND_ALPHA);
    }
}

static void render_rotating_3d_logo(Omk4Game *game, float y_pos, float scale)
{
    Omk4GpuGeo *lg = &game->logo_geo;
    if (!lg->loaded || lg->batch_count == 0u) return;

    Omk4Camera3D cam = omk4_camera_default();
    cam.eye[0] = 0.0f; cam.eye[1] = 0.9f; cam.eye[2] = 6.2f;
    cam.target[0] = 0.0f; cam.target[1] = 0.7f; cam.target[2] = 0.0f;
    omk4_renderer_set_camera(game->renderer, &cam);

    Omk4LightEnv env = omk4_light_env_default();
    env.ambient[0] = 0.65f; env.ambient[1] = 0.55f; env.ambient[2] = 0.45f;
    env.dir_intensity = 1.0f;
    omk4_renderer_set_lighting(game->renderer, &env);

    /* Draw only sub[0] (the central 3D Dragon Medallion emblem), flipped right-side up. */
    float s = 0.0055f * scale;
    float m_rx[16], m_ry[16], m_s[16], m_t[16], m1[16], m2[16], model[16];
    omk4_mat4_rotate_x(m_rx, OMK4_PI);
    omk4_mat4_rotate_y(m_ry, (float)game->sim.frame * 0.022f);
    omk4_mat4_scale(m_s, s, s, s);
    omk4_mat4_translate(m_t, 0.0f, y_pos, 0.0f);
    omk4_mat4_mul(m1, m_rx, m_s);
    omk4_mat4_mul(m2, m_ry, m1);
    omk4_mat4_mul(model, m_t, m2);

    Omk4DrawParams3D dp = omk4_draw_params_default();
    memcpy(dp.model, model, sizeof(model));
    dp.lit = true;
    dp.double_sided = true;
    dp.tint_rgba = OMK4_RGBA(255, 220, 120, 255);
    for (uint32_t i = 0u; i < lg->batch_count; i++) {
        if (lg->batches[i].submesh_idx != 0u) continue;
        dp.texture = geo_tex_handle(lg, lg->batches[i].tex_page);
        omk4_renderer_draw_mesh(game->renderer, lg->batches[i].mesh, &dp);
    }
}

static void draw_beveled_panel(Omk4Renderer *r, float x, float y, float w, float h,
                               uint32_t bg_rgba, uint32_t border_rgba)
{
    /* Draw translucent dark interior first, then crisp 1px outer border & 1px drop shadow
     * along edges only so border color never bleeds through semi-transparent panels! */
    omk4_renderer_draw_rect_2d(r, x, y, w, h, bg_rgba);
    /* Crisp inner metallic border (top, bottom, left, right) */
    omk4_renderer_draw_rect_2d(r, x - 1.0f, y - 1.0f, w + 2.0f, 1.5f, border_rgba);
    omk4_renderer_draw_rect_2d(r, x - 1.0f, y + h - 0.5f, w + 2.0f, 1.5f, border_rgba);
    omk4_renderer_draw_rect_2d(r, x - 1.0f, y, 1.5f, h, border_rgba);
    omk4_renderer_draw_rect_2d(r, x + w - 0.5f, y, 1.5f, h, border_rgba);
    /* Outer 1px obsidian shadow outline */
    uint32_t sh = OMK4_RGBA(4, 2, 8, 225);
    omk4_renderer_draw_rect_2d(r, x - 2.0f, y - 2.0f, w + 4.0f, 1.0f, sh);
    omk4_renderer_draw_rect_2d(r, x - 2.0f, y + h + 1.0f, w + 4.0f, 1.0f, sh);
    omk4_renderer_draw_rect_2d(r, x - 2.0f, y - 1.0f, 1.0f, h + 2.0f, sh);
    omk4_renderer_draw_rect_2d(r, x + w + 1.0f, y - 1.0f, 1.0f, h + 2.0f, sh);
}

/* Helper: draw a sprite from a 256x256 MK4 atlas using exact pixel rects (inset 0.25px). */
static void draw_atlas_px(Omk4Renderer *r, Omk4TextureHandle tex,
                          float px, float py, float pw, float ph,
                          float dst_x, float dst_y, float dst_w, float dst_h,
                          uint32_t tint, bool flip_x)
{
    Omk4Rect uv = {
        (px + 0.25f) / 256.0f,
        (py + 0.25f) / 256.0f,
        (pw - 0.50f) / 256.0f,
        (ph - 0.50f) / 256.0f
    };
    Omk4Rect dst = { dst_x, dst_y, dst_w, dst_h };
    omk4_renderer_draw_sprite_2d(r, tex, &uv, dst, tint, flip_x, false, OMK4_BLEND_ALPHA);
}

/* Draw authentic angled MK4 health bar (royal blue full -> crimson red drained, straight
 * vertical cut between red and blue, sloped parallelogram inner tip, crisp white/gold rim). */
static void draw_mk4_health_bar(Omk4Renderer *r,
                                float x_outer, float y_top,
                                float top_w, float bot_w, float h,
                                float hp_frac, float dhp_frac,
                                bool is_p2)
{
    float dir = is_p2 ? -1.0f : 1.0f;
    float x_top_in = x_outer + dir * top_w;
    float x_bot_in = x_outer + dir * bot_w;
    float y_bot    = y_top + h;
    float slope    = top_w - bot_w; /* > 0; inner edge slopes inward from top to bottom */

    /* Helper lambda-style macro: fill fractional [0..f] clipped cleanly to the sloped trapezoid */
    #define FILL_BAR_TRAPEZOID(frac, col_top, col_bot) do { \
        float _f = (frac); \
        if (_f > 0.001f) { \
            float _fw = top_w * _f; \
            if (_fw <= bot_w) { \
                float _xe = x_outer + dir * _fw; \
                float _xl = is_p2 ? _xe : x_outer; \
                float _xr = is_p2 ? x_outer : _xe; \
                omk4_renderer_draw_quad_2d(r, _xl, y_top, _xr, y_top, _xr, y_top + h * 0.45f, _xl, y_top + h * 0.45f, (col_top)); \
                omk4_renderer_draw_quad_2d(r, _xl, y_top + h * 0.45f, _xr, y_top + h * 0.45f, _xr, y_bot, _xl, y_bot, (col_bot)); \
            } else { \
                /* Straight rectangular portion up to bot_w */ \
                float _xm = x_outer + dir * bot_w; \
                float _xe = x_outer + dir * _fw; \
                float _y_cut = y_top + ((top_w - _fw) / (slope > 0.01f ? slope : 1.0f)) * h; \
                if (_y_cut < y_top) _y_cut = y_top; \
                if (_y_cut > y_bot) _y_cut = y_bot; \
                float _xl = is_p2 ? _xm : x_outer; \
                float _xr = is_p2 ? x_outer : _xm; \
                omk4_renderer_draw_quad_2d(r, _xl, y_top, _xr, y_top, _xr, y_top + h * 0.45f, _xl, y_top + h * 0.45f, (col_top)); \
                omk4_renderer_draw_quad_2d(r, _xl, y_top + h * 0.45f, _xr, y_top + h * 0.45f, _xr, y_bot, _xl, y_bot, (col_bot)); \
                /* Sloped inner tip trapezoid [_xm .. _xe] */ \
                if (!is_p2) { \
                    omk4_renderer_draw_quad_2d(r, _xm, y_top, _xe, y_top, _xe, _y_cut, _xm, y_bot, (col_bot)); \
                } else { \
                    omk4_renderer_draw_quad_2d(r, _xe, y_top, _xm, y_top, _xm, y_bot, _xe, _y_cut, (col_bot)); \
                } \
            } \
        } \
    } while (0)

    /* 1. Outer black drop shadow */
    if (!is_p2) {
        omk4_renderer_draw_quad_2d(r, x_outer - 2.0f, y_top - 2.0f, x_top_in + 4.0f, y_top - 2.0f,
                                   x_bot_in + 2.0f, y_bot + 2.5f, x_outer - 2.0f, y_bot + 2.5f,
                                   OMK4_RGBA(4, 2, 8, 225));
        /* White-to-gold crisp angled outer frame */
        omk4_renderer_draw_quad_2d(r, x_outer - 1.5f, y_top - 1.5f, x_top_in + 2.5f, y_top - 1.5f,
                                   x_bot_in + 1.0f, y_bot + 1.5f, x_outer - 1.5f, y_bot + 1.5f,
                                   OMK4_RGBA(248, 238, 176, 255));
        /* Bright white upper/outer highlight edge */
        omk4_renderer_draw_quad_2d(r, x_outer - 1.5f, y_top - 1.5f, x_top_in + 2.5f, y_top - 1.5f,
                                   x_top_in + 1.0f, y_top + 0.5f, x_outer - 1.5f, y_top + 0.5f,
                                   OMK4_RGBA(255, 255, 255, 255));
    } else {
        omk4_renderer_draw_quad_2d(r, x_top_in - 4.0f, y_top - 2.0f, x_outer + 2.0f, y_top - 2.0f,
                                   x_outer + 2.0f, y_bot + 2.5f, x_bot_in - 2.0f, y_bot + 2.5f,
                                   OMK4_RGBA(4, 2, 8, 225));
        omk4_renderer_draw_quad_2d(r, x_top_in - 2.5f, y_top - 1.5f, x_outer + 1.5f, y_top - 1.5f,
                                   x_outer + 1.5f, y_bot + 1.5f, x_bot_in - 1.0f, y_bot + 1.5f,
                                   OMK4_RGBA(248, 238, 176, 255));
        omk4_renderer_draw_quad_2d(r, x_top_in - 2.5f, y_top - 1.5f, x_outer + 1.5f, y_top - 1.5f,
                                   x_outer + 1.5f, y_top + 0.5f, x_top_in - 1.0f, y_top + 0.5f,
                                   OMK4_RGBA(255, 255, 255, 255));
    }

    /* 2. Full crimson-red empty/damaged background (authentic MK4 red behind blue!) */
    FILL_BAR_TRAPEZOID(1.0f, OMK4_RGBA(168, 12, 18, 255), OMK4_RGBA(206, 18, 24, 255));

    /* 3. Delayed damage trail (bright blazing crimson-scarlet) */
    if (dhp_frac > hp_frac + 0.002f) {
        FILL_BAR_TRAPEZOID(dhp_frac, OMK4_RGBA(245, 58, 38, 255), OMK4_RGBA(225, 24, 24, 255));
    }

    /* 4. Active remaining health: vivid MK4 royal blue! */
    FILL_BAR_TRAPEZOID(hp_frac, OMK4_RGBA(36, 64, 255, 255), OMK4_RGBA(18, 30, 235, 255));

    #undef FILL_BAR_TRAPEZOID
}

/* Draw authentic MK4 metallic arcade digits/letters from mk4font_.geo#0 for timer, WINS, combos */
static void draw_mk4_blue_timer(Omk4Renderer *r, Omk4TextureHandle font_tex,
                                float cx, float y, const char *str)
{
    static const uint16_t k_blue_dig[10][4] = {
        {210, 108, 11, 16}, {225, 108,  8, 16}, {237, 108, 12, 16}, {127, 110, 12, 16},
        {141, 110, 12, 16}, {  1, 111, 12, 16}, { 15, 111, 12, 16}, { 29, 111, 11, 16},
        { 43, 111, 12, 16}, { 57, 111, 12, 16}
    };
    if (!font_tex || !str || !str[0]) {
        draw_centered_text(r, cx, y + 4.0f, 2.5f, OMK4_RGBA(36, 68, 255, 255), str ? str : "99");
        return;
    }
    const float sc = 1.68f;
    float total_w = 0.0f;
    size_t len = strlen(str);
    for (size_t i = 0; i < len; i++) {
        char c = str[i];
        if (c >= '0' && c <= '9') {
            total_w += (float)k_blue_dig[c - '0'][2] * sc + 1.5f;
        } else {
            draw_centered_text(r, cx, y + 6.0f, 2.2f, OMK4_RGBA(44, 82, 255, 255), str);
            return;
        }
    }
    float x = cx - total_w * 0.5f;
    for (size_t i = 0; i < len; i++) {
        const uint16_t *g = k_blue_dig[str[i] - '0'];
        float dw = (float)g[2] * sc;
        float dh = (float)g[3] * sc;
        /* Crisp dark drop shadow + authentic royal-blue timer digit */
        draw_atlas_px(r, font_tex, (float)g[0], (float)g[1], (float)g[2], (float)g[3],
                      x + 1.5f, y + 1.5f, dw, dh, OMK4_RGBA(0, 0, 0, 200), false);
        draw_atlas_px(r, font_tex, (float)g[0], (float)g[1], (float)g[2], (float)g[3],
                      x, y, dw, dh, OMK4_RGBA(255, 255, 255, 255), false);
        x += dw + 1.5f;
    }
}

static void draw_mk4_wins_counter(Omk4Renderer *r, Omk4TextureHandle font_tex,
                                  float x, float y, int32_t wins)
{
    static const uint16_t k_sil_dig[10][4] = {
        {235, 143, 11, 12}, { 88, 162,  7, 11}, { 60, 162, 11, 11}, {192, 144, 10, 11},
        {222, 159, 10, 11}, {206, 173, 10, 11}, {235, 158, 10, 12}, { 74, 162, 11, 11},
        {193, 159, 10, 12}, {219, 173, 10, 11}
    };
    if (wins < 0) wins = 0;
    if (wins > 99) wins = 99;
    if (!font_tex) {
        char buf[24];
        snprintf(buf, sizeof(buf), "WINS: %02d", wins);
        omk4_renderer_draw_text_2d(r, x + 1.5f, y + 1.5f, 1.35f, OMK4_RGBA(0, 0, 0, 225), buf);
        omk4_renderer_draw_text_2d(r, x, y, 1.35f, OMK4_RGBA(240, 244, 255, 255), buf);
        return;
    }
    const float sc = 1.45f;
    /* Metallic italic "WINS:" sprite from mk4font_.geo#0 */
    draw_atlas_px(r, font_tex, 1.0f, 162.0f, 42.0f, 11.0f,
                  x + 1.5f, y + 1.5f, 42.0f * sc, 11.0f * sc, OMK4_RGBA(0, 0, 0, 200), false);
    draw_atlas_px(r, font_tex, 1.0f, 162.0f, 42.0f, 11.0f,
                  x, y, 42.0f * sc, 11.0f * sc, OMK4_RGBA(255, 255, 255, 255), false);
    float dx = x + 42.0f * sc + 5.0f;
    int digs[2] = { (wins / 10) % 10, wins % 10 };
    for (int i = 0; i < 2; i++) {
        const uint16_t *g = k_sil_dig[digs[i]];
        float dw = (float)g[2] * sc;
        float dh = (float)g[3] * sc;
        draw_atlas_px(r, font_tex, (float)g[0], (float)g[1], (float)g[2], (float)g[3],
                      dx + 1.5f, y + 1.5f, dw, dh, OMK4_RGBA(0, 0, 0, 200), false);
        draw_atlas_px(r, font_tex, (float)g[0], (float)g[1], (float)g[2], (float)g[3],
                      dx, y, dw, dh, OMK4_RGBA(255, 255, 255, 255), false);
        dx += dw + 2.0f;
    }
}

static void render_fight_hud_2d(Omk4Game *game)
{
    const Omk4SimState *sim = &game->sim;
    Omk4Renderer *r = game->renderer;
    const Omk4FighterInfo *fi1 = omk4_fighter_by_id((Omk4FighterId)sim->fighters[0].fighter_id);
    const Omk4FighterInfo *fi2 = omk4_fighter_by_id((Omk4FighterId)sim->fighters[1].fighter_id);
    const char *n1 = (fi1 && fi1->display_name) ? fi1->display_name : "PLAYER 1";
    const char *n2 = (fi2 && fi2->display_name) ? fi2->display_name : "PLAYER 2";

    Omk4TextureHandle font_tex = (game->mk4font_geo.loaded && game->mk4font_geo.tex_count > 0u)
                                     ? game->mk4font_geo.textures[0] : 0u;
    Omk4TextureHandle shared0_tex = (game->shared_geo.loaded && game->shared_geo.tex_count > 0u)
                                        ? game->shared_geo.textures[0] : 0u;

    /* Exact MK4 italic arcade fighter name rects in mk4font_.geo#0 (256x256) */
    static const uint16_t k_name_uv[OMK4_FIGHTER_COUNT][4] = {
        { 93, 217, 23,  8}, /*  0: KAI */
        {134, 197, 53,  8}, /*  1: RAIDEN */
        {150, 187, 66,  8}, /*  2: SHINNOK */
        {  1, 186, 67,  8}, /*  3: LIU KANG */
        {  1, 196, 58,  8}, /*  4: REPTILE */
        {  1, 176, 74,  8}, /*  5: SCORPION */
        {218, 187, 27,  8}, /*  6: JAX */
        {110, 207, 44,  8}, /*  7: REIKO */
        {  1, 216, 39,  8}, /*  8: CAGE */
        {  1, 206, 47,  8}, /*  9: JAREK */
        {156, 207, 43,  8}, /* 10: TANYA */
        {201, 207, 41,  8}, /* 11: FUJIN */
        { 77, 184, 71,  8}, /* 12: SUB-ZERO */
        { 98, 146, 65, 10}, /* 13: QUAN CHI */
        { 61, 204, 47,  8}, /* 14: SONYA */
        { 50, 214, 41,  8}, /* 15: GORO */
        { 98, 174, 98,  8}, /* 16: NOOB SAIBOT */
        {  0,   0,  0,  0}, /* 17: MEAT (text fallback) */
    };

    /* Authentic 1998 MK4 HUD proportions (640x480 virtual space):
     *   - Angled royal-blue health bars draining to crimson red, white/gold bevel rim
     *   - Bright neon-lime Run/Stamina bar tucked flush under each outer bar edge
     *   - Floating royal-blue timer digits centered between the sloped tips (NO red box)
     *   - Italic fighter name sprites inside the outer end of each bar
     *   - Gold Dragon Medallion round-win coins tucked under the outer edges */
    const float bar_top_w = 272.0f;
    const float bar_bot_w = 252.0f;
    const float bar_h     = 17.0f;
    const float bar_y     = 28.0f;
    const float p1_outer  = 16.0f;
    const float p2_outer  = 624.0f;
    const float run_w     = 84.0f;
    const float run_h     = 7.0f;
    const float run_y     = bar_y + bar_h + 1.5f;

    /* WINS counter above P1 bar (shown whenever P1 has wins or in active arcade/VS play) */
    if (sim->fighters[0].rounds_won > 0 || sim->mode == OMK4_MODE_ARCADE || sim->mode == OMK4_MODE_VERSUS) {
        draw_mk4_wins_counter(r, font_tex, p1_outer + 6.0f, 8.0f, sim->fighters[0].rounds_won);
    }

    /* P1 Health Bar */
    float hp1  = (float)sim->fighters[0].health / (float)OMK4_MAX_HEALTH;
    float dhp1 = (float)sim->fighters[0].display_health / (float)OMK4_MAX_HEALTH;
    if (hp1 < 0.0f) hp1 = 0.0f; else if (hp1 > 1.0f) hp1 = 1.0f;
    if (dhp1 < 0.0f) dhp1 = 0.0f; else if (dhp1 > 1.0f) dhp1 = 1.0f;
    draw_mk4_health_bar(r, p1_outer, bar_y, bar_top_w, bar_bot_w, bar_h, hp1, dhp1, false);

    /* P1 Fighter Name inside outer-left end of bar */
    int32_t f1_id = sim->fighters[0].fighter_id;
    if (font_tex && f1_id >= 0 && f1_id < (int32_t)OMK4_FIGHTER_COUNT && k_name_uv[f1_id][2] > 0u) {
        const uint16_t *nu = k_name_uv[f1_id];
        float nh = (nu[3] > 8u) ? 14.5f : 12.5f;
        float nw = (float)nu[2] * (nh / (float)nu[3]);
        float ny = bar_y + (bar_h - nh) * 0.5f;
        draw_atlas_px(r, font_tex, (float)nu[0], (float)nu[1], (float)nu[2], (float)nu[3],
                      p1_outer + 5.5f, ny + 1.0f, nw, nh, OMK4_RGBA(0, 0, 0, 210), false);
        draw_atlas_px(r, font_tex, (float)nu[0], (float)nu[1], (float)nu[2], (float)nu[3],
                      p1_outer + 4.5f, ny, nw, nh, OMK4_RGBA(255, 255, 255, 255), false);
    } else {
        omk4_renderer_draw_text_2d(r, p1_outer + 6.5f, bar_y + 4.5f, 1.35f, OMK4_RGBA(0, 0, 0, 235), n1);
        omk4_renderer_draw_text_2d(r, p1_outer + 5.5f, bar_y + 3.5f, 1.35f, OMK4_RGBA(250, 252, 255, 255), n1);
    }

    /* P1 Flush Neon-Lime Run / Stamina Bar */
    float st1 = (float)sim->fighters[0].stamina / (float)OMK4_MAX_STAMINA;
    if (st1 < 0.0f) st1 = 0.0f; else if (st1 > 1.0f) st1 = 1.0f;
    omk4_renderer_draw_rect_2d(r, p1_outer - 1.5f, run_y - 0.5f, run_w + 3.0f, run_h + 2.0f, OMK4_RGBA(12, 8, 12, 230));
    omk4_renderer_draw_rect_2d(r, p1_outer - 0.5f, run_y, run_w + 1.0f, run_h + 1.0f, OMK4_RGBA(235, 224, 152, 240));
    omk4_renderer_draw_rect_2d(r, p1_outer, run_y, run_w, run_h, OMK4_RGBA(116, 12, 16, 245));
    if (st1 > 0.0f) {
        omk4_renderer_draw_rect_2d(r, p1_outer, run_y, run_w * st1, run_h, OMK4_RGBA(116, 244, 34, 255));
        omk4_renderer_draw_rect_2d(r, p1_outer, run_y, run_w * st1, 2.5f, OMK4_RGBA(186, 255, 118, 235));
    }

    /* P1 Gold Dragon Medallion Round-Win Coins (shown only when earned, matching retail MK4) */
    for (int32_t w = 0; w < sim->fighters[0].rounds_won && w < sim->options.rounds_to_win; w++) {
        float ox = p1_outer + (float)w * 24.0f;
        float oy = run_y + run_h + 4.5f;
        if (font_tex) {
            draw_atlas_px(r, font_tex, 206.0f, 159.0f, 14.0f, 12.0f,
                          ox + 1.5f, oy + 1.5f, 21.0f, 19.0f, OMK4_RGBA(0, 0, 0, 200), false);
            draw_atlas_px(r, font_tex, 206.0f, 159.0f, 14.0f, 12.0f,
                          ox, oy, 21.0f, 19.0f, OMK4_RGBA(255, 255, 255, 255), false);
        } else {
            omk4_renderer_draw_rect_2d(r, ox, oy, 14.0f, 14.0f, OMK4_RGBA(238, 184, 42, 255));
        }
    }

    /* P2 Health Bar (mirrored left-to-right drain) */
    float hp2  = (float)sim->fighters[1].health / (float)OMK4_MAX_HEALTH;
    float dhp2 = (float)sim->fighters[1].display_health / (float)OMK4_MAX_HEALTH;
    if (hp2 < 0.0f) hp2 = 0.0f; else if (hp2 > 1.0f) hp2 = 1.0f;
    if (dhp2 < 0.0f) dhp2 = 0.0f; else if (dhp2 > 1.0f) dhp2 = 1.0f;
    draw_mk4_health_bar(r, p2_outer, bar_y, bar_top_w, bar_bot_w, bar_h, hp2, dhp2, true);

    /* P2 Fighter Name right-aligned inside outer-right end of bar */
    int32_t f2_id = sim->fighters[1].fighter_id;
    if (font_tex && f2_id >= 0 && f2_id < (int32_t)OMK4_FIGHTER_COUNT && k_name_uv[f2_id][2] > 0u) {
        const uint16_t *nu = k_name_uv[f2_id];
        float nh = (nu[3] > 8u) ? 14.5f : 12.5f;
        float nw = (float)nu[2] * (nh / (float)nu[3]);
        float ny = bar_y + (bar_h - nh) * 0.5f;
        draw_atlas_px(r, font_tex, (float)nu[0], (float)nu[1], (float)nu[2], (float)nu[3],
                      p2_outer - nw - 3.5f, ny + 1.0f, nw, nh, OMK4_RGBA(0, 0, 0, 210), false);
        draw_atlas_px(r, font_tex, (float)nu[0], (float)nu[1], (float)nu[2], (float)nu[3],
                      p2_outer - nw - 4.5f, ny, nw, nh, OMK4_RGBA(255, 255, 255, 255), false);
    } else {
        float n2_w = (float)strlen(n2) * 6.5f * 1.35f;
        omk4_renderer_draw_text_2d(r, p2_outer - n2_w - 4.5f, bar_y + 4.5f, 1.35f, OMK4_RGBA(0, 0, 0, 235), n2);
        omk4_renderer_draw_text_2d(r, p2_outer - n2_w - 5.5f, bar_y + 3.5f, 1.35f, OMK4_RGBA(250, 252, 255, 255), n2);
    }

    /* P2 Flush Neon-Lime Run / Stamina Bar */
    float st2 = (float)sim->fighters[1].stamina / (float)OMK4_MAX_STAMINA;
    if (st2 < 0.0f) st2 = 0.0f; else if (st2 > 1.0f) st2 = 1.0f;
    float st2_w = run_w * st2;
    omk4_renderer_draw_rect_2d(r, p2_outer - run_w - 1.5f, run_y - 0.5f, run_w + 3.0f, run_h + 2.0f, OMK4_RGBA(12, 8, 12, 230));
    omk4_renderer_draw_rect_2d(r, p2_outer - run_w - 0.5f, run_y, run_w + 1.0f, run_h + 1.0f, OMK4_RGBA(235, 224, 152, 240));
    omk4_renderer_draw_rect_2d(r, p2_outer - run_w, run_y, run_w, run_h, OMK4_RGBA(116, 12, 16, 245));
    if (st2 > 0.0f) {
        omk4_renderer_draw_rect_2d(r, p2_outer - st2_w, run_y, st2_w, run_h, OMK4_RGBA(116, 244, 34, 255));
        omk4_renderer_draw_rect_2d(r, p2_outer - st2_w, run_y, st2_w, 2.5f, OMK4_RGBA(186, 255, 118, 235));
    }

    /* P2 Gold Dragon Medallion Round-Win Coins (shown only when earned, matching retail MK4) */
    for (int32_t w = 0; w < sim->fighters[1].rounds_won && w < sim->options.rounds_to_win; w++) {
        float ox = p2_outer - 21.0f - (float)w * 24.0f;
        float oy = run_y + run_h + 4.5f;
        if (font_tex) {
            draw_atlas_px(r, font_tex, 206.0f, 159.0f, 14.0f, 12.0f,
                          ox + 1.5f, oy + 1.5f, 21.0f, 19.0f, OMK4_RGBA(0, 0, 0, 200), false);
            draw_atlas_px(r, font_tex, 206.0f, 159.0f, 14.0f, 12.0f,
                          ox, oy, 21.0f, 19.0f, OMK4_RGBA(255, 255, 255, 255), false);
        } else {
            omk4_renderer_draw_rect_2d(r, ox, oy, 14.0f, 14.0f, OMK4_RGBA(238, 184, 42, 255));
        }
    }

    /* Floating Authentic Royal-Blue Center Round Timer (NO red rectangle box!) */
    char tbuf[16];
    if (sim->mode == OMK4_MODE_PRACTICE || sim->options.round_time_sec == 0) {
        snprintf(tbuf, sizeof(tbuf), "INF");
    } else {
        snprintf(tbuf, sizeof(tbuf), "%02d", sim->round_timer_sec);
    }
    draw_mk4_blue_timer(r, font_tex, 320.0f, 12.0f, tbuf);

    /* Authentic flashing DANGER banner when a fighter drops below 20% health */
    if (font_tex && (sim->frame & 16u) != 0u) {
        for (int s = 0; s < 2; s++) {
            int32_t hp = sim->fighters[s].health;
            if (hp > 0 && hp < (OMK4_MAX_HEALTH / 5)) {
                float dx = (s == 0) ? (p1_outer + 98.0f) : (p2_outer - 98.0f - 86.0f);
                float sx = ((sim->frame & 8u) != 0u) ? 67.0f : 1.0f;
                draw_atlas_px(r, font_tex, sx, 53.0f, 64.0f, 18.0f,
                              dx, run_y + 1.0f, 86.0f, 24.0f, OMK4_RGBA(255, 255, 255, 255), false);
            }
        }
    }

    /* Authentic Clean Arcade Combo Callouts ("3 HITS" / "XX% DAMAGE", no clunky box) */
    for (int32_t s = 0; s < 2; s++) {
        const Omk4FighterSim *f = &sim->fighters[s];
        if (f->combo_banner_timer > 0 && f->combo_hits >= 2) {
            char hbuf[32], dbuf[32];
            int pct = (int)((f->combo_damage * 100) / OMK4_MAX_HEALTH);
            snprintf(hbuf, sizeof(hbuf), "%d HITS", f->combo_hits);
            snprintf(dbuf, sizeof(dbuf), "%d%% DAMAGE", pct);
            float cx = (s == 0) ? 104.0f : 536.0f;
            draw_centered_text(r, cx, 78.0f, 1.55f, OMK4_RGBA(252, 252, 255, 255), hbuf);
            draw_centered_text(r, cx, 98.0f, 1.45f, OMK4_RGBA(252, 252, 255, 255), dbuf);
        }
        if (f->weapon_drawn) {
            const Omk4FighterCombatProfile *wp = omk4_fighter_combat_profile((Omk4FighterId)f->fighter_id);
            float wx = (s == 0) ? (p1_outer + 94.0f) : (p2_outer - 196.0f);
            omk4_renderer_draw_text_2d(r, wx + 1.0f, run_y + 1.0f, 1.05f, OMK4_RGBA(0, 0, 0, 220), wp->weapon_name);
            omk4_renderer_draw_text_2d(r, wx, run_y, 1.05f, wp->weapon_color_rgba, wp->weapon_name);
        }
    }

    /* Subtle Stage Name Footer */
    const Omk4StageInfo *si = omk4_stage_by_id((Omk4StageId)sim->selected_stage);
    if (si && si->display_name) {
        float st_scale = (omk4_renderer_get_mode(r) == OMK4_RENDER_CLASSIC_SW) ? 1.75f : 1.15f;
        draw_centered_text(r, 320.0f, 456.0f, st_scale, OMK4_RGBA(230, 226, 212, 210), si->display_name);
    }
    if (sim->mode == OMK4_MODE_ATTRACT) {
        draw_centered_text(r, 320.0f, 430.0f, 1.55f, OMK4_RGBA(255, 215, 60, 255),
                           "DEMO MODE - PRESS ANY BUTTON");
    } else if (sim->mode == OMK4_MODE_PRACTICE) {
        static const char *const k_dummy_names[OMK4_DUMMY_MODE_COUNT] = {
            "STAND", "CROUCH", "BLOCK ALL", "JUMP", "CPU"
        };
        char pbuf[96];
        snprintf(pbuf, sizeof(pbuf), "PRACTICE | DUMMY: %s (SELECT TO CYCLE)",
                 k_dummy_names[sim->options.practice_dummy % OMK4_DUMMY_MODE_COUNT]);
        draw_centered_text(r, 320.0f, 432.0f, 1.05f, OMK4_RGBA(140, 235, 255, 230), pbuf);
    }

    /* Authentic MK4 Center Announcer Sprites (FIGHT!, FINISH HIM!, FATALITY from shared_g.geo#0) */
    char announce[96];
    omk4_sim_announce_text(sim, announce, sizeof(announce));
    if (announce[0]) {
        if (shared0_tex && sim->announce_banner_id == 2) {
            /* Real 3D beveled red "FIGHT!" sprite */
            float bw = 224.0f, bh = 81.0f;
            draw_atlas_px(r, shared0_tex, 1.0f, 1.0f, 182.0f, 66.0f,
                          320.0f - bw * 0.5f + 3.0f, 84.0f + 3.0f, bw, bh, OMK4_RGBA(0, 0, 0, 185), false);
            draw_atlas_px(r, shared0_tex, 1.0f, 1.0f, 182.0f, 66.0f,
                          320.0f - bw * 0.5f, 84.0f, bw, bh, OMK4_RGBA(255, 255, 255, 255), false);
        } else if (shared0_tex && sim->announce_banner_id == 3) {
            /* Real bloody "FINISH HIM!" sprite */
            float bw = 324.0f, bh = 47.0f;
            draw_atlas_px(r, shared0_tex, 1.0f, 196.0f, 249.0f, 36.0f,
                          320.0f - bw * 0.5f + 3.0f, 92.0f + 3.0f, bw, bh, OMK4_RGBA(0, 0, 0, 195), false);
            draw_atlas_px(r, shared0_tex, 1.0f, 196.0f, 249.0f, 36.0f,
                          320.0f - bw * 0.5f, 92.0f, bw, bh, OMK4_RGBA(255, 255, 255, 255), false);
        } else if (shared0_tex && sim->announce_banner_id == 4) {
            /* Real bloody "FATALITY" sprite */
            float bw = 280.0f, bh = 54.0f;
            draw_atlas_px(r, shared0_tex, 1.0f, 156.0f, 192.0f, 37.0f,
                          320.0f - bw * 0.5f + 3.0f, 90.0f + 3.0f, bw, bh, OMK4_RGBA(0, 0, 0, 200), false);
            draw_atlas_px(r, shared0_tex, 1.0f, 156.0f, 192.0f, 37.0f,
                          320.0f - bw * 0.5f, 90.0f, bw, bh, OMK4_RGBA(255, 255, 255, 255), false);
        } else {
            uint32_t col = (sim->announce_banner_id == 4 || sim->announce_banner_id == 3)
                               ? OMK4_RGBA(248, 42, 32, 255)
                               : OMK4_RGBA(255, 232, 128, 255);
            draw_centered_text(r, 320.0f, 102.0f, 2.55f, col, announce);
        }
    }

    /* Retail "PUSH START" over the side no human has joined (mk4font_.geo
     * block 27 at retail (-135, -111) / (135, -111), shown 10 frames of every
     * 20; mk4decomp 0x477ED0, matches retail frames 830..1190). */
    if (sim->mode == OMK4_MODE_ARCADE && ((sim->frame / 10u) & 1u) == 0u) {
        for (int32_t slot = 0; slot < 2; slot++) {
            if (!sim->fighters[slot].is_cpu) continue;
            (void)draw_geo_sprite(r, &game->mk4font_geo, 27u, slot == 0 ? -135.0f : 135.0f,
                                  -111.0f, 1.0f, OMK4_RGBA(255, 255, 255, 255), false,
                                  OMK4_BLEND_ALPHA);
        }
    }
}

static void render_char_select_screen(Omk4Game *game)
{
    const Omk4SimState *sim = &game->sim;
    Omk4Renderer *r = game->renderer;

    /* 1. Atmospheric MK4 skull backdrop drawn edge-to-edge behind the 3D kombatants */
    omk4_renderer_begin_2d(r, 640.0f, 480.0f, false);
    if (game->skbgnd_geo.loaded && game->skbgnd_geo.tex_count > 0u && game->skbgnd_geo.textures[0]) {
        Omk4Rect uv_crop = { 0.0f, 0.0f, 0.775f, 0.815f };
        Omk4Rect left_dst = { 0.0f, 0.0f, 320.0f, 480.0f };
        Omk4Rect right_dst = { 320.0f, 0.0f, 320.0f, 480.0f };
        omk4_renderer_draw_sprite_2d(r, game->skbgnd_geo.textures[0], &uv_crop, left_dst,
                                     OMK4_RGBA(112, 92, 118, 255),
                                     false, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_draw_sprite_2d(r, game->skbgnd_geo.textures[0], &uv_crop, right_dst,
                                     OMK4_RGBA(112, 92, 118, 255),
                                     true, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(10, 6, 16, 128));
    } else {
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(14, 9, 20, 255));
    }
    omk4_renderer_end_2d(r);

    /* 2. 3D live fighter previews flanking the portrait grid with warm spotlighting */
    Omk4Camera3D cam = omk4_camera_default();
    cam.eye[0] = 0.0f; cam.eye[1] = 1.48f; cam.eye[2] = 5.35f;
    cam.target[0] = 0.0f; cam.target[1] = 1.02f; cam.target[2] = 0.0f;
    omk4_renderer_set_camera(r, &cam);

    Omk4LightEnv env = omk4_light_env_default();
    env.ambient[0] = 0.50f; env.ambient[1] = 0.46f; env.ambient[2] = 0.54f;
    env.dir_dir[0] = 0.25f; env.dir_dir[1] = 0.85f; env.dir_dir[2] = 0.55f;
    env.dir_color[0] = 1.0f; env.dir_color[1] = 0.94f; env.dir_color[2] = 0.86f;
    env.dir_intensity = 1.10f;
    env.point_lights[0].pos[0] = -2.3f; env.point_lights[0].pos[1] = 2.4f; env.point_lights[0].pos[2] = 1.8f;
    env.point_lights[0].radius = 5.5f;
    env.point_lights[0].color[0] = 0.65f; env.point_lights[0].color[1] = 1.0f; env.point_lights[0].color[2] = 0.72f;
    env.point_lights[0].intensity = 1.05f;
    env.point_lights[1].pos[0] = 2.3f; env.point_lights[1].pos[1] = 2.4f; env.point_lights[1].pos[2] = 1.8f;
    env.point_lights[1].radius = 5.5f;
    env.point_lights[1].color[0] = 1.0f; env.point_lights[1].color[1] = 0.62f; env.point_lights[1].color[2] = 0.55f;
    env.point_lights[1].intensity = 1.05f;
    env.point_light_count = 2;
    omk4_renderer_set_lighting(r, &env);

    float p1_pos[3] = { -2.22f, 0.05f, 0.15f };
    float p2_pos[3] = {  2.22f, 0.05f, 0.15f };
    float p1_glow[3] = { -2.22f, 0.18f, -0.05f };
    float p2_glow[3] = {  2.22f, 0.18f, -0.05f };
    if (game->vfx_glow_tex) {
        omk4_renderer_draw_billboard(r, p1_glow, 1.95f, 0.95f, 0.0f, game->vfx_glow_tex,
                                     OMK4_RGBA(60, 210, 95, 110), OMK4_BLEND_ADDITIVE);
        if (sim->mode != OMK4_MODE_ARCADE) {
            omk4_renderer_draw_billboard(r, p2_glow, 1.95f, 0.95f, 0.0f, game->vfx_glow_tex,
                                         OMK4_RGBA(225, 65, 55, 110), OMK4_BLEND_ADDITIVE);
        }
    }

    float sway = 0.16f * sinf((float)sim->frame * 0.025f);
    render_fighter_3d(game, sim->cs_cursor[0], sim->cs_costume[0], NULL, p1_pos, -0.32f + sway, 0.94f, false);
    if (sim->mode != OMK4_MODE_ARCADE) {
        render_fighter_3d(game, sim->cs_cursor[1], sim->cs_costume[1], NULL, p2_pos, 0.32f - sway, 0.94f, false);
    }

    /* 3. Framed 2D Character Select Grid & Gold-Trimmed Plaques */
    omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 60.0f, OMK4_RGBA(12, 6, 16, 224));
    omk4_renderer_draw_rect_2d(r, 0.0f, 60.0f, 640.0f, 2.0f, OMK4_RGBA(205, 165, 55, 220));
    draw_centered_text(r, 320.0f, 15.0f, 2.35f, OMK4_RGBA(255, 208, 48, 255),
                       sim->cs_stage_select ? "CHOOSE YOUR ARENA" : "CHOOSE YOUR FIGHTER");

    int32_t count = sim->cs_secrets_unlocked ? (int32_t)OMK4_FIGHTER_COUNT : 15;
    const int cols = 5;
    const float cell_w = 64.0f;
    const float cell_h = 68.0f;
    const float gap = 6.0f;
    const float grid_x = 320.0f - (cols * (cell_w + gap) - gap) * 0.5f;
    const float grid_y = 76.0f;

    /* Subtle obsidian backing behind portrait grid */
    int rows = (count + cols - 1) / cols;
    float grid_w = (float)cols * (cell_w + gap) - gap;
    float grid_h = (float)rows * (cell_h + gap) - gap;
    draw_beveled_panel(r, grid_x - 8.0f, grid_y - 8.0f, grid_w + 16.0f, grid_h + 16.0f,
                       OMK4_RGBA(12, 8, 18, 188), OMK4_RGBA(170, 136, 48, 195));

    static const char *const k_short_names[OMK4_FIGHTER_COUNT] = {
        "KAI", "RAIDEN", "SHINNOK", "LIU KANG", "REPTILE",
        "SCORPION", "JAX", "REIKO", "CAGE", "JAREK",
        "TANYA", "FUJIN", "SUB-ZERO", "QUAN CHI", "SONYA",
        "GORO", "NOOB", "MEAT"
    };

    for (int32_t i = 0; i < count; i++) {
        int col = i % cols;
        int row = i / cols;
        float x = grid_x + (float)col * (cell_w + gap);
        float y = grid_y + (float)row * (cell_h + gap);

        bool p1_here = (sim->cs_cursor[0] == i);
        bool p2_here = (sim->mode != OMK4_MODE_ARCADE && sim->cs_cursor[1] == i);

        uint32_t border = OMK4_RGBA(96, 84, 72, 220);
        if (p1_here && p2_here) border = OMK4_RGBA(255, 224, 52, 255);
        else if (p1_here) border = OMK4_RGBA(64, 242, 92, 255);
        else if (p2_here) border = OMK4_RGBA(248, 68, 64, 255);

        omk4_renderer_draw_rect_2d(r, x - 2.0f, y - 2.0f, cell_w + 4.0f, cell_h + 4.0f, border);
        omk4_renderer_draw_rect_2d(r, x, y, cell_w, cell_h, OMK4_RGBA(20, 14, 26, 240));

        /* Render real vs_*_ge.geo portrait texture if available in FILESYS.DAT! */
        Omk4GpuGeo *pg = ensure_portrait_geo(game, i);
        if (pg && pg->loaded && pg->tex_count > 0u && pg->textures[0]) {
            Omk4Rect dst = { x + 2.0f, y + 2.0f, cell_w - 4.0f, cell_h - 17.0f };
            omk4_renderer_draw_sprite_2d(r, pg->textures[0], NULL, dst,
                                         OMK4_RGBA(255, 255, 255, 255),
                                         false, false, OMK4_BLEND_OPAQUE);
        } else {
            const Omk4FighterCombatProfile *pr = omk4_fighter_combat_profile((Omk4FighterId)i);
            omk4_renderer_draw_rect_2d(r, x + 4.0f, y + 4.0f, cell_w - 8.0f, cell_h - 20.0f, pr->accent_rgba);
        }

        /* Dedicated dark name footer strip so labels never bleed over portraits */
        omk4_renderer_draw_rect_2d(r, x, y + cell_h - 14.0f, cell_w, 14.0f, OMK4_RGBA(12, 8, 16, 232));
        const char *label = (i >= 0 && i < (int32_t)OMK4_FIGHTER_COUNT) ? k_short_names[i] : "MK4";
        draw_centered_text(r, x + cell_w * 0.5f, y + cell_h - 11.0f, 0.85f,
                           (p1_here || p2_here) ? OMK4_RGBA(255, 240, 140, 255)
                                                : OMK4_RGBA(232, 222, 198, 245),
                           label);

        /* Compact non-overlapping corner pills for P1 / P2 */
        if (p1_here) {
            omk4_renderer_draw_rect_2d(r, x + 1.0f, y + 1.0f, 20.0f, 11.0f, OMK4_RGBA(12, 52, 20, 235));
            omk4_renderer_draw_text_2d(r, x + 3.0f, y + 2.5f, 0.90f, OMK4_RGBA(96, 255, 118, 255),
                                       sim->cs_confirmed[0] ? "1*" : "P1");
        }
        if (p2_here) {
            omk4_renderer_draw_rect_2d(r, x + cell_w - 21.0f, y + 1.0f, 20.0f, 11.0f, OMK4_RGBA(64, 14, 16, 235));
            omk4_renderer_draw_text_2d(r, x + cell_w - 19.0f, y + 2.5f, 0.90f, OMK4_RGBA(255, 102, 96, 255),
                                       sim->cs_confirmed[1] ? "2*" : "P2");
        }
    }

    /* Gold-trimmed Fighter Name & Weapon Plaques */
    const Omk4FighterInfo *f1 = omk4_fighter_by_id((Omk4FighterId)sim->cs_cursor[0]);
    const Omk4FighterCombatProfile *pr1 = omk4_fighter_combat_profile((Omk4FighterId)sim->cs_cursor[0]);
    draw_beveled_panel(r, 12.0f, 366.0f, 168.0f, 52.0f,
                       OMK4_RGBA(12, 18, 14, 232), OMK4_RGBA(90, 225, 112, 225));
    omk4_renderer_draw_rect_2d(r, 12.0f, 366.0f, 4.0f, 52.0f, OMK4_RGBA(70, 240, 96, 255));
    omk4_renderer_draw_text_2d(r, 23.0f, 375.0f, 1.45f, OMK4_RGBA(110, 255, 128, 255),
                               (f1 && f1->display_name) ? f1->display_name : "P1");
    omk4_renderer_draw_text_2d(r, 23.0f, 397.0f, 0.95f, OMK4_RGBA(230, 216, 182, 240), pr1->weapon_name);

    if (sim->mode != OMK4_MODE_ARCADE) {
        const Omk4FighterInfo *f2 = omk4_fighter_by_id((Omk4FighterId)sim->cs_cursor[1]);
        const Omk4FighterCombatProfile *pr2 = omk4_fighter_combat_profile((Omk4FighterId)sim->cs_cursor[1]);
        draw_beveled_panel(r, 460.0f, 366.0f, 168.0f, 52.0f,
                           OMK4_RGBA(20, 10, 14, 232), OMK4_RGBA(238, 84, 78, 225));
        omk4_renderer_draw_rect_2d(r, 624.0f, 366.0f, 4.0f, 52.0f, OMK4_RGBA(248, 72, 66, 255));
        omk4_renderer_draw_text_2d(r, 470.0f, 375.0f, 1.45f, OMK4_RGBA(255, 108, 102, 255),
                                   (f2 && f2->display_name) ? f2->display_name : "P2");
        omk4_renderer_draw_text_2d(r, 470.0f, 397.0f, 0.95f, OMK4_RGBA(230, 216, 182, 240), pr2->weapon_name);
    }

    if (sim->cs_stage_select) {
        const Omk4StageInfo *si = omk4_stage_by_id((Omk4StageId)sim->selected_stage);
        draw_beveled_panel(r, 150.0f, 358.0f, 340.0f, 60.0f,
                           OMK4_RGBA(24, 10, 16, 242), OMK4_RGBA(224, 178, 56, 235));
        draw_centered_text(r, 320.0f, 368.0f, 1.25f, OMK4_RGBA(255, 208, 65, 255), "ARENA SELECT (< / >)");
        draw_centered_text(r, 320.0f, 390.0f, 1.75f, OMK4_RGBA(255, 255, 255, 255),
                           (si && si->display_name) ? si->display_name : "THE TOMB");
    }

    omk4_renderer_draw_rect_2d(r, 0.0f, 438.0f, 640.0f, 42.0f, OMK4_RGBA(10, 6, 14, 210));
    omk4_renderer_draw_rect_2d(r, 0.0f, 438.0f, 640.0f, 1.0f, OMK4_RGBA(186, 150, 54, 165));
    draw_centered_text(r, 320.0f, 452.0f, 1.00f, OMK4_RGBA(225, 210, 175, 235),
                       "HP/START: CONFIRM   RUN: COSTUME   BLK: HIDDEN KOMBATANTS   F7: GRAPHICS");
    omk4_renderer_end_2d(r);
}

/* ---- Interactive Graphics & RTX Settings Panel (F7) ---- */

#define OMK4_GFX_MENU_ROWS 13

typedef struct Omk4ResPreset {
    uint32_t    w;
    uint32_t    h;
    const char *label;
} Omk4ResPreset;

static const Omk4ResPreset k_res_presets[4] = {
    { 1280u,  720u, "1280x720 (720P)" },
    { 1920u, 1080u, "1920x1080 (1080P)" },
    { 2560u, 1440u, "2560x1440 (1440P)" },
    { 3840u, 2160u, "3840x2160 (4K UHD)" }
};

static int find_res_preset_idx(uint32_t w, uint32_t h)
{
    for (int i = 0; i < 4; i++) {
        if (k_res_presets[i].w == w && k_res_presets[i].h == h) return i;
    }
    return 1; /* Default 1080p */
}

static void apply_graphics_row_step(Omk4Game *game, int row, int dir)
{
    if (!game || !game->renderer) return;
    Omk4VideoConfig *v = &game->cfg.video;
    Omk4GpuInfo gpu;
    omk4_renderer_get_gpu_info(game->renderer, &gpu);
    int max_msaa = (gpu.max_msaa_samples >= 8) ? 8 : ((gpu.max_msaa_samples >= 4) ? 4 : ((gpu.max_msaa_samples >= 2) ? 2 : 0));
    int max_af = (gpu.max_anisotropy >= 16) ? 16 : ((gpu.max_anisotropy >= 8) ? 8 : ((gpu.max_anisotropy >= 4) ? 4 : 1));

    switch (row) {
    case 0: { /* Render Mode */
        int cur = (int)omk4_renderer_get_mode(game->renderer);
        int nxt = (cur + dir + 3) % 3;
        omk4_renderer_set_mode(game->renderer, (Omk4RenderMode)nxt);
        game->sim.options.video_mode = nxt;
        v->mode = (nxt == 2) ? OMK4_VIDEO_ENHANCED_16_9 : OMK4_VIDEO_CLASSIC_4_3;
        break;
    }
    case 1: { /* Output Resolution */
        int cur = find_res_preset_idx(v->width, v->height);
        int nxt = (cur + dir + 4) % 4;
        v->width = k_res_presets[nxt].w;
        v->height = k_res_presets[nxt].h;
        if (game->platform && !v->fullscreen) {
            (void)omk4_platform_set_window_size(game->platform, (int)v->width, (int)v->height);
            int dw = (int)v->width, dh = (int)v->height;
            omk4_platform_get_drawable_size(game->platform, &dw, &dh);
            if (dw > 0 && dh > 0) omk4_renderer_resize(game->renderer, dw, dh);
        }
        break;
    }
    case 2: /* Fullscreen */
        v->fullscreen = !v->fullscreen;
        if (game->platform) {
            (void)omk4_platform_set_fullscreen(game->platform, v->fullscreen);
            int dw = (int)v->width, dh = (int)v->height;
            omk4_platform_get_drawable_size(game->platform, &dw, &dh);
            if (dw > 0 && dh > 0) omk4_renderer_resize(game->renderer, dw, dh);
        }
        break;
    case 3: { /* Internal Render Scale (SSAA) */
        static const uint32_t k_scales[4] = { 100u, 125u, 150u, 200u };
        int cur = 0;
        for (int i = 0; i < 4; i++) { if (k_scales[i] == v->render_scale_pct) { cur = i; break; } }
        int nxt = (cur + dir + 4) % 4;
        v->render_scale_pct = k_scales[nxt];
        omk4_renderer_set_render_scale(game->renderer, (int)v->render_scale_pct);
        break;
    }
    case 4: { /* Hardware MSAA */
        static const uint32_t k_msaa[4] = { 0u, 2u, 4u, 8u };
        int cur = 0;
        for (int i = 0; i < 4; i++) { if (k_msaa[i] == v->msaa_samples) { cur = i; break; } }
        for (int tries = 0; tries < 4; tries++) {
            cur = (cur + dir + 4) % 4;
            if ((int)k_msaa[cur] <= max_msaa) break;
        }
        v->msaa_samples = k_msaa[cur];
        omk4_renderer_set_msaa(game->renderer, (int)v->msaa_samples);
        break;
    }
    case 5: /* Post-process FXAA 3.11 */
        v->fxaa = !v->fxaa;
        omk4_renderer_set_fxaa(game->renderer, v->fxaa);
        break;
    case 6: { /* Anisotropic Filtering */
        static const uint32_t k_af[5] = { 1u, 2u, 4u, 8u, 16u };
        int cur = 4;
        for (int i = 0; i < 5; i++) { if (k_af[i] == v->anisotropy) { cur = i; break; } }
        for (int tries = 0; tries < 5; tries++) {
            cur = (cur + dir + 5) % 5;
            if ((int)k_af[cur] <= max_af) break;
        }
        v->anisotropy = k_af[cur];
        omk4_renderer_set_anisotropy(game->renderer, (int)v->anisotropy);
        break;
    }
    case 7: /* Enhanced 3D Lighting */
        v->enhanced_lighting = !v->enhanced_lighting;
        omk4_renderer_set_enhanced_lighting(game->renderer, v->enhanced_lighting);
        break;
    case 8: /* HDR Bloom */
        v->bloom = !v->bloom;
        omk4_renderer_set_bloom(game->renderer, v->bloom);
        break;
    case 9: { /* CAS Sharpening */
        static const uint32_t k_sharp[6] = { 0u, 20u, 35u, 50u, 75u, 100u };
        int cur = 2;
        for (int i = 0; i < 6; i++) {
            if (k_sharp[i] == v->sharpen_pct) { cur = i; break; }
            if (v->sharpen_pct < k_sharp[i]) { cur = i; break; }
        }
        int nxt = (cur + dir + 6) % 6;
        v->sharpen_pct = k_sharp[nxt];
        omk4_renderer_set_sharpen(game->renderer, (float)v->sharpen_pct / 100.0f);
        break;
    }
    case 10: /* GPU 1998 Texture Micro-Sharpen */
        v->texture_upscale = !v->texture_upscale;
        omk4_renderer_set_texture_upscale(game->renderer, v->texture_upscale);
        break;
    case 11: { /* VSync Mode */
        int cur = (int)v->vsync_mode;
        int nxt = (cur + dir + 3) % 3;
        v->vsync_mode = (Omk4VsyncMode)nxt;
        v->vsync = (nxt != (int)OMK4_VSYNC_OFF);
        if (game->platform) {
            (void)omk4_platform_set_vsync_mode(game->platform, nxt);
        }
        break;
    }
    case 12: /* Low-Latency 1-Frame GPU Fence */
        v->low_latency_sync = !v->low_latency_sync;
        omk4_renderer_set_low_latency_sync(game->renderer, v->low_latency_sync);
        break;
    default:
        break;
    }

    save_game_config(game);
}

static void update_graphics_menu(Omk4Game *game)
{
    if (!game || !game->graphics_menu_open) return;

    uint32_t mcur = game->input ? omk4_input_get_menu_mask(game->input) : 0u;
    uint32_t medge = mcur & ~game->prev_gfx_menu_mask;
    game->prev_gfx_menu_mask = mcur;

    if (game->input) {
        float mx = 0.0f, my = 0.0f;
        uint32_t mbtn = 0u;
        omk4_input_get_mouse(game->input, &mx, &my, &mbtn);
        bool left_click = ((mbtn & 1u) != 0u) && ((game->prev_mouse_buttons & 1u) == 0u);
        bool right_click = ((mbtn & 4u) != 0u) && ((game->prev_mouse_buttons & 4u) == 0u);
        game->prev_mouse_buttons = mbtn;

        float vx = 0.0f, vy = 0.0f;
        if (map_window_mouse_to_virtual_640x480(game, mx, my, &vx, &vy)) {
            for (int i = 0; i < OMK4_GFX_MENU_ROWS; i++) {
                float ry = 114.0f + (float)i * 23.0f;
                if (vx >= 48.0f && vx <= 592.0f && vy >= ry && vy <= ry + 21.0f) {
                    game->graphics_menu_cursor = i;
                    if (left_click) {
                        apply_graphics_row_step(game, i, (vx < 430.0f) ? 1 : ((vx < 510.0f) ? -1 : 1));
                        return;
                    }
                    if (right_click) {
                        apply_graphics_row_step(game, i, -1);
                        return;
                    }
                }
            }
            if (left_click && vx >= 192.0f && vx <= 448.0f && vy >= 424.0f && vy <= 452.0f) {
                game->graphics_menu_open = false;
                return;
            }
        }
    }

    if (medge & OMK4_MENU_UP) {
        game->graphics_menu_cursor = (game->graphics_menu_cursor + OMK4_GFX_MENU_ROWS - 1) % OMK4_GFX_MENU_ROWS;
    } else if (medge & OMK4_MENU_DOWN) {
        game->graphics_menu_cursor = (game->graphics_menu_cursor + 1) % OMK4_GFX_MENU_ROWS;
    } else if (medge & OMK4_MENU_LEFT) {
        apply_graphics_row_step(game, game->graphics_menu_cursor, -1);
    } else if ((medge & OMK4_MENU_RIGHT) || (medge & OMK4_MENU_CONFIRM)) {
        apply_graphics_row_step(game, game->graphics_menu_cursor, 1);
    } else if (medge & OMK4_MENU_CANCEL) {
        game->graphics_menu_open = false;
    }
}

static void render_graphics_menu(Omk4Game *game)
{
    Omk4Renderer *r = game->renderer;
    if (!r) return;
    const Omk4VideoConfig *v = &game->cfg.video;

    Omk4GpuInfo gpu;
    omk4_renderer_get_gpu_info(r, &gpu);
    uint32_t tex_tot = 0u, tex_ovr = 0u, pack_files = 0u;
    omk4_renderer_get_pack_stats(r, &tex_tot, &tex_ovr, &pack_files);
    int iw = 0, ih = 0;
    omk4_renderer_get_internal_size(r, &iw, &ih);

    omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
    draw_menu_backdrop(game);
    omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(8, 6, 14, 208));

    /* Header */
    draw_centered_text(r, 320.0f, 12.0f, 2.05f, OMK4_RGBA(255, 205, 45, 255),
                       "GRAPHICS & RTX ENHANCEMENTS");
    draw_centered_text(r, 320.0f, 38.0f, 0.90f, OMK4_RGBA(198, 224, 240, 235),
                       "LIVE GPU PIPELINE   |   CHANGES APPLY IMMEDIATELY & SAVE TO OPENMK4.CFG");

    /* Live GPU Telemetry Card */
    uint32_t gpu_accent = gpu.is_nvidia ? OMK4_RGBA(118, 225, 36, 255) : OMK4_RGBA(80, 200, 255, 255);
    draw_beveled_panel(r, 42.0f, 54.0f, 556.0f, 48.0f,
                       OMK4_RGBA(14, 12, 22, 242), OMK4_RGBA(198, 162, 54, 215));
    omk4_renderer_draw_rect_2d(r, 42.0f, 54.0f, 5.0f, 48.0f, gpu_accent);

    char gpu_short[40];
    truncate_middle(gpu.renderer[0] ? gpu.renderer : "OpenGL 3.3 GPU", gpu_short, sizeof(gpu_short), 36u);
    char gl_short[16] = "3.3";
    if (gpu.gl_version[0]) {
        size_t gl_n = 0u;
        while (gpu.gl_version[gl_n] && gpu.gl_version[gl_n] != ' ' && gl_n < sizeof(gl_short) - 1u) {
            gl_short[gl_n] = gpu.gl_version[gl_n];
            gl_n++;
        }
        gl_short[gl_n] = '\0';
    }
    char gline1[128];
    snprintf(gline1, sizeof(gline1), "GPU: %s  |  GL %s", gpu_short, gl_short);
    omk4_renderer_draw_text_2d(r, 56.0f, 62.0f, 0.95f, gpu_accent, gline1);

    char gline2[128];
    if (gpu.is_nvidia && gpu.vram_total_mb > 0u) {
        snprintf(gline2, sizeof(gline2),
                 "VRAM: %u/%u MB  |  INTERNAL: %dx%d  |  MAX %dx MSAA / %dx AF  |  PACK: %u/%u",
                 gpu.vram_avail_mb, gpu.vram_total_mb, iw, ih,
                 gpu.max_msaa_samples, gpu.max_anisotropy, tex_ovr, tex_tot);
    } else {
        snprintf(gline2, sizeof(gline2),
                 "INTERNAL: %dx%d  |  MAX %dx MSAA / %dx AF  |  HDR:%s  |  PACK: %u/%u",
                 iw, ih, gpu.max_msaa_samples, gpu.max_anisotropy,
                 gpu.has_hdr_fbo ? "16F" : "8B", tex_ovr, tex_tot);
    }
    omk4_renderer_draw_text_2d(r, 56.0f, 82.0f, 0.85f, OMK4_RGBA(224, 228, 236, 240), gline2);

    /* Settings Table */
    draw_beveled_panel(r, 42.0f, 108.0f, 556.0f, 308.0f,
                       OMK4_RGBA(12, 9, 18, 232), OMK4_RGBA(175, 142, 48, 185));

    static const char *const k_labels[OMK4_GFX_MENU_ROWS] = {
        "RENDER MODE",
        "OUTPUT RESOLUTION",
        "DISPLAY MODE",
        "INTERNAL RENDER SCALE (SSAA)",
        "HARDWARE MSAA",
        "FXAA 3.11 ANTI-ALIASING",
        "ANISOTROPIC FILTERING",
        "ENHANCED 3D LIGHTING",
        "HDR BLOOM (FLAMES / FX)",
        "CAS SHARPENING",
        "GPU 1998 TEXTURE SHARPEN",
        "VSYNC MODE",
        "LOW-LATENCY 1-FRAME FENCE"
    };
    static const char *const k_modes[3] = { "CLASSIC 4:3 (320P)", "GLIDE 4:3 (480P)", "ENHANCED 16:9 HD" };
    static const char *const k_vsyncs[3] = { "OFF (UNLIMITED)", "ON (SYNCED)", "ADAPTIVE (G-SYNC)" };

    char vals[OMK4_GFX_MENU_ROWS][48];
    int cur_mode = (int)omk4_renderer_get_mode(r);
    snprintf(vals[0], sizeof(vals[0]), "%s", k_modes[cur_mode % 3]);
    int ridx = find_res_preset_idx(v->width, v->height);
    if (k_res_presets[ridx].w == v->width && k_res_presets[ridx].h == v->height) {
        snprintf(vals[1], sizeof(vals[1]), "%s", k_res_presets[ridx].label);
    } else {
        snprintf(vals[1], sizeof(vals[1]), "%ux%u (CUSTOM)", v->width, v->height);
    }
    snprintf(vals[2], sizeof(vals[2]), "%s", v->fullscreen ? "BORDERLESS FULLSCREEN" : "WINDOWED");
    snprintf(vals[3], sizeof(vals[3]), "%u%% (%dx%d)", v->render_scale_pct, iw, ih);
    if (v->msaa_samples == 0u) snprintf(vals[4], sizeof(vals[4]), "OFF");
    else snprintf(vals[4], sizeof(vals[4]), "%uX MSAA (ACTIVE %dX)", v->msaa_samples, omk4_renderer_get_msaa(r));
    snprintf(vals[5], sizeof(vals[5]), "%s", v->fxaa ? "ON (HIGH QUALITY)" : "OFF");
    snprintf(vals[6], sizeof(vals[6]), "%uX TRILINEAR", v->anisotropy);
    snprintf(vals[7], sizeof(vals[7]), "%s", v->enhanced_lighting ? "ON (SMOOTH + RIM)" : "CLASSIC GOURAUD");
    snprintf(vals[8], sizeof(vals[8]), "%s", v->bloom ? "ON (RGBA16F HDR)" : "OFF");
    if (v->sharpen_pct == 0u) snprintf(vals[9], sizeof(vals[9]), "OFF");
    else snprintf(vals[9], sizeof(vals[9]), "%u%%", v->sharpen_pct);
    snprintf(vals[10], sizeof(vals[10]), "%s", v->texture_upscale ? "ON (EDGE-AWARE)" : "OFF");
    snprintf(vals[11], sizeof(vals[11]), "%s", k_vsyncs[(int)v->vsync_mode % 3]);
    snprintf(vals[12], sizeof(vals[12]), "%s", v->low_latency_sync ? "ON (RTX LOW-LAG)" : "OFF");

    for (int i = 0; i < OMK4_GFX_MENU_ROWS; i++) {
        bool sel = (game->graphics_menu_cursor == i);
        float ry = 114.0f + (float)i * 23.0f;
        if (sel) {
            omk4_renderer_draw_rect_2d(r, 48.0f, ry, 544.0f, 21.0f, OMK4_RGBA(158, 30, 24, 232));
            omk4_renderer_draw_rect_2d(r, 48.0f, ry, 4.0f, 21.0f, OMK4_RGBA(255, 220, 68, 255));
        } else if ((i & 1) == 0) {
            omk4_renderer_draw_rect_2d(r, 48.0f, ry, 544.0f, 21.0f, OMK4_RGBA(22, 16, 30, 115));
        }
        omk4_renderer_draw_text_2d(r, 60.0f, ry + 5.5f, 1.00f,
                                   sel ? OMK4_RGBA(255, 242, 148, 255) : OMK4_RGBA(222, 216, 208, 240),
                                   k_labels[i]);
        char vbuf[64];
        snprintf(vbuf, sizeof(vbuf), "< %.47s >", vals[i]);
        float vw = (float)strlen(vbuf) * 6.5f * 0.95f;
        omk4_renderer_draw_text_2d(r, 582.0f - vw, ry + 5.5f, 0.95f,
                                   sel ? OMK4_RGBA(135, 255, 160, 255) : OMK4_RGBA(170, 224, 255, 240),
                                   vbuf);
    }

    /* Close pill + Footer */
    draw_beveled_panel(r, 192.0f, 424.0f, 256.0f, 26.0f,
                       OMK4_RGBA(20, 44, 26, 238), OMK4_RGBA(95, 235, 120, 230));
    draw_centered_text(r, 320.0f, 432.0f, 1.05f, OMK4_RGBA(225, 255, 228, 255), "APPLY & CLOSE [ESC / F7]");
    draw_centered_text(r, 320.0f, 460.0f, 0.90f, OMK4_RGBA(210, 200, 175, 220),
                       "UP/DOWN: SELECT   LEFT/RIGHT/CLICK: ADJUST   F7 / ESC: RETURN TO GAME");
    omk4_renderer_end_2d(r);
}

static void render_frame(Omk4Game *game)
{
    Omk4Renderer *r = game->renderer;
    const Omk4SimState *sim = &game->sim;
    if (!r) return;

    float darken = (sim->screen == OMK4_SCREEN_FIGHT || sim->screen == OMK4_SCREEN_PAUSE)
                       ? OMK4_FP_TO_F(sim->sky_darken_fp) : 0.0f;
    float bg_r = 0.05f;
    float bg_g = 0.03f;
    float bg_b = 0.08f;
    if (sim->screen == OMK4_SCREEN_FIGHT || sim->screen == OMK4_SCREEN_PAUSE) {
        const Omk4StageMood *mood = get_stage_mood(sim->selected_stage);
        float dm = 1.0f - 0.82f * darken;
        bg_r = mood->sky_rgb[0] * dm;
        bg_g = mood->sky_rgb[1] * dm;
        bg_b = mood->sky_rgb[2] * dm;
    }
    omk4_renderer_begin_frame(r, bg_r, bg_g, bg_b, 1.0f);

    if (game->asset_setup_open) {
        render_asset_setup_screen(game);
        omk4_renderer_end_frame(r);
        omk4_platform_swap_buffers(game->platform);
        game->frames_rendered++;
        return;
    }

    if (game->graphics_menu_open) {
        render_graphics_menu(game);
        omk4_renderer_end_frame(r);
        omk4_platform_swap_buffers(game->platform);
        game->frames_rendered++;
        return;
    }

    switch ((Omk4Screen)sim->screen) {
    case OMK4_SCREEN_BOOT_MOVIE:
    case OMK4_SCREEN_ENDING:
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        if (game->ecm_open && game->movie_tex) {
            Omk4Rect dst = { 0.0f, 0.0f, 640.0f, 480.0f };
            omk4_renderer_draw_sprite_2d(r, game->movie_tex, NULL, dst,
                                         OMK4_RGBA(255, 255, 255, 255),
                                         false, false, OMK4_BLEND_OPAQUE);
        } else {
            draw_menu_backdrop(game);
            draw_centered_text(r, 320.0f, 210.0f, 2.2f, OMK4_RGBA(255, 205, 55, 255),
                               sim->movie_filename[0] ? sim->movie_filename : "OPENMK4");
        }
        if (sim->screen == OMK4_SCREEN_ENDING) {
            draw_centered_text(r, 320.0f, 24.0f, 2.0f, OMK4_RGBA(255, 215, 50, 255),
                               "CHAMPION OF MORTAL KOMBAT");
        }
        draw_centered_text(r, 320.0f, 452.0f, 1.1f, OMK4_RGBA(210, 210, 210, 180),
                           "PRESS START / ENTER TO SKIP");
        omk4_renderer_end_2d(r);
        break;

    case OMK4_SCREEN_ATTRACT:
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        omk4_renderer_end_2d(r);
        render_rotating_3d_logo(game, 0.35f, 1.15f);
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_centered_text(r, 320.0f, 42.0f, 3.0f, OMK4_RGBA(255, 195, 40, 255), "MORTAL KOMBAT 4");
        draw_centered_text(r, 320.0f, 84.0f, 1.3f, OMK4_RGBA(220, 75, 45, 255), "OPENMK4 64-BIT ENGINE");
        if (((sim->frame / 25u) & 1u) == 0u) {
            draw_centered_text(r, 320.0f, 392.0f, 2.0f, OMK4_RGBA(255, 235, 130, 255),
                               "PRESS START TO BEGIN");
        }
        draw_centered_text(r, 320.0f, 444.0f, 1.0f, OMK4_RGBA(190, 180, 170, 200),
                           "REAL CD ASSETS  |  SDL3 + OPENGL 3.3  |  UDP ROLLBACK NETCODE");
        omk4_renderer_end_2d(r);
        break;

    case OMK4_SCREEN_MAIN_MENU: {
        static const char *const k_items[7] = {
            "ARCADE", "2P VERSUS", "PRACTICE", "ONLINE ROLLBACK",
            "OPTIONS", "MOVIE THEATER", "EXIT GAME"
        };
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        draw_centered_text(r, 320.0f, 42.0f, 3.0f, OMK4_RGBA(255, 195, 40, 255), "MORTAL KOMBAT 4");
        draw_centered_text(r, 320.0f, 84.0f, 1.25f, OMK4_RGBA(225, 85, 55, 255), "OPENMK4 64-BIT ENGINE");
        /* Subtle gold border framing the center menu panel */
        omk4_renderer_draw_rect_2d(r, 168.0f, 140.0f, 304.0f, 2.0f, OMK4_RGBA(205, 165, 55, 200));
        omk4_renderer_draw_rect_2d(r, 168.0f, 416.0f, 304.0f, 2.0f, OMK4_RGBA(205, 165, 55, 200));
        for (int i = 0; i < 7; i++) {
            bool sel = (sim->main_menu_cursor == i);
            float y = 160.0f + (float)i * 35.0f;
            if (sel) {
                omk4_renderer_draw_rect_2d(r, 182.0f, y - 5.0f, 276.0f, 28.0f, OMK4_RGBA(165, 28, 22, 225));
            }
            draw_centered_text(r, 320.0f, y, sel ? 1.9f : 1.6f,
                               sel ? OMK4_RGBA(255, 230, 75, 255) : OMK4_RGBA(230, 222, 212, 245),
                               k_items[i]);
        }
        draw_centered_text(r, 320.0f, 444.0f, 0.90f, OMK4_RGBA(215, 205, 180, 225),
                           "ENTER: SELECT   F2: VIDEO   F6: ASSETS   F7: GRAPHICS & RTX");
        omk4_renderer_end_2d(r);
        break;
    }

    case OMK4_SCREEN_CHAR_SELECT:
        render_char_select_screen(game);
        break;

    case OMK4_SCREEN_TOWER: {
        static const char *const k_tiers[3] = { "NOVICE", "WARRIOR", "MASTER" };
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        draw_centered_text(r, 320.0f, 26.0f, 2.4f, OMK4_RGBA(255, 205, 45, 255), "KOMBAT TOWER");
        char tbuf[64];
        snprintf(tbuf, sizeof(tbuf), "DESTINY: %s   |   SCORE: %d",
                 k_tiers[sim->tower_tier % 3], sim->arcade_score);
        draw_centered_text(r, 320.0f, 64.0f, 1.3f, OMK4_RGBA(230, 120, 65, 255), tbuf);

        for (int32_t i = (int32_t)OMK4_SIM_TOWER_STAGES - 1; i >= 0; i--) {
            float y = 104.0f + (float)((int32_t)OMK4_SIM_TOWER_STAGES - 1 - i) * 46.0f;
            bool cur = (i == sim->tower_index);
            bool done = (i < sim->tower_index);
            uint32_t bg = cur ? OMK4_RGBA(175, 35, 25, 235)
                        : (done ? OMK4_RGBA(35, 65, 35, 190) : OMK4_RGBA(26, 20, 32, 215));
            omk4_renderer_draw_rect_2d(r, 170.0f, y, 300.0f, 38.0f, bg);
            const Omk4FighterInfo *fi = omk4_fighter_by_id((Omk4FighterId)sim->tower_opponents[i]);
            char row[64];
            snprintf(row, sizeof(row), "%d. %s%s", i + 1,
                     (fi && fi->display_name) ? fi->display_name : "OPPONENT",
                     done ? "  [DEFEATED]" : (cur ? "  <-- NEXT" : ""));
            draw_centered_text(r, 320.0f, y + 11.0f, 1.4f,
                               cur ? OMK4_RGBA(255, 235, 80, 255) : OMK4_RGBA(230, 220, 210, 235),
                               row);
        }
        draw_centered_text(r, 320.0f, 442.0f, 1.1f, OMK4_RGBA(220, 210, 180, 220),
                           "PRESS START TO FIGHT");
        omk4_renderer_end_2d(r);
        break;
    }

    case OMK4_SCREEN_VS_SCREEN: {
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        Omk4GpuGeo *p1g = ensure_portrait_geo(game, sim->cs_cursor[0]);
        int32_t p2_id = (sim->mode == OMK4_MODE_ARCADE)
                            ? sim->tower_opponents[sim->tower_index]
                            : sim->cs_cursor[1];
        Omk4GpuGeo *p2g = ensure_portrait_geo(game, p2_id);
        if (p1g && p1g->loaded && p1g->tex_count > 0u) {
            Omk4Rect d1 = { 40.0f, 90.0f, 210.0f, 240.0f };
            omk4_renderer_draw_sprite_2d(r, p1g->textures[0], NULL, d1,
                                         OMK4_RGBA(255, 255, 255, 255), false, false, OMK4_BLEND_OPAQUE);
        }
        if (p2g && p2g->loaded && p2g->tex_count > 0u) {
            Omk4Rect d2 = { 390.0f, 90.0f, 210.0f, 240.0f };
            omk4_renderer_draw_sprite_2d(r, p2g->textures[0], NULL, d2,
                                         OMK4_RGBA(255, 255, 255, 255), true, false, OMK4_BLEND_OPAQUE);
        }
        draw_centered_text(r, 320.0f, 180.0f, 4.0f, OMK4_RGBA(255, 195, 35, 255), "VS");
        const Omk4FighterInfo *fi1 = omk4_fighter_by_id((Omk4FighterId)sim->cs_cursor[0]);
        const Omk4FighterInfo *fi2 = omk4_fighter_by_id((Omk4FighterId)p2_id);
        draw_centered_text(r, 145.0f, 344.0f, 1.8f, OMK4_RGBA(255, 240, 190, 255),
                           (fi1 && fi1->display_name) ? fi1->display_name : "P1");
        draw_centered_text(r, 495.0f, 344.0f, 1.8f, OMK4_RGBA(255, 240, 190, 255),
                           (fi2 && fi2->display_name) ? fi2->display_name : "P2");

        /* Kombat Kodes 6-box bar */
        draw_centered_text(r, 320.0f, 386.0f, 1.1f, OMK4_RGBA(210, 195, 160, 220), "KOMBAT KODES");
        for (int k = 0; k < (int)OMK4_SIM_KOMBAT_KODE_SLOTS; k++) {
            float kx = 188.0f + (float)k * 44.0f;
            omk4_renderer_draw_rect_2d(r, kx, 404.0f, 36.0f, 36.0f, OMK4_RGBA(28, 18, 34, 240));
            char kb[8];
            snprintf(kb, sizeof(kb), "%d", sim->kombat_kodes[k]);
            draw_centered_text(r, kx + 18.0f, 413.0f, 1.8f, OMK4_RGBA(255, 220, 60, 255), kb);
        }
        omk4_renderer_end_2d(r);
        break;
    }

    case OMK4_SCREEN_FIGHT:
        render_fight_scene_3d(game);
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        render_fight_hud_2d(game);
        omk4_renderer_end_2d(r);
        break;

    case OMK4_SCREEN_PAUSE:
        render_fight_scene_3d(game);
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        render_fight_hud_2d(game);
        omk4_renderer_draw_rect_2d(r, 0.0f, 0.0f, 640.0f, 480.0f, OMK4_RGBA(6, 4, 10, 165));
        if (sim->pause_show_movelist) {
            const Omk4FighterInfo *fi = omk4_fighter_by_id((Omk4FighterId)sim->fighters[0].fighter_id);
            const Omk4FighterCombatProfile *pr = omk4_fighter_combat_profile((Omk4FighterId)sim->fighters[0].fighter_id);
            omk4_renderer_draw_rect_2d(r, 90.0f, 84.0f, 460.0f, 310.0f, OMK4_RGBA(16, 10, 20, 240));
            draw_centered_text(r, 320.0f, 102.0f, 2.0f, OMK4_RGBA(255, 205, 50, 255),
                               (fi && fi->display_name) ? fi->display_name : "MOVES LIST");
            char line[96];
            snprintf(line, sizeof(line), "%s : %s", pr->specials[0].name, pr->specials[0].cmd_hint);
            draw_centered_text(r, 320.0f, 152.0f, 1.4f, OMK4_RGBA(255, 240, 200, 255), line);
            snprintf(line, sizeof(line), "%s : %s", pr->specials[1].name, pr->specials[1].cmd_hint);
            draw_centered_text(r, 320.0f, 184.0f, 1.4f, OMK4_RGBA(255, 240, 200, 255), line);
            snprintf(line, sizeof(line), "WEAPON (%s) : WEAPON KEY", pr->weapon_name);
            draw_centered_text(r, 320.0f, 216.0f, 1.4f, pr->weapon_color_rgba, line);
            snprintf(line, sizeof(line), "FATALITY (%s) : BLK+HP / THROW", pr->fatality.name);
            draw_centered_text(r, 320.0f, 248.0f, 1.4f, OMK4_RGBA(255, 80, 60, 255), line);
            draw_centered_text(r, 320.0f, 290.0f, 1.2f, OMK4_RGBA(200, 210, 230, 235),
                               "UPPERCUT: D+HP  |  SWEEP: B+LK  |  SIDESTEP: RUN+UP/DOWN");
            draw_centered_text(r, 320.0f, 354.0f, 1.2f, OMK4_RGBA(255, 210, 80, 235),
                               "PRESS START OR SELECT TO CLOSE");
        } else {
            static const char *const k_pause[5] = {
                "CONTINUE MATCH", "MOVES LIST", "OPTIONS", "CHARACTER SELECT", "MAIN MENU"
            };
            omk4_renderer_draw_rect_2d(r, 170.0f, 120.0f, 300.0f, 240.0f, OMK4_RGBA(16, 10, 20, 235));
            draw_centered_text(r, 320.0f, 136.0f, 2.2f, OMK4_RGBA(255, 205, 50, 255), "PAUSED");
            for (int i = 0; i < 5; i++) {
                bool sel = (sim->pause_cursor == i);
                float y = 186.0f + (float)i * 32.0f;
                if (sel) omk4_renderer_draw_rect_2d(r, 184.0f, y - 4.0f, 272.0f, 26.0f, OMK4_RGBA(165, 30, 25, 220));
                draw_centered_text(r, 320.0f, y, 1.5f,
                                   sel ? OMK4_RGBA(255, 235, 80, 255) : OMK4_RGBA(225, 215, 205, 235),
                                   k_pause[i]);
            }
        }
        omk4_renderer_end_2d(r);
        break;

    case OMK4_SCREEN_OPTIONS: {
        static const char *const k_vmodes[3] = { "CLASSIC 4:3 (320x240)", "GLIDE 4:3 (640x480)", "ENHANCED 16:9 HD" };
        static const char *const k_diffs[6] = { "VERY EASY", "EASY", "MEDIUM", "HARD", "VERY HARD", "ULTIMATE" };
        char rows[10][64];
        snprintf(rows[0], sizeof(rows[0]), "VIDEO MODE: %s", k_vmodes[sim->options.video_mode % 3]);
        snprintf(rows[1], sizeof(rows[1]), "SCANLINES: %s", sim->options.scanlines ? "ON" : "OFF");
        snprintf(rows[2], sizeof(rows[2]), "SFX VOLUME: %d%%", sim->options.sfx_volume);
        snprintf(rows[3], sizeof(rows[3]), "MUSIC VOLUME: %d%%", sim->options.music_volume);
        snprintf(rows[4], sizeof(rows[4]), "CPU DIFFICULTY: %s", k_diffs[sim->options.difficulty % 6]);
        snprintf(rows[5], sizeof(rows[5]), "ROUND TIMER: %s", sim->options.round_time_sec == 0 ? "INFINITE" : (sim->options.round_time_sec == 60 ? "60s" : "99s"));
        snprintf(rows[6], sizeof(rows[6]), "NET INPUT DELAY: %d FRAMES", sim->options.net_input_delay);
        snprintf(rows[7], sizeof(rows[7]), "REBIND P1 CONTROLS (PRESS ENTER)");
        snprintf(rows[8], sizeof(rows[8]), "REBIND P2 CONTROLS (PRESS ENTER)");
        snprintf(rows[9], sizeof(rows[9]), "RETURN");

        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        draw_centered_text(r, 320.0f, 28.0f, 2.4f, OMK4_RGBA(255, 205, 45, 255), "OPTIONS & CONTROLS");
        omk4_renderer_draw_rect_2d(r, 70.0f, 76.0f, 500.0f, 356.0f, OMK4_RGBA(12, 8, 16, 215));
        for (int i = 0; i < 10; i++) {
            bool sel = (sim->options_cursor == i);
            float y = 92.0f + (float)i * 33.0f;
            if (sel) omk4_renderer_draw_rect_2d(r, 82.0f, y - 4.0f, 476.0f, 26.0f, OMK4_RGBA(160, 32, 24, 220));
            draw_centered_text(r, 320.0f, y, 1.35f,
                               sel ? OMK4_RGBA(255, 235, 80, 255) : OMK4_RGBA(225, 215, 205, 235),
                               rows[i]);
        }
        int rb_p = 0;
        Omk4ActionSlot rb_slot = OMK4_ACTION_UP;
        if (game->input && omk4_input_is_rebinding(game->input, &rb_p, &rb_slot)) {
            char rb[96];
            snprintf(rb, sizeof(rb), "PRESS ANY KEY/BUTTON FOR P%d %s (ESC CANCELS)",
                     rb_p + 1, omk4_input_action_name(rb_slot));
            omk4_renderer_draw_rect_2d(r, 60.0f, 438.0f, 520.0f, 28.0f, OMK4_RGBA(185, 40, 30, 245));
            draw_centered_text(r, 320.0f, 446.0f, 1.15f, OMK4_RGBA(255, 255, 255, 255), rb);
        } else {
            draw_beveled_panel(r, 56.0f, 438.0f, 252.0f, 24.0f,
                               OMK4_RGBA(28, 22, 44, 238), OMK4_RGBA(120, 195, 240, 210));
            draw_centered_text(r, 182.0f, 446.0f, 0.90f, OMK4_RGBA(150, 225, 255, 245),
                               "[F6] GAME ASSETS / ISO");
            draw_beveled_panel(r, 332.0f, 438.0f, 252.0f, 24.0f,
                               OMK4_RGBA(20, 38, 24, 238), OMK4_RGBA(118, 225, 42, 220));
            draw_centered_text(r, 458.0f, 446.0f, 0.90f, OMK4_RGBA(150, 255, 145, 245),
                               "[F7] GRAPHICS & RTX");
        }
        omk4_renderer_end_2d(r);
        break;
    }

    case OMK4_SCREEN_ONLINE_LOBBY: {
        char items[4][64];
        snprintf(items[0], sizeof(items[0]), "HOST UDP ROLLBACK MATCH (PORT %u)", (unsigned)game->cfg.net.port);
        snprintf(items[1], sizeof(items[1]), "JOIN LOCAL / REMOTE HOST");
        snprintf(items[2], sizeof(items[2]), "INPUT DELAY: %d FRAMES (< / >)", sim->options.net_input_delay);
        snprintf(items[3], sizeof(items[3]), "BACK TO MAIN MENU");

        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        draw_menu_backdrop(game);
        draw_centered_text(r, 320.0f, 36.0f, 2.3f, OMK4_RGBA(255, 205, 45, 255), "ONLINE ROLLBACK NETPLAY");
        omk4_renderer_draw_rect_2d(r, 80.0f, 110.0f, 480.0f, 260.0f, OMK4_RGBA(12, 8, 18, 220));
        for (int i = 0; i < 4; i++) {
            bool sel = (sim->online_cursor == i);
            float y = 140.0f + (float)i * 46.0f;
            if (sel) omk4_renderer_draw_rect_2d(r, 96.0f, y - 6.0f, 448.0f, 30.0f, OMK4_RGBA(160, 30, 24, 225));
            draw_centered_text(r, 320.0f, y, 1.4f,
                               sel ? OMK4_RGBA(255, 235, 80, 255) : OMK4_RGBA(225, 215, 205, 235),
                               items[i]);
        }
        const char *st = game->net ? omk4_net_status(game->net)
                                   : "CLI: --net-host <port>  OR  --net-join <host:port> --net-delay <N>";
        draw_centered_text(r, 320.0f, 408.0f, 1.05f, OMK4_RGBA(140, 230, 255, 235), st);
        omk4_renderer_end_2d(r);
        break;
    }

    case OMK4_SCREEN_MOVIE_THEATER: {
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        if (sim->movie_playing && game->ecm_open && game->movie_tex) {
            Omk4Rect dst = { 0.0f, 0.0f, 640.0f, 480.0f };
            omk4_renderer_draw_sprite_2d(r, game->movie_tex, NULL, dst,
                                         OMK4_RGBA(255, 255, 255, 255), false, false, OMK4_BLEND_OPAQUE);
            draw_centered_text(r, 320.0f, 452.0f, 1.1f, OMK4_RGBA(240, 230, 180, 210),
                               "PRESS START / SELECT TO STOP MOVIE");
        } else {
            draw_menu_backdrop(game);
            draw_centered_text(r, 320.0f, 26.0f, 2.3f, OMK4_RGBA(255, 205, 45, 255), "ECM MOVIE THEATER");
            uint32_t mcnt = 0u;
            const Omk4MovieEntry *cat = omk4_movie_catalog(&mcnt);
            omk4_renderer_draw_rect_2d(r, 90.0f, 76.0f, 460.0f, 344.0f, OMK4_RGBA(12, 8, 16, 215));
            int32_t page_start = (sim->theater_cursor / 10) * 10;
            for (int32_t i = 0; i < 10 && (uint32_t)(page_start + i) < mcnt; i++) {
                int32_t idx = page_start + i;
                bool sel = (idx == sim->theater_cursor);
                float y = 92.0f + (float)i * 32.0f;
                if (sel) omk4_renderer_draw_rect_2d(r, 102.0f, y - 4.0f, 436.0f, 25.0f, OMK4_RGBA(160, 32, 24, 220));
                char row[80];
                snprintf(row, sizeof(row), "[%s] %s (%s)", cat[idx].category, cat[idx].title, cat[idx].filename);
                draw_centered_text(r, 320.0f, y, 1.2f,
                                   sel ? OMK4_RGBA(255, 235, 80, 255) : OMK4_RGBA(225, 215, 205, 235),
                                   row);
            }
            draw_centered_text(r, 320.0f, 442.0f, 1.05f, OMK4_RGBA(215, 205, 180, 210),
                               "UP/DOWN: BROWSE 35 MOVIES   ENTER: PLAY   ESC: BACK");
        }
        omk4_renderer_end_2d(r);
        break;
    }

    default:
        break;
    }

    /* Optional Debug / Netcode Telemetry Overlay */
    if (game->show_debug_hud || game->net) {
        omk4_renderer_begin_2d(r, 640.0f, 480.0f, true);
        char dbg[128];
        if (game->net) {
            Omk4NetStats ns;
            omk4_net_get_stats(game->net, &ns);
            snprintf(dbg, sizeof(dbg),
                     "NET P%u RTT:%ums DLY:%u RB:%u DESYNC:%llu F:%llu",
                     omk4_net_local_player(game->net) + 1u,
                     ns.rtt_ms, ns.input_delay, ns.rollbacks_total,
                     (unsigned long long)ns.desync_frame,
                     (unsigned long long)sim->frame);
        } else {
            snprintf(dbg, sizeof(dbg), "F:%llu HASH:%016llx %s OVR:%u",
                     (unsigned long long)sim->frame,
                     (unsigned long long)game->last_hash,
                     omk4_sim_screen_name((Omk4Screen)sim->screen),
                     omk4_renderer_override_count(r));
        }
        omk4_renderer_draw_rect_2d(r, 6.0f, 2.0f, 628.0f, 13.0f, OMK4_RGBA(0, 0, 0, 165));
        omk4_renderer_draw_text_2d(r, 12.0f, 4.0f, 1.0f, OMK4_RGBA(140, 245, 180, 240), dbg);
        omk4_renderer_end_2d(r);
    }

    omk4_renderer_end_frame(r);
    omk4_platform_swap_buffers(game->platform);
    game->frames_rendered++;
}

/* ---- CLI Parsing & Lifecycle ---- */

void omk4_game_default_launch_opts(Omk4GameLaunchOpts *opts)
{
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    opts->net_port = OMK4_NET_DEFAULT_PORT;
    opts->net_delay = 2u;
    opts->net_max_rollback = 8u;
    opts->seed = UINT64_C(0x199806244D4B3401);
    opts->start_screen = -1;
    opts->p1_fighter = (int)OMK4_FIGHTER_SCORPION;
    opts->p2_fighter = (int)OMK4_FIGHTER_SUB_ZERO;
    opts->stage_id = (int)OMK4_STAGE_TOMB;
    opts->video_mode = -1;
    opts->msaa_samples = -1;
    opts->fxaa = -1;
    opts->anisotropy = -1;
    opts->render_scale_pct = 0;
    opts->bloom = -1;
    opts->sharpen_pct = -1;
    opts->enhanced_lighting = -1;
    opts->films = -1;
}

static void print_usage(const char *prog)
{
    printf("OpenMK4 - Clean-room 64-bit Mortal Kombat 4 Engine\n"
           "Usage: %s [options]\n\n"
           "Assets & Config:\n"
           "  --data-dir <dir|img>     MK4 install dir or .cue/.iso/.bin disk image\n"
           "  --cd-cue <path>          Path to MK4 CD .cue sheet for Red Book audio\n"
           "  --config <path>          Path to openmk4.cfg\n"
           "  --override-dir <dir>     Loose-file override directory\n"
           "  --setup                  Open the GUI Asset & Disk Image Setup screen\n\n"
           "Video, RTX Enhancements & Texture Packs:\n"
           "  --classic                Classic 4:3 320x240 software look\n"
           "  --glide                  Classic 4:3 640x480 Glide look\n"
           "  --enhanced               Enhanced native 16:9 widescreen (default)\n"
           "  --width <W> --height <H> Window / output resolution (720p/1080p/1440p/4K)\n"
           "  --msaa <0|2|4|8>         Hardware MSAA multisampling (default 4)\n"
           "  --fxaa / --no-fxaa       Toggle post-process FXAA 3.11 HQ (default on)\n"
           "  --anisotropy <1..16>     Anisotropic filtering level (default 16)\n"
           "  --render-scale <50..200> Internal SSAA render scale %% (default 100)\n"
           "  --bloom / --no-bloom     Toggle RGBA16F HDR bloom (default on)\n"
           "  --sharpen <0..100>       Contrast Adaptive Sharpening %% (default 35)\n"
           "  --no-enhanced-lighting   Use classic flat Gouraud shading\n"
           "  --fullscreen --scanlines --no-vsync\n"
           "  --graphics-menu          Open the F7 Graphics & RTX Settings overlay\n"
           "  --dump-textures <dir>    Export loaded MK4 textures as <hash>.png\n"
           "  --texture-pack <dir>     Load replacement <hash>.png textures\n\n"
           "The 1998 game itself (needs the CD's MK4.EXE beside FILESYS.DAT):\n"
           "  --no-port                The engine's own fight instead\n"
           "  --films / --no-films     Play the game's films (default: yes, but not headless)\n"
           "  --port-keys <script>     Hold keys: 350-360:31,420-430:54 (frames, virtual key)\n"
           "  --port-pokes <script>    Write into the game's memory: 200-350:53849C=9\n\n"
           "Determinism, Traces & Headless Verification:\n"
           "  --replay-trace <path>    Replay M6 script, M6 TSV, or OpenMK4 TSV\n"
           "  --dump-trace <path>      Dump deterministic per-frame TSV + hashes\n"
           "  --headless               Run without visible window / OS audio\n"
           "  --headless-frames <N>    Step N frames then exit cleanly\n"
           "  --screenshot <path.png>  Save final rendered frame as PNG\n"
           "  --seed <hex_or_dec>      Match PRNG seed\n"
           "  --start-screen <name>    boot|attract|menu|select|fight|options|theater|graphics\n"
           "  --start-fight            Jump straight into active 3D fight\n"
           "  --p1 <0..17> --p2 <0..17> --stage <0..11>\n\n"
           "Deterministic Rollback Netcode:\n"
           "  --net-host <port>        Host 2P rollback match on UDP port\n"
           "  --net-join <host:port>   Join hosted 2P rollback match\n"
           "  --net-relay <host:port>  Join via UDP relay server\n"
           "  --net-room <code32>      Relay room code\n"
           "  --net-delay <0..6>       Input delay frames (default 2)\n"
           "  --net-rollback <0..12>   Max rollback frames (default 8)\n",
           prog ? prog : "openmk4");
}

int omk4_game_parse_cli(Omk4GameLaunchOpts *opts, int argc, char **argv)
{
    if (!opts) return -1;
    omk4_game_default_launch_opts(opts);

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 1;
        } else if (strcmp(arg, "--data-dir") == 0 && i + 1 < argc) {
            opts->data_dir = argv[++i];
        } else if (strcmp(arg, "--cd-cue") == 0 && i + 1 < argc) {
            opts->cd_cue_path = argv[++i];
        } else if (strcmp(arg, "--config") == 0 && i + 1 < argc) {
            opts->config_path = argv[++i];
        } else if (strcmp(arg, "--override-dir") == 0 && i + 1 < argc) {
            opts->override_dir = argv[++i];
        } else if (strcmp(arg, "--setup") == 0) {
            opts->open_asset_setup = true;
        } else if (strcmp(arg, "--replay-trace") == 0 && i + 1 < argc) {
            opts->replay_trace_path = argv[++i];
        } else if (strcmp(arg, "--dump-trace") == 0 && i + 1 < argc) {
            opts->dump_trace_path = argv[++i];
        } else if (strcmp(arg, "--screenshot") == 0 && i + 1 < argc) {
            opts->screenshot_path = argv[++i];
        } else if (strcmp(arg, "--dump-textures") == 0 && i + 1 < argc) {
            opts->dump_textures_dir = argv[++i];
        } else if (strcmp(arg, "--texture-pack") == 0 && i + 1 < argc) {
            opts->texture_pack_dir = argv[++i];
        } else if (strcmp(arg, "--headless") == 0) {
            opts->headless = true;
        } else if (strcmp(arg, "--headless-frames") == 0 && i + 1 < argc) {
            opts->headless = true;
            opts->headless_frames = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--seed") == 0 && i + 1 < argc) {
            opts->seed = strtoull(argv[++i], NULL, 0);
        } else if (strcmp(arg, "--classic") == 0) {
            opts->video_mode = (int)OMK4_RENDER_CLASSIC_SW;
        } else if (strcmp(arg, "--glide") == 0) {
            opts->video_mode = (int)OMK4_RENDER_CLASSIC_GLIDE;
        } else if (strcmp(arg, "--enhanced") == 0) {
            opts->video_mode = (int)OMK4_RENDER_ENHANCED;
        } else if (strcmp(arg, "--scanlines") == 0) {
            opts->scanlines = true;
        } else if (strcmp(arg, "--fullscreen") == 0) {
            opts->fullscreen = true;
        } else if (strcmp(arg, "--no-vsync") == 0) {
            opts->no_vsync = true;
        } else if (strcmp(arg, "--width") == 0 && i + 1 < argc) {
            opts->window_width = atoi(argv[++i]);
        } else if (strcmp(arg, "--height") == 0 && i + 1 < argc) {
            opts->window_height = atoi(argv[++i]);
        } else if (strcmp(arg, "--msaa") == 0 && i + 1 < argc) {
            opts->msaa_samples = atoi(argv[++i]);
        } else if (strcmp(arg, "--fxaa") == 0) {
            opts->fxaa = 1;
        } else if (strcmp(arg, "--no-fxaa") == 0) {
            opts->fxaa = 0;
        } else if (strcmp(arg, "--anisotropy") == 0 && i + 1 < argc) {
            opts->anisotropy = atoi(argv[++i]);
        } else if (strcmp(arg, "--render-scale") == 0 && i + 1 < argc) {
            opts->render_scale_pct = atoi(argv[++i]);
        } else if (strcmp(arg, "--bloom") == 0) {
            opts->bloom = 1;
        } else if (strcmp(arg, "--no-bloom") == 0) {
            opts->bloom = 0;
        } else if (strcmp(arg, "--sharpen") == 0 && i + 1 < argc) {
            opts->sharpen_pct = atoi(argv[++i]);
        } else if (strcmp(arg, "--no-enhanced-lighting") == 0) {
            opts->enhanced_lighting = 0;
        } else if (strcmp(arg, "--no-port") == 0) {
            opts->no_port = true;
        } else if (strcmp(arg, "--films") == 0) {
            opts->films = 1;
        } else if (strcmp(arg, "--no-films") == 0) {
            opts->films = 0;
        } else if (strcmp(arg, "--port-keys") == 0 && i + 1 < argc) {
            opts->port_keys = argv[++i];
        } else if (strcmp(arg, "--gold") == 0 && i + 1 < argc) {
            opts->gold_disc = argv[++i];
        } else if (strcmp(arg, "--prototype") == 0 && i + 1 < argc) {
            opts->prototype = argv[++i];
        } else if (strcmp(arg, "--port-pokes") == 0 && i + 1 < argc) {
            opts->port_pokes = argv[++i];
        } else if (strcmp(arg, "--graphics-menu") == 0) {
            opts->open_graphics_menu = true;
        } else if (strcmp(arg, "--start-fight") == 0) {
            opts->start_fight = true;
        } else if (strcmp(arg, "--p1") == 0 && i + 1 < argc) {
            opts->p1_fighter = atoi(argv[++i]);
        } else if (strcmp(arg, "--p2") == 0 && i + 1 < argc) {
            opts->p2_fighter = atoi(argv[++i]);
        } else if (strcmp(arg, "--stage") == 0 && i + 1 < argc) {
            opts->stage_id = atoi(argv[++i]);
        } else if (strcmp(arg, "--start-screen") == 0 && i + 1 < argc) {
            const char *sn = argv[++i];
            if (strcmp(sn, "boot") == 0) opts->start_screen = (int)OMK4_SCREEN_BOOT_MOVIE;
            else if (strcmp(sn, "attract") == 0) opts->start_screen = (int)OMK4_SCREEN_ATTRACT;
            else if (strcmp(sn, "menu") == 0) opts->start_screen = (int)OMK4_SCREEN_MAIN_MENU;
            else if (strcmp(sn, "select") == 0) opts->start_screen = (int)OMK4_SCREEN_CHAR_SELECT;
            else if (strcmp(sn, "tower") == 0) opts->start_screen = (int)OMK4_SCREEN_TOWER;
            else if (strcmp(sn, "vs") == 0) opts->start_screen = (int)OMK4_SCREEN_VS_SCREEN;
            else if (strcmp(sn, "fight") == 0) opts->start_fight = true;
            else if (strcmp(sn, "options") == 0) opts->start_screen = (int)OMK4_SCREEN_OPTIONS;
            else if (strcmp(sn, "theater") == 0) opts->start_screen = (int)OMK4_SCREEN_MOVIE_THEATER;
            else if (strcmp(sn, "setup") == 0) opts->open_asset_setup = true;
            else if (strcmp(sn, "graphics") == 0) opts->open_graphics_menu = true;
        } else if (strcmp(arg, "--net-host") == 0 && i + 1 < argc) {
            opts->net_host = true;
            opts->net_port = (uint16_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--net-join") == 0 && i + 1 < argc) {
            opts->net_join = true;
            opts->net_address = argv[++i];
        } else if (strcmp(arg, "--net-relay") == 0 && i + 1 < argc) {
            opts->net_relay = true;
            opts->net_address = argv[++i];
        } else if (strcmp(arg, "--net-room") == 0 && i + 1 < argc) {
            opts->net_room_code = (uint32_t)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(arg, "--net-delay") == 0 && i + 1 < argc) {
            opts->net_delay = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--net-rollback") == 0 && i + 1 < argc) {
            opts->net_max_rollback = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else {
            fprintf(stderr, "openmk4: unknown or incomplete option '%s' (use --help)\n", arg);
            return -1;
        }
    }
    return 0;
}

Omk4Game *omk4_game_create(const Omk4GameLaunchOpts *opts)
{
    Omk4Game *game = (Omk4Game *)calloc(1, sizeof(*game));
    if (!game) return NULL;

    if (opts) game->opts = *opts;
    else omk4_game_default_launch_opts(&game->opts);

    /* 1. Resolve per-user pref dir, load config + apply CLI overrides */
    (void)omk4_platform_get_pref_dir(game->pref_dir, sizeof(game->pref_dir));
    omk4_config_set_defaults(&game->cfg);
    if (game->opts.config_path && game->opts.config_path[0]) {
        snprintf(game->cfg_path, sizeof(game->cfg_path), "%s", game->opts.config_path);
        (void)omk4_config_load(&game->cfg, game->cfg_path);
    } else if (file_exists_simple("openmk4.cfg")) {
        copy_str_safe(game->cfg_path, sizeof(game->cfg_path), "openmk4.cfg");
        (void)omk4_config_load(&game->cfg, game->cfg_path);
    } else if (game->pref_dir[0]) {
        int wn = snprintf(game->cfg_path, sizeof(game->cfg_path), "%s/openmk4.cfg", game->pref_dir);
        if (wn > 0 && (size_t)wn < sizeof(game->cfg_path) && file_exists_simple(game->cfg_path)) {
            (void)omk4_config_load(&game->cfg, game->cfg_path);
        }
    }

    if (game->opts.data_dir && game->opts.data_dir[0]) {
        /* Support pointing --data-dir at an install folder, CD folder, or .cue/.iso/.bin image. */
        Omk4ImportProbe cli_pr;
        if (omk4_importer_probe(game->opts.data_dir, &cli_pr) == OMK4_OK && cli_pr.valid) {
            if (cli_pr.kind == OMK4_SRC_ISO_IMAGE || cli_pr.kind == OMK4_SRC_CUE_BIN_IMAGE) {
                char dest[OMK4_MAX_PATH];
                char out_dir[OMK4_MAX_PATH] = {0};
                char out_cue[OMK4_MAX_PATH] = {0};
                get_default_extract_dir(game, dest, sizeof(dest));
                if (omk4_importer_import(game->opts.data_dir, dest, NULL, NULL,
                                         out_dir, sizeof(out_dir),
                                         out_cue, sizeof(out_cue), &cli_pr) == OMK4_OK) {
                    copy_str_safe(game->cfg.data_dir, sizeof(game->cfg.data_dir), out_dir);
                    if (out_cue[0] && (!game->opts.cd_cue_path || !game->opts.cd_cue_path[0])) {
                        copy_str_safe(game->cfg.cd_cue_path, sizeof(game->cfg.cd_cue_path), out_cue);
                    }
                }
            } else {
                copy_str_safe(game->cfg.data_dir, sizeof(game->cfg.data_dir), cli_pr.resolved_data_dir);
                if (cli_pr.resolved_cue_path[0] && (!game->opts.cd_cue_path || !game->opts.cd_cue_path[0])) {
                    copy_str_safe(game->cfg.cd_cue_path, sizeof(game->cfg.cd_cue_path), cli_pr.resolved_cue_path);
                }
            }
        } else {
            snprintf(game->cfg.data_dir, sizeof(game->cfg.data_dir), "%s", game->opts.data_dir);
        }
    } else if (!game->cfg.data_dir[0]) {
        if (omk4_fsys_discover_data_dir(NULL, game->cfg.data_dir, sizeof(game->cfg.data_dir)) != OMK4_OK) {
            Omk4ImportProbe auto_pr;
            if (omk4_importer_autodetect(game->pref_dir, &auto_pr) == OMK4_OK &&
                auto_pr.valid && auto_pr.resolved_data_dir[0]) {
                copy_str_safe(game->cfg.data_dir, sizeof(game->cfg.data_dir), auto_pr.resolved_data_dir);
                if (auto_pr.resolved_cue_path[0] && !game->cfg.cd_cue_path[0]) {
                    copy_str_safe(game->cfg.cd_cue_path, sizeof(game->cfg.cd_cue_path), auto_pr.resolved_cue_path);
                }
            }
        }
    }
    if (game->opts.cd_cue_path && game->opts.cd_cue_path[0]) {
        snprintf(game->cfg.cd_cue_path, sizeof(game->cfg.cd_cue_path), "%s", game->opts.cd_cue_path);
    }
    if (game->opts.override_dir && game->opts.override_dir[0]) {
        snprintf(game->cfg.override_dir, sizeof(game->cfg.override_dir), "%s", game->opts.override_dir);
    }
    if (game->opts.dump_textures_dir && game->opts.dump_textures_dir[0]) {
        snprintf(game->cfg.video.dump_textures_dir, sizeof(game->cfg.video.dump_textures_dir),
                 "%s", game->opts.dump_textures_dir);
        game->cfg.video.dump_textures = true;
    }
    if (game->opts.texture_pack_dir && game->opts.texture_pack_dir[0]) {
        snprintf(game->cfg.video.texture_pack_dir, sizeof(game->cfg.video.texture_pack_dir),
                 "%s", game->opts.texture_pack_dir);
    }
    if (game->opts.window_width > 0) game->cfg.video.width = (uint32_t)game->opts.window_width;
    if (game->opts.window_height > 0) game->cfg.video.height = (uint32_t)game->opts.window_height;
    if (game->opts.scanlines) game->cfg.video.scanlines = true;
    if (game->opts.fullscreen) game->cfg.video.fullscreen = true;
    if (game->opts.no_vsync) {
        game->cfg.video.vsync = false;
        game->cfg.video.vsync_mode = OMK4_VSYNC_OFF;
    }
    if (game->opts.msaa_samples >= 0) game->cfg.video.msaa_samples = (uint32_t)game->opts.msaa_samples;
    if (game->opts.fxaa >= 0) game->cfg.video.fxaa = (game->opts.fxaa != 0);
    if (game->opts.anisotropy > 0) game->cfg.video.anisotropy = (uint32_t)game->opts.anisotropy;
    if (game->opts.render_scale_pct >= 50) game->cfg.video.render_scale_pct = (uint32_t)game->opts.render_scale_pct;
    if (game->opts.bloom >= 0) game->cfg.video.bloom = (game->opts.bloom != 0);
    if (game->opts.sharpen_pct >= 0) game->cfg.video.sharpen_pct = (uint32_t)game->opts.sharpen_pct;
    if (game->opts.enhanced_lighting >= 0) game->cfg.video.enhanced_lighting = (game->opts.enhanced_lighting != 0);

    /* 2. Open FILESYS.DAT + Animation Pack + CD-DA music (graceful if absent) */
    if (game->cfg.data_dir[0] &&
        omk4_fsys_open(&game->fsys, game->cfg.data_dir) == OMK4_OK) {
        game->has_fsys = true;
        if (game->cfg.override_dir[0]) {
            omk4_fsys_set_override_dir(&game->fsys, game->cfg.override_dir);
        }
        if (omk4_anim_pack_load(&game->fsys, &game->anim_pack) == OMK4_OK) {
            game->has_anim_pack = true;
        }
    }
    if (omk4_cdmusic_init(&game->cd_music,
                          game->cfg.data_dir[0] ? game->cfg.data_dir : NULL,
                          game->cfg.cd_cue_path[0] ? game->cfg.cd_cue_path : NULL) == OMK4_OK) {
        game->has_cd_music = true;
    }

    /* 3. Platform (SDL3 + OpenGL 3.3 Core), Input, Audio, Renderer */
    Omk4PlatformConfig pcfg = omk4_platform_default_config();
    pcfg.title = "OpenMK4";
    pcfg.width = (int)(game->cfg.video.width ? game->cfg.video.width : 1280u);
    pcfg.height = (int)(game->cfg.video.height ? game->cfg.video.height : 720u);
    pcfg.fullscreen = game->cfg.video.fullscreen;
    pcfg.headless = game->opts.headless;
    pcfg.vsync = game->cfg.video.vsync;
    pcfg.vsync_mode = (int)game->cfg.video.vsync_mode;
    pcfg.tick_hz = 60;

    game->platform = omk4_platform_create(&pcfg);
    if (!game->platform) {
        fprintf(stderr, "openmk4: failed to initialize SDL3/OpenGL platform\n");
        omk4_game_destroy(game);
        return NULL;
    }

    game->input = omk4_input_create();
    if (game->input) {
        omk4_input_apply_config(game->input, &game->cfg);
    }

    Omk4AudioInitConfig acfg = omk4_audio_init_config_from_core(&game->cfg, game->opts.headless);
    game->audio = omk4_audio_create(&acfg);
    if (game->audio && game->has_cd_music) {
        omk4_audio_attach_cdmusic(game->audio, &game->cd_music);
    }

    Omk4RendererConfig rcfg = omk4_renderer_config_from_core(&game->cfg);
    if (game->opts.video_mode >= 0 && game->opts.video_mode <= 2) {
        rcfg.mode = (Omk4RenderMode)game->opts.video_mode;
    }
    int dw = pcfg.width, dh = pcfg.height;
    omk4_platform_get_drawable_size(game->platform, &dw, &dh);
    if (dw > 0 && dh > 0) {
        rcfg.window_width = dw;
        rcfg.window_height = dh;
    }
    game->renderer = omk4_renderer_create(&rcfg, omk4_platform_get_gl_proc);
    if (!game->renderer) {
        fprintf(stderr, "openmk4: failed to create OpenGL 3.3 renderer\n");
        omk4_game_destroy(game);
        return NULL;
    }

    /* 4. Upload shared primitives & core UI assets from FILESYS.DAT */
    create_shared_primitives(game);
    game->movie_tex = omk4_renderer_create_dynamic_texture(
        game->renderer, OMK4_ECM_VIDEO_WIDTH, OMK4_ECM_VIDEO_HEIGHT, OMK4_TEX_FILTER_LINEAR);
    game->movie_rgba_buf = (uint8_t *)calloc(1, OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT * 4u);

    if (game->has_fsys) {
        upload_core_ui_assets(game);
        (void)omk4_importer_probe(game->cfg.data_dir, &game->setup_probe);
    }

    /* Open the GUI Asset Setup screen automatically on interactive first run
     * when no FILESYS.DAT was found, or whenever explicitly requested via --setup. */
    if (game->opts.open_asset_setup) {
        game->asset_setup_open = true;
    } else if (game->opts.open_graphics_menu) {
        game->graphics_menu_open = true;
    } else if (!game->has_fsys &&
               !game->opts.headless &&
               !game->opts.start_fight &&
               !game->opts.net_host &&
               !game->opts.net_join &&
               !game->opts.net_relay &&
               !game->opts.replay_trace_path &&
               game->opts.start_screen < 0) {
        game->asset_setup_open = true;
    }
    game->asset_setup_cursor = game->has_fsys ? 4 : 0;

    /* 5. Initialize deterministic simulation */
    omk4_sim_init(&game->sim, game->opts.seed);
    game->sim.options.video_mode = (int32_t)rcfg.mode;
    game->sim.options.scanlines = rcfg.scanlines ? 1 : 0;
    game->sim.options.sfx_volume = (int32_t)game->cfg.audio.sfx_volume;
    game->sim.options.music_volume = (int32_t)game->cfg.audio.music_volume;
    game->sim.options.difficulty = (int32_t)game->cfg.difficulty;
    game->sim.options.round_time_sec = (int32_t)game->cfg.round_time_sec;
    game->sim.options.rounds_to_win = (int32_t)game->cfg.rounds_to_win;
    game->sim.options.net_input_delay = (int32_t)game->opts.net_delay;

    if (game->opts.start_fight || game->opts.net_host || game->opts.net_join || game->opts.net_relay) {
        Omk4GameMode gm = (game->opts.net_host || game->opts.net_join || game->opts.net_relay)
                              ? OMK4_MODE_ONLINE
                              : OMK4_MODE_VERSUS;
        omk4_sim_start_quick_fight(&game->sim, gm,
                                   (Omk4FighterId)game->opts.p1_fighter,
                                   (Omk4FighterId)game->opts.p2_fighter,
                                   (Omk4StageId)game->opts.stage_id,
                                   game->opts.seed);
    } else if (game->opts.start_screen >= 0) {
        omk4_sim_enter_screen(&game->sim, (Omk4Screen)game->opts.start_screen);
    }

    /* 6. Optional trace replay & dumper */
    if (game->opts.replay_trace_path && game->opts.replay_trace_path[0]) {
        if (!omk4_trace_load_file(game->opts.replay_trace_path, &game->replay)) {
            fprintf(stderr, "openmk4: failed to load replay trace '%s'\n",
                    game->opts.replay_trace_path);
            omk4_game_destroy(game);
            return NULL;
        }
        game->has_replay = true;
    }
    if (game->opts.dump_trace_path && game->opts.dump_trace_path[0]) {
        if (!omk4_trace_dumper_open(&game->dumper, game->opts.dump_trace_path)) {
            fprintf(stderr, "openmk4: failed to open dump trace '%s'\n",
                    game->opts.dump_trace_path);
            omk4_game_destroy(game);
            return NULL;
        }
        game->has_dumper = true;
    }

    /* 7. Optional UDP rollback netcode session */
    if (game->opts.net_host || game->opts.net_join || game->opts.net_relay) {
        Omk4NetCallbacks ncb;
        ncb.user_data = game;
        ncb.save_state = net_cb_save;
        ncb.load_state = net_cb_load;
        ncb.step_frame = net_cb_step;
        ncb.hash_state = net_cb_hash;
        char err[128] = {0};
        if (game->opts.net_host) {
            game->net = omk4_net_host(NULL, game->opts.net_port,
                                      game->opts.net_delay, game->opts.net_max_rollback,
                                      OMK4_BUILD_IDENTITY, sizeof(Omk4SimState),
                                      &ncb, err, sizeof(err));
        } else if (game->opts.net_relay) {
            game->net = omk4_net_join_relay(game->opts.net_address, game->opts.net_room_code,
                                            game->opts.net_delay, game->opts.net_max_rollback,
                                            OMK4_BUILD_IDENTITY, sizeof(Omk4SimState),
                                            &ncb, err, sizeof(err));
        } else {
            game->net = omk4_net_join(game->opts.net_address,
                                      game->opts.net_max_rollback,
                                      OMK4_BUILD_IDENTITY, sizeof(Omk4SimState),
                                      &ncb, err, sizeof(err));
        }
        if (!game->net) {
            fprintf(stderr, "openmk4: netcode init failed: %s\n", err);
            omk4_game_destroy(game);
            return NULL;
        }
    }

    game->last_hash = omk4_sim_hash(&game->sim);
    port_begin(game);
    return game;
}

static void handle_hotkeys(Omk4Game *game)
{
    if (!game->input) return;
    uint32_t hk = omk4_input_get_hotkeys(game->input);
    if (hk & OMK4_HOTKEY_FULLSCREEN) {
        (void)omk4_platform_toggle_fullscreen(game->platform);
    }
    if (hk & OMK4_HOTKEY_TOGGLE_RENDER_MODE) {
        Omk4RenderMode cur = omk4_renderer_get_mode(game->renderer);
        Omk4RenderMode next = (Omk4RenderMode)(((int)cur + 1) % 3);
        omk4_renderer_set_mode(game->renderer, next);
        game->sim.options.video_mode = (int32_t)next;
    }
    if (hk & OMK4_HOTKEY_MUTE && game->audio) {
        omk4_audio_set_muted(game->audio, !omk4_audio_is_muted(game->audio));
    }
    if (hk & OMK4_HOTKEY_DEBUG_HUD) {
        game->show_debug_hud = !game->show_debug_hud;
    }
    if (hk & OMK4_HOTKEY_SCREENSHOT) {
        (void)omk4_renderer_save_screenshot_png(game->renderer, "openmk4_screenshot.png");
    }
    if (hk & OMK4_HOTKEY_QUIT) {
        omk4_platform_request_quit(game->platform);
    }
    if ((hk & OMK4_HOTKEY_ASSET_SETUP) && !game->net && !game->has_replay) {
        if (game->asset_setup_open) {
            if (game->has_fsys && !game->import_active) {
                game->asset_setup_open = false;
                game->asset_setup_manual_edit = false;
                omk4_platform_set_text_input(game->platform, false);
            }
        } else {
            game->graphics_menu_open = false;
            game->asset_setup_open = true;
            game->asset_setup_cursor = 0;
            game->setup_status_msg[0] = '\0';
            game->setup_status_is_error = false;
            if (game->has_fsys) {
                (void)omk4_importer_probe(game->cfg.data_dir, &game->setup_probe);
            }
        }
    }
    if ((hk & OMK4_HOTKEY_GRAPHICS_MENU) && !game->net && !game->has_replay && !game->import_active) {
        if (game->graphics_menu_open) {
            game->graphics_menu_open = false;
        } else if (!game->asset_setup_open || game->has_fsys) {
            game->asset_setup_open = false;
            game->asset_setup_manual_edit = false;
            omk4_platform_set_text_input(game->platform, false);
            game->graphics_menu_open = true;
            game->graphics_menu_cursor = 0;
        }
    }
}

static void look_at_window_and_buttons(Omk4Game *game)
{
    omk4_platform_poll_events(game->platform, game->input);
    int nw = 0, nh = 0;
    if (omk4_platform_was_resized(game->platform, &nw, &nh) && nw > 0 && nh > 0) {
        omk4_renderer_resize(game->renderer, nw, nh);
    }

    if (game->input) {
        omk4_input_update(game->input, (uint32_t)(game->sim.frame + 1u));
        handle_hotkeys(game);
    }
}

/* ---- The 1998 game itself ---- */

static bool port_on_tick(void *user)
{
    Omk4Game *game = (Omk4Game *)user;
    while (omk4_platform_pacer_advance(game->platform, 1) == 0) {
        omk4_platform_pacer_wait_next_tick(game->platform);
    }
    look_at_window_and_buttons(game);
    return !omk4_platform_should_quit(game->platform);
}

static void port_on_show(void *user)
{
    Omk4Game *game = (Omk4Game *)user;
    omk4_platform_swap_buffers(game->platform);
    game->frames_rendered++;
}

static void port_on_wish(void *user, Omk4PortWish wish)
{
    Omk4Game *game = (Omk4Game *)user;
    switch (wish) {
    case OMK4_WISH_SETTINGS:
        if (game->audio) omk4_audio_apply_config(game->audio, &game->cfg);
        if (game->cfg.video.fullscreen != omk4_platform_is_fullscreen(game->platform)) {
            (void)omk4_platform_set_fullscreen(game->platform, game->cfg.video.fullscreen);
        }
        game->sim.options.video_mode = (int32_t)omk4_renderer_get_mode(game->renderer);
        game->sim.options.sfx_volume = (int32_t)game->cfg.audio.sfx_volume;
        game->sim.options.music_volume = (int32_t)game->cfg.audio.music_volume;
        game->sim.options.difficulty = (int32_t)game->cfg.difficulty;
        save_game_config(game);
        break;
    case OMK4_WISH_GRAPHICS:
        game->graphics_menu_open = true;
        game->graphics_menu_cursor = 0;
        break;
    case OMK4_WISH_FILES:
        game->asset_setup_open = true;
        game->asset_setup_cursor = 0;
        game->setup_status_msg[0] = '\0';
        game->setup_status_is_error = false;
        break;
    case OMK4_WISH_GOLD:
        game->gold_dialog_pending = omk4_platform_show_gold_dialog(game->platform, game->cfg.play.gold_disc);
        break;
    case OMK4_WISH_PROTOTYPE:
        game->prototype_dialog_pending = omk4_platform_show_prototype_dialog(game->platform, game->cfg.play.prototype);
        break;
    case OMK4_WISH_LEAVE:
        omk4_platform_request_quit(game->platform);
        break;
    }
}

/* It plays if its MK4.EXE is there and nothing has been asked for that only the engine's own fight has. */
static void port_begin(Omk4Game *game)
{
    const Omk4GameLaunchOpts *o = &game->opts;
    omk4_port_game_destroy(game->port);
    game->port = NULL;
    if (o->no_port || !game->cfg.play.original || !game->has_fsys || !game->input) return;
    if (o->start_fight || o->start_screen >= 0 || o->replay_trace_path || o->dump_trace_path || o->net_host || o->net_join || o->net_relay) return;

    /* An older version has taken everything but MK4.EXE from the disc image. */
    char path[OMK4_MAX_PATH];
    char own_dir[OMK4_MAX_PATH];
    get_default_extract_dir(game, own_dir, sizeof(own_dir));
    if (game->cfg.cd_cue_path[0] && strcmp(game->cfg.data_dir, own_dir) == 0 &&
        omk4_fsys_find_file_ci(game->cfg.data_dir, "MK4.EXE", path, sizeof(path)) != OMK4_OK) {
        (void)omk4_importer_import(game->cfg.cd_cue_path, own_dir, NULL, NULL, NULL, 0u, NULL, 0u, NULL);
    }

    const char *why = NULL;
    if (!omk4_port_game_can_play(game->cfg.data_dir, &why)) {
        fprintf(stderr, "openmk4: the engine's own fight, not the 1998 game: %s\n", why);
        return;
    }
    if (!o->headless && game->pref_dir[0]) {
        int n = snprintf(game->port_kept, sizeof(game->port_kept), "%s/kept.dat", game->pref_dir);
        if (n < 0 || (size_t)n >= sizeof(game->port_kept)) game->port_kept[0] = '\0';
    }
    Omk4PortGameParts parts = {
        .renderer = game->renderer,
        .audio = game->audio,
        .input = game->input,
        .cfg = &game->cfg,
        .fsys = &game->fsys,
        .data_dir = game->cfg.data_dir,
        .kept_path = game->port_kept[0] ? game->port_kept : NULL,
        .films = o->films < 0 ? !o->headless : o->films != 0,
        .user = game,
        .tick = port_on_tick,
        .show = port_on_show,
        .wishes = port_on_wish,
    };
    if (o->gold_disc) {
        copy_str_safe(game->cfg.play.gold_disc, sizeof(game->cfg.play.gold_disc), o->gold_disc);
        game->cfg.play.gold_graphics = true;
    }
    if (o->prototype) {
        copy_str_safe(game->cfg.play.prototype, sizeof(game->cfg.play.prototype), o->prototype);
        game->cfg.play.prototype_graphics = true;
    }
    game->port_frames = 0;
    game->port = omk4_port_game_create(&parts);
}

/* What --port-keys holds in this frame, by Windows' numbers for keys. */
static bool port_keys_hold(Omk4Game *game, uint32_t frame)
{
    const char *script = game->opts.port_keys;
    uint32_t held[2] = {0u, 0u};
    bool enter = false;
    unsigned from = 0u, to = 0u, key = 0u;
    int read = 0;
    if (!script) return false;
    while (sscanf(script, " %u-%u:%x%n", &from, &to, &key, &read) == 3) {
        int player = 0;
        uint32_t button = 0u;
        if (frame >= from && frame <= to) {
            if (key == 0x0Du) enter = true;
            else if (key == 0x1Bu) held[0] |= OMK4_BTN_SELECT; /* Esc */
            else if (key < 256u && omk4_input_vk_to_player_btn((uint8_t)key, &player, &button)) held[player] |= button;
        }
        script += read;
        if (*script == ',') script++;
    }
    for (int player = 0; player < 2; player++) omk4_input_set_override(game->input, player, held[player], true);
    return enter;
}

static void port_pokes_do(const char *script, uint32_t frame)
{
    unsigned from = 0u, to = 0u, address = 0u, value = 0u;
    int read = 0;
    while (script && sscanf(script, " %u-%u:%x=%x%n", &from, &to, &address, &value, &read) == 4) {
        if (frame >= from && frame <= to && address >= 0x4D3000u && address < 0xF9F000u) omk4_port_set_word(address & ~3u, value);
        script += read;
        if (*script == ',') script++;
    }
}

/* The window where the disc of Mortal Kombat Gold is chosen, or the prototype, may have an answer. */
static void port_file_chosen(Omk4Game *game)
{
    char path[OMK4_MAX_PATH];
    if (!game->gold_dialog_pending && !game->prototype_dialog_pending) return;
    Omk4DialogResult result = omk4_platform_poll_dialog(game->platform, path, sizeof(path), NULL, 0u);
    if (result == OMK4_DIALOG_PENDING) return;
    if (result == OMK4_DIALOG_SELECTED) (void)(game->gold_dialog_pending ? omk4_port_game_gold : omk4_port_game_prototype)(game->port, path);
    game->gold_dialog_pending = game->prototype_dialog_pending = false;
}

static void port_step_and_render(Omk4Game *game)
{
    port_pokes_do(game->opts.port_pokes, (uint32_t)game->port_frames);
    game->port_frames++;
    omk4_port_game_step(game->port, game->port_enter, !game->late);
    if (game->late) return;
    omk4_renderer_begin_frame(game->renderer, 0.0f, 0.0f, 0.0f, 1.0f);
    omk4_port_game_draw(game->port);
    omk4_renderer_end_frame(game->renderer);
    port_on_show(game);
}

bool omk4_game_step_and_render(Omk4Game *game)
{
    if (!game || !game->platform || !game->renderer) {
        return false;
    }

    if (game->port) game->port_enter = port_keys_hold(game, (uint32_t)game->port_frames + 1u);
    look_at_window_and_buttons(game);

    /* Handle Drag & Drop onto the window even from normal menu/options screens. */
    if (!game->asset_setup_open && !game->net && !game->has_replay) {
        char drop_path[OMK4_MAX_PATH] = {0};
        if (omk4_platform_pop_dropped_path(game->platform, drop_path, sizeof(drop_path)) &&
            !(game->port && omk4_port_game_is_gold(drop_path) && omk4_port_game_gold(game->port, drop_path)) &&
            !(game->port && omk4_port_game_is_prototype(drop_path) && omk4_port_game_prototype(game->port, drop_path))) {
            game->asset_setup_open = true;
            copy_str_safe(game->setup_manual_buf, sizeof(game->setup_manual_buf), drop_path);
            start_asset_source_selection(game, drop_path);
        }
    }

    /* Clickable "[F6] GAME ASSETS / ISO" and "[F7] GRAPHICS & RTX" bars on Options screen. */
    if (!game->asset_setup_open && !game->graphics_menu_open && !game->port &&
        game->sim.screen == OMK4_SCREEN_OPTIONS && game->input) {
        float mx = 0.0f, my = 0.0f;
        uint32_t mbtn = 0u;
        omk4_input_get_mouse(game->input, &mx, &my, &mbtn);
        bool left_click = ((mbtn & 1u) != 0u) && ((game->prev_mouse_buttons & 1u) == 0u);
        game->prev_mouse_buttons = mbtn;
        if (left_click) {
            float vx = 0.0f, vy = 0.0f;
            if (map_window_mouse_to_virtual_640x480(game, mx, my, &vx, &vy) &&
                vy >= 436.0f && vy <= 466.0f) {
                if (vx >= 56.0f && vx <= 308.0f) {
                    game->asset_setup_open = true;
                    game->asset_setup_cursor = 0;
                } else if (vx >= 332.0f && vx <= 584.0f) {
                    game->graphics_menu_open = true;
                    game->graphics_menu_cursor = 0;
                }
            }
        }
    }

    if (game->asset_setup_open) {
        update_asset_setup_gui(game);
        render_frame(game);
        return !omk4_platform_should_quit(game->platform);
    }

    if (game->graphics_menu_open) {
        update_graphics_menu(game);
        render_frame(game);
        return !omk4_platform_should_quit(game->platform);
    }

    if (game->port) {
        port_file_chosen(game);
        port_step_and_render(game);
        return !omk4_platform_should_quit(game->platform);
    }

    uint32_t p1 = game->input ? omk4_input_get_mask(game->input, 0) : 0u;
    uint32_t p2 = game->input ? omk4_input_get_mask(game->input, 1) : 0u;
    uint64_t expected_hash = 0u;
    bool has_expected_hash = false;

    if (game->has_replay) {
        (void)omk4_trace_get_inputs(&game->replay, game->sim.frame + 1u,
                                    &p1, &p2, &expected_hash, &has_expected_hash);
    }

    if (game->net) {
        Omk4NetInput loc;
        loc.buttons = (omk4_net_local_player(game->net) == 0u) ? p1 : p2;
        (void)omk4_net_tick(game->net, loc);
        if (omk4_net_is_over(game->net)) {
            omk4_platform_request_quit(game->platform);
        }
    } else {
        omk4_sim_step(&game->sim, p1, p2);
        game->last_hash = omk4_sim_hash(&game->sim);
        sync_audio_and_movies(game);
        sync_options_to_subsystems(game);

        if (has_expected_hash && game->last_hash != expected_hash) {
            game->trace_mismatches++;
        }
        if (game->has_dumper) {
            omk4_trace_dumper_write(&game->dumper, &game->sim, p1, p2);
        }
    }

    render_frame(game);

    if (game->sim.pending_quit) {
        omk4_platform_request_quit(game->platform);
    }
    return !omk4_platform_should_quit(game->platform);
}

int omk4_game_run(Omk4Game *game)
{
    if (!game) return 1;

    omk4_platform_pacer_reset(game->platform);
    uint64_t limit = game->opts.headless_frames;
    if (limit == 0u && game->opts.headless && game->has_replay) {
        limit = game->replay.max_frame;
    }

    while (!omk4_platform_should_quit(game->platform)) {
        int steps = omk4_platform_pacer_advance(game->platform, 4);
        if (steps == 0) {
            omk4_platform_pacer_wait_next_tick(game->platform);
            continue;
        }
        for (int s = 0; s < steps; s++) {
            /* Without a window only the last picture will ever be seen. */
            game->late = s + 1 < steps || (game->port && game->opts.headless && game->port_frames + 1u < limit);
            if (!omk4_game_step_and_render(game)) {
                break;
            }
            uint64_t frame = game->port ? game->port_frames : game->sim.frame;
            if (limit > 0u &&
                (((game->asset_setup_open || game->graphics_menu_open) && game->frames_rendered >= limit) ||
                 (!game->asset_setup_open && !game->graphics_menu_open && frame >= limit))) {
                omk4_platform_request_quit(game->platform);
                break;
            }
        }
    }

    if (game->opts.screenshot_path && game->opts.screenshot_path[0]) {
        if (game->frames_rendered == 0u) {
            render_frame(game);
        }
        if (!omk4_game_save_screenshot(game, game->opts.screenshot_path)) {
            fprintf(stderr, "openmk4: failed to save screenshot '%s'\n",
                    game->opts.screenshot_path);
            return 2;
        }
        game->screenshot_saved = true;
    }

    if (game->trace_mismatches > 0u) {
        fprintf(stderr, "openmk4: trace determinism check FAILED (%u frame mismatches)\n",
                game->trace_mismatches);
        return 3;
    }

    if (game->net) {
        Omk4NetStats ns;
        omk4_net_get_stats(game->net, &ns);
        if (ns.desync_frame != 0u) {
            fprintf(stderr, "openmk4: netcode DESYNC detected at frame %llu\n",
                    (unsigned long long)ns.desync_frame);
            return 4;
        }
    }
    return 0;
}

bool omk4_game_save_screenshot(Omk4Game *game, const char *path)
{
    if (!game || !game->renderer || !path || !path[0]) return false;
    return omk4_renderer_save_screenshot_png(game->renderer, path);
}

const Omk4SimState *omk4_game_sim(const Omk4Game *game) { return game ? &game->sim : NULL; }
Omk4SimState *omk4_game_sim_mut(Omk4Game *game) { return game ? &game->sim : NULL; }
Omk4Renderer *omk4_game_renderer(Omk4Game *game) { return game ? game->renderer : NULL; }
Omk4Input *omk4_game_input(Omk4Game *game) { return game ? game->input : NULL; }
uint64_t omk4_game_last_hash(const Omk4Game *game) { return game ? game->last_hash : 0u; }
uint32_t omk4_game_trace_mismatches(const Omk4Game *game) { return game ? game->trace_mismatches : 0u; }
bool omk4_game_plays_port(const Omk4Game *game)
{
    return game && game->port;
}

bool omk4_game_has_assets(const Omk4Game *game) { return game ? game->has_fsys : false; }
bool omk4_game_is_asset_setup_open(const Omk4Game *game) { return game ? game->asset_setup_open : false; }

bool omk4_game_apply_asset_source(Omk4Game *game, const char *path)
{
    if (!game || !path || !path[0]) return false;
    Omk4ImportProbe pr;
    char dest[OMK4_MAX_PATH];
    char out_dir[OMK4_MAX_PATH] = {0};
    char out_cue[OMK4_MAX_PATH] = {0};
    get_default_extract_dir(game, dest, sizeof(dest));
    if (omk4_importer_import(path, dest, NULL, NULL,
                             out_dir, sizeof(out_dir),
                             out_cue, sizeof(out_cue), &pr) != OMK4_OK) {
        return false;
    }
    return reload_game_assets(game, out_dir, out_cue);
}

void omk4_game_destroy(Omk4Game *game)
{
    if (!game) return;

    if (game->import_active) {
        if (game->import_mutex) omk4_platform_mutex_lock(game->import_mutex);
        game->import_cancel_requested = true;
        if (game->import_mutex) omk4_platform_mutex_unlock(game->import_mutex);
    }
    if (game->import_thread) {
        (void)omk4_platform_thread_wait(game->import_thread);
        game->import_thread = NULL;
    }
    if (game->import_mutex) {
        omk4_platform_mutex_destroy(game->import_mutex);
        game->import_mutex = NULL;
    }

    omk4_port_game_destroy(game->port);
    game->port = NULL;
    if (game->net) {
        omk4_net_destroy(game->net);
        game->net = NULL;
    }
    if (game->has_dumper) {
        omk4_trace_dumper_close(&game->dumper);
        game->has_dumper = false;
    }
    if (game->has_replay) {
        omk4_trace_replay_free(&game->replay);
        game->has_replay = false;
    }
    if (game->ecm_open) {
        omk4_ecm_close(&game->ecm);
        game->ecm_open = false;
    }
    free(game->movie_rgba_buf);

    if (game->renderer) {
        if (game->menu_bg_tex) omk4_renderer_destroy_texture(game->renderer, game->menu_bg_tex);
        if (game->movie_tex) omk4_renderer_destroy_texture(game->renderer, game->movie_tex);
        if (game->vfx_glow_tex) omk4_renderer_destroy_texture(game->renderer, game->vfx_glow_tex);
        if (game->vfx_spark_tex) omk4_renderer_destroy_texture(game->renderer, game->vfx_spark_tex);
        if (game->vfx_blood_tex) omk4_renderer_destroy_texture(game->renderer, game->vfx_blood_tex);
        if (game->floor_mesh) omk4_renderer_destroy_mesh(game->renderer, game->floor_mesh);
        if (game->box_mesh) omk4_renderer_destroy_mesh(game->renderer, game->box_mesh);
        if (game->rock_mesh) omk4_renderer_destroy_mesh(game->renderer, game->rock_mesh);
        gpu_geo_destroy(game->renderer, &game->shared_geo);
        gpu_geo_destroy(game->renderer, &game->share2_geo);
        gpu_geo_destroy(game->renderer, &game->mk4font_geo);
        gpu_geo_destroy(game->renderer, &game->cliff_geo);
        gpu_geo_destroy(game->renderer, &game->skbgnd_geo);
        gpu_geo_destroy(game->renderer, &game->logo_geo);
        gpu_geo_destroy(game->renderer, &game->select_geo);
        gpu_geo_destroy(game->renderer, &game->vs_geo);
        gpu_geo_destroy(game->renderer, &game->ladder_geo);
        for (int i = 0; i < (int)OMK4_STAGE_COUNT; i++) {
            gpu_geo_destroy(game->renderer, &game->stage_geos[i]);
        }
        for (int i = 0; i < (int)OMK4_FIGHTER_COUNT; i++) {
            gpu_geo_destroy(game->renderer, &game->portrait_geos[i]);
            for (int c = 0; c < 3; c++) {
                gpu_geo_destroy(game->renderer, &game->fighter_geos[i][c]);
            }
        }
        omk4_renderer_destroy(game->renderer);
        game->renderer = NULL;
    }

    if (game->audio) {
        omk4_audio_destroy(game->audio);
        game->audio = NULL;
    }
    if (game->input) {
        omk4_input_destroy(game->input);
        game->input = NULL;
    }
    if (game->platform) {
        omk4_platform_destroy(game->platform);
        game->platform = NULL;
    }
    if (game->has_cd_music) {
        omk4_cdmusic_shutdown(&game->cd_music);
        game->has_cd_music = false;
    }
    if (game->has_anim_pack) {
        omk4_anim_pack_free(&game->anim_pack);
        game->has_anim_pack = false;
    }
    if (game->has_fsys) {
        omk4_fsys_close(&game->fsys);
        game->has_fsys = false;
    }
    free(game);
}
