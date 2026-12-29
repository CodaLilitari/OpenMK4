/* Particles: a part drawn many times over, once for each of them. Sparks, drops and dust are made this way.
 *
 * All of them are on one chain at first. A part that needs some takes them from there and gives them back when it goes.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "memory.h"
#include "roster.h"

enum { PARTICLES = 400, IN_GOLD = 800, PARTICLE_WORDS = sizeof(struct particle) / 4 };
#define PARTICLE(r)      EDIT(struct particle, r)
#define spare_particles  GLOBAL(ref, 0x00535EA4u)

/* ---- the chain of spare ones ------------------------------------------------------------------------ */

void particles_init(void) {
    const ref first = extras.arcade ? REF(MORE_PARTICLES) : REF(0x00528AD8u);
    *EDIT(int32_t, scratch_a) = -PARTICLE_WORDS;
    ref after = 0;
    for (int i = (extras.arcade ? IN_GOLD : PARTICLES) - 1; i >= 0; i--) {
        ref particle = first + (ref)i * PARTICLE_WORDS;
        PARTICLE(particle)->next = after;
        after = particle;
    }
    AR0 = first;
    AR1 = scratch_a;
    IR0 = (uint32_t)-PARTICLE_WORDS;
    spare_particles = R0 = first;
}

/* Takes that many, or as many as there are: from AR0 to AR1, and R0 says how many. */
static void particles_take(uint32_t wanted) {
    uint32_t taken = 0;
    ref particle = AR0 = spare_particles;
    while (particle) {
        AR1 = particle;
        struct particle *p = PARTICLE(particle);
        p->position = p->velocity = vector{0, 0, 0};
        particle = p->next;
        if (++taken == wanted) {
            p->next = 0;
            break;
        }
    }
    if (taken) spare_particles = particle;
    R0 = taken;
    set_flag(ZERO, !taken);
}

/* Gives a part that many more. AR0 is the first of them, with zero set if there were none. */
void part_add_particles(ref part, uint32_t wanted) {
    uint32_t kept = AR1;
    particles_take(wanted);
    if (R0) {
        PARTICLE(AR1)->next = PART(part)->particles;
        PART(part)->particles = AR0;
    }
    AR1 = kept;
    set_flag(ZERO, !AR0);
}

/* The PC version takes half as many, if it is more than two. The arcade took them all. */
void part_add_half(ref part, uint32_t wanted) {
    R0 = wanted;
    if ((int32_t)R0 > 2 && !extras.arcade) R0 = (uint32_t)((int32_t)R0 / 2);
    part_add_particles(part, R0);
}

void part_free_particles(ref part) {
    ref first = PART(part)->particles;
    R0 = first;
    if (!first) return;
    ref last = first;
    for (;;) {
        ref next = PARTICLE(last)->next;
        if (!next) break;
        last = next;
    }
    PARTICLE(last)->next = spare_particles;
    spare_particles = R0 = first;
}

/* ---- moving them ------------------------------------------------------------------------------------- */

/* One frame for the particles of a part. They stand still while the game is paused. */
void part_step_particles(ref part) {
    if (paused_by) return;
    R0 = PART(part)->particles;
    while (R0) {
        struct particle *p = PARTICLE(R0);
        p->position.x += p->velocity.x;
        p->position.y += p->velocity.y;
        p->position.z += p->velocity.z;
        R0 = p->next;
    }
}

void particle_place(ref particle, ref at) {        /* one word after the other */
    uint32_t *to = &EDIT(uint32_t, particle)[offsetof(struct particle, position) / 4];
    const uint32_t *from = VIEW(uint32_t, at);
    to[0] = from[0];
    to[1] = from[1];
    to[2] = R0 = from[2];
}

void particle_throw(ref particle, ref velocity) {
    PARTICLE(particle)->velocity = *VIEW(struct vector, velocity);
    R0 = VIEW(uint32_t, velocity)[2];
}

/* A number from -limit up to limit. With no limit nothing is drawn. */
static fixed somewhere(fixed limit) { return F0 = limit == 0.0_f ? limit : random_around(limit); }

/* Puts each particle from AR0 on somewhere in a box around the middle of the part. */
void particles_scatter(ref box) {
    const struct vector *limit = VIEW(struct vector, box);
    R0 = AR0;
    while (AR0) {
        struct particle *p = PARTICLE(AR0);
        p->position.x = somewhere(limit->x);
        p->position.y = somewhere(limit->y);
        p->position.z = somewhere(limit->z);
        AR0 = R0 = p->next;
    }
}

