/* The game's processes: the arcade's cooperative scheduler.
 *
 * Whatever goes on in the game is a process: a fighter's move, a flame, a menu. It has a routine, an id, a few
 * registers of its own and a small stack. Once a frame the scheduler runs them all in the order they were made. A
 * routine goes on from the step it stopped at, and stops by setting LEAVE.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { PROCESSES = 64, GUARD = 0x12345678, ENDED = -1 };

#define SLOTS      0x0053C2E8u
#define run_list   GLOBAL(uint32_t, 0x00528ABCu)   /* address of the first to run */

static const struct process *process_at(uint32_t address) { return &GLOBAL(const struct process, address); }
static struct process *process_edit(uint32_t address) { return &GLOBAL(struct process, address); }
static uint32_t slot(int i) { return SLOTS + (uint32_t)i * sizeof(struct process); }

/* ---- making and ending them -------------------------------------------------------------------- */

/* A new process at the end of the run list, with the id in R2 and its maker's AR4 to AR6 and R4 to R7. AR0 is the
 * process and carry and zero are clear, or AR0 is 0 and both are set when all the slots are taken. */
void process_create(uint32_t routine) {
    uint32_t last = run_list;
    while (last && process_at(last)->next) {
        last = process_at(last)->next;
    }
    int i = 0;
    while (process_at(slot(i))->running) {
        if (++i == PROCESSES) {
            AR0 = 0;
            FLAGS |= CARRY | ZERO;
            return;
        }
    }
    struct process *p = process_edit(slot(i));
    if (last) process_edit(last)->next = slot(i);
    else run_list = slot(i);
    p->next = 0;
    live_count++;

    AR0 = REF(slot(i));
    p->stack = R0 = AR0 + offsetof(struct process, stack_words) / 4;
    p->routine = AR2;
    p->running = (int32_t)routine;
    p->id = p->tag = R2;
    p->wait = p->countdown = 0;
    p->r4 = R4;
    p->r5 = R5;
    p->r6 = R6;
    p->r7 = R7;
    p->ar4 = AR4;
    p->ar5 = AR5;
    p->ar6 = AR6;
    memset(p->local, 0, sizeof p->local);
    p->step = 0;
    p->guard = GUARD;
    FLAGS &= ~(uint32_t)(CARRY | ZERO);
}

/* Takes a process off the run list and frees its slot. */
static void process_free(uint32_t address) {
    struct process *p = process_edit(address);
    if (run_list == address) {
        run_list = p->next;
    } else {
        int before = 0;
        while (process_at(slot(before))->next != address) {
            if (++before == PROCESSES) return;
        }
        process_edit(slot(before))->next = p->next;
    }
    p->running = 0;
    p->next = 0;
    live_count--;
}

/* Ends process AR2, if it is one. */
static void process_kill(void) {
    if (process_at(ADDRESS(AR2))->running) process_free(ADDRESS(AR2));
}

/* The running process ends: the scheduler frees it when its routine has returned. */
void process_end_self(void) {
    if (!process_at(ADDRESS(AR7))->running) return;
    process_edit(ADDRESS(AR7))->running = ENDED;
    LEAVE = 1;
}

void process_end(void) {
    process_end_self();
    LEAVE = 1;
}

/* Ends every process but the running one. */
void process_kill_others(void) {
    for (int i = 0; i < PROCESSES; i++) {
        if (!process_at(slot(i))->running) continue;
        AR0 = REF(slot(i));
        if (AR0 != AR7) process_free(slot(i));
    }
}

/* Ends every process whose id is R0 in the bits of R1. AR0 and R2 are left with the last one looked at. */
static void process_kill_all(void) {
    R0 &= R1;
    for (int i = 0; i < PROCESSES; i++) {
        if (!process_at(slot(i))->running) continue;
        AR0 = REF(slot(i));
        R2 = process_at(slot(i))->id & R1;
        if (R2 == R0) process_free(slot(i));
    }
}

