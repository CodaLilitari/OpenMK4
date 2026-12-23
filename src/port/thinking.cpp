/* What the computer's fighter does when the opponent gives him nothing to answer.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drone.h"

/* ---- up to the opponent, and then a blow ------------------------------------------------------------------------ */

/* Whatever he was about to do is forgotten. He runs until he is near enough, for half a second at most, and then... */
static void run_and(uint32_t routine, fixed distance, void (*then)(void)) {
    if (step_now()) {
        then();
        return;
    }
    process_forget_callers();
    run_up(routine, 1, distance, 30);
}
void run_and_knee(void) { run_and(0x004377C0u, 1.2_f, knee_him); }
void run_and_punch(void) { run_and(0x00437870u, 1.2_f, in_the_air); }
void run_and_throw_or_knee(void) { run_and(0x00437B50u, 0.7_f, throw_or_knee); }
void run_and_throw(void) { run_and(0x00437C00u, 0.7_f, throw_him); }
void run_and_strike(void) { run_and(0x00437FA0u, 0.7_f, then_12); }
static void run_and_jump(void) { run_and(0x00437CB0u, 2.0_f, jump_at_him); }
PORT(004377c0) { run_and_knee(); }
PORT(00437870) { run_and_punch(); }
PORT(00437b50) { run_and_throw_or_knee(); }
PORT(00437fa0) { run_and_strike(); }
PORT(00437cb0) { run_and_jump(); }
static void weapon_blow_far(void) { port_go_on(0x004955A0u); }
static void weapon_blow_near(void) { port_go_on(0x00495580u); }
PORT(00436b60) { run_and(0x00436B60u, 2.1_f, weapon_blow_far); }
PORT(00436c10) { run_and(0x00436C10u, 1.4_f, weapon_blow_near); }
void run_and_think(void) { run_and(0x004372F0u, 2.0_f, drone_begins); }
PORT(004372f0) { run_and_think(); }

/* He runs as if he were blocking, for whoever looks at what he does. */
#define RUNS_BLOCKING 0x00437A80u
void run_blocking(void) {
    if (step_now()) {
        near_enough();
        return;
    }
    process_forget_callers();
    doing(0x2005);
    run_up(RUNS_BLOCKING, 1, 0.7_f, 30);
}
PORT(00437a80) { run_blocking(); }

PORT(00437d60) {
    if (step_now()) {
        jump_at_him();
        return;
    }
    process_forget_callers();
    walk_up(0x00437D60u, 1, 2.0_f, 30);
}
PORT(00437e10) {                           /* his special move, from any distance between 1.5 and 3.5 */
    if (step_now()) {
        move_b();
        return;
    }
    process_forget_callers();
    F0 = random_float(2.0_f) + 1.5_f;
    run_up(0x00437E10u, 1, F0, 30);
}

/* He runs, ducks and strikes from down there. */
#define RUNS_AND_DUCKS 0x00437960u
void run_and_uppercut(void) {
    switch (step_now()) {
    case 0:
        process_forget_callers();
        run_up(RUNS_AND_DUCKS, 1, 0.8_f, 30);
        break;
    case 1:
        process_call(duck, RUNS_AND_DUCKS, 2);
        break;
    default:
        uppercut_him();
    }
}
PORT(00437960) { run_and_uppercut(); }
void jump_and_uppercut(void) {                /* after a jump on the spot */
    process_forget_callers();
    stack_push(RUNS_AND_DUCKS);
    go_through(2);
}
PORT(00437920) { jump_and_uppercut(); }

/* One of five: how near he goes, and what he does there. */
#define RUNS_BY_CHANCE 0x00438050u
static void what_he_chose(void) { port_go_on(AR5); }
static void run_by_chance(void) {
    enum { CHOICES = REF(0x004E2DB8u) };                 /* two words for each */
    if (step_now()) {
        what_he_chose();
        return;
    }
    process_forget_callers();
    random_below(5);
    R0 = R0 + R0;
    AR1 = R0 + CHOICES;
    R6 = *VIEW(uint32_t, AR1);
    AR5 = *VIEW(uint32_t, AR1 + 1);
    R5 = 30;
    process_call(run_at_opponent, RUNS_BY_CHANCE, 1);
}
PORT(00438050) { run_by_chance(); }

