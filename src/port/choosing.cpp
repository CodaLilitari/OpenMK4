/* Choosing the characters: a board with fifteen portraits in three rows and three boxes below them, and a frame for each
 * player that goes from place to place. selection.cpp has the process around it and what the buttons do.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "choosing.h"

enum {                                             /* processes */
    CAMERA_COMES = 0x0049E1B0u, TIME_UP_1 = 0x0049E600u, TIME_UP_2 = 0x0049E6F0u, FRAME_BLINKS = 0x0049EE20u,
    FIRST_SETTLES = 0x004A0200u, SECOND_SETTLES = 0x004A0510u, NAME_WAITS = 0x004A0670u, NAME_IS_SAID = 0x004A06E0u,
    FRAME_FLASHES = 0x004A0860u, AT_RANDOM = 0x004A0DB0u, IN_TURN = 0x004A1140u, BOARD_GOES_SOON = 0x004A1310u,
    TILES_COME_IN = 0x004A17C0u, TILES_SLOW_DOWN = 0x004A18C0u, TILES_STAND = 0x004A1930u, TILES_GO_OUT = 0x004A1A40u,
};
enum { STEP = 17, SAYS_NAME = 592 };               /* and the ids of two */
enum { NEXT_FRAME_1 = 614, NEXT_FRAME_2, TILES_1 = 602, TILES_2 };             /* kinds of objects */
enum { ROW = 5 };

struct chooser {                                   /* a player. Most of it is the addresses of variables */
    ref place;                                     /* 00: where his frame is */
    uint32_t chooses;                              /* 04: a routine: carry while he does */
    ref step_sound;                                /* 08 */
    ref human;                                     /* 0C: whether he plays */
    ref not_yet;                                   /* 10: a bit for each character (guess: that he has not played) */
    ref state;                                     /* 14: CHOOSING or CHOSEN */
    ref hidden;                                    /* 18: he has been to the box for hidden characters */
    ref in_turn;                                   /* 1C: the character that he had last when he plays all in turn, or 0 */
    ref frames[8];                                 /* 20: his frame, four times two pictures between which it blinks */
    ref is_second;                                 /* 40: he chooses the second of a pair */
};
#define the_choosers  GLOBAL(ref, 0x0053FF40u)     /* the first word of a list of the two */
#define CHOOSER(r)    VIEW(struct chooser, r)
struct portrait { uint32_t character; ref name; uint32_t unknown[3]; };
#define the_portraits GLOBAL(ref, 0x0053FF44u)     /* in the order of their places */
#define somebody_speaks GLOBAL(uint32_t, 0x00536010u)      /* a name is being said */

static const struct chooser *chooser_of(uint32_t which) {     /* AR1 */
    AR1 = the_choosers;
    AR1 = *VIEW(ref, AR1 + which);
    return CHOOSER(AR1);
}
static void into_world(void) { list_append(world_objects, AR0); }
static void is_confirmed(uint32_t side) {          /* what a box has chosen */
    process_start(sides[side].confirms, CONFIRMS + side);
    play_sound(SOUND_CHOSEN(side));
}

/* ---- the board ---------------------------------------------------------------------------------------------------------- */

/* The camera comes nearer, fast at first. For process_call. */
void camera_comes(void) {
    struct object *camera = OBJECT(AR6);
    switch (step_now()) {
    case 0:
        AR6 = the_camera;
        OBJECT(AR6)->velocity.z = F0 = 5.2_f;
        process_sleep(12, CAMERA_COMES, 1);
        return;
    case 1:
        camera->velocity.z = F0 = 2.6_f;
        break;
    case 2:
        F0 = camera->position.z;
        if (F0 < -8.0_f - board_distance()) break;
        camera->velocity.z = F0 = 1.0_f;
        process_sleep(1, CAMERA_COMES, 3);
        return;
    default:
        F0 = camera->position.z;
        if (F0 < -1.0_f - board_distance()) {
            process_sleep(1, CAMERA_COMES, 3);
            return;
        }
        camera->velocity.z = 0.0_f;
        camera->position.z = F0 = -board_distance();
        AR1 = REF(0x0050D104u);
        if (flat_from_mesh()) {
            OBJECT(AR0)->position.x = 0.0_f;
            OBJECT(AR0)->position.y = -118.0_f;
            show_flat(drawn_fe10, AR0, 0xA2);
            state_1 = state_2 = R0 = CHOOSING;
        }
        if (!LEAVE) process_return();
        return;
    }
    process_sleep(1, CAMERA_COMES, 2);
}
PORT(0049e1b0) { camera_comes(); }
void both_choose_again(void) {                     /* two who play */
    both_are_players();
    if (!(FLAGS & CARRY)) return;
    R0 = first_human;
    if (R0 == PLAYS) first_human = R0 = STILL_CHOOSES;
    R1 = second_human;
    if (R1 == PLAYS) second_human = R0 = STILL_CHOOSES;
}
PORT(0049e350) { both_choose_again(); }
void selection_begins(void) {
    scene_clear();
    if (LEAVE) return;
    AR0 = the_camera;
    struct object *camera = OBJECT(AR0);
    camera->angles = vector{0.0_f, 0.0_f, 0.0_f};
    camera->position = vector{0.0_f, 0.0_f, F0 = -125.0_f};
    for (int i = 0; i < 2; i++) {
        AR0 = REF(0x00509098u);
        model_read();
        if (LEAVE) return;
    }
    R0 = 0;
    scene_is_plain();
    somebody_speaks = 0;
    state_1 = state_2 = CHOSEN;                    /* until the camera is there */
    is_second_1 = is_second_2 = hidden_1 = hidden_2 = 0;
    place_1 = 1;
    place_2 = R0 = ROW;
}
PORT(0049e3b0) { selection_begins(); }

