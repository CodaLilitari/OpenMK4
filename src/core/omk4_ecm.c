/*
 * OpenMK4 - ECM 15fps movie container demuxer, EDL LZ+Huffman decompressor,
 *           MPC 320x240 4x4 tile-book video decoder, and IMA-ADPCM audio.
 *
 * Verified against 1998 US CD *.ECM files, MK4.EXE (ECM_Open 0x004AFC60,
 * ECM_DecodeFrame_Huffman 0x004B07E0, EcmFrameDecode), and tools/ecm.py.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "omk4_ecm.h"
#include "omk4_fsys.h"

#include <stdlib.h>
#include <string.h>

static int ecm_fseek64(FILE *fp, int64_t off, int whence)
{
#if defined(_WIN32)
    return _fseeki64(fp, off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static int64_t ecm_ftell64(FILE *fp)
{
#if defined(_WIN32)
    return (int64_t)_ftelli64(fp);
#else
    return (int64_t)ftello(fp);
#endif
}

/* ---------------------------------------------------------------------------
 * EDL Mode 1 LZ+Huffman decompressor (ECM_DecodeFrame_Huffman @ 0x004B07E0)
 * Tables from CD MK4.EXE: 0x004F2897, 0x004F28B7, 0x004F29D8, 0x004F2A18.
 * --------------------------------------------------------------------------- */
static const uint16_t k_edl_len_base[29] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28,
    32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 255
};

static const uint8_t k_edl_len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};

static const uint16_t k_edl_dist_base[30] = {
    0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192,
    256, 384, 512, 768, 1024, 1536, 2048, 3072, 4096, 6144, 8192,
    12288, 16384, 24576
};

static const uint8_t k_edl_dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

typedef struct EdlBitReader {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
    uint64_t       acc;
    int            nbits;
} EdlBitReader;

static uint32_t edl_bits_read(EdlBitReader *br, int n)
{
    if (n <= 0) {
        return 0u;
    }
    while (br->nbits < n) {
        uint8_t chunk[4] = { 0, 0, 0, 0 };
        size_t avail = (br->pos < br->size) ? (br->size - br->pos) : 0u;
        size_t take = (avail < 4u) ? avail : 4u;
        if (take > 0u) {
            memcpy(chunk, br->data + br->pos, take);
        }
        uint32_t word = omk4_read_u32_le(chunk);
        br->acc |= ((uint64_t)word) << br->nbits;
        br->nbits += 32;
        br->pos += 4u;
    }
    uint32_t mask = (n >= 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);
    uint32_t val = (uint32_t)(br->acc & mask);
    br->acc >>= n;
    br->nbits -= n;
    return val;
}

#define EDL_MAX_BITS 15
#define EDL_MAX_SYMS 512

typedef struct EdlHuffTable {
    int32_t  count[EDL_MAX_BITS + 1];
    int32_t  first_code[EDL_MAX_BITS + 1];
    int32_t  first_index[EDL_MAX_BITS + 1];
    uint16_t symbols[EDL_MAX_SYMS];
    uint32_t num_symbols;
} EdlHuffTable;

static Omk4Result edl_read_code_lengths(EdlBitReader *br, uint8_t *lengths,
                                        uint32_t max_syms, uint32_t *out_count,
                                        uint8_t *io_prev_len)
{
    uint32_t cnt = edl_bits_read(br, 9);
    if (cnt > max_syms) {
        return OMK4_ERR_FORMAT;
    }
    uint8_t prev = *io_prev_len;
    for (uint32_t i = 0u; i < cnt; ++i) {
        if (edl_bits_read(br, 1) != 0u) {
            prev = (uint8_t)edl_bits_read(br, 4);
        }
        lengths[i] = prev;
    }
    *io_prev_len = prev;
    *out_count = cnt;
    return OMK4_OK;
}

