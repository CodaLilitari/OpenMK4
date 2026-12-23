/* A match: who fights, where, which round it is, and what is put back for the next one.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

#define alternate_1 GLOBAL(uint32_t, 0x005380F8u)      /* the other fighter of a pair, who takes turns with the first */
#define alternate_2 GLOBAL(uint32_t, 0x005381D0u)
#define in_pairs    GLOBAL(uint32_t, 0x0053FF84u)

/* What was chosen for the match, so that a round can begin with it again. */
#define chosen_1    GLOBAL(uint32_t, 0x00538710u)
#define chosen_2    GLOBAL(uint32_t, 0x00535E20u)
#define chosen_other_1 GLOBAL(uint32_t, 0x00535E5Cu)
#define chosen_other_2 GLOBAL(uint32_t, 0x0053814Cu)
struct looks { uint32_t of[2]; };
#define the_looks    GLOBAL(struct looks, 0x0053FE44u)
#define chosen_looks GLOBAL(struct looks, 0x0053FE4Cu)

/* ---- the arena --------------------------------------------------------------------------------------------- */

enum { ARENAS = 10 };
PORT(00422070) {
    int32_t next = the_arena + 1;
    the_arena = next >= ARENAS ? 0 : next;
    R0 = (uint32_t)the_arena;
}

/* Its music. */
PORT(00422090) {
    R0 = (uint32_t)the_arena;
    AR0 = R0 + REF(0x004DDD18u);
    R2 = *VIEW(uint32_t, AR0);
    R0 = game_phase;
    if (game_phase != 2) R1 = round_number - 1 > 1 ? 1 : (uint32_t)(round_number - 1);
    play_sound((int16_t)R2);
}

/* ---- both fighters ------------------------------------------------------------------------------------------- */

/* Is anybody playing, or are both? Carry. */
PORT(00427e90) {
    R0 = first_human ? first_human : second_human;
    set_flag(CARRY, R0 != 0);
}
PORT(004282b0) {
    R0 = first_human ? second_human : first_human;
    set_flag(CARRY, R0 != 0);
}

/* The direction from the first to the second: (R4, R5), and R6 is the distance. */
PORT(004232d0) {
    AR0 = fighter_1;
    AR1 = fighter_2;
    const struct vector *a = &OBJECT(AR0)->position, *b = &OBJECT(AR1)->position;
    F3 = a->x;
    F4 = b->x - a->x;
    F5 = b->z - a->z;
    F2 = F5 * F5 + F4 * F4;
    F6 = root_of(F2);
    F1 = F6;
    F4 = divide_of(F4, F6);
    F5 = divide_of(F5, F6);
}

/* Their run meters fill again, some time after they ran. */
static void meter_fill(ref meter, ref delay) {
    AR0 = meter;
    AR1 = delay;
    int32_t left = *VIEW(int32_t, delay) - 1;
    *EDIT(int32_t, delay) = left < 0 ? 0 : left;
    R0 = left < 0 ? 0 : (uint32_t)left;
    if (left > 0) return;
    fixed now = *VIEW(fixed, meter) + 0.05_f;
    *EDIT(fixed, meter) = F0 = now > 1.0_f ? 1.0_f : now;
}
PORT(00422800) { meter_fill(AR0, AR1); }
PORT(004227a0) {
    meter_fill(REF(0x005382A8u), REF(0x00538708u));
    R1 = 64;
    meter_fill(REF(0x0053C2C8u), REF(0x0053C2CCu));
}

/* ---- between rounds and matches --------------------------------------------------------------------------------- */

