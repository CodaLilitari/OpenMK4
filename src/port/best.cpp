/* The list of those who have won most matches in a row, and how one of them enters his initials: a wheel of 40 letters
 * turns, and each that he takes stands below it.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { ENTERS = 0x00457DD0u, TIME_FOR_IT = 0x00457F80u, LETTER_IS_SAID = 0x00458760u, WHEEL_TURNS = 0x00458910u };    /* processes */
enum { PICTURE = 31, WHEEL = 624, INITIAL = 625 };         /* kinds of objects: the last and the two after it */

struct entry { uint32_t letters[3], matches; };
enum { ENTRIES = 15 };
#define FIRST_LIST   REF(0x004D31A0u)              /* what it is at the start: three letters to a word, then the matches */
#define LETTERS      REF(0x004E6720u)              /* what each place on the wheel stands for */
#define LETTER_MODELS REF(0x00540388u)
#define VOICES       REF(0x004E67C0u)
enum { PLACES = 40, NOTHING = 39, TAKES_BACK = 39 };

#define in_front   GLOBAL(uint32_t, 0x005381F8u)   /* the place that is in front */
#define the_wheel  GLOBAL(ref, 0x00535E34u)
#define taken      GLOBAL(int32_t, 0x00536024u)    /* how many he has */
#define it_is_over GLOBAL(uint32_t, 0x0053FCECu)
#define who_enters GLOBAL(uint32_t, 0x00535E18u)   /* 0 or 1 */

/* ---- the list ------------------------------------------------------------------------------------------------------- */

/* Where the arcade program packs four small numbers into a word, Gold gives each a word of its own. */
void number_get(void) { R0 = *VIEW(uint32_t, AR2) & 0xFF; }
PORT(004774c0) { number_get(); }
static void number_put(void) { *EDIT(uint32_t, AR2) = R2; }
PORT(004774a0) { number_put(); }

/* Would R0 matches be enough for it? Carry. */
void is_among_best(void) {
    R1 = R0;
    AR2 = THE_BEST + 4 * ENTRIES - 1;
    number_get();
    set_flag(CARRY, R1 >= R0);
}
PORT(00458c60) { is_among_best(); }

void best_begin(void) {
    uint32_t r1 = R1, r2 = R2, r3 = R3, r4 = R4;
    ref ar0 = AR0, ar2 = AR2;
    AR0 = FIRST_LIST;
    AR2 = THE_BEST;
    R4 = 0xFF;
    for (R1 = ENTRIES;;) {
        R0 = *VIEW(uint32_t, AR0);
        AR0++;
        for (R3 = 3;;) {
            R2 = R4 & R0;
            number_put();
            R0 = (uint32_t)((int32_t)R0 >> 8);
            AR2++;
            if (!--R3) break;
        }
        R2 = *VIEW(uint32_t, AR0);
        AR0++;
        number_put();
        AR2++;
        if (!--R1) break;
    }
    AR2 = ar2;
    AR0 = ar0;
    R4 = r4;
    R3 = r3;
    R2 = r2;
    R1 = r1;
}
PORT(004592e0) { best_begin(); }
/* Everything that the arcade machine would remember without power: the best, and what the game counts for itself. */
#define THESE_ARE_0 REF(0x00540A38u)               /* pointers, up to a 0 */
#define THESE_ARE_1 REF(0x00540A80u)
static void remembered_begin(void) {
    uint32_t r2 = R2;
    ref ar0 = AR0, ar2 = AR2;
    R2 = 100;
    AR2 = REF(0x005384ACu);
    number_put();
    R2 = 35;
    AR2 = REF(0x005384B0u);
    number_put();
    R2 = 0;
    for (AR0 = THESE_ARE_0; (AR2 = *VIEW(ref, AR0++));) number_put();
    R2 = 1;
    for (AR0 = THESE_ARE_1; (AR2 = *VIEW(ref, AR0++));) number_put();
    R2 = 4;
    AR2 = REF(0x005385D4u);
    number_put();
    AR2 = ar2;
    AR0 = ar0;
    R2 = r2;
}
PORT(004774e0) { remembered_begin(); }
PORT(004335c0) {
    best_begin();
    remembered_begin();
}

