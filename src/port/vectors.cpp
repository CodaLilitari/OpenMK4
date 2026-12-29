/* Angles, vectors and rotations.
 *
 * Angles are radians, 16 bits before the point and 16 behind it. Sine, cosine and arctangent come from tables of 2,048
 * steps to a turn. A vector is three numbers; a rotation is nine, row by row. Every product is cut off by itself before
 * it is added to the next one.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

#include <math.h>

#define steps_per_radian GLOBAL(fixed, 0x004D3318u)
#define sine_table       GLOBAL(ref, 0x0053FFA8u)
#define cosine_table     GLOBAL(ref, 0x0053FFACu)      /* the same table: a cosine is read 512 steps on */
#define arctangent_table GLOBAL(ref, 0x0053FFB0u)
#define octant_table     GLOBAL(ref, 0x0053FFB4u)      /* a sign and an angle to add for each eighth of a turn */
#define trig_scratch     GLOBAL(ref, 0x0053FF20u)

static fixed table(ref start, int32_t i) { return *VIEW(fixed, start + (uint32_t)i); }
static fixed fixed_size(fixed a) { return a < 0.0_f ? -a : a; }

/* ---- angles ------------------------------------------------------------------------------------ */

/* An angle brought into the turn from 0 up. */
fixed angle_wrap(fixed angle) {
    const uint32_t turn = (uint32_t)(FULL_TURN).bits;
    if (angle < 0.0_f) angle.bits += (int32_t)((turn - 1 - (uint32_t)angle.bits) / turn * turn);
    return {(int32_t)((uint32_t)angle.bits % turn)};
}

static fixed sine(fixed angle) { return table(sine_table, fixed_whole(steps_per_radian * angle)); }
static fixed cosine(fixed angle) { return table(cosine_table, (fixed_whole(steps_per_radian * angle) + 512) & 2047); }

/* The angle from a to b taken the short way round, for each axis. */
void angles_between(struct vector *out, const struct vector *a, const struct vector *b) {
    const fixed *from = &b->x, *to = &a->x;
    fixed *turn = &out->x;
    for (int i = 0; i < 3; i++) {
        fixed d = to[i] - from[i];
        F0 = turn_back(d);
        if (fixed_size(d) > half_turn) d = d + F0;
        turn[i] = F1 = d;
    }
}

/* The direction of (x, y): 0 along y, a quarter turn along x. */
static fixed direction(fixed x, fixed y) {
    fixed ax = fixed_size(x), ay = fixed_size(y);
    int octant = (x < 0.0_f ? 2 : 0) + (y < 0.0_f ? 4 : 0);
    fixed over = y, under = x;
    if (ay > ax) {
        over = x;
        under = y;
        octant++;
    }
    fixed ratio = 0.0_f;
    if (under != 0.0_f) ratio.bits = (int32_t)(((int64_t)over.bits << 16) / under.bits);
    fixed angle = table(arctangent_table, fixed_size(ratio).bits << 9 >> 16);
    if (table(octant_table, 2 * octant) < 0.0_f) angle = -angle;
    return angle + table(octant_table, 2 * octant + 1);
}

/* ---- numbers ----------------------------------------------------------------------------------- */

static fixed inverse(fixed a) { return a == 0.0_f ? a : fixed{(int32_t)(((int64_t)1 << 32) / a.bits)}; }
static fixed root(fixed a) { return a > 0.0_f ? fixed{(int32_t)(sqrt(a.bits / 65536.0) * 65536.0)} : a; }

/* ---- vectors ----------------------------------------------------------------------------------- */

void vector_add(struct vector *out, const struct vector *a, const struct vector *b) {
    *out = {a->x + b->x, a->y + b->y, a->z + b->z};
}
void vector_subtract(struct vector *out, const struct vector *a, const struct vector *b) {
    *out = {a->x - b->x, a->y - b->y, a->z - b->z};
}
void angles_add(struct vector *out, const struct vector *a, const struct vector *b) {
    *out = {angle_wrap(a->x + b->x), angle_wrap(a->y + b->y), F0 = angle_wrap(a->z + b->z)};
}

