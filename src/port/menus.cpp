/* The menus. The two players share the highlight, and whoever made the choice is the one who plays.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* ---- the buttons --------------------------------------------------------------------------------------------- */

/* The first four groups are of both players together, the last four of each by himself. An entry holds three addresses. A
 * button that is held is 0 at the source and 1 in the third word, and 1 in the second only in the frame in which it went
 * down. */
struct button_group { uint32_t source, pressed, held; };
#define GROUPS       REF(0x004F0FD0u)
#define menu_extra   REGISTER(0x004D30BCu)         /* what the second words point to */
#define menu_actions REGISTER(0x004D30B8u)

uint32_t menu_read_buttons(void) {
    uint32_t down = 0;
    for (unsigned i = 0; i < 8; i++) {
        const struct button_group *g = VIEW(struct button_group, GROUPS) + i;
        down = ~REGISTER(g->source);
        REGISTER(g->pressed) = down & ~REGISTER(g->held);
        REGISTER(g->held) = down;
    }
    return down;
}
PORT(004a1d20) { c->result = menu_read_buttons(); }

int menu_back(void) { return (menu_actions & 0x22) || (menu_keys & 0x4040); }
PORT(004a1ad0) { c->result = (uint32_t)menu_back(); }
PORT(004a1c10) { c->result = 0; }

/* Any of a player's buttons that may stand for yes. */
int  player_1_chooses(void) { return (menu_actions & 7) || (menu_keys & 0x70); }
int  player_2_chooses(void) { return (menu_actions & 0x70) || (menu_keys & 0x7000); }
PORT(004a1af0) { c->result = (uint32_t)player_1_chooses(); }
PORT(004a1b40) { c->result = (uint32_t)player_2_chooses(); }

/* Or the Enter key, once for each time it goes down, unless something else wants it (guess). */
int menu_choose(void) {
    enum { ENTER = 13 };
    #define enter_was_down GLOBAL(uint32_t, 0x004F0FC8u)
    if (((uint32_t (*)(uint32_t))0x004B4870)(ENTER)) {
        int was_down = GLOBAL(uint32_t, 0x00AB2214u) || enter_was_down;
        if (!was_down) active_player = 1;
        enter_was_down = 1;
        if (!was_down) return 1;
    } else {
        enter_was_down = 0;
    }
    if (player_1_chooses()) active_player = 1;
    else if (player_2_chooses()) active_player = 2;
    else return 0;
    return 1;
}
PORT(004a1b90) { c->result = (uint32_t)menu_choose(); }

static int player_accepts(unsigned player) {
    return player == 1 ? (menu_actions & 1) || (menu_keys & 0x10) || (menu_starts & 4)
                       : (menu_actions & 0x10) || (menu_keys & 0x1000) || (menu_starts & 0x20);
}
int menu_accept(void) {
    if (player_accepts(1)) active_player = 1;
    else if (player_accepts(2)) active_player = 2;
    else return 0;
    return 1;
}
PORT(004a1c20) { c->result = (uint32_t)player_accepts(1); }
PORT(004a1c50) { c->result = (uint32_t)player_accepts(2); }
PORT(004a1c80) { c->result = (uint32_t)menu_accept(); }

int menu_start(void) { return !!(menu_starts & 0x24); }
PORT(004a1cb0) { c->result = !!(menu_starts & 4); }
PORT(004a1cc0) { c->result = !!(menu_starts & 0x20); }
PORT(004a1cd0) { c->result = (uint32_t)menu_start(); }
int menu_any(void) { return menu_keys || menu_actions || menu_starts || menu_extra; }
PORT(004a1cf0) { c->result = (uint32_t)menu_any(); }

/* The sounds of a menu. */
void menu_sound_moved(void) { R2 = 805; play_numbered(); }
void menu_sound_chosen(void) { R2 = 800; play_numbered(); }
PORT(004a1ab0) { menu_sound_moved(); }
PORT(004a1ac0) { menu_sound_chosen(); }

/* ---- bars, the cursor and text --------------------------------------------------------------------------------- */

/* scene.cpp takes them away again. */
#define line_count GLOBAL(int32_t, 0x005416C8u)
#define line(i)    GLOBAL(ref, 0x005416D0u + 4 * (uint32_t)(i))

