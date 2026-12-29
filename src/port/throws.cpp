/* Throws. Low punch from near is one, and low kick another; every character has his own of each.
 *
 * The thrower's process runs both fighters: it takes hold of the opponent, whose own process then waits, and the script
 * plays an animation for each of the two. While a hook is on, the game's timer for the end of the round stands still.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- before -------------------------------------------------------------------------------------------------- */

/* Who has his back to the edge of the arena changes places with the other one, or he would throw him out. */
static void change_places(void) {
    uint32_t r0 = R0;
    AR0 = SELF->opponent;
    struct object *me = OBJECT(AR6), *him = OBJECT(AR0);
    struct flat mine = {me->position.x, me->position.z}, his = {him->position.x, him->position.z};
    F2 = mine.x;
    F3 = mine.z;
    him->position.x = mine.x;
    him->position.z = mine.z;
    me->position.x = his.x;
    me->position.z = his.z;
    face_opponent();
    opponent_calls(0x004E1698u /* 00490C20 */);
    if (LEAVE) return;
    struct flat first = towards[0];
    towards[0] = towards[1];
    towards[1] = first;
    F1 = first.z;
    F2 = towards[0].x;
    F3 = towards[0].z;
    R0 = r0;
}
PORT(0042cd20) { change_places(); }
PORT(0042ccd0) {                                   /* only at the edge of the arena */
    uint32_t r0 = R0;
    test_at_edge();
    if (LEAVE) return;
    R0 = r0;
    if (FLAGS & CARRY) change_places();
}
static void change_if_he_is(void) {
    uint32_t r0 = R0;
    test_opponent_at_edge();
    R0 = r0;
    if (FLAGS & CARRY) change_places();
}
static void change_if_i_am(void) {
    uint32_t r0 = R0;
    test_at_edge();
    R0 = r0;
    if (FLAGS & CARRY) change_places();
}
PORT(0042cc80) { change_if_he_is(); }

static void hold_timer(void) { R0 = may_touch = 2; }
PORT(0042c3c0) { hold_timer(); }
void hook_timer(void) { OBJECT(AR6)->hook = AR0 = 0x0042C3C0u; }
PORT(0042c3a0) { hook_timer(); }
static void opponent_held(void) {
    doing(1281);
    R0 = 8;
    opponent_suffers();
}
PORT(0042c380) { opponent_held(); }
static void holds(void) {
    opponent_held();
    if (LEAVE) return;
    take_hold();
    if (!LEAVE) hook_timer();
}
PORT(0042b680) { holds(); }
static void throws_him(uint32_t script) {       /* most begin like this */
    change_if_he_is();
    if (LEAVE) return;
    holds();
    if (!LEAVE) do_script(script);
}
PORT(0042b700) { throws_him(0x004E13B8u); }
PORT(0042b770) { throws_him(0x004E0FE0u); }
PORT(0042bb50) { throws_him(0x004E10D0u); }
PORT(0042bbe0) { throws_him(0x004E1120u); }
PORT(0042bce0) { throws_him(0x004E1200u); }
PORT(0042bda0) { throws_him(0x004E1288u); }
PORT(0042bed0) { throws_him(0x004E1348u); }
PORT(0042bad0) {
    change_if_i_am();
    if (LEAVE) return;
    holds();
    if (!LEAVE) do_script(0x004E1070u);
}
static void holds_again(uint32_t script) { holds(); if (!LEAVE) do_script(script); }
PORT(0042b7e0) { holds_again(0x004E1020u); }
PORT(0042bd10) { holds_again(0x004E1240u); }
PORT(0042bdd0) { holds_again(0x004E12E0u); }

/* ---- which --------------------------------------------------------------------------------------------------------- */

/* The computer may have seen it coming. Then his is the throw, and the thrower's process waits. */
void throw_of_character(uint32_t list) {           /* each character's own */
    R0 = throws_like(SELF->character);
    AR0 = *VIEW(uint32_t, by_character(list, R0));
    port_go_on(AR0);
}
PORT(0048e4e0) { throw_of_character(c->argument[0]); }
static void kick_throw(void) { fighter_ready(); throw_of_character(0x004E0FA0u); }
PORT(0042b6e0) { kick_throw(); }
static void turned_round(uint32_t routine, uint32_t his) {
    if (step_now()) {
        next_move();
        return;
    }
    AR1 = his;
    opponent_does();
    if (!LEAVE) process_sleep(1, routine, 1);
}
PORT(0042c4e0) { turned_round(0x0042C4E0u, 0x0042B6E0u); }
PORT(0042c480) { turned_round(0x0042C480u, 0x0042C540u); }
PORT(0042b6b0) {
    drone_sees_through();
    if (FLAGS & CARRY) turned_round(0x0042C4E0u, 0x0042B6E0u);
    else kick_throw();
}

