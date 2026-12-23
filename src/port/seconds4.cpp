/* The second fatalities of Jax and Quan Chi: they tear off a limb and beat him with it. What they share with the others is
 * in second_fatalities.cpp and scenes.cpp, and seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3, LEFT_LEG = 12 };        /* parts */
enum { IN_HAND = 7 };                              /* of the process's own words: the limb */

/* ---- a limb as an object of its own ----------------------------------------------------------------------------------- */

/* It is made of copies of his parts. A joint is a part without a mesh. AR3 is the object, and AR2 the part a copy was made
 * from. Wherever something is missing, zero is set, and that is all there is. */
#define NO_MESH REF(0x004EA8F8u)

static void limb_begun(void) {
    ref ar0 = AR0;
    AR1 = NO_MESH;
    object_from_model();
    if (LEAVE) return;
    AR3 = AR0;
    AR0 = ar0;
}
PORT(0044d050) { limb_begun(); }
static void limb_flags(uint32_t flags) {           /* of the part AR0 */
    PART(AR0)->flags = R0 = (PART(AR0)->flags & 0xF0FFFFFFu) | flags;
}
PORT(0044cfd0) {
    uint32_t r2 = stack_pop();
    PART(AR0)->flags = R0 = (PART(AR0)->flags & 0xF0FFFFFFu) | R2;
    R2 = r2;
}
enum { FIRST_PART = 0x09000000 | ANIMATED, SECOND_PART = 0x0A000000 | ANIMATED, THIRD_PART = 0x0B000000 | ANIMATED };
PORT(0044cf40) { limb_flags(FIRST_PART); }
PORT(0044cf70) { limb_flags(SECOND_PART); }
PORT(0044cfa0) { limb_flags(THIRD_PART); }
static void at_origin(void) {
    PART(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
    PART(AR0)->number = R0 = 0;
    set_flag(ZERO, 0);
}
static void part_copied(void) {                    /* number R0 of AR6 */
    ref ar1 = AR1;
    AR0 = part_with(AR6, R0);
    AR2 = AR0;
    AR1 = VIEW(struct part, AR0)->mesh;
    part_from_mesh(AR1);
    if (!(FLAGS & ZERO)) at_origin();
    AR1 = ar1;
}
PORT(0044d0b0) { part_copied(); }
static void opposite(void) {                       /* the part AR0 goes as far as AR4 does, the other way */
    ref ar1 = AR1;
    AR1 = AR4;
    place_as(-1.0_f);
    AR1 = ar1;
}
PORT(0044d1d0) { opposite(); }
static void onto_limb(void) {                      /* AR0 hangs from AR1 */
    ref ar6 = AR6;
    AR6 = AR3;
    part_attach();
    AR6 = ar6;
}
PORT(0044d220) { onto_limb(); }
static void stump_made(void) {                     /* what can be seen where it was. Some have nothing there */
    ref ar1 = AR1;
    first_on_list(REF(0x004EAB28u));
    if (FLAGS & ZERO) {
        part_create();
    } else {
        AR1 = REF(0x0050F744u);
        part_from_mesh(AR1);
    }
    if (!(FLAGS & ZERO)) at_origin();
    AR1 = ar1;
}
PORT(0044d270) { stump_made(); }

struct limb { uint8_t outer, half_way, inner, outer_as, joint_as, stump; };
static void limb_made(const struct limb *of) {
    limb_begun();
    if (LEAVE || FLAGS & ZERO) return;
    AR0 = OBJECT(AR3)->parts;
    PART(AR0)->number = 1;
    limb_flags(FIRST_PART);
    R0 = of->outer;
    part_copied();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = of->outer_as;
    limb_flags(SECOND_PART);
    AR1 = OBJECT(AR3)->parts;
    onto_limb();

    AR1 = OBJECT(AR3)->parts;
    R0 = of->half_way;
    AR4 = AR2;
    part_copied();
    if (FLAGS & ZERO) return;
    opposite();
    onto_limb();
    AR1 = AR0;
    part_create();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = of->joint_as;
    limb_flags(THIRD_PART);
    onto_limb();
    AR1 = AR0;
    R0 = of->inner;
    AR4 = AR2;
    part_copied();
    if (FLAGS & ZERO) return;
    opposite();
    onto_limb();
    if (of->stump) {
        AR1 = AR0;
        stump_made();
        if (FLAGS & ZERO) return;
        PART(AR0)->number = of->stump;
        PART(AR0)->angles.x = F0 = HALF_TURN;
        onto_limb();
    }
    AR0 = AR3;
    AR6 = AR0;
    if (object_number_parts(AR0)) object_add_motions(AR0);
}
static const struct limb left_arm = {9, 7, 5, 2, 3, 4}, right_arm = {10, 8, 6, 2, 3, 4}, left_leg = {16, 14, 12, 3, 2, 0};
PORT(0044a580) { limb_made(&left_arm); }
PORT(0044a7e0) { limb_made(&right_arm); }
PORT(0044cd40) { limb_made(&left_leg); }

/* It lies in the winner's hand: AR6 is the limb. */
static void into_his_hand(uint32_t bleeds, uint32_t then) {
    const struct object *winner = OBJECT(AR5);
    OBJECT(AR6)->position = winner->position;
    F0 = winner->position.z;
    stack_push(AR4);
    AR4 = AR6;
    turned_like(AR4, AR5);
    AR4 = stack_pop();
    object_show_world(AR0);
    if (LEAVE) return;
    two_again();
    process_start_as_this(bleeds);
    do_script(then);
}
static void slowly_from(uint32_t part, uint32_t towards_part, void (*drop)(void)) {
    R0 = part;
    R3 = towards_part;
    drop();
}
/* A part of him that has withdrawn is out of sight: the drops come from ten metres below it instead. */
static void from_shoulder(uint32_t part, uint32_t towards_part, void (*drop)(void)) {
    AR6 = AR4;
    motions_start_over();
    motion_with(R0 = part);
    MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | PLACED;
    MOTION(AR1)->point.y = F0 = 10.0_f;
    parts_find_places();
    if (!LEAVE) slowly_from(part, towards_part, drop);
}

/* ---- Jax: both arms ------------------------------------------------------------------------------------------------------ */

PORT(0044aa40) {                            /* the camera */
    switch (step_now()) {
    case 0:
        keep_two();
        process_start_as_this(0x0044AC10u);
        process_sleep(1, 0x0044AA40u, 1);
        return;
    case 1: camera_along(REF(0x004E48D8u), 0.032_f, 0x0044AA40u, 2); return;
    case 2: process_sleep(1, 0x0044AA40u, 3); return;
    case 3: camera_along(REF(0x004E4940u), 0.014_f, 0x0044AA40u, 4); return;
    default: ends();
    }
}
PORT(0044ac10) {
    switch (step_now()) {
    case 0:
        keep_two();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(-0.6_f, -1.05_f);
        F2 = 0.9_f;
        place_on_line_too();
        F6 = F1;
        F7 = F2;
        AR6 = AR0;
        process_sleep(187, 0x0044AC10u, 1);
        return;
    case 1:
        AR1 = AR7 + offsetof(struct process, local[3]) / 4;
        *VECTOR(AR1) = vector{F6, F0 = -0.75_f, F7};
        F2 = 0.0_f;
        F1 = 0.01_f;
        thrown_to();
        R1 = (uint32_t)fixed_whole(F1);
        process_sleep(R1, 0x0044AC10u, 2);
        return;
    default:
        OBJECT(AR6)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        ends();
    }
}
static void comes_and_changes(uint32_t routine, uint32_t step, uint32_t camera, uint32_t other) {
    if (step) return;
    process_start_as_this(camera);
    process_start_as_this(other);
    hangings_rise();
    if (LEAVE) return;
    F6 = 1.1_f;
    AR6 = AR5;
    comes_near();
    process_sleep(16, routine, 1);
}
PORT(00449510) {
    uint32_t step = step_now();
    switch (step) {
    case 0: comes_and_changes(0x00449510u, step, 0x0044AA40u, 0x00449720u); return;
    case 1:
        R0 = 48;
        scene_sound();
        if (LEAVE) return;
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FEF6Cu);
        process_call(changes_to, 0x00449510u, 2);
        return;
    default:
        AR6 = AR5;
        do_script(0x004E4378u);
    }
}
PORT(00449670) {
    if (step_now()) {
        do_script(0x004E4388u);
        return;
    }
    AR4 = REF(0x004FF230u);
    F6 = 0.05_f;
    process_call(changes_on_ground_by, 0x00449670u, 1);
}

