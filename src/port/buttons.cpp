/* What the players press.
 *
 * Once a frame the arcade's three input ports are compared with how they were. A button that goes down puts a process into
 * a queue, and so do some when they come up. At the end of the frame's work the processes in the queue are started. What
 * such a process does depends on the phase of the game: in a fight it looks for a move that ends with the button, and
 * notes the button in the player's history. The histories are how moves are recognised.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* The numbers of the buttons in the histories. */
enum { UP = 1, DOWN, LEFT, RIGHT, HIGH_PUNCH, LOW_PUNCH, BLOCK, HIGH_KICK, LOW_KICK, RUN };

/* ---- the queue ------------------------------------------------------------------------------------------------ */

enum { QUEUE = REF(0x00538438u), QUEUE_LIMIT = REF(0x00538488u) };                  /* a ring of 20 routines */
#define queue_end   GLOBAL(ref, 0x00538270u)
#define queue_first GLOBAL(ref, 0x0053829Cu)

struct watched { uint32_t button, routine; };      /* a button and the process it starts; the list ends with 0 */

/* A port has a 0 for a button that is down. It must have been up twice before it counts: the contacts bounce. */
static void watch_port(ref last, ref before, ref presses, ref releases, ref port) {
    AR0 = last;
    AR1 = before;
    AR2 = presses;
    AR3 = releases;
    AR6 = port;
    uint32_t now = R0 = *VIEW(uint32_t, port) & 0xFFFF, was = R6 = *VIEW(uint32_t, last);
    R2 = *VIEW(uint32_t, before);
    *EDIT(uint32_t, last) = now;
    *EDIT(uint32_t, before) = was;
    uint32_t changed = R1 = was ^ now;
    if (!changed) return;
    R4 = ~now;
    R5 = R4 & changed;
    if (R5) {
        R6 = R2 & was;
        R5 &= R6;
    } else {
        AR2 = releases;
        R5 = changed;
    }
    ref to = queue_end;
    for (AR1 = AR2;; AR1 += sizeof(struct watched) / 4) {
        const struct watched *w = VIEW(struct watched, AR1);
        R0 = w->button;
        if (!w->button) break;
        R1 = R5 & w->button;
        if (!R1) {
            continue;
        }
        AR3 = w->routine;
        *EDIT(uint32_t, to) = AR3;
        AR4 = QUEUE_LIMIT;
        if (++to == QUEUE_LIMIT) to = QUEUE;
        if (R5 == w->button) break;                /* there is no other */
    }
    queue_end = AR5 = to;
}
PORT(0045c6b0) { watch_port(AR0, AR1, AR2, AR3, AR6); }
/* Of the first port's buttons nobody cares when one comes up, unless Gold's Mileena may be there (roster.h): her high punch does something
 * then. */
static ref when_let_go(void) {
#ifdef OMK4_APART
    if (roster_there) {
        static constexpr struct watched high_punches[] = {{0x10, 0x000E1740}, {0x1000, 0x000E1760}, {0, 0}};
        memcpy(PLACE(GOLDS_BUTTONS), high_punches, sizeof high_punches);
        return REF(GOLDS_BUTTONS);
    }
#endif
    return REF(0x005408C8u);
}
PORT(0045c5b0) {
    watch_port(REF(0x00538420u), REF(0x00538424u), REF(0x004E7250u), when_let_go(), REF(0x004D30A4u));
    watch_port(REF(0x00538428u), REF(0x0053842Cu), REF(0x004E72C8u), REF(0x004E7300u), REF(0x004D30A8u));
    watch_port(REF(0x00538430u), REF(0x00538434u), REF(0x004E7318u), REF(0x005408CCu), REF(0x004D30B0u));
}