/* The low punch's. */
static int has_back_to_edge(uint32_t character) {  /* those who throw over their shoulder */
    static const uint8_t those[] = {SCORPION, SONYA, LIU_KANG, SUB_ZERO, SHINNOK, TANYA, REPTILE, JAX, CAGE};
    for (unsigned i = 0; i < sizeof those; i++)
        if (character == those[i]) return 1;
    return from_gold(character);
}
static void punch_throw(void) {
    R0 = may_touch = 64;
    doing(1280);
    R0 = 8;
    opponent_suffers();
    if (LEAVE) return;
    R0 = throws_like(SELF->character);
    if (has_back_to_edge(R0)) {
        change_if_i_am();
        if (LEAVE) return;
    }
    if (R0 == GORO) {
        uint32_t r2 = R2;
        R2 = 1625;
        play_numbered();
        R2 = r2;
    }
    take_hold();
    if (!LEAVE) do_script(0x004E1780u);
}
PORT(0042c590) { punch_throw(); }
PORT(0042c540) { fighter_ready(); punch_throw(); }
PORT(0042c560) {
    drone_sees_through();
    if (FLAGS & CARRY) turned_round(0x0042C480u, 0x0042C540u);
    else punch_throw();
}

/* ---- parts of the kick's ------------------------------------------------------------------------------------------------ */

/* He stands as in the first picture of an animation: by default his own way to stand. */
static void stands_as(ref animation) { AR1 = animation; R0 = 0; object_animate(AR6, animation, 0); }
static void stands_over(void) { stands_as(own_animations()); move_over(); }
PORT(0042b730) { stands_over(); }
PORT(0042b7a0) { stands_over(); }
PORT(0042b840) {
    if (step_now()) {
        move_over();
        return;
    }
    stands_as(own_animations());
    process_sleep(1, 0x0042B840u, 1);
}
PORT(0042cbc0) { stands_over(); }

static void away_from_edge(uint32_t script) {
    test_opponent_at_edge();
    if (FLAGS & CARRY) both_move_in();
    do_script(script);
}
PORT(0042b800) { away_from_edge(0x004E1048u); }
PORT(0042bc40) {
    change_if_he_is();
    if (LEAVE) return;
    holds();
    if (!LEAVE) away_from_edge(0x004E1198u);
}
PORT(0042bb00) {                             /* he jumps away from it */
    stands_as(SOMERSAULT);
    stack_push(MOVE_OVER);
    go_through(4);
}
static void poses(uint32_t frames, uint32_t routine) {
    if (step_now()) {
        move_over();
        return;
    }
    sway();
    process_sleep(frames, routine, 1);
}
PORT(0042bb80) { poses(80, 0x0042BB80u); }
PORT(0042bd30) {
    if (step_now()) {
        move_over();
        return;
    }
    fighter_stop(AR6);
    sway();
    process_sleep(40, 0x0042BD30u, 1);
}
PORT(0042bc10) { do_script(0x004E1158u); }
PORT(0042bc20) { do_script(0x004E1168u); }
PORT(0042bc30) { do_script(0x004E1178u); }
PORT(0042bdf0) { do_script(0x004E1300u); }
PORT(0042be00) { do_script(0x004E1310u); }
PORT(0042c170) { do_script(0x004E1460u); }

/* An animation, and then on in a routine: a list of the two. */
void play_then(uint32_t list) {
    AR3 = REF(list);
    AR1 = *VIEW(uint32_t, AR3++);
    OBJECT(AR6)->animation = AR1;
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = *VIEW(uint32_t, AR3);
    SELF->stack = ++AR0;
    play_from_first();
}
PORT(004287a0) { play_then(c->argument[0]); }
static void rolls_off(void) { play_then(0x004E11F8u); }
PORT(0042bc90) {
    stands_as(REF(0x004FDF40u));
    rolls_off();
    if (!LEAVE) move_over();
}
void go_back(uint32_t where) {                     /* how fast stands in the program's data */
    AR4 = REF(where);
    F0 = -*VIEW(fixed, AR4++);
    go_towards(F0);
}
PORT(00490b00) { go_back(c->argument[0]); }
PORT(0042be10) {
    if (step_now()) {
        move_over();
        return;
    }
    go_back(0x004E1340u);
    animation_waits(REF(0x004FEAA4u));
    process_call(play_from_first, 0x0042BE10u, 1);
}
PORT(0042bf00) {
    switch (step_now()) {
    case 0:
        process_call(play_from_here, 0x0042BF00u, 1);
        return;
    case 1:
        stand_as_first();
        if (LEAVE) return;
        face_opponent();
        AR4 = own_animations();
        R4 = 0;
        F6 = 0.05_f;
        process_call(blend_to, 0x0042BF00u, 2);
        return;
    default:
        next_move();
    }
}
static void blends_and_goes_on(uint32_t routine) {
    if (step_now()) {
        next_move();
        return;
    }
    AR4 = own_animations();
    R4 = 0;
    F6 = 0.05_f;
    process_call(blend_to, routine, 1);
}
PORT(0042c9f0) { blends_and_goes_on(0x0042C9F0u); }

