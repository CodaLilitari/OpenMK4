/* A tournament of four or eight: how it is set up, who takes part, the board with the matches, and the champion.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "teams.h"

enum {                                             /* processes */
    SETUP = 0x004A5240u, ENTRANTS = 0x004A56D0u, BOARD = 0x004A6260u, MATCH_IS_OVER = 0x004A6E20u, CHAMPION = 0x004A70A0u,
    MAIN_MENU = 0x004A2A50u, TOUR = 0x00401B70u, AGAIN = 0x004202C0u, VERSUS = 0x00491980u, GAME = 0x1000,
};
enum { SETUP_MENU = 0x004F1930, SETUP_LINES = 7, MOST = 15 };  /* MOST: places on the board */
enum { NUMBER_OF_FIGHTERS = 1, CPU_BATTLES = 2 };              /* lines of the menu */

#define fighters_in  GLOBAL(int32_t, 0x00541338u)  /* 4 or 8 */
#define shows_all    GLOBAL(uint32_t, 0x004F1928u) /* matches in which nobody plays are shown, too */
#define match_number GLOBAL(uint32_t, 0x005417ACu)
#define lit_line     SELF->local[0]
#define fast_begin   GLOBAL(uint32_t, 0x00541774u) /* (guess) */

/* What stands beside a portrait. */
static uint32_t name_of(const struct entrant *who) { return GLOBAL(uint32_t, 0x004F1A38u + 4 * (uint32_t)who->number); }
static uint32_t player_of(const struct entrant *who) { return GLOBAL(uint32_t, 0x004F1A30u + 4 * who->is_human); }
static uint32_t level_of(const struct entrant *who) { return GLOBAL(uint32_t, 0x004F1220u + 4 * (uint32_t)who->skill); }
static void free_it(ref object) {
    AR0 = object;
    object_free(AR0);
}
static int picture_new(ref mesh) {                 /* AR0: 0 if the process gives up the CPU */
    AR1 = mesh;
    object_from_mesh();
    if (LEAVE) return 0;
    show_flat(drawn_fe10, AR0, 0xA2);
    return !LEAVE;
}

/* ---- how it is set up ------------------------------------------------------------------------------------------------------- */

PORT(004a50b0) {
    fighters_in /= 2;
    if (fighters_in < 4) fighters_in = 8;
}
PORT(004a50d0) {
    fighters_in *= 2;
    if (fighters_in > 8) fighters_in = 4;
}
PORT(004a50f0) { c->result = shows_all = !shows_all; }

static void setup_shows(void) {
    struct setting *line = &GLOBAL(struct setting, SETUP_MENU);
    for (int i = 0; i < SETUP_LINES; i++, line++) {
        ref slot = AR7 + (uint32_t)line->slot;
        free_it(*VIEW(ref, slot));
        F0 = line->y;
        AR0 = line->text;
        if (i == CPU_BATTLES) AR0 = shows_all ? 0x004D0420u : 0x004D0438u;                 /* SHOW, or SKIP CPU BATTLES */
        /* The last two say what the action key does, which depends on the line. */
        if (i == 5 && (lit_line == NUMBER_OF_FIGHTERS || lit_line == CPU_BATTLES)) F0 = 1000.0_f;
        if (i == 6 && lit_line != NUMBER_OF_FIGHTERS) F0 = 1000.0_f;
        menu_centre(AR0, F0);
        OBJECT(AR0)->position.z = line->z;
        line->x = OBJECT(AR0)->position.x;
        R1 = (uint32_t)line->slot;
        *EDIT(ref, slot) = AR0;
    }
}
PORT(004a5110) { setup_shows(); }
static void setup_begins(void) {
    match_shown = 1;
    models_go(8);
    scene_for_title();
    if (LEAVE) return;
    const struct setting *line = &GLOBAL(const struct setting, SETUP_MENU);
    for (int i = 0; i < SETUP_LINES; i++, line++) {
        if (i <= 3) menu_bar(0x0051391Cu, 0.0_f, line->y - 5.0_f, line->z);
        *EDIT(ref, AR7 + (uint32_t)line->slot) = 0;
    }
    menu_cursor(0x004F42C0u);
    lit_line = NUMBER_OF_FIGHTERS;
    fighters_in = 4;
    AR0 = REF(0x00509098u);
    model_read();
    if (LEAVE) return;
    menu_picture();
    AR5 = 0;
    play_this(9);
    process_sleep(1, SETUP, 1);
}
static void setup_changes(void) {
    if (AR5) free_it(AR5);
    if (!picture_new(fighters_in == 4 ? REF(0x0050D0CCu) : fighters_in == 8 ? REF(0x0050D0B0u) : AR1)) return;
    AR5 = AR0;
    if (!(FLAGS & ZERO)) {
        OBJECT(AR0)->position.x = 0.0_f;
        OBJECT(AR0)->position.y = -10.0_f;
    }
    setup_shows();
    setting_lit(SETUP_MENU);
    settings_change(SETUP_MENU);
    int leaves = 0;
    if (menu_choose()) {
        AR0 = (&GLOBAL(const struct setting, SETUP_MENU))[lit_line].chosen;
        if (AR0) {
            menu_sound_moved();
            port_call(AR0);
            if (LEAVE) return;
        }
        leaves = FLAGS & CARRY;
    }
    if (!leaves) {
        process_sleep(1, SETUP, 1);
        return;
    }
    play_this(815);
    setup_shows();
    R1 = 32;
    process_call(screen_gets_dark, SETUP, 2);
}
PORT(004a5240) {
    switch (step_now()) {
    case 0:
        setup_begins();
        return;
    case 1:
        setup_changes();
        return;
    }
    fast_begin = 1;
    port_go_on(MAIN_MENU);
}

