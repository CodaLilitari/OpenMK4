/* What the computer's fighter can do, and how he waits for the right moment. thinking.cpp and answers.cpp choose from it.
 *
 * All of it goes over several frames. Those that say "for process_call" come back to the routine that began them;
 * the others go on somewhere else for good. Meanwhile he keeps looking whether the opponent begins something.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drone.h"

/* ---- lists of routines ---------------------------------------------------------------------------------------- */

/* One of them, by chance. The first word says how many there are. */
void one_of(uint32_t list) {
    AR0 = REF(list);
    R0 = *VIEW(uint32_t, AR0);
    AR0++;
    random_below(R0);
    AR0 = R0 + AR0;
    AR0 = *VIEW(uint32_t, AR0);
    port_go_on(AR0);
}
PORT(004392b0) { one_of(c->argument[0]); }

/* The one with number R0. */
void one_by_number(uint32_t list) {
    AR0 = REF(list);
    AR0 = R0 + AR0;
    AR0 = *VIEW(uint32_t, AR0);
    port_go_on(AR0);
}
PORT(0043a540) { one_by_number(c->argument[0]); }
PORT(00438150) { port_go_on(AR5); }

/* Goro, whom only the computer plays, does something of his own instead (goro.cpp). */
void goro_instead(uint32_t where) {               /* the routine's address stands there */
    AR3 = REF(where);
    AR0 = *VIEW(uint32_t, AR3++);
    R0 = SELF->character;
    if (R0 == GORO) port_call(AR0);
}
PORT(0043a940) { goro_instead(c->argument[0]); }

/* ---- what he looks at ------------------------------------------------------------------------------------------- */

/* The square of how far he is from the edge of the arena. */
void from_edge(void) {
    own_from_centre();
    F1 = edge;
    F0 = F0 - F1;
    if (0.0_f > F0) F0 = -F0;
}
PORT(00439550) { from_edge(); }

/* Of the two numbers whose places stand at an address, the one for his side. */
static void number_of(uint32_t where) {
    AR3 = REF(where);
    AR0 = VIEW(ref, AR3)[0];
    if (AR6 != fighter_1) AR0 = VIEW(ref, AR3)[1];
    R0 = *VIEW(uint32_t, AR0);
}
PORT(0048e580) { number_of(c->argument[0]); }

/* How fast the opponent comes closer. */
void opponent_closing_in(void) { number_of(0x00540270u /* 00535FE8, 0052B6CC */); }
PORT(00439300) { opponent_closing_in(); }

/* Does the opponent move over the ground? */
void opponent_moves(void) {
    AR0 = SELF->opponent;
    const struct vector *v = &VIEW(struct object, AR0)->velocity;
    F0 = v->x * v->x;
    F1 = v->z * v->z + F0;
    set_flag(CARRY, F1 != 0.0_f);
}
PORT(004395c0) { opponent_moves(); }

/* Is he on the way up, or not any more? */
void opponent_rises(void) {
    AR0 = SELF->opponent;
    F0 = VIEW(struct object, AR0)->velocity.y;
    set_flag(CARRY, 0.0_f > F0);
}
PORT(00439670) { opponent_rises(); }
PORT(00439630) { opponent_rises(); FLAGS ^= CARRY; }
PORT(00439580) { opponent_in_air(); FLAGS ^= CARRY; }                      /* on the ground */
PORT(00437450) { opponent_height(); set_flag(CARRY, !(F0 > 2.0_f)); }  /* not higher than 2 */

/* Does he duck, or strike from down there? */
void opponent_ducks(void) {
    opponent_doing();
    set_flag(CARRY, R0 == 0x2001 || R0 == 262 || R0 == 260 || R0 == 263);
}
PORT(00439750) { opponent_ducks(); }
PORT(00439f90) {                               /* only if he is not too near */
    F0 = apart;
    if (1.2_f > F0) set_flag(CARRY, 0);
    else opponent_ducks();
}
PORT(00436640) { opponent_doing(); set_flag(CARRY, R0 == 0x1006); }         /* is his blow over? */

/* The opponent's missile, if there is one: AR5, and carry. */
enum { MISSILE = 67 };                             /* its kind */
static void missile_on_list(void) {
    while (AR5) {
        const struct object *o = VIEW(struct object, AR5);
        R0 = o->kind;
        if (R0 == MISSILE) {
            set_flag(CARRY, 1);
            return;
        }
        AR5 = o->shown.previous;
    }
    set_flag(CARRY, 0);
}
PORT(004396f0) { missile_on_list(); }
void missile_comes(void) {
    AR5 = GLOBAL(ref, 0x00533D70u);
    missile_on_list();
    if (FLAGS & CARRY) return;
    AR5 = GLOBAL(ref, 0x00538240u);
    missile_on_list();
}
PORT(004396b0) { missile_comes(); }

