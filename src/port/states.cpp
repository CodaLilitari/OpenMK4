/* What a fighter does by a plain button: the states the game has numbers for. Those of the air are in air.cpp.
 *
 * Most are a script (moves.cpp). The number put into "doing" tells the others what he is at: 1xxx after a blow, 2xxx for
 * a stance, 4xxx while he takes one, and the rest for blows themselves.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

static void script_as(uint32_t what, uint32_t script) {
    doing(what);
    do_script(script);
}
static void script(uint32_t address) { do_script(address); }

/* ---- blows from standing ------------------------------------------------------------------------------------------ */

PORT(0046a640) { script_as(1026, 0x004E8BE8u); }
PORT(0046a670) { script_as(1027, 0x004E8C38u); }
PORT(0046a6a0) { script_as(0x1015, 0x004E8C08u); }
PORT(0046a6d0) { script_as(256, 0x004E8C88u); }
PORT(0046a7f0) { script(0x004E9980u); }
PORT(0046b5f0) { script_as(260, 0x004E9008u); }
PORT(0046b760) { script_as(262, 0x004E9140u); }
PORT(0046f240) { script_as(269, 0x004E97E8u); }
PORT(0046c2e0) { script(0x004E9998u); }
PORT(0046c2f0) { script(0x004E99B0u); }
PORT(0046c300) { script(0x004E9A10u); }
PORT(0046c860) { script(0x004E9258u); }
PORT(0046dd50) { script(0x004E9318u); }
PORT(0046dd60) { script(0x004E9348u); }
PORT(0046dd70) { script(0x004E9398u); }
PORT(0046e280) { script(0x004E94C8u); }
PORT(0046e700) { script(0x004E9618u); }
PORT(00471330) { script(0x004E9A28u); }
PORT(004698f0) { script(0x004E8B98u); }

/* A blow back and forth: a list with the frames to show, and a routine that sees whether it lands. The list ends with a
 * negative number and the routine to go on with. R6 is 1 once it has landed. */
#define SHOW_LIST 0x00470D00u
static void see_if_lands(void) {
    uint32_t ar1 = AR1, r6 = R6, r4 = R4;
    R0 = R4;
    port_call(AR1);
    if (LEAVE) return;
    R4 = r4;
    R6 = r6;
    AR1 = ar1;
    if (FLAGS & CARRY) F6 = 1.0_f;
}
PORT(00470e10) { see_if_lands(); }

static void show_list(uint32_t routine, int ducked_counts) {
    if (step_now()) {
        AR0 = --SELF->stack;
        AR1 = *VIEW(uint32_t, AR0);
    } else if (routine != SHOW_LIST) {
        F6 = 0.0_f;
        R4 = *VIEW(uint32_t, AR4++);
        AR1 = *VIEW(uint32_t, AR4++);
        R0 = R4;
    }
    R5 = *VIEW(uint32_t, AR4++);
    if ((int32_t)R5 < 0) {
        port_go_on(*VIEW(uint32_t, AR4));
        return;
    }
    frame_go(R5);
    if (LEAVE) return;
    int looks = F6 == 0.0_f;
    if (!ducked_counts) {                          /* it goes over an opponent who ducks */
        AR0 = SELF->opponent_process;
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 == 0x2001) looks = 0;
    }
    if (looks) {
        see_if_lands();
        if (LEAVE) return;
    }
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = AR1;
    SELF->stack = ++AR0;
    process_sleep(1, routine, 1);
}
PORT(00470d00) { show_list(SHOW_LIST, 0); }
PORT(00470b80) { show_list(0x00470B80u, 1); }
void show_frames(uint32_t list) { AR4 = REF(list); show_list(0x00470B80u, 1); }
static void blow_list(uint32_t list) {
    AR4 = REF(list);
    F6 = 0.0_f;
    R4 = *VIEW(uint32_t, AR4++);
    AR1 = *VIEW(uint32_t, AR4++);
    R0 = R4;
    show_list(SHOW_LIST, 0);
}
PORT(00470cb0) { blow_list(c->argument[0]); }
PORT(0046a700) { blow_list(0x004E8CE8u); }
PORT(0046a7b0) { blow_list(0x004E8D18u); }
PORT(0046a7e0) { blow_list(0x004E9960u); }
PORT(0046a710) { doing_1006(); do_script(0x004E8D08u); }
PORT(0046a7c0) { doing_1006(); do_script(0x004E8C58u); }

/* The arm goes back the way it came, and the move is over. */
static void back_and_over(uint32_t routine) {
    if (step_now()) move_over();
    else process_call(play_back_from_here, routine, 1);
}
PORT(0046a730) { back_and_over(0x0046A730u); }
PORT(0046a8a0) { back_and_over(0x0046A8A0u); }
PORT(0046a920) { back_and_over(0x0046A920u); }

/* A knee, or a throw if he is near and the opponent is free. */
#define THROW 0x0042B6B0u
static void knee_script(void) { do_script(0x004E8D78u); }
PORT(0046a800) {
    R0 = kodes;
    if (!(R0 & 1)) {
        opponent_in_air();
        if (FLAGS & CARRY) goto knee;
        test_opponent_open();
        if (FLAGS & CARRY) goto knee;
        opponent_holds_back();
        if (LEAVE) return;
        if (FLAGS & CARRY) goto knee;
        F0 = apart;
        if (0.7_f > F0) {
            port_go_on(THROW);
            return;
        }
    }
knee:
    doing(258);
    knee_script();
    if (!LEAVE) port_go_on(THROW);
}