#define MEAT 0x0053FD68u                            /* for each player: he has the body of Meat (OpenMKGold's docs/meat.md) */
static void nobody_is_meat(void) { R0 = GLOBAL(uint32_t, MEAT) = GLOBAL(uint32_t, MEAT + 4u) = 0; }
PORT(00421c10) { nobody_is_meat(); }
/* The words about how the character R0 looks, eight for each. One who has none looks like the next, the last like the first. */
static void looks_of(void) {
    AR0 = REF(0x004EE2D0u);
    int32_t at = 8 * (int32_t)R0;
    for (;;) {
        int32_t first = *VIEW(int32_t, AR0 + (ref)at);
        if (first > 0) break;
        at = first ? 0 : at + 8;                   /* below zero is behind the last */
    }
    AR0 += (ref)at;
}
PORT(0048bc30) { looks_of(); }
static void change_look(uint32_t first, uint32_t second, int may_be_meat) {
    ref ar0 = AR0, ar1 = AR1;
    R0 = AR6 == fighter_1 ? character_1 : character_2;
    looks_of();
    AR1 = VIEW(ref, AR0)[first];
    own_costume();
    if (!(FLAGS & ZERO)) AR1 = VIEW(ref, AR0)[second];
    if (may_be_meat) {
        is_meat();
        if (!(FLAGS & ZERO)) AR1 = REF(0x0050F434u);
    }
    object_change_meshes();
    AR1 = ar1;
    AR0 = ar0;
}
void turns_to_ice(void) {
    OBJECT(AR6)->flags |= HELD;
    change_look(5, 6, 0);
}
PORT(0048ce50) { turns_to_ice(); }
void own_colours(void) {
    OBJECT(AR6)->flags &= ~(uint32_t)HELD;
    change_look(3, 4, 1);
}
PORT(0048cf40) { own_colours(); }
static void which_player(void) { R0 = (OBJECT(AR6)->state & 0x3000) >> 12; }
PORT(0048bb30) { which_player(); }
void is_meat(void) {
    ref ar0 = AR0;
    which_player();
    R0 = *VIEW(uint32_t, R0 + REF(MEAT));
    set_flag(ZERO, !R0);
    AR0 = ar0;
}
PORT(0048bb50) { is_meat(); }
void is_fighter(void) { set_flag(ZERO, fighter_1 == R0 || fighter_2 == R0); }
PORT(004ac130) { is_fighter(); }
void until_he_fights(void) {
    if (AR6 == fighter_1 || AR6 == fighter_2) process_return();
    else process_sleep(10, 0x0048D060u, 1);
}
PORT(0048d060) { until_he_fights(); }

static void callbacks_reset(void) { R0 = GLOBAL(uint32_t, 0x00533D2Cu) = GLOBAL(uint32_t, 0x00536014u) = 0; }
PORT(00420090) { callbacks_reset(); }

/* Before the first match. */
PORT(00422290) {
    R0 = GLOBAL(uint32_t, 0x0053FD40u) = 0;
    AR2 = 0x004200B0u;
    R2 = 0x1000;
    process_create(AR2);
    the_arena = 0;
    fighter_1 = fighter_2 = 0;
    static const uint32_t none[] = {0x00528AC4u, 0x00538658u, 0x00535E14u, 0x00535E74u, 0x00533DE8u, 0x00538200u, 0x00533E00u,
                                    0x005360A8u, 0x00538360u, 0x00538680u, 0x00538660u, 0x00535E24u, 0x005382D8u};
    for (unsigned i = 0; i < sizeof none / 4; i++) GLOBAL(uint32_t, none[i]) = 0;
    REGISTER(0x00528A34u) = 8;
    REGISTER(0x00538368u) = 12;
    callbacks_reset();
    GLOBAL(uint32_t, 0x0053FDCCu) = GLOBAL(uint32_t, 0x00538258u) = GLOBAL(uint32_t, 0x0053825Cu) = 0;
    middle = flat{0.0_f, 0.0_f};
}

/* At the start of a match. */
PORT(00422370) {
    GLOBAL(uint32_t, 0x0054180Cu) = GLOBAL(uint32_t, 0x00541810u) = 0;
    chosen_1 = character_1;
    chosen_2 = character_2;
    chosen_other_1 = alternate_1;
    chosen_other_2 = alternate_2;
    chosen_looks = the_looks;
    R0 = 1;
    round_number = 1;
}