/* What else is done to those from AR0 on: they are moved by the vector AR1, or put at the height 0. */
void particles_carry(void) {
    R1 = AR0;
    while (AR0) {
        struct particle *p = PARTICLE(AR0);
        const struct vector *by = VIEW(struct vector, AR1);
        p->position.x = by->x + p->position.x;
        p->position.y = by->y + p->position.y;
        p->position.z = F0 = by->z + p->position.z;
        AR0 = R1 = p->next;
    }
}
void particles_lie_down(void) {
    R0 = AR0;                                      /* on the PC it is only the first */
    if (AR0) PARTICLE(AR0)->position.y = 0.0_f;
    AR0 = 0;
}
void particles_slow(void) {
    R1 = AR0;
    while (AR0) {
        struct particle *p = PARTICLE(AR0);
        const struct vector *times = VIEW(struct vector, AR1);
        p->velocity.x = p->velocity.x * times->x;
        p->velocity.y = p->velocity.y * times->y;
        p->velocity.z = F0 = p->velocity.z * times->z;
        AR0 = p->next;
    }
}
/* The particle AR1 goes from the part AR0. If that has none, the original forgets what it has on the stack. */
void part_drop_particle(void) {
    stack_push(AR2);
    R0 = PART(AR0)->particles;
    if (!R0) return;
    if (AR1 == R0) {
        PART(AR0)->particles = R0 = PARTICLE(AR1)->next;
    } else {
        for (;;) {
            AR2 = R0;
            R0 = PARTICLE(AR2)->next;
            if (!R0 || AR1 == R0) break;
        }
        if (!R0) {
            AR2 = stack_pop();
            return;
        }
        PARTICLE(AR2)->next = R0 = PARTICLE(AR1)->next;
    }
    PARTICLE(AR1)->next = R0 = spare_particles;
    spare_particles = AR1;
    AR2 = stack_pop();
}
/* In Gold and the arcade these are F1, F2 and F3, and that is where the callers have them. The PC takes F0 to F2. */
void particle_at(void) {
    PARTICLE(AR0)->position = vector{F0, F1, F2};
    F0 = F2;
}

/* ---- bursts ------------------------------------------------------------------------------------------- */

struct burst {                                     /* how a bunch of particles flies */
    ref script;                                    /* of the part that is drawn */
    uint32_t routine;                              /* of the process that looks after it */
    uint32_t count;
    struct vector box;                             /* where they begin, around the middle */
    struct vector angles, angles_spread;           /* which way they go: this, give or take that */
    struct vector speed, speed_spread;
};

/* Gives each particle from AR0 on a direction and a speed. */
void particles_burst(ref first, ref burst) {
    const struct burst *b = VIEW(struct burst, burst);
    ref speed = scratch_a, angles = scratch_b, facing = scratch_rotation;
    R0 = first;
    for (ref particle = first; particle;) {
        struct vector *v = VECTOR(speed), *a = VECTOR(angles);
        v->x = b->speed.x + somewhere(b->speed_spread.x);
        v->y = b->speed.y + somewhere(b->speed_spread.y);
        v->z = b->speed.z + somewhere(b->speed_spread.z);
        a->x = angle_wrap_r0(b->angles.x + somewhere(b->angles_spread.x));
        a->y = angle_wrap_r0(b->angles.y + somewhere(b->angles_spread.y));
        a->z = angle_wrap_r0(b->angles.z + somewhere(b->angles_spread.z));
        rotation_from_angles(facing, angles);
        rotate(particle + offsetof(struct particle, velocity) / 4, facing, speed);
        R0 = PARTICLE(particle)->next;
        if (!R0) break;
        particle = R0;
    }
}

/* Where the process AR0 is to set off its bursts: at object AR4, or at the place AR4 points at. */
void process_place(ref process, ref place) {
    EDIT(struct process, process)->place = *VIEW(struct vector, place);
    R0 = VIEW(uint32_t, place)[2];
}
void process_place_at(ref process, ref object) {
    process_place(process, object + offsetof(struct object, position) / 4);
}
void process_place_still(ref process) {
    EDIT(struct process, process)->velocity = vector{0, 0, 0};
    R0 = 0;
}

/* An object goes where the running process says, and as fast. */
static void object_place_by_process(ref object) {
    const struct process *self = VIEW(struct process, AR7);
    OBJECT(object)->position = self->place;
    OBJECT(object)->velocity = self->velocity;
}