/* If it holds something that is no letter, it is begun again. */
void best_checked(void) {
    uint32_t r2 = R2;
    ref ar2 = AR2;
    AR2 = THE_BEST;
    for (R1 = ENTRIES; R1; R1--) {
        for (R2 = 3; R2; R2--) {
            number_get();
            if (R0 == 123 || R0 == 124) goto done;
            if (R0 <= 31 || (R0 > 95 && R0 != 125)) {
                best_begin();
                goto done;
            }
            AR2++;
        }
        AR2++;
    }
done:
    AR2 = ar2;
    R2 = r2;
}
PORT(00458f30) { best_checked(); }

/* Some words of three letters are not for this list. They become others. */
#define NOT_THESE REF(0x004E6860u)
#define BUT_THESE REF(0x004E6948u)
static void initials_harmless(void) {
    AR0 = NOT_THESE;
    AR1 = initials;
    for (;;) {
        const uint32_t *bad = VIEW(uint32_t, AR0);
        uint32_t *his = EDIT(uint32_t, AR1);
        R0 = bad[0];
        if (!R0) return;
        if (bad[0] == his[0] && (R0 = bad[1]) == his[1] && (R0 = bad[2]) == his[2]) {
            random_below(R0 = 3);
            R0 = 3 * R0;
            AR0 = R0 + BUT_THESE;
            const uint32_t *other = VIEW(uint32_t, AR0);
            for (int i = 0; i < 3; i++) his[i] = R0 = other[i];
            AR0 += 2;
            return;
        }
        AR0 += 3;
    }
}
PORT(00459020) { initials_harmless(); }

/* He gets his place on the list, and those behind him move down. */
static void joins_the_best(void) {
    R0 = who_enters;
    if (!R0) R3 = streak_1;
    if (R0) R3 = streak_2;
    if (!R3) return;
    initials_harmless();
    AR2 = THE_BEST + 4 * ENTRIES - 1;
    R6 = ENTRIES;
    R5 = 0;
    for (;;) {
        number_get();
        if (!(R3 >= R0)) break;
        AR2 -= 4;
        R5++;
        if (!--R6) break;
    }
    if (!R5) return;
    AR2 = THE_BEST + 4 * ENTRIES - 1;
    while (--R5) {
        AR2 -= 4;
        for (R4 = 4;;) {
            number_get();
            R2 = R0;
            AR2 += 4;
            number_put();
            AR2 -= 5;
            if (!--R4) break;
        }
        AR2 += 4;
    }
    R4 = 4;
    R2 = R3;
    number_put();
    R4--;
    AR0 = initials + 2;
    AR1 = LETTERS;
    for (;;) {
        IR0 = *VIEW(uint32_t, AR0);
        AR0--;
        R2 = VIEW(uint32_t, AR1)[(int32_t)IR0];
        AR2--;
        number_put();
        if (!--R4) break;
    }
}
PORT(00458cb0) { joins_the_best(); }

/* The place of the letter R0 on the wheel. */
static void place_of(void) {
    R2 = 0;
    for (AR0 = LETTERS;;) {
        R1 = *VIEW(uint32_t, AR0);
        AR0++;
        if (R1 == R0) break;
        R2++;
    }
    R0 = R2;
}
PORT(00459280) { place_of(); }
void initials_as_places(void) {
    AR4 = initials;
    for (IR0 = 0;;) {
        R0 = VIEW(uint32_t, AR4)[IR0];
        int32_t letter = (int32_t)R0;
        if (letter < 0 || (letter > 95 && !(letter >= 123 && letter <= 125))) R0 = 0;
        place_of();
        EDIT(uint32_t, AR4)[IR0] = R0;
        if (++IR0 > 2) break;
    }
}
PORT(004591f0) { initials_as_places(); }

/* ---- what one sees ----------------------------------------------------------------------------------------------------- */

