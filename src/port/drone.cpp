/* The fighter the computer plays; the arcade calls him a drone.
 *
 * He looks at what the opponent does. When that is something new he may answer it, and otherwise he goes on with what he
 * was about to do.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drone.h"
#include "roster.h"

/* ---- what he remembers: a set for each side ----------------------------------------------------------------- */

struct plan { uint32_t r[4]; ref ar4, ar5; uint32_t unused; };      /* the registers of what he was about to do */
enum { PLAN_1 = REF(0x0053FD18u), PLAN_2 = REF(0x00533C98u), SEEN_1 = REF(0x00538120u), SEEN_2 = REF(0x00538498u) };

/* AR0 for his side, and AR1 for the second. */
static ref for_side(ref first, ref second) {
    AR1 = second;
    return AR0 = AR6 == fighter_1 ? first : second;
}

static void plan_keep(void) {
    struct plan *plan = EDIT(struct plan, for_side(PLAN_1, PLAN_2));
    plan->r[0] = R4;
    plan->r[1] = R5;
    plan->r[2] = R6;
    plan->r[3] = R7;
    plan->ar4 = AR4;
    plan->ar5 = AR5;
}
void plan_take_up(void) {
    const struct plan *plan = VIEW(struct plan, for_side(PLAN_1, PLAN_2));
    R4 = plan->r[0];
    R5 = plan->r[1];
    R6 = plan->r[2];
    R7 = plan->r[3];
    AR4 = plan->ar4;
    AR5 = plan->ar5;
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->doing;
}

/* What he saw the opponent do. */
void note(uint32_t doing) {
    *EDIT(uint32_t, for_side(SEEN_1, SEEN_2)) = doing;
}
PORT(00433d20) { note(R0); }
void forget_seen(void) { R0 = 0; note(0); }
PORT(00433c00) { forget_seen(); }
PORT(00433c50) { plan_take_up(); }

/* ---- what to do ------------------------------------------------------------------------------------------------ */

void go_on(void) {
    AR0 = SELF->otherwise;
    port_go_on(AR0);
}
PORT(00433be0) { go_on(); }
static void note_and_go_on(void) {
    note(R0);
    go_on();
}
void take_up_and_go_on(void) {
    plan_take_up();
    note_and_go_on();
}
PORT(00433bc0) { note_and_go_on(); }
PORT(00433ba0) { take_up_and_go_on(); }

/* The top of the arcade's stack is the routine to go on with. */
void look_and_go_on(void) {
    F0 = AR6 == fighter_1 ? health_1 : health_2;
    if (F0 == 0.0_f) {
        AR0 = stack_pop();
        port_go_on(AR0);
        return;
    }
    SELF->otherwise = stack_pop();
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->doing;
    if (!R0) {
        note_and_go_on();
        return;
    }
    R1 = *VIEW(uint32_t, for_side(SEEN_1, SEEN_2));
    if (R1 == R0) {
        go_on();
        return;
    }
    plan_keep();
    note(R0);
    R1 = R0 & 0xF000;
    if (R1 == 0x2000) port_go_on(0x00433D70u);
    else if (R1 == 0x1000) port_go_on(0x00433E80u);
    else if ((R1 = R0 & 0xF00)) port_go_on(0x00433E40u);
    else take_up_and_go_on();
}
PORT(004339b0) { look_and_go_on(); }

/* ---- how good he is ---------------------------------------------------------------------------------------------- */

/* Does he answer? Carry says so. The odds grow with each fight a player has won, and with the difficulty set. */
void drone_answers(void) {
    int32_t step = GLOBAL(int32_t, 0x004F1818u);
    int32_t odds = (int32_t)rung * GLOBAL(int32_t, 0x004F181Cu) + GLOBAL(int32_t, 0x004F1814u);
    if (is_series)
        odds += (AR7 == fighter_1_process ? skill_1 : skill_2) * step;
    odds += (int32_t)tower_chosen * step;
    odds += difficulty * GLOBAL(int32_t, 0x004F1820u);
    random_chance((uint32_t)(odds > 975 ? 975 : odds));
}
PORT(00439910) { drone_answers(); }

