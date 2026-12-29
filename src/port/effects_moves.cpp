/* Effects that belong to one move or character: Reptile's acid, Raiden's lightning, what glows in their hands, blood, and
 * what is thrown into the camera.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"

/* ---- acid from Reptile's mouth --------------------------------------------------------------------------------- */

/* His head (part 2) with the mouth closed, open and wide open, in the colours of both costumes. Meat's stays as it is, and
 * so does that of Shinnok, who only looks like him. */
static void reptiles_head(uint32_t first, uint32_t second) {
    ref ar0 = AR0;
    is_meat();
    if (FLAGS & ZERO) {
        test_character(SHINNOK);
        if (!(FLAGS & ZERO)) {
            AR0 = part_with(AR6, R0 = 2);
            if (!(FLAGS & ZERO)) {
                own_costume();
                part_set_mesh(AR0, R0 = REF(FLAGS & ZERO ? first : second));
            }
        }
    }
    AR0 = ar0;
}
void reptile_hurt(void) { reptiles_head(0x0051AA8Cu, 0x0051AE60u); }
PORT(0040eb80) { reptile_hurt(); }
PORT(0040ec40) { reptiles_head(0x0051AC14u, 0x0051AFE8u); }
PORT(0040ed20) { reptiles_head(0x0051AC30u, 0x0051B004u); }

PORT(0040ee00) {
    struct pointers kept = POINTERS;
    process_start(0x0040EE30u, 133);
    POINTERS = kept;
}
/* One or two drops every other frame, from the mouth of AR4 towards the opponent R4. */
static int acid_drop(void) {
    if (!object_from_script(REF(0x004D46D0u))) return 0;
    struct object *drop = OBJECT(AR6);
    drop->kind = 71;
    drop->position = VIEW(struct motion, AR2)->place;
    flat_apart way = way_from(AR4);
    F1 = way.x;
    F2 = way.z;
    F0 = random_around(0.04_f) + 0.16_f;
    F1 = F1 * F0;
    F2 = F0 * F2;
    F1 = random_around(0.02_f) + F1;
    F2 = random_around(0.02_f) + F2;
    drop->velocity.x = F1;
    drop->velocity.z = F2;
    drop->velocity.y = random_float(0.05_f) - 0.08_f;
    AR0 = drop->parts;
    AR1 = PART(AR0)->motion;
    struct motion *m = MOTION(AR1);
    m->target = R4;
    m->draw = 0x0040F380u;
    m->flags |= SIZED;
    m->size = random_float(0.2_f) + 0.22_f;
    many(1);
    if (!(FLAGS & ZERO)) {
        struct particle *p = EDIT(struct particle, AR0);
        p->velocity.y = random_float(0.01_f) + 0.008_f;
        F0 = random_float(0.04_f) + 0.06_f;
        p->velocity.x = drop->velocity.x * F0;
        p->velocity.z = F1 = F0 * drop->velocity.z;
    }
    show_in_world();
    return !LEAVE;
}
static void acid_falls(void) {
    if (!step_now()) {
        R4 = AR0 = opponent_of(AR6);
        AR4 = AR6;
        not_busy();
        AR5 = 8;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    not_busy();
    AR3 = random_below(2);
    AR6 = AR4;
    motions_start_over();
    if (LEAVE) return;
    motion_with(R0 = 2);
    if (!(FLAGS & ZERO)) {
        MOTION(AR1)->flags |= PLACED;
        AR2 = AR1;
        MOTION(AR2)->point = vector{0.01_f, -0.05_f, -0.1_f};
        parts_find_places();
        if (LEAVE) return;
        while (acid_drop() && (int32_t)--AR3 >= 0) 
        if (LEAVE) return;
    }
    process_sleep(2, 0x0040EE30u, 1);
}
PORT(0040ee30) { acid_falls(); }

/* Smoke off the drop AR6. */
static int smoke_off(void) {
    AR4 = AR6;
    if (!object_from_script(REF(0x004D4670u))) return 0;
    return 1;
}
static void drop_smokes(int on_ground) {
    uint32_t numbers[7];
    memcpy(numbers, &R1, sizeof numbers);
    if (smoke_off()) {
        struct object *puff = OBJECT(AR6);
        if (on_ground) {
            R0 = old_random >> 16 & MIRRORED;
            puff->flags |= R0;
            puff->velocity.y = random_float(0.02_f) - 0.055_f;
        } else {
            puff->velocity.y = -0.03_f;
        }
        object_go_to(AR6, AR4);
        show_plain(255);
    }
    if (LEAVE) return;
    memcpy(&R1, numbers, sizeof numbers);
}
#define SPLASHED REF(0x004D46E8u)
/* Is the drop between the head and the hips of the one it is meant for? */
static int drop_hits(ref target) {
    const struct object *drop = VIEW(struct object, AR6);
    ref ar6 = AR6, motion = AR1;
    int hit = 0;
    AR6 = target;
    motion_with(R0 = 2);
    if ((int32_t)AR1 > 0 && !((F0 = MOTION(AR1)->place.y) > drop->position.y)) {
        motion_with(R0 = 15);
        if ((int32_t)AR1 > 0) {
            F0 = MOTION(AR1)->place.y + 0.3_f;
            hit = !(drop->position.y > F0);
        }
    }
    AR1 = motion;
    AR6 = ar6;
    return hit;
}
/* It falls, and where it hits him or the ground it stays, and mostly smokes. */
PORT(0040f380) {
    if (paused_by) return;
    ref ar4 = AR4, ar6 = AR6;
    part_step_particles(AR0);
    AR6 = part_object(AR0);
    struct object *drop = OBJECT(AR6);
    F0 = drop->depth;
    if (!(drop->depth > 1.0_f)) motion_set_script(AR1, REF(0x004D3880u));
    if (random_chance(750)) {
        AR4 = MOTION(AR1)->target;
        R0 = AR4;
        is_fighter();
        if (FLAGS & ZERO) {
            F0 = OBJECT(AR4)->position.x - drop->position.x;
            if (0.0_f > F0) F0 = -F0;
            if (!(F0 > 0.26_f)) {
                F0 = OBJECT(AR4)->position.z - drop->position.z;
                if (0.0_f > F0) F0 = -F0;
                if (!(F0 > 0.26_f) && drop_hits(AR4)) {
                    drop->angles.z = random_float(quarter_turn);
                    drop->velocity.x = drop->velocity.x * 0.2_f;
                    drop->velocity.z = drop->velocity.z * 0.2_f;
                    drop->velocity.y = drop->velocity.y * 0.1_f;
                    MOTION(AR1)->draw = 0;
                    motion_set_script(AR1, SPLASHED);
                    if (random_chance(650)) {
                        ref ar0 = AR0;
                        drop_smokes(0);
                        if (LEAVE) return;
                        AR0 = ar0;
                    }
                    AR6 = ar6;
                    AR4 = ar4;
                    return;
                }
            }
        }
    }
    drop->velocity.y = F1 = drop->velocity.y + 0.004_f;
    if (!(0.0_f > F1)) {
        F0 = drop->position.y + 0.1_f;
        if (!(0.0_f > F0)) {
            drop->angles.x = 0.7_f;
            object_stand_still(AR6);
            drop->position.y = -0.07_f;
            MOTION(AR1)->size = MOTION(AR1)->size * 1.4_f;
            MOTION(AR1)->draw = 0;
            motion_set_script(AR1, SPLASHED);
            ref ar0 = AR0;
            AR0 = PART(AR0)->particles;
            particles_lie_down();
            F0 = drop->depth;
            if (!(2.0_f > drop->depth)) drop_smokes(1);
            if (LEAVE) return;
            AR0 = ar0;
        }
    }
    AR6 = ar6;
    AR4 = ar4;
}

/* ---- an explosion ---------------------------------------------------------------------------------------------- */

/* A light ball that grows between him and the camera, and one that rises through it: for 14 frames it is drawn now before
 * the world, now after it. */
void light_rises(void) {
    ref ar0 = AR0, ar2 = AR2;
    process_start(0x0040FA90u, 132);
    AR2 = ar2;
    AR0 = ar0;
}
PORT(0040fa20) { light_rises(); }
PORT(0040fa90) {
    uint32_t step = step_now();
    if (step == 1) {
        AR0 = AR6;
        object_leave_list(AR0);
        AR0 = AR6;
        list_append(world_objects, AR0);
        process_sleep(1, 0x0040FA90u, 2);
        return;
    }
    if (step) {
        AR0 = AR6;
        object_leave_list(AR0);
        if ((int32_t)--AR5 < 0) {
            show_picture();
            process_end();
            return;
        }
    } else {
        AR3 = the_camera;
        AR4 = AR6;
        F4 = OBJECT(AR3)->position.x;
        F5 = OBJECT(AR3)->position.z;
        towards_place();
        F4 = OBJECT(AR4)->position.x + F4;
        F5 = OBJECT(AR4)->position.z + F5;
        const bool smoke = smokes(who_is(AR4));
        if (!object_from_script(smoke ? cloud_of_smoke() : REF(0x004D3ED0u))) goto over;
        struct object *it = OBJECT(AR6);
        it->position = vector{F4, -0.3_f, F5};
        it->kind = 70;
        AR0 = it->parts;
        AR1 = PART(AR0)->motion;
        struct motion *m = MOTION(AR1);
        m->flags |= SIZED;
        if (smoke) m->flags |= SMOKY;
        m->size = smoke ? 1.0_f : 0.1_f;
        m->shade = 255;
        m->draw = 0x0040FDE0u;
        show_picture();
        if (!object_from_script(smoke ? cloud_of_smoke() : REF(0x004D4610u))) goto over;
        it = OBJECT(AR6);
        it->kind = 70;
        R0 = 192;
        object_plain();
        it->position = vector{F4, 1.5_f, F5};
        it->velocity.y = -0.068_f;
        sized(smoke ? 4.2_f : 1.4_f);
        if (smoke) MOTION(AR1)->flags |= SMOKY;
        AR5 = 13;
    }
    show_picture();
    process_sleep(1, 0x0040FA90u, 1);
    return;
over:
    if (!LEAVE) process_end();
}
PORT(0040fde0) {
    part_shade(AR1);
    if (paused_by) return;
    MOTION(AR1)->size = MOTION(AR1)->size + 0.07_f;
    R0 = MOTION(AR1)->shade -= 16;
}

/* ---- the whole picture flashes --------------------------------------------------------------------------------- */

/* A square as large as the screen is drawn over all that is older. The arcade's board gave what was there its colour, and made it as
 * bright as it says: 0x808080 leaves it as it is. The PC version never draws it (drawing.cpp). */
#define screen_brightness GLOBAL(uint32_t, 0x004D37C8u)
#define screen_colour     GLOBAL(uint32_t, 0x004D3814u)
static void screen_begins(void) {
    AR1 = REF(0x004D37F8u);
    object_from_mesh();
}
static void screen_shines(uint32_t brightness) { AR0 = REF(0x004D37C8u); screen_brightness = R0 = brightness; }
void screen_set(uint32_t colour) {
    AR0 = REF(0x004D3814u);
    R0 = colour << 16;
    R1 = screen_colour = (screen_colour & 0xFFFF) | R0;
}
PORT(00410340) { screen_set(R0); }

void screen_flashes(void) { process_start(0x00410210u, 136); }
PORT(004101f0) { screen_flashes(); }
PORT(00410210) {
    if (!step_now()) {
        screen_begins();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        AR6 = AR0;
        OBJECT(AR6)->flags |= 2;
        OBJECT(AR6)->position.z = F0 = 16.0_f;
        object_show_world(AR0);
        if (LEAVE) return;
        screen_shines(0xFFFFFF);
        AR4 = 6;
        AR5 = REF(0x004D4E20u);
    } else {
        if ((int32_t)--AR4 < 0) {
            vanish();
            return;
        }
    }
    screen_set(*VIEW(uint32_t, AR5++));
    process_sleep(1, 0x00410210u, 1);
}

/* Raiden's lightning: the light on him comes and goes, and there is a flash in his hand. */
PORT(00410380) { process_start(0x00410390u, 0); }
PORT(00410390) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        AR0 = AR6;
        object_leave_list(AR0);
        screen_begins();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            OBJECT(AR0)->flags |= 2;
            OBJECT(AR0)->position.z = F0 = 16.0_f;
            object_show_world(AR0);
            if (LEAVE) return;
        }
        show_in_world();
        if (LEAVE) return;
        AR4 = 13;
        AR5 = REF(0x004D4DA0u);
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            break;
        }
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
        motion_with(R0 = 10);
        if (!(FLAGS & ZERO)) {
            AR2 = AR1;
            ref ar6 = AR6;
            if (object_from_script(REF(0x004D4990u))) {
                OBJECT(AR6)->kind = 154;
                OBJECT(AR6)->position = VIEW(struct motion, AR2)->place;
                sized(1.3_f);
                show_in_world();
            }
            if (LEAVE) return;
            AR6 = ar6;
            play_from_list(SOUNDS_2, R0 = 25);
            if (LEAVE) return;
        }
        AR4 = OBJECT(AR6)->light;
        OBJECT(AR4)->brightness = 0.99_f;
        AR0 = OBJECT(AR4)->owner;
        EDIT(struct process, AR0)->number[2] = F0 = -1.0_f;
        R4 = 3;
        goto dark;
    case 2:
        screen_shines(0x707070);
        screen_set(*VIEW(uint32_t, AR5));
        OBJECT(AR4)->brightness = F0 = 1.0_f;
        process_sleep(2, 0x00410390u, 3);
        return;
    case 3:
        if ((int32_t)--R4 > 0) {
            goto dark;
        }
        AR5 = 12;
        goto dark_again;
    case 4:
        OBJECT(AR4)->brightness = F0 = 1.0_f;
        process_sleep(3, 0x00410390u, 5);
        return;
    default:
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    dark_again:
        OBJECT(AR4)->brightness = F0 = 0.0_f;
        process_sleep(3, 0x00410390u, 4);
        return;
    }
    screen_set(*VIEW(uint32_t, AR5++));
    process_sleep(4, 0x00410390u, 1);
    return;