/* ---- throws --------------------------------------------------------------------------------------------------------------- */

PORT(0046a9a0) { R0 = SELF->spare[3] = 0; }
PORT(0046a9c0) { R0 = SELF->spare[3] = 1; }

/* The opponent is taken hold of, the camera waits for the end, and the script has the rest. */
static void throw_begins(uint32_t frames, uint32_t script) {
    R0 = 8;
    opponent_suffers();
    if (LEAVE) return;
    take_hold();
    if (LEAVE) return;
    R0 = may_touch = frames;
    do_script(script);
}
PORT(0046a9e0) { doing(1282); throw_begins(60, 0x004E8DC0u); }
PORT(0046aad0) { doing(1282); throw_begins(64, 0x004E8E10u); }
static void throw_facing(uint32_t frames, uint32_t script) {
    doing(1282);
    face_opponent();
    R0 = may_touch = frames;
    R0 = 8;
    opponent_suffers();
    if (LEAVE) return;
    take_hold();
    if (!LEAVE) do_script(script);
}
PORT(0046abf0) { throw_facing(30, 0x004E8E60u); }
PORT(0046aeb0) { throw_facing(40, 0x004E8EB8u); }

static void hurt(uint32_t reaction, fixed damage) {
    R0 = reaction;
    opponent_begins();
    if (LEAVE) return;
    F0 = damage;
    take_health();
}
PORT(0046aa90) { hurt(166, 0.13_f); if (!LEAVE) do_script(0x004E8E00u); }
PORT(0046ab30) { hurt(89, 0.13_f); if (!LEAVE) do_script(0x004E8E38u); }
PORT(0046aa40) {
    AR0 = SELF->opponent;
    F0 = OBJECT(AR0)->fall = OBJECT(AR6)->fall = 0.015_f;
    do_script(0x004E8DE0u);
}
PORT(0046ac60) {
    AR0 = SELF->opponent;
    OBJECT(AR6)->fall = OBJECT(AR0)->fall = 0.08_f;
    F0 = OBJECT(AR6)->velocity.y = OBJECT(AR0)->velocity.y = -0.1_f;
    do_script(0x004E8E88u);
}
PORT(0046ace0) { script(0x004E8E98u); }

#define THROWN 0x0046AD10u
void jump_back_after(void) {
    switch (step_now()) {
    case 0:
        R0 = (uint32_t)(keep_side = 20);
        R0 = 105;
        opponent_begins();
        if (LEAVE) return;
        R0 = SELF->doing = 0;
        leap(0.035_f, -0.19_f, 0.01_f);
        process_call(play_from_here, THROWN, 1);
        return;
    case 1:
        R0 = may_touch = 0;
        AR1 = SOMERSAULT;
        R0 = 0;
        object_animate(AR6, AR1, 0);
        show_last_of(SOMERSAULT);
        if (LEAVE) return;
        F7 = OBJECT(AR6)->spin.x = 0.3_f;
        process_call(somersault, THROWN, 2);
        return;
    default:
        move_over();
    }
}
PORT(0046ad10) { jump_back_after(); }
PORT(0046acf0) { F0 = 0.19_f; take_health(); if (!LEAVE) jump_back_after(); }
PORT(0046af20) {
    if (!step_now()) {
        hurt(85, 0.15_f);
        if (!LEAVE) process_call(play_from_here, 0x0046AF20u, 1);
        return;
    }
    F0 = 0.008_f;
    F1 = -0.02_f;
    hop_back();
}

/* ---- stances, as steps of others: these return -------------------------------------------------------------------------- */

/* He turns round. */
#define TURNING 0x0046AFF0u
PORT(0046aff0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        state_clear(1);
        turn_over();
        doing(0x2003);
        AR4 = TURN;
        R1 = 0;
        F0 = 0.5_f;
        object_blend();
        break;
    case 1:
        AR4 = OBJECT(AR6)->animation = TURN;
        R0 = 1;
        frame_go(1);
        break;
    case 2:
        R0 = 2;
        frame_go(2);
        break;
    case 3:
        R0 = OBJECT(AR6)->flags ^= MIRRORED;
        R0 = 1;
        frame_go(1);
        break;
    case 4:
        AR4 = own_animations();
        R1 = 0;
        F0 = 0.6_f;
        object_blend();
        break;
    default:
        process_return();
        return;
    }
    if (!LEAVE) process_sleep(1, TURNING, step + 1);
}
PORT(0046b200) { doing(0x2004); state_clear(1); AR1 = REF(0x004FE990u); play_new_back(); }

