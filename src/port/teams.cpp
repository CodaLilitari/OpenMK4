/* Matches of two teams: how many are in each, who they are, and what comes between the matches. Whoever loses is out.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "teams.h"

enum {                                             /* processes */
    SIZES = 0x004A78E0u, FACE_IS_PICKED = 0x004A82C0u, ONE_PICKS = 0x004A8570u, BOTH_PICK = 0x004A8C50u, BEGINS = 0x004A91E0u,
    STANDINGS = 0x004A9370u, MAIN_MENU = 0x004A2A50u, TOUR = 0x00401B70u,
};
/* The menus. The first is for the sizes. One player alone picks everybody in the second; two do it at the same time. */
enum { SIZE_MENU = 0x004F1B38, TEAM_MENU = 0x004F1C10, BOTH_MENU = 0x004F1D70 };
enum { SIZE_LINES = 6, TEAM_LINES = 8, BOTH_LINES = 5, FIRST_TEAM = 3, SECOND_TEAM = 4 };
enum { MOST = 5 };                                 /* in a team */
enum { PICKS_MEMBER, PICKS_FACE, IS_READY };       /* how far a side is */

#define size_of(side)  GLOBAL(int32_t, 0x004F1AE4u + 4 * (side))
#define plays(side)    GLOBAL(uint32_t, 0x004F1AECu + 4 * (side))
#define players        GLOBAL(uint32_t, 0x00541374u)
#define member(side)   GLOBAL(int32_t, (side) ? 0x00541348u : 0x0054151Cu)     /* the one who is being picked, or who fights */
#define stage_of(side) GLOBAL(uint32_t, (side) ? 0x00541344u : 0x005413C0u)
#define team_winner    GLOBAL(uint32_t, 0x00541340u)                           /* 1 or 2, or 0 */

/* The running process has the lit line, a face for each, and then texts and frames. */
#define lit_line       SELF->local[0]
enum { FACES = 1, FACES_2 = FACES + MOST, WORDS_OF = 12 };     /* WORDS_OF: where in a process the local words begin */
static ref &face_of(uint32_t side, int32_t i) { return SELF->local[(side ? FACES_2 : FACES) + i]; }
static struct entrant &fighter(uint32_t side, int32_t i) { return entrants[(side ? MOST : 0) + i]; }
static ref in_sight(uint32_t side) {               /* the word with the face that this side has come to */
    return AR7 + (R0 = (uint32_t)member(side) + WORDS_OF + (side ? FACES_2 : FACES));
}
static void says_name(int32_t face) {
    const uint32_t fighter = gold_at(face);
    R2 = fighter ? golds_name(fighter) : GLOBAL(uint32_t, 0x004F1AF8u + 4 * (uint32_t)face);
    play_numbered();
}
PORT(004a75b0) { says_name((int32_t)c->argument[0]); }

/* ---- pictures ------------------------------------------------------------------------------------------------------------ */

