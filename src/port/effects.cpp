/* Effects: pieces that burn, sparks, rings, trails, smoke, blood and lightning.
 *
 * Most are a picture or a few that a script makes (object_from_script), each a flat piece that is drawn towards the
 * camera. It fades, grows or shrinks either by a routine that is called whenever it is drawn (motion.draw) or by a
 * process of its own. Many carry particles: then the picture is drawn once for each.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"

/* The object is gone, and the process with it. */
void vanish(void) {
    object_free_quietly(AR6);
    process_end();
}
PORT(00471660) { vanish(); }

/* ---- a part comes off ------------------------------------------------------------------------------------------ */

/* The object AR0 is what the part with the motion AR2 shows. It goes where that part is and is turned the same way. The
 * two pointers below it on the arcade's stack go back into AR2 and AR1. */
static void part_as_object(void) {
    MOTION(AR2)->flags |= TURNED;
    motions_start_over();
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    ref was = AR2;
    MOTION(was)->flags &= ~(uint32_t)TURNED;
    OBJECT(AR0)->position = VIEW(struct motion, was)->place;
    AR1 = OBJECT(AR0)->parts;
    R1 = 0x0C000000;                               /* it is drawn by the whole rotation */
    PART(AR1)->flags = R0 = (PART(AR1)->flags & ~0x0F000000u) | R1;
    F0 = PART(AR1)->angles.x = 1.0_f;
    AR1 = PART(AR1)->motion;
    for (int i = 0; i < 5; i++) MOTION(AR1)->turned.m[i] = VIEW(struct motion, was)->turned.m[i];  /* only the first five of nine */
    AR1 += offsetof(struct motion, turned) / 4;
    object_show_world(AR0);
    if (LEAVE) return;
    set_flag(ZERO, !AR0);
    AR2 = stack_pop();
    AR1 = stack_pop();
}
PORT(004094d0) { part_as_object(); }

/* The same for the part number R0 of object AR6. The first makes a new object, with a hand of only one part for one, the
 * second a whole model. If there is none left, the original forgets what it has on the stack. */
void part_to_object(void) {
    stack_push(AR1);
    stack_push(AR2);
    part_and_motion_with(R0);
    AR2 = AR1;
    ref ar6 = AR6;
    AR1 = PART(AR0)->mesh;
    object_from_model_numbered();
    if (LEAVE) return;
    AR6 = ar6;
    if (FLAGS & ZERO) return;
    part_as_object();
}
PORT(00409420) { part_to_object(); }
void part_to_model(void) {
    stack_push(AR1);
    stack_push(AR2);
    part_and_motion_with(R0);
    AR2 = AR1;
    AR1 = PART(AR0)->mesh;
    object_from_mesh();
    if (LEAVE || FLAGS & ZERO) return;
    if (object_number_parts(AR0)) object_add_motions(AR0);
    if (FLAGS & ZERO) return;
    part_as_object();
}
PORT(004096b0) { part_to_model(); }

/* ---- more splashes (hits.cpp) ------------------------------------------------------------------------------------ */

PORT(00409c90) { c->result = (uint32_t)(about_length(number_in(c->argument[0]), number_in(c->argument[1]))).bits; }

/* Off object AR6 towards the side of the picture that he turns his back to, whatever the camera does. */
static void splash_sideways(void) {
    AR5 = R0;
    process_start(0x004109B0u, 47);
    AR7 = AR0;
    AR0 = the_camera;
    F0 = -OBJECT(AR0)->angles.y;
    R1 = OBJECT(AR6)->flags;
    if (OBJECT(AR6)->flags & MIRRORED) F0 = half_turn + F0;
    F2 = angle_wrap_r0(F0);
    AR2 = scratch_rotation;
    rotation_upright_of(AR2);
    AR0 = AR7 + offsetof(struct process, local) / 4;
    AR1 = AR2;
    AR2 = AR5 + 9;                                 /* the splash's velocity */
    rotate(AR0, AR1, AR2);
    AR1 += 7;
}
PORT(004107d0) { splash_sideways(); }
PORT(00409cf0) {
    R0 = REF(0x004D4F00u);
    splash_sideways();
    R0 = REF(0x004D4F30u);
    splash_sideways();
}
PORT(00409d20) { R0 = REF(0x004D4E40u); splash_sideways(); }
PORT(00409d40) { splash_with(0x004D4E70u); }
PORT(00409d60) { splash_with(0x004D4EA0u); }
PORT(00409da0) { splash_with(0x004D4F60u); }
PORT(00409de0) { splash_with(0x004D4FC0u); }
PORT(00409e00) { splash_with(0x004D4FF0u); }
PORT(00409e20) { splash_with(0x004D5020u); }
PORT(00409e40) { splash_with(0x004D5050u); }
PORT(00409e60) { splash_with(0x004D5080u); }
PORT(00409e80) { splash_with(0x004D50B0u); }
PORT(00409ea0) { splash_with(0x004D50E0u); }
PORT(00409ec0) { splash_with(0x004D5110u); }
PORT(00409ee0) { splash_with(0x004D5140u); }
PORT(00409f00) { splash_with(0x004D5170u); }

