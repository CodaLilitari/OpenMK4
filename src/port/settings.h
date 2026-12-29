/* What is kept from one day to the next (settings.cpp).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_SETTINGS_H
#define OMK4_PORT_SETTINGS_H

#include "game.h"

struct best_ones { uint32_t word[60]; };           /* three letters for each, and how many he has beaten (guess) */
struct earned { uint8_t film[21]; };               /* the films of the endings somebody has seen */
struct kept {                                      /* in the order the registry has them */
    uint32_t is_here;                              /* 00 */
    struct best_ones best;                         /* 04 */
    int8_t practice_buttons;                       /* F4 */
    uint32_t practice_1, practice_2, practice_arena, practice_level, practice_opponent;
    uint8_t goro, reiko, noob;                     /* 10C: what is unlocked */
    uint32_t unknown[4];                           /* 110 */
    uint32_t drone_odds[4];
    uint32_t team_size[2];
    uint32_t codes;
    struct earned films;                           /* 13C */
    uint8_t between[23];
    struct {                                       /* 168: from the window's menus */
        uint32_t easy_fatalities, level, continues, display, lamps, versus, rounds;
        uint8_t blood;
    } set;
};
static_assert(offsetof(struct kept, goro) == 0x10C && offsetof(struct kept, films) == 0x13C && offsetof(struct kept, set) == 0x168);
#define what_is_kept GLOBAL(struct kept, 0x00541898u)

void settings_take(void);
void settings_note(void);
#endif
