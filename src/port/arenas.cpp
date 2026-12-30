/* An arena is prepared for a match, and what moves in it by itself: thunder and lightning, leaves, a fan and lamps.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "gold.h"

enum {                                             /* processes */
    LIGHT_FLASHES = 0x00429FC0u, LIGHTNING = 0x0042A050u, LEAVES_BLOW = 0x0042A2B0u,
    LEAVES_LAND = 0x0042A960u, HOWLS = 0x0042AB70u, LAMP_FLICKERS = 0x0042AC40u,
    TURNS_FASTER = 0x0042ACF0u, SWARM = 0x0042B010u, SWARMS_COME = 0x0042B270u,
};
enum { STAGE = 11, LEAF = 196, LEAF_ON_GROUND, BOLT = 2817 };          /* kinds of objects */

struct arena {
    ref models[2];                                 /* 00: they are read before */
    uint32_t begins;                               /* 08: a routine to call at the end, or 0 */
    ref model;                                     /* 0C */
    ref angles, scripts;                           /* 10: how its parts stand, and what meshes they show in turn; or 0 */
    uint32_t plain;                                /* 18 */
    fixed unknown[4];                              /* 1C */
    struct vector lamp;                            /* 2C: where the light comes from, */
    fixed brightness;                              /* 38 */
    uint32_t process;                              /* 3C: a process for each of the two, or 0 */
};
static_assert(sizeof(struct arena) == 16 * 4, "an arena is 16 words");

/* ---- before the match --------------------------------------------------------------------------------------------------- */

static void light_numbers(fixed a, fixed b, fixed c, fixed d) {
    GLOBAL(fixed, 0x004D3308u) = a;
    GLOBAL(fixed, 0x004D330Cu) = b;
    GLOBAL(fixed, 0x004D3300u) = c;
    GLOBAL(fixed, 0x004D3304u) = F0 = d;
}
void lights_plain(void) { light_numbers(2.0_f, 2.0_f, 1.0_f, 1.0_f); }
PORT(0042ae00) { lights_plain(); }
static bool storm_begins(void) {                   /* the sky turns */
    R0 = 1;
    part_and_motion_with(R0);
    if (LEAVE) return false;
    struct motion *sky = MOTION(AR1);
    sky->spin.y = -0.00035_f;
    sky->flags |= TURNS;
    GLOBAL(uint32_t, 0x004D3140u) = R0 = 0x60000000u;
    process_start(LIGHTNING, 36);
    return true;
}
/* Arena R0: AR6 is the object. */
static void arena_begins(void) {
#ifdef OMK4_APART
    gold_arena_begins(R0);
#endif
    struct pointers kept = POINTERS;
    arena_words();
    const struct arena *arena = VIEW(struct arena, AR5);
    AR2 = arena->process;
    if (AR2) {
        for (R4 = 1;; R4 = 2) {
            R2 = 16;
            process_create(AR2);
            if (R4 == 2) break;
        }
    }
    R0 = arena->plain;
    scene_is_plain();
    light_numbers(arena->unknown[0], arena->unknown[1], arena->unknown[2], arena->unknown[3]);
    lamp_on();
    struct object *lamp = OBJECT(AR0);
    lamp->position = arena->lamp;
    lamp->brightness = F0 = arena->brightness;
    AR1 = arena->model;
    object_from_model_numbered();
    if (LEAVE) return;
    GLOBAL(ref, 0x00538728u) = AR6;
    struct object *stage = OBJECT(AR6);
    stage->kind = STAGE;
    stage->light = effect_light;
    R0 = arena->scripts;
    if (R0) {
        AR1 = R0;
        object_set_scripts();
    }
    R0 = arena->angles;
    if (R0) {
        AR1 = R0;
        AR1 = REF(*VIEW(uint32_t, AR1));
        AR0 = stage->parts;
        part_unpack_angles();
    }
    AR0 = AR6;
    list_prepend(drawn_fe08, AR0);
    skull_floor();
#ifdef OMK4_APART
    if (the_arena == THE_CLIFF && !storm_begins()) return;
#endif
    R0 = arena->begins;
    if (R0) {
        port_call(R0);
        if (LEAVE) return;
    }
    R0 = AR6;
    POINTERS = kept;
    AR6 = R0;
}
PORT(00429b60) { arena_begins(); }

