/* The two fighters in the arena, once a frame: how far apart they are, which side the camera is on, and how they are kept
 * from walking through one another or over the edge.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

enum { ON_HIS_OWN = 0x80 };                        /* a state: thrown, say. Then none of this holds him. */

#define one_side    FLAT_APART(0x00533D68u, 0x0052B6A0u)     /* the places on the two sides */
#define other_side  FLAT_APART(0x0052B6B8u, 0x00528AD0u)
#define swapped     GLOBAL(uint32_t, 0x005386B0u)      /* the first fighter stands to the right on the screen */
#define comes_1     GLOBAL(fixed, 0x0052B6CCu)     /* for each: 1 if he walks towards the other, -1 away, or 0 */
#define comes_2     GLOBAL(fixed, 0x00535FE8u)

/* Frames for which these are left alone, for moves that need it. */
#define hold_side     GLOBAL(int32_t, 0x005383ACu)
#define hold_edge     GLOBAL(int32_t, 0x00535E74u)
#define hold_apart    GLOBAL(int32_t, 0x00535E14u)

/* ---- the edge ----------------------------------------------------------------------------------------------- */

#define last_place_1 FLAT_APART(0x005414E0u, 0x005414D8u)
#define last_place_2 FLAT_APART(0x00541500u, 0x00541504u)

/* A fighter who goes over the edge is put back where he was last inside. AR3 is where his distance is kept. */
static void hold_inside(ref fighter, ref distance) {
    AR2 = fighter;
    AR3 = distance;
    struct object *o = OBJECT(fighter);
    const flat_apart last = fighter == fighter_1 ? last_place_1 : last_place_2;
    F3 = o->position.x;
    F4 = o->position.z;
    F0 = F4 * F4 + F3 * F3;
    *EDIT(fixed, distance) = F0;
    F1 = edge;
    if (F1 > F0) {
        last = flat{o->position.x, o->position.z};
        return;
    }
    F2 = o->velocity.x;
    F3 = o->velocity.z;
    fixed x = F2 + o->position.x, z = F3 + o->position.z;
    F4 = x * x;
    F1 = z * z + F4;
    if (!(F1 > F0)) return;                        /* on his way back in */
    o->position.x = last.x;
    o->position.z = last.z;
    R2 = o->state;
    if (!(R2 & ON_HIS_OWN)) o->velocity.x = o->velocity.z = 0.0_f;
}
static void hold_both_inside(void) {
    hold_inside(AR0, GLOBAL(ref, 0x0053FFA0u));
    hold_inside(AR1, GLOBAL(ref, 0x0053FFA4u));
}

/* ---- each other ------------------------------------------------------------------------------------------------ */

/* Takes his last step back. */
static void step_back(ref fighter) {
    AR2 = fighter;
    struct object *o = OBJECT(fighter);
    o->position.x = o->position.x - o->velocity.x;
    F0 = o->position.z - o->velocity.z;
    F1 = o->velocity.z;
    o->position.z = F0;
}

/* Too far apart: whoever walks away stays. */
static void hold_together(void) {
    F0 = comes_1;
    AR2 = AR0;
    if (0.0_f > comes_1) step_back(AR0);
    AR2 = AR1;
    F0 = comes_2;
    if (0.0_f > comes_2) step_back(AR1);
}

/* Too close, and neither comes nearer: both move a little. */
PORT(004898a0) {
    F2 = 0.05_f;
    struct object *a = OBJECT(AR0), *b = OBJECT(AR1);
    a->position.x = towards[1].x * F2 + a->position.x;
    a->position.z = F2 * towards[1].z + a->position.z;
    b->position.x = F2 * towards[0].x + b->position.x;
    F1 = F2 * towards[0].z;
    b->position.z = F0 = F1 + b->position.z;
}