/* ---- who takes part ------------------------------------------------------------------------------------------------------------- */

#define the_frame   GLOBAL(ref, 0x0054134Cu)       /* around the one who is being changed */
#define help_text(i) GLOBAL(ref, 0x00541388u + 4 * (uint32_t)(i))
enum { HELP_LINES = 11 };
static void help_shows(void) {
    static const struct { uint32_t text; int16_t y; } lines[HELP_LINES] = {
        {0x004D04BC, -100}, {0x004D04C0, -78}, {0x004D04D0, -53}, {0x004D04E8, -28}, {0x004D04F8, -3}, {0x004D0510, 22},
        {0x004D0528, 47}, {0x004D0538, 72}, {0x004D0548, 97}, {0x004D0560, 122}, {0x004D0578, 147}};
    for (int i = 0; i < HELP_LINES; i++) help_text(i) = 0;
    for (int i = 0; i < HELP_LINES; i++) {
        menu_centre(lines[i].text, fixed_of(lines[i].y));
        OBJECT(AR0)->position.x = 25.0_f;
        OBJECT(AR0)->position.z = 1.5_f;
        help_text(i) = AR0;
    }
}
PORT(004a54f0) { help_shows(); }
static void bytes_copy(uint32_t to, uint32_t from, int32_t count) {
    for (int32_t i = 0; i < count; i++) GLOBAL(uint8_t, to + (uint32_t)i) = GLOBAL(const uint8_t, from + (uint32_t)i);
}
PORT(004a5630) { bytes_copy(c->argument[0], c->argument[1], (int32_t)c->argument[2]); }
static void all_are_there(void) {
    for (int32_t i = 0; i < fighters_in; i++) entrants[i].state = 1;
}
PORT(004a5650) { all_are_there(); }
static void board_cleared(void) {
    for (int i = 0; i < MOST; i++) {
        ref *objects = &entrants[i].picture;       /* and three texts */
        for (int j = 0; j < 4; j++) {
            free_it(objects[j]);
            objects[j] = 0;
        }
    }
}
PORT(004a5670) { board_cleared(); }

