/* What is shown between matches and at the end of the game: pictures and names that come and go, and how the screen gets dark.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum {                                             /* processes, and routines they go on in */
    CREDITS = 0x00423C10u, NAMES_PASS = 0x004238D0u, NAME_RISES = 0x00423A80u,
    PAGES_TURN = 0x00423E90u, FILM_OF_END = 0x004241F0u, GETS_DARK = 0x00425FF0u,
};
enum { TITLE_TEXT = 10, PICTURE = 31, PAGE_TEXT = 95, CURTAIN = 628 };         /* kinds of objects */

/* ---- dark ------------------------------------------------------------------------------------------------- */

#define dark_step   GLOBAL(uint32_t, 0x00538304u)      /* how fast, the higher the faster */
enum { CURTAIN_FALLS = 0x00426180u, HALF = 128 };   /* the first is in scene.cpp */

/* A plane in front of everything. AR1 is its motion; zero is set if there is no room. */
static void curtain(void) {
    AR1 = REF(0x00512E9Cu);
    if (!object_from_model()) return;
    struct object *it = OBJECT(AR0);
    it->position.x = F0 = -2000.0_f;
    it->kind = CURTAIN;
    AR2 = it->parts;
    PART(AR2)->number = R0 = 1;
    if (!object_number_parts(AR0) || !object_add_motions(AR0)) return;
    AR1 = PART(AR2)->motion;
    show_flat(drawn_fe10, AR0, 0xA2);
}
PORT(004260c0) { curtain(); }

/* For process_call: it gets dark, by R1 every frame. */
void screen_gets_dark(void) {
    if (!step_now()) {
        dark_step = R1;
        curtain();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            MOTION(AR1)->draw = R0 = CURTAIN_FALLS;
            MOTION(AR1)->shade = R0 = HALF;
            R1 = dark_step;
            R0 = (R1 ? (uint32_t)(HALF / (int32_t)R1) : 0) + 6;
            process_sleep(R0, GETS_DARK, 1);
            return;
        }
    }
    all_light = 0;
    process_return();
}
PORT(00425ff0) { screen_gets_dark(); }
#ifdef OMK4_APART
/* And light again: Cyrax's end needs it (roster.h). */
enum { GETS_LIGHT = 0x00092880, CURTAIN_RISES = 0x00092B20 };
void screen_gets_light(void) {
    if (!step_now()) {
        all_light = 0;
        dark_step = R1;
        curtain();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            MOTION(AR1)->draw = R0 = CURTAIN_RISES;
            MOTION(AR1)->shade = R0 = 0;
            R1 = dark_step;
            R0 = (R1 ? (uint32_t)(HALF / (int32_t)R1) : 0) + 4;
            process_sleep(R0, GETS_LIGHT, 1);
            return;
        }
    } else {
        object_free_kind(CURTAIN);
    }
    all_light = 256;
    process_return();
}
PORT(00092880) { screen_gets_light(); }
PORT(00092b20) {
    struct motion *m = MOTION(AR1);
    R0 = dark_step + m->shade;
    if ((int32_t)R0 > (int32_t)HALF) R0 = HALF;
    all_light = 2 * R0;
    m->shade = R0;
    part_shade(AR1);
}
#endif

/* ---- the buttons ------------------------------------------------------------------------------------------------------ */

/* What everybody presses: R0 has the first player's and R1 the second one's, a bit for each. */
#define pressed (&GLOBAL(uint32_t, 0x004D30A4u))   /* three words of the arcade's inputs, in which a 0 is a button */
void read_buttons(void) {
    R0 = ~pressed[0] & 0xFFFF;
    R1 = ~pressed[1];
    R2 = ~pressed[3];
}
PORT(00426220) { read_buttons(); }
void any_button(void) {
    read_buttons();
    R2 = 0xFFFF;
    R0 = R0 & 0xFFFF & 0x7070;
    int held = R0 != 0;
    if (!held) {
        R1 = R1 & 0x77;
        held = R1 != 0;
    }
    set_flag(CARRY, held);
}
PORT(004261c0) { any_button(); }

/* ---- names ------------------------------------------------------------------------------------------------------------------ */

static int text_in_middle(ref text, uint32_t kind, fixed x, fixed y, fixed z) {
    AR1 = text;
    R0 = kind;
    R1 = 4;
    F3 = x;
    F4 = y;
    text_make_centred();
    if (LEAVE) return 0;
    OBJECT(AR0)->position.z = F0 = z;
    return 1;
}
static void model_is_read(ref model) { AR0 = model; model_read(); }
static int picture_at(ref mesh, fixed x) {
    AR1 = mesh;
    flat_from_mesh();
    if (LEAVE) return 0;
    struct object *it = OBJECT(AR0);
    it->position.x = x;
    it->kind = R0 = PICTURE;
    show_flat(drawn_fe18, AR0, 0xC2);
    lit_from_camera();
    return 1;
}
/* The picture behind them, in two halves. */
void picture_for_words(void) {
    models_go(8);
    for (unsigned i = 0; i < 2; i++) {
        model_is_read(REF(0x00504B94u));
        if (LEAVE) return;
    }
    if (picture_at(REF(0x00506058u), 98.49_f)) picture_at(REF(0x0050603Cu), -100.5_f);
}
PORT(00403b10) { picture_for_words(); }