static void block_animation(void) {                /* Goro has his own */
    AR1 = REF(0x004FF950u);
    R0 = moves_like(SELF->character);
    if (R0 != GORO) animation_for(0x005409F0u);
}
PORT(0046b350) { block_animation(); }
PORT(0046b240) {
    if (step_now()) {
        show_block();
        process_return();
        return;
    }
    doing(0x2005);
    state_clear(1);
    block_animation();
    AR4 = AR1;
    R5 = *VIEW(uint32_t, AR4 + 1) - 1;
    F6 = F7 = 0.2_f;
    AR5 = 0;
    process_call(blend_into, 0x0046B240u, 1);
}
PORT(0046b3a0) {
    if (step_now()) {
        process_return();
        return;
    }
    doing(0x2002);
    state_clear(1);
    OBJECT(AR6)->animation = animation_for(0x005409F8u);
    process_call(play_from_first, 0x0046B3A0u, 1);
}
void go_down(void) {
    if (step_now()) {
        doing(0x2001);
        animation_for(0x00540A10u);
        animation_run();
        process_return();
        return;
    }
    animation_of_three(0x00540A00u);
    OBJECT(AR6)->animation = AR1;
    process_call(play_from_first, 0x0046B660u, 1);
}
PORT(0046b660) { go_down(); }
PORT(0046b630) { doing(0x2010); state_clear(1); go_down(); }

/* ---- when a round begins or ends ------------------------------------------------------------------------------------------------ */

/* He stands in his own way until the fight begins. */
#define UNTIL_FIGHT 0x0046B4D0u
static void until_fight(void) {
    switch (step_now()) {
    case 0:
        AR4 = own_animations();
        F6 = 0.1_f;
        R4 = 0;
        process_call(blend_to, UNTIL_FIGHT, 1);
        return;
    case 1:
        sway();
        break;
    default:
        R0 = game_phase;
        if (game_phase != 2) {
            R0 = fights_go_on;
            if (!R0) {
                break;
            }
        }
        next_move();
        return;
    }
    process_sleep(1, UNTIL_FIGHT, 2);
}
PORT(0046b4d0) { until_fight(); }
PORT(0046b480) {
    fighter_ready();
    R0 = SELF->character;
    if (R0 == NOOB_SAIBOT) R0 = REIKO;
    if (R0 == GORO) until_fight();
    else do_script(0x004E8EE0u);
}

/* The loser stands dizzy, until he falls or is finished. */
static void falls_down(void) {
    fighter_stop(AR6);
    F0 = apart;
    if (F0 > 3.0_f) {
        AR0 = AR6;
        object_stop(AR0);
        do_script(0x004E8BC8u);
        return;
    }
    do_script(0x004E8BB0u);
}
PORT(0046a510) { falls_down(); }
PORT(0046a550) { AR0 = AR6; object_stop(AR0); do_script(0x004E8BC8u); }
static void dizzy(void) {
    if (!step_now()) {
        process_sleep(3, DIZZY, 1);
        return;
    }
    R0 = no_blows;
    if (no_blows) falls_down();
    else dizzy();
}
PORT(0046a5d0) { dizzy(); }
PORT(0046a620) {
    R0 = no_blows;
    if (no_blows) falls_down();
    else dizzy();
}
static void becomes_dizzy(void) {
    F0 = 0.0_f;
    SELF->damage = 0.0_f;
    SELF->blows = 0;
    doing(0x1009);
    animation_runs(REF(0x004FDE08u));
    dizzy();
}
PORT(0046a570) { becomes_dizzy(); }
PORT(0046a4c0) {
    face_opponent();
    state_set(8);
    find_winner();
    if (R0 == rounds_to_win) becomes_dizzy();
    else falls_down();
}

/* The winner: his weapon stays with him. */
#define WINS 0x0046A230u
PORT(0046a230) {
    if (!step_now()) {
        shinnok_again();
        if (LEAVE) return;
        R0 = kodes;
        if (R0 & 16) {
            sway();
            process_sleep(120, WINS, 1);
            return;
        }
    }
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
    fighter_stop(AR6);
    GLOBAL(uint8_t, 0x0054178Cu) = 1;
    script(0x004E9A28u);
}

/* ---- blows that can be followed up -------------------------------------------------------------------------------------------------- */

/* When one of these lands, a player can press another button for the next blow of a row, and the computer goes on by
 * itself. */