/* The list can be longer than the screen, and comes from far away. The process has: */
#define far_away SELF->number[1]
#define moved_by SELF->number[2]
#define moves_to SELF->number[3]
#define A_ROW    184.0_f
static void entrants_begin(void) {
    game_phase = 2;
    scene_number = 13;
    is_series = 1;
    menu_lines_free();
    help_shows();
    settings_end(SETUP_MENU, SETUP_LINES);
    free_it(AR5);
    for (int i = 0; i < MOST; i++) entrants[i] = {};
    far_away = 10.0_f;
    moved_by = moves_to = 0.0_f;
    for (int32_t i = 0; i < fighters_in; i++) {
        struct entrant *who = &entrants[i];
        who->state = 0;
        random_word();
        who->skill = 0;
        who->face = 0;
        if (!face_turns(who->face, (int)(R0 & 0xFFFF))) who->face = (int8_t)((R0 & 0xFFFF) % ALL_FACES);
        who->number = (int8_t)i;
        who->is_human = i < 2;
    }
    AR1 = REF(0x0050A8E0u);
    object_from_model();
    if (LEAVE) return;
    show_flat(drawn_fe14, AR0, 0xA2);
    if (LEAVE) return;
    the_frame = AR0;
    object_unseen();
    lit_line = 0;
    process_sleep(1, ENTRANTS, 1);
}
static ref beside_portrait(uint32_t text, fixed y) {
    AR0 = text;
    menu_centre(AR0, y);
    OBJECT(AR0)->position.x = OBJECT(AR0)->position.x - 60.0_f;
    return AR0;
}
static int entrant_shows(int32_t i) {              /* 0 if the process gives up the CPU */
    struct entrant *who = &entrants[i];
    free_it(who->picture);
    free_it(who->player);
    free_it(who->level);
    if (!picture_new(portrait(who->face))) return 0;
    a_place = moved_by + fixed_of(i) * A_ROW - 256.0_f;
    if (!(FLAGS & ZERO)) OBJECT(AR0)->position = vector{-1760.0_f, a_place * 4.0_f, far_away * 4.0_f + 12.0_f};
    who->picture = AR0;
    AR4 = AR0;
    a_place = a_place / 3 - 16.0_f;
    AR0 = the_frame;
    if ((uint32_t)i == lit_line) OBJECT(AR0)->position = OBJECT(AR4)->position;
    if (frames_passed & 8) object_unseen();
    else object_seen();
    fixed z = far_away / 3 + 1.0_f;
    AR0 = who->name;
    if (!AR0) who->name = beside_portrait(GLOBAL(uint32_t, 0x004F1A38u + 4 * (uint32_t)i), a_place);
    OBJECT(AR0)->position.y = a_place;
    OBJECT(AR0)->position.z = z;
    who->player = beside_portrait(player_of(who), a_place + 20.0_f);
    OBJECT(AR0)->position.z = z;
    who->level = beside_portrait(level_of(who), a_place + 40.0_f);
    OBJECT(AR0)->position.z = z;
    if (who->is_human) object_unseen();
    return 1;
}
static fixed place_of_line(void) { return fixed_of((int32_t)lit_line) * A_ROW + moves_to; }
static void entrants_change(void) {                /* what the keys do, for either player */
    if (menu_keys & 0x0101 && (int32_t)lit_line > 0) {
        menu_sound_chosen();
        lit_line--;
        if (place_of_line() < 0.0_f) moves_to = moves_to + A_ROW;
    }
    if (menu_keys & 0x0202 && (int32_t)lit_line < fighters_in - 1) {
        menu_sound_chosen();
        lit_line++;
        if (!(place_of_line() < 736.0_f)) moves_to = moves_to - A_ROW;
    }
    struct entrant *who = &entrants[lit_line];
    if (menu_back()) {
        if (++who->skill > 4) who->skill = 0;
        menu_sound_moved();
    }
    if (menu_keys & 0x0404) {
        if (!face_turns(who->face, -1) && --who->face < 0) who->face = 14;
        menu_sound_moved();
    }
    if (menu_keys & 0x0808) {
        if (!face_turns(who->face, 1) && ++who->face > 14) who->face = 0;
        menu_sound_moved();
    }
}
PORT(004a56d0) {
    if (!step_now()) {
        entrants_begin();
        return;
    }
    if (far_away >= 0.5_f) far_away = far_away - 0.5_f;
    moved_by = (moves_to - moved_by) / 4 + moved_by;
    for (int32_t i = 0; i < fighters_in; i++) if (!entrant_shows(i)) return;
    entrants_change();
    if (menu_start()) {
        play_this(810);
        free_it(the_frame);
        the_frame = 0;
        for (int i = 0; i < HELP_LINES; i++) free_it(help_text(i));
        board_cleared();
        match_number = 0;
        all_are_there();
        port_go_on(BOARD);
        return;
    }
    if (menu_accept()) {
        entrants[lit_line].is_human = !entrants[lit_line].is_human;
        menu_sound_moved();
    }
    process_sleep(1, ENTRANTS, 1);
}

