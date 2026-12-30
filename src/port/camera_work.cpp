/* Where the camera goes on its own: how it follows the two of a match, how it flies to a place, the views before a match
 * and in a finishing move, and the curves it runs along in a scene. camera.cpp has what these are made of.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "camera.h"
#include "effects.h"
#include "extras.h"
#include "scenes.h"

enum { ARROW = REF(0x004EA8F8u) };                       /* a model that is never shown: an object to look at */

/* ---- a flight ------------------------------------------------------------------------------------------------------- */

/* For process_call: from where it is to the goal of the running process, in its frames. It gathers speed and slows down
 * again as lists of numbers say: how many there are, how much they count for together, and then each. */
#define FLIES 0x00432100u
static void flight_speeds(uint32_t speeds, uint32_t turns) {
    AR0 = AR6 + offsetof(struct object, velocity) / 4;
    AR1 = AR7 + offsetof(struct process, goal_velocity) / 4;
    R0 = *VIEW(uint32_t, AR4++);
    vector_scale();
    AR0 = AR6 + offsetof(struct object, spin) / 4;
    AR1 = AR7 + offsetof(struct process, goal_spin) / 4;
    R0 = *VIEW(uint32_t, AR5++);
    vector_scale();
    process_sleep(1, speeds, turns);
}
void camera_flies(void) {
    struct process *self = SELF;
    uint32_t step = step_now();
    switch (step) {
    case 0: {
        int32_t frames = (int32_t)(R0 = self->frames - 1);
        ref faster, slower;
        if (frames > 59) faster = REF(0x004E1AE0u), slower = REF(0x004E1B38u);
        else if (frames > 24) faster = REF(0x004E1B90u), slower = REF(0x004E1BC0u);
        else if (frames > 9) faster = REF(0x004E1BF0u), slower = REF(0x004E1C08u);
        else faster = slower = REF(0x004E1C20u);
        self->starts = self->starts_turning = faster;
        self->stops = self->stops_turning = slower;
        AR0 = scratch_a;
        AR1 = AR7 + offsetof(struct process, goal) / 4;
        AR2 = AR6 + offsetof(struct object, position) / 4;
        vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
        AR1 = AR0;
        AR0 = AR7 + offsetof(struct process, goal_velocity) / 4;
        AR2 = self->starts;
        AR3 = self->stops;
        R0 = self->frames - 1;
        speeds_between();
        AR0 = AR7 + offsetof(struct process, goal_angles) / 4;
        angles_wrap();
        AR1 = AR0;
        AR0 = scratch_a;
        AR2 = AR6 + offsetof(struct object, angles) / 4;
        angles_between(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
        AR1 = AR0;
        AR0 = AR7 + offsetof(struct process, goal_spin) / 4;
        AR2 = self->starts_turning;
        AR3 = self->stops_turning;
        R0 = self->frames - 1;
        speeds_between();
        R5 = self->frames - 1;
        AR4 = self->starts;
        AR5 = self->starts_turning;
        R4 = *VIEW(uint32_t, AR4);
        R5 = R5 - *VIEW(uint32_t, AR4);
        AR4 += 2;
        AR5 += 2;
        break;
    }
    case 1:
        if ((int32_t)--R4 > 0) {
            break;
        }
        OBJECT(AR6)->velocity = self->goal_velocity;
        OBJECT(AR6)->spin = self->goal_spin;
        F0 = self->goal_spin.z;
        AR4 = self->stops;
        AR5 = self->stops_turning;
        R4 = *VIEW(uint32_t, AR4);
        AR2 = R5 - R4;
        process_sleep(AR2, FLIES, 2);
        return;
    case 2:
        AR4 += 2;
        AR5 += 2;
        break;
    case 3:
        if ((int32_t)--R4 > 0) {
            break;
        }
        process_sleep(1, FLIES, 4);
        return;
    default:
        camera_arrive(AR6);
        process_return();
        return;
    }
    flight_speeds(FLIES, step < 2 ? 1 : 3);
}
PORT(00432100) { camera_flies(); }

/* ---- a match: it keeps both in the picture ------------------------------------------------------------------------------- */

static void follows(void);
static void slows(void) {
    struct object *o = OBJECT(AR6);
    F0 = 0.85_f;
    F1 = o->velocity.x * F0;
    F2 = o->velocity.z * F0;
    F3 = o->spin.y * 0.6_f;
    o->velocity.x = F1;
    o->velocity.z = F2;
    o->spin.y = F3;
    follows();
}
PORT(0042fa00) { slows(); }
static void backs_off(void) {
    camera_drift();
    follows();
}
PORT(0042fb70) { backs_off(); }
PORT(0042fb90) { backs_off(); }
static void too_near(void) {
    if (!step_now()) {
        camera_drift();
        process_sleep(1, 0x0042FAC0u, 1);
        return;
    }
    far_from_middle(AR6);
    if (!(48.0_f > F4)) {
        OBJECT(AR6)->velocity.x = F0 = 0.0_f;
        OBJECT(AR6)->velocity.z = 0.0_f;
    }
    follows();
}
PORT(0042fac0) { too_near(); }
/* The object AR0 is R3 off the middle of the picture, and R2 is how far it may be. */
static void one_leaves(void) {
    F2 = F2 - 0.04_f;
    if (F3 > F2) {
        backs_off();
        return;
    }
    camera_catch_up();
    follows();
}
PORT(0042fc30) { one_leaves(); }
/* The fighter AR0 does not count at present (bit 40 of his state): only the other one matters. */
static void without_him(void) {
    R0 = VIEW(struct object, AR0)->state;
    TESTED = R0 & 0x40;
    if (!(R0 & 0x40)) return;
    AR1 = AR0;
    AR0 = AR1 == fighter_1 ? fighter_2 : fighter_1;
    off_centre(AR0);
    F3 = 0.0_f;
    F2 = 0.3_f;
    if (F0 > F2) one_leaves();
    else slows();
}
PORT(0042fbb0) { without_him(); }

static void from_anywhere(void);
/* It has got too far round: it catches up with the two until the angle is steady for ten frames, and then flies there. */
#define COMES_ROUND 0x004301D0u
static void comes_round(void) {
    uint32_t step = step_now();
    if (step > 1) {
        from_anywhere();
        return;
    }
    if (!step) {
        R5 = 10;
        camera_off_aim();
    } else {
        uint32_t left = R5;
        both_off_centre();
        AR0 = fighter_1;
        if (F0 > F2) camera_catch_up();
        both_off_centre();
        AR0 = fighter_2;
        if (F1 > F2) camera_catch_up();
        R5 = left;
        camera_height();
        camera_off_aim();
        F1 = F3 - F7;
        if (0.0_f > F1) F1 = -F1;
        F2 = 0.003_f;
        if (F1 > F2) R5 = 10;
        if (!--R5) {
            camera_aim();
            struct process *self = SELF;
            self->goal_angles.y = F0;
            self->goal.x = F4;
            self->goal.z = F5;
            self->goal.y = F4 = -1.5_f;
            self->goal_angles.x = self->goal_angles.z = 0.0_f;
            self->frames = R0 = 40;
            process_call(camera_flies, COMES_ROUND, 2);
            return;
        }
    }
    F7 = F3;
    process_sleep(1, COMES_ROUND, 1);
}
PORT(004301d0) { comes_round(); }

#define FOLLOWS 0x0042F890u
static void follows(void) {
    if (!step_now()) {
        process_sleep(1, FOLLOWS, 1);
        return;
    }
    camera_height();
    AR0 = fighter_1;
    without_him();
    if (LEAVE) {
        return;
    }
    AR0 = fighter_2;
    without_him();
    if (LEAVE) return;
    both_off_centre();
    camera_off_aim();
    if (F3 > 0.04_f) {
        comes_round();
        return;
    }
    far_from_middle(AR6);
    if (48.0_f > F4) {
        too_near();
        return;
    }
    if (!(55.0_f > F4)) {                           /* far enough away to come nearer (guess), if both are well inside */
        F3 = F2 - 0.1_f;
        if (F3 > F0 || F3 > F1) {
            backs_off();
            return;
        }
    }
    if (F2 > F0) {
        if (F2 > F1) {
            slows();
            return;
        }
        if (F0 > F2) {
            backs_off();
            return;
        }
        AR0 = fighter_2;
        F3 = F0;
        one_leaves();
        return;
    }
    if (F1 > F2) {
        backs_off();
        return;
    }
    F3 = F1;
    one_leaves();
}
PORT(0042f890) { follows(); }

static void film(void);
static void film_begins(void) {
    film_over = 0;
    film();
}
PORT(0042f830) { film_begins(); }
static void from_anywhere(void) {
    R0 = game_phase;
    if (R0 == 2) {
        film_begins();
        return;
    }
    AR6 = the_camera;
    camera_aim();
    SELF->number[13] = F0;
    follows();
}
PORT(0042f840) { from_anywhere(); }

/* ---- before a match -------------------------------------------------------------------------------------------------------- */

static void camera_halts(void) {
    OBJECT(AR6)->spin = OBJECT(AR6)->velocity = vector{0, 0, 0};
    R0 = 0;
}
PORT(00431350) { camera_halts(); }
static void camera_to(uint32_t place) {            /* three words at that address */
    AR6 = the_camera;
    AR0 = REF(place);
    OBJECT(AR6)->position = *VIEW(struct vector, AR0);
    AR0 += 3;
    F0 = OBJECT(AR6)->position.z;
}
PORT(004313c0) { camera_to(c->argument[0]); }
static void camera_turned(uint32_t angles) {
    AR6 = the_camera;
    AR0 = REF(angles);
    OBJECT(AR6)->angles = *VIEW(struct vector, AR0);
    AR0 += 3;
    F0 = OBJECT(AR6)->angles.z;
}
PORT(00431440) { camera_turned(c->argument[0]); }

PORT(004304a0) {                            /* the match begins */
    GLOBAL(uint32_t, 0x0053834Cu) = R0 = 1;
    AR6 = the_camera;
    OBJECT(AR6)->angles.y = F0 = 0.0_f;
    from_anywhere();
}
static void at_the_front(void) {
    camera_to(0x004E1910u);
    from_anywhere();
}
PORT(00430550) { at_the_front(); }
/* The arena's own view first. Where the camera goes on after it is on top of the arcade's stack. */
static void arena_first(void) {
    plays_in_pairs();
    if (FLAGS & CARRY) {
        TESTED = stack_pop();
        at_the_front();
        return;
    }
    AR2 = stack_pop();
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = AR2;
    SELF->stack = ++AR0;
    port_go_on(AR1);
}
PORT(004304d0) { arena_first(); }
PORT(00430420) {
    SELF->id = R0 = 18;
    camera_reset();
    eye_height();
    R0 = arena_listed((uint32_t)the_arena);
    AR1 = R0 + REF(0x004E1A30u);
    AR1 = *VIEW(uint32_t, AR1);
    stack_push(0x004304A0u);
    arena_first();
}

/* Along a curve. */
PORT(00430570) {
    uint32_t step = step_now();
    if (!step) {
        AR1 = REF(0x004E1AC8u);
        object_from_model();
        if (LEAVE) return;
        object_show_world(AR0);
        if (LEAVE) return;
        struct object *o = OBJECT(AR0);
        o->kind = R0 = 91;
        SELF->local[11] = AR0;
        o->angles.x = 0.0_f;
        o->angles.z = 0.0_f;
        o->position.x = 0.0_f;
        o->position.z = 0.0_f;
        o->angles.y = 4.712389_f;
        o->position.y = F0 = -1.5_f;
        AR4 = SELF->local[11];
        AR5 = REF(0x004E1A60u);
        look_at = AR4;
        camera_to(0x004E1920u);
        camera_turned(0x004E1930u);
        process_sleep(16, 0x00430570u, 1);
        return;
    }
    if (step == 1) {
        R4 = 0;
        F7 = 0.085_f;
        process_call(curve_looking, 0x00430570u, 2);
        return;
    }
    object_free(AR0 = SELF->local[11]);
    from_anywhere();
}
PORT(00430740) {                            /* it draws back */
    uint32_t step = step_now();
    if (!step) {
        AR6 = the_camera;
        camera_to(0x004E19B0u);
        process_sleep(8, 0x00430740u, 1);
        return;
    }
    if (step > 1) {
        process_return();
        return;
    }
    AR6 = the_camera;
    struct process *self = SELF;
    self->goal_angles = vector{0, 0, 0};
    F4 = 0.0_f;
    F5 = -7.05_f;
    self->goal.x = F4;
    self->goal.z = F5;
    self->goal.y = F0 = -1.5_f;
    self->frames = R0 = 100;
    process_call(camera_flies, 0x00430740u, 2);
}
/* It was to look at the first fighter. What comes of it is thrown away. */
static void looks_ahead(void) {
    AR5 = fighter_1;
    AR6 = the_camera;
    struct object *eye = OBJECT(AR6);
    const struct object *he = VIEW(struct object, AR5);
    F2 = he->position.z - eye->position.z;
    F3 = he->position.y - eye->position.y;
    direction_of(F2, F3);
    F2 = he->position.z - eye->position.z;
    F3 = he->position.x - eye->position.x;
    direction_of(F2, F3);
    F4 = 0.0_f;
    eye->angles = vector{0, 0, 0};
}
PORT(00430890) { looks_ahead(); }
#define RUSHES_IN 0x00430990u
PORT(00430990) {                             /* faster and faster towards the first fighter, and then slower */
    fixed d;
    switch (step_now()) {
    case 0:
        camera_to(0x004E19C0u);
        looks_ahead();
        F7 = OBJECT(AR6)->velocity.z;
        break;
    case 1:
        if (1.0_f > F7) {
            break;
        }
        OBJECT(AR6)->velocity.z = F7 = 1.0_f;
        AR5 = fighter_1;
        process_sleep(1, RUSHES_IN, 2);
        return;
    case 2:
        F0 = VIEW(struct object, AR5)->position.z;
        d = OBJECT(AR6)->position.z - F0;
        F1 = 0.0_f > d ? -d : d;
        if (F1 > 18.0_f) {
            process_sleep(1, RUSHES_IN, 2);
            return;
        }
        F6 = 0.052_f;
        F7 = 0.08_f;
        process_sleep(1, RUSHES_IN, 3);
        return;
    case 3:
        F0 = OBJECT(AR6)->velocity.z;
        OBJECT(AR6)->velocity.z = F1 = F0 - F6;
        if (F1 > F7) {
            process_sleep(1, RUSHES_IN, 3);
            return;
        }
        OBJECT(AR6)->velocity.z = F7;
        process_sleep(1, RUSHES_IN, 4);
        return;
    default:
        F0 = VIEW(struct object, AR5)->position.z;
        d = OBJECT(AR6)->position.z - F0;
        F1 = 0.0_f > d ? -d : d;
        if (F1 > 7.0_f) {
            process_sleep(1, RUSHES_IN, 4);
            return;
        }
        OBJECT(AR6)->velocity.z = F0 = 0.0_f;
        process_return();
        return;
    }
    OBJECT(AR6)->velocity.z = F7 = F7 + 0.03_f;
    process_sleep(1, RUSHES_IN, 1);
}
#define GOES_ROUND 0x00430BC0u
PORT(00430bc0) {                             /* a quarter of the way round, from the side */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        F7 = QUARTER_TURN;
        camera_circle();
        process_sleep(22, GOES_ROUND, 1);
        return;
    case 1:
        F6 = 0.01_f;
        step = 2;
        break;
    case 2:
        F6 = F6 * 1.08_f;
        if (F6 > 0.06_f) F6 = 0.06_f;
        if (!(F7 > 0.78571_f)) step = 3;
        break;
    default:
        step = 3;
        F6 = F6 * 0.92_f;
        if (0.009_f > F6) F6 = 0.009_f;
        if (F7 > 0.0_f) {
            break;
        }
        process_return();
        return;
    }
    F7 = F7 - F6;
    camera_circle();
    process_sleep(1, GOES_ROUND, step);
}

