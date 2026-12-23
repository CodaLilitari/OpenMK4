/* The second fatalities of Jarek, Cage and Kai. What they share with the others is in second_fatalities.cpp and scenes.cpp, and
 * seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3, CHEST = 4, RIGHT_HAND = 10 };

/* ---- Jarek: a saw ------------------------------------------------------------------------------------------------------- */

#define JAREKS 0x00447DA0u
PORT(00447da0) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x00447FE0u);
        process_sleep(1, JAREKS, 1);
        return;
    case 1:
        keep_two();
        camera_along(REF(0x004E46E8u), 0.04_f, JAREKS, 2);
        return;
    case 2: camera_along(REF(0x004E4740u), 0.04_f, JAREKS, 3); return;
    case 3:
        AR0 = look_at;
        camera_along(REF(0x004E4798u), 0.02_f, JAREKS, 4);
        return;
    default: ends();
    }
}
PORT(00447fe0) {                            /* what it looks at: later that is the winner's head */
    switch (step_now()) {
    case 0:
        keep_two();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.7_f, -1.25_f);
        process_sleep(154, 0x00447FE0u, 1);
        return;
    case 1: process_sleep(90, 0x00447FE0u, 2); return;
    case 2:
        AR5 = SELF->local[SECOND];
        AR6 = look_at;
        AR1 = AR7 + offsetof(struct process, local[3]) / 4;
        *VECTOR(AR1) = vector{OBJECT(AR5)->position.x, -1.6_f, OBJECT(AR5)->position.z};
        F0 = OBJECT(AR5)->position.z;
        F2 = 0.0_f;
        F1 = 0.01_f;
        thrown_to();
        R1 = (uint32_t)fixed_whole(F1);
        process_sleep(R1, 0x00447FE0u, 3);
        return;
    default:
        OBJECT(AR6)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        ends();
    }
}

#define SAWS 0x00446D50u
PORT(00446d50) {
    switch (step_now()) {
    case 0:
        process_start_as_this(JAREKS);
        process_start_as_this(0x004471A0u);
        hangings_rise();
        if (LEAVE) return;
        F6 = 1.0_f;
        AR6 = AR5;
        comes_near();
        process_sleep(16, SAWS, 1);
        return;
    case 1:
        R0 = 47;
        scene_sound();
        if (LEAVE) return;
        hangings_back();
        if (LEAVE) return;
        AR4 = SELF->local[FIRST];
        first_on_list(REF(0x004EAB10u));                 /* is he one of the small ones? */
        if (!(FLAGS & ZERO)) break;
        AR4 = REF(0x004FF050u);
        process_call(changes_to, SAWS, 2);
        return;
    case 2: process_sleep(15, SAWS, 3); return;
    case 3:
        AR6 = AR5;
        do_script(0x004E4208u);
        if (LEAVE) return;
        break;
    case 4: process_sleep(15, SAWS, 5); return;
    default:
        AR6 = AR5;
        do_script(0x004E4218u);
        return;
    }
    AR4 = REF(0x004FF044u);
    process_call(changes_to, SAWS, 4);
}
#define saw_waits GLOBAL(int32_t, 0x00533DD4u)
static void saw_in_hand(void) {                    /* zero is set if it failed */
    saw_waits = (int32_t)(R0 = 5);
    AR1 = REF(0x0050B30Cu);
    parts_from_model();
    if (FLAGS & ZERO) return;
    part_add_motion(AR0);
    if (FLAGS & ZERO) return;
    PART(AR0)->number = 0;
    motion_set_script(AR1, R0 = REF(0x004E46C8u));
    ref saw = AR0;
    AR1 = part_with(AR6, R0 = RIGHT_HAND);
    AR0 = saw;
    PART(AR0)->angles.y = quarter_turn;
    PART(AR0)->position = vector{-0.06_f, -0.06_f, 0.03_f};
    part_attach();
    AR2 = OBJECT(AR6)->numbered;
    PART(AR0)->number = R0 = *VIEW(uint32_t, AR2) + 1;
    AR0 = AR6;
    object_number_parts(AR0);
}
PORT(00446ff0) { saw_in_hand(); }
PORT(00446fd0) {
    saw_in_hand();
    do_script(0x004E4230u);
}
PORT(00447170) {                             /* it can be heard five pictures later */
    R0 = (uint32_t)--saw_waits;
    if ((int32_t)R0 > 0) return;
    R0 = 40;
    scene_sound();
}

