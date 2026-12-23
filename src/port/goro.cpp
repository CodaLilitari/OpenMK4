/* Goro, whom only the computer plays. He thinks for himself and has blows of his own.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drone.h"

/* ---- the ground shakes ---------------------------------------------------------------------------------------------- */

/* A weapon that lies there hops, a high time and a low one: AR4. For process_call: R3 is how fast it goes up. */
#define HOPS 0x0043A820u
static void hop(void) {
    enum { AT_REST = 11 };                         /* where the process keeps its height */
    if (!step_now()) {
        F0 = SELF->number[AT_REST] = OBJECT(AR4)->position.y;
        OBJECT(AR4)->velocity.y = F3;
    } else {
        F0 = OBJECT(AR4)->velocity.y + 0.015_f;
        OBJECT(AR4)->velocity.y = F0;
        F0 = OBJECT(AR4)->position.y;
        F1 = SELF->number[AT_REST];
        if (!(F1 > F0)) {
            F0 = 0.0_f;
            OBJECT(AR4)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
            F0 = OBJECT(AR4)->position.y = SELF->number[AT_REST];
            process_return();
            return;
        }
    }
    process_sleep(1, HOPS, 1);
}
PORT(0043a820) { hop(); }
#define HOPS_TWICE 0x0043A720u
PORT(0043a720) {
    switch (step_now()) {
    case 0:
        F0 = -(random_float(0.05_f) + 0.15_f);
        F3 = F0;
        process_call(hop, HOPS_TWICE, 1);
        break;
    case 1:
        F3 = -0.08_f;
        process_call(hop, HOPS_TWICE, 2);
        break;
    default:
        process_end();
    }
}

/* All that lie still, from AR0 on. */
static void hop_if_still(void) {
    const struct object *o = VIEW(struct object, AR0);
    R1 = o->kind;
    if (R1 != A_ROCK) return;
    F0 = o->velocity.x;
    if (F0 != 0.0_f) return;
    F0 = o->velocity.y;
    if (F0 != 0.0_f) return;
    F0 = o->velocity.z;
    if (F0 != 0.0_f) return;
    ref weapon = AR0;
    AR4 = AR0;
    R2 = 50;
    AR2 = HOPS_TWICE;
    process_create(AR2);
    AR0 = weapon;
}
static void hop_from_next(void) {
    for (;;) {
        AR0 = VIEW(struct object, AR0)->shown.previous;
        set_flag(ZERO, !AR0);
        if (!AR0) return;
        hop_if_still();
    }
}
PORT(0043a620) { hop_from_next(); }
PORT(0043a660) { hop_if_still(); hop_from_next(); }
void weapons_hop(void) {
    AR0 = GLOBAL(ref, 0x00533D70u);
    hop_if_still();
    hop_from_next();
}
PORT(0043a610) { weapons_hop(); }

/* ---- he thinks ---------------------------------------------------------------------------------------------------------- */

static void goro_thinks(void) {
    if (!step_now()) {
        AR1 = REF(0x00538388u);                          /* first_human, second_human */
        AR2 = REF(0x00535E08u);
        if (AR6 != fighter_1) AR1 = REF(0x00535E08u);
        R0 = *VIEW(uint32_t, AR1);
        if (R0) {
            fighter_free();
            if (!LEAVE) stand_anew();
            return;
        }
        R0 = GLOBAL(uint32_t, 0x0053FDA0u);
        if ((int32_t)R0 <= 120) {
            sway();
            process_sleep(5, GORO_THINKS, 1);
            return;
        }
    }
    if (round_is_over()) return;
    process_forget_callers();
    face_opponent();
    fixed far = F0 = apart;
    one_of(1.0_f > far ? 0x004E2A58u : 2.0_f > far ? 0x004E2A70u : 3.0_f > far ? 0x004E2A90u : 0x004E2A38u);
}
PORT(0043aaa0) { goro_thinks(); }
PORT(0043abe0) { one_of(0x004E2A58u); }
PORT(0043abf0) { one_of(0x004E2A70u); }
PORT(0043ac00) { one_of(0x004E2A90u); }
static void turn_and_think(void) { stack_push(GORO_THINKS); go_through(5); }
PORT(0043aa70) { turn_and_think(); }

/* He stands and looks, like the others (for process_call), but turns round and thinks again when he has to. */
#define GORO_LOOKS 0x0043BBA0u
static void goro_looks(void) {
    if (!step_now()) {
        process_sleep(1, GORO_LOOKS, 1);
        return;
    }
    if (round_is_over()) return;
    stack_push(0x0043BC00u);
    look_and_go_on();
}
PORT(0043bba0) { goro_looks(); }
static void turn_instead(void) {              /* and does not come back to where he was */
    AR0 = SELF->stack - 1;
    R0 = *VIEW(uint32_t, AR0);
    SELF->stack = AR0;
    turn_and_think();
}
PORT(0043bb10) { turn_instead(); }
PORT(0043bc00) {
    uint32_t r5 = R5;
    int looks = looks_at_opponent();
    R5 = r5;
    if (!looks) turn_instead();
    else if (--R5) goro_looks();
    else process_return();
}
static void goro_waits(void) {
    uint32_t r5 = R5;
    face_opponent();
    fighter_stop(AR6);
    sway();
    R5 = r5;
    goro_looks();
}
PORT(0043bb40) { goro_waits(); }

