/* How the computer's fighter answers what the opponent begins.
 *
 * look_and_go_on (drone.cpp) sees something new and picks an answer by its number, from one of six lists: the opponent's
 * stance (0x2000 and up), something he has to get over (0x1000 and up), a blow (0x100), a special move that strikes
 * (0x200), a missile (0x300), a blow with a weapon (0x400) or one from the air (0x600). Most answers choose again by how
 * far apart the two are, in steps.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drone.h"
#include "roster.h"

/* ---- does he see it in time? ------------------------------------------------------------------------------------- */

static void goes_on(void) { take_up_and_go_on(); }
PORT(004399a0) { goes_on(); }

/* By the difficulty set. If not, he goes on with what he was about to do, and there is nothing left to do here. After
 * the last round he never does. */
static int misses_it(void) {
    R0 = game_phase;
    if (R0 != 2) {
        drone_answers();
        if (FLAGS & CARRY) return 0;
    }
    goes_on();
    return 1;
}
PORT(004398a0) { c->result = (uint32_t)misses_it(); }
void may_miss_it(void) { misses_it(); }
static int gets_up_himself(void) {
    R4 = SELF->doing;
    if (R4 != 0x200E) return 0;
    goes_on();
    return 1;
}
PORT(004398e0) { c->result = (uint32_t)gets_up_himself(); }

/* The answer with number R1. */
static void answer(ref list) {
    AR1 = R1 + list;
    AR1 = *VIEW(uint32_t, AR1);
    port_go_on(AR1);
}
PORT(00433e60) { answer(AR1); }
PORT(00433e40) { R1 >>= 8; answer(REF(0x004E2CF8u)); }
PORT(00433d70) { R1 = R0 & 0xFF; answer(REF(0x004E2C98u)); }
PORT(00433e80) {
    if (gets_up_himself()) return;
    R1 = R0 & 0xFF;
    answer(REF(0x004E2D40u));
}
static void by_low_byte(uint32_t list) {
    R0 &= 0xFF;
    one_by_number(list);
}
PORT(00435360) { by_low_byte(0x004E25B0u); }
PORT(00435450) { by_low_byte(0x004E2600u); }
PORT(00436780) { by_low_byte(0x004E2748u); }
PORT(00435ec0) {
    AR0 = SELF->opponent;
    R1 = VIEW(struct object, AR0)->state;
    if (R1 & 0x200) {                              /* his blow has already been blocked */
        block_it();
        return;
    }
    R0 &= 0xFF;
    one_by_number(0x004E2668u);
}

/* ---- he takes his time ----------------------------------------------------------------------------------------------- */

static void later(uint32_t routine, fixed distance, uint32_t frames, void (*then)(void)) {
    /* runs up first */
    if (step_now()) then();
    else run_up(routine, 1, distance, frames);
}
static void after_walk(uint32_t routine, fixed distance, void (*then)(void)) {
    if (step_now()) then();
    else walk_up(routine, 1, distance, 30);
}
static void from_farther(uint32_t routine, fixed distance, void (*then)(void)) {
    if (step_now()) then();
    else go_back(routine, 1, distance, 60);
}

/* ---- the opponent gets over something --------------------------------------------------------------------------------- */