/* ---- in a finishing move ------------------------------------------------------------------------------------------------------ */

/* One of the views in the list at 0x00540108, by the number R5: for R7 see view_choose. */
static void view_by_number(void) {
    AR0 = R5 + REF(0x00540108u);
    AR0 = *VIEW(ref, AR0);
    view_choose();
}
void view_numbered(void) { view_by_number(); }
PORT(00431640) { view_numbered(); }
static void view_of(void) {                        /* of the fighter AR4 */
    camera_halts();
    F7 = 1.0_f;
    R0 = VIEW(struct object, AR4)->flags;
    TESTED = R0 & MIRRORED;
    if (R0 & MIRRORED) F7 = -1.0_f;
    view_by_number();
}
PORT(00431670) {                              /* at once, and for good */
    view_of();
    camera_arrive(AR6);
    wait_forever();
}
#define SHOWS 0x00431700u
PORT(00431700) {                            /* there and back again */
    struct process *self = SELF;
    switch (step_now()) {
    case 0:
        view_of();
        process_call(camera_flies, SHOWS, 1);
        return;
    case 1:
        AR2 = self->local[18];
        process_sleep(AR2, SHOWS, 2);
        return;
    case 2:
        AR6 = the_camera;
        self->goal_angles.x = 0.0_f;
        self->goal_angles.z = 0.0_f;
        camera_aim();
        self->goal_angles.y = F0;
        self->goal.x = F4;
        self->goal.z = F5;
        self->goal.y = -1.5_f;
        self->frames = R0 = 40;
        process_call(camera_flies, SHOWS, 3);
        return;
    default:
        from_anywhere();
    }
}
PORT(004313a0) { camera_halts(); wait_forever(); }

