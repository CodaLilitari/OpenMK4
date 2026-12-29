/* The menu for the three kinds of endurance matches, and the screen on which a second player can join.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum {                                             /* processes */
    KINDS = 0x004A9980u, MARK_BLINKS = 0x004A9BB0u, MAY_JOIN = 0x004A9C70u, MAIN_MENU = 0x004A2A50u,
    LEAVES_MENU = 0x004A2F50u, BLINKS = 565,       /* the last is an id */
};
enum { KIND_MENU = 0x004F1E28, KIND_LINES = 5 };

static int begins(void) {                          /* 0 if the process gives up the CPU */
    game_phase = 2;
    scene_number = 1;
    scene_for_title();
    return !LEAVE;
}

/* ---- the menu --------------------------------------------------------------------------------------------------------------- */

static void says_nothing_new(int) { }
static void kinds_show(void) { settings_show(KIND_MENU, KIND_LINES, says_nothing_new); }
PORT(004a98f0) { kinds_show(); }
static void kinds_leave(uint32_t step) {
    kinds_show();
    R1 = 32;
    process_call(screen_gets_dark, KINDS, step);
}
PORT(004a9980) {
    uint32_t step = step_now();
    if (step > 2) {
        port_go_on(MAIN_MENU);
        return;
    }
    int leaves = 0;
    if (step == 2) {
        port_call(AR5);
        if (LEAVE) return;
        leaves = FLAGS & CARRY;
    } else {
        if (!step) {
            if (!begins()) return;
            menu_picture();
            play_this(9);
            R5 = 7200;
            settings_begin(KIND_MENU, KIND_LINES, 0x1F);
            SELF->local[0] = 4;
        }
        kinds_show();
        setting_lit(KIND_MENU);
        settings_change(KIND_MENU);
        if (menu_choose()) {
            AR5 = (&GLOBAL(const struct setting, KIND_MENU))[SELF->local[0]].chosen;
            if (AR5 && AR5 != LEAVES_MENU) {
                menu_sound_moved();
                kinds_leave(2);
                return;
            }
            leaves = AR5 == LEAVES_MENU || FLAGS & CARRY;
        }
    }
    if (!leaves) {
        process_sleep(1, KINDS, 1);
        return;
    }
    play_this(815);
    kinds_leave(3);
}

/* ---- who plays ----------------------------------------------------------------------------------------------------------------- */

#define is_ready(side) GLOBAL(uint32_t, (side) ? 0x00541688u : 0x00541350u)
#define waits_for      GLOBAL(int32_t, 0x0054137Cu)            /* frames since somebody has pressed something */
#define the_place      SELF->local[0]              /* where the mark is: 0 on the left, or 1 */
#define his_text(side) SELF->local[1 + (side)]

PORT(004a9bb0) {                                   /* the mark blinks */
    uint32_t step = step_now();
    if (!step) AR6 = OBJECT(AR6)->parts;
    PART(AR6)->mesh = R0 = step == 1 ? REF(0x0050B184u) : REF(0x0050B168u);
    process_sleep(8, MARK_BLINKS, step == 1 ? 2 : 1);
}
static void picture_begins(void) {
    static const uint32_t halves[] = {0x0050DB14u, 0x0050DB30u};
    for (int side = 0; side < 2; side++) {
        AR1 = REF(halves[side]);
        object_from_model();
        if (LEAVE || FLAGS & ZERO) return;
        OBJECT(AR0)->position.x = side ? 100.0_f : -99.0_f;
        OBJECT(AR0)->kind = R0 = 31;
        show_flat(drawn_fe18, AR0, 0xC2);
        if (LEAVE) return;
    }
    AR1 = REF(0x0050B168u);
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    OBJECT(AR0)->kind = 590;
    object_show_world(AR0);
    if (LEAVE) return;
    OBJECT(AR0)->position = vector{-0.325_f, 0.096_f, -3.2_f};
    AR6 = AR0;
    AR0 = the_camera;
    OBJECT(AR0)->angles = vector{F0 = 0.0_f, 0.0_f, 0.0_f};
    OBJECT(AR0)->position = vector{0.0_f, 0.0_f, -5.0_f};
    process_start(MARK_BLINKS, BLINKS);
}
static void side_says(int side, uint32_t text, fixed y) {
    menu_centre(text, y);
    OBJECT(AR0)->position.z = 1.25_f;
    OBJECT(AR0)->position.x = OBJECT(AR0)->position.x + (side ? 130.0_f : -130.0_f);
}
static void joining_begins(void) {
    waits_for = 0;
    is_ready(0) = active_player == 1;
    is_ready(1) = active_player != 1;
    if (!begins()) return;
    AR0 = REF(0x00509188u);
    model_read();
    if (LEAVE) return;
    play_this(81);
    picture_begins();
    if (LEAVE) return;
    the_place = his_text(0) = his_text(1) = 0;
    side_says(0, 0x004D35E8u, 130.0_f);            /* PLAYER 1 */
    side_says(1, 0x004D35F8u, 130.0_f);
    process_sleep(1, MAY_JOIN, 3);
}
static void both_shown(void) {
    for (int side = 0; side < 2; side++) {
        AR0 = his_text(side);
        object_free(AR0);
    }
    for (int side = 0; side < 2; side++) {
        side_says(side, is_ready(side) ? 0x004D3610u : 0x004D3608u, 150.0_f);              /* READY, or JOIN IN */
        his_text(side) = AR0;
    }
}
static void mark_moves(void) {
    if (the_place < 2) OBJECT(AR6)->position.x = F0 = the_place ? 0.32_f : -0.325_f;
    int left = (~input_1 & 0x0404) != 0, right = !left && ~input_1 & 0x0808;               /* a 0 is a key that is held */
    if (!left && !right) return;
    if (the_place != (uint32_t)right) {
        menu_sound_chosen();
        the_place = (uint32_t)right;
    }
    waits_for = 0;
}
static void side_presses(int side) {
    if (!(side ? player_2_chooses() || menu_starts & 0x20 : player_1_chooses() || menu_starts & 4)) return;
    waits_for = 0;
    if (is_ready(side)) {                          /* that is it, then */
        AR0 = AR6;
        object_free(AR0);
        AR6 = 0;
        play_this(810);
        process_kill_all_of(BLINKS);
    } else {
        is_ready(side) = 1;
        menu_sound_moved();
    }
}
PORT(004a9c70) {
    enum { LONG_ENOUGH = 1800 };
    switch (step_now()) {
    case 0:
        joining_begins();
        return;
    case 1:
        scene_for_title();
        if (LEAVE) return;
        if (is_ready(0) && is_ready(1)) port_go_on(the_place ? 0x004A2660u : 0x004A2390u);     /* against each other */
        else port_go_on(the_place ? 0x004A25E0u : 0x004A22C0u);                                /* against the computer */
        return;
    case 2:
        port_go_on(MAIN_MENU);
        return;
    }
    both_shown();
    if (AR6) {
        mark_moves();
        side_presses(0);
        side_presses(1);
        if (++waits_for <= LONG_ENOUGH) {
            process_sleep(1, MAY_JOIN, 3);
            return;
        }
    }
    R1 = 32;
    process_call(screen_gets_dark, MAY_JOIN, 1);
}
