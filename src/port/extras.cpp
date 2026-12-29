/* What OpenMK4 adds to the game. The switches are in extras.h.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"

#include "effects.h"
#include "scenes.h"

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

/* ---- the arcade's effects -------------------------------------------------------------------------------------------- */

/* The PC version came from the arcade's code, and left some of it out. What that needs is still among its data, unless it says
 * otherwise here. OpenMKGold brought the same effects back to Gold, and has more about each: its docs/arcade-effects.md.
 *
 * A flash of the whole picture and blood in front of the camera are the drawing code's (drawing.cpp). The winner who is blown away
 * (rounds.cpp) and the light on an ice clone (specials.cpp) are a number each.
 *
 * Where these processes stand there is no code in MK4.EXE any more, only the rest of the last page. */
enum : uint32_t { STEAM = 0x004CFEC0, LANTERN = 0x004CFED0 };
enum { STEAM_ID = 128, LANTERN_ID = 131, PUFF = 68, FLOATS = 69 };

/* Two more bursts, of 5 and of 7 pieces. */
static void scatter(ref script) {
    struct pointers kept = POINTERS;
    uint32_t r4 = R4;
    AR4 = AR6;
    if (bursts(script)) {
        process_place_at(AR0, AR6);
        process_place_still(AR0);
    }
    R4 = r4;
    POINTERS = kept;
}
void arcade_organs(void) {
    if (!extras.arcade || !blood_is_on) return;
    scenes_get_ready();                            /* their addresses are only put in for a fatality, otherwise */
    scatter(REF(0x00540088u));
    scatter(REF(0x00540098u));
}

/* Steam comes up from the floor, twenty puffs and then none for four seconds, until somebody has won the round. */
static void steam_rises(void) {
    struct object *puff = OBJECT(AR6);
    puff->kind = PUFF;
    puff->velocity.y = -0.015_f;
    puff->position.x = random_around(1.3_f);
    puff->position.y = 0.35_f;
    puff->position.z = random_around(1.3_f);
    PART(puff->parts)->flags = (PART(puff->parts)->flags | 0x400) & ~0x80u;
    show_plain(112);
}
PORT(004cfec0) {
    switch (step_now()) {
    case 0: process_sleep(240, STEAM, 1); return;
    case 1: AR4 = 20; break;
    default:
        if (round_winner) {
            process_end();
            return;
        }
        if (!object_from_script(REF(0x004E0EA8u))) break;
        steam_rises();
        if ((int32_t)--AR4 < 0) {
            process_sleep(240, STEAM, 1);
            return;
        }
    }
    if (!LEAVE) process_sleep(15, STEAM, 2);
}

/* A lantern floats beside each of the two, and its light is his. R4 says whose. */
PORT(004cfed0) {
    struct process *self = SELF;
    if (!step_now()) {
        AR1 = REF(0x005039D8u);
        object_from_model_numbered();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        struct object *lantern = OBJECT(AR6);
        lantern->kind = FLOATS;
        lantern->flags |= 0x80;
        lantern->spin.y = 0.01_f;
        part_and_motion_with(2);                   /* the beam. It hangs down from there, wherever the camera is */
        bool second = R4 == 2;
        PART(AR0)->flags |= 0x1400;
        PART(AR0)->angles.z = second ? 5.533_f : 0.65_f;
        MOTION(AR1)->shade = 128;
        MOTION(AR1)->draw = PLAIN;
        list_prepend(drawn_fe0c, AR6);
        self->number[0] = second ? 1.2_f : -1.2_f;
        self->number[1] = -2.1_f;
        self->number[2] = -0.25_f;
        self->local[3] = second ? REF(0x005360DCu) : REF(0x005360D8u);             /* fighter_1, fighter_2 */
        if (second) light_2 = AR6;
        else light_1 = AR6;
    }
    ref who = *VIEW(ref, self->local[3]);
    if (who) {
        OBJECT(who)->light = AR6;
        OBJECT(AR6)->brightness = 0.5_f;
        goes_after(AR6, who, 0.1_f, 0.02_f);
    }
    process_sleep(1, LANTERN, 1);
}

void arcade_prison(void) {
    if (!extras.arcade) return;
    uint32_t r4 = R4;
    process_start(STEAM, STEAM_ID);
    for (R4 = 1; R4 <= 2; R4++) process_start(LANTERN, LANTERN_ID);
    R4 = r4;
}
