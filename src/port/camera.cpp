/* The camera. It is an object like any other, and the scene is seen from it. In a fight it stands to the side of the
 * two fighters and keeps both in the picture.
 *
 * Angles here are about the upright axis: 0 looks along z.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "camera.h"

#define whole_turn GLOBAL(fixed, 0x004D317Cu)

/* ---- shakes --------------------------------------------------------------------------------------------- */

/* A blow or a fall shakes it: R4 says in which way of several. */
struct shaking { uint32_t times, frames; fixed height; };
#define SHAKES REF(0x004E6620u)
#define SHAKE  0x00457BE0u
void shake(uint32_t how) {
    R4 = how;
    process_kill_id(32);                           /* one at a time */
    process_start(SHAKE, 32);
}
PORT(00457ba0) { shake(R4); }
PORT(00457be0) {
    switch (step_now()) {
    case 0:
        R4 = 3 * R4;
        AR0 = R4 + SHAKES;
        R5 = VIEW(struct shaking, AR0)->times;
        R4 = VIEW(struct shaking, AR0)->frames;
        F6 = VIEW(struct shaking, AR0)->height;
        break;
    case 1:
        F0 = OBJECT(AR6)->position.y = OBJECT(AR6)->position.y - F6;
        process_sleep(R4, SHAKE, 2);
        return;
    default:
        if (!--R5) {
            process_end();
            return;
        }
    }
    AR6 = the_camera;
    F0 = OBJECT(AR6)->position.y = F6 + OBJECT(AR6)->position.y;
    process_sleep(R4, SHAKE, 1);
}

/* The camera's own process shows something else for a while, in a finishing move or anywhere but in phase 2. R0 is for
 * its routine. */
void camera_does(uint32_t where) {                 /* its id and the routine stand in the program's data */
    AR3 = REF(where);
    process_find_id(*VIEW(uint32_t, AR3++));
    AR1 = *VIEW(uint32_t, AR3++);
    process_restart();
}
PORT(0048e620) { camera_does(c->argument[0]); }
void after_finish(uint32_t where) {
    R1 = finishing_move;
    if (!R1) {
        R1 = game_phase;
        if (R1 == 2) return;
    }
    uint32_t which = R0;
    camera_does(where);
    R0 = which;
    EDIT(struct process, AR0)->r5 = which;
    EDIT(struct process, AR0)->ar4 = AR6;
}
PORT(00431520) { after_finish(0x004E19D8u /* 00431700 */); }
PORT(004315b0) { after_finish(0x004E1A28u /* 00431670 */); }

/* ---- where things are in the picture ------------------------------------------------------------------ */

/* The angle at which the camera would look straight at an object. */
static fixed angle_to_see(ref object) {
    AR1 = the_camera;
    const struct vector *eye = &OBJECT(AR1)->position, *at = &OBJECT(object)->position;
    F1 = eye->z;
    F2 = at->x - eye->x;
    F3 = at->z - F1;
    return F0 = QUARTER_TURN - direction_of(F2, F3);
}

/* How far an object is from the middle of the picture, as an angle. */
fixed off_centre(ref object) {
    uint32_t r1 = R1, r2 = R2;
    fixed d = angle_to_see(object) - OBJECT(the_camera)->angles.y;
    d = (-HALF_TURN > d ? FULL_TURN : 0.0_f) + d;
    d = d - (HALF_TURN > d ? 0.0_f : FULL_TURN);
    R1 = r1;
    R2 = r2;
    return F0 = 0.0_f > d ? -d : d;
}

/* Both fighters: the first in R0 and the second in R1. R2 is how far they may be. */
void both_off_centre(void) {
    F2 = 0.3_f;
    AR0 = fighter_2;
    F1 = off_centre(AR0);
    AR0 = fighter_1;
    off_centre(AR0);
}

