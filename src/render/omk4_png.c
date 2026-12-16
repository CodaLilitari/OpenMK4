/* Self-contained clean-room C11 PNG encoder/decoder, PPM writer, and
 * deterministic 64-bit FNV-1a texture content hashing.
 * Supports RFC 1950 zlib + RFC 1951 DEFLATE (stored, fixed Huffman, dynamic
 * Huffman), PNG color types 0/2/3/4/6, bit depths 1/2/4/8/16, PLTE/tRNS,
 * all 5 scanline filters, and Adam7 interlacing. */
#include "omk4_png.h"
#include "omk4_assets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Deterministic 64-bit texture hash (matches omk4_assets)
 * --------------------------------------------------------------------------- */
uint64_t omk4_tex_hash_rgba(const uint8_t *rgba,
                            uint32_t width,
                            uint32_t height) {
    return omk4_texture_compute_hash(width, height, rgba);
}

void omk4_tex_hash_to_hex(uint64_t hash, char out_hex[17]) {
    static const char k_hex[] = "0123456789abcdef";
    for (int i = 15; i >= 0; --i) {
        out_hex[i] = k_hex[hash & 0xFu];
        hash >>= 4;
    }
    out_hex[16] = '\0';
}

/* ---------------------------------------------------------------------------
 * Big-endian & checksum helpers (CRC-32, Adler-32)
 * --------------------------------------------------------------------------- */
static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    uint32_t c = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c ^= (uint32_t)data[i];
        for (int b = 0; b < 8; ++b) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return c ^ 0xFFFFFFFFu;
}

static uint32_t adler32_compute(const uint8_t *data, size_t len) {
    uint32_t s1 = 1;
    uint32_t s2 = 0;
    for (size_t i = 0; i < len; ++i) {
        s1 += data[i];
        if (s1 >= 65521u) s1 -= 65521u;
        s2 += s1;
        if (s2 >= 65521u) s2 -= 65521u;
    }
    return (s2 << 16) | s1;
}

static const uint8_t k_png_sig[8] = {
    0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au
};

/* ---------------------------------------------------------------------------
 * PNG Encoder (RGBA8888 -> standard PNG with zlib stored DEFLATE blocks)
 * --------------------------------------------------------------------------- */
static uint8_t *append_chunk(uint8_t *dst,
                             const char type[4],
                             const uint8_t *data,
                             uint32_t len) {
    write_be32(dst, len);
    memcpy(dst + 4, type, 4);
    if (len > 0 && data) {
        memcpy(dst + 8, data, len);
    }
    uint32_t crc = crc32_update(0, dst + 4, (size_t)len + 4u);
    write_be32(dst + 8 + len, crc);
    return dst + 12 + len;
}

