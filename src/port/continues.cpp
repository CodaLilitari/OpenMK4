/* After a match. Whoever has lost may go on: he falls down a shaft while the seconds are counted, until somebody presses the
 * start button or he has reached the ground.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum {                                             /* processes */
    AFTER_MATCH = 0x0042D230u, TUMBLES = 0x0042DFA0u, COMES_NEARER = 0x0042E080u, CAMERA_SHAKES = 0x0042E1C0u,
    LIGHTS_FADE = 0x0042E9A0u, COLOUR_FADES = 0x0042EA60u, HURRIES = 0x0042F6C0u, LADDER = 0x00461C90u,
};
enum { FALLS = 563, HURRY = 549 };                 /* and the ids of two */
enum {                                             /* where else it can go from here */
    TITLE = 0x004200B0u, NEXT_MATCH = 0x004200D0u, THIS_ARENA = 0x004201A0u, SAME_AGAIN = 0x004202C0u,
    NEXT_PAIR = 0x004A97D0u, TEAMS_GO_ON = 0x004A9220u, TOURNAMENT_GOES_ON = 0x004A6E20u,
    ENDURANCE_IS_OVER = 0x004A3F20u, ALL_BEATEN = 0x004A3CB0u,
};
enum {                                             /* kinds of objects */
    WORDS = 568, WALL, GROUND_1, SECONDS, FALLING, CREDITS_1 = 585, CREDITS_2, GROUND_2 = 616,
};
enum { COUNTS = 7, ENDS = 11 };                    /* game_phase: the seconds are counted, and before that */

#define countdown     GLOBAL(int32_t, 0x00528A3Cu)
#define goes_on       GLOBAL(uint32_t, 0x00535F0Cu)    /* somebody has pressed start */
#define near_the_end  GLOBAL(uint32_t, 0x00533D60u)    /* walls that are out of sight don't come back */
#define in_a_hurry    GLOBAL(uint32_t, 0x0053FD58u)    /* a button takes a second away */
#define who_has_won   GLOBAL(uint32_t, 0x00538298u)    /* 1 or 2 */
#define time_is_over  GLOBAL(uint32_t, 0x0053841Cu)
#define scene_colour  GLOBAL(uint32_t, 0x00528ACCu)
#define credits_1     GLOBAL(int32_t, 0x00541514u)     /* how often each may still go on in the arcade mode */
#define credits_2     GLOBAL(int32_t, 0x005414E4u)
#define faller        GLOBAL(ref, 0x00536008u)

static int from_model(ref model) {
    AR1 = model;
    object_from_model();
    return !LEAVE && !(FLAGS & ZERO);
}
static void put(ref object, fixed x, fixed y, fixed z) { OBJECT(object)->position = vector{x, y, z}; }

/* ---- how the camera goes round -------------------------------------------------------------------------------- */

/* On a circle around F2 with the radius F3, by the angle F6 from F7 on. */
static void camera_goes_round(void) {
    const fixed right_angle = 1.5708_f, centre = F2;
    uint32_t r0 = R0, r1 = R1;
    fixed tilt = (F6 - F7) - right_angle;
    fixed y = F3 * cosine_of(tilt);
    fixed z = F3 * sine_of(F2) + centre;           /* cosine_of has left the angle there */
    struct object *camera = OBJECT(the_camera);
    F7 = -tilt - right_angle;
    camera->position.y = y;
    camera->position.z = z;
    camera->angles.x = -F7;
    F2 = centre;
    R1 = r1;
    R0 = r0;
}
PORT(004267e0) { camera_goes_round(); }

/* ---- the shaft ------------------------------------------------------------------------------------------------------- */