/* Starts what is in the queue. */
static void queue_done(void) { queue_first = AR1; }
static void queue_run(void) {
    for (;;) {
        AR4 = queue_end;
        if (AR4 == AR1) break;
        AR2 = *VIEW(uint32_t, AR1);
        R2 = 17;
        process_create(AR2);
        *EDIT(uint32_t, AR1) = R0 = 0;
        if (++AR1 == AR3) AR1 = QUEUE;
    }
    queue_done();
}
PORT(0045c8c0) { queue_done(); }
PORT(0045c830) { queue_run(); }
PORT(0045c810) {
    AR1 = queue_first;
    AR3 = QUEUE_LIMIT;
    queue_run();
}

/* ---- the histories ---------------------------------------------------------------------------------------------- */

/* The last eight buttons and when each was pressed, the newest first. A player has one for the stick and one for the
 * other buttons. */
enum { ALL = 8 };
struct history { ref buttons, times; };
static constexpr history STICK_1 = {REF(0x00528A98u), REF(0x00538220u)}, STICK_2 = {REF(0x0053FD80u), REF(0x00538278u)},
                         HANDS_1 = {REF(0x005382B0u), REF(0x005381D8u)}, HANDS_2 = {REF(0x005386D0u), REF(0x00535FC8u)};

static void history_shift(ref list, uint32_t newest) {
    AR3 = list;
    R2 = newest;
    uint32_t *words = EDIT(uint32_t, list);
    for (int i = ALL - 1; i; i--) words[i] = words[i - 1];
    words[0] = newest;
    R1 = words[1];
}
PORT(0045d9a0) { history_shift(AR3, R2); }

/* Notes a button, and the process is done. */
static void note_press(history of, uint32_t button) {
    AR0 = of.buttons;
    AR1 = of.times;
    R0 = button;
    history_shift(AR1, frames_passed);
    history_shift(AR0, button);
    process_end();
}

/* The same for button R0, with the two lists at AR0 and AR1. */
static void note_press_there(void) {
    uint32_t button = R0;
    history_shift(AR1, frames_passed);
    history_shift(AR0, button);
    process_end();
}
PORT(0045d950) { note_press_there(); }
PORT(0045d8d0) { note_press(STICK_1, R0); }
PORT(0045d910) { note_press(STICK_2, R0); }
PORT(0045d8f0) { note_press(HANDS_1, R0); }
PORT(0045d930) { note_press(HANDS_2, R0); }

/* No button was pressed, and nothing is in the queue. */
#define pressed_at(address) GLOBAL(uint32_t, address)  /* when each of the other buttons was pressed last */
void buttons_reset(void) {
    words_clear(0x00538420u, 27);
    static constexpr history all[] = {STICK_1, STICK_2, HANDS_1, HANDS_2};
    for (const history &h : all) {
        words_clear(ADDRESS(h.buttons), ALL);
        words_clear(ADDRESS(h.times), ALL);
    }
    static const uint32_t times[] = {0x00528A68u, 0x00528A04u, 0x0053FD7Cu, 0x00528A08u, 0x0053FDC0u,
                                     0x00528A38u, 0x0053FDBCu, 0x0053FD34u, 0x0053FDC4u, 0x0053FDA4u};
    for (unsigned i = 0; i < sizeof times / 4; i++) pressed_at(times[i]) = 0;
    AR0 = queue_end = queue_first = QUEUE;
    R0 = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < 6; i++) GLOBAL(uint32_t, 0x00538420u + 4 * i) = R0;
}
PORT(0045c8d0) { buttons_reset(); }

/* ---- a press, by the phase of the game ----------------------------------------------------------------------------- */

/* A button has a list with a word for each phase, which points at the routine to go on with. */
static void by_phase(uint32_t list) {
    R0 = game_phase;
    AR0 = *VIEW(uint32_t, REF(list) + R0);
    port_go_on(AR0);
}

/* Only the buttons of a side that a player has do something. */
static void press(uint32_t human, uint32_t list) {
    R0 = human;
    if (human) by_phase(list);
    else process_end();
}
static void press_1(uint32_t list) { press(first_human, list); }
static void press_2(uint32_t list) { press(second_human, list); }

