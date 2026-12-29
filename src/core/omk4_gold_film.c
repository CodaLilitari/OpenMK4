/*
 * OpenMK4 - Films on the player's disc of Mortal Kombat Gold.
 *
 * They are 320 by 240 pictures as MPEG-1, 30 a second, and sound as ADX, 44,100 samples a second on two sides, with a packet of one of the
 * two in each sector. Both are read as they are needed, so not even a very long ending has to fit in memory.
 *
 * The two decoders are Coda's, from OpenMKGold (engine/movie.c). They are carried over with few changes.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_gold_film.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    WIDTH = OMK4_GOLD_FILM_WIDTH, HEIGHT = OMK4_GOLD_FILM_HEIGHT, SAMPLES = OMK4_GOLD_FILM_SAMPLES,
    SECTOR = OMK4_GOLD_SECTOR, SOUND = 0xC0, VIDEO = 0xE0
};
struct stream {
    Omk4GoldDisc *disc;
    const Omk4GoldFile *file;
    uint32_t next; /* sector */
    unsigned channel, pos, end;
    uint8_t sector[SECTOR];
};
static uint32_t be16(const uint8_t *s) { return (uint32_t)s[0] << 8 | s[1]; }
static uint32_t be32(const uint8_t *s) { return be16(s) << 16 | be16(s + 2); }

/* Each pack has a sector of its own and begins with 12 bytes that tell the time. Then comes one packet. This finds the next one of its
 * channel and leaves out what stands before its bytes: stuffing, the size of a buffer, and one or two times. */
static int packet(struct stream *input) {
    uint8_t *s = input->sector;
    while (omk4_gold_file_read(input->disc, input->file, input->next, s)) {
        uint32_t before = input->next++ * SECTOR;
        unsigned n = input->file->bytes - before < SECTOR ? input->file->bytes - before : SECTOR;
        if (n < 19 || be32(s) != 0x1BA || be32(s + 12) != (0x100 | input->channel)) continue;
        unsigned end = 18 + be16(s + 16);
        if (end > n) return 0;
        unsigned k = 18;
        while (k < end && s[k] == 0xFF) k++;
        if (k < end && (s[k] & 0xC0) == 0x40) k += 2;
        if (k >= end) return 0;
        if (s[k] == 0x0F) k++;
        else if (s[k] >> 4 == 2) k += 5;
        else if (s[k] >> 4 == 3) k += 10;
        else return 0;
        if (k >= end) return 0;
        input->pos = k;
        input->end = end;
        return 1;
    }
    return 0;
}
static int read_bytes(struct stream *input, uint8_t *out, unsigned size) {
    while (size) {
        if (input->pos == input->end && !packet(input)) return 0;
        unsigned n = input->end - input->pos;
        if (n > size) n = size;
        memcpy(out, input->sector + input->pos, n);
        input->pos += n;
        out += n;
        size -= n;
    }
    return 1;
}

struct soundtrack {
    struct stream input;
    uint32_t samples;
    int coeff[2], last[2], older[2];
    unsigned pos;
    int16_t block[32][2];
};
static int audio_open(struct soundtrack *a, Omk4GoldDisc *disc, const Omk4GoldFile *file) {
    a->input = (struct stream){.disc = disc, .file = file, .channel = SOUND};
    uint8_t header[20];
    if (!read_bytes(&a->input, header, sizeof header) || be16(header) != 0x8000 ||
            header[4] != 3 || header[5] != 18 || header[6] != 4 || header[7] != 2 ||
            be32(header + 8) != 44100 || header[18] != 3) return 0;
    unsigned first = 4 + be16(header + 2);
    if (first < sizeof header || first > a->input.end - a->input.pos + sizeof header) return 0;
    a->input.pos += first - sizeof header;
    a->samples = be32(header + 12);
    if (!a->samples || a->samples > file->bytes / 36 * 32) return 0;

    /* A second-order predictor with the high-pass cutoff stored in ADX. */
    double f = be16(header + 16) * (6.283185307179586 / 44100.0);
    double b = sqrt(2.0) - 1.0, z = sqrt(2.0) - cos(f);
    double p = (z - sqrt((z + b) * (z - b))) / b;
    a->coeff[0] = (int)(8192.0 * p);
    a->coeff[1] = (int)(-4096.0 * p * p);
    a->pos = 32;
    return 1;
}