/* ---- an opponent in the air --------------------------------------------------------------------------------------------- */

/* He ducks under him, and strikes when he comes near. */

static void until_on_ground(void) { wait_for(0x004E2790u); }
PORT(00437270) {
    if (!step_now()) {
        process_forget_callers();
        process_sleep(1, 0x00437270u, 1);
        return;
    }
    until_on_ground();
    if (!LEAVE) drone_begins();
}
PORT(004373a0) { process_forget_callers(); wait_for(0x004E27A0u); }
void jump_over(void) { process_forget_callers(); stack_push(0x00439180u); go_through(3); }
PORT(004370f0) { jump_over(); }

/* The special moves that hit somebody in the air, or his others. The lists have one for each character. */
static void air_move(void) { move_from_list(0x004E2810u); }
PORT(004377b0) { air_move(); }
PORT(00437520) { process_forget_callers(); move_from_list(0x004E27D0u); }
PORT(00438e90) { move_from_list(0x004E2890u); }
PORT(00438ea0) { move_from_list(0x004E28D0u); }
PORT(00438eb0) { move_from_list(0x004E2910u); }
void move_c(void) { move_from_list(0x004E2950u); }
PORT(00438ec0) { move_c(); }

/* With his back to the edge he can't walk away. */
enum { AT_EDGE = 20 };
PORT(004373d0) {
    process_forget_callers();
    from_edge();
    if (fixed_of(AT_EDGE) > F0) air_move();
    else back_off_until(0x004E27B0u);
}
static void until_low(void) { back_off_until(0x004E27C0u); }
PORT(00437410) {
    opponent_in_air();
    if (!(FLAGS & CARRY)) {
        drone_begins();
        return;
    }
    until_low();
    if (!LEAVE) move_b();
}
PORT(00437480) {
    if (!step_now()) {
        process_forget_callers();
        from_edge();
        if (fixed_of(AT_EDGE) > F0) {
            air_move();
            return;
        }
        walk_away();
    } else {
        opponent_in_air();
        if (!(FLAGS & CARRY)) {
            drone_begins();
            return;
        }
    }
    process_sleep(1, 0x00437480u, 1);
}
PORT(00437540) {                           /* through under him, and from behind */
    if (step_now()) {
        move_b();
        return;
    }
    process_forget_callers();
    F6 = 2.0_f;
    process_call(run_through, 0x00437540u, 1);
}
PORT(004375f0) {
    if (!step_now()) {
        process_forget_callers();
        F6 = 3.0_f;
        process_call(run_through, 0x004375F0u, 1);
        return;
    }
    if (looks_at_opponent()) {
        drone_begins();
    } else {
        stack_push(DRONE_BEGINS);
        go_through(5);
    }
}
void leap_or_air_move(void) {                 /* a leap over the opponent, if there is room */
    if (step_now()) {
        drone_begins();
        return;
    }
    process_forget_callers();
    from_edge();
    if (fixed_of(AT_EDGE) > F0) {
        air_move();
        return;
    }
    forget_seen();
    process_call(leap_over, 0x004376E0u, 1);
}
PORT(004376e0) { leap_or_air_move(); }

/* ---- he waits ------------------------------------------------------------------------------------------------------------------- */

PORT(00436cc0) {                           /* until the opponent lets go of his block */
    if (!step_now()) {
        process_forget_callers();
        fighter_stop(AR6);
        sway();
        R5 = 60;
    } else {
        if (!--R5) {
            throw_or_punch();
            return;
        }
        opponent_guards();
        if (!(FLAGS & CARRY)) {
            throw_or_punch();
            return;
        }
    }
    process_sleep(1, 0x00436CC0u, 1);
}