dark:
    screen_shines(0xFFFFFF);
    screen_set(0xFFFFFF);
    OBJECT(AR4)->brightness = F0 = 0.0_f;
    process_sleep(2, 0x00410390u, 2);
}

/* ---- blood ----------------------------------------------------------------------------------------------------- */

PORT(00410d90) {
    if (paused_by) return;
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    OBJECT(AR6)->velocity.y = F0 = OBJECT(AR6)->velocity.y + 0.0035_f;
    AR6 = ar6;
    part_step_particles(AR0);
}
PORT(00410e10) {
    if (paused_by) return;
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    glow_add_times(128, R0);
    glow_from(AR6);
    AR6 = ar6;
    part_step_particles(AR0);
}

/* A drop that is drawn by drop_draw (hits.cpp). */
static void drop_goes(void) {
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->flags &= ~(uint32_t)CLOSE;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->draw = R0 = DROP_DRAW;
    drop_draw();
}
/* For 16 frames one flies away from the fighter AR4 every frame. */
PORT(00411580) { process_start(0x00411590u, 45); }
PORT(00411590) {
    if (!step_now()) {
        AR5 = 15;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.2_f) + 0.8_f;
    never_busy();
    if (object_from_script(REF(0x004D3AD8u))) {
        struct object *drop = OBJECT(AR6);
        const struct object *him = VIEW(struct object, AR4);
        bleeds(AR6, AR4);
        drop->kind = BLOOD;
        drop->light = effect_light;
        drop->angles.y = him->angles.y;
        drop->flags |= (him->flags & MIRRORED) | 0x4000;
        object_go_to(AR6, AR4);
        drop->position.y = him->position.y - 0.1_f;
        drop->velocity.y = random_around(0.03_f) - 0.09_f;
        F3 = 0.06_f;
        flat_apart way = way_from(AR4);
        F1 = 0.06_f * way.x;
        drop->velocity.x = F1 = random_around(0.01_f) + F1;
        F2 = 0.06_f * way.z;
        drop->velocity.z = F2 = random_around(0.01_f) + F2;
        drop_goes();
        show_in_world();
    }
    if (LEAVE) return;
    process_sleep(1, 0x00411590u, 1);
}
/* One from the place at AR1, with the velocity at AR0. AR0 is the drop then, or 0. */
void drop_from(void) {
    ref ar1 = AR1, ar2 = AR2, ar6 = AR6;
    AR2 = AR0;
    AR0 = 0;
    if (blood_is_on) {
        F0 = random_float(0.2_f) + 0.8_f;
        never_busy();
        if (object_from_script(REF(0x004D3AD8u))) {
            struct object *drop = OBJECT(AR6);
            bleeds(AR6, ar1);
            drop->kind = BLOOD;
            drop->light = the_camera;
            drop->flags |= 0x4000;
            drop->position = *VIEW(struct vector, AR1);
            drop->velocity = *VIEW(struct vector, AR2);
            F2 = drop->velocity.x;
            F3 = drop->velocity.z;
            F0 = direction_of(F2, F3) - quarter_turn;
            drop->angles.y = angle_wrap_r0(F0);
            drop_goes();
            show_in_world();
            if (LEAVE) return;
            AR0 = AR6;
        }
        if (LEAVE) return;
    }
    AR6 = ar6;
    AR2 = ar2;
    AR1 = ar1;
    set_flag(ZERO, !AR0);
}
PORT(00411d80) { drop_from(); }