/* Its walls move past the camera, and those behind it go to the far end again. */
#define the_walls GLOBAL(ref, 0x0053FF3Cu)         /* the first word of a list, which ends with 0 */
enum { MOST_WALLS = 10 };
static void wall_make(void) {                      /* at the depth F2 */
    uint32_t r1 = R1;
    ref ar0 = AR0, ar4 = AR4;
    int there = from_model(REF(0x0050B1A0u));
    if (LEAVE) return;
    if (there) {
        AR6 = AR0;
        if (object_number_parts(AR0)) object_add_motions(AR0);
        motion_with(R0 = 1);
        MOTION(AR1)->draw = 0x004BC720u;
        put(AR0, 0.0_f, 0.0_f, F2);
        AR4 = effect_light;
        struct object *it = OBJECT(AR0);
        it->light = AR4;
        it->kind = WALL;
        it->velocity.z = F0 = -0.33333_f;
        list_prepend(drawn_fe08, AR0);
        for (AR1 = the_walls; (R0 = *VIEW(uint32_t, AR1++));) {}
        *EDIT(ref, AR1 - 1) = AR0;
    }
    AR4 = ar4;
    AR0 = ar0;
    R1 = r1;
}
PORT(0042e540) { wall_make(); }
static void walls_make(void) {
    uint32_t r1 = R1, r2 = R2;
    F2 = 90.0_f;
    for (R1 = MOST_WALLS; R1; R1--) {
        wall_make();
        if (LEAVE) return;
        F2 = F2 - 10.0_f;
    }
    AR6 = the_camera;
    OBJECT(AR6)->velocity.z = F0 = -0.33333_f;
    R2 = r2;
    R1 = r1;
}
PORT(0042e470) { walls_make(); }

static void wall_off(void) {                       /* the wall AR0 goes off the list */
    ref ar1 = AR1;
    for (AR1 = the_walls; (R0 = *VIEW(uint32_t, AR1++)) && R0 != AR0;) {}
    while (R0) {                                   /* and those behind it move up */
        R0 = *VIEW(uint32_t, AR1++);
        *EDIT(uint32_t, AR1 - 2) = R0;
    }
    AR1 = ar1;
}
PORT(0042e710) { wall_off(); }
static void walls_go_round(void) {
    uint32_t r0 = R0, r1 = R1;
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2;
    AR2 = the_camera;
    for (AR0 = the_walls; (AR1 = *VIEW(ref, AR0++));) {
        struct object *wall = OBJECT(AR1);
        F1 = wall->position.z + 10.0_f;
        if (F1 > OBJECT(AR2)->position.z) continue;
        R0 = near_the_end;
        if (near_the_end) {
            ref here = AR0;
            AR0 = AR1;
            wall_off();
            object_free(AR0);
            AR0 = here;
        } else {
            wall->position.z = F1 = F1 + 90.0_f;
        }
    }
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
    R1 = r1;
    R0 = r0;
}
PORT(0042e280) { walls_go_round(); }

/* The ground comes up to him, in two parts. */
static void ground_there(uint32_t kind) {
    F0 = OBJECT(AR4)->position.z + 4.1_f;
    put(AR0, 0.0_f, 0.0_f, F0);
    struct object *it = OBJECT(AR0);
    it->angles.z = 6.162_f;
    it->velocity.z = -0.33333_f;
    it->kind = R0 = kind;
    object_show_world(AR0);
    if (LEAVE) return;
    AR2 = effect_light;
    put(AR2, 0.0_f, -4.0_f, 0.0_f);
    F0 = 0.0_f;
    it->light = AR2;
}
PORT(0042e7f0) { ground_there(c->argument[0]); }
static void ground_make(void) {
    ref ar0 = AR0, ar4 = AR4;
    object_find_kind(FALLING);
    AR4 = AR0;
    if (from_model(REF(0x0050B1BCu))) ground_there(GROUND_1);
    if (LEAVE) return;
    if (from_model(REF(0x0050B1D8u))) ground_there(GROUND_2);
    if (LEAVE) return;
    AR4 = ar4;
    AR0 = ar0;
}
PORT(0042e8c0) { ground_make(); }

/* It gets darker. */
PORT(0042e9a0) {
    if (!step_now()) F6 = 0.9_f;
    AR0 = effect_light;
    OBJECT(light_1)->brightness = OBJECT(light_2)->brightness = OBJECT(AR0)->brightness = F6;
    F0 = 0.002_f;
    F6 = F6 - F0;
    if (F6 < 0.1_f) F6 = 0.1_f;
    process_sleep(1, LIGHTS_FADE, 1);
}
PORT(0042ea60) {
    if (!step_now()) AR4 = 160;
    scene_colour = R0 = AR4 << 16 | AR4 << 8 | AR4;
    if ((int32_t)--AR4 < 25) AR4 = 25;
    process_sleep(7, COLOUR_FADES, 1);
}