/* The object AR1 goes to the place R0 on the board: that is where the board's part with this number is. */
void put_at_place(void) {
    uint32_t r2 = R2;
    ref ar1 = AR1, ar6 = AR6;
    object_find_kind(BOARD);
    AR6 = AR0;
    int box = is_box(R0);
    if (box) R0 = R1 = R0 + 16;
    if (is_on_wing(R0)) R0 = wing_tile(R0);
    F2 = box ? -0.2_f : 0.0_f;
    AR0 = part_with(AR6, R0);
    const struct part *there = VIEW(struct part, AR0);
    struct object *it = OBJECT(ar1);
    it->position.x = F1 = there->position.x;
    it->position.y = F1 = there->position.y;
    it->position.z = F2;
    AR6 = ar6;
    AR1 = ar1;
    R2 = r2;
}
PORT(0049ecf0) { put_at_place(); }

/* AR1: picture R1 of the frame of player R0, for the place where it is. */
void frame_of(void) {
    enum { ON_PORTRAIT = 0, ON_BOX = 4, OF_SECOND = 2 };
    ref ar0 = AR0;
    const struct chooser *his = chooser_of(R0);
    int box = is_box(*VIEW(uint32_t, his->place));
    R0 = *VIEW(uint32_t, his->is_second);
    AR1 = his->frames[(box ? ON_BOX : ON_PORTRAIT) + (R0 ? OF_SECOND : 0) + R1];
    AR0 = ar0;
}
PORT(0049ebf0) { frame_of(); }

/* It blinks: its two pictures take turns. */
PORT(0049ee20) {
    uint32_t step = step_now();
    int first = step ? step != 1 : SELF->id == BLINKS;
    if (!step) R0 = SELF->id;
    AR6 = step ? AR6 ^ 1 : 0;
    object_find_kind(first ? FRAME_1 : FRAME_2);
    if (FLAGS & ZERO) {
        process_end();
        return;
    }
    R0 = !first;
    R1 = AR6;
    AR0 = OBJECT(AR0)->parts;
    frame_of();
    PART(AR0)->mesh = AR1;
    process_sleep(4, FRAME_BLINKS, first ? 2 : 1);
}

/* While somebody chooses the first of a pair, a frame shows where he will choose the second. */
static void next_frame(uint32_t which, uint32_t kind, uint32_t place) {
    object_find_kind(kind);
    if (!(FLAGS & ZERO)) return;
    AR0 = the_choosers;
    AR0 = *VIEW(ref, AR0 + which);
    AR1 = CHOOSER(AR0)->frames[2];
    if (!object_from_model()) return;
    into_world();
    OBJECT(AR0)->kind = kind;
    AR1 = AR0;
    R0 = place;
    put_at_place();
    frame_fits(place);
    OBJECT(AR1)->position.z = F0 = 0.01_f;
}
static void no_first_frame(void) { object_free_kind(NEXT_FRAME_1); }
void next_frame_1(void) {
    R0 = in_pairs;
    if (in_pairs) R0 = is_second_1;
    if (in_pairs && !is_second_1) next_frame(0, NEXT_FRAME_1, PLACE_2_OF(0));
    else no_first_frame();
}
void next_frame_2(void) {
    R0 = in_pairs;
    if (!in_pairs) {
        no_first_frame();
        return;
    }
    R0 = is_second_2;
    if (is_second_2) object_free_kind(NEXT_FRAME_2);
    else next_frame(1, NEXT_FRAME_2, PLACE_2_OF(1));
}
PORT(0049ea20) { next_frame_1(); }
PORT(0049eb00) { no_first_frame(); }
PORT(0049eb10) { next_frame_2(); }

