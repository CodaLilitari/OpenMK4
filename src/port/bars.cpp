/* What stands at the top of the screen during a fight: the bars for health and running, the names, the clock, who has won
 * how often, and a warning for somebody who has hardly any health left.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum {                                             /* kinds of objects */
    CLOCK = 34, PLATE_1, PLATE_2, WINS_1, WINS_2, FRAME, NAME_1 = 43, NAME_2, JOIN_1 = 562, JOIN_2, ROUND_MARK = 573,
};
enum { JOIN_BLINKS = 0x00477ED0u, BARS_MOVE = 0x00478660u, WARNING_BLINKS = 0x00478AD0u };      /* processes */

#define clock_left     GLOBAL(int32_t, 0x00538698u)
#define players_joined GLOBAL(uint32_t, 0x00528AC8u)       /* set when the words for one who may join are to go */

/* A flat object from the mesh AR1: 0, with zero set, if there was no room. */
int flat_from_mesh(void) {
    object_from_mesh();
    return !LEAVE && !(FLAGS & ZERO);
}
static void put(fixed x, fixed y, uint32_t kind) {
    struct object *it = OBJECT(AR0);
    it->position.x = x;
    it->position.y = y;
    it->kind = R0 = kind;
    show_flat(drawn_fe10, AR0, 0xA2);
}

/* ---- numbers ------------------------------------------------------------------------------------------------------ */

static void number_at(void (*number)(void), uint32_t font, uint32_t kind, fixed x, fixed y) {
    put_aside_for_text();
    R1 = font;
    R2 = kind;
    F3 = x;
    F4 = y;
    R6 = 2;
    number();
    if (!LEAVE) take_back_after_text();
}

void clock_show(void) {
    for (;;) {
        object_free_kind(CLOCK);
        object_find_kind(CLOCK);
        if (FLAGS & ZERO) break;
    }
    R0 = clock_left < 0 ? 0 : (uint32_t)clock_left;
    number_at(number_centred, 2, CLOCK, 0.0_f, -106.0_f);
}
PORT(00477910) { clock_show(); }

/* Beside each name there is how many matches he has won in a row, or for the computer that somebody may join. */
static void may_join(uint32_t kind, fixed x) {
    object_free_kind(kind);
    AR1 = REF(0x00512D68u);
    if (!flat_from_mesh()) return;
    put(x, -111.0_f, kind);
    players_joined = R0 = 0;
    process_replace(JOIN_BLINKS, 603);
}
static void streak_of_first(void) {
    R0 = first_human;
    if (!first_human) {
        may_join(JOIN_1, -135.0_f);
        return;
    }
    object_free_kind(PLATE_1);
    object_free_kind(WINS_1);
    AR1 = REF(0x00512CF8u);
    if (!flat_from_mesh()) return;
    put(-160.0_f, -111.0_f, PLATE_1);
    R0 = streak_1;
    number_at(number_from_left, 3, WINS_1, -136.0_f, -105.0_f);
}
PORT(00477a10) { streak_of_first(); }
static void streak_of_second(void) {
    R0 = second_human;
    if (!second_human) {
        may_join(JOIN_2, 135.0_f);
        return;
    }
    object_free_kind(PLATE_2);
    object_free_kind(WINS_2);
    AR1 = REF(0x00512CF8u);
    if (!flat_from_mesh()) return;
    put(135.0_f, -111.0_f, PLATE_2);
    R0 = streak_2;
    fixed x = 160.0_f;
    if (streak_2 > 99) {                           /* three digits need more room */
        object_find_kind(PLATE_2);
        F0 = OBJECT(AR0)->position.x - 9.0_f;
        OBJECT(AR0)->position.x = F0;
        R0 = streak_2;
        x = 151.0_f;
    }
    number_at(number_from_left, 3, WINS_2, x, -105.0_f);
}
PORT(00477bc0) { streak_of_second(); }
void streaks_show(void) {
    if (is_series) return;
    if (!is_endurance || first_human) {
        streak_of_first();
        if (LEAVE) return;
    }
    if (!is_endurance || second_human) streak_of_second();
}
PORT(004779c0) { streaks_show(); }

/* The winner of the match has one more, if a player is at his controls. */
enum { MOST_WINS = 999 };
void winner_has_one_more(void) {
    ref ar0 = AR0;
    find_winner();
    if (R0 == rounds_to_win) {
        int first = AR2 == fighter_1;
        R0 = first ? first_human : second_human;
        if (R0) {
            AR0 = first ? REF(0x00538360u) : REF(0x00538680u);
            uint32_t *streak = EDIT(uint32_t, AR0);
            R0 = *streak + 1;
            if (R0 < MOST_WINS) {
                *streak = R0;
                streaks_show();
                if (LEAVE) return;
            }
        }
    }
    AR0 = ar0;
}
PORT(00477e10) { winner_has_one_more(); }

