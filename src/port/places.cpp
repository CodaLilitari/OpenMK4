/* The four places for models that are read from the disc while a match goes on: weapons, and what a fatality needs.
 * Reading itself (0x004BC810) is still the original's.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "outside.h"
#include "roster.h"

enum { PLACES = 4, PLACE_KEPT = REF(0x0053FCF0u) };  /* a word for each: what is in it stays */

static void places_none_kept(void) {
    AR0 = PLACE_KEPT;
    for (int i = 0; i < PLACES; i++) *EDIT(uint32_t, AR0++) = R0 = 0;
}
PORT(0048c200) { places_none_kept(); }
void place_keep(void) {                            /* number R0 */
    if ((int32_t)R0 >= 0) *EDIT(uint32_t, PLACE_KEPT + R0) = 1;
}
PORT(0048c250) { place_keep(); }
static void place_is_kept(void) {
    R1 = *VIEW(uint32_t, PLACE_KEPT + R0);
    set_flag(ZERO, !R1);
}
PORT(0048c2e0) { place_is_kept(); }

/* R0 is a place for a model: the first that is not kept, or -1. */
void place_find(void) {
    for (R0 = 0; R0 < PLACES; R0++) {
        place_is_kept();
        if (FLAGS & ZERO) return;
    }
    R0 = 0xFFFFFFFFu;
}
PORT(0048c360) { place_find(); }

/* Gold keeps the two fighters' own models here, and PC nothing: those have memory of their own. */
void places_for_two(void) {
    ref ar0 = AR0;
    places_none_kept();
    AR0 = ar0;
}
PORT(0048c3f0) { places_for_two(); }

/* What the group of models with this number takes up is free again. */
void models_go(uint32_t group) { port_call_with(0x004BC9C0u, group); }

/* Some models are only noted down when they are asked for. Now they are read. */
void models_read_now(void) { port_call(0x004BC980u); }

/* The sound banks for a scene (guess): numbers of up to four, or -1. */
void banks_read(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    outside_banks(a, b, c, d);
}
/* What belongs to two characters, and to the arena. */
void characters_read(uint32_t first, uint32_t second) { banks_read(bank_of(first), bank_of(second), arena_listed((uint32_t)the_arena) + 18, 29); }

/* Both fighters are read again for a finishing move. The routine that does it only works while this byte is set. */
void fighters_read(void) {
    uint32_t r0 = R0, r1 = R1;
    body_loads = 1;
    R0 = character_1;
    R1 = 0;
    body_read();
    if (LEAVE) return;
    R1 = 1;
    R0 = character_2;
    body_read();
    if (LEAVE) return;
    body_loads = 0;
    R0 = r0;
    R1 = r1;
}

/* The model AR0 is read. */
void model_read(void) { port_call_with(0x004BC810u, 0); }
PORT(004bc6f0) { model_read(); }
PORT(004bc700) { model_read(); }
void model_read_and_tell(void) {
    if (AR4) *EDIT(uint32_t, AR4) = 1;
    model_read();
}
PORT(0048c180) { model_read_and_tell(); }
/* The textures of the model AR0 go into place R1. */
void model_read_into(void) {
    uint32_t r1 = R1;
    AR1 = (R1 * 5 << 20) + 0x04C00000u;
    model_read();
    if (!LEAVE) R1 = r1;
}
PORT(0048c1a0) { model_read_into(); }
/* What every fight needs. */
void models_for_fight(void) {
    AR0 = REF(0x0050908Cu);
    model_read();
    if (LEAVE) return;
    AR0 = REF(0x0050F290u);
    model_read();
}
PORT(004647f0) { models_for_fight(); }
PORT(00464820) {
    AR0 = REF(0x0050F2CCu);
    model_read();
}
