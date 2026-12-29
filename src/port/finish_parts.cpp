/* What the fatalities do, piece by piece: how one begins, heads that roll, a hail of knives, bodies that fall apart.
 *
 * A fatality is a script (moves.cpp). Its commands play the animations, and start the routines below as processes of their
 * own or call them for one of the two. By then both stand still, nothing burns, and the screen shows only the scene.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3 };
enum { A_HEAD = 128, A_KNIFE = 163, UPPER_BODY = 126 };    /* kinds of objects */

static void attach(ref to) {                       /* the part AR0 */
    AR1 = to;
    list_prepend(AR1, AR0);
}
static void same_side(ref object) {                /* the object is mirrored if AR6 is */
    R0 = OBJECT(AR6)->flags & MIRRORED;
    OBJECT(object)->flags |= R0;
}

/* ---- how one begins --------------------------------------------------------------------------------------------- */

static void finish_begins(void) {
    drop_weapon();
    if (LEAVE) return;
    opponent_calls(0x004D5BE8u /* 00494570 */);      /* he drops his */
    if (LEAVE) return;
    R0 = game_phase;
    if (R0 != 2) R0 = game_phase = 11;
    places_for_two();
    place_find();
    place_keep();
    R1 = R0;
    models_go(2);
    fighters_read();
    AR0 = REF(0x005091DCu);
    model_read_into();
    if (LEAVE) return;
    finish_music();
    if (LEAVE) return;
    AR0 = 0x00490730u;                             /* he stands still */
    for_opponent(AR0);
    if (LEAVE) return;
    AR4 = SELF->opponent;
    fighter_ready();
    fighter_stop(AR6);
    burns_no_more();
    AR5 = AR6;
    AR6 = AR4;
    burns_no_more();
    processes_stop(R0 = 128);
    AR6 = AR5;
    bars_away();
}
PORT(0041ab90) { finish_begins(); }
void finish_here(void) {
    finish_begins();
    if (!LEAVE) process_return();
}
PORT(0041aad0) { finish_here(); }
void finish_in_middle(void) {
    if (step_now()) {
        process_return();
        return;
    }
    finish_begins();
    if (!LEAVE) process_call(to_the_middle, 0x0041AAF0u, 1);
}
PORT(0041aaf0) { finish_in_middle(); }

/* And how one ends for a body: it lies there. */
void stays(void) {
    process_sleep(60, 0x0041F1B0u, 1);
}
PORT(0041f1b0) { stays(); }
static void lies_in_blood(uint32_t part) {
    motion_with(R0 = part);
    pool_under();
}
static void headless_stays(void) {
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    lies_in_blood(HEAD);
    if (!LEAVE) stays();
}
PORT(0041b080) { headless_stays(); }
PORT(0041e0a0) { headless_stays(); }

/* ---- a head comes off ------------------------------------------------------------------------------------------- */

#define HEAD_ROLLS 0x0041B0C0u
static void head_is_off(void) {               /* what else hung from it goes with it */
    AR0 = part_with(AR6, R0 = HEAD);
    R0 = REF(0x0050F418u);
    part_set_mesh(AR0, R0);
    AR5 = AR0;
    while ((R0 = PART(AR5)->children.last)) {
        AR0 = R0;
        part_detach(AR0, AR6);
        attach(AR3);
    }
    process_start(HEAD_ROLLS, 0);
    process_return();
}
PORT(0041afd0) { head_is_off(); }
void head_falls(void) {                       /* for process_call */
    R0 = 0;
    bleed();
    if (LEAVE) return;
    R0 = 8;
    bleed();
    if (LEAVE) return;
    AR0 = part_with(AR6, R0 = HEAD);
    AR1 = PART(AR0)->mesh;
    object_from_mesh();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        struct object *head = OBJECT(AR0);
        head->kind = A_HEAD;
        head->light = effect_light;
        F4 = OBJECT(AR6)->flags & MIRRORED ? -1.0_f : 1.0_f;
        same_side(AR0);
        head->spin.z = F0 = 0.08_f;
        AR4 = AR0;
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
        part_and_motion_with(R0 = HEAD);
        head->position = MOTION(AR1)->place;
        AR3 = head->parts;
        PART(AR3)->position = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        AR1 = *VIEW(ref, by_character(0x005402F8u, SELF->character));        /* what is under it */
        parts_from_model();
        if (!(FLAGS & ZERO)) attach(AR3);
    }
    head_is_off();
}
PORT(0041ad60) { head_falls(); }
/* It bounces towards the middle of the two until it lies still. */
PORT(0041b0c0) {
    if (!step_now()) {
        AR6 = AR4;
        show_in_world();
        if (LEAVE) return;
        F3 = 0.005_f;
        F4 = middle.x;
        F5 = middle.z;
        towards_place();
        F4 = F4 * F3;
        F5 = F3 * F5;
        OBJECT(AR6)->velocity = vector{F4, -0.03_f, F5};
        F0 = -0.03_f;
        R5 = 1;
    } else {
        struct object *head = OBJECT(AR6);
        drop_ahead();
        if (LEAVE) return;
        head->spin.z = head->spin.z * 0.99_f;
        head->velocity.y = F0 = 0.002_f + head->velocity.y;
        if (!(0.0_f > F0) && (F0 = head->position.y + 0.15_f) > 0.0_f) {
            if (R5) {
                F0 = head->position.x;
                F1 = head->position.z;
                pool_at();
                if (LEAVE) return;
                R5 = 0;
            }
            head->angles.y = 0.3_f + head->angles.y;
            head->velocity.x = head->velocity.x * 0.7_f;
            head->velocity.z = head->velocity.z * 0.7_f;
            head->velocity.y = F0 = head->velocity.y * -0.45_f;
            if (!(-0.01_f > F0)) {
                object_stand_still(AR6);
                object_stop_turning(AR6);
                process_end();
                return;
            }
        }
    }
    process_sleep(1, HEAD_ROLLS, 1);
}

