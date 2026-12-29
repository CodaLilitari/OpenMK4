/* What the start button does, and how a move is found by the buttons that were pressed before.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* Goes on in the routine for what the game is doing at the moment. */
static void by_phase(uint32_t routines) {
    R0 = game_phase;
    AR0 = VIEW(uint32_t, REF(routines))[game_phase];
    port_go_on(AR0);
}
PORT(0048e700) { by_phase(c->argument[0]); }
static void only_if(uint32_t human, uint32_t routines) {       /* he plays */
    R0 = human;
    if (human) by_phase(routines);
    else process_end();
}
PORT(0048e6a0) { only_if(first_human, c->argument[0]); }
PORT(0048e6d0) { only_if(second_human, c->argument[0]); }

/* Endurance can reserve one side, and the demonstration plays itself. */
static void start_button(int other, uint32_t handlers) {
    int reserved = is_endurance && !is_versus_endurance &&
                   (int8_t)active_player == other;
    if (reserved || is_series) {
        process_end();
        return;
    }
    by_phase(handlers);
}
PORT(0045d5d0) { start_button(2, 0x004E7030u); }
PORT(0045d860) { start_button(1, 0x004E7068u); }

static void at_selection(uint32_t join) {
    port_call(join);
    if (!LEAVE) process_end();
}
PORT(0045d830) { at_selection(0x0049F8F0u); }
PORT(0045d8b0) { at_selection(0x0049F970u); }

/* Back to the start of a two-player game. Preserve the game's two entry
 * steps into the next arena, including the direct one after a fade. */
static void restart_match(void) {
    switch (step_now()) {
    case 0:
        process_kill_all_of(0x4000);
        game_phase = 0;
        *EDIT(uint32_t, AR0) = 0;
        first_human = second_human = R0 = 0;
        process_kill_others();
        R2 = 4;
        play_numbered();
        if (LEAVE) return;
        R1 = 10;
        process_call(screen_gets_dark, 0x0045D670u, 1);
        return;
    case 1:
        first_human = second_human = R0 = 2;
        scene_clear();
        process_call(shows_patience, 0x0045D670u, 2);
        return;
    case 2:
        models_go_from_menus();
        SELF->id = R0 = 0x1000;
        port_go_on(0x004200D0u);
        return;
    default:
        process_sleep(8, 0x0045D670u, 3);
        return;
    }
}

PORT(0045d670) { restart_match(); }

static void in_a_match(uint32_t human, ref side) {
    R0 = human;
    AR0 = side;
    if (human) process_end();
    else restart_match();
}
PORT(0045d610) { in_a_match(second_human, REF(0x00538680u)); }
PORT(0045d640) { in_a_match(first_human, REF(0x00538360u)); }

/* ---- rows of buttons -------------------------------------------------------------------------------------------- */

/* What a button may begin besides its usual blow. Each character has a list of these for each button, up to one with 0. */
struct row {
    uint32_t buttons;                              /* those before it, a byte each, the last one lowest; all ones: any */
    uint32_t unused;
    uint32_t move;                                 /* its number and the bit of its list (moves.cpp), and what has to be so: */
};
enum { TOWARD = 0xDD, AWAY = 0xAA };               /* the stick, as seen from where he stands: */
enum { STICK_LEFT = 3, STICK_RIGHT = 4 };
#define ROW_FRAMES(move)    ((move) >> 8 & 0xFFu)  /* so long may it all have taken, if it is not 0, */
#define ROW_IN_AIR          0x10u                  /* he need not be on the ground, */
#define ROW_BLOCKING        0x40u                  /* he may hold block (these two are in the upper half), */
#define ROW_CONDITION(move) ((move) >> 24)         /* and the routine with this number says yes (stances.cpp), if it is not 0 */
enum { IN_ANY_HEIGHT = 512 };                      /* of his state */

/* R7 is set if the opponent stands on his left. */
static void toward_him(void) { R3 = R7 ? STICK_LEFT : STICK_RIGHT; }
static void away_from_him(void) { R3 = R7 ? STICK_RIGHT : STICK_LEFT; }
PORT(0045e0a0) { toward_him(); }
PORT(0045e0c0) { away_from_him(); }