/* The one who loses them. */
PORT(00449720) {
    if (!gets_ready(0x00449720u, REF(0x004FE6FCu))) return;
    first_on_list(REF(0x004EAAF0u));
    if (FLAGS & ZERO) {
        do_script(0x004E4398u);
        if (LEAVE) return;
    }
    do_script(0x004E43A8u);
}
PORT(004498e0) { sound_then(50, 41, 0x004E43B8u); }
PORT(00449920) {
    process_start_as_this(0x00449B50u);
    process_start_as_this(0x004745D0u);
    R0 = 0;
    scene_sound();
    if (LEAVE) return;
    R0 = 8;
    first_speaks();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)(R0 = 79);
    do_script(0x004E43C8u);
}
#define SECOND_ARM 0x00449990u
PORT(00449990) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x0044A0D0u);
        R0 = 0;
        scene_sound();
        if (LEAVE) return;
        R0 = 12;
        first_speaks();
        if (LEAVE) return;
        OBJECT(AR6)->frame = (int32_t)(R0 = 129);
        R5 = 305;
        process_call(play_until, SECOND_ARM, 1);
        return;
    case 1:
        OBJECT(AR6)->frame = (int32_t)(R0 = 306);
        R0 = 18;
        scene_sound();
        if (LEAVE) return;
        shake(R4 = 5);
        R5 = 375;
        process_call(play_until, SECOND_ARM, 2);
        return;
    default:
        OBJECT(AR6)->frame = (int32_t)(R0 = 376);
        sound_1_or_2();
        if (!LEAVE) falls_down(5, 0x004E43D8u);
    }
}