/* ---- Sub-Zero's and Noob Saibot's ------------------------------------------------------------------------------- */

PORT(0041b3a0) {
    if (!step_now()) process_call(finish_in_middle, 0x0041B3A0u, 1);
    else do_script(0x004D5C10u);
}
/* The camera flies to where both can be seen. */
PORT(0041b440) { do_script(0x004D5C78u); }
static void stops_there(void) {
    fighter_stop(AR6);
    do_script(0x004D5CA0u);
}
PORT(0041b550) { stops_there(); }
PORT(0041b450) {                            /* he slides over the ground, as far as it is to the other */
    uint32_t step = step_now();
    if (!step) {
        R5 = 8;
        process_call(play_from_first_until, 0x0041B450u, 1);
        return;
    }
    if (step == 1) {
        frame_go_next();
        if (LEAVE) return;
        F0 = apart - 0.8_f;
        if (!(0.0_f > F0)) {
            F0 = 6.6_f * F0;
            process_sleep((uint32_t)fixed_whole(F0), 0x0041B450u, 2);
            return;
        }
    }
    stops_there();
}
PORT(0041b570) {                           /* the other one bursts */
    if (!step_now()) process_call(bursts_to_pieces, 0x0041B570u, 1);
    else do_script(0x004D5CC8u);
}
static void trembles_once(void) { do_script(0x004D5CE8u); }
PORT(0041b900) { trembles_once(); }
PORT(0041b910) { }
PORT(0041b860) {                            /* twenty times, and once more */
    if (!step_now()) {
        AR4 = 20;
        R4 = 0;
    } else {
        if ((int32_t)--AR4 < 0) {
            R4 = 1;
            trembles_once();
            process_end();
            return;
        }
    }
    trembles_once();
    process_sleep(2, 0x0041B860u, 1);
}
/* The ice that he shoots. With AR5 the other one is frozen for good. */
PORT(0041b920) {
    uint32_t step = step_now();
    if (step > 1) {
        AR6 = SELF->opponent;
        own_colours();
        if (!LEAVE) process_end();
        return;
    }
    if (!step) {
        AR5 = R4;
        aims();
        missile_begins();
        missile_from(0x004D5D00u);
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        struct object *ice = OBJECT(AR0);
        ref it = AR0;
        AR1 = PART(ice->parts)->motion;
        MOTION(AR1)->script = R0 = REF(0x004F0880u);
        AR1 = SELF->toward_x;
        F6 = *VIEW(fixed, AR1);
        AR1 = SELF->toward_z;
        F7 = *VIEW(fixed, AR1);
        F6 = F6 * 0.2_f;
        F7 = F7 * 0.2_f;
        ice->velocity.x = F6;
        ice->velocity.z = F7;
        AR6 = it;
        F0 = apart * 5.0_f;
        process_sleep((uint32_t)fixed_whole(F0), 0x0041B920u, 1);
        return;
    }
    ref ice = AR6;
    AR6 = SELF->opponent;
    turns_to_ice();
    AR6 = ice;
    AR1 = 0x0041F1B0u;
    opponent_does();
    if (LEAVE) return;
    play_from_list(SOUNDS_2, R0 = 14);
    if (LEAVE) return;
    object_free_quietly(AR6);
    set_flag(ZERO, !AR5);
    if (AR5) process_end();
    else process_sleep(1, 0x0041B920u, 2);
}