/* Bursts of it at the place AR0. */
static void blood_there(ref script, fixed most) {
    if (!blood_is_on) return;
    F0 = random_float(0.15_f) + most;
    never_busy();
    struct pointers kept = POINTERS;
    AR4 = AR0;
    if (bursts(script)) {
        EDIT(struct process, AR0)->r4 |= note_of(AR4);
        place_at_ar4();
        process_place_still(AR0);
    }
    POINTERS = kept;
}
void blood_bursts_there(void) { blood_there(REF(0x004D3D80u), 0.83_f); }
void blood_drops_there(void)  { blood_there(REF(0x00540058u), 0.85_f); }
PORT(00412080) { blood_bursts_there(); }
PORT(00412280) { blood_drops_there(); }
/* The particles of one get smaller until they are gone. */
static void own_size(void) {
    AR0 = OBJECT(AR6)->parts;
    AR1 = PART(AR0)->motion;
    F0 = MOTION(AR1)->size;
}
PORT(00412140) { own_size(); }
static void dwindles(uint32_t routine, fixed size, uint32_t frames, fixed by) {
    if (!step_now()) {
        picture(ALONE, SIZED, size);
        R4 = frames;
    } else {
        if ((int32_t)--R4 <= 0) {
            vanish();
            return;
        }
    }
    own_size();
    MOTION(AR1)->size = F0 - by;
    R0 = MOTION(AR1)->flags |= SIZED;
    part_step_particles(AR0);
    process_sleep(1, routine, 1);
}
PORT(00412170) { dwindles(0x00412170u, 0.35_f, 10, 0.03_f); }
PORT(00412340) { dwindles(0x00412340u, 0.25_f, 11, 0.02_f); }

/* It is made from the script R0 at the place AR1, as large as F2. The original can also begin here, with AR1 and AR6 on the
 * arcade's stack. */
static void pool_made(void) {
    if (!object_from_script(R0)) return;
    struct object *pool = OBJECT(AR6);
    bleeds(AR6, AR1);
    pool->kind = 164;
    pool->position = *VIEW(struct vector, AR1);
    AR0 = pool->parts;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->flags |= SIZED;
    MOTION(AR1)->size = F2;
    show_in_world();
    if (!LEAVE) AR0 = AR6;
}
PORT(004124c0) {
    pool_made();
    if (LEAVE) return;
    AR6 = stack_pop();
    AR1 = stack_pop();
}

/* A pool of it at the place AR0, as large as R0 says: AR0 is that then. Zero is set if there is none. */
void pool_there(void) {
    if (!blood_is_on) {
        set_flag(ZERO, 1);
        return;
    }
    ref ar1 = AR1, ar6 = AR6;
    AR1 = AR0;
    F2 = F0;
    R0 = REF(0x004D3888u);
    pool_made();
    if (LEAVE) return;
    AR6 = ar6;
    AR1 = ar1;
}
PORT(00412450) { pool_there(); }

/* ---- into the camera ------------------------------------------------------------------------------------------- */

/* What turns and flies right into the camera, hits it, and falls to the ground in front of it. For process_call. */
void into_the_camera(void) {
    struct object *it = OBJECT(AR6);
    uint32_t step = step_now();
    if (!step) {
        it->fall = -it->fall;                      /* how fast it turns */
        AR3 = the_camera;
        fixed speed = GLOBAL(fixed, 0x004D3194u);
        it->velocity.x = speed * (OBJECT(AR3)->position.x - it->position.x);
        it->velocity.z = speed * (OBJECT(AR3)->position.z - it->position.z);
        F0 = speed * (OBJECT(AR3)->position.y - it->position.y);
        it->velocity.y = F0 = F0 - GLOBAL(fixed, 0x004D319Cu);
        AR4 = 30;
        process_sleep(1, 0x004125E0u, 1);
        return;
    }
    turns_on();
    it->velocity.y = F0 = GLOBAL(fixed, 0x004D3198u) + it->velocity.y;
    if (step == 1) {
        if ((int32_t)--AR4 >= 0) {
            process_sleep(1, 0x004125E0u, 1);
            return;
        }
        it->velocity.y = -0.5_f * F0;
        F0 = it->velocity.x * it->velocity.x;
        F2 = it->velocity.z * it->velocity.z + F0;
        root_of(F2);
        F0 = -F0;
        camera_forward(F0);
        it->velocity.x = F0;
        it->velocity.z = F1;
        AR4 = 29;
    } else {
        if (!(0.0_f > F0)) {
            F0 = it->position.y + 0.1_f;
            if (F0 > 0.0_f) it->velocity.y = F0 = it->velocity.y * -0.7_f;
        }
        if ((int32_t)--AR4 < 0) {
            object_stand_still(AR6);
            it->position.y = F0 = -0.1_f;
            process_return();
            return;
        }
    }
    process_sleep(1, 0x004125E0u, 2);
}
PORT(004125e0) { into_the_camera(); }

/* ---- rings on the ground --------------------------------------------------------------------------------------- */

/* Two of them, one after the other, and bursts, where the hand (part 10) of AR6 is. */
PORT(00412900) { process_start(0x00412920u, 138); }
PORT(00412920) {
    uint32_t step = step_now();
    if (step > 1) {
        not_busy();
        process_start(0x00412AD0u, 138);
        process_end();
        return;
    }
    if (!step) {
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
        motion_with(R0 = 10);
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        F7 = MOTION(AR1)->place.x;
        F6 = MOTION(AR1)->place.z;
        struct process *self = SELF;
        self->place = vector{F7, -0.1_f, F6};
        AR0 = AR7;
        process_place_still(AR0);
        R4 = 153;
        AR1 = REF(0x004D4948u);
        burst_begin(AR1);
        if (LEAVE) return;
    }
    process_start(0x00412AD0u, 138);
    process_sleep(12, 0x00412920u, step + 1);
}
PORT(00412ad0) {
    uint32_t step = step_now();
    if (!step) {
        AR1 = REF(0x00509B34u);
        object_from_model_numbered();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        OBJECT(AR6)->kind = 151;
        OBJECT(AR6)->position = vector{F7, -0.05_f, F6};
        sized(0.01_f);
        AR4 = AR1;
        show_in_world();
        if (LEAVE) return;
        AR5 = 15;
        step = 1;
    } else {
        MOTION(AR4)->size = F0 = MOTION(AR4)->size + 0.05_f;
        if (step == 1) {
            if (!((int32_t)--AR5 >= 0)) AR5 = 7, step = 2;
        } else {
            step = 2;
            OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y + 0.03_f;     /* into the ground */
            if ((int32_t)--AR5 < 0) {
                object_free_quietly(AR6);
                process_end();
                return;
            }
        }
    }
    process_sleep(1, 0x00412AD0u, step);
}

