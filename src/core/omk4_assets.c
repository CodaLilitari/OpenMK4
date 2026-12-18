/*
 * OpenMK4 - MK4 visual, 3D geometry, skeletal animation, and manifest decoders.
 *
 * Clean-room 64-bit C11 implementation verified against 1998 US CD FILESYS.DAT
 * and MK4.EXE. Structure notes informed by MIT mk4decomp (see NOTICE).
 */
#include "omk4_assets.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_name(char *dst, size_t cap, const char *src)
{
    if (dst == NULL || cap == 0u) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* ---------------------------------------------------------------------------
 * Texture hashing & TGA decoder
 * --------------------------------------------------------------------------- */
uint64_t omk4_texture_compute_hash(uint32_t width, uint32_t height, const uint8_t *rgba)
{
    uint8_t dims[8];
    dims[0] = (uint8_t)(width & 0xFFu);
    dims[1] = (uint8_t)((width >> 8) & 0xFFu);
    dims[2] = (uint8_t)((width >> 16) & 0xFFu);
    dims[3] = (uint8_t)((width >> 24) & 0xFFu);
    dims[4] = (uint8_t)(height & 0xFFu);
    dims[5] = (uint8_t)((height >> 8) & 0xFFu);
    dims[6] = (uint8_t)((height >> 16) & 0xFFu);
    dims[7] = (uint8_t)((height >> 24) & 0xFFu);

    uint64_t h = omk4_fnv1a64_update(OMK4_FNV1A_64_OFFSET_BASIS, dims, sizeof(dims));
    if (rgba != NULL && width > 0u && height > 0u) {
        h = omk4_fnv1a64_update(h, rgba, (size_t)width * (size_t)height * 4u);
    }
    return h;
}

static void decode_tga_pixel(const uint8_t *src, uint8_t bpp,
                             const uint8_t *cmap, uint16_t cmap_first,
                             uint16_t cmap_len, uint8_t cmap_bpp,
                             bool is_gray, bool colorkey_black,
                             uint8_t out_rgba[4])
{
    uint8_t r = 0u, g = 0u, b = 0u, a = 255u;
    if (is_gray) {
        r = g = b = src[0];
        a = (bpp == 16u) ? src[1] : 255u;
    } else if (cmap != NULL) {
        uint16_t idx = src[0];
        if (idx >= cmap_first && (uint16_t)(idx - cmap_first) < cmap_len) {
            size_t cb = (size_t)(cmap_bpp + 7u) / 8u;
            const uint8_t *ce = cmap + (size_t)(idx - cmap_first) * cb;
            decode_tga_pixel(ce, cmap_bpp, NULL, 0u, 0u, 0u, false, false, out_rgba);
            r = out_rgba[0];
            g = out_rgba[1];
            b = out_rgba[2];
            a = out_rgba[3];
        }
    } else if (bpp == 16u) {
        uint16_t v = omk4_read_u16_le(src);
        r = omk4_5bit_to_8bit((uint32_t)(v >> 10));
        g = omk4_5bit_to_8bit((uint32_t)(v >> 5));
        b = omk4_5bit_to_8bit((uint32_t)v);
        a = 255u;
    } else if (bpp == 24u) {
        b = src[0];
        g = src[1];
        r = src[2];
        a = 255u;
    } else if (bpp == 32u) {
        b = src[0];
        g = src[1];
        r = src[2];
        a = src[3];
    }

    if (colorkey_black && r == 0u && g == 0u && b == 0u) {
        a = 0u;
    }
    out_rgba[0] = r;
    out_rgba[1] = g;
    out_rgba[2] = b;
    out_rgba[3] = a;
}

Omk4Result omk4_tga_decode(const uint8_t *data, size_t size,
                           const char *debug_name, bool colorkey_black,
                           Omk4Texture *out_tex)
{
    if (data == NULL || out_tex == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_tex, 0, sizeof(*out_tex));
    if (size < 18u) {
        return OMK4_ERR_FORMAT;
    }

    uint8_t  id_len     = data[0];
    uint8_t  cmap_type  = data[1];
    uint8_t  img_type   = data[2];
    uint16_t cmap_first = omk4_read_u16_le(data + 3u);
    uint16_t cmap_len   = omk4_read_u16_le(data + 5u);
    uint8_t  cmap_depth = data[7];
    uint16_t width      = omk4_read_u16_le(data + 12u);
    uint16_t height     = omk4_read_u16_le(data + 14u);
    uint8_t  bpp        = data[16];
    uint8_t  desc       = data[17];

    if (width == 0u || height == 0u) {
        return OMK4_ERR_FORMAT;
    }

    bool is_rle = (img_type == 9u || img_type == 10u || img_type == 11u);
    uint8_t base_type = is_rle ? (uint8_t)(img_type - 8u) : img_type;
    if (base_type != 1u && base_type != 2u && base_type != 3u) {
        return OMK4_ERR_UNSUPPORTED;
    }
    if (bpp != 8u && bpp != 16u && bpp != 24u && bpp != 32u) {
        return OMK4_ERR_UNSUPPORTED;
    }

    size_t pos = 18u + (size_t)id_len;
    const uint8_t *cmap = NULL;
    if (cmap_type == 1u) {
        size_t cmap_bytes = (size_t)cmap_len * (size_t)((cmap_depth + 7u) / 8u);
        if (pos + cmap_bytes > size) {
            return OMK4_ERR_FORMAT;
        }
        cmap = data + pos;
        pos += cmap_bytes;
    } else if (base_type == 1u) {
        return OMK4_ERR_FORMAT;
    }

    size_t pixel_bytes = (size_t)(bpp / 8u);
    size_t total_pixels = (size_t)width * (size_t)height;
    uint8_t *rgba = (uint8_t *)malloc(total_pixels * 4u);
    if (rgba == NULL) {
        return OMK4_ERR_NO_MEM;
    }

    bool top_down = ((desc & 0x20u) != 0u);
    bool flip_x = ((desc & 0x10u) != 0u);
    bool is_gray = (base_type == 3u);
    const uint8_t *use_cmap = (base_type == 1u) ? cmap : NULL;

    size_t p_idx = 0u;
    if (!is_rle) {
        if (pos + total_pixels * pixel_bytes > size) {
            free(rgba);
            return OMK4_ERR_FORMAT;
        }
        for (size_t i = 0u; i < total_pixels; ++i) {
            uint32_t sx = (uint32_t)(i % width);
            uint32_t sy = (uint32_t)(i / width);
            uint32_t dx = flip_x ? (width - 1u - sx) : sx;
            uint32_t dy = top_down ? sy : (height - 1u - sy);
            decode_tga_pixel(data + pos + i * pixel_bytes, bpp,
                             use_cmap, cmap_first, cmap_len, cmap_depth,
                             is_gray, colorkey_black,
                             rgba + ((size_t)dy * width + dx) * 4u);
        }
    } else {
        while (p_idx < total_pixels) {
            if (pos >= size) {
                free(rgba);
                return OMK4_ERR_FORMAT;
            }
            uint8_t pkt = data[pos++];
            uint32_t run = (uint32_t)(pkt & 0x7Fu) + 1u;
            if ((pkt & 0x80u) != 0u) {
                if (pos + pixel_bytes > size) {
                    free(rgba);
                    return OMK4_ERR_FORMAT;
                }
                uint8_t px[4];
                decode_tga_pixel(data + pos, bpp, use_cmap, cmap_first, cmap_len,
                                 cmap_depth, is_gray, colorkey_black, px);
                pos += pixel_bytes;
                for (uint32_t k = 0u; k < run && p_idx < total_pixels; ++k, ++p_idx) {
                    uint32_t sx = (uint32_t)(p_idx % width);
                    uint32_t sy = (uint32_t)(p_idx / width);
                    uint32_t dx = flip_x ? (width - 1u - sx) : sx;
                    uint32_t dy = top_down ? sy : (height - 1u - sy);
                    memcpy(rgba + ((size_t)dy * width + dx) * 4u, px, 4u);
                }
            } else {
                if (pos + (size_t)run * pixel_bytes > size) {
                    free(rgba);
                    return OMK4_ERR_FORMAT;
                }
                for (uint32_t k = 0u; k < run && p_idx < total_pixels; ++k, ++p_idx) {
                    uint32_t sx = (uint32_t)(p_idx % width);
                    uint32_t sy = (uint32_t)(p_idx / width);
                    uint32_t dx = flip_x ? (width - 1u - sx) : sx;
                    uint32_t dy = top_down ? sy : (height - 1u - sy);
                    decode_tga_pixel(data + pos, bpp, use_cmap, cmap_first, cmap_len,
                                     cmap_depth, is_gray, colorkey_black,
                                     rgba + ((size_t)dy * width + dx) * 4u);
                    pos += pixel_bytes;
                }
            }
        }
    }

    out_tex->width = width;
    out_tex->height = height;
    out_tex->rgba = rgba;
    out_tex->content_hash = omk4_texture_compute_hash(width, height, rgba);
    copy_name(out_tex->debug_name, sizeof(out_tex->debug_name), debug_name);
    return OMK4_OK;
}

Omk4Result omk4_tga_load_from_fsys(const Omk4FsysArchive *arc, const char *dev_path,
                                   bool colorkey_black, Omk4Texture *out_tex)
{
    if (arc == NULL || dev_path == NULL || out_tex == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    uint8_t *raw = NULL;
    size_t raw_size = 0u;
    Omk4Result r = omk4_fsys_read_path(arc, dev_path, &raw, &raw_size);
    if (r != OMK4_OK) {
        return r;
    }
    const char *base = strrchr(dev_path, '\\');
    base = (base != NULL) ? (base + 1) : dev_path;
    r = omk4_tga_decode(raw, raw_size, base, colorkey_black, out_tex);
    free(raw);
    return r;
}

void omk4_texture_free(Omk4Texture *tex)
{
    if (tex == NULL) {
        return;
    }
    free(tex->rgba);
    memset(tex, 0, sizeof(*tex));
}

/* ---------------------------------------------------------------------------
 * .GEO decoder: RLE-555 texture atlases + triangle-strip mesh blocks
 * --------------------------------------------------------------------------- */
static Omk4Result geo_decode_rle555(const uint8_t *src, size_t src_len,
                                    uint16_t width, uint16_t height,
                                    const char *debug_name,
                                    Omk4Texture *out_tex)
{
    memset(out_tex, 0, sizeof(*out_tex));
    if (width == 0u || height == 0u) {
        return OMK4_ERR_FORMAT;
    }
    uint8_t *rgba = (uint8_t *)calloc((size_t)width * (size_t)height, 4u);
    if (rgba == NULL) {
        return OMK4_ERR_NO_MEM;
    }

    size_t p = 0u;
    for (uint32_t y = 0u; y < height; ++y) {
        uint32_t x = 0u;
        uint8_t *row = rgba + (size_t)y * (size_t)width * 4u;
        while (x < width && p + 1u < src_len) {
            uint16_t tok = omk4_read_u16_le(src + p);
            p += 2u;
            if ((tok & 0x8000u) == 0u) {
                uint8_t r = omk4_5bit_to_8bit((uint32_t)(tok >> 10));
                uint8_t g = omk4_5bit_to_8bit((uint32_t)(tok >> 5));
                uint8_t b = omk4_5bit_to_8bit((uint32_t)tok);
                uint8_t a = (tok == 0u) ? 0u : 255u;
                row[x * 4u + 0u] = r;
                row[x * 4u + 1u] = g;
                row[x * 4u + 2u] = b;
                row[x * 4u + 3u] = a;
                ++x;
            } else {
                if (p >= src_len) {
                    break;
                }
                uint16_t c = (uint16_t)(tok & 0x7FFFu);
                uint8_t r = omk4_5bit_to_8bit((uint32_t)(c >> 10));
                uint8_t g = omk4_5bit_to_8bit((uint32_t)(c >> 5));
                uint8_t b = omk4_5bit_to_8bit((uint32_t)c);
                uint8_t a = (c == 0u) ? 0u : 255u;
                uint32_t run = src[p++];
                for (uint32_t k = 0u; k < run && x < width; ++k, ++x) {
                    row[x * 4u + 0u] = r;
                    row[x * 4u + 1u] = g;
                    row[x * 4u + 2u] = b;
                    row[x * 4u + 3u] = a;
                }
            }
        }
    }

    out_tex->width = width;
    out_tex->height = height;
    out_tex->rgba = rgba;
    out_tex->content_hash = omk4_texture_compute_hash(width, height, rgba);
    copy_name(out_tex->debug_name, sizeof(out_tex->debug_name), debug_name);
    return OMK4_OK;
}

static void read_geo_vtx(const uint8_t *base, uint32_t idx,
                         Omk4Vec3 *out_pos, Omk4Vec3 *out_nrm)
{
    const uint8_t *p = base + (size_t)idx * 12u;
    out_pos->x = (float)omk4_read_s16_le(p + 0u);
    out_pos->y = (float)omk4_read_s16_le(p + 2u);
    out_pos->z = (float)omk4_read_s16_le(p + 4u);

    /* MK4 .GEO stores 1.12 fixed-point smooth authored vertex normals in
     * (nz=+6, nx=+8, ny=+10) order (verified in DrawMeshBlock @ 0x004bb250:
     * TransformVertex(vtx+8, vtx+10, vtx+6) -> 99.7%-100% outward alignment). */
    float nz = (float)omk4_read_s16_le(p + 6u);
    float nx = (float)omk4_read_s16_le(p + 8u);
    float ny = (float)omk4_read_s16_le(p + 10u);
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (len > 1e-4f) {
        float inv = 1.0f / len;
        out_nrm->x = nx * inv;
        out_nrm->y = ny * inv;
        out_nrm->z = nz * inv;
    } else {
        out_nrm->x = 0.0f;
        out_nrm->y = 1.0f;
        out_nrm->z = 0.0f;
    }
}

static void bbox_expand(Omk4Vec3 *bmin, Omk4Vec3 *bmax, const Omk4Vec3 *p, bool *init)
{
    if (!(*init)) {
        *bmin = *p;
        *bmax = *p;
        *init = true;
        return;
    }
    if (p->x < bmin->x) bmin->x = p->x;
    if (p->y < bmin->y) bmin->y = p->y;
    if (p->z < bmin->z) bmin->z = p->z;
    if (p->x > bmax->x) bmax->x = p->x;
    if (p->y > bmax->y) bmax->y = p->y;
    if (p->z > bmax->z) bmax->z = p->z;
}

typedef struct GeoBlockMeta {
    uint16_t type;
    uint16_t tri_count;
    size_t   vtx_off;
    size_t   strip_off;
    size_t   tri_off;
    uint32_t nvert;
} GeoBlockMeta;

Omk4Result omk4_geo_decode(const uint8_t *data, size_t size,
                           const char *debug_name, Omk4GeoAsset *out_geo)
{
    if (data == NULL || out_geo == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_geo, 0, sizeof(*out_geo));
    copy_name(out_geo->name, sizeof(out_geo->name), debug_name);

    if (size < 12u) {
        return OMK4_ERR_FORMAT;
    }
    if (omk4_read_u32_le(data + 0u) != OMK4_GEO_MAGIC) {
        return OMK4_ERR_FORMAT;
    }
    uint32_t tex_rel = omk4_read_u32_le(data + 4u);
    /* Header +0x04 tex_offset is field-relative (LoadGeoAsset_Textures: blk+4+*(blk+4)). */
    size_t tex_chunk_off = 4u + (size_t)tex_rel;
    if (tex_chunk_off > size) {
        return OMK4_ERR_FORMAT;
    }

    /* 1. Decode texture chunk (if present; tiny stubs like vs_ns_ge.geo have 0 textures). */
    if (tex_chunk_off + 4u <= size) {
        uint32_t tcount = omk4_read_u32_le(data + tex_chunk_off);
        if (tcount > 64u) {
            return OMK4_ERR_FORMAT;
        }
        if (tcount > 0u) {
            out_geo->textures = (Omk4Texture *)calloc(tcount, sizeof(Omk4Texture));
            if (out_geo->textures == NULL) {
                return OMK4_ERR_NO_MEM;
            }
            size_t p = tex_chunk_off + 4u;
            for (uint32_t ti = 0u; ti < tcount; ++ti) {
                if (p + 8u > size) {
                    omk4_geo_free(out_geo);
                    return OMK4_ERR_FORMAT;
                }
                uint16_t w = omk4_read_u16_le(data + p + 0u);
                uint16_t h = omk4_read_u16_le(data + p + 2u);
                uint32_t dsz = omk4_read_u32_le(data + p + 4u);
                p += 8u;
                /* MK4 pads data_size to even bytes; final texture may omit trailing pad byte. */
                if (p + (size_t)dsz > size + 1u) {
                    omk4_geo_free(out_geo);
                    return OMK4_ERR_FORMAT;
                }
                size_t avail = (p + (size_t)dsz <= size) ? (size_t)dsz : (size - p);
                char tname[64];
                snprintf(tname, sizeof(tname), "%s#%u",
                         (debug_name != NULL) ? debug_name : "geo", ti);
                Omk4Result tr = geo_decode_rle555(data + p, avail, w, h, tname,
                                                  &out_geo->textures[ti]);
                if (tr != OMK4_OK) {
                    omk4_geo_free(out_geo);
                    return tr;
                }
                out_geo->tex_count = ti + 1u;
                size_t step = (size_t)(dsz & ~1u);
                p = (p + step <= size) ? (p + step) : size;
            }
        }
    }

    /* 2. Scan valid 3D mesh block headers in [0x0C .. tex_chunk_off). */
    size_t mesh_end = tex_chunk_off;
    uint32_t max_blocks = (mesh_end > 12u) ? (uint32_t)((mesh_end - 12u) / 16u) : 0u;
    if (max_blocks > 256u) {
        max_blocks = 256u;
    }
    GeoBlockMeta *metas = NULL;
    uint32_t bcount = 0u;
    if (max_blocks > 0u) {
        metas = (GeoBlockMeta *)malloc((size_t)max_blocks * sizeof(GeoBlockMeta));
        if (metas == NULL) {
            omk4_geo_free(out_geo);
            return OMK4_ERR_NO_MEM;
        }
    }

    size_t first_data_off = mesh_end;
    Omk4GeoSprite *sprites = NULL;
    uint32_t scount_sprites = 0u;
    if (max_blocks > 0u) {
        sprites = (Omk4GeoSprite *)malloc((size_t)max_blocks * sizeof(Omk4GeoSprite));
        if (sprites == NULL) {
            free(metas);
            omk4_geo_free(out_geo);
            return OMK4_ERR_NO_MEM;
        }
    }
    for (uint32_t bi = 0u; bi < max_blocks; ++bi) {
        size_t o = 12u + (size_t)bi * 16u;
        if (o + 16u > first_data_off) {
            break;
        }
        uint16_t typ = omk4_read_u16_le(data + o + 0u);

        /* Sprite block (bit 0x0080; seen as 0x0080, 0x0081, 0x0180, 0x0380):
         * a textured 2D quad (BillboardSheetDualEmit). Mesh types never set
         * bit 7, so this cannot swallow a mesh header. */
        if ((typ & 0x0080u) != 0u) {
            Omk4GeoSprite sp;
            sp.block_index = (uint16_t)bi;
            sp.type = typ;
            sp.tex_page = data[o + 2u];
            sp.group = data[o + 3u];
            sp.width = omk4_read_s16_le(data + o + 4u);
            sp.height = omk4_read_s16_le(data + o + 6u);
            sp.x0 = omk4_read_s16_le(data + o + 8u);
            sp.y0 = omk4_read_s16_le(data + o + 10u);
            sp.u0 = data[o + 12u];
            sp.v0 = data[o + 13u];
            sp.du = data[o + 14u];
            sp.dv = data[o + 15u];
            if ((uint32_t)sp.tex_page >= out_geo->tex_count || sp.width <= 0 ||
                sp.height <= 0 || sp.du == 0u || sp.dv == 0u) {
                break;
            }
            sprites[scount_sprites++] = sp;
            continue;
        }

        uint16_t cnt = omk4_read_u16_le(data + o + 2u);
        int32_t  ofs_a = omk4_read_s32_le(data + o + 4u);
        int32_t  ofs_b = omk4_read_s32_le(data + o + 8u);
        int32_t  ofs_c = omk4_read_s32_le(data + o + 12u);

        /* MK4 .GEO block type flags: low nibble 0..15 plus bit 6 (0x0040 = arena
         * floor mesh) and bit 8 (0x0100 = animated/additive VFX flames & glows). */
        if (cnt == 0u || (typ & (uint16_t)~0x0140u) > 15u) {
            break;
        }
        int64_t vtx_off = (int64_t)o + 4 + ofs_a;
        int64_t strip_off = (int64_t)o + 8 + ofs_b;
        int64_t tri_off = (int64_t)o + 12 + ofs_c;
        if (vtx_off <= 0 || strip_off <= 0 || tri_off <= 0
            || (size_t)vtx_off >= mesh_end
            || (size_t)strip_off >= mesh_end
            || (size_t)tri_off > mesh_end) {
            break;
        }

        size_t s = (size_t)strip_off;
        uint32_t total_tris = 0u;
        uint32_t total_verts = 0u;
        uint32_t strips = 0u;
        while (s + 4u <= mesh_end) {
            int16_t scount = omk4_read_s16_le(data + s + 2u);
            s += 4u;
            if (scount < 0) {
                break;
            }
            total_tris += (uint32_t)scount + 1u;
            total_verts += (uint32_t)scount + 3u;
            ++strips;
            if (strips > 4096u) {
                break;
            }
        }
        if (total_tris != (uint32_t)cnt) {
            break;
        }
        if ((size_t)vtx_off + (size_t)total_verts * 12u != (size_t)tri_off) {
            break;
        }
        if ((size_t)tri_off + (size_t)cnt * 8u > mesh_end) {
            break;
        }

        if ((size_t)strip_off < first_data_off) {
            first_data_off = (size_t)strip_off;
        }
        if ((size_t)vtx_off < first_data_off) {
            first_data_off = (size_t)vtx_off;
        }

        metas[bcount].type = typ;
        metas[bcount].tri_count = cnt;
        metas[bcount].vtx_off = (size_t)vtx_off;
        metas[bcount].strip_off = (size_t)strip_off;
        metas[bcount].tri_off = (size_t)tri_off;
        metas[bcount].nvert = total_verts;
        ++bcount;
    }

    if (scount_sprites > 0u) {
        out_geo->sprites = sprites;
        out_geo->sprite_count = scount_sprites;
    } else {
        free(sprites);
    }

    if (bcount > 0u) {
        out_geo->submeshes = (Omk4GeoSubmesh *)calloc(bcount, sizeof(Omk4GeoSubmesh));
        if (out_geo->submeshes == NULL) {
            free(metas);
            omk4_geo_free(out_geo);
            return OMK4_ERR_NO_MEM;
        }
        out_geo->submesh_count = bcount;
        out_geo->has_mesh = true;

        bool asset_bbox_init = false;
        for (uint32_t bi = 0u; bi < bcount; ++bi) {
            const GeoBlockMeta *m = &metas[bi];
            Omk4GeoSubmesh *sm = &out_geo->submeshes[bi];
            sm->block_index = (uint16_t)bi;
            sm->block_type = m->type;
            sm->triangle_count = m->tri_count;
            sm->vertex_count = (uint32_t)m->tri_count * 3u;
            if (m->type == 1u) {
                out_geo->primary_submesh_count++;
            }

            sm->vertices = (Omk4GeoVertex *)malloc((size_t)sm->vertex_count * sizeof(Omk4GeoVertex));
            if (sm->vertices == NULL) {
                free(metas);
                omk4_geo_free(out_geo);
                return OMK4_ERR_NO_MEM;
            }

            const uint8_t *vbase = data + m->vtx_off;
            const uint8_t *tbase = data + m->tri_off;
            size_t s = m->strip_off;
            uint32_t vcursor = 0u;
            uint32_t tcursor = 0u;
            bool sm_bbox_init = false;

            while (s + 4u <= mesh_end && tcursor < m->tri_count) {
                uint16_t sflag = omk4_read_u16_le(data + s + 0u);
                int16_t  scount = omk4_read_s16_le(data + s + 2u);
                s += 4u;
                if (scount < 0) {
                    break;
                }

                Omk4Vec3 p0, n0, p1, n1, p2, n2;
                read_geo_vtx(vbase, vcursor + 0u, &p0, &n0);
                read_geo_vtx(vbase, vcursor + 1u, &p1, &n1);
                vcursor += 2u;

                for (int32_t i = 0; i <= (int32_t)scount && tcursor < m->tri_count; ++i) {
                    read_geo_vtx(vbase, vcursor++, &p2, &n2);
                    const uint8_t *te = tbase + (size_t)tcursor * 8u;
                    uint16_t tpage = te[0];
                    uint16_t tidx = te[1];
                    if (out_geo->tex_count > 0u && tpage >= out_geo->tex_count) {
                        tpage = (uint16_t)(tpage % out_geo->tex_count);
                    }
                    if (tcursor == 0u) {
                        sm->primary_tex_page = tpage;
                    }

                    float u0 = ((float)te[2] + 0.5f) / 256.0f;
                    float v0 = ((float)te[3] + 0.5f) / 256.0f;
                    float u1 = ((float)te[4] + 0.5f) / 256.0f;
                    float v1 = ((float)te[5] + 0.5f) / 256.0f;
                    float u2 = ((float)te[6] + 0.5f) / 256.0f;
                    float v2 = ((float)te[7] + 0.5f) / 256.0f;

                    bool flip = (((uint32_t)i ^ (uint32_t)sflag) & 1u) != 0u;
                    Omk4GeoVertex *out_v = sm->vertices + (size_t)tcursor * 3u;

                    Omk4Vec3 tp[3] = { flip ? p1 : p0, flip ? p0 : p1, p2 };
                    Omk4Vec3 tn[3] = { flip ? n1 : n0, flip ? n0 : n1, n2 };
                    float    tu[3] = { flip ? u1 : u0, flip ? u0 : u1, u2 };
                    float    tv[3] = { flip ? v1 : v0, flip ? v0 : v1, v2 };

                    for (int k = 0; k < 3; ++k) {
                        out_v[k].px = tp[k].x;
                        out_v[k].py = tp[k].y;
                        out_v[k].pz = tp[k].z;
                        out_v[k].nx = tn[k].x;
                        out_v[k].ny = tn[k].y;
                        out_v[k].nz = tn[k].z;
                        out_v[k].u = tu[k];
                        out_v[k].v = tv[k];
                        out_v[k].r = 255u;
                        out_v[k].g = 255u;
                        out_v[k].b = 255u;
                        out_v[k].a = 255u;
                        out_v[k].tex_index = tidx;
                        out_v[k].tex_page = tpage;
                        bbox_expand(&sm->bbox_min, &sm->bbox_max, &tp[k], &sm_bbox_init);
                        bbox_expand(&out_geo->bbox_min, &out_geo->bbox_max, &tp[k], &asset_bbox_init);
                    }

                    /* Advance triangle-strip sliding window: v0 <- v1, v1 <- v2. */
                    p0 = p1; n0 = n1;
                    p1 = p2; n1 = n2;
                    ++tcursor;
                }
            }
        }
    }

    free(metas);
    return OMK4_OK;
}

Omk4Result omk4_geo_load_from_fsys(const Omk4FsysArchive *arc, const char *geo_filename,
                                   Omk4GeoAsset *out_geo)
{
    if (arc == NULL || geo_filename == NULL || out_geo == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    uint8_t *raw = NULL;
    size_t raw_size = 0u;
    Omk4Result r = omk4_fsys_read_geo(arc, geo_filename, &raw, &raw_size);
    if (r != OMK4_OK) {
        return r;
    }
    r = omk4_geo_decode(raw, raw_size, geo_filename, out_geo);
    free(raw);
    return r;
}

void omk4_geo_free(Omk4GeoAsset *geo)
{
    if (geo == NULL) {
        return;
    }
    if (geo->textures != NULL) {
        for (uint32_t i = 0u; i < geo->tex_count; ++i) {
            omk4_texture_free(&geo->textures[i]);
        }
        free(geo->textures);
    }
    if (geo->submeshes != NULL) {
        for (uint32_t i = 0u; i < geo->submesh_count; ++i) {
            free(geo->submeshes[i].vertices);
        }
        free(geo->submeshes);
    }
    free(geo->sprites);
    memset(geo, 0, sizeof(*geo));
}

/* ---------------------------------------------------------------------------
 * .AP0 / .AP1 Animation Pack & Bitstream Decoder
 * Static numeric descriptor table (612 clips: {frame_count, node_count})
 * verified from 1998 US CD MK4.EXE @ 0x004FDD6C.
 * --------------------------------------------------------------------------- */
typedef struct CdAnimDesc {
    uint16_t frames;
    uint16_t nodes;
} CdAnimDesc;

static const CdAnimDesc k_cd_anim_descs[612] = {
    {13,18}, {20,18}, {9,18}, {20,18}, {30,18}, {25,18}, {13,18}, {22,18}, {29,18}, {12,18}, {3,18}, {8,18},
    {58,18}, {56,18}, {80,18}, {20,18}, {36,18}, {14,18}, {45,18}, {47,18}, {6,18}, {7,18}, {5,18}, {36,18},
    {10,18}, {42,18}, {14,18}, {22,18}, {30,18}, {40,18}, {62,18}, {158,18}, {129,18}, {77,18}, {104,18}, {44,18},
    {104,18}, {66,18}, {100,18}, {29,18}, {60,18}, {75,18}, {128,18}, {112,18}, {100,18}, {150,18}, {90,18}, {94,18},
    {102,18}, {54,18}, {155,18}, {117,18}, {11,18}, {13,18}, {13,18}, {6,18}, {6,18}, {6,18}, {10,18}, {6,18},
    {6,18}, {30,18}, {44,18}, {46,18}, {45,18}, {11,18}, {18,18}, {18,18}, {23,18}, {61,18}, {28,18}, {28,18},
    {9,18}, {15,18}, {45,18}, {65,18}, {49,18}, {40,18}, {45,18}, {61,18}, {75,18}, {79,18}, {45,18}, {117,18},
    {72,18}, {55,18}, {10,18}, {20,18}, {10,18}, {15,18}, {13,18}, {9,18}, {6,18}, {3,18}, {31,18}, {11,18},
    {11,18}, {9,18}, {40,18}, {30,18}, {45,18}, {9,18}, {65,18}, {50,18}, {30,18}, {30,18}, {22,18}, {70,18},
    {57,18}, {29,18}, {27,18}, {136,18}, {23,18}, {89,18}, {100,18}, {19,18}, {50,18}, {19,18}, {50,18}, {166,18},
    {120,18}, {186,18}, {140,18}, {101,18}, {119,18}, {119,18}, {15,18}, {40,18}, {110,18}, {70,18}, {40,18}, {80,18},
    {60,18}, {36,18}, {18,18}, {10,18}, {24,18}, {48,18}, {22,18}, {14,18}, {63,18}, {17,18}, {17,18}, {29,18},
    {44,18}, {117,18}, {158,18}, {124,18}, {90,18}, {40,18}, {28,18}, {46,18}, {42,18}, {26,18}, {58,18}, {86,18},
    {22,18}, {131,18}, {47,18}, {73,18}, {100,18}, {24,18}, {138,18}, {112,18}, {90,18}, {47,18}, {6,18}, {60,18},
    {29,18}, {43,18}, {8,18}, {35,18}, {22,18}, {23,18}, {27,18}, {22,18}, {25,18}, {60,18}, {28,18}, {54,18},
    {20,18}, {83,18}, {65,18}, {34,18}, {16,18}, {16,18}, {20,18}, {16,18}, {16,18}, {30,18}, {16,18}, {16,18},
    {35,18}, {16,18}, {24,18}, {29,18}, {16,18}, {29,18}, {41,18}, {17,18}, {41,18}, {58,18}, {45,18}, {112,18},
    {386,18}, {8,18}, {100,18}, {5,18}, {61,18}, {15,18}, {37,18}, {29,18}, {10,18}, {30,18}, {10,18}, {30,18},
    {22,18}, {5,18}, {5,18}, {33,18}, {5,18}, {32,18}, {5,18}, {4,18}, {12,18}, {10,18}, {60,18}, {60,18},
    {40,18}, {45,18}, {45,18}, {45,18}, {30,18}, {45,18}, {45,18}, {43,18}, {43,18}, {45,18}, {37,18}, {41,18},
    {45,18}, {30,18}, {31,18}, {28,18}, {49,18}, {10,18}, {31,18}, {5,18}, {13,18}, {12,18}, {32,18}, {10,18},
    {10,18}, {5,18}, {5,18}, {5,18}, {39,18}, {5,18}, {39,18}, {5,18}, {10,18}, {28,18}, {10,18}, {10,18},
    {10,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18},
    {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {30,18}, {45,18}, {40,18}, {35,18}, {35,18}, {45,18},
    {50,18}, {49,18}, {35,18}, {73,18}, {35,18}, {20,18}, {23,18}, {19,18}, {21,18}, {19,18}, {20,18}, {35,18},
    {18,18}, {9,18}, {8,18}, {20,18}, {28,18}, {3,18}, {14,18}, {24,18}, {25,18}, {15,18}, {28,18}, {19,18},
    {10,18}, {39,18}, {13,18}, {10,18}, {20,18}, {8,18}, {8,18}, {83,18}, {68,18}, {33,18}, {5,18}, {38,18},
    {14,18}, {14,18}, {20,18}, {8,18}, {15,18}, {42,18}, {20,18}, {36,18}, {45,18}, {45,18}, {17,18}, {40,18},
    {40,18}, {63,18}, {59,18}, {59,18}, {33,18}, {179,18}, {52,18}, {73,18}, {54,18}, {100,18}, {71,18}, {84,18},
    {130,18}, {52,18}, {30,18}, {59,18}, {150,18}, {49,18}, {60,18}, {57,18}, {151,18}, {78,18}, {43,18}, {76,18},
    {121,18}, {76,18}, {164,18}, {31,18}, {76,18}, {17,18}, {10,18}, {45,18}, {16,18}, {146,18}, {103,18}, {30,18},
    {40,18}, {20,18}, {138,18}, {100,18}, {37,18}, {37,18}, {35,18}, {50,18}, {47,18}, {10,18}, {91,18}, {50,18},
    {250,18}, {141,18}, {97,9}, {74,18}, {129,18}, {1,18}, {145,18}, {170,18}, {25,18}, {25,18}, {15,18}, {141,18},
    {77,18}, {196,18}, {27,18}, {18,18}, {386,18}, {18,18}, {238,18}, {238,18}, {205,18}, {61,18}, {377,18}, {377,18},
    {143,18}, {75,18}, {310,18}, {310,18}, {49,18}, {1,18}, {9,18}, {130,18}, {108,18}, {30,18}, {519,13}, {289,18},
    {252,18}, {30,18}, {135,6}, {30,6}, {252,18}, {94,18}, {89,6}, {70,6}, {194,18}, {51,4}, {125,4}, {415,18},
    {339,18}, {258,18}, {380,20}, {281,18}, {74,18}, {24,18}, {15,18}, {45,18}, {440,18}, {402,18}, {336,18}, {30,18},
    {31,18}, {31,18}, {201,6}, {151,6}, {35,18}, {1,18}, {1,18}, {1,18}, {1,18}, {1,18}, {1,18}, {1,18},
    {1,18}, {1,18}, {74,18}, {85,18}, {43,18}, {130,18}, {56,18}, {189,18}, {133,18}, {180,18}, {133,18}, {29,18},
    {171,18}, {221,18}, {39,18}, {65,18}, {44,18}, {268,18}, {50,18}, {40,18}, {132,18}, {161,18}, {209,18}, {31,18},
    {61,18}, {64,18}, {87,18}, {21,18}, {16,18}, {36,18}, {55,18}, {20,18}, {35,18}, {17,18}, {40,18}, {19,18},
    {21,18}, {40,18}, {45,18}, {55,18}, {160,18}, {83,18}, {10,18}, {90,18}, {10,18}, {40,18}, {100,18}, {10,18},
    {80,18}, {40,18}, {57,18}, {30,18}, {67,18}, {21,18}, {36,18}, {1,18}, {40,18}, {10,18}, {1,18}, {20,18},
    {19,18}, {20,18}, {169,18}, {55,18}, {107,18}, {50,18}, {11,18}, {34,18}, {100,18}, {1,18}, {41,18}, {27,18},
    {95,18}, {76,18}, {120,18}, {140,18}, {29,18}, {24,18}, {45,18}, {24,18}, {65,18}, {60,18}, {17,18}, {38,18},
    {21,18}, {200,20}, {12,18}, {40,18}, {16,18}, {10,18}, {107,18}, {77,18}, {9,18}, {56,18}, {66,18}, {60,18},
    {105,18}, {51,18}, {160,18}, {40,18}, {34,18}, {39,18}, {16,18}, {79,18}, {73,18}, {79,18}, {41,18}, {51,18},
    {19,18}, {61,18}, {73,18}, {19,18}, {61,18}, {204,18}, {39,18}, {15,18}, {76,18}, {21,18}, {39,18}, {15,18},
    {65,18}, {115,18}, {49,24}, {35,24}, {78,24}, {38,24}, {49,18}, {38,18}, {78,18}, {48,18}, {131,18}, {47,24},
    {24,24}, {48,24}, {38,24}, {32,24}, {25,24}, {33,24}, {118,24}, {5,24}, {102,24}, {55,24}, {31,24}, {57,24},
    {37,24}, {52,24}, {30,24}, {19,24}, {48,24}, {24,24}, {48,18}, {24,18}, {60,24}, {141,24}, {141,18}, {36,18}
};

Omk4Result omk4_anim_pack_load_mem(const uint8_t *ap0, size_t ap0_size,
                                   const uint8_t *ap1, size_t ap1_size,
                                   Omk4AnimPack *out_pack)
{
    if (ap0 == NULL || ap1 == NULL || out_pack == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_pack, 0, sizeof(*out_pack));
    if (ap0_size < OMK4_ANIM_AP0_HDR + 4u) {
        return OMK4_ERR_FORMAT;
    }

    memcpy(out_pack->ap0_header, ap0, OMK4_ANIM_AP0_HDR);

    /* Count records until 0xFFFF sentinel. */
    uint32_t count = 0u;
    size_t p = OMK4_ANIM_AP0_HDR;
    uint32_t total_sz = 0u;
    while (p + 4u <= ap0_size) {
        uint16_t rec = omk4_read_u16_le(ap0 + p);
        uint16_t sz = omk4_read_u16_le(ap0 + p + 2u);
        p += 4u;
        if (rec == 0xFFFFu) {
            break;
        }
        total_sz += sz;
        ++count;
    }
    if (count == 0u || (size_t)total_sz > ap1_size) {
        return OMK4_ERR_FORMAT;
    }

    out_pack->clips = (Omk4AnimClipInfo *)calloc(count, sizeof(Omk4AnimClipInfo));
    out_pack->ap1_data = (uint8_t *)malloc(ap1_size);
    if (out_pack->clips == NULL || out_pack->ap1_data == NULL) {
        omk4_anim_pack_free(out_pack);
        return OMK4_ERR_NO_MEM;
    }
    memcpy(out_pack->ap1_data, ap1, ap1_size);
    out_pack->ap1_size = ap1_size;
    out_pack->clip_count = count;

    p = OMK4_ANIM_AP0_HDR;
    uint32_t off = 0u;
    for (uint32_t i = 0u; i < count; ++i) {
        uint16_t rec = omk4_read_u16_le(ap0 + p);
        uint16_t sz = omk4_read_u16_le(ap0 + p + 2u);
        p += 4u;
        uint16_t id = (uint16_t)(rec & 0x7FFFu);
        out_pack->clips[i].id = id;
        out_pack->clips[i].compressed = ((rec & 0x8000u) != 0u);
        out_pack->clips[i].size_bytes = sz;
        out_pack->clips[i].ap1_offset = off;
        if (id < 612u) {
            out_pack->clips[i].frame_count = k_cd_anim_descs[id].frames;
            out_pack->clips[i].node_count = k_cd_anim_descs[id].nodes;
        } else {
            out_pack->clips[i].frame_count = 1u;
            out_pack->clips[i].node_count = 18u;
        }
        off += sz;
    }
    return OMK4_OK;
}

Omk4Result omk4_anim_pack_load(const Omk4FsysArchive *arc, Omk4AnimPack *out_pack)
{
    if (arc == NULL || out_pack == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (omk4_fsys_entry_count(arc) < 2u) {
        return OMK4_ERR_NOT_FOUND;
    }
    uint8_t *ap0 = NULL;
    size_t ap0_size = 0u;
    uint8_t *ap1 = NULL;
    size_t ap1_size = 0u;

    Omk4Result r = omk4_fsys_read_index(arc, 0u, &ap0, &ap0_size);
    if (r != OMK4_OK) {
        return r;
    }
    r = omk4_fsys_read_index(arc, 1u, &ap1, &ap1_size);
    if (r != OMK4_OK) {
        free(ap0);
        return r;
    }
    r = omk4_anim_pack_load_mem(ap0, ap0_size, ap1, ap1_size, out_pack);
    free(ap0);
    free(ap1);
    return r;
}

void omk4_anim_pack_free(Omk4AnimPack *pack)
{
    if (pack == NULL) {
        return;
    }
    free(pack->clips);
    free(pack->ap1_data);
    memset(pack, 0, sizeof(*pack));
}

const Omk4AnimClipInfo *omk4_anim_clip_info(const Omk4AnimPack *pack, uint16_t clip_id)
{
    if (pack == NULL || pack->clips == NULL) {
        return NULL;
    }
    if (clip_id < pack->clip_count && pack->clips[clip_id].id == clip_id) {
        return &pack->clips[clip_id];
    }
    for (uint32_t i = 0u; i < pack->clip_count; ++i) {
        if (pack->clips[i].id == clip_id) {
            return &pack->clips[i];
        }
    }
    return NULL;
}

typedef struct AnimBitReader {
    const uint8_t *blob;
    size_t         size;
    size_t         byte_pos; /* Byte offset of next dword to pull (4-byte aligned) */
    uint32_t       buf;
    int            bits;
} AnimBitReader;

static uint32_t anim_pull_at(const AnimBitReader *br, size_t off)
{
    if (off + 4u <= br->size) {
        return omk4_read_u32_le(br->blob + off);
    }
    uint8_t tmp[4] = { 0, 0, 0, 0 };
    if (off < br->size) {
        memcpy(tmp, br->blob + off, br->size - off);
    }
    return omk4_read_u32_le(tmp);
}

static uint32_t anim_pull(AnimBitReader *br)
{
    uint32_t w = anim_pull_at(br, br->byte_pos);
    br->byte_pos += 4u;
    return w;
}

static uint32_t anim_read(AnimBitReader *br, int n)
{
    if (n <= 0) {
        return 0u;
    }
    uint32_t mask = (n >= 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);
    int had = br->bits;
    br->bits -= n;
    if (br->bits < 0) {
        uint32_t nw = anim_pull(br);
        uint32_t out = ((nw << had) + br->buf) & mask;
        br->buf = nw >> (-br->bits);
        br->bits += 32;
        return out;
    }
    uint32_t out = br->buf & mask;
    br->buf >>= n;
    return out;
}

/* Matches CD Anim_DecodeBitstream (0x004013A0): peek 8 bits across dword boundary. */
static uint8_t anim_peek8(const AnimBitReader *br)
{
    uint32_t v = br->buf;
    if (br->bits < 8) {
        uint32_t nw = anim_pull_at(br, br->byte_pos);
        v = (nw << br->bits) + br->buf;
    }
    return (uint8_t)(v & 0xFFu);
}

static void anim_seek(AnimBitReader *br, uint32_t delta)
{
    uint64_t pos = (uint64_t)br->byte_pos * 8u - (uint64_t)br->bits + (uint64_t)delta;
    uint32_t frac = (uint32_t)(pos & 31u);
    br->byte_pos = (size_t)((pos >> 3) & ~(uint64_t)3u);
    br->buf = anim_pull(br) >> frac;
    br->bits = 32 - (int)frac;
}

static void unpack_bone_11_11_10(uint32_t packed, int16_t out_bam[3], Omk4Vec3 *out_rad)
{
    int32_t bx = (int32_t)(packed & 0x7FFu);
    if ((bx & 0x400) != 0) bx -= 0x800;
    int32_t by = (int32_t)((packed >> 11) & 0x7FFu);
    if ((by & 0x400) != 0) by -= 0x800;
    int32_t bz = (int32_t)((packed >> 22) & 0x3FFu);
    if ((bz & 0x200) != 0) bz -= 0x400;

    out_bam[0] = (int16_t)(bx << 1);
    out_bam[1] = (int16_t)(by << 1);
    out_bam[2] = (int16_t)(bz << 2);

    out_rad->x = omk4_bam_to_rad(out_bam[0]);
    out_rad->y = omk4_bam_to_rad(out_bam[1]);
    out_rad->z = omk4_bam_to_rad(out_bam[2]);
}

Omk4Result omk4_anim_decode_frame(const Omk4AnimPack *pack, uint16_t clip_id,
                                  uint32_t frame_index, Omk4AnimPose *out_pose)
{
    if (pack == NULL || out_pose == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_pose, 0, sizeof(*out_pose));

    const Omk4AnimClipInfo *clip = omk4_anim_clip_info(pack, clip_id);
    if (clip == NULL) {
        return OMK4_ERR_NOT_FOUND;
    }
    if (clip->frame_count == 0u) {
        return OMK4_ERR_FORMAT;
    }
    uint32_t frame = frame_index % clip->frame_count;
    if ((size_t)clip->ap1_offset + (size_t)clip->size_bytes > pack->ap1_size) {
        return OMK4_ERR_BOUNDS;
    }
    const uint8_t *blob = pack->ap1_data + clip->ap1_offset;
    size_t blob_size = clip->size_bytes;

    if (!clip->compressed) {
        /* Uncompressed: raw s32[frames][node_count]. */
        size_t stride = (size_t)clip->node_count * 4u;
        size_t foff = (size_t)frame * stride;
        if (foff + stride > blob_size) {
            return OMK4_ERR_FORMAT;
        }
        uint32_t nc = clip->node_count;
        if (nc >= 3u) {
            out_pose->root_translation.x = (float)omk4_read_s32_le(blob + foff + 0u) / 65536.0f;
            out_pose->root_translation.y = (float)omk4_read_s32_le(blob + foff + 4u) / 65536.0f;
            out_pose->root_translation.z = (float)omk4_read_s32_le(blob + foff + 8u) / 65536.0f;
        }
        uint32_t nbones = (nc > 3u) ? (nc - 3u) : 0u;
        if (nbones > OMK4_ANIM_MAX_BONES) {
            nbones = OMK4_ANIM_MAX_BONES;
        }
        out_pose->bone_count = nbones;
        for (uint32_t b = 0u; b < nbones; ++b) {
            uint32_t w = omk4_read_u32_le(blob + foff + (size_t)(3u + b) * 4u);
            out_pose->packed_words[b] = w;
            unpack_bone_11_11_10(w, out_pose->bone_bam[b], &out_pose->bone_euler_rad[b]);
        }
        return OMK4_OK;
    }

    /* Compressed 11/11/10 bit-packed stream (Anim_DecodeBitstream @ 0x004013A0). */
    if (blob_size < 28u) {
        return OMK4_ERR_FORMAT;
    }
    uint32_t nbones = (clip->node_count > 3u) ? (clip->node_count - 3u) : 0u;
    if (nbones > OMK4_ANIM_MAX_BONES) {
        return OMK4_ERR_FORMAT;
    }

    AnimBitReader br;
    br.blob = blob;
    br.size = blob_size;
    br.byte_pos = 0u;
    br.bits = 32;

    uint32_t scale0 = anim_pull(&br);
    uint32_t bias0  = anim_pull(&br);
    uint32_t scale1 = anim_pull(&br);
    uint32_t bias1  = anim_pull(&br);
    uint32_t scale2 = anim_pull(&br);
    uint32_t bias2  = anim_pull(&br);
    br.buf = anim_pull(&br);

    uint32_t skip = frame;
    for (;;) {
        uint32_t d = anim_read(&br, 13);
        if (skip < 16u) {
            break;
        }
        skip -= 16u;
        anim_seek(&br, d);
    }

    uint8_t keyed[OMK4_ANIM_MAX_BONES * 3u];
    uint8_t extra[OMK4_ANIM_MAX_BONES * 3u];
    uint8_t nib[OMK4_ANIM_MAX_BONES * 3u];
    uint8_t span[OMK4_ANIM_MAX_BONES * 3u];
    int32_t delta[OMK4_ANIM_MAX_BONES * 3u];
    memset(keyed, 0, sizeof(keyed));
    memset(extra, 0, sizeof(extra));
    memset(nib, 0, sizeof(nib));
    memset(span, 0, sizeof(span));
    memset(delta, 0, sizeof(delta));

    /* Pass 1: keyed flag, signed 11/11/10 delta, 8-bit span. */
    for (uint32_t i = 0u; i < nbones; ++i) {
        for (uint32_t k = 0u; k < 3u; ++k) {
            uint32_t idx = i * 3u + k;
            uint32_t flag = anim_read(&br, 1);
            int shift = (int)(k >> 1);
            int nb = 11 - shift;
            int32_t v = (int32_t)(anim_read(&br, nb) << shift);
            if ((v & 0x400) != 0) {
                v -= 0x800;
            }
            keyed[idx] = (uint8_t)flag;
            delta[idx] = v;
            if (flag != 0u) {
                span[idx] = (uint8_t)anim_read(&br, 8);
            }
        }
    }

    int32_t repeats = 0;
    if (skip > 7u) {
        repeats = (int32_t)skip - 7;
    } else {
        int32_t lim = 7;
        uint32_t last = clip->frame_count - 1u;
        if (frame >= (last & 0xFFFFFFF0u)) {
            int32_t low = (int32_t)(last & 0x0Fu);
            if (low < lim) {
                lim = low;
            }
        }
        repeats = lim - (int32_t)skip;
    }

    uint32_t s0 = anim_read(&br, 8);
    uint32_t s1 = anim_read(&br, 8);
    uint32_t s2 = anim_read(&br, 8);

    /* Pass 2: base 4-bit nibbles. */
    for (uint32_t i = 0u; i < nbones; ++i) {
        for (uint32_t k = 0u; k < 3u; ++k) {
            uint32_t idx = i * 3u + k;
            if (keyed[idx] == 0u) {
                continue;
            }
            uint32_t n4 = anim_read(&br, 4);
            nib[idx] = (uint8_t)n4;
            if (n4 == 0u) {
                uint32_t ex = anim_read(&br, 8);
                if (repeats == 0) {
                    extra[idx] = (uint8_t)ex;
                }
            }
        }
    }

    /* Mid-block 12-bit seek when skip > 7. */
    {
        uint32_t d = anim_read(&br, 12);
        if (skip > 7u) {
            anim_seek(&br, d);
        }
    }

    /* Pass 3: delta-coded frames via AP0's 256-entry ANIM_NIBTAB. */
    while (repeats-- > 0) {
        if (repeats == 0) {
            s0 = anim_read(&br, 8);
            s1 = anim_read(&br, 8);
            s2 = anim_read(&br, 8);
        } else {
            (void)anim_read(&br, 24);
        }
        for (uint32_t i = 0u; i < nbones; ++i) {
            for (uint32_t k = 0u; k < 3u; ++k) {
                uint32_t idx = i * 3u + k;
                if (keyed[idx] == 0u) {
                    continue;
                }
                uint8_t look = anim_peek8(&br);
                uint16_t ent = omk4_read_u16_le(pack->ap0_header + (size_t)look * 2u);
                int used = (int)(ent & 0x0Fu);
                int32_t add = (int32_t)(ent >> 7);
                (void)anim_read(&br, used);
                uint32_t sum = ((uint32_t)nib[idx] + (uint32_t)add) & 0x0Fu;
                nib[idx] = (uint8_t)sum;
                if (sum == 0u) {
                    uint32_t ex = anim_read(&br, 8);
                    if (repeats == 0) {
                        extra[idx] = (uint8_t)ex;
                    }
                }
            }
        }
    }

    int32_t r0 = (int32_t)((((uint64_t)(s0 & 0xFFu) * (uint64_t)scale0) >> 8) + bias0);
    int32_t r1 = (int32_t)((((uint64_t)(s1 & 0xFFu) * (uint64_t)scale1) >> 8) + bias1);
    int32_t r2 = (int32_t)((((uint64_t)(s2 & 0xFFu) * (uint64_t)scale2) >> 8) + bias2);
    out_pose->root_translation.x = (float)r0 / 65536.0f;
    out_pose->root_translation.y = (float)r1 / 65536.0f;
    out_pose->root_translation.z = (float)r2 / 65536.0f;

    out_pose->bone_count = nbones;
    for (uint32_t i = 0u; i < nbones; ++i) {
        uint32_t packed = 0u;
        uint32_t shift = 0u;
        for (uint32_t k = 0u; k < 3u; ++k) {
            uint32_t idx = i * 3u + k;
            int32_t v;
            if (keyed[idx] == 0u) {
                v = delta[idx];
            } else if (nib[idx] == 0u) {
                v = (int32_t)(int8_t)extra[idx] * 8;
            } else {
                v = (int32_t)span[idx] * ((int32_t)nib[idx] - 1) + delta[idx];
            }
            uint32_t uv = ((uint32_t)v & 0x7FFu) >> (k >> 1);
            packed += uv << shift;
            shift += 11u;
        }
        out_pose->packed_words[i] = packed;
        unpack_bone_11_11_10(packed, out_pose->bone_bam[i], &out_pose->bone_euler_rad[i]);
    }
    return OMK4_OK;
}

/* Standard 15-bone MK4 humanoid skeleton layout. */
static const Omk4SkelBoneDef k_fighter_bones[15] = {
    { "pelvis",      -1,  0, {  0.0f,  0.0f,  0.0f } },
    { "torso",        0,  1, {  0.0f,  0.22f, 0.0f } },
    { "head",         1,  2, {  0.0f,  0.34f, 0.0f } },
    { "upper_arm_l",  1,  3, { -0.22f, 0.24f, 0.0f } },
    { "forearm_l",    3,  4, { -0.18f,-0.16f, 0.0f } },
    { "hand_l",       4,  5, { -0.12f,-0.14f, 0.0f } },
    { "upper_arm_r",  1,  6, {  0.22f, 0.24f, 0.0f } },
    { "forearm_r",    6,  7, {  0.18f,-0.16f, 0.0f } },
    { "hand_r",       7,  8, {  0.12f,-0.14f, 0.0f } },
    { "thigh_l",      0,  9, { -0.12f,-0.08f, 0.0f } },
    { "shin_l",       9, 10, {  0.0f, -0.34f, 0.0f } },
    { "foot_l",      10, 11, {  0.0f, -0.32f, 0.08f } },
    { "thigh_r",      0, 12, {  0.12f,-0.08f, 0.0f } },
    { "shin_r",      12, 13, {  0.0f, -0.34f, 0.0f } },
    { "foot_r",      13, 14, {  0.0f, -0.32f, 0.08f } }
};

const Omk4SkelBoneDef *omk4_fighter_skeleton_defs(uint32_t *out_count)
{
    if (out_count != NULL) {
        *out_count = (uint32_t)(sizeof(k_fighter_bones) / sizeof(k_fighter_bones[0]));
    }
    return k_fighter_bones;
}

/* ---------------------------------------------------------------------------
 * Authoritative MK4 Fighter, Stage, and UI Manifest Tables
 * All filenames verified against 1998 US CD FILESYS.DAT & DATA\*.ECM.
 * --------------------------------------------------------------------------- */
static const Omk4FighterInfo k_fighters[OMK4_FIGHTER_COUNT] = {
    {
        OMK4_FIGHTER_KAI, "me", "Kai",
        "me_geo.geo", "me_a_geo.geo", "me_e_geo.geo", "me_m_geo.geo",
        "vs_me_ge.geo", NULL, "B_KAI.ECM", "E_KAI.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_RAIDEN, "ra", "Raiden",
        "ra_geo.geo", "ra_a_geo.geo", "ra_g_geo.geo", "ra_m_geo.geo",
        "vs_ra_ge.geo", "ra_fat_g.geo", "B_RAIDEN.ECM", "E_RAIDEN.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_SHINNOK, "sh", "Shinnok",
        "sh_geo.geo", "sh_a_geo.geo", NULL, "sh_m_geo.geo",
        "vs_sh_ge.geo", "shinx_ge.geo", "B_SHINOK.ECM", "E_SHINOK.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_LIU_KANG, "lk", "Liu Kang",
        "lk_geo.geo", "lk_a_geo.geo", "lk_g_geo.geo", "lk_m_geo.geo",
        "vs_lk_ge.geo", "lk_fat_g.geo", "B_LUKANG.ECM", "E_LUKANG.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_REPTILE, "re", "Reptile",
        "re_geo.geo", "re_a_geo.geo", "re_g_geo.geo", "re_m_geo.geo",
        "vs_re_ge.geo", "rp_fat_g.geo", "B_REPTLE.ECM", "E_REPTLE.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_SCORPION, "sc", "Scorpion",
        "sc_geo.geo", "sc_a_geo.geo", "sc_g_geo.geo", "sc_m_geo.geo",
        "vs_sc_ge.geo", "sc_fat_g.geo", "B_SCORPN.ECM", "E_SCORPN.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_JAX, "jx", "Jax",
        "jx_geo.geo", "jx_a_geo.geo", "jx_g_geo.geo", "jx_m_geo.geo",
        "vs_jx_ge.geo", NULL, "B_JAX.ECM", "E_JAX.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_REIKO, "ns", "Reiko",
        "ns_geo.geo", "ns_a_geo.geo", NULL, "ns_m_geo.geo",
        "vs_rv_ge.geo", NULL, "B_REIKO.ECM", "E_REIKO.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_JOHNNY_CAGE, "jc", "Johnny Cage",
        "jc_geo.geo", "jc_a_geo.geo", "jc_e_geo.geo", "jc_m_geo.geo",
        "vs_jc_ge.geo", NULL, "B_JNCAGE.ECM", "E_JNCAGE.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_JAREK, "ja", "Jarek",
        "ja_geo.geo", "ja_a_geo.geo", NULL, "ja_m_geo.geo",
        "vs_ja_ge.geo", "ja_fat_g.geo", "B_JAREK.ECM", "E_JAREK.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_TANYA, "ta", "Tanya",
        "ta_geo.geo", "ta_a_geo.geo", "ta_e_geo.geo", "ta_m_geo.geo",
        "vs_ta_ge.geo", NULL, "B_TANYA.ECM", "E_TANYA.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_FUJIN, "wg", "Fujin",
        "wg_geo.geo", "wg_a_geo.geo", NULL, "wg_m_geo.geo",
        "vs_wg_ge.geo", "fj_fat_g.geo", "B_FUJIN.ECM", "E_FUJIN.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_SUB_ZERO, "sz", "Sub-Zero",
        "sz_geo.geo", "sz_a_geo.geo", "sz_g_geo.geo", "sz_m_geo.geo",
        "vs_sz_ge.geo", NULL, "B_SUBZRO.ECM", "E_SUBZRO.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_QUAN_CHI, "qc", "Quan Chi",
        "qc_geo.geo", "qc_a_geo.geo", NULL, "qc_m_geo.geo",
        "vs_qc_ge.geo", NULL, "B_QUANCH.ECM", "E_QUANCH.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_SONYA, "sb", "Sonya",
        "sb_geo.geo", "sb_a_geo.geo", "sb_e_geo.geo", "sb_m_geo.geo",
        "vs_sb_ge.geo", "sb_fat_g.geo", "B_SONYAB.ECM", "E_SONYAB.ECM",
        0u, true, false
    },
    {
        OMK4_FIGHTER_GORO, "go", "Goro",
        "go_geo.geo", NULL, NULL, "go_m_geo.geo",
        NULL, NULL, "B_GORO.ECM", NULL,
        0u, false, true
    },
    {
        OMK4_FIGHTER_NOOB_SAIBOT, "nns", "Noob Saibot",
        "nns_geo.geo", "nns_a_ge.geo", "nns_e_ge.geo", "no_m_geo.geo",
        NULL, NULL, NULL, NULL,
        0u, false, true
    },
    {
        OMK4_FIGHTER_MEAT, "meat", "Meat",
        "sc_g_geo.geo", "sz_g_geo.geo", "lk_g_geo.geo", NULL,
        NULL, NULL, NULL, NULL,
        0u, false, true
    }
};

static const Omk4StageInfo k_stages[OMK4_STAGE_COUNT] = {
    { OMK4_STAGE_TOMB,           "tomb",    "The Tomb",         "tomb_geo.geo",  2u, 6.5f, 2.2f, false },
    { OMK4_STAGE_PRISON,         "prison",  "The Prison",       "prison_g.geo",  3u, 6.5f, 2.2f, true  },
    { OMK4_STAGE_LIVING_FOREST,  "forest",  "Living Forest",    "forest_g.geo",  4u, 6.5f, 2.2f, false },
    { OMK4_STAGE_WELL_OF_SOULS,  "well",    "Well of Souls",    "well_geo.geo",  5u, 6.5f, 2.2f, false },
    { OMK4_STAGE_ELDER_GODS,     "elder",   "Elder Gods",       "elder_ge.geo",  6u, 6.5f, 2.2f, false },
    { OMK4_STAGE_GOROS_LAIR,     "lair",    "Goro's Lair",      "lair_geo.geo",  7u, 6.5f, 2.2f, true  },
    { OMK4_STAGE_ICE_PIT,        "ice_pit", "Ice Pit",          "ice_pit_.geo",  8u, 6.5f, 2.2f, false },
    { OMK4_STAGE_SHAOLIN,        "shaolin", "Shaolin Temple",   "shaolin_.geo",  9u, 6.5f, 2.2f, false },
    { OMK4_STAGE_SNAKE_LAIR,     "snake",   "Snake Lair",       "snake_ge.geo", 12u, 6.5f, 2.2f, false },
    { OMK4_STAGE_WIND_WORLD,     "wind",    "Wind World",       "wind_geo.geo", 13u, 6.5f, 2.2f, false },
    { OMK4_STAGE_REPTILE_LAIR,   "skull",   "Reptile's Lair",   "skull_ge.geo", 14u, 6.5f, 2.2f, false },
    { OMK4_STAGE_SHINNOKS_SPIRE, "ped",     "Shinnok's Spire",  "ped_geo.geo",  15u, 6.5f, 2.2f, false }
};

static const Omk4UiManifest k_ui_manifest = {
    "c:\\source\\mk4\\win\\menu.tga",
    "MKlogo_g.geo",
    "midway_g.geo",
    "eurocom_.geo",
    "font3d_g.geo",
    "mk4font_.geo",
    "select_g.geo",
    "mode_sel.geo",
    "opt_geo.geo",
    "vs_geo.geo",
    "ladder_g.geo",
    "shared_g.geo",
    "share2_g.geo",
    "attract_.geo",
    "buyin_ge.geo",
    "endings_.geo",
    "M_MIDWAY.ECM",
    "M_EURO.ECM",
    "M_INTRO.ECM",
    "M_KOMERC.ECM"
};

const Omk4FighterInfo *omk4_fighter_table(uint32_t *out_count)
{
    if (out_count != NULL) {
        *out_count = OMK4_FIGHTER_COUNT;
    }
    return k_fighters;
}

const Omk4FighterInfo *omk4_fighter_by_id(Omk4FighterId id)
{
    if ((int)id < 0 || id >= OMK4_FIGHTER_COUNT) {
        return NULL;
    }
    return &k_fighters[id];
}

const Omk4StageInfo *omk4_stage_table(uint32_t *out_count)
{
    if (out_count != NULL) {
        *out_count = OMK4_STAGE_COUNT;
    }
    return k_stages;
}

const Omk4StageInfo *omk4_stage_by_id(Omk4StageId id)
{
    if ((int)id < 0 || id >= OMK4_STAGE_COUNT) {
        return NULL;
    }
    return &k_stages[id];
}

const Omk4UiManifest *omk4_ui_manifest(void)
{
    return &k_ui_manifest;
}
