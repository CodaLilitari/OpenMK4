/* The screen before a match of two players: who fights whom, how many matches there have been, and the six digits with which
 * the two can enter a kode.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum { VERSUS = 0x004919B0u, CURTAIN_OPENS = 0x00491C10u, WAVES_LEFT = 0x00492B50u, WAVES_RIGHT = 0x00492CC0u };      /* processes */
enum { LOGO = 27, BATTLE, BATTLE_NUMBER, DIGIT, HALF, WAVE, CURTAIN };                    /* kinds of objects */

#define digits         GLOBAL(uint32_t, 0x005383F0u)       /* six of them, four bits each */
#define kode_is_in     GLOBAL(uint32_t, 0x00538384u)       /* no more digits are taken */

/* ---- pictures ----------------------------------------------------------------------------------------------------------- */

static int picture(ref mesh, fixed x, fixed y, uint32_t kind) {
    AR1 = mesh;
    if (!flat_from_mesh()) return 0;
    struct object *it = OBJECT(AR0);
    it->position.x = F0 = x;
    if (y != 0.0_f) it->position.y = F0 = y;
    it->kind = R0 = kind;
    return 1;
}
/* The two halves of the background. */
static void halves_show(void) {
    if (!picture(REF(0x0050D350u), -100.0_f, 0.0_f, HALF)) return;
    show_flat(drawn_fe18, AR0, 0xC2);
    lit_from_camera();
    if (!picture(REF(0x0050D36Cu), 99.0_f, 0.0_f, HALF)) return;
    show_flat(drawn_fe18, AR0, 0xC2);
    lit_from_camera();
}
PORT(00492130) { halves_show(); }
static void logo_show(void) {
    if (picture(REF(0x0050D388u), 0.0_f, 118.0_f, LOGO)) show_flat(drawn_fe10, AR0, 0xA2);
}
PORT(00492200) { logo_show(); }
static void battle_show(void) {
    ref ar0 = AR0;
    stack_push(ar0);
    if (picture(REF(0x0050D468u), 0.0_f, -110.0_f, BATTLE)) {
        show_flat(drawn_fe10, AR0, 0xA2);
        R0 = (uint32_t)match_shown;
        put_aside_for_text();
        R1 = 1;
        R2 = BATTLE_NUMBER;
        F3 = 0.0_f;
        F4 = -75.0_f;
        R6 = 0;
        number_centred();
        if (LEAVE) return;
        take_back_after_text();
    }
    if (LEAVE) return;
    AR0 = stack_pop();
}
PORT(004925c0) { battle_show(); }

/* The curtain opens: two pictures that change every five frames, in the order of a list with a 0 at its end. */
#define CURTAINS 0x00541080u
PORT(00491c10) {
    if (!step_now()) {
        AR4 = REF(CURTAINS);
        AR1 = *VIEW(uint32_t, AR4);
        AR4++;
        if (!flat_from_mesh()) {
            if (!LEAVE) process_end();
            return;
        }
        AR5 = AR0;
        flat_from_mesh();
        if (LEAVE) return;
        AR6 = AR0;
        struct object *one = OBJECT(AR5), *other = OBJECT(AR6);
        one->position.x = one->position.y = other->position.x = other->position.y = 0.0_f;
        one->kind = other->kind = R0 = CURTAIN;
        AR0 = AR5;
        show_flat(drawn_fe10, AR0, 0xA2);
        one->position.z = 1.25_f;
        AR0 = AR6;
        show_flat(drawn_fe10, AR0, 0xA2);
        other->position.z = F0 = 1.25_f;
        AR5 = one->parts;
        AR6 = other->parts;
    } else {
        registers_back();
        AR1 = *VIEW(uint32_t, AR4);
        AR4++;
        int last = !AR1;
        if (last) AR1 = REF(0x0050D1ACu);
        PART(AR5)->mesh = PART(AR6)->mesh = AR1;
        if (last) {
            process_end();
            return;
        }
    }
    registers_aside();
    process_sleep(5, CURTAIN_OPENS, 1);
}
/* Something waves on each side for as long as the screen stands. */
#define WAVES 0x005410C0u
static void waves(uint32_t routine, fixed x, uint32_t flags) {
    uint32_t step = step_now();
    if (!step) {
        process_sleep(2, routine, 1);
        return;
    }
    if (step == 1) {
        AR4 = REF(WAVES);
        AR1 = *VIEW(uint32_t, AR4);
        AR4++;
        if (!picture(AR1, x, -128.0_f, WAVE)) {
            if (!LEAVE) process_end();
            return;
        }
        show_flat(drawn_fe10, AR0, 0xA2);
        if (flags) OBJECT(AR0)->flags = R0 = OBJECT(AR0)->flags | flags;
        AR6 = OBJECT(AR0)->parts;
    } else {
        while (AR1 = *VIEW(ref, AR4), AR4++, !AR1) {
            AR4 = REF(WAVES);
        }
        PART(AR6)->mesh = AR1;
    }
    process_sleep(5, routine, 2);
}
PORT(00492b50) { waves(WAVES_LEFT, -200.0_f, 0); }
PORT(00492cc0) { waves(WAVES_RIGHT, 200.0_f, MIRRORED); }