/* One who lifts the opponent. */
PORT(0042c040) {
    R0 = may_touch = 16;
    doing(1281);
    R0 = 1;
    opponent_suffers();
    if (LEAVE) return;
    opponent_same_way();
    F0 = 0.8_f;
    F1 = 0.0_f;
    opponent_in_front();
    do_script(0x004E1398u);
}
PORT(0042c0b0) { R0 = may_touch = 96; do_script(0x004E13F8u); }
static void lift_script(void) { do_script(0x004E1410u); }
PORT(0042c0d0) {
    F0 = 0.7_f;
    F1 = 0.0_f;
    opponent_in_front();
    F0 = 0.18_f;
    take_health();
    if (LEAVE) return;
    lift_script();
    if (LEAVE) return;
    state_clear(1);
    state_set(4);
    R0 = 3;
    opponent_suffers();
    if (!LEAVE) do_script(0x004E1450u);
}

/* One who jumps at him, and off him again. */
PORT(0042c180) {
    change_if_he_is();
    if (LEAVE) return;
    go_towards(F0 = -0.1_f);
    put_velocity_aside();
    doing(1281);
    opponent_held();
    if (LEAVE) return;
    hook_timer();
    do_script(0x004E1478u);
}
PORT(0042c200) { take_hold(); if (!LEAVE) do_script(0x004E14A0u); }
PORT(0042c220) {
    F0 = 0.18_f;
    take_health();
    if (LEAVE) return;
    AR0 = SELF->opponent;
    struct vector v;
    memcpy(&v, &SELF->spare[3], sizeof v);
    OBJECT(AR6)->velocity = v;
    OBJECT(AR0)->velocity = vector{-v.x, -v.y, -v.z};
    F0 = -v.z;
    do_script(0x004E14C8u);
}
PORT(0042c300) {
    if (step_now()) {
        next_move();
        return;
    }
    GLOBAL(uint32_t, 0x00541800u) = 1;             /* he need not be turned round */
    R0 = 7;
    opponent_suffers();
    if (LEAVE) return;
    sway();
    process_sleep(60, 0x0042C300u, 1);
}

/* ---- parts of the punch's ----------------------------------------------------------------------------------------------- */

/* Another who hits him a few times, or longer if the right buttons are held each time: the computer always does. */
PORT(0042c750) { R2 = 1620; play_numbered(); do_script(0x004E1708u); }
static void hits_again(void) {
    SELF->spare[3] = R0;
    take_hold();
    if (!LEAVE) do_script(0x004E17D0u);
}
PORT(0042c780) { hits_again(); }
PORT(0042c770) { R0 = 5; hits_again(); }
static void hits_last(void) { take_hold(); if (!LEAVE) do_script(0x004E1828u); }
PORT(0042c7d0) { hits_last(); }
PORT(0042c7b0) { R0 = SELF->spare[3] - 1; if (R0) hits_again(); else hits_last(); }

PORT(0042c7f0) { R0 = SELF->spare[6] = 0; do_script(0x004E14D8u); }
static void may_go_on(void) {
    R0 = SELF->spare[6];
    if ((int32_t)R0 > 3) {
        set_flag(CARRY, 0);
        return;
    }
    R1 = SELF->spare[6] = R0 + 1;
    R3 = R0;
    if (!is_human(AR6)) {
        FLAGS |= CARRY;
        return;
    }
    FLAGS |= CARRY;
    AR0 = *VIEW(uint32_t, REF(0x004E1830u) + R3);
    port_call(AR0);
}
PORT(0042cab0) { may_go_on(); }
PORT(0042cb40) { allow_if_held(0x004E1570u); }
PORT(0042cb50) { allow_if_held(0x004E1590u); }
PORT(0042cb60) { allow_if_held(0x004E15B0u); }
PORT(0042cb70) { allow_if_held(0x004E15D0u); }
static void beats_on(void) { do_script(0x004E1500u); }
static void beats_no_more(void) { do_script(0x004E1550u); }
PORT(0042c8b0) { beats_on(); }
PORT(0042c9e0) { beats_no_more(); }
PORT(0042c820) {
    may_go_on();
    if (LEAVE) return;
    if (!(FLAGS & CARRY)) {
        beats_no_more();
        return;
    }
    AR0 = SELF->opponent;
    const struct vector place = OBJECT(AR0)->position;
    memcpy(&SELF->spare[3], &place, sizeof place);
    F0 = place.x;
    F1 = place.y;
    F2 = place.z;
    beats_on();
}
static void beat_script(void) { do_script(0x004E1540u); }
static void beats_and_stops(void) {
    beat_script();
    if (!LEAVE) set_flag(CARRY, 0);
}
PORT(0042c9b0) { beats_and_stops(); }
PORT(0042c8c0) {
    may_go_on();
    if (LEAVE) return;
    if (FLAGS & CARRY) do_script(0x004E1520u);
    else beats_and_stops();
}
PORT(0042c8f0) {
    may_go_on();
    if (LEAVE) return;
    if (!(FLAGS & CARRY)) {
        beats_no_more();
        return;
    }
    AR0 = SELF->opponent;
    struct vector place;
    memcpy(&place, &SELF->spare[3], sizeof place);
    F0 = place.x;
    F1 = place.y;
    F2 = place.z;
    OBJECT(AR0)->position = place;
    R0 = 55;
    OBJECT(AR6)->frame = 55;
    OBJECT(AR0)->frame = 55;
    beats_on();
}

