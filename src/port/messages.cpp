/* What is announced during a fight: which round it is, that somebody may be finished, and how many blows hit in a row.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum { ROUND_IS_SAID = 0x0045C280u, FINISH_IS_SAID = 0x004573D0u, ROW_IS_SHOWN = 0x00432EF0u, WORDS_SLIDE = 0x004333A0u };
enum { FIGHT = 47, ROUND = 48, FINISH = 588 };     /* kinds of objects */

/* A flat picture from the mesh AR1, as far in front of everything as these are: 0, with zero set, if there was no room. */
static int banner(uint32_t kind, fixed x, fixed y, fixed nearer) {
    object_from_mesh();
    if (LEAVE || FLAGS & ZERO) return 0;
    struct object *it = OBJECT(AR0);
    it->kind = kind;
    it->position.x = x;
    it->position.y = F0 = y;
    show_flat(drawn_fe10, AR0, 0xA2);
    it->position.z = 10.0_f;
    it->velocity.z = F0 = nearer;
    return 1;
}
static void both_gone(uint32_t kind) { object_free_kind(kind); object_free_kind(kind); }

/* ---- "Round 1", "Fight!" -------------------------------------------------------------------------------------- */

#define ROUND_NUMBERS REF(0x00540430u)             /* a voice for each of the first three */
PORT(0045c280) {
    switch (step_now()) {
    case 0:
        put_aside_too();
        AR1 = REF(0x004D3550u);                    /* Round */
        R0 = ROUND;
        R1 = 4;
        F3 = -10.0_f;
        F4 = -46.0_f;
        text_make_centred();
        if (LEAVE) return;
        take_back_too();
        if (FLAGS & ZERO) break;
        R0 = (uint32_t)round_number;
        put_aside_for_text();
        R1 = 4;
        R2 = ROUND;
        F3 = 35.0_f;
        F4 = -46.0_f;
        R6 = 1;
        number_from_left();
        if (LEAVE) return;
        take_back_after_text();
        if (!R0) break;
        AR0 = ROUND_NUMBERS;
        IR0 = (uint32_t)round_number - 1;
        if ((int32_t)IR0 <= 2) {
            R0 = VIEW(uint32_t, AR0)[(int32_t)IR0];
            play_at();
            if (LEAVE) return;
        }
        process_sleep(60, ROUND_IS_SAID, 1);
        return;
    case 1:
        AR1 = REF(0x0050B830u);
        if (!banner(FIGHT, 0.0_f, -60.0_f, -0.225_f)) {
            if (LEAVE) {
                return;
            }
            break;
        }
        AR6 = AR0;
        process_sleep(20, ROUND_IS_SAID, 2);
        return;
    case 2:
        both_gone(ROUND);
        process_sleep(20, ROUND_IS_SAID, 3);
        return;
    case 3:
        play_sound(GLOBAL(int16_t, 0x004E07CCu));
        OBJECT(AR6)->velocity.z = F0 = 0.0_f;
        process_sleep(20, ROUND_IS_SAID, 4);
        return;
    case 4:
        OBJECT(AR6)->velocity.z = F0 = 0.225_f;
        process_sleep(40, ROUND_IS_SAID, 5);
        return;
    default:
        object_free_kind(FIGHT);
    }
    process_end();
}

/* ---- "Finish him!" ----------------------------------------------------------------------------------------------- */

