/* What the matches of teams and the tournament share.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_TEAMS_H
#define OMK4_PORT_TEAMS_H
#include "game.h"
#include "roster.h"

struct entrant {                                   /* somebody who takes part */
    int8_t face;                                   /* 0: his portrait */
    int8_t number;                                 /* 1: which player he is; in a team, how often he has lost */
    uint8_t state;                                 /* 2: in the tournament 1 once he is there; in a team 1 once he is out */
    uint8_t is_human;                              /* 3 */
    int8_t skill;                                  /* 4: how well the computer plays for him */
    uint8_t unused[3];
    ref picture, name, player, level;              /* 8: objects on the board, or 0 */
};
static_assert(sizeof(struct entrant) == 24, "an entrant is six words");
#define entrants (&GLOBAL(struct entrant, 0x00541520u))
#define a_place  GLOBAL(fixed, 0x0053FD0Cu)        /* where the next picture goes */

/* The mesh of a portrait, and all fifteen characters by the places of their portraits. Gold's six and ours (roster.h) have places from MORE_FACES on. */
static constexpr int32_t ALL_FACES = 15, MORE_FACES = 32;
#ifdef OMK4_APART
static inline uint32_t gold_at(int32_t which) { return which >= MORE_FACES && which < MORE_FACES + (int32_t)MORE_FIGHTERS ? more_fighters[which - MORE_FACES] : 0; }
static inline bool face_turns(int8_t &face, int by) {                                   /* to the next one, if there are more than the fifteen */
    if (!roster_on) return false;
    const int32_t all = ALL_FACES + (int32_t)MORE_FIGHTERS, now = face < MORE_FACES ? face : face - MORE_FACES + ALL_FACES, next = (now + by + all) % all;
    face = (int8_t)(next < ALL_FACES ? next : next - ALL_FACES + MORE_FACES);
    return true;
}
#else
static inline uint32_t gold_at(int32_t) { return 0; }
static inline bool face_turns(int8_t &, int) { return false; }
#endif
static inline ref portrait(int32_t which) {
    if (const uint32_t fighter = gold_at(which)) return *VIEW(ref, by_character(0x00540988u, fighter));
    return GLOBAL(uint32_t, GLOBAL(uint32_t, 0x00508070u + 4 * (uint32_t)which) & 0xFFFFFF) >> 2 & 0x3FFFFF;
}
static inline uint32_t who_is_at(int32_t which) {
    if (const uint32_t fighter = gold_at(which)) return fighter;
    return (uint32_t)GLOBAL(int8_t, 0x004F1AC8u + (uint32_t)which);
}

enum { FIGHT_BEGINS = 0x004A6130u };
void match_between(const struct entrant *first, const struct entrant *second);     /* tournament.cpp */
#endif
