/* The theatre: a face for each character, with his story, and the film of his end once somebody has earned it. The row below
 * has two more films, and the way out.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "outside.h"
#include "roster.h"

enum { THEATRE = 0x004AA980u, MAIN_MENU = 0x004A2A50u };
enum { COLUMNS = 5, NONE = -1 };
#define column       GLOBAL(int32_t, 0x005413C8u)
#define row          GLOBAL(int32_t, 0x005413CCu)
#define face_held_for GLOBAL(int32_t, 0x00541384u)
#define menu_actions GLOBAL(uint32_t, 0x004D30B8u)
#define cursor       SELF->local[19]
#define exit_dark    SELF->local[1]
#define exit_lit     SELF->local[2]

int film_plays(uint32_t film, uint32_t may_end) { return outside_film(film, may_end); }

/* What is where: 15 faces, the two films from FILMS on, and nothing in three places, of which the last is the way out. Gold's six (roster.h)
 * have numbers behind that, a row for five of them, and the sixth is where the films begin. All rows are a little closer then, as
 * they are in Gold, too. */
enum { FILMS = 15, THERE = 20, MOST_THERE = THERE + 6 };
#ifdef OMK4_APART
static_assert(MOST_THERE - THERE == GOLDS_FIGHTERS);
static int8_t golds_earned[GOLDS_FIGHTERS];
void golds_films_keep(uint8_t to[GOLDS_FIGHTERS]) { memcpy(to, golds_earned, GOLDS_FIGHTERS); }
void golds_films_recall(const uint8_t from[GOLDS_FIGHTERS]) { for (int i = 0; i < GOLDS_FIGHTERS; i++) golds_earned[i] = from[i] == 1; }
static const uint8_t golds_places[GOLDS_FIGHTERS] = {2, 4, 1, 0, 3, 21};                  /* on Gold's own list of pictures */
static bool is_longer(void) { return roster_on; }
static int8_t &earned(int32_t i) { return i < THERE ? GLOBAL(int8_t, 0x004F1F28u + (uint32_t)i) : golds_earned[i - THERE]; }        /* 0, 1, or NONE */
static uint32_t face_of(int32_t i) { return i < THERE ? (uint32_t)GLOBAL(int8_t, 0x004F1AC8u + (uint32_t)i) : golds_fighters[i - THERE]; }
#else
static constexpr bool is_longer(void) { return false; }
static int8_t &earned(int32_t i) { return GLOBAL(int8_t, 0x004F1F28u + (uint32_t)i); }
static uint32_t face_of(int32_t i) { return (uint32_t)GLOBAL(int8_t, 0x004F1AC8u + (uint32_t)i); }
#endif
static int32_t last_row(void) { return is_longer() ? 4 : 3; }
static int32_t what_is_at(int32_t x, int32_t y) {
    const int32_t i = COLUMNS * y + x;
    if (!is_longer() || i < FILMS) return i;
    if (i <= THERE) return THERE + i - FILMS;
    return i < THERE + (int32_t)COLUMNS - 1 ? i - (int32_t)COLUMNS - 1 : THERE - 1;
}
static int32_t what_is_here(void) { return what_is_at(column, row); }

/* The film of a character's end can be seen from now on. */
PORT(004ab200) {
    int i;
    for (i = 0; i < 16; i++) if (face_of(i) == c->argument[0]) earned(i) = 1;
    c->result = (uint32_t)i;
#ifdef OMK4_APART
    for (i = THERE; i < MOST_THERE; i++) if (from_gold(face_of(i)) && face_of(i) == c->argument[0]) earned(i) = 1;
#endif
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
static fixed across(int32_t place) { return fixed_of(is_longer() ? 69 * place - 138 : 76 * place - 152); }
static fixed down(int32_t place) { return fixed_of(is_longer() ? 44 * place - 74 : 51 * place - 71); }
/* The way out, dark and lit. */
static int exit_shown(uint32_t mesh, uint32_t &object) {
    if (!picture(mesh, drawn_fe10, 0xA2)) return 0;
    OBJECT(AR0)->position.y = is_longer() ? 105.0_f : 85.0_f;
    OBJECT(AR0)->position.x = is_longer() ? 145.0_f : 150.0_f;
    object = AR0;
    return 1;
}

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
    if (!exit_shown(0x00506C98u, exit_dark) || !exit_shown(0x00506CB4u, exit_lit)) return 0;
    object_unseen();
    for (int32_t x = 0; x < COLUMNS; x++) {
        for (int32_t y = 0; y <= last_row(); y++) {
            int32_t i = what_is_at(x, y);
            if (earned(i) == NONE) continue;
            R0 = (uint32_t)i;
#ifdef OMK4_APART
            if (i >= THERE) {
                if (!picture(4 * *VIEW(ref, golds_ref(GOLDS_FACES) + 2 * golds_places[i - THERE] + !!earned(i)), drawn_fe10, 0xA2)) return 0;
            } else
#endif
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
#ifdef OMK4_APART
    if (is_longer()) for (int i = THERE; i < MOST_THERE; i++) earned(i) = 1;
#endif
    play_this(810);
    return 1;
}
static void lit_there(void) {                      /* the frame AR0 is around a face, or the way out is lit */
    if (earned(what_is_here()) != NONE) {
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
        row = last_row();
    }
}
static void moves(void) {
    if (menu_keys & 0x101 && row > 0) {
        row--;
        menu_sound_chosen();
    }
    if (menu_keys & 0x202 && row < last_row()) {
        row++;
        menu_sound_chosen();
    }
    int skips = row == last_row(), second = is_longer() ? 2 : 1;                         /* behind the two films is only the way out */
    if (menu_keys & 0x404 && column > 0) {
        column = skips && column == COLUMNS - 1 ? second : column - 1;
        menu_sound_chosen();
    }
    if (menu_keys & 0x808 && column < COLUMNS - 1) {
        column = skips && column == second ? COLUMNS - 1 : column + 1;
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
    const int32_t here = what_is_here();
    const bool is_face = here < FILMS || here >= THERE;
    if (menu_actions & 0x44) {                     /* his story */
        menu_sound_chosen();
        R0 = is_face ? face_of(here) : 15;
#ifdef OMK4_APART
        if (here >= THERE) {
            film_runs(GOLDS_STORIES + R0);
            return;
        }
#endif
        film_runs(R0 + 3);
        return;
    }
    if (menu_choose()) {
        if (here == FILMS || here == FILMS + 1) {
            film_runs(here == FILMS ? 35 : 0);
            return;
        }
        if (!is_face) {
            menu_sound_chosen();
            R1 = 6;
            process_call(screen_gets_dark, THEATRE, 3);
            return;
        }
        if (earned(here)) {
            menu_sound_chosen();
            R4 = face_of(here);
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
        row = last_row();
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