static void face_new(void) {                       /* AR0, with portrait R0 */
    AR1 = portrait((int32_t)R0);
    object_from_mesh();
    if (LEAVE) return;
    show_flat(drawn_fe10, AR0, 0xA2);
    if (LEAVE) return;
    OBJECT(AR0)->angles.y = 3.1416_f;
    OBJECT(AR0)->position.z = 16.0_f;
}
PORT(004a7770) { face_new(); }
static void is_out(void) {                         /* AR0: what is put over the face of one who has lost */
    AR1 = REF(0x0050D094u);
    object_from_mesh();
    if (LEAVE) return;
    menu_size(1.2_f);
    show_flat(drawn_fe10, AR0, 0xA2);
    if (!LEAVE) OBJECT(AR0)->position.z = 16.0_f;
}
PORT(004a77f0) { is_out(); }
static void face_set(void) {                       /* the object AR0 shows portrait R0 */
    AR1 = portrait((int32_t)R0);
    AR6 = OBJECT(AR0)->parts;
    PART(AR6)->mesh = AR1;
}
PORT(004a7cf0) { face_set(); }
static void faces_make(void) {                     /* those of both teams */
    for (uint32_t side = 0; side < 2; side++) {
        a_place = fixed_of(size_of(side)) * 96.0_f - 96.0_f;
        for (int32_t i = 0; i < size_of(side); i++) {
            fixed x = fixed_of(i) * 192.0_f - a_place;
            R0 = 16;
            face_new();
            face_of(side, i) = AR0;
            OBJECT(AR0)->position = vector{x * 4.0_f, side ? 300.0_f : -540.0_f, 12.0_f};
            OBJECT(AR0)->angles.y = 0.0_f;
            R0 = (uint32_t)fighter(side, i).face;
            face_set();
            if (!fighter(side, i).state) continue;
            is_out();
            OBJECT(AR0)->position = vector{x, side ? 123.0_f : -119.0_f, 3.0_f};
        }
    }
}
PORT(004a8030) { faces_make(); }
static void faces_in_place(void) {
    for (uint32_t side = 0; side < 2; side++)
        for (int32_t i = 0; i < size_of(side); i++) {
            AR0 = face_of(side, i);
            OBJECT(AR0)->position.y = side ? 492.0_f : -468.0_f;
        }
}
PORT(004a8240) { faces_in_place(); }
static void faces_go(void) {
    for (uint32_t side = 0; side < 2; side++)
        for (int32_t i = 0; i < size_of(side); i++) {
            AR0 = face_of(side, i);
            object_free(AR0);
        }
}

/* ---- how many are in a team ------------------------------------------------------------------------------------------------ */

/* All five are there for each, and those who are not in it are far away. */
static void sizes_shown(void) {
    for (uint32_t side = 0; side < 2; side++) {
        a_place = fixed_of(size_of(side)) * 384.0_f - 384.0_f;
        for (int32_t i = 0; i < MOST; i++) {
            AR0 = face_of(side, i);
            OBJECT(AR0)->position.x = i < size_of(side) ? fixed_of(i) * 768.0_f - a_place : -4000.0_f;
            OBJECT(AR0)->position.y = side ? 576.0_f : -544.0_f;
        }
    }
    process_sleep(1, SIZES, 1);
}
static void on_this_screen(void) {
    game_phase = 2;
    scene_number = 14;
}
static void sizes_begin(void) {
    match_shown = 1;
    on_this_screen();
    scene_for_title();
    if (LEAVE) return;
    models_go(8);
    AR0 = REF(0x00509098u);
    model_read();
    if (LEAVE) return;
    menu_picture();
    settings_begin(SIZE_MENU, SIZE_LINES, 0x39);
    for (int32_t i = 0; i < 2 * MOST; i++) {
        R0 = 16;
        face_new();
        SELF->local[FACES + i] = AR0;
    }
    lit_line = 3;
    play_this(9);
    sizes_shown();
}
/* Whoever has not joined yet can press start. */
static void somebody_joins(void) {
    for (uint32_t side = 0; side < 2; side++) {
        if (!(menu_starts & (side ? 0x20 : 4)) || plays(side)) continue;
        plays(side) = 1;
        players = 2;
        play_this(815);
    }
}
static void sizes_change(void) {
    sizes_show();
    setting_lit(SIZE_MENU);
    settings_change(SIZE_MENU);
    if (menu_choose()) {
        AR0 = (&GLOBAL(const struct setting, SIZE_MENU))[lit_line].chosen;
        if (!(active_player == 1 && !plays(0)) && !(active_player == 2 && !plays(1))) {
            if (AR0) port_call(AR0);
            if (LEAVE) return;
            if (FLAGS & CARRY) {
                sizes_show();
                R1 = 32;
                process_call(screen_gets_dark, SIZES, 2);
                return;
            }
        }
    }
    somebody_joins();
    sizes_shown();
}
#define fast_begin GLOBAL(uint32_t, 0x00541774u)   /* (guess) */
PORT(004a78e0) {
    switch (step_now()) {
    case 0:
        sizes_begin();
        return;
    case 1:
        sizes_change();
        return;
    }
    fast_begin = 1;
    port_go_on(MAIN_MENU);
}
PORT(004a75d0) {                                   /* from the main menu */
    players = 1;
    plays(0) = active_player == 1;
    plays(1) = active_player != 1;
    port_go_on(SIZES);
}
PORT(004a7840) {                                   /* the sizes are chosen */
    play_this(810);
    settings_end(SIZE_MENU, SIZE_LINES);
    for (int32_t i = 0; i < 2 * MOST; i++) {
        AR0 = SELF->local[FACES + i];
        object_free(AR0);
    }
    menu_lines_free();
    port_go_on(players == 2 ? BOTH_PICK : ONE_PICKS);
}

