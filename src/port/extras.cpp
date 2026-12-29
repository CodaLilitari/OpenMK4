/* What OpenMK4 adds to the game. The switches are in extras.h.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"

#include "game.h"

struct extras extras;

/* ---- The Skull ----------------------------------------------------------------------------------------------------- */

/* All of it is there but a floor. The game reads two models for an arena, and The Skull names its own twice. So the second one can
 * be the Well's, whose ground becomes the floor. */
enum { THE_SKULL = 10, ITS_MODELS = 0x004E0948 + 64 * THE_SKULL, WELLS_MODEL = 0x00501210, WELLS_FLOOR = 0x0050244C };
int32_t arenas_open(void) { return extras.skull ? THE_SKULL + 1 : THE_SKULL; }
void skull_models(uint32_t arena) {
    if (arena == THE_SKULL && extras.skull) GLOBAL(ref, ITS_MODELS + 4) = REF(WELLS_MODEL);
}
void skull_floor(void) {
    if (the_arena != THE_SKULL || !extras.skull) return;
    struct pointers kept = POINTERS;
    ref floor = part_from_mesh(REF(WELLS_FLOOR));
    if (floor) list_prepend(OBJECT(AR6)->parts, floor);
    POINTERS = kept;
}