bool omk4_png_encode_rgba(const uint8_t *rgba,
                          uint32_t width,
                          uint32_t height,
                          uint32_t stride_bytes,
                          uint8_t **out_buf,
                          size_t *out_size) {
    if (!rgba || !out_buf || !out_size || width == 0 || height == 0 ||
        width > 16384u || height > 16384u) {
        return false;
    }
    if (stride_bytes == 0) {
        stride_bytes = width * 4u;
    }
    if (stride_bytes < width * 4u) {
        return false;
    }

    size_t   row_bytes = (size_t)width * 4u;
    size_t   raw_len   = (size_t)height * (1u + row_bytes);
    uint8_t *raw       = (uint8_t *)malloc(raw_len);
    if (!raw) {
        return false;
    }
    for (uint32_t y = 0; y < height; ++y) {
        uint8_t *row = raw + (size_t)y * (1u + row_bytes);
        row[0]       = 0; /* Filter type 0 (None) */
        memcpy(row + 1, rgba + (size_t)y * (size_t)stride_bytes, row_bytes);
    }

    /* Zlib stream: 2-byte header + N stored DEFLATE blocks (<= 65535B) + 4-byte Adler32 */
    size_t num_blocks = (raw_len + 65534u) / 65535u;
    if (num_blocks == 0) num_blocks = 1;
    size_t   zlen = 2u + raw_len + num_blocks * 5u + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zlen);
    if (!zbuf) {
        free(raw);
        return false;
    }

    size_t zp = 0;
    zbuf[zp++] = 0x78u; /* CMF: deflate, 32K window */
    zbuf[zp++] = 0x01u; /* FLG: no dict, check bits valid (0x7801 % 31 == 0) */

    size_t pos = 0;
    while (pos < raw_len) {
        size_t chunk = raw_len - pos;
        if (chunk > 65535u) chunk = 65535u;
        bool     last = (pos + chunk == raw_len);
        uint16_t len16  = (uint16_t)chunk;
        uint16_t nlen16 = (uint16_t)(~len16);

        zbuf[zp++] = last ? 0x01u : 0x00u;
        zbuf[zp++] = (uint8_t)(len16 & 0xFFu);
        zbuf[zp++] = (uint8_t)((len16 >> 8) & 0xFFu);
        zbuf[zp++] = (uint8_t)(nlen16 & 0xFFu);
        zbuf[zp++] = (uint8_t)((nlen16 >> 8) & 0xFFu);
        memcpy(zbuf + zp, raw + pos, chunk);
        zp += chunk;
        pos += chunk;
    }

    uint32_t adler = adler32_compute(raw, raw_len);
    write_be32(zbuf + zp, adler);
    zp += 4u;
    free(raw);

    /* Assemble final PNG: sig(8) + IHDR(25) + IDAT(12+zp) + IEND(12) */
    size_t   total = 8u + 25u + (12u + zp) + 12u;
    uint8_t *png   = (uint8_t *)malloc(total);
    if (!png) {
        free(zbuf);
        return false;
    }

    uint8_t *p = png;
    memcpy(p, k_png_sig, 8);
    p += 8;

    uint8_t ihdr[13];
    write_be32(ihdr + 0, width);
    write_be32(ihdr + 4, height);
    ihdr[8]  = 8; /* Bit depth */
    ihdr[9]  = 6; /* Color type: RGBA */
    ihdr[10] = 0; /* Compression */
    ihdr[11] = 0; /* Filter */
    ihdr[12] = 0; /* Interlace: None */

    p = append_chunk(p, "IHDR", ihdr, 13u);
    p = append_chunk(p, "IDAT", zbuf, (uint32_t)zp);
    p = append_chunk(p, "IEND", NULL, 0u);
    free(zbuf);

    *out_buf  = png;
    *out_size = (size_t)(p - png);
    return true;
}

bool omk4_png_write_rgba(const char *path,
                         const uint8_t *rgba,
                         uint32_t width,
                         uint32_t height,
                         uint32_t stride_bytes) {
    if (!path) {
        return false;
    }
    uint8_t *buf  = NULL;
    size_t   size = 0;
    if (!omk4_png_encode_rgba(rgba, width, height, stride_bytes, &buf, &size)) {
        return false;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        free(buf);
        return false;
    }
    bool ok = (fwrite(buf, 1, size, fp) == size);
    if (fclose(fp) != 0) {
        ok = false;
    }
    free(buf);
    return ok;
}

/* ---------------------------------------------------------------------------
 * RFC 1951 DEFLATE Inflate + RFC 1950 Zlib Decoder
 * --------------------------------------------------------------------------- */
typedef struct BitReader {
    const uint8_t *data;
    size_t         size;
    size_t         pos;
    uint64_t       buf;
    int            nbits;
} BitReader;

static void br_fill(BitReader *br, int need) {
    while (br->nbits < need && br->pos < br->size) {
        br->buf |= ((uint64_t)br->data[br->pos++]) << br->nbits;
        br->nbits += 8;
    }
}

static bool br_read(BitReader *br, int n, uint32_t *out) {
    if (n == 0) {
        *out = 0;
        return true;
    }
    br_fill(br, n);
    if (br->nbits < n) {
        return false;
    }
    *out = (uint32_t)(br->buf & ((UINT64_C(1) << n) - 1u));
    br->buf >>= n;
    br->nbits -= n;
    return true;
}

static void br_align_byte(BitReader *br) {
    int drop = br->nbits & 7;
    br->buf >>= drop;
    br->nbits -= drop;
}

#define HUFF_MAX_BITS 15
#define HUFF_MAX_SYMS 320

typedef struct HuffTable {
    int      counts[HUFF_MAX_BITS + 1];
    uint16_t symbols[HUFF_MAX_SYMS];
} HuffTable;

static bool huff_build(HuffTable *t, const uint8_t *lengths, int num_syms) {
    memset(t->counts, 0, sizeof(t->counts));
    for (int i = 0; i < num_syms; ++i) {
        if (lengths[i] > HUFF_MAX_BITS) {
            return false;
        }
        t->counts[lengths[i]]++;
    }
    if (t->counts[0] == num_syms) {
        return true; /* Empty tree allowed (e.g. unused distance alphabet) */
    }

    int left = 1;
    for (int len = 1; len <= HUFF_MAX_BITS; ++len) {
        left <<= 1;
        left -= t->counts[len];
        if (left < 0) {
            return false; /* Over-subscribed */
        }
    }

    int offsets[HUFF_MAX_BITS + 1];
    offsets[1] = 0;
    for (int len = 1; len < HUFF_MAX_BITS; ++len) {
        offsets[len + 1] = offsets[len] + t->counts[len];
    }

    for (int sym = 0; sym < num_syms; ++sym) {
        uint8_t l = lengths[sym];
        if (l != 0) {
            t->symbols[offsets[l]++] = (uint16_t)sym;
        }
    }
    return true;
}

