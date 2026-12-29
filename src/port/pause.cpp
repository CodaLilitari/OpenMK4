/* Pausing a fight, and the list of moves. What the pause offers is a menu of the window; it leaves a note of what was chosen.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "outside.h"
#include "roster.h"

enum { PAUSE = 0x004A42B0u, MOVE_LIST = 0x004A38A0u, TITLE = 0x004200B0u, BEGIN_MATCH = 0x004202C0u, GAME = 0x1000 };
#define is_paused   GLOBAL(uint32_t, 0x00AB2214u)      /* by the window */

/* ---- the moves of both fighters -------------------------------------------------------------------------------------------- */

/* AR4 is the process of the one whose list is shown. AR5 and AR6 are its two pictures. */
static void next_frame(uint32_t step) { process_sleep(1, MOVE_LIST, step); }
static int gets_darker(void) {
    all_light -= 20;
    if ((int32_t)all_light > 0) return 0;
    all_light = 0;
    return 1;
}
static int gets_lighter(void) {
    all_light += 20;
    if ((int32_t)all_light < 256) return 0;
    all_light = 256;
    return 1;
}
/* A page for each character: its picture, and the model that has it. Gold's (roster.h) have both side by side. */
static uint32_t list_of(uint32_t character) {
#ifdef OMK4_APART
    if (from_gold(character)) return *VIEW(ref, golds_ref(GOLDS_PAGES) + 2 * character + 1) << 2;
    if (is_ours(character)) return 0;
#endif
    return GLOBAL(uint32_t, 0x004F13B8u + 4 * character);
}
static ref model_of_list(uint32_t character) {
#ifdef OMK4_APART
    if (from_gold(character)) return *VIEW(ref, golds_ref(GOLDS_PAGES) + 2 * character);
    if (is_ours(character)) return 0;
#endif
    return REF(GLOBAL(uint32_t, 0x004D32B8u + 4 * character));
}
enum : uint32_t { SKULLS = 0x00506694 };           /* around the PC version's pages */
#ifdef OMK4_APART
/* Gold does not tell what Sektor can do, and nobody what ours can. So these pages are new. */
enum { PAGE_TEXT = 0xA000, MOST_LINES = 13 };      /* what menu_text() makes */
struct move_line { char what[20], how[16]; };
static const struct move_line sektors_moves[] = {
    {"SEKTOR", ""}, {"WEAPON", "B.F.HK"}, {"ROCKET", "F.F.LP"}, {"HOMING ROCKET", "F.D.B.HP"}, {"TWO ROCKETS", "B.B.F.LP"},
    {"TELEPORT PUNCH", "F.F.LK"}, {"FATALITY", "F.F.D.F.BLK"}, {"FATALITY II", "F.F.F.B.BLK"}, {"SPIKE FATALITY", "D.F.B.LK"},
    {"FAN FATALITY", "B.F.F.HK"}};
static const struct move_line smokes_moves[] = {
    {"SMOKE", ""}, {"WEAPON", "F.F.HK"}, {"HARPOON", "B.B.LP"}, {"BREATHE FIRE", "D.F.LP"}, {"TELEPORT PUNCH", "D.B.HP"}, {"UPPERCUT", "F.F.LK"},
    {"INVISIBILITY", "BLK+HK"}, {"AIR GRAB", "D.F.BLK, LP"}, {"AIR THROW", "BLK (IN AIR)"}, {"FATALITY", "B.F.F.B.BLK"}, {"FATALITY II", "B.F.D.U.HP"},
    {"SPIKE FATALITY", "B.F.F.LK"}, {"FAN FATALITY", "F.D.D.LK"}};
static const struct move_line mans_moves[] = {
    {"SMOKE", ""}, {"WEAPON", "F.F.HK"}, {"SPEAR", "B.B.LP"}, {"BREATHE FIRE", "D.F.LP"}, {"TELEPORT PUNCH", "D.B.HP"}, {"INVISIBILITY", "BLK+HK"},
    {"AIR THROW", "BLK (IN AIR)"}, {"FATALITY", "B.F.F.B.BLK"}, {"FATALITY II", "B.F.D.U.HP"}, {"SPIKE FATALITY", "B.F.F.LK"}, {"FAN FATALITY", "F.D.D.LK"}};
