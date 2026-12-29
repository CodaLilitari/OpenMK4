/* Models are read into three megabytes of the PC version's own, and their pages of textures into fifteen places.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "memory.h"
#include "gold.h"
#include "outside.h"
#include "roster.h"

/* ---- blocks ---------------------------------------------------------------------------------------------------- */

struct block {                                     /* and then its data */
    uint32_t size;                                 /* in 24 bits, with these twelve bytes; then six bits for the kind, and FREE */
    uint32_t owner;                                /* the word that has the data's address: it is cleared when they are gone */
    uint32_t before;                               /* the block in front of it */
};
enum : uint32_t { POOL = 0x007B2080, POOL_BYTES = 0x300000, POOL_END = 0x00AB2074, HEAD = 12, SIZE = 0xFFFFFF, KIND = 0x3F000000, FREE = 0x80000000 };
#define BLOCK(address) GLOBAL(struct block, address)
#define OUT_OF_MEMORY 0x004F2F08u                  /* a text */
/* The 1998 version ends when its three megabytes are full. That happens if everybody keeps turning into somebody else, which is one of its
 * kodes: no fighter's model is given back during a match. Here there is as much again behind them. And see others_leave. */
static constexpr struct pool { uint32_t begin, end; } pools[] = {
    {POOL, POOL_END},
#ifdef OMK4_APART
    {MORE_MODELS, MORE_MODELS + (POOL_END - POOL)},
#endif
};

void memory_begin(void) {
    memset(&GLOBAL(uint8_t, POOL), 0, POOL_BYTES);
    for (const struct pool &p : pools) {
        BLOCK(p.begin).before = p.begin;
        BLOCK(p.begin).size = (p.end - p.begin) | FREE;
    }
}
PORT(004b4e80) { memory_begin(); }

static bool others_leave(uint32_t but);

uint32_t memory_take(uint32_t owner, uint32_t bytes, uint32_t kind) {
    uint32_t need = (bytes + 27) & ~3u, found = 0, end = 0;
    do {
        for (const struct pool &p : pools) {
            if (found) break;
            end = p.end;
            for (uint32_t at = p.begin; at < p.end; at += BLOCK(at).size & SIZE)       /* the last one that is large enough */
                if (BLOCK(at).size & FREE && (BLOCK(at).size & SIZE) >= need) found = at;
        }
    } while (!found && others_leave(0xFFFFFFFFu));
    if (!found) outside_fails(OUT_OF_MEMORY);
    need -= HEAD;
    uint32_t mine = found + (BLOCK(found).size & SIZE) - need;                         /* its end is taken */
    BLOCK(mine).owner = owner;
    BLOCK(mine).size = (need & SIZE) | (kind & 0x3F) << 24;
    if ((BLOCK(found).size & SIZE) != need) {
        BLOCK(mine).before = found;
        uint32_t size = BLOCK(found).size;
        BLOCK(found).size = (((size - need) ^ size) & SIZE) ^ size;
        BLOCK(found).size |= FREE;
        uint32_t next = mine + (BLOCK(mine).size & SIZE);
        if (next < end) BLOCK(next).before = mine;
    }
    return GLOBAL(uint32_t, owner) = mine + HEAD;
}
PORT(004b4fc0) { c->result = memory_take(c->argument[0], c->argument[1], c->argument[2]); }

static uint32_t together(uint32_t size, uint32_t more) { return (size & ~SIZE) | ((size + more) & SIZE); }
void memory_give(uint32_t data) {
    uint32_t end = 0;
    for (const struct pool &p : pools) if (data >= p.begin && data <= p.end) end = p.end;
    if (!end) return;
    uint32_t mine = data - HEAD, owner = BLOCK(mine).owner;
    BLOCK(mine).size |= FREE;
    if (owner) GLOBAL(uint32_t, owner) = 0;
    uint32_t before = BLOCK(mine).before;
    if (before != mine && BLOCK(before).size & FREE) {
        BLOCK(mine + (BLOCK(mine).size & SIZE)).before = before;
        BLOCK(BLOCK(mine).before).size = together(BLOCK(BLOCK(mine).before).size, BLOCK(mine).size);
        mine = BLOCK(mine).before;
    }
    uint32_t next = mine + (BLOCK(mine).size & SIZE);
    if (next >= end || !(BLOCK(next).size & FREE)) return;
    BLOCK(mine).size = together(BLOCK(mine).size, BLOCK(next).size);
    next = mine + (BLOCK(mine).size & SIZE);
    if (next < end) BLOCK(next).before = mine;
}
PORT(004b4f10) { memory_give(c->argument[0]); }