static int audio_block(struct soundtrack *a) {
    uint8_t bytes[36];
    if (!read_bytes(&a->input, bytes, sizeof bytes)) return 0;
    for (unsigned ch = 0; ch < 2; ++ch) {
        const uint8_t *s = bytes + 18 * ch;
        int scale = (int)be16(s);
        if (scale & 0x8000) return 0;
        for (unsigned i = 0; i < 32; ++i) {
            int delta = (s[2 + i / 2] >> ((i & 1) ? 0 : 4)) & 15;
            if (delta >= 8) delta -= 16;
            int predicted = (a->last[ch] * a->coeff[0] + a->older[ch] * a->coeff[1]) >> 12;
            int value = predicted + scale * delta;
            if (value < -32768) value = -32768;
            if (value > 32767) value = 32767;
            a->older[ch] = a->last[ch];
            a->last[ch] = value;
            a->block[i][ch] = (int16_t)value;
        }
    }
    a->pos = 0;
    return 1;
}

/* What is heard during one picture. Behind the end there is silence. */
static void audio_picture(struct soundtrack *a, int16_t *out) {
    for (unsigned i = 0; i < SAMPLES; ++i) {
        if (!a->samples || (a->pos == 32 && !audio_block(a))) {
            a->samples = 0;
            memset(out + 2 * i, 0, 2 * (SAMPLES - i) * sizeof *out);
            return;
        }
        a->samples--;
        out[2 * i] = a->block[a->pos][0];
        out[2 * i + 1] = a->block[a->pos][1];
        a->pos++;
    }
}

/* MPEG-1 video (ISO/IEC 11172-2). A start code separates each header
 * and slice. Keep just one such unit at a time. Four extra bytes let
 * the bit reader look ahead at the end, never consume past it. */
enum {
    UNIT = 65536, MB_W = WIDTH / 16, MB_H = HEIGHT / 16, LUMA = WIDTH * HEIGHT,
    INTRA = 1, PREDICTED = 2, BETWEEN = 3,
    DC = 1, PATTERN = 2, FORWARD = 4, BACKWARD = 8, QUANT = 16
};
struct bits {
    const uint8_t *bytes;
    unsigned pos, end;
    int bad;
};
static unsigned peek(const struct bits *b, unsigned n) {
    uint32_t word = be32(b->bytes + (b->pos >> 3)) << (b->pos & 7);
    return word >> (32 - n);
}
static unsigned get(struct bits *b, unsigned n) {
    if (n > b->end - b->pos) { b->bad = 1; return 0; }
    if (!n) return 0;
    unsigned value = peek(b, n);
    b->pos += n;
    return value;
}
static int skip_extra(struct bits *b) {
    while (get(b, 1)) get(b, 8);
    return !b->bad;
}
struct image {
    uint8_t y[LUMA], cb[LUMA / 4], cr[LUMA / 4];
};
struct video {
    struct stream input;
    uint8_t unit[UNIT + 4];
    int code;
    uint8_t weight[2][64];              /* non-intra and intra, in scan order */
    struct image reference[2], b_frame;
    struct image *older, *newer;
    unsigned type, full[2], residual[2];
    int basis[8][8];
};
static int next_byte(struct stream *input) {
    if (input->pos == input->end && !packet(input)) return -1;
    return input->sector[input->pos++];
}
static int unit(struct video *v, struct bits *b) {
    int code = v->code;
    unsigned n = 0;
    do {
        int byte = next_byte(&v->input);
        if (byte < 0) { v->code = -1; break; }
        if (n >= UNIT) return -1;
        v->unit[n++] = (uint8_t)byte;
        if (byte == 1 && n >= 3 && !v->unit[n - 2] && !v->unit[n - 3]) {
            n -= 3;
            v->code = next_byte(&v->input);
            break;
        }
    } while (1);
    memset(v->unit + n, 0, 4);
    *b = (struct bits){.bytes = v->unit, .end = n * 8};
    return code;
}
static const uint8_t zigzag[64] = {
     0, 1, 8,16, 9, 2, 3,10, 17,24,32,25,18,11, 4, 5,
    12,19,26,33,40,48,41,34, 27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36, 29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46, 53,60,61,54,47,55,62,63
};