/* The words for one who may join come and go, until the match is over (the process 144) or he has joined. */
PORT(00477ed0) {
    uint32_t step = step_now();
    if (step) {
        R0 = players_joined;
        if (players_joined) {
            R0 = SELF->id = 0;
            streaks_show();
            if (!LEAVE) process_end();
            return;
        }
        for (unsigned second = 0; second < 2; second++) {
            AR0 = second ? AR5 : AR4;
            set_flag(ZERO, !AR0);
            if (!AR0) continue;
            if (step == 1) object_hide(AR0);
            else show_flat(drawn_fe10, AR0, 0xA2);
        }
        if (step == 1) {
            process_sleep(10, JOIN_BLINKS, 2);
            return;
        }
        if (AR5) {
            process_look_for(144);
            if (FLAGS & CARRY) {
                AR0 = AR4;
                object_free(AR0);
                AR0 = AR5;
                object_free(AR0);
                process_end();
                return;
            }
        }
    }
    object_find_kind(JOIN_1);
    AR4 = AR0;
    object_find_kind(JOIN_2);
    AR5 = AR0;
    process_sleep(10, JOIN_BLINKS, 1);
}

/* ---- names and rounds ----------------------------------------------------------------------------------------------- */

#define NAME_MESHES REF(0x00540AA0u)               /* one for each character, or -1 */
#define screen_scale GLOBAL(fixed, 0x004D314Cu)
struct flat_mesh { uint32_t unknown[3]; fixed width; };

/* The names of the two under their bars. Quan Chi's stands two lines lower. */
static int name_mesh(uint32_t character) {
    AR0 = NAME_MESHES;
    IR0 = character;
    AR1 = *VIEW(uint32_t, is_ours(character) ? by_character(0x00540AA0u, character) : in_table(0x00540AA0u, character));
    if (AR1 == 0xFFFFFFFFu) return 0;
    return 1;
}
static void name_put(fixed x, uint32_t kind) {
    struct object *it = OBJECT(AR0);
    it->position.x = F0 = x;
    it->position.y = F0 = -94.0_f;
    it->kind = R0 = kind;
    if (IR0 == QUAN_CHI) it->position.y = F0 = -92.0_f;
    show_flat(drawn_fe14, AR0, 0xA2);
}
static void names_write(void) {
    uint32_t r1 = R1, ar1 = AR1, ir0 = IR0;
    AR0 = NAME_MESHES;
    IR0 = character_1;
    int go_on = character_1 <= NOOB_SAIBOT || from_gold(character_1) || is_ours(character_1);
    if (go_on && name_mesh(character_1)) {
        object_from_mesh();
        if (LEAVE) return;
        go_on = !(FLAGS & ZERO);
        if (go_on) name_put(-188.0_f, NAME_1);
    }
    if (go_on && name_mesh(character_2)) {
        F1 = screen_scale * VIEW(struct flat_mesh, AR1)->width;
        object_from_mesh();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) name_put(188.0_f - F1, NAME_2);
    }
    IR0 = ir0;
    AR1 = ar1;
    R1 = r1;
}
PORT(00478130) { names_write(); }
PORT(00478110) {
    object_free_kind(NAME_1);
    object_free_kind(NAME_2);
    names_write();
}

/* A mark for each round that somebody has won. */
static int marks(uint32_t won, fixed x, fixed by) {
    R3 = won;
    if (!won || won > rounds_to_win) return 1;
    F2 = x;
    for (;;) {
        AR1 = REF(0x00512D14u);
        if (!flat_from_mesh()) return 0;
        put(F2, -80.0_f, ROUND_MARK);
        F2 = F2 + by;
        if (!--R3) return 1;
    }
}
void rounds_show(void) {
    uint32_t r2 = R2, r3 = R3;
    for (;;) {
        object_free_kind(ROUND_MARK);
        object_find_kind(ROUND_MARK);
        if (FLAGS & ZERO) break;
    }
    if (marks(rounds_1, -185.0_f, 18.0_f)) marks(rounds_2, 185.0_f, -18.0_f);
    if (LEAVE) return;
    R3 = r3;
    R2 = r2;
}
PORT(00478340) { rounds_show(); }

