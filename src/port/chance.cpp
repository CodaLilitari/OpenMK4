/* Chance. All of the game's random numbers come from two words, so a match that starts from the same two goes the same
 * way, as long as nobody draws one number more or less.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

#define random_state  GLOBAL(uint32_t, 0x004D3100u)
#define random_growth GLOBAL(uint32_t, 0x004D3104u)

static uint32_t draw(void) {
    random_state += random_growth;
    random_growth += random_state - (random_state >> 31);
    return R0 = random_state;
}
uint32_t random_word(void) { return draw(); }

/* A whole number from 0 up, smaller than n. */
uint32_t random_below(uint32_t n) {
    GLOBAL(uint32_t, 0x005360D0u) = n;
    return R0 = n * (random_word() & 0xFFFF) >> 16;
}

/* True that many times out of a thousand: carry, and R0 is 0 if not. */
int random_chance(uint32_t in_a_thousand) {
    GLOBAL(uint32_t, 0x005360CCu) = in_a_thousand;
    R0 = 1000 * (random_word() & 0xFFFF) >> 16;
    int yes = (int32_t)R0 < (int32_t)in_a_thousand;
    if (!yes) R0 = 0;
    set_flag(CARRY, yes);
    return yes;
}

/* From 0 up to the limit. */
fixed random_float(fixed limit) {
    GLOBAL(fixed, 0x005360CCu) = limit;
    return F0 = limit * (number_in(draw() & 0xFFFF));
}

/* From -limit up to limit. */
fixed random_around(fixed limit) {
    GLOBAL(fixed, 0x005360B0u) = limit;
    fixed twice = limit + limit;
    return F0 = random_float(0.0_f > twice ? -twice : twice) - limit;
}

PORT(004ab590) { random_word(); }
PORT(004ab5c0) { random_below(R0); }
PORT(004ab600) { R0 = random_below(R0) + 1; }
PORT(004ab620) { random_chance(R0); }
PORT(004ab690) { random_float(F0); }
PORT(004ab6e0) { random_around(F0); }
