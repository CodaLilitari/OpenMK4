/* The second fatalities of Sonya and Raiden. What they share with the others is in second_fatalities.cpp and scenes.cpp.
 *
 * AR4 is the loser and AR5 the winner. Every process of a scene keeps both in its own words FIRST and SECOND, and the
 * camera runs along curves (camera_work.cpp). The end of most is shown three times, each time from somewhere else.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { NECK = 3 };
enum { PIECE = 116, PIECE_FALLS = 117, KISS = 118 };       /* kinds of objects */

/* ---- Sonya: a kiss that bursts his head ------------------------------------------------------------------------------ */

#define FLESH_LIES 0x00440220u

PORT(0048a470) {                            /* the camera: behind her, */
    keep_two();
    AR5 = SELF->local[FIRST];
    AR4 = SELF->local[SECOND];
    arrow_between();
    if (LEAVE) return;
    arrow_goes(0.8_f, -1.3_f);
    ends();
}
PORT(0048a4f0) {                            /* along with the kiss, */
    if (step_now()) {
        ends();
        return;
    }
    AR5 = REF(0x004EE1B8u);
    F4 = 0.0_f;
    F7 = 0.035_f;
    look_at = AR4;
    curve_from = look_at;
    AR4 = curve_from;
    process_call(curve_looking, 0x0048A4F0u, 1);
}
static void sees_again(uint32_t routine, ref curve) {
    if (step_now()) {
        ends();
        return;
    }
    AR5 = curve;
    AR4 = look_at;
    F6 = 4.0_f;
    process_call(curve_at_point, routine, 1);
}
PORT(0048a5a0) { sees_again(0x0048A5A0u, REF(0x004EE1F8u)); }      /* and from two other places */
PORT(0048a650) { sees_again(0x0048A650u, REF(0x004EE238u)); }

PORT(0043f470) {
    if (!step_now()) {
        process_start_as_this(0x0048A470u);
        process_start_as_this(0x0048A4F0u);
        hangings_rise();
        if (LEAVE) return;
        AR6 = AR5;
        AR4 = REF(0x004FEF9Cu);
        process_call(changes_to, 0x0043F470u, 1);
        return;
    }
    hangings_back();
    if (!LEAVE) do_script(0x004E31A8u);
}
PORT(0043f560) {
    two_again();
    process_start_as_this(0x0043F5A0u);
    do_script(0x004E31B8u);
}

/* The kiss is an object of its own that glows. It keeps where it is and where he is, for the two other times. */
static void new_kiss(void) {
    if (!object_from_script(REF(0x004E3650u))) return;
    object_show_world(AR0);
    if (LEAVE) return;
    OBJECT(AR0)->kind = KISS;
    AR1 = OBJECT(AR0)->parts;
    PART(AR1)->flags = R0 = PART(AR1)->flags | 0x1600;
    AR6 = AR0;
    glow(0xFB43FB);
    set_flag(ZERO, !AR0);
}
PORT(0043f8e0) { new_kiss(); }
static void once_more(void) {
    static const uint8_t kinds[] = {KISS, 123, 119, 193};
    for (unsigned i = 0; i < sizeof kinds; i++) {
        R0 = kinds[i];
        kind_goes();
        if (LEAVE) return;
    }
    processes_stop(R0 = 193);
    processes_stop(R0 = 192);
    new_kiss();
    if (LEAVE) return;
    stack_push(AR6);                               /* the script below puts it back at its end */
    const struct process *self = SELF;
    OBJECT(AR6)->position = vector{self->number[3], self->number[4], self->number[5]};
    processes_stop(R0 = 147);
    AR4 = self->local[FIRST];
    OBJECT(AR4)->position = vector{self->number[0], self->number[1], self->number[2]};
    AR6 = AR4;
    part_shows_with(NECK);
    R0 = PIECE;
    kind_goes();
    if (LEAVE) return;
    R0 = PIECE_FALLS;
    kind_goes();
    if (LEAVE) return;
    fighter_stop(AR6);
    do_script(0x004E31C8u);
}
PORT(0043f9b0) { once_more(); }
PORT(0043fb80) { AR6 = stack_pop(); }

