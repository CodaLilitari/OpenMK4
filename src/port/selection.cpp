/* The process of choosing the characters, its clock, and what the buttons do.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "choosing.h"
#include "roster.h"

enum { SELECTION = 0x0049DE90u, COUNTDOWN = 0x0049E480u, TILE_TURNS = 0x004A0AF0u, KEYS_REPEAT = 0x00427770u, LADDER = 0x00461C90u, TITLE = 0x004200B0u };
enum { TIMER = 593, REPEATS = 610, GAME = 0x1000 };            /* ids of processes */
#define goro_is_taken GLOBAL(uint8_t, 0x005416A8u)

/* ---- the process -------------------------------------------------------------------------------------------------------------- */

static void to_the_ladder(void) {
    if (is_endurance && is_ultimate && endurance_begins) {
        rung = 0;
        tower_chosen = 4;
        if (active_player == 1) character_2 = 0;
        else character_1 = 0;
    }
    process_call(LADDER, SELECTION, 4);
}
static void board_opens(void) {
    goro_is_taken = 0;
    models_go(6);
    models_go(2);
    models_go(4);
    banks_read(30, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    somebody_plays();
    if (!(FLAGS & CARRY)) first_human = R0 = PLAYS;
    selection_begins();
    if (LEAVE) return;
    both_choose_again();
    if (rung && first_human != STILL_CHOOSES) {
        R0 = second_human;
        if (second_human != STILL_CHOOSES) {
            to_the_ladder();
            return;
        }
    }
    game_phase = 3;
    for (uint32_t side = 0; side < 2; side++) meat_stays_here(side);
    GLOBAL(uint32_t, sides[0].not_yet) = GLOBAL(uint32_t, sides[1].not_yet) = 0;
    GLOBAL(uint32_t, 0x00533DC4u) = R0 = 0;
    play_sound(GLOBAL(int16_t, 0x004E0868u));
    board_makes();
    if (!LEAVE) process_call(camera_comes, SELECTION, 1);
}
void characters_chosen(void) {
    switch (step_now()) {
    case 0:
        board_opens();
        return;
    case 1:
        process_start(COUNTDOWN, TIMER);
        AR6 = REF(0x004F09C0u);                    /* what each direction does */
        process_start(KEYS_REPEAT, REPEATS);
        process_sleep(1, SELECTION, 2);
        return;
    case 2:
        play_this(71);
        if (!LEAVE) process_sleep(1, SELECTION, 3);
        return;
    case 3:
        process_start_once(COUNTDOWN, TIMER);
        all_have_chosen();
        if (!(FLAGS & CARRY)) {
            process_sleep(1, SELECTION, 3);
            return;
        }
        both_are_players();
        if (!(FLAGS & CARRY)) {
            to_the_ladder();
            return;
        }
        break;
    }
    scene_clear();
    if (!LEAVE) process_return();
}
PORT(0049de90) { characters_chosen(); }

/* There are some seconds more while a box still draws somebody. If nobody plays when the time is up, the game is over. */
PORT(0049e480) {
    if (!step_now()) {
        seconds_left = 20;
        R0 = in_pairs;
        if (in_pairs) seconds_left = R0 = 25;
    } else if (!(seconds_left = R0 = seconds_left - 1)) {
        static const uint16_t busy[] = {DRAWS, DRAWS + 1, TAKES_TURNS, TAKES_TURNS + 1};
        seconds_left = R0 = 5;
        int over = 1;
        for (uint32_t id : busy) {
            process_look_for(id);
            if (FLAGS & CARRY) {
                over = 0;
                break;
            }
        }
        if (over) {
            process_start(0x0049E600u, TIME_IS_UP);
            process_start(0x0049E6F0u, TIME_IS_UP + 1);
            R0 = first_human;
            if (!first_human) R0 = second_human;
            if (R0) {
                process_end();
                return;
            }
            scene_clear();
            if (LEAVE) return;
            SELF->id = R0 = GAME;
            port_go_on(TITLE);
            return;
        }
    }
    process_sleep(60, COUNTDOWN, 1);
}

/* ---- the frames ------------------------------------------------------------------------------------------------------------------ */

/* 0 if there was no room for the first one: then there is no second either. */
static int frame_shown(uint32_t side) {
    R0 = side ? second_human : first_human;
    if (R0 != STILL_CHOOSES) return 1;
    process_look_for(CONFIRMS + side);
    if (FLAGS & CARRY) return 1;
    object_free_kind(FRAME_1 + side);
    if (side) next_frame_2();
    else next_frame_1();
    if (LEAVE) return 0;
    if (side) R0 = hidden_2;
    if (side ? hidden_2 : hidden_1) return 1;
    R0 = side;
    R1 = 0;
    frame_of();
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return 0;
    OBJECT(AR0)->kind = R0 = FRAME_1 + side;
    AR1 = AR0;
    list_append(world_objects, AR0);
    R0 = side ? place_2 : place_1;
    put_at_place();
    frame_fits(side ? place_2 : place_1);
    process_start_once(0x0049EE20u, BLINKS + side);
    return 1;
}
void frames_show(void) {
    ref ar0 = AR0, ar1 = AR1;
    if (frame_shown(0)) frame_shown(1);
    if (LEAVE) return;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0049e7d0) { frames_show(); }

static void frame_moves(uint32_t side, uint32_t where_to) {
    R0 = side ? state_2 : state_1;
    if (R0 != CHOOSING) {
        process_end();
        return;
    }
    IR0 = side;
    port_go_on(where_to);
}
PORT(0049f180) { frame_moves(0, 0x0049F1E0u); }
PORT(0049f1b0) { frame_moves(1, 0x0049F1E0u); }
PORT(0049f330) { frame_moves(0, 0x0049F390u); }
PORT(0049f360) { frame_moves(1, 0x0049F390u); }
PORT(0049f4c0) { frame_moves(0, 0x0049F520u); }
PORT(0049f4f0) { frame_moves(1, 0x0049F520u); }
PORT(0049f630) { frame_moves(0, 0x0049F690u); }
PORT(0049f660) { frame_moves(1, 0x0049F690u); }

/* ---- the button --------------------------------------------------------------------------------------------------------------------- */

/* The arcade compared the buttons with some of the portrait here before it let a player see another costume. Whatever comes
 * out, carry is set in the end. */
static void may_turn_tile(void) {
    uint32_t r1 = R1, r3 = R3;
    if ((int32_t)--R3 < 0) {                       /* and in this case two words stay on the stack */
        stack_push(r1);
        stack_push(r3);
    } else {
        R5 = 0xFFFF;
        R0 = R0 << 16 | (R1 & 0xFFFF);
        AR0 = 5 * R3 + GLOBAL(ref, 0x0053FF44u);
        R3 = r3;
        R1 = r1;
    }
    set_flag(CARRY, 1);
}
PORT(004a09b0) { may_turn_tile(); }

static void tile_turns(uint32_t side) {
    may_turn_tile();
    process_look_for(TURNS_TILE + !side);
    if (FLAGS & CARRY && R3 == (side ? place_1 : place_2)) return;     /* the other one is turning it */
    R0 = side;
    not_yet_had();
    R5 = R3;
    process_start_once(TILE_TURNS, TURNS_TILE + side);
}
static void box_chosen(uint32_t side) {
    if (R3 == HIDDEN_ONE) {
        hidden_ones();
        return;
    }
    if (R3 != RANDOM_ONE && R3 != ALL_IN_TURN) return;
    AR4 = side;
    if (R3 == ALL_IN_TURN) play_sound(SOUND_CHOSEN(side));
    process_start_once(R3 == RANDOM_ONE ? 0x004A0DB0u : 0x004A10C0u, (R3 == RANDOM_ONE ? DRAWS : TAKES_TURNS) + side);
    (side ? state_2 : state_1) = R0 = CHOSEN;
}
/* With the start button held a tile shows its other side instead, unless the time is up. */
void player_chooses(uint32_t side) {
    is_choosing();
    if (!(FLAGS & CARRY)) return;
    R0 = side ? second_human : first_human;
    if (R0 != STILL_CHOOSES) return;
    R0 = side ? state_2 : state_1;
    if (R0 != CHOOSING) return;
    R4 = side;
    R3 = side ? place_2 : place_1;
    if (is_box(R3)) {
        box_chosen(side);
        return;
    }
    process_look_for(TIME_IS_UP + side);
    if (!(FLAGS & CARRY)) {
        read_buttons();
        TESTED = R2 & (side ? 0x20 : 4);
        if (TESTED) {
            tile_turns(side);
            return;
        }
    }
    (side ? state_2 : state_1) = R0 = CHOSEN;
    process_start_once(sides[side].confirms, CONFIRMS + side);
    frames_show();
    if (LEAVE) return;
    process_kill_all_of(BLINKS + side);
    play_sound(SOUND_CHOSEN(side));
}
PORT(0049fb60) { player_chooses(0); }
PORT(0049fd40) { player_chooses(1); }

/* Character R3 it is, or somebody hidden: with two buttons held, Shinnok's portrait is Goro's, for one of the two, and
 * Reiko's is Noob Saibot's. Smoke's is that of the man he was (ours.cpp). */
void choice_counts(uint32_t side) {
    uint32_t &who = side ? character_2 : character_1;
    who = R3;
    if ((side ? hidden_2 : hidden_1) && !(GLOBAL(uint32_t, 0x004D30A4u) & (side ? 0x2000 : 0x20)) &&
        !(GLOBAL(uint32_t, 0x004D30A8u) & (side ? 0x40 : 4))) {
        if (goro_is_open && who == SHINNOK && !goro_is_taken) {
            goro_is_taken = 1;
            who = GORO;
        }
        if (reiko_has_won && noob_is_known && who == REIKO) who = NOOB_SAIBOT;
        if (is_ours(who) && who == SMOKE) who = HUMAN_SMOKE;
    }
    choice_settles(side);
}
PORT(004a0180) { choice_counts(0); }
PORT(004a0490) { choice_counts(1); }

/* The tile turns to its other side, waits and turns back: another costume. A pair's second wears the same as the first. */
PORT(004a0af0) {
    const fixed speed = 0.09817_f;                 /* half a turn in 32 frames */
    switch (step_now()) {
    case 0:
        R3 = R5;
        object_find_kind(BOARD);
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        registers_push();
        play_from_list(SOUNDS_2, R0 = 38);
        if (LEAVE) return;
        registers_pop();
        AR6 = AR0;
        R0 = is_on_wing(R3) ? wing_tile(R3) : R3;
        motion_with(R0);
        MOTION(AR1)->flags = is_on_wing(R3) ? SIZED | TURNS : TURNS;
        AR6 = AR1;
        MOTION(AR6)->spin.y = F0 = speed;
        process_sleep(32, TILE_TURNS, 1);
        return;
    case 1:
        MOTION(AR6)->spin.y = F0 = 0.0_f;
        costume_shows(SELF->id != TURNS_TILE, !(SELF->id != TURNS_TILE ? is_second_2 : is_second_1));
        process_sleep(20, TILE_TURNS, 2);
        return;
    case 2:
        MOTION(AR6)->spin.y = F0 = speed;
        process_sleep(32, TILE_TURNS, 3);
        return;
    }
    MOTION(AR6)->spin.y = 0.0_f;
    MOTION(AR6)->flags = is_on_wing(R5) ? SIZED : 0;
    R0 = SELF->id;
    uint32_t side = R0 != TURNS_TILE;
    uint32_t &costume = side ? costume_2 : costume_1;
    if (!(side ? is_second_2 : is_second_1) && !costume_turns(side, R5)) costume = (costume + 1) & 3;
    costume_shows(side, false);
    uint32_t r2 = R2;
    static const uint16_t sounds[] = {3285, 3255, 3270, 3290};
    if (costume < 4) R2 = sounds[is_meats_turn(side) ? 3 : costume];
    play_numbered();
    R2 = r2;
    process_end();
}
