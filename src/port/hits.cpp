/* What flies off a fighter who is hit: drops and splashes of blood, and flashes.
 *
 * Up is negative, and the ground is at 0.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum { FLASH = 114 };                              /* a kind of object */
#define GRAVITY     0.0035_f

/* ---- drops ---------------------------------------------------------------------------------------------- */

/* About the length of (x, y). Such a sum takes the longer side times 0.96 and the shorter times 0.4, but the original
 * never looks which one is longer. */
fixed about_length(fixed x, fixed y) {
    if (0.0_f > x) x = -x;
    if (0.0_f > y) y = -y;
    return times_constant(y, 62940) + times_constant(x, 26070);
}

/* A drop falls a little faster and turns the way it falls. */
static void drop_fall(ref drop) {
    struct object *o = OBJECT(drop);
    F3 = o->velocity.y + GRAVITY;
    o->velocity.y = F3;
    F2 = about_length(o->velocity.x, o->velocity.z);
    o->angles.x = angle_wrap_r0(quarter_turn + direction_of(F2, F3));
}

/* On the ground it stops, and becomes a spot. */
#define SPOT REF(0x004D3AECu)
static void drop_land(ref drop) {
    object_stand_still(drop);
    OBJECT(drop)->position.y = OBJECT(drop)->angles.x = 0.0_f;
}

/* A drop with a process of its own. */
PORT(00411280) {
    struct object *o = OBJECT(AR6);
    if (!step_now()) {
        o->angles.y = random_float(full_turn);
        o->angles.x = random_float(0.35_f) + 0.15_f;
        AR2 = AR7 + offsetof(struct process, velocity) / 4;
        struct vector *v = VECTOR(AR2);
        v->x = v->z = 0.0_f;
        v->y = random_float(0.03_f) - 0.1_f;
        AR1 = scratch_rotation;
        AR0 = AR6 + offsetof(struct object, velocity) / 4;
        rotation_from_angles(AR1, AR6 + offsetof(struct object, angles) / 4);
        rotate(AR0, AR1, AR2);
        AR1 += 7;
    } else if (0.0_f > o->position.y) {
    } else {
        drop_land(AR6);
        AR1 = PART(o->parts)->motion;
        motion_set_script(AR1, SPOT);
        process_end();
        return;
    }
    drop_fall(AR6);
    AR0 = o->parts;
    part_step_particles(AR0);
    process_sleep(1, 0x00411280u, 1);
}

/* A drop that moves as it is drawn: AR0 is its part and AR1 the motion. It goes when it gets too near to the camera. */
void drop_draw(void) {
    if (paused_by) return;
    uint32_t ar6 = AR6, r3 = R3;
    AR6 = part_object(AR0);
    struct object *o = OBJECT(AR6);
    if (!(o->depth > 0.8_f)) {
        object_free_quietly(AR6);
        AR0 = 0;
    } else {
        drop_fall(AR6);
        F0 = o->position.y;
        if (!(0.0_f > o->position.y)) {
            drop_land(AR6);
            motion_set_script(AR1, SPOT);
            MOTION(AR1)->draw = 0;
        }
    }
    R3 = r3;
    AR6 = ar6;
}
PORT(00411890) { drop_draw(); }