static void angle_place(void) {                    /* of the angle R7 */
    F2 = F7 + QUARTER_TURN;
    sine_of(F2);
    F1 = F0;
    cosine_of(F2);
}
PORT(00431d90) { angle_place(); }
static void round_object(void) {                   /* AR4, R3 away */
    angle_place();
    F0 = F0 * F3;
    F1 = F3 * F1;
    F2 = VIEW(struct object, AR4)->position.x + F0;
    OBJECT(AR6)->position.x = F2;
    F2 = VIEW(struct object, AR4)->position.z;
    F2 = F1 + F2;
    OBJECT(AR6)->position.z = F2;
    OBJECT(AR6)->angles.y = F0 = HALF_TURN - F7;
}
PORT(00431dc0) { round_object(); }
static void circles(void) {                   /* once round the object AR4, rising */
    if (!step_now()) {
        F7 = HALF_TURN;
    } else {
        F0 = -0.01_f;
        F1 = OBJECT(AR6)->position.y;
        if (-2.5_f > F1) F0 = 0.0_f;
        OBJECT(AR6)->velocity.y = F0;
        F7 = F7 - 0.02_f;
        if (!(F7 > -HALF_TURN)) {
            wait_forever();
            return;
        }
    }
    F3 = 7.05_f;
    round_object();
    process_sleep(1, 0x00431F30u, 1);
}
PORT(00431f30) { circles(); }
PORT(00431c60) { circles(); }