static const struct move_line cybers_moves[] = {
    {"CYBER SUB-ZERO", ""}, {"WEAPON", "D.F.HK"}, {"ICE", "D.F.LP"}, {"ICE BOMB", "D.B.LP"}, {"SLIDE", "LP+BLK+LK"}, {"UPPERCUT", "F.F.LK"},
    {"AIR GRAB", "D.F.BLK, LP"}, {"FATALITY", "F.B.F.D.HP"}, {"FATALITY II", "B.B.D.B.HP"}, {"SPIKE FATALITY", "D.D.D.LK"}, {"FAN FATALITY", "D.U.U.U.HK"}};
static const struct page { uint32_t character; const struct move_line *line; int lines; } our_pages[] = {
#define LINES(list) list, sizeof(list) / sizeof *(list)
    {SEKTOR, LINES(sektors_moves)}, {SMOKE, LINES(smokes_moves)}, {HUMAN_SMOKE, LINES(mans_moves)}, {CYBER_SUB_ZERO, LINES(cybers_moves)}};
#undef LINES
static void keys_up_to(uint32_t text, fixed x, fixed y) {
    put_aside_too();
    AR1 = REF(text);
    R0 = PAGE_TEXT;
    R1 = 4;
    F3 = x;
    F4 = y;
    text_make_up_to();
    if (!LEAVE) take_back_too();
}
static void our_page(uint32_t character) {
    const struct page *page = our_pages;
    while (page->character != character) page++;
    AR1 = REF(SKULLS);
    flat_from_mesh();
    if (LEAVE || FLAGS & ZERO) return;
    AR6 = AR0;
    show_flat(drawn_fe14, AR0, 0xA2);
    memcpy(&GLOBAL(char, GOLDS_WORDS), page->line, (size_t)page->lines * sizeof *page->line);
    for (int i = 0; i < page->lines && !LEAVE; i++) {
        const uint32_t name = GOLDS_WORDS + (uint32_t)sizeof *page->line * (uint32_t)i, keys = name + (uint32_t)sizeof page->line->what;
        const fixed y = fixed_of(16 * i - (page->lines > 11 ? 110 : 102));
        if (!i) {
            menu_centre(name, y);
        } else {
            menu_text(name, -141.0_f, y);
            keys_up_to(keys, 133.0_f, y);
        }
    }
}
static void our_page_goes(void) { for (int i = 0; i < 2 * MOST_LINES; i++) object_free_kind(PAGE_TEXT); }
#endif
static void list_shown(void) {
    int first = AR4 == fighter_1_process;
    F0 = first ? -140.0_f : 140.0_f;
    R1 = first ? character_1 : character_2;
    if (list_of(R1)) {
        AR1 = REF(SKULLS);
        flat_from_mesh();
        if (LEAVE) return;
        AR6 = AR0;
        if (!(FLAGS & ZERO)) show_flat(drawn_fe14, AR0, 0xA2);
        AR1 = REF(list_of(R1));
        flat_from_mesh();
        if (LEAVE) return;
        AR5 = AR0;
        if (!(FLAGS & ZERO)) show_flat(drawn_fe14, AR0, 0xA2);
    }
#ifdef OMK4_APART
    else if (from_gold(R1) || is_ours(R1)) {
        AR5 = AR6 = 0;
        our_page(R1);
        if (LEAVE) return;
    }
#endif
    next_frame(2);
}
static void list_goes(void) {
    AR0 = AR5;
    object_free(AR0);
    AR0 = AR6;
    object_free(AR0);
#ifdef OMK4_APART
    our_page_goes();
#endif
}
static void lists_read(void) {
    models_go(8);
    for (int i = 0; i < 2; i++) {
        AR0 = model_of_list(i ? character_2 : character_1);
        if (!AR0) continue;
        model_read();
        if (LEAVE) return;
    }
    AR0 = REF(0x00504C18u);
    model_read();
}
#define shows_list GLOBAL(uint32_t, 0x00AB2D30u)
static void moves_shown(void) {                    /* for process_call */
    switch (step_now()) {
    case 0:
        all_light = 192;
        next_frame(1);
        return;
    case 1:
        if (!gets_darker()) {
            next_frame(1);
            return;
        }
        lists_read();
        if (LEAVE) return;
        game_phase = 1;
        shows_list = 1;
        list_shown();
        return;
    case 2:
        next_frame(gets_lighter() ? 3 : 2);
        return;
    case 3:
        if (menu_choose()) {
            menu_sound_chosen();
            next_frame(4);
        } else if (menu_keys & 0x0C0C) {
            AR4 = AR4 == fighter_1_process ? fighter_2_process : fighter_1_process;
            menu_sound_chosen();
            list_goes();
            list_shown();
        } else {
            next_frame(3);
        }
        return;
    case 4:
        if (!gets_darker()) {
            next_frame(4);
            return;
        }
        models_go(11);
        models_for_fight();
        list_goes();
        game_phase = 4;
        shows_list = 0;
        next_frame(5);
        return;
    default:
        if (!gets_lighter()) {
            next_frame(5);
            return;
        }
        paused_by = PAUSE;
        process_return();
    }
}
PORT(004a38a0) { moves_shown(); }

