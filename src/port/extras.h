/* What OpenMK4 adds to the game of 1998. Everything here has a switch of its own, and all of them are off until somebody turns
 * one on: then the game is the original's, routine by routine, and `tools/port check` compares it so.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_EXTRAS_H
#define OMK4_PORT_EXTRAS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct extras {
    uint32_t skull;                                /* The Skull comes after the ten arenas: it is in the game's files, but can't be reached */
    uint32_t arcade;                               /* what the arcade's board showed, and the PC version does not */
    uint32_t gold;                                 /* the graphics of the Dreamcast game, if its disc is there (gold.h) */
    uint32_t roster;                               /* and its fighters (roster.h), */
    uint32_t red_blood;                            /* of whom the cyborgs bleed oil, but not with this */
};
extern struct extras extras;

int32_t arenas_open(void);                         /* how many arenas there are to go through */
void skull_models(uint32_t arena);                 /* before the models of an arena are read */
void skull_floor(void);                            /* when an arena has been put up */

void arcade_prison(void);                          /* when the Prison has been put up */
void arcade_organs(void);                          /* when somebody bursts, right after the blood */

#ifdef __cplusplus
}
#endif
#endif