static void lands(ref moves) {
    AR0 = moves;
    set_moves();
    state_set(0x200);
    after_move();
}
static void high_kick_lands(void) { lands(REF(0x004EA090u)); }
#define HIGH_KICK 0x0046BBB0u
PORT(0046bbb0) {
    switch (step_now()) {
    case 0:
        R0 = 38;
        try_blow(BLOWS_2);
        if (LEAVE) return;
        if (!(FLAGS & CARRY)) {
            process_call(play_from_next, HIGH_KICK, 5);
            return;
        }
        F0 = 0.4_f;
        R1 = 40;
        empty_run_meter();
        high_kick_lands();
        if (!LEAVE) process_call(play_from_next, HIGH_KICK, 1);
        return;
    case 1:
        process_sleep(2, HIGH_KICK, 2);
        return;
    case 2:
        if (!is_human(AR6)) {
            script_as(256, 0x004E8C88u);
            return;
        }
        process_call(play_back, HIGH_KICK, 3);
        return;
    case 3:
        fighter_free();
        if (LEAVE) return;
        AR4 = own_animations();
        F6 = 0.1_f;
        R4 = 0;
        process_call(blend_to, HIGH_KICK, 4);
        return;
    case 4:
        next_move();
        return;
    default:
        do_script(0x004E91B8u);
    }
}
static void high_punch_lands(void) { lands(REF(0x004EA060u)); }
#define HIGH_PUNCH 0x0046BF60u
PORT(0046bf60) {
    switch (step_now()) {
    case 0:
        opponent_doing();
        if (R0 != 0x2001 && R0 != 262 && R0 != 263) {
            R0 = 16;
            try_blow(BLOWS_1);
            if (LEAVE) return;
            if (FLAGS & CARRY) {
                high_punch_lands();
                if (!LEAVE) process_call(play_from_next, HIGH_PUNCH, 1);
                return;
            }
        }
        break;
    case 1:
        process_sleep(2, HIGH_PUNCH, 2);
        return;
    case 2:
        if (!is_human(AR6)) script_as(256, 0x004E8C88u);
        else process_sleep(6, HIGH_PUNCH, 3);
        return;
    case 4:
        process_sleep(2, HIGH_PUNCH, 5);
        return;
    case 3:
    case 5:
        R0 = 8;
        OBJECT(AR6)->frame = 8;
        process_call(play_back_from_here, HIGH_PUNCH, 6);
        return;
    default:
        move_over();
        return;
    }
    play_from_list(SOUNDS_2, 111);
    if (!LEAVE) process_call(play_from_next, HIGH_PUNCH, 4);
}
static void punch_lands(void) { lands(REF(0x004EA078u)); }
static void play_and_over(void) {
    if (step_now()) move_over();
    else process_call(play_from_next, 0x0046C3C0u, 1);
}
PORT(0046c3c0) { play_and_over(); }
PORT(0046c310) {
    if (!step_now()) {
        R0 = 16;
        try_blow(BLOWS_1);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            punch_lands();
            if (!LEAVE) process_sleep(3, 0x0046C310u, 1);
            return;
        }
    }
    play_and_over();
}
static void near_high_punch(void) {           /* each character has one of three */
    doing(264);
    R0 = SELF->character;
    AR0 = *VIEW(uint32_t, by_character(0x004E9BF8u, throws_like(R0)));
    OBJECT(AR6)->animation = AR0;
    R0 = 0;
    OBJECT(AR6)->frame = 0;
    test_opponent_open();
    if (!(FLAGS & CARRY)) OBJECT(AR6)->frame = (int32_t)(R0 = 4);
    do_script(0x004E91C8u);
}
PORT(0046be90) { near_high_punch(); }
PORT(0046c220) { R4 = 0x80002; do_move(); }
PORT(0046c230) { R4 = 0x80003; do_move(); }
PORT(0046c240) { R4 = 0x80000; do_move(); }
PORT(0046c250) { R4 = 0x80001; do_move(); }
PORT(00471300) { R4 = 0x80004; do_move(); }
PORT(00471310) { R4 = 0x80000; do_move(); }
PORT(00471320) { R4 = 0x80001; do_move(); }
PORT(0046a220) { R4 = 0x20012; do_move(); }

/* With a weapon he does what it can do instead: its data has a routine for each button. */
static void with_weapon(unsigned button) {
    interrupt_opponent();
    if (LEAVE) return;
    AR0 = R4;
    AR0 = VIEW(uint32_t, AR0)[3];
    AR0 = VIEW(uint32_t, AR0)[button];
    port_go_on(AR0);
}
static void weapon_blow(void) { with_weapon(0); }
static int armed(void) { R4 = SELF->weapon; return R4 != 0; }
static void low_punch(void);
PORT(0046c510) { weapon_blow(); }
PORT(0046c260) {
    fighter_stand(AR6);
    if (armed()) {
        weapon_blow();
        return;
    }
    R0 = throws_like(SELF->character);
    AR0 = *VIEW(uint32_t, by_character(0x004E9C38u, R0));
    port_go_on(AR0);
}
PORT(0046c440) {
    fighter_stand(AR6);
    if (armed()) {
        weapon_blow();
        return;
    }
    opponent_in_air();
    if (!(FLAGS & CARRY)) {
        F0 = apart;
        if (!(F0 > 0.8_f)) {
            near_high_punch();
            return;
        }
    }
    high_punch();
}
static void weapon_or_high_punch(void) {
    if (armed()) weapon_blow();
    else high_punch();
}
PORT(0046c4a0) { fighter_stand(AR6); weapon_or_high_punch(); }

/* The opponent takes a row of blows, he is on the ground, and down is held: an uppercut. In some arenas that ends the
 * fight, when the opponent stands dizzy: he flies into something. */