void board_makes(void) {
    enum { SELF_LIT = 0x10000 };
    ref ar0 = AR0, ar1 = AR1, ar6 = AR6;
    AR1 = REF(0x0050A03Cu);
    object_from_model();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        wings_add();
        object_number_parts(AR0);
        object_add_motions(AR0);
        wings_ready();
        if (LEAVE) return;
        AR1 = REF(0x00508070u);
        object_set_scripts();
        struct object *board = OBJECT(AR0);
        board->position = vector{0.0_f, 0.0_f, 0.0_f};
        board->kind = R0 = BOARD;
        object_show_world(AR0);
        R1 = SELF_LIT;
        board->flags |= SELF_LIT;
        AR2 = AR0;
        AR0 = effect_light;
        OBJECT(AR0)->position = vector{1.0_f, 0.0_f, F0 = -0.5_f};
        board->light = AR0;
        frames_show();
        if (LEAVE) return;
    }
    AR6 = ar6;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0049ef90) { board_makes(); }

/* ---- from place to place --------------------------------------------------------------------------------------------------- */

/* Not every place is open: a list has a routine for some that tells, with carry. Carry is set here if place R0 is not. */
#define ASKS_FIRST REF(0x004F0980u)
static void is_closed(void) {
    registers_push();
    int open = 0;
    AR0 = ASKS_FIRST;
    for (;;) {
        R1 = *VIEW(uint32_t, AR0++);
        AR1 = *VIEW(uint32_t, AR0++);
        if ((int32_t)R1 < 0) open = 1;
        if (open || R1 == R0) break;
    }
    if (!open) {
        port_call(AR1);
        if (LEAVE) return;
        open = FLAGS & CARRY;
    }
    registers_pop();
    set_flag(CARRY, !open);
}
PORT(0049f7a0) { is_closed(); }
PORT(0049f8c0) { set_flag(CARRY, 1); }             /* Shinnok, Reiko and Quan Chi: always */
PORT(0049f8d0) { set_flag(CARRY, 1); }
PORT(0049f8e0) { set_flag(CARRY, 1); }
PORT(0049f860) {                                   /* all in turn: only for two players, and not for a pair's second */
    both_are_players();
    int open = 0;
    if (FLAGS & CARRY) {
        R0 = in_pairs;
        if (in_pairs) R0 = IR0 ? is_second_2 : is_second_1;
        open = !R0;
    }
    set_flag(CARRY, open);
}