/* What two arenas begin with. */
PORT(0042acc0) { process_start(SWARMS_COME, 35); }
PORT(00429f10) { }
PORT(0042acd0) {                              /* the Prison has a fan */
    process_start(TURNS_FASTER, 129);
    arcade_prison();
}
/* With leaves in the wind. */
PORT(00429f20) {
    if (!storm_begins()) return;
    R0 = kodes;
    TESTED = R0 & KODE_NO_RAIN;
    if (!(R0 & KODE_NO_RAIN)) {
        process_start(LEAVES_BLOW, 35);
        process_start(LEAVES_LAND, 196);
    }
}

/* ---- a storm ---------------------------------------------------------------------------------------------------------------- */

/* The light goes by a list: how bright, and for how many frames, up to a 0. */
PORT(00429fc0) {
    if (!step_now()) AR6 = effect_light;
    OBJECT(AR6)->brightness = F0 = *VIEW(fixed, AR5++);
    R0 = *VIEW(uint32_t, AR5++);
    if (!R0) {
        process_end();
        return;
    }
    process_sleep(R0, LIGHT_FLASHES, 1);
}
PORT(0042a050) {                           /* now and then there is lightning in the sky, until somebody has won the round */
    if (step_now()) {
        R0 = round_winner;
        if (R0) {
            process_end();
            return;
        }
        never_busy();
        if (FLAGS & ZERO) {
            random_below(R0 = 11);
            R1 = R0 + R0;
            AR3 = R1 + REF(0x005400A8u);                 /* which picture, and how it lights everything */
            AR1 = R0 + REF(0x004E0D68u);                 /* and its thunder */
            R0 = *VIEW(uint32_t, AR1);
            ref ar0 = AR0;
            play_from_list(SOUNDS_2, R0);
            if (LEAVE) return;
            AR0 = ar0;
            R0 = *VIEW(uint32_t, AR3++);
            object_from_script(R0);
            if (LEAVE) return;
            if (!(FLAGS & ZERO)) {
                struct object *bolt = OBJECT(AR6);
                bolt->kind = BOLT;
                F0 = 220.0_f;
                bolt->position.x = random_around(F0);
                F0 = 85.0_f;
                random_float(F0);
                F0 = -F0 - 30.0_f;
                bolt->position.y = F0;
                R0 = R0 >> 16 & MIRRORED;
                bolt->flags = R0 = bolt->flags | R0;
                AR0 = AR6;
                show_flat(drawn_fe18, AR0, 0xC2);
                AR5 = *VIEW(uint32_t, AR3++);
                process_start(LIGHT_FLASHES, 130);
            }
        }
    }
    random_below(R0 = 120);
    R0 = R0 + 1 + 35;
    process_sleep(R0, LIGHTNING, 1);
}

/* ---- leaves -------------------------------------------------------------------------------------------------------------------- */

static int object_from(ref model) {     /* AR0 */
    AR1 = model;
    object_from_model();
    return !LEAVE && !(FLAGS & ZERO);
}
#define other_leaves GLOBAL(uint32_t, 0x0053FF80u)