static int sequence(struct video *v, struct bits *b) {
    static const uint8_t defaults[64] = {
         8,16,19,22,26,27,29,34, 16,16,22,24,27,29,34,37,
        19,22,26,27,29,34,34,38, 22,22,26,27,29,34,37,40,
        22,26,27,29,32,35,40,48, 26,27,29,32,35,40,48,58,
        26,27,29,34,38,46,56,69, 27,29,35,38,46,56,69,83
    };
    if (get(b, 12) != WIDTH || get(b, 12) != HEIGHT) return 0;
    get(b, 4);                          /* pixel aspect */
    if (get(b, 4) != 5) return 0;       /* 30 pictures/s */
    get(b, 18);                         /* bit rate */
    if (!get(b, 1)) return 0;
    get(b, 11);                         /* buffer size and constraint flag */
    for (int intra = 1; intra >= 0; --intra) {
        int custom = get(b, 1);
        for (unsigned i = 0; i < 64; ++i) {
            int q = custom ? (int)get(b, 8) : intra ? defaults[zigzag[i]] : 16;
            if (!q) return 0;
            v->weight[intra][i] = (uint8_t)q;
        }
    }
    return !b->bad;
}

/* Decode a group of variable-length codes by its count of leading
 * zeroes. The largest group used for macroblocks has only eight bits
 * following its leading one. */
static unsigned leading(struct bits *b, unsigned max) {
    unsigned n = 0;
    while (n <= max && !get(b, 1)) n++;
    if (n > max) b->bad = 1;
    return n;
}

/* Address increment, including escapes (33 more) and stuffing. */
static unsigned increment(struct bits *b) {
    unsigned total = 0;
    for (;;) {
        unsigned n = leading(b, 7);
        switch (n) {
        case 0: return total + 1;
        case 1: return total + 3 - get(b, 1);
        case 2: return total + 5 - get(b, 1);
        case 3: return total + 7 - get(b, 1);
        case 4: {
            unsigned index = get(b, 2);
            if (index >= 2) return total + 11 - index;
            return total + 13 - ((index << 1) | get(b, 1));
        }
        case 5: {
            unsigned index = get(b, 2);
            if (index >= 2) return total + 17 - index;
            index = (index << 2) | get(b, 2);
            if (index >= 2) return total + 23 - index;
            return total + 25 - ((index << 1) | get(b, 1));
        }
        case 6: {
            unsigned index = get(b, 4);
            return index >= 8 ? total + 41 - index : 0;
        }
        case 7: {
            unsigned ext = get(b, 3);
            if (ext == 0) total += 33;
            else if (ext != 7) return 0;
            if (total > MB_W * MB_H) return 0;
            break;
        }
        default: return 0;
        }
    }
}
static unsigned mode(struct bits *b, unsigned type) {
    if (type == INTRA) {
        if (get(b, 1)) return DC;
        return get(b, 1) ? QUANT | DC : 0;
    }
    unsigned n = leading(b, 5);
    if (type == PREDICTED) {
        switch (n) {
        case 0: return FORWARD | PATTERN;
        case 1: return PATTERN;
        case 2: return FORWARD;
        case 3: return get(b, 1) ? DC : QUANT | FORWARD | PATTERN;
        case 4: return QUANT | PATTERN;
        case 5: return QUANT | DC;
        default: return 0;
        }
    }
    switch (n) {
    case 0: return FORWARD | BACKWARD | (get(b, 1) ? PATTERN : 0);
    case 1: return BACKWARD | (get(b, 1) ? PATTERN : 0);
    case 2: return FORWARD | (get(b, 1) ? PATTERN : 0);
    case 3: return get(b, 1) ? DC : QUANT | FORWARD | BACKWARD | PATTERN;
    case 4: return QUANT | PATTERN | (get(b, 1) ? FORWARD : BACKWARD);
    case 5: return QUANT | DC;
    default: return 0;
    }
}
static unsigned pattern(struct bits *b) {
    static const uint8_t short_pattern[12] = {62,2,61,1,56,52,44,28,40,20,48,12};
    static const uint8_t mid_pattern[8] = {34,18,10,6,33,17,9,5};
    static const uint8_t long_pattern[28] = {
        58,54,46,30,57,53,45,29,38,26,37,25,43,23,51,15,
        42,22,50,14,41,21,49,13,35,19,11,7
    };
    unsigned x = peek(b, 9);
    if (x >= 448) { get(b, 3); return 60; }
    if (x >= 320) { get(b, 4); return 4u << (13 - (x >> 5)); }
    if (x >= 128) { get(b, 5); return short_pattern[(x >> 4) - 8]; }
    if (x >= 96) { get(b, 6); return ((unsigned[]){63,3,36,24})[(x >> 3) - 12]; }
    if (x >= 64) { get(b, 7); return mid_pattern[(x >> 2) - 16]; }
    if (x >= 8) { get(b, 8); return long_pattern[(x >> 1) - 4]; }
    get(b, 9);
    return ((unsigned[]){0,0,39,27,59,55,47,31})[x];
}