/* R0 becomes the place next to it. 0 at the edge of the board. */
static int above(void) {
    if (is_on_wing(R0)) {
        R0 = R0 == LEFT_WING || R0 == RIGHT_WING ? (uint32_t)RANDOM_ONE : R0 - 1;
        return 1;
    }
    if (R0 == 1 || R0 == ROW) R0 = RANDOM_ONE;
    else if (R0 >= 2 && R0 < ROW) R0 += 14;
    else if (R0 > ROW && R0 <= CHARACTERS) R0 -= ROW;
    else if (R0 > CHARACTERS && R0 <= HIDDEN_ONE) R0 -= 4;
    else return 0;
    return 1;
}
static int below(void) {
    if (is_on_wing(R0)) {
        if (R0 == RIGHT_WING - 1 || R0 == WINGS_END - 1) return 0;
        R0++;
        return 1;
    }
    if (R0 == 11 || R0 >= CHARACTERS) return 0;
    R0 += R0 <= 10 ? ROW : 4;
    return 1;
}
static int to_the_left(void) {
    if (is_on_wing(R0)) {
        if (R0 < RIGHT_WING) return 0;
        R0 = board_beside(R0);
        return 1;
    }
    if (is_on_wing(LEFT_WING) && R0 <= RANDOM_ONE && R0 % ROW == 1) {
        R0 = wing_beside(R0);
        return 1;
    }
    if (R0 <= RANDOM_ONE && R0 % ROW == 1) return 0;
    R0--;
    return 1;
}
static int to_the_right(void) {
    if (is_on_wing(R0)) {
        if (R0 >= RIGHT_WING) return 0;
        R0 = board_beside(R0);
        return 1;
    }
    if (is_on_wing(RIGHT_WING) && R0 && ((R0 <= CHARACTERS && R0 % ROW == 0) || R0 == HIDDEN_ONE)) {
        R0 = R0 == HIDDEN_ONE ? (uint32_t)WINGS_END - 1 : wing_beside(R0);
        return 1;
    }
    if (R0 == HIDDEN_ONE || (R0 && R0 <= CHARACTERS && R0 % ROW == 0)) return 0;
    R0++;
    return 1;
}
/* The frame of player IR0 goes to the next open place. */
static void frame_goes(int (*next)(void)) {
    const struct chooser *his = chooser_of(IR0);
    AR0 = his->chooses;
    port_call(AR0);
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        AR0 = his->place;
        R0 = *VIEW(uint32_t, AR0);
        for (;;) {
            int box_above = next == above && R0 >= 2 && R0 <= 4;
            if (!next()) break;
            is_closed();
            if (LEAVE) return;
            if (box_above) {                       /* the box above is asked for twice, and there is no other */
                if (FLAGS & CARRY) break;
                is_closed();
                if (LEAVE) return;
            }
            if (FLAGS & CARRY) continue;
            *EDIT(uint32_t, AR0) = R0;
            R1 = IR0;
            meat_stays_here(IR0);
            frames_show();
            if (LEAVE) return;
            R0 = his->step_sound;
            play_at();
            if (LEAVE) return;
            break;
        }
    }
    process_end();
}
PORT(0049f1e0) { frame_goes(above); }
PORT(0049f390) { frame_goes(below); }
PORT(0049f520) { frame_goes(to_the_left); }
PORT(0049f690) { frame_goes(to_the_right); }

/* ---- who still chooses ------------------------------------------------------------------------------------------------------- */

static void five_seconds_more(void) {
    R0 = seconds_left;
    if (R0 <= 8) seconds_left = R0 = R0 + 5;
}
PORT(0049f9f0) { five_seconds_more(); }
void is_choosing(void) {                           /* carry: this screen is on */
    R0 = game_phase;
    set_flag(CARRY, game_phase == 3);
}
PORT(0049fa10) { is_choosing(); }
static void joins(uint32_t *human, const uint32_t *state, uint32_t *matches) {
    is_choosing();
    if (!(FLAGS & CARRY)) return;
    R0 = *human;
    if (*human) return;
    R0 = *state;
    if (*state != CHOOSING) return;
    *human = STILL_CHOOSES;
    *matches = R0 = 0;
    frames_show();
    if (LEAVE) return;
    five_seconds_more();
    play_sound(GLOBAL(int16_t, 0x004E086Cu));
}
PORT(0049f8f0) { joins(&first_human, &state_1, &streak_1); }
PORT(0049f970) { joins(&second_human, &state_2, &streak_2); }

static void still_chooses(uint32_t human) {        /* carry */
    R0 = human;
    set_flag(CARRY, human == STILL_CHOOSES);
}
PORT(0049fb00) { still_chooses(first_human); }
PORT(0049fb30) { still_chooses(second_human); }
static int is_on(uint32_t id) {
    process_look_for(id);
    return (FLAGS & CARRY) != 0;
}
void all_have_chosen(void) {                       /* carry: and nothing more is said */
    ref ar0 = AR0;
    int busy = 1;
    still_chooses(first_human);
    if (!(FLAGS & CARRY)) {
        still_chooses(second_human);
        busy = FLAGS & CARRY || is_on(CONFIRMS) || is_on(CONFIRMS + 1) || is_on(SAYS_NAME);
    }
    set_flag(CARRY, !busy);
    AR0 = ar0;
}
PORT(0049fa40) { all_have_chosen(); }

/* When the time is up, the game presses the button for a player, every five frames for as long as it takes, unless something
 * is still going on for him. The box for hidden characters does not end it, so the frame leaves it first. */
static void time_is_up(uint32_t side) {
    uint32_t self = side ? TIME_UP_2 : TIME_UP_1, step = step_now();
    if (step > 1 && (is_on(CONFIRMS + side) || is_on(DRAWS + side) || is_on(TAKES_TURNS + side))) {
        process_sleep(5, self, 2);
        return;
    }
    if (step != 1) {
        R0 = side ? place_2 : place_1;
        if (R0 == HIDDEN_ONE) {
            process_start(side ? 0x0049F1B0u : 0x0049F180u, STEP);
            process_sleep(1, self, 1);
            return;
        }
    }
    player_chooses(side);
    if (LEAVE) return;
    if (!side) R0 = in_pairs;
    if (side || in_pairs) process_sleep(5, self, 2);
    else process_end();
}
PORT(0049e600) { time_is_up(0); }
PORT(0049e6f0) { time_is_up(1); }