/* An object full of particles, placed by the running process, and a process with the id in R4 that looks after it. */
static void burst_of(ref burst, uint32_t count) {
    struct pointers kept = POINTERS;
    const struct burst *b = VIEW(struct burst, burst);
    AR3 = burst;
    const uint32_t r4 = R4;                        /* the kind of these, and in the engine also whose blood it is (roster.h) */
    R4 = r4 & ~(uint32_t)NOTES;
    if (object_from_script(b->script)) {
        ref object = AR6;
        OBJECT(object)->kind = R4;
        OBJECT(object)->flags |= r4 & NOTES;
        object_place_by_process(object);
        OBJECT(object)->light = effect_light;
        AR2 = b->routine;
        R2 = R4;
        process_create(AR2);
        if (FLAGS & CARRY) {
            object_free_quietly(object);
        } else {
            object_show_world(object);
            if (LEAVE) return;
            ref part = AR0 = OBJECT(object)->parts;
            PART(part)->flags |= 0x4000;
            R1 = count;
            if ((int32_t)R1 > 2 && !extras.arcade) R1 = (uint32_t)((int32_t)R1 / 3);         /* a third, and of that a half */
            never_busy();
            R0 = R1;
            if (R1) {
                part_add_half(part, R1);
                if (AR0) {
                    ref first = AR0;
                    particles_scatter(burst + offsetof(struct burst, box) / 4);
                    particles_burst(first, burst);
                }
            }
        }
    }
    if (LEAVE) return;
    R4 = r4;
    POINTERS = kept;
}

/* ---- where they stand in the game --------------------------------------------------------------------- */

PORT(0049cd30) { particles_init(); }
PORT(0049cdf0) { particles_take(R0); }
PORT(0049cf60) { part_add_particles(AR0, R0); }
PORT(0049d070) { part_add_half(AR0, R0); }
PORT(0049d090) { part_free_particles(AR0); }
PORT(0049d1f0) { part_step_particles(AR0); }
PORT(0049d2c0) { particle_place(AR0, AR1); }
PORT(0049d300) { particle_at(); }
PORT(0049d330) { particle_throw(AR0, AR1); }
PORT(0049d420) { particles_lie_down(); }
PORT(0049d140) { part_drop_particle(); }
PORT(0049d370) { particles_scatter(AR1); }
PORT(0049d670) { particles_burst(AR0, AR1); }
/* All of them on the list AR0 are moved by the vector AR1, or their velocities are multiplied by it. Nothing in the game asks for
 * it any more. */
PORT(0049d440) {
    for (; (R1 = AR0); AR0 = EDIT(struct particle, AR0)->next) {
        struct particle *it = EDIT(struct particle, AR0);
        const struct vector *by = VIEW(struct vector, AR1);
        it->position.x = by->x + it->position.x;
        it->position.y = by->y + it->position.y;
        it->position.z = F0 = by->z + it->position.z;
        MATCHES = it->next != 0;
    }
}
PORT(0049d540) {
    R1 = AR0;
    for (; AR0; AR0 = EDIT(struct particle, AR0)->next) {
        struct particle *it = EDIT(struct particle, AR0);
        const struct vector *by = VIEW(struct vector, AR1);
        it->velocity.x = it->velocity.x * by->x;
        it->velocity.y = it->velocity.y * by->y;
        it->velocity.z = F0 = it->velocity.z * by->z;
    }
}
PORT(0049d8d0) { object_place_by_process(AR6); }
PORT(0040a7e0) { process_place_at(AR0, AR4); }
PORT(0040a870) { process_place(AR0, AR4); }
PORT(0040a8b0) { process_place_still(AR0); }
void burst_begin(ref burst) { burst_of(burst, VIEW(struct burst, burst)->count); }
PORT(0049d930) { burst_begin(AR1); }
PORT(0049dbe0) { burst_of(AR1, R5); }              /* the running process says how many */

/* A process that sets off bursts by the script in AR5. Each word has the burst and how many frames to wait after it. */
static void script_of_bursts(uint32_t routine, int own_count) {
    step_now();
    for (;;) {
        uint32_t word = R0 = *VIEW(uint32_t, AR5++);
        if (!word) {
            process_end_self();
            return;
        }
        AR2 = R1 = (uint32_t)((int32_t)word >> 24);
        AR1 = R0 = word & 0xFFFFFF;
        if (AR1) burst_of(AR1, own_count ? R5 : VIEW(struct burst, AR1)->count);
        if (LEAVE) return;
        if (AR2) break;
    }
    process_sleep(AR2, routine, 1);
}
PORT(0049db30) { script_of_bursts(0x0049DB30u, 0); }
PORT(0049dde0) { script_of_bursts(0x0049DDE0u, 1); }