/* ---- along a curve --------------------------------------------------------------------------------------------------------------- */

/* A scene has a list for each of its cameras: how many places there are, as a float, and then x, z and y for each, as seen
 * from an object that looks along the scene. The camera runs along a cubic spline through between them. Three more places
 * come before the first: there the camera starts, or where it is at that moment. */
#define FROM REF(0x00535E4Cu)                            /* three words for that */
#define sum_x GLOBAL(fixed, 0x005383B8u)
#define sum_y GLOBAL(fixed, 0x005383BCu)
#define sum_z GLOBAL(fixed, 0x005383C0u)

/* (R3, R4) turned by the angle R2, or mirrored as well. */
static void turned_by(uint32_t turn) {
    uint32_t r1 = R1, r5 = R5, r6 = R6, r7 = R7;
    ref ar0 = AR0, ar1 = AR1;
    fixed x = F3, z = F4, angle = F2 = angle_wrap(F2);
    cosine_fine();
    F2 = angle;
    fixed cosine = F0;
    sine_fine();
    fixed sine = F0;
    F3 = turn ? x * cosine + z * sine : x * cosine - z * sine;
    F4 = z * cosine - x * sine;
    R1 = r1;
    R5 = r5;
    R6 = r6;
    R7 = r7;
    AR0 = ar0;
    AR1 = ar1;
}
PORT(0048b7f0) { turned_by(c->argument[0]); }
void turned_left(void) { turned_by(1); }
void turned_right(void) { turned_by(0); }
PORT(0048bab0) { turned_left(); }
PORT(0048bac0) { turned_right(); }

