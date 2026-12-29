/* What is kept from one day to the next: the best players, what somebody has unlocked, and the settings. In 1998 it went into
 * Windows' registry when the program ended.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "roster.h"
#include "settings.h"

#define is_read     GLOBAL(uint32_t, 0x00541EE4u)  /* it has been fetched */
#define best_ones   GLOBAL(struct best_ones, 0x005384BCu)
#define earned      GLOBAL(struct earned, 0x004F1F28u)
/* Each of these has a place in the game and one with what is kept. */
#define WITH_ALL(do_it) \
    do_it(int8_t, 0x004F1238u, practice_buttons) do_it(uint32_t, 0x004F11CCu, practice_1) do_it(uint32_t, 0x004F11D0u, practice_2) \
    do_it(uint32_t, 0x00541778u, practice_arena) do_it(uint32_t, 0x0054177Cu, practice_level) do_it(uint32_t, 0x004F1234u, practice_opponent) \
    do_it(uint8_t, 0x005416A4u, goro) do_it(uint8_t, 0x005416ACu, reiko) do_it(uint8_t, 0x005416B0u, noob) \
    do_it(uint32_t, 0x005416B4u, unknown[0]) do_it(uint32_t, 0x005416B8u, unknown[1]) do_it(uint32_t, 0x005416BCu, unknown[2]) do_it(uint32_t, 0x005416C0u, unknown[3]) \
    do_it(uint32_t, 0x004F1814u, drone_odds[0]) do_it(uint32_t, 0x004F1818u, drone_odds[1]) do_it(uint32_t, 0x004F181Cu, drone_odds[2]) do_it(uint32_t, 0x004F1820u, drone_odds[3]) \
    do_it(uint32_t, 0x004F1AE4u, team_size[0]) do_it(uint32_t, 0x004F1AE8u, team_size[1]) do_it(uint32_t, 0x00528AC0u, codes)

void settings_note(void) {
    if (!what_is_kept.is_here || !is_read) return;
    what_is_kept.best = best_ones;
#define NOTE(type, address, name) what_is_kept.name = GLOBAL(type, address);
    WITH_ALL(NOTE)
    memcpy(&what_is_kept.films, &earned, sizeof what_is_kept.films);
}
PORT(004acc00) { settings_note(); }

/* The main menu asks for them. The first time it gets everything, and after that only what the window's menus set. */
void settings_take(void) {
    if (!what_is_kept.is_here || !is_read) {
        bool was_here = what_is_kept.is_here;
        what_is_kept.is_here = is_read = 1;
        if (!was_here) settings_note();
        best_ones = what_is_kept.best;
#define TAKE(type, address, name) GLOBAL(type, address) = what_is_kept.name;
        WITH_ALL(TAKE)
        memcpy(&earned, &what_is_kept.films, sizeof what_is_kept.films);
    }
    GLOBAL(uint8_t, 0x004F160Cu) = GLOBAL(uint8_t, 0x004F1610u) = what_is_kept.set.blood;
    GLOBAL(uint32_t, 0x004F1608u) = what_is_kept.set.rounds;
    GLOBAL(uint32_t, 0x004F1404u) = what_is_kept.set.versus;
    GLOBAL(uint32_t, 0x00538170u) = what_is_kept.set.level;
    GLOBAL(uint32_t, 0x004F161Cu) = what_is_kept.set.continues;
#ifdef OMK4_APART
    roster_take();
#endif
}
PORT(004aca80) { settings_take(); }
