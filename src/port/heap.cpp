/* The game's own memory blocks. An object's table of numbered parts comes from here.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

struct block { struct link link; uint32_t words; };            /* its memory follows */
static constexpr uint32_t HEAD = sizeof(struct block) / 4, SMALLEST = 4, WORTH_SPLITTING = 8;

#define free_blocks GLOBAL(ref, 0x0053FDF4u)
#define used_blocks GLOBAL(ref, 0x0053FDF8u)
#define BLOCK(r)    EDIT(struct block, r)

static int holds(ref block, uint32_t words)     { return (int32_t)words <= (int32_t)BLOCK(block)->words; }
static int ends_at(ref block, uint32_t end)     { return block + BLOCK(block)->words + HEAD == end; }
static int starts_at(ref block, uint32_t start) { return block == start; }

static ref find_free(int (*fits)(ref, uint32_t), uint32_t value) {
    for (ref block = VIEW(struct list, free_blocks)->last; block; block = BLOCK(block)->link.previous) {
        int fit = fits(block, value);
        set_flag(CARRY, fit);
        if (fit) {
            set_flag(ZERO, 0);
            return block;
        }
    }
    set_flag(ZERO, 1);
    return 0;
}

/* A block of at least that many words, or 0. */
ref heap_take(uint32_t words) {
    if (words < SMALLEST) words = SMALLEST;
    ref block = find_free(holds, words);
    if (block) {
        list_remove(block, 0);
        list_append(used_blocks, block);
        uint32_t spare = BLOCK(block)->words - words;
        if (spare >= WORTH_SPLITTING) {
            ref rest = block + HEAD + words;
            BLOCK(block)->words = words;
            BLOCK(rest)->words = spare - HEAD;
            BLOCK(rest)->link.list = 0;
            list_append(free_blocks, rest);
        }
    }
    R0 = words;
    AR0 = block ? block + HEAD : 0;
    set_flag(ZERO, !block);
    return AR0;
}

/* Gives a block back, joined to the free ones on either side of it. */
void heap_give(ref memory) {
    ref block = memory - HEAD;
    list_remove(block, 0);
    ref beside = find_free(ends_at, block);
    if (beside) {
        list_remove(beside, 0);
        BLOCK(beside)->words += HEAD + BLOCK(block)->words;
        block = beside;
    }
    beside = find_free(starts_at, block + HEAD + BLOCK(block)->words);
    if (beside) {
        list_remove(beside, 0);
        BLOCK(block)->words += HEAD + BLOCK(beside)->words;
    }
    list_append(free_blocks, block);
    AR0 = block;
}

/* All of it is one free block. */
static constexpr uint32_t ALL_OF_IT = 2048;
void heap_init(void) {
    AR0 = GLOBAL(ref, 0x0053FDF0u);
    AR1 = 0;
    AR2 = ALL_OF_IT;
    AR3 = free_blocks;
    AR4 = 1;
    list_of_all(AR3, AR0, AR1, AR2, 1);
    BLOCK(AR0)->words = R0 = ALL_OF_IT - HEAD;
    AR3 = used_blocks;
    AR4 = 0;
    list_of_all(AR3, AR0, AR1, AR2, 0);
}
PORT(00425b10) { heap_init(); }

/* Clears that many words. */
void words_clear(uint32_t address, int32_t count) {
    if (count <= 0) return;
    memset(&GLOBAL(uint32_t, address), 0, 4 * (size_t)count);
}
PORT(004a5610) { words_clear(c->argument[0], (int32_t)c->argument[1]); }

PORT(00425bd0) { heap_take(R0); }
PORT(00425da0) { heap_give(AR0); }

/* The tests above as the game's list walker calls them: carry set for a block that fits. */
PORT(00425b90) { R0 = BLOCK(AR0)->words + 1; set_flag(CARRY, holds(AR0, R1)); }
PORT(00425f80) { R0 = AR0 + BLOCK(AR0)->words + HEAD; set_flag(CARRY, ends_at(AR0, AR2)); }
PORT(00425fc0) { set_flag(CARRY, starts_at(AR0, AR2)); }