PORT(00433da0) {                           /* stance 0x2014 */
    if (!step_now()) {
        if (misses_it()) return;
        fighter_stop(AR6);
        sway();
        process_sleep(10, 0x00433DA0u, 1);
        return;
    }
    face_opponent();
    drone_answers();
    if (FLAGS & CARRY) run_and_throw();
    else next_move();
}
PORT(00433eb0) {                           /* 0x1006: a blow of his is over */
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->weapon;
    if (!R0) {
        take_up_and_go_on();
        return;
    }
    F0 = apart;
    if (F0 > 3.0_f) move_b();
    else run_and_knee();
}
PORT(00433f00) {
    fixed far = F0 = apart;
    if (far > 2.0_f) take_up_and_go_on();
    else if (1.0_f > far) throw_or_punch();
    else close_in();
}
#define STILL_IN_AIR 0x00433F40u
static void still_in_air(void) {
    if (step_now()) {
        wait_for(0x004E2590u);
        return;
    }
    if (misses_it()) return;
    walk_up(STILL_IN_AIR, 1, 0.3_f, 30);
}
PORT(00433f40) { still_in_air(); }
PORT(00433f30) { still_in_air(); }
#define UPPERCUT_FALLING 0x00434000u
PORT(00434000) {
    switch (step_now()) {
    case 0:
        process_call(duck, UPPERCUT_FALLING, 1);
        break;
    case 1:
        process_sleep(4, UPPERCUT_FALLING, 2);
        break;
    default:
        uppercut_him();
    }
}
PORT(004340b0) {
    if (misses_it()) return;
    F0 = apart;
    if (F0 > 3.0_f) take_up_and_go_on();
    else run_and_uppercut();
}
PORT(004340e0) {
    if (!step_now()) {
        if (!misses_it()) run_up(0x004340E0u, 1, 0.8_f, 30);
        return;
    }
    opponent_in_air();
    if (FLAGS & CARRY) {
        jump_at_him();
        return;
    }
    F0 = apart;
    if (0.9_f > F0) in_the_air();
    else close_in();
}
PORT(004341d0) { if (!misses_it()) move_b(); }
PORT(004341e0) { go_into(43); }
static void move_40009(void) { R4 = 0x40009; do_move(); }
PORT(004341f0) { after_walk(0x004341F0u, 1.5_f, move_40009); }
PORT(00434290) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (far > 2.0_f) {
        move_b();
    } else if (1.5_f > far) {
        run_and_throw_or_knee();
    } else {
        move_from_list(0x004E2890u);
    }
}

/* His missile is on its way too, so the opponent will have something to do. */
static void over_missile(void) {
    if (step_now()) {
        jump_at_him();
        return;
    }
    if (misses_it()) return;
    missile_comes();
    if (!(FLAGS & CARRY)) {
        take_up_and_go_on();
        return;
    }
    F6 = 7.5_f;
    process_call(wait_until_near, 0x00434340u, 1);
}
PORT(00434340) { over_missile(); }
PORT(004342d0) {
    if (misses_it()) return;
    F0 = apart;
    if (F0 > 3.0_f) {
        over_missile();
        return;
    }
    missile_comes();
    if (!(FLAGS & CARRY)) move_b();
    else if (random_chance(500)) jump_at_him();
    else close_in();
}
PORT(00434480) { close_in(); }

PORT(00434400) {                           /* 0x1008: he stands dizzy */
    decided = 0;
    may_finish_him();
    if (LEAVE || decided || misses_it()) return;
    R0 = SELF->character;
    if (R0 != SCORPION) {
        run_and_uppercut();
    } else if (random_chance(500)) {
        run_and_strike();
    } else {
        R4 = 0x10028;
        do_move();
    }
}

/* ---- finish him ----------------------------------------------------------------------------------------------------------- */

