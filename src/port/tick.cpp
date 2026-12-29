/* The game tick and the arcade scheduler. See process.cpp for how the slots are allocated and linked.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { SLOTS = 64, ENDED = -1, RUNS_DURING_PAUSE = 17 };
#define FIRST_SLOT    0x0053C2E8u
#define run_list      REGISTER(0x00528ABCu)
#define last_routine  REGISTER(0x00533C94u)

static void run_process(uint32_t address, struct process *p) {
    AR7 = REF(address);
    R4 = p->r4;
    R5 = p->r5;
    R6 = p->r6;
    R7 = p->r7;
    AR4 = p->ar4;
    AR5 = p->ar5;
    AR6 = p->ar6;
    last_routine = R0 = p->routine;
    p->running = (int32_t)p->routine;
    LEAVE = 0;
    port_call(p->routine);

    /* A yield is normal here. Only a slot which ended or was freed by its routine
     * skips the save. The process can have changed its entry point in the meantime. */
    if (!p->running || p->running == ENDED) return;
    struct process *self = SELF;
    p->running = (int32_t)self->routine;
    self->r4 = R4;
    self->r5 = R5;
    self->r6 = R6;
    self->r7 = R7;
    self->ar4 = AR4;
    self->ar5 = AR5;
    self->ar6 = AR6;
    self->wait = (int32_t)AR2;
    p->countdown = (int16_t)AR2;
}

/* Follow links as they stand AFTER each process. One started by another may get its first turn this frame. */
static void processes_run(void) {
    for (uint32_t at = run_list; at;) {
        struct process *p = &GLOBAL(struct process, at);
        if (!paused_by || paused_by == (uint32_t)p->running || p->tag == RUNS_DURING_PAUSE) {
            p->countdown = (int16_t)(p->countdown - 1);
            if (p->countdown <= 0) run_process(at, p);
            uint32_t next = p->next;
            if (p->running == ENDED) port_call_with(0x0041F710u, at);
            at = next;
        } else {
            at = p->next;
        }
    }
    LEAVE = 0;
}
PORT(0041f570) { processes_run(); }
PORT(0049cbd0) { processes_run(); }

/* ---- when the program begins -------------------------------------------------------------------------------------------- */

static void processes_cleared(void) {              /* no process runs yet */
    memset(&GLOBAL(uint32_t, FIRST_SLOT), 0, SLOTS * sizeof(struct process));
    run_list = 0;
}
PORT(0041f270) { processes_cleared(); }
PORT(0049cbe0) { processes_cleared(); }
static void stores_begin(void) {
    old_random = 0xFEDCBA98u;    /* the arcade's random numbers */
    REGISTER(0x0053FD3Cu) = R0 = 0x8A9DCBEFu;
    heap_init();
    processes_cleared();
    port_call(0x004051B0u);                        /* the stores of objects */
    if (!LEAVE) buttons_reset();
}
PORT(0048bbe0) { stores_begin(); }
PORT(0041fd10) {
    port_call(0x0041FD00u);
    difficulty = 2;
    processes_cleared();
    port_call(0x004335C0u);                        /* the best players, */
    if (!LEAVE) stores_begin();
    if (!LEAVE) port_call(0x00422290u);            /* no match */
    if (!LEAVE) port_call(0x004051E0u);            /* and the first frame */
    if (!LEAVE) port_go_on(0x00401340u);
}

/* One picture. */
static void picture(void) {
    port_call(0x004B9230u);
    if (!LEAVE) REGISTER(0x0053871Cu)++;
}
PORT(00405400) { picture(); }

/* ---- a frame ------------------------------------------------------------------------------------------------------------ */

enum { MASK_FIRST = 0x004A4120u, MASK_SECOND = 0x004A4140u };      /* what this player presses does not count */
static void mask_buttons(void) {
    if (paused_by) port_call(REGISTER(0x00541784u) == 2 ? MASK_FIRST : MASK_SECOND);
    if (is_ultimate == 1) port_call(active_player == 1 ? MASK_SECOND : MASK_FIRST);
    if (!practising || REGISTER(0x004F1234u) == 2) return;
    if (active_player == 1) port_call(MASK_SECOND);
    if (active_player == 2) port_call(MASK_FIRST);
}

/* While the byte is set, whoever is not higher than one gets a flag that tells the renderer so (guess: for his shadow). */
enum { NOT_HIGH = 0x1000 };
static void note_height(ref he, uint32_t kind) {
    if (!he) return;
    AR0 = he;
    struct object *it = OBJECT(he);
    if (it->kind != kind) return;
    if (kind <= 2) {                               /* one of the two who fight. What does the other one do? */
        ref other = kind == 1 ? fighter_2_process : fighter_1_process;
        if (!other || VIEW(struct process, other)->doing == 1281) return;
    }
    if (notes_height && it->position.y > -1.0_f) it->flags = R0 = it->flags | NOT_HIGH;
    else it->flags &= ~(uint32_t)NOT_HIGH;
}

/* A flash returns to neutral by an eighth of the distance each drawn frame. */
static void fade_glow(void) {
    for (uint32_t channel = 0; channel < 3; channel++) {
        uint16_t *level = &GLOBAL(uint16_t, 0x00AB2D04u + 4 * channel);
        *level = (uint16_t)(*level + ((0x8000 - *level) >> 3));
    }
}

/* The game's logic for one frame, and the picture unless the argument is set. */
PORT(0041fd70) {
    mask_buttons();
    if (!paused_by) {
        port_call(0x0045C5B0u);                    /* what the buttons start */
        if (LEAVE) return;
        frames_passed++;
        port_call(0x0045C810u);
        if (LEAVE) return;
    }
    port_call(0x004A1D20u);                        /* the buttons in the menus */
    if (LEAVE) return;
    processes_run();
    if (!paused_by) {
        R0 = fighter_1;
        if (R0) {
            port_call(0x00489230u);                /* how the two stand to each other */
            if (LEAVE) return;
        }
        port_call(0x004227A0u);                    /* the run meters */
        if (LEAVE) return;
        port_call(0x004051E0u);                    /* everything that moves by itself */
        if (LEAVE) return;
    }
    if (!c->argument[0]) {
        note_height(fighter_1, 1);
        note_height(fighter_2, 2);
        note_height(partner_1, 3);  /* the partners */
        note_height(partner_2, 4);
        picture();
        if (LEAVE) return;
        if (!paused_by) fade_glow();
    }
    if (paused_by == UINT32_MAX) paused_by = 0;
}
