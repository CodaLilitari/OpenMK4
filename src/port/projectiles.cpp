/* Projectiles, and what they leave behind: rings, trails and smoke.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* A picture of AR6 that is drawn after the world, sized and turning, by a routine that also changes it. */
void picture_begin(fixed size, fixed spin, uint32_t draw) {
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->flags |= 0x40;
    AR1 = PART(AR0)->motion;
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED | TURNS;
    m->size = size;
    m->spin.z = spin;
    m->shade = 255;
    m->draw = R0 = draw;
    process_end();
}
void picture_leave_world(void) {
    AR0 = AR6;
    object_leave_list(AR0);
    object_show(drawn_fe0c, AR0);
}

/* The purple blast of a projectile that hits: a glow, bursts of particles and two rings. */
void purple_blast(void) {
    glow_add(0xFB43FB);
    glow_from(AR6);
    struct pointers kept = POINTERS;
    AR4 = AR6;
    AR5 = REF(0x004D4908u);
    R4 = 193;
    process_start(0x0049DB30u, 192);
    if (!(FLAGS & CARRY)) {
        process_place_at(AR0, AR4);
        F1 = 0.3_f;
        struct vector *velocity = &EDIT(struct process, AR0)->velocity;
        const struct vector *was = &OBJECT(AR4)->velocity;
        velocity->x = was->x * 0.3_f;
        velocity->y = was->y * 0.3_f;
        velocity->z = F0 = was->z * 0.3_f;
    }
    POINTERS = kept;
}
PORT(0040fe40) { purple_blast(); }

/* A ring that grows to a certain size. */
PORT(0040ff70) {
    picture_leave_world();
    picture_begin(0.75_f, 0.03_f, 0x00410040u);
}
PORT(00410040) {
    if (!paused_by) {
        fixed size = MOTION(AR1)->size + 0.01_f;
        MOTION(AR1)->size = size > 1.2_f ? 1.2_f : size;
        part_step_particles(AR0);
    }
    part_shade(AR1);
}

/* One that shrinks, spins fast, and goes away from the camera. */
PORT(00410090) {
    picture_leave_world();
    camera_forward(0.05_f);
    OBJECT(AR6)->velocity.x = F0;
    OBJECT(AR6)->velocity.z = F1;
    picture_begin(0.35_f, 2.4_f, 0x004101A0u);
}
PORT(004101a0) {
    if (!paused_by) {
        MOTION(AR1)->size = MOTION(AR1)->size + -0.01_f;
        part_step_particles(AR0);
    }
    part_shade(AR1);
}

/* The purple trail of a projectile: a picture stays behind and fades. */
void purple_trail(void) {
    never_busy();
    glow_add(0x3E103E);
    glow_from(AR6);
    uint32_t ar4 = AR4, ar6 = AR6;
    AR4 = AR6;
    if (object_from_script(REF(0x004D4890u))) {
        struct object *o = OBJECT(AR6);
        o->kind = 66;
        object_go_to(AR6, AR4);
        o->angles.z = random_float(full_turn);
        camera_forward(0.001_f);
        o->velocity.x = F0;
        o->velocity.z = F1;
        part_and_motion_with(R0 = 1);
        struct motion *m = MOTION(AR1);
        m->flags |= SIZED;
        m->size = 0.5_f;
        m->shade = 255;
        m->draw = R0 = 0x00413930u;
        AR0 = AR6;
        object_show(drawn_fe0c, AR0);
    }
    if (LEAVE) return;
    AR6 = ar6;
    AR4 = ar4;
}
PORT(00413760) { purple_trail(); }
PORT(00413930) {
    if (!paused_by) {
        int32_t shade = (int32_t)MOTION(AR1)->shade - 25;
        MOTION(AR1)->shade = R0 = shade < 0 ? 0 : (uint32_t)shade;
    }
    part_shade(AR1);
}