static Omk4Result edl_build_huff(EdlHuffTable *ht, const uint8_t *lengths, uint32_t count)
{
    memset(ht, 0, sizeof(*ht));
    for (uint32_t s = 0u; s < count; ++s) {
        uint8_t l = lengths[s];
        if (l > EDL_MAX_BITS) {
            return OMK4_ERR_FORMAT;
        }
        if (l > 0u) {
            ht->count[l]++;
        }
    }

    int32_t code = 0;
    int32_t idx = 0;
    int32_t offsets[EDL_MAX_BITS + 1];
    for (int bits = 1; bits <= EDL_MAX_BITS; ++bits) {
        code <<= 1;
        ht->first_code[bits] = code;
        ht->first_index[bits] = idx;
        offsets[bits] = idx;
        code += ht->count[bits];
        idx += ht->count[bits];
    }
    ht->num_symbols = (uint32_t)idx;

    for (uint32_t s = 0u; s < count; ++s) {
        uint8_t l = lengths[s];
        if (l > 0u) {
            ht->symbols[offsets[l]++] = (uint16_t)s;
        }
    }
    return OMK4_OK;
}

static int32_t edl_decode_symbol(EdlBitReader *br, const EdlHuffTable *ht)
{
    int32_t code = 0;
    for (int bits = 1; bits <= EDL_MAX_BITS; ++bits) {
        code = (code << 1) | (int32_t)edl_bits_read(br, 1);
        int32_t cnt = ht->count[bits];
        if (cnt > 0) {
            int32_t delta = code - ht->first_code[bits];
            if (delta >= 0 && delta < cnt) {
                return (int32_t)ht->symbols[ht->first_index[bits] + delta];
            }
        }
    }
    return -1;
}

Omk4Result omk4_ecm_decode_edl(const uint8_t *edl_record, size_t record_size,
                               uint8_t *out_buf, size_t out_cap,
                               size_t *out_decoded_size,
                               uint8_t *out_mode, uint8_t *out_flag)
{
    if (edl_record == NULL || out_buf == NULL || record_size < 12u) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (edl_record[0] != 'E' || edl_record[1] != 'D' || edl_record[2] != 'L') {
        return OMK4_ERR_FORMAT;
    }
    uint8_t flag = (uint8_t)(edl_record[3] >> 7);
    uint8_t mode = (uint8_t)(edl_record[3] & 0x7Fu);
    uint32_t on_disk = omk4_read_u32_le(edl_record + 4u);
    uint32_t decoded_size = omk4_read_u32_le(edl_record + 8u);

    if (out_mode != NULL) {
        *out_mode = mode;
    }
    if (out_flag != NULL) {
        *out_flag = flag;
    }
    if (out_decoded_size != NULL) {
        *out_decoded_size = decoded_size;
    }
    if (on_disk > record_size || on_disk < 12u) {
        return OMK4_ERR_FORMAT;
    }
    if ((size_t)decoded_size > out_cap) {
        return OMK4_ERR_BOUNDS;
    }

    if (mode == 0u) {
        if ((size_t)on_disk - 12u < (size_t)decoded_size) {
            return OMK4_ERR_FORMAT;
        }
        memcpy(out_buf, edl_record + 12u, decoded_size);
        return OMK4_OK;
    }
    if (mode != 1u) {
        return OMK4_ERR_UNSUPPORTED;
    }

    EdlBitReader br;
    br.data = edl_record + 12u;
    br.size = (size_t)on_disk - 12u;
    br.pos = 0u;
    br.acc = 0u;
    br.nbits = 0;

    size_t out_pos = 0u;
    uint8_t prev_len = 0u;
    uint8_t lit_lengths[EDL_MAX_SYMS];
    uint8_t dist_lengths[EDL_MAX_SYMS];
    EdlHuffTable lit_ht;
    EdlHuffTable dist_ht;

    for (;;) {
        uint32_t block_type = edl_bits_read(&br, 1);
        if (block_type == 0u) {
            uint32_t count = edl_bits_read(&br, 15);
            if (out_pos + count > (size_t)decoded_size) {
                return OMK4_ERR_FORMAT;
            }
            for (uint32_t i = 0u; i < count; ++i) {
                out_buf[out_pos++] = (uint8_t)edl_bits_read(&br, 8);
            }
        } else {
            uint32_t lit_cnt = 0u;
            uint32_t dist_cnt = 0u;
            Omk4Result r = edl_read_code_lengths(&br, lit_lengths, EDL_MAX_SYMS,
                                                 &lit_cnt, &prev_len);
            if (r != OMK4_OK) {
                return r;
            }
            r = edl_read_code_lengths(&br, dist_lengths, EDL_MAX_SYMS,
                                      &dist_cnt, &prev_len);
            if (r != OMK4_OK) {
                return r;
            }
            r = edl_build_huff(&lit_ht, lit_lengths, lit_cnt);
            if (r != OMK4_OK) {
                return r;
            }
            r = edl_build_huff(&dist_ht, dist_lengths, dist_cnt);
            if (r != OMK4_OK) {
                return r;
            }

            for (;;) {
                int32_t sym = edl_decode_symbol(&br, &lit_ht);
                if (sym < 0) {
                    return OMK4_ERR_FORMAT;
                }
                if (sym < 0x100) {
                    if (out_pos >= (size_t)decoded_size) {
                        return OMK4_ERR_FORMAT;
                    }
                    out_buf[out_pos++] = (uint8_t)sym;
                } else if (sym == 0x100) {
                    break;
                } else {
                    int32_t lidx = sym - 257;
                    if (lidx < 0 || lidx >= 29) {
                        return OMK4_ERR_FORMAT;
                    }
                    uint32_t length = (uint32_t)k_edl_len_base[lidx]
                                    + edl_bits_read(&br, k_edl_len_extra[lidx])
                                    + 3u;
                    int32_t dsym = edl_decode_symbol(&br, &dist_ht);
                    if (dsym < 0 || dsym >= 30) {
                        return OMK4_ERR_FORMAT;
                    }
                    uint32_t distance = (uint32_t)k_edl_dist_base[dsym]
                                      + edl_bits_read(&br, k_edl_dist_extra[dsym]);
                    if ((size_t)distance + 1u > out_pos) {
                        return OMK4_ERR_FORMAT;
                    }
                    if (out_pos + length > (size_t)decoded_size) {
                        return OMK4_ERR_FORMAT;
                    }
                    size_t src = out_pos - (size_t)distance - 1u;
                    for (uint32_t k = 0u; k < length; ++k) {
                        out_buf[out_pos++] = out_buf[src++];
                    }
                }
            }
        }
        if (edl_bits_read(&br, 1) != 0u) {
            break;
        }
    }

    if (out_pos != (size_t)decoded_size) {
        return OMK4_ERR_FORMAT;
    }
    return OMK4_OK;
}