/* The arms themselves. */
static void arm_comes_off(uint32_t part, const struct limb *of, uint32_t bleeds, uint32_t then) {
    keep_two();
    AR6 = SELF->local[FIRST];
    part_hides_with(part);
    AR1 = part_with(AR6, R0 = part);
    stump_made();
    part_attach();
    limb_made(of);
    if (!LEAVE) into_his_hand(bleeds, then);
}
PORT(00449b50) { arm_comes_off(5, &left_arm, 0x00449D80u, 0x004E43E8u); }
PORT(0044a0d0) { arm_comes_off(6, &right_arm, 0x0044A280u, 0x004E4408u); }
PORT(00449cf0) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 146);
    R0 = 23;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 7);
    do_script(0x004E43F8u);
}
PORT(00449d40) {
    R0 = 23;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 7);
    ends();
}
PORT(0044a270) {
    ends();
}

/* His shoulders bleed, and the arms if those are the kind that does. */
static void left_shoulder(void) { from_shoulder(7, 5, drop_slowly_between); }
static void right_shoulder(void) { from_shoulder(8, 6, small_drop_slowly_between); }
PORT(00449ff0) { left_shoulder(); }
PORT(0044a4f0) { right_shoulder(); }
static void arm_drips(void) {
    AR6 = SELF->local[IN_HAND];
    if (places()) slowly_from(3, 4, drop_slowly_between);
}
PORT(0044a080) { arm_drips(); }
struct shoulder { uint32_t routine, times; void (*bleeds)(void); uint8_t upper, part; };
static void shoulder_bleeds(const struct shoulder *of) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        keep_two();
        SELF->local[IN_HAND] = AR6;
        AR5 = of->times;
        break;
    case 1:
        stack_push(AR5);
        first_on_list(REF(0x004EAB40u));
        if (!(FLAGS & ZERO)) {
            arm_drips();
            if (LEAVE) return;
        }
        AR5 = stack_pop();
        process_sleep(2, of->routine, 2);
        return;
    case 2:
        if ((int32_t)--AR5 >= 0) {
            step = 0;
            break;
        }
        first_on_list(REF(0x004EAB40u));
        if (!(FLAGS & ZERO)) {
            AR6 = SELF->local[IN_HAND];
            motion_with(R0 = 4);
            pool_under();
            if (LEAVE) return;
        }
        AR5 = 41;
        break;
    default:
        if ((int32_t)--AR5 >= 0) {
            break;
        }
        AR6 = SELF->local[FIRST];
        part_withdraws_with(of->upper);
        motion_with(R0 = of->part);
        pool_under();
        if (!LEAVE) ends();
        return;
    }
    stack_push(AR5);
    of->bleeds();
    if (LEAVE) return;
    AR5 = stack_pop();
    if (step) process_sleep(3, of->routine, 3);
    else process_sleep(1, of->routine, 1);
}
PORT(00449d80) {
    static const struct shoulder left = {0x00449D80u, 58, left_shoulder, 7, 5};
    shoulder_bleeds(&left);
}
PORT(0044a280) {
    static const struct shoulder right = {0x0044A280u, 41, right_shoulder, 8, 6};
    shoulder_bleeds(&right);
}

/* ---- Quan Chi: a leg ------------------------------------------------------------------------------------------------------ */

