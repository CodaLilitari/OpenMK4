/* What the game shows while nobody plays: films, the best players and fights between two drones, one after the other.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { TOUR = 0x00401B70u, MAKERS = 0x00402350u, TITLE = 0x00402540u, TITLE_RISES = 0x00402B40u, EMBLEM = 0x00402C10u, WHO_FIGHTS = 0x00402DE0u,
       DEMO_FIGHT = 0x00402F60u, DEMO_ENDS = 0x00403070u, DEMO_BEGINS = 0x00403170u, DEMO_FINISH = 0x004032D0u, BEST_PLAYERS = 0x00403670u,
       THE_BEST_ONE = 0x00403D60u, LETTER_LANDS = 0x004046D0u, A_WHILE = 0x004048B0u, LETTER_SOON = 0x00404620u, FILMS = 0x00404920u,
       DEMO_WORDS = 0x004A2060u, WATCH_START = 0x004A2150u, MAIN_MENU = 0x004A2A50u };
enum { PICTURE = 31, TITLE_LINE = 655, TITLE_OBJECT = 49, TEXT = 10 };                 /* kinds of objects */
#define tours        GLOBAL(uint32_t, 0x0053811Cu)     /* how often all of it has been shown */

static void no_sound(void) { play_this(0); }
static void sounds_for(uint32_t bank) { banks_read(bank, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu); }
static void gets_dark(uint32_t speed, uint32_t back, uint32_t step) {
    R1 = speed;
    process_call(screen_gets_dark, back, step);
}

/* ---- the tour ------------------------------------------------------------------------------------------------------------ */

static void at(uint32_t routine, uint32_t step) {
    process_call((void (*)(void))(uintptr_t)routine, TOUR, step);
}
PORT(00401b70) {
    enum { GAMES = 0x0053FD68u };
again:
    process_forget_callers();
    uint32_t step = step_now();
    switch (step) {
    case 0:
        R0 = 0;
        scene_is_plain();
        process_sleep(1, TOUR, 1);
        return;
    case 1:
        models_go(9);
        no_sound();
        if (LEAVE) return;
        scene_number = 0;
        game_phase = R0 = 2;
        no_sound();
        if (LEAVE) return;
        scores_reset();
        if (LEAVE) return;
        is_silent = tours = first_human = second_human = R0 = 0;
        process_sleep(1, TOUR, 2);
        return;
    default:
        if (++tours > 3) is_silent = 1;
        [[fallthrough]];
    case 2:
        R0 = 0;
        for (uint32_t i = 0; i < 4; i++) GLOBAL(uint32_t, GAMES + 4 * i) = 0;              /* nobody is Meat */
        sounds_for(30);
        at(MAIN_MENU, 3);
        return;
    case 3:
        sounds_for(22);
        if (film_plays(0, 1)) goto again;
        [[fallthrough]];
    case 4:
        no_sound();
        if (LEAVE) return;
        sounds_for(30);
        at(MAKERS, 5);
        return;
    case 5: at(TITLE, 6); return;
    case 6:
        random_chance(R0 = 100);                   /* out of a thousand */
        at(WHO_FIGHTS, FLAGS & CARRY ? 7 : 9);
        return;
    case 7: at(DEMO_FINISH, 8); return;
    case 9: at(DEMO_FIGHT, 10); return;
    case 8: case 10:
        models_go(8);
        sounds_for(28);
        at(THE_BEST_ONE, 11);
        return;
    case 11:
        sounds_for(30);
        at(BEST_PLAYERS, 12);
        return;
    case 12: at(EMBLEM, 13); return;
    case 13: {
        #define since_film GLOBAL(uint32_t, 0x00538368u)
        if (++since_film == 4) {
            if (film_plays(35, 1)) goto again;
            since_film = 0;
        }
        at(WHO_FIGHTS, 14);
        return;
    }
    case 14: at(DEMO_FIGHT, 15); return;
    case 15:
        models_go(8);
        sounds_for(30);
        process_start(WATCH_START, 0);
        sounds_for(28);
        at(THE_BEST_ONE, 16);
        return;
    case 16:
        sounds_for(30);
        at(BEST_PLAYERS, 17);
        return;
    case 17: at(FILMS, 18); return;
    case 18: at(WHO_FIGHTS, 19); return;
    case 19: at(DEMO_FINISH, 20); return;
    }
}

/* ---- pictures ---------------------------------------------------------------------------------------------------------------- */