static void finish_said(void) {               /* there is no room, or it has been there long enough */
    both_gone(FINISH);
    process_sleep(60, FINISH_IS_SAID, 6);
}
PORT(004573d0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        AR4 = 30;                                  /* how often it tries again */
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            break;
        }
        finish_said();
        return;
    case 2:
        R0 = AR5;
        is_woman();
        R0 = FLAGS & CARRY ? REF(0x004E07D4u) : REF(0x004E07D0u);
        play_at();
        if (!LEAVE) process_sleep(10, FINISH_IS_SAID, 3);
        return;
    case 3:
        OBJECT(AR4)->velocity.z = OBJECT(AR6)->velocity.z = F0 = 0.0_f;
        process_sleep(90, FINISH_IS_SAID, 4);
        return;
    case 4:
        OBJECT(AR4)->velocity.z = OBJECT(AR6)->velocity.z = F0 = 0.45_f;
        process_sleep(20, FINISH_IS_SAID, 5);
        return;
    case 5:
        finish_said();
        return;
    default:
        process_end();
        return;
    }
    AR1 = REF(0x0050B7C0u);
    if (!banner(FINISH, -60.0_f, -60.0_f, -0.45_f)) {
        if (!LEAVE) process_sleep(2, FINISH_IS_SAID, 1);
        return;
    }
    AR6 = AR0;
    find_winner();
    R0 = fighter_1;
    R0 = AR2 == R0 ? character_2 : character_1;
    AR5 = R0;
    is_woman();
    AR1 = FLAGS & CARRY ? REF(0x0050B7F8u) : REF(0x0050B7DCu);         /* HER or HIM */
    if (!banner(FINISH, 85.0_f, -60.0_f, -0.45_f)) {
        if (LEAVE) return;
        finish_said();
        return;
    }
    AR4 = AR0;
    process_sleep(10, FINISH_IS_SAID, 2);
}

/* ---- blows in a row -------------------------------------------------------------------------------------------------- */

/* Two lines of text come in from the side, stay a while and go out again. */
struct row {
    uint32_t number, hits, share, damage;          /* the kinds of the four texts */
    fixed in;                                      /* how fast they come, */
    uint32_t frames, later;                        /* for how long, and how much later the second line comes */
    fixed slower;                                  /* how much slower they get then, every frame */
    fixed out;
    uint32_t to_the_left;
};
#define THE_ROWS REF(0x00540258u)                  /* pointers to the one on the left and the one on the right */
enum { ROW_LEFT = 552, ROW_RIGHT, SLIDES = 558 };  /* processes */
#define rounded_up GLOBAL(fixed, 0x004E2458u)

static void damage_counts(void) {                  /* carry: the share F6 is more than nothing and at most everything */
    set_flag(CARRY, !(F6 > 1.0_f) && F6 > 0.0_f);
}
PORT(00432ec0) { damage_counts(); }

static int number_line(void (*make)(void), uint32_t kind, fixed x, fixed y) {
    put_aside_for_text();
    R1 = 4;
    R2 = kind;
    F3 = x;
    F4 = y;
    R6 = 1;
    make();
    if (LEAVE) return 0;
    take_back_after_text();
    if (FLAGS & ZERO) return 0;
    OBJECT(AR0)->position.z = F5 = 1.5_f;
    return 1;
}
static int word_line(void (*make)(void), ref text, uint32_t kind, fixed x, fixed y) {
    put_aside_too();
    AR1 = text;
    R0 = kind;
    R1 = 4;
    F3 = x;
    F4 = y;
    make();
    take_back_too();
    if (FLAGS & ZERO) return 0;
    OBJECT(AR0)->position.z = F5;
    return 1;
}
/* R0 blows in a row have taken the share F6 of the health. When there is no room for a text, more comes off the stack than
 * was put there, so what is kept has to be there. */