/* Table B.10: motion component magnitude, then sign and residual.
 * Predictors stay in coded units until compensation, even for full
 * pixel vectors. */
static int component(struct bits *b, int previous, unsigned r) {
    unsigned n = leading(b, 6);
    int m;
    switch (n) {
    case 0: return previous;
    case 1: case 2: case 3: m = (int)n; break;
    case 4: m = get(b, 1) ? 4 : 6 - (int)get(b, 1); break;
    case 5: {
        if (get(b, 1)) { m = 7; break; }
        int low = (int)get(b, 2);
        m = low ? 11 - low : 12 - (int)get(b, 1);
        break;
    }
    case 6: {
        int low = (int)get(b, 3);
        if (low < 4) { b->bad = 1; return 0; }
        m = 20 - low;
        break;
    }
    default: return 0;
    }
    int minus = get(b, 1);
    int distance = ((m - 1) << r) + 1 + (int)get(b, r);
    int value = previous + (minus ? -distance : distance), bound = 16 << r;
    if (value >= bound) value -= 2 * bound;
    if (value < -bound) value += 2 * bound;
    return value;
}

/* Tables B.12 and B.13: signed differential from the last DC value of
 * the same colour. A leading zero in the value denotes a negative. */
static int dc_delta(struct bits *b, int chroma) {
    unsigned size = get(b, 2);
    if (!chroma) {
        if (size == 2) size = get(b, 1) ? 3 : 0;
        else if (size == 3) {
            size = 4;
            while (size < 11 && get(b, 1)) ++size;
        } else ++size;
    } else if (size == 3) {
        while (size < 11 && get(b, 1)) ++size;
    }
    if (!size) return 0;
    int value = (int)get(b, size);
    return value >= (1 << (size - 1)) ? value : value - (1 << size) + 1;
}

struct coefficient { uint8_t zeros, magnitude; };
/* Table B.14: run / level. A small group follows each distinct unary
 * prefix. The three longest groups are contiguous sequences of values.
 * A coefficient with magnitude zero means the end of the block. */