static void kiss_flies(void) {                /* for process_call: along a curve, to where he is */
    if (step_now()) {
        process_return();
        return;
    }
    AR5 = REF(0x004EE278u);
    R4 = 0;
    F7 = 0.06_f;
    R5 = 0x0048AF30u;
    process_call(curve_as_it_is, 0x0048A700u, 1);
}
PORT(0048a700) { kiss_flies(); }
#define THE_KISS 0x0043F5A0u
PORT(0043f5a0) {
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        keep_two();
        AR6 = self->local[SECOND];
        motions_start_over();
        motion_with(R0 = 2);
        MOTION(AR1)->flags |= PLACED;
        MOTION(AR1)->point = vector{0.0_f, 0.04_f, 0.0_f};       /* her mouth */
        parts_find_places();
        if (LEAVE) return;
        AR3 = AR1;
        new_kiss();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        R0 = 19;
        scene_sound();
        if (LEAVE) return;
        R0 = 20;
        scene_sound();
        if (LEAVE) return;
        goes_to(AR6, &MOTION(AR3)->place);
        process_call(kiss_flies, THE_KISS, 1);
        return;
    }
    if (step == 1) {
        const struct vector *it = &OBJECT(AR6)->position;
        self->number[3] = it->x;
        self->number[4] = it->y;
        self->number[5] = it->z;
        AR4 = self->local[FIRST];
        const struct vector *he = &OBJECT(AR4)->position;
        self->number[0] = he->x;
        self->number[1] = he->y;
        self->number[2] = F0 = he->z;
        two_again();
        process_start_as_this(FLESH_LIES);
        process_start(0x0043FBA0u, 147);
        process_sleep(38, THE_KISS, 2);
        return;
    }
    once_more();
    if (LEAVE) return;
    if (step == 2) {
        process_start_as_this(0x0048A5A0u);
        process_start(0x0043FBA0u, 147);
        process_sleep(38, THE_KISS, 3);
    } else {
        process_start_as_this(0x0048A650u);
        process_start(0x0043FC40u, 147);
        ends();
    }
}

/* It reaches his neck in five frames, sinks for three more and is gone. */
#define KISS_LANDS 0x0043FCE0u
static void kiss_lands(void) {
    uint32_t step = step_now();
    struct object *kiss = OBJECT(AR6);
    if (!step) {
        keep_two();
        ref it = AR6;
        AR6 = AR4;
        if (!places()) return;
        motion_with(R0 = NECK);
        AR6 = it;
        const struct vector *neck = &MOTION(AR1)->place;
        kiss->velocity.x = (neck->x - kiss->position.x) * 0.125_f;
        kiss->velocity.y = (neck->y - kiss->position.y) * 0.125_f;
        F1 = kiss->position.z;
        kiss->velocity.z = F0 = (neck->z - F1) * 0.125_f;
        process_sleep(5, KISS_LANDS, 1);
        return;
    }
    if (step == 1) {
        AR4 = 2;
    } else if ((int32_t)--AR4 >= 0) {
    } else {
        AR4 = SELF->local[FIRST];
        process_start(0x00440BB0u, 147);
        F3 = kiss->velocity.x;
        F4 = kiss->velocity.z;
        F2 = 0.22_f;
        AR4 = SELF->local[FIRST];
        R0 = VIEW(struct object, AR4)->flags;
        TESTED = R0 & MIRRORED;
        if (R0 & MIRRORED) {
            turned_left();
        } else {
            F2 = F2 - 0.01_f;
            turned_right();
        }
        if (LEAVE) return;
        SELF->number[15] = F3;                     /* that way his flesh flies */
        SELF->number[17] = F4;
        object_free_quietly(AR6);
        AR6 = SELF->local[FIRST];
        if (!places()) return;
        motion_with(R0 = NECK);
        AR1 += offsetof(struct motion, place) / 4;
        R1 = REF(0x004EA530u);
        bursts_at(BURSTS);
        shake(R4 = 5);
        process_return();
        return;
    }
    kiss->velocity.y = F0 = kiss->velocity.y - 0.05_f;
    process_sleep(1, KISS_LANDS, 2);
}
PORT(0043fce0) { kiss_lands(); }
#define NO_HEAD 0x00440060u
static void no_head(void) {                   /* pieces by a list, as in the fan; and he falls */
    if (step_now()) {
        do_script(0x004E31D8u);
        return;
    }
    R0 = 29;
    scene_sound();
    if (LEAVE) return;
    R0 = 1;
    first_speaks();
    if (LEAVE) return;
    AR3 = REF(0x004E3690u);
    for (;;) {
        R0 = *VIEW(uint32_t, AR3++);
        if (!R0) break;
        R1 = *VIEW(uint32_t, AR3++);
        flesh_flies();
        if (LEAVE) return;
    }
    AR4 = REF(0x004FE714u);
    process_call(changes_on_ground, NO_HEAD, 1);
}
PORT(00440060) { no_head(); }
PORT(0043fba0) {
    if (!step_now()) {
        process_call(kiss_lands, 0x0043FBA0u, 1);
        return;
    }
    part_hides_with(NECK);
    no_head();
}
PORT(0043fc40) {                           /* the last time for good */
    if (!step_now()) {
        process_call(kiss_lands, 0x0043FC40u, 1);
        return;
    }
    part_withdraws_with(NECK);
    no_head();
}
PORT(004401b0) {
    R0 = 24;
    scene_sound();
    if (LEAVE) return;
    if (!LEAVE) do_script(0x004E31E8u);
}
PORT(004401e0) {
    if (!places()) return;
    motion_with(R0 = NECK);
    pool_under();
    if (!LEAVE) ends();
}