/* A swarm of eight comes from where the camera looks, with the wind: F7 is how strong it is, and F6 how strong it gets. */
static int leaf_comes(void) {
    if (!object_from(REF(other_leaves ? 0x00504324u : 0x00503EA8u))) return 0;
    AR6 = AR0;
    struct object *it = OBJECT(AR6);
    it->kind = R0 = LEAF;
    object_show_world(AR0);
    if (LEAVE) return 0;
    AR1 = it->parts;
    AR2 = the_camera;
    struct part *part = PART(AR1);
    const struct object *camera = VIEW(struct object, AR2);
    F0 = 0.25_f;
    random_around(F0);
    it->angles.y = F0 = F0 - camera->angles.y;
    IR0 = 2 * SELF->local[1] + 14;                 /* two numbers of its own say how far away: from, and how much more */
    F0 = VIEW(fixed, AR7)[IR0];
    random_float(F0);
    IR0++;
    F0 = VIEW(fixed, AR7)[IR0] + F0;
    part->position.z = F0;
    F0 = F0 * -0.3_f - 1.0_f;
    it->position.y = F0;
    F3 = F0 * 6.0_f;
    F2 = -camera->angles.y;
    cosine_of(F2);
    it->velocity.x = F0 = F7 * F0;
    F0 = F3 * F0;
    it->position.x = F0 = camera->position.x + F0;
    sine_of(F2);
    it->velocity.z = F0 = F7 * F0;
    F0 = F3 * F0;
    it->position.z = F0 = camera->position.z + F0;
    it->velocity.y = F2 = 0.1_f;
    F3 = F7;
    direction_of(F2, F3);
    part->angles.z = F0;
    F3 = part->position.z * 1.3_f;
    AR0 = AR1;
    part->flags = R0 = part->flags | 0x4000;
    part_add_half(AR0, R0 = 8);
    if (FLAGS & ZERO) return 0;
    AR1 = REF(0x004E0D98u);                              /* where each is among the others */
    for (;;) {
        struct particle *leaf = EDIT(struct particle, AR0);
        const fixed *at = VIEW(fixed, AR1);
        leaf->position = vector{F3 * at[0], F3 * at[1], F3 * at[2]};
        F0 = leaf->position.z;
        AR1 += 3;
        AR0 = leaf->next;
        set_flag(ZERO, !AR0);
        if (!AR0) return 1;
    }
}
PORT(0042a2b0) {
    struct process *self = SELF;
    if (!step_now()) {
        self->number[2] = 1.0_f, self->number[3] = 3.0_f;
        self->number[4] = 1.0_f, self->number[5] = 4.0_f;
        self->number[6] = 7.0_f, self->number[7] = 5.0_f;
        F6 = 0.025_f;
        self->number[0] = F7 = F6;
        self->local[1] = R0 = 0;
    } else {
        if (finishing_move) {
            process_sleep(3, LEAVES_BLOW, 1);
            return;
        }
    }
    AR0 = self->local[1] + REF(0x004E0E10u);
    R0 = *VIEW(uint32_t, AR0);
    never_busy();
    if (FLAGS & ZERO && leaf_comes()) {
        R0 = self->local[1] + 1;
        if (R0 == 3) R0 = 0;
        self->local[1] = R0;
    }
    if (LEAVE) return;
    random_chance(R0 = 2);
    if (FLAGS & CARRY) {
        F0 = 0.12_f;
        random_around(F0);
        self->number[0] = F0 = self->number[0] + F0;
    }
    F0 = self->number[0];
    F1 = (F6 - F0) * 0.01_f;
    self->number[0] = F0 = F1 + F0;
    F0 = (F0 - F7) * 0.02_f;
    F7 = F0 + F7;
    process_sleep(3, LEAVES_BLOW, 1);
}

/* For each object of the world: a leaf that has come down stays on the ground a while, if it isn't too close. */
enum { FALLEN = 0x0042A9D0u };
PORT(0042a9d0) {
    struct object *it = OBJECT(AR0);
    R0 = it->kind;
    if (it->kind == LEAF) {
        F0 = it->position.y;
        if (!(0.0_f > F0)) {
            AR6 = AR0;
            it->kind = R0 = LEAF_ON_GROUND;
            AR0 = it->parts;
            F0 = PART(AR0)->position.z;
            int stays = !(7.0_f > F0);
            if (stays) {
                part_add_motion(AR0);
                stays = !(FLAGS & ZERO);
            }
            if (stays) {
                R1 = other_leaves;
                motion_set_script(AR1, R0 = R1 ? REF(0x004E0C28u) : REF(0x004E0C10u));
                struct part *part = PART(AR0);
                part->angles.x = 5.783_f;
                part->angles.z = F0 = 0.0_f;
                AR0 = part->particles;
                particles_lie_down();
                object_stand_still(AR6);
                it->position.y = F0 = 0.0_f;
            } else {
                object_free_quietly(AR6);
            }
        }
    } else if (it->kind == LEAF_ON_GROUND) {
        AR0 = it->parts;
        AR1 = PART(AR0)->motion;
        motion_step(AR0, AR1);
        if (LEAVE) return;
    }
    set_flag(CARRY, 0);
}
PORT(0042a960) {
    if (step_now()) {
        AR0 = world_objects;
        R0 = FALLEN;
        list_each(AR0, R0);
        if (LEAVE) return;
    }
    process_sleep(1, LEAVES_LAND, 1);
}