/* Two flashes at the opponent's hand, a large one towards the camera and a small one behind it. */
static int flash_from_hand(fixed size) {
    flash_begin();
    if (LEAVE || FLAGS & ZERO) return 0;
    AR0 = scratch_a;
    struct object *o = OBJECT(AR6);
    o->velocity = *VIEW(struct vector, AR0);
    o->position = VIEW(struct motion, AR2)->place;
    F0 = o->position.z;
    part_and_motion_with(R0 = 1);
    if (LEAVE) return 0;
    MOTION(AR1)->size = size;
    R0 = REF(0x004D3A60u);
    motion_set_script(AR1, R0);
    AR0 = PART(AR0)->children.last;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->size = size;
    return 1;
}
static void flashes_at_him(void) {
    AR6 = AR0 = opponent_of(AR6);
    AR4 = AR6;
    motions_start_over();
    if (LEAVE) return;
    motion_with(R0 = 3);
    AR2 = AR1;
    R0 = MOTION(AR2)->flags |= 36;
    MOTION(AR2)->point = vector{0.0_f, -0.2_f, 0.0_f};
    F0 = 0.0_f;
    parts_find_places();
    if (LEAVE) return;
    AR0 = scratch_a;
    flat_apart back = towards[AR6 == fighter_1];
    F1 = back.x;
    F2 = back.z;
    F0 = random_float(0.02_f) + 0.02_f;
    VECTOR(AR0)->x = F1 = F1 * F0;
    VECTOR(AR0)->z = F2 = F0 * F2;
    VECTOR(AR0)->y = random_around(0.03_f);
    if (!flash_from_hand(0.4_f)) return;
    camera_forward(-0.015_f);
    OBJECT(AR6)->velocity.x = F0 = OBJECT(AR6)->velocity.x + F0;
    OBJECT(AR6)->velocity.z = F1 = OBJECT(AR6)->velocity.z + F1;
    if (!flash_from_hand(0.15_f)) return;
    camera_forward(0.01_f);
    F3 = 20.0_f;
    OBJECT(AR6)->position.x = F4 = OBJECT(AR6)->position.x + F0 * 20.0_f;
    OBJECT(AR6)->position.z = F4 = OBJECT(AR6)->position.z + 20.0_f * F1;
    OBJECT(AR6)->velocity.x = F0 = OBJECT(AR6)->velocity.x + F0;
    OBJECT(AR6)->velocity.z = F1 = OBJECT(AR6)->velocity.z + F1;
}
PORT(00409f20) { flashes_at_him(); }

/* ---- small things ---------------------------------------------------------------------------------------------- */

PORT(0040a4d0) {
    not_busy();
}
PORT(0040a4f0) { R0 = MOTION(AR1)->script = 0; }
PORT(0040a510) { PART(AR0)->flags &= ~(uint32_t)UNSEEN; }
/* The picture's shade is what the running process has in its third word from now on. */
void shade_from_process(void) {
    struct process *self = SELF;
    self->local[0] = 2;
    self->local[1] = 0x18CE0000;
    self->local[2] = R0 = 255;
    ref motion = PART(OBJECT(AR6)->parts)->motion;
    set_flag(ZERO, !motion);
    if (!motion) return;
    MOTION(motion)->draw = 0;
    MOTION(motion)->shade = R0 = AR7 + offsetof(struct process, local) / 4;
}
PORT(0040a520) { shade_from_process(); }
/* It gets darker by so much. */
void fades(uint32_t by) {
    int32_t left = (int32_t)SELF->local[2] - (int32_t)by;
    SELF->local[2] = R0 = left < 0 ? 0 : (uint32_t)left;
}

/* So far to the side, as the camera sees it. */
static void camera_sideways(void) {
    ref ar0 = AR0;
    F3 = -F0;
    AR0 = the_camera;
    F2 = OBJECT(AR0)->angles.y;
    sine_and_cosine();
    F2 = F1 * F3;
    F1 = F3 * F0;
    F0 = -F2;
    AR0 = ar0;
}
PORT(0040a730) { camera_sideways(); }

PORT(0040a830) { place_at_ar4(); }

/* ---- pieces that burn ------------------------------------------------------------------------------------------ */

enum { SMOKES = 0x2000 };                          /* an object that leaves flames behind */

/* A flame stays behind the piece AR2, if that still burns, with one particle for each step it has flown. */
static void flame_behind(void) {
    F0 = random_float(0.1_f) + 0.88_f;
    never_busy();
    ref ar6 = AR6;
    R0 = OBJECT(AR2)->flags;
    if (R0 & SMOKES && object_from_script(REF(0x004D3F38u))) {
        struct object *flame = OBJECT(AR6);
        const struct object *piece = VIEW(struct object, AR2);
        flame->state = AR2;
        flame->kind = 65;
        struct motion *m = picture(CLOSE, SIZED | TURNS, 0.15_f);
        m->spin.z = 0.2_f;
        flame->position = piece->position;
        F1 = 0.35_f;
        flame->velocity.x = piece->velocity.x * 0.35_f;
        flame->velocity.y = 0.35_f * piece->velocity.y;
        flame->velocity.z = F0 = 0.35_f * piece->velocity.z;
        show_plain(96);
        AR0 = flame->parts;
        R0 = 1;
        part_add_particles(AR0, 1);
        if (!(FLAGS & ZERO)) {
            AR1 = scratch_a;
            F1 = F2 = F3 = 0.0_f;
            for (;;) {
                F1 = flame->velocity.x * -4.0_f + F1;
                F2 = flame->velocity.y * -4.0_f + F2;
                F3 = F0 = flame->velocity.z * -4.0_f + F3;
                particle_at();
                AR0 = *VIEW(ref, AR0);
                set_flag(ZERO, !AR0);
                if (!AR0) break;
            }
        }
    }
    if (LEAVE) return;
    AR6 = ar6;
}
PORT(0040b020) { flame_behind(); }
PORT(0040b3c0) {                            /* one more, where a flame was drawn */
    AR6 = part_object(AR0);
    AR2 = OBJECT(AR6)->state;
    flame_behind();
}