/* The one it is done to. */
#define SAWN 0x004471A0u
PORT(004471a0) {
    switch (step_now()) {
    case 0:
        keep_two();
        process_sleep(11, SAWN, 1);
        return;
    case 1:
        AR6 = AR4;
        process_call(faces_him, SAWN, 2);
        return;
    case 2:
        AR4 = REF(0x004FF05Cu);
        process_call(changes_on_ground, SAWN, 3);
        return;
    case 3:
        stands_like(AR4, AR5);
        process_sleep(15, SAWN, 4);
        return;
    default:
        AR6 = AR4;
        do_script(0x004E4248u);
    }
}
PORT(00447360) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 44);
    two_again();
    if (LEAVE) return;
    process_start_as_this(0x004474A0u);
    R0 = 35;
    scene_sound();
    if (LEAVE) return;
    R0 = 22;
    scene_sound();
    if (LEAVE) return;
    R0 = 12;
    first_speaks();
    if (!LEAVE) do_script(0x004E4258u);
}
PORT(00447400) {
    R0 = 18;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 5);
    OBJECT(AR6)->frame = (int32_t)(R0 = 148);
    do_script(0x004E4268u);
}
PORT(00447460) {
    sound_1_or_2();
    if (!LEAVE) falls_down(5, 0x004E4278u);
}