PORT(0044c750) {                            /* the camera */
    switch (step_now()) {
    case 0:
        process_start_as_this(0x0044C920u);
        process_sleep(1, 0x0044C750u, 1);
        return;
    case 1:
        keep_two();
        camera_along(REF(0x004E4A68u), 0.05_f, 0x0044C750u, 2);
        return;
    case 2: process_sleep(45, 0x0044C750u, 3); return;
    case 3: camera_along(REF(0x004E4AC0u), 0.05_f, 0x0044C750u, 4); return;
    default: ends();
    }
}
PORT(0044c920) {
    switch (step_now()) {
    case 0:
        keep_two();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.0_f, -1.25_f);
        process_sleep(205, 0x0044C920u, 1);
        return;
    case 1:
        AR6 = AR4;
        if (!places()) return;
        motion_with(R0 = HEAD);
        F4 = MOTION(AR1)->place.x;
        F1 = -1.0_f;
        F2 = MOTION(AR1)->place.z;
        R3 = 60;
        AR6 = look_at;
        process_call(gets_there, 0x0044C920u, 2);
        return;
    default: ends();
    }
}
PORT(0044bd20) {
    uint32_t step = step_now();
    switch (step) {
    case 0: comes_and_changes(0x0044BD20u, step, 0x0044BFB0u, 0x0044C750u); return;
    case 1:
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FF11Cu);
        process_call(changes_to, 0x0044BD20u, 2);
        return;
    default:
        AR6 = AR5;
        do_script(0x004E44E0u);
    }
}
PORT(0044be60) {
    R0 = 5;
    first_speaks();
    if (!LEAVE) do_script(0x004E44F0u);
}
PORT(0044be90) {
    process_start_as_this(0x0044C140u);
    do_script(0x004E4500u);
}
static void hits_him(uint32_t how, uint32_t then) {
    sound_1_or_2();
    if (LEAVE) return;
    shake(R4 = how);
    R0 = 3;
    first_speaks();
    if (!LEAVE) do_script(then);
}
PORT(0044beb0) { hits_him(5, 0x004E4510u); }
PORT(0044bf00) { hits_him(7, 0x004E4520u); }
PORT(0044bf50) { script(0x004E4530u); }
PORT(0044bf60) { hits_him(7, 0x004E4540u); }
PORT(0044bfb0) {
    if (gets_ready(0x0044BFB0u, REF(0x004FF14Cu))) do_script(0x004E4550u);
}
PORT(0044c140) {
    keep_two();
    R0 = 0;
    scene_sound();
    if (LEAVE) return;
    R0 = 8;
    first_speaks();
    if (LEAVE) return;
    AR6 = AR4;
    part_hides_with(LEFT_LEG);
    limb_made(&left_leg);
    if (!LEAVE) into_his_hand(0x0044C2D0u, 0x004E4568u);
}
static void leg_drips(void) {
    AR6 = SELF->local[IN_HAND];
    motions_start_over();
    part_and_motion_with(R0 = 2);
    AR0 = VIEW(struct part, AR0)->children.last;
    MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | PLACED;
    MOTION(AR1)->point = VIEW(struct part, AR0)->position;
    F0 = VIEW(struct part, AR0)->position.z;
    parts_find_places();
    if (!LEAVE) slowly_from(3, 2, small_drop_slowly_between);
}
PORT(0044c420) { leg_drips(); }
static void hip_drips(void) {                 /* unless it is on the ground */
    AR6 = SELF->local[FIRST];
    if (!places()) return;
    motion_with(R0 = LEFT_LEG);
    F0 = MOTION(AR1)->place.y;
    if (!(F0 > -0.19_f)) slowly_from(3, LEFT_LEG, drop_slowly_between);
}
PORT(0044c520) { hip_drips(); }
PORT(0044c2d0) {
    uint32_t step = step_now();
    if (step == 1) {
        not_busy();
        if (FLAGS & ZERO) {
            leg_drips();
            if (LEAVE) return;
        }
        process_sleep(1, 0x0044C2D0u, 2);
        return;
    }
    if (!step) {
        keep_two();
        SELF->local[IN_HAND] = AR6;
        process_start_as_this(0x004745D0u);
        process_start_as_this(0x0044C5A0u);
    }
    not_busy();
    if (FLAGS & ZERO || random_chance(R0 = 300)) {
        leg_drips();
        if (LEAVE) return;
        hip_drips();
        if (LEAVE) return;
    }
    process_sleep(1, 0x0044C2D0u, 1);
}
PORT(0044c5a0) {                           /* and there is a pool where he lies */
    switch (step_now()) {
    case 0:
        keep_two();
        SELF->local[IN_HAND] = AR6;
        process_sleep(10, 0x0044C5A0u, 1);
        return;
    case 1:
        AR6 = SELF->local[FIRST];
        if (!places()) return;
        slowly_from(3, LEFT_LEG, pool_drop_between);
        if (!LEAVE) process_sleep(138, 0x0044C5A0u, 2);
        return;
    default:
        AR6 = SELF->local[FIRST];
        motions_start_over();
        motion_with(R0 = LEFT_LEG);
        MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | PLACED;
        MOTION(AR1)->point.y = F0 = 0.25_f;
        parts_find_places();
        if (LEAVE) return;
        motion_with(R0 = LEFT_LEG);
        pool_under();
        if (!LEAVE) ends();
    }
}