/* A page after the other: AR5 is a list of commands, up to a negative one. */
enum { A_PICTURE = 1, A_TEXT, WAITS, A_SOUND };
static void page_sound(void) {
    uint32_t r0 = R0;
    R2 = *VIEW(uint32_t, AR5);
    AR5++;
    play_numbered();
    if (!LEAVE) R0 = r0;
}
PORT(00424010) { page_sound(); }
static void page_picture(void) {
    uint32_t r0 = R0;
    AR1 = *VIEW(uint32_t, AR5);
    AR5++;
    flat_from_mesh();
    if (LEAVE) return;
    show_flat(drawn_fe10, AR0, 0xA2);
    const int32_t *at = VIEW(int32_t, AR5);        /* the last one has a fraction */
    OBJECT(AR0)->position = vector{fixed_of(at[0]), fixed_of(at[1]), number_in((uint32_t)at[2])};
    AR5 += 3;
    R0 = r0;
}
PORT(00424070) { page_picture(); }
static void page_text(void) {
    AR1 = *VIEW(uint32_t, AR5);
    AR5++;
    const int32_t *at = VIEW(int32_t, AR5);
    AR5 += 2;
    text_in_middle(AR1, PAGE_TEXT, fixed_of(at[0]), fixed_of(at[1]), 1.6_f);
}
PORT(00424160) { page_text(); }
static void pages_turn(void) {
    uint32_t step = step_now();
    if (step > 1) {
        process_return();
        return;
    }
    if (step == 1) {
        for (int i = 0; i < 3; i++) object_free_kind(PAGE_TEXT);
    }
    for (;;) {
        R0 = *VIEW(uint32_t, AR5);
        AR5++;
        uint32_t what = R0;
        if ((int32_t)what < 0) break;
        if (what == WAITS) {
            AR2 = *VIEW(uint32_t, AR5);
            AR5++;
            process_sleep(AR2, PAGES_TURN, 1);
            return;
        }
        if (what == A_SOUND) {
            page_sound();
            if (LEAVE) return;
        }
        if (R0 == A_PICTURE) {
            page_picture();
            if (LEAVE) return;
        }
        if (R0 == A_TEXT) {
            page_text();
            if (LEAVE) return;
        }
    }
    R1 = 4;
    process_call(screen_gets_dark, PAGES_TURN, 2);
}
PORT(00423e90) { pages_turn(); }

/* The people who made it, in two parts. */
void credits(void) {
    switch (step_now()) {
    case 0:
        scene_clear();
        R0 = 0;
        scene_is_plain();
        process_sleep(8, CREDITS, 1);
        return;
    case 1:
        for (int i = 0; i < 2; i++) {
            model_is_read(REF(0x00504B94u));
            if (LEAVE) return;
        }
        if (picture_at(REF(0x00506074u), 0.0_f)) process_sleep(240, CREDITS, 2);
        return;
    case 2:
        R1 = 4;
        process_call(screen_gets_dark, CREDITS, 3);
        return;
    default:
        scene_clear();
        model_is_read(REF(0x00504B94u));
        if (LEAVE) return;
        play_this(37);
        if (LEAVE) return;
        R0 = 0;
        scene_is_plain();
        if (!text_in_middle(REF(0x004DCE18u), TITLE_TEXT, 0.0_f, -100.0_f, 1.0_f)) return;
        AR5 = REF(0x004DD9A0u);
        pages_turn();
    }
}
PORT(00423c10) { credits(); }
void more_credits(void) {
    scene_clear();
    R0 = 0;
    scene_is_plain();
    if (!text_in_middle(REF(0x004DCDF8u), TITLE_TEXT, 0.0_f, -100.0_f, 1.0_f)) return;
    AR5 = REF(0x004DDB50u);
    pages_turn();
}
PORT(00423b70) { more_credits(); }

/* The film of character R4's end, if he has one. */
void film_of_end(void) {
    struct process *self = SELF;
    switch (step_now()) {
    case 0:
        if ((R4 != GORO && R4 != NOOB_SAIBOT && !is_ours(R4)) || from_gold(R4)) {
            all_light = 256;
            process_push(R4);
            patience_over();
            process_call(shows_patience, FILM_OF_END, 1);
            return;
        }
        break;
    case 1:
        AR0 = --self->stack;
        R4 = *VIEW(uint32_t, AR0);
#ifdef OMK4_APART
        if (from_gold(R4)) {
            film_plays(GOLDS_ENDS + R4, 1);
            break;
        }
#endif
        film_plays(R4 + 19, 1);
        break;
    default:
        process_return();
        return;
    }
    process_sleep(1, FILM_OF_END, 2);
}
PORT(004241f0) { film_of_end(); }

/* Names that rise from below, one after the other: on the list there is a text, a 1 for a pause, or something negative. */
void names_pass(void) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        scene_clear();
        first_human = second_human = R0 = 0;
        picture_for_words();
        if (LEAVE) return;
        AR5 = REF(0x004DD6F0u);
        break;
    case 1:
        break;
    case 2:
        AR5++;
        break;
    case 3:
        R1 = 4;
        process_call(screen_gets_dark, NAMES_PASS, 4);
        return;
    default:
        models_go(9);
        process_return();
        return;
    }
    R0 = *VIEW(uint32_t, AR5);
    if ((int32_t)R0 < 0) {
        process_sleep(360, NAMES_PASS, 3);
    } else if (R0 == 1) {
        AR5++;
        process_sleep(50, NAMES_PASS, 1);
    } else {
        process_start(NAME_RISES, 23);
        process_sleep(18, NAMES_PASS, 2);
    }
}
PORT(004238d0) { names_pass(); }
PORT(00423a80) {
    if (!step_now()) {
        if (!text_in_middle(*VIEW(uint32_t, AR5), TITLE_TEXT, 0.0_f, 250.0_f, 1.0_f)) return;
        AR6 = AR0;
        OBJECT(AR0)->velocity.y = F0 = -1.9375_f;
    } else {
        F0 = OBJECT(AR6)->position.y;
        if (!(F0 > -250.0_f)) {
            object_free_quietly(AR6);
            process_end();
            return;
        }
    }
    process_sleep(1, NAME_RISES, 1);
}