/* The object AR0 gets another size. */
void menu_size(fixed scale) {
    ref object = AR0;
    if (!object_number_parts(object)) return;
    object_add_motions(object);
    AR0 = OBJECT(object)->parts;
    AR1 = PART(AR0)->motion;
    R0 = MOTION(AR1)->flags |= SIZED;
    MOTION(AR1)->size = scale;
    AR0 = object;
}
PORT(004a1d90) { menu_size(number_in(c->argument[0])); }

/* The cursor stays out of sight until it is given a place. */
void menu_cursor(uint32_t mesh) {
    if (the_cursor) return;
    AR1 = REF(mesh);
    if (!flat_from_mesh()) return;
    the_cursor = AR0;
    show_flat(drawn_fe14, AR0, 0xA2);
    OBJECT(AR0)->position = vector{0.0_f, -4000.0_f, 1.0_f};
}
PORT(004a1e10) { menu_cursor(c->argument[0]); }

void menu_bar(uint32_t mesh, fixed x, fixed y, fixed z) {
    AR1 = REF(mesh);
    if (!flat_from_mesh()) return;
    line(line_count) = AR0;
    line_count++;
    show_flat(drawn_fe14, AR0, 0xA2);
    OBJECT(AR0)->position = vector{x, y, z};
}
PORT(004a1ef0) { menu_bar(c->argument[0], number_in(c->argument[1]), number_in(c->argument[2]), number_in(c->argument[3])); }

enum { MENU_TEXT = 0xA000 };                       /* the kind of object */
static void menu_text_at(uint32_t text, fixed x, fixed y, int centred) {
    put_aside_too();
    AR1 = REF(text);
    R0 = MENU_TEXT;
    R1 = 4;
    F3 = x;
    F4 = y;
    if (centred) text_make_centred();
    else text_make();
    if (!LEAVE) take_back_too();
}
void menu_text(uint32_t text, fixed x, fixed y) { menu_text_at(text, x, y, 0); }
void menu_centre(uint32_t text, fixed y) { menu_text_at(text, 0.0_f, y, 1); }
PORT(004a1f70) { menu_centre(c->argument[0], number_in(c->argument[1])); }
PORT(004a1fd0) { menu_text(c->argument[0], number_in(c->argument[1]), number_in(c->argument[2])); }

void menu_place(ref object, uint32_t point) { OBJECT(object)->position = GLOBAL(const struct vector, point); }
PORT(004a2030) {
    menu_place(c->argument[0], c->argument[1]);
    c->result = GLOBAL(uint32_t, c->argument[1] + 8);
}

/* ---- the demonstration --------------------------------------------------------------------------------------- */

enum { DEMO_WORDS = 0x004A2060u, WATCH_START = 0x004A2150u, TITLE = 0x004200B0u, GAME = 0x1000 };

/* The second line blinks: every quarter of a second it goes where nobody can see it, or comes back. AR4 is the address of its
 * height. */
PORT(004a2060) {
    if (!step_now()) {
        menu_centre(0x004D0258u, -100.0_f);        /* DEMO MODE */
        menu_centre(0x004D0268u, 135.0_f);         /* Press Any Button To Start */
        OBJECT(AR0)->position.z = 1.25_f;
        AR4 = ADDRESS(AR0) + 0x58;
    } else {
        fixed &height = GLOBAL(fixed, AR4);
        height = height == 135.0_f ? 500.0_f : 135.0_f;
    }
    process_sleep(15, DEMO_WORDS, 1);
}

void back_to_title(void) {
    R0 = 0;
    scene_is_plain();
    AR2 = TITLE;
    R2 = GAME;
    process_create(AR2);
    if (!LEAVE) process_end();
}
PORT(004a2110) { back_to_title(); }

PORT(004a2150) {
    switch (step_now()) {
    case 1:
        if (menu_any()) {
            R2 = 0;
            play_numbered();
            R2 = 72;
            play_numbered();
            process_kill_others();
            R1 = 6;
            process_call(screen_gets_dark, WATCH_START, 2);
            return;
        }
        [[fallthrough]];
    case 0:
        process_sleep(1, WATCH_START, 1);
        return;
    default:
        scene_clear();
        back_to_title();
    }
}