PORT(0045c9f0) { press_1(0x004E6B50u); }                         /* up */
PORT(0045ca50) { press_1(0x004E6B88u); }                         /* down */
PORT(0045ca70) { press_1(0x004E6BC0u); }                         /* left */
PORT(0045ca90) { press_1(0x004E6BF8u); }                         /* right */
PORT(0045cab0) { press_1(0x004E6C30u); }                         /* high punch */
PORT(0045cb30) { press_1(0x004E6C68u); }                         /* low punch */
PORT(0045cbd0) { press_1(0x004E6CA0u); }                         /* block */
PORT(0045cc80) { press_1(0x004E6CD8u); }                         /* high kick */
PORT(0045ccf0) { press_1(0x004E6D10u); }                         /* low kick */
PORT(0045cd90) { press_1(0x004E6D48u); }                         /* and when it comes up */
PORT(0045ce30) { press_1(0x004E6DC8u); }                         /* run */
PORT(0045cec0) { press_2(0x004E6E00u); }                         /* the second player's, in the same order */
PORT(0045cf20) { press_2(0x004E6E38u); }
PORT(0045cf40) { press_2(0x004E6E70u); }
PORT(0045cf60) { press_2(0x004E6EA8u); }
PORT(0045cf80) { press_2(0x004E6EE0u); }
PORT(0045d000) { press_2(0x004E6F18u); }
PORT(0045d0a0) { press_2(0x004E6F50u); }
PORT(0045d440) { press_2(0x004E6F88u); }
PORT(0045d4b0) { press_2(0x004E6FC0u); }
PORT(0045cda0) { press_2(0x004E6D88u); }
PORT(0045d550) { press_2(0x004E6FF8u); }

/* ---- in a fight ------------------------------------------------------------------------------------------------------ */

/* Looks for a move of a player that ends with this button: R0 is the move, or 0. The list has those of each character. */
static void find_move_1(uint32_t list) {
    AR3 = STICK_1.buttons;
    AR4 = STICK_1.times;
    AR5 = fighter_2;
    AR6 = fighter_1;
    AR0 = fighter_1_process;
    R3 = VIEW(struct process, AR0)->character;
    port_call_with(0x0045DD80u, list);
}
static void find_move_2(uint32_t list) {
    AR3 = STICK_2.buttons;
    AR4 = STICK_2.times;
    AR5 = fighter_1;
    AR6 = fighter_2;
    AR0 = fighter_2_process;
    R3 = VIEW(struct process, AR0)->character;
    port_call_with(0x0045DD80u, list);
}
PORT(0045dcc0) { find_move_1(c->argument[0]); }
PORT(0045dd20) { find_move_2(c->argument[0]); }

/* The same for fighter AR2, who also stops if he is on the ground. */
static void fighter_interrupt(void) {
    uint32_t ar0 = AR0, ar1 = AR1, ar7 = AR7;
    AR6 = AR2;
    AR7 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    fighter_ready_kept();
    test_in_air(AR6);
    if (!(FLAGS & CARRY)) fighter_stop(AR6);
    AR7 = ar7;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0045db60) { fighter_interrupt(); }

/* Process AR0 of fighter AR2 starts over: with the move R0, or if that is 0 with entry R1 of the plain ones at AR1. */
#define DO_MOVE 0x0045F640u
static void begin_move(void) {
    R2 = OBJECT(AR2)->state;
    if (R0) {
        EDIT(struct process, AR0)->r4 = R0;
        AR1 = DO_MOVE;
        process_restart();
        return;
    }
    if (!AR1) return;
    AR1 = *VIEW(uint32_t, R1 + AR1);
    if (!AR1) return;
    fighter_interrupt();
    process_restart();
}
PORT(0045dae0) { begin_move(); }
PORT(0045dad0) { process_restart(); }

#define plain_moves_1 GLOBAL(ref, 0x00533DE8u)
#define plain_moves_2 GLOBAL(ref, 0x00538200u)
static void begin_move_1(void) {
    AR0 = fighter_1_process;
    AR2 = fighter_1;
    AR1 = plain_moves_1;
    begin_move();
}
static void begin_move_2(void) {
    AR0 = fighter_2_process;
    AR2 = fighter_2;
    AR1 = plain_moves_2;
    begin_move();
}
PORT(0045da70) { begin_move_1(); }
PORT(0045daa0) { begin_move_2(); }