/* Nothing is left of the scene before. */
void scene_for_title(void) {
    static const uint8_t groups[] = {2, 3, 4, 5, 7};
    for (uint32_t group : groups) models_go(group);
    scene_clear();
    if (LEAVE) return;
    for (int i = 0; i < 2; i++) {
        AR0 = REF(0x00504BA0u);
        model_read();
        if (LEAVE) return;
    }
    nobody_yet();
    R0 = 0;
    scene_is_plain();
    AR0 = the_camera;
    struct object *camera = OBJECT(AR0);
    camera->angles = vector{0.0_f, 0.0_f, 0.0_f};
    camera->position = vector{0.0_f, 0.0_f, F0 = -7.5_f};
}
PORT(00403c90) { scene_for_title(); }

static int flat_there(uint32_t mesh, fixed x) {
    AR1 = REF(mesh);
    flat_from_mesh();
    if (LEAVE) return 0;
    OBJECT(AR0)->position.x = x;
    OBJECT(AR0)->kind = R0 = PICTURE;
    return 1;
}
PORT(00402350) {
    uint32_t step = step_now();
    if (step == 1) {
        gets_dark(4, MAKERS, 2);
        return;
    }
    if (step) {
        process_return();
        return;
    }
    scene_clear();
    if (LEAVE) return;
    scene_number = 3;
    process_start(WATCH_START, 0);
    for (int i = 0; i < 2; i++) {
        AR0 = REF(0x00504BACu);
        model_read();
        if (LEAVE) return;
    }
    for (int i = 0; i < 2; i++) {
        if (!flat_there(i ? 0x005062A4u : 0x00506288u, i ? 119.0_f : -80.0_f)) return;
        show_flat(drawn_fe18, AR0, 0xC2);
        lit_from_camera();
    }
    process_sleep(480, MAKERS, 1);
}

/* The dragon comes towards us, and the title out of both sides. Both halves of it are lifted then by a list of steps. */
PORT(00402b40) {
    if (!step_now()) {
        play_this(845);
        if (LEAVE) return;
        AR6 = REF(0x004D3760u);
    }
    R0 = *VIEW(uint32_t, AR6);
    AR6++;
    if (!R0) {
        process_return();
        return;
    }
    F1 = OBJECT(AR4)->position.y + F0;
    OBJECT(AR4)->position.y = OBJECT(AR5)->position.y = F1;
    process_sleep(2, TITLE_RISES, 1);
}
static void title_fades(void) { gets_dark(10, TITLE, 9); }
static void title_begins(void) {
    scene_for_title();
    if (LEAVE) return;
    scene_number = 4;
    process_start(WATCH_START, 0);
    for (int i = 0; i < 2; i++) {
        AR0 = REF(0x00504BB8u);
        model_read();
        if (LEAVE) return;
    }
    AR1 = REF(0x005062C0u);
    flat_from_mesh();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        title_fades();
        return;
    }
    OBJECT(AR0)->position.x = 0.0_f;
    OBJECT(AR0)->position.y = 100.0_f;
    OBJECT(AR0)->kind = R0 = TITLE_LINE;
    show_flat(drawn_fe10, AR0, 0xA2);
    AR1 = REF(0x00504D18u);
    object_from_model();
    if (LEAVE) return;
    struct object *it = OBJECT(AR0);
    it->position = vector{0.0_f, 0.0_f, -6.3_f};
    it->angles.y = 0.04_f;
    it->kind = R0 = TITLE_OBJECT;
    object_show_world(AR0);
    if (FLAGS & ZERO) {
        title_fades();
        return;
    }
    lit_from_camera();
    it->flags |= 0x80000;
    it->angles.x = 3.1415_f;
    it->velocity.z = 0.07_f;
    it->spin.x = F0 = 0.05_f;
    play_this(305);
    if (!LEAVE) process_sleep(1, TITLE, 1);
}
PORT(00402540) {
    #define line_below SELF->spare[5]
    #define left_half  SELF->spare[3]
    #define right_half SELF->spare[4]
    switch (step_now()) {
    case 0:
        title_begins();
        return;
    case 1:
        play_this(8);
        if (!LEAVE) process_sleep(186, TITLE, 2);
        return;
    case 2:
        AR1 = REF(0x005062DCu);
        flat_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            title_fades();
            return;
        }
        line_below = AR0;
        OBJECT(AR0)->position.x = 0.0_f;
        OBJECT(AR0)->position.y = F0 = 1.0_f;
        show_flat(drawn_fe10, AR0, 0xA2);
        object_free_kind(TITLE_OBJECT);
        process_sleep(60, TITLE, 3);
        return;
    case 3:
        if (!flat_there(0x00506250u, -300.0_f)) return;
        left_half = AR0;
        show_flat(drawn_fe10, AR0, 0xA2);
        OBJECT(AR0)->velocity.x = F0 = 10.0_f;
        AR4 = AR0;
        lit_from_camera();
        if (!flat_there(0x0050626Cu, 299.0_f)) return;
        right_half = AR0;
        show_flat(drawn_fe10, AR0, 0xA2);
        AR5 = AR0;
        OBJECT(AR0)->velocity.x = F0 = -10.0_f;
        lit_from_camera();
        process_sleep(20, TITLE, 4);
        return;
    case 4:
        OBJECT(AR4)->velocity.x = OBJECT(AR5)->velocity.x = F0 = 0.0_f;
        object_free_kind(TITLE_LINE);
        play_this(9);
        if (!LEAVE) process_sleep(1, TITLE, 5);
        return;
    case 5:
        process_call((void (*)(void))(uintptr_t)TITLE_RISES, TITLE, 6);
        return;
    case 6:
        process_sleep(90, TITLE, 7);
        return;
    case 7:
        process_sleep(420, TITLE, 8);
        return;
    case 8:
        title_fades();
        return;
    default:
        process_return();
    }
}