static int from_model(ref model) {
    AR1 = model;
    object_from_model();
    return !LEAVE && !(FLAGS & ZERO);
}
/* The letters he has so far. */
void initials_show(void) {
    for (uint32_t kind = INITIAL; kind < INITIAL + 3; kind++) object_free_kind(kind);
    AR4 = initials;
    AR2 = LETTER_MODELS;
    for (R2 = 2;;) {
        int32_t place = (int32_t)(IR0 = *VIEW(uint32_t, AR4));
        AR4++;
        if (place <= 0) IR0 = 0;
        else if (place > PLACES) IR0 = PLACES;
        if (!from_model(VIEW(uint32_t, AR2)[IR0])) return;
        AR3 = REF(0x004E66F0u) + 4 * R2;                 /* where it stands, and its kind */
        struct object *it = OBJECT(AR0);
        it->position = *VIEW(struct vector, AR3);
        AR3 += 3;
        it->kind = R0 = *VIEW(uint32_t, AR3);
        object_show_world(AR0);
        if (LEAVE) return;
        lit_from_camera();
        it->flags |= 0x80000;
        if ((int32_t)--R2 < 0) break;
    }
}
PORT(00458430) { initials_show(); }

static int picture_at(ref mesh, fixed x) {
    AR1 = mesh;
    object_from_mesh();
    if (LEAVE) return 0;
    if (FLAGS & ZERO && mesh == REF(0x0050D174u)) return 0;
    OBJECT(AR0)->position.x = x;
    OBJECT(AR0)->kind = R0 = PICTURE;
    show_flat(drawn_fe18, AR0, 0xC2);
    lit_from_camera();
    return 1;
}
static void picture_makes(void) {
    if (picture_at(REF(0x0050D174u), -70.0_f)) picture_at(REF(0x0050D190u), 129.0_f);
}
PORT(00458b90) { picture_makes(); }
static void player_shown(void) {
    R0 = who_enters;
    if (!from_model(R0 ? REF(0x0050ACD0u) : REF(0x0050ACB4u))) return;
    object_show_world(AR0);
    if (!LEAVE) OBJECT(AR0)->position.y = F0 = 1.7_f;
}
PORT(00458020) { player_shown(); }
static void words(void) {
    R0 = who_enters;
    AR1 = R0 ? REF(0x004D35F8u) : REF(0x004D35E8u);    /* PLAYER 2 or 1 */
    R0 = 10;
    R1 = 4;
    F3 = 0.0_f;
    F4 = -100.0_f;
    text_make_centred();
    if (LEAVE || FLAGS & ZERO) return;
    F4 = F4 + 20.0_f;
    AR1 = REF(0x004D35C0u);                        /* GREAT WINNING STREAK */
    text_make_centred();
    if (LEAVE || FLAGS & ZERO) return;
    F4 = 120.0_f;
    AR1 = REF(0x004D35D8u);                        /* ENTER INITIALS */
    text_make_centred();
}
PORT(00458090) { words(); }