/* ---- whoever falls -------------------------------------------------------------------------------------------------------- */

static int goro_falls(void) {
    return (character_1 == GORO && round_winner == 2) || (character_2 == GORO && round_winner == 1);
}
static void animation_begins(uint32_t address) {   /* of AR6 */
    struct object *he = OBJECT(AR6);
    he->animation = R0 = REF(address);
    he->frame = (int32_t)R0;
    object_start(AR6);
}
static void faller_make(void) {
    ref ar1 = AR1;
    uint32_t first = meat_1, second = meat_2;
    meat_1 = meat_2 = 0;                           /* he is himself here */
    int is_second = who_has_won == 1;
    R0 = is_second ? character_2 : character_1;
    R2 = GLOBAL(uint32_t, is_second ? 0x00528A7Cu : 0x00538490u);          /* the costume he has worn */
    R1 = 0;
    body_for_place();
    if (LEAVE) return;
    meat_1 = R0 = first;
    meat_2 = R1 = second;
    stops_572();
    if (LEAVE) return;
    struct object *he = OBJECT(AR6);
    he->flags |= 0x180000;
    he->kind = FALLING;
    put(AR6, 0.0_f, 0.0_f, -3.0_f);
    he->angles = vector{4.7_f, 0.0_f, 0.0_f};
    animation_begins(goro_falls() ? 0x004FF8F0u : 0x004FDDCCu);
    if (LEAVE) return;
    AR1 = light_1;
    put(AR1, 0.0_f, 0.0_f, F0 = -6.5_f);
    he->light = AR1;
    AR1 = ar1;
}
PORT(0042eae0) { faller_make(); }

/* He turns, and gets nearer until he is three steps away. */
PORT(0042dfa0) {
    struct object *he = OBJECT(AR6);
    if (!step_now()) {
        process_start(COMES_NEARER, FALLS);
    } else {
        R0 = time_is_over;
        if (time_is_over) {
            if (!goro_falls()) he->spin = vector{F0 = 0.0_f, 0.0_f, 0.0_f};
            process_end();
            return;
        }
    }
    he->spin.x = he->spin.y = F0 = 0.04189_f;
    process_sleep(150, TUMBLES, 1);
}
PORT(0042e080) {
    struct object *he = OBJECT(AR6);
    if (!step_now()) {
        he->velocity.z = F0 = 2.0_f;
    } else {
        R0 = time_is_over;
        if (!time_is_over) he->velocity.z = F0 = 0.03_f;
        F0 = he->position.z;
        if (!(F0 < 3.0_f)) {
            he->velocity.z = 0.0_f;
            he->position.z = F0 = 3.0_f;
            process_end();
            return;
        }
    }
    process_sleep(1, COMES_NEARER, 1);
}

/* For process_call: he has hit the ground. */
void camera_shakes(void) {
    enum { BY = 0x004E18D0 };                      /* a list */
    if (!step_now()) {
        AR6 = the_camera;
        AR5 = REF(BY);
        AR4 = 15;
    } else if (!--AR4) {
        process_return();
        return;
    }
    F0 = OBJECT(AR6)->position.z;
    F1 = *VIEW(fixed, AR5++);
    OBJECT(AR6)->position.z = F0 = F0 + F1;
    process_sleep(2, CAMERA_SHAKES, 1);
}
PORT(0042e1c0) { camera_shakes(); }
/* The pool under him, in two parts. */
static void pool_makes(void) {
    if (!blood_is_on) return;
    for (int i = 0; i < 2; i++) {
        if (!object_from_script(R0 = REF(0x004E1898u))) return;
        object_show_world(AR0);
        if (LEAVE) return;
        put(AR0, i ? 0.7_f : 0.0_f, i ? 0.2_f : 0.0_f, 0.2_f);
        OBJECT(AR0)->angles.x = 0.79_f;
        if (i) F0 = 0.79_f;
    }
}
PORT(0042f750) { pool_makes(); }

/* ---- the seconds and the words ----------------------------------------------------------------------------------------------- */