/* ---- light in the hands ---------------------------------------------------------------------------------------- */

/* A picture that fades where part R0 of AR6 is: AR0 is it then, and AR1 its motion. */
static void light_made(void) {
    motion_with(R0);
    if (FLAGS & ZERO) return;
    AR2 = AR1;
    if (!object_from_script(REF(0x004D4758u))) return;
    OBJECT(AR6)->kind = 152;
    OBJECT(AR6)->position = VIEW(struct motion, AR2)->place;
    glow(0x100020);
    struct motion *m = picture(0, SIZED, 0.65_f);
    m->shade = 255;
    m->draw = 0x004131F0u;
    show_picture();
}
PORT(004130c0) {                                   /* with AR6 on the arcade's stack */
    light_made();
    if (!LEAVE) AR6 = stack_pop();
}
static void light_at(uint32_t part) {
    ref ar6 = AR6;
    if (part == 10) {
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
    }
    R0 = part;
    light_made();
    if (!LEAVE) AR6 = ar6;
}
PORT(00413070) { light_at(10); }
PORT(00413040) { light_at(9); }
static void lights_at_both(void) {
    light_at(10);
    if (!LEAVE) light_at(9);
}
PORT(004131f0) {
    part_shade(AR1);
    if (!paused_by) R0 = MOTION(AR1)->shade -= 22;
}

/* For 35 frames. */
PORT(00412cb0) { process_start(0x00412CD0u, 139); }
PORT(00412cd0) {
    if (!step_now()) {
        AR5 = 34;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.2_f) + 0.85_f;
    never_busy();
    light_at(10);
    if (LEAVE) return;
    process_sleep(1, 0x00412CD0u, 1);
}
/* In both hands, faster and faster. */
PORT(00412d80) {
    static const struct { int32_t times; uint32_t wait, back; } stages[] = {{0, 3, 35}, {6, 2, 30}, {40, 1, 30}};
    uint32_t step = step_now();
    if (step > 3) step = 3;
    if (!step) {
        AR5 = 5;
        step = 1;
    } else if ((int32_t)--AR5 >= 0) {
    } else {
        if (step == 3) {
            process_end();
            return;
        }
        AR5 = (uint32_t)stages[step].times;
        step++;
    }
    lights_at_both();
    if (LEAVE) return;
    process_sleep(stages[step - 1].wait, 0x00412D80u, step);
}
/* Four times one with a hundred sparks. */
PORT(00412ec0) {
    if (!step_now()) {
        AR5 = 3;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    light_at(10);
    if (LEAVE) return;
    R0 = AR0;
    if (AR0) {
        MOTION(AR1)->size = 0.3_f;
        MOTION(AR1)->draw = 0x00412FF0u;
        motion_set_script(AR1, REF(0x004D4748u));
        AR0 = OBJECT(AR0)->parts;
        PART(AR0)->flags |= ALONE;
        many(100);
        if (!(FLAGS & ZERO)) {
            AR1 = REF(0x004D3D38u);
            particles_burst(AR0, AR1);
        }
    }
    process_sleep(4, 0x00412EC0u, 1);
}
PORT(00412ff0) { shrinks(-0.009_f); }

/* The same in green, and in another colour: where AR6 is, and where his hand is. */
static void light_shown(uint32_t draw) {
    struct motion *m = picture(0, SIZED, 0.7_f);
    m->shade = 255;
    m->draw = R0 = draw;
    show_picture_last();
}
static void light_here(ref script, uint32_t kind, uint32_t draw) {
    glow(0x1000);
    F0 = random_float(0.2_f) + 0.85_f;
    never_busy();
    struct pointers kept = POINTERS;
    AR4 = AR6;
    if (object_from_script(script)) {
        OBJECT(AR6)->kind = kind;
        object_go_to(AR6, AR4);
        camera_forward(-0.005_f);
        OBJECT(AR6)->velocity.x = F0;
        OBJECT(AR6)->velocity.z = F1;
        light_shown(draw);
    }
    if (LEAVE) return;
    POINTERS = kept;
}
void green_light(void) { light_here(REF(0x004D47B8u), 158, 0x00413E60u); }
PORT(00413b70) { green_light(); }
static void light_in_hand(ref script, uint32_t kind, uint32_t draw) {
    ref ar6 = AR6;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = 10);
    if (!(FLAGS & ZERO)) {
        AR2 = AR1;
        if (object_from_script(script)) {
            OBJECT(AR6)->kind = kind;
            OBJECT(AR6)->position = VIEW(struct motion, AR2)->place;
            glow(0x1000);
            light_shown(draw);
        }
        if (LEAVE) return;
    }
    AR6 = ar6;
}
PORT(00413ce0) { light_in_hand(REF(0x004D47B8u), 158, 0x00413E60u); }
static void light_fades(void) {
    part_shade(AR1);
    if (!paused_by) R0 = MOTION(AR1)->shade -= 25;
}
PORT(00413e60) { light_fades(); }
#ifdef OMK4_APART
void other_light(void) { light_here(golds_ref(0x8C30B3EC), 170, 0x00413E60u); }          /* that of Kung Lao's hat (roster.h) */
#endif