#define FATAL_1 0x00467E50u
#define FATAL_2 0x00467EC0u
static int may_finish_now(uint32_t chosen) {        /* if that way to end the match is there at all */
    if (!GLOBAL(uint32_t, chosen)) return 0;
    may_finish();
    return !LEAVE && FLAGS & CARRY;
}
static void uppercut(void) {
    int may = (AR7 == fighter_1_process && character_1 != GORO) || (AR7 == fighter_2_process && character_2 != GORO);
    if (may) {
        if (may_finish_now(0x005416B8u)) return port_go_on(0x00467D30u);
        if (LEAVE) return;
        if (may_finish_now(0x005416BCu)) return port_go_on(0x00467D20u);
        if (LEAVE) return;
        if (may_finish_now(0x005416C0u)) {
            if (the_arena == 8) return port_go_on(FATAL_1);
            if (1.0_f > apart) return port_go_on(FATAL_2);
        }
        if (LEAVE) return;
    }
    doing(265);
    do_script(0x004E9288u);
}
PORT(0046cd20) { uppercut(); }
static int wants_uppercut(void) {
    opponent_blows();
    if ((int32_t)R0 <= 1) return 0;
    own_height();
    if (F0 > 0.5_f) return 0;
    test_down_held();
    return FLAGS & CARRY;
}
static void maybe_uppercut(void) {
    opponent_doing();
    if (R0 == 0x4004) {
        own_height();
        if (F0 > 0.5_f) return;
        test_down_held();
        if (!(FLAGS & CARRY)) return;
    } else if (!wants_uppercut()) {
        return;
    }
    uppercut();
}
PORT(0046c550) { maybe_uppercut(); }
PORT(0046c4d0) {
    fighter_stand(AR6);
    maybe_uppercut();
    if (!LEAVE) weapon_or_high_punch();
}
static void sweep_script(void) { script(0x004E8FB8u); }
PORT(0046b620) { sweep_script(); }
static void maybe_low(void) {
    if (step_now()) {
        move_over();
        return;
    }
    if (wants_uppercut()) process_call(sweep_script, 0x0046C5C0u, 1);
}
PORT(0046c5c0) { maybe_low(); }
static void stands_and_kicks(void) { fighter_stand(AR6); high_kick(); }
PORT(0046c6d0) { stands_and_kicks(); }
PORT(0046c6a0) { fighter_stand(AR6); maybe_low(); if (!LEAVE) stands_and_kicks(); }
PORT(0046c6f0) {
    fighter_stand(AR6);
    maybe_low();
    if (LEAVE) return;
    holds_back();
    if (FLAGS & CARRY) script_as(269, 0x004E97E8u);
    else go_into(5);
}
PORT(0046c790) { fighter_stand(AR6); low_kick(); }
static void test_followed(void) { R2 = OBJECT(AR6)->state; set_flag(CARRY, (R2 & 0x200) != 0); }
PORT(0046c7b0) { test_followed(); }
PORT(0046c740) {
    if (armed()) with_weapon(1);
    else low_punch();
}

/* ---- throwing, from near ------------------------------------------------------------------------------------------------------------- */

/* Low punch throws an opponent who is near and free: he stands, does not hold the stick away, and is not at one of
 * several moves. One of the kodes forbids it. */
enum { NO_THROWS = 1 };
#define THROW_HIGH 0x0042C560u
static void maybe_throw(void) {
    F0 = apart;
    if (F0 > 0.7_f) return;
    opponent_in_air();
    if (FLAGS & CARRY) return;
    opponent_holds_back();
    if (LEAVE || FLAGS & CARRY) return;
    R0 = kodes;
    if (R0 & NO_THROWS) return;
    R0 = OBJECT(AR6)->state;
    if (R0 & 0x200) return;
    test_opponent_open();
    if (FLAGS & CARRY) return;
    uint32_t does = opponent_doing();
    static const uint16_t safe[] = {266, 267, 256, 258, 270, 273, 274, 275};
    for (uint32_t what : safe) if (does == what) return;
    port_go_on(THROW_HIGH);
}
void may_throw(void) { maybe_throw(); }
PORT(0046dc00) { may_throw(); }
static void low_punch(void) {
    state_clear(1);
    may_throw();
    if (LEAVE) return;
    doing(267);
    R0 = SELF->spare[6] = 257;
    do_script(0x004E92D8u);
}
PORT(0046dcf0) { low_punch(); }

/* ---- the high punch: up to four of them ---------------------------------------------------------------------------------------------------- */

/* A player presses the button again while one is on. Each side has a count of that. */
enum { AGAIN_1 = REF(0x0053FDA4u), AGAIN_2 = REF(0x0053FDC0u), LOW_AGAIN_1 = REF(0x0053FDC4u), LOW_AGAIN_2 = REF(0x00528A08u) };
static void again_at(ref first, ref second) { AR1 = second; AR2 = fighter_1; AR0 = AR6 == AR2 ? first : second; }
PORT(0046dbc0) { again_at(AGAIN_1, AGAIN_2); }
PORT(0046df40) { again_at(LOW_AGAIN_1, LOW_AGAIN_2); }
static void take_again(void) {                     /* zero is set if he did not */
    R1 = 0;
    R0 = *VIEW(uint32_t, AR0);
    *EDIT(uint32_t, AR0) = 0;
    set_flag(ZERO, !R0);
}
void pressed_again(void) {
    if (round_is_over()) return;
    again_at(AGAIN_1, AGAIN_2);
    take_again();
}
PORT(0046db50) { pressed_again(); }
static void not_again(void) { R0 = 0; set_flag(ZERO, 1); }
PORT(0046df80) { not_again(); }
PORT(0046deb0) {
    if (round_is_over()) return;
    if (!looks_at_opponent()) {
        not_again();
        return;
    }
    again_at(LOW_AGAIN_1, LOW_AGAIN_2);
    take_again();
}