/* What has fallen bounces lower and lower, and then lies in a pool. */
static void bounces(void) {
    falls_faster();
    struct object *it = OBJECT(AR0);
    F0 = it->position.y;
    if (0.0_f > F0) {
        if (-0.05_f > F0) drips_now_and_then();
        return;
    }
    if (F0 == 0.0_f) return;
    it->position.y = 0.0_f;
    F1 = it->velocity.y * -0.4_f;
    if (F1 > -0.01_f) {
        it->velocity = it->spin = vector{0.0_f, 0.0_f, 0.0_f};
        it->fall = 0.0_f;
        it->position.y = -0.02_f;
        F0 = it->position.x;
        F1 = it->position.z;
        flat_pool();
        return;
    }
    R0 = 25;
    scene_sound();
    if (LEAVE) return;
    F1 = random_around(0.008_f) + F1;
    it->velocity.y = F1;
    F1 = it->velocity.x * 0.4_f;
    F1 = random_float(2.0_f) * F1;
    it->velocity.x = F1;
    F1 = it->velocity.z * 0.4_f;
    F1 = random_float(3.0_f) * F1;
    it->velocity.z = F1;
    spin_times(-0.95_f);
}
PORT(00440420) { bounces(); }
PORT(00440220) {                           /* what comes close enough hits the glass first */
    (void)step_now();
    for (AR0 = first_in_world;; AR0 = *VIEW(ref, AR0)) {
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        struct object *it = OBJECT(AR0);
        R0 = it->kind;
        if (R0 == PIECE_FALLS) {
            bounces();
            if (LEAVE) return;
            continue;
        }
        if (R0 != PIECE) {
            continue;
        }
        drips_now_and_then();
        if (LEAVE) return;
        AR2 = AR0 + offsetof(struct object, position) / 4;
        depth_of_place();
        if (-1.2_f > F0) {
            falls_faster();
        } else {
            F0 = it->position.x;
            F1 = it->position.y;
            F2 = it->position.z;
            blood_picture();
            if (LEAVE) return;
            R0 = 23;
            scene_sound();
            if (LEAVE) return;
            it->velocity.x = -it->velocity.x;
            it->velocity.z = -it->velocity.z;
            it->velocity.y = it->velocity.y * 0.4_f;
            spin_times(-0.9_f);
            it->kind = R0 = PIECE_FALLS;
        }
    }
    process_sleep(1, FLESH_LIES, 1);
}

/* Blood from his neck, for 33 times two drops. */
#define FOUNTAIN 0x00440BB0u
static void drop_from_neck(void) {            /* along the neck, from its lower end to a step above it */
    AR6 = AR4;
    motions_start_over();
    motion_with(R0 = 5);                           /* the words of two motions are used for the places */
    AR3 = AR1 + offsetof(struct motion, point) / 4;
    motion_with(R0 = 6);
    AR4 = AR1 + offsetof(struct motion, point) / 4;
    motion_with(R0 = NECK);
    MOTION(AR1)->flags |= PLACED;
    MOTION(AR1)->point = vector{0.0_f, 0.04_f, 0.0_f};
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = NECK);
    *VECTOR(AR3) = MOTION(AR1)->place;
    MOTION(AR1)->point.y = -1.0_f;
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = NECK);
    *VECTOR(AR4) = MOTION(AR1)->place;
    F0 = VECTOR(AR4)->z;
    AR0 = scratch_a;
    AR1 = AR4;
    AR2 = AR3;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    AR5 = AR3;
    AR2 = AR0;
    small_drop_flies();
}
PORT(00440db0) { drop_from_neck(); }
static void one_drop(void) {
    if (step_now()) {
        AR4 = SELF->local[FIRST];
        process_return();
        return;
    }
    uint32_t left = R4;
    drop_from_neck();
    if (LEAVE) return;
    R4 = left;
    process_sleep(1, 0x00440D10u, 1);
}
PORT(00440d10) { one_drop(); }
PORT(00440bb0) {
    uint32_t step = step_now();
    if (step == 1) {
        process_call(one_drop, FOUNTAIN, 2);
        return;
    }
    if (step == 2) {
        process_sleep(1, FOUNTAIN, 3);
        return;
    }
    if (!step) {
        if (LEAVE) return;
        process_start_as_this(0x004745D0u);
        SELF->local[FIRST] = AR4;
        R4 = 33;
    } else if (!--R4) {
        ends();
        return;
    } else {
    }
    process_call(one_drop, FOUNTAIN, 1);
}

