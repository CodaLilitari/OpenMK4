/* He is blown to pieces: his arms, legs and the rest fly off, bounce and disappear, and the head flies into the camera.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "extras.h"
#include "roster.h"

struct flight {                                    /* how a part of him flies off */
    struct vector direction;                       /* as he stands, a tenth of it a frame */
    struct vector spin;
    struct vector angles, position;                /* of the part in the object that it becomes */
};
#define PIECE_DRAW 0x00419040u
/* It falls and bounces. Now and then it is gone when it reaches the ground. */
PORT(00419040) {
    if (paused_by) return;
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    struct object *it = OBJECT(AR6);
    it->velocity.y = F0 = GLOBAL(fixed, 0x004D3364u) + it->velocity.y;
    if (!(0.0_f > F0)) {
        F0 = it->position.y + 0.1_f;
        if (F0 > 0.0_f) {
            if (!random_chance(650)) {
                object_free_quietly(AR6);
                AR0 = 0;
                AR6 = ar6;
                return;
            }
            it->velocity.y = F0 = it->velocity.y * -0.7_f;
        }
    }
    it->spin.x = it->spin.x * 0.99_f;
    it->spin.y = it->spin.y * 0.99_f;
    it->spin.z = F0 = it->spin.z * 0.99_f;
    AR6 = ar6;
}

/* AR4 is an object with the part AR3 of AR6, whose motion is AR1. */
static void becomes(ref numbers) {
    struct object *piece = OBJECT(AR4);
    const struct flight *f = VIEW(struct flight, numbers);
    struct motion *m = MOTION(AR1);
    struct part *part = PART(AR3);
    m->flags |= SIZED;
    m->size = 1.0_f;
    m->draw = PIECE_DRAW;
    piece->position = m->place;
    piece->spin = f->spin;
    part->angles = f->angles;
    part->position = f->position;
    AR0 = scratch_a;
    *VECTOR(AR0) = vector{F4 * f->direction.x, f->direction.y, f->direction.z};
    AR2 = AR0;
    AR1 = camera_turn;
    rotate(AR0, AR1, AR2);
    AR1 = AR0;
    F0 = 0.1_f;
    AR0 = AR4 + offsetof(struct object, velocity) / 4;
    vector_scale();
}
/* 1 and -1 by the way AR6 stands, in F4. What is left in R0 are the flags for the new object. */
static void same_side_as_he(void) {
    F4 = 1.0_f;
    R0 = OBJECT(AR6)->flags & MIRRORED;
    if (R0) F4 = -1.0_f;
}
/* His part R2 flies off by the numbers at AR2. AR4 is the object then, and R0 as well, and AR1 the part's motion. Zero is
 * set if there was none left. */
static void flies_off(void) {
    object_create();
    AR4 = AR0;
    if (!(FLAGS & ZERO)) {
        same_side_as_he();
        OBJECT(AR4)->flags = R0 | 0x4000;
        bleeds(AR4, AR6);
        OBJECT(AR4)->light = effect_light;
        part_and_motion_with(R0 = R2);
        AR3 = AR0;
        becomes(AR2);
        AR0 = AR3;
        part_detach(AR0, AR6);
        OBJECT(AR4)->parts = AR0;
        PART(AR0)->siblings.next = AR4;
        object_show_world(AR4);
        if (LEAVE) return;
        AR0 = OBJECT(AR4)->parts;
        AR1 = PART(AR0)->motion;
    }
    R0 = AR4;
}
PORT(004191b0) { flies_off(); }