/* Its square is left in R2 and that of z in R1: some of the game's code goes on from those. */
static fixed length(const struct vector *v) {
    F1 = v->z * v->z;
    F2 = v->x * v->x + v->y * v->y + F1;
    return root(F2);
}

/* Each part of v held between -limit and limit. */
void vector_limit(struct vector *out, const struct vector *v, fixed limit) {
    const fixed *in = &v->x;
    fixed *o = &out->x;
    F1 = -limit;
    for (int i = 0; i < 3; i++) o[i] = F2 = in[i] < 0.0_f ? (in[i] < -limit ? -limit : in[i]) : (in[i] > limit ? limit : in[i]);
}

/* ---- rotations --------------------------------------------------------------------------------- */

static void rotation_none(struct rotation *r) { *r = {{1.0_f, 0.0_f, 0.0_f, 0.0_f, 1.0_f, 0.0_f, 0.0_f, 0.0_f, 1.0_f}}; }

static void rotation_make(struct rotation *out, const struct vector *angles) {
    struct trig { fixed s[3], c[3]; } *t = EDIT(struct trig, trig_scratch);       /* left where the game keeps them */
    const fixed *a = &angles->x;
    for (int i = 0; i < 3; i++) {
        int32_t step = fixed_whole(steps_per_radian * a[i]);
        t->s[i] = table(sine_table, step);
        t->c[i] = table(cosine_table, (step + 512) & 2047);
    }
    const fixed *s = t->s, *c = t->c;
    out->m[0] = c[1] * c[2] - s[2] * (s[1] * s[0]);
    out->m[1] = c[1] * s[2] + c[2] * (s[1] * s[0]);
    out->m[2] = s[1] * -c[0];
    out->m[3] = s[2] * -c[0];
    out->m[4] = c[0] * c[2];
    out->m[5] = s[0];
    out->m[6] = F3 = s[2] * (c[1] * s[0]) + s[1] * c[2];
    F1 = s[1] * s[2];
    out->m[7] = F2 = F1 - c[2] * (c[1] * s[0]);
    out->m[8] = F0 = c[1] * c[0];
}

void rotation_from_angles_or_none(struct rotation *out, const struct vector *angles) {
    if (angles->x == 0.0_f && angles->y == 0.0_f && angles->z == 0.0_f) {
        F0 = angles->z;
        rotation_none(out);
    } else {
        rotation_make(out, angles);
    }
}

void rotation_from_angles(ref out, ref angles) { rotation_make(EDIT(struct rotation, out), VIEW(struct vector, angles)); }

/* About the upright axis only. */
static void rotation_upright(struct rotation *out, fixed s, fixed c) {
    *out = {{c, 0.0_f, -s, 0.0_f, 1.0_f, 0.0_f, s, 0.0_f, c}};
}

/* The rotation's columns times v: into its frame. */
static struct vector turned(const struct rotation *r, const struct vector *v) {
    const fixed *m = r->m;
    return {v->x * m[0] + v->y * m[1] + v->z * m[2], v->x * m[3] + v->y * m[4] + v->z * m[5], v->x * m[6] + v->y * m[7] + v->z * m[8]};
}

void rotate_and_add(struct vector *out, const struct rotation *r, const struct vector *v, const struct vector *add) {
    F0 = v->y * r->m[7];
    struct vector t = turned(r, v);
    F1 = t.x + add->x;
    F2 = t.y + add->y;
    F3 = t.z + add->z;
    *out = {F1, F2, F3};
}

