/* How each part of an object is turned, and where it is then. This is the PC version's own code; Gold has another.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "turns.h"

/* ---- rotations ------------------------------------------------------------------------------------------------- */

static int32_t cosine(int32_t angle) { return GLOBAL(int32_t, COSINES + 4 * ((uint32_t)angle & 4095)) >> 16; }
static int32_t sine(int32_t angle) { return cosine(angle - 1024); }
static int16_t short_of(int32_t product) { return (int16_t)(product >> 12); }

/* Three orders to turn in, about x, y and z. */
static void order_a(const int16_t *angle, int16_t *m) {
    int32_t cx = cosine(angle[0]), sx = sine(angle[0]), cy = cosine(angle[1]), sy = sine(angle[1]), cz = cosine(angle[2]), sz = sine(angle[2]);
    int32_t both = short_of(sy * sx), other = short_of(sx * cy);
    m[0] = short_of(sz * both + cz * cy);
    m[1] = short_of(cz * both - sz * cy);
    m[2] = short_of(sy * cx);
    m[3] = short_of(sz * cx);
    m[4] = short_of(cz * cx);
    m[5] = (int16_t)-sx;
    m[6] = short_of(sz * other - sy * cz);
    m[7] = short_of(cz * other + sz * sy);
    m[8] = short_of(cy * cx);
}
static void order_b(const int16_t *angle, int16_t *m) {
    int32_t cx = cosine(angle[0]), sx = sine(angle[0]), cy = cosine(angle[1]), sy = sine(angle[1]), cz = cosine(angle[2]), sz = sine(angle[2]);
    int32_t both = short_of(sy * cz), other = short_of(sz * sy);
    m[0] = short_of(cz * cy);
    m[1] = short_of(sx * both - sz * cx);
    m[2] = short_of(cx * both + sz * sx);
    m[3] = short_of(sz * cy);
    m[4] = short_of(sx * other + cz * cx);
    m[5] = short_of(cx * other - sx * cz);
    m[6] = (int16_t)-sy;
    m[7] = short_of(sx * cy);
    m[8] = short_of(cy * cx);
}
static void order_c(const int16_t *angle, int16_t *m) {
    int32_t cx = cosine(angle[0]), sx = sine(angle[0]), cy = cosine(angle[1]), sy = sine(angle[1]), cz = cosine(angle[2]), sz = sine(angle[2]);
    int32_t both = short_of(sy * sx), other = short_of(-(sy * cx));
    m[0] = short_of(cz * cy);
    m[1] = short_of(-(sz * cy));
    m[2] = (int16_t)sy;
    m[3] = short_of(cz * both + sz * cx);
    m[4] = short_of(cz * cx - sz * both);
    m[5] = short_of(-(sx * cy));
    m[6] = short_of(cz * other + sz * sx);
    m[7] = short_of(sx * cz - sz * other);
    m[8] = short_of(cy * cx);
}
#define ANGLES(address) (&GLOBAL(int16_t, address))
#define NUMBERS(address) (GLOBAL(struct turn, address).m)
PORT(004b2d00) { order_a(ANGLES(c->argument[0]), NUMBERS(c->argument[1])); }
PORT(004b2e40) { order_b(ANGLES(c->argument[0]), NUMBERS(c->argument[1])); }
PORT(004b2bc0) { order_c(ANGLES(c->argument[0]), NUMBERS(c->argument[1])); }

#define steps ANGLES(0x00AB30C8u)                  /* three angles, 4,096 to a turn */
typedef void order(const int16_t *angle, int16_t *m);
static int16_t in_steps(int32_t radians) { return (int16_t)((int32_t)((uint32_t)(radians >> 2) * 10430u) >> 18); }
static void made(order *in) {
    in(steps, EDIT(struct turn, AR0)->m);
    FLAGS |= NEW_TURN | IS_TURNED;
}
static void from_radians(order *in, int sign) {
    const int32_t *angle = VIEW(int32_t, AR1);
    for (int i = 0; i < 3; i++) steps[i] = (int16_t)(sign * in_steps(angle[i]));
    made(in);
}
static void from_whole(order *in) {
    const uint32_t *angle = VIEW(uint32_t, AR1);
    for (int i = 0; i < 3; i++) steps[i] = (int16_t)-angle[i];
    made(in);
}
static void turn_none(struct turn *t) {
    for (int i = 0; i < 9; i++) t->m[i] = i % 4 ? 0 : 4096;
}
static void unless_zero(order *in) {
    const int32_t *angle = VIEW(int32_t, AR1);
    if (angle[0] || angle[1] || angle[2]) from_radians(in, -1);
    else turn_none(EDIT(struct turn, AR0));
}
PORT(004bcc30) { turn_none(EDIT(struct turn, AR0)); }
PORT(004bcc50) { unless_zero(order_a); }
PORT(004bcda0) { unless_zero(order_b); }
PORT(004bcef0) { unless_zero(order_c); }
PORT(004bcc80) { from_radians(order_a, -1); }
PORT(004bcdd0) { from_radians(order_b, -1); }
PORT(004bcfc0) { from_radians(order_c, -1); }
PORT(004bd0e0) { from_radians(order_c, 1); }
void turn_for_camera(ref turn, ref angles) {
    AR0 = turn;
    AR1 = angles;
    from_radians(order_c, -1);
}
PORT(004bcd30) { from_whole(order_a); }
PORT(004bce80) { from_whole(order_b); }
PORT(004bd070) { from_whole(order_c); }