/* ---- the bars -------------------------------------------------------------------------------------------------------- */

/* A bar is a mesh whose two corners on one side move. A corner is a word, with x in its lower half. */
struct bar {
    ref shown, meant;                              /* how full it looks, and how full it is to be */
    ref upper, lower;                              /* the corners */
    uint32_t upper_empty, lower_empty;             /* where they are when it is empty */
    fixed length;
    uint32_t least;                                /* the lower corner goes this far at most: the end is slanted */
    fixed step;                                    /* how much it changes every frame */
    uint32_t leftwards;
};
enum { ALL_BARS = 4 };
#define THE_BARS REF(0x00540AE8u)                  /* the four: health of the two, running of the two */

/* What the bar AR1 is to show stays between 0 and 1. For the 1 the game writes a whole number, which is next to nothing; but
 * nobody has more. */
static void bar_limits(void) {
    ref meant = VIEW(struct bar, AR1)->meant;
    F0 = *VIEW(fixed, meant);
    if (!(F0 > 0.0_f)) *EDIT(fixed, meant) = F0 = 0.0_f;
    if (F0 > 1.0_f) *EDIT(uint32_t, meant) = R0 = 1;
}
PORT(00478cf0) { bar_limits(); }

/* Somebody is in danger: the warning AR6 begins. */
#define in_danger_1 GLOBAL(uint32_t, 0x00538250u)  /* it has been given for each of the two */
#define in_danger_2 GLOBAL(uint32_t, 0x00533D30u)
struct warning { fixed x, y; uint32_t kind; };
static void warning_begins(void) {
    ref ar0 = AR0;
    process_start(WARNING_BLINKS, 611);
    AR0 = ar0;
}
PORT(00478a80) { warning_begins(); }
static void warn(void) {
    uint32_t flags = FLAGS, r0 = R0, r3 = R3, r4 = R4, ar0 = AR0, ar6 = AR6;
    for (unsigned second = 0; second < 2; second++) {
        F0 = second ? health_2 : health_1;
        if (F0 == 0.0_f || !(0.05_f > F0)) continue;
        uint32_t &in_danger = second ? in_danger_2 : in_danger_1;
        R0 = in_danger;
        if (R0) continue;
        AR6 = second ? REF(0x004EAEB0u) : REF(0x004EAEA0u);
        warning_begins();
        in_danger = R0 = 1;
    }
    AR6 = ar6;
    AR0 = ar0;
    R4 = r4;
    R3 = r3;
    R0 = r0;
    FLAGS = flags;
}
PORT(004788d0) { warn(); }
PORT(00478ad0) {
    uint32_t step = step_now();
    int again;
    if (step == 0) {
        play_from_list(SOUNDS_2, 89);
        if (LEAVE) return;
        AR1 = REF(0x00512C88u);
        again = flat_from_mesh();
        if (LEAVE) return;
        if (again) {
            const struct warning *here = VIEW(struct warning, AR6);
            OBJECT(AR0)->position.x = here->x;
            OBJECT(AR0)->position.y = here->y + 6.0_f;
            show_flat(drawn_fe10, AR0, 0xA2);
            OBJECT(AR0)->kind = R0 = here->kind;
            AR4 = REF(0x00512C88u);
            AR5 = REF(0x00512CA4u);
            AR2 = 12;
            AR3 = OBJECT(AR0)->parts;
        }
    } else {
        registers_back();
        if (step == 1) {
            PART(AR3)->mesh = AR4;
            registers_aside();
            process_sleep(2, WARNING_BLINKS, 2);
            return;
        }
        again = --AR2 != 0;
    }
    if (again) {
        PART(AR3)->mesh = AR5;
        registers_aside();
        process_sleep(2, WARNING_BLINKS, 1);
        return;
    }
    R0 = VIEW(struct warning, AR6)->kind;
    find_kind();
    object_free(AR0);
    process_end();
}