/* The distance for each character's two fatalities, and for a third of the time the arena's: those are done from near. */
enum { FATALITY_1_FROM = REF(0x004E2DF8u), FATALITY_2_FROM = REF(0x004E2E38u) };
#define at_a_fatality GLOBAL(uint32_t, 0x00AB30B8u)      /* set by all of these */
static void fatality(void) {
    at_a_fatality = 1;
    AR0 = SELF->stack - 1;
    R0 = *VIEW(uint32_t, AR0);
    SELF->stack = AR0;
    R3 = 0x10043;
    R4 = R0 ? 0x10043 : 0x10040;
    fighter_stop(AR6);
    do_move();
}
PORT(00434870) { fatality(); }
static void run_for_fatality(void) {
    if (step_now()) {
        fatality();
        return;
    }
    R5 = 60;
    process_call(run_at_opponent, 0x004347E0u, 1);
}
PORT(004347e0) { run_for_fatality(); }
static void go_near_for_fatality(void) {
    if (step_now()) {
        fatality();
        return;
    }
    fixed far = F0 = F0 - F6;
    if (0.0_f > far) F0 = -far;
    if (F0 > 2.0_f) {
        run_for_fatality();
        return;
    }
    R5 = 80;
    process_call(walk_up_to, 0x00434720u, 1);
}
PORT(00434720) { go_near_for_fatality(); }
#define GOES_BACK_FOR_IT 0x00434680u
static void goes_back_for_it(void) {
    at_a_fatality = 1;
    watch(GOES_BACK_FOR_IT, 0x004346E0u);
}
PORT(00434680) { goes_back_for_it(); }
PORT(004346e0) {
    at_a_fatality = 1;
    F0 = apart;
    if (F0 > F6 || !--R5) fatality();
    else goes_back_for_it();
}
static void begin_fatality(void) {
    at_a_fatality = 1;
    random_chance(600);
    R1 = FLAGS & CARRY ? 1 : 0;
    R0 = game_phase;
    if (R0 == 2) R1 = 1;
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = R1;
    SELF->stack = ++AR0;
    AR0 = FATALITY_1_FROM;
    AR1 = FATALITY_2_FROM;
    if (R1) AR0 = FATALITY_2_FROM;
    R0 = SELF->character;
    if (R0 == GORO) R0 = CAGE;
    if (R0 == KITANA && !from_gold(R0)) R0 = SONYA;
    AR0 = by_character(ADDRESS(AR0), R0);
    R6 = *VIEW(uint32_t, AR0);
    F0 = apart;
    if (F0 > F6) {
        go_near_for_fatality();
        return;
    }
    walk_away();
    R5 = 120;
    goes_back_for_it();
}
PORT(00434550) { begin_fatality(); }

/* With the arena: he runs up, and gives the other one a moment. */
#define FOR_THE_ARENA 0x00434A20u
static void for_the_arena(void) {
    switch (step_now()) {
    case 0:
        run_up(FOR_THE_ARENA, 1, 0.8_f, 30);
        break;
    case 1:
        R5 = 32;
        process_call(look_out, FOR_THE_ARENA, 2);
        break;
    default:
        fighter_stop(AR6);
        process_return();
    }
}
PORT(00434a20) { for_the_arena(); }
static void arena_fatality(uint32_t routine, uint32_t move) {
    at_a_fatality = 1;
    if (!step_now()) {
        process_call(for_the_arena, routine, 1);
        return;
    }
    R4 = move;
    do_move();
}
static void with_arena_0(void) { arena_fatality(0x004348E0u, 0x10042); }
static void with_arena_8(void) { arena_fatality(0x00434980u, 0x10041); }
PORT(004348e0) { with_arena_0(); }
PORT(00434980) { with_arena_8(); }
static void any_fatality(void) {
    R0 = the_arena;
    if (R0 == 8) with_arena_8();
    else if (R0 == 0) with_arena_0();
    else begin_fatality();
}
PORT(00434520) { any_fatality(); }
static void no_fatality(void) { run_and_throw_or_knee(); }
PORT(00434490) { no_fatality(); }
void finish_him(void) {                       /* 0x1009: he waits for the end */
    goro_instead(0x004E2A00u /* 0043B110 */);
    if (LEAVE) return;
    may_finish();
    if (!(FLAGS & CARRY)) {
        no_fatality();
        return;
    }
    R0 = game_phase;
    if (R0 == 2) begin_fatality();
    else if (random_chance(150)) any_fatality();
    else run_and_throw_or_knee();
}
PORT(004344a0) { finish_him(); }

/* ---- the opponent's special moves that strike -------------------------------------------------------------------------------- */