/* The green one for 19 frames, a larger one. */
PORT(00413970) {
    if (!step_now()) {
        AR5 = 18;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    light_in_hand(REF(0x004D47B8u), 158, 0x00413E60u);
    if (LEAVE) return;
    R0 = AR0;
    if (AR0) MOTION(AR1)->size = F0 = 1.0_f;
    process_sleep(1, 0x00413970u, 1);
}
/* And for 21. */
void light_gathers(void) { process_start(0x00413AC0u, 140); }
PORT(00413aa0) { light_gathers(); }
PORT(00413ac0) {
    if (!step_now()) {
        AR5 = 20;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.2_f) + 0.85_f;
    never_busy();
    light_in_hand(REF(0x004D47B8u), 158, 0x00413E60u);
    if (LEAVE) return;
    process_sleep(1, 0x00413AC0u, 1);
}

/* It bursts into 36 streaks, which go off in all directions, each with a trail of six. */
static int streak(void) {
    if (!object_from_script(REF(0x004D47E8u))) return 0;
    struct object *it = OBJECT(AR6);
    it->kind = 159;
    it->flags |= 0x4000;
    object_go_to(AR6, AR4);
    AR1 = scratch_a;
    VECTOR(AR1)->x = random_float(full_turn);
    VECTOR(AR1)->y = random_float(full_turn);
    VECTOR(AR1)->z = 0.0_f;
    AR0 = scratch_rotation;
    rotation_from_angles(AR0, AR1);
    AR1 = AR0;
    AR0 = AR6 + offsetof(struct object, velocity) / 4;
    AR2 = REF(0x004D5228u);
    rotate(AR0, AR1, AR2);
    struct motion *m = picture(0, SIZED, 0.25_f);
    m->shade = 128;
    m->draw = 0x00414310u;
    many(6);
    if (FLAGS & ZERO) return 0;
    AR1 = scratch_a;
    F1 = it->velocity.x;
    F2 = it->velocity.y;
    F3 = it->velocity.z;
    F4 = -0.015_f;
    for (;;) {
        struct vector *v = VECTOR(AR1);
        v->x = F4 * F1;
        v->y = F4 * F2;
        v->z = F0 = F4 * F3;
        particle_throw(AR0, AR1);
        ref particle = AR0;
        F0 = 25.0_f;
        AR0 = AR1;
        vector_scale();                            /* R1 and R2 are not the velocity any more, but the original goes on with them */
        AR0 = particle;
        particle_place(AR0, AR1);
        AR0 = *VIEW(ref, AR0);
        F4 = F4 + -0.015_f;
        set_flag(ZERO, !AR0);
        if (!AR0) break;
    }
    show_picture();
    set_flag(ZERO, !AR6);
    return AR6 != 0;
}
PORT(00413f40) { streak(); }
void streaks(void) {
    glow(0x408000);
    struct pointers kept = POINTERS;
    AR4 = AR6;
    AR3 = 35;
    not_busy();
    while (streak() && (int32_t)--AR3 >= 0) 
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(00413ea0) { streaks(); }
PORT(00413a10) {
    if (!step_now()) {
        light_in_hand(REF(0x004D47B8u), 158, 0x00413E60u);
        if (LEAVE) return;
        AR6 = AR0;
        streaks();
        if (LEAVE) return;
        process_sleep(8, 0x00413A10u, 1);
        return;
    }
    streaks();
    if (LEAVE) return;
    process_end();
}
/* Until it reaches the ground or gets too near to the camera. */
PORT(00414310) {
    ref ar6 = AR6;
    if (!paused_by) {
        AR6 = part_object(AR0);
        F0 = OBJECT(AR6)->position.y;
        if (!(F0 > 0.0_f)) F0 = OBJECT(AR6)->depth;
        if (OBJECT(AR6)->position.y > 0.0_f || !(OBJECT(AR6)->depth > 0.8_f)) {
            object_free_quietly(AR6);
            AR0 = 0;
            AR6 = ar6;
            return;
        }
        part_step_particles(AR0);
    }
    part_shade(AR1);
    AR6 = ar6;
}

/* Cage's shadow: a picture of him every fourth frame, as he kicks and as he punches from below. It has two colours, which
 * take turns whenever he does it (specials.cpp). */
static void shadow(uint32_t script, uint32_t other) {
    R1 = SELF->local[0];
    if (!object_from_script(R1 ? other : script)) return;
    struct object *it = OBJECT(AR6);
    R0 = OBJECT(AR4)->flags & MIRRORED;
    it->flags |= R0;
    object_go_to(AR6, AR4);
    it->position.y = F0 = it->position.y + -0.1_f;
    AR0 = it->parts;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->shade = 255;
    MOTION(AR1)->draw = PLAIN;
    show_picture();
}
static void shadows(uint32_t routine, uint32_t times, uint32_t script, uint32_t other) {
    if (!step_now()) {
        AR4 = AR6;
        SELF->local[0] = R0 = shadow_is_other;
        AR5 = times;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.2_f) + 0.85_f;
    never_busy();
    shadow(script, other);
    if (LEAVE) return;
    process_sleep(4, routine, 1);
}
PORT(00413360) { process_start(0x00413490u, 141); }
PORT(00413380) { shadow(REF(0x004D47F8u), REF(0x004D4818u)); }
PORT(00413490) { shadows(0x00413490u, 5, REF(0x004D47F8u), REF(0x004D4818u)); }
PORT(00413560) { process_start(0x00413690u, 142); }
PORT(00413580) { shadow(REF(0x004D4808u), REF(0x004D4828u)); }
PORT(00413690) { shadows(0x00413690u, 4, REF(0x004D4808u), REF(0x004D4828u)); }

/* ---- around a fighter ------------------------------------------------------------------------------------------ */

/* Fujin's whirlwind around AR4, as long as he (local[1]) goes on with it: two pictures, one six frames ahead of the other.
 * They grow, and in the end they fade. */
static void after_him(uint32_t routine, uint32_t id) {
    process_start(routine, id);
    EDIT(struct process, AR0)->local[1] = AR7;
}
void whirlwind(void) { after_him(0x004146D0u, 143); }
PORT(004143c0) { whirlwind(); }
void whirled(void) { after_him(0x00414950u, 176); }
PORT(00414920) { whirled(); }
static void whirl_begins(void) {
    ref ar4 = AR4;
    AR6 = 0;
    F0 = 0.92_f;
    never_busy();
    if (object_from_script(REF(0x004D4A18u))) {
        OBJECT(AR6)->kind = 155;
        AR0 = OBJECT(AR6)->parts;
        AR1 = PART(AR0)->motion;
        struct motion *m = MOTION(AR1);
        m->draw = 0x00414590u;
        m->shade = 0;
        m->flags |= SIZED;
        m->size = 0.01_f;
        R0 = --AR2;
        if ((int32_t)AR2 >= 0) {
            for (;;) {
                ref ahead = AR2;
                motion_step(AR0, AR1);
                AR2 = ahead - 1;
                if ((int32_t)AR2 < 0) break;
            }
        }
        show_picture();
    }
    if (LEAVE) return;
    set_flag(ZERO, !AR6);
    AR4 = ar4;
}
PORT(004143f0) { whirl_begins(); }
PORT(00414590) {
    if (!paused_by) {
        struct motion *m = MOTION(AR1);
        F0 = m->size + 0.05_f;
        if (F0 > 1.0_f) F0 = 1.0_f;
        m->size = F0;
        int32_t shade = (int32_t)m->shade + 6;
        m->shade = R0 = shade > 192 ? 192 : (uint32_t)shade;
    }
    part_shade(AR1);
}
PORT(00414600) {
    if (!paused_by) {
        struct motion *m = MOTION(AR1);
        F0 = m->size + 0.01_f;
        if (F0 > 1.3_f) F0 = 1.3_f;
        m->size = F0;
        int32_t shade = (int32_t)m->shade - 6;
        m->shade = R0 = shade < 0 ? 0 : (uint32_t)shade;
    }
    part_shade(AR1);
}
static void both_with_him(void) {
    const struct vector *he = &VIEW(struct object, AR4)->position;
    OBJECT(AR5)->position.x = he->x;
    OBJECT(AR5)->position.z = he->z;
    OBJECT(AR6)->position.x = he->x;
    OBJECT(AR6)->position.z = F0 = he->z;
}
PORT(00414670) { both_with_him(); }
static void whirl_fades(void) {
    set_flag(ZERO, !AR0);
    if (!AR0) return;
    AR0 = OBJECT(AR0)->parts;
    AR0 = PART(AR0)->motion;
    MOTION(AR0)->draw = R0 = 0x00414600u;
}
PORT(004147b0) { whirl_fades(); }
static void whirl_ends(void) {
    if (!step_now()) {
        AR0 = AR5;
        whirl_fades();
        AR0 = AR6;
        whirl_fades();
        R4 = 30;
    } else {
        if ((int32_t)--R4 <= 0) {
            AR0 = AR5;
            object_free(AR0);
            set_flag(ZERO, !AR6);
            if (AR6) {
                object_free_quietly(AR6);
            }
            process_end();
            return;
        }
    }
    both_with_him();
    process_sleep(1, 0x00414810u, 1);
}
PORT(00414810) { whirl_ends(); }
PORT(004146d0) {
    if (!step_now()) {
        AR4 = AR6;
        AR2 = 0;
        whirl_begins();
        if (LEAVE) return;
        AR5 = AR6;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        AR2 = 6;
        whirl_begins();
        if (LEAVE) return;
    } else {
        AR0 = SELF->local[1];
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 != 522 && R0 != 0x1000) {
            whirl_ends();
            return;
        }
    }
    both_with_him();
    process_sleep(1, 0x004146D0u, 1);
}

/* Three pictures every frame rise from the ground where AR6 is, while the whirlwind has him. */
static void riser(void) {
    F0 = random_float(0.2_f) + 0.85_f;
    never_busy();
    if (!object_from_script(REF(0x004D4A50u))) return;
    struct object *it = OBJECT(AR6);
    it->kind = 160;
    object_go_to(AR6, AR4);
    F1 = 0.0_f;
    it->position.y = 0.0_f;
    it->angles.y = random_float(full_turn);
    AR0 = it->parts;
    it->velocity.y = random_around(0.03_f) + -0.14_f;
    it->spin.y = -0.1_f;
    AR1 = PART(AR0)->motion;
    struct motion *m = MOTION(AR1);
    m->draw = PLAIN;
    m->shade = 255;
    m->flags |= SIZED;
    m->size = 1.0_f;
    show_picture();
}
PORT(00414a00) { riser(); }
PORT(00414950) {
    if (!step_now()) {
        AR4 = AR6;
    } else {
        AR0 = SELF->local[1];
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 != 0x1001) {
            process_end();
            return;
        }
    }
    for (int i = 0; i < 3 && !LEAVE; i++) riser();
    if (LEAVE) return;
    process_sleep(1, 0x00414950u, 1);
}

