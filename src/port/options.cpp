/* Menus whose lines hold a setting: practice, the cheats, and what the menus for teams share with them.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "lost.h"
#include "roster.h"
#include "outside.h"

/* ---- settings that end somewhere ------------------------------------------------------------------------------------------- */

/* The caller has cleared carry. A step beyond the end sets it, and then there is no sound. Those for the options are not used
 * any more: in this version they are in the menus of the window. */
#define continues_left GLOBAL(int32_t, 0x004F161Cu)
template <typename number> static void less(number &value, number least) {
    if (value > least) value--;
    else set_flag(CARRY, 1);
}
template <typename number> static void more(number &value, number most) {
    if (value < most) value++;
    else set_flag(CARRY, 1);
}
PORT(004a4550) { less(difficulty, 0); }
PORT(004a4570) { more(difficulty, 5); }
PORT(004a4590) { less((int32_t &)rounds_to_win, 2); }
PORT(004a45b0) { more((int32_t &)rounds_to_win, 9); }
PORT(004a46b0) { less(continues_left, 0); }
PORT(004a46d0) { more(continues_left, 9); }
PORT(004a46f0) { less<uint8_t>(GLOBAL(uint8_t, 0x004F1614u), 0); }                     /* how loud everything is, */
PORT(004a4710) { more<uint8_t>(GLOBAL(uint8_t, 0x004F1614u), 10); }
PORT(004a4730) { less<uint8_t>(GLOBAL(uint8_t, 0x004F1618u), 0); }                     /* and the music (guess) */
PORT(004a4750) { more<uint8_t>(GLOBAL(uint8_t, 0x004F1618u), 10); }
PORT(004a45d0) { has_versus = !has_versus; }
PORT(004a45f0) { GLOBAL(uint8_t, 0x005417A4u) = !GLOBAL(uint8_t, 0x005417A4u); }
PORT(004a4610) { blood_is_on = !blood_is_on; }

/* The cheats. */
#define ENDINGS           0x005416B4u
#define FATALITIES_1      0x005416B8u
#define FATALITIES_2      0x005416BCu
#define LEVEL_FATALITIES  0x005416C0u
static void the_other(uint32_t cheat) { GLOBAL(uint32_t, cheat) = !GLOBAL(uint32_t, cheat); }
PORT(004a4b40) { the_other(ENDINGS); }
PORT(004a4b60) { the_other(FATALITIES_1); }
PORT(004a4b80) { the_other(FATALITIES_2); }
PORT(004a4ba0) { the_other(LEVEL_FATALITIES); }

/* How many play in a team, and which of its places is chosen. */
#define size_1   GLOBAL(int32_t, 0x004F1AE4u)
#define size_2   GLOBAL(int32_t, 0x004F1AE8u)
#define member_1 GLOBAL(int32_t, 0x0054151Cu)
#define member_2 GLOBAL(int32_t, 0x00541348u)
PORT(004a7610) { less(size_1, 1); }
PORT(004a7630) { more(size_1, 5); }
PORT(004a7650) { less(size_2, 1); }
PORT(004a7670) { more(size_2, 5); }
PORT(004a7d40) { less(member_1, 0); }
PORT(004a7d60) { more(member_1, size_1 - 1); }
PORT(004a7d90) { less(member_2, 0); }
PORT(004a7db0) { more(member_2, size_2 - 1); }

/* In both teams. Only the end of the one that is lit counts. */
#define carry_of_first GLOBAL(uint32_t, 0x0053FD44u)
static void first_counts(void) { if (SELF->local[0] == 3) FLAGS = carry_of_first; }
PORT(004a7de0) {
    less(member_1, 0);
    carry_of_first = FLAGS;
    set_flag(CARRY, 0);
    less(member_2, 0);
    first_counts();
}
PORT(004a7e20) {
    more(member_1, size_1 - 1);
    carry_of_first = FLAGS;
    set_flag(CARRY, 0);
    more(member_2, size_2 - 1);
    first_counts();
}

/* ---- settings that begin again -------------------------------------------------------------------------------------------------- */