/* Under it, and then up again with a blow. */
static void from_below(void) {
    F0 = apart;
    if (1.15_f > F0) uppercut_him();
    else run_and_strike();
}
PORT(00436110) { from_below(); }
#define DUCKS_IT_OUT 0x00436020u
static void duck_it_out(void) {
    switch (step_now()) {
    case 0:
        process_call(duck, DUCKS_IT_OUT, 1);
        break;
    case 1:
        R5 = 120;
        process_call(wait_out_blow, DUCKS_IT_OUT, 2);
        break;
    default:
        from_below();
    }
}
PORT(00436020) { duck_it_out(); }
static void duck_it(void) { duck_it_out(); }
PORT(00434ea0) { duck_it(); }

static void soon_from_below(void) {
    if (step_now()) from_below();
    else process_sleep(8, 0x00434D50u, 1);
}
PORT(00434d50) { soon_from_below(); }
#define DUCKS_AND_TURNS 0x00434C00u
static void duck_until_past(void) {           /* until he is through, and behind him */
    switch (step_now()) {
    case 0:
        process_call(duck, DUCKS_AND_TURNS, 1);
        return;
    case 1:
        test_at_edge();
        if (FLAGS & CARRY) {
            soon_from_below();
            return;
        }
        R5 = 16;
        break;
    default: {
        uint32_t r5 = R5;
        int looks = looks_at_opponent();
        R5 = r5;
        if (!looks || !--R5) {
            from_below();
            return;
        }
    }
    }
    process_sleep(1, DUCKS_AND_TURNS, 2);
}
PORT(00434c00) { duck_until_past(); }
#define DUCKS_UNDER 0x00434DA0u
static void duck_until_low(void) {            /* until he comes down to him */
    switch (step_now()) {
    case 0:
        process_call(duck, DUCKS_UNDER, 1);
        return;
    case 1:
        R5 = 30;
        break;
    default:
        if (!--R5) {
            get_up();
            return;
        }
        AR0 = SELF->opponent;
        F0 = VIEW(struct object, AR0)->position.y;
        if (!(-1.0_f > F0)) {
            uppercut_him();
            return;
        }
    }
    process_sleep(1, DUCKS_UNDER, 2);
}
PORT(00434da0) { duck_until_low(); }

/* He stays down there until he can strike, and slides at him from two steps. */
static void down_again(void);
static void kick_from_below(void) {
    if (step_now()) down_again();
    else process_call(ducked_kick, 0x004351A0u, 1);
}
PORT(004351a0) { kick_from_below(); }
static void stay_down(void) {
    if (step_now()) {
        fixed far = F0 = apart;
        if (0.9_f > far) {
            kick_from_below();
            return;
        }
        if (!--R5) {
            F0 = far;
            if (1.0_f > far) {
                throw_or_punch();
            } else {
                stack_push(0x00438EE0u);
                look_and_go_on();
            }
            return;
        }
    }
    process_sleep(1, 0x00435100u, 1);
}
PORT(00435100) { stay_down(); }
static void down_again(void) { show_ducked(); R5 = 30; stay_down(); }
PORT(004350e0) { down_again(); }
static void go_down_and_stay(void) {
    if (step_now()) stay_down();
    else process_call(duck, 0x00434F00u, 1);
}
PORT(00434f00) { go_down_and_stay(); }
static void sweep_or_go_down(void) {
    if (step_now()) down_again();
    else if (random_chance(500)) sweep_him();
    else process_call(duck, 0x00435020u, 1);
}
PORT(00435020) { sweep_or_go_down(); }
static void run_and_sweep(void) { later(0x00434F80u, 1.5_f, 30, sweep_or_go_down); }
PORT(00434f80) { run_and_sweep(); }
static void answer_540(void) {
    goro_instead(0x004E2A04u /* 0043BC70 */);
    if (LEAVE) return;
    fixed far = F0 = apart;
    if (far > 2.0_f) run_and_sweep();
    else if (far > 1.5_f) sweep_or_go_down();
    else if (far > 1.0_f) go_down_and_stay();
    else throw_or_punch();
}
PORT(00434eb0) { answer_540(); }