/* Are the buttons R0 his last ones? AR3 is his last button and AR4 when it was; both are left at the first of the row. */
static int row_pressed(void) {
    for (R2 = R0 >> 8; R2; R2 >>= 8) AR3++;
    for (;; AR4++) {
        R3 = R0 & 0xFF;
        if (R3 == TOWARD) toward_him();
        if (R3 == AWAY) away_from_him();
        R2 = *VIEW(uint32_t, AR3--);
        if (R3 != R2) return 0;
        R0 >>= 8;
        if (!R0) return 1;
    }
}
static int holds_block(void) {
    R1 = AR6 == fighter_1 ? 0x20 : 0x2000;
    R0 = ~input_1 & 0xFFFF;
    TESTED = R1 & R0;
    return TESTED != 0;
}
static int on_the_ground(void) {
    const struct object *he = OBJECT(AR6);
    R2 = he->state;
    TESTED = he->state & IN_ANY_HEIGHT;
    if (TESTED) return 1;
    F2 = he->ground;
    F3 = he->position.y;
    return F3 == F2;
}
/* The condition with the number R1: carry. */
static void condition_asked(void) {
    ref ar0 = AR0, ar3 = AR3;
    uint32_t r0 = R0;
    AR0 = *VIEW(uint32_t, in_table(0x004E7EA8u, R1));
    port_call(AR0);
    if (LEAVE) return;
    R0 = r0;
    AR3 = ar3;
    AR0 = ar0;
}
/* The first move on the list AR0 whose buttons he has pressed and that he may begin: R0, or 0. */
static void find_row(void) {
    for (;;) {
        const struct row *row = VIEW(struct row, AR0);
        ref next = AR0 + sizeof *row / 4;
        R0 = row->buttons;
        AR0++;
        if (!R0) return;
        R1 = row->unused;
        AR0++;
        int pressed = 1;
        if (R0 != 0xFFFFFFFFu) {
            pressed = row_pressed();
            if (pressed) {
                R1 = row->move >> 16;
                TESTED = R1 & ROW_BLOCKING;
                pressed = TESTED || !holds_block();
            }
        }
        AR0 = next;
        if (pressed) {
            R0 = row->move;
            R1 = ROW_FRAMES(R0);
            if (R1) {
                R2 = *VIEW(uint32_t, AR4);
                R3 = frames_passed - R2;
                if ((int32_t)R3 > (int32_t)R1) {   /* he took too long, and nothing else counts then */
                    R0 = 0;
                    return;
                }
            }
            R1 = R0 >> 16 & ROW_IN_AIR;
            if (R1 || on_the_ground()) {
                R2 = OBJECT(AR6)->state;
                TESTED = R2 & 1;
                if (!TESTED) TESTED = R2 & 4;
                if (TESTED) {
                    R0 = 0;
                    return;
                }
                R1 = ROW_CONDITION(R0);
                if (!R1) return;
                condition_asked();
                if (LEAVE || FLAGS & CARRY) return;
            }
        }
        AR3 = SELF->spare[5];                      /* from the beginning of his last buttons again */
        AR4 = SELF->spare[6];
    }
}
PORT(0045de50) { find_row(); }
static void find_again(void) {
    AR3 = SELF->spare[5];
    AR4 = SELF->spare[6];
    find_row();
}
PORT(0045e1d0) { find_again(); }
static void find_behind(void) {                    /* that was not it */
    AR0++;
    find_again();
}
PORT(0045e1c0) { find_behind(); }
PORT(0045e0f0) {
    condition_asked();
    if (LEAVE || FLAGS & CARRY) return;
    AR0--;
    find_behind();
}
PORT(0045e0e0) { port_go_on(0x0049CBB0u); }        /* process_end_self */

/* The list for character R3 at this address, for the button that a player has just pressed. R7 tells which way he looks. */
PORT(0045dd80) {
    if (!AR6) {
        port_go_on(0x0045E0E0u);
        return;
    }
    F0 = OBJECT(AR5)->position.x;
    F1 = OBJECT(AR6)->position.x;
    R2 = sides_swapped;
    if (sides_swapped) {
        R5 = R0;
        R0 = R1;
        R1 = R5;
    }
    R7 = F1 > F0;
    SELF->spare[5] = AR3;
    SELF->spare[6] = AR4;
    ref lists = REF(c->argument[0]);
    AR2 = lists + 15;
    AR0 = *VIEW(ref, by_character(c->argument[0], R3));
    find_row();
}