static void kind_give(const struct pool &p, uint32_t kind) {
    for (uint32_t at = p.begin; at < p.end; at += BLOCK(at).size & SIZE) {
        uint32_t size = BLOCK(at).size;
        if (size & (FREE | 0x40000000) || (kind != 0xFFFFFFFFu && (size & KIND) >> 24 != kind)) continue;
        uint32_t owner = BLOCK(at).owner, data = owner ? GLOBAL(uint32_t, owner) : 0;
        memory_give(data ? data : at + HEAD);
    }
}
void memory_give_kind(uint32_t kind) { for (const struct pool &p : pools) kind_give(p, kind); }
PORT(004b5090) { memory_give_kind(c->argument[0]); }

/* ---- triangles that were made ready ------------------------------------------------------------------------------- */

#define some_not_needed GLOBAL(uint32_t, 0x00AB30C0u)
#define NO_OWNER 0x00AB30C4u
static void faces_leave(uint32_t owner) {
    uint32_t data = GLOBAL(uint32_t, owner);
    if (!data) return;
    BLOCK(data - HEAD).size = (BLOCK(data - HEAD).size & ~(uint32_t)KIND) | NOT_NEEDED << 24;
    BLOCK(data - HEAD).owner = NO_OWNER;
    some_not_needed = 1;
    GLOBAL(uint32_t, owner) = 0;
}
PORT(004bc670) { faces_leave(c->argument[0]); }
void faces_drop(ref part) { faces_leave(ADDRESS(part) + offsetof(struct part, unknown48)); }
PORT(004bc650) { faces_drop(AR0); }
void parts_drop(ref part) {
    AR0 = part;
    for (;;) {
        const struct part *p = PART(AR0);
        if (p->unknown48.bits) faces_drop(AR0);
        R0 = p->children.last;
        if (!R0) return;
        R0 = (uint32_t)p->children.count;
        if (R0 != 1) break;
        AR0 = p->children.last;
    }
    for (ref child = PART(AR0)->children.last, before; child; child = before) {
        before = PART(child)->siblings.previous;
        parts_drop(child);
        if (LEAVE || FLAGS & CARRY) {
            AR0 = child;
            set_flag(ZERO, !child);
            return;
        }
    }
    AR0 = R0 = 0;
    set_flag(ZERO, 1);
}
PORT(004bc5e0) { parts_drop(AR0); }

static void faces_give(void) {
    memory_give_kind(NOT_NEEDED);
    memory_give_kind(FACES_READY);
}
PORT(004bc6b0) { faces_give(); }
PORT(004bca00) { faces_give(); }
void leftovers_give(void) {                 /* once a frame */
    if (!some_not_needed) return;
    memory_give_kind(NOT_NEEDED);
    some_not_needed = 0;
}
PORT(004bc6d0) { leftovers_give(); }
PORT(004bcac0) { leftovers_give(); }

/* ---- pages of textures ------------------------------------------------------------------------------------------------ */

enum { SLOTS = 15, PAGE_BYTES = 0x20000, PAGE_SIDE = 256 };
#define slot_taken(i) GLOBAL(uint16_t, 0x00AB2CC0u + 2 * (uint32_t)(i))
#define slot_next     GLOBAL(int32_t, 0x00AB2D34u)
#define slot_changed(i) GLOBAL(uint8_t, 0x00F6BF28u + (uint32_t)(i))                  /* the card has to get it again */