void rotate(ref to, ref rotation, ref v) {
    const struct vector *in = VIEW(struct vector, v);
    const struct rotation *r = VIEW(struct rotation, rotation);
    F0 = in->y * r->m[7];
    struct vector t = turned(r, in);
    F2 = t.x;
    F3 = t.y;
    F1 = t.z;
    *VECTOR(to) = t;
}

/* ---- the same as whole routines of the game --------------------------------------------------------- */

fixed angle_wrap_r0(fixed angle) { return F0 = angle_wrap(angle); }
fixed cosine_of(fixed angle)     { F2 = angle_wrap(angle); return F0 = cosine(F2); }
fixed sine_of(fixed angle)       { F2 = angle_wrap(angle); return F0 = sine(F2); }
/* Of the angle in R2: the sine in R0 and the cosine in R1. */
void sine_and_cosine(void) {
    F2 = angle_wrap(F2);
    F1 = cosine(F2);
    F0 = sine(F2);
}
fixed direction_of(fixed x, fixed z) { return F0 = direction(x, z); }
fixed inverse_of(fixed number)   { return F0 = inverse(number); }
fixed root_of(fixed number)      { return F0 = root(number); }
fixed divide_of(fixed a, fixed b) { return F0 = b == 0.0_f ? b : fixed{(int32_t)(((int64_t)a.bits << 16) / b.bits)}; }

/* ---- where they stand in the game ---------------------------------------------------------------- */

#define IN(r)          VIEW(struct vector, r)
#define ROTATION(r)    EDIT(struct rotation, r)
#define ROTATION_IN(r) VIEW(struct rotation, r)

PORT(00407510) { angle_wrap_r0(F0); }
PORT(00424340) { cosine_of(F2); }
PORT(00424400) { sine_of(F2); }
PORT(004244c0) { sine_and_cosine(); }
PORT(004245a0) { direction_of(F2, F3); }
void angles_wrap(void) {
    struct vector *v = VECTOR(AR0);
    *v = {angle_wrap(v->x), angle_wrap(v->y), F0 = angle_wrap(v->z)};
}
PORT(00424730) { angles_wrap(); }

/* The same by adding and taking away whole turns, however many it takes. */
void angles_half(ref angles) {
    fixed *a = &VECTOR(angles)->x;
    for (int i = 0; i < 3; i++) {
        fixed angle = a[i];
        while (angle > half_turn) angle = angle - full_turn;
        while (!(angle > GLOBAL(fixed, 0x004D332Cu))) angle = full_turn + angle;
        a[i] = F0 = angle;
    }
}
void angles_whole(ref angles) {
    fixed *a = &VECTOR(angles)->x;
    for (int i = 0; i < 3; i++) {
        fixed angle = a[i];
        while (angle > full_turn) angle = angle - full_turn;
        while (0.0_f > angle) angle = full_turn + angle;
        a[i] = F0 = angle;
    }
}
PORT(0042ae30) { angles_half(c->argument[0]); }
PORT(0042af00) { angles_whole(c->argument[0]); }
void rotation_upright_of(ref out) {
    F2 = angle_wrap(F2);
    rotation_upright(ROTATION(out), sine(F2), cosine(F2));
}
PORT(00424850) { rotation_upright_of(AR2); }
PORT(00424980) { F0 = length(IN(AR0)); }
void vector_normalize(void) {                      /* AR0 */
    struct vector *v = VECTOR(AR0);
    fixed scale = F0 = inverse(length(v));
    *v = {v->x * scale, v->y * scale, v->z * scale};
}
PORT(00424a10) { vector_normalize(); }
void distance_on_ground(void) {
    const struct vector *a = IN(R2), *b = IN(AR2);
    fixed dx = a->x - b->x, dz = a->z - b->z;
    AR0 = R2;
    F0 = root(dz * dz + dx * dx);
}
PORT(00424a80) { distance_on_ground(); }