static void credits_gone(void) {
    ref ar2 = AR2;
    object_free_kind(CREDITS_1);
    object_free_kind(CREDITS_2);
    AR2 = ar2;
}
PORT(0042f4e0) { credits_gone(); }
static void words_gone(void) {
    do {
        R0 = WORDS;
        object_free_of_kind();
        if (LEAVE) return;
        R0 = WORDS;
        find_kind();
        if (LEAVE) return;
    } while (!(FLAGS & ZERO));
    object_free_kind(CREDITS_1);
    object_free_kind(CREDITS_2);
    object_free_kind(SECONDS);
}
PORT(0042e140) { words_gone(); }

/* One player, who has lost against the computer. */
static int first_alone(void) { return first_human == 1 && !second_human; }
static int second_alone(void) { return !first_human && second_human == 1; }
static void seconds_show(void) {
    object_free_kind(SECONDS);
    int second = who_has_won == 1;
    if (second ? second_alone() && credits_2 < 0 : who_has_won == 2 && first_alone() && credits_1 < 0) return;
    R0 = (uint32_t)countdown;
    put_aside_for_text();
    R1 = 4;
    R2 = SECONDS;
    F3 = second ? 85.0_f : -110.0_f;
    F4 = 140.0_f;
    R6 = 1;
    number_from_left();
    if (LEAVE) return;
    take_back_after_text();
    OBJECT(AR0)->position.z = F0 = 1.25_f;
}
PORT(0042f530) { seconds_show(); }

static int words(uint32_t text, fixed x, fixed y) {            /* 0 if the process gives up the CPU */
    put_aside_too();
    AR1 = REF(text);
    R0 = WORDS;
    R1 = 4;
    F3 = x;
    F4 = y;
    text_make_centred();
    if (LEAVE) return 0;
    take_back_too();
    OBJECT(AR0)->position.z = F6;
    return 1;
}
static int remaining(int32_t *credits, fixed x) {              /* "3 continues remaining". 0 if there are none */
    if (--*credits < 0) return 0;
    words_from(0x004D36D0u, (uint32_t)(*credits + 1), 0);
    words_add(*credits >= 1 ? 0x004D36E8u : 0x004D36F8u);
    words_add(0x004D3708u);
    return words(MENU_WORDS, x, 55.0_f);
}
static void words_make(void) {
    enum { PLAYER_1 = 0x004D3568, PLAYER_2 = 0x004D3578, PRESS_START = 0x004D3588, TO_CONTINUE = 0x004D3628 };
    credits_gone();
    R0 = who_has_won;
    F6 = 1.25_f;
    int second = who_has_won == 1;
    if (second ? second_alone() && !remaining(&credits_2, 90.0_f) : first_alone() && !remaining(&credits_1, -90.0_f)) return;
    if (words(second ? PLAYER_2 : PLAYER_1, second ? 90.0_f : -90.0_f, 80.0_f) &&
        words(PRESS_START, second ? 97.0_f : -97.0_f, 100.0_f) &&
        words(TO_CONTINUE, second ? 97.0_f : -97.0_f, 120.0_f)) seconds_show();
}
PORT(0042efb0) { words_make(); }

/* ---- the buttons --------------------------------------------------------------------------------------------------------------- */

static void is_it_on(void) {
    R0 = game_phase;
    set_flag(CARRY, game_phase == COUNTS);
}
PORT(0042ee00) { is_it_on(); }
static void start_pressed(void) {                  /* player R1. AR0 is where it says whether he plays */
    is_it_on();
    if (FLAGS & CARRY && !(R0 = goes_on)) {
        R0 = 1;
        if (*VIEW(uint32_t, AR0) == 1 && (R0 = who_has_won) != R1) {
            *EDIT(uint32_t, AR0) = R1 = 2;
            goes_on = R0 = 1;
        }
    }
    process_end();
}
PORT(0042ed80) { start_pressed(); }
static void start_of(uint32_t player) {
    if (player == 1 ? first_alone() && credits_1 < 0 : second_alone() && credits_2 < 0) {
        process_end();
        return;
    }
    R1 = player;
    AR0 = player == 1 ? REF(0x00538388u) : REF(0x00535E08u);               /* first_human, second_human */
    start_pressed();
}
PORT(0042ed00) { start_of(1); }
PORT(0042ed40) { start_of(2); }
/* Any other button takes a second away, and again every tenth frame while one is held. */
PORT(0042f690) {
    is_it_on();
    if (FLAGS & CARRY) process_start_once(HURRIES, HURRY);
    process_end();
}
PORT(0042f6c0) {
    if (step_now()) {
        R0 = game_phase;
        int held = game_phase == COUNTS && (R0 = (uint32_t)countdown) != 0;
        if (held) {
            any_button();
            held = FLAGS & CARRY;
        }
        if (!held) {
            process_end();
            return;
        }
    }
    in_a_hurry = R0 = 1;
    process_sleep(10, HURRIES, 1);
}