/* The emblem turns once. */
PORT(00402c10) {
    switch (step_now()) {
    case 0:
        scene_for_title();
        if (LEAVE) return;
        scene_number = 10;
        picture_for_words();
        if (LEAVE) return;
        process_start(WATCH_START, 0);
        AR1 = REF(0x00504CFCu);
        object_from_model();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            OBJECT(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
            OBJECT(AR0)->kind = R0 = 9;
            object_show_world(AR0);
            AR6 = AR0;
            AR0 = effect_light;
            OBJECT(AR0)->position = vector{0.0_f, 0.0_f, -2.1_f};
            struct object *emblem = OBJECT(AR6);
            emblem->light = AR0;
            emblem->flags |= 0x80000;
            emblem->spin.y = F0 = number_in(3217);                  /* 2 pi in 128 frames */
            process_sleep(384, EMBLEM, 1);
            return;
        }
        [[fallthrough]];
    case 1:
        gets_dark(3, EMBLEM, 2);
        return;
    default:
        models_go(9);
        process_return();
    }
}

/* One of sixteen films, the next one each time. */
PORT(00404920) {
    #define last_film GLOBAL(int32_t, 0x0053FD10u)
    if (step_now()) {
        process_return();
        return;
    }
    if (++last_film >= 16) last_film = 0;
    R0 = (uint32_t)last_film;
    models_go_from_menus();
    if (film_plays(R0 + 3, 1) == FILM_ENDED) {
        process_kill_others();
        scene_clear();
        back_to_title();
        return;
    }
    process_sleep(1, FILMS, 1);
}

/* ---- fights between two drones ----------------------------------------------------------------------------------------------- */