PORT(00424b60) { rotation_none(ROTATION(AR0)); }
PORT(00424b90) { rotation_from_angles_or_none(ROTATION(AR0), IN(AR1)); }
/* A finer table, for the camera: 4,096 steps to a turn. The step stays in R2. */
static void fine_cosine(int32_t less) {
    R2 = (uint32_t)(fixed_whole(fixed{0x028BE602} * F2) - less) & 4095;
    F0 = fixed{GLOBAL(int32_t, 0x007AE080u + 4 * R2) >> 12};
}
void cosine_fine(void) { fine_cosine(0); }
void sine_fine(void)   { fine_cosine(1024); }
PORT(0041f230) { cosine_fine(); }
PORT(0041f1f0) { sine_fine(); }
PORT(00424be0) { rotation_from_angles(AR0, AR1); }
PORT(004250e0) { vector_subtract(VECTOR(AR0), IN(AR1), IN(AR2)); }
PORT(00425120) { vector_add(VECTOR(AR0), IN(AR1), IN(AR2)); }
/* Under which angles the direction is seen: how far down, and to which side. */
static void angles_along(const struct vector *way) {
    F2 = way->z;
    F3 = way->x;
    VECTOR(AR0)->y = direction_of(F2, F3);
    F2 = F2 * F2;
    F3 = F3 * F3;
    F2 = F3 + F2;
    F2 = root_of(F2);
    F3 = -way->y;
    VECTOR(AR0)->x = direction_of(F2, F3);
}
PORT(00425820) { angles_along(IN(AR1)); }
void angles_towards(void) {
    struct vector way;
    vector_subtract(&way, IN(AR1), IN(AR2));
    angles_along(&way);
}
PORT(004258f0) { angles_towards(); }
PORT(00425160) { angles_add(VECTOR(AR0), IN(AR1), IN(AR2)); }
PORT(004251e0) { angles_between(VECTOR(AR0), IN(AR1), IN(AR2)); }
void vector_scale(void) {
    const struct vector *v = IN(AR1);
    F1 = F0 * v->x;
    F2 = F0 * v->y;
    F0 = F0 * v->z;
    *VECTOR(AR0) = {F1, F2, F0};
}
PORT(004252b0) { vector_scale(); }
void vector_vary(void) {
    fixed *axis = &VECTOR(AR0)->x;
    for (int i = 0; i < 3; i++) {
        F0 = F2 - F1;
        random_float(F0);
        F0 = F1 + F0;
        axis[i] = F0 = axis[i] * F0;
    }
}
void vector_negate(ref at) {
    struct vector *v = VECTOR(at);
    *v = {-v->x, -v->y, -v->z};
}
PORT(00425350) { vector_negate(AR0); }
PORT(00425960) { vector_vary(); }
PORT(00425370) { rotate(AR0, AR1, AR2); AR1 += 7; }
PORT(004255a0) { rotate_and_add(VECTOR(AR0), ROTATION_IN(AR1), IN(AR2), IN(AR3)); AR1 += 7; }
PORT(00425a70) { vector_limit(VECTOR(AR0), IN(AR1), F0); }

PORT(00404af0) { c->result = (uint32_t)(fixed{(int32_t)c->argument[0]} * fixed{(int32_t)c->argument[1]}).bits; }     /* a product */
PORT(004ab230) { divide_of(F0, F1); }
PORT(004ab290) { R0 = R1 ? (uint32_t)((int32_t)R0 / (int32_t)R1) : 0; }      /* whole numbers */
PORT(004ab2b0) { inverse_of(F0); }
PORT(004ab2e0) { root_of(F2); }
/* F0 and F1: F5 from the point F3 and F4, at the angle F2. */
void on_circle(void) {
    fixed angle = F2;
    F1 = cosine_of(angle);
    F2 = angle;
    F0 = sine_of(angle);
    F1 = F1 * F5;
    F0 = F0 * F5;
    F0 = F3 + F0;
    F1 = F4 + F1;
    F2 = angle;
}
PORT(00426a20) { on_circle(); }