#define practice_arena GLOBAL(uint32_t, 0x00541778u)
#define practice_1     GLOBAL(uint32_t, 0x004F11CCu)
#define practice_2     GLOBAL(uint32_t, 0x004F11D0u)
#define practice_level GLOBAL(uint32_t, 0x0054177Cu)
#define opponent_does  GLOBAL(uint32_t, 0x004F1234u)   /* nothing, what a drone does, or what another player wants */
#define shows_buttons  GLOBAL(int8_t, 0x004F1238u)
enum { PRACTISE = 15, LEVELS = 5, OPPONENTS = 3 };
static void one_back(uint32_t &value, uint32_t count) { if (--value == 0xFFFFFFFFu) value = count - 1; }
static void one_on(uint32_t &value, uint32_t count) { if (++value == count) value = 0; }
#ifdef OMK4_APART
/* Gold's six and ours (roster.h) come after the others. */
static uint32_t place_of(uint32_t fighter) {
    for (uint32_t i = 0; i < MORE_FIGHTERS; i++) if (more_fighters[i] == fighter) return PRACTISE + i;
    return fighter;
}
static uint32_t fighter_at(uint32_t place) { return place < PRACTISE ? place : more_fighters[place - PRACTISE]; }
static void next_fighter(uint32_t &who, void (*step)(uint32_t &value, uint32_t count)) {
    uint32_t place = place_of(who);
    step(place, PRACTISE + (roster_on ? (uint32_t)MORE_FIGHTERS : 0));
    who = fighter_at(place);
}
static uint32_t name_of_fighter(uint32_t who) {
    const uint32_t place = place_of(who);
    return place < PRACTISE ? GLOBAL(uint32_t, 0x004F11D8u + 4 * who) : GOLDS_NAMES + LONGEST_NAME * (place - PRACTISE);
}
/* They may have been chosen the last time, and not be there today. */
static void must_be_there(uint32_t &who) { if (who >= PRACTISE && !(roster_on && (from_gold(who) || is_ours(who)))) who = 0; }
static void must_be_open(uint32_t &arena) { if (!arena_is_open((int32_t)arena)) arena = 0; }
static uint32_t name_of_arena(uint32_t arena) { return arena == arena_listed(arena) ? GLOBAL(uint32_t, 0x004F11A0u + 4 * arena) : lost_arena_name(arena); }
#else
static void next_fighter(uint32_t &who, void (*step)(uint32_t &value, uint32_t count)) { step(who, PRACTISE); }
static uint32_t name_of_fighter(uint32_t who) { return GLOBAL(uint32_t, 0x004F11D8u + 4 * who); }
static uint32_t name_of_arena(uint32_t arena) { return GLOBAL(uint32_t, 0x004F11A0u + 4 * arena); }
#endif
PORT(004a2f70) { next_fighter(practice_1, one_back); }
PORT(004a2f90) { next_fighter(practice_2, one_back); }
PORT(004a2fb0) { next_fighter(practice_1, one_on); }
PORT(004a2fd0) { next_fighter(practice_2, one_on); }
PORT(004a2ff0) { one_back(practice_level, LEVELS); }
PORT(004a3010) { one_on(practice_level, LEVELS); }
PORT(004a3030) { one_on(opponent_does, OPPONENTS); }
PORT(004a3050) { one_back(opponent_does, OPPONENTS); }
PORT(004a3070) { shows_buttons ^= 1; }
PORT(004a3080) {
    if (more_arenas()) practice_arena = (uint32_t)arena_beside((int32_t)practice_arena, -1);
    else one_back(practice_arena, THE_SKULL);
}
PORT(004a30a0) {
    if (more_arenas()) practice_arena = (uint32_t)arena_beside((int32_t)practice_arena, 1);
    else one_on(practice_arena, THE_SKULL);
}

/* ---- the lines of such a menu ------------------------------------------------------------------------------------------------------ */