static struct coefficient next_coefficient(struct bits *b) {
    static const struct coefficient prefix00100[8] = {
        {13,1},{0,6},{12,1},{11,1},{3,2},{1,3},{0,5},{10,1}
    };
    static const struct coefficient prefix0001[4] = {{7,1},{6,1},{1,2},{5,1}};
    static const struct coefficient prefix00001[4] = {{2,2},{9,1},{0,4},{8,1}};
    static const struct coefficient ten[8] = {
        {16,1},{5,2},{0,7},{2,3},{1,4},{15,1},{14,1},{4,2}
    };
    static const struct coefficient twelve[16] = {
        {0,11},{8,2},{4,3},{0,10},{2,4},{7,2},{21,1},{20,1},
        {0,9},{19,1},{18,1},{1,5},{3,3},{0,8},{6,2},{17,1}
    };
    static const struct coefficient thirteen[16] = {
        {10,2},{9,2},{5,3},{3,4},{2,5},{1,7},{1,6},{0,15},
        {0,14},{0,13},{0,12},{26,1},{25,1},{24,1},{23,1},{22,1}
    };
    unsigned n = leading(b, 11);
    switch (n) {
    case 0: return (struct coefficient){0, (uint8_t)get(b, 1)};
    case 1:
        if (get(b, 1)) return (struct coefficient){1,1};
        return get(b, 1) ? (struct coefficient){2,1} : (struct coefficient){0,2};
    case 2:
        switch (get(b, 2)) {
        case 1: return (struct coefficient){0,3};
        case 2: return (struct coefficient){4,1};
        case 3: return (struct coefficient){3,1};
        default: return prefix00100[get(b, 3)];
        }
    case 3: return prefix0001[get(b, 2)];
    case 4: return prefix00001[get(b, 2)];
    case 5: return (struct coefficient){64,0};      /* escape */
    case 6: return ten[get(b, 3)];
    case 7: return twelve[get(b, 4)];
    case 8: return thirteen[get(b, 4)];
    case 9: return (struct coefficient){0, 31 - get(b, 4)};
    case 10: {
        unsigned i = get(b, 4);
        if (i < 9) return (struct coefficient){0, 40 - i};
        return (struct coefficient){1, 23 - i};
    }
    case 11: {
        unsigned i = get(b, 4);
        if (i < 4) return (struct coefficient){1, 18 - i};
        if (i == 4) return (struct coefficient){6,3};
        if (i < 11) return (struct coefficient){21 - i, 2};
        return (struct coefficient){42 - i, 1};
    }
    default: return (struct coefficient){0,0};
    }
}
static int escaped_level(struct bits *b) {
    int level = (int)get(b, 8);
    if (!level) return (int)get(b, 8);
    if (level == 128) return (int)get(b, 8) - 256;
    return level > 127 ? level - 256 : level;
}

static int limit(int x, int top) { return x < 0 ? 0 : x > top ? top : x; }
static uint8_t byte(int x) { return (uint8_t)limit(x, 255); }

/* Separable, fixed-point inverse DCT. The two passes use a 14-bit
 * cosine basis and one final rounding. Constant blocks avoid both. */