/* Back and forth in front of him, for a few frames each. */
#define PACES 0x00437010u
static void turns_away(void) { process_forget_callers(); next_move(); }
PORT(004370d0) { turns_away(); }
static void paces(void) {
    if (!step_now()) {
        process_sleep(1, PACES, 1);
        return;
    }
    uint32_t r5 = R5;
    int looks = looks_at_opponent();
    R5 = r5;
    if (!looks) {
        turns_away();
        return;
    }
    stack_push(0x004370B0u);
    look_and_go_on();
}
PORT(00437010) { paces(); }
PORT(004370b0) {
    if (--R5) paces();
    else process_return();
}
static void pace(void) {
    R0 = random_below(20) + 1 + 8;
    R5 = R0;
    paces();
}
PORT(00436fe0) { pace(); }
#define FEINTS 0x00436E40u
static void feints(void) {
    uint32_t step = step_now();
    if (step == 2) random_chance(500);
    if (step > 3 || (step == 2 && FLAGS & CARRY)) {
        next_move();
        return;
    }
    if (step & 1) walk_away();
    else walk_closer();
    process_call(pace, FEINTS, step + 1);
}
PORT(00436e40) { feints(); }
PORT(00436d70) {
    if (!step_now()) {
        process_forget_callers();
        F0 = apart;
        if (!(2.0_f > F0)) {
            run_up(0x00436D70u, 1, 2.0_f, 30);
            return;
        }
    }
    feints();
}

/* ---- a weapon -------------------------------------------------------------------------------------------------------------------------- */

/* He throws the one in his hand. */
static void throw_weapon(void) { R4 = 0x10029; do_move(); }
PORT(00439c20) { throw_weapon(); }
PORT(00439c10) { throw_weapon(); }
static void throws_weapon(void) { throw_weapon(); }
static void often_throws_weapon(void) { if (random_chance(600)) throws_weapon(); }
PORT(00439b40) { often_throws_weapon(); }
static void may_throw_weapon(void) {          /* not before four seconds, and rather after ten */
    R0 = frames_since(14);
    int32_t frames = (int32_t)R0;
    if (frames <= 239) return;
    F1 = apart;
    if (2.0_f > F1) return;
    if (frames > 600) often_throws_weapon();
    else if (random_chance(200)) throws_weapon();
}
PORT(00439ad0) { may_throw_weapon(); }

/* He ducks for one that lies at his feet. */
#define TAKES_IT 0x00439BE0u
PORT(00439be0) {
    find_weapon();
    if (!(FLAGS & CARRY)) {
        get_up();
        return;
    }
    take_weapon();
    if (!LEAVE) throw_weapon();
}
static void weapon_at_his_feet(void) {
    find_weapon();
    if (!(FLAGS & CARRY)) return;
    decided = 1;
    stack_push(TAKES_IT);
    go_through(0);
}
PORT(00439b90) { weapon_at_his_feet(); }
static void rocks(void) {                     /* two arenas have something to throw */
    R0 = the_arena;
    if (R0 == 0 || R0 == 1) weapon_at_his_feet();
}
PORT(00439b70) { rocks(); }
static void think_of_weapon(void) {
    R0 = difficulty;
    if (R0 == 1) return;
    R0 = SELF->weapon;
    if (R0) {
        may_throw_weapon();
        return;
    }
    R2 = OBJECT(AR6)->state;
    if (!(R2 & 2)) {
        R0 = frames_passed - fight_began;
        if ((int32_t)R0 > 479 && random_chance(100)) {
            throws_weapon();
            return;
        }
    }
    rocks();
}
PORT(00439a30) { think_of_weapon(); }

/* ---- more thoughts ----------------------------------------------------------------------------------------------------------------------- */

/* The end of a match: he waits for the opponent to stand there dizzy. */
#define WAITS_TO_FINISH 0x00439FC0u
void may_finish_him(void) {
    if (!step_now()) {
        may_finish();
        if (!(FLAGS & CARRY)) return;
        decided = 1;
        stand_still();
        R5 = 120;
    } else {
        if (!--R5) {
            run_and_throw_or_knee();
            return;
        }
    }
    opponent_doing();
    if (R0 == 0x1009) finish_him();
    else process_sleep(1, WAITS_TO_FINISH, 1);
}
PORT(00439fc0) { may_finish_him(); }