/* One that rises: he runs under it, and waits until they look at each other again. */
static void while_he_looks(void) { wait_while(0x004E25A0u); }
static void run_under(void) { later(0x00435250u, 0.4_f, 30, while_he_looks); }
PORT(00435250) { run_under(); }
static void answer_rising(void) {
    opponent_height();
    if (F0 > 1.2_f) run_under();
    else run_blocking();
}
PORT(00435220) { answer_rising(); }
PORT(00435300) {
    F0 = apart;
    if (1.0_f > F0) run_and_uppercut();
    else run_and_punch();
}
static void run_at_it(void) { run_blocking(); }
static void answer_522(void) {
    F0 = apart;
    if (F0 > 2.0_f) move_b();
    else run_blocking();
}
static void only_block(void) { block_it(); }
PORT(00435320) { run_at_it(); }
PORT(00435330) { answer_522(); }
PORT(00434bf0) { only_block(); }

/* The numbers are those of the moves, as they set `doing`. */
static void answer_special(void) {
    switch (opponent_doing()) {
    case 524: duck_until_past(); return;
    case 536: duck_it(); return;
    case 514:
    case 544: answer_rising(); return;
    case 522: answer_522(); return;
    case 540: answer_540(); return;
    case 534: run_at_it(); return;
    case 526: duck_until_low(); return;
    case 521: only_block(); return;
    }
    F0 = apart;
    if (F0 > 3.0_f) move_b();
    else block_it();
}
PORT(00434b50) { answer_special(); }
PORT(00434b40) { if (!misses_it()) answer_special(); }

/* ---- blows from the air ---------------------------------------------------------------------------------------------------------- */

PORT(00435350) { take_up_and_go_on(); }
PORT(00435380) {
    if (misses_it()) return;
    F0 = apart;
    if (F0 > 2.6_f) take_up_and_go_on();
    else block_it();
}
static void block_if_near(fixed distance) {
    F0 = apart;
    if (F0 > distance) take_up_and_go_on();
    else block_it();
}
PORT(00435430) { block_if_near(2.0_f); }
static void block_from_air(void) {
    if (misses_it()) return;
    opponent_closing_in();
    if (0.0_f > F0) {                               /* he moves away */
        block_if_near(2.0_f);
        return;
    }
    F0 = apart;
    if (F0 > 3.0_f) take_up_and_go_on();
    else block_it();
}
PORT(004353e0) { block_from_air(); }
PORT(004353b0) { block_from_air(); }
PORT(004353c0) { block_from_air(); }
PORT(004353d0) { block_from_air(); }

/* ---- missiles ------------------------------------------------------------------------------------------------------------------------ */

/* Under it: he goes down and stays there for a second, or until it is past. */
#define DUCKS_MISSILE 0x00437130u
static void duck_missile(void) {
    switch (step_now()) {
    case 0:
        process_forget_callers();
        fighter_stop(AR6);
        doing(0x2001);
        animation_for(0x00540900u);
        animation_run();
        R5 = 60;
        break;
    case 1: {
        uint32_t r5 = --R5;
        if (!r5) {
            get_up();
            return;
        }
        missile_comes();
        R5 = r5;
        if (FLAGS & CARRY) {
            process_sleep(40, DUCKS_MISSILE, 2);
            return;
        }
        break;
    }
    default:
        get_up();
        return;
    }
    process_sleep(1, DUCKS_MISSILE, 1);
}
PORT(00437130) { duck_missile(); }