static void transform(const struct video *v, uint8_t *dst, unsigned stride,
                      int add, const int *coeff, unsigned rows, int constant) {
    if (constant) {
        int change = (coeff[0] + 4) >> 3;
        for (unsigned y = 0; y < 8; ++y, dst += stride) {
            if (!add) memset(dst, byte(change), 8);
            else for (unsigned x = 0; x < 8; ++x) dst[x] = byte(dst[x] + change);
        }
        return;
    }
    int horizontal[8][8];
    for (unsigned j = 0; j < rows; ++j) {
        for (unsigned x = 0; x < 8; ++x) {
            int sum = 0;
            for (unsigned i = 0; i < 8; ++i) sum += v->basis[x][i] * coeff[j * 8 + i];
            horizontal[j][x] = sum;
        }
    }
    for (unsigned y = 0; y < 8; ++y, dst += stride) {
        for (unsigned x = 0; x < 8; ++x) {
            int64_t sum = INT64_C(1) << 29;
            for (unsigned j = 0; j < rows; ++j)
                sum += (int64_t)v->basis[y][j] * horizontal[j][x];
            dst[x] = byte((int)(sum >> 30) + (add ? dst[x] : 0));
        }
    }
}
static int block(struct video *v, struct bits *b, uint8_t *dst, unsigned stride,
                 int intra, int *dc, unsigned scale) {
    int coeff[64] = {0};
    unsigned position = 0, rows = 1;
    if (intra) {
        *dc += dc_delta(b, stride != WIDTH);
        if (*dc < -256 || *dc > 511) return 0;
        coeff[position++] = *dc * 8;
    }
    while (!b->bad) {
        int level;
        if (position == 0 && peek(b, 1)) {
            get(b, 1);
            level = get(b, 1) ? -1 : 1;
        } else {
            struct coefficient pair = next_coefficient(b);
            if (pair.zeros == 64) {
                position += get(b, 6);
                level = escaped_level(b);
            } else {
                if (!pair.magnitude) break;
                position += pair.zeros;
                level = get(b, 1) ? -pair.magnitude : pair.magnitude;
            }
        }
        if (position >= 64 || !level) return 0;
        unsigned index = zigzag[position];
        if (index / 8 + 1 > rows) rows = index / 8 + 1;
        int quant = (int)scale * v->weight[intra][position++];
        int value = ((2 * abs(level) + !intra) * quant) >> 4;
        if (value) value = (value - 1) | 1;
        coeff[index] = level < 0 ? -(value > 2048 ? 2048 : value) : value > 2047 ? 2047 : value;
    }
    if (b->bad) return 0;
    transform(v, dst, stride, !intra, coeff, rows, position <= 1);
    return 1;
}

/* The same half-pixel interpolation applies to chroma at half the
 * resolution. Clip the source coordinates before reading either tap. */
static void predict_plane(uint8_t *out, const uint8_t *from, int width, int height,
                          int x, int y, int size, int dx, int dy, int average) {
    int left = x + (dx >> 1), top = y + (dy >> 1);
    int hx = dx & 1, hy = dy & 1;
    out += y * width + x;
    if (!hx && !hy && !average && left >= 0 && left + size <= width &&
            top >= 0 && top + size <= height) {
        for (int j = 0; j < size; ++j, out += width)
            memcpy(out, from + (top + j) * width + left, (unsigned)size);
        return;
    }
    for (int j = 0; j < size; ++j, out += width) {
        const uint8_t *a = from + limit(top + j, height - 1) * width;
        const uint8_t *b = from + limit(top + j + hy, height - 1) * width;
        for (int i = 0; i < size; ++i) {
            int p = limit(left + i, width - 1);
            int q = limit(left + i + hx, width - 1);
            int sample = (a[p] + a[q] + b[p] + b[q] + 2) >> 2;
            out[i] = (uint8_t)(average ? (sample + out[i] + 1) >> 1 : sample);
        }
    }
}
struct vector2 { int x, y; };
static int predict(struct video *v, struct image *out, int index, unsigned mode,
                   const struct vector2 *vectors) {
    int x = (index % MB_W) * 16, y = (index / MB_W) * 16;
    int average = 0;
    for (unsigned d = 0; d < 2; ++d) {
        if (!(mode & (FORWARD << d))) continue;
        const struct image *from = d || v->type == PREDICTED ? v->newer : v->older;
        if (!from) return 0;
        int units = v->full[d] ? 2 : 1;
        int dx = vectors[d].x * units, dy = vectors[d].y * units;
        predict_plane(out->y, from->y, WIDTH, HEIGHT, x, y, 16, dx, dy, average);
        predict_plane(out->cb, from->cb, WIDTH/2, HEIGHT/2, x/2, y/2, 8, dx/2, dy/2, average);
        predict_plane(out->cr, from->cr, WIDTH/2, HEIGHT/2, x/2, y/2, 8, dx/2, dy/2, average);
        average = 1;
    }
    return average;
}