/* Every frame each bar goes one step towards what it is to show, as long as the frames of the bars are there. */
PORT(00478660) {
    if (step_now()) {
        object_find_kind(FRAME);
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
    }
    for (int i = ALL_BARS - 1; i >= 0; i--) {
        AR0 = THE_BARS;
        IR0 = (uint32_t)i;
        AR1 = VIEW(ref, THE_BARS)[IR0];
        bar_limits();
        const struct bar *bar = VIEW(struct bar, AR1);
        AR0 = bar->shown;
        fixed shown = F0 = *VIEW(fixed, AR0);
        AR0 = bar->meant;
        fixed meant = *VIEW(fixed, AR0);
        if (shown != meant) {
            F1 = bar->step;
            if (meant > shown) {
                F0 = shown + F1;
                if (F0 > meant) {
                    F0 = meant;
                }
            } else {
                F0 = shown - F1;
                warn();
                if (LEAVE) return;
                AR0 = bar->meant;
                if (meant > F0) {
                    F0 = meant;
                }
            }
            AR0 = bar->shown;
            *EDIT(fixed, AR0) = F0;
            int32_t long_now = fixed_whole(bar->length * F0);
            R1 = (uint32_t)long_now;
            R2 = 0;
            R0 = bar->leftwards ? bar->upper_empty - R1 : bar->upper_empty + R1;
            AR0 = bar->upper;
            *EDIT(uint32_t, AR0) = R0;
            if (R1 >= bar->least) R1 = bar->least;
            R0 = bar->leftwards ? bar->lower_empty - R1 : bar->lower_empty + R1;
            AR0 = bar->lower;
            *EDIT(uint32_t, AR0) = R0;
        }
    }
    process_sleep(1, BARS_MOVE, 1);
}

/* The four bars' own objects. */
struct bar_model { ref model; uint32_t kind; };
static void bars_make(void) {
    AR2 = REF(0x004EAF60u);
    R3 = ALL_BARS;
    for (;;) {
        const struct bar_model *it = VIEW(struct bar_model, AR2);
        AR1 = it->model;
        AR2++;
        object_from_model();
        if (LEAVE || FLAGS & ZERO) return;
        AR1 = it->kind;
        AR2++;
        OBJECT(AR0)->kind = AR1;
        show_flat(drawn_fe10, AR0, 0xA2);
        if (LEAVE || !--R3) return;
    }
}
PORT(00478d90) { bars_make(); }
struct corner { ref where; uint32_t is; };
static void bars_begin(void) {
    AR2 = REF(0x004EAF80u);
    for (int i = 0; i < 16; i++) {
        const struct corner *corner = VIEW(struct corner, AR2);
        AR1 = corner->is;
        AR0 = corner->where;
        AR2 += 2;
        *EDIT(uint32_t, AR0) = AR1;
    }
    bars_make();
    if (LEAVE) return;
    GLOBAL(fixed, 0x00533CD8u) = GLOBAL(fixed, 0x005382A4u) = 0.0_f;        /* what each of the four shows */
    GLOBAL(fixed, 0x00533DCCu) = GLOBAL(fixed, 0x00535E70u) = 0.0_f;
    F0 = 1.0_f;
    if (!is_endurance) health_1 = health_2 = 1.0_f;
    run_meter_1 = run_meter_2 = F0;
    in_danger_1 = in_danger_2 = R0 = 0;
    process_start_once(BARS_MOVE, 545);
}
PORT(00478590) { bars_begin(); }

/* Everything for a new round. AR0 is a list of the frames: a model, whether it is mirrored, its kind and its place. */
static void frames_make(void) {
    for (;;) {
        R5 = *VIEW(uint32_t, AR0);
        AR0++;
        if (!R5) break;
        R4 = *VIEW(uint32_t, AR0);
        AR0++;
        ref list = AR0;
        AR1 = R5;
        object_from_model_numbered();
        if (LEAVE) return;
        AR0 = list;
        if (FLAGS & ZERO) goto done;
        AR0 = AR6;
        show_flat(drawn_fe10, AR0, 0xA2);
        AR0 = list;
        if (R4) {
            R0 = OBJECT(AR6)->flags |= MIRRORED;
        }
        const uint32_t *it = VIEW(uint32_t, AR0);
        struct object *frame = OBJECT(AR6);
        frame->kind = it[0];
        frame->position = *VIEW(struct vector, AR0 + 1);
        frame->position.y += 4.0_f;
        R0 = it[3];
        AR0 += 4;
    }
    clock_show();
    if (LEAVE) return;
    streaks_show();
    if (LEAVE) return;
    bars_begin();
    if (LEAVE) return;
    names_write();
    if (LEAVE) return;
    rounds_show();
    if (LEAVE) return;
done:
    AR0 = stack_pop();                             /* the original has the two the wrong way round */
    AR6 = stack_pop();
}
PORT(00477700) { frames_make(); }
enum { FRAMES_OF_A_ROUND = 99 };
PORT(004776a0) {
    stack_push(AR0);
    stack_push(AR6);
    clock_left = (int32_t)(R0 = FRAMES_OF_A_ROUND);
    AR0 = REF(0x004EAE68u);
    frames_make();
}