/* Drops from where the saw is. */
static void place_and_way(void) {
    AR6 = AR4;
    motion_with(R0 = 5);                           /* the velocities of two parts serve as vectors to work with */
    AR1 += 12;
    AR3 = AR1;
    motion_with(R0 = 6);
    AR1 += 12;
    AR4 = AR1;
    motion_with(R0 = NECK);
    stack_push(AR1);
    struct motion *neck = MOTION(AR1);
    neck->flags = R0 = neck->flags | PLACED;
    neck->point.x = 0.0_f;
    neck->point.y = F0 = -0.2_f;
    stack_push(AR4);
    AR4 = SELF->local[FIRST];
    stack_push(AR1);
    first_on_list(REF(0x004EAB20u));
    AR1 = stack_pop();
    if (FLAGS & ZERO) neck->point.y = F0 = -0.1_f;
    AR4 = stack_pop();
    neck->point.z = F0 = 0.0_f;
    parts_find_places();
    if (LEAVE) return;
    AR1 = *VIEW(uint32_t, SP);
    *VECTOR(AR3) = MOTION(AR1)->place;
    MOTION(AR1)->point = vector{0.0_f, 0.6_f, F0 = 1.0_f};
    parts_find_places();
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    AR1 = stack_pop();
    *VECTOR(AR4) = MOTION(AR1)->place;
    F0 = VECTOR(AR4)->z;
    AR0 = scratch_a;
    AR2 = AR4;
    AR1 = AR3;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    AR5 = AR3;
    AR2 = AR0;
}
static void from_cut(void) { place_and_way(); }      /* AR5 is the place, and AR2 the direction */
PORT(00447a80) { from_cut(); }
static void cut_bleeds(void (*drop)(void)) {
    ref ar1 = AR1, ar2 = AR2, ar3 = AR3, ar4 = AR4, ar6 = AR6;
    from_cut();
    if (LEAVE) return;
    drop();
    if (LEAVE) return;
    AR6 = ar6;
    AR4 = ar4;
    AR3 = ar3;
    AR2 = ar2;
    AR1 = ar1;
}
static void cut_drops(void) { cut_bleeds(loud_drop_flies); }
PORT(00447880) { cut_drops(); }
PORT(00447980) { cut_bleeds(drop_flies_slowly); }
#define BLEEDS 0x004474A0u
PORT(004474a0) {                           /* AR6 counts */
    enum { TWICE, ONCE, SELDOM, NOW_AND_THEN, LAST, LIES } what;
    switch (step_now()) {
    case 0:
        keep_two();
        process_start_as_this(0x004745D0u);
        AR6 = 6;
        what = TWICE;
        break;
    case 1:
        what = TWICE;
        if ((int32_t)--AR6 >= 0) {
            break;
        }
        AR6 = 24;
        what = ONCE;
        break;
    case 2:
        what = ONCE;
        if ((int32_t)--AR6 >= 0) {
            break;
        }
        AR6 = 7;
        what = SELDOM;
        break;
    case 3:
        what = SELDOM;
        if ((int32_t)--AR6 >= 0) {
            break;
        }
        R0 = 0;
        scene_sound();
        if (LEAVE) return;
        AR6 = 40;
        what = NOW_AND_THEN;
        break;
    case 4:
        what = NOW_AND_THEN;
        if ((int32_t)--AR6 >= 0) {
            break;
        }
        AR6 = 17;
        what = LAST;
        break;
    case 5:
        what = LAST;
        if ((int32_t)--AR6 >= 0) {
            break;
        }
        cut_bleeds(drop_flies_slowly);
        if (LEAVE) return;
        R0 = (uint32_t)VECTOR(AR5)->x.bits;
        R1 = (uint32_t)VECTOR(AR5)->z.bits;
        pool_at();
        if (LEAVE) return;
        process_start_as_this(0x00474B40u);
        what = LIES;
        break;
    default: what = LIES;
    }
    switch (what) {
    case TWICE:
        cut_drops();
        if (LEAVE) return;
        /* fall through */
    case ONCE:
        cut_drops();
        if (!LEAVE) process_sleep(1, BLEEDS, what == TWICE ? 1 : 2);
        return;
    case SELDOM:
        cut_drops();
        if (!LEAVE) process_sleep(5, BLEEDS, 3);
        return;
    case NOW_AND_THEN:
        not_busy();
        if (FLAGS & ZERO || random_chance(R0 = 300)) {
            cut_drops();
            if (LEAVE) return;
            cut_drops();
            if (LEAVE) return;
        }
        process_sleep(1, BLEEDS, 4);
        return;
    case LAST:
        cut_drops();
        if (!LEAVE) process_sleep(2, BLEEDS, 5);
        return;
    default:
        AR6 = SELF->local[SECOND];                 /* and the saw drips */
        if (!places()) return;
        AR0 = OBJECT(AR6)->numbered;
        motion_with(R0 = *VIEW(uint32_t, AR0));
        AR5 = AR1 + offsetof(struct motion, place) / 4;
        drop_falls();
        if (LEAVE) return;
        R0 = 22;
        R0 = random_below(R0) + 1;
        AR2 = R0;
        R0 = 22;
        R0 = random_below(R0) + 1;
        AR2 = R0 + AR2 + 2;
        process_sleep(AR2, BLEEDS, 6);
    }
}

/* ---- Cage: blows until the upper half of him is gone -------------------------------------------------------------------- */

PORT(004493d0) {
    switch (step_now()) {
    case 0: camera_along(REF(0x004E4818u), 0.05_f, 0x004493D0u, 1); return;
    case 1: camera_along(REF(0x004E4870u), 0.015_f, 0x004493D0u, 2); return;
    default: ends();
    }
}
PORT(004492e0) { goes_to_point(); }
#define CAGES 0x00449090u
PORT(00449090) {
    switch (step_now()) {
    case 0:
        keep_two();
        process_start_as_this(0x004493D0u);
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.7_f, -1.25_f);
        F2 = 0.1_f;
        place_on_line_too();
        F6 = F1;
        F7 = F2;
        AR6 = AR0;
        process_sleep(200, CAGES, 1);
        return;
    case 1:
        F1 = -1.3_f;
        process_call(goes_to_point, CAGES, 2);
        return;
    case 2: process_sleep(40, CAGES, 3); return;
    case 3:
        F2 = -1.1_f;
        AR5 = SELF->local[SECOND];
        place_on_line_too();
        F6 = F1;
        F7 = F2;
        F1 = -1.15_f;
        process_call(goes_to_point, CAGES, 4);
        return;
    default: ends();
    }
}