/* ---- the board --------------------------------------------------------------------------------------------------------------------- */

static ref on_board(uint32_t text, fixed x, fixed y, fixed z) {
    AR0 = text;
    menu_text(AR0, x, y);
    OBJECT(AR0)->position.z = z;
    return AR0;
}
/* Pictures are four times as far away as their places say, and the texts have a third of them. */
static void board_place(struct entrant *who, fixed x, fixed y, fixed z) {
    if (!picture_new(who->state == 1 ? portrait(who->face) : REF(0x0050A598u))) return;
    if (!(FLAGS & ZERO)) {
        if (!who->state) OBJECT(AR0)->angles.y = 3.1416_f;
        OBJECT(AR0)->position = vector{x * 4.0_f, y * 4.0_f, z * 4.0_f + 12.0_f};
    }
    who->picture = AR0;
    if (who->state != 1) return;
    fixed left = x / 3 + 48.0_f, middle_y = y / 3, near = z / 3 + 1.0_f;
    who->name = on_board(name_of(who), left, middle_y - 10.0_f, near);
    who->player = on_board(player_of(who), left, middle_y + 10.0_f, near);
    who->level = on_board(level_of(who), left, middle_y + 30.0_f, near);
    if (who->is_human) object_unseen();
}
PORT(004a5e50) {
    board_place(&GLOBAL(struct entrant, c->argument[0]), number_in(c->argument[1]), number_in(c->argument[2]), number_in(c->argument[3]));
}

/* Who fights next, and how well the computer plays. */
static void human_or_not(const struct entrant *who, uint32_t human, uint32_t streak) {
    AR0 = REF(human);
    AR1 = REF(streak);
    *EDIT(uint32_t, AR1) = 0;
    *EDIT(uint32_t, AR0) = 0;
    if (who->is_human) player_ready();
}
void match_between(const struct entrant *first, const struct entrant *second) {
    skill_1 = (uint32_t)first->skill;
    skill_2 = (uint32_t)second->skill;
    rung = first->is_human || second->is_human ? 7 : 10;
    human_or_not(first, 0x00538388u, 0x00538360u);
    human_or_not(second, 0x00535E08u, 0x00538680u);
    new_game();
    in_pairs = 0;
    character_1 = who_is_at(first->face);
    character_2 = who_is_at(second->face);
}
PORT(004a6030) { match_between(&GLOBAL(const struct entrant, c->argument[0]), &GLOBAL(const struct entrant, c->argument[1])); }
static void fight_begins(void) {
    models_go(4);
    models_go_from_menus();
    R0 = (uint32_t)the_arena;
    arena_loads();
    if (LEAVE) return;
    kodes_reset();
    AR4 = REF(0x00533C7Cu);
    bodies_read();
    if (LEAVE) return;
    models_read_now();
    port_go_on(AGAIN);
}
PORT(004a6130) { fight_begins(); }
static void keys_asked(void) {                     /* a panel in front of the board */
    AR1 = REF(0x0050FD9Cu);
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    OBJECT(AR0)->position.x = -265.0_f;
    OBJECT(AR0)->position.y = F0 = 115.0_f;
    show_flat(drawn_fe14, AR0, 0xA2);
    if (!LEAVE) OBJECT(AR0)->position.z = F0 = 1.3_f;
}
PORT(004a61e0) { keys_asked(); }

/* Tables say which two places fight in each match, and where the winner goes. Behind the last match is a number below 0: that
 * place is the champion's. */
static int32_t first_place(uint32_t match) { return GLOBAL(int32_t, (fighters_in == 4 ? 0x004F1A58u : 0x004F1A70u) + 4 * match); }
static int is_decided(void) { return first_place(match_number + 1) < 0; }
static struct entrant *fighter(int which) { return &entrants[first_place(match_number) + which]; }