static void row_begins(int right) {
    stack_push(R6);
    stack_push(AR0);
    stack_push(AR2);
    stack_push(AR5);
    damage_counts();
    if (FLAGS & CARRY) {
        process_look_for(right ? ROW_RIGHT : ROW_LEFT);
        if (!(FLAGS & CARRY)) {
            void (*number)(void) = right ? number_from_left : number_up_to;
            void (*word)(void) = right ? text_make : text_make_up_to;
            fixed x = right ? 305.0_f : -355.0_f;
            fixed first = right ? -96.0_f : -100.0_f, second = right ? -76.0_f : -80.0_f;
            if (right) F5 = 1.5_f;
            AR0 = REF(0x004E2458u);
            F6 = rounded_up + F6;
            if (number_line(number, right ? 578 : 574, x, first) &&
                word_line(word, REF(0x004D35A8u), right ? 579 : 575, right ? R0 > 9 ? 333.0_f : 323.0_f : -305.0_f, first)) {
                F6 = F6 * 100.0_f;
                R0 = (uint32_t)fixed_whole(F6);
                if (number_line(number, right ? 580 : 576, right ? 305.0_f : -428.0_f, second) &&
                    word_line(word, REF(0x004D35B0u), right ? 581 : 577, right ? R0 > 9 ? 330.0_f : 320.0_f : -305.0_f, second)) {
                    AR5 = (uint32_t)right;
                    process_start(ROW_IS_SHOWN, right ? ROW_RIGHT : ROW_LEFT);
                }
            }
            if (LEAVE) return;
        }
    }
    AR5 = stack_pop();
    AR2 = stack_pop();
    AR0 = stack_pop();
    R6 = stack_pop();
}
PORT(00432700) { row_begins(0); }
PORT(00432a60) { row_begins(1); }

/* The four texts of the row AR5: AR1 to AR4, and carry is set. */
static void row_texts(void) {
    const uint32_t *kinds = VIEW(uint32_t, AR5);
    for (unsigned i = 0; i < 4; i++) {
        R0 = kinds[i];
        find_kind();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            set_flag(CARRY, 0);
            return;
        }
        switch (i) {
        case 0: AR1 = AR0; break;
        case 1: AR2 = AR0; break;
        case 2: AR3 = AR0; break;
        default: AR4 = AR0;
        }
    }
    set_flag(CARRY, 1);
}
PORT(004334c0) { row_texts(); }
static void line_goes(ref number, ref word) { OBJECT(number)->velocity.x = F0; OBJECT(word)->velocity.x = F0; }
static void row_waits(uint32_t frames, uint32_t step) {
    registers_aside();
    process_sleep(frames, ROW_IS_SHOWN, step);
}
static void line_stops(ref number, ref word) {     /* and another process sees to that */
    ref ar2 = AR2;
    process_start(WORDS_SLIDE, SLIDES);
    AR2 = ar2;
    struct process *it = EDIT(struct process, AR0);
    it->local[0] = number;
    it->local[1] = word;
}
PORT(00432ef0) {
    uint32_t step = step_now();
    if (step) registers_back();
    const struct row *row;
    switch (step) {
    case 0:
        AR0 = AR5 + THE_ROWS;
        AR5 = *VIEW(uint32_t, AR0);
        AR6 = AR5;
        row_texts();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        row = VIEW(struct row, AR5);
        F0 = row->in;
        line_goes(AR1, AR2);
        row_waits(row->frames, 1);
        return;
    case 1:
        line_goes(AR3, AR4);
        row_waits(VIEW(struct row, AR5)->later, 2);
        return;
    case 2:
        line_stops(AR1, AR2);
        row_waits(VIEW(struct row, AR5)->frames, 3);
        return;
    case 3:
        line_stops(AR3, AR4);
        row_waits(1, 4);
        return;
    case 4:
        process_look_for(SLIDES);
        if (FLAGS & CARRY) {
            row_waits(1, 4);
        } else {
            row_waits(45, 5);
        }
        return;
    case 5:
        F0 = VIEW(struct row, AR5)->out;
        line_goes(AR1, AR2);
        row_waits(15, 6);
        return;
    case 6:
        line_goes(AR3, AR4);
        row_waits(40, 7);
        return;
    default:;
    }
    AR0 = AR1;
    object_free(AR0);
    AR0 = AR2;
    object_free(AR0);
    AR0 = AR3;
    object_free(AR0);
    AR0 = AR4;
    object_free(AR0);
    process_end();
}
/* A line gets slower until it stands still. */
PORT(004333a0) {
    struct process *self = SELF;
    if (!step_now()) {
        AR6 = AR5;
        F1 = VIEW(struct row, AR6)->slower;
        AR4 = self->local[0];
        AR5 = self->local[1];
    } else {
        F1 = self->number[0];
        F0 = OBJECT(AR4)->velocity.x - F1;
        line_goes(AR4, AR5);
        R2 = VIEW(struct row, AR6)->to_the_left;
        if (R2 ? 0.0_f > F0 : F0 > 0.0_f) {
        } else {
            F0 = 0.0_f;
            line_goes(AR4, AR5);
            process_end();
            return;
        }
    }
    self->number[0] = F1;
    process_sleep(1, WORDS_SLIDE, 1);
}