/* ---- Raiden: lightning from both his hands --------------------------------------------------------------------------- */

/* Four balls of light at his hands (AR4 of their motions are kept), two of them the other way round, and bursts there. He
 * keeps it up while a script runs 31 times. Then the other one bursts, and that is shown three times. */
enum { BALL = 145, FLESH = 126, HEAD_OFF = 148 };
enum { HAND_1 = 9, HAND_2 = 10 };

#define SHOCKS 0x004411D0u
static void shock_script(void) { script(0x004E3208u); }
PORT(004411c0) { shock_script(); }
PORT(00441190) {
    process_start(0x004416B0u, 146);
    AR4 = 31;
    shock_script();
}
PORT(00441010) {
    uint32_t step = step_now();
    if (!step) {
        process_start(0x00443470u, 145);
        process_start_as_this(0x00441530u);
        hangings_rise();
        if (LEAVE) return;
        AR6 = AR5;
        F6 = 1.35_f;
        comes_near();
        process_sleep(16, 0x00441010u, 1);
        return;
    }
    if (step == 1) {
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FEFCCu);
        process_call(changes_to, 0x00441010u, 2);
        return;
    }
    two_again();
    AR6 = AR5;
    if (places()) do_script(0x004E31F8u);
}
static void balls_shown(int on) {
    ref ar0 = AR0;
    for (AR0 = 0;;) {
        R0 = BALL;
        next_in_world();
        if (FLAGS & ZERO) break;
        ref ball = AR0;
        AR0 = OBJECT(AR0)->parts;
        if (on) part_shows();
        else part_hides();
        AR0 = ball;
    }
    AR0 = ar0;
}
PORT(00441fc0) { balls_shown(1); }
PORT(00442090) { balls_shown(0); }
static void as_before(void) {                 /* for the next time it is shown */
    processes_stop(R0 = 147);
    static const uint8_t kinds[] = {FLESH, 123, HEAD_OFF, 119, 127};
    for (unsigned i = 0; i < sizeof kinds; i++) {
        R0 = kinds[i];
        kind_goes();
        if (LEAVE) return;
    }
    AR6 = SELF->local[FIRST];
    OBJECT(AR6)->flags = R0 = OBJECT(AR6)->flags & ~(uint32_t)HIDDEN;
    balls_shown(1);
}
PORT(00441ef0) { as_before(); }
static void bursts_once(uint32_t camera) {
    if (camera) process_start(camera, 145);
    process_start(0x00442160u, 147);
    process_start(0x004414F0u, 147);
}
PORT(004411d0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        if ((int32_t)--AR4 >= 0) {
            shock_script();
            return;
        }
        two_again();
        process_start_as_this(0x00442DC0u);
        process_start_as_this(0x004745D0u);
        processes_stop(R0 = 146);
        bursts_once(0);
        process_sleep(2, SHOCKS, 1);
        return;
    case 1:
    case 3:
    case 5:
        process_start_as_this(0x00473000u);
        shake(R4 = 8);
        process_sleep(step == 5 ? 98 : 28, SHOCKS, step + 1);
        return;
    case 2:
    case 4:
        as_before();
        if (LEAVE) return;
        processes_stop(R0 = 145);
        bursts_once(step == 2 ? 0x00443580u : 0x00443650u);
        process_sleep(2, SHOCKS, step + 1);
        return;
    default:
        R0 = BALL;
        objects_free_kind();
        if (!LEAVE) ends();
    }
}
PORT(004414f0) {
    AR6 = AR5;
    OBJECT(AR6)->animation = REF(0x004FEFCCu);
    OBJECT(AR6)->frame = (int32_t)(R0 = 20);
    do_script(0x004E3218u);
}
PORT(00441530) {                            /* the one it is done to */
    switch (step_now()) {
    case 0:
        keep_two();
        process_sleep(11, 0x00441530u, 1);
        return;
    case 1: process_call(faces_him, 0x00441530u, 2); return;
    case 2:
        AR4 = REF(0x004FEFD8u);
        process_call(changes_on_ground, 0x00441530u, 3);
        return;
    default:
        stands_like(AR4, AR5);
        AR6 = AR4;
        do_script(0x004E3248u);
    }
}