/* The cold gathers in both his hands, more and more of it. */
#define COLD_DRAW 0x0041C0F0u
static void cold_in_hand(void) {              /* his part AR5 */
    struct pointers kept = POINTERS;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = AR5);
    AR3 = AR1;
    AR4 = AR6;
    if (object_from_script(REF(0x004D6008u))) {
        struct object *cloud = OBJECT(AR6);
        cloud->spin.z = F7;
        cloud->kind = 90;
        cloud->position = MOTION(AR3)->place;
        struct motion *m = picture(ALONE, 0, F6);
        m->shade = 80;
        m->flags |= SIZED;
        m->target = AR3;
        m->draw = COLD_DRAW;
        show_in_world();
        if (LEAVE) return;
        many(25);
        if (!(FLAGS & ZERO)) {
            F7 = GLOBAL(fixed, 0x004D3350u);
            AR1 = scratch_a;
            for (;;) {
                struct vector *v = VECTOR(AR1);
                random_around(9.0_f);
                F3 = F1 * F0;
                F4 = F2 * F0;
                random_around(6.0_f);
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
    POINTERS = kept;
}
PORT(0041bca0) { cold_in_hand(); }
PORT(0041c0f0) {
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2, ar6 = AR6;
    if (!paused_by) {
        MOTION(AR1)->size = 0.0035_f + MOTION(AR1)->size;
        int32_t shade = (int32_t)MOTION(AR1)->shade + 5;
        MOTION(AR1)->shade = R0 = shade > 255 ? 255 : (uint32_t)shade;
    }
    part_shade(AR1);
    if (!paused_by) {
        part_step_particles(AR0);
        AR6 = part_object(AR0);
        OBJECT(AR6)->spin.z = OBJECT(AR6)->spin.z * 1.1_f;
        AR0 = scratch_a;
        AR1 = MOTION(AR1)->target + offsetof(struct motion, place) / 4;
        AR2 = AR6 + offsetof(struct object, position) / 4;
        vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
        F0 = 0.15_f;
        AR1 = AR0;
        vector_scale();
        AR1 = AR0;
        AR2 = AR6 + offsetof(struct object, velocity) / 4;
        vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
        F0 = 0.01_f;
        AR1 = AR0;
        vector_limit(VECTOR(AR0), VECTOR(AR1), F0);
        AR1 = AR0;
        AR2 = AR6 + offsetof(struct object, velocity) / 4;
        AR0 = AR2;
        vector_add(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    }
    AR6 = ar6;
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0041bbb0) {
    uint32_t step = step_now();
    if (step == 1) {
        AR5 = 10;
        F7 = 0.012_f;
        cold_in_hand();
        if (!LEAVE) process_sleep(1, 0x0041BBB0u, 2);
        return;
    }
    if (!step) {
        AR4 = 45;
        F6 = 0.02_f;
    } else {
        F0 = 0.002_f;
        F6 = F6 + 0.002_f;
        if ((int32_t)--AR4 < 0) {
            process_end();
            return;
        }
    }
    AR5 = 9;
    F7 = -0.012_f;
    cold_in_hand();
    if (!LEAVE) process_sleep(1, 0x0041BBB0u, 1);
}

/* ---- a hail of knives ---------------------------------------------------------------------------------------------- */

/* Reiko throws them, and in Gold Mileena does (roster.h), with her hands and with her mouth. A list has eight words for each: the part it
 * is for, whether it stays in it, where it is to stick, and how it is turned. A number below 0 between them is a wait. */
struct knife { uint32_t part, stays; struct vector point; fixed y, x, z; };
#define KNIFE_TURN GLOBAL(fixed, 0x004D334Cu)

/* Each has routines of its own, which do the same. */
struct hail {
    uint32_t hits;                                 /* 0 until the first one hits, and -1 after the last */
    uint32_t begins, script;                       /* what the other one does: he waits for the first, and goes on */
    uint32_t moves, aims, flies;                   /* the knives */
    uint32_t pushed, jumps, cries, sounds, bleeds; /* and what else goes on while they hit */
    uint32_t thrower, list;
    uint32_t model;
    bool from_mouth;                               /* or else with both hands in turn */
    bool one_piece;                                /* how the model is made */
    fixed spin;
};
static const struct hail reikos = {
    0x00535E68u, 0x0041C430u, 0x004D5D60u, 0x0041CC00u, 0x0041CC90u, 0x0041CD60u, 0x0041C510u, 0x0041C690u, 0x0041C9E0u, 0x0041C960u,
    0x0041C8E0u, 0x0041D260u, 0x004D6018u, 0x0050FF24u, false, true, 0.7_f,
};
#define hits_of(hail) GLOBAL(int32_t, (hail)->hits)

static void hail_begins(const struct hail *of, uint32_t routine) {
    hits_of(of) = (int32_t)(R0 = 0);
    process_call(finish_in_middle, routine, 1);
}
static void hail_stand(const struct hail *of, uint32_t script) {
    AR1 = of->begins;
    opponent_does();
    if (LEAVE) return;
    sway();
    do_script(script);
}
PORT(0041c360) {
    if (!step_now()) hail_begins(&reikos, 0x0041C360u);
    else hail_stand(&reikos, 0x004D5D10u);
}
static void waits_for_first(const struct hail *of) {
    if (!step_now()) {
        face_opponent();
        process_start(of->moves, 0);
    } else {
        R0 = (uint32_t)hits_of(of);
        if (R0) {
            do_script(of->script);
            return;
        }
    }
    process_sleep(1, of->begins, 1);
}
PORT(0041c430) { waits_for_first(&reikos); }
static void hail_over(uint32_t script) {
    lies_in_blood(4);
    if (!LEAVE) do_script(script);
}
PORT(0041c4b0) { hail_over(0x004D5D90u); }
static void head_stays(void) {
    lies_in_blood(HEAD);
    if (!LEAVE) stays();
}
PORT(0041c4e0) { head_stays(); }

static void step_back(void) {
    OBJECT(AR6)->position.x = F6 + OBJECT(AR6)->position.x;
    OBJECT(AR6)->position.z = F0 = F7 + OBJECT(AR6)->position.z;
}
static void pushed_back(const struct hail *of) {
    uint32_t step = step_now();
    if (step > 1) {
        R0 = (uint32_t)hits_of(of);
        if (hits_of(of) < 0) {
            step_back();
            process_end();
            return;
        }
    } else if (!step) {
        aims();
        F6 = SELF->number[14] * -0.15_f;
        F7 = SELF->number[15] * -0.15_f;
        AR5 = 19;
    } else if ((int32_t)--AR5 >= 0) {
    } else {
        step = 2;
    }
    if (step > 1) {
        process_sleep(1, of->pushed, 2);
        return;
    }
    step_back();
    process_sleep(5, of->pushed, 1);
}
PORT(0041c510) { pushed_back(&reikos); }
static void jumps(const struct hail *of) {         /* every hit throws him up at once, and he is down in four frames */
    static const fixed by[] = {-0.1_f, 0.01_f, 0.02_f, 0.03_f, 0.04_f};
    uint32_t step = step_now(), next = step + 1;
    fixed *height = &OBJECT(AR6)->position.y;
    if (step > 8) {
        *height = *height + 0.04_f;
        process_end();
        return;
    }
    if (step < 5) {
        if (!step) AR5 = 24;
        *height = *height + by[step];
        if (step == 4 && (int32_t)--AR5 >= 0) {
            *height = *height + by[0];
            next = 1;
        }
    } else if (step == 5) {
        R0 = (uint32_t)hits_of(of);
        if (hits_of(of) >= 0) next = 5;
        else *height = *height + by[0];
    } else {
        *height = *height + by[step - 5];
    }
    process_sleep(1, of->jumps, next);
}
PORT(0041c690) { jumps(&reikos); }
static void drips(const struct hail *of) {
    if (!step_now()) {
        AR5 = 5;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    lies_in_blood(HEAD);
    if (!LEAVE) process_sleep(18, of->bleeds, 1);
}
PORT(0041c8e0) { drips(&reikos); }
static void hits_sound(const struct hail *of) {
    if (!step_now()) {
        AR5 = 9;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    play_one_of(0x004ED868u);
    if (!LEAVE) process_sleep(10, of->sounds, 1);
}
PORT(0041c960) { hits_sound(&reikos); }
static void cries_out(const struct hail *of) {
    static const uint8_t cries[] = {3, 2, 9, 3, 1, 0, 8}, waits[] = {20, 15, 15, 35, 1};
    uint32_t step = step_now();
    if (step > 6) step = 6;
    if (step == 5) {
        R0 = (uint32_t)hits_of(of);
        if (hits_of(of) < 0) {
            process_sleep(5, of->cries, 6);
            return;
        }
        process_sleep(1, of->cries, 5);
        return;
    }
    if (!step) {
        AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
        SELF->character = R0 = VIEW(struct process, AR0)->character;
    }
    R0 = cries[step];
    play_voice();
    if (LEAVE) return;
    if (step == 6) process_end();
    else process_sleep(waits[step], of->cries, step + 1);
}
PORT(0041c9e0) { cries_out(&reikos); }

/* What the knives do: for each the place it is meant for, and then whether it is there. */
static void knives_move(const struct hail *of) {
    AR0 = world_objects;
    R0 = of->aims;
    list_each(AR0, R0);
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    AR0 = world_objects;
    R0 = of->flies;
    list_each(AR0, R0);
    if (!LEAVE) process_sleep(1, of->moves, 1);
}
PORT(0041cc00) { knives_move(&reikos); }
static void knife_aims(void) {
    R0 = OBJECT(AR0)->kind;
    if (R0 == A_KNIFE) {
        AR2 = OBJECT(AR0)->state;
        const struct knife *knife = VIEW(struct knife, AR2);
        motion_with(R0 = knife->part);
        MOTION(AR1)->flags |= PLACED | 32;
        MOTION(AR1)->point = knife->point;
        R0 = (uint32_t)knife->point.z.bits;
    }
    FLAGS &= ~(uint32_t)CARRY;
}
PORT(0041cc90) { knife_aims(); }
static int reached(void) {
    const struct vector *way = VIEW(struct vector, AR0);
    F1 = 0.2_f;
    F0 = way->x < 0.0_f ? -way->x : way->x;
    if (F0 > F1) return 0;
    F0 = way->y < 0.0_f ? -way->y : way->y;
    if (F0 > F1) return 0;
    F0 = way->z < 0.0_f ? -way->z : way->z;
    return !(F0 > F1);
}
static void knife_goes_on(const struct hail *of) {
    R0 = OBJECT(AR0)->kind;
    if (R0 != A_KNIFE) return;
    struct object *it = OBJECT(AR0);
    AR4 = AR0;
    AR3 = it->state;
    motion_with(R0 = VIEW(struct knife, AR3)->part);
    AR1 += offsetof(struct motion, place) / 4;
    AR2 = AR4 + offsetof(struct object, position) / 4;
    AR0 = scratch_a;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    if (!reached()) {
        vector_normalize();
        F0 = 0.15_f;
        AR1 = AR0;
        AR0 = AR4 + offsetof(struct object, velocity) / 4;
        vector_scale();
        return;
    }
    R0 = (uint32_t)hits_of(of);
    if (!R0) {
        hits_of(of) = (int32_t)(R0 = 1);
        process_start(of->pushed, 0);
        process_start(of->jumps, 0);
        process_start(of->cries, 0);
        process_start(of->sounds, 0);
        process_start(of->bleeds, 0);
    }
    AR0 = AR4 + offsetof(struct object, position) / 4;
    F0 = 0.3_f;
    pool_there();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        camera_forward(F0 = 0.02_f);
        OBJECT(AR0)->velocity.x = F0;
        OBJECT(AR0)->velocity.z = F1;
    }
    AR0 = scratch_a;
    AR1 = AR4 + offsetof(struct object, velocity) / 4;
    F0 = -0.3_f;
    vector_scale();
    AR1 = AR4 + offsetof(struct object, position) / 4;
    drop_from();
    if (LEAVE) return;
    const struct knife *knife = VIEW(struct knife, AR3);
    R0 = knife->stays;
    if (!R0) {
        object_free(AR0 = AR4);
        return;
    }
    R0 = knife->part;
    int deep = R0 == HEAD;
    if (deep) {                                    /* the last one */
        ref ar3 = AR3;
        hits_of(of) = -1;
        R0 = 0xFFFFFFFFu;
        play_one_of(0x004ED868u);
        if (LEAVE) return;
        AR3 = ar3;
    } else {
        random_chance(R0 = 200);
        deep = !!(FLAGS & CARRY);
    }
    if (deep) {
        ref ar6 = AR6;
        AR6 = AR4;
        it->position.y = it->position.y + 0.1_f;
        R0 = 8;
        bleed();
        if (LEAVE) return;
        it->position.y = it->position.y + -0.1_f;
        AR6 = ar6;
    }
    AR0 = part_with(AR6, R0 = knife->part);
    AR1 = AR0;
    AR0 = it->parts;
    struct part *p = PART(AR0);
    p->position = knife->point;
    p->angles.x = angle_wrap_r0(F0 = knife->x * KNIFE_TURN);
    p->angles.y = angle_wrap_r0(F0 = KNIFE_TURN * knife->y);
    p->angles.z = angle_wrap_r0(F0 = KNIFE_TURN * knife->z);
    part_detach(AR0, part_object(AR0));
    list_prepend(AR1, AR0);
    object_free(AR0 = AR4);
}
static void knife_flies(const struct hail *of) {        /* for list_each: it goes on to the next one */
    knife_goes_on(of);
    if (!LEAVE) FLAGS &= ~(uint32_t)CARRY;
}
PORT(0041cd60) { knife_flies(&reikos); }
static void throws(const struct hail *of) {
    uint32_t step = step_now();
    if (step == 1) {
        AR5++;
    } else {
        if (!step) {
            AR4 = AR6;
            AR5 = REF(of->list);
        }
        SELF->local[0] = R0 = !step || step == 2;
    }
    R0 = *VIEW(uint32_t, AR5);
    if (!R0) {
        process_end();
        return;
    }
    if ((int32_t)R0 < 0) {
        process_sleep(-R0, of->thrower, 1);
        return;
    }
    AR1 = REF(of->model);
    if (of->one_piece) object_from_mesh();
    else object_from_model();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        struct object *knife = OBJECT(AR0);
        ref it = AR0;
        knife->kind = A_KNIFE;
        knife->light = effect_light;
        knife->state = AR5;
        AR6 = AR4;
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
        R0 = HEAD;
        if (!of->from_mouth) {
            R1 = SELF->local[0];
            R0 = R1 ? 9 : 10;
        }
        motion_with(R0);
        AR6 = it;
        knife->position = MOTION(AR1)->place;
        R0 = OBJECT(AR4)->flags & MIRRORED;
        knife->flags = R0 = knife->flags | R0;
        F0 = quarter_turn + OBJECT(AR4)->angles.y;
        knife->angles.y = angle_wrap_r0(F0);
        if (of->spin != 0.0_f) knife->spin.z = F0 = of->spin;
        object_show_last(AR6);
    }
    AR5 += sizeof(struct knife) / 4;
    R0 = SELF->local[0];
    if (R0) process_sleep(1, of->thrower, 3);
    else process_sleep(2, of->thrower, 2);
}
PORT(0041d260) { throws(&reikos); }

/* ---- Jarek's: he tears the heart out, and others ------------------------------------------------------------------ */

PORT(0041df20) {
    if (!step_now()) process_call(finish_in_middle, 0x0041DF20u, 1);
    else do_script(0x004D5DB0u);
}
void blood_runs(void) { process_start(0x0041D7D0u, 0); }
PORT(0041d550) { blood_runs(); }
PORT(0041d7d0) {
    uint32_t step = step_now();
    if (!step) {
        R0 = 0;
        bleed();
        if (LEAVE) return;
        R0 = 8;
        bleed();
        if (!LEAVE) process_sleep(1, 0x0041D7D0u, 1);
        return;
    }
    if (step == 1) {
        AR4 = AR6;
        if (!bursts(REF(0x004D69D0u))) {
            process_end();
            return;
        }
        process_place_at(AR0, AR4);
        process_place_still(AR0);
        process_sleep(10, 0x0041D7D0u, 2);
        return;
    }
    R0 = 0;
    bleed();
    if (LEAVE) return;
    if (step == 2) process_sleep(10, 0x0041D7D0u, 3);
    else process_end();
}
/* A model of his bones in place of him: AR0, or zero is set. */
static void bones_of(void) {
    ref ar1 = AR1, ar4 = AR4, ar6 = AR6;
    AR4 = AR6;
    AR1 = REF(0x0050F434u);
    object_from_model_numbered();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        struct object *bones = OBJECT(AR0);
        const struct object *he = VIEW(struct object, AR4);
        R0 = he->flags & MIRRORED;
        bones->flags |= R0;
        object_draw_solid();
        object_clear_80();
        height_from_part();
        OBJECT(AR6)->ground = F0 = OBJECT(AR6)->position.y;
        AR6 = AR0;
        bones->light = he->light;
        bones->flags |= 0x180000;
        object_go_to(AR6, AR4);
        bones->angles.y = he->angles.y;
        bones->animation = he->animation;
        bones->frame = (int32_t)(R0 = 0);
        object_show_world(AR0);
        if (LEAVE) return;
        set_flag(ZERO, !AR0);
    }
    AR6 = ar6;
    AR4 = ar4;
    AR1 = ar1;
}
PORT(0041d560) { bones_of(); }
PORT(0041d770) {
    bones_of();
    if (LEAVE || FLAGS & ZERO) return;
    OBJECT(AR6)->flags = R0 = OBJECT(AR6)->flags | HIDDEN;
    AR6 = AR0;
    set_flag(ZERO, !AR6);
}
/* A picture that turns one way or the other, any size. */
static void picture_any(fixed size, fixed least, fixed spin) {
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->flags |= ALONE;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->flags |= SIZED | TURNS;
    PART(AR0)->angles.x = random_float(full_turn);
    PART(AR0)->angles.y = random_float(full_turn);
    PART(AR0)->angles.z = random_float(full_turn);
    MOTION(AR1)->size = random_float(size) + least;
    MOTION(AR1)->spin.z = random_around(spin);
    MOTION(AR1)->draw = R0 = 0x0049D1F0u;          /* its particles go on */
    process_end();
}
PORT(0041a8c0) {
    AR0 = AR6;
    object_leave_list(AR0);
    object_show(drawn_fe0c, AR0);
    picture_any(0.4_f, 0.6_f, 0.4_f);
}
PORT(0041d930) { picture_any(0.5_f, 0.7_f, 0.4_f); }
PORT(0041da90) {                            /* for 30 frames */
    if (!step_now()) {
        picture(ALONE, SIZED, 0.35_f);
        F0 = 0.35_f;
        R4 = 30;
    } else {
        if ((int32_t)--R4 <= 0) {
            vanish();
            return;
        }
    }
    object_sized();
    part_step_particles(AR0);
    process_sleep(1, 0x0041DA90u, 1);
}

/* Things stick in AR6, by a list: the part, a mesh, where it is and how it is turned. */
struct stuck { uint32_t part, mesh; fixed x, minus_y, z, minus_turn_y, turn_x, turn_z; };
static void things_stick(void) {
    for (;;) {
        const struct stuck *it = VIEW(struct stuck, AR3);
        R0 = it->part;
        AR3++;
        if (!R0) break;
        object_find_part(AR6, R0);
        if (FLAGS & ZERO) break;
        AR2 = AR0;
        AR1 = it->mesh;
        AR3++;
        part_from_mesh(AR1);
        if (FLAGS & ZERO) break;
        struct part *p = PART(AR0);
        p->position = vector{it->x, -it->minus_y, it->z};
        AR3 += 4;
        p->angles.y = angle_wrap_r0(F0 = KNIFE_TURN * -it->minus_turn_y);
        AR3++;
        p->angles.x = angle_wrap_r0(F0 = KNIFE_TURN * it->turn_x);
        AR3++;
        p->angles.z = angle_wrap_r0(F0 = KNIFE_TURN * it->turn_z);
        attach(AR2);
    }
    for (int i = 7; i >= 0; i--) (&POINTERS)->ar[i] = stack_pop();
}
static void these_stick(ref list) {
    for (int i = 0; i < 8; i++) stack_push(POINTERS.ar[i]);
    AR3 = list;
    things_stick();
}
PORT(0041dc00) { things_stick(); }
PORT(0041db70) { these_stick(REF(0x004D6A18u)); }
PORT(0041dba0) { these_stick(REF(0x004D6C80u)); }
PORT(0041dbd0) { these_stick(REF(0x004D6D88u)); }

PORT(0041de30) {                            /* an axe in his head */
    play_from_list(SOUNDS_2, R0 = 11);
    if (LEAVE) return;
    AR0 = part_with(AR6, R0 = HEAD);
    AR2 = AR0;
    AR1 = REF(0x0050F5F4u);
    parts_from_model();
    if (FLAGS & ZERO) return;
    attach(AR2);
    AR0 = PART(AR0)->children.last;
    PART(AR0)->angles.y = angle_wrap_r0(F0 = -0.025_f);
    AR0 = PART(AR0)->siblings.previous;
    PART(AR0)->angles.y = F0 = 0.025_f;
}
PORT(0041dfc0) {
    AR1 = 0x0041DFF0u;
    opponent_does();
    if (!LEAVE) do_script(0x004D5DE0u);
}
PORT(0041dff0) {
    if (step_now()) {
        do_script(0x004D5E10u);
        return;
    }
    play_from_list(SOUNDS_3, R0 = 18);
    if (LEAVE) return;
    process_call(head_falls, 0x0041DFF0u, 1);
}

/* His upper half is a model of its own from now on: its legs are not seen, and of him nothing else is. */
static void no_legs(void) {
    part_hides_with(11);
    part_hides_with(12);
}
static void half_falls(uint32_t routine) {      /* it falls, bounces, and lies there */
    if (!step_now()) {
        play_from_list(SOUNDS_3, R0 = 18);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, R0 = 11);
        if (LEAVE) return;
        R0 = 8;
        bleed();
        if (LEAVE) return;
        R0 = 4;
        bleed();
        if (LEAVE) return;
        R0 = 3;
        bleed();
        if (LEAVE) return;
        AR5 = AR0 = opponent_of(AR6);
        double_of();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        ref half = AR0;
        part_withdraws_with(NECK);
        AR0 = half;
        AR4 = AR6;
        AR6 = AR0;
        OBJECT(AR6)->kind = UPPER_BODY;
        object_show_world(AR0);
        if (LEAVE) return;
        no_legs();
        part_hides_with(HEAD);
        part_alone_hides_with(4);
        R2 = 619;
        AR2 = 0x0044B6D0u;                         /* drops fly between the two halves */
        process_create(AR2);
        OBJECT(AR6)->velocity.y = -0.14_f;
        OBJECT(AR6)->fall = F0 = 0.008_f;
        OBJECT(AR6)->animation = REF(0x004FE600u);
        OBJECT(AR6)->frame = (int32_t)(R0 = 0);
    } else {
        struct object *half = OBJECT(AR6);
        half->velocity.y = F0 = half->velocity.y + 0.008_f;
        if (!(0.0_f > F0) && (F0 = half->position.y + 0.15_f) > 0.0_f) {
            half->velocity.y = F0 = half->velocity.y * -0.7_f;
            if (!(-0.07_f > F0)) {
                fighter_stop(AR6);
                motions_start_over();
                parts_find_places();
                if (LEAVE) return;
                lies_in_blood(HEAD);
                if (LEAVE) return;
                lies_in_blood(4);
                if (!LEAVE) process_end();
                return;
            }
            fighter_lands();
            if (LEAVE) return;
        }
    }
    frame_show();
    if (LEAVE) return;
    object_step(1);
    process_sleep(1, routine, 1);
}
PORT(0041e0e0) { half_falls(0x0041E0E0u); }

/* ---- Reptile's: acid for two seconds ------------------------------------------------------------------------------ */

static void acid_pours(void) {
    if (!step_now()) {
        R4 = AR0 = opponent_of(AR6);
        AR4 = AR6;
        AR5 = 120;
    } else {
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
    }
    AR3 = 1;
    AR6 = AR4;
    motions_start_over();
    motion_with(R0 = HEAD);
    if (!(FLAGS & ZERO)) {
        MOTION(AR1)->flags |= PLACED;
        AR2 = AR1;
        MOTION(AR2)->point = vector{0.01_f, -0.05_f, -0.1_f};
        parts_find_places();
        if (LEAVE) return;
        for (;;) {
            if (!object_from_script(REF(0x004D46D0u))) break;
            struct object *drop = OBJECT(AR6);
            drop->kind = 71;
            drop->flags |= 0x4000;
            drop->position = MOTION(AR2)->place;
            flat_apart way = towards[AR4 == fighter_2];
            F1 = way.x;
            F2 = way.z;
            F0 = random_around(0.04_f) + 0.16_f;
            F1 = F1 * F0;
            F2 = F0 * F2;
            F1 = random_around(0.02_f) + F1;
            F2 = random_around(0.02_f) + F2;
            drop->velocity.x = F1;
            drop->velocity.z = F2;
            drop->velocity.y = random_float(0.06_f) + 0.06_f;
            struct motion *m = picture(0, SIZED, 0.0_f);
            m->target = R4;
            m->draw = 0x0040F380u;
            m->size = random_float(0.2_f) + 0.22_f;
            many(1);
            if (!(FLAGS & ZERO)) {
                struct particle *p = EDIT(struct particle, AR0);
                p->velocity.y = random_float(0.01_f) + 0.008_f;
                F0 = random_float(0.04_f) + 0.06_f;
                p->velocity.x = F1 = drop->velocity.x * F0;
                p->velocity.z = F1 = F0 * drop->velocity.z;
            }
            show_in_world();
            if (LEAVE) return;
            if ((int32_t)--AR3 < 0) break;
        }
        if (LEAVE) return;
    }
    process_sleep(1, 0x0041E490u, 1);
}
PORT(0041e490) { acid_pours(); }

/* ---- Scorpion's: he takes the mask off ----------------------------------------------------------------------------- */

PORT(0041e960) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x0041E960u, 1);
        return;
    }
    place_find();
    R1 = R0;
    AR0 = REF(0x0050F2D8u);
    model_read_into();
    if (LEAVE) return;
    AR5 = AR6;
    opponent_calls(0x004D5E50u /* 00490C20 */);      /* the other one faces him */
    if (!LEAVE) do_script(0x004D5E58u);
}
PORT(0041ea50) {                            /* another model in his place */
    AR0 = REF(0x0052B69Cu);
    AR1 = REF(0x0053FD00u);
    if (AR6 != fighter_1) AR0 = AR1;
    *EDIT(uint32_t, AR0) = R0 = 0;
    R0 = OBJECT(AR6)->flags |= HIDDEN;
    AR5 = AR6;
    AR1 = REF(0x0050FB18u);
    object_from_model_numbered();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        stays();
        return;
    }
    AR6 = AR0;
    struct object *it = OBJECT(AR6);
    it->position.y = -0.9_f;
    F0 = OBJECT(AR5)->position.x;
    F1 = OBJECT(AR5)->position.z;
    it->position.x = F0;
    it->position.z = F1;
    it->light = effect_light;
    object_draw_solid();
    face_opponent();
    AR0 = AR6;
    object_clear_80();
    object_show_world(AR0);
    if (LEAVE) return;
    it->angles.y = F0 = OBJECT(AR5)->angles.y;
    do_script(0x004D5E88u);
}
PORT(0041ebd0) {
    play_one_of(0x004ED868u);
    if (LEAVE) return;
    may_touch = R0 = 1000;
    AR0 = 0x004903A0u;
    for_opponent(AR0);
    if (LEAVE) return;
    opponent_to_him();
    AR1 = 0x0041EC50u;
    opponent_does();
    if (LEAVE) return;
    opponent_to_him();
    do_script(0x004D5EB0u);
}
PORT(0041ec50) {
    OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y + -0.3_f;
    do_script(0x004D5EF8u);
}
PORT(0041ec70) {
    struct object *it = OBJECT(AR6);
    F5 = it->position.x;
    F6 = it->position.y;
    F7 = it->position.z;
    uint32_t numbers[7];
    memcpy(numbers, &R1, sizeof numbers);
    object_settle(AR6);
    static const uint8_t wounds[] = {4, 8, 8, 8};
    for (unsigned i = 0; i < sizeof wounds; i++) {
        R0 = wounds[i];
        bleed();
        if (LEAVE) return;
    }
    memcpy(&R1, numbers, sizeof numbers);
    it->position = vector{F5, F6, F7};
    do_script(0x004D5F10u);
}
PORT(0041ed80) {                            /* only the upper half is left of him */
    double_of();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        ref half = AR0;
        part_withdraws_with(NECK);
        AR0 = half;
        AR4 = AR6;
        AR6 = AR0;
        F0 = OBJECT(AR6)->angles.y;
        OBJECT(AR6)->kind = UPPER_BODY;
        object_show_world(AR0);
        if (LEAVE) return;
        no_legs();
        part_alone_hides_with(4);
        AR5 = GLOBAL(ref, 0x005382A0u);
        R2 = 619;
        AR2 = 0x0044B6D0u;
        process_create(AR2);
        do_script(0x004D5F40u);
        if (LEAVE) return;
    }
    process_end();
}
PORT(0041ef10) { process_end(); }

