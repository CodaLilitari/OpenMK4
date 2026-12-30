/* What OpenMK4 adds to the game of 1998. Everything here has a switch of its own, and all of them are off until somebody turns
 * one on: then the game is the original's, routine by routine, and `tools/port check` compares it so.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_EXTRAS_H
#define OMK4_PORT_EXTRAS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct extras {
    uint32_t lost_arenas;                          /* The Skull, the cliff and hell come after the ten: they are in the game's files, but can't be reached */
    uint32_t arcade;                               /* what the arcade's board showed, and the PC version does not */
    uint32_t gold;                                 /* the graphics of the Dreamcast game, if its disc is there (gold.h) */
    uint32_t roster;                               /* and its fighters (roster.h), */
    uint32_t red_blood;                            /* of whom the cyborgs bleed oil, but not with this */
    uint32_t gold_arenas;                          /* the four arenas that only the Dreamcast game has */
    uint32_t prototype;                            /* arenas as in a prototype for the Dreamcast, if the player has it (gold_arenas.cpp) */
};
extern struct extras extras;

/* The arenas: the ten of 1998, and those behind them (lost.cpp). In the game's own lists all of these count as The Skull. */
enum { LAIR, WELL, ELDER_GODS, TOMB, WIND, SNAKE, SHAOLIN, FOREST, PRISON, ICE_PIT, THE_SKULL, THE_CLIFF, HELL, CHURCH, NETHEREALM, SOUL_CHAMBER, THE_LADDER, ARENA_NUMBERS };
static inline uint32_t arena_listed(uint32_t arena) {
#ifdef OMK4_APART
    return arena < ARENA_NUMBERS && arena > THE_SKULL ? (uint32_t)THE_SKULL : arena;
#else
    return arena;                                  /* inside of MK4.EXE there are no others */
#endif
}
static inline bool more_arenas(void) { return extras.lost_arenas || extras.gold_arenas; }
bool arena_is_open(int32_t arena);
int32_t arena_beside(int32_t arena, int32_t by);   /* if there are more: the next one that is open, or with -1 the one before */

void skull_models(uint32_t arena);                 /* before the models of an arena are read */
void skull_floor(void);                            /* when an arena has been put up */

void arcade_prison(void);                          /* when the Prison has been put up */
void arcade_organs(void);                          /* when somebody bursts, right after the blood */

#ifdef __cplusplus
}
#endif
#endif