/* Both characters' portraits are models that are read now. Three have none here: Goro stands as number 6, Kitana as Sonya and
 * Noob Saibot as Reiko. */
#define PORTRAITS REF(0x00541008u)                 /* two for each: a model and its picture */
static uint32_t portrait_of(uint32_t character) {
    if (from_gold(character) || is_ours(character)) return character;
    return character == GORO ? 6 : character == KITANA ? 2 : character == NOOB_SAIBOT ? 7 : character;
}
enum : uint32_t { FIRST_ONES = 0x07E20000 };
static void portrait_read(uint32_t character, uint32_t first, uint32_t second) {
#ifdef OMK4_APART
    if (is_ours(character) || is_meats_turn(first != FIRST_ONES)) {
        AR0 = REF(VIEW(uint32_t, *VIEW(ref, ours_picture(character, first != FIRST_ONES)))[1]);
        model_read();
        return;
    }
    if (from_gold(character)) {
        AR0 = *VIEW(ref, golds_ref(GOLDS_PORTRAITS) + character);
        model_read();
        return;
    }
#endif
    R0 = 2 * portrait_of(character);
    AR2 = PORTRAITS + R0;
    AR0 = *VIEW(ref, AR2++);
    AR1 = first;
    model_read();
    if (LEAVE) return;
    AR0 = *VIEW(ref, AR2++);
    AR1 = second;
    model_read();
}
static void scene_ready(void) {
    models_go(5);
    scene_clear();
    AR0 = REF(0x005090BCu);
    model_read();
    if (LEAVE) return;
#ifdef OMK4_APART
    if (is_ours(character_1) || is_ours(character_2)) costumes_differ();                /* now, because their pictures show it */
#endif
    portrait_read(character_1, FIRST_ONES, 0x07E00000);
    if (LEAVE) return;
    portrait_read(character_2, 0x07F10000, 0x07E10000);
    if (LEAVE) return;
    AR0 = the_camera;
    struct object *camera = OBJECT(AR0);
    camera->angles = vector{0.0_f, 0.0_f, 0.0_f};
    camera->position = vector{0.0_f, 0.1_f, F0 = -7.5_f};
}
PORT(00492e50) { scene_ready(); }
static void portrait_show(uint32_t character, int left) {
    R0 = portrait_of(character);
    R1 = (uint32_t)left;
    F2 = left ? -1.0_f : 1.0_f;
    port_call(0x00491F00u);
}
PORT(00491e60) { portrait_show(character_1, 1); }
PORT(00491eb0) { portrait_show(character_2, 0); }

/* ---- the kode ------------------------------------------------------------------------------------------------------------- */

/* The digit number R0, from the right. */
static void digit_get(void) {
    uint32_t r1 = R1;
    int32_t which = (int32_t)--R0;
    if (which >= 0) R0 = digits >> 4 * which & 15;
    R1 = r1;
}
PORT(004923e0) { digit_get(); }
static void digits_show(void) {
    F2 = -60.0_f;
    F3 = 118.0_f;
    for (R0 = 6;;) {
        stack_push(R0);
        digit_get();
        IR0 = R0;
        AR0 = REF(0x00541118u);
        AR1 = VIEW(ref, AR0)[IR0];
        if (!flat_from_mesh()) return;            /* the original leaves the number on its stack then */
        struct object *it = OBJECT(AR0);
        it->position.x = F2;
        it->position.y = F3;
        it->kind = R0 = DIGIT;
        show_flat(drawn_fe10, AR0, 0xA2);
        F2 = F2 + 24.0_f;
        R0 = stack_pop() - 1;
        if (!R0) return;
    }
}
PORT(00492270) { digits_show(); }
static void digits_gone(void) {
    for (;;) {
        object_free_kind(DIGIT);
        object_find_kind(DIGIT);
        if (FLAGS & ZERO) return;
    }
}
PORT(004923a0) { digits_gone(); }