/* A drop of blood from him, three steps ahead. */
void drop_ahead(void) {
    port_call(0x004B88F0u);                     /* how he is turned */
    AR1 = AR0;
    AR0 = scratch_a;
    AR2 = REF(0x004D58D8u);
    rotate(AR0, AR1, AR2);
    F1 = 0.8_f;
    F2 = 1.2_f;
    vector_vary();
    AR1 = AR6 + offsetof(struct object, position) / 4;
    drop_from();
    if (LEAVE || FLAGS & ZERO) return;
    AR1 = AR0 + offsetof(struct object, velocity) / 4;
    AR0 = AR1 - 6;
    AR2 = AR0;
    for (int i = 0; i < 3; i++) vector_add(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
}
PORT(00419bc0) { drop_ahead(); }

static void head_flies(void) {
    R2 = 2;
    AR2 = REF(0x004D5B28u);
    flies_off();
    if (LEAVE || FLAGS & ZERO) return;
    MOTION(AR1)->size = F0 = 1.3_f;
}
PORT(0041aa80) { head_flies(); }

/* Two small routines for places. */
void place_as(fixed sign) {
    const struct vector *from = &VIEW(struct part, AR1)->position;
    struct vector *to = &PART(AR0)->position;
    to->x = sign * from->x;
    to->y = sign * from->y;
    to->z = F0 = sign * from->z;
}
PORT(0041aa40) { place_as(-1.0_f); }
PORT(00419c90) { place_as(1.0_f); }

/* The head flies into the camera, bounces off and falls to the ground, bleeding all the way. A stump is left (part -1). */
#define HEAD_COMES 0x00419CD0u
static int head_comes_off(void) {
    enum { HEAD = 2 };
    object_create();
    if (FLAGS & ZERO) return 0;
    AR4 = AR0;
    struct object *head = OBJECT(AR4);
    head->kind = 128;
    head->light = effect_light;
    same_side_as_he();
    head->flags |= R0;
    bleeds(AR4, AR6);
    head->spin.z = 0.08_f;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return 0;
    part_and_motion_with(R0 = HEAD);
    head->position = MOTION(AR1)->place;
    AR2 = AR0;
    AR1 = REF(0x0050F744u);
    part_from_mesh(AR1);
    if (!(FLAGS & ZERO)) {
        PART(AR0)->number = R0 = 0xFFFFFFFFu;
        AR1 = AR2;
        place_as(1.0_f);
        part_add_beside(AR0, AR1);
    }
    AR0 = AR2;
    part_detach(AR0, AR6);
    PART(AR0)->position = vector{0, 0, 0};
    head->parts = AR0;
    PART(AR0)->siblings.next = AR4;
    PART(AR0)->number = 1;
    F3 = OBJECT(AR6)->depth;
    fixed speed = GLOBAL(fixed, 0x004D3354u);
    F3 = speed * F3;
    AR6 = PART(AR0)->siblings.next;
    AR3 = the_camera;
    F4 = OBJECT(AR3)->position.x;
    F5 = OBJECT(AR3)->position.z;
    towards_place();
    F4 = F4 * F3;
    F5 = F3 * F5;
    head->velocity.x = F4;
    head->velocity.z = F5;
    F0 = OBJECT(AR3)->position.y - head->position.y;
    F0 = speed * F0;
    head->velocity.y = F0 = F0 - GLOBAL(fixed, 0x004D335Cu);
    show_in_world();
    return !LEAVE;
}
PORT(00419cd0) {
    uint32_t step = step_now();
    if (!step) {
        if (!head_comes_off()) {
            if (!LEAVE) process_end();
            return;
        }
        R5 = 0;
        process_sleep(1, HEAD_COMES, 1);
        return;
    }
    struct object *head = OBJECT(AR6);
    if (step == 1) {
        head->velocity.y = GLOBAL(fixed, 0x004D3358u) + head->velocity.y;
        head->spin.z = F0 = head->spin.z * 0.98_f;
        if (++R5 == 4) {
            R5 = 0;
            drop_ahead();
            if (LEAVE) return;
        }
        F0 = head->depth;
        if (F0 > 0.8_f) {
            process_sleep(1, HEAD_COMES, 1);
            return;
        }
        AR3 = the_camera;
        head->position.y = F0 = fixed{(head->position.y + OBJECT(AR3)->position.y).bits >> 1};
        ring_there();
        if (LEAVE) return;
        head->velocity.y = head->velocity.y * -0.5_f;
        F0 = head->velocity.x * head->velocity.x;
        F2 = head->velocity.z * head->velocity.z + F0;
        root_of(F2);
        F0 = -F0;
        camera_forward(F0);
        head->velocity.x = F0;
        head->velocity.z = F1;
    } else {
        head->spin.z = F0 = head->spin.z * 0.99_f;
        if (++R5 == 3) {
            R5 = 0;
            drop_ahead();
            if (LEAVE) return;
        }
        head->velocity.y = F0 = GLOBAL(fixed, 0x004D3358u) + head->velocity.y;
        if (!(0.0_f > F0)) {
            F0 = head->position.y + 0.15_f;
            if (F0 > 0.0_f) {
                head->spin.x = 0.1_f;
                head->velocity.x = head->velocity.x * 0.7_f;
                head->velocity.z = head->velocity.z * 0.7_f;
                head->velocity.y = F0 = head->velocity.y * -0.7_f;
                if (!(-0.04_f > F0)) {
                    object_free_quietly(AR6);
                    process_end();
                    return;
                }
            }
        }
    }
    process_sleep(1, HEAD_COMES, 2);
}

/* ---- his limbs --------------------------------------------------------------------------------------------------- */

/* One with bursts of blood where it was. */
static void limb(uint32_t kind, fixed size) {
    flies_off();
    if (LEAVE || FLAGS & ZERO) return;
    OBJECT(AR4)->kind = kind;
    MOTION(AR1)->size = F0 = size;
    AR0 = AR4 + offsetof(struct object, position) / 4;
    blood_drops_there();
}
PORT(004196c0) { limb(129, 1.3_f); }
PORT(00419a40) { limb(130, 1.1_f); }
PORT(00419780) { limb(131, 1.1_f); }
PORT(00419840) { limb(134, 1.1_f); }
PORT(00419980) { limb(135, 1.1_f); }
PORT(00419b00) { limb(136, 1.2_f); }
/* Two of a kind: the part with the number, and the one before it. */
static void limbs(uint32_t part, uint32_t flight, uint32_t other_flight, uint32_t kind, fixed size) {
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    R2 = part;
    AR2 = REF(flight);
    limb(kind, size);
    if (LEAVE) return;
    R2 = part - 1;
    AR2 = REF(other_flight);
    limb(kind, size);
}
static void hands_fly(void)    { limbs(10, 0x004D5918u, 0x004D58E8u, 129, 1.3_f); }
static void forearms_fly(void) { limbs(8, 0x004D5A98u, 0x004D5A68u, 130, 1.1_f); }
static void arms_fly(void)     { limbs(6, 0x004D5AC8u, 0x004D5B58u, 131, 1.1_f); }
static void feet_fly(void)     { limbs(16, 0x004D5A38u, 0x004D5A08u, 136, 1.2_f); }
static void shins_fly(void)    { limbs(14, 0x004D5978u, 0x004D5948u, 135, 1.1_f); }
static void thighs_fly(void)   { limbs(12, 0x004D59D8u, 0x004D59A8u, 134, 1.1_f); }
PORT(00419720) { hands_fly(); }
PORT(00419aa0) { forearms_fly(); }
PORT(004197e0) { arms_fly(); }
PORT(00419b60) { feet_fly(); }
PORT(004199e0) { shins_fly(); }
PORT(004198a0) { thighs_fly(); }
static void chest_flies(void) {
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    R2 = 3;
    AR2 = REF(0x004D5AF8u);
    flies_off();
    if (LEAVE || FLAGS & ZERO) return;
    MOTION(AR1)->size = F0 = 1.1_f;
    AR0 = AR4 + offsetof(struct object, position) / 4;
    blood_bursts_there();
}
PORT(00419900) { chest_flies(); }
/* And what the head stood on. */
static void rest_flies(void) {
    AR0 = AR6;
    object_stop(AR0);
    object_hide(AR0);
    object_find_part(AR6, R0 = 0xFFFFFFFFu);
    if (FLAGS & ZERO) return;
    AR3 = AR0;
    part_add_motion(AR0);
    if (FLAGS & ZERO) return;
    object_create();
    if (FLAGS & ZERO) return;
    AR4 = AR0;
    struct object *piece = OBJECT(AR4);
    piece->kind = 133;
    piece->light = effect_light;
    same_side_as_he();
    piece->flags = R0 | 0x4000;
    bleeds(AR4, AR6);
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED;
    m->size = 1.1_f;
    m->draw = PIECE_DRAW;
    piece->position = OBJECT(AR6)->position;
    piece->velocity = vector{0.025_f, -0.11_f, 0.05_f};
    piece->spin.y = 0.2_f;
    piece->spin.z = F0 = -0.02_f;
    AR0 = AR3;
    part_detach(AR0, AR6);
    piece->parts = AR0;
    PART(AR0)->siblings.next = AR4;
    object_show_world(AR4);
}
PORT(00419470) { rest_flies(); }

/* All of it, a pair of limbs every frame. */
PORT(0041a370) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
#ifdef OMK4_APART
        if (!part_with(AR6, 2)) {                  /* without a head: he has burst before, and MK4.EXE stops */
            process_end();
            return;
        }
#endif
        stiffens();
        large_flash();
        if (LEAVE) return;
        bursts_of_blood();
        arcade_organs();
        break;
    case 1: process_start(HEAD_COMES, 135); break;
    case 2: hands_fly(); break;
    case 3:
        screen_flashes();
        feet_fly();
        break;
    case 4: forearms_fly(); break;
    case 5:
        R0 = 8;
        bleed();
        if (LEAVE) return;
        shins_fly();
        break;
    case 6: arms_fly(); break;
    case 7: thighs_fly(); break;
    case 8: chest_flies(); break;
    default:
        R0 = 8;
        bleed();
        if (LEAVE) return;
        rest_flies();
        if (LEAVE) return;
        process_end();
        return;
    }
    if (LEAVE) return;
    process_sleep(1, 0x0041A370u, step + 1);
}
/* Or at once, after three shocks. For process_call. */
void bursts_to_pieces(void) {
    uint32_t step = step_now();
    switch (step) {
    case 0: {
        struct process *self = SELF;
        AR0 = self->stack;
        *EDIT(ref, AR0) = AR6;
        self->stack = ++AR0;
        AR6 = self->opponent;
        R0 = 0;
        bleed();
        if (LEAVE) return;
        large_flash();
        if (LEAVE) return;
        screen_flashes();
        splinters_fly();
        if (LEAVE) return;
        process_sleep(3, 0x0041B610u, 1);
        return;
    }
    case 1:
        splinters_fly();
        if (LEAVE) return;
        process_sleep(3, 0x0041B610u, 2);
        return;
    case 2:
        splinters_fly();
        if (LEAVE) return;
        R0 = 8;
        bleed();
        if (LEAVE) return;
        process_sleep(1, 0x0041B610u, 3);
        return;
    default:
        break;
    }
    screen_flashes();
    void (*const all[])(void) = {head_flies, hands_fly, feet_fly, forearms_fly, shins_fly, arms_fly, thighs_fly, chest_flies, rest_flies};
    for (uint32_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        all[i]();
        if (LEAVE) return;
    }
    AR0 = SELF->stack - 1;
    AR6 = *VIEW(ref, AR0);
    SELF->stack = AR0;
    process_return();
}
PORT(0041b610) { bursts_to_pieces(); }