/* ---- who is in it ------------------------------------------------------------------------------------------------------------- */

PORT(004a7e60) {                                   /* that is chosen, too */
    menu_sound_moved();
    menu_lines_free();
    settings_end(TEAM_MENU, TEAM_LINES);
    faces_go();
    port_go_on(BEGINS);
}
static void stage_says(int row, const uint32_t (*texts)[3]) {
    if (row != FIRST_TEAM && row != SECOND_TEAM) return;
    uint32_t side = row == SECOND_TEAM;
    if (stage_of(side) <= IS_READY) words_from(texts[side][stage_of(side)], 0, 0);
}
static void team_says(int row) {
    static const uint32_t texts[2][3] = {{0x004F23F4u, 0x004F23DCu, 0x004F23CCu}, {0x004F2434u, 0x004F241Cu, 0x004F240Cu}};
    stage_says(row, texts);
}
static void player_says(int row) {
    static const uint32_t texts[2][3] = {{0x004F247Cu, 0x004F2460u, 0x004F244Cu}, {0x004F24C4u, 0x004F24A8u, 0x004F2494u}};
    stage_says(row, texts);
}
static void team_shows(void) { settings_show(TEAM_MENU, TEAM_LINES, team_says); }
static void both_show(void) { settings_show(BOTH_MENU, BOTH_LINES, player_says); }
PORT(004a7f00) { team_shows(); }
PORT(004a8920) { both_show(); }
static void out_of_sight(uint32_t text) {          /* two texts that would be in the way */
    for (uint32_t i = 0; i < 2; i++) {
        AR0 = SELF->local[text + i];
        OBJECT(AR0)->position.y = 1000.0_f;
    }
}

/* A frame blinks around the face that a side has come to. */
static int frames_new(uint32_t at) {               /* one for each: 0 if the process gives up the CPU */
    for (uint32_t side = 0; side < 2; side++) {
        AR1 = side ? REF(0x0050A758u) : REF(0x0050A720u);
        object_from_model();
        if (LEAVE) return 0;
        show_flat(drawn_fe10, AR0, 0xA2);
        if (LEAVE) return 0;
        SELF->local[at + side] = AR0;
    }
    return 1;
}
static void frames_off(uint32_t at) {
    for (uint32_t i = 0; i < 2; i++) {
        AR5 = SELF->local[at + i];
        OBJECT(AR5)->position = vector{0.0_f, 0.0_f, 0.0_f};
    }
}
static void frame_blinks(uint32_t side) {          /* AR5 */
    ref word = in_sight(side);
    if (!(frames_passed & 8)) return;
    AR0 = *VIEW(ref, word);
    const struct vector *there = &OBJECT(AR0)->position;
    F0 = there->x;
    F1 = there->y;
    F2 = there->z;
    OBJECT(AR5)->position = vector{F0, F1, F2};
}
enum { FRAMES_OF_ONE = 19, FRAMES_OF_BOTH = 17, LINES_OF_BOTH = 19 };         /* where these are in the process */
static void frame_of_line(void) {
    frames_off(FRAMES_OF_ONE);
    if (lit_line != FIRST_TEAM && lit_line != SECOND_TEAM) return;
    uint32_t side = lit_line == SECOND_TEAM;
    AR5 = SELF->local[FRAMES_OF_ONE + side];
    frame_blinks(side);
}
PORT(004a8440) { frame_of_line(); }