/* Does the computer, as the opponent, see through a player? */
void drone_sees_through(void) {
    opponent_doing();
    if (R0 != 0x1003 && is_human(AR6) && !is_human(AR0 = SELF->opponent)) {
        F0 = AR6 == fighter_1 ? health_2 : health_1;
        if (F0 != 0.0_f) {
            drone_answers();
            return;
        }
    }
    set_flag(CARRY, 0);
}
PORT(0042c3d0) { drone_sees_through(); }

/* ---- he runs at the opponent ---------------------------------------------------------------------------------------- */

/* Until he is nearer than R6, or R5 frames are over. R4 counts the frames until his next step sounds. All the while he
 * may see something to answer; otherwise he goes on in the routine that is on top of the arcade's stack. */
#define START    0x00438770u
#define START_ON 0x004387D0u
#define RUN      0x004388E0u
#define RUN_ON   0x00438980u

void run_over(void) { fighter_stop(AR6); process_return(); }
PORT(00438620) { run_over(); }

int run_too_long(void) {
    int so = (int32_t)R5 < 0 || (int32_t)R5 > 240;
    R5 = so ? 0 : R5 - 1;
    set_flag(ZERO, so);
    return so;
}
PORT(00438640) { run_too_long(); }

static void run_sounds(void) {
    if (--R4) return;
    play_from_list(SOUNDS_1, 24);
    if (!LEAVE) R4 = 13;
}
PORT(004389a0) { run_sounds(); }

/* He keeps turned to the opponent. If he looks the other way, he turns round first. */
static void turn_round(void) { stack_push(0x00470470u); go_through(5); }
void keep_facing(void) {
    uint32_t r6 = R6;
    turn_to_opponent();
    int looks = looks_at_opponent();
    R6 = r6;
    if (!looks) turn_round();
}
PORT(00460930) { keep_facing(); }

static void run(void) {
    if (!step_now()) {
        process_sleep(1, RUN, 1);
        return;
    }
    if (run_too_long()) {
        run_over();
        return;
    }
    uint32_t r5 = R5;
    keep_facing();
    if (LEAVE) return;
    run_sounds();
    if (LEAVE) return;
    R5 = r5;
    stack_push(RUN_ON);
    look_and_go_on();
}
PORT(004388e0) { run(); }
PORT(00438980) {
    F0 = apart;
    if (F0 > F6) run();
    else run_over();
}

static void start_to_run(void) {
    if (!step_now()) {
        process_sleep(1, START, 1);
        return;
    }
    stack_push(START_ON);
    look_and_go_on();
}
PORT(00438770) { start_to_run(); }
PORT(004387d0) {
    uint32_t r5 = R5;
    run_sounds();
    if (LEAVE) return;
    R5 = r5;
    F0 = apart;
    if (F6 > F0) {
        process_return();
        return;
    }
    frame_play();
    if (LEAVE) return;
    R5 = r5;
    if (!(FLAGS & CARRY)) {
        start_to_run();
        return;
    }
    animation_runs(RUNNING);
    R5 = r5;
    R0 = 11;
    OBJECT(AR6)->frame = 11;
    run();
}

void run_at_opponent(void) {
    F0 = apart;
    if (F6 > F0) {
        process_return();
        return;
    }
    uint32_t r5 = R5;
    go_towards(F0 = 0.13_f);
    R5 = r5;
    AR1 = RUNNING;
    AR0 = OBJECT(AR6)->animation;
    if (AR0 == RUNNING) {
        run();
        return;
    }
    R4 = 13;
    animation_waits(STARTS_TO_RUN);
    R5 = r5;
    start_to_run();
}
PORT(00438680) { run_at_opponent(); }
PORT(00437c00) {                                   /* he runs up to the other one and throws him */
    if (step_now()) {
        port_go_on(0x004390A0u);
        return;
    }
    process_forget_callers();
    if (LEAVE) return;
    F6 = 0.7_f;
    R5 = 30;
    process_call(run_at_opponent, 0x00437C00u, 1);
}