static int residuals(struct video *v, struct bits *b, struct image *out, int index,
                     int intra, unsigned coded, int *dc, unsigned scale) {
    int x = index % MB_W * 16, y = index / MB_W * 16;
    for (unsigned i = 0; i < 4; ++i) {
        if (!(coded & (32u >> i))) continue;
        uint8_t *at = out->y + (y + (int)(i / 2) * 8) * WIDTH + x + (i & 1) * 8;
        if (!block(v, b, at, WIDTH, intra, &dc[0], scale)) return 0;
    }
    int offset = y / 2 * (WIDTH / 2) + x / 2;
    if ((coded & 2) && !block(v, b, out->cb + offset, WIDTH / 2, intra, &dc[1], scale)) return 0;
    if ((coded & 1) && !block(v, b, out->cr + offset, WIDTH / 2, intra, &dc[2], scale)) return 0;
    return 1;
}
static int slice(struct video *v, struct bits *b, struct image *out, unsigned line, int *done) {
    int dc[3] = {128,128,128};
    struct vector2 vector[2] = {{0,0},{0,0}};
    unsigned previous = 0;
    int at = (int)(line - 1) * MB_W - 1;
    unsigned scale = get(b, 5);
    if (!scale || !skip_extra(b)) return 0;
    while (b->pos < b->end && peek(b, 23) && !b->bad) {
        unsigned distance = increment(b);
        if (!distance || distance >= (unsigned)(MB_W * MB_H - at)) return 0;
        int index = at + (int)distance;
        if (index < *done) return 0;
        while (*done < index) {
            if (v->type == INTRA) return 0;
            if (v->type == PREDICTED) {
                vector[0] = (struct vector2){0,0};
                previous = FORWARD;
            }
            if (!predict(v, out, *done, previous, vector)) return 0;
            dc[0] = dc[1] = dc[2] = 128;
            ++*done;
        }
        at = index;
        unsigned flags = mode(b, v->type);
        if (!flags) return 0;
        if (flags & QUANT) scale = get(b, 5);
        if (!scale) return 0;
        int intra = (flags & DC) != 0;
        if (intra) {
            vector[0] = vector[1] = (struct vector2){0,0};
        } else {
            dc[0] = dc[1] = dc[2] = 128;
            for (unsigned d = 0; d < 2; ++d) {
                if (!(flags & (FORWARD << d))) continue;
                vector[d].x = component(b, vector[d].x, v->residual[d]);
                vector[d].y = component(b, vector[d].y, v->residual[d]);
            }
            if (v->type == PREDICTED && !(flags & FORWARD)) {
                vector[0] = (struct vector2){0,0};
                flags |= FORWARD;
            }
            if (!predict(v, out, at, flags, vector)) return 0;
        }
        unsigned coded = (flags & PATTERN) ? pattern(b) : intra ? 63 : 0;
        if (!coded && (flags & PATTERN)) return 0;
        if (!residuals(v, b, out, at, intra, coded, dc, scale)) return 0;
        *done = at + 1;
        previous = flags;
    }
    return !b->bad;
}
static int picture_header(struct video *v, struct bits *b) {
    get(b, 10);                         /* temporal reference */
    v->type = get(b, 3);
    get(b, 16);                         /* buffer delay */
    if (v->type < INTRA || v->type > BETWEEN) return 0;
    for (unsigned d = 0; d < v->type - 1; ++d) {
        v->full[d] = get(b, 1);
        unsigned f = get(b, 3);
        if (!f) return 0;
        v->residual[d] = f - 1;
    }
    return skip_extra(b);
}
static int video_open(struct video *v, Omk4GoldDisc *disc, const Omk4GoldFile *file) {
    v->input = (struct stream){.disc = disc, .file = file, .channel = VIDEO};
    uint8_t start[4];
    if (!read_bytes(&v->input, start, sizeof start) || be32(start) != 0x1B3) return 0;
    v->code = start[3];
    for (unsigned x = 0; x < 8; ++x) {
        for (unsigned u = 0; u < 8; ++u) {
            double coefficient = u ? cos((2 * x + 1) * u * (3.141592653589793 / 16)) : sqrt(0.5);
            v->basis[x][u] = (int)round(16384.0 * coefficient);
        }
    }
    return 1;
}