/* Process AR0 starts over with the routine in AR1, on the next frame. */
void process_restart(void) {
    if (!AR0) return;
    struct process *p = EDIT(struct process, AR0);
    p->routine = AR1;
    p->running = (int32_t)AR1;
    p->step = 0;
    p->wait = p->countdown = 1;
    p->stack = R0 = AR0 + offsetof(struct process, stack_words) / 4;
}

/* ---- finding them ------------------------------------------------------------------------------ */

/* The first process whose id is R0 in the bits of R1: AR0, with carry set. Carry is clear if there is none, and AR0
 * and R2 are left with the last one looked at. */
static void process_find(void) {
    R0 &= R1;
    for (uint32_t at = run_list; at; at = process_at(at)->next) {
        if (!process_at(at)->running) continue;
        AR0 = REF(at);
        R2 = process_at(at)->id & R1;
        if (R2 == R0) {
            set_flag(CARRY, 1);
            return;
        }
    }
    set_flag(CARRY, 0);
}

/* The first process whose id is R0 & R1: AR0, with carry set and zero clear, or AR0 = 0 and the other way round. */
void process_find_exact(void) {
    R0 &= R1;
    uint32_t found = 0;
    for (uint32_t at = run_list; at && !found; at = process_at(at)->next) {
        if (process_at(at)->running && process_at(at)->id == R0) found = REF(at);
    }
    AR0 = found;
    set_flag(CARRY, found != 0);
    set_flag(ZERO, found == 0);
}

/* ---- in one call ------------------------------------------------------------------------------- */

/* The game reaches the routines above through a second set of entry points. */
static void through(void (*routine)(void)) {
    routine();
}

void process_start(uint32_t routine, uint32_t id) {
    AR2 = routine;
    R2 = id;
    process_create(routine);
}

/* Starts a process in place of any that has its id. R0 to R2 are kept; zero is set if there was no room. */
void process_replace(uint32_t routine, uint32_t id) {
    uint32_t r0 = R0, r1 = R1, r2 = R2;
    for (;;) {
        R0 = id;
        R1 = 0xFFFF;
        through(process_find);
        if (!(FLAGS & CARRY)) break;
        AR2 = AR0;
        through(process_kill);
    }
    process_start(routine, id);
    R0 = r0;
    R1 = r1;
    R2 = r2;
    set_flag(ZERO, AR0 == 0);
}

/* Starts a process unless there is one with its id already. */
void process_start_once(uint32_t routine, uint32_t id) {
    R0 = id;
    R1 = 0xFFFF;
    through(process_find);
    if (!(FLAGS & CARRY)) process_start(routine, id);
}

/* The process with an id: AR0, with zero set if there is none. */
void process_find_id(uint32_t id) {
    R0 = id;
    R1 = 0xFFFFFFFFu;
    through(process_find_exact);
}
void process_start_as_this(uint32_t routine) {      /* with the running one's id */
    AR2 = routine;
    R2 = SELF->id;
    process_create(routine);
}
void process_kill_like(uint32_t id, uint32_t mask) {       /* every one whose id has these bits */
    R0 = id;
    R1 = mask;
    through(process_kill_all);
}
void process_kill_id(uint32_t id) { process_kill_like(id, 0xFFFFFFFFu); }

/* ---- the running process's stack ----------------------------------------------------------------- */

void process_push(uint32_t value) {
    struct process *self = EDIT(struct process, AR7);
    *EDIT(uint32_t, self->stack) = value;
    AR0 = ++self->stack;
}

static uint32_t process_pop(void) {
    struct process *self = EDIT(struct process, AR7);
    AR0 = --self->stack;
    return *VIEW(uint32_t, AR0);
}

/* ---- where they stand in the game ---------------------------------------------------------------- */