/* ---- a choice ------------------------------------------------------------------------------------------------------------------ */

/* The box for hidden characters: the frame stays as it is, and the next choice counts for one of them. */
void hidden_ones(void) {                           /* player R4 */
    ref ar1 = AR1, ar4 = AR4;
    uint32_t ir0 = IR0;
    IR0 = R4;
    AR4 = chooser_of(IR0)->hidden;
    R0 = *VIEW(uint32_t, AR4);
    if (!R0) {
        process_kill_all_of(R4 ? BLINKS + 1 : BLINKS);
        play_sound(SOUND_CHOSEN(R4 != 0));
        *EDIT(uint32_t, AR4) = R0 = 1;
    }
    frames_show();
    if (LEAVE) return;
    IR0 = ir0;
    AR4 = ar4;
    AR1 = ar1;
}
PORT(0049ff20) { hidden_ones(); }
void not_yet_had(void) {                           /* character R3 is one of those that player R0 has not had yet */
    uint32_t r3 = R3;
    ref ar1 = AR1;
    IR0 = R0;
    AR1 = chooser_of(IR0)->not_yet;
    R0 = *VIEW(uint32_t, AR1);
    R3--;
    if ((int32_t)R3 >= 0) *EDIT(uint32_t, AR1) = R1 = 1u << (R3 & 31) | R0;
    AR1 = ar1;
    R3 = r3;
}
PORT(004a0790) { not_yet_had(); }

/* The frame flashes: the object of the kind AR4 goes and comes back, eight times. For process_call. */
static void frame_flashes(void) {
    uint32_t step = step_now();
    if (step == 1) {
        AR0 = AR6;
        into_world();
        process_sleep(2, FRAME_FLASHES, 2);
        return;
    }
    if (step) {
        AR4--;
        if (!AR4) {
            R0 = AR5;
            find_kind();
            object_free(AR0);
            process_return();
            return;
        }
    } else {
        R0 = AR4;
        AR4 = 8;
        AR5 = R0;
        find_kind();
        set_flag(ZERO, !AR0);
        if (!AR0) {
            process_return();
            return;
        }
        AR6 = AR0;
    }
    R0 = AR5;
    object_hide_of_kind();
    process_sleep(2, FRAME_FLASHES, 1);
}
PORT(004a0860) { frame_flashes(); }

/* The name of who has been chosen at place AR4, as soon as nobody else's is being said. */
static void name_is_said(void) {
    if (step_now()) {
        somebody_speaks = R0 = 0;
        process_end();
        return;
    }
    somebody_speaks = 1;
    if (is_on_wing(AR4 + 1)) {
        play_sound((int32_t)wing_name(AR4 + 1));
        if (!LEAVE) process_sleep(50, NAME_IS_SAID, 1);
        return;
    }
    AR4 = 5 * AR4;
    AR0 = AR4 + the_portraits;
    R0 = VIEW(struct portrait, AR0)->name;
    play_at();
    if (!LEAVE) process_sleep(50, NAME_IS_SAID, 1);
}
PORT(004a06e0) { name_is_said(); }
PORT(004a0670) {
    if (!step_now() && (int32_t)--AR4 < 0) {
        process_end();
        return;
    }
    R0 = somebody_speaks;
    if (somebody_speaks) process_sleep(2, NAME_WAITS, 1);
    else name_is_said();
}
static void character_at(void) {                   /* R3: who is at the place R3 */
    if (is_on_wing(R3)) {
        R3 = wing_character(R3);
        return;
    }
    R3 = 5 * R3 - 5;
    R3 = VIEW(struct portrait, R3 + the_portraits)->character;
}
PORT(004a0d50) { character_at(); }

/* What belongs to each player, for the routines that confirm his choice. */
#define VARIABLE(address) GLOBAL(uint32_t, address)
const struct side sides[2] = {
    {0x004A0050u, FIRST_SETTLES, 0x00538388u, 0x00535F08u, 0x0053FD08u, 0x0053FD54u, 0x0053813Cu, 0x00535E6Cu, 0x005380F8u, FRAME_1},
    {0x004A0360u, SECOND_SETTLES, 0x00535E08u, 0x00535E10u, 0x00535E28u, 0x00538268u, 0x005382D4u, 0x005383E8u, 0x005381D0u, FRAME_2},
};