/* ---- what may follow a pause --------------------------------------------------------------------------------------------------- */

/* The match begins again, as it was chosen. */
static void match_again(void) {
    kodes_stay = 1;
    R0 = 0;
    scene_is_plain();
    scene_clear();
    choice_comes_back();
    R0 = (uint32_t)the_arena;
    arena_loads();
    if (LEAVE) return;
    kodes_reset();
    if (LEAVE) return;
    process_start(BEGIN_MATCH, GAME);
    paused_by = 0xFFFFFFFFu;
    game_phase = R0 = 0;
}
PORT(004a4170) { match_again(); }
static void match_ends(void) {
    AR2 = TITLE;
    R2 = GAME;
    process_create(AR2);
    if (LEAVE) return;
    paused_by = 0xFFFFFFFFu;
    game_phase = R0 = 2;
    play_this(0);
}
PORT(004a4230) { match_ends(); }

/* The game has no sound of its own while it is paused. */
#define was_paused GLOBAL(uint32_t, 0x005417A0u)
static void sounds_stop(void) {
    was_paused = 1;
    outside_sounds_end();
}
static void sounds_go_on(void) {
    if (was_paused) {
        was_paused = 0;
        wanted_begin();
    }
}
PORT(004a42a0) { sounds_stop(); }
PORT(004a4280) { sounds_go_on(); }

/* The process that looks after it. */
#define pause_wanted  GLOBAL(uint32_t, 0x0054179Cu)
#define wants_to_quit GLOBAL(uint32_t, 0x00541790u)
#define wants_again   GLOBAL(uint32_t, 0x00541794u)
#define wants_moves   GLOBAL(uint32_t, 0x00541798u)
#define sounds_lost   GLOBAL(int8_t, 0x00541814u)      /* they have to be read again (guess) */
static int somebody_pauses(void) {
    if (pause_wanted) return 1;
    int first = !!(menu_starts & 4), second = !!(menu_starts & 0x20);
    return (first && first_human) || (second && second_human) || ((first || second) && !first_human && !second_human);
}
static void fight_goes_on(void) {
    if (!is_paused) {
        sounds_go_on();
        paused_by = 0;
    }
    process_sleep(1, PAUSE, 1);
}
PORT(004a42b0) {
    uint32_t step = step_now();
    if (step > 2) {
        uint32_t first = VIEW(struct process, fighter_1_process)->character, second = VIEW(struct process, fighter_2_process)->character;
        if (first == SHINNOK || second == SHINNOK) {                      /* he may be somebody else at the moment */
            first = character_1;
            second = character_2;
        }
        characters_read(first, second);
        patience_over();
        patience_over();
        play_from_list(SOUNDS_4, R0 = 44);
        if (LEAVE) return;
        sounds_lost = 0;
        fight_goes_on();
        return;
    }
    if (step < 2) {
        if (somebody_pauses()) {
            pause_wanted = 0;
            outside_menu(PAUSED);
        }
        if (is_paused) {
            sounds_stop();
            paused_by = PAUSE;
        }
        if (wants_to_quit) {
            wants_to_quit = 0;
            menu_sound_moved();
            R0 = 0;
            scene_is_plain();
            scene_clear();
            patience_over();
            menu_centre(0x004D0250u, 100.0_f);
            be_patient = AR0;
            match_ends();
            process_end();
            return;
        }
        if (wants_again) {
            wants_again = 0;
            menu_sound_moved();
            R0 = 0;
            scene_is_plain();
            match_again();
            process_end();
            return;
        }
        if (wants_moves) {
            wants_moves = 0;
            paused_by = MOVE_LIST;
            process_call(moves_shown, PAUSE, 2);
            return;
        }
    }
    if (sounds_lost) process_call(shows_patience, PAUSE, 3);
    else fight_goes_on();
}