/* The square of how far away it is: R2. */
static void missile_distance(void) {
    const struct vector *it = &VIEW(struct object, AR5)->position, *me = &VIEW(struct object, AR6)->position;
    F0 = it->x;
    F1 = it->z;
    F2 = me->x - F0;
    F3 = me->z - F1;
    F2 = F2 * F2;
    F3 = F3 * F3;
    F2 = F3 + F2;
}
PORT(00439490) { missile_distance(); }

/* Is his own missile gone? Each side's has an id. */
void own_missile_gone(void) {
    process_find_id(AR6 == fighter_1 ? 70 : 69);
    set_flag(CARRY, FLAGS & ZERO);
}
PORT(00439c50) { own_missile_gone(); }

/* Would the opponent's blow reach him where he is? Carry says so. There is a list for each kind of blow. */
static void test_ar5(void) {
    uint32_t r5 = R5;
    port_call(AR5);
    if (!LEAVE) R5 = r5;
}
PORT(00439510) { test_ar5(); }
void blow_would_land(void) {
    enum { TESTS = REF(0x004E2DE0u) };                   /* routines, for five lists */
    ref me = AR6, my_process = AR7;
    AR6 = SELF->opponent;
    AR7 = SELF->opponent_process;
    R0 = SELF->spare[6];
    R1 = R0 >> 8 & 15;
    if (R1 > 4) R1 = 0;
    AR1 = *VIEW(uint32_t, R1 + TESTS);
    R0 &= 0xFF;
    AR5 = AR1;
    test_ar5();
    if (LEAVE) return;
    AR7 = my_process;
    AR6 = me;
}
PORT(004397c0) { blow_would_land(); }
PORT(0043a570) { AR0 = BLOWS_1; test_blow(); }
PORT(0043a590) { AR0 = BLOWS_2; test_blow(); }
PORT(0043a5b0) { AR0 = BLOWS_FROM_AFAR; test_blow(); }
PORT(0043a5d0) { AR0 = BLOWS_3; test_blow(); }
PORT(0043a5f0) { AR0 = BLOWS_4; test_blow(); }

/* ---- on his feet --------------------------------------------------------------------------------------------------- */

/* R6 stays as it is in the first, and R5 in the next two. */
void stand_still(void) {
    uint32_t r6 = R6;
    fighter_stop(AR6);
    face_opponent();
    sway();
    R6 = r6;
}
PORT(00438b80) { stand_still(); }
static void walk_at(fixed speed) {
    uint32_t r5 = R5;
    go_towards(F0 = speed);
    walks();
    R5 = r5;
}
void walk_closer(void) { walk_at(0.06_f); }
void walk_away(void) { walk_at(-0.06_f); }
PORT(00439340) { walk_closer(); }
PORT(004393a0) { walk_away(); }
static void run_ahead(void) { animation_runs_at(0x00540278u /* running */); go_towards(F0 = 0.13_f); }
PORT(00439310) { run_ahead(); }

/* ---- the next state, and then on --------------------------------------------------------------------------------------- */

/* The arcade's stack has the routine to go on with. These come back (for process_call) or are over then. */
void duck(void) { stack_push(0x004384D0u); go_through(0); }
PORT(004384a0) { duck(); }
PORT(004384d0) { process_return(); }
void leap_over(void) { stack_push(0x00438510u); go_through(4); }
PORT(004384e0) { leap_over(); }
PORT(00438510) { process_return(); }
void ducked_kick(void) { stack_push(0x00438490u); go_through(6); }
PORT(00438460) { ducked_kick(); }
PORT(00438490) { process_return(); }

#define DONE 0x00439180u
static void done(void) { forget_seen(); next_move(); }
PORT(00439180) { done(); }
PORT(004391a0) { forget_seen(); move_over(); }
void jump_at_him(void) { stack_push(DONE); go_through(3); }
PORT(00438e60) { jump_at_him(); }
void get_up(void) { stack_push(0x004391A0u); go_through(1); }
PORT(00438ee0) { get_up(); }

void uppercut_him(void) {
    goro_instead(0x004E2A1Cu /* 0043B690 */);
    if (!LEAVE) go_into(1);
}
PORT(00438f10) { uppercut_him(); }
void knee_him(void) { go_into(4); }
PORT(00438f40) { knee_him(); }
void sweep_him(void) { go_into(6); }
PORT(00438f60) { sweep_him(); }