/* One of a pair is chosen: now the other. */
static void choice_over(uint32_t side) {
    const struct side *s = &sides[side];
    R0 = in_pairs;
    if (in_pairs) {
        R0 = VARIABLE(s->is_second);
        if (!R0) {
            VARIABLE(s->is_second) = 1;
            VARIABLE(s->state) = CHOOSING;
            VARIABLE(s->hidden) = 0;
            VARIABLE(s->place) = PLACE_2_OF(side);
            SELF->id = R0 = 0;
            frames_show();
            if (LEAVE) return;
        }
    }
    process_end();
}
PORT(004a02f0) { choice_over(0); }
PORT(004a0600) { choice_over(1); }
void choice_settles(uint32_t side) {
    const struct side *s = &sides[side];
    if (!step_now()) {
        AR4 = s->frame;
        R2--;
        R1 = 1u << (R2 & 31);
        VARIABLE(s->not_yet) = R0 = VARIABLE(s->not_yet) & R1;
        process_call(frame_flashes, s->settles, 1);
        return;
    }
    R0 = VARIABLE(s->hidden);
    if (!R0) {
        AR4 = VARIABLE(s->place);
        process_start(NAME_WAITS, SAYS_NAME);
    }
    choice_over(side);
}
PORT(004a0200) { choice_settles(0); }
PORT(004a0510) { choice_settles(1); }
static void who_it_is(uint32_t side) {
    R3 = R2 = AR4;
    character_at();
    R0 = in_pairs;
    if (in_pairs) R0 = VARIABLE(sides[side].is_second);
    if (in_pairs && R0) {
        VARIABLE(sides[side].partner) = R3;
        choice_settles(side);
    } else {
        choice_counts(side);
    }
}
PORT(004a0120) { who_it_is(0); }
PORT(004a0430) { who_it_is(1); }
static void has_chosen(uint32_t side) {
    VARIABLE(sides[side].human) = R0 = PLAYS;
    who_it_is(side);
}
PORT(004a0100) { has_chosen(0); }
PORT(004a0410) { has_chosen(1); }
static void confirms(uint32_t side) {
    const struct side *s = &sides[side];
    if (!step_now()) {
        AR4 = VARIABLE(s->place);
        if (is_on(TURNS_TILE + !side) && AR4 == VARIABLE(sides[!side].place)) {        /* the other one looks at his costumes there */
            process_sleep(1, s->confirms, 1);
            return;
        }
    }
    R0 = in_pairs;
    if (in_pairs) R0 = VARIABLE(s->is_second);
    if (in_pairs && !R0) who_it_is(side);
    else has_chosen(side);
}
PORT(004a0050) { confirms(0); }
PORT(004a0360) { confirms(1); }

/* ---- the box that chooses at random -------------------------------------------------------------------------------------- */

/* The frame runs over the board on a way that ends at the one who was drawn, slower and slower. Ways and waits are lists. */
#define WAYS  REF(0x005412A0u)
#define WAITS REF(0x004F0DC0u)
static void first_is_drawn(void) {
    is_confirmed(0);
    process_end();
}
PORT(004a1070) { first_is_drawn(); }
static void is_drawn(void) {
    R0 = SELF->local[1];
    *EDIT(uint32_t, AR5) = R0;
    process_kill_all_of(BLINKS + 1);               /* whoever it is */
    frames_show();
    if (LEAVE) return;
    R0 = SELF->local[0];
    if (!R0) {
        first_is_drawn();
        return;
    }
    is_confirmed(1);
    process_end();
}
PORT(004a0ff0) { is_drawn(); }
PORT(004a0db0) {                                   /* for player AR4 */
    if (step_now()) {
        registers_back();
        IR1++;
    } else {
        SELF->local[0] = AR4;
        IR0 = SELF->local[0];
        for (;;) {
            random_below(R0 = CHARACTERS + places_on_wings());
            const uint32_t wing = R0 < CHARACTERS ? 0 : LEFT_WING + R0 - CHARACTERS;
            if (places_on_wings()) SELF->local[3] = wing;
            if (!wing) R0++;
            else R0 = board_beside(wing);          /* on the way there */
            is_closed();
            if (LEAVE) return;
            if (FLAGS & CARRY) continue;
            const struct chooser *his = chooser_of(IR0);
            R1 = R0;
            AR5 = his->place;
            *EDIT(uint32_t, his->state) = R0 = CHOSEN;
            IR1 = 0;
            AR0 = R1 + WAYS;
            AR6 = *VIEW(ref, AR0);
            if (AR6) {
                AR3 = WAITS;
                SELF->local[2] = R0 = his->step_sound;
                break;
            }
        }
    }
    R0 = VIEW(uint32_t, AR6)[(int32_t)IR1];
    if (!R0 && places_on_wings() && SELF->local[3]) {                                   /* and one step more */
        R0 = SELF->local[3];
        SELF->local[3] = 0;
        IR1--;
    }
    if (!R0) {
        is_drawn();
        return;
    }
    SELF->local[1] = R0;
    *EDIT(uint32_t, AR5) = R0;
    frames_show();
    if (LEAVE) return;
    R0 = SELF->local[2];
    ref ar1 = AR1;
    play_at();
    if (LEAVE) return;
    AR1 = ar1;
    AR2 = VIEW(uint32_t, AR3)[(int32_t)IR1];
    registers_aside();
    process_sleep(AR2, AT_RANDOM, 1);
}