/* Entrant R1 gets another face with these two keys. */
static void face_changes(uint32_t back, uint32_t on) {
    if (menu_keys & back) {
        menu_sound_chosen();
        if (!face_turns(entrants[R1].face, -1) && --entrants[R1].face < 0) entrants[R1].face = ALL_FACES - 1;
    }
    if (menu_keys & on) {
        menu_sound_chosen();
        if (!face_turns(entrants[R1].face, 1) && ++entrants[R1].face == ALL_FACES) entrants[R1].face = 0;
    }
}
static void one_picks_face(void) {                 /* for process_call */
    if (!step_now()) {
        on_this_screen();
    } else {
        frame_of_line();
        if (lit_line == FIRST_TEAM || lit_line == SECOND_TEAM) {
            uint32_t side = lit_line == SECOND_TEAM;
            AR4 = face_of(side, member(side));
            R1 = (uint32_t)member(side) + (side ? MOST : 0);
        }
        faces_in_place();
        face_changes(0x0404, 0x0808);              /* of either player */
        if (menu_choose()) {
            says_name(entrants[R1].face);
            process_return();
            return;
        }
        AR0 = AR4;
        R0 = (uint32_t)entrants[R1].face;
        face_set();
    }
    process_sleep(1, FACE_IS_PICKED, 1);
}
PORT(004a82c0) { one_picks_face(); }

static void entrants_begin(void) {
    for (int32_t i = 0; i < 2 * MOST; i++) {
        entrants[i].face = GLOBAL(int8_t, 0x004D0738u + (uint32_t)i);
        entrants[i].state = 0;
        entrants[i].is_human = 1;
        entrants[i].number = 0;
    }
    if (players != 1) return;
    uint32_t computers = plays(0) != 0;
    for (int32_t i = 0; i < MOST; i++) fighter(computers, i).is_human = 0;
}
static void everybody_picks(void) {
    stage_of(0) = stage_of(1) = PICKS_MEMBER;
    member(0) = member(1) = 0;
    team_winner = 0;
}
static int one_begins(void) {                      /* 0 if the process gives up the CPU */
    if (!frames_new(FRAMES_OF_ONE)) return 0;
    settings_begin(TEAM_MENU, TEAM_LINES, 0x39);
    entrants_begin();
    faces_make();
    everybody_picks();
    lit_line = FIRST_TEAM;
    menu_read_buttons();
    return 1;
}
PORT(004a8570) {
    uint32_t step = step_now();
    if (step == 1) {                               /* back from picking a face */
        stage_of(0) = stage_of(1) = PICKS_MEMBER;
        play_this(810);
        process_sleep(1, ONE_PICKS, 2);
        return;
    }
    if (!step && !one_begins()) return;
    faces_in_place();
    frame_of_line();
    team_shows();
    out_of_sight(17);
    if (lit_line == 5) {
        setting_lit(TEAM_MENU);
        AR0 = the_cursor;
        object_seen();
    } else {
        AR0 = the_cursor;
        object_unseen();
    }
    settings_change(TEAM_MENU);
    if (menu_choose()) {
        if (lit_line == FIRST_TEAM || lit_line == SECOND_TEAM) {
            stage_of(lit_line == SECOND_TEAM) = PICKS_FACE;
            play_this(810);
            team_shows();
            out_of_sight(12);
            process_call(one_picks_face, ONE_PICKS, 1);
            return;
        }
        AR0 = (&GLOBAL(const struct setting, TEAM_MENU))[lit_line].chosen;
        if (AR0) port_call(AR0);
        if (LEAVE || FLAGS & CARRY) return;
    }
    process_sleep(1, ONE_PICKS, 2);
}