#define BEATS 0x004481B0u
PORT(004481b0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        process_start_as_this(CAGES);
        process_start_as_this(0x00448580u);
        hangings_rise();
        if (LEAVE) return;
        F6 = 0.95_f;
        AR6 = AR5;
        comes_near();
        process_sleep(16, BEATS, 1);
        return;
    case 1:
        R0 = 48;
        scene_sound();
        if (LEAVE) return;
        hangings_back();
        if (LEAVE) return;
        first_on_list(REF(0x004EAB48u));
        if (FLAGS & ZERO) {
            AR4 = REF(0x004FF080u);
            process_call(changes_to, BEATS, 3);
        } else {
            AR4 = REF(0x004FF074u);
            process_call(changes_to, BEATS, 2);
        }
        return;
    case 2:
    case 3:
        OBJECT(AR6)->animation = step == 2 ? REF(0x004FF074u) : REF(0x004FF080u);
        OBJECT(AR6)->frame = 0;
        R0 = 0;
        R5 = 283;
        process_call(play_until, BEATS, 4);
        return;
    case 4: process_sleep(1, BEATS, 5); return;
    case 5:
        R5 = 334;
        process_call(play_faster_until, BEATS, 6);
        return;
    default: do_script(0x004E4288u);
    }
}
PORT(004484d0) {
    if (step_now()) {
        do_script(0x004E4298u);
        return;
    }
    AR4 = REF(0x004FF230u);
    F6 = 0.05_f;
    process_call(changes_on_ground_by, 0x004484D0u, 1);
}