/* They are drawn from the first twelve. The fifth try for the second one counts even if both are the same then. */
static void two_are_drawn(void) {
    enum { DRAWN_FROM = 12 };
    character_1 = random_below(R0 = DRAWN_FROM);
    for (int tries = 5; tries; tries--) {
        random_below(R0 = DRAWN_FROM);
        if (R0 != character_1) break;
    }
    character_2 = R0;
}
PORT(00428070) { two_are_drawn(); }
static void they_are_read(void) {
    models_go(6);
    two_are_drawn();
    AR4 = REF(0x00533C7Cu);
    body_loads = 1;
    R0 = character_1;
    R1 = 0;
    body_read();
    if (LEAVE) return;
    AR4 = REF(0x00538150u);
    R0 = character_2;
    R1 = 1;
    body_read();
    if (LEAVE) return;
    body_loads = 0;
    models_read_now();
}
PORT(00402ed0) { they_are_read(); }
PORT(00402de0) {                                   /* who it will be */
    if (step_now()) {
        process_return();
        return;
    }
    scene_number = 5;
    R0 = 10;
    R0 = random_below(10) + 1;
    match_shown = R0;
    two_are_drawn();
    they_are_read();
    if (LEAVE) return;
    models_go(8);
    process_call((void (*)(void))0x00491980, WHO_FIGHTS, 1);
}
static void demo_begins(void) {                    /* for process_call */
    switch (step_now()) {
    case 0: case 1:
        models_go(4);
        scene_clear();
        if (LEAVE) return;
        models_for_fight();
        models_read_now();
        characters_read(character_1, character_2);
        scene_clear();
        if (LEAVE) return;
        process_start(DEMO_WORDS, 0);
        process_start(WATCH_START, 0);
        process_call((void (*)(void))0x004228A0, DEMO_BEGINS, 2);
        return;
    case 2:
        fights_go_on = R0 = 0;
        process_sleep(4, DEMO_BEGINS, 3);
        return;
    default:
        arena_music();
        R0 = 3;
        picture_set_layer(R0);
        process_return();
    }
}
PORT(00403170) { demo_begins(); }
static void demo_ends(void) {                      /* for process_call, and instead of what a process does */
    switch (step_now()) {
    case 0:
        no_sound();
        if (!LEAVE) process_sleep(1, DEMO_ENDS, 1);
        return;
    case 1:
        last_music();
        if (!LEAVE) gets_dark(5, DEMO_ENDS, 2);
        return;
    default:
        scene_for_title();
        if (!LEAVE) process_return();
    }
}
PORT(00403070) { demo_ends(); }
PORT(00402f60) {                                   /* fifteen seconds of a fight */
    switch (step_now()) {
    case 0:
        scene_number = 7;
        rounds_1 = 1;
        rounds_2 = R0 = 0;
        process_call(demo_begins, DEMO_FIGHT, 1);
        return;
    case 1:
        process_sleep(160, DEMO_FIGHT, 2);
        return;
    case 2:
        fights_go_on = R0 = 1;
        process_sleep(900, DEMO_FIGHT, 3);
        return;
    default:
        demo_ends();
    }
}
/* And one that shows a fatality: neither has any health left. It is over sooner if the drones take too long. */
PORT(004032d0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        process_call(demo_begins, DEMO_FINISH, 1);
        return;
    case 1:
        scene_number = 6;
        rounds_1 = rounds_2 = 2;
        health_1 = health_2 = F0 = 0.01_f;
        process_sleep(160, DEMO_FINISH, 2);
        return;
    case 2:
        fights_go_on = R0 = 1;
        R5 = 300;
        process_sleep(1, DEMO_FINISH, 3);
        return;
    case 3:
        if (!--R5) break;
        R0 = round_winner;
        if (round_winner) {
            announce_finish();
            if (LEAVE) return;
            R5 = 420;
            step = 4;
        }
        process_sleep(1, DEMO_FINISH, step);
        return;
    case 4:
        GLOBAL(uint32_t, 0x00535F18u) = R0 = 0;
        if (!--R5) break;
        R0 = finishing_move;
        if (!finishing_move) {
            process_sleep(1, DEMO_FINISH, 4);
            return;
        }
        [[fallthrough]];
    case 5:
        R5 = 240;
        process_sleep(1, DEMO_FINISH, 6);
        return;
    case 6:
        if (!--R5) break;
        R0 = finish_is_over;
        if (R0) process_call(demo_ends, DEMO_FINISH, 7);
        else process_sleep(1, DEMO_FINISH, 6);
        return;
    case 7:                                        /* only the word is left */
        AR1 = REF(0x0050B814u);
        flat_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_return();
            return;
        }
        OBJECT(AR0)->position.x = OBJECT(AR0)->position.y = F0 = 0.0_f;
        show_flat(drawn_fe10, AR0, 0xA2);
        no_sound();
        if (!LEAVE) process_sleep(1, DEMO_FINISH, 8);
        return;
    case 8:
        play_this(61);
        if (!LEAVE) process_sleep(60, DEMO_FINISH, 9);
        return;
    case 9:
        play_this(3090);
        if (!LEAVE) process_sleep(120, DEMO_FINISH, 10);
        return;
    default:
        process_return();
        return;
    }
    demo_ends();
}

/* ---- the best players -------------------------------------------------------------------------------------------------------------- */