/* With two players each has his own keys. */
static void side_moves(uint32_t side) {
    uint32_t back = side ? 0x0400 : 4, on = side ? 0x0800 : 8;
    if (stage_of(side) == PICKS_MEMBER) {
        if (menu_keys & back && member(side) > 0) {
            menu_sound_chosen();
            member(side)--;
        }
        if (menu_keys & on && member(side) < size_of(side) - 1) {
            menu_sound_chosen();
            member(side)++;
        }
    }
    if (stage_of(side) != PICKS_FACE) return;
    R1 = (uint32_t)member(side) + (side ? MOST : 0);
    face_changes(back, on);
    R0 = (uint32_t)entrants[R1].face;
    AR0 = face_of(side, member(side));
    face_set();
}
static void both_move(void) {
    side_moves(0);
    side_moves(1);
}
PORT(004a8a50) { both_move(); }
static void side_chooses(uint32_t side) {
    if (!(side ? player_2_chooses() : player_1_chooses())) return;
    if (stage_of(side) == PICKS_MEMBER) {
        stage_of(side) = PICKS_FACE;
        menu_sound_moved();
    } else if (stage_of(side) == PICKS_FACE) {
        stage_of(side) = PICKS_MEMBER;
        play_this(810);
        R1 = (uint32_t)member(side) + (side ? MOST : 0);
        says_name(entrants[R1].face);
    }
}
static int both_begin(void) {
    settings_begin(TEAM_MENU, TEAM_LINES, 0x19);
    entrants_begin();
    if (!frames_new(FRAMES_OF_BOTH)) return 0;
    faces_make();
    everybody_picks();
    SELF->local[LINES_OF_BOTH] = FIRST_TEAM;
    SELF->local[LINES_OF_BOTH + 1] = SECOND_TEAM;
    menu_read_buttons();
    return 1;
}
PORT(004a8c50) {
    if (!step_now() && !both_begin()) return;
    faces_in_place();
    frames_off(FRAMES_OF_BOTH);
    for (uint32_t side = 0; side < 2; side++) {
        if (stage_of(side) == IS_READY) continue;
        AR5 = SELF->local[FRAMES_OF_BOTH + side];
        uint32_t line = SELF->local[LINES_OF_BOTH + side];
        if (line == FIRST_TEAM || line == SECOND_TEAM) frame_blinks(line == SECOND_TEAM);
    }
    both_show();
    both_move();
    side_chooses(0);
    side_chooses(1);
    if (stage_of(0) == IS_READY && stage_of(1) == IS_READY) {
        faces_go();
        settings_end(BOTH_MENU, BOTH_LINES);
        port_go_on(BEGINS);
        return;
    }
    for (uint32_t side = 0; side < 2; side++) {
        if (!(menu_starts & (side ? 0x20 : 4)) || stage_of(side) == IS_READY) continue;
        stage_of(side) = IS_READY;
        play_this(815);
    }
    process_sleep(1, BOTH_PICK, 1);
}

/* ---- between the matches ---------------------------------------------------------------------------------------------------------- */