static void board_begins(void) {
    game_phase = 2;
    scene_number = 13;
    if (is_decided()) {
        port_go_on(CHAMPION);
        return;
    }
    models_go(8);
    AR0 = REF(0x00509098u);
    model_read();
    if (LEAVE) return;
    AR0 = REF(0x0050F290u);
    model_read();
    if (LEAVE) return;
    play_this(9);
    #define a_row GLOBAL(int32_t, 0x0053FD44u)
    for (int i = 0; i < fighters_in; i++)
        board_place(&entrants[i], -900.0_f, fixed_of(i - fighters_in / 2) * 192.0_f + 96.0_f, 3.0_f);
    for (int i = 0; i < fighters_in / 2; i++) {
        a_row = i - fighters_in / 4;
        board_place(&entrants[8 + i], -350.0_f, fixed_of(a_row) * 355.2_f + 177.6_f, 3.0_f);
    }
    for (int i = 0; i < fighters_in / 4; i++) {
        fixed y = 0.0_f;
        if (fighters_in != 4) {
            a_row = i - fighters_in / 8;
            y = fixed_of(a_row) * 499.2_f + 249.6_f;
        }
        board_place(&entrants[12 + i], 200.0_f, y, 3.0_f);
    }
    for (int i = 0; i < fighters_in / 8; i++) board_place(&entrants[14 + i], 750.0_f, 0.0_f, 3.0_f);
    play_this(720);
    if (LEAVE) return;
    R5 = 0;
    process_sleep(1, BOARD, 1);
}

/* It comes nearer, and moves until the next two are in the middle. 0 as long as it does. */
static int board_moves(void) {
    #define near_enough GLOBAL(uint32_t, 0x0053FD44u)
    AR0 = fighter(0)->picture;
    F0 = OBJECT(AR0)->position.x / 4;
    F1 = OBJECT(AR0)->position.y / 4;
    F2 = OBJECT(AR0)->position.z / 4;
    F3 = (-450.0_f - F0) / 8;
    F4 = (-100.0_f - F1) / 8;
    near_enough = 0;
    for (int i = 0; i < MOST; i++) {
        const struct entrant *who = &entrants[i];
        AR0 = who->picture;
        if (!AR0) continue;
        struct vector *at = &OBJECT(AR0)->position;
        F0 = at->x / 4 + F3;
        F1 = at->y / 4 + F4;
        F2 = at->z / 4;
        if (F2 > 3.1_f) F2 = F2 - 0.05_f;
        else near_enough = 1;
        *at = vector{F0 * 4.0_f, F1 * 4.0_f, F2 * 4.0_f};
        F0 = F0 / 3 + 48.0_f;
        F1 = F1 / 3 - 4.0_f;
        F2 = (F2 - 3.0_f) / 3;
        if (!who->state) continue;
        const ref texts[] = {who->name, who->player, who->level};
        for (int j = 0; j < 3; j++) {
            AR0 = texts[j];
            OBJECT(AR0)->position = vector{F0, F1 + fixed_of(20 * j - 10), F2 + 1.0_f};
        }
    }
    if (F3 < 0.0_f) F3 = -F3;
    if (F4 < 0.0_f) F4 = -F4;
    return F3 < 1.0_f && F4 < 1.0_f && near_enough;
}
enum { SHAKES = 10 };                              /* that long, and in the last frame everything is in its place */
static void board_shakes(void) {
    if (R5 == SHAKES - 1) a_place = 0.0_f;
    else a_place = random_float(F0 = 0.1_f);
    for (int i = 0; i < MOST; i++) {
        const struct entrant *who = &entrants[i];
        AR0 = who->picture;
        if (!AR0) continue;
        OBJECT(AR0)->position.z = a_place * 4.0_f + 12.0_f;
        if (!who->state) continue;
        F0 = a_place / 3;
        OBJECT(who->name)->position.z = F0 + 1.0_f;
        AR0 = who->player;
        OBJECT(AR0)->position.z = F0 + 1.0_f;
    }
    process_sleep(1, BOARD, 3);
}