/* His own missile is on its way: he waits for what becomes of it. */
void after_missile(void) { wait_for(0x004E2780u); }
PORT(004368e0) { after_missile(); }
static void behind_missile(void) {
    own_missile_gone();
    if (!(FLAGS & CARRY)) after_missile();
}
PORT(00439c30) { behind_missile(); }

/* The opponent ducks. */
#define RUNS_AT_DUCKED 0x00439EB0u
static void run_at_ducked(void) {
    if (step_now()) {
        throw_or_punch();
        return;
    }
    doing(0x2011);
    run_up(RUNS_AT_DUCKED, 1, 0.9_f, 30);
}
PORT(00439eb0) { run_at_ducked(); }
static void at_ducked(void) { run_at_ducked(); }
PORT(00439e20) { at_ducked(); }
void pause_and_run(void) {
    if (step_now()) {
        run_at_ducked();
        return;
    }
    fighter_stop(AR6);
    doing(0x2011);
    process_sleep(6, 0x00439E30u, 1);
}
PORT(00439e30) { pause_and_run(); }
static void throw_by_chance(void) {
    if (random_chance(500)) throw_or_knee();
    else throw_or_punch();
}
PORT(00439f60) { throw_by_chance(); }
#define RUNS_TWICE 0x00439D10u
static void run_twice(void) {
    switch (step_now()) {
    case 0:
        run_up(RUNS_TWICE, 1, 1.0_f, 30);
        break;
    case 1:
        opponent_holds_back();
        if (LEAVE) return;
        if (FLAGS & CARRY) run_up(RUNS_TWICE, 2, 0.8_f, 30);
        else throw_by_chance();
        break;
    default:
        then_12();
    }
}
PORT(00439d10) { run_twice(); }
static void until_ducked(void) { back_off_until(0x004E29D0u); }
static void think_of_ducked(void) {
    opponent_ducks();
    if (!(FLAGS & CARRY)) return;
    fixed far = F0 = apart;
    if (far > 3.0_f) return;
    decided = 1;
    if (far > 2.0_f) {
        run_twice();
        return;
    }
    if (!(far > 1.5_f)) {
        until_ducked();
        if (LEAVE) return;
    }
    at_ducked();
}
PORT(00439ca0) { think_of_ducked(); }

/* When the odds are against an answer, he may give the player an opening: he only stands there, or jumps. */
static void stands_there(uint32_t routine, uint32_t frames) {
    if (step_now()) {
        drone_begins();
        return;
    }
    R5 = frames;
    process_call(look_out, routine, 1);
}
PORT(0043a100) { stands_there(0x0043A100u, 180); }
PORT(0043a1c0) { stands_there(0x0043A1C0u, 120); }
PORT(0043a280) { stands_there(0x0043A280u, 120); }
PORT(0043a190) { stack_push(0x0043A1C0u); go_through(3); }
PORT(0043a250) { stack_push(0x0043A280u); go_through(2); }
#define COMES_AND_STANDS 0x0043A310u
PORT(0043a310) {
    switch (step_now()) {
    case 0:
        walk_up(COMES_AND_STANDS, 1, 0.8_f, 30);
        break;
    case 1:
        R5 = 180;
        process_call(look_out, COMES_AND_STANDS, 2);
        break;
    default:
        drone_begins();
    }
}
#define RUNS_AND_STANDS 0x0043A420u
PORT(0043a420) {
    switch (step_now()) {
    case 0:
        run_up(RUNS_AND_STANDS, 1, 0.9_f, 30);
        break;
    case 1:
        R5 = 180;
        process_call(look_out, RUNS_AND_STANDS, 2);
        break;
    default:
        drone_begins();
    }
}
static void give_an_opening(void) {
    if (GLOBAL(uint32_t, 0x005414ECu) || GLOBAL(uint32_t, 0x00538170u) == 5) return;
    if (GLOBAL(uint32_t, 0x005414DCu) && !first_human && !second_human) return;
    drone_answers();
    if (FLAGS & CARRY) return;
    if ((int32_t)R0 <= 1) R0 = 600;
    if (!random_chance(R0)) return;
    decided = 1;
    one_of(0x004E29E0u);
}
PORT(0043a070) { give_an_opening(); }