/* Around it: he steps aside. */
static void side_step(void) {
    process_forget_callers();
    stack_push(0x00436B00u);
    go_through(10);
}
PORT(00436b20) { side_step(); }
PORT(00436b00) {
    goro_instead(0x004E2A18u /* 0043A980 */);
    if (!LEAVE) run_and_strike();
}
static void around_or_over(void) {
    if (random_chance(500)) side_step();
    else jump_at_him();
}
PORT(004355e0) { around_or_over(); }

#define ANSWERS_MISSILE 0x00435470u
PORT(00435470) {
    switch (step_now()) {
    case 0:
        goro_instead(0x004E2A08u /* 0043BD50 */);
        if (LEAVE || misses_it()) return;
        R0 = SELF->doing;
        if (R0 == 0x200E) {
            duck_missile();
            return;
        }
        F0 = apart;
        if (2.0_f > F0) block_missile();
        else if (4.0_f > F0) around_or_over();
        else process_call(wait_for_missile, ANSWERS_MISSILE, 1);
        return;
    case 1:
        F6 = 7.0_f;
        process_call(wait_until_near, ANSWERS_MISSILE, 2);
        return;
    default:
        jump_at_him();
    }
}
PORT(00435610) { run_blocking(); }

/* One he can duck under. */
#define DUCKS_HIGH 0x00435620u
#define DUCKS_OR_STEPS 0x004357F0u
static void ducks_high(uint32_t routine, uint32_t step) {
    switch (step) {
    case 2:
        process_call(duck, routine, 3);
        break;
    case 3:
        process_sleep(12, routine, 4);
        break;
    default:
        doing(0);
        drone_begins();
    }
}
PORT(00435620) {
    uint32_t step = step_now();
    if (step == 0) {
        if (!misses_it()) process_call(wait_for_missile, DUCKS_HIGH, 1);
    } else if (step == 1) {
        F0 = VIEW(struct object, AR5)->position.y;
        if (-2.2_f > F0) {                          /* it flies over him anyway */
            close_in();
            return;
        }
        F6 = 6.0_f;
        process_call(wait_until_near, DUCKS_HIGH, 2);
    } else {
        ducks_high(DUCKS_HIGH, step);
    }
}
PORT(004357f0) {
    uint32_t step = step_now();
    if (step == 0) {
        if (misses_it()) return;
        if (random_chance(500)) side_step();
        else process_call(wait_for_missile, DUCKS_OR_STEPS, 1);
    } else if (step == 1) {
        F6 = 6.0_f;
        process_call(wait_until_near, DUCKS_OR_STEPS, 2);
    } else {
        ducks_high(DUCKS_OR_STEPS, step);
    }
}

/* One that takes the opponent a while: he runs up and strikes. */
static void run_at_shooter(void) {
    if (!step_now()) {
        if (!misses_it()) run_up(0x004359E0u, 1, 0.8_f, 30);
        return;
    }
    opponent_in_air();
    if (FLAGS & CARRY) jump_and_uppercut();
    else uppercut_him();
}
PORT(004359e0) { run_at_shooter(); }
PORT(004359d0) { run_at_shooter(); }

/* One that comes down at a certain distance: he sees to it that he is somewhere else, and has a move of his own. */
static void back_to_3(void) { from_farther(0x00435AF0u, 3.3_f, move_b); }
static void up_to_3(void) { later(0x00435B90u, 3.31_f, 30, move_b); }
PORT(00435af0) { back_to_3(); }
PORT(00435b90) { up_to_3(); }
PORT(00435ab0) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (far > 3.31_f) up_to_3();
    else if (far > 2.8_f) back_to_3();
    else block_missile();
}
static void back_to_2(void) { from_farther(0x00435D30u, 1.8_f, move_b); }
static void back_to_6(void) { from_farther(0x00435DE0u, 5.8_f, move_b); }
static void stay_and_move(void) { move_b(); }
PORT(00435d30) { back_to_2(); }
PORT(00435de0) { back_to_6(); }
PORT(00435dd0) { stay_and_move(); }
PORT(00435c30) {
    if (step_now()) {
        move_b();
        return;
    }
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (1.0_f > far) throw_or_punch();
    else if (1.2_f > far) back_to_2();
    else if (2.0_f > far) stay_and_move();
    else if (4.5_f > far) close_in();
    else if (5.8_f > far) back_to_6();
    else run_up(0x00435C30u, 1, 5.8_f, 30);
}
PORT(00435e80) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (1.0_f > far) throw_or_punch();
    else if (2.0_f > far) block_missile();
    else if (4.0_f > far) around_or_over();
    else run_blocking();
}