#define row_now   SELF->local[0]
static const struct setting *lines_of(uint32_t menu) { return &GLOBAL(const struct setting, menu); }
static ref *text_of(const struct setting *line) { return EDIT(ref, AR7 + (ref)line->slot); }

void setting_lit(uint32_t menu) {
    AR0 = *text_of(&lines_of(menu)[row_now]);
    const struct vector *at = &OBJECT(AR0)->position;
    OBJECT(the_cursor)->position.y = at->y - 5.0_f;
    OBJECT(the_cursor)->position.z = at->z;
}
PORT(004a3230) { setting_lit(c->argument[0]); }

PORT(004a2f50) {                                   /* what EXIT does: the menu looks at carry */
    play_this(810);
    set_flag(CARRY, 1);
}

static void row_goes(int8_t to) {
    R0 = (uint32_t)to;
    if (to != -1) {
        row_now = R0;
        menu_sound_chosen();
    }
    R5 = 7200;
}
static void changes(uint32_t how) {
    AR0 = how;
    if (how) {
        set_flag(CARRY, 0);
        port_call(how);
        if (LEAVE) return;
        if (!(FLAGS & CARRY)) menu_sound_moved();
    }
    R5 = 7200;
}
void settings_change(uint32_t menu) {
    if (menu_keys & 0x101) row_goes(lines_of(menu)[row_now].up);
    if (menu_keys & 0x202) row_goes(lines_of(menu)[row_now].down);
    if (menu_keys & 0x404) {
        changes(lines_of(menu)[row_now].left);
        if (LEAVE) return;
    }
    if (menu_keys & 0x808) changes(lines_of(menu)[row_now].right);
}
PORT(004a3290) { settings_change(c->argument[0]); }

/* The texts are made anew in every frame, because what they say may have changed. */
void words_from(uint32_t format, uint32_t a, uint32_t b) { outside_words(&GLOBAL(char, MENU_WORDS), format, a, b); }
void words_add(uint32_t text) {
    char *end = &GLOBAL(char, MENU_WORDS);
    while (*end) end++;
    for (const char *from = &GLOBAL(const char, text); (*end++ = *from++);) {}
}
static uint32_t name_of(uint32_t names, uint32_t which) { return GLOBAL(uint32_t, names + 4 * which); }
void settings_show(uint32_t menu, int count, void (*says)(int row)) {
    for (int i = 0; i < count; i++) {
        struct setting *line = &GLOBAL(struct setting, menu) + i;
        AR0 = *text_of(line);
        object_free(AR0);
        says(i);
        R0 = (uint32_t)line->y.bits;
        AR0 = line->text;
        menu_centre(line->text, line->y);
        OBJECT(AR0)->position.z = line->z;
        line->x = OBJECT(AR0)->position.x;
        R1 = (uint32_t)line->slot;
        *EDIT(ref, AR7 + R1) = AR0;
    }
}
void settings_begin(uint32_t menu, int count, uint32_t bars) {
    for (int i = 0; i < count; i++) {
        const struct setting *line = &lines_of(menu)[i];
        if (bars >> i & 1) menu_bar(0x00513938u, 0.0_f, line->y - 5.0_f, line->z);
        *text_of(line) = 0;
    }
    menu_cursor(0x004F42E0u);
}