/* ---- behind missiles, and on the ground ------------------------------------------------------------------------ */

/* A picture of the missile AR6 as it is now stays behind. */
PORT(00415010) {
    struct pointers kept = POINTERS;
    AR4 = AR6;
    if (object_from_script(REF(0x004D58A8u))) {
        struct object *it = OBJECT(AR6);
        it->kind = 161;
        it->flags = OBJECT(AR4)->flags;
        object_go_to(AR6, AR4);
        it->angles.z = OBJECT(AR4)->angles.z;
        camera_forward(-0.005_f);
        it->velocity.x = F0;
        it->velocity.z = F1;
        struct motion *m = picture(0, SIZED, 0.9_f);
        m->shade = 255;
        m->draw = R0 = PLAIN;
        show_picture_last();
    }
    if (LEAVE) return;
    POINTERS = kept;
}

/* A ring of fifteen flames spreads on the ground from where AR6 is. It stops after 18 frames and fades. */
void ring_of_flames(void) {
    process_start(0x004151C0u, 179);
    struct process *p = EDIT(struct process, AR0);
    p->number[0] = OBJECT(AR6)->position.x;
    p->number[1] = F0 = OBJECT(AR6)->position.z;
}
PORT(00415180) { ring_of_flames(); }
PORT(004151c0) {
    if (!object_from_script(REF(0x004D5878u))) {
        if (!LEAVE) process_end();
        return;
    }
    struct object *ring = OBJECT(AR6);
    ring->kind = 162;
    part_and_motion_with(R0 = 1);
    PART(AR0)->flags |= EACH;
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED | TURNS;
    m->size = 0.3_f;
    m->shade = 255;
    m->frames = 18;
    m->draw = 0x00415440u;
    m->spin.z = 0.6_f;
    ring->position.x = SELF->number[0];
    ring->position.z = SELF->number[1];
    ring->position.y = 0.0_f;
    PART(AR0)->angles.x = 0.75_f;
    many(R1 = 15);
    if (!(FLAGS & ZERO)) {
        uint32_t left = R0;
        AR1 = scratch_a;
        F2 = random_float(full_turn);
        if (left) {
            for (;;) {
                F3 = random_float(0.15_f) + 0.15_f;
                F2 = F2 + 1.0_f;
                sine_and_cosine();
                struct vector *v = VECTOR(AR1);
                v->x = F0 = F3 * F0;
                v->z = F1 = F3 * F1;
                v->y = F3 = F3 * -0.02_f;
                particle_throw(AR0, AR1);
                AR0 = *VIEW(ref, AR0);
                if (!--left) break;
            }
        }
    }
    show_picture_last();
    process_end();
}
static void slow_particles(ref by) {
    ref ar0 = AR0, ar1 = AR1;
    AR0 = PART(AR0)->particles;
    AR1 = by;
    particles_slow();
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00415440) {
    part_shade(AR1);
    if (paused_by) return;
    struct motion *m = MOTION(AR1);
    m->spin.z = m->spin.z * 0.9_f;
    R0 = m->frames;
    if (R0) {
        m->frames = R0 = R0 - 1;
    } else {
        m->shade -= 12;
        not_busy();
        F0 = m->size + 0.01_f;
        if (F0 > 0.45_f) F0 = 0.45_f;
        m->size = F0;
    }
    part_step_particles(AR0);
    slow_particles(REF(0x004D58B8u));
}

/* ---- a spray that takes the skin off --------------------------------------------------------------------------- */

#define SPRAY REF(0x0050FF24u)
/* One drop bounces off where the particle hit him, at AR0. */
static void drop_off_him(void) {
    struct pointers kept = POINTERS;
    AR2 = AR0;
    AR1 = SPRAY;
    object_from_model_numbered();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        struct object *drop = OBJECT(AR6);
        drop->kind = 163;
        drop->light = effect_light;
        drop->flags |= 0x4000;
        drop->position = *VIEW(struct vector, AR2);
        drop->angles.x = 1.2_f;
        AR3 = the_camera;
        drop->angles.y = angle_wrap_r0(-OBJECT(AR3)->angles.y);
        drop->velocity.x = random_around(0.1_f);
        drop->velocity.z = random_around(0.1_f);
        drop->velocity.y = random_float(0.05_f) - 0.15_f;
        drop->spin.z = random_around(0.6_f);
        drop->spin.y = random_around(0.06_f);
        drop->spin.x = random_around(0.06_f);
        part_and_motion_with(R0 = 1);
        MOTION(AR1)->draw = R0 = 0x00416280u;
        show_in_world();
        if (LEAVE) return;
    }
    POINTERS = kept;
}
PORT(00416040) { drop_off_him(); }
/* On the ground it bursts. */
PORT(00416280) {
    if (paused_by) return;
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    struct object *drop = OBJECT(AR6);
    drop->velocity.y = drop->velocity.y + 0.0055_f;
    F0 = drop->position.y - 0.05_f;
    if (!(0.0_f > F0)) {
        not_busy();
        drop->velocity.y = -0.04_f;
        drop->position.y = F0 = -0.1_f;
        AR0 = AR6 + offsetof(struct object, position) / 4;
        AR1 = AR0 + 6;
        drops_there();
        R1 = old_random & 1;
        play_from_list(SOUNDS_2, R0 = R1 + 19);
        object_free_quietly(AR6);
        AR0 = 0;
    }
    AR6 = ar6;
}