/* He throws the opponent, or strikes if that can't be. */
void throw_or_punch(void) {
    opponent_in_air();
    if (FLAGS & CARRY) {
        in_the_air();
        return;
    }
    fighter_ready();
    fighter_stop(AR6);
    port_go_on(0x0042C560u);
}
PORT(004390e0) { throw_or_punch(); }
void throw_or_knee(void) {
    opponent_in_air();
    if (FLAGS & CARRY) {
        in_the_air();
        return;
    }
    opponent_holds_back();
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        knee_him();
        return;
    }
    fighter_ready();
    fighter_stop(AR6);
    port_go_on(0x0042B6B0u);
}
PORT(00439120) { throw_or_knee(); }
void throw_him(void) {                        /* if he is still near */
    F0 = apart;
    if (F0 > 0.8_f) {
        done();
        return;
    }
    opponent_holds_back();
    if (LEAVE) return;
    if (FLAGS & CARRY) near_enough();
    else throw_or_punch();
}
PORT(004390a0) { throw_him(); }

/* ---- blocking ------------------------------------------------------------------------------------------------------------- */

/* For as long as the opponent strikes, or R5 frames (for process_call). */
#define WAIT_OUT 0x004391C0u
void wait_out_blow(void) {
    if (step_now()) {
        if (!--R5) {
            process_return();
            return;
        }
    }
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->doing & 0xF00;
    if (R0) process_sleep(1, WAIT_OUT, 1);
    else process_return();
}
PORT(004391c0) { wait_out_blow(); }

/* For as long as there is a missile's process: their ids are 64 to 79 (for process_call). */
#define WAIT_OUT_MISSILE 0x00439240u
static void wait_out_missile(void) {
    SELF->step = 0;
    R1 = 240;
    R0 = 64;
    process_find_exact();
    if (FLAGS & ZERO) process_return();
    else process_sleep(1, WAIT_OUT_MISSILE, 1);
}
PORT(00439240) { wait_out_missile(); }

#define BLOCKS_BLOW 0x00438FB0u
PORT(00438fb0) {
    switch (step_now()) {
    case 0:
        R5 = 120;
        process_call(wait_out_blow, BLOCKS_BLOW, 1);
        break;
    case 1:
        process_call(lower_block, BLOCKS_BLOW, 2);
        break;
    default:
        done();
    }
}
void block_it(void) {
    process_forget_callers();
    stack_push(BLOCKS_BLOW);
    go_through(12);
}
PORT(00438f70) { block_it(); }

#define BLOCKS_MISSILE 0x00438D00u
PORT(00438d00) {
    switch (step_now()) {
    case 0:
        R5 = 80;
        process_call(wait_out_blow, BLOCKS_MISSILE, 1);
        break;
    case 1:
        process_call(wait_out_missile, BLOCKS_MISSILE, 2);
        break;
    case 2:
        process_call(lower_block, BLOCKS_MISSILE, 3);
        break;
    default:
        done();
    }
}
void block_missile(void) {
    process_forget_callers();
    stack_push(BLOCKS_MISSILE);
    go_through(12);
}
PORT(00438cc0) { block_missile(); }

/* ---- every frame he may see something to answer ---------------------------------------------------------------------------------- */

/* If he does not, he goes on in the routine `on`. */
void watch(uint32_t routine, uint32_t on) {
    if (!step_now()) {
        process_sleep(1, routine, 1);
        return;
    }
    stack_push(on);
    look_and_go_on();
}

/* Up to the opponent until he is nearer than R6, or R5 frames are over. All these are for process_call. */
#define WALKS_UP 0x00438580u
static void walks_up(void) { watch(WALKS_UP, 0x004385E0u); }
PORT(00438580) { walks_up(); }
PORT(004385e0) {
    if (!run_too_long()) {
        F0 = apart;
        if (F0 > F6) {
            walks_up();
            return;
        }
    }
    run_over();
}
void walk_up_to(void) {
    F0 = apart;
    if (F6 > F0) {
        process_return();
        return;
    }
    walk_closer();
    walks_up();
}
PORT(00438520) { walk_up_to(); }

/* And back until he is farther away. */

#define BACKS_OFF 0x00438180u
static void backs_off(void) { watch(BACKS_OFF, 0x004381E0u); }
PORT(00438180) { backs_off(); }
PORT(004381e0) {
    F0 = apart;
    if (F0 > F6) run_over();
    else if (--R5) backs_off();
    else process_return();
}
static void back_off(void) { walk_away(); R5 = 120; backs_off(); }                 /* two seconds at most */
PORT(00438160) { back_off(); }

