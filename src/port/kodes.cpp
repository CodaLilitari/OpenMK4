/* The kodes two players can enter before a match: which bit each sets, what it is called on the screen, and the few that do
 * something by themselves.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { ONE_WEAPON_SOON = 0x004619F0u, WEAPON_SOON = 0x00461970u, WEAPON_DROPS = 0x00461A50u, NAME_IS_SHOWN = 0x00461BA0u };   /* processes */
#define shown_kode  GLOBAL(uint32_t, 0x005386C8u)      /* the name that is to be shown, from 1 on, or 0 */
#define kode_arena  GLOBAL(uint32_t, 0x00538758u)      /* the arena a kode has chosen, from 1 on (guess: or 0) */

/* ---- entering one --------------------------------------------------------------------------------------------------- */

static void kode_on(uint32_t kode) {
    R0 = kode;
    kodes = R1 = R0 | kodes;
}
PORT(0048e4a0) { kodes = R1 = R0 | kodes; }
PORT(00461270) { kode_on(KODE_ENDLESS_RUN); }
PORT(00461280) { kode_on(KODE_NO_MAXIMUM); }
PORT(00461290) { kode_arena = R1 = 5; kode_on(KODE_RED_RAIN); }
PORT(004612b0) { noob_is_known = 1; kode_on(KODE_NOOB_SAIBOT); }
PORT(004612d0) { kode_on(KODE_ARMED); R0 = KODE_WEAPONS_ONLY; kodes = R1 = R0 | kodes; }
PORT(004612f0) { kode_on(KODE_NO_RAIN); }
PORT(00461300) { kode_on(KODE_NO_POWER); }
PORT(00461310) { kode_on(KODE_NO_MAXIMUM); kode_on(KODE_NO_THROWS); }
PORT(00461330) { kode_on(KODE_NO_THROWS); }
PORT(00461340) { kode_on(KODE_FREE_WEAPON); }
PORT(00461350) { kode_on(KODE_ARMED); }
PORT(00461360) { kode_on(KODE_SILENT); }
PORT(00461370) { kode_on(KODE_EXPLOSIVE); }
PORT(00461380) { kode_on(KODE_RANDOM_WEAPONS); }
PORT(00461390) { kode_on(KODE_MANY_WEAPONS); }

/* And those that lead to an arena. */
static void arena_kode(uint32_t name, uint32_t arena) { shown_kode = R0 = name; kode_arena = R1 = arena; }
PORT(00461830) { kode_arena = R1; shown_kode = R0; }
PORT(004616f0) { arena_kode(17, 1); }
PORT(00461710) { arena_kode(18, 2); }
PORT(00461730) { arena_kode(19, 3); }
PORT(00461750) { arena_kode(20, 4); }
PORT(00461770) { arena_kode(21, 5); }
PORT(00461790) { arena_kode(22, 6); }
PORT(004617b0) { arena_kode(23, 7); }
PORT(004617d0) { arena_kode(24, 8); }
PORT(004617f0) { arena_kode(25, 9); }
PORT(00461810) { arena_kode(27, 10); }

/* ---- which name is shown ------------------------------------------------------------------------------------------------ */

static void name_is(uint32_t name) { shown_kode = R0 = name; }
PORT(00461850) { name_is(26); }
PORT(00461860) { name_is(16); }
PORT(00461870) { name_is(15); }
PORT(00461880) { name_is(14); }
PORT(00461890) { name_is(12); }
PORT(004618a0) { name_is(11); }
PORT(004618b0) { name_is(9); }
PORT(004618c0) { name_is(7); }
PORT(004618d0) { name_is(6); }
PORT(004618e0) { name_is(5); }
PORT(004618f0) { name_is(4); }
PORT(00461900) { name_is(3); }
PORT(00461910) { name_is(2); }
PORT(00461c80) { GLOBAL(uint8_t, 0x005416A0u) = 1; }
static void no_rain(void) {                        /* it only rains in the fifth arena */
    R0 = (uint32_t)the_arena;
    if (the_arena == 4) shown_kode = R0 = 10;
}
PORT(004616d0) { no_rain(); }

/* ---- weapons that fall from the sky ----------------------------------------------------------------------------------------- */