void sprays(void) {
    process_start(0x00415620u, 180);
    EDIT(struct process, AR0)->ar4 = AR6;
    AR1 = AR0;
    AR0 = opponent_of(AR6);
    EDIT(struct process, AR1)->ar5 = AR0;
}
PORT(004155c0) { sprays(); }
/* Fifteen drops in a ring fly at the opponent AR5. */
static int spray_begins(void) {
    AR1 = SPRAY;
    object_from_model_numbered();
    if (LEAVE || FLAGS & ZERO) return 0;
    struct object *it = OBJECT(AR6);
    it->kind = 163;
    it->light = effect_light;
    object_go_to(AR6, AR4);
    it->position.y = -1.4_f;
    AR3 = the_camera;
    it->angles.y = angle_wrap_r0(-OBJECT(AR3)->angles.y);
    flat_apart way = way_from(AR4);
    it->velocity.x = F1 = way.x * 0.175_f;
    it->velocity.z = F2 = way.z * 0.175_f;
    part_and_motion_with(R0 = 1);
    PART(AR0)->flags |= ALONE;
    MOTION(AR1)->flags |= TURNS;
    MOTION(AR1)->draw = 0x0049D1F0u;               /* only the particles move */
    PART(AR0)->angles.x = 1.2_f;
    MOTION(AR1)->spin.z = 0.7_f;
    many(15);
    if (FLAGS & ZERO) {
        object_free_quietly(AR6);
        return 0;
    }
    uint32_t left = R0;
    inverse_of(fixed_of((int32_t)left));
    F3 = F0 = full_turn * F0;
    AR1 = scratch_a;
    VECTOR(AR1)->z = F0 = 0.0_f;
    F2 = 0.0_f;
    if (left) {
        for (;;) {
            sine_and_cosine();
            VECTOR(AR1)->y = F1 = F1 * 0.014_f;
            VECTOR(AR1)->x = F0 = F0 * 0.03_f;
            particle_throw(AR0, AR1);
            F2 = F3 + F2;
            AR0 = *VIEW(ref, AR0);
            if (!--left) break;
        }
    }
    show_in_world();
    return !LEAVE;
}
/* The box from his head to his hips. False if he has none. */
static int box_of(ref him) {
    ref ar6 = AR6;
    int there = 0;
    AR6 = him;
    motions_start_over();
    if (LEAVE) return 0;
    motion_with(R0 = 2);
    if ((int32_t)AR1 > 0) {
        MOTION(AR1)->flags |= PLACED;
        AR2 = AR1;
        MOTION(AR2)->point = vector{0.01_f, -0.05_f, -0.1_f};
        F0 = -0.1_f;
        parts_find_places();
        if (LEAVE) return 0;
        AR2 = scratch_b;
        motion_with(R0 = 15);
        if (!(FLAGS & ZERO)) {
            VECTOR(AR2)->y = F0 = MOTION(AR1)->place.y;
            motion_with(R0 = 2);
            there = !(FLAGS & ZERO);
        }
    }
    if (there) {
        F0 = MOTION(AR1)->place.y;
        AR1 = GLOBAL(ref, 0x0053FF10u);
        VECTOR(AR1)->y = F0;
        const struct vector *at = &OBJECT(AR6)->position;
        VECTOR(AR1)->x = F0 = at->x - 0.3_f;
        VECTOR(AR2)->x = F0 = F0 + 0.6_f;
        VECTOR(AR1)->z = F0 = at->z - 0.3_f;
        VECTOR(AR2)->z = F0 = F0 + 0.6_f;
    }
    AR6 = ar6;
    return there;
}
/* Is the particle AR3 in it? Where it is, turned with the spray, goes to AR0. */
static int is_in_box(void) {
    AR0 = scratch_a;
    const struct particle *p = VIEW(struct particle, AR3);
    const struct vector *low = VIEW(struct vector, AR1), *high = VIEW(struct vector, AR2), *at = &OBJECT(AR6)->position;
    struct vector *here = VECTOR(AR0);
    F0 = F4 * p->position.x;
    F0 = at->x + F0;
    if (low->x > F0 || F0 > high->x) return 0;
    here->x = F0;
    F0 = F5 * p->position.z;
    F0 = at->z + F0;
    if (low->z > F0 || F0 > high->z) return 0;
    here->z = F0;
    F0 = p->position.y;
    F0 = at->y + F0;
    if (low->y > F0 || F0 > high->y) return 0;
    here->y = F0;
    return 1;
}
enum { MELTS = 0x2013 };
static void hits_there(void) {
    F0 = random_float(0.1_f) + 0.85_f;
    never_busy();
    drop_off_him();
    if (LEAVE) return;
    ref ar0 = AR0;
    AR0 = AR5 == fighter_1 ? fighter_1_process : fighter_2_process;
    R0 = VIEW(struct process, AR0)->doing;
    AR0 = ar0;
    if (R0 != MELTS) return;
    F0 = 0.3_f;
    pool_there();
    if (LEAVE || FLAGS & ZERO) return;
    bleeds(AR0, AR5);
    camera_forward(0.02_f);
    OBJECT(AR0)->velocity.x = F0;
    OBJECT(AR0)->velocity.z = F1;
    not_busy();
    if (!random_chance(100)) return;
    ref ar6 = AR6;
    AR6 = AR5;
    R0 = 8;
    bleed();
    if (LEAVE) return;
    AR6 = ar6;
}
PORT(00415620) {
    if (!step_now()) {
        if (!spray_begins()) {
            if (!LEAVE) process_end();
            return;
        }
        AR4 = 90;
    } else {
        if ((int32_t)--AR4 < 0) goto over;
    }
    AR0 = OBJECT(AR6)->parts;
    AR3 = PART(AR0)->particles;
    set_flag(ZERO, !AR3);
    if (!AR3) goto over;
    R0 = AR5;
    is_fighter();
    if (FLAGS & ZERO) {
        if (!box_of(AR5)) {
            if (LEAVE) return;
        } else {
            F2 = OBJECT(AR6)->angles.y;
            sine_and_cosine();
            F5 = F0;
            F4 = F1;
            for (;;) {
                if (is_in_box()) {
                    hits_there();
                    if (LEAVE) return;
                    ref low = AR1;
                    AR1 = AR3;
                    AR0 = OBJECT(AR6)->parts;
                    AR3 = *VIEW(ref, AR1);
                    part_drop_particle();
                    AR1 = low;
                } else {
                    AR3 = *VIEW(ref, AR3);
                }
                set_flag(ZERO, !AR3);
                if (!AR3) break;
            }
        }
    }
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    F0 = F0 * F0;
    F1 = F1 * F1 + F0;
    F2 = edge + 30.0_f;
    if (F1 > F2) goto over;
    process_sleep(1, 0x00415620u, 1);
    return;
over:
    object_free_quietly(AR6);
    process_end();
}

/* ---- what burns ------------------------------------------------------------------------------------------------ */

/* Small flames on parts of AR6, now here, now there, until somebody puts them out. */
void burns(void) { process_start(0x00414BB0u, 177); }
PORT(00414b90) { burns(); }
PORT(00414bb0) {
    switch (step_now()) {
    case 0:
        process_call(until_he_fights, 0x00414BB0u, 1);
        return;
    case 1:
        break;
    default:
        not_busy();
        process_start(0x00414CF0u, 178);
        if ((int32_t)--AR4 >= 0) {
            goto next;
        }
    }
    if (game_phase == 4) {
        play_one_of(0x004ED828u);               /* a scream */
        if (LEAVE) return;
    }
    AR4 = 4;
next:
    R0 = 12;
    R0 = random_below(12) + 1;
    R0 += 6;
    process_sleep(R0, 0x00414BB0u, 2);
}
/* What there is to know about each of the ten: its script, how high, how far to either side, how large, on which part. */
static int flame_begins(void) {
    R0 = random_below(10);
    R0 = R0 * 5;
    AR3 = R0 + REF(0x004D57B0u);
    AR1 = *VIEW(ref, AR3);
    AR1 = REF(*VIEW(uint32_t, AR1)) & 0x3FFFFF;    /* the first word of the script: its mesh, and above that a time */
    part_from_mesh(AR1);
    if (FLAGS & ZERO) return 0;
    part_add_motion(AR0);
    if (FLAGS & ZERO) {
        part_free(AR0, part_object(AR0));
        return 0;
    }
    return 1;
}
PORT(00414cf0) {
    if (!step_now()) {
        if (!flame_begins()) {
            process_end();
            return;
        }
        const uint32_t *w = VIEW(uint32_t, AR3);
        const fixed *f = VIEW(fixed, AR3);
        motion_set_script(AR1, w[0]);
        struct part *flame = PART(AR0);
        flame->number = 0;
        flame->position.y = f[1];
        flame->position.x = random_around(f[2]);
        flame->position.z = random_around(f[2]);
        MOTION(AR1)->draw = PLAIN;
        MOTION(AR1)->size = f[3];
        MOTION(AR1)->shade = 255;
        AR5 = AR0;
        AR3 += 5;
        AR0 = part_with(AR6, R0 = w[4]);
        AR1 = AR0;
        AR0 = AR5;
        part_attach();
    } else {
        AR0 = AR5;
        AR1 = PART(AR0)->motion;
        motion_step(AR0, AR1);
        if (LEAVE) return;
        R0 = AR0;
        if (!AR0) {
            process_end();
            return;
        }
    }
    process_sleep(1, 0x00414CF0u, 1);
}
PORT(00414fc0) {
    part_free(AR0, part_object(AR0));
    AR0 = 0;
}
static void puts_out(void) {
    process_kill_own(177);
    process_kill_own(178);
}
PORT(00414fe0) { puts_out(); }
/* The same when nothing at all is to move on him any more (HELD). */
void stops_572(void) { process_kill_own(572); }
PORT(00426d80) { stops_572(); }
void stiffens(void) {
    R0 = OBJECT(AR6)->flags |= HELD;
    stops_572();
    puts_out();
}
PORT(0048d0b0) { stiffens(); }
void burns_no_more(void) {
    stops_572();
    process_kill_own(177);
}
PORT(0048d0e0) { burns_no_more(); }

/* ---- Scorpion's breath ----------------------------------------------------------------------------------------- */