/* ---- blows ----------------------------------------------------------------------------------------------------------------------------- */

static void block_unless_far(void) {
    const struct vector *v = &OBJECT(AR6)->velocity;
    F0 = v->x * v->x;
    F1 = v->z * v->z + F0;
    if (F1 != 0.0_f) {                              /* he moves himself */
        block_if_near(3.0_f);
        return;
    }
    fixed far = F0 = apart;
    if (!(1.2_f > far) && far > 2.5_f) take_up_and_go_on();
    else block_it();
}
PORT(00436240) { block_if_near(3.0_f); }
PORT(00435f40) { block_unless_far(); }
static void answer_blow(void) {
    if (misses_it()) return;
    opponent_moves();
    if (FLAGS & CARRY) block_it();
    else block_unless_far();
}
PORT(00435f10) { answer_blow(); }
PORT(00435fc0) { answer_blow(); }
PORT(00435fd0) { answer_blow(); }
PORT(00435fe0) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (far > 2.7_f) move_b();
    else if (1.3_f > far) run_and_throw();
    else duck_it_out();
}
PORT(00436130) {
    if (!step_now()) {
        goro_instead(0x004E2A0Cu /* 0043BC90 */);
        if (!LEAVE && !misses_it()) process_sleep(1, 0x00436130u, 1);
        return;
    }
    opponent_moves();
    if (FLAGS & CARRY) {
        answer_special();
        return;
    }
    F0 = apart;
    if (2.0_f > F0) run_and_knee();
    else move_b();
}
PORT(004361d0) {
    if (misses_it()) return;
    F0 = apart;
    if (1.3_f > F0) run_and_throw();
    else block_it();
}
PORT(00436200) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (1.3_f > far) run_and_throw();
    else if (far > 2.7_f) move_b();
    else block_it();
}
PORT(004362f0) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (1.3_f > far) run_and_throw();
    else if (far > 2.0_f) move_b();
    else block_it();
}
PORT(00436330) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (far > 2.0_f) move_b();
    else if (1.6_f > far) sweep_him();
    else block_it();
}
PORT(00436260) {                           /* over a low one */
    if (misses_it()) return;
    stack_push(DRONE_BEGINS);
    go_through(2);
}
static void at_him_ducked(void) { pause_and_run(); }
PORT(004362e0) { at_him_ducked(); }
static void answer_from_below(void) {
    if (misses_it()) return;
    fixed far = F0 = apart;
    if (far > 3.0_f) take_up_and_go_on();
    else if (1.5_f > far) at_him_ducked();
    else block_unless_far();
}
PORT(004362a0) { answer_from_below(); }
PORT(00436290) { answer_from_below(); }