/* ---- the choice -------------------------------------------------------------------------------------------------------------------------- */

/* While nothing can hurt the opponent he keeps out of his way: he stands, leaps over him or comes nearer. */
#define KEEPS_AWAY 0x004383A0u
static void keeps_away(void) { watch(KEEPS_AWAY, 0x00438400u); }
PORT(004383a0) { keeps_away(); }
PORT(00438400) {
    if (round_is_over()) return;
    opponent_safe();
    if (FLAGS & CARRY) keeps_away();
    else process_return();
}
static void run_instead(void) {               /* and does not come back to where he was */
    AR0 = SELF->stack - 1;
    AR1 = *VIEW(uint32_t, AR0);
    SELF->stack = AR0;
    run_by_chance();
}
PORT(00438430) { run_instead(); }
static void keep_away(void) {
    opponent_safe();
    if (!(FLAGS & CARRY)) {
        process_return();
        return;
    }
    F0 = apart;
    if (F0 > 3.0_f) {
        run_instead();
        return;
    }
    if (random_chance(650)) {
        leap_over();
        return;
    }
    stand_still();
    keeps_away();
}
PORT(00438330) { keep_away(); }

/* What to do by the distance. With a weapon he first tries something from another list. */
static void with_weapon(uint32_t list) {
    R0 = SELF->weapon;
    if (R0) one_of(list);
}
static void weapon_nearer(void) { with_weapon(0x004E2500u); }
static void weapon_near(void) { weapon_nearer(); }
static void weapon_far(void) { with_weapon(0x004E2528u); }
PORT(00433950) { weapon_nearer(); }
PORT(00433940) { weapon_near(); }
PORT(00433980) { weapon_far(); }
static void at_a_distance(void) {             /* two steps to three */
    weapon_nearer();
    if (!LEAVE) one_of(0x004E2480u);
}
static void not_far(void) {                   /* one to two */
    weapon_near();
    if (!LEAVE) one_of(0x004E24A8u);
}
static void he_blocks_or_ducks(void) { one_of(0x004E24F0u); }
static void close_and_hard(void) {
    if (opponent_does_one()) he_blocks_or_ducks();
    else one_of(0x004E24D8u);
}
static void close(void) {
    R0 = difficulty;
    if ((int32_t)R0 > 3) close_and_hard();
    else one_of(0x004E24C0u);
}
PORT(00433890) { at_a_distance(); }
PORT(004338b0) { not_far(); }
PORT(004338d0) { close(); }
PORT(00433900) { close_and_hard(); }
PORT(00433930) { he_blocks_or_ducks(); }

/* Each thought may already lead somewhere. Then he has decided, or his turn is over. */
#define THINKS 0x00433630u
static int thought(void (*of)(void)) {
    decided = 0;
    of();
    return LEAVE || decided;
}
void thinks(void) {
    switch (step_now()) {
    case 0:
        doing(0);
        goro_instead(0x004E29FCu /* GORO_THINKS */);
        if (LEAVE || thought(may_finish_him) || thought(think_of_weapon) || thought(give_an_opening)) return;
        behind_missile();
        if (LEAVE || thought(think_of_ducked)) return;
        process_call(keep_away, THINKS, 1);
        return;
    case 1:
        R0 = difficulty;
        if ((int32_t)R0 > 2) break;
        if (random_chance(500)) {                  /* when it is easy, he often waits a second or more */
            R0 = random_below(180) + 1 + 60;
            R5 = R0;
            process_call(look_out, THINKS, 2);
            return;
        }
    }
    fixed far = F0 = apart;
    if (1.0_f > far) {
        close();
    } else if (2.0_f > far) {
        not_far();
    } else if (3.0_f > far) {
        at_a_distance();
    } else {
        weapon_far();
        if (!LEAVE) one_of(0x004E2460u);
    }
}
PORT(00433630) { thinks(); }