/* ---- Fujin's: a wind towards the other one for four seconds --------------------------------------------------------- */

PORT(0041ef20) {
    if (!step_now()) {
        AR4 = AR6;
        AR5 = 230;
        process_sleep(1, 0x0041EF20u, 1);
        return;
    }
    for (AR3 = 2;;) {
        if (!object_from_script(REF(0x004D6E70u))) break;
        struct object *gust = OBJECT(AR6);
        object_go_to(AR6, AR4);
        F0 = random_float(1.1_f) - 0.5_f;
        gust->position.y = gust->position.y - F0;
        F3 = 0.4_f;
        F3 = random_around(0.08_f) + F3;
        flat_apart way = towards[AR4 == fighter_2];
        F1 = F3 * way.x;
        gust->velocity.x = F1;
        F2 = F3 * way.z;
        F2 = F0 + F2;
        gust->velocity.z = F2;
        F1 = F1 + F1;
        F2 = F2 + F2;
        gust->position.x = gust->position.x + F1;
        gust->position.z = gust->position.z + F2;
        show_plain(128);
        if ((int32_t)--AR3 < 0) break;
    }
    if (LEAVE) return;
    if ((int32_t)--AR5 < 0) {
        process_end();
        return;
    }
    process_sleep(1, 0x0041EF20u, 1);
}

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