static void ball_there(void) {                /* where the motion AR1 is: AR0, or zero is set */
    if (!object_from_script(REF(0x004E36D8u))) return;
    OBJECT(AR0)->kind = R0 = BALL;
    object_show_world(AR0);
    if (!LEAVE) goes_to(AR0, &MOTION(AR1)->place);
}
PORT(00441e00) { ball_there(); }
PORT(00441e20) { ball_there(); }
PORT(00441e40) {
    if (!object_from_script(R0)) return;
    OBJECT(AR0)->kind = R0 = BALL;
    object_show_world(AR0);
    if (!LEAVE) goes_to(AR0, &MOTION(AR1)->place);
}
static void other_way_round(void) { OBJECT(AR0)->flags = R0 = OBJECT(AR0)->flags | MIRRORED; }
PORT(00441de0) { other_way_round(); c->result = R0; }
#define LIGHTNING 0x004416B0u
static void ball_flickers(ref ball, ref meshes) {  /* a list of meshes for its first motion */
    AR6 = ball;
    motion_with(R0 = 1);
    MOTION(AR1)->script = MOTION(AR1)->next = R0 = meshes;
}
PORT(004416b0) {
    enum { AT_1 = 4, AT_2 = 5, BALL_1 = 6, BALL_2 = 7, BALL_3 = 8, BALL_4 = 3 };       /* of the process's own words */
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        keep_two();
        AR6 = self->local[SECOND];
        if (!places()) return;
        motion_with(R0 = HAND_1);
        self->local[AT_1] = AR1;
        motion_with(R0 = HAND_2);
        self->local[AT_2] = AR1;
        ball_there();
        if (LEAVE) return;
        if (FLAGS & ZERO) goto none;
        self->local[BALL_1] = AR0;
        ball_there();
        if (LEAVE) return;
        if (FLAGS & ZERO) goto none;
        self->local[BALL_2] = AR0;
        AR1 = self->local[AT_1];
        ball_there();
        if (LEAVE) return;
        if (FLAGS & ZERO) goto none;
        other_way_round();
        self->local[BALL_3] = AR0;
        ball_there();
        if (LEAVE) return;
        if (FLAGS & ZERO) goto none;
        other_way_round();
        self->local[BALL_4] = AR0;
        process_sleep(5, LIGHTNING, 1);
        return;
    none:
        ends();
        return;
    }
    if (step == 1) {
        AR6 = self->local[BALL_1];
        motion_with(R0 = 1);
        AR2 = AR1;
        ball_flickers(self->local[BALL_3], REF(0x004E3700u));
        MOTION(AR2)->script = MOTION(AR2)->next = R0 = REF(0x004E3718u);
        AR6 = self->local[BALL_2];
        motion_with(R0 = 1);
        AR2 = AR1;
        ball_flickers(self->local[BALL_4], REF(0x004E3760u));
        MOTION(AR2)->script = MOTION(AR2)->next = R0 = REF(0x004E3778u);
        two_again();
        process_start_as_this(0x00441B90u);
        R4 = 4;
    } else {
        if (++R4 > 120) R4 = 120;
    }
    R5 = R4 >> 2;
    AR1 = self->local[AT_1] + offsetof(struct motion, place) / 4;
    not_busy();
    if (FLAGS & ZERO) {
        glow_add_times(0x80840, R0);
        glow_from(AR6);
        R1 = REF(0x004EA1A0u);
        bursts_if_few();
    }
    R1 = REF(0x004EA120u);
    bursts_if_few();
    AR1 = self->local[AT_2] + offsetof(struct motion, place) / 4;
    R1 = REF(0x004EA1A0u);
    bursts_if_few();
    not_busy();
    if (FLAGS & ZERO) {
        R1 = REF(0x004EA120u);
        bursts_if_few();
    }
    process_sleep(3, LIGHTNING, 2);
}
PORT(00441b90) {                             /* he screams, */
    if (!step_now()) {
        keep_two();
        R0 = 12;
        first_speaks();
        if (LEAVE) return;
        process_start_as_this(0x00441C80u);
        R0 = 44;
        scene_sound();
        if (!LEAVE) process_sleep(211, 0x00441B90u, 1);
        return;
    }
    R0 = 30;
    scene_sound();
    if (!LEAVE) process_sleep(47, 0x00441B90u, 2);
}
PORT(00441c80) {                             /* and it crackles */
    (void)step_now();
    glow_add_times(0x101020, R0);
    R0 = random_below(3) + 31;
    scene_sound();
    if (LEAVE) return;
    AR2 = R0 = random_below(15) + 15;
    process_sleep(AR2, 0x00441C80u, 1);
}
PORT(00441d20) {
    uint32_t step = step_now();
    R0 = step ? 28 : 21;
    scene_sound();
    if (LEAVE) return;
    if (step < 2) process_sleep(15, 0x00441D20u, step + 1);
    else ends();
}