/* The place (R3, R4) as seen from the object AR0, in the world. */
void place_from(void) {
    if (!AR0) return;
    uint32_t r2 = R2;
    const struct object *o = VIEW(struct object, AR0);
    F2 = o->angles.y - 4.712389_f;
    R0 = o->flags & MIRRORED;
    if (R0) {
        F3 = -F3;
        turned_left();
    } else {
        turned_right();
    }
    if (LEAVE) return;
    F3 = VIEW(struct object, AR0)->position.x + F3;
    F4 = VIEW(struct object, AR0)->position.z + F4;
    R2 = r2;
}
PORT(0048b730) { place_from(); }

/* Place R2 of the list AR1: x and z in R3 and R4, and the height in R6. */
static void curve_place(void) {
    if ((int32_t)R2 <= 2) {
        F3 = VIEW(struct vector, AR3)->x;
        F4 = VIEW(struct vector, AR3)->z;
        return;
    }
    ref ar1 = AR1;
    AR1 = AR1 + 3 * R2 - 8;
    F3 = *VIEW(fixed, AR1);
    AR1++;
    F4 = *VIEW(fixed, AR1);
    place_from();
    if (LEAVE) return;
    AR1 = ar1;
}
PORT(0048b600) { curve_place(); }
static void curve_height(void) {
    F6 = (int32_t)R2 > 2 ? *VIEW(fixed, AR1 + 3 * R2 - 6) : VIEW(struct vector, AR3)->y;
}
PORT(0048b6b0) { curve_height(); }