PORT(0041f290) { process_create(c->argument[0]); }
PORT(0041f710)  { process_free(c->argument[0]); }
PORT(0041f7d0) { process_kill_others(); }
PORT(0041f810)  { process_kill(); }
PORT(0041f830)   { process_end(); }
PORT(0041f840)   { process_end_self(); }
PORT(0041f870) { process_find(); }
PORT(0041f8f0) { process_find_exact(); }
PORT(0041fa50)   { process_restart(); }
PORT(0041fb10) { process_replace(c->argument[0], c->argument[1]); }
PORT(0041fc50) { process_kill_all(); }

PORT(0049cb30) { process_start(c->argument[0], c->argument[1]); }
PORT(0049cb50) { process_create(AR2); }
PORT(0049cb60) { through(process_find); }
void process_stop(void) { through(process_kill); }
PORT(0049cb70)  { process_stop(); }
PORT(0049cb80) { process_find_id(R0); }
PORT(0049cb90) { through(process_find_exact); }
PORT(0049cba0)   { through(process_end_self); }
PORT(0049cbb0)   { through(process_end_self); }
PORT(0049cbc0)   { through(process_restart); }
/* The same with a routine whose address stands somewhere. */
void process_restart_from(uint32_t where) {
    AR3 = REF(where);
    AR1 = *VIEW(uint32_t, AR3++);
    process_restart();
}
PORT(0048e670)   { process_restart_from(c->argument[0]); }
PORT(0049cbf0) { through(process_kill_all); }

/* The one with an id, but R0 and R1 stay: carry says whether there is one. */
void process_look_for(uint32_t id) {
    uint32_t r0 = R0, r1 = R1;
    R0 = id;
    R1 = 0xFFFF;
    through(process_find);
    R0 = r0;
    R1 = r1;
}
PORT(00404b10) { process_look_for(c->argument[0]); }
/* From the process AR0 on, one with the id R0 that belongs to the object AR6: carry, or zero and AR0 is 0. */
static void process_find_own(void) {
    for (uint32_t at = ADDRESS(AR0); at; at = process_at(at)->next) {
        if (process_at(at)->running) {
            AR0 = REF(at);
            R2 = process_at(at)->id;
            if (R2 == R0 && process_at(at)->ar6 == AR6) {
                FLAGS = (FLAGS | CARRY) & ~(uint32_t)ZERO;
                return;
            }
        }
    }
    AR0 = 0;
    FLAGS = (FLAGS & ~(uint32_t)CARRY) | ZERO;
}
PORT(0041f9c0) { process_find_own(); }
PORT(0049cc00) { R0 = R0 & R1; process_find_own(); }
void process_kill_own(uint32_t id) {
    ref ar0 = AR0;
    R2 = id;
    process_find_id(id);
    while (!(FLAGS & ZERO)) {
        if (EDIT(struct process, AR0)->ar6 == AR6) {
            AR2 = AR0;
            through(process_kill);
            process_find_id(id);
            continue;
        }
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        R1 = 0xFFFFFFFFu;
        R0 = id;
        through(process_find_own);
    }
    AR0 = ar0;
}
#ifdef OMK4_APART
bool has_process(uint32_t id) {
    for (int i = 0; i < PROCESSES; i++) {
        const struct process *p = process_at(slot(i));
        if (p->running && p->id == id && p->ar6 == AR6) return true;
    }
    return false;
}
/* Each of the sparks round Raiden (effects_moves.cpp) has a process of its own, which moves it and gives it back in the end. But the limb that
 * it sits on can be gone before: with the changelings, two of them turn somebody round at the same moment, or he bursts just then. MK4.EXE goes on
 * with a part that is somebody else's by now, and stops soon. Here the process ends with its spark. */