/* The one who is beaten: for small ones another animation. */
#define BEATEN 0x00448580u
static void small_one_beaten(void) {
    if (!step_now()) {
        AR4 = REF(0x004FF0B0u);
        process_call(changes_on_ground, 0x00448740u, 1);
        return;
    }
    stands_like(AR4, AR5);
    AR6 = AR4;
    do_script(0x004E42B8u);
}
PORT(00448740) { small_one_beaten(); }
PORT(00448580) {
    switch (step_now()) {
    case 0:
        keep_two();
        process_sleep(11, BEATEN, 1);
        return;
    case 1:
        AR6 = AR4;
        process_call(faces_him, BEATEN, 2);
        return;
    case 2:
        AR4 = SELF->local[FIRST];
        first_on_list(REF(0x004EAB48u));
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            small_one_beaten();
            return;
        }
        AR4 = REF(0x004FF0A4u);
        process_call(changes_on_ground, BEATEN, 3);
        return;
    default:
        stands_like(AR4, AR5);
        AR6 = AR4;
        do_script(0x004E42A8u);
    }
}
PORT(00448800) { sound_then(59, 28, 0x004E42C8u); }
PORT(00448840) { sound_then(131, 41, 0x004E42D8u); }
PORT(00448880) { sound_then(148, 27, 0x004E42E8u); }
PORT(004488c0) { sound_then(166, 42, 0x004E42F8u); }
PORT(00448900) { sound_then(185, 27, 0x004E4308u); }
PORT(00448940) { sound_then(206, 43, 0x004E4318u); }
#define LOSES_IT 0x00448980u
PORT(00448980) {                            /* his upper half: it stays here without a mesh, */
    switch (step_now()) {
    case 0:
        OBJECT(AR6)->frame = (int32_t)(R0 = 225);
        part_withdraws_with(3);
        two_again();
        process_start_as_this(0x00448B40u);
        R5 = 277;
        process_call(play_until, LOSES_IT, 1);
        return;
    case 1:
        OBJECT(AR6)->frame = (int32_t)(R0 = 278);
        R0 = 18;
        scene_sound();
        if (LEAVE) return;
        shake(R4 = 5);
        R5 = 307;
        process_call(play_until, LOSES_IT, 2);
        return;
    default:
        sound_1_or_2();
        if (!LEAVE) falls_down(5, 0x004E4328u);
    }
}
/* and becomes an object of its own: AR6, or 0 if there was no place for it. */
static int upper_half(uint32_t sound) {
    keep_two();
    R0 = 12;
    first_speaks();
    if (LEAVE) return 0;
    R0 = sound;
    scene_sound();
    if (LEAVE) return 0;
    AR6 = AR4;
    double_of();
    if (LEAVE) return 0;
    if (FLAGS & ZERO) {
        ends();
        return 0;
    }
    OBJECT(AR0)->position.y = OBJECT(AR6)->position.y;
    OBJECT(AR0)->light = OBJECT(AR6)->light;
    OBJECT(AR0)->kind = R0 = 126;
    object_show_world(AR0);
    if (LEAVE) return 0;
    AR6 = AR0;
    return 1;
}
static void no_legs(void) {
    part_hides_with(11);
    part_hides_with(12);
    part_alone_hides_with(CHEST);
}
#define BOTH_DRIP 0x00448E00u
PORT(00448b40) {
    if (!upper_half(22)) return;
    two_again();
    process_start_as_this(0x004745D0u);
    process_start_as_this(BOTH_DRIP);
    no_legs();
    do_script(0x004E4338u);
}
PORT(00448cd0) {
    if (step_now()) {
        do_script(0x004E4348u);
        return;
    }
    R5 = 109;
    process_call(play_faster_until, 0x00448CD0u, 1);
}
static void half_lands(uint32_t then) {
    R0 = 23;
    scene_sound();
    if (!LEAVE) falls_down(9, then);
}
PORT(00448d70) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 123);
    half_lands(0x004E4358u);
}
PORT(00448dc0) {
    half_lands(0x004E4368u);
}

/* Both halves bleed: the one that flies, and what still stands there. */
enum { FLYING = 7 };                               /* of the process's own words */
static void half_pool(void) {
    motion_with(R0 = NECK);
    pool_under();
}
PORT(00448f90) { half_pool(); }
static void half_drips(void) {
    AR6 = SELF->local[FLYING];
    if (!places()) return;
    R0 = HEAD;
    R3 = CHEST;
    drop_between();
}
PORT(00448fb0) { half_drips(); }
static void legs_drip(void) {
    AR6 = SELF->local[FIRST];
    motions_start_over();
    motion_with(R0 = HEAD);
    MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | PLACED;
    MOTION(AR1)->point.y = F0 = 10.0_f;
    parts_find_places();
    if (LEAVE) return;
    R0 = HEAD;
    R3 = CHEST;
    drop_between();
}
PORT(00449000) { legs_drip(); }
PORT(00448e00) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        keep_two();
        SELF->local[FLYING] = AR6;
        AR4 = 100;
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            step = 0;
            break;
        }
        half_pool();
        if (LEAVE) return;
        AR4 = 95;
        break;
    default:
        if ((int32_t)--AR4 < 0) {
            half_pool();
            if (!LEAVE) ends();
            return;
        }
    }
    stack_push(AR4);
    half_drips();
    if (LEAVE) return;
    if (!step) {
        legs_drip();
        if (LEAVE) return;
    }
    AR4 = stack_pop();
    process_sleep(1, BOTH_DRIP, step ? 2 : 1);
}

/* ---- Kai: he turns him over and tears him in two ------------------------------------------------------------------------ */