/* Drops from object AR4 towards the camera. */
PORT(00411a50) {
    if (!blood_is_on) return;
    uint32_t kept[7];
    memcpy(kept, VIEW(uint32_t, REF(0x0053FFF0u)), sizeof kept);
    AR5 = 4;
    never_busy();
    AR3 = the_camera;
    for (;;) {
        if (!object_from_script(REF(0x004D3AD8u))) break;
        struct object *o = OBJECT(AR6);
        bleeds(AR6, AR4);
        o->kind = BLOOD;
        o->light = the_camera;                     /* which is no light: it is drawn as it is */
        o->flags |= 0x4000;
        object_go_to(AR6, AR4);
        o->position.y = OBJECT(AR4)->position.y - 0.1_f;
        o->velocity.y = random_float(0.02_f) - 0.1_f;
        F4 = OBJECT(AR3)->position.x + random_around(0.4_f);
        F5 = OBJECT(AR3)->position.z + random_around(0.4_f);
        towards_place();
        fixed speed = random_float(0.1_f) + 0.08_f;
        F4 = F4 * speed;
        F5 = speed * F5;
        o->velocity.x = F2 = F4;
        o->velocity.z = F3 = F5;
        o->angles.y = angle_wrap_r0(direction_of(F2, F3) - quarter_turn);
        AR0 = o->parts;
        PART(AR0)->flags &= ~0x600u;
        AR1 = PART(AR0)->motion;
        MOTION(AR1)->draw = R0 = 0x00411890u;
        drop_draw();
        uint32_t ar0 = AR0;
        object_show_world(AR6);
        if (LEAVE) return;
        AR0 = ar0;
        if ((int32_t)--AR5 < 0) break;
    }
    if (LEAVE) return;
    memcpy(&GLOBAL(uint32_t, 0x0053FFF0u), kept, sizeof kept);
}

/* A drop that hangs in the air and rises slowly. */
PORT(00411530) {
    object_sized();
    MOTION(AR1)->size = 0.5_f;
    MOTION(AR1)->draw = 0x0049D1F0u;               /* only its particles move */
    OBJECT(AR6)->velocity.y = F0 = -0.005_f;
    process_end();
}

/* ---- splashes ------------------------------------------------------------------------------------------- */

struct splash {                                    /* one after the other flies off in about the same direction */
    ref script;
    uint32_t draw;
    fixed size;
    uint32_t wait;                                 /* frames between two */
    uint32_t count;
    uint32_t particles;
    fixed box;                                     /* the particles begin in it */
    fixed height;                                  /* added to that of the fighter */
    fixed spread;
    struct vector velocity;
};

/* A splash off object AR6, away from the other fighter: a process with the numbers at R0. */
static void splash_begin(void) {
    AR5 = R0;
    process_start(0x004109B0u, 47);
    AR7 = AR0;
    AR0 = opponent_of(AR6);
    F2 = OBJECT(AR0)->angles.y;
    AR2 = scratch_rotation;
    F2 = angle_wrap(F2);
    rotation_upright_of(AR2);
    int mirrored = OBJECT(AR0)->flags & MIRRORED;
    AR0 = AR2;
    if (mirrored) vector_negate(AR0);
    AR0 = AR7 + offsetof(struct process, local) / 4;
    AR1 = AR2;
    AR2 = AR5 + offsetof(struct splash, velocity) / 4;
    rotate(AR0, AR1, AR2);
    AR1 += 7;
}
PORT(004108a0) { splash_begin(); }

void splash_with(uint32_t numbers) {
    R0 = REF(numbers);
    splash_begin();
}
PORT(00409d80) { splash_with(0x004D4ED0u); }
PORT(00409dc0) { splash_with(0x004D4F90u); }

/* One piece of it, from the fighter AR4. False if there was no room. */
static int splash_piece(const struct splash *s) {
    F0 = random_float(0.15_f) + 0.88_f;
    never_busy();
    if (!object_from_script(s->script)) return 0;
    struct object *o = OBJECT(AR6);
    const struct vector *velocity = (const struct vector *)SELF->local;
    bleeds(AR6, AR4);
    o->kind = BLOOD;
    object_go_to(AR6, AR4);
    o->position.y = s->height + o->position.y;
    o->velocity.x = velocity->x + random_around(s->spread);
    o->velocity.y = velocity->y + random_around(s->spread);
    o->velocity.z = velocity->z + random_around(s->spread);
    AR0 = o->parts;
    AR1 = PART(AR0)->motion;
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED;
    m->size = s->size;
    m->draw = s->draw;
    if (s->particles) {
        part_add_half(AR0, s->particles);
        if (AR0) AR1 = scratch_a;
        while (AR0) {
            struct vector *v = VECTOR(AR1);
            v->x = random_around(s->box);
            v->y = random_around(s->box);
            v->z = random_around(s->box);
            particle_throw(AR0, AR1);
            particle_place(AR0, AR1);
            R0 = *VIEW(ref, AR0);
            AR0 = R0;
        }
    }
    object_show_last(AR6);
    return 1;
}