void spark_gone(ref part) {
    enum { SPARK = 178 };
    for (int i = 0; i < PROCESSES; i++) {
        const struct process *p = process_at(slot(i));
        if (p->running && p->id == SPARK && p->ar5 == part && REF(slot(i)) != AR7) process_free(slot(i));
    }
}
#endif
PORT(0049cc20) { process_kill_own(R0); }
/* Ends every process with an id. */
void process_kill_all_of(uint32_t id) {
    uint32_t r1 = R1, ar0 = AR0, ar2 = AR2;
    for (;;) {
        R0 = id;
        R1 = 0xFFFF;
        through(process_find);
        if (!(FLAGS & CARRY)) break;
        AR2 = AR0;
        through(process_kill);
    }
    AR2 = ar2;
    AR0 = ar0;
    R1 = r1;
}
PORT(00404a50) { process_kill_all_of(c->argument[0]); }

/* The running process forgets where it was to return to. */
void process_forget_callers(void) {
    R0 = SELF->stack = AR7 + offsetof(struct process, stack_words) / 4;
}
PORT(0048e4c0) { process_forget_callers(); }
PORT(0041f550) { c->result = SELF->tag = c->argument[0]; }

/* Its registers go on its own stack, and come back. */
void registers_aside(void) {
    const uint32_t kept[] = {R0, R1, R2, R3, R4, R5, AR1, AR2, AR3, IR0, IR1};
    for (unsigned i = 0; i < sizeof kept / 4; i++) process_push(kept[i]);
}
PORT(004266c0) { registers_aside(); }
void registers_back(void) {
    IR1 = process_pop();
    IR0 = process_pop();
    AR3 = process_pop();
    AR2 = process_pop();
    AR1 = process_pop();
    R5 = process_pop();
    R4 = process_pop();
    R3 = process_pop();
    R2 = process_pop();
    R1 = process_pop();
    R0 = process_pop();
}
PORT(00426770) { registers_back(); }

/* AR1 goes on the process's stack and the others on the arcade's, around a routine that makes an object. Whatever that
 * one leaves on the arcade's stack stays there. Zero is set if there is no object in AR0. */
static void keep_ar1(void) {
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = AR1;
    SELF->stack = ++AR0;
}
static void give_ar1_back(void) {
    AR1 = *VIEW(uint32_t, --SELF->stack);
    set_flag(ZERO, !AR0);
}
void put_aside_too(void) {
    keep_ar1();
    stack_push(R1);
    stack_push(R3);
    stack_push(R4);
}
PORT(00427460) { put_aside_too(); }
void take_back_too(void) {
    uint32_t left = stack_pop();
    R4 = stack_pop();
    R3 = stack_pop();
    R1 = stack_pop();
    stack_push(left);
    give_ar1_back();
}
PORT(004274e0) { take_back_too(); }
void put_aside_for_text(void) {
    keep_ar1();
    stack_push(R0);
    stack_push(R1);
    stack_push(R2);
    stack_push(R3);
    stack_push(R4);
    stack_push(R6);
}
PORT(004275b0) { put_aside_for_text(); }
void take_back_after_text(void) {
    R6 = stack_pop();
    R4 = stack_pop();
    R3 = stack_pop();
    R2 = stack_pop();
    R1 = stack_pop();
    R0 = stack_pop();
    give_ar1_back();
}
PORT(00427680) { take_back_after_text(); }

/* The process goes back to where it was called from: a step in the top byte, and the routine. */
void process_return(void) {
    struct process *self = SELF;
    AR0 = --self->stack;
    uint32_t back = *VIEW(uint32_t, AR0);
    self->step = back >> 24;
    R0 = back & 0xFFFFFF;
    port_go_on(R0);
}
PORT(0041f780) { process_return(); }
PORT(00404c70) { process_start_once(c->argument[0], c->argument[1]); }

PORT(00404ef0) { process_start_as_this(c->argument[0]); }

PORT(00404b90) { process_push(c->argument[0]); }
PORT(00404bd0) { c->result = process_pop(); }
PORT(00404c00) { process_push(c->argument[0]); }
PORT(00404c40) { c->result = process_pop(); }