/* The turn that a motion keeps. It is copied from its second word on: the arcade's processor had read the first one ahead, and
 * whoever translated that did it once too often. */
PORT(004bd180) {
    ref motion = VIEW(struct part, AR1 - offsetof(struct part, angles) / 4)->motion;
    AR1 = motion + offsetof(struct motion, turned) / 4 + 1;
    for (int i = 0; i < 9; i++) EDIT(uint32_t, AR0)[i] = R0 = *VIEW(uint32_t, AR1++);
}
/* y and z change places. */
PORT(004bd260) {
    const int32_t *angle = VIEW(int32_t, AR1);
    int32_t swapped[3] = {angle[0], angle[2], angle[1]};
    R0 = (uint32_t)angle[2];
    for (int i = 0; i < 3; i++) steps[i] = (int16_t)-in_steps(swapped[i]);
    made(order_b);
}
void turn_by(uint32_t way) { port_call(R1 = GLOBAL(uint32_t, TURN_WAYS + 4 * way)); }

void turn_mirror(struct turn *t) {
    for (int i = 0; i < 3; i++) t->m[i] = (int16_t)-t->m[i];
    FLAGS |= NEW_TURN | IS_TURNED;
}
PORT(004bd340) { turn_mirror(EDIT(struct turn, AR0)); }

void turn_times(const struct turn *by, struct turn *to) {
    int16_t out[9];
    const int16_t *a = turn_now.m, *b = by->m;
    for (int row = 0; row < 3; row++)
        for (int column = 0; column < 3; column++)
            out[3 * row + column] = short_of(a[3 * row] * b[column] + a[3 * row + 1] * b[3 + column] + a[3 * row + 2] * b[6 + column]);
    memcpy(to->m, out, sizeof out);
}
PORT(004b3080) { turn_times(&GLOBAL(struct turn, c->argument[0]), &GLOBAL(struct turn, c->argument[1])); }
PORT(004bcba0) {
    turn_use(VIEW(struct turn, AR1));
    turn_times(VIEW(struct turn, AR2), EDIT(struct turn, AR0));
}
PORT(004bcc10) { turn_times(&GLOBAL(struct turn, AR2), &GLOBAL(struct turn, AR0)); }            /* these two count bytes */

void turn_back(const struct turn *of, struct turn *to) {
    int16_t out[9];
    for (int i = 0; i < 9; i++) out[i] = of->m[i % 3 * 3 + i / 3];
    memcpy(to->m, out, sizeof out);
}
PORT(004b3030) { turn_back(&GLOBAL(struct turn, c->argument[0]), &GLOBAL(struct turn, c->argument[1])); }

void turn_stretch(struct turn *t, int32_t x, int32_t y, int32_t z) {
    const int32_t by[3] = {x, y, z};
    for (int i = 0; i < 9; i++) t->m[i] = (int16_t)((int32_t)((uint32_t)by[i % 3] * (uint32_t)t->m[i]) >> 12);
}
PORT(004b2f90) {
    const struct whole *by = &GLOBAL(struct whole, c->argument[1]);
    turn_stretch(&GLOBAL(struct turn, c->argument[0]), by->x, by->y, by->z);
}

/* ---- places ------------------------------------------------------------------------------------------------------- */