#define before_first GLOBAL(uint8_t, 0x005417B0u)  /* the picture is there already */
static void next_match(void) {
    models_go(8);
    models_go(6);
    match_between(&fighter(0, member(0)), &fighter(1, member(1)));
    process_call(shows_patience, STANDINGS, 3);
}
static void fight_begins(void) {
    random_word();
    R0 = (R0 & 3) + 3;
    tower_chosen = match_shown / 4 > 4 ? 4 : match_shown / 4;
    rung = R0;
    port_go_on(FIGHT_BEGINS);
}
/* The two who fight next blink. */
static void next_two(void) {
    enum { LONG = 285 };
    faces_in_place();
    ref first = in_sight(0), second = in_sight(1);
    R1 = R0;
    R0 = first - AR7;
    if (frames_passed & 8 && (int32_t)R5 < LONG) {
        AR0 = *VIEW(ref, first);
        OBJECT(AR0)->position.y = 2000.0_f;
        AR0 = *VIEW(ref, second);
        OBJECT(AR0)->position.y = 2000.0_f;
    }
    process_sleep(1, STANDINGS, 2);
}
static void game_is_over(void) {
    static const int16_t bars[] = {-80, 0, 85};
    play_this(74);
    play_this(79);
    if (LEAVE) return;
    menu_bar(0x00513900u, 0.0_f, -105.0_f, 1.0_f);
    for (int y : bars) menu_bar(0x0051391Cu, 0.0_f, fixed_of(y), 1.0_f);
    menu_centre(0x004D0748u, -100.0_f);            /* GAME OVER */
    menu_centre(team_winner == 1 ? 0x004D0770u : 0x004D0790u, -75.0_f);    /* TEAM 1 WINS, or LOSES */
    menu_centre(team_winner == 1 ? 0x004D07A0u : 0x004D0780u, 5.0_f);      /* TEAM 2 LOSES, or WINS */
    menu_centre(0x004D02E0u, 90.0_f);
    process_sleep(1, STANDINGS, 4);
}
static void standings_begin(void) {
    scene_clear();
    if (LEAVE) return;
    if (before_first) {
        before_first = 0;
    } else {
        scene_for_title();
        if (LEAVE) return;
        models_go(8);
        AR0 = REF(0x00509098u);
        model_read();
        if (LEAVE) return;
        menu_picture();
    }
    faces_make();
    faces_in_place();
    if (team_winner) game_is_over();
    else next_match();
}
static void standings(void) {
    switch (step_now()) {
    case 0:
        standings_begin();
        return;
    case 1:
        if (menu_any()) {
            next_match();
        } else if ((int32_t)++R5 < 60) {
            process_sleep(1, STANDINGS, 1);
        } else {
            R5 = 0;
            next_two();
        }
        return;
    case 2:
        if (menu_any()) play_this(815);
        else if ((int32_t)++R5 < 300) {
            next_two();
            return;
        }
        next_match();
        return;
    case 3:
        fight_begins();
        return;
    case 4:
        if (!menu_choose()) {
            process_sleep(1, STANDINGS, 4);
            return;
        }
        play_this(805);
        R1 = 32;
        process_call(screen_gets_dark, STANDINGS, 5);
        return;
    }
    fast_begin = 0;
    port_go_on(TOUR);
}
PORT(004a9370) { standings(); }
PORT(004a91e0) {
    menu_lines_free();
    on_this_screen();
    is_series = is_teams = 1;
    member(0) = member(1) = 0;
    before_first = 1;
    standings();
}

/* After a match: the loser is out, and the next one of his team comes. */
static int all_are_out(uint32_t side) {
    for (int32_t i = 0; i < size_of(side); i++) if (!fighter(side, i).state) return 0;
    return 1;
}
PORT(004a9220) {
    R0 = 0;
    scene_is_plain();
    arena_next();
    uint32_t loser = round_winner == 1;
    struct entrant &who = fighter(loser, member(loser));
    who.state = 1;
    who.number++;
    match_shown++;
    uint32_t winner = all_are_out(0) ? 2 : all_are_out(1) ? 1 : 0;
    if (winner) {
        team_winner = winner;
        member(0) = member(1) = 0;
    } else if (round_winner == 1 || round_winner == 2) {
        int32_t &next = member(loser);
        do if (++next == size_of(loser)) next = 0;
        while (fighter(loser, next).state);
    }
    standings();
}

/* ---- one match after the other, and nobody plays (guess: to try out all pairs) ---------------------------------------------------- */

#define first_of_all   GLOBAL(uint8_t, 0x005417BCu)
#define second_of_all  GLOBAL(uint8_t, 0x005417B8u)
#define won_by(who)    GLOBAL(uint32_t, 0x005417C0u + 4 * (who))
PORT(004a97d0) {
    if (!step_now()) {
        if (round_winner == 1) won_by(character_1)++;
        if (round_winner == 2) won_by(character_2)++;
    }
    scene_clear();
    if (LEAVE) return;
    scene_for_title();
    if (LEAVE) return;
    is_series = is_all_pairs = 1;
    if (++first_of_all == 15 && ++second_of_all == 15) second_of_all = 0;
    entrants[0].face = (int8_t)first_of_all;
    entrants[1].face = (int8_t)second_of_all;
    entrants[0].is_human = entrants[1].is_human = 0;
    match_between(&entrants[0], &entrants[1]);
    port_go_on(FIGHT_BEGINS);
}
/* Whoever wins with one of these two opens somebody hidden (selection.cpp). */
PORT(004a98a0) {
    if (round_winner == 1) R0 = character_1;
    if (round_winner == 2) R0 = character_2;
    if (R0 == REIKO) reiko_has_won = 1;
    if (R0 == SHINNOK) goro_is_open = 1;
}
