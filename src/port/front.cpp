/* From the opening films to the main menu.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { OPENING = 0x004A4890u, MAIN_MENU = 0x004A2A50u, PRACTICE = 0x004A26F0u };
#define selected     SELF->local[0]

/* ---- the words of the main menu --------------------------------------------------------------------------------------- */

/* Six lines to choose from, and four hints below them. */
struct menu_action {
    int8_t up, down;                               /* where these keys lead; -1 is nowhere */
    uint32_t action;                               /* a routine */
    int8_t slot;                                   /* the word of the process that has the text's object */
    uint32_t text;
    fixed x, y, z;
};
static_assert(sizeof(struct menu_action) == 28, "a line of the menu is 7 words");
#define ACTIONS (&GLOBAL(struct menu_action, 0x004F1080u))
enum { TO_CHOOSE = 6, WORDS = 10 };
static ref label(const struct menu_action *a) { return *VIEW(ref, AR7 + (ref)a->slot); }

static void words_appear(void) {
    for (int i = 0; i < TO_CHOOSE; i++) menu_bar(0x005138E4u, 0.0_f, ACTIONS[i].y - 5.0_f, 1.0_f);
    menu_cursor(0x004F4280u);
    for (int i = 0; i < WORDS; i++) {
        struct menu_action *a = &ACTIONS[i];
        R0 = (uint32_t)a->y.bits;
        AR0 = a->text;
        menu_centre(a->text, a->y);
        struct object *word = OBJECT(AR0);
        if (i >= TO_CHOOSE) word->position.x += i < 8 ? -240.0_f : 240.0_f;
        word->position.z = a->z;
        a->x = word->position.x;
        R1 = (uint32_t)a->slot;
        *EDIT(ref, AR7 + R1) = AR0;
    }
}
PORT(004a2790) { words_appear(); }

/* All of them stand still where they belong. */
static void words_back(uint32_t also_heights) {
    for (int i = 0; i < WORDS; i++) {
        AR0 = label(&ACTIONS[i]);
        struct object *word = OBJECT(AR0);
        R0 = (uint32_t)word->position.y.bits;
        word->position.x = ACTIONS[i].x;
        if (also_heights) word->position.y = ACTIONS[i].y;
        word->position.z = ACTIONS[i].z;
        word->velocity.x = word->velocity.y = 0.0_f;
    }
}
PORT(004a28a0) { words_back(c->argument[0]); }

static void highlight(void) {
    AR0 = label(&ACTIONS[selected]);
    const struct vector *at = &OBJECT(AR0)->position;
    OBJECT(the_cursor)->position.y = at->y - 5.0_f;
    OBJECT(the_cursor)->position.z = at->z;
}
PORT(004a2940) { highlight(); }

PORT(004a2930) { }                                 /* what happened to the highlight on its way is gone */
static void goes(int8_t to) {
    R0 = (uint32_t)to;
    if (to != -1) {
        selected = R0;
        menu_sound_chosen();
    }
    R5 = 1800;                                     /* half a minute until the demonstration */
}
static uint32_t choice_moves(void) {
    if (menu_keys & 0x101) goes(ACTIONS[selected].up);
    if (menu_keys & 0x202) goes(ACTIONS[selected].down);
    return menu_keys;
}
PORT(004a29a0) { c->result = choice_moves(); }

/* ---- the opening ----------------------------------------------------------------------------------------------------------- */

enum { ENDS_ALL = 9 };                             /* no film ever does: it gives back 10 if somebody has ended it */
static void a_film_later(uint32_t step) {
    patience_over();
    process_call(shows_patience, OPENING, step);
}
/* For process_call: the makers' picture and three films. */
static void opening(void) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        game_phase = 2;
        scene_number = 16;
        selected = 0;
        scene_clear();
        if (LEAVE) return;
        AR0 = REF(0x00504BC4u);
        model_read();
        if (LEAVE) return;
        AR1 = REF(GLOBAL(uint32_t, 0x004F1808u + 4 * selected));
        flat_from_mesh();
        if (LEAVE) return;
        OBJECT(AR0)->position.x = 0.0_f;
        OBJECT(AR0)->kind = R0 = 31;
        show_flat(drawn_fe10, AR0, 0xA2);
        AR5 = AR0;
        all_light = 256;
        process_sleep(240, OPENING, 1);
        return;
    case 1: case 2:
        AR0 = AR5;
        object_free(AR0);
        all_light = 256;
        a_film_later(3);
        return;
    case 3:
        if (film_plays(1, 1) != ENDS_ALL) {
            a_film_later(4);
            return;
        }
        break;
    case 4:
        if (film_plays(2, 1) != ENDS_ALL) {
            a_film_later(5);
            return;
        }
        break;
    case 5:
        film_plays(35, 1);
        break;
    }
    if (step <= 5) {
        scene_for_title();
        if (LEAVE) return;
    }
    game_phase = 2;
    scene_number = 1;
    process_return();
}
PORT(004a4890) { opening(); }