/* ---- "Scorpion wins" ---------------------------------------------------------------------------------------------------- */

enum { WINNER_IS_SAID = 0x0042B2E0u, WINNER = 587, FATALITY = 651 };
#define winners_health  GLOBAL(fixed, 0x0053FD5Cu)
#define WHO_WINS REF(0x004E0F08u)                  /* for each character the text and a voice, or -1 */
static void one_more_point(void) {
    if ((active_player == 1 && round_winner == 1) || (active_player == 2 && round_winner == 2)) perfect_kills++;
}
static int in_middle(fixed y) {                    /* the text AR1 */
    R0 = WINNER;
    R1 = 4;
    F3 = 0.0_f;
    F4 = y;
    text_make_centred();
    return !LEAVE;
}
void winner_is_said(void) {
    switch (step_now()) {
    case 0:
        find_winner();
        F0 = winners_health = AR2 == fighter_1 ? health_1 : health_2;
        R1 = 2 * (AR2 == fighter_1 ? character_1 : character_2);
        AR5 = R1 + WHO_WINS;
        if (from_gold(R1 / 2) || is_ours(R1 / 2)) AR5 = by_character(0x004E0F08u, R1 / 2) + R1 / 2;
        AR1 = *VIEW(ref, AR5++);
        if (AR1 != 0xFFFFFFFFu) {
            if (!in_middle(-91.0_f)) return;
            if (!(FLAGS & ZERO)) OBJECT(AR0)->position.z = F0 = 1.25_f;
        }
        process_sleep(21, WINNER_IS_SAID, 1);
        return;
    case 1:
        R0 = *VIEW(uint32_t, AR5);
        if ((int32_t)R0 >= 0) {
            play_at();
            if (LEAVE) return;
        }
        process_sleep(180, WINNER_IS_SAID, 2);
        return;
    case 2:
        find_winner();
        if (R0 == rounds_to_win && (R0 = finishing_move)) {
            AR1 = REF(0x0050B814u);
            if (flat_from_mesh()) {
                struct object *it = OBJECT(AR0);
                it->position.x = 0.0_f;
                it->position.y = -60.0_f;
                it->kind = R0 = FATALITY;
                show_flat(drawn_fe10, AR0, 0xA2);
                play_sound(GLOBAL(int16_t, 0x004E088Cu));
                it->position.z = F0 = 1.25_f;
                if (winners_health == 1.0_f) one_more_point();
            }
            if (LEAVE) return;
        } else {
            F0 = winners_health;
            if (1.0_f > F0) break;
            one_more_point();
            play_sound(GLOBAL(int16_t, 0x004E082Cu));
            put_aside_too();
            AR1 = REF(0x004D3480u);                /* Flawless Victory */
            if (!in_middle(-61.0_f)) return;
            take_back_too();
            if (!(FLAGS & ZERO)) OBJECT(AR0)->position.z = F0 = 1.25_f;
        }
        process_sleep(120, WINNER_IS_SAID, 3);
        return;
    default:;
    }
    both_gone(WINNER);
    object_free_kind(FATALITY);
    process_return();
}
PORT(0042b2e0) { winner_is_said(); }