/* Players say that they are ready: AR4 and AR5 are the texts that ask them to, or 0. */
#define KEY_TEXT_AT 175.0_f
static ref to_the_side(uint32_t text, fixed y, int side) {
    AR0 = text;
    menu_centre(AR0, y);
    OBJECT(AR0)->position.x = OBJECT(AR0)->position.x + (side ? 140.0_f : -140.0_f);
    OBJECT(AR0)->position.z = 1.5_f;
    return AR0;
}
static void players_asked(void);
static void two_are_next(void) {
    AR4 = AR5 = 0;
    if (fighter(0)->is_human != 1 && fighter(1)->is_human != 1) {
        process_sleep(60, BOARD, 4);
        return;
    }
    keys_asked();
    for (int side = 0; side < 2; side++) {
        const struct entrant *who = fighter(side);
        if (who->is_human != 1) continue;
        to_the_side(name_of(who), 155.0_f, side);
        (side ? AR5 : AR4) = to_the_side(0x004D0590u, KEY_TEXT_AT, side);  /* PRESS ACTION KEY */
    }
    players_asked();
}
static void match_or_result(void) {
    if (!shows_all && !first_human && !second_human) {
        random_word();
        round_winner = R0 & 1 ? 1 : 2;
        port_go_on(MATCH_IS_OVER);
    } else if (has_versus) {
        fight_begins();
    } else {
        process_call(shows_patience, BOARD, 7);
    }
}
static void players_asked(void) {
    for (int side = 0; side < 2; side++) {
        ref text = side ? AR5 : AR4;
        if (text) OBJECT(text)->position.y = frames_passed & 8 ? KEY_TEXT_AT : 4000.0_f;
    }
    for (int side = 0; side < 2; side++) {
        uint32_t &text = side ? AR5 : AR4;
        if (!text || !(side ? player_2_chooses() : player_1_chooses())) continue;
        free_it(text);
        text = 0;
        to_the_side(0x004D0588u, KEY_TEXT_AT, side);           /* WAITING */
        menu_sound_moved();
    }
    if (AR4 || AR5) {
        process_sleep(1, BOARD, 5);
        return;
    }
    board_cleared();
    scene_for_title();
    if (LEAVE) return;
    if (is_decided()) {
        port_go_on(CHAMPION);
        return;
    }
    match_between(fighter(0), fighter(1));
    models_go(8);
    models_go(6);
    models_go(5);
    if (has_versus == 1) process_call(VERSUS, BOARD, 6);
    else match_or_result();
}
PORT(004a6260) {
    switch (step_now()) {
    case 0:
        board_begins();
        return;
    case 1:
        if (!menu_any() && (int32_t)++R5 < 60) process_sleep(1, BOARD, 1);
        else process_sleep(1, BOARD, 2);
        return;
    case 2:
        if (!board_moves()) {
            process_sleep(1, BOARD, 2);
            return;
        }
        R5 = 0;
        play_this(845);
        if (!LEAVE) board_shakes();
        return;
    case 3:
        if ((int32_t)++R5 < SHAKES) board_shakes();
        else two_are_next();
        return;
    case 4:
    case 5:
        players_asked();
        return;
    case 6:
        match_or_result();
        return;
    }
    fight_begins();
}