/* AR0 comes nearer and pushes AR1 along, unless that one is at the edge and AR0 on his way out too. */
static void push_along(void) {
    struct object *a = OBJECT(AR0), *b = OBJECT(AR1);
    F1 = b->position.z * b->position.z;
    F0 = F1 + b->position.x * b->position.x;
    F1 = edge - 4.0_f;
    if (!(F1 > F0)) {
        F2 = a->velocity.x;
        F4 = a->velocity.z;
        fixed x = F2 + a->position.x, z = F4 + a->position.z;
        F3 = z * z;
        F1 = F3 + x * x;
        if (!(F5 > F1)) {
            step_back(AR0);
            step_back(AR1);
            return;
        }
    }
    b->position.x = b->position.x + a->velocity.x;
    F2 = a->velocity.z;
    F3 = b->position.z + F2;
    b->position.z = F3;
}
PORT(00489a20) { push_along(); }
PORT(004899e0) {
    AR2 = AR0;
    AR0 = AR1;
    AR1 = AR2;
    R0 = R5;
    R5 = R6;
    R6 = R0;
    push_along();
}

/* Both come nearer: neither gets anywhere, and they are set a certain way apart. */
PORT(00489b90) {
    const struct object *a = OBJECT(AR0);
    F2 = towards[0].x * 0.4_f;
    F3 = towards[0].z * 0.4_f;
    OBJECT(AR1)->position.x = F2 + a->position.x;
    OBJECT(AR1)->position.z = F3 + a->position.z;
    step_back(AR0);
    step_back(AR1);
}

/* Which of the four it is. The table has a routine for each. */
static void hold_off(void) {
    R5 = GLOBAL(uint32_t, 0x005386F4u);            /* how far from the middle they are, for push_along */
    R6 = GLOBAL(uint32_t, 0x00533C84u);
    R0 = comes_1 > 0.0_f ? 2 : 0;
    F1 = comes_2;
    if (comes_2 > 0.0_f) R0++;
    AR2 = *VIEW(uint32_t, GLOBAL(ref, 0x0053FF8Cu) + R0);
    port_call(AR2);
}

PORT(00489c60) { step_back(AR2); }
PORT(00489cc0) { hold_both_inside(); }
PORT(00489d00) { hold_inside(AR2, AR3); }
PORT(00489e80) { hold_together(); }
PORT(00489830) { hold_off(); }

/* ---- where they stand -------------------------------------------------------------------------------------------- */

/* The camera keeps to its side of the line between the two: of the two places beside the middle, the one that is nearer
 * to where it was. */
static void choose_side(void) {
    F0 = middle.x;
    F1 = middle.z;
    fixed dx = towards[0].z, dz = towards[0].x;
    one_side = flat{F0 + dx, -dz + F1};
    other_side = flat{F0 + -dx, F1 + dz};
    fixed first = (one_side.z - camera_side.z) * (one_side.z - camera_side.z) + (one_side.x - camera_side.x) * (one_side.x - camera_side.x);
    F5 = (other_side.z - camera_side.z) * (other_side.z - camera_side.z);
    F4 = F5 + (other_side.x - camera_side.x) * (other_side.x - camera_side.x);
    camera_side = first > F4 ? other_side : one_side;
    F2 = middle.x;
    F3 = middle.z;
    F0 = camera_side.x - F2;
    F1 = camera_side.z - F3;
    camera_way = flat{F0, F1};
}

/* Is the first fighter to the right of the second, as the camera sees them? */
static void find_order(void) {
    AR2 = the_camera;
    const struct vector *eye = &OBJECT(AR2)->position, *a = &OBJECT(AR0)->position;
    F0 = towards[0].z;
    if (towards[0].z == 0.0_f) {
        F5 = eye->z;
        F4 = a->z;
    } else {
        F1 = towards[0].x;
        F0 = divide_of(F0, F1);
        F2 = a->x;
        F3 = a->z;
        F5 = eye->z - F3;
        F4 = F0 * (eye->x - F2);
    }
    swapped = R0 = F5 > F4;
}

/* Does a fighter walk towards the other? What counts is x, or z if he does not move along x. */
static fixed find_way(ref fighter, flat way) {
    const struct object *o = OBJECT(fighter);
    fixed result = 0.0_f;
    F0 = way.x;
    F1 = o->velocity.x;
    if (o->velocity.x == 0.0_f) {
        F0 = way.z;
        F1 = o->velocity.z;
    }
    if (F1 != 0.0_f) {
        F2 = 0.0_f > F0 ? -F0 : F0;
        F3 = F2 + (0.0_f > F1 ? -F1 : F1);
        F1 = F0 + F1;
        if (0.0_f > F1) F1 = -F1;
        if (F1 == F3) result = 1.0_f;               /* both go the same way */
        if (F3 > F1) result = -1.0_f;
    }
    return F4 = result;
}