static void digit_put(uint32_t digit) {            /* number R1 */
    uint32_t shift = 4 * (R1 - 1);
    R0 = digit << shift;
    digits = R1 = (digits & ~(15u << shift)) | R0;
}
static void digit_up(void) {                       /* number R0: from 0 to 6, and then again 0 */
    uint32_t r1 = R1;
    R1 = R0;
    digit_get();
    digit_put(R0 + 1 > 6 ? 0 : R0 + 1);
    R1 = r1;
}
PORT(00492440) { digit_up(); }
static void digit_down(void) {
    uint32_t r1 = R1;
    R1 = R0;
    digit_get();
    digit_put((int32_t)(R0 - 1) < 0 ? 6 : R0 - 1);
    R1 = r1;
}
PORT(00492500) { digit_down(); }
static void digit_changes(void) {             /* number R0, down if R1 is set */
    if (R1) digit_down();
    else digit_up();
    digits_gone();
    if (LEAVE) return;
    digits_show();
    if (LEAVE) return;
    play_sound(GLOBAL(int16_t, 0x004E08B8u));
}
PORT(004928b0) { digit_changes(); }

/* The three buttons of each player: every one turns a digit, and down while he presses the stick. */
enum { STICK_1 = 1, STICK_2 = 256 };
static void presses(uint32_t bit) {                /* carry */
    uint32_t r0 = R0, r1 = R1, r2 = R2;
    read_buttons();
    TESTED = R0 & bit;
    set_flag(CARRY, TESTED != 0);
    R2 = r2;
    R1 = r1;
    R0 = r0;
}
PORT(00492910) { presses(STICK_1); }
PORT(004929d0) { presses(STICK_2); }
static void digit_button(uint32_t digit) {
    if (is_ultimate) return;
    R0 = kode_is_in;
    if (kode_is_in) return;
    R1 = 0;
    presses(digit > 3 ? STICK_1 : STICK_2);
    if (FLAGS & CARRY) R1 = 1;
    R0 = digit;
    digit_changes();
}
PORT(004926d0) { digit_button(6); }
PORT(00492720) { digit_button(5); }
PORT(00492770) { digit_button(4); }
PORT(004927c0) { digit_button(3); }
PORT(00492810) { digit_button(2); }
PORT(00492860) { digit_button(1); }

/* What was entered: a list of digits and the routine for them, up to -1. */
#define KODES REF(0x004E8440u)
static void kode_does(void) {
    uint32_t r1 = R1;
    ref ar0 = AR0;
    R0 = digits;
    for (AR0 = KODES; (R1 = *VIEW(uint32_t, AR0)) != R0 && R1 != 0xFFFFFFFFu;) AR0 += 2;
    if (R1 != 0xFFFFFFFFu) {
        R0 = VIEW(uint32_t, AR0)[1];
        port_call(R0);
        if (LEAVE) return;
    }
    AR0 = ar0;
    R1 = r1;
}
PORT(00492a90) { kode_does(); }

/* ---- the screen ------------------------------------------------------------------------------------------------------------- */

static void begins(void) {
    digits = kode_is_in = R0 = 0;
    scene_ready();
}
PORT(00491e40) { begins(); }
static void versus(void) {
    switch (step_now()) {
    case 0:
        begins();
        if (LEAVE) return;
        halves_show();
        if (LEAVE) return;
        process_start(CURTAIN_OPENS, 607);
        process_sleep(1, VERSUS, 1);
        return;
    case 1:
        portrait_show(character_1, 1);
        if (LEAVE) return;
        AR4 = AR1;
        portrait_show(character_2, 0);
        if (LEAVE) return;
        AR5 = AR1;
        logo_show();
        if (LEAVE) return;
        digits_show();
        if (LEAVE) return;
        battle_show();
        if (LEAVE) return;
        process_start(WAVES_LEFT, 26);
        process_start(WAVES_RIGHT, 26);
        R2 = 72;
        play_numbered();
        if (LEAVE) return;
        OBJECT(AR4)->velocity.x = F0 = 6.182_f;                /* the portraits come in from the sides */
        OBJECT(AR5)->velocity.x = F0 = -6.182_f;
        process_sleep(37, VERSUS, 2);
        return;
    case 2:
        OBJECT(AR4)->velocity.x = OBJECT(AR5)->velocity.x = F0 = 0.0_f;
        process_sleep(140, VERSUS, 3);
        return;
    case 3:
        kode_is_in = R0 = 1;
        kode_does();
        if (LEAVE) return;
        process_call(shows_patience, VERSUS, 4);
        return;
    default:
        scene_clear();
        process_return();
        return;
    }
}
PORT(004919b0) { versus(); }

void one_more_match(void) {
    enum { MOST = 999 };
    int32_t played = match_shown + 1;
    match_shown = (int32_t)(R0 = (uint32_t)(played > MOST ? MOST : played));
}
PORT(00491910) { one_more_match(); }
void versus_if_two(void) {
    game_phase = R0 = 5;
    both_are_players();
    if (FLAGS & CARRY) {
        one_more_match();
        versus();
    } else {
        process_return();
    }
}
PORT(00491940) { versus_if_two(); }
PORT(00491980) {
    arena_next();
    R0 = (uint32_t)the_arena;
    arena_loads();
    if (!LEAVE) versus();
}