/* He bursts: flashes on his parts by a list, three times over. */
#define FLASHES 0x00442160u
PORT(00442160) {
    enum { PARTS = REF(0x004E3798u) };
    if (!step_now()) {
        keep_two();
        process_start_as_this(0x004423B0u);
        process_start_as_this(0x00441D20u);
        AR6 = AR4;
        glow(0x806000);
        if (!places()) return;
        AR4 = 3;
        AR5 = PARTS;
    } else {
        R0 = *VIEW(uint32_t, AR5++);
    }
    for (;;) {
        R0 = *VIEW(uint32_t, AR5);
        if (R0) break;
        if ((int32_t)--AR4 < 0) {
            balls_shown(0);
            ends();
            return;
        }
        AR5 = PARTS;
    }
    ref ar6 = AR6;
    object_from_script(REF(0x004E37D0u));
    if (LEAVE) return;
    AR6 = ar6;
    if (FLAGS & ZERO) {
        ends();
        return;
    }
    object_show(drawn_fe0c, AR0);
    R0 = *VIEW(uint32_t, AR5);
    motion_with(R0);
    goes_to(AR0, &MOTION(AR1)->place);
    F0 = full_turn;
    OBJECT(AR0)->angles.z = random_float(F0);
    process_sleep(1, FLASHES, 1);
}