/* ---------------------------------------------------------------------------
 * MPC 320x240 4x4 Tile-Book Video Frame Decoder (EcmFrameDecode)
 * Layout of 360,516-byte decoded group blob:
 *   +0x00000  4 bytes   "MPC\x.." magic
 *   +0x00004  512 bytes 256 x uint16 RGB555 palette
 *   +0x00204  144000 B  15 frames x (80 x 60) uint16 tile codes (9600 B/frame)
 *                       code >= 0xFDE8: solid 4x4 of palette[code - 0xFDE8]
 *                       code <  0x34BC: 4x4 indices at +0x23484 + code * 16
 *   +0x23484  216000 B  13500 x 16-byte 4x4 tile codebook
 * --------------------------------------------------------------------------- */
#define MPC_PALETTE_OFFSET  4u
#define MPC_FRAMES_OFFSET   0x204u
#define MPC_FRAME_STRIDE    9600u
#define MPC_CODEBOOK_OFFSET 0x23484u
#define MPC_MAX_CODEBOOK    0x34BCu
#define MPC_SOLID_BASE      0xFDE8u

static uint32_t mpc_expand_5bit(uint32_t v)
{
    /* Matches EcmFrameDecode's 5-to-8 bit perceptual expansion. */
    return (v << 3) | (v & 7u);
}