/* After a match: the winner goes to his next place. */
static void winner_moves_on(void) {
    models_go(8);
    models_go(7);
    scene_clear();
    one_more_match();
    banks_read(30, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    scene_for_title();
    if (LEAVE) return;
    AR0 = REF(0x00509098u);
    model_read();
    if (LEAVE) return;
    menu_picture();
    int32_t to = GLOBAL(int32_t, (fighters_in == 4 ? 0x004F1A98u : 0x004F1AA8u) + 4 * match_number);
    entrants[to] = *fighter(round_winner != 1);
    AR2 = BOARD;
    match_number++;
    R2 = GAME;
    process_create(AR2);
    if (!LEAVE) process_end();
}
PORT(004a6e20) {
    if (!step_now()) process_call(shows_patience, MATCH_IS_OVER, 1);
    else winner_moves_on();
}

/* ---- the champion -------------------------------------------------------------------------------------------------------------------- */

#define the_champion GLOBAL(ref, 0x00536008u)
enum { TROPHY_HAND = 9 };
static void trophy_held(void) {
    AR1 = REF(0x0050B398u);
    parts_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    ref trophy = GLOBAL(ref, 0x00538328u) = AR0;
    PART(trophy)->angles = vector{0.0_f, 0.3927_f, 0.0_f};
    PART(trophy)->position.x = 0.0_f;
    AR1 = part_with(AR6, R0 = TROPHY_HAND);
    if (LEAVE) return;
    AR0 = trophy;
    part_attach();
}
PORT(004a6fe0) { trophy_held(); }
static int panel(uint32_t mesh, fixed x) {
    AR1 = REF(mesh);
    object_from_mesh();
    if (LEAVE) return 0;
    OBJECT(AR0)->position.x = x;
    OBJECT(AR0)->position.y = F0 = -128.0_f;
    show_flat(drawn_fe18, AR0, 0xC2);
    return !LEAVE;
}
static void champion_begins(void) {
    game_phase = 2;
    scene_number = 1;
    scene_clear();
    scene_for_title();
    if (LEAVE) return;
    models_go(6);
    AR0 = REF(0x0050908Cu);
    model_read();
    if (LEAVE) return;
    AR0 = REF(0x00501270u);
    model_read();
    if (LEAVE) return;
    AR1 = REF(0x00503B0Cu);
    object_from_model();
    if (LEAVE) return;
    ref stage = GLOBAL(ref, 0x00538728u) = AR0;
    menu_object();
    OBJECT(stage)->position.y = -1.5_f;
    if (!panel(0x0050435Cu, -255.0_f) || !panel(0x00504378u, 0.0_f)) return;
    const struct entrant *winner = fighter(0);
    menu_centre(0x004D05A8u, 40.0_f);              /* CONGRATULATIONS */
    menu_centre(0x004D05B8u, 90.0_f);              /* IS TODAYS CHAMPION. */
    menu_centre(0x004D05D0u, 165.0_f);             /* PRESS ACTION KEY TO CONTINUE */
    OBJECT(AR0)->position.z = 1.5_f;
    AR0 = name_of(winner);
    menu_centre(AR0, 65.0_f);
    AR6 = the_camera;
    menu_place(AR6, 0x004F1AD8u);
    R2 = 0;
    character_1 = R0 = who_is_at(winner->face);
    R1 = 0;
    body_read_and_made();
    if (LEAVE) return;
    the_champion = AR6;
    struct object *he = OBJECT(AR6);
    he->position.z = -1.5_f;
    AR0 = effect_light;
    he->light = AR0;
    he->flags |= 0x80000;
    AR5 = REF(0x004FE2A0u);
    frame_run_new();
    if (LEAVE) return;
    AR0 = REF(0x00504BDCu);
    model_read();
    if (LEAVE) return;
    AR0 = REF(0x005091B8u);
    model_read_and_tell();
    if (LEAVE) return;
    port_call(0x00418F80u);                        /* something is in his other hand (last_foe.cpp) */
    trophy_held();
    play_this(9);
    process_sleep(1, CHAMPION, 1);
}
/* The trophy glitters now and then. */
static void glitters(void) {
    motions_start_over();
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = TROPHY_HAND);
    if (LEAVE || FLAGS & ZERO) return;
    AR0 = scratch_a;
    AR1 += offsetof(struct motion, place) / 4;
    *EDIT(struct vector, AR0) = vector{0.0_f, 0.01_f, 0.0_f};
    drop_from();
    if (LEAVE || !AR0) return;
    AR1 = PART(OBJECT(AR0)->parts)->motion;
    MOTION(AR1)->flags = R0 = (MOTION(AR1)->flags & 0xFF) | SIZED;
    MOTION(AR1)->size = 0.5_f;
    OBJECT(AR0)->position.y = OBJECT(AR0)->position.y + 0.1_f;
}
PORT(004a70a0) {
    if (!step_now()) {
        champion_begins();
        return;
    }
    AR6 = the_champion;
    frame_run();
    if (LEAVE) return;
    if (FLAGS & ZERO) OBJECT(AR6)->frame = 42;
    random_word();
    if (!(R0 & 15)) {
        glitters();
        if (LEAVE) return;
    }
    AR6 = the_camera;                              /* it goes slowly to its place */
    struct vector *at = &OBJECT(AR6)->position;
    at->y = F0 = at->y - (at->y + 1.65_f) / 32;
    at->z = F0 = at->z - (at->z + 6.0_f) / 32;
    if (!menu_choose()) {
        process_sleep(1, CHAMPION, 1);
        return;
    }
    play_this(805);
    scene_clear();
    AR2 = TOUR;
    R2 = GAME;
    process_create(AR2);
    if (!LEAVE) process_end();
}