/* What is left of him. Each part on a list becomes an object: its number, the angle it flies at, and how it is turned. */
struct limb { uint32_t number; fixed angle; uint32_t unused[3]; struct vector angles; uint32_t unused8; };
static void limb_turned(void) {
    ref ar1 = AR1;
    uint32_t r1 = R1;
    struct object *it = OBJECT(AR0);
    it->angles = VIEW(struct object, AR4)->angles;
    it->spin = it->velocity = vector{0.0_f, 0.0_f, 0.0_f};
    AR1 = it->parts;
    struct part *part = PART(AR1);
    part->flags = (part->flags & 0xF0FFFFFFu) | 0x0A000000u;
    part->angles = VIEW(struct limb, AR3)->angles;
    F0 = part->angles.z;
    R1 = r1;
    AR1 = ar1;
}
PORT(00443310) { limb_turned(); }
static void limb_flies(void) {                /* AR0, or zero is set */
    ref ar4 = AR4, ar5;
    uint32_t r2;
    AR6 = AR4;
    R0 = VIEW(struct limb, AR3)->number;
    part_flies();
    if (LEAVE) return;
    if (FLAGS & ZERO) goto none;
    if (object_number_parts(AR0)) object_add_motions(AR0);
    if (FLAGS & ZERO) goto none;
    ar5 = AR5;
    piece_there();
    if (LEAVE) return;
    F1 = 0.0_f;
    R0 = OBJECT(AR0)->parts;
    if (!R0) goto none;
    r2 = R2;
    piece_thrown();
    if (LEAVE) return;
    R2 = r2;
    AR4 = ar4;
    AR5 = ar5;
    limb_turned();
    R0 = 1;
    FLAGS &= ~(uint32_t)ZERO;
    return;
none:
    FLAGS |= ZERO;
    AR4 = ar4;
}
PORT(004431d0) { limb_flies(); }
static void tumbles(fixed to_the_side) {           /* the object AR0, in all directions */
    struct object *it = OBJECT(AR0);
    it->spin.x = random_around(0.1_f);
    it->spin.y = random_around(0.1_f);
    it->spin.z = random_around(0.1_f);
    AR0 += offsetof(struct object, velocity) / 4;
    F2 = to_the_side;
    vector_about();
    AR0 -= offsetof(struct object, velocity) / 4;
}
static void limbs_fly(void) {
    two_again();
    AR3 = REF(0x004E3808u);
    for (;;) {
        R0 = VIEW(struct limb, AR3)->number;
        if (!R0) return;
        limb_flies();
        if (LEAVE || FLAGS & ZERO) return;
        struct object *it = OBJECT(AR0);
        it->kind = R0 = FLESH;
        it->velocity.y = -0.12_f;
        it->fall = 0.015_f;
        F2 = VIEW(struct limb, AR3)->angle;
        F2 = (OBJECT(AR6)->angles.y + F2) - 4.712389_f;
        sine_and_cosine();
        F1 = F1 * 0.16_f;
        F0 = F0 * 0.16_f;
        R2 = OBJECT(AR6)->flags & MIRRORED;
        if (R2) F1 = -F1;
        it->velocity.x = F1;
        it->velocity.z = F0;
        tumbles(0.03_f);
        AR3 += sizeof(struct limb) / 4;
    }
}
PORT(00442520) { limbs_fly(); }
static void head_flies(void) {                /* straight up */
    two_again();
    AR3 = REF(0x004E3A00u);
    limb_flies();
    if (LEAVE || FLAGS & ZERO) return;
    struct object *it = OBJECT(AR0);
    it->kind = R0 = HEAD_OFF;
    F2 = it->angles.y - 5.7_f;
    sine_and_cosine();
    F2 = 0.0089_f;
    F1 = F1 * F2;
    F0 = F0 * F2;
    R2 = OBJECT(AR6)->flags & MIRRORED;
    if (R2) F1 = -F1;
    it->velocity.x = F1;
    it->velocity.z = F0;
    it->velocity.y = -0.3_f;
    it->fall = 0.008_f;
    it->angles.x = 1.9_f;
    it->spin.x = 0.0_f;
    it->spin.y = 0.02_f;
    it->spin.z = F0 = 0.01_f;
}
PORT(00442730) { head_flies(); }
static void bit_flies(void) {                 /* the object AR0, from the place of the motion AR4 */
    object_show_world(AR0);
    if (LEAVE) return;
    struct object *it = OBJECT(AR0);
    it->kind = R0 = FLESH;
    it->position = MOTION(AR4)->place;
    it->velocity.y = -0.12_f;
    it->fall = 0.015_f;
    F2 = random_float(full_turn);
    sine_and_cosine();
    F1 = F1 * 0.11_f;
    F0 = F0 * 0.11_f;
    it->velocity.x = F1;
    it->velocity.z = F0;
    tumbles(0.03_f);
}
PORT(00442bb0) { bit_flies(); }
static void bits_fly(void) {                  /* 16 of four kinds, fewer if the arcade was busy */
    static const struct { ref model; uint8_t many, few; } bits[] = {
        {REF(0x00509354u), 2, 1}, {REF(0x00509370u), 3, 1}, {REF(0x0050938Cu), 4, 2}, {REF(0x005093A8u), 3, 1}};
    AR5 = SELF->local[SECOND];
    AR6 = AR5;
    if (!places()) return;
    motion_with(R0 = HAND_2);
    AR4 = AR1;
    motion_with(R0 = HAND_1);
    struct vector *between = &MOTION(AR4)->place;  /* half way between the winner's hands */
    const struct vector *hand = &MOTION(AR1)->place;
    between->x = (between->x + hand->x) * 0.5_f;
    between->y = (between->y + hand->y) * 0.5_f;
    F0 = between->z = (between->z + hand->z) * 0.5_f;
    for (unsigned i = 0; i < 4; i++) {
        AR5 = bits[i].many;
        not_busy();
        if (!(FLAGS & ZERO)) AR5 = bits[i].few;
        for (;;) {
            AR1 = bits[i].model;
            object_from_model();
            if (LEAVE || FLAGS & ZERO) return;
            bit_flies();
            if (LEAVE) return;
            if ((int32_t)--AR5 < 0) break;
        }
    }
}
PORT(00442870) { bits_fly(); }
#define IN_PIECES 0x004423B0u
PORT(004423b0) {                            /* a process: the limbs, then he is gone, and the rest */
    switch (step_now()) {
    case 0:
        keep_two();
        process_sleep(5, IN_PIECES, 1);
        return;
    case 1:
        limbs_fly();
        if (!LEAVE) process_sleep(3, IN_PIECES, 2);
        return;
    case 2:
        AR6 = SELF->local[FIRST];
        R0 = OBJECT(AR6)->flags |= HIDDEN;
        process_sleep(5, IN_PIECES, 3);
        return;
    case 3:
        bits_fly();
        if (!LEAVE) process_sleep(8, IN_PIECES, 4);
        return;
    default:
        bits_fly();
        if (!LEAVE) head_flies();
        if (!LEAVE) ends();
    }
}