/* The stick. Only up may end a move. */
PORT(0045ca00) {
    find_move_1(0x00540448u);
    if (LEAVE) return;
    if (R0) {
        R1 = 0;
        begin_move_1();
    }
    note_press(STICK_1, UP);
}
PORT(0045ced0) {
    find_move_2(0x005406D0u);
    if (LEAVE) return;
    if (R0) {
        R1 = 0;
        begin_move_2();
    }
    note_press(STICK_2, UP);
}
PORT(0045ca60) { note_press(STICK_1, DOWN); }
PORT(0045ca80) { note_press(STICK_1, LEFT); }
PORT(0045caa0) { note_press(STICK_1, RIGHT); }
PORT(0045cf30) { note_press(STICK_2, DOWN); }
PORT(0045cf50) { note_press(STICK_2, LEFT); }
PORT(0045cf70) { note_press(STICK_2, RIGHT); }

/* The other buttons end a move, or make a plain one. */
static void hit_1(uint32_t button, uint32_t plain, uint32_t list) {
    find_move_1(list);
    if (LEAVE) return;
    R1 = plain;
    begin_move_1();
    note_press(HANDS_1, button);
}
static void hit_2(uint32_t button, uint32_t plain, uint32_t list) {
    find_move_2(list);
    if (LEAVE) return;
    R1 = plain;
    begin_move_2();
    note_press(HANDS_2, button);
}
#define NOW(address) (pressed_at(address) = R3 = frames_passed)
PORT(0045cae0) { NOW(0x0053FDA4u); hit_1(HIGH_PUNCH, 0, 0x00540490u); }
PORT(0045cb40) { NOW(0x0053FDC4u); hit_1(LOW_PUNCH, 1, 0x005404D8u); }
PORT(0045cbe0) { NOW(0x0053FD34u); hit_1(BLOCK, 2, 0x00540520u); }
PORT(0045cc90) { hit_1(HIGH_KICK, 3, 0x00540568u); }
PORT(0045cd00) { NOW(0x0053FDBCu); hit_1(LOW_KICK, 4, 0x005405B0u); }
PORT(0045cf90) { NOW(0x0053FDC0u); hit_2(HIGH_PUNCH, 0, 0x00540718u); }
PORT(0045d010) { NOW(0x00528A08u); hit_2(LOW_PUNCH, 1, 0x00540760u); }
PORT(0045d3b0) { NOW(0x0053FD7Cu); hit_2(BLOCK, 2, 0x005407A8u); }
PORT(0045d450) { hit_2(HIGH_KICK, 3, 0x005407F0u); }
PORT(0045d4c0) { NOW(0x00528A04u); hit_2(LOW_KICK, 4, 0x00540838u); }

/* For run the time is noted after the search, so the search still sees the press before. */
PORT(0045ce40) {
    find_move_1(0x00540688u);
    if (LEAVE) return;
    pressed_at(0x00528A38u) = frames_passed;
    R1 = 5;
    begin_move_1();
    note_press(HANDS_1, RUN);
}
PORT(0045d560) {
    find_move_2(0x00540880u);
    if (LEAVE) return;
    pressed_at(0x00528A68u) = frames_passed;
    R1 = 5;
    begin_move_2();
    note_press(HANDS_2, RUN);
}