static int32_t row_times(const int16_t *row, int32_t x, int32_t y, int32_t z) {
    return (int32_t)((uint32_t)row[0] * (uint32_t)x + (uint32_t)row[1] * (uint32_t)y + (uint32_t)row[2] * (uint32_t)z);
}
/* Of the game's places, six bits are given up first. */
struct vector turned_place(const struct vector *v) {
    int32_t x = v->x.bits >> 6, y = v->y.bits >> 6, z = v->z.bits >> 6;
    const int16_t *m = turn_now.m;
    return {fixed{row_times(m, x, y, z) >> 6}, fixed{row_times(m + 3, x, y, z) >> 6}, fixed{row_times(m + 6, x, y, z) >> 6}};
}
struct whole turned_whole(int32_t x, int32_t y, int32_t z) {
    const int16_t *m = turn_now.m;
    return {row_times(m, x, y, z) >> 12, row_times(m + 3, x, y, z) >> 12, row_times(m + 6, x, y, z) >> 12};
}
PORT(004b2a90) { GLOBAL(struct vector, c->argument[1]) = turned_place(&GLOBAL(struct vector, c->argument[0])); }
PORT(004b2b30) {
    const struct whole *v = &GLOBAL(struct whole, c->argument[0]);
    GLOBAL(struct whole, c->argument[1]) = turned_whole(v->x, v->y, v->z);
}
static struct vector plus(struct vector a, struct vector b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

/* turn * at + from. The registers are what the game's code finds in them. */
struct vector placed(ref turn, const struct vector *at, struct vector from) {
    R0 = (uint32_t)from.x.bits;
    R1 = (uint32_t)from.y.bits;
    AR3 = (uint32_t)from.z.bits;
    turn_use(VIEW(struct turn, turn));
    return plus(turned_place(at), from);
}
PORT(004bcad0) {
    *EDIT(struct vector, AR0) = placed(AR1, VIEW(struct vector, AR2), *VIEW(struct vector, AR3));
    c->result = AR0;
}
PORT(004bcf20) {                                   /* with the turn that is in use */
    struct vector from = *VIEW(struct vector, AR3);
    R0 = (uint32_t)from.x.bits;
    R1 = (uint32_t)from.y.bits;
    AR1 = (uint32_t)from.z.bits;
    *EDIT(struct vector, AR0) = plus(turned_place(VIEW(struct vector, AR2)), from);
    c->result = AR0;
}

/* ---- where every part is ------------------------------------------------------------------------------------------------ */

enum { A_TURN = sizeof(struct turn) / 4 };
/* A part, and those that hang on it. `above` is how the one above it is turned, `from` its place. Motions that ask for it
 * get the place, or one that is fixed to the part, and how the part is turned. */
static void parts_from(ref part, ref above, struct vector from) {
    struct part *p = PART(part);
    ref turn = above;
    if (p->angles.x != 0.0_f || p->angles.y != 0.0_f || p->angles.z != 0.0_f) {
        AR0 = turn = above + A_TURN;
        AR1 = part + offsetof(struct part, angles) / 4;
        turn_by((p->flags & ANIMATED ? ROUND : ALWAYS) + (p->flags >> 24 & 7));
        if (LEAVE) return;
        turn_use(VIEW(struct turn, above));
        turn_times(VIEW(struct turn, turn), EDIT(struct turn, turn));
    }
    struct vector place = placed(above, &p->position, from);
    if (p->motion) {
        struct motion *m = MOTION(p->motion);
        R1 = m->flags;
        m->place = m->flags & PLACED ? placed(turn, &m->point, place) : place;
        if (m->flags & TURNED) m->turned = *VIEW(struct rotation, turn);
    }
    AR0 = part;
    R0 = p->children.last;
    MATCHES = !R0;
    if (R0) {
        for (ref child = R0, before; child; child = before) {
            before = VIEW(struct part, child)->siblings.previous;
            parts_from(child, turn, place);
            if (LEAVE) return;
        }
        AR0 = R0 = 0;
        set_flag(ZERO, 1);
    }
    AR1 = above;
    set_flag(CARRY, 0);
}
PORT(004b8630) { parts_from(AR0, AR1, *VIEW(struct vector, AR2)); }

/* The same for the whole object AR6. */
static void all_parts(void) {
    struct pointers kept = POINTERS;
    const struct object *o = OBJECT(AR6);
    AR0 = REF(TURN_STACK);
    AR1 = AR6 + offsetof(struct object, angles) / 4;
    turn_by(ALWAYS + (o->flags >> 24 & 7));
    if (LEAVE) return;
    if (o->flags & MIRRORED) turn_mirror(EDIT(struct turn, AR0));
    struct vector at = o->position;
    if (o->pose) at = placed(REF(TURN_STACK), VIEW(struct vector, o->pose), at);
    parts_from(o->parts, REF(TURN_STACK), at);
    if (LEAVE) return;
    for (int i = 0; i < 6; i++) POINTERS.ar[i] = kept.ar[i];
    set_flag(CARRY, 0);
}
PORT(004b8380) { all_parts(); }

/* How the object AR6 is turned, seen from the camera: for the pieces of a man blown to bits. What comes out is no rotation the
 * game can use. It has two numbers in a word, and each word is moved as if it held one. */
PORT(004b88f0) {
    enum { RESULT = 0x00533D38 };
    struct rotation &result = GLOBAL(struct rotation, RESULT), before = result;
    const struct object *o = OBJECT(AR6);
    ref ar1 = AR1;
    AR0 = REF(RESULT);
    AR1 = AR6 + offsetof(struct object, angles) / 4;
    turn_by(o->flags >> 24 & 15);
    if (LEAVE) return;
    R0 = o->flags;
    if (o->flags & MIRRORED) turn_mirror(EDIT(struct turn, AR0));
    struct turn it = GLOBAL(struct turn, RESULT);
    result = before;
    turn_use(&camera_turn_drawn);
    turn_times(&it, &GLOBAL(struct turn, RESULT));
    for (fixed &word : result.m) word.bits = (int32_t)((uint32_t)word.bits << 4);
    AR1 = ar1;
}