/* The wheel: a part for the middle, and the letters around it, each turned to look outwards. */
static void turned(fixed angle) { angle_wrap_r0(F0 = angle); }
PORT(00427450) { turned(F0); }
static void wheel_makes(void) {
    F0 = FULL_TURN;
    F1 = 40.0_f;
    divide_of(F0, F1);
    F6 = F0;
    AR2 = LETTER_MODELS;
    if (!object_create()) return;
    AR3 = AR0;
    the_wheel = AR3;
    AR1 = REF(0x004E66D8u);
    AR0 = part_from_mesh(AR1);
    if (!(FLAGS & ZERO)) {
        OBJECT(AR3)->parts = AR0;
        PART(AR0)->siblings.next = AR3;
        AR3 = AR0;
        IR1 = PLACES;
        F3 = F4 = 0.0_f;
        F7 = HALF_TURN;
        F5 = 5.0_f;
        IR0 = 1;
        for (;;) {
            AR1 = *VIEW(uint32_t, AR2);
            AR2++;
            if (!AR1) {
                AR2 = LETTER_MODELS;
                AR1 = *VIEW(uint32_t, AR2);
                AR2++;
            }
            AR0 = part_from_mesh(AR1);
            if (FLAGS & ZERO) break;
            AR1 = AR3;
            list_prepend(AR1, AR0);
            R2 = R7;
            on_circle();
            struct part *letter = PART(AR0);
            letter->position.x = F0;
            letter->position.z = F1;
            turned(HALF_TURN - F7);
            letter->angles.y = F0;
            F7 = F7 - F6;
            turned(F7);
            F7 = F0;
            letter->number = ++IR0;
            if (!--IR1) {
                AR0 = the_wheel;
                struct object *wheel = OBJECT(AR0);
                wheel->kind = WHEEL;
                wheel->position.y = F0 = 1.5_f;
                object_show_world(AR0);
                if (LEAVE) return;
                AR6 = AR0;
                lit_from_camera();
                object_number_parts(AR0);
                return;
            }
        }
    }
    AR0 = the_wheel;                               /* there was no room for all of it */
    object_free(AR0);
    AR0 = 0;
}
PORT(00458150) { wheel_makes(); }

/* ---- the buttons ---------------------------------------------------------------------------------------------------------- */

static int not_his(uint32_t player) {              /* the button of somebody else */
    R0 = who_enters;
    if ((R0 != 0) == player) return 0;
    process_end();
    return 1;
}
/* The wheel turns to the place R0. R3 is where it was. */
static void wheel_to(void) {
    process_look_for(604);
    if (!(FLAGS & CARRY)) {
        in_front = R0;
        process_start_once(WHEEL_TURNS, 604);
        EDIT(struct process, AR0)->local[0] = R3;
        R2 = 540;
        play_numbered();
        if (LEAVE) return;
    }
    process_end();
}
PORT(004588a0) { wheel_to(); }
static void one_back(void) {
    R3 = R0 = in_front;
    R0 = R3 - 1;
    if ((int32_t)R0 < 0) R0 = PLACES - 1;
    AR4 = 0xFFFFFFFFu;
    wheel_to();
}
PORT(00458800) { one_back(); }
PORT(004587c0) { if (!not_his(0)) one_back(); }
PORT(004587e0) { if (!not_his(1)) one_back(); }
static void one_on(void) {
    R3 = R0 = in_front;
    R0 = R3 + 1;
    if ((int32_t)R0 > PLACES - 1) R0 = 0;
    AR4 = 1;
    wheel_to();
}
PORT(00458870) { one_on(); }
PORT(00458830) { if (!not_his(0)) one_on(); }
PORT(00458850) { if (!not_his(1)) one_on(); }
PORT(00458910) {
    if (!step_now()) {
        object_find_kind(WHEEL);
        if (!(FLAGS & ZERO)) {
            struct process *self = SELF;
            AR6 = AR0;
            R0 = self->local[0] + 2;
            AR1 = AR0 = part_with(AR6, R0);
            R0 = in_front + 2;
            AR0 = part_with(AR6, R0);
            F0 = PART(AR0)->angles.y;
            F1 = PART(AR1)->angles.y - F0;
            const struct object *wheel = VIEW(struct object, AR6);
            turned(F1 + wheel->angles.y);
            R2 = R0;
            self->frames = R0 = 10;
            self->goal = wheel->position;
            self->goal_angles = vector{wheel->angles.x, F2, wheel->angles.z};
            F0 = wheel->angles.z;
            process_call(camera_flies, WHEEL_TURNS, 1);     /* the same way as a camera does */
            return;
        }
    }
    process_end();
}