/* ---- all of it ------------------------------------------------------------------------------------------------------------------- */

void bodies_read(void) {
    body_loads = 1;
    R0 = character_1;
    R1 = 0;
    body_read();
    if (LEAVE) return;
    R1 = 1;
    R0 = character_2;
    body_read();
    if (!LEAVE) body_loads = 0;
}
static void shaft_begins(void) {
    enum { SMOKE_MODEL = 0x00509194 };             /* (guess: what it is) */
    scene_clear();
    if (LEAVE) return;
    AR0 = the_camera;
    OBJECT(AR0)->angles = vector{0.0_f, 0.0_f, F0 = 0.0_f};
    put(AR0, 0.0_f, 0.0_f, -4.0_f);
    AR4 = effect_light;
    put(AR4, 0.0_f, 0.0_f, 1.0_f);
    OBJECT(AR4)->flags = 0;
    near_the_end = in_a_hurry = 0;
    GLOBAL(uint32_t, 0x005380F0u) = 2;
    AR0 = the_walls;
    for (int i = 0; i <= MOST_WALLS; i++) *EDIT(uint32_t, AR0++) = R0 = 0;
    countdown = 10;
    R0 = 0;
    scene_is_plain();
    models_go(2);
    uint32_t r0 = R0, r1 = R1;
    bodies_read();
    if (LEAVE) return;
    R0 = r0;
    R1 = r1;
    for (int i = 0; i < 2 && !LEAVE; i++) {
        AR0 = REF(SMOKE_MODEL);
        model_read();
    }
}
PORT(0042ee30) { shaft_begins(); }

static void next_match_begins(void) {              /* of an endurance match */
    models_go_from_menus();
    scene_clear();
    if (LEAVE) return;
    R0 = (uint32_t)the_arena;
    arena_loads();
    if (LEAVE) return;
    kodes_reset();
    AR4 = REF(0x00533C7Cu);
    bodies_read();
    if (!LEAVE) port_go_on(SAME_AGAIN);
}
static void clears_and_goes(uint32_t where) {
    scene_clear();
    if (!LEAVE) port_go_on(where);
}
static void next_frame(uint32_t step) { process_sleep(1, AFTER_MATCH, step); }

/* Somebody fights the next opponent, or against the computer from the beginning. */
static void next_one(void) {
    scene_clear();
    if (LEAVE) return;
    both_are_players();
    if (!(FLAGS & CARRY)) {
        R0 = (uint32_t)rung;
        if (!rung) {
            process_call(LADDER, AFTER_MATCH, 14);
            return;
        }
    }
    port_go_on(NEXT_MATCH);
}

/* The seconds are over, or he has gone on: what happens then. */
static void silence(void) {
    R2 = 0;
    play_numbered();
}
static void end_of_it(void) {
    silence();
    if (LEAVE) return;
    R0 = goes_on;
    if (goes_on) {
        next_one();
        return;
    }
    R1 = 0;
    if (who_has_won == 1) {
        second_human = 0;
        R0 = first_human;
    } else {
        first_human = 0;
        R0 = second_human;
    }
    if (R0) {                                      /* the winner is a player, and has somebody else to fight */
        process_sleep(120, AFTER_MATCH, 13);
        return;
    }
    put_aside_too();
    R0 = WORDS;
    AR1 = REF(0x004D3598u);                        /* GAME OVER */
    R1 = 4;
    F3 = 0.0_f;
    F4 = -60.0_f;
    text_make_centred();
    if (LEAVE) return;
    take_back_too();
    process_sleep(60, AFTER_MATCH, 12);
}