/* Five pieces fly off the missile AR6 in all directions, and a process looks after them. */
static void pieces_fly(uint32_t routine) {
    struct pointers kept = POINTERS;
    AR4 = AR6;
    if (bursts(REF(0x004D40B8u))) {
        process_place_at(AR0, AR4);
        struct process *p = EDIT(struct process, AR0);
        const struct object *missile = VIEW(struct object, AR4);
        F1 = -0.05_f;
        p->velocity.x = -halved(missile->velocity.x);
        p->velocity.z = -halved(missile->velocity.z);
        p->velocity.y = F0 = -0.1_f;
        process_start(routine, 39);
        if (!(FLAGS & CARRY)) {
            AR7 = AR0;
            R5 = 5;
            for (R4 = 0;;) {
                AR1 = REF(0x00509760u);
                object_from_model();
                if (LEAVE) return;
                if (FLAGS & ZERO) break;
                AR6 = AR0;
                struct object *piece = OBJECT(AR6);
                AR0 = piece->parts;
                PART(AR0)->number = 1;
                PART(AR0)->flags |= CLOSE;
                AR1 = AR7 + offsetof(struct process, local) / 4 + R4;
                *EDIT(ref, AR1) = AR6;
                piece->kind = 64;
                piece->flags |= SMOKES;
                piece->hook = R0 = 2;              /* so often it bounces before it goes out */
                object_go_to(AR6, AR4);
                AR2 = scratch_b;
                *VECTOR(AR2) = vector{0.0_f, -0.1_f, 0.0_f};
                AR1 = scratch_a;
                VECTOR(AR1)->y = angle_wrap_r0(random_around(HALF_TURN));
                VECTOR(AR1)->x = angle_wrap_r0(random_around(1.2_f));
                VECTOR(AR1)->z = F0 = 0.0_f;
                AR0 = scratch_rotation;
                rotation_from_angles(AR0, AR1);
                AR1 = AR0;
                AR0 = AR6 + offsetof(struct object, velocity) / 4;
                rotate(AR0, AR1, AR2);
                F1 = -0.125_f;
                piece->velocity.x = missile->velocity.x * -0.125_f + piece->velocity.x;
                piece->velocity.z = F0 = -0.125_f * missile->velocity.z + piece->velocity.z;
                AR0 = AR6;
                list_append(world_objects, AR0);
                AR2 = AR6;
                flame_behind();
                if (LEAVE) return;
                if (++R4 >= R5) break;
            }
            SELF->r4 = R4;
        }
    }
    POINTERS = kept;
}
#define PIECES_BOUNCE 0x0040AE30u
void pieces_bounce(void) { pieces_fly(PIECES_BOUNCE); }
PORT(0040a8d0) { pieces_bounce(); }

/* Their process: R4 of them, for 120 frames. Shortly before the end they go out. */
static void pieces(uint32_t routine, bool bounce) {
    if (step_now()) goto next;
    if (R4) {
        for (R5 = 120;;) {
            AR1 = AR7 + offsetof(struct process, local) / 4;
            for (R3 = 0;;) {
                AR0 = *VIEW(ref, AR1++);
                struct object *piece = OBJECT(AR0);
                int hit = 1;
                if (bounce) {
                    piece->velocity.y = F0 = piece->velocity.y + 0.0035_f;
                    hit = !(0.0_f > F0);
                    if (hit) {
                        F1 = piece->position.y;
                        hit = !(0.0_f > F1);
                    }
                    if (hit) piece->velocity.y = F0 = -0.6_f * F0;
                }
                if (hit && (int32_t)--piece->hook < 0) piece->flags &= ~(uint32_t)SMOKES;
                if (R5 == 20) piece->flags &= ~(uint32_t)SMOKES;
                if ((int32_t)++R3 >= (int32_t)R4) break;
            }
            process_sleep(1, routine, 1);
            return;
        next:
            if ((int32_t)--R5 <= 0) break;
        }
        AR1 = AR7 + offsetof(struct process, local) / 4;
        for (R3 = 0;;) {
            AR0 = *VIEW(ref, AR1++);
            object_free(AR0);
            if ((int32_t)++R3 >= (int32_t)R4) break;
        }
    }
    process_end();
}
PORT(0040ae30) { pieces(PIECES_BOUNCE, true); }
#ifdef OMK4_APART
/* Or they fly on, as when Cyrax is gone (roster.h). */
enum { PIECES_FLY_ON = 0x0006CB80 };
void pieces_burn(void) { pieces_fly(PIECES_FLY_ON); }
PORT(0006cb80) { pieces(PIECES_FLY_ON, false); }
#endif

/* ---- pictures with a process ----------------------------------------------------------------------------------- */

void step_particles(void) {
    AR0 = OBJECT(AR6)->parts;
    part_step_particles(AR0);
}