/* ---- the main menu ------------------------------------------------------------------------------------------------------------ */

/* Whatever the last game was, the next one is the arcade's. */
static void modes_reset(void) {
    static const uint32_t these[] = {0x00541694u, 0x005414E8u, 0x005414ECu, 0x005413B8u, 0x005414DCu, 0x00541690u, 0x005417B4u,
                                     0x005412F4u, 0x0054130Cu, 0x005412FCu, 0x005412F8u, 0x00541310u, 0x00541300u, 0x0053FE44u,
                                     0x0053FE48u, 0x00528AC0u, 0x00541380u, 0x005416C4u, 0x00541308u};
    models_go(8);
    in_pairs = GLOBAL(uint32_t, 0x00538418u) = R0 = 0;
    scene_is_plain();
    GLOBAL(uint32_t, 0x005414E4u) = GLOBAL(uint32_t, 0x00541514u) = GLOBAL(uint32_t, 0x004F161Cu);
    GLOBAL(uint8_t, 0x005416A0u) = 0;
    for (uint32_t address : these) GLOBAL(uint32_t, address) = 0;
    GLOBAL(uint32_t, 0x0054168Cu) = 1;
    notes_height = 1;
}
static void half_a_picture(ref mesh, fixed x) {
    AR1 = mesh;
    if (!flat_from_mesh()) return;
    OBJECT(AR0)->position.x = F0 = x;
    show_flat(drawn_fe18, AR0, 0xC2);
}
static void menu_begins(void) {
    AR0 = the_camera;
    menu_place(AR0, 0x004F1050u);
    OBJECT(AR0)->angles.x = -0.125_f;
    AR0 = effect_light;
    OBJECT(AR0)->brightness = F0 = 0.95_f;
    menu_place(AR0, 0x004F1030u);
    half_a_picture(REF(0x00506384u), -100.0_f);
    if (LEAVE) return;
    half_a_picture(REF(0x005063A0u), 100.0_f);
    if (LEAVE) return;
    R2 = 81;
    play_numbered();
    words_appear();
    words_back(0);
    selected = 0;
    R5 = 1800;
}
static void menu_fades(uint32_t step) {
    words_back(0);
    R1 = 32;
    process_call(screen_gets_dark, MAIN_MENU, step);
}
PORT(004a2a50) {
    #define chosen_action GLOBAL(uint32_t, 0x005414F4u)
    #define opening_is_due GLOBAL(uint32_t, 0x004F1198u)
    #define practises_again GLOBAL(uint32_t, 0x00541698u)
    port_call(0x004ACA80u);                        /* what the player has set in Windows' menus */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        modes_reset();
        if (practises_again) {
            practises_again = 0;
            active_player = GLOBAL(uint8_t, 0x00541378u);
            port_go_on(PRACTICE);
            return;
        }
        game_phase = 2;
        scene_number = 1;
        if (opening_is_due) {
            opening_is_due = 0;
            process_call(opening, MAIN_MENU, 1);
            return;
        }
        [[fallthrough]];
    case 1:
        scene_for_title();
        if (LEAVE) return;
        if (GLOBAL(int8_t, 0x004F119Cu)) {
            GLOBAL(int8_t, 0x004F119Cu) = 0;
            R5 = 0;
        }
        [[fallthrough]];
    case 2:
        scene_for_title();
        if (LEAVE) return;
        AR0 = REF(0x00501288u);
        model_read();
        if (LEAVE) return;
        AR0 = REF(0x00504BD0u);
        model_read();
        if (LEAVE) return;
        process_sleep(1, MAIN_MENU, 3);
        return;
    case 3:
        menu_begins();
        if (LEAVE) return;
        break;
    case 4:
        words_back(0);
        choice_moves();
        highlight();
        if (menu_choose() && (AR0 = ACTIONS[selected].action)) {
            R2 = 810;
            play_numbered();
            chosen_action = AR0;
            menu_fades(5);
            return;
        }
        [[fallthrough]];
    case 5: case 6: case 7:
        if (step > 4) {
            port_call(chosen_action);
            if (LEAVE) return;
        }
        if ((int32_t)--R5 <= 0) {                  /* nobody wants to play */
            R5 = 60;
            menu_fades(8);
            return;
        }
        break;
    default:
        R2 = 0;
        play_numbered();
        if (LEAVE) return;
        scene_clear();
        process_return();
        return;
    }
    random_word();
    process_sleep(1, MAIN_MENU, 4);
}
PORT(004a2780) { port_go_on(0x004C35C0u); }        /* EXIT GAME */