/* He falls: from here on for one frame at a time, and with every new second. */
static void falls_on(int new_second) {
    if (new_second) {
        AR5 = 60;
        seconds_show();
        if (LEAVE) return;
    }
    walls_go_round();
    if (LEAVE) return;
    R0 = goes_on;
    if (goes_on) end_of_it();
    else next_frame(4);
}
static void shaft(void) {
    models_go(7);
    game_phase = R0 = COUNTS;
    shaft_begins();
    if (LEAVE) return;
    play_this(79);
    if (LEAVE) return;
    process_start(LIGHTS_FADE, 0);
    process_start(COLOUR_FADES, 0);
    walls_make();
    if (LEAVE) return;
    words_make();
    if (LEAVE) return;
    faller_make();
    if (LEAVE) return;
    faller = AR6;
    process_replace(TUMBLES, FALLS);
    AR4 = the_camera;
    OBJECT(AR4)->velocity.z = F0 = 0.0_f;
    falls_on(1);
}
static void nobody_came(void) {
    time_is_over = R0 = 1;
    next_frame(5);
}
/* The camera goes round him for 72 frames. */
static void camera_round(void) {
    camera_goes_round();
    if (LEAVE) return;
    struct object *he = OBJECT(AR6);
    he->position.z = he->position.z - 0.04_f;
    F4 = 0.005_f;
    he->position.x = F0 = he->position.x + F4;
    if (!--AR4) {
        play_sound(GLOBAL(int16_t, 0x004E0878u));
        near_the_end = R0 = 1;
        words_gone();
        if (!LEAVE) next_frame(7);
        return;
    }
    R0 = goes_on;
    if (goes_on) {
        end_of_it();
        return;
    }
    registers_aside();
    process_sleep(1, AFTER_MATCH, 6);
}
static int picture_is_last(void) {                 /* of the animation of AR6 */
    R0 = (uint32_t)OBJECT(AR6)->frame + 1;
    AR5 = OBJECT(AR6)->animation;
    return (int32_t)R0 == VIEW(struct animation, AR5)->count;
}
static void hits_the_ground(void) {
    for (AR0 = the_walls; (AR1 = *VIEW(ref, AR0++));) OBJECT(AR1)->velocity.z = F0 = 0.0_f;
    static const uint16_t ground[] = {GROUND_1, GROUND_2};
    for (uint32_t kind : ground) {
        object_find_kind(kind);
        if (FLAGS & ZERO) {
            end_of_it();
            return;
        }
        OBJECT(AR0)->velocity.z = F0 = 0.0_f;
    }
    silence();
    if (LEAVE) return;
    if (goro_falls()) {
        AR6 = faller;
        OBJECT(AR6)->spin = vector{F0 = 0.0_f, 0.0_f, 0.0_f};
        play_this(0x18BF);
        if (LEAVE) return;
    }
    AR0 = part_with(AR6, R0 = 2);
    AR0 = VIEW(struct part, AR0)->children.last;
    if (AR0) part_free(AR0, part_object(AR0));
    next_frame(9);
}