/* Particles that go on for 16 frames and fade in 8 more. */
PORT(0040ace0) {
    uint32_t step = step_now();
    if (!step) {
        shade_from_process();
        AR0 = OBJECT(AR6)->parts;
        PART(AR0)->flags = R0 = PART(AR0)->flags | ALONE;
        R4 = 16;
    } else if (step == 1) {
        if (!((int32_t)--R4 > 0)) R4 = 8, step = 2;
    } else {
        fades(32);
        if ((int32_t)--R4 <= 0) {
            vanish();
            return;
        }
    }
    step_particles();
    process_sleep(1, 0x0040ACE0u, step > 1 ? 2 : 1);
}

/* Smoke that turns: it goes on by its script until that is over and then fades. */
static void smoke_begins(fixed size) {
    shade_from_process();
    picture(ALONE, SIZED | TURNS, size)->spin.z = 1.0_f;
    F0 = size;
}
static int smoke_goes_on(uint32_t by) {
    AR0 = OBJECT(AR6)->parts;
    if (!AR0) return 0;
    AR1 = PART(AR0)->motion;
    R0 = MOTION(AR1)->flags & SCRIPT_OVER;
    if (R0) fades(by);
    R0 = OBJECT(AR6)->parts;
    return R0 != 0;
}
static void smoke(uint32_t routine, fixed size) {
    if (!step_now()) {
        smoke_begins(size);
    } else {
        if (!smoke_goes_on(51)) {
            vanish();
            return;
        }
    }
    step_particles();
    process_sleep(1, routine, 1);
}
PORT(0040b710) { smoke(0x0040B710u, 0.25_f); }
PORT(0040bb70) { smoke(0x0040BB70u, 0.2_f); }
/* This one stays above the ground, and everything in it gets slower. */
PORT(0040b3f0) {
    if (!step_now()) {
        smoke_begins(0.3_f);
        OBJECT(AR6)->velocity.y = F0 = 0.0_f;
    } else {
        if (!smoke_goes_on(25)) {
            vanish();
            return;
        }
    }
    struct object *it = OBJECT(AR6);
    it->velocity.x = it->velocity.x * 0.96_f;
    it->velocity.z = F0 = it->velocity.z * 0.96_f;
    step_particles();
    AR0 = it->parts;
    R0 = PART(AR0)->particles;
    if (R0) {
        F2 = it->position.y;
        F3 = 0.01_f;
        for (;;) {
            AR1 = R0;
            struct particle *p = EDIT(struct particle, AR1);
            F1 = (0.01_f + p->velocity.y) * 0.96_f;
            F7 = -F1;
            F0 = F2 + p->position.y;
            if (!(0.0_f > F0)) F1 = F7;
            p->velocity.y = F1;
            p->velocity.x = p->velocity.x * 0.96_f;
            p->velocity.z = F1 = p->velocity.z * 0.96_f;
            R0 = p->next;
            if (!R0) break;
        }
    }
    process_sleep(1, 0x0040B3F0u, 1);
}

/* ---- what a missile leaves, and what it does when it hits ------------------------------------------------------ */

/* Bursts that go on with a fifth of the missile's speed. */
void bursts_slower(void) {
    AR4 = AR6;
    if (!bursts(REF(0x004D4478u))) return;
    process_place_at(AR0, AR4);
    struct vector *velocity = &EDIT(struct process, AR0)->velocity;
    F1 = 0.2_f;
    velocity->x = OBJECT(AR6)->velocity.x * 0.2_f;
    velocity->y = 0.0_f;
    velocity->z = F0 = 0.2_f * OBJECT(AR6)->velocity.z;
}
PORT(0040b890) { bursts_slower(); }
/* Bursts at the place AR0, with the velocity at AR1. */
static void bursts_there(ref script) {
    not_busy();
    struct pointers kept = POINTERS;
    AR4 = AR0;
    AR3 = AR1;
    if (bursts(script)) {
        place_at_ar4();
        EDIT(struct process, AR0)->velocity = *VIEW(struct vector, AR3);
        R0 = VIEW(uint32_t, AR3)[2];
    }
    POINTERS = kept;
}
void drops_there(void) { bursts_there(REF(0x00540068u)); }
PORT(0040b970) { drops_there(); }
void ice_there(void) { bursts_there(REF(0x004D4590u)); }
PORT(0040ba70) { ice_there(); }