Omk4Result omk4_ecm_decode_mpc_frame_rgba(const uint8_t *mpc_blob, size_t mpc_size,
                                          uint32_t frame_in_group,
                                          bool enable_dither,
                                          uint8_t *out_rgba)
{
    if (mpc_blob == NULL || out_rgba == NULL || frame_in_group >= OMK4_ECM_FRAMES_PER_GROUP) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (mpc_size < OMK4_ECM_MPC_BLOB_SIZE) {
        return OMK4_ERR_FORMAT;
    }
    if (mpc_blob[0] != 'M' || mpc_blob[1] != 'P' || mpc_blob[2] != 'C') {
        return OMK4_ERR_FORMAT;
    }

    uint16_t pal555[256];
    uint8_t pal_rgba[256][4];
    for (uint32_t i = 0u; i < 256u; ++i) {
        uint16_t c = omk4_read_u16_le(mpc_blob + MPC_PALETTE_OFFSET + i * 2u);
        pal555[i] = c;
        pal_rgba[i][0] = omk4_5bit_to_8bit((uint32_t)(c >> 10));
        pal_rgba[i][1] = omk4_5bit_to_8bit((uint32_t)(c >> 5));
        pal_rgba[i][2] = omk4_5bit_to_8bit((uint32_t)c);
        pal_rgba[i][3] = 255u;
    }

    uint8_t *indexed = (uint8_t *)malloc(OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT);
    if (indexed == NULL) {
        return OMK4_ERR_NO_MEM;
    }

    const uint8_t *tile_map = mpc_blob + MPC_FRAMES_OFFSET + (size_t)frame_in_group * MPC_FRAME_STRIDE;
    const uint8_t *codebook = mpc_blob + MPC_CODEBOOK_OFFSET;

    for (uint32_t by = 0u; by < 60u; ++by) {
        for (uint32_t bx = 0u; bx < 80u; ++bx) {
            uint16_t code = omk4_read_u16_le(tile_map + (by * 80u + bx) * 2u);
            uint8_t *dst = indexed + (by * 4u) * OMK4_ECM_VIDEO_WIDTH + (bx * 4u);
            if (code >= MPC_SOLID_BASE) {
                uint8_t idx = (uint8_t)(code - MPC_SOLID_BASE);
                for (uint32_t r = 0u; r < 4u; ++r) {
                    memset(dst + r * OMK4_ECM_VIDEO_WIDTH, idx, 4u);
                }
            } else if (code < MPC_MAX_CODEBOOK) {
                const uint8_t *tile = codebook + (size_t)code * 16u;
                for (uint32_t r = 0u; r < 4u; ++r) {
                    memcpy(dst + r * OMK4_ECM_VIDEO_WIDTH, tile + r * 4u, 4u);
                }
            } else {
                free(indexed);
                return OMK4_ERR_FORMAT;
            }
        }
    }

    /* Optional Eurocom perceptual-threshold solid-block debanding pass. */
    if (enable_dither) {
        uint8_t *near_lut = (uint8_t *)malloc(256u * 256u);
        if (near_lut != NULL) {
            uint32_t sq_dist[32][32];
            for (uint32_t a = 0u; a < 32u; ++a) {
                int32_t va = (int32_t)mpc_expand_5bit(a);
                for (uint32_t b = a; b < 32u; ++b) {
                    int32_t vb = (int32_t)mpc_expand_5bit(b);
                    int32_t d = vb - va;
                    uint32_t d2 = (uint32_t)(d * d);
                    sq_dist[a][b] = d2;
                    sq_dist[b][a] = d2;
                }
            }
            for (uint32_t i = 0u; i < 256u; ++i) {
                uint32_t r0 = (pal555[i] >> 10) & 31u;
                uint32_t g0 = (pal555[i] >> 5) & 31u;
                uint32_t b0 = pal555[i] & 31u;
                for (uint32_t j = i; j < 256u; ++j) {
                    uint32_t r1 = (pal555[j] >> 10) & 31u;
                    uint32_t g1 = (pal555[j] >> 5) & 31u;
                    uint32_t b1 = pal555[j] & 31u;
                    uint32_t dist = sq_dist[r0][r1] + sq_dist[g0][g1] + sq_dist[b0][b1];
                    uint8_t ok = (dist <= 0x3E8u) ? 1u : 0u;
                    near_lut[i * 256u + j] = ok;
                    near_lut[j * 256u + i] = ok;
                }
            }

            /* Deterministic 47-entry neighbor offset table in [-2..2] x [-2..2]. */
            int32_t offsets[47];
            uint32_t rng = 0x19980619u ^ (frame_in_group * 2654435761u);
            for (uint32_t i = 0u; i < 47u; ++i) {
                rng = rng * 214013u + 2531011u;
                int32_t dx = (int32_t)((rng >> 16) % 5u) - 2;
                rng = rng * 214013u + 2531011u;
                int32_t dy = (int32_t)((rng >> 16) % 5u) - 2;
                offsets[i] = dy * (int32_t)OMK4_ECM_VIDEO_WIDTH + dx;
            }

            uint32_t ring = 0u;
            for (uint32_t by = 1u; by < 59u; ++by) {
                for (uint32_t bx = 1u; bx < 79u; ++bx) {
                    uint16_t code = omk4_read_u16_le(tile_map + (by * 80u + bx) * 2u);
                    if (code < MPC_SOLID_BASE) {
                        continue;
                    }
                    uint32_t solid_idx = (uint32_t)(code - MPC_SOLID_BASE) & 0xFFu;
                    for (uint32_t ry = 0u; ry < 4u; ++ry) {
                        uint32_t y = by * 4u + ry;
                        for (uint32_t rx = 0u; rx < 4u; ++rx) {
                            uint32_t x = bx * 4u + rx;
                            ring = (ring + 1u) % 47u;
                            int32_t pos = (int32_t)(y * OMK4_ECM_VIDEO_WIDTH + x);
                            uint8_t nb = indexed[pos + offsets[ring]];
                            if (near_lut[solid_idx * 256u + nb] != 0u) {
                                indexed[pos] = nb;
                            }
                        }
                    }
                }
            }
            free(near_lut);
        }
    }

    for (uint32_t p = 0u; p < OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT; ++p) {
        const uint8_t *c = pal_rgba[indexed[p]];
        out_rgba[p * 4u + 0u] = c[0];
        out_rgba[p * 4u + 1u] = c[1];
        out_rgba[p * 4u + 2u] = c[2];
        out_rgba[p * 4u + 3u] = c[3];
    }

    free(indexed);
    return OMK4_OK;
}