static bool huff_decode(BitReader *br, const HuffTable *t, int *out_sym) {
    int code  = 0;
    int first = 0;
    int index = 0;
    for (int len = 1; len <= HUFF_MAX_BITS; ++len) {
        uint32_t bit = 0;
        if (!br_read(br, 1, &bit)) {
            return false;
        }
        code |= (int)bit;
        int count = t->counts[len];
        if (code - count < first) {
            *out_sym = (int)t->symbols[index + (code - first)];
            return true;
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return false;
}

typedef struct OutBuf {
    uint8_t *data;
    size_t   size;
    size_t   cap;
} OutBuf;

static bool outbuf_reserve(OutBuf *ob, size_t extra) {
    if (ob->size + extra <= ob->cap) {
        return true;
    }
    size_t new_cap = ob->cap ? ob->cap * 2u : 4096u;
    while (new_cap < ob->size + extra) {
        if (new_cap > (size_t)256u * 1024u * 1024u) {
            return false;
        }
        new_cap *= 2u;
    }
    uint8_t *p = (uint8_t *)realloc(ob->data, new_cap);
    if (!p) {
        return false;
    }
    ob->data = p;
    ob->cap  = new_cap;
    return true;
}

static bool zlib_inflate(const uint8_t *src,
                         size_t src_len,
                         size_t hint_out_size,
                         uint8_t **out_data,
                         size_t *out_len) {
    static const uint16_t k_len_base[29] = {
        3,  4,  5,  6,  7,  8,  9,  10, 11, 13, 15, 17, 19, 23, 27,
        31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const uint8_t k_len_extra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
        2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const uint16_t k_dist_base[30] = {
        1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
        33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
        1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static const uint8_t k_dist_extra[30] = {
        0, 0, 0,  0,  1,  1,  2,  2,  3,  3,  4,  4,  5,  5,  6,
        6, 7, 7,  8,  8,  9,  9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static const uint8_t k_cl_order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    if (!src || src_len < 6u) {
        return false;
    }
    uint8_t cmf = src[0];
    uint8_t flg = src[1];
    if ((cmf & 0x0Fu) != 8u || ((uint32_t)cmf * 256u + flg) % 31u != 0u) {
        return false;
    }
    if ((flg & 0x20u) != 0u) {
        return false; /* Preset dictionary unsupported in PNG */
    }

    BitReader br;
    br.data  = src + 2;
    br.size  = src_len - 2u;
    br.pos   = 0;
    br.buf   = 0;
    br.nbits = 0;

    OutBuf ob;
    ob.data = NULL;
    ob.size = 0;
    ob.cap  = 0;
    if (hint_out_size > 0 && !outbuf_reserve(&ob, hint_out_size)) {
        return false;
    }

    bool ok = true;
    for (;;) {
        uint32_t bfinal = 0;
        uint32_t btype  = 0;
        if (!br_read(&br, 1, &bfinal) || !br_read(&br, 2, &btype)) {
            ok = false;
            break;
        }

        if (btype == 0u) {
            /* Stored uncompressed block */
            br_align_byte(&br);
            uint32_t lo = 0, hi = 0, nlo = 0, nhi = 0;
            if (!br_read(&br, 8, &lo) || !br_read(&br, 8, &hi) ||
                !br_read(&br, 8, &nlo) || !br_read(&br, 8, &nhi)) {
                ok = false;
                break;
            }
            uint16_t blen  = (uint16_t)(lo | (hi << 8));
            uint16_t bnlen = (uint16_t)(nlo | (nhi << 8));
            if ((uint16_t)(blen ^ 0xFFFFu) != bnlen) {
                ok = false;
                break;
            }
            if (!outbuf_reserve(&ob, blen)) {
                ok = false;
                break;
            }
            for (uint16_t i = 0; i < blen; ++i) {
                uint32_t byte_v = 0;
                if (!br_read(&br, 8, &byte_v)) {
                    ok = false;
                    break;
                }
                ob.data[ob.size++] = (uint8_t)byte_v;
            }
            if (!ok) break;
        } else if (btype == 1u || btype == 2u) {
            HuffTable lit_table;
            HuffTable dist_table;
            uint8_t   lengths[288 + 32];

            if (btype == 1u) {
                int i = 0;
                for (; i < 144; ++i) lengths[i] = 8;
                for (; i < 256; ++i) lengths[i] = 9;
                for (; i < 280; ++i) lengths[i] = 7;
                for (; i < 288; ++i) lengths[i] = 8;
                if (!huff_build(&lit_table, lengths, 288)) {
                    ok = false;
                    break;
                }
                for (i = 0; i < 32; ++i) lengths[i] = 5;
                if (!huff_build(&dist_table, lengths, 32)) {
                    ok = false;
                    break;
                }
            } else {
                uint32_t hlit = 0, hdist = 0, hclen = 0;
                if (!br_read(&br, 5, &hlit) || !br_read(&br, 5, &hdist) ||
                    !br_read(&br, 4, &hclen)) {
                    ok = false;
                    break;
                }
                int nlit  = (int)hlit + 257;
                int ndist = (int)hdist + 1;
                int nclen = (int)hclen + 4;
                if (nlit > 286 || ndist > 30) {
                    ok = false;
                    break;
                }

                uint8_t cl_lens[19];
                memset(cl_lens, 0, sizeof(cl_lens));
                for (int i = 0; i < nclen; ++i) {
                    uint32_t v = 0;
                    if (!br_read(&br, 3, &v)) {
                        ok = false;
                        break;
                    }
                    cl_lens[k_cl_order[i]] = (uint8_t)v;
                }
                if (!ok) break;

                HuffTable cl_table;
                if (!huff_build(&cl_table, cl_lens, 19)) {
                    ok = false;
                    break;
                }

                int total_codes = nlit + ndist;
                int idx         = 0;
                while (idx < total_codes) {
                    int sym = 0;
                    if (!huff_decode(&br, &cl_table, &sym)) {
                        ok = false;
                        break;
                    }
                    if (sym < 16) {
                        lengths[idx++] = (uint8_t)sym;
                    } else {
                        uint8_t  rep_val = 0;
                        uint32_t rep_cnt = 0;
                        if (sym == 16) {
                            if (idx == 0 || !br_read(&br, 2, &rep_cnt)) {
                                ok = false;
                                break;
                            }
                            rep_val = lengths[idx - 1];
                            rep_cnt += 3u;
                        } else if (sym == 17) {
                            if (!br_read(&br, 3, &rep_cnt)) {
                                ok = false;
                                break;
                            }
                            rep_cnt += 3u;
                        } else if (sym == 18) {
                            if (!br_read(&br, 7, &rep_cnt)) {
                                ok = false;
                                break;
                            }
                            rep_cnt += 11u;
                        } else {
                            ok = false;
                            break;
                        }
                        if (idx + (int)rep_cnt > total_codes) {
                            ok = false;
                            break;
                        }
                        while (rep_cnt-- > 0) {
                            lengths[idx++] = rep_val;
                        }
                    }
                }
                if (!ok) break;

                if (!huff_build(&lit_table, lengths, nlit) ||
                    !huff_build(&dist_table, lengths + nlit, ndist)) {
                    ok = false;
                    break;
                }
            }

            /* Decode Huffman-coded literals & LZ77 back-references */
            for (;;) {
                int sym = 0;
                if (!huff_decode(&br, &lit_table, &sym)) {
                    ok = false;
                    break;
                }
                if (sym < 256) {
                    if (!outbuf_reserve(&ob, 1u)) {
                        ok = false;
                        break;
                    }
                    ob.data[ob.size++] = (uint8_t)sym;
                } else if (sym == 256) {
                    break; /* End of block */
                } else if (sym <= 285) {
                    int      lidx   = sym - 257;
                    uint32_t lextra = 0;
                    if (!br_read(&br, k_len_extra[lidx], &lextra)) {
                        ok = false;
                        break;
                    }
                    size_t match_len = (size_t)k_len_base[lidx] + (size_t)lextra;

                    int dsym = 0;
                    if (!huff_decode(&br, &dist_table, &dsym) || dsym >= 30) {
                        ok = false;
                        break;
                    }
                    uint32_t dextra = 0;
                    if (!br_read(&br, k_dist_extra[dsym], &dextra)) {
                        ok = false;
                        break;
                    }
                    size_t dist = (size_t)k_dist_base[dsym] + (size_t)dextra;
                    if (dist == 0 || dist > ob.size ||
                        !outbuf_reserve(&ob, match_len)) {
                        ok = false;
                        break;
                    }
                    for (size_t k = 0; k < match_len; ++k) {
                        ob.data[ob.size] = ob.data[ob.size - dist];
                        ob.size++;
                    }
                } else {
                    ok = false;
                    break;
                }
            }
            if (!ok) break;
        } else {
            ok = false;
            break;
        }

        if (bfinal) {
            break;
        }
    }

    if (!ok) {
        free(ob.data);
        return false;
    }

    *out_data = ob.data;
    *out_len  = ob.size;
    return true;
}

/* ---------------------------------------------------------------------------
 * PNG Scanline Unfiltering & Pixel Conversion -> RGBA8888
 * --------------------------------------------------------------------------- */
static uint8_t paeth_predictor(int a, int b, int c) {
    int p  = a + b - c;
    int pa = p >= a ? (p - a) : (a - p);
    int pb = p >= b ? (p - b) : (b - p);
    int pc = p >= c ? (p - c) : (c - p);
    if (pa <= pb && pa <= pc) return (uint8_t)a;
    if (pb <= pc) return (uint8_t)b;
    return (uint8_t)c;
}

static bool unfilter_pass(const uint8_t *in_rows,
                          uint8_t *out_rows,
                          uint32_t w,
                          uint32_t h,
                          size_t stride,
                          size_t bpp) {
    (void)w;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t *src  = in_rows + (size_t)y * (1u + stride);
        uint8_t       *dst  = out_rows + (size_t)y * stride;
        const uint8_t *prev = (y > 0) ? (out_rows + (size_t)(y - 1u) * stride) : NULL;
        uint8_t        filt = src[0];
        src++;

        switch (filt) {
            case 0: /* None */
                memcpy(dst, src, stride);
                break;
            case 1: /* Sub */
                for (size_t i = 0; i < stride; ++i) {
                    uint8_t a = (i >= bpp) ? dst[i - bpp] : 0;
                    dst[i]    = (uint8_t)(src[i] + a);
                }
                break;
            case 2: /* Up */
                for (size_t i = 0; i < stride; ++i) {
                    uint8_t b = prev ? prev[i] : 0;
                    dst[i]    = (uint8_t)(src[i] + b);
                }
                break;
            case 3: /* Average */
                for (size_t i = 0; i < stride; ++i) {
                    int a  = (i >= bpp) ? dst[i - bpp] : 0;
                    int b  = prev ? prev[i] : 0;
                    dst[i] = (uint8_t)(src[i] + ((a + b) >> 1));
                }
                break;
            case 4: /* Paeth */
                for (size_t i = 0; i < stride; ++i) {
                    int a  = (i >= bpp) ? dst[i - bpp] : 0;
                    int b  = prev ? prev[i] : 0;
                    int c  = (prev && i >= bpp) ? prev[i - bpp] : 0;
                    dst[i] = (uint8_t)(src[i] + paeth_predictor(a, b, c));
                }
                break;
            default:
                return false;
        }
    }
    return true;
}

typedef struct PngDecodeMeta {
    uint32_t width;
    uint32_t height;
    uint8_t  bit_depth;
    uint8_t  color_type;
    uint8_t  interlace;
    uint8_t  plte[256 * 3];
    uint32_t plte_count;
    uint8_t  trns[256];
    uint32_t trns_len;
    bool     has_trns;
} PngDecodeMeta;

static uint8_t scale_subbyte_sample(uint32_t val, uint8_t depth) {
    switch (depth) {
        case 1: return val ? 255u : 0u;
        case 2: return (uint8_t)(val * 85u);
        case 4: return (uint8_t)(val * 17u);
        default: return (uint8_t)val;
    }
}

static uint32_t extract_sample_bits(const uint8_t *row,
                                    size_t sample_idx,
                                    uint8_t depth) {
    if (depth == 8) {
        return row[sample_idx];
    }
    if (depth == 16) {
        return ((uint32_t)row[sample_idx * 2u] << 8) | row[sample_idx * 2u + 1u];
    }
    size_t   bits_pos = sample_idx * (size_t)depth;
    uint8_t  byte_v   = row[bits_pos >> 3];
    unsigned shift    = (unsigned)(8u - depth - (bits_pos & 7u));
    return (uint32_t)((byte_v >> shift) & ((1u << depth) - 1u));
}

static void unpack_pixel_rgba(const PngDecodeMeta *m,
                              const uint8_t *row,
                              uint32_t x,
                              uint8_t dst[4]) {
    uint8_t  bd = m->bit_depth;
    uint32_t s0 = 0, s1 = 0, s2 = 0, s3 = 0;

    switch (m->color_type) {
        case 0: { /* Grayscale */
            s0 = extract_sample_bits(row, x, bd);
            uint8_t g = (bd == 16) ? (uint8_t)(s0 >> 8)
                                   : scale_subbyte_sample(s0, bd);
            uint8_t a = 255u;
            if (m->has_trns && m->trns_len >= 2u) {
                uint32_t key = ((uint32_t)m->trns[0] << 8) | m->trns[1];
                if (s0 == key) a = 0u;
            }
            dst[0] = g;
            dst[1] = g;
            dst[2] = g;
            dst[3] = a;
            break;
        }
        case 2: { /* RGB */
            s0 = extract_sample_bits(row, (size_t)x * 3u + 0u, bd);
            s1 = extract_sample_bits(row, (size_t)x * 3u + 1u, bd);
            s2 = extract_sample_bits(row, (size_t)x * 3u + 2u, bd);
            dst[0] = (bd == 16) ? (uint8_t)(s0 >> 8) : (uint8_t)s0;
            dst[1] = (bd == 16) ? (uint8_t)(s1 >> 8) : (uint8_t)s1;
            dst[2] = (bd == 16) ? (uint8_t)(s2 >> 8) : (uint8_t)s2;
            uint8_t a = 255u;
            if (m->has_trns && m->trns_len >= 6u) {
                uint32_t kr = ((uint32_t)m->trns[0] << 8) | m->trns[1];
                uint32_t kg = ((uint32_t)m->trns[2] << 8) | m->trns[3];
                uint32_t kb = ((uint32_t)m->trns[4] << 8) | m->trns[5];
                if (s0 == kr && s1 == kg && s2 == kb) a = 0u;
            }
            dst[3] = a;
            break;
        }
        case 3: { /* Indexed PLTE */
            uint32_t idx = extract_sample_bits(row, x, bd);
            if (idx < m->plte_count) {
                dst[0] = m->plte[idx * 3u + 0u];
                dst[1] = m->plte[idx * 3u + 1u];
                dst[2] = m->plte[idx * 3u + 2u];
            } else {
                dst[0] = dst[1] = dst[2] = 0u;
            }
            dst[3] = (m->has_trns && idx < m->trns_len) ? m->trns[idx] : 255u;
            break;
        }
        case 4: { /* Gray + Alpha */
            s0 = extract_sample_bits(row, (size_t)x * 2u + 0u, bd);
            s1 = extract_sample_bits(row, (size_t)x * 2u + 1u, bd);
            uint8_t g = (bd == 16) ? (uint8_t)(s0 >> 8) : (uint8_t)s0;
            uint8_t a = (bd == 16) ? (uint8_t)(s1 >> 8) : (uint8_t)s1;
            dst[0] = g;
            dst[1] = g;
            dst[2] = g;
            dst[3] = a;
            break;
        }
        case 6: { /* RGBA */
            s0 = extract_sample_bits(row, (size_t)x * 4u + 0u, bd);
            s1 = extract_sample_bits(row, (size_t)x * 4u + 1u, bd);
            s2 = extract_sample_bits(row, (size_t)x * 4u + 2u, bd);
            s3 = extract_sample_bits(row, (size_t)x * 4u + 3u, bd);
            dst[0] = (bd == 16) ? (uint8_t)(s0 >> 8) : (uint8_t)s0;
            dst[1] = (bd == 16) ? (uint8_t)(s1 >> 8) : (uint8_t)s1;
            dst[2] = (bd == 16) ? (uint8_t)(s2 >> 8) : (uint8_t)s2;
            dst[3] = (bd == 16) ? (uint8_t)(s3 >> 8) : (uint8_t)s3;
            break;
        }
        default:
            dst[0] = dst[1] = dst[2] = 0u;
            dst[3] = 255u;
            break;
    }
}

static uint32_t png_channels_for_type(uint8_t color_type) {
    switch (color_type) {
        case 0: return 1u;
        case 2: return 3u;
        case 3: return 1u;
        case 4: return 2u;
        case 6: return 4u;
        default: return 0u;
    }
}

bool omk4_png_decode_rgba(const uint8_t *png_data,
                          size_t png_size,
                          uint8_t **out_rgba,
                          uint32_t *out_width,
                          uint32_t *out_height) {
    if (!png_data || png_size < 33u || !out_rgba || !out_width || !out_height) {
        return false;
    }
    if (memcmp(png_data, k_png_sig, 8) != 0) {
        return false;
    }

    PngDecodeMeta meta;
    memset(&meta, 0, sizeof(meta));
    bool     got_ihdr  = false;
    uint8_t *idat_buf  = NULL;
    size_t   idat_size = 0;
    size_t   idat_cap  = 0;

    size_t pos = 8u;
    while (pos + 12u <= png_size) {
        uint32_t       clen  = read_be32(png_data + pos);
        const uint8_t *ctype = png_data + pos + 4u;
        if (pos + 12u + (size_t)clen > png_size) {
            free(idat_buf);
            return false;
        }
        const uint8_t *cdata = png_data + pos + 8u;
        pos += 12u + (size_t)clen;

        if (memcmp(ctype, "IHDR", 4) == 0) {
            if (clen != 13u || got_ihdr) {
                free(idat_buf);
                return false;
            }
            meta.width      = read_be32(cdata + 0);
            meta.height     = read_be32(cdata + 4);
            meta.bit_depth  = cdata[8];
            meta.color_type = cdata[9];
            uint8_t comp    = cdata[10];
            uint8_t filt    = cdata[11];
            meta.interlace  = cdata[12];

            if (meta.width == 0 || meta.height == 0 || meta.width > 16384u ||
                meta.height > 16384u || comp != 0 || filt != 0 ||
                meta.interlace > 1u) {
                free(idat_buf);
                return false;
            }
            if (png_channels_for_type(meta.color_type) == 0) {
                free(idat_buf);
                return false;
            }
            if (meta.bit_depth != 1 && meta.bit_depth != 2 &&
                meta.bit_depth != 4 && meta.bit_depth != 8 &&
                meta.bit_depth != 16) {
                free(idat_buf);
                return false;
            }
            if ((meta.color_type == 2 || meta.color_type == 4 ||
                 meta.color_type == 6) &&
                meta.bit_depth < 8) {
                free(idat_buf);
                return false;
            }
            if (meta.color_type == 3 && meta.bit_depth == 16) {
                free(idat_buf);
                return false;
            }
            got_ihdr = true;
        } else if (memcmp(ctype, "PLTE", 4) == 0) {
            if (clen % 3u == 0 && clen <= 256u * 3u) {
                memcpy(meta.plte, cdata, clen);
                meta.plte_count = clen / 3u;
            }
        } else if (memcmp(ctype, "tRNS", 4) == 0) {
            uint32_t copy_n = clen <= 256u ? clen : 256u;
            memcpy(meta.trns, cdata, copy_n);
            meta.trns_len = copy_n;
            meta.has_trns = true;
        } else if (memcmp(ctype, "IDAT", 4) == 0) {
            if (idat_size + (size_t)clen > idat_cap) {
                size_t nc = idat_cap ? idat_cap * 2u : 4096u;
                while (nc < idat_size + (size_t)clen) {
                    nc *= 2u;
                }
                uint8_t *nb = (uint8_t *)realloc(idat_buf, nc);
                if (!nb) {
                    free(idat_buf);
                    return false;
                }
                idat_buf = nb;
                idat_cap = nc;
            }
            if (clen > 0) {
                memcpy(idat_buf + idat_size, cdata, clen);
                idat_size += clen;
            }
        } else if (memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
    }

    if (!got_ihdr || !idat_buf || idat_size == 0) {
        free(idat_buf);
        return false;
    }

    uint32_t channels  = png_channels_for_type(meta.color_type);
    size_t   bits_pp   = (size_t)channels * (size_t)meta.bit_depth;
    size_t   bpp       = (bits_pp + 7u) / 8u;
    size_t   full_row  = ((size_t)meta.width * bits_pp + 7u) / 8u;
    size_t   hint_size = (size_t)meta.height * (1u + full_row);

    uint8_t *inflated = NULL;
    size_t   inf_len  = 0;
    bool     inf_ok   = zlib_inflate(idat_buf, idat_size, hint_size, &inflated, &inf_len);
    free(idat_buf);
    if (!inf_ok) {
        return false;
    }

    uint8_t *rgba = (uint8_t *)malloc((size_t)meta.width * (size_t)meta.height * 4u);
    if (!rgba) {
        free(inflated);
        return false;
    }

    if (meta.interlace == 0u) {
        size_t needed = (size_t)meta.height * (1u + full_row);
        if (inf_len < needed) {
            free(inflated);
            free(rgba);
            return false;
        }
        uint8_t *unfiltered = (uint8_t *)malloc((size_t)meta.height * full_row);
        if (!unfiltered) {
            free(inflated);
            free(rgba);
            return false;
        }
        bool ok = unfilter_pass(inflated, unfiltered, meta.width, meta.height,
                                full_row, bpp);
        if (ok) {
            for (uint32_t y = 0; y < meta.height; ++y) {
                const uint8_t *row = unfiltered + (size_t)y * full_row;
                for (uint32_t x = 0; x < meta.width; ++x) {
                    unpack_pixel_rgba(&meta,
                                      row,
                                      x,
                                      rgba + ((size_t)y * meta.width + x) * 4u);
                }
            }
        }
        free(unfiltered);
        free(inflated);
        if (!ok) {
            free(rgba);
            return false;
        }
    } else {
        /* Adam7 interlaced decoding (7 passes) */
        static const uint32_t k_x0[7] = {0, 4, 0, 2, 0, 1, 0};
        static const uint32_t k_y0[7] = {0, 0, 4, 0, 2, 0, 1};
        static const uint32_t k_dx[7] = {8, 8, 4, 4, 2, 2, 1};
        static const uint32_t k_dy[7] = {8, 8, 8, 4, 4, 2, 2};

        size_t offset = 0;
        bool   ok     = true;
        for (int pass = 0; pass < 7 && ok; ++pass) {
            if (meta.width <= k_x0[pass] || meta.height <= k_y0[pass]) {
                continue;
            }
            uint32_t pw = (meta.width - k_x0[pass] + k_dx[pass] - 1u) / k_dx[pass];
            uint32_t ph = (meta.height - k_y0[pass] + k_dy[pass] - 1u) / k_dy[pass];
            size_t   pstride = ((size_t)pw * bits_pp + 7u) / 8u;
            size_t   pbytes  = (size_t)ph * (1u + pstride);
            if (offset + pbytes > inf_len) {
                ok = false;
                break;
            }
            uint8_t *unf = (uint8_t *)malloc((size_t)ph * pstride);
            if (!unf) {
                ok = false;
                break;
            }
            ok = unfilter_pass(inflated + offset, unf, pw, ph, pstride, bpp);
            if (ok) {
                for (uint32_t py = 0; py < ph; ++py) {
                    const uint8_t *row = unf + (size_t)py * pstride;
                    uint32_t       dy  = k_y0[pass] + py * k_dy[pass];
                    for (uint32_t px = 0; px < pw; ++px) {
                        uint32_t dx = k_x0[pass] + px * k_dx[pass];
                        unpack_pixel_rgba(&meta,
                                          row,
                                          px,
                                          rgba + ((size_t)dy * meta.width + dx) * 4u);
                    }
                }
            }
            free(unf);
            offset += pbytes;
        }
        free(inflated);
        if (!ok) {
            free(rgba);
            return false;
        }
    }

    *out_rgba   = rgba;
    *out_width  = meta.width;
    *out_height = meta.height;
    return true;
}

bool omk4_png_read_rgba(const char *path,
                        uint8_t **out_rgba,
                        uint32_t *out_width,
                        uint32_t *out_height) {
    if (!path) {
        return false;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    long fsize = ftell(fp);
    if (fsize <= 0 || fsize > 128L * 1024L * 1024L) {
        fclose(fp);
        return false;
    }
    rewind(fp);

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(fp);
        return false;
    }
    size_t got = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    if (got != (size_t)fsize) {
        free(buf);
        return false;
    }

    bool ok = omk4_png_decode_rgba(buf, (size_t)fsize, out_rgba, out_width, out_height);
    free(buf);
    return ok;
}

bool omk4_ppm_write_rgba(const char *path,
                         const uint8_t *rgba,
                         uint32_t width,
                         uint32_t height,
                         uint32_t stride_bytes) {
    if (!path || !rgba || width == 0 || height == 0) {
        return false;
    }
    if (stride_bytes == 0) {
        stride_bytes = width * 4u;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return false;
    }
    if (fprintf(fp, "P6\n%u %u\n255\n", width, height) < 0) {
        fclose(fp);
        return false;
    }
    uint8_t *row_rgb = (uint8_t *)malloc((size_t)width * 3u);
    if (!row_rgb) {
        fclose(fp);
        return false;
    }
    bool ok = true;
    for (uint32_t y = 0; y < height && ok; ++y) {
        const uint8_t *src = rgba + (size_t)y * stride_bytes;
        for (uint32_t x = 0; x < width; ++x) {
            row_rgb[x * 3u + 0u] = src[x * 4u + 0u];
            row_rgb[x * 3u + 1u] = src[x * 4u + 1u];
            row_rgb[x * 3u + 2u] = src[x * 4u + 2u];
        }
        if (fwrite(row_rgb, 1, (size_t)width * 3u, fp) != (size_t)width * 3u) {
            ok = false;
        }
    }
    free(row_rgb);
    if (fclose(fp) != 0) {
        ok = false;
    }
    return ok;
}