/* He takes his mask off: a skull (parts -20 and -21) hides his head, and what he had on is in his hand (-22). */
enum { HEAD = 2, HAND = 10, SKULL = -20, JAW = -21, MASK = -22 };
void mask_off(void) {
    object_find_part(AR6, R0 = (uint32_t)SKULL);
    if (!(FLAGS & ZERO)) return;
    AR0 = part_with(AR6, R0 = HEAD);
    AR2 = AR0;
    AR1 = REF(0x0050F38Cu);
    parts_from_model();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = (uint32_t)SKULL;
    AR1 = PART(AR0)->children.last;
    PART(AR1)->number = R0 = (uint32_t)JAW;
    PART(AR0)->angles.y = 5.9_f;
    R0 = PART(AR2)->flags |= UNSEEN;
    AR1 = AR2;
    list_prepend(AR1, AR0);
    AR0 = part_with(AR6, R0 = HAND);
    AR2 = AR0;
    own_costume();
    AR1 = FLAGS & ZERO ? REF(0x0050F3C4u) : REF(0x0050F3E0u);
#ifdef OMK4_APART
    if (who_is(AR6) == HUMAN_SMOKE) return;                /* what is on his face can't come off alone */
    if (who_is(AR6) == SMOKE) AR1 = ours_helmet(AR6 != fighter_1);
#endif
    parts_from_model();
    if (FLAGS & ZERO) return;
    struct part *mask = PART(AR0);
    mask->number = (uint32_t)MASK;
    mask->position = vector{-0.25_f, 0.05_f, 0.05_f};
    mask->angles = vector{1.2_f, 3.9_f, 0.3_f};
    F0 = 0.3_f;
    AR1 = AR2;
    list_prepend(AR1, AR0);
}
PORT(00416ae0) { mask_off(); }
/* And puts it on again. */
void mask_on(void) {
    AR0 = part_with(AR6, R0 = HEAD);
    if (!AR0) return;
    PART(AR0)->flags &= ~(uint32_t)UNSEEN;
    object_find_part(AR6, R0 = (uint32_t)SKULL);
    if (!(FLAGS & ZERO)) part_free(AR0, AR6);
    object_find_part(AR6, R0 = (uint32_t)MASK);
    if (!(FLAGS & ZERO)) part_free(AR0, AR6);
}
PORT(00416cb0) { mask_on(); }
static void mouth(fixed head, fixed jaw) {
    object_find_part(AR6, R0 = (uint32_t)SKULL);
    if (!(FLAGS & ZERO)) PART(AR0)->angles.x = F0 = head;
    object_find_part(AR6, R0 = (uint32_t)JAW);
    if (!(FLAGS & ZERO)) PART(AR0)->angles.x = F0 = jaw;
}
PORT(00416d40) { mouth(0.5_f, -1.4_f); }
void mouth_closed(void) { mouth(0.0_f, 0.0_f); }
PORT(00416db0) { mouth_closed(); }

/* Puffs of particles around the middle of the part, in all directions, some way out. */
static void puff(uint32_t wanted, fixed out) {
    many(wanted);
    if (FLAGS & ZERO) return;
    AR1 = scratch_a;
    for (;;) {
        struct vector *v = VECTOR(AR1);
        v->x = random_around(0.017_f);
        v->y = random_around(0.017_f);
        v->z = random_around(0.017_f);
        particle_throw(AR0, AR1);
        ref particle = AR0;
        AR0 = AR1;
        F0 = out;
        vector_scale();
        AR0 = particle;
        particle_place(AR0, AR1);
        AR0 = *VIEW(ref, AR0);
        set_flag(ZERO, !AR0);
        if (!AR0) return;
    }
}
/* For 31 frames fire comes out of the mouth of AR6 towards the opponent. */
void breathes_fire(void) {
    process_start(0x004163F0u, 181);
    EDIT(struct process, AR0)->ar6 = AR6;
}
PORT(004163c0) { breathes_fire(); }
static void breathes(void) {
    if (!step_now()) {
        AR4 = AR6;
        AR0 = opponent_of(AR6);
        SELF->local[0] = AR0;
        AR5 = 30;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.15_f) + 0.9_f;
    never_busy();
    if (object_from_script(REF(0x004D5640u))) {
        ref fire = AR6;
        struct object *it = OBJECT(fire);
        it->kind = 165;
        AR6 = AR4;
        motions_start_over();
        if (LEAVE) return;
        motion_with(R0 = HEAD);
        MOTION(AR1)->flags |= PLACED;
        MOTION(AR1)->point = vector{0.0_f, -0.05_f, -0.1_f};
        parts_find_places();
        if (LEAVE) return;
        AR6 = fire;
        it->position = MOTION(AR1)->place;
        AR2 = AR6 + offsetof(struct object, position) / 4;
        AR1 = SELF->local[0] + offsetof(struct object, position) / 4;
        AR0 = scratch_a;
        vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
        VECTOR(AR0)->y = 0.3_f;
        F1 = 0.75_f;
        F2 = 1.25_f;
        vector_vary();
        vector_normalize();
        F0 = 0.11_f;
        AR1 = AR0;
        AR0 = AR6 + offsetof(struct object, velocity) / 4;
        vector_scale();
        part_and_motion_with(R0 = 1);
        struct motion *m = MOTION(AR1);
        m->flags |= SIZED;
        m->size = 0.15_f;
        m->shade = 224;
        m->draw = 0x004168F0u;
        R1 = 6;
        F0 = 0.9_f;
        never_busy();
        if (!(FLAGS & ZERO)) {
            R1 = 4;
            F0 = 0.95_f;
            never_busy();
        }
        puff(R1, 1.6_f);
        show_in_world();
    }
    if (LEAVE) return;
    AR6 = AR4;
    process_sleep(1, 0x004163F0u, 1);
}
PORT(004163f0) { breathes(); }
PORT(004168f0) {
    ref ar6 = AR6;
    if (!paused_by) {
        ref ar0 = AR0, ar1 = AR1;
        AR0 = PART(AR0)->particles;
        set_flag(ZERO, !AR0);
        if (AR0) {
            AR1 = REF(0x004D58C8u);
            particles_slow();
        }
        AR1 = ar1;
        AR0 = ar0;
        AR6 = part_object(AR0);
        glow(0x201000);
        struct object *it = OBJECT(AR6);
        it->velocity.x = it->velocity.x * 0.965_f;
        it->velocity.y = it->velocity.y * 0.965_f;
        it->velocity.z = it->velocity.z * 0.965_f;
        MOTION(AR1)->size = F0 = MOTION(AR1)->size + 0.01_f;
        part_step_particles(AR0);
    }
    part_shade(AR1);
    AR6 = ar6;
}
/* Two steps in the scripts of such pictures (struct motion, script). */
PORT(00416ab0) { MOTION(AR1)->shade -= 45; }
PORT(00416ac0) { PART(AR0)->angles.z = F0 = 3.0_f; c->result = 0x00FFFFFF; }

/* Smoke rises from AR6: sixteen puffs. */
void smoke_rises(void) { process_start(0x00416E50u, 182); EDIT(struct process, AR0)->ar6 = AR6; }
PORT(00416e20) { smoke_rises(); }
PORT(00416e50) {
    if (!step_now()) {
        AR4 = AR6;
        AR5 = 15;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    F0 = random_float(0.19_f) + 0.8_f;
    never_busy();
    if (object_from_script(REF(0x004D56A0u))) {
        struct object *it = OBJECT(AR6);
        it->kind = 166;
        object_go_to(AR6, AR4);
        it->velocity.y = -0.07_f;
        it->angles.z = random_around(1.5_f) + 4.5_f;
        part_and_motion_with(R0 = 1);
        struct motion *m = MOTION(AR1);
        m->flags |= SIZED;
        m->size = 0.35_f;
        m->shade = 128;
        m->draw = 0x004171A0u;
        puff(4, 5.0_f);
        show_in_world();
    }
    if (LEAVE) return;
    AR6 = AR4;
    process_sleep(2, 0x00416E50u, 1);
}
PORT(004171a0) {
    if (!paused_by) {
        MOTION(AR1)->shade -= 5;
        MOTION(AR1)->size = F0 = MOTION(AR1)->size + 0.015_f;
        part_step_particles(AR0);
    }
    part_shade(AR1);
}