/* How much place R5 counts for at the point R7 of the curve, times R6. */
static void curve_share(void) {
    fixed t = F7 - fixed_of((int32_t)R5);
    if (0.0_f > t) t = -t;
    fixed square = t * t, cube = square * t;
    F0 = fixed{F6.bits >> 1} * (fixed{square.bits >> 2} + fixed{cube.bits >> 2} - square + 1.0_f);
}
PORT(0048b4f0) { curve_share(); }
static void place_five(void) {
    R2 = R5;
    curve_place();
    if (LEAVE) return;
    F6 = F3;
}
PORT(0048b440) { place_five(); }
static void add_x(void) {
    curve_share();
    sum_x = F3 = F0 + sum_x;
}
static void add_z(void) {
    curve_share();
    sum_z = F3 = F0 + sum_z;
}
static void height_five(void) {
    R2 = R5;
    curve_height();
    curve_share();
}
PORT(0048b470) { add_x(); }
PORT(0048b4a0) { add_z(); }
PORT(0048b4d0) { height_five(); }

/* The point R1 of the curve: x, the height and z in R6, R0 and R7. */
static void curve_point(void) {
    uint32_t kept[5] = {R1, R2, R3, R4, R5}, z[4];
    F7 = F1;
    R5 = (uint32_t)(fixed_whole(F1) - 1);
    for (int i = 0; i < 4; i++) {
        place_five();
        if (LEAVE) return;
        z[i] = R4;
        if (i) {
            add_x();
        } else {
            curve_share();
            sum_x = F0;
        }
        if (i < 3) R5++;
    }
    for (int i = 3; i >= 0; i--) {
        R6 = z[i];
        if (i < 3) {
            add_z();
        } else {
            curve_share();
            sum_z = F0;
        }
        if (i) R5--;
    }
    for (int i = 0; i < 4; i++) {
        height_five();
        if (i) F0 = i < 3 ? F0 + sum_y : sum_y + F0;
        if (i < 3) {
            sum_y = F0;
            R5++;
        }
    }
    F6 = sum_x;
    F7 = sum_z;
    R1 = kept[0];
    R2 = kept[1];
    R3 = kept[2];
    R4 = kept[3];
    R5 = kept[4];
}
PORT(0048b080) { curve_point(); }