/* Low kick comes up: some moves are made by holding it for a while. */
static void let_go_1(uint32_t list) {
    find_move_1(list);
    if (LEAVE) return;
    if (R0) begin_move_1();
    process_end();
}
static void let_go_2(uint32_t list) {
    find_move_2(list);
    if (LEAVE) return;
    if (R0) begin_move_2();
    process_end();
}
PORT(0045cdb0) { let_go_1(0x005405F8u); }
PORT(0045cdf0) { let_go_2(0x00540640u); }
#ifdef OMK4_APART                                  /* and high punch, for those who are only in Gold (roster.h) */
enum : uint32_t { HIGH_PUNCH_ROWS = golds(0x8C3226A0) };
static bool may_let_go(uint32_t human, ref process) {
    if (human && game_phase == 4 && process && from_gold(VIEW(struct process, process)->character)) return true;
    process_end();
    return false;
}
PORT(000e1740) { if (may_let_go(first_human, fighter_1_process)) let_go_1(HIGH_PUNCH_ROWS); }
PORT(000e1760) { if (may_let_go(second_human, fighter_2_process)) let_go_2(HIGH_PUNCH_ROWS); }
#endif

/* Two more buttons on the third port: a move he can make once in two seconds, when he stands on the ground and is free
 * to. */
enum { FIGHTING = 4 };                             /* the phase of the game */
static void trigger(ref fighter, ref process, uint32_t human, uint32_t which, uint32_t say, uint32_t last) {
    if (human && game_phase == FIGHTING) {
        AR6 = fighter;
        test_in_air(AR0 = AR6);
        if (!(FLAGS & CARRY)) {
            R2 = OBJECT(fighter)->state;
            if (!(R2 & 1) && !(R2 & 4) && (int32_t)GLOBAL(uint32_t, last) < (int32_t)(frames_passed - 120)) {
                AR0 = process;
                EDIT(struct process, AR0)->r4 = 0x1D01000F;
                AR1 = DO_MOVE;
                process_restart();
                GLOBAL(uint32_t, say) = which;
                GLOBAL(uint32_t, last) = frames_passed;
            }
        }
    }
    process_end();
}
PORT(0045d0b0) { trigger(fighter_1, fighter_1_process, first_human, 1, 0x00541804u, 0x0054180Cu); }
PORT(0045d170) { trigger(fighter_1, fighter_1_process, first_human, 2, 0x00541804u, 0x0054180Cu); }
PORT(0045d230) { trigger(fighter_2, fighter_2_process, second_human, 1, 0x00541808u, 0x00541810u); }
PORT(0045d2f0) { trigger(fighter_2, fighter_2_process, second_human, 2, 0x00541808u, 0x00541810u); }

/* ---- in the other phases ------------------------------------------------------------------------------------------------ */

/* Any of these does the same on the selection screen. */
static void on_selection(uint32_t routine) {
    port_call(routine);
    if (!LEAVE) process_end();
}
PORT(0045cac0) { on_selection(0x0049FB60u); }
PORT(0045cb90) { on_selection(0x0049FB60u); }
PORT(0045cc30) { on_selection(0x0049FB60u); }
PORT(0045ccd0) { on_selection(0x0049FB60u); }
PORT(0045cd50) { on_selection(0x0049FB60u); }
PORT(0045ce90) { on_selection(0x0049FB60u); }
PORT(0045cfe0) { on_selection(0x0049FD40u); }
PORT(0045d060) { on_selection(0x0049FD40u); }
PORT(0045d400) { on_selection(0x0049FD40u); }
PORT(0045d490) { on_selection(0x0049FD40u); }
PORT(0045d510) { on_selection(0x0049FD40u); }
PORT(0045d5b0) { on_selection(0x0049FD40u); }

/* The icons before a match between two players, which turn with the punches, kicks and block. */
PORT(0045cbb0) { on_selection(0x004926D0u); }
PORT(0045cc50) { on_selection(0x00492720u); }
PORT(0045cd70) { on_selection(0x00492770u); }
PORT(0045d080) { on_selection(0x004927C0u); }
PORT(0045d420) { on_selection(0x00492810u); }
PORT(0045d530) { on_selection(0x00492860u); }

/* And nothing at all. */
static void press_ignored(void) { process_end(); }
PORT(0045cc70) { press_ignored(); }
PORT(0045ceb0) { press_ignored(); }
PORT(0045d820) { press_ignored(); }
PORT(0045d850) { press_ignored(); }
PORT(0045d8a0) { press_ignored(); }