/* Every frame all of it falls, and lies in a pool at last. Outside the arena nothing is left of it. */
static void flesh_falls(void) {
    struct object *it = OBJECT(AR0);
    F0 = it->velocity.y;
    it->velocity.y = F0 = it->fall + F0;
    F0 = it->position.y;
    if (0.05_f > F0) {
        if (-0.5_f > F0) drips_now_and_then();
        return;
    }
    it->position.y = 0.0_f;
    it->velocity = it->spin = it->angles = vector{0.0_f, 0.0_f, 0.0_f};
    it->fall = 0.0_f;
    F0 = it->position.x;
    F1 = it->position.z;
    GLOBAL(fixed, 0x0053FD0Cu) = F0 * F0;
    GLOBAL(fixed, 0x0053FD4Cu) = F1 * F1;
    if (GLOBAL(fixed, 0x0053FD0Cu) + F1 * F1 > edge) {
        it->flags = R0 = it->flags | UNSEEN;
        FLAGS &= ~(uint32_t)CARRY;
    } else {
        flat_pool();
    }
}
PORT(00442e70) { flesh_falls(); }
static void head_falls_down(void) {
    struct object *it = OBJECT(AR0);
    F0 = it->velocity.y;
    F0 = it->fall + F0;
    if (!(0.19_f > F0)) F0 = 0.19_f;
    it->velocity.y = F0;
    F0 = it->position.y;
    if (0.0_f > F0) {
        if (-0.5_f > F0) drips_now_and_then();
        return;
    }
    it->position.y = -0.01_f;
    F0 = it->velocity.y * -0.6_f;
    int still = F0 > -0.07_f;
    if (still) {
        F0 = it->velocity.y;
        if (F0 == 0.0_f) return;
    } else {
        it->velocity.y = F0;
    }
    R0 = 23;
    scene_sound();
    if (LEAVE) return;
    ref ar0 = AR0;
    shake(R4 = 7);
    AR0 = ar0;
    if (still) {
        it->velocity = it->spin = vector{0.0_f, 0.0_f, 0.0_f};
        it->fall = 0.0_f;
        F0 = it->position.x;
        F1 = it->position.z;
        flat_pool();
        return;
    }
    it->spin.y = -it->spin.y;
    it->spin.x = -it->spin.x;
    it->spin.z = F0 = -it->spin.z;
    if (-0.5_f > F0) drips_now_and_then();
}
PORT(00442f80) { head_falls_down(); }
static void each_frame(void);
static void all_fall(void) {
    AR0 = 0;
    for (;;) {
        R0 = HEAD_OFF;
        next_in_world();
        if (FLAGS & ZERO) break;
        head_falls_down();
        if (LEAVE) return;
    }
    AR0 = 0;
    for (;;) {
        R0 = FLESH;
        next_in_world();
        if (FLAGS & ZERO) break;
        flesh_falls();
        if (LEAVE) return;
    }
    each_frame();
}
PORT(00442dc0) { all_fall(); }
static void each_frame(void) {
    if (step_now()) all_fall();
    else process_sleep(1, 0x00442D80u, 1);
}
PORT(00442d80) { each_frame(); }

/* The camera for each of the three times. */
PORT(00443470) {
    if (step_now()) {
        ends();
        return;
    }
    keep_two();
    arrow_between();
    if (LEAVE) return;
    F1 = 0.0_f;
    arrow_goes(0.0_f, -1.75_f);
    AR5 = REF(0x004E3A48u);
    AR4 = curve_from;
    R4 = 0;
    F7 = 0.01_f;
    process_call(curve_looking, 0x00443470u, 1);
}
PORT(00443580) {
    if (step_now()) {
        ends();
        return;
    }
    keep_two();
    AR5 = REF(0x004E3AB0u);
    AR4 = curve_from;
    F6 = 4.0_f;
    process_call(curve_at_point, 0x00443580u, 1);
}
PORT(00443650) {
    switch (step_now()) {
    case 0:
        keep_two();
        AR5 = REF(0x004E3B18u);
        AR4 = curve_from;
        F6 = 4.0_f;
        process_call(curve_at_point, 0x00443650u, 1);
        return;
    case 1:
        process_sleep(140, 0x00443650u, 2);
        return;
    case 2:
        process_start_as_this(0x004437F0u);
        AR5 = REF(0x004E3B80u);
        AR4 = curve_from;
        R4 = 0;
        F7 = 0.06_f;
        process_call(curve_looking, 0x00443650u, 3);
        return;
    default: ends();
    }
}
PORT(004437f0) {                              /* what it looks at sinks */
    if (!step_now()) AR4 = curve_from;
    F1 = 0.005_f;
    F0 = OBJECT(AR4)->position.y + F1;
    if (-1.0_f > F0) {
        OBJECT(AR4)->position.y = F0;
        process_sleep(1, 0x004437F0u, 1);
        return;
    }
    OBJECT(AR4)->position.y = F0 = -1.2_f;
    ends();
}

PORT(00440650) {                            /* the object AR0 turns that much faster or slower */
    struct vector *spin = &OBJECT(AR0)->spin;
    spin->x = F1 * spin->x;
    spin->y = F1 * spin->y;
    spin->z = F0 = F1 * spin->z;
}