/* ---------------------------------------------------------------------------
 * ECM Movie Container Reader
 * --------------------------------------------------------------------------- */
Omk4Result omk4_ecm_open(Omk4EcmMovie *movie, const char *path)
{
    if (movie == NULL || path == NULL || path[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(movie, 0, sizeof(*movie));
    movie->cached_group = -1;
    movie->dither_enabled = true;

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_NOT_FOUND;
    }
    if (ecm_fseek64(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    int64_t fsz = ecm_ftell64(fp);
    if (fsz < (int64_t)OMK4_ECM_HEADER_SIZE) {
        fclose(fp);
        return OMK4_ERR_FORMAT;
    }
    if (ecm_fseek64(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }

    uint8_t header[OMK4_ECM_HEADER_SIZE];
    if (fread(header, 1u, OMK4_ECM_HEADER_SIZE, fp) != OMK4_ECM_HEADER_SIZE) {
        fclose(fp);
        return OMK4_ERR_IO;
    }

    uint32_t magic = omk4_read_u32_le(header + 0u);
    if (magic != OMK4_ECM_MAGIC) {
        fclose(fp);
        return OMK4_ERR_FORMAT;
    }
    movie->frame_count = omk4_read_u32_le(header + 4u);

    uint64_t pos = OMK4_ECM_HEADER_SIZE;
    uint32_t gcount = 0u;
    for (uint32_t i = 0u; i < OMK4_ECM_MAX_GROUPS; ++i) {
        uint32_t gsz = omk4_read_u32_le(header + 8u + i * 4u);
        if (gsz == 0u) {
            break;
        }
        movie->group_offsets[gcount] = pos;
        movie->group_sizes[gcount] = gsz;
        pos += (uint64_t)gsz;
        ++gcount;
    }
    if (pos != (uint64_t)fsz) {
        fclose(fp);
        return OMK4_ERR_FORMAT;
    }

    movie->fp = fp;
    movie->file_size = (uint64_t)fsz;
    movie->group_count = gcount;
    size_t plen = strlen(path);
    if (plen >= sizeof(movie->path)) {
        plen = sizeof(movie->path) - 1u;
    }
    memcpy(movie->path, path, plen);
    movie->path[plen] = '\0';
    return OMK4_OK;
}

Omk4Result omk4_ecm_open_in_dir(Omk4EcmMovie *movie, const char *data_dir,
                                const char *filename)
{
    if (movie == NULL || data_dir == NULL || filename == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    char full_path[OMK4_MAX_PATH];
    Omk4Result r = omk4_fsys_find_file_ci(data_dir, filename, full_path, sizeof(full_path));
    if (r != OMK4_OK) {
        return r;
    }
    return omk4_ecm_open(movie, full_path);
}

void omk4_ecm_close(Omk4EcmMovie *movie)
{
    if (movie == NULL) {
        return;
    }
    if (movie->fp != NULL) {
        fclose(movie->fp);
    }
    free(movie->cached_mpc);
    memset(movie, 0, sizeof(*movie));
    movie->cached_group = -1;
}

uint32_t omk4_ecm_frame_count(const Omk4EcmMovie *movie)
{
    return (movie != NULL) ? movie->frame_count : 0u;
}

uint32_t omk4_ecm_group_count(const Omk4EcmMovie *movie)
{
    return (movie != NULL) ? movie->group_count : 0u;
}

static Omk4Result ecm_read_group_raw(const Omk4EcmMovie *movie, uint32_t group_index,
                                     uint8_t **out_blob, size_t *out_size)
{
    if (movie == NULL || movie->fp == NULL || group_index >= movie->group_count) {
        return OMK4_ERR_INVALID_ARG;
    }
    uint32_t gsz = movie->group_sizes[group_index];
    if (gsz < OMK4_ECM_GROUP_VIDEO_OFFSET + 12u) {
        return OMK4_ERR_FORMAT;
    }
    if (ecm_fseek64(movie->fp, (int64_t)movie->group_offsets[group_index], SEEK_SET) != 0) {
        return OMK4_ERR_IO;
    }
    uint8_t *blob = (uint8_t *)malloc(gsz);
    if (blob == NULL) {
        return OMK4_ERR_NO_MEM;
    }
    if (fread(blob, 1u, gsz, movie->fp) != gsz) {
        free(blob);
        return OMK4_ERR_IO;
    }
    if (omk4_read_u32_le(blob) != OMK4_ECM_SEC_MAGIC) {
        free(blob);
        return OMK4_ERR_FORMAT;
    }
    *out_blob = blob;
    *out_size = gsz;
    return OMK4_OK;
}

Omk4Result omk4_ecm_decode_group_audio(Omk4EcmMovie *movie, uint32_t group_index,
                                       int16_t *out_samples_22050)
{
    if (movie == NULL || out_samples_22050 == NULL || group_index >= movie->group_count) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (ecm_fseek64(movie->fp, (int64_t)movie->group_offsets[group_index], SEEK_SET) != 0) {
        return OMK4_ERR_IO;
    }
    uint8_t header_and_audio[4u + OMK4_ECM_AUDIO_ADPCM_BYTES];
    if (fread(header_and_audio, 1u, sizeof(header_and_audio), movie->fp) != sizeof(header_and_audio)) {
        return OMK4_ERR_IO;
    }
    if (omk4_read_u32_le(header_and_audio) != OMK4_ECM_SEC_MAGIC) {
        return OMK4_ERR_FORMAT;
    }
    Omk4AdpcmState st = { 0, 0 };
    omk4_adpcm_decode(header_and_audio + 4u, OMK4_ECM_AUDIO_SAMPLES_PER_GROUP,
                      out_samples_22050, &st);
    return OMK4_OK;
}

Omk4Result omk4_ecm_decode_group_edl(Omk4EcmMovie *movie, uint32_t group_index,
                                     uint8_t **out_blob, size_t *out_size)
{
    if (movie == NULL || out_blob == NULL || out_size == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    *out_blob = NULL;
    *out_size = 0u;

    uint8_t *raw = NULL;
    size_t raw_size = 0u;
    Omk4Result r = ecm_read_group_raw(movie, group_index, &raw, &raw_size);
    if (r != OMK4_OK) {
        return r;
    }

    const uint8_t *edl = raw + OMK4_ECM_GROUP_VIDEO_OFFSET;
    size_t edl_size = raw_size - OMK4_ECM_GROUP_VIDEO_OFFSET;
    if (edl_size < 12u || edl[0] != 'E' || edl[1] != 'D' || edl[2] != 'L') {
        free(raw);
        return OMK4_ERR_FORMAT;
    }
    uint32_t decoded_size = omk4_read_u32_le(edl + 8u);
    uint8_t *out = (uint8_t *)malloc((decoded_size > 0u) ? decoded_size : 1u);
    if (out == NULL) {
        free(raw);
        return OMK4_ERR_NO_MEM;
    }

    size_t got_size = 0u;
    r = omk4_ecm_decode_edl(edl, edl_size, out, decoded_size, &got_size, NULL, NULL);
    free(raw);
    if (r != OMK4_OK) {
        free(out);
        return r;
    }
    *out_blob = out;
    *out_size = got_size;
    return OMK4_OK;
}

Omk4Result omk4_ecm_get_frame_rgba(Omk4EcmMovie *movie, uint32_t frame_index,
                                   uint8_t *out_rgba)
{
    if (movie == NULL || out_rgba == NULL || frame_index >= movie->frame_count) {
        return OMK4_ERR_INVALID_ARG;
    }
    uint32_t group_index = frame_index / OMK4_ECM_FRAMES_PER_GROUP;
    uint32_t local_frame = frame_index % OMK4_ECM_FRAMES_PER_GROUP;
    if (group_index >= movie->group_count) {
        return OMK4_ERR_BOUNDS;
    }

    if (movie->cached_group != (int32_t)group_index) {
        uint8_t *raw = NULL;
        size_t raw_size = 0u;
        Omk4Result r = ecm_read_group_raw(movie, group_index, &raw, &raw_size);
        if (r != OMK4_OK) {
            return r;
        }
        const uint8_t *edl = raw + OMK4_ECM_GROUP_VIDEO_OFFSET;
        size_t edl_size = raw_size - OMK4_ECM_GROUP_VIDEO_OFFSET;
        if (edl_size < 12u) {
            free(raw);
            return OMK4_ERR_FORMAT;
        }
        uint32_t decoded_size = omk4_read_u32_le(edl + 8u);
        if (decoded_size > movie->cached_mpc_cap) {
            uint8_t *nb = (uint8_t *)realloc(movie->cached_mpc, decoded_size);
            if (nb == NULL) {
                free(raw);
                return OMK4_ERR_NO_MEM;
            }
            movie->cached_mpc = nb;
            movie->cached_mpc_cap = decoded_size;
        }
        size_t got = 0u;
        r = omk4_ecm_decode_edl(edl, edl_size, movie->cached_mpc, movie->cached_mpc_cap,
                                &got, NULL, NULL);
        free(raw);
        if (r != OMK4_OK) {
            movie->cached_group = -1;
            return r;
        }
        movie->cached_mpc_size = got;
        movie->cached_group = (int32_t)group_index;
    }

    return omk4_ecm_decode_mpc_frame_rgba(movie->cached_mpc, movie->cached_mpc_size,
                                          local_frame, movie->dither_enabled, out_rgba);
}

Omk4Result omk4_ecm_extract_all_audio(Omk4EcmMovie *movie, Omk4PcmBuffer *out_pcm)
{
    if (movie == NULL || out_pcm == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_pcm, 0, sizeof(*out_pcm));
    size_t total_samples = (size_t)movie->group_count * OMK4_ECM_AUDIO_SAMPLES_PER_GROUP;
    int16_t *samples = (int16_t *)malloc((total_samples > 0u) ? total_samples * sizeof(int16_t) : 2u);
    if (samples == NULL) {
        return OMK4_ERR_NO_MEM;
    }
    for (uint32_t g = 0u; g < movie->group_count; ++g) {
        Omk4Result r = omk4_ecm_decode_group_audio(
            movie, g, samples + (size_t)g * OMK4_ECM_AUDIO_SAMPLES_PER_GROUP);
        if (r != OMK4_OK) {
            free(samples);
            return r;
        }
    }
    out_pcm->samples = samples;
    out_pcm->frame_count = (uint32_t)total_samples;
    out_pcm->sample_rate = OMK4_ECM_AUDIO_RATE;
    out_pcm->channels = 1u;
    out_pcm->orig_bits = 16u;
    return OMK4_OK;
}