PORT(004109b0) {
    const struct splash *s = VIEW(struct splash, AR5);
    if (step_now()) goto next;
    R4 = s->count;
    for (;;) {
        if (!splash_piece(s)) break;
        AR2 = s->wait;
        set_flag(ZERO, !AR2);
        if (AR2) {
            process_sleep(AR2, 0x004109B0u, 1);
            return;
        }
    next:
        if ((int32_t)--R4 <= 0) break;
    }
    if (!LEAVE) process_end();
}

/* ---- flashes --------------------------------------------------------------------------------------------- */

/* A flash on the fighter AR4, two pictures of it upside down to each other. It goes off away from the other fighter.
 * Zero is set if there was no room. */
void flash_begin(void) {
    if (!object_from_script(REF(0x004D39E8u))) return;
    bleeds(AR6, AR4);
    AR6 = AR0;
    AR1 = REF(0x005104B8u);
    part_from_mesh(AR1);
    if (AR0) {
        PART(AR0)->flags |= 0x600;
        if (!part_add_motion(AR0)) {
            object_free(AR0);                      /* a slip of the original: that is a part */
            return;
        }
        MOTION(AR1)->flags |= SIZED;
        MOTION(AR1)->size = 0.7_f;
        AR1 = OBJECT(AR6)->parts;
        list_prepend(AR1, AR0);
        PART(AR0)->angles.z = half_turn;
    }
    object_sized();
    MOTION(AR1)->size = 0.7_f;
    struct object *o = OBJECT(AR6);
    o->kind = FLASH;
    o->flags |= old_random >> 16 & MIRRORED;
    object_go_to(AR6, AR4);
    o->position.y = OBJECT(AR4)->position.y - 0.6_f;
    const struct flat back = towards[AR4 == fighter_2];
    o->velocity.x = F1 = back.x * -0.05_f;
    o->velocity.z = F2 = back.z * -0.05_f;
    object_show_last(AR6);
}
PORT(00410fb0) { flash_begin(); }

static void flash_nudge(fixed steps) {
    camera_forward(steps);
    struct object *o = OBJECT(AR6);
    o->velocity.x = F0 = o->velocity.x + F0;
    o->velocity.z = F1 = o->velocity.z + F1;
}

/* A large flash that comes towards the camera, and a small one that goes away from it. */
PORT(00410e80) {
    flash_begin();
    if (LEAVE || FLAGS & ZERO) return;
    flash_nudge(-0.04_f);
    flash_begin();
    if (LEAVE || FLAGS & ZERO) return;
    AR0 = OBJECT(AR6)->parts;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->size = 0.25_f;
    AR0 = PART(AR0)->children.last;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->size = 0.25_f;
    flash_nudge(0.04_f);
}

/* Bursts of particles from object AR6, by the script AR5. */
static void bursts_from_object(void) {
    R4 = BLOOD;
    process_start(0x0049DB30u, 192);
    if (FLAGS & CARRY) return;
    struct process *p = EDIT(struct process, AR0);
    p->r4 |= note_of(AR6);
    p->place = OBJECT(AR6)->position;
    p->place.y = OBJECT(AR6)->position.y - 0.4_f;
    process_place_still(AR0);
}
PORT(00411210) { bursts_from_object(); }
PORT(004111f0) { AR5 = REF(0x004D3C20u); bursts_from_object(); }
void bursts_of_blood(void) {
    if (!blood_is_on) return;
    AR5 = REF(0x004D3C38u);
    bursts_from_object();
}
PORT(004111d0) { bursts_of_blood(); }

/* One of the ways to bleed, by number: a list of routines, which get the fighter in AR4. */
void bleed(void) {
    if (!blood_is_on) return;
    struct pointers kept = POINTERS;
    AR4 = AR6;
    AR0 = R0 + REF(0x004D3818u);
    R0 = *VIEW(uint32_t, AR0);
    port_call(R0);
    if (!LEAVE) POINTERS = kept;
}
PORT(0040a470) { bleed(); }