/* What comes first: who has won, and does a player have to go on? */
/* The next man to beat. Goro would come after the last one, and stands for nobody. */
static bool next_in_line(uint32_t &character) {
    character++;
#ifdef OMK4_APART
    if (roster_on) {                               /* then Gold's six come, and two of ours (roster.h) */
        if (character == GORO) character = KITANA;
        else if (character == NOOB_SAIBOT) character = BARAKA;
        else if (character == BELOKK) character = SMOKE;
        else if (character > CYBER_SUB_ZERO) character = GORO;
    }
#endif
    return character != GORO;
}
static void loser_may_go_on(uint32_t winner) {
    GLOBAL(uint32_t, winner == 1 ? 0x00536028u : 0x00538694u) = R0 = 0;    /* he begins with the first of all in turn again */
    R1 = winner;
    (winner == 1 ? streak_2 : streak_1) = 0;
    who_has_won = winner;
    R0 = first_human;
    if (first_human) R1 = second_human;
    if (!first_human || !second_human) {
        R2 = who_has_won;
        if (who_has_won != 1) R0 = R1;
        if (R0) {                                  /* the player has won against the computer */
            R0 = (uint32_t)rung + 1;
            body_count++;
            if (is_ultimate && (int32_t)R0 > 7) R0 = 7;
            rung = (int32_t)R0;
            process_call(shows_patience, AFTER_MATCH, 3);
            return;
        }
    }
    game_phase = R0 = ENDS;
    if (!is_endurance) {
        shaft();
        return;
    }
    if (!is_versus_endurance) {
        int is_beaten = (active_player == 1 && round_winner == 2) || (active_player == 2 && round_winner == 1);
        if (is_beaten) port_go_on(ENDURANCE_IS_OVER);
        else shaft();
        return;
    }
    arena_next();
    int first = round_winner == 1;
    (first ? health_2 : health_1) = (first ? run_meter_2 : run_meter_1) = 1.0_f;
    uint32_t &next = first ? character_2 : character_1;
    if (!next_in_line(next)) {
        port_go_on(ALL_BEATEN);
        return;
    }
    R0 = 0;
    scene_is_plain();
    process_call(shows_patience, AFTER_MATCH, 15);
}
static void goes_to(uint32_t where) {
    game_phase = 2;
    port_go_on(where);
}
static void match_is_over(void) {
    if (round_winner == 2) meat_1 = 0;             /* Meat is himself again when he has lost */
    if (round_winner == 1) meat_2 = 0;
    choice_comes_back();
    silence();
    if (LEAVE) return;
    goes_on = time_is_over = R0 = 0;
    if (is_all_pairs) {
        goes_to(NEXT_PAIR);
        return;
    }
    if (is_teams) {
        goes_to(TEAMS_GO_ON);
        return;
    }
    if (is_series) {
        goes_to(TOURNAMENT_GOES_ON);
        return;
    }
    somebody_plays();
    if (!(FLAGS & CARRY)) {
        clears_and_goes(TITLE);
        return;
    }
    find_winner();
    if (LEAVE) return;
    int first = AR2 == fighter_1;
    R0 = first ? streak_2 : streak_1;
    is_among_best();                               /* the loser */
    if (LEAVE) return;
    if (FLAGS & CARRY && !is_endurance) {
        R2 = first;
        process_call(enters_initials, AFTER_MATCH, first ? 1 : 2);
        return;
    }
    loser_may_go_on(first ? 1 : 2);
}

void after_match(void) {
    switch (step_now()) {
    default:
        match_is_over();
        return;
    case 1:
        loser_may_go_on(1);
        return;
    case 2:
        loser_may_go_on(2);
        return;
    case 3:
        port_go_on(NEXT_MATCH);
        return;
    case 4:
        if (--AR5 && !(R0 = in_a_hurry)) {
            falls_on(0);
            return;
        }
        in_a_hurry = 0;
        R0 = (uint32_t)countdown - 1;
        if ((int32_t)R0 < 0) {
            nobody_came();
            return;
        }
        countdown = (int32_t)R0;
        falls_on(1);
        return;
    case 5:
        walls_go_round();
        if (LEAVE) return;
        process_look_for(FALLS);
        if (FLAGS & CARRY) {
            nobody_came();
            return;
        }
        F0 = F1 = F7 = 0.0_f;
        F3 = 4.0_f;
        F2 = OBJECT(AR4)->position.z + F3;
        F6 = 0.011_f;
        AR4 = 72;
        camera_round();
        return;
    case 6:
        registers_back();
        camera_round();
        return;
    case 7:
        R0 = goes_on;
        if (goes_on) {
            end_of_it();
            return;
        }
        if (!picture_is_last()) {
            next_frame(7);
            return;
        }
        object_stop(AR6);
        if (LEAVE) return;
        ground_make();
        if (LEAVE) return;
        animation_begins(0x004FDDD8u);
        if (!LEAVE) next_frame(8);
        return;
    case 8:
        if (!picture_is_last()) next_frame(8);
        else hits_the_ground();
        return;
    case 9:
        object_stop(AR6);
        if (LEAVE) return;
        play_sound(GLOBAL(int16_t, 0x004E0880u));
        process_call(camera_shakes, AFTER_MATCH, 10);
        return;
    case 10:
        process_sleep(15, AFTER_MATCH, 11);
        return;
    case 11:
        pool_makes();
        if (!LEAVE) end_of_it();
        return;
    case 12:
        clears_and_goes(TITLE);
        return;
    case 13:                                       /* with somebody else, as if he had gone on */
        next_one();
        return;
    case 14:
        arena_next();
        R0 = (uint32_t)the_arena;
        arena_loads();
        if (!LEAVE) port_go_on(THIS_ARENA);
        return;
    case 15:
        next_match_begins();
    }
}
PORT(0042d230) { after_match(); }