/* Counts one down to 0. It was 0 already if this says so. */
static int over(int32_t *frames) {
    int was_over = *frames - 1 < 0;
    *frames = was_over ? 0 : *frames - 1;
    return was_over;
}

/* ---- every frame --------------------------------------------------------------------------------------------------- */

/* Process AR1 may have a routine that waits for him to land. */
static void land(void) {
    struct process *p = EDIT(struct process, AR1);
    AR2 = p->on_landing;
    if (!AR2) return;
    R0 = p->on_landing = 0;
    port_call(AR2);
}

/* The hook of a fighter, and his fall. */
static void fighter_frame(void) {
    if (!AR6) return;
    struct object *o = OBJECT(AR6);
    R0 = o->hook;
    if (o->hook) {
        AR0 = R0;
        port_call(AR0);
        if (LEAVE) return;
    }
    F1 = o->fall;
    if (o->fall == 0.0_f) return;
    F0 = o->velocity.y + o->fall;
    o->velocity.y = F0;
    if (0.0_f > F0) return;                         /* still on his way up */
    AR0 = o->parts;
    F3 = PART(AR0)->position.y;
    F1 = o->ground;
    F2 = (o->position.y + o->velocity.y) + F3;
    if (F1 > F2) return;
    o->velocity = o->spin = vector{0, 0, 0};
    o->fall = 0.0_f;
    o->position.y = o->ground;
    F1 = 0.0_f;
    F0 = PART(AR0)->position.y;
    PART(AR0)->position.y = 0.0_f;
    AR1 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    land();
}
PORT(00490cb0) { fighter_frame(); }
PORT(00490df0) { land(); }

static void both_frames(void) {
    AR6 = fighter_1;
    AR7 = fighter_1_process;
    fighter_frame();
    if (LEAVE) return;
    AR6 = fighter_2;
    AR7 = fighter_2_process;
    fighter_frame();
}
PORT(00490c70) { both_frames(); }

PORT(00489230) {
    AR0 = fighter_1;
    AR1 = fighter_2;
    if (!AR0 || !AR1) return;
    const struct object *a = OBJECT(AR0), *b = OBJECT(AR1);
    F4 = b->position.x - a->position.x;
    F5 = b->position.z - a->position.z;
    middle = flat{(a->position.x + b->position.x) * 0.5_f, (a->position.z + b->position.z) * 0.5_f};
    F3 = F5 * F5;
    F2 = F3 + F4 * F4;
    F1 = a->position.z;
    apart = root_of(F2);
    R1 = a->state;
    R2 = b->state | R1;
    if (apart != 0.0_f && !(R2 & ON_HIS_OWN)) {
        F6 = apart;
        towards[0].x = divide_of(F4, apart);
        towards[1].x = -towards[0].x;
        towards[0].z = divide_of(F5, apart);
        towards[1].z = -towards[0].z;
        R1 = b->state;
        R0 = R1 | a->state;
        over(&hold_side);
        R0 = (uint32_t)hold_side;
        if (!hold_side) choose_side();
    }
    find_order();
    comes_1 = find_way(AR0, towards[0]);
    comes_2 = find_way(AR1, towards[1]);

    int free_edge = over(&hold_edge);
    R0 = (uint32_t)hold_edge;
    if (free_edge) {
        hold_both_inside();
        F0 = apart;
        if (apart > 6.0_f) hold_together();
    }
    F1 = a->position.y;
    F2 = b->position.y - a->position.y;
    if (0.0_f > F2) F2 = -F2;
    if (!(F2 > 0.7_f)) {
        int free = over(&hold_apart);
        R2 = (uint32_t)hold_apart;
        if (free) {
            F0 = apart;
            if (0.5_f > apart) hold_off();
            if (LEAVE) return;
        }
    }
    both_frames();
}