#define WINS_IN_A_ROW REF(0x004D3398u)
static void heading(uint32_t text) {
    best_checked();
    put_aside_too();
    AR1 = REF(text);
    R0 = TEXT;
    R1 = 4;
    F3 = 0.0_f;
    F4 = -100.0_f;
    text_make_centred();
    if (!LEAVE) take_back_too();
}
static int in_the_list(void) {                     /* what has just been made */
    if (LEAVE || FLAGS & ZERO) return 0;
    OBJECT(AR0)->position.z = F5;
    return 1;
}
static int list_number(fixed right) {
    R1 = 4;
    R2 = TEXT;
    F3 = right;
    R6 = 1;
    number_up_to();
    return in_the_list();
}
static int list_text(ref text, fixed x) {
    AR1 = text;
    R0 = TEXT;
    R1 = 4;
    F3 = x;
    text_make();
    return in_the_list();
}
/* A line for each of the fifteen: his place, his initials and how often he has won. 0 if there was no room for all. */
static int list_shown(void) {
    enum { ENTRIES = 15 };
    #define LETTERS_1 REF(0x00533CF0u)             /* room for a word for each letter, */
    #define LETTERS_2 REF(0x005360C0u)             /* and a byte */
    F5 = 1.5_f;
    SELF->local[0] = R0 = 1;
    F4 = -125.0_f;
    AR2 = THE_BEST;
    for (;;) {
        R0 = SELF->local[0];
        if (!list_number(-200.0_f)) return 0;
        AR1 = LETTERS_1;
        *EDIT(uint32_t, AR1++) = '.';
        R0 = ' ';
        for (int i = 0; i < 2; i++) *EDIT(uint32_t, AR1++) = R0;
        for (int i = 0; i < 3; i++) {
            number_get();
            AR2++;
            *EDIT(uint32_t, AR1++) = R0;
        }
        *EDIT(uint32_t, AR1) = R0 = 0;
        AR0 = LETTERS_1;
        AR1 = LETTERS_2;
        letters_packed();
        if (!list_text(AR1, -200.0_f)) return 0;
        number_get();
        AR2++;
        if (!list_number(-30.0_f) || !list_text(WINS_IN_A_ROW, 0.0_f)) return 0;
        F4 += 21.0_f;
        R0 = ++SELF->local[0];
        if (R0 > ENTRIES) return 1;
    }
}
PORT(00403670) {
    uint32_t step = step_now();
    if (step > 1) {
        models_go(9);
        process_return();
        return;
    }
    if (!step) {
        scene_clear();
        if (LEAVE) return;
        scene_number = 9;
        process_start(WATCH_START, 0);
        picture_for_words();
        if (LEAVE) return;
        heading(0x004D3388u);                      /* BEST KOMBATANTS */
        if (LEAVE) return;
        if (!(FLAGS & ZERO) && list_shown()) {
            process_sleep(260, BEST_PLAYERS, 1);
            return;
        }
        if (LEAVE) return;
    }
    gets_dark(10, BEST_PLAYERS, 2);
}

/* The first of them alone: his three initials fly past us, one after the other. */
#define this_long GLOBAL(uint32_t, 0x0053FFE8u)
PORT(004048b0) {                                   /* and the process keeps its registers */
    if (!step_now()) {
        registers_aside();
        process_sleep(this_long, A_WHILE, 1);
        return;
    }
    registers_back();
    if (!LEAVE) process_return();
}
static void waits(uint32_t frames, uint32_t step) {
    this_long = frames;
    process_call((void (*)(void))(uintptr_t)A_WHILE, THE_BEST_ONE, step);
}
PORT(00404620) {                                   /* somebody says the letter AR6 */
    if (!step_now()) {
        process_sleep(15, LETTER_SOON, 1);
        return;
    }
    R0 = AR6;
    letter_said();
    if (!LEAVE) process_end();
}
static void letter_lands(void) {                   /* for process_call: and the ground shakes */
    struct process *self = SELF;
    if (!step_now()) {
        process_push(AR4);
        process_push(AR5);
        process_push(AR6);
        registers_aside();
        play_this(300);
        if (!LEAVE) process_call(camera_shakes, LETTER_LANDS, 1);
        return;
    }
    registers_back();
    AR0 = self->stack -= 3;
    AR6 = *VIEW(ref, AR0 + 2);
    AR5 = *VIEW(ref, AR0 + 1);
    AR4 = *VIEW(ref, AR0);
    process_return();
}
PORT(004046d0) { letter_lands(); }