/* What a curve is run along for is in a routine of its own, in R5. Asked with 0 in R0, it says in AR3 where the words for
 * the place are at which the camera starts; with 1, it turns the camera when it is at a new place. */
static void ask(uint32_t what) {
    R0 = what;
    port_call(R5);
}
/* The camera AR6 to the point R6 of the curve AR5. */
static void camera_to_point(void) {
    F1 = F6;
    uint32_t r6 = R6, r7 = R7;
    AR0 = AR4;
    AR1 = AR5;
    ask(0);
    if (LEAVE) return;
    curve_point();
    if (LEAVE) return;
    struct object *o = OBJECT(AR6);
    o->position.y = F0;
    o->position.x = F6;
    o->position.z = F7;
    R7 = r7;
    R6 = r6;
    ask(1);
}
PORT(0048ae40) { camera_to_point(); }
static void along(void) { F6 = F7 + F6; }
PORT(0048af50) { along(); }

/* For process_call: from the point R6 to the end, by R7 every frame. */
#define RUNS 0x0048ACC0u
static void camera_runs(void) {
    if (!step_now()) {
        ask(0);
        if (LEAVE) return;
        *VECTOR(AR3) = OBJECT(AR6)->position;
    } else {
        if (film_over) {
            /* That goes for the last place of a film only (guess): these four lists are the ends of some. */
            ref list = AR5 & 0x3FFFFF;
            if (list == REF(0x004EDE18u) || list == REF(0x004EDF00u) || list == REF(0x004EDFE8u) || list == REF(0x004EE0D0u)) {
                process_end();
                return;
            }
            film_over = 0;
        }
        ask(0);
        if (LEAVE) return;
        along();
        F0 = *VIEW(fixed, AR5) + 3.0_f;
        if (!(F0 > F6)) {
            F6 = F0;
            camera_to_point();
            if (!LEAVE) process_return();
            return;
        }
    }
    camera_to_point();
    if (!LEAVE) process_sleep(1, RUNS, 1);
}
PORT(0048acc0) { camera_runs(); }
void curve_as_it_is(void) {                   /* from the first point */
    F6 = 1.0_f;
    camera_runs();
}
PORT(0048acb0) { curve_as_it_is(); }

static void camera_stops(void) {
    OBJECT(AR6)->spin = OBJECT(AR6)->velocity = vector{0, 0, 0};
    R0 = 0;
}
PORT(0048a7b0) { camera_stops(); }

/* The camera turns to the object it is to look at: at once, or bit by bit until point 3 of the curve. */
static void looks_there(void) {
    if (3.0_f > F6) {
        uint32_t r6 = R6;
        F6 = (F6 - 1.0_f) * 0.5_f;
        AR1 = look_at;
        turns_towards();
        if (LEAVE) return;
        R6 = r6;
        return;
    }
    AR0 = AR6 + offsetof(struct object, angles) / 4;
    AR1 = look_at + offsetof(struct object, position) / 4;
    AR2 = AR0 - 3;
    angles_towards();
}
PORT(0048abd0) { looks_there(); }
#define LOOKS_FILM  0x0048AAC0u
#define LOOKS_SLOW  0x0048AB30u
#define LOOKS_NEVER 0x0048ABB0u
#define LOOKS       0x0048ABB0u
#define LOOKS_ONCE  0x0048ACA0u
#define LOOKS_SAME  0x0048AF30u
PORT(0048aac0) {                             /* at least a sixth of the way from the start */
    if (!R0) {
        AR3 = FROM;
        return;
    }
    uint32_t r6 = R6;
    F2 = 1.3_f;
    if (F6 > F2) F6 = F2;
    looks_there();
    if (LEAVE) return;
    R6 = r6;
}
PORT(0048ab30) {
    if (!R0) {
        AR3 = FROM;
        return;
    }
    uint32_t r6 = R6;
    F6 = (F6 - 1.0_f) * 0.25_f + 1.0_f;
    looks_there();
    if (LEAVE) return;
    R6 = r6;
}
PORT(0048abb0) {
    if (R0) looks_there();
    else AR3 = FROM;
}
PORT(0048aca0) { }
PORT(0048af30) { if (!R0) AR3 = REF(0x00535E40u); }