/* ---- from the menu to a game -------------------------------------------------------------------------------- */

enum { FIRST_ARENA = 0x004200D0u, BEGIN_MATCH = 0x004202C0u, PRACTICE_MENU = 0x004A33D0u, ENDURANCE_OF_TWO = 0x004A2420u };

void scores_reset(void) {
    R0 = 0;
    rung = 0;
    GLOBAL(uint32_t, 0x00535E90u) = 0;
    if (!is_series && !is_teams) match_shown = 0;
    GLOBAL(uint32_t, 0x00528A80u) = 0;
    GLOBAL(uint32_t, 0x00535F0Cu) = 0;
    GLOBAL(uint32_t, 0x0053FD10u) = 0;
    streak_1 = 0;
    streak_2 = 0;
    GLOBAL(uint32_t, 0x00533DC4u) = 0;
}
PORT(00404680) { scores_reset(); }

/* What was read for the menus, the choice of a character and the other scenes between matches is not needed any more. */
void models_go_from_menus(void) {
    static const uint8_t groups[] = {9, 2, 3, 4, 5, 7};
    for (uint32_t group : groups) models_go(group);
}
PORT(004a1d50) { models_go_from_menus(); }

void new_game(void) {
    R0 = is_silent = 0;
    scene_clear();
    if (LEAVE) return;
    scores_reset();
    SELF->id = R0 = GAME;
}
PORT(004a2240) { new_game(); }

/* AR1 is the player's winning streak, AR0 says that he is a human who has yet to choose. */
void player_ready(void) {
    *EDIT(uint32_t, AR1) = 0;
    *EDIT(uint32_t, AR0) = R0 = 2;
}
PORT(004a2290) { player_ready(); }
void player_joins(unsigned player) {
    AR0 = player == 1 ? REF(0x00538388u) : REF(0x00535E08u);
    AR1 = player == 1 ? REF(0x00538360u) : REF(0x00538680u);
    player_ready();
}
static void start_game(uint32_t pairs, uint32_t next) {
    new_game();
    in_pairs = pairs;
    models_go_from_menus();
    R2 = 0;
    play_numbered();
    if (!LEAVE) port_go_on(next);
}
static void against_computer(uint32_t pairs) {
    player_joins(active_player == 1 ? 1 : 2);
    start_game(pairs, FIRST_ARENA);
}
static void against_each_other(uint32_t pairs) {
    set_flag(CARRY, 0);
    player_joins(1);
    player_joins(2);
    start_game(pairs, FIRST_ARENA);
}
PORT(004a22c0) { against_computer(0); }
PORT(004a25e0) { against_computer(1); }
PORT(004a2390) { against_each_other(0); }
PORT(004a2660) { against_each_other(1); }

static void start_endurance(void) {
    models_go(6);
    is_endurance = 1;
    endurance_begins = 1;
}
PORT(004a2340) {
    start_endurance();
    against_computer(0);
}
PORT(004a2360) {
    start_endurance();
    is_ultimate = 1;
    perfect_kills = 0;
    fatalities_done = 0;
    against_computer(0);
}
PORT(004a2420) {
    if (!step_now()) {
        set_flag(CARRY, 0);
        start_endurance();
        is_versus_endurance = 1;
        player_joins(1);
        player_joins(2);
        new_game();
        in_pairs = 0;
        character_1 = 0;
        character_2 = 0;
        arena_next();
        models_go_from_menus();
        process_call(shows_patience, ENDURANCE_OF_TWO, 1);
        return;
    }
    R2 = 0;
    play_numbered();
    R0 = (uint32_t)the_arena;
    arena_loads();
    if (LEAVE) return;
    kodes_reset();
    if (LEAVE) return;
    AR4 = REF(0x00533C7Cu);
    body_loads = 1;
    R0 = character_1;
    R1 = 0;
    body_read();
    if (LEAVE) return;
    R1 = 1;
    R0 = character_2;
    body_read();
    if (LEAVE) return;
    body_loads = 0;
    port_go_on(BEGIN_MATCH);
}
PORT(004a26f0) {
    player_joins(active_player == 1 ? 1 : 2);
    start_game(0, PRACTICE_MENU);
}