/* The letter in front is said. */
#define FEWER_VOICES 24
void letter_said(void) {
    uint32_t r2 = R2;
    ref ar0 = AR0;
    AR0 = R0 + VOICES;
    R2 = *VIEW(uint32_t, AR0);
    if ((int32_t)R2 <= FEWER_VOICES) R2 = R2 - 1;
    play_numbered();
    if (LEAVE) return;
    AR0 = ar0;
    R2 = r2;
}
PORT(00459150) { letter_said(); }
PORT(00458760) {
    if (!step_now()) {
        process_sleep(1, LETTER_IS_SAID, 1);
        return;
    }
    R2 = 612;
    play_numbered();
    if (!LEAVE) process_end();
}
/* He takes it, or the last one back. */
static void letter_taken(void) {
    R0 = it_is_over;
    if (!it_is_over) {
        R0 = in_front;
        if (in_front == TAKES_BACK) {
            R1 = (uint32_t)taken - 1;
            if ((int32_t)R1 >= 0) {
                taken = (int32_t)R1;
                AR0 = R1 + initials;
                *EDIT(uint32_t, AR0) = R0;
                initials_show();
                if (LEAVE) return;
            }
        } else {
            AR0 = initials;
            R1 = (uint32_t)taken;
            int more = 0;
            if (taken <= 2) {
                AR0 = R1 + initials;
                *EDIT(uint32_t, AR0) = R0;
                uint32_t r1 = R1;
                letter_said();
                if (LEAVE) return;
                R1 = r1 + 1;
                more = (int32_t)R1 <= 2;
            }
            if (more) {
                taken = (int32_t)R1;
                initials_show();
                if (LEAVE) return;
            } else {
                it_is_over = R0 = 1;
            }
            process_start(LETTER_IS_SAID, 0);
        }
    }
    process_end();
}
PORT(00458620) { letter_taken(); }
PORT(004585e0) { if (!not_his(0)) letter_taken(); }
PORT(00458600) { if (!not_his(1)) letter_taken(); }

/* ---- all of it ------------------------------------------------------------------------------------------------------------------ */

PORT(00457f80) {
    if (!step_now()) {
        process_sleep(1800, TIME_FOR_IT, 1);
        return;
    }
    it_is_over = R0 = 1;
    process_end();
}
void entering_begins(void) {
    scene_clear();
    AR0 = REF(0x005090B0u);
    model_read();
    if (LEAVE) return;
    R0 = 0;
    scene_is_plain();
    AR0 = the_camera;
    struct object *camera = OBJECT(AR0);
    camera->angles = vector{0, 0, 0};
    camera->position = vector{0, 0, -15.0_f};
    uint32_t *his = EDIT(uint32_t, initials);
    his[0] = his[1] = his[2] = NOTHING;
    taken = 0;
    it_is_over = in_front = R0 = 0;
}
PORT(00458ad0) { entering_begins(); }
static void everything_shown(void) {
    picture_makes();
    if (LEAVE) return;
    player_shown();
    if (LEAVE) return;
    words();
    if (LEAVE) return;
    wheel_makes();
    if (!LEAVE) initials_show();
}
PORT(00457fe0) { everything_shown(); }

/* For process_call: player R2 enters his initials. He has half a minute. */
void enters_initials(void) {
    uint32_t step = step_now();
    if (step == 0) {
        models_go(7);
        banks_read(28, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
        who_enters = R2;
        game_phase = R0 = 12;
        entering_begins();
        if (LEAVE) return;
        everything_shown();
        if (LEAVE) return;
        process_start(TIME_FOR_IT, 606);
        R2 = 9;
        play_numbered();
        if (LEAVE) return;
        AR6 = REF(0x004E6698u);
        process_start(0x00427770u, 610);           /* the buttons are looked at */
        process_sleep(1, ENTERS, 1);
        return;
    }
    if (step == 1) {
        R0 = it_is_over;
        if (!it_is_over) {
            process_sleep(1, ENTERS, 1);
            return;
        }
        process_look_for(606);
        if (FLAGS & CARRY) {                       /* he has done it in time */
            joins_the_best();
            initials_show();
            if (LEAVE) return;
            process_kill_all_of(606);
            process_sleep(60, ENTERS, 2);
            return;
        }
    }
    scene_clear();
    models_go(3);
    characters_read(character_1, character_2);
    process_return();
}
PORT(00457dd0) { enters_initials(); }