/* A ring where the missile AR6 is. */
void ring_there(void) {
    ref ar1 = AR1, ar4 = AR4, ar6 = AR6;
    AR4 = AR6;
    if (object_from_script(REF(0x004D3DD8u))) {
        bleeds(AR6, AR4);
        sized(1.5_f);
        object_go_to(AR6, AR4);
        show_in_world();
    }
    if (LEAVE) return;
    AR6 = ar6;
    AR4 = ar4;
    AR1 = ar1;
}
PORT(0040bcf0) { ring_there(); }
/* A picture where the missile is, bright, with a size if one is given, and how much of its speed it keeps. */
static void picture_there(ref script, fixed size, fixed keeps, uint32_t tint = 0) {
    ref ar1 = AR1, ar4 = AR4, ar6 = AR6;
    AR4 = AR6;
    if (object_from_script(script)) {
        if (tint) MOTION(PART(OBJECT(AR6)->parts)->motion)->flags |= tint;
        if (size != 0.0_f) sized(size);
        if (keeps != 0.0_f) {
            F1 = keeps;
            OBJECT(AR6)->velocity.x = OBJECT(AR6)->velocity.x * keeps;
            OBJECT(AR6)->velocity.z = keeps * OBJECT(AR6)->velocity.z;
        }
        object_go_to(AR6, AR4);
        show_plain(255);
    }
    if (LEAVE) return;
    AR6 = ar6;
    AR4 = ar4;
    AR1 = ar1;
}
void orange_flash(void) {
    glow(0x806000);
    not_busy();
    picture_there(REF(0x004D3E40u), 0.0_f, 0.0_f);
}
PORT(0040bde0) { orange_flash(); }
#ifdef OMK4_APART
static void splinter_flies(struct object *it);
void bursts_into_ice(void) {                       /* Cyber Sub-Zero's bomb AR6 (ours.cpp): a flash, fog, and splinters all around */
    struct pointers kept = POINTERS;
    glow(0x1040A0);
    not_busy();
    picture_there(flash_of_ice(), 0.0_f, 0.0_f, FROSTY);
    if (!LEAVE) picture_there(cloud_of_smoke(), 2.0_f, 0.0_f);
    for (int i = 0; i < 8 && !LEAVE; i++) {
        if (!object_from_script(REF(0x004D4600u))) break;
        struct object *it = OBJECT(AR6);
        it->kind = 89;
        it->light = effect_light;
        object_go_to(AR6, kept.ar[6]);
        it->velocity = vector{random_around(0.07_f), random_around(0.03_f) - 0.11_f, random_around(0.07_f)};
        splinter_flies(it);
    }
    if (!LEAVE) POINTERS = kept;
}
#endif
void large_flash(void) {
    glow(0x806000);
    not_busy();
    picture_there(REF(0x004D3ED0u), 1.5_f, 0.0_f);
}
PORT(0040c100) { large_flash(); }
void green_flash(void) {
    glow(0x408040);
    picture_there(REF(0x004D3E88u), 1.2_f, 0.125_f);
}
PORT(0040bf70) { green_flash(); }
void green_flash_too(void) {
    glow(0x408040);
    AR0 = 0;
    not_busy();
    green_flash();
}
PORT(0040bf20) { green_flash_too(); }