/* These three as a step of the running process. */
void run_up(uint32_t routine, uint32_t step, fixed distance, uint32_t frames) {
    F6 = distance;
    R5 = frames;
    process_call(run_at_opponent, routine, step);
}
void walk_up(uint32_t routine, uint32_t step, fixed distance, uint32_t frames) {
    F6 = distance;
    R5 = frames;
    process_call(walk_up_to, routine, step);
}
void go_back(uint32_t routine, uint32_t step, fixed distance, uint32_t frames) {
    F6 = distance;
    R5 = frames;
    process_call(back_off, routine, step);
}

/* He stands and looks, for R5 frames (for process_call). */
#define LOOKS_OUT 0x00438A00u
static void looks_out(void) {
    if (!step_now()) {
        process_sleep(1, LOOKS_OUT, 1);
        return;
    }
    if (round_is_over()) return;
    stack_push(0x00438A60u);
    look_and_go_on();
}
PORT(00438a00) { looks_out(); }
void look_out(void) {
    stand_still();
    if ((int32_t)R5 > 99) R5 = 30;
    looks_out();
}
PORT(004389d0) { look_out(); }
PORT(00438a60) {
    keep_facing();
    if (LEAVE) return;
    if (--R5) look_out();
    else process_return();
}

/* Until a missile is there, and until AR5 is near: R6 is the square of the distance (for process_call). */
#define WAITS_FOR_MISSILE 0x00438A90u
void wait_for_missile(void) {
    if (!step_now()) stand_still();
    missile_comes();
    if (FLAGS & CARRY) process_return();
    else process_sleep(1, WAITS_FOR_MISSILE, 1);
}
PORT(00438a90) { wait_for_missile(); }
#define WAITS_UNTIL_NEAR 0x00438B00u
void wait_until_near(void) {
    if (!step_now()) stand_still();
    missile_distance();
    if (F6 > F2) process_return();
    else process_sleep(1, WAITS_UNTIL_NEAR, 1);
}
PORT(00438b00) { wait_until_near(); }

/* ---- until something is so ---------------------------------------------------------------------------------------------------------- */

/* AR4 points to a test, a number of frames and the routine to go on with then. */
static void take_test(void) {
    AR5 = *VIEW(uint32_t, AR4++);
    R5 = *VIEW(uint32_t, AR4++);
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = *VIEW(uint32_t, AR4);
    SELF->stack = ++AR0;
}
static void wait_by_test(uint32_t routine, uint32_t carry) {
    uint32_t again = step_now();
    if (!again) take_test();
    test_ar5();
    if (LEAVE) return;
    if ((FLAGS & CARRY) == carry) {
        process_return();
        return;
    }
    if (!(again)) stand_still();
    process_sleep(1, routine, 1);
}
static void waits_for(void) { wait_by_test(0x00436900u, CARRY); }
static void waits_while(void) { wait_by_test(0x00436A00u, 0); }
PORT(00436900) { waits_for(); }
PORT(00436a00) { waits_while(); }
void wait_for(uint32_t list) { AR4 = REF(list); waits_for(); }
void wait_while(uint32_t list) { AR4 = REF(list); waits_while(); }

/* He walks back meanwhile, and gives up after R5 frames. */
#define BACKS_OFF_UNTIL 0x00438290u
static void backs_off_until(void) { watch(BACKS_OFF_UNTIL, 0x004382F0u); }
PORT(00438290) { backs_off_until(); }
PORT(004382f0) {
    test_ar5();
    if (LEAVE) return;
    if (FLAGS & CARRY) process_return();
    else if (run_too_long()) run_over();
    else backs_off_until();
}
void back_off_until(uint32_t list) {
    AR1 = REF(list);
    AR5 = *VIEW(uint32_t, AR1++);
    R5 = *VIEW(uint32_t, AR1++);
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = *VIEW(uint32_t, AR1);
    SELF->stack = ++AR0;
    walk_away();
    backs_off_until();
}
PORT(00438210) { back_off_until(c->argument[0]); }


/* He runs through under an opponent in the air, until they are farther apart than R6 (for process_call). */
#define RUNS_THROUGH 0x00439400u
void run_through(void) {
    if (!step_now()) {
        run_ahead();
        R5 = 60;
    } else {
        if (!--R5) {
            process_return();
            return;
        }
        F0 = apart;
        if (!(F6 > F0)) {
            process_return();
            return;
        }
    }
    process_sleep(1, RUNS_THROUGH, 1);
}
PORT(00439400) { run_through(); }


/* He goes there: runs, or walks either way (for process_call). */