/* The square of the way from an object to the middle between the fighters. */
void far_from_middle(ref object) {
    const struct vector *at = &OBJECT(object)->position;
    F3 = middle.x;
    F5 = (at->x - middle.x) * (at->x - middle.x);
    F6 = (at->z - middle.z) * (at->z - middle.z);
    F4 = F5 + F6;
}

/* Steps back from what the camera sees: x in R0 and z in R1. */
void camera_forward(fixed steps) {
    F3 = -steps;
    F2 = OBJECT(the_camera)->angles.y;
    sine_and_cosine();
    F0 = F0 * F3;
    F1 = F3 * F1;
}

/* ---- where it goes ------------------------------------------------------------------------------------ */

/* The direction from object AR6 to the place (R4, R5), in the same two: length 1. */
void towards_place(void) {
    const struct vector *at = &OBJECT(AR6)->position;
    F4 = F4 - at->x;
    F5 = F5 - at->z;
    F2 = F5 * F5;
    F0 = F4 * F4;
    F2 = F0 + F2;
    fixed scale = inverse_of(root_of(F2));
    F4 = F4 * scale;
    F5 = scale * F5;
}

/* Where the camera AR6 should stand: (R4, R5), beside the middle, on the side it is nearer to. The further the fighters
 * are apart, the further away. R0 is the angle it should look at from there. */
fixed camera_aim(void) {
    fixed away = apart * 1.7625_f;
    if (7.05_f > away) away = 7.05_f;
    if (away > 10.5_f) away = 10.5_f;
    fixed dx = camera_way.x * away, dz = away * camera_way.z;
    struct flat here = {dx + middle.x, dz + middle.z}, there = {-dx + middle.x, -dz + middle.z};
    const struct vector *at = &OBJECT(AR6)->position;
    fixed to_here = (at->z - here.z) * (at->z - here.z) + (at->x - here.x) * (at->x - here.x);
    fixed to_there = (at->z - there.z) * (at->z - there.z) + (at->x - there.x) * (at->x - there.x);
    if (to_here > to_there) here = there;
    F4 = here.x;
    F5 = here.z;
    F2 = middle.x - here.x;
    F3 = middle.z - here.z;
    F1 = direction_of(F2, F3) - QUARTER_TURN;
    return angle_wrap_r0(whole_turn - F1);
}

/* How far the camera's angle is from that, in R3. */
void camera_off_aim(void) {
    uint32_t r0 = R0, r1 = R1, r2 = R2, r5 = R5;
    fixed aim = angle_wrap_r0(camera_aim());
    fixed d = angle_wrap_r0(OBJECT(AR6)->angles.y) - aim;
    F3 = 0.0_f > d ? -d : d;
    R2 = r2;
    R1 = r1;
    R0 = r0;
    R5 = r5;
}

void camera_drift(void) {
    camera_aim();
    towards_place();
    F4 = F4 * 0.1_f;
    F5 = F5 * 0.1_f;
    OBJECT(AR6)->velocity.x = F4;
    OBJECT(AR6)->velocity.z = F5;
}

/* Object AR0 leaves the picture: the camera AR6 goes along the line between the fighters, whichever way brings it back. */
void camera_catch_up(void) {
    fixed now = off_centre(AR0);
    struct object *o = OBJECT(AR6);
    F4 = o->position.x;
    F5 = o->position.z;
    o->position.x = towards[0].x * 0.1_f + F4;
    F3 = towards[0].z * 0.1_f + F5;
    o->position.z = F3;
    fixed then = off_centre(AR0);
    F1 = now;
    F2 = then > now ? -1.0_f : 1.0_f;
    o->position.x = F4;
    o->position.z = F5;
    fixed speed = then - 0.3_f;
    speed = (0.0_f > speed ? -speed : speed) * 4.285714149475098_f;
    F3 = 0.03_f > speed ? 0.03_f : speed;
    F4 = F2 * (F3 * towards[0].x);
    F5 = F2 * (F3 * towards[0].z);
    o->velocity.x = F4;
    o->velocity.z = F5;
}