/* Does this one land? R4 is 1 if one has: each hits once. */
static void punch_once(void) {
    if (R4) return;
    opponent_doing();
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->spare[3];
    if (R0 == 1) return;
    uint32_t r4 = R4;
    R0 = 0;
    try_blow(BLOWS_1);
    if (LEAVE) return;
    R4 = r4;
    if (FLAGS & CARRY) R4 = 1;
}
PORT(0046dd80) { punch_once(); }
PORT(0046de20) {
    uint32_t does = opponent_doing();
    if (does == 0x2001 || does == 262 || does == 263) return;
    if (does == 268) {
        AR0 = SELF->opponent;
        R0 = (uint32_t)OBJECT(AR0)->frame;
        if ((int32_t)R0 <= 4) return;
    } else if (does == 258) {
        AR0 = SELF->opponent_process;
        R0 = VIEW(struct process, AR0)->spare[3];
        if (R0 == 1) return;
    }
    R0 = 1;
    try_blow(BLOWS_1);
}

/* One arm, and then the other as long as he presses again. The pictures: up to 7, three that can hit, and back. */
#define HIGH_PUNCHES 0x0046D2E0u
enum { ONE_ARM = REF(0x004FEB4Cu), BOTH_ARMS = REF(0x004FEB58u) };
static void punch_picture(uint32_t frame, uint32_t next, int first) {
    if (first) R4 = 0;
    R5 = frame;
    frame_go(frame);
    if (LEAVE) return;
    punch_once();
    if (!LEAVE) process_sleep(1, HIGH_PUNCHES, next);
}
/* Another one, if he pressed again and still looks at the opponent. */
static int another(void) {
    pressed_again();
    if (LEAVE || FLAGS & ZERO) return 0;
    looks_at_opponent();
    return FLAGS & CARRY;
}

static void high_punches(void) {
    uint32_t step = step_now();
    uint32_t frames = 0;                           /* of what plays before the next step */
    switch (step) {
    case 0:
        doing(266);
        R0 = SELF->spare[6] = 256;
        state_clear(1);
        pressed_again();
        if (LEAVE) return;
        play_from_list(SOUNDS_1, 10);
        if (LEAVE) return;
        R0 = 0;
        OBJECT(AR6)->frame = 0;
        AR5 = OBJECT(AR6)->animation = ONE_ARM;
        R5 = 8;
        process_call(play_new_frames, HIGH_PUNCHES, 1);
        return;
    case 1: case 5: case 13:
        punch_picture(8, step + 1, 1);
        return;
    case 2: case 6: case 14:
        punch_picture(9, step + 1, 0);
        return;
    case 3: case 7: case 15:
        punch_picture(10, step + 1, 0);
        return;
    case 9:
        punch_picture(17, 10, 1);
        return;
    case 10:
        punch_picture(18, 11, 0);
        return;
    case 11:
        punch_picture(17, 12, 0);
        return;
    case 4: case 12:
        if (another()) {
            play_from_list(SOUNDS_1, 10);
            if (LEAVE) return;
            R0 = step == 4 ? 1 : 2;
            OBJECT(AR6)->frame = (int32_t)R0;
            AR5 = OBJECT(AR6)->animation = BOTH_ARMS;
            R5 = 7;
            process_call(step == 4 ? play_new_frames : play_until, HIGH_PUNCHES, step + 1);
            return;
        }
        if (LEAVE) return;
        doing_1006();
        R0 = 11;
        OBJECT(AR6)->frame = 11;
        AR5 = OBJECT(AR6)->animation = ONE_ARM;
        frames = 5;
        break;
    case 8: case 16:
        if (another()) {
            play_from_list(SOUNDS_1, 10);
            if (LEAVE) return;
            R5 = 16;
            process_call(play_until, HIGH_PUNCHES, 9);
            return;
        }
        if (LEAVE) return;
        doing_1006();
        frames = 3;
        break;
    case 17:
        opponent_in_air();
        if (FLAGS & CARRY) state_clear(1);
        process_call(play_from_here, HIGH_PUNCHES, 18);
        return;
    default:
        move_over();
        return;
    }
    R5 = frames;
    process_call(play_new_frames, HIGH_PUNCHES, frames == 5 ? 17 : 19);
}
PORT(0046d2e0) {
    high_punches();
}

/* ---- kicks and other blows from the ground ----------------------------------------------------------------------------------------------- */