PORT(0043ade0) {
    if (step_now()) {
        goro_thinks();
        return;
    }
    R0 = random_below(60) + 1 + 60;
    R5 = R0;
    process_call(goro_waits, 0x0043ADE0u, 1);
}
PORT(0043ac10) {
    if (step_now()) {
        goro_thinks();
        return;
    }
    face_opponent();
    walk_up(0x0043AC10u, 1, 1.2_f, 120);
}
#define BACK_AND_WAIT 0x0043ACC0u
PORT(0043acc0) {
    switch (step_now()) {
    case 0:
        face_opponent();
        go_back(BACK_AND_WAIT, 1, 3.0_f, 120);
        break;
    case 1:
        R5 = 60;
        process_call(goro_waits, BACK_AND_WAIT, 2);
        break;
    default:
        goro_thinks();
    }
}

/* ---- his blows ---------------------------------------------------------------------------------------------------------------- */

/* R4 pictures that can hit, with blow R5 of the fourth list. Once it has landed the rest is only played (for process_call). */
#define GORO_HAS_HIT 0x0043BA80u
static void has_hit(void) {
    if (step_now()) {
        uint32_t r4 = R4;
        frame_play();
        if (LEAVE) return;
        R4 = r4 - 1;
        if (!R4) {
            process_return();
            return;
        }
    }
    process_sleep(1, GORO_HAS_HIT, 1);
}
PORT(0043ba80) { has_hit(); }
#define GORO_MAY_HIT 0x0043B990u
void may_hit(void) {
    if (step_now()) {
        if (!--R4) {
            process_return();
            return;
        }
    }
    frame_play();
    if (LEAVE) return;
    uint32_t r4 = R4, r5 = R5;
    R0 = R5;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = r5;
    R4 = r4;
    if (FLAGS & CARRY) has_hit();
    else process_sleep(1, GORO_MAY_HIT, 1);
}
PORT(0043b990) { may_hit(); }

/* He shouts, and a script has the rest. */
static void with_voice(uint32_t script) {
    R2 = 1530;
    play_numbered();
    fighter_ready();
    do_script(script);
}
static void ready_script(uint32_t script) { fighter_ready(); do_script(script); }
static void goro_punch(void) { with_voice(0x004E2B48u); }
static void goro_low_punch(void) { with_voice(0x004E2B58u); }
static void goro_sweep(void) { ready_script(0x004E2B28u); }
PORT(0043afe0) { goro_punch(); }
PORT(0043b1c0) { goro_low_punch(); }
PORT(0043aec0) { goro_sweep(); }
PORT(0043aea0) { ready_script(0x004E2AB8u); }
PORT(0043b2f0) { ready_script(0x004E2B68u); }
PORT(0043b370) {                           /* 0x409: he leaps up, out of sight */
    R2 = 1615;
    play_numbered();
    doing(1033);
    fighter_ready();
    do_script(0x004E2BA0u);
}
PORT(0043b360) { R4 = 0x2001A; do_move(); }

/* What those scripts go on in: a few pictures that can hit, back again, and the next thought. */
static void hit_and_back(uint32_t routine, uint32_t pictures, uint32_t blow, uint32_t first) {
    uint32_t step = step_now();
    if (step == first) {
        R4 = pictures;
        R5 = blow;
        process_call(may_hit, routine, first + 1);
    } else if (step == first + 1) {
        process_call(play_from_next, routine, first + 2);
    } else {
        goro_thinks();
    }
}
PORT(0043aee0) { hit_and_back(0x0043AEE0u, 10, 31, 0); }
PORT(0043b010) { hit_and_back(0x0043B010u, 3, 32, 0); }
PORT(0043b1f0) { hit_and_back(0x0043B1F0u, 8, 33, 0); }
#define GORO_UPPERCUT 0x0043B690u
PORT(0043b690) {
    if (SELF->step) {
        hit_and_back(GORO_UPPERCUT, 5, 35, 1);
        return;
    }
    R2 = 1530;
    play_numbered();
    fighter_ready();
    if (LEAVE) return;
    animation_waits(GLOBAL(ref, 0x0054027Cu));
    R5 = 9;
    process_call(play_frames, GORO_UPPERCUT, 1);
}