void page_put(uint32_t slot, int32_t x, int32_t y, int32_t width, int32_t height) {
    uint32_t page = the_pages + PAGE_BYTES * (slot & 15);
#ifdef OMK4_APART
    if (slot >= 16) {
        page = MORE_PAGES + PAGE_BYTES * (slot - 16);
        GLOBAL(uint8_t, MORE_CHANGED + slot - 16) = 1;
    } else
#endif
    slot_changed(slot & 15) = 1;
    uint16_t *to = &GLOBAL(uint16_t, page) + PAGE_SIDE * y + x;
    const uint16_t *from = &GLOBAL(uint16_t, UNPACKED_PAGE);
    for (int32_t line = 0; line < height; line++, to += PAGE_SIDE, from += PAGE_SIDE) {
        if (!six_bits_green) memcpy(to, from, 2 * (size_t)width);
        else for (int32_t i = 0; i < width; i++) to[i] = (uint16_t)((from[i] & 0xFFE0) << 1 | (from[i] & 0x3F));
    }
}
PORT(004be440) { page_put(c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2], (int32_t)c->argument[3], (int32_t)c->argument[4]); }

/* A colour with the uppermost bit set is followed by how often it comes. */
static void page_unpack(uint32_t slot, int32_t width, int32_t height, const uint8_t *from) {
    if (width < 1 || height < 1) return;
    if (slot == 15) slot = 14;
    for (int32_t line = 0; line < height; line++) {
        uint16_t *to = &GLOBAL(uint16_t, UNPACKED_PAGE) + PAGE_SIDE * line;
        for (int32_t x = 0; x < width;) {
            uint16_t colour;
            memcpy(&colour, from, 2);
            from += 2;
            if (colour & 0x8000) for (int32_t left = *from++; left; left--) to[x++] = colour & 0x7FFF;
            else to[x++] = colour;
        }
    }
    page_put(slot, 0, 0, width, height);
}
PORT(004bc730) { page_unpack(c->argument[0] > 14 ? 14 : c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2], &GLOBAL(uint8_t, c->argument[3])); }

/* ---- models ------------------------------------------------------------------------------------------------------------- */

enum { MODELS = MODEL_NUMBERS, WANTED = 0x80000000 };
#define model_here(i)  GLOBAL(uint32_t, 0x00AB2D38u + 4 * (uint32_t)(i))             /* its record, or 0. WANTED: it has to be read */
#define pages_of(i)    GLOBAL(int32_t, 0x00AB2EF8u + 4 * (uint32_t)(i))
#define file_name (&GLOBAL(char, 0x00AB22B8u))
#define NAME_AS   0x004F450Cu                      /* the folder, and %s */

static uint32_t pages_at(uint32_t data) { return data + 4 + GLOBAL(uint32_t, data + 4); }
static int32_t slot_for_page(void) {               /* or -1 */
    int32_t slot = slot_next, tried = 0;
    for (; tried < SLOTS; tried++, slot++) {
        if (slot >= SLOTS) slot = 0;
        if (!slot_taken(slot)) break;
    }
    slot_next = slot;
    if (tried < SLOTS) {
        slot_taken(slot) = 0xFFFF;
        return slot;
    }
#ifdef OMK4_APART
    for (uint32_t i = 0; i < MORE_SLOTS; i++) {
        uint16_t *taken = &GLOBAL(uint16_t, MORE_TAKEN + 2 * i);
        if (*taken) continue;
        *taken = 0xFFFF;
        return (int32_t)(16 + i);
    }
#endif
    return -1;
}
static void slot_leave(int32_t slot) {
#ifdef OMK4_APART
    if (slot >= 16) GLOBAL(uint16_t, MORE_TAKEN + 2 * (uint32_t)(slot - 16)) = 0;
    else
#endif
    slot_taken(slot) = 0;
}
static uint32_t file_for(uint32_t which) {
    const struct model_record *record = VIEW(struct model_record, AR0);
    uint32_t place = ADDRESS(AR0) + 4;
#ifdef OMK4_APART
    if (is_golds(ADDRESS(AR0))) gold_file_comes(ADDRESS(AR0));
#endif
    if (record->data) return record->data;
    faces_give();
    const struct file_entry entry = GLOBAL(struct file_entry, record->files + 12 * which);
    outside_words(file_name, NAME_AS, entry.name, 0);
    int32_t bytes = outside_file_size(file_name);
    if (!bytes) return GLOBAL(uint32_t, place) = 0;
    uint32_t data = memory_take(place, (uint32_t)bytes, MODEL_DATA);
    if (!data) return GLOBAL(uint32_t, place) = 0;
    outside_file_read(file_name, PLACE(data), bytes);
    model_here(entry.number) = AR0;
    uint32_t at = pages_at(data);
    int32_t count = GLOBAL(uint16_t, at);
    pages_of(entry.number) = count;
    uint32_t slots = at += 4;
    for (; count > 0; count--, slots += 4) {
        int32_t width = GLOBAL(uint16_t, at), height = GLOBAL(uint16_t, at + 2);
        uint32_t packed;
        memcpy(&packed, &GLOBAL(uint8_t, at + 4), 4);
        at += 8;
        GLOBAL(uint16_t, slots) = 0xFFFF;
        int32_t slot = slot_for_page();
        if (slot < 0 && others_leave(entry.number)) slot = slot_for_page();
        if (slot >= 0) {
            page_unpack((uint32_t)slot, width, height, &GLOBAL(uint8_t, at));
            GLOBAL(uint16_t, slots) = GLOBAL(uint16_t, slots + 2) = (uint16_t)slot;
        }
        at += (uint32_t)((int32_t)packed >> 1) * 2;
    }
#ifdef OMK4_APART
    GLOBAL(uint8_t, MODEL_COLOURS + entry.number) = (uint8_t)which;
    gold_file_comes(ADDRESS(AR0));
#endif
    return data;
}
PORT(004bc810) { c->result = file_for(c->argument[0]); }