/* Up to two swarms of twenty, each for as long as it has been told; the second is the longer one. */
#define swarms GLOBAL(int8_t, 0x00535F04u)
enum { IN_A_SWARM = 20 };
PORT(0042b010) {
    struct process *self = SELF;
    if (!step_now()) {
        int32_t frames = swarms * 200;
        fixed higher = fixed_of(swarms) * 4.0_f;
        for (int i = 0; i < IN_A_SWARM; i++) {
            object_from(REF(0x00504340u));
            if (LEAVE) return;
            struct object *it = OBJECT(AR0);
            self->local[i] = AR0;
            if (FLAGS & ZERO) break;
            AR1 = it->parts;
            PART(AR1)->flags = R0 = (PART(AR1)->flags | 0x400) & ~0x80u;
            object_show_world(AR0);
            it->position.x = random_around(F0 = 7.0_f);
            it->position.z = random_around(F0 = 7.0_f);
            it->position.y = random_float(F0 = 4.0_f) - higher;
            it->velocity.y = random_float(F0 = 0.01_f) + 0.02_f;
            it->velocity.x = random_float(F0 = 0.003_f) + 0.001_f;
            it->velocity.z = random_float(F0 = 0.003_f) + 0.001_f;
        }
        R5 = (uint32_t)frames;
    } else {
        for (int i = 0; i < IN_A_SWARM; i++) {
            AR0 = self->local[i];
            if (AR0 && VIEW(struct object, AR0)->position.y > 0.0_f) {
                object_free(AR0);
                self->local[i] = 0;
            }
        }
        if ((int32_t)--R5 <= 0) {
            swarms = (int8_t)(swarms - 1);
            for (int i = 0; i < IN_A_SWARM; i++) {
                AR0 = self->local[i];
                object_free(AR0);
            }
            process_end();
            return;
        }
    }
    process_sleep(1, SWARM, 1);
}
PORT(0042b270) {
    if (!step_now()) {
        swarms = 0;
    } else {
        if (swarms < 2) {
            process_start(SWARM, LEAF);
            swarms = (int8_t)(swarms + 1);
        }
    }
    process_sleep(1, SWARMS_COME, 1);
}

/* ---- other things ----------------------------------------------------------------------------------------------------------------- */

PORT(0042ab60) { process_start(HOWLS, 0); }       /* there is a sound now and then */
enum { HOWL = 104 };
PORT(0042ab70) {
    if (step_now()) {
        random_chance(R0 = 400);
        if (FLAGS & CARRY) {
        } else {
            play_from_list(SOUNDS_2, R0 = HOWL);
            if (LEAVE) return;
        }
    }
    random_word();
    GLOBAL(uint32_t, 0x0053FD44u) = R0 = (R0 & 127) + 540;
    process_sleep(R0, HOWLS, 1);
}
/* The light of the object AR6 flickers by a list with a 0 at its end. */
#define FLICKER REF(0x004E0E20u)
PORT(0042ac10) {
    AR6 = OBJECT(AR6)->light;
    process_start(LAMP_FLICKERS, 43);
}
PORT(0042ac40) {
    if (!step_now()) AR4 = FLICKER;
    while ((F0 = *VIEW(fixed, AR4++)) == 0.0_f) {
        AR4 = FLICKER;
    }
    OBJECT(AR6)->brightness = F0;
    process_sleep(1, LAMP_FLICKERS, 1);
}
PORT(0042acf0) {                              /* part 1 begins to turn after a second, and gets faster for twelve */
    uint32_t step = step_now();
    if (!step) {
        part_and_motion_with(R0 = 1);
        MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | TURNS;
        AR4 = AR0;
        AR5 = AR1;
        process_sleep(60, TURNS_FASTER, 1);
        return;
    }
    if (step == 1) {
        R4 = 120;
    } else {
        if ((int32_t)--R4 <= 0) {
            process_end();
            return;
        }
    }
    MOTION(AR5)->spin.z = F0 = MOTION(AR5)->spin.z + 0.001_f;
    process_sleep(6, TURNS_FASTER, 2);
}