/* The weapon number R0 comes down at F6 and F7 and lies there. */
struct weapon_model { uint32_t kind; ref model; };
#define WEAPON_MODELS REF(0x00541180u)             /* pointers to them */
static void weapon_falls_down(void) {
    if (!step_now()) {
        if (R0 == 2) R0 = 6;                       /* there is no number 2 */
        AR0 = R0 + WEAPON_MODELS;
        AR0 = *VIEW(uint32_t, AR0);
        const struct weapon_model *it = VIEW(struct weapon_model, AR0);
        R0 = it->kind;
        AR1 = it->model;
        port_call(0x00492FF0u);                 /* a weapon with that model */
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            AR4 = AR6;
            OBJECT(AR4)->position.y = F0 = -5.0_f;
            process_call(weapon_comes_down, WEAPON_DROPS, 1);
            return;
        }
    }
    process_end();
}
PORT(00461a50) { weapon_falls_down(); }
PORT(00461970) {
    if (!step_now()) {
        R0 = 20;
        R0 = random_below(20) + 1;
        R0 = R0 + 120;
        process_sleep(R0, WEAPON_SOON, 1);
        return;
    }
    R0 = R4;
    weapon_falls_down();
}
PORT(004619f0) {
    if (!step_now()) {
        process_sleep(120, ONE_WEAPON_SOON, 1);
        return;
    }
    random_below(R0 = 15);
    weapon_falls_down();
}
static void one_weapon(void) {
    process_start(ONE_WEAPON_SOON, 48);
    struct process *it = EDIT(struct process, AR0);
    it->r6 = it->r7 = 0;                           /* in the middle of the arena */
    shown_kode = R0 = 1;
}
PORT(00461920) { one_weapon(); }
#define MANY_PLACES REF(0x004E8070u)               /* three words for each: number, x and z, up to a negative number */
static void many_weapons(void) {
    for (R5 = 0;;) {
        R0 = 3 * R5;
        AR1 = R0 + MANY_PLACES;
        const uint32_t *it = VIEW(uint32_t, AR1);
        R4 = it[0];
        if ((int32_t)R4 < 0) break;
        R6 = it[1];
        R7 = it[2];
        process_start(WEAPON_SOON, 48);
        R5++;
    }
    shown_kode = R0 = 8;
}
PORT(00461630) { many_weapons(); }

/* ---- before a match ------------------------------------------------------------------------------------------------------------ */

/* The names of the kodes that are on, and the weapons for two of them. Only the last name is shown. */
PORT(004613a0) {
    static const struct { uint32_t kode, name; } names[] = {
        {KODE_ENDLESS_RUN, 26}, {KODE_RED_RAIN, 14}, {KODE_NOOB_SAIBOT, 12}, {KODE_NO_RAIN, 10}, {KODE_CHANGELINGS, 9},
        {KODE_FREE_WEAPON, 1}, {KODE_ARMED, 3}, {KODE_WEAPONS_ONLY, 11}, {KODE_SILENT, 4}, {KODE_EXPLOSIVE, 5},
        {KODE_RANDOM_WEAPONS, 6}, {KODE_NO_POWER, 7}, {KODE_MANY_WEAPONS, 8}};
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
        R0 = kodes;
        if (!(kodes & names[i].kode)) continue;
        if (names[i].kode == KODE_NO_RAIN) no_rain();
        else if (names[i].kode == KODE_FREE_WEAPON) one_weapon();
        else if (names[i].kode == KODE_MANY_WEAPONS) many_weapons();
        else name_is(names[i].name);
    }
    R0 = kodes & (KODE_NO_MAXIMUM | KODE_NO_THROWS);
    if (R0 == (KODE_NO_MAXIMUM | KODE_NO_THROWS)) {
        name_is(16);
        return;
    }
    R0 = kodes;
    if (kodes & KODE_NO_THROWS) name_is(2);
    R0 = kodes;
    if (kodes & KODE_NO_MAXIMUM) name_is(15);
}
#define KODE_NAMES REF(0x00540918u)                /* the texts */
PORT(00461b60) {
    R4 = shown_kode;
    if (!R4) return;
    R4 = R4 - 1;
    process_start(NAME_IS_SHOWN, 38);
    EDIT(struct process, AR0)->r4 = R4;
}
PORT(00461ba0) {
    if (!step_now()) {
        AR0 = R4 + KODE_NAMES;
        AR1 = *VIEW(ref, AR0);
        R0 = 95;
        R1 = 4;
        F3 = 0.0_f;
        F4 = 200.0_f;
        text_make_centred();
        if (LEAVE) return;
        OBJECT(AR0)->position.z = F0 = 1.7_f;
        AR6 = AR0;
        process_sleep(180, NAME_IS_SHOWN, 1);
        return;
    }
    object_free_quietly(AR6);
    process_end();
}