PORT(0044bc40) {
    switch (step_now()) {
    case 0: process_sleep(30, 0x0044BC40u, 1); return;
    case 1: camera_along(REF(0x004E4998u), 0.03_f, 0x0044BC40u, 2); return;
    default: ends();
    }
}
PORT(0044bb20) {                            /* the camera sinks */
    switch (step_now()) {
    case 0:
        keep_two();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.0_f, -1.5_f);
        if (!LEAVE) process_sleep(280, 0x0044BB20u, 1);
        return;
    case 1:
        AR4 = 35;
        AR6 = curve_from;
        break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    F1 = 0.0075_f;
    OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y + F1;
    process_sleep(1, 0x0044BB20u, 2);
}
PORT(0044adc0) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x0044B130u);
        process_start_as_this(0x0044BB20u);
        hangings_rise();
        if (LEAVE) return;
        process_start(0x0044BC40u, 146);
        AR6 = AR5;
        F6 = 1.15_f;
        comes_near();
        process_sleep(16, 0x0044ADC0u, 1);
        return;
    case 1:
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FF20Cu);
        process_call(changes_to, 0x0044ADC0u, 2);
        return;
    default: do_script(0x004E4418u);
    }
}
PORT(0044af00) {
    R0 = 2;
    first_speaks();
    if (LEAVE) return;
    R0 = 49;
    scene_sound();
    if (LEAVE) return;
    R0 = 47;
    scene_sound();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)(R0 = (uint32_t)OBJECT(AR6)->frame + 1);
    do_script(0x004E4428u);
}
PORT(0044af70) { script(0x004E4438u); }
static void woman_higher(ref which) {              /* a tenth, if the first one is */
    first_body();
    if (!R0) OBJECT(which)->position.y = F0 = OBJECT(which)->position.y - 0.1_f;
}
#define TURNS_HIM 0x0044AF80u
PORT(0044af80) {
    switch (step_now()) {
    case 0:
        OBJECT(AR6)->animation = REF(0x004FF20Cu);
        OBJECT(AR6)->frame = (int32_t)(R0 = 124);
        R5 = 364;
        process_call(play_until, TURNS_HIM, 1);
        return;
    case 1:
        if (LEAVE) return;
        sound_1_or_2();
        if (LEAVE) return;
        shake(R4 = 5);
        woman_higher(AR4);
        OBJECT(AR6)->frame = (int32_t)(R0 = 365);
        R5 = 393;
        process_call(play_until, TURNS_HIM, 2);
        return;
    default:
        sound_1_or_2();
        if (!LEAVE) falls_down(7, 0x004E4450u);
    }
}

/* The one who is torn. */
PORT(0044b130) {
    if (gets_ready(0x0044B130u, REF(0x004FF218u))) do_script(0x004E4468u);
}
PORT(0044b2b0) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 71);
    do_script(0x004E4478u);
}
PORT(0044b2e0) { sound_then(0, 41, 0x004E4490u); }
PORT(0044b310) {
    switch (step_now()) {
    case 0:
        R0 = 42;
        scene_sound();
        if (LEAVE) return;
        OBJECT(AR6)->animation = REF(0x004FF218u);
        OBJECT(AR6)->frame = (int32_t)(R0 = 124);
        R5 = 145;
        process_call(play_until, 0x0044B310u, 1);
        return;
    case 1:
        OBJECT(AR6)->frame = (int32_t)(R0 = 145);
        R0 = 43;
        scene_sound();
        if (LEAVE) return;
        R5 = 161;
        process_call(play_until, 0x0044B310u, 2);
        return;
    default:
        part_withdraws_with(3);
        two_again();
        process_start_as_this(0x0044B4F0u);
        do_script(0x004E44A0u);
    }
}
PORT(0044b4f0) {
    if (!upper_half(0)) return;
    process_start_as_this(0x0044B6D0u);            /* it bleeds as in one of the first fatalities (fatalities.cpp) */
    no_legs();
    do_script(0x004E44B0u);
}
PORT(0044b650) {
    woman_higher(AR6);
    OBJECT(AR6)->frame = (int32_t)(R0 = 203);
    do_script(0x004E44C0u);
}
PORT(0044b6a0) { sound_then(0, 18, 0x004E44D0u); }