/* ---- what he does when a move is over ---------------------------------------------------------------------------------- */

/* Is the opponent doing one of these? */
int one_of_these(uint32_t doing) {
    int so = doing == 0x2001 || doing == 0x2002 || doing == 0x2010 || doing == 262 || doing == 263;
    set_flag(CARRY, so);
    return so;
}
PORT(0048e7c0) { one_of_these(R0); }
int opponent_does_one(void) {
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->doing;
    return one_of_these(R0);
}
PORT(0048e770) { opponent_does_one(); }

/* Near enough, he does something: which depends on the opponent. */
void in_the_air(void) { go_into(5); }
void then_12(void) {
    opponent_in_air();
    if (FLAGS & CARRY) in_the_air();
    else go_into(12);
}
void near_enough(void) {
    opponent_in_air();
    if (FLAGS & CARRY) in_the_air();
    else if (opponent_does_one()) then_12();
    else go_into(9);
}
PORT(00438f50) { in_the_air(); }
PORT(00438c90) { then_12(); }
PORT(00438c40) { near_enough(); }

#define CLOSE_IN 0x00437EF0u
void close_in(void) {
    if (step_now()) {
        near_enough();
        return;
    }
    process_forget_callers();
    F6 = 0.7_f;
    R5 = 30;
    process_call(run_at_opponent, CLOSE_IN, 1);
}
PORT(00437ef0) { close_in(); }
static void close_in_instead(void) { close_in(); }
PORT(0043a530) { close_in_instead(); }

/* A move for each character, if the list has one for him. */
void move_from_list(uint32_t list) {
    AR0 = REF(list);
    R0 = moves_like(SELF->character);
    if (R0 < 16 || from_gold(R0)) {
        AR0 = by_character(list, is_ours(SELF->character) ? SELF->character : R0);
        R4 = *VIEW(uint32_t, AR0);
        if (R4) {
            do_move();
            return;
        }
    }
    close_in_instead();
}
PORT(004399b0) { move_from_list(c->argument[0]); }
static void move_a(void) { move_from_list(0x004E2850u); }
void move_b(void) { move_from_list(0x004E2990u); }
static void move_a_or_b(void) {
    R0 = moves_like(SELF->character);
    if (R0 == 5 || R0 == 6) move_a();
    else move_b();
}
PORT(00438c30) { move_a(); }
PORT(00438ed0) { move_b(); }
PORT(00438be0) { move_a_or_b(); }

/* A player can only do something else again. The computer goes on at once when it has landed two blows or more. */
static void free_again(void) {
    R0 = OBJECT(AR6)->state;
    if (R0 & 0x200) state_clear(1);
}
PORT(00470f50) { free_again(); }
static void drone_after_move(void) {
    free_again();
    R0 = OBJECT(AR6)->state;
    if (!(R0 & 0x200)) return;
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->blows;
    if ((int32_t)R0 <= 1) return;
    if (random_chance(R0 = 500)) move_a_or_b();
    else move_a();
}
PORT(00470f80) { drone_after_move(); }
void after_move(void) {
    if (is_human(AR6)) free_again();
    else drone_after_move();
}
PORT(00470f20) { after_move(); }

/* ---- he thinks of something --------------------------------------------------------------------------------------------- */

#define THINKS 0x00433630u
void drone_begins(void) {
    process_forget_callers();
    fighter_stand(AR6);
    if (round_is_over()) return;
    stack_push(THINKS);
    look_and_go_on();
}
PORT(004335e0) { drone_begins(); }