#define OFF_OR_ON 0x004F0FC0u
enum { CHEAT_LINES = 6, PRACTICE_LINES = 10, SIZE_LINES = 6 };
#define CHEAT_MENU    0x004F1830u
#define PRACTICE_MENU 0x004F1250u
#define SIZE_MENU     0x004F1B38u
static void cheat_says(int row) {
    static const struct { uint32_t format, cheat; } what[] = {
        {0x004F2374u, ENDINGS}, {0x004F2364u, FATALITIES_1}, {0x004F2350u, FATALITIES_2}, {0x004F233Cu, LEVEL_FATALITIES}};
    if (row >= 1 && row <= 4) words_from(what[row - 1].format, name_of(OFF_OR_ON, GLOBAL(uint32_t, what[row - 1].cheat)), 0);
}
static void practice_says(int row) {
    switch (row) {
    case 1: words_from(0x004F232Cu, name_of_fighter(practice_1), 0); break;
    case 2: words_from(0x004F2320u, name_of_fighter(practice_2), 0); break;
    case 3: words_from(0x004F2310u, name_of(0x004F1220u, practice_level), 0); break;
    case 4: words_from(0x004F2304u, name_of(0x004F1240u, opponent_does), 0); break;
    case 5: words_from(0x004F22F4u, name_of_arena(practice_arena), 0); break;
    case 6: words_from(0x004F22E0u, name_of(OFF_OR_ON, (uint32_t)shows_buttons), 0); break;
    }
}
static void size_says(int row) {
    enum { TWO_TEXTS = 0x004F23C4u, WHO_PLAYS = 0x004F1A30u };
    if (row == 3) words_from(TWO_TEXTS, 0x004D0608u, name_of(WHO_PLAYS, GLOBAL(uint32_t, 0x004F1AECu)));
    if (row == 4) words_from(TWO_TEXTS, 0x004D0618u, name_of(WHO_PLAYS, GLOBAL(uint32_t, 0x004F1AF0u)));
}
static void cheats_show(void) { settings_show(CHEAT_MENU, CHEAT_LINES, cheat_says); }
static void practice_shows(void) { settings_show(PRACTICE_MENU, PRACTICE_LINES, practice_says); }
void sizes_show(void) { settings_show(SIZE_MENU, SIZE_LINES, size_says); }
PORT(004a4bc0) { cheats_show(); }
PORT(004a30f0) { practice_shows(); }
PORT(004a7690) { sizes_show(); }
void settings_end(uint32_t menu, int count) {
    for (int i = 0; i < count; i++) {
        AR0 = *text_of(&lines_of(menu)[i]);
        object_free(AR0);
    }
}
static void practice_words_go(void) { settings_end(PRACTICE_MENU, PRACTICE_LINES); }
PORT(004a30c0) { practice_words_go(); }

/* ---- behind it --------------------------------------------------------------------------------------------------------------------------- */

void menu_picture(void) {                          /* AR4 is the object then */
    AR0 = REF(0x00501288u);
    model_read();
    if (LEAVE) return;
    AR1 = REF(0x00504394u);
    flat_from_mesh();
    if (LEAVE) return;
    show_flat(drawn_fe18, AR0, 0xC2);
    AR5 = 0;
    AR4 = AR0;
}
PORT(004a4830) { menu_picture(); }