/* A picture that goes on with three quarters of the missile's speed and slows down. */
void slow_flash(void) {
    glow(0x606080);
    not_busy();
    struct pointers kept = POINTERS;
    AR4 = AR6;
    if (object_from_script(REF(0x004D3EF8u))) {
        AR0 = OBJECT(AR6)->parts;
        AR1 = PART(AR0)->motion;
        MOTION(AR1)->shade = 255;
        MOTION(AR1)->draw = R0 = 0x0040C3C0u;
        object_go_to(AR6, AR4);
        OBJECT(AR6)->velocity.x = OBJECT(AR4)->velocity.x * 0.75_f;
        OBJECT(AR6)->velocity.z = F0 = OBJECT(AR4)->velocity.z * 0.75_f;
        show_picture();
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(0040c260) { slow_flash(); }
PORT(0040c3c0) {
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    OBJECT(AR6)->velocity.x = OBJECT(AR6)->velocity.x * 0.95_f;
    OBJECT(AR6)->velocity.z = F0 = OBJECT(AR6)->velocity.z * 0.95_f;
    part_shade(AR1);
    AR6 = ar6;
}

/* The trail behind the missile AR5: a picture that turns, once more for every step it has flown. */
static int trail_begins(ref script) {
    AR5 = AR6;
    if (!object_from_script(script)) return 0;
    struct object *trail = OBJECT(AR6);
    const struct object *missile = VIEW(struct object, AR5);
    trail->kind = 66;
    trail->angles.z = random_float(6.0_f);
    trail->spin.z = 0.1_f;
    camera_forward(0.001_f);
    trail->velocity.x = F0;
    trail->velocity.z = F1;
    F0 = F0 * 120.0_f;
    trail->position.x = F0 = missile->position.x + F0;
    F1 = F1 * 120.0_f;
    trail->position.z = F1 = missile->position.z + F1;
    trail->position.y = F0 = missile->position.y;
    return 1;
}
static void trail_lies(fixed step) {
    if (FLAGS & ZERO) return;
    const struct object *missile = VIEW(struct object, AR5);
    F1 = F2 = 0.0_f;
    for (;;) {
        F1 = F1 + missile->velocity.x * step;
        F2 = F0 = missile->velocity.z * step + F2;
        struct particle *p = EDIT(struct particle, AR0);
        p->position.x = F1;
        p->position.z = F2;
        AR0 = p->next;
        set_flag(ZERO, !AR0);
        if (!AR0) return;
    }
}
static struct motion *first_motion(fixed size) {
    part_and_motion_with(R0 = 1);
    MOTION(AR1)->flags |= SIZED;
    MOTION(AR1)->size = size;
    return MOTION(AR1);
}
void fire_trail(void) {
    not_busy();
    struct pointers kept = POINTERS;
    if (trail_begins(REF(0x004D3F70u))) {
        glow(0x201000);
        first_motion(0.35_f);
        PART(AR0)->flags |= EACH;
        many(1);
        trail_lies(-1.0_f);
        show_plain(192);
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(0040c460) { fire_trail(); }
void skull_trail(void) {
    glow(0x2010);
    not_busy();
    struct pointers kept = POINTERS;
    if (trail_begins(REF(0x004D3FA0u))) {
        OBJECT(AR6)->position.y = OBJECT(AR5)->position.y - 0.2_f;
        struct motion *m = first_motion(0.65_f);
        m->shade = 255;
        m->draw = PLAIN;
        PART(AR0)->flags |= EACH;
        many(1);
        trail_lies(-1.5_f);
        show_picture();
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(0040c760) { skull_trail(); }

/* A spark near the missile, slower than it. */
void spark_near(void) {
    not_busy();
    struct pointers kept = POINTERS;
    AR5 = AR6;
    if (object_from_script(REF(0x004D4398u))) {
        struct object *spark = OBJECT(AR6);
        const struct object *missile = VIEW(struct object, AR5);
        spark->position.x = random_float(0.05_f) + missile->position.x;
        spark->position.y = random_float(0.05_f) + missile->position.y;
        spark->position.z = F1 = random_float(0.05_f) + missile->position.z;
        glow(64);
        spark->velocity.y = random_float(0.02_f);
        spark->velocity.x = random_float(0.2_f) * missile->velocity.x;
        spark->velocity.z = F1 = random_float(0.2_f) * missile->velocity.z;
        first_motion(0.75_f);
        show_plain(255);
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(0040ca70) { spark_near(); }

/* ---- what else flies about ------------------------------------------------------------------------------------- */

/* A splinter, AR6 at its place: it flies off, turning, and bounces. In fact there are five close together. */
static void splinter_flies(struct object *it) {
    it->spin.z = random_around(0.8_f);
    it->spin.y = random_around(0.2_f);
    AR0 = it->parts;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->draw = 0x0040D110u;
    PART(AR0)->flags |= EACH;
    many(5);
    if (!(FLAGS & ZERO)) {
        AR1 = REF(0x004D4A90u);                    /* for each its velocity and its place */
        for (;;) {
            particle_throw(AR0, AR1);
            AR1 += 3;
            particle_place(AR0, AR1);
            AR1 += 3;
            AR0 = *VIEW(ref, AR0);
            set_flag(ZERO, !AR0);
            if (!AR0) break;
        }
    }
    show_in_world();
}
/* One off each of the parts in a list, away from the middle of the fighter AR6. */
static void splinters(void) {
    motions_start_over();
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    AR2 = OBJECT(AR6)->numbered;
    set_flag(ZERO, !AR2);
    if (AR2) {
        AR5 = AR6;
        while ((R0 = *VIEW(uint32_t, AR3++))) {
            AR4 = AR2 + R0;
            R0 = *VIEW(ref, AR4);
            if ((int32_t)R0 <= 0) {
                continue;
            }
            AR4 = R0;
            if (!object_from_script(REF(0x004D4600u))) break;
            struct object *it = OBJECT(AR6);
            it->kind = 89;
            it->light = effect_light;
            ref ar2 = AR2;
            AR1 = PART(AR4)->motion;
            it->position = VIEW(struct motion, AR1)->place;
            AR1 += offsetof(struct motion, place) / 4;
            AR2 = AR5 + offsetof(struct object, position) / 4;
            AR0 = scratch_a;
            vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
            AR1 = AR0;
            F0 = 0.4_f;
            AR0 = AR6 + offsetof(struct object, velocity) / 4;
            vector_scale();
            AR2 = ar2;
            it->velocity.y = random_around(0.03_f) - 0.09_f;
            splinter_flies(it);
            if (LEAVE) return;
        }
        if (LEAVE) return;
    }
    for (int i = 7; i >= 0; i--) (&POINTERS)->ar[i] = stack_pop();
}
PORT(0040cd50) { splinters(); }
void splinters_fly(void) {
    for (int i = 0; i < 8; i++) stack_push(POINTERS.ar[i]);
    AR3 = REF(0x004D5238u);
    splinters();
}
PORT(0040cd20) { splinters_fly(); }
PORT(0040d110) {
    ref ar6 = AR6;
    part_step_particles(AR0);
    AR6 = part_object(AR0);
    struct object *it = OBJECT(AR6);
    it->velocity.y = F0 = it->velocity.y + 0.004_f;
    if (!(0.0_f > F0)) {
        F1 = it->position.y;
        if (!(0.0_f > F1)) it->velocity.y = F0 = -0.6_f * F0;
    }
    AR6 = ar6;
}

/* A swarm of 200 around the fighter AR6: they come from far off, all towards him. */
void swarm_gathers(void) {
    F0 = 0.98_f;
    never_busy();
    struct pointers kept = POINTERS;
    uint32_t numbers[7];
    memcpy(numbers, &R1, sizeof numbers);
    AR4 = AR6;
    if (object_from_script(REF(0x004D4B08u))) {
        struct object *swarm = OBJECT(AR6);
        swarm->kind = 90;
        swarm->position = OBJECT(AR4)->position;
        struct motion *m = picture(ALONE, SIZED, 0.03_f);
        m->shade = 96;
        m->draw = 0x0040D6A0u;
        show_in_world();
        if (LEAVE) return;
        R6 = 100;
        not_busy();
        many(R1 = 200);
        if (!(FLAGS & ZERO)) {
            flat_apart way = way_from(AR4);
            F1 = way.x;
            F2 = way.z;
            swarm->velocity.x = F1 * 0.04_f;
            swarm->velocity.z = F0 = F2 * 0.04_f;
            F7 = GLOBAL(fixed, 0x004D3190u);
            AR1 = scratch_a;
            for (;;) {
                struct vector *v = VECTOR(AR1);
                random_around(9.0_f);
                F3 = F1 * F0;
                F4 = F2 * F0;
                random_around(3.0_f);
                F5 = F2 * F0;
                F3 = F3 + F5;
                F5 = F1 * F0;
                F4 = F5 + F4;
                v->x = F3;
                v->z = F4;
                v->y = random_around(4.5_f) - 3.0_f;
                particle_place(AR0, AR1);
                v->x = F7 * v->x;
                v->y = F7 * v->y;
                v->z = F0 = F7 * v->z;
                particle_throw(AR0, AR1);
                AR0 = *VIEW(ref, AR0);
                set_flag(ZERO, !AR0);
                if (!AR0) break;
            }
        }
    }
    if (LEAVE) return;
    memcpy(&R1, numbers, sizeof numbers);
    POINTERS = kept;
}
PORT(0040d1d0) { swarm_gathers(); }
PORT(0040d6a0) {
    if (!paused_by) {
        MOTION(AR1)->size = MOTION(AR1)->size + 0.01_f;
        int32_t shade = (int32_t)MOTION(AR1)->shade + 8;
        MOTION(AR1)->shade = R0 = shade > 255 ? 255 : (uint32_t)shade;
        part_step_particles(AR0);
    }
    part_shade(AR1);
}

/* Twenty sparks where the part AR0 is. */
PORT(0040d720) {
    F0 = 0.98_f;
    never_busy();
    struct pointers kept = POINTERS;
    AR6 = part_object(AR0);
    AR4 = AR6;
    if (object_from_script(REF(0x004D4B18u))) {
        OBJECT(AR6)->kind = 90;
        object_go_to(AR6, AR4);
        struct motion *m = picture(ALONE, SIZED, 0.25_f);
        m->shade = 192;
        m->draw = 0x0040D920u;
        show_in_world();
        if (LEAVE) return;
        F0 = 0.9_f;
        never_busy();
        many(R1 = 20);
        if (!(FLAGS & ZERO)) {
            particles_burst(AR0, REF(0x004D4B28u));
            particles_scatter(REF(0x004D4B34u));
        }
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(0040d920) {
    if (!paused_by) {
        MOTION(AR1)->size = MOTION(AR1)->size + -0.02_f;
        int32_t shade = (int32_t)MOTION(AR1)->shade;
        MOTION(AR1)->shade = R0 = shade < 0 ? 0 : (uint32_t)shade;
        part_step_particles(AR0);
    }
    part_shade(AR1);
}

/* ---- around the opponent --------------------------------------------------------------------------------------- */

/* Purple bursts at him, which stay with him. */
void bursts_on_him(void) {
    glow(0xFB43FB);
    struct pointers kept = POINTERS;
    AR4 = SELF->opponent;
    not_busy();
    if (bursts(REF(FLAGS & ZERO ? 0x004D4C50u : 0x004D4C58u))) {
        process_place_at(AR0, AR4);
        process_place_still(AR0);
    }
    POINTERS = kept;
}
PORT(0040d990) { bursts_on_him(); }
/* The burst's particles go where the object AR4 goes. */
static void stays_with(uint32_t draw, fixed size) {
    struct motion *m = MOTION(AR1);
    m->shade = 255;
    m->flags |= SIZED;
    m->size = size;
    m->with = AR4;
    m->draw = R0 = draw;
    process_end();
}
PORT(0040da50) {
    OBJECT(AR6)->spin.z = -0.3_f;
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->flags = (PART(AR0)->flags | ALONE) & ~0x4000u;
    AR1 = PART(AR0)->motion;
    stays_with(0x0040DBF0u, 0.15_f);
}
PORT(0040db10) {
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->flags |= ALONE;
    AR1 = PART(AR0)->motion;
    stays_with(0x0040DCF0u, 0.4_f);
}
static void go_to_ar0(void) {
    OBJECT(AR6)->position = OBJECT(AR0)->position;
    F0 = OBJECT(AR6)->position.z;
}
PORT(0040dbb0) { go_to_ar0(); }
static void still_with(uint32_t darker) {
    R0 = MOTION(AR1)->shade -= darker;
    part_step_particles(AR0);
    AR6 = part_object(AR0);
    AR0 = MOTION(AR1)->with;
    go_to_ar0();
}
PORT(0040dbf0) {
    if (paused_by) return;
    ref ar0 = AR0, ar6 = AR6;
    AR6 = part_object(AR0);
    OBJECT(AR6)->spin.z = OBJECT(AR6)->spin.z + 0.008_f;
    still_with(9);
    AR6 = ar6;
    AR0 = ar0;
}
PORT(0040dcf0) {
    if (paused_by) return;
    ref ar0 = AR0, ar6 = AR6;
    still_with(16);
    AR6 = ar6;
    AR0 = ar0;
}

/* What some bursts begin with: they fly up or down, turned by chance, and lie flat on the ground at last. */
PORT(0040de50) {
    if (paused_by) return;
    ref ar0 = AR0, ar6 = AR6;
    part_step_particles(AR0);
    AR6 = part_object(AR0);
    struct object *it = OBJECT(AR6);
    it->velocity.y = F0 = it->velocity.y + 0.0045_f;
    if (!(0.0_f > F0)) {
        F0 = it->position.y;
        if (!(0.0_f > F0)) {
            it->position.y = -0.01_f;
            it->velocity.y = 0.0_f;
            MOTION(AR1)->draw = 0;
            motion_set_script(AR1, R0 = REF(0x004D4C98u));
            AR0 = PART(AR0)->particles;
            particles_lie_down();
        }
    }
    AR6 = ar6;
    AR0 = ar0;
}
static void burst_flies(fixed up) {
    F0 = random_around(0.02_f);
    OBJECT(AR6)->velocity.y = F0 = F0 + up;
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->angles.z = F0 = random_float(6.283186_f);
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->draw = R0 = 0x0040DE50u;
    process_end();
}
PORT(0040ddb0) { burst_flies(-0.15_f); }
PORT(0040df90) { burst_flies(0.1_f); }

/* A ring that shrinks, spins fast and goes away from the camera (projectiles.cpp has one as well). */
static void ring_shrinks(fixed size, uint32_t draw) {
    picture_leave_world();
    camera_forward(0.05_f);
    OBJECT(AR6)->velocity.x = F0;
    OBJECT(AR6)->velocity.z = F1;
    picture_begin(size, 2.4_f, draw);
}
PORT(0040e030) { ring_shrinks(0.35_f, 0x0040E140u); }
PORT(0040e140) { shrinks(-0.01_f); }
PORT(00413230) { ring_shrinks(0.2_f, 0x00413310u); }
PORT(00413310) { shrinks(-0.005_f); }

/* ---- fire from the sky, and out of the ground ------------------------------------------------------------------ */

#define next_ray GLOBAL(ref, 0x005360BCu)          /* three numbers for each: up, sideways, how it is turned */

/* Drops and rays of it where AR6 has hit him or the ground. */
static void fire_bursts(ref script) {
    struct pointers kept = POINTERS;
    uint32_t r4 = R4;
    AR4 = AR6;
    next_ray = REF(0x004D42E8u);
    if (bursts(script)) {
        process_place_at(AR0, AR4);
        process_place_still(AR0);
    }
    R4 = r4;
    POINTERS = kept;
}
PORT(0040e190) { fire_bursts(REF(0x004D41D8u)); }
PORT(0040e860) { fire_bursts(REF(0x004D42A8u)); }

/* A drop, thrown up or down. It may stay on the ground as a spot, or it bounces a few times. */
static void drop_begins(void) {
    struct object *drop = OBJECT(AR6);
    drop->velocity.y = F0;
    drop->velocity.x = random_around(0.03_f);
    drop->velocity.z = random_around(0.03_f);
    drop->spin.z = 0.8_f;
    drop->kind = 93;
    picture_leave_world();
    sized(0.5_f);
    MOTION(AR1)->shade = 255;
    MOTION(AR1)->draw = R0 = 0x0040E420u;
    process_end();
}
PORT(0040e310) { drop_begins(); }
PORT(0040e250) {
    F4 = 0.15_f;
    F0 = random_around(0.09_f) + 1.0_f;
    F4 = F4 * F0;
    F0 = -F4;
    drop_begins();
}
PORT(0040e2b0) {
    F4 = 0.2_f;
    F0 = random_around(0.03_f) + 1.0_f;
    F4 = F4 * F0;
    F0 = F4;
    drop_begins();
}
PORT(0040e420) {
    ref ar6 = AR6;
    if (!paused_by) {
        AR6 = part_object(AR0);
        struct object *drop = OBJECT(AR6);
        F1 = drop->velocity.y + 0.005_f;
        if (!(0.0_f > F1)) {
            F0 = drop->position.y + 0.1_f;
            if (!(0.0_f > F0)) {
                F1 = F1 * -0.4_f;
                if (random_chance(350)) {
                    drop->position.y = -0.1_f;
                    drop->spin.z = 0.0_f;
                    drop->angles.z = F0 = 0.0_f;
                    MOTION(AR1)->draw = PLAIN;
                    motion_set_script(AR1, REF(0x004D4170u));
                    F1 = 0.0_f;
                }
            }
        }
        drop->velocity.y = F1;
        MOTION(AR1)->size = MOTION(AR1)->size + -0.005_f;
        part_step_particles(AR0);
        R0 = MOTION(AR1)->shade;
        glow_add_times(0x80400, R0);
    }
    part_shade(AR1);
    AR6 = ar6;
}

/* A ray: its particles are one step ahead of one another. It is there for 25 frames. */
static void ray(uint32_t routine, fixed upwards) {
    if (step_now()) {
        object_free_quietly(AR6);
        process_end();
        return;
    }
    AR1 = next_ray;
    struct object *it = OBJECT(AR6);
    it->kind = 92;
    picture_leave_world();
    F4 = 0.18_f;
    F0 = random_around(0.3_f) + 1.0_f;
    F4 = F4 * F0;
    F0 = *VIEW(fixed, AR1++) * F4;
    if (upwards > 0.0_f) F0 = -F0;
    it->velocity.y = F0;
    F0 = F4 * *VIEW(fixed, AR1++);
    camera_sideways();
    it->velocity.x = F0;
    it->velocity.z = F1;
    AR0 = it->parts;
    F0 = *VIEW(fixed, AR1++);
    next_ray = AR1;
    F0 = upwards > 0.0_f ? quarter_turn + F0 : 4.71_f + -F0;
    PART(AR0)->angles.z = F0;
    AR1 = PART(AR0)->motion;
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED;
    m->size = 0.25_f;
    m->shade = 255;
    m->draw = R0 = 0x0040E840u;
    AR0 = PART(AR0)->particles;
    AR1 = AR6 + offsetof(struct object, velocity) / 4;
    particles_carry();
    process_sleep(25, routine, 1);
}
PORT(0040e5e0) { ray(0x0040E5E0u, 1.0_f); }
PORT(0040e920) { ray(0x0040E920u, -1.0_f); }
PORT(0040e840) {
    part_shade(AR1);
    if (!paused_by) part_step_particles(AR0);
}