/* After Kung Lao's hat. */
PORT(000f3760) { headless_stays(); }
PORT(000f37e0) { half_falls(0x000F37E0u); }

/* Mileena's come from her mouth, or from both hands. */
static const struct hail
    from_mouth = {golds(0x8C326230), 0x000F3E00u, golds(0x8C325198), 0x000F46E0u, 0x000F47A0u, 0x000F4860u, 0x000F3F60u, 0x000F4100u,
                  0x000F44E0u, 0x000F4440u, 0x000F4380u, 0x000F4DA0u, golds(0x8C3251E4), golds(0x8C56D644), true, false, 0.0_f},
    from_hands = {golds(0x8C326234), 0x000F5140u, golds(0x8C3259D4), 0x000F5A20u, 0x000F5AE0u, 0x000F5BA0u, 0x000F52A0u, 0x000F5440u,
                  0x000F5820u, 0x000F5780u, 0x000F56C0u, 0x000F60E0u, golds(0x8C325A20), golds(0x8C570B2C), false, false, 1.0_f};

PORT(000f5040) {
    if (!step_now()) hail_begins(&from_hands, 0x000F5040u);
    else hail_stand(&from_hands, golds(0x8C325988));
}
PORT(000f3cc0) {
    if (!step_now()) {
        hail_begins(&from_mouth, 0x000F3CC0u);
        return;
    }
    place_find();
    R1 = R0;
    AR0 = golds_ref(0x8C56D11C);
    model_read_into();
    if (!LEAVE) hail_stand(&from_mouth, golds(0x8C325140));
}
PORT(000f3e00) { waits_for_first(&from_mouth); }
PORT(000f5140) { waits_for_first(&from_hands); }
PORT(000f3ec0) { hail_over(golds(0x8C3251C8)); }
PORT(000f5200) { hail_over(golds(0x8C325A04)); }
PORT(000f3f20) { head_stays(); }
PORT(000f5260) { head_stays(); }
PORT(000f3f60) { pushed_back(&from_mouth); }
PORT(000f52a0) { pushed_back(&from_hands); }
PORT(000f4100) { jumps(&from_mouth); }
PORT(000f5440) { jumps(&from_hands); }
PORT(000f4380) { drips(&from_mouth); }
PORT(000f56c0) { drips(&from_hands); }
PORT(000f4440) { hits_sound(&from_mouth); }
PORT(000f5780) { hits_sound(&from_hands); }
PORT(000f44e0) { cries_out(&from_mouth); }
PORT(000f5820) { cries_out(&from_hands); }
PORT(000f46e0) { knives_move(&from_mouth); }
PORT(000f5a20) { knives_move(&from_hands); }
PORT(000f47a0) { knife_aims(); }
PORT(000f5ae0) { knife_aims(); }
PORT(000f4860) { knife_flies(&from_mouth); }
PORT(000f5ba0) { knife_flies(&from_hands); }
PORT(000f4da0) { throws(&from_mouth); }
PORT(000f60e0) { throws(&from_hands); }
#endif