/* Up when it is near and both fighters are in the air, and down to eye height again otherwise. Up is negative. */
#define EYE_HEIGHT (-1.5_f)
void camera_height(void) {
    struct object *o = OBJECT(AR6);
    F0 = middle.x;
    F1 = middle.z;
    F2 = (o->position.x - F0) * (o->position.x - F0);
    F3 = (o->position.z - F1) * (o->position.z - F1) + F2;
    if (!(F3 > 55.0_f)) {
        AR0 = fighter_1;
        AR1 = fighter_2;
        F1 = OBJECT(AR1)->position.y;
        F0 = OBJECT(AR0)->position.y;
        if (F0 > F1) F0 = F1;
        if (!(F0 > -2.0_f)) {
            F1 = o->position.y;
            F0 = -1.8_f > F1 ? 0.0_f : -0.03_f;
            o->velocity.y = F0;
            return;
        }
    }
    F1 = o->position.y;
    fixed speed = 0.03_f;
    if (!(EYE_HEIGHT > F1)) {
        o->position.y = EYE_HEIGHT;
        speed = 0.0_f;
    }
    o->velocity.y = F0 = speed;
}

/* ---- round the fighters ------------------------------------------------------------------------------- */

/* The direction of an angle: x in R2 and z in R3. */
static void angle_to_direction(fixed angle) {
    F3 = sine_of(QUARTER_TURN - angle);
    F2 = cosine_of(F2);
}

/* That many steps along it. */
static void angle_to_place(fixed angle, fixed steps) {
    angle_to_direction(angle_wrap_r0(angle));
    F2 = F2 * steps;
    F3 = steps * F3;
}

/* The camera's own angle at its place beside the middle. */
static fixed angle_beside(void) {
    F2 = camera_way.x;
    F3 = camera_way.z;
    F1 = direction_of(F2, F3) - QUARTER_TURN;
    fixed angle = (whole_turn - F1) - HALF_TURN;
    if (0.0_f > angle) angle = whole_turn + angle;
    else if (!(whole_turn > angle)) angle = angle - whole_turn;
    return F0 = angle;
}

/* Seven steps from the origin, at angle R7 and looking back. */
void camera_circle(void) {
    F7 = -(F7 + QUARTER_TURN);
    F3 = cosine_of(F7);
    sine_of(F2);
    F7 = -F7 - QUARTER_TURN;
    F3 = F3 * 7.0_f;
    F0 = F0 * 7.0_f;
    struct object *o = OBJECT(AR6);
    o->position.x = F3;
    o->position.z = F0;
    o->angles.y = F7;
}

/* Is a place on that side of the line through the two fighters? */
static int on_the_left(fixed x, fixed z, const struct vector *a, const struct vector *b) {
    return 0.0_f > (x - a->x) * (b->z - z) - (b->x - x) * (z - a->z);
}

/* A view the process AR7 brings the camera to, from the table at AR0: an angle and a distance from object AR4, then
 * the two angles to look at, the height, and one number more. R7 is 1, or -1 for the view from the other side. If the
 * camera would get to the other side of the fighters, it goes half way round. */
void view_choose(void) {
    AR1 = the_camera;
    const struct vector *eye = &OBJECT(AR1)->position;
    const struct vector *a = &OBJECT(fighter_1)->position, *b = &OBJECT(fighter_2)->position;
    const struct vector *at = &OBJECT(AR4)->position;
    int left = on_the_left(eye->x, eye->z, a, b);
    fixed base = angle_beside();
    fixed x, z;
    for (int again = 0;; again = 1) {
        F6 = VIEW(fixed, AR0)[1];
        angle_to_place(F7 * *VIEW(fixed, AR0) + base, F6);
        x = F2 + at->x;
        z = F3 + at->z;
        if (again || finishing_move || on_the_left(x, z, a, b) == left) break;
        base = base + HALF_TURN;
    }
    AR0 += 2;
    const fixed *view = VIEW(fixed, AR0);
    struct process *self = SELF;
    self->goal.x = x;
    self->goal.z = z;
    self->goal_angles.x = view[0];
    F1 = F7 * view[1];
    self->goal_angles.y = F1 + base;
    self->goal.y = view[2];
    self->number[18] = view[3];
    AR0 += 4;
    self->goal_angles.z = 0.0_f;
    self->frames = R0 = 40;
}