/* ---- the tiles of all in turn ------------------------------------------------------------------------------------------------- */

/* They fly in from the player's side, slow down and stand. */
static void tiles_stand(void) {
    if (step_now()) {
        process_return();
        return;
    }
    OBJECT(AR6)->velocity.x = F0 = 0.0_f;
    process_sleep(20, TILES_STAND, 1);
}
PORT(004a1930) { tiles_stand(); }
static void tiles_slow_down(void) {                /* the second player's, which come from the right */
    if (step_now()) {
        OBJECT(AR6)->velocity.x = F0 = OBJECT(AR6)->velocity.x + 0.25_f;
        if (!(F0 < 0.0_f)) {
            tiles_stand();
            return;
        }
    }
    process_sleep(1, TILES_SLOW_DOWN, 1);
}
PORT(004a18c0) { tiles_slow_down(); }
static void tiles_come_in(void) {
    uint32_t step = step_now();
    if (!step) {
        OBJECT(AR6)->position.x = F2;
        OBJECT(AR6)->position.y = F0 = 0.0_f;
        AR0 = AR6;
        show_flat(drawn_fe10, AR0, 0xA2);
        process_sleep(28, TILES_COME_IN, 1);
        return;
    }
    if (step == 1) {
        R0 = AR4;
        if (AR4) {
            tiles_slow_down();
            return;
        }
    } else {
        OBJECT(AR6)->velocity.x = F0 = OBJECT(AR6)->velocity.x - 0.25_f;
        if (!(F0 > 0.0_f)) {
            tiles_stand();
            return;
        }
    }
    process_sleep(1, TILES_COME_IN, 2);
}
PORT(004a17c0) { tiles_come_in(); }
static void tiles_from_right(void) {
    F2 = 258.0_f;
    OBJECT(AR6)->kind = TILES_2;
    OBJECT(AR6)->velocity.x = F0 = -5.0_f;
    tiles_come_in();
}
PORT(004a1780) { tiles_from_right(); }
static void tiles_from_his_side(void) {            /* player AR4 */
    if (AR4) {
        tiles_from_right();
        return;
    }
    F2 = -270.0_f;
    OBJECT(AR6)->kind = TILES_1;
    OBJECT(AR6)->velocity.x = F0 = 5.0_f;
    tiles_come_in();
}
PORT(004a1730) { tiles_from_his_side(); }

/* And out again. */
static void out_they_go(void) {
    if (step_now()) {
        AR0 = AR6;
        object_free(AR0);
        process_return();
        return;
    }
    AR6 = AR0;
    process_sleep(38, TILES_GO_OUT, 1);
}
PORT(004a1a40) { out_they_go(); }
static void tiles_go(uint32_t kind, fixed speed) {
    object_find_kind(kind);
    if (FLAGS & ZERO) {
        process_return();
        return;
    }
    OBJECT(AR0)->velocity.x = F0 = speed;
    out_they_go();
}
static void first_tiles_go(void) { tiles_go(TILES_1, -5.0_f); }
PORT(004a1a00) { first_tiles_go(); }
static void his_tiles_go(void) {                   /* player AR4. For process_call */
    R0 = AR4;
    if (AR4) tiles_go(TILES_2, 5.0_f);
    else first_tiles_go();
}
PORT(004a19b0) { his_tiles_go(); }
static void no_tiles(void) {                       /* there was no room for all of them */
    AR0 = AR6;
    object_free(AR0);
    process_return();
}
PORT(004a1990) { no_tiles(); }