/* Is the opponent further out, and less than R6 from the edge? Then it goes differently. */
static void test_edge_near(void) {
    fixed first = from_centre_1, second = from_centre_2;
    F0 = AR6 == fighter_1 ? first : second;
    F1 = AR6 == fighter_1 ? second : first;
    if (!(F0 > F1)) {
        test_opponent_at_edge();
        if (F6 > F2) {
            set_flag(CARRY, 1);
            return;
        }
    }
    set_flag(CARRY, 0);
}
PORT(0042d1b0) { test_edge_near(); }
static void near_edge(void) { do_script(0x004E16A0u); }
PORT(0042ce50) { near_edge(); }
static void by_room(uint32_t script) {
    F6 = 40.0_f;
    test_edge_near();
    if (FLAGS & CARRY) near_edge();
    else do_script(script);
}
PORT(0042cb80) { by_room(0x004E15F8u); }
PORT(0042cc00) { by_room(0x004E1628u); }
static void leg_script(void) { do_script(0x004E1650u); }
PORT(0042cc40) {
    opponent_calls(0x004E164Cu /* 004903A0 */);
    if (LEAVE) return;
    leg_script();
    if (!LEAVE) next_move();
}
PORT(0042ce60) { stand_as_first(); if (!LEAVE) next_move(); }

/* He is put on the line between the two, as far from where the throw began as he is now: R6 says on which side. */
void onto_line(fixed side) {
    F6 = side;
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    struct flat from = FLAT_APART(0x00538128u, 0x00538124u);
    F2 = from.x - F0;
    F3 = from.z - F1;
    F2 = F2 * F2;
    F3 = F3 * F3;
    F2 = F3 + F2;
    F5 = side * root_of(F2);
    F2 = F5 * along_line.x;
    F3 = F5 * along_line.z;
    OBJECT(AR6)->position.x = F0 = F2 + from.x;
    OBJECT(AR6)->position.z = F1 = F3 + from.z;
    face_opponent();
}
PORT(0042d080) { onto_line(F6); }
PORT(0042d060) { onto_line(1.0_f); }
static void onto_line_behind(void) { onto_line(-1.0_f); }
PORT(0042d070) { onto_line_behind(); }
PORT(0042ce80) {
    stand_as_first();
    if (LEAVE) return;
    onto_line_behind();
    next_move();
}

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

/* The two leap together, and meet the ground again. */
enum { BOTH_UP = 0x0009E2E0, BOTH_DOWN = 0x0009E460 };
static int both_there(void) {                 /* one of the two is at picture R5 */
    both_play(frame_play_fast);
    return (int32_t)R0 >= (int32_t)R5 || (int32_t)R1 >= (int32_t)R5;
}
PORT(0009e2e0) {
    uint32_t step = step_now();
    if (step < 2) {
        if (!step) R5 = 26;
        int there = both_there();
        if (!LEAVE) process_sleep(1, BOTH_UP, there ? 2 : 1);
        return;
    }
    R2 = 7395;
    play_numbered();
    leap(-0.05_f, -0.4_f, 0.02_f);
    AR5 = AR6;
    if (AR5 == fighter_1) AR6 = fighter_2;
    else if (AR5 == fighter_2) AR6 = fighter_1;
    leap(-0.05_f, -0.4_f, 0.02_f);
    AR6 = AR5;
    stack_push(BOTH_DOWN);
    wait_to_fall();
}
PORT(0009e460) {
    uint32_t step = step_now();
    if (step > 1) {
        do_script(golds(0x8C31C954));
        return;
    }
    if (!step) R5 = 46;
    int there = both_there();
    if (!LEAVE) process_sleep(1, BOTH_DOWN, there ? 2 : 1);
}
#endif