/* A reference picture is decoded ahead of the B pictures which need
 * it. Present the previous reference, then the intervening B pictures,
 * and finally drain the last reference at the sequence end. */
static const struct image *next_picture(struct video *v) {
    struct bits bits;
    for (;;) {
        if (v->code == 0xB7 || v->code < 0) {
            const struct image *last = v->newer;
            v->newer = NULL;
            return last;
        }
        int code = unit(v, &bits);
        if (code < 0) return NULL;
        if (code == 0xB3 && !sequence(v, &bits)) return NULL;
        if (code != 0) continue;
        if (!picture_header(v, &bits)) return NULL;

        struct image *out = v->type == BETWEEN ? &v->b_frame
                            : &v->reference[v->newer == &v->reference[0]];
        int done = 0;
        while (v->code > 0 && v->code <= MB_H) {
            int line = unit(v, &bits);
            if (line < 1 || !slice(v, &bits, out, (unsigned)line, &done)) return NULL;
        }
        if (done != MB_W * MB_H) return NULL;
        if (v->type == BETWEEN) return out;
        v->older = v->newer;
        v->newer = out;
        if (v->older) return v->older;
    }
}

/* In MPEG-1 each colour sample lies at the centre of a 2x2 luma group.
 * For a luma centre the nearest colour centre on each axis has weight
 * 3/4, its neighbour 1/4. Extend the first and last sample at the edges.
 * Keep four fractional bits through the studio-range BT.601 conversion. */
static int chroma(const uint8_t *c, int uv, int dx, int dy) {
    return 9 * c[uv] + 3 * (c[uv + dx] + c[uv + dy]) + c[uv + dy + dx] - 16 * 128;
}

static void convert(const struct image *image, uint8_t *pixels) {
    for (int y = 0; y < HEIGHT; ++y) {
        int dy = !y || y == HEIGHT - 1 ? 0 : (y & 1) ? WIDTH / 2 : -WIDTH / 2;
        for (int x = 0; x < WIDTH; ++x) {
            int uv = y / 2 * (WIDTH / 2) + x / 2;
            int dx = !x || x == WIDTH - 1 ? 0 : (x & 1) ? 1 : -1;
            int u = chroma(image->cb, uv, dx, dy), v = chroma(image->cr, uv, dx, dy);
            int luma = 16 * (298 * (image->y[y * WIDTH + x] - 16) + 128);
            *pixels++ = byte((luma + 409 * v) >> 12);
            *pixels++ = byte((luma - 100 * u - 208 * v) >> 12);
            *pixels++ = byte((luma + 516 * u) >> 12);
            *pixels++ = 255;
        }
    }
}

struct Omk4GoldFilm {
    Omk4GoldFile file;
    struct video video;
    struct soundtrack sound;
};
Omk4GoldFilm *omk4_gold_film_open(Omk4GoldDisc *disc, const char *name) {
    Omk4GoldFilm *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    if (omk4_gold_file_open(disc, name, &f->file) && audio_open(&f->sound, disc, &f->file) && video_open(&f->video, disc, &f->file)) return f;
    omk4_gold_film_close(f);
    return NULL;
}
bool omk4_gold_film_picture(Omk4GoldFilm *f, uint8_t *rgba) {
    const struct image *picture = f ? next_picture(&f->video) : NULL;
    if (picture) convert(picture, rgba);
    return picture != NULL;
}
void omk4_gold_film_sound(Omk4GoldFilm *f, int16_t heard[2 * SAMPLES]) { audio_picture(&f->sound, heard); }
void omk4_gold_film_close(Omk4GoldFilm *f) {
    if (!f) return;
    omk4_gold_file_close(&f->file);
    free(f);
}