/* For process_call: the curve AR5, as seen from the object AR4, by R7 every frame. */
static void curve_with(uint32_t routine, uint32_t looks) {
    if (step_now()) {
        process_return();
        return;
    }
    AR6 = the_camera;
    camera_stops();
    R5 = looks;
    process_call(curve_as_it_is, routine, 1);
}
static void curve_film(void) { curve_with(0x0048A800u, LOOKS_FILM); }
void curve_slow(void) { curve_with(0x0048A8B0u, LOOKS_SLOW); }
PORT(0048a800) { curve_film(); }
PORT(0048a8b0) { curve_slow(); }
void curve_looking(void) { curve_with(0x0048A960u, LOOKS_NEVER); }
PORT(0048a960) { curve_looking(); }
void curve_from_point(void) {                 /* from the point R6 on */
    if (step_now()) {
        process_return();
        return;
    }
    AR6 = the_camera;
    camera_stops();
    R5 = LOOKS;
    process_call(camera_runs, 0x0048AA10u, 1);
}
PORT(0048aa10) { curve_from_point(); }
void curve_at_point(void) {                   /* and this is at the point R6 at once */
    AR6 = the_camera;
    AR3 = AR6 + offsetof(struct object, position) / 4;
    R5 = LOOKS_ONCE;
    camera_to_point();
    if (LEAVE) return;
    looks_there();
    if (!LEAVE) process_return();
}
PORT(0048ac60) { curve_at_point(); }

/* Between two matches: one of the arena's curves, past the middle of the two. */
#define FILM 0x0041A610u
PORT(0041a7d0) {                            /* what it looks at goes there, a fifth of the way in each frame */
    step_now();
    AR5 = look_at;
    struct vector *at = &OBJECT(AR5)->position;
    F0 = 0.8_f * at->x;
    at->x = F1 = 0.2_f * middle.x + F0;
    F0 = 0.8_f * at->z;
    at->z = F1 = 0.2_f * middle.z + F0;
    process_sleep(1, 0x0041A7D0u, 1);
}
static void film(void) {
    if (step_now()) {
        process_end_self();
        return;
    }
    AR1 = ARROW;
    object_from_model();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        process_end_self();
        return;
    }
    look_at = curve_from = AR0;
    struct object *arrow = OBJECT(AR0);
    arrow->angles.y = 4.712389_f;
    arrow->position = vector{0.0_f, -1.7_f, 0.0_f};
    process_start_as_this(0x0041A7D0u);
    AR5 = REF(0x004D5B88u) + arena_listed((uint32_t)the_arena);       /* how many curves there are */
    R0 = *VIEW(uint32_t, AR5);
    random_below(R0);
    AR5 = REF(0x00540C68u) + R0;
    AR5 = *VIEW(ref, AR5);
    if (the_arena == 3) AR5 = REF(0x004EE0D0u);
    F4 = 0.0_f;
    AR4 = curve_from;
    F7 = random_float(0.003_f) + 0.006_f;
    process_call(curve_film, FILM, 1);
}
PORT(0041a610) { film(); }

/* The arrow stands where the fighter AR4 does, and looks the way AR5 does. */
void arrow_there(void) {
    AR1 = ARROW;
    object_from_model();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        AR0 = AR4;
    } else {
        object_show_world(AR0);
        if (LEAVE) return;
    }
    look_at = curve_from = AR0;
    struct object *o = OBJECT(AR0);
    R0 = VIEW(struct object, AR5)->flags & MIRRORED;
    o->flags = R1 = (o->flags & ~1u) | R0;
    o->angles.y = F0 = VIEW(struct object, AR5)->angles.y;
}
PORT(0048a3c0) { arrow_there(); }