static void best_one_ends(void) {
    models_go(9);
    process_return();
}
static void best_one_begins(void) {
    R0 = tours;
    TESTED = R0 & 1;
    if (TESTED) {                                  /* only every other time */
        best_one_ends();
        return;
    }
    for (uint32_t group = 2; group <= 7; group++) models_go(group);
    scene_number = 8;
    R0 = tours;
    if (tours <= 7) is_silent = R0 = 0;
    entering_begins();
    if (LEAVE) return;
    process_start(WATCH_START, 0);
    picture_for_words();
    if (LEAVE) return;
    play_this(80);
    if (LEAVE) return;
    heading(0x004D33A8u);                          /* THE GREATEST WARRIOR IS */
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        best_one_ends();
        return;
    }
    OBJECT(AR0)->position.z = F0 = 1.1_f;
    AR4 = initials;
    AR2 = THE_BEST;
    for (int i = 0; i < 3; i++) {
        number_get();
        *EDIT(uint32_t, AR4++) = R0;
        AR2++;
    }
    number_get();
    put_aside_for_text();
    R1 = 4;
    R2 = TEXT;
    F3 = -90.0_f;
    F4 = 100.0_f;
    R6 = 1;
    number_up_to();
    if (LEAVE) return;
    take_back_after_text();
    if (!(FLAGS & ZERO)) {
        put_aside_too();
        R0 = TEXT;
        AR1 = WINS_IN_A_ROW;
        R1 = 4;
        F3 = -80.0_f;
        F4 = 100.0_f;
        text_make();
        if (LEAVE) return;
        take_back_too();
    }
    random_chance(R0 = 10);
    if (FLAGS & CARRY) {                           /* once in a hundred times it is someone else */
        ref his = initials;
        EDIT(uint32_t, his)[0] = 'M';
        EDIT(uint32_t, his)[1] = 'K';
        EDIT(uint32_t, his)[2] = R0 = '5';
    }
    initials_as_places();
    initials_show();
    if (LEAVE) return;
    OBJECT(effect_light)->position = vector{-2.0_f, -2.0_f, -9.0_f};
    OBJECT(the_camera)->position.y = -0.3_f;
    OBJECT(the_camera)->position.z = F0 = -11.0_f;
    AR6 = initials;
    AR5 = REF(0x004D37A0u);                        /* the kinds of the three objects */
    AR4 = AR7 + offsetof(struct process, local) / 4;
    for (IR0 = 0; IR0 < 3; IR0++) {
        R0 = *VIEW(uint32_t, AR5++);
        find_kind();
        *EDIT(ref, AR4 + IR0) = AR0;
    }
    F6 = 0.076_f;
    F7 = 0.009_f;
    for (IR0 = 0; IR0 < 3; IR0++) {
        AR0 = *VIEW(ref, AR4 + IR0);
        OBJECT(AR0)->position.z = F0 = 8.25_f;
        OBJECT(AR0)->spin.y = F6;
        F6 += F7;
        F7 = 0.005_f;
    }
    waits(15, 1);
}
PORT(00403d60) {
    switch (step_now()) {
    case 0:
        best_one_begins();
        return;
    case 1:
        play_sound(GLOBAL(int16_t, 0x004E0898u));
        waits(90, 2);
        return;
    case 2:
        AR5 = REF(0x004D3790u);                    /* when the next one comes */
        F6 = 0.0_f;
        F2 = -0.275_f;
        AR0 = *VIEW(ref, AR4);
        OBJECT(AR0)->velocity.z = F2;
        IR0 = 0;
        waits(*VIEW(uint32_t, AR5++), 3);
        return;
    case 3:
        AR0 = *VIEW(ref, AR4 + IR0);
        OBJECT(AR0)->velocity.z = OBJECT(AR0)->angles.y = OBJECT(AR0)->spin.y = F6;
        IR1 = IR0 + 1;
        if ((int32_t)IR1 <= 2) {
            AR0 = *VIEW(ref, AR4 + IR1);
            OBJECT(AR0)->velocity.z = F2;
        }
        R0 = *VIEW(uint32_t, AR6 + IR0);
        {
            struct pointers kept = POINTERS;
            uint32_t r2 = R2;
            AR6 = R0;
            process_start(LETTER_SOON, 0);
            POINTERS = kept;
            R2 = r2;
        }
        process_call(letter_lands, THE_BEST_ONE, 4);
        return;
    case 4:
        if ((int32_t)++IR0 <= 2) waits(*VIEW(uint32_t, AR5++), 3);
        else waits(80, 5);
        return;
    case 5:
        play_this(24);
        if (LEAVE) return;
        R0 = tours;
        if (tours > 3) {
            is_silent = R0 = 1;
            process_sleep(180, THE_BEST_ONE, 6);
            return;
        }
        [[fallthrough]];
    case 6:
        gets_dark(4, THE_BEST_ONE, 7);
        return;
    default:
        best_one_ends();
    }
}
