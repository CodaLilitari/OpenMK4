/* The theatre: a face for each character, with his story, and the film of his end once somebody has earned it. The row below
 * has two more films, and the way out.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { THEATRE = 0x004AA980u, MAIN_MENU = 0x004A2A50u };
enum { COLUMNS = 5, LAST_ROW = 3, NONE = -1 };
#define column       GLOBAL(int32_t, 0x005413C8u)
#define row          GLOBAL(int32_t, 0x005413CCu)
#define face_held_for GLOBAL(int32_t, 0x00541384u)
#define menu_actions GLOBAL(uint32_t, 0x004D30B8u)
#define earned(i)    GLOBAL(int8_t, 0x004F1F28u + (uint32_t)(i))        /* 0, 1, or NONE */
#define face_of(i)   GLOBAL(int8_t, 0x004F1AC8u + (uint32_t)(i))
#define cursor       SELF->local[19]
#define exit_dark    SELF->local[1]
#define exit_lit     SELF->local[2]

int film_plays(uint32_t film, uint32_t may_end) { return ((int (*)(uint32_t, uint32_t))0x004BD380)(film, may_end); }

/* The film of a character's end can be seen from now on. */
PORT(004ab200) {
    int i;
    for (i = 0; i < 16; i++) if ((uint32_t)face_of(i) == c->argument[0]) earned(i) = 1;
    c->result = (uint32_t)i;
}

static int picture(uint32_t mesh, ref list, uint32_t flags) {
    AR1 = REF(mesh);
    flat_from_mesh();
    if (LEAVE) return 0;
    show_flat(list, AR0, flags);
    return 1;
}
static void face_dark(void) { picture(GLOBAL(uint32_t, 0x004F1F90u + 4 * R0), drawn_fe10, 0xA2); }
static void face_shown(void) { picture(GLOBAL(uint32_t, 0x004F1F40u + 4 * R0), drawn_fe10, 0xA2); }
PORT(004aa950) { face_dark(); }
PORT(004aa920) { face_shown(); }
static fixed across(int32_t place) { return fixed_of(76 * place - 152); }
static fixed down(int32_t place) { return fixed_of(51 * place - 71); }

static int theatre_opens(void) {
    game_phase = 2;
    scene_number = 14;
    scene_for_title();
    if (LEAVE) return 0;
    models_go(8);
    SELF->local[0] = 0;
    AR0 = REF(0x00504CF0u);
    model_read();
    if (LEAVE) return 0;
    if (!picture(0x00506C7Cu, drawn_fe18, 0xC2) || !picture(0x00506CD0u, drawn_fe10, 0xA2)) return 0;
    OBJECT(AR0)->position.y = -110.0_f;
    if (!picture(0x00506C98u, drawn_fe10, 0xA2)) return 0;
    OBJECT(AR0)->position.y = 85.0_f;
    OBJECT(AR0)->position.x = 150.0_f;
    exit_dark = AR0;
    if (!picture(0x00506CB4u, drawn_fe10, 0xA2)) return 0;
    OBJECT(AR0)->position.y = 85.0_f;
    OBJECT(AR0)->position.x = 150.0_f;
    exit_lit = AR0;
    object_unseen();
    for (int32_t x = 0; x < COLUMNS; x++) {
        for (int32_t y = 0; y <= LAST_ROW; y++) {
            int32_t i = COLUMNS * y + x;
            if (earned(i) == NONE) continue;
            R0 = (uint32_t)i;
            if (earned(i)) face_shown();
            else face_dark();
            OBJECT(AR0)->position = vector{across(x), down(y), 1.0_f};
        }
    }
    AR1 = REF(0x00506CECu);
    object_from_model();
    if (LEAVE) return 0;
    show_flat(drawn_fe14, AR0, 0xA2);
    OBJECT(AR0)->position.z = 1.0_f;
    cursor = AR0;
    play_this(33);
    face_held_for = 0;
    return 1;
}
static void begins_again(void) { process_sleep(1, THEATRE, 1); }

/* Whoever holds two buttons for ten seconds on one of the faces gets all films. */
static int all_earned(void) {
    if (column != 0 || row != 2) return 0;
    if (GLOBAL(uint32_t, 0x004D30A4u) & 0x20 || GLOBAL(uint32_t, 0x004D30A8u) & 1) {
        face_held_for = 0;
        return 0;
    }
    if (++face_held_for == 300) play_this(0x18BF);
    if (face_held_for <= 600) return 0;
    for (int i = 0; i < 16; i++) earned(i) = 1;
    play_this(810);
    return 1;
}
static void lit_there(void) {                      /* the frame AR0 is around a face, or the way out is lit */
    if (earned(COLUMNS * row + column) != NONE) {
        OBJECT(AR0)->position.x = across(column);
        OBJECT(AR0)->position.y = down(row);
        AR0 = exit_dark;
        object_seen();
        AR0 = exit_lit;
        object_unseen();
    } else {
        object_unseen();
        AR0 = exit_dark;
        object_unseen();
        AR0 = exit_lit;
        object_seen();
        column = COLUMNS - 1;
        row = LAST_ROW;
    }
}
static void moves(void) {
    if (menu_keys & 0x101 && row > 0) {
        row--;
        menu_sound_chosen();
    }
    if (menu_keys & 0x202 && row < LAST_ROW) {
        row++;
        menu_sound_chosen();
    }
    int skips = row == LAST_ROW;                   /* there are only two films, and the way out at the other end */
    if (menu_keys & 0x404 && column > 0) {
        column = skips && column == COLUMNS - 1 ? 1 : column - 1;
        menu_sound_chosen();
    }
    if (menu_keys & 0x808 && column < COLUMNS - 1) {
        column = skips && column == 1 ? COLUMNS - 1 : column + 1;
        menu_sound_chosen();
    }
}
static void film_runs(uint32_t film) {
    scene_clear();
    models_go_from_menus();
    film_plays(film, 1);
    begins_again();
}
static void chooses(void) {
    int32_t here = COLUMNS * row + column;
    if (menu_actions & 0x44) {                     /* his story */
        menu_sound_chosen();
        R0 = row == LAST_ROW ? 15 : (uint32_t)face_of(here);
        film_runs(R0 + 3);
        return;
    }
    if (menu_choose()) {
        if (row == LAST_ROW && column < 2) {
            film_runs(column ? 0 : 35);
            return;
        }
        if (row == LAST_ROW) {
            menu_sound_chosen();
            R1 = 6;
            process_call(screen_gets_dark, THEATRE, 3);
            return;
        }
        if (earned(here)) {
            menu_sound_chosen();
            R4 = (uint32_t)face_of(here);
            scene_clear();
            process_call(film_of_end, THEATRE, 2);
            return;
        }
        play_this(815);
    }
    process_sleep(1, THEATRE, 4);
}
PORT(004aa980) {
    switch (step_now()) {
    case 0:
        column = COLUMNS - 1;
        row = LAST_ROW;
        play_this(810);
        [[fallthrough]];
    case 2:
        begins_again();
        return;
    case 1:
        if (!theatre_opens()) return;
        break;
    case 3:
        models_go(10);
        port_go_on(MAIN_MENU);
        return;
    default:;
    }
    AR0 = cursor;
    if (frames_passed & 8) object_seen();
    else object_unseen();
    if (all_earned()) {
        begins_again();
        return;
    }
    lit_there();
    moves();
    chooses();
}