/* The object AR0 stands in the middle, with light on it. */
void menu_object(void) {
    OBJECT(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
    OBJECT(AR0)->kind = R0 = 9;
    object_show_world(AR0);
    AR6 = AR0;
    AR0 = effect_light;
    OBJECT(AR0)->brightness = F0 = 0.9_f;
    menu_place(AR0, 0x004F1030u);
    AR0 = the_camera;
    menu_place(AR0, 0x004F1040u);
}
PORT(004a4770) { menu_object(); }

/* Nothing happens any more in these. */
PORT(004a4110) { }
PORT(004a4120) { }
PORT(004a4130) { }
PORT(004a4140) { }
PORT(004a4150) { }

/* ---- the cheats and practice --------------------------------------------------------------------------------------------------------------- */

enum { CHEATS = 0x004A4CD0u, PRACTICE = 0x004A33D0u, MAIN_MENU = 0x004A2A50u, TOUR = 0x00401B70u, THEATRE = 0x004AA980u, BEGIN_MATCH = 0x004202C0u };
#define who_practises GLOBAL(int32_t, 0x00541378u)
#define fast_begin   GLOBAL(uint32_t, 0x00541774u)     /* (guess) */
#define both_held_for GLOBAL(int32_t, 0x0054133Cu)
static void fades_from(uint32_t menu, uint32_t step) {
    R1 = 32;
    process_call(screen_gets_dark, menu, step);
}

PORT(004a4cd0) {
    enum { LAST = 5 };
    switch (step_now()) {
    case 0:
        goro_is_open = 1;
        reiko_has_won = 1;
        noob_is_known = 1;
        scene_for_title();
        if (LEAVE) return;
        menu_picture();
        settings_begin(CHEAT_MENU, CHEAT_LINES, ~0u);
        row_now = LAST;
        break;
    case 1:
        cheats_show();
        setting_lit(CHEAT_MENU);
        settings_change(CHEAT_MENU);
        if (menu_choose()) {
            AR0 = lines_of(CHEAT_MENU)[row_now].chosen;
            if (AR0) {
                port_call(AR0);
                if (LEAVE) return;
            }
            if (FLAGS & CARRY) {
                play_this(815);
                cheats_show();
                fades_from(CHEATS, 2);
                return;
            }
        }
        break;
    default:
        fast_begin = 1;
        port_go_on(MAIN_MENU);
        return;
    }
    process_sleep(1, CHEATS, 1);
}

/* Whoever holds two buttons for ten seconds on the line for the difficulty gets the cheats. */
static int cheats_wanted(void) {
    if (GLOBAL(uint32_t, 0x004D30A4u) & 0x20 || GLOBAL(uint32_t, 0x004D30A8u) & 2) return 0;
    if (row_now != 3) {
        both_held_for = 0;
        return 0;
    }
    if (++both_held_for > 600) {
        play_this(3270);
        return 1;
    }
    if (both_held_for == 300) play_this(0x18BF);
    return 0;
}
static void practice_begins(void) {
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
    R0 = character_2;
    R1 = 1;
    body_read();
    if (LEAVE) return;
    body_loads = 0;
    game_phase = 4;
    practising = 1;
    port_go_on(BEGIN_MATCH);
}
PORT(004a33d0) {
    enum { BEGINS = 7, TO_THEATRE = 8, LEAVES = 9 };
    switch (step_now()) {
    case 0:
        practising = 0;
        game_phase = 2;
        scene_number = 1;
        who_practises = (int8_t)active_player;
        menu_picture();
        play_this(9);
        R5 = 7200;
#ifdef OMK4_APART
        must_be_there(practice_1);
        must_be_there(practice_2);
        must_be_open(practice_arena);
#endif
        settings_begin(PRACTICE_MENU, PRACTICE_LINES, ~0u);
        row_now = BEGINS;
        both_held_for = 0;
        break;
    case 1:
        if (cheats_wanted()) {
            port_go_on(CHEATS);
            return;
        }
        practice_shows();
        setting_lit(PRACTICE_MENU);
        settings_change(PRACTICE_MENU);
        if (menu_choose()) {
            if (row_now == TO_THEATRE) {
                port_go_on(THEATRE);
                return;
            }
            if (row_now == BEGINS || row_now == LEAVES) {
                int begins = row_now == BEGINS;
                play_this(begins ? 810 : 815);
                practice_shows();
                fades_from(PRACTICE, begins ? 4 : 2);
                return;
            }
        }
        break;
    case 2:
        scene_clear();
        fast_begin = 1;
        port_go_on(TOUR);
        return;
    case 3:
        port_go_on(MAIN_MENU);
        return;
    case 4:
        practice_words_go();
        scene_for_title();
        if (LEAVE) return;
        active_player = (uint8_t)who_practises;
        the_arena = (int32_t)practice_arena;
        rung = tower_chosen = practice_level;
        character_1 = practice_1;
        character_2 = practice_2;
        if (opponent_does != 1) {
            if (!second_human) player_joins(2);
            if (!first_human) player_joins(1);
        }
        models_go(6);
        models_go_from_menus();
        process_call(shows_patience, PRACTICE, 5);
        return;
    default:
        practice_begins();
        return;
    }
    process_sleep(1, PRACTICE, 1);
}

/* What the options page of the arcade did (guess): the game has no such page any more. */
static void page_wanted(uint32_t which) {
    play_this(810);
    SELF->local[20] = which;
    game_phase = 2;
    scene_number = 15;
}
PORT(004a4630) { page_wanted(1); }
PORT(004a4670) { page_wanted(2); }