/* In pairs the two take turns: the first of each in odd rounds. */
static void change_places(void) {
    R0 = (uint32_t)round_number;
    int first = round_number & 1;
    character_1 = first ? chosen_1 : chosen_other_1;
    character_2 = first ? chosen_2 : chosen_other_2;
    alternate_1 = first ? chosen_other_1 : chosen_1;
    alternate_2 = R0 = first ? chosen_other_2 : chosen_2;
    the_looks = chosen_looks;
}

int plays_in_pairs(void) {
    R0 = game_phase;
    if (game_phase != 2) R0 = in_pairs;
    int pairs = game_phase != 2 && in_pairs;
    set_flag(CARRY, pairs);
    return pairs;
}
PORT(00423860) { plays_in_pairs(); }

/* A new game starts without kodes, unless they were kept on purpose. */
static void kodes_reset(void) {
    R0 = 0;
    if (!GLOBAL(int8_t, 0x0053FFC0u)) kodes = 0;
    GLOBAL(uint8_t, 0x0053FFC0u) = 0;
    GLOBAL(uint32_t, 0x00538758u) = GLOBAL(uint32_t, 0x005386C8u) = 0;
}
PORT(004238a0) { kodes_reset(); }

/* Health and run meter, never above full. Who wins an endurance match goes into the next with what he has left. */
static void refill(fixed *health, fixed *meter) {
    if (*health > 1.0_f) *health = 1.0_f;
    F0 = *meter;
    if (*meter > 1.0_f) F0 = 1.0_f;
    *meter = F0;
}
PORT(00422690) { refill(&health_1, &run_meter_1); }
PORT(004226d0) { refill(&health_2, &run_meter_2); }

#define endurance       GLOBAL(uint32_t, 0x00541694u)
#define endurance_start GLOBAL(uint32_t, 0x0054136Cu)
static void refill_both(void) {
    int goes_on = endurance == 1 && !endurance_start;
    if (!goes_on) {
        endurance_start = 0;
        F0 = 1.0_f;
        health_1 = run_meter_1 = health_2 = run_meter_2 = 1.0_f;
        return;
    }
    if (first_human) {
        refill(&health_1, &run_meter_1);
    } else {
        F0 = 1.0_f;
        health_1 = run_meter_1 = 1.0_f;
    }
    if (second_human) refill(&health_2, &run_meter_2);
    else F0 = health_2 = run_meter_2 = 1.0_f;
}
PORT(00422710) { refill_both(); }

/* At the start of a round. */
PORT(004223d0) {
    if (plays_in_pairs()) change_places();
    R0 = game_phase;
    if (game_phase == 2) kodes_reset();
    GLOBAL(fixed, 0x005383F4u) = GLOBAL(fixed, 0x00538364u) = 1.0_f;
    if (round_number == 1) GLOBAL(uint32_t, 0x00538660u) = GLOBAL(uint32_t, 0x00535E24u) = 0;
    static const uint32_t none[] = {
        0x0053FD70u, 0x0053FD74u, 0x00538678u, 0x00538708u, 0x0053C2CCu, 0x0053FD48u, 0x00535E14u, 0x005383ACu, 0x00535E74u,
        0x00535F14u, 0x0052B6A4u, 0x00535F18u, 0x005386B0u, 0x0053FD04u, 0x005383B0u, 0x00535E84u, 0x00538490u, 0x00528A7Cu,
        0x0053FDB4u, 0x0053FDB8u, 0x00536058u, 0x0053FE6Cu};
    for (unsigned i = 0; i < sizeof none / 4; i++) GLOBAL(uint32_t, none[i]) = 0;
    GLOBAL(uint8_t, 0x0054178Cu) = 0;
    memset(&GLOBAL(uint32_t, 0x0053FE68u), 0, 0xA0);      /* when things happened to each fighter last (frames_since) */
    refill_both();
    R0 = GLOBAL(uint32_t, 0x00536058u) = frames_passed;
}

/* Which costume the fighter AR6 has on: R0, and zero is set for the first. */
void own_costume(void) {
    R0 = AR6 == fighter_1 ? GLOBAL(uint32_t, 0x00538490u) : GLOBAL(uint32_t, 0x00528A7Cu);
    set_flag(ZERO, !R0);
}
PORT(004ac0e0) { own_costume(); }
