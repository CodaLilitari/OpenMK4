/* The end of a game: who has won, that it is over, and how good the fighter of an endurance was.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { VERSUS_OVER = 0x004A3CB0u, ARCADE_OVER = 0x004A3F20u, RATING = 0x004A4EB0u, LOSER_1_FALLS = 0x00421620u, LOSER_2_FALLS = 0x00421660u };
#define first_line  SELF->local[0]
#define second_line SELF->local[1]

/* The music stops, and the loser falls. */
static void loser_falls(void) {
    R0 = 91;
    scene_sound();
    if (LEAVE) return;
    R0 = 0;
    scene_sound();
    if (LEAVE) return;
    R2 = 38;
    AR2 = LOSER_1_FALLS;
    if (round_winner == 2) {
        R4 = 1;
        process_create(AR2);
        if (LEAVE) return;
    }
    AR2 = LOSER_2_FALLS;
    if (round_winner == 1) {
        R5 = 1;
        process_create(AR2);
    }
}
PORT(004a3c20) { loser_falls(); }

/* A line comes from behind for 36 frames. */
static fixed &nearer(ref line) { return OBJECT(line)->velocity.z; }
PORT(004a3cb0) {
    enum { SECOND = 20 };
    switch (step_now()) {
    case 0:
        menu_centre(0x004D0320u, -20.0_f);         /* GAME OVER */
        first_line = AR0;
        AR0 = round_winner == 1 ? 0x004D0330u : 0x004D0340u;
        menu_centre(AR0, fixed_of(SECOND));        /* PLAYER 1 WINS, or 2. Nobody can see it yet */
        second_line = AR0;
        OBJECT(first_line)->position.z = OBJECT(second_line)->position.z = 10.0_f;
        OBJECT(second_line)->position.y = -4000.0_f;
        nearer(first_line) = -0.25_f;
        process_sleep(36, VERSUS_OVER, 1);
        return;
    case 1:
        nearer(first_line) = 0.0_f;
        if (!finishing_move) {
            loser_falls();
            if (!LEAVE) process_sleep(30, VERSUS_OVER, 2);
            return;
        }
        [[fallthrough]];
    case 2:
        OBJECT(second_line)->position.y = fixed_of(SECOND);
        nearer(second_line) = -0.25_f;
        process_sleep(36, VERSUS_OVER, 3);
        return;
    case 3:
        nearer(second_line) = 0.0_f;
        process_sleep(60, VERSUS_OVER, 4);
        return;
    case 4:
        process_sleep(60, VERSUS_OVER, 5);
        return;
    case 5:
        process_sleep(240, VERSUS_OVER, 6);
        return;
    default:
        scene_clear();
        back_to_title();
    }
}

static void line_with(uint32_t format, uint32_t number, fixed y) {
    words_from(format, number, 0);
    menu_centre(MENU_WORDS, y);
}
static void rating(void) {                         /* for process_call */
    switch (step_now()) {
    case 0: {
        game_phase = 2;
        scene_number = 1;
        play_this(9);
        scene_for_title();
        if (LEAVE) return;
        menu_picture();
        menu_centre(0x004D03D8u, -100.0_f);
        menu_centre(0x004D02E0u, 100.0_f);
        line_with(0x004F23B4u, (uint32_t)body_count, -60.0_f);
        line_with(0x004F23A0u, perfect_kills, -30.0_f);
        line_with(0x004F2390u, fatalities_done, 0.0_f);
        int32_t level = body_count / 2;
        R0 = level < 0 ? 0 : level > 7 ? 7 : (uint32_t)level;
        menu_centre(GLOBAL(uint32_t, 0x004F1908u + 4 * R0), 62.0_f);
        menu_centre(0x004F2380u, 40.0_f);
        break;
    }
    case 1:
        if (menu_choose()) {
            menu_sound_moved();
            R1 = 8;
            process_call(screen_gets_dark, RATING, 2);
            return;
        }
        break;
    default:
        process_return();
        return;
    }
    process_sleep(1, RATING, 1);
}
PORT(004a4eb0) { rating(); }
PORT(004a3f20) {
    switch (step_now()) {
    case 0:
        menu_centre(0x004D0320u, -20.0_f);
        first_line = AR0;
        OBJECT(first_line)->position.z = 10.0_f;
        nearer(first_line) = -0.25_f;
        process_sleep(36, ARCADE_OVER, 1);
        return;
    case 1:
        nearer(first_line) = 0.0_f;
        if (!finishing_move) {
            loser_falls();
            if (!LEAVE) process_sleep(60, ARCADE_OVER, 2);
            return;
        }
        [[fallthrough]];
    case 2:
        process_sleep(60, ARCADE_OVER, 3);
        return;
    case 3:
        process_sleep(240, ARCADE_OVER, 4);
        return;
    case 4:
        R0 = 0;
        scene_is_plain();
        scene_clear();
        if (is_ultimate) {
            process_call(rating, ARCADE_OVER, 5);
            return;
        }
        [[fallthrough]];
    default:
        back_to_title();
    }
}