#define DUCKED_LOW_PUNCH 0x0046B840u
PORT(0046b840) {
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 259;
        doing(263);
        OBJECT(AR6)->animation = animation_for(0x00540A18u);
        R0 = 2;
        OBJECT(AR6)->frame = 2;
        process_call(play_three, DUCKED_LOW_PUNCH, 1);
        return;
    case 1:
        play_from_list(SOUNDS_2, 27);
        if (!LEAVE) process_call(play_from_here, DUCKED_LOW_PUNCH, 2);
        return;
    case 2:
        opponent_doing();
        if (R0 != 0x2011) {
            R0 = 3;
            try_blow(BLOWS_1);
            if (LEAVE) return;
        }
        doing_1006();
        process_sleep(FLAGS & CARRY ? 4 : 1, DUCKED_LOW_PUNCH, 3);
        return;
    case 3:
        process_call(play_back, DUCKED_LOW_PUNCH, 4);
        return;
    default:
        process_return();
    }
}
PORT(0046b790) {
    if (step_now()) {
        do_script(0x004E9168u);
        return;
    }
    opponent_doing();
    if (R0 != 0x2011) {
        R0 = 23;
        try_blow(BLOWS_2);
        if (LEAVE) return;
    }
    doing_1006();
    process_sleep(FLAGS & CARRY ? 4 : 1, 0x0046B790u, 1);
}
#define NEAR_KICK 0x0046BAB0u
PORT(0046bab0) {
    if (!step_now()) {
        doing(259);
        R0 = SELF->spare[6] = 38;
        test_opponent_open();
        if (FLAGS & CARRY) {
            animation_waits(REF(0x004FEC24u));
            R5 = 4;
            process_call(play_from_first_until, NEAR_KICK, 1);
            return;
        }
    }
    do_script(0x004E9178u);
}

/* The knee: three pictures that can hit, and then a few times up and down again. */
#define KNEE 0x0046CE30u
PORT(0046ce30) {
    switch (step_now()) {
    case 0:
        process_sleep(1, KNEE, 1);
        return;
    case 1:
        R5 = 3;
        break;
    case 2:
        if (--R5) {
            break;
        }
        doing_1006();
        R4 = 3;
        R5 = 6;
        process_call(play_back_until, KNEE, 3);
        return;
    case 3:
        R5 = 8;
        process_call(play_until, KNEE, 4);
        return;
    case 4:
        if (--R4) {
            R5 = 6;
            process_call(play_back_until, KNEE, 3);
        } else {
            process_call(play_from_here, KNEE, 5);
        }
        return;
    case 6:
        R5 = 6;
        process_call(play_back_until, KNEE, 7);
        return;
    case 7:
        if (--R4) {
            R5 = 8;
            process_call(play_until, KNEE, 6);
        } else {
            process_call(play_from_here, KNEE, 8);
        }
        return;
    default:
        move_over();
        return;
    }
    frame_go_next();
    if (LEAVE) return;
    uint32_t r5 = R5;
    opponent_doing();
    if (R0 != 0x2001) {
        R0 = 2;
        test_followed();
        if (FLAGS & CARRY) R0 = 6;
        try_blow(BLOWS_1);
        if (LEAVE) return;
    }
    R5 = r5;
    if (!(FLAGS & CARRY)) {
        process_sleep(1, KNEE, 2);
        return;
    }
    doing_1006();                                  /* it hit: he does it more often, if that was not blocked */
    R4 = R7 == 1 ? 2 : 8;
    test_followed();
    if (FLAGS & CARRY) R4 = 1;
    R5 = 8;
    process_call(play_until, KNEE, 6);
}

/* The sweep. A sound comes a little later, from a process of its own. */
PORT(0046ef80) {
    if (!step_now()) {
        process_sleep(14, 0x0046EF80u, 1);
        return;
    }
    play_from_list(SOUNDS_2, 28);
    if (!LEAVE) process_end();
}
PORT(0046efe0) { doing(268); process_start(0x0046EF80u, 38); do_script(0x004E9780u); }

/* Several pictures in a row can hit; the first that does is the end of it. */
static int hits_now(uint32_t blow) {
    frame_go_next();
    if (LEAVE) return 0;
    R0 = blow;
    try_blow(BLOWS_2);
    return !LEAVE && FLAGS & CARRY;
}
static void after_sweep(void) {
    switch (step_now()) {
    case 0:
        doing_1006();
        process_sleep(1, 0x0046F180u, 1);
        return;
    case 1:
        process_call(play_from_next, 0x0046F180u, 2);
        return;
    default:
        move_over();
    }
}
PORT(0046f180) { after_sweep(); }
static void two_chances(uint32_t blow, uint32_t routine) {
    uint32_t step = step_now();
    int hit = hits_now(blow);
    if (LEAVE) return;
    if (!hit && !step) process_sleep(1, routine, 1);
    else after_sweep();
}
PORT(0046f020) { two_chances(36, 0x0046F020u); }
PORT(0046f0d0) { two_chances(35, 0x0046F0D0u); }