/* The camera is where the process wanted it, and stands still. */
void camera_arrive(ref camera) {
    struct object *o = OBJECT(camera);
    o->position = SELF->goal;
    o->angles = SELF->goal_angles;
    object_stand_still(camera);
    object_stop_turning(camera);
}

/* ---- setting it up -------------------------------------------------------------------------------------- */

void camera_reset(void) {
    AR0 = the_camera;
    struct object *o = OBJECT(AR0);
    o->position = o->angles = o->velocity = o->spin = vector{0, 0, 0};
    R0 = 0;
}

/* Where a fight begins, from the arena's table. */
#define arena_view GLOBAL(ref, 0x0053FF2Cu)
void camera_begin(void) {
    AR0 = the_camera;
    AR1 = arena_view;
    OBJECT(AR0)->position = VIEW(struct vector, AR1)[0];
    OBJECT(AR0)->angles = VIEW(struct vector, AR1)[1];
    AR1 += 6;
    GLOBAL(uint32_t, 0x0053834Cu) = 0;
    camera_side = flat{0.0_f, F0 = -1.0_f};
}

/* ---- where they stand in the game --------------------------------------------------------------------- */

PORT(00431c70) { angle_to_see(AR0); }
PORT(0042fed0) { off_centre(AR0); }
PORT(0042fe90) { both_off_centre(); }
PORT(00430010) { far_from_middle(AR6); }
PORT(0040a690) { camera_forward(F0); }
PORT(00431110) { towards_place(); }
PORT(00430e50) { camera_aim(); }
PORT(00430d20) { camera_off_aim(); }
PORT(0042ff90) { camera_drift(); }
PORT(0042fc70) { camera_catch_up(); }
PORT(00430090) { camera_height(); }
PORT(00431d40) { angle_to_direction(F0); }
PORT(00431ce0) { angle_to_place(F0, F6); }
PORT(004310b0) { angle_beside(); }
PORT(00431e80) { camera_circle(); }
PORT(00431910) { view_choose(); }
PORT(00432690) { camera_arrive(AR6); }
PORT(004311d0) { camera_reset(); }
PORT(00431250) { camera_begin(); }

void eye_height(void) {
    AR6 = the_camera;
    OBJECT(AR6)->position.y = F0 = EYE_HEIGHT;
}
PORT(004314c0) { eye_height(); }

/* Three distances from AR1 on, over the frames there are for them: speeds. The frames are R0 less those in which the
 * camera gets going and slows down, at AR2 and AR3, plus how much those two count for. */
void speeds_between(void) {
    const uint32_t *from = VIEW(uint32_t, AR2), *to = VIEW(uint32_t, AR3);
    fixed frames = number_in(to[1]) + (number_in(from[1]) + fixed_of((int32_t)(R0 - from[0] - to[0])));
    fixed share = inverse_of(frames);
    const fixed *in = VIEW(fixed, AR1);
    fixed *out = &VECTOR(AR0)->x;
    for (int i = 0; i < 3; i++) {
        out[i] = share * in[i];
    }
    F1 = share * in[3];
}
PORT(00431ff0) { speeds_between(); }

/* The object AR6 turns to the camera. */
void face_camera(void) {
    ref ar1 = AR1;
    AR1 = the_camera;
    F0 = -OBJECT(AR1)->angles.y;
    R1 = OBJECT(AR6)->flags;
    if (R1 & MIRRORED) F0 = OBJECT(AR1)->angles.y;
    OBJECT(AR6)->angles.y = F0;
    AR1 = ar1;
}
PORT(004ac010) { face_camera(); }