static void run_and_low_punch(void) {
    if (step_now()) {
        goro_low_punch();
        return;
    }
    face_opponent();
    walk_up(0x0043B110u, 1, 1.5_f, 120);
}
PORT(0043b110) { run_and_low_punch(); }
PORT(0043a990) {
    if (step_now()) {
        goro_sweep();
        return;
    }
    process_forget_callers();
    run_up(0x0043A990u, 1, 2.0_f, 60);
}
PORT(0043aa40) {
    opponent_in_air();
    if (FLAGS & CARRY) goro_low_punch();
    else port_go_on(0x0042B6B0u);
}
PORT(0043b310) {                           /* after a leap at the opponent */
    F0 = apart;
    if (F0 > 1.5_f) goro_thinks();
    else if (random_chance(500)) throw_or_punch();
    else goro_punch();
}

/* A stamp on the ground: whoever stands on it falls. */
PORT(0043b830) {
    if (step_now()) {
        do_script(0x004E2C38u);
        return;
    }
    R2 = 1540;
    play_numbered();
    fighter_ready();
    if (LEAVE) return;
    F6 = 0.2_f;
    R4 = 0;
    AR4 = REF(0x004FF9A4u);
    process_call(blend_to, 0x0043B830u, 1);
}
static void after_stamp(void) { weapons_hop(); do_script(0x004E2C48u); }
PORT(0043b970) { after_stamp(); }
PORT(0043b910) {
    opponent_in_air();
    if (!(FLAGS & CARRY)) {
        F0 = 0.24_f;
        take_health();
        if (LEAVE) return;
        R0 = 136;
        opponent_reacts();
        if (LEAVE) return;
    }
    after_stamp();
}

/* He goes straight up, and comes down where the opponent stood. */
#define COMES_DOWN 0x0043B3C0u
static void missed_him(void) { weapons_hop(); do_script(0x004E2C20u); }
PORT(0043b670) { missed_him(); }
PORT(0043b3c0) {
    enum { TARGET_X = 11, TARGET_Z = 12 };
    uint32_t step = step_now();
    if (step == 0) {
        AR0 = SELF->opponent;
        const struct vector *his = &VIEW(struct object, AR0)->position;
        F0 = his->x;
        F1 = his->z;
        SELF->number[TARGET_X] = F0;
        SELF->number[TARGET_Z] = F1;
        F0 = OBJECT(AR6)->velocity.y = -0.22_f;
        process_sleep(1, COMES_DOWN, 1);
        return;
    }
    if (step == 1) {
        frame_run();
        if (LEAVE) return;
        F0 = OBJECT(AR6)->position.y;
        if (F0 > -3.8_f) {
            process_sleep(1, COMES_DOWN, 1);
            return;
        }
        AR0 = fighter_1_process;
        if (AR6 != fighter_1) AR0 = fighter_2_process;
        const struct process *mine = VIEW(struct process, AR0);
        F0 = mine->number[TARGET_X];
        F1 = mine->number[TARGET_Z];
        struct object *me = OBJECT(AR6);
        me->position.x = F0;
        me->position.z = F1;
        me->velocity.y = 0.1_f;
        me->position.y = -4.0_f;
        F0 = me->fall = 0.04_f;
    } else {
        F0 = OBJECT(AR6)->fall;
        if (F0 == 0.0_f) {                          /* he is down */
            missed_him();
            return;
        }
        R0 = 34;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            weapons_hop();
            F0 = 0.3_f;
            take_health();
            if (!LEAVE) do_script(0x004E2BB8u);
            return;
        }
    }
    process_sleep(1, COMES_DOWN, 2);
}
PORT(0043b5e0) {
    if (step_now()) {
        move_over();
        return;
    }
    R5 = 80;
    process_call(goro_waits, 0x0043B5E0u, 1);
}

/* ---- his answers --------------------------------------------------------------------------------------------------------------------- */

PORT(0043a980) { one_of(0x004E2A20u); }
static void from_far(void) { one_of(0x004E2C58u); }
PORT(0043bd40) { from_far(); }
static void block_or_from_far(void) {
    F0 = apart;
    if (2.0_f > F0) block_it();
    else from_far();
}
PORT(0043bc70) { block_or_from_far(); }
PORT(0043bd20) { block_or_from_far(); }
PORT(0043bc90) {
    if (!step_now()) {
        may_miss_it();
        if (!LEAVE) process_sleep(1, 0x0043BC90u, 1);
        return;
    }
    opponent_moves();
    if (!(FLAGS & CARRY)) {
        block_or_from_far();
        return;
    }
    F0 = apart;
    if (F0 > 4.0_f) from_far();
    else block_it();
}
PORT(0043bd50) {
    may_miss_it();
    if (!LEAVE) one_of(0x004E2C68u);
}
PORT(0043bd70) {
    may_miss_it();
    if (LEAVE) return;
    F0 = apart;
    if (F0 > 3.0_f) take_up_and_go_on();
    else block_it();
}
PORT(0043bda0) {
    F0 = apart;
    if (1.5_f > F0) throw_or_punch();
    else block_it();
}