static void model_leaves(ref record) {
    uint32_t data = GLOBAL(uint32_t, ADDRESS(record) + 4);
#ifdef OMK4_APART
    if (is_golds(ADDRESS(record))) return;
#endif
    if (!data) return;
    uint32_t at = pages_at(data);
    for (int32_t count = GLOBAL(uint16_t, at); count > 0; count--) {
        int16_t slot = GLOBAL(int16_t, at += 4);
        if (slot != -1) slot_leave(slot);
    }
    uint32_t number = GLOBAL(struct file_entry, *VIEW(uint32_t, record)).number;
    model_here(number) = 0;
    pages_of(number) = 0;
    memory_give(data);
    slot_next = 0;
}
PORT(004bca10) { model_leaves(AR0); }

/* Every fighter whom somebody has turned into stays in memory until the match is over, and so do his textures. When there is no room left, those
 * leave whom nobody looks like at the moment. */
static bool others_leave([[maybe_unused]] uint32_t but) {
    bool left = false;
#ifdef OMK4_APART
    enum { FIGHTERS = 2, PARTS = 450 };
    if (!(kodes & KODE_CHANGELINGS)) return false;
    for (uint32_t i = 0; i < MODELS; i++) {
        const ref record = model_here(i);
        if (!record || record & WANTED || i == but || GLOBAL(struct file_entry, *VIEW(uint32_t, record)).group != FIGHTERS) continue;
        bool shown = false;
        const struct part *p = VIEW(struct part, the_parts);
        for (int k = 0; k < PARTS && !shown; k++, p++)
            shown = p->siblings.list != part_store && p->mesh && VIEW(uint32_t, p->mesh)[1] == ADDRESS(record);          /* drawing.cpp: struct mesh */
        if (shown) continue;
        model_leaves(record);
        left = true;
    }
#endif
    return left;
}

/* All that are wanted are read now. */
PORT(004bc980) {
    for (uint32_t i = 0; i < MODELS; i++) {
        AR0 = model_here(i);
        if (!(AR0 & WANTED)) continue;
        AR0 &= ~WANTED;
        port_call(0x004BC6F0u);
        if (LEAVE) return;
    }
}
/* All of a group leave. */
PORT(004bc9c0) {
    for (uint32_t i = 0; i < MODELS; i++) {
        AR0 = model_here(i);
        if ((int32_t)AR0 > 0 && GLOBAL(struct file_entry, *VIEW(uint32_t, AR0)).group == c->argument[0]) model_leaves(AR0);
    }
}
void models_forget(void) {
    memset(&model_here(0), 0, 4 * MODELS);
    memset(&slot_taken(0), 0, 2 * SLOTS);
#ifdef OMK4_APART
    memset(&GLOBAL(uint16_t, MORE_TAKEN), 0, 2 * MORE_SLOTS);
#endif
    memset(&GLOBAL(uint8_t, 0x00AB23D8u), 0, 4 * 0xC0);
}
PORT(004bca90) { models_forget(); }
