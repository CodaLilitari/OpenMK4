/* Animations that are packed. The PC version keeps all of them in one file, sixteen frames together, and each frame as steps
 * from the one before it. The frame a body shows is unpacked when somebody asks for it.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "memory.h"

/* A place for each of twelve bodies. */
enum { BODIES = 12, WORDS_EACH = 32, NOBODY = 0x7FFFFFFF };
#define frames_kept(i) (0x00521AD8u + 4 * WORDS_EACH * (i))
#define times_used(i)  GLOBAL(uint32_t, 0x00521A68u + 4 * (i))
#define whose(i)       GLOBAL(ref, 0x00521AA8u + 4 * (i))
/* What the last one was made from. */
#define frame_wanted GLOBAL(int32_t, 0x00521A60u)
#define packed_at    GLOBAL(uint32_t, 0x00521A64u)
#define pose_alone   GLOBAL(uint8_t, 0x00521A98u)
#define unpacked_to  GLOBAL(uint32_t, 0x00521A9Cu)
#define part_count   GLOBAL(int32_t, 0x00521AA0u)
#define frame_count  GLOBAL(int32_t, 0x00521AA4u)
#define DEFAULT_ANIMATION 0x004FDE08u
/* For each eight bits that may come next: how many of them count, and from bit 7 on the step they stand for. */
#define step_codes(i) GLOBAL(uint16_t, 0x005220D8u + 2 * (i))

struct animation_words { uint32_t data; int32_t frames; uint32_t kind; };                /* PACKED, and in the upper half the words of a frame */
enum { PACKED = 0x8000 };

struct reader {
    const uint32_t *words;
    uint32_t at;                                   /* in bits */
    uint32_t look() const { return (uint32_t)((words[at >> 5] | (uint64_t)words[(at >> 5) + 1] << 32) >> (at & 31)); }
    uint32_t take(uint32_t count) {
        uint32_t bits = look() & ((1u << count) - 1);
        at += count;
        return bits;
    }
    void skip(uint32_t count) { at += count; }
};

enum { TOGETHER = 16, KEY = 7, MOST_PARTS = 34 };  /* the eighth of sixteen frames is stored as it is */
static void unpack(void) {
    const uint32_t *head = &GLOBAL(uint32_t, packed_at);           /* for x, y and z of the body: a factor, and what is added */
    reader in = {head + 6, 0};
    int32_t frame = frame_wanted, parts = part_count;
    for (;; frame -= TOGETHER) {
        uint32_t length = in.take(13);
        if (frame < TOGETHER) break;
        in.skip(length);
    }

    /* Each part has three angles. One that moves has a factor. */
    uint8_t moves[3 * MOST_PARTS], factor[3 * MOST_PARTS], step[3 * MOST_PARTS], as_it_is[3 * MOST_PARTS];
    int32_t least[3 * MOST_PARTS], angles = 3 * parts;
    for (int32_t i = 0; i < angles; i++) {
        uint32_t half = i % 3 >> 1;                /* the third has a bit less */
        moves[i] = (uint8_t)in.take(1);
        int32_t value = (int32_t)(in.take(11 - half) << half);
        least[i] = value & 0x400 ? value - 0x800 : value;
        if (moves[i]) factor[i] = (uint8_t)in.take(8);
    }

    /* From the one in the middle either back to the first, or on to the last. */
    int32_t steps = frame - KEY;
    if (steps <= 0) {
        int32_t key = KEY;
        if (frame_wanted >= ((frame_count - 1) & ~(TOGETHER - 1)) && ((frame_count - 1) & (TOGETHER - 1)) < KEY) key = (frame_count - 1) & (TOGETHER - 1);
        steps = key - frame;
    }
    uint8_t place[3];
    for (uint8_t &p : place) p = (uint8_t)in.take(8);
    for (int32_t i = 0; i < angles; i++) {
        if (!moves[i]) continue;
        step[i] = (uint8_t)in.take(4);
        if (step[i]) continue;
        if (steps) in.skip(8);
        else as_it_is[i] = (uint8_t)in.take(8);
    }
    uint32_t back = in.take(12);
    if (frame > KEY) in.skip(back);
    while (steps--) {
        if (steps) in.skip(24);
        else for (uint8_t &p : place) p = (uint8_t)in.take(8);
        for (int32_t i = 0; i < angles; i++) {
            if (!moves[i]) continue;
            uint32_t code = step_codes(in.look() & 255);
            in.skip(code & 15);
            step[i] = (step[i] + (code >> 7)) & 15;
            if (step[i]) continue;
            if (steps) in.skip(8);
            else as_it_is[i] = (uint8_t)in.take(8);
        }
    }

    uint32_t *out = &GLOBAL(uint32_t, unpacked_to);
    for (int i = 0; i < 3; i++) *out++ = (place[i] * head[2 * i] >> 8) + head[2 * i + 1];
    for (int32_t part = 0; part < parts; part++) {
        uint32_t word = 0;
        for (int32_t i = 0, bit = 0; i < 3; i++, bit += 11) {
            int32_t at = 3 * part + i, value = !moves[at] ? least[at] : step[at] ? factor[at] * (step[at] - 1) + least[at] : (int8_t)as_it_is[at] << 3;
            word += ((uint32_t)value & 0x7FF) >> (i >> 1) << bit;
        }
        *out++ = word;
    }
}
PORT(004013a0) { unpack(); }

/* The words of a frame of an animation: the place, and then a word for each part. */
ref animation_frame(ref animation, int32_t frame, int only_pose) {
    if (!*VIEW(uint32_t, animation)) animation = REF(DEFAULT_ANIMATION);
    const struct animation_words *a = VIEW(struct animation_words, animation);
    if (frame >= a->frames) frame = 0;
    uint32_t words = a->kind >> 16;
    if (!(a->kind & PACKED)) return (ref)((int32_t)a->data >> 2) + words * (uint32_t)frame;
    uint32_t mine = 0;
    while (mine < BODIES && whose(mine) != AR6) mine++;
    if (mine == BODIES) {                          /* whoever has needed his least often gives it up */
        mine = 0;
        for (uint32_t i = 1; i < BODIES; i++) if (times_used(i) < times_used(mine)) mine = i;
    }
    whose(mine) = AR6;
    packed_at = a->data;
    times_used(mine)++;
    frame_count = a->frames;
    part_count = (int32_t)words - 3;
    frame_wanted = frame;
    unpacked_to = frames_kept(mine);
    pose_alone = (uint8_t)only_pose;
    unpack();
    return REF(frames_kept(mine));
}
PORT(00401000) { c->result = animation_frame(c->argument[0], (int32_t)c->argument[1], (int)c->argument[2]); }

void frames_forget(void) {
    for (uint32_t i = 0; i < BODIES; i++) {
        times_used(i) = 0;
        whose(i) = NOBODY;
    }
}
PORT(00401370) { frames_forget(); }