/* The roundhouse. R7 says how the last blow landed (blows.cpp). */
#define AFTER_ROUNDHOUSE 0x0046F550u
static void after_roundhouse(void) {
    switch (step_now()) {
    case 0:
        doing_1006();
        AR0 = SELF->stack;
        *EDIT(uint32_t, AR0) = R7;
        SELF->stack = ++AR0;
        process_call(play_from_here, AFTER_ROUNDHOUSE, 1);
        return;
    case 1:
        AR0 = --SELF->stack;
        R7 = *VIEW(uint32_t, AR0);
        if ((int32_t)R7 <= 1) {
            move_over();
            return;
        }
        sway();
        process_sleep(28, AFTER_ROUNDHOUSE, 2);
        return;
    default:
        next_move();
    }
}
PORT(0046f550) { after_roundhouse(); }
static void three_chances(uint32_t blow, uint32_t routine) {
    uint32_t step = step_now();
    int hit = hits_now(blow);
    if (LEAVE) return;
    if (!hit && step < 2) process_sleep(1, routine, step + 1);
    else after_roundhouse();
}
PORT(0046f2c0) { three_chances(33, 0x0046F2C0u); }
PORT(0046f430) { three_chances(34, 0x0046F430u); }
/* In a row of blows the script comes back, for the pictures that can hit. */
static void script_a(void) { do_script(0x004E9848u); }
static void script_b(void) { do_script(0x004E9878u); }
PORT(0046f270) {
    R0 = OBJECT(AR6)->state;
    if (!(R0 & 0x200)) {
        do_script(0x004E9860u);
        return;
    }
    script_a();
    if (!LEAVE) three_chances(33, 0x0046F2C0u);
}
PORT(0046f3e0) {
    R0 = OBJECT(AR6)->state;
    if (!(R0 & 0x200)) {
        do_script(0x004E9890u);
        return;
    }
    script_b();
    if (!LEAVE) three_chances(34, 0x0046F430u);
}

/* The low punch with a weapon, and what only a weapon can do. */
PORT(0046d220) {
    R0 = SELF->weapon;
    if (R0) {
        R4 = 0x2000D;
        do_move();
        return;
    }
    happens_now(14);
    R0 = OBJECT(AR6)->state;
    if (R0 & 0x200) {
        port_go_on(0x00494660u);
        return;
    }
    doing(0x1004);
    do_script(0x004E92A8u);
}
PORT(0046d2b0) {
    arm();
    if (LEAVE) return;
    no_moves();
    do_script(0x004E92C0u);
}
PORT(00469860) {
    state_set(0x20);
    state_set(0x40);
    fighter_stop(AR6);
    shake(6);
    play_from_list(SOUNDS_2, 25);
    if (LEAVE) return;
    process_start(0x0041A370u, 134);
    EDIT(struct process, AR0)->ar6 = AR6;
    wait_forever();
}

/* ---- the end of a move ----------------------------------------------------------------------------------------------------------------------------- */

/* He goes over into standing, and may begin something else before he is there. */
#define GOES_OVER 0x0046F790u
static void go_over(void) {
    R0 = R7;
    R1 = 0;
    object_blend();
    if (is_human(AR6)) {
        port_go_on(GOES_OVER);
    } else {
        stack_push(GOES_OVER);
        look_and_go_on();
    }
}
PORT(0046f730) { go_over(); }
PORT(0046f790) {
    if (!step_now()) {
        test_block_held();
        if (FLAGS & CARRY) {
            port_go_on(0x00460240u);
            return;
        }
        by_stick(0x004E98A8u);
        if (!LEAVE) process_sleep(1, GOES_OVER, 1);
        return;
    }
    F7 = F7 + 0.2_f;
    if (F7 > 1.0_f) next_move();
    else go_over();
}
void move_over(void) {
    doing(0x200B);
    fighter_stand(AR6);
    if (round_is_over()) return;
    fighter_free();
    if (LEAVE) return;
    if (!is_human(AR6)) forget_seen();
    AR4 = own_animations();
    F7 = 0.2_f;
    go_over();
}
PORT(0046f6a0) { move_over(); }

/* The computer thinks of something, a player stands. Whoever is none of the two is only there to fall. */
void next_move(void) {
    fighter_free();
    if (LEAVE) return;
    if (AR6 != fighter_1 && AR6 != fighter_2) {
        falls_down();
        return;
    }
    AR2 = REF(0x00535E08u);
    AR1 = AR6 == fighter_1 ? REF(0x00538388u) : AR2;
    R0 = *VIEW(uint32_t, AR1);
    if (R0) stand_anew();
    else drone_begins();
}
PORT(00470470) { next_move(); }

/* Hit in the air, or after a throw: he hops back, R0 is how fast he falls and R1 how he goes up. */
#define HOP_BACK 0x00480D40u
enum { HOPS = REF(0x004FEBF4u) };
void hop_back(void) {
    switch (step_now()) {
    case 0:
        OBJECT(AR6)->fall = F0;
        doing(0x1005);
        OBJECT(AR6)->velocity.y = F1;
        face_opponent();
        AR5 = OBJECT(AR6)->animation = HOPS;
        R0 = 7;
        OBJECT(AR6)->frame = 7;
        break;
    case 1:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            R0 = 18;
            OBJECT(AR6)->frame = 18;
            AR5 = OBJECT(AR6)->animation = HOPS;
            process_call(play_from_here, HOP_BACK, 2);
            return;
        }
        break;
    default:
        move_over();
        return;
    }
    R0 = (uint32_t)OBJECT(AR6)->frame;
    if ((int32_t)R0 <= 17) frame_run();
    if (!LEAVE) process_sleep(1, HOP_BACK, 1);
}
PORT(00480d40) { hop_back(); }

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

PORT(00104660) { doing(1282); throw_begins(64, golds(0x8C32788C)); }
PORT(00104700) { hurt(196, 0.13_f); if (!LEAVE) do_script(golds(0x8C3278B8)); }
#endif