/* A tile for each that he has had. The last one is lit up. */
static void last_tile(void) {
    AR1 = REF(0x0050D13Cu);
    AR0 = part_from_mesh(AR1);
    if (!(FLAGS & ZERO)) {
        PART(AR0)->number = AR2;
        AR1 = AR3;
        list_prepend(AR1, AR0);
        PART(AR0)->position = vector{8.0_f, 8.0_f, F0 = 0.002_f};
        AR0 = AR6;
        if (object_number_parts(AR0) && object_add_motions(AR0)) {
            R0 = AR2;
            motion_with(R0);
            MOTION(AR1)->shade = 128;
            MOTION(AR1)->draw = R0 = 0x004B94C0u;          /* part_shade */
        }
    }
    tiles_from_his_side();
}
PORT(004a1600) { last_tile(); }
static void tiles_come(void) {                     /* player AR4. For process_call */
    enum { LINES = 3 };
    AR2 = 1;
    IR0 = AR4;
    AR5 = chooser_of(IR0)->in_turn;
    R4 = *VIEW(uint32_t, AR5);
    if (!object_create()) {
        process_return();
        return;
    }
    AR6 = AR0;
    AR1 = REF(0x0050D158u);
    AR0 = part_from_mesh(AR1);
    if (FLAGS & ZERO) {
        no_tiles();
        return;
    }
    PART(AR0)->number = AR2++;
    OBJECT(AR6)->parts = AR0;
    PART(AR0)->siblings.next = AR6;
    AR3 = AR0;
    F2 = -44.0_f;
    F3 = -16.0_f;
    for (R5 = LINES; R5; R5--) {
        for (R6 = ROW; R6; R6--) {
            AR1 = REF(0x0050D120u);
            AR0 = part_from_mesh(AR1);
            if (FLAGS & ZERO) {
                no_tiles();
                return;
            }
            PART(AR0)->number = AR2++;
            AR1 = AR3;
            list_prepend(AR1, AR0);
            PART(AR0)->position = vector{F2, F3, -0.01_f};
            F2 = F2 + 22.0_f;
            if (!--R4) {
                last_tile();
                return;
            }
        }
        F2 = -45.0_f;
        F3 = F3 + 23.0_f;
    }
    last_tile();
}
PORT(004a13c0) { tiles_come(); }

/* ---- the box for all in turn --------------------------------------------------------------------------------------------------- */

void nobody_yet(void) {                            /* both start with the first */
    GLOBAL(uint32_t, 0x00538694u) = GLOBAL(uint32_t, 0x00536028u) = R0 = 0;
}
PORT(004a10a0) { nobody_yet(); }
static void tiles_go_soon(void) {
    uint32_t step = step_now();
    if (!step) process_sleep(30, BOARD_GOES_SOON, 1);
    else if (step == 1) process_call(his_tiles_go, BOARD_GOES_SOON, 2);
    else process_end();
}
PORT(004a1310) { tiles_go_soon(); }
static void turn_of(uint32_t side) {
    process_kill_all_of(BLINKS + side);
    frames_show();
    if (LEAVE) return;
    is_confirmed(side);
    tiles_go_soon();
}
PORT(004a12d0) { turn_of(0); }
static void in_turn(void);
static void next_in_turn(void) {                   /* R0 is the one before */
    if (++R0 > CHARACTERS) R0 = 1;
    in_turn();
}
static void in_turn(void) {                        /* R0, unless that place is closed */
    if (!step_now()) {
        is_closed();
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            next_in_turn();
            return;
        }
        *EDIT(uint32_t, AR5) = R0;
        AR0 = CHOOSER(AR1)->state;
        *EDIT(uint32_t, AR0) = R0 = CHOSEN;
        registers_aside();
        process_call(tiles_come, IN_TURN, 1);
        return;
    }
    registers_back();
    AR5 = CHOOSER(AR1)->in_turn;
    R1 = *VIEW(uint32_t, AR5);
    AR5 = CHOOSER(AR1)->place;
    *EDIT(uint32_t, AR5) = R1;
    R0 = AR4;
    turn_of(AR4 != 0);
}
PORT(004a1110) { next_in_turn(); }
PORT(004a1140) { in_turn(); }
void all_in_turn(void) {                           /* player AR4 */
    IR0 = AR4;
    AR5 = chooser_of(IR0)->in_turn;
    R0 = *VIEW(uint32_t, AR5);
    next_in_turn();
}
PORT(004a10c0) { all_in_turn(); }