/* A row of punches: he waits behind his block, or outside of them, and then strikes low. */
static void low_blow(void) { one_of(0x004E26D0u); }
PORT(00436480) { low_blow(); }
static void walk_and_low_blow(void) { after_walk(0x004363E0u, 1.5_f, low_blow); }
PORT(004363e0) { walk_and_low_blow(); }
#define BLOCKS_AND_LOW 0x004364C0u
PORT(004364c0) {
    switch (step_now()) {
    case 0:
        R5 = 120;
        process_call(wait_out_blow, BLOCKS_AND_LOW, 1);
        break;
    case 1:
        go_back(BLOCKS_AND_LOW, 2, 1.6_f, 60);
        break;
    default:
        low_blow();
    }
}
static void block_and_low_blow(void) { stack_push(BLOCKS_AND_LOW); go_through(12); }
PORT(00436490) { block_and_low_blow(); }
static void answer_punches(void) {
    if (misses_it()) return;
    goro_instead(0x004E2A10u /* 0043BDA0 */);
    if (LEAVE) return;
    fixed far = F0 = apart;
    if (far > 2.0_f) walk_and_low_blow();
    else if (far > 1.45_f) low_blow();
    else if (far > 1.0_f) block_and_low_blow();
    else throw_or_punch();
}
PORT(00436380) { answer_punches(); }
PORT(00436370) { answer_punches(); }
PORT(004365d0) {
    goro_instead(0x004E2A14u /* 0043BD70 */);
    if (LEAVE || misses_it()) return;
    fixed far = F0 = apart;
    if (far > 3.0_f) {
        take_up_and_go_on();
        return;
    }
    if (1.8_f > far) {
        sweep_him();
        return;
    }
    blow_would_land();
    if (LEAVE) return;
    if (FLAGS & CARRY) block_it();
    else wait_for(0x004E26E0u);
}

/* ---- jumps ---------------------------------------------------------------------------------------------------------------------------------- */

static void leaps_into_corner(void) {
    fixed far = F0 = apart;
    if (far > 3.8_f) take_up_and_go_on();
    else if (1.5_f > far) jump_and_uppercut();
    else one_of(0x004E26F0u);
}
PORT(004366c0) { leaps_into_corner(); }
PORT(00436670) {                           /* stance 0x200A: he leaps over */
    if (misses_it()) return;
    test_opponent_at_edge();
    if (FLAGS & CARRY) {
        leaps_into_corner();
        return;
    }
    F0 = apart;
    if (F0 > 4.0_f) run_and_think();
    else take_up_and_go_on();
}
static void jump_from_far(void) { one_of(0x004E2708u); }
static void jump_from_3(void) { one_of(0x004E2718u); }
static void jump_from_near(void) { one_of(0x004E2730u); }
PORT(00436750) { jump_from_far(); }
PORT(00436760) { jump_from_3(); }
PORT(00436770) { jump_from_near(); }
PORT(004366f0) {                           /* stance 0x2009: he jumps at him */
    if (misses_it()) return;
    opponent_rises();
    if (FLAGS & CARRY) {
        fixed far = F0 = apart;
        if (1.5_f > far) {
            jump_from_near();
            return;
        }
        if (3.0_f > far) {
            jump_from_3();
            return;
        }
        if (4.0_f > far) {
            jump_from_far();
            return;
        }
    }
    take_up_and_go_on();
}

/* ---- blows with a weapon ------------------------------------------------------------------------------------------------------------------------ */

PORT(004367a0) { if (!misses_it()) run_blocking(); }
PORT(004367b0) {
    F0 = apart;
    if (F0 > 2.0_f) move_b();
    else move_c();
}
PORT(004367d0) {
    if (misses_it()) return;
    F0 = apart;
    if (2.0_f > F0) close_in();
    else block_it();
}
PORT(00436800) { if (!misses_it()) block_it(); }
PORT(00436810) {
    if (misses_it()) return;
    if (random_chance(500)) {
        run_blocking();
        return;
    }
    F0 = apart;
    if (F0 > 2.0_f) move_b();
    else leap_or_air_move();
}
PORT(00436860) {
    if (misses_it()) return;
    F0 = apart;
    if (3.0_f > F0) move_b();
    else take_up_and_go_on();
}
static void at_thrower(void) { move_b(); }
static void wait_for_weapon(void) { after_missile(); }
PORT(004368c0) { at_thrower(); }
PORT(004368d0) { wait_for_weapon(); }
PORT(00436890) {
    if (misses_it()) return;
    F0 = apart;
    if (3.0_f > F0) at_thrower();
    else wait_for_weapon();
}
