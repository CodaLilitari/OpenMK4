/* What the fatalities are made of: who speaks, parts that come and go, how one is turned to another, what is thrown and
 * where it lands, and bursts and smoke by script.
 *
 * The second fatality of most characters is a scene with a process of its own, the director. It keeps the two who are in
 * it in its own words 13 and 14, and in AR4 and AR5 while it runs.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

#define first_in_7178  GLOBAL(ref, 0x0053FDD0u)
#define first_in_717c  GLOBAL(ref, 0x00535FF0u)

static inline ref after(ref object) { return *VIEW(ref, object); }

/* ---- bursts, and smoke by script ------------------------------------------------------------------------------- */

/* Bursts by the script R1 at the place AR1. */
void bursts_at(uint32_t routine) {
    uint32_t r4 = R4;
    ref ar0 = AR0, ar4 = AR4, ar5 = AR5;
    AR4 = AR6;
    AR5 = R1;
    R4 = 193;
    process_start(routine, 192);
    if (!(FLAGS & CARRY)) {
        struct process *p = EDIT(struct process, AR0);
        p->place = *VIEW(struct vector, AR1);
        p->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
    }
    AR0 = ar0;
    AR4 = ar4;
    AR5 = ar5;
    R4 = r4;
}
PORT(00471340) { bursts_at(BURSTS); }
void bursts_if_few(void) {
    if (live_count > 56) return;
    bursts_at(0x0049DDE0u);
}
PORT(004714d0) { bursts_if_few(); }

/* The picture is to have a process of its own: for process_call. */
static void picture_ready(void) {
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->number = R0 = 1;
    AR0 = AR6;
    object_number_parts(AR0);
    if (!(FLAGS & ZERO)) object_add_motions(AR0);
    if (FLAGS & ZERO) {
        vanish();
        return;
    }
    shade_from_process();
    process_return();
}
PORT(00471680) { picture_ready(); }
/* How fast it turns (R1), and how large it is (R2). */
static void picture_turns(void) {
    struct motion *m = picture(CLOSE, SIZED | TURNS, F2);
    m->spin.z = F1;
    R0 = m->flags;
}
PORT(00471700) { picture_turns(); }

/* It goes on until its script is over, and fades. */
static void picture_goes_on(void);
static void picture_gone(void) {
    R0 = OBJECT(AR6)->parts;
    if (R0) picture_goes_on();
    else vanish();
}
static void picture_goes_on(void) {
    if (step_now()) {
        AR0 = OBJECT(AR6)->parts;
        if (!AR0) {
            vanish();
            return;
        }
        AR1 = PART(AR0)->motion;
        R0 = MOTION(AR1)->flags;
        if (R0 & SCRIPT_OVER) fades(51);
        picture_gone();
        return;
    }
    step_particles();
    process_sleep(1, 0x00471830u, 1);
}
PORT(00471830) { picture_goes_on(); }
PORT(00471910) { picture_gone(); }

/* Its particles fall faster and faster. What becomes of those that reach the ground, and of the picture, differs. */
struct falling {
    uint32_t routine, step;                        /* where it goes on */
    fixed faster;
    int lands;                                     /* those on the ground are gone */
    int alone, fades;
};
static void particles_fall(const struct falling *how) {
    R0 = PART(AR0)->particles;
    if (!R0) return;
    for (;;) {
        AR1 = R0;
        struct particle *p = EDIT(struct particle, AR1);
        p->velocity.y = F1 = p->velocity.y + how->faster;
        F0 = OBJECT(AR6)->position.y + p->position.y;
        if (how->lands) {
            ref ar2 = AR2;
            AR2 = p->next;
            if (!(0.0_f > F0)) part_drop_particle();
            R0 = AR2;
            AR2 = ar2;
        } else {
            R0 = p->next;
        }
        if (!R0) return;
    }
}
static void picture_falls(const struct falling *how, uint32_t step) {
    if (step) {
        AR0 = OBJECT(AR6)->parts;
        set_flag(ZERO, !AR0);
        if (AR0) {
            if (how->alone) R0 = PART(AR0)->flags |= ALONE;
            particles_fall(how);
            if (how->fades) {
                AR0 = OBJECT(AR6)->parts;
                AR1 = PART(AR0)->motion;
                R0 = MOTION(AR1)->flags;
                if (R0 & SCRIPT_OVER) fades(51);
            }
            R0 = OBJECT(AR6)->parts;
        }
        if (!AR0 || !R0) {
            vanish();
            return;
        }
    }
    step_particles();
    process_sleep(1, how->routine, how->step);
}
static const struct falling
    fading = {.routine = 0x004719E0u, .step = 1, .faster = 0.01_f, .lands = 0, .alone = 0, .fades = 1},
    splashing = {.routine = 0x00471EF0u, .step = 2, .faster = 0.01_f, .lands = 1, .alone = 0, .fades = 0},
    dripping = {.routine = 0x00472170u, .step = 2, .faster = 0.005_f, .lands = 1, .alone = 0, .fades = 0},
    falling = {.routine = 0x00472550u, .step = 1, .faster = 0.007_f, .lands = 0, .alone = 1, .fades = 1};
static void picture_fades(void) { picture_falls(&fading, step_now()); }
static void picture_sinks(void) { picture_falls(&falling, step_now()); }
PORT(004719e0) { picture_fades(); }
PORT(00472550) { picture_sinks(); }
static void picture_splashes(const struct falling *how) {
    uint32_t step = step_now();
    if (!step) {
        process_call(picture_ready, how->routine, 1);
        return;
    }
    if (step == 1) {
        F1 = 1.0_f;
        F2 = 0.7_f;
        picture_turns();
        AR0 = OBJECT(AR6)->parts;
        PART(AR0)->flags = R0 = PART(AR0)->flags | ALONE;
        AR1 = PART(AR0)->motion;
        MOTION(AR1)->spin.z = F1;
        step = 0;
    }
    picture_falls(how, step);
}
PORT(00471ef0) { picture_splashes(&splashing); }
PORT(00472170) { picture_splashes(&dripping); }
/* Those that begin with a turn and a size, and go on in one of the above. */
static int picture_begins(uint32_t routine, fixed spin, fixed size) {
    if (!step_now()) {
        process_call(picture_ready, routine, 1);
        return 0;
    }
    F1 = spin;
    F2 = size;
    picture_turns();
    return 1;
}
PORT(00471780) { if (picture_begins(0x00471780u, 0.0_f, 1.0_f)) picture_goes_on(); }
PORT(00471930) { if (picture_begins(0x00471930u, 1.0_f, 1.0_f)) picture_fades(); }
PORT(004723f0) { if (picture_begins(0x004723F0u, 1.0_f, 0.6_f)) picture_sinks(); }
PORT(004724a0) { if (picture_begins(0x004724A0u, 0.0_f, 0.15_f)) picture_sinks(); }
PORT(00472760) { if (picture_begins(0x00472760u, 0.1_f, 0.6_f)) picture_sinks(); }

/* Three lists of bursts one after the other: the busier the game is, the later one of them it takes. */
static ref less_if_busy(uint32_t lists) {
    F0 = 0.75_f;
    never_busy();
    if (FLAGS & ZERO) return REF(lists);
    F0 = 0.85_f;
    never_busy();
    return REF(lists + (FLAGS & ZERO ? 80 : 160));
}
/* The arcade had three of each, for when it was busy. */
void fan_spatters(void) {
    uint32_t r4 = R4;
    ref ar0 = AR0, ar5 = AR5;
    AR4 = AR6;
    AR5 = less_if_busy(0x004EA220u);
    R4 = 193;
    process_start(BURSTS, 192);
    if (!(FLAGS & CARRY)) {
        struct process *p = EDIT(struct process, AR0);
        p->place.x = random_around(0.76_f) + 0.0_f;
        p->place.y = random_around(0.86_f) + -2.0_f;
        p->place.z = F1 = random_around(0.36_f) + 12.25_f;
        p->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
    }
    AR0 = ar0;
    AR5 = ar5;
    R4 = r4;
}
PORT(00471bd0) { fan_spatters(); }
void fountain(void) {
    uint32_t r4 = R4;
    ref ar5 = AR5;
    AR4 = AR6;
    AR5 = less_if_busy(0x004EA310u);
    R4 = 193;
    process_start(BURSTS, 192);
    AR5 = ar5;
    R4 = r4;
}
PORT(00471df0) { fountain(); }

/* ---- sounds ---------------------------------------------------------------------------------------------------- */

/* The director speaks for one of the two: in the voice of the character that is, or of nobody. */
static void speaks_for(unsigned which) {
    ref he = SELF->local[which];
    uint32_t kind = OBJECT(he)->kind;
    SELF->character = kind == 1 ? character_1 : kind == 2 ? character_2 : he;
}
PORT(00474d30) { speaks_for(FIRST); }
PORT(00474dd0) { speaks_for(SECOND); }
void first_speaks(void) { speaks_for(FIRST); play_voice(); }
void second_speaks(void) { speaks_for(SECOND); play_voice(); }
PORT(00472830) { first_speaks(); }
PORT(00472810) { second_speaks(); }

/* A sound from the scenes' own list. Some of them are not played twice in a row. */
#define sound_time GLOBAL(uint32_t, 0x0054150Cu)
#define sound_last GLOBAL(uint32_t, 0x00541518u)
void scene_sound(void) {
    if ((R0 == 25 || R0 == 23 || R0 - 5 <= 4) && R0 == sound_last) {
        if ((int32_t)sound_time <= (int32_t)(frames_passed + 1)) return;
    } else {
        sound_time = frames_passed;
        sound_last = R0;
    }
    int32_t at = (int32_t)(2 * R0);
    if ((int32_t)R0 < 0) return;
    int32_t number = *(const int16_t *)(uintptr_t)(0x004EA7A0u + (uint32_t)at);
    play_sound(number);
}
PORT(00489f80) { scene_sound(); }
void sound_1_or_2(void) {
    R0 = random_below(2) + 1;
    scene_sound();
}
PORT(00472850) { sound_1_or_2(); }
void sound_66_to_69(void) {
    R0 = random_below(4) + 66;
    scene_sound();
}
PORT(00472880) { sound_66_to_69(); }
#define landed_at    GLOBAL(uint32_t, 0x00541304u)
#define landed_count GLOBAL(int32_t, 0x005414F0u)
static void lands_loudly(void) {              /* once a frame */
    if (landed_at == frames_passed) {
        if (++landed_count > 0) return;
    } else {
        landed_at = frames_passed;
        landed_count = 0;
    }
    R0 = random_below(4) + 5;
    scene_sound();
}
PORT(004728b0) { lands_loudly(); }
static void end_by_itself(void) { process_end_self(); }
PORT(00472910) {                              /* one, and then others, seventeen in all */
    uint32_t step = step_now();
    if (!step) {
        R0 = 21;
        scene_sound();
        process_sleep(17, 0x00472910u, 1);
        return;
    }
    if (step == 1) {
        AR4 = 15;
    } else {
        if ((int32_t)--AR4 < 0) {
            end_by_itself();
            return;
        }
    }
    R0 = random_below(3) + 11;
    scene_sound();
    process_sleep(6, 0x00472910u, 2);
}
PORT(004729f0) {                              /* one again and again, with waits from a list */
    if (step_now()) {
        R0 = 10;
        scene_sound();
    } else {
        AR4 = REF(0x004EA710u);
    }
    R0 = *VIEW(uint32_t, AR4++);
    if (R0) process_sleep(R0, 0x004729F0u, 1);
    else end_by_itself();
}

/* Whose scene it is, and who else is in it. */
void director_begins(void) { SELF->local[FIRST] = AR4; SELF->local[SECOND] = AR5; }
PORT(00452730) { director_begins(); }
void director_again(void) { AR4 = SELF->local[FIRST]; AR5 = SELF->local[SECOND]; }
PORT(00452760) { director_again(); }

/* ---- the two --------------------------------------------------------------------------------------------------- */

/* The vector AR0 keeps its direction and becomes as long as R2 says. */
void vector_long(void) {
    fixed as_long = F2;
    vector_normalize();
    F2 = as_long;
    struct vector *v = VECTOR(AR0);
    v->x = v->x * F2;
    v->y = v->y * F2;
    v->z = F1 = v->z * F2;
}
PORT(004767d0) { vector_long(); }
void vector_about(void) {
    struct vector *v = VECTOR(AR0);
    v->x = v->x + random_around(F2);
    v->y = v->y + random_around(F2);
    F0 = random_around(F2);
    v->z = F0 = v->z + F0;
}
PORT(00476870) { vector_about(); }

/* If one of them stands too far out, both glide towards the middle of the arena in 20 frames, and the camera with them.
 * For process_call. */
void to_the_middle(void) {
    if (step_now()) {
        F0 = 0.0_f;
        OBJECT(AR4)->velocity = OBJECT(AR5)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        AR0 = the_camera;
        OBJECT(AR0)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        process_return();
        return;
    }
    R0 = fighter_1;
    R1 = AR5 == R0 ? character_1 : character_2;
    if (R1 > 14) R1 = 14;
    AR1 = REF(0x004EA910u) + R1;                         /* how much room each needs */
    struct object *one = OBJECT(AR5), *other = OBJECT(AR4);
    F1 = one->position.x * one->position.x;
    F0 = one->position.z * one->position.z;
    F1 = F0 + F1;
    F2 = other->position.x * other->position.x;
    F0 = other->position.z * other->position.z;
    F2 = F0 + F2;
    if (F1 > F2) F2 = F1;
    root_of(F2);
    F2 = F0;
    F1 = arena_radius;
    R0 = (uint32_t)the_arena;
    if (R0 == 7) F1 = F1 - 2.5_f;
    F1 = F1 - *VIEW(fixed, AR1);
    if (!(F1 > F2)) {
        one->velocity = vector{-one->position.x, 0.0_f, -one->position.z};
        F2 = (F2 - F1) * 0.05_f;
        AR0 = AR5 + offsetof(struct object, velocity) / 4;
        vector_long();
        other->velocity = one->velocity;
        AR0 = the_camera;
        OBJECT(AR0)->velocity = one->velocity;
        F0 = one->velocity.z;
    }
    process_sleep(20, 0x00472A80u, 1);
}
PORT(00472a80) { to_the_middle(); }

/* The process of the second one goes on with a list: a routine, and what AR3 is to be for it. */
void second_goes_on(uint32_t list) {
    AR3 = SELF->local[SECOND];
    process_find_id(R0 = OBJECT(AR3)->kind);
    AR3 = REF(list);
    AR1 = *VIEW(uint32_t, AR3++);
    process_restart();
}
PORT(00472da0) { second_goes_on(c->argument[0]); }
void first_in_dust(void) {
    fixed f3 = F3, f4 = F4;
    ref ar1 = AR1, ar6 = AR6;
    AR6 = SELF->local[FIRST];
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = 3);
    F3 = MOTION(AR1)->place.x;
    F4 = MOTION(AR1)->place.z;
    dust_at();
    AR6 = ar6;
    AR1 = ar1;
    F4 = f4;
    F3 = f3;
}
PORT(00472e00) { first_in_dust(); }
static void let_go_of_kind(void) {
    AR0 = AR0 + REF(0x005360D4u);
    *EDIT(uint32_t, AR0) = R0 = 0;
}
PORT(00472fd0) { let_go_of_kind(); }
void first_let_go(void) { AR0 = OBJECT(AR4)->kind; let_go_of_kind(); }
PORT(00472fb0) { first_let_go(); }
void is_gone(ref fighter) {
    AR0 = OBJECT(fighter)->kind;
    let_go_of_kind();
    object_free(AR0 = fighter);
}
PORT(00472f30) { is_gone(AR4); }
PORT(00472f70) { is_gone(AR5); }
PORT(00473000) {                              /* a bright light for three frames */
    if (step_now()) {
        end_by_itself();
        return;
    }
    glow_add(0x808080);
    process_sleep(3, 0x00473000u, 1);
}
void processes_stop(uint32_t id) {          /* R1 stays */
    uint32_t r1 = R1;
    process_kill_id(id);
    R1 = r1;
}
PORT(00473060) { processes_stop(R0); }

void gets_there(void) {
    struct object *it = OBJECT(AR6);
    if (step_now()) {
        F0 = 0.0_f;
        it->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        process_return();
        return;
    }
    F5 = F4 - it->position.x;
    F6 = F1 - it->position.y;
    F7 = F2 - it->position.z;
    F0 = fixed_of((int32_t)R3);
    inverse_of(F0);
    F5 = F5 * F0;
    F6 = F6 * F0;
    F7 = F0 * F7;
    it->velocity = vector{F5, F6, F7};
    process_sleep(R3, 0x004730B0u, 1);
}
PORT(004730b0) { gets_there(); }

/* Which kind of body the character has: 0 a woman's, 2 Raiden's, 1 the others'. Zero is set for the first. */
static void body_of(ref first) {
    R1 = character_1;
    R0 = fighter_1;
    MATCHES = R0 == first;
}
static void body_kind(uint32_t r1) {
    if (!MATCHES) R1 = character_2;
    int woman = R1 == SONYA || R1 == TANYA;
    R0 = woman ? 0 : R1 == RAIDEN ? 2 : 1;
    set_flag(ZERO, woman);
    R1 = r1;
}
void first_body(void) { uint32_t r1 = R1; body_of(AR4); body_kind(r1); }
PORT(00474e70) { first_body(); }
void second_body(void) { uint32_t r1 = R1; body_of(AR5); body_kind(r1); }
PORT(00474ec0) { second_body(); }
PORT(00474f10) { uint32_t r1 = stack_pop(); body_kind(r1); }

/* Is the first one's character on a list? Zero is set if so. */
static void character_of_first(void) {
    R0 = fighter_1;
    R1 = AR4 == R0 ? character_1 : character_2;
}
PORT(004751b0) { character_of_first(); }
static void on_list(void) {                        /* R1 on the list AR1, which ends with -1 */
    for (ref at = AR1;;) {
        TESTED = *VIEW(uint32_t, at++);
        if (TESTED == R1) {
            set_flag(ZERO, 1);
            return;
        }
        if (*VIEW(int32_t, at) < 0) break;
    }
    set_flag(ZERO, 0);
}
PORT(004750e0) { on_list(); }
void first_on_list(ref list) {
    character_of_first();
    AR1 = list;
    on_list();
}
PORT(00474fc0) { first_on_list(REF(0x004EAAF0u)); }
PORT(00474ff0) { first_on_list(REF(0x004EAB10u)); }
PORT(00475020) { first_on_list(REF(0x004EAB20u)); }
PORT(00475050) { first_on_list(REF(0x004EAB28u)); }
PORT(00475080) { first_on_list(REF(0x004EAB40u)); }
PORT(004750b0) { first_on_list(REF(0x004EAB48u)); }

/* ---- animations of the two ------------------------------------------------------------------------------------- */

/* The object R4 is turned like R5, and stands where that stands. */
void turned_like(ref object, ref other) {
    struct object *o = OBJECT(object);
    const struct object *as = VIEW(struct object, other);
    R1 = as->flags & MIRRORED;
    o->flags = (o->flags & ~(uint32_t)MIRRORED) | R1;
    o->angles = as->angles;
    F0 = o->angles.z;
}
PORT(004756e0) { turned_like(AR4, AR5); c->result = R1; }
void stands_like(ref object, ref other) {
    OBJECT(object)->position.x = OBJECT(other)->position.x;
    OBJECT(object)->position.z = F0 = OBJECT(other)->position.z;
}
PORT(00475740) { stands_like(AR4, AR5); }
void turns_towards(void) {
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2;
    uint32_t r1 = R1;
    int part = 1.0_f > F6;
    AR1 = AR1 + offsetof(struct object, position) / 4;
    if (part) {
        AR0 = REF(0x00536018u);
        AR2 = AR6 + offsetof(struct object, position) / 4;
    } else {
        AR0 = AR6 + offsetof(struct object, angles) / 4;
        AR2 = AR0 - 3;
    }
    angles_towards();
    if (LEAVE) return;
    if (part) {
        struct vector *way = VECTOR(AR0);
        way->z = F0 = 0.0_f;
        AR1 = AR0;
        AR2 = AR6 + offsetof(struct object, angles) / 4;
        vector_subtract(way, way, VECTOR(AR2));
        angles_half(AR0);
        way->x = way->x * F6;
        way->y = F6 * way->y;
        way->z = F6 * way->z;
        vector_add(VECTOR(AR2), VECTOR(AR2), way);
        angles_whole(AR2);
        R1 = r1;
    }
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00476ae0) { turns_towards(); }

/* AR6 changes to the first picture of the animation AR4, by itself or as those do that move at the same time. The
 * director gets his two back after it. */
static void blend_on(void) { port_go_on(0x00428980u); }
static void is_first_picture(void) {
    OBJECT(AR6)->animation = AR4;
    OBJECT(AR6)->frame = (int32_t)(R0 = 0);
    AR4 = SELF->local[FIRST];
    AR5 = SELF->local[SECOND];
    process_return();
}
void changes_to(void) {
    if (step_now()) {
        is_first_picture();
        return;
    }
    R5 = 0;
    F6 = 0.199_f;
    F7 = 0.2_f;
    AR5 = 0;
    process_call(blend_into, 0x004752A0u, 1);
}
PORT(004752a0) { changes_to(); }
static void changes_with(void) {              /* AR5 is called every frame */
    if (step_now()) {
        is_first_picture();
        return;
    }
    F6 = 0.199_f;
    F7 = 0.2_f;
    R5 = 0;
    process_call(blend_on, 0x004753A0u, 1);
}
#define ON_GROUND 0x00475560u
PORT(00475560) { OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->ground; }
PORT(004753a0) { changes_with(); }
PORT(00475390) { AR5 = 0x00475560u; changes_with(); }
void changes_on_ground(void) { AR5 = ON_GROUND; changes_with(); }
void changes_on_ground_by(void) {
    if (step_now()) {
        is_first_picture();
        return;
    }
    AR5 = ON_GROUND;
    R7 = R6;
    R5 = 0;
    process_call(blend_on, 0x00475480u, 1);
}
PORT(00475480) { changes_on_ground_by(); }
void faces_him(void) {
    if (!step_now()) {
        AR6 = AR4;
        AR4 = REF(0x004FEFA8u);
        process_call(changes_to, 0x004751E0u, 1);
        return;
    }
    AR6 = AR4;
    turned_like(AR4, AR5);
    process_return();
}
PORT(004751e0) { faces_him(); }

/* The process of the first one lets him glide to where the other stands before him, as near as R6 says, in ten frames. */
void comes_near(void) {
    process_find_id(R0 = OBJECT(AR4)->kind);
    EDIT(struct process, AR0)->r6 = R6;
    process_restart_from(0x004EA890u /* 004755C0 */);
}
PORT(00475580) { comes_near(); }
PORT(004755c0) {
    uint32_t step = step_now();
    if (step && !(step == 1 && --R5)) {
        process_sleep(40, 0x004755C0u, 2);
        return;
    }
    if (!step) {
        AR0 = SELF->opponent;
        AR2 = AR0 + offsetof(struct object, position) / 4;
        R2 = AR6 + offsetof(struct object, position) / 4;
        distance_on_ground();
        F7 = F6 - F0;
        F6 = F0;
        F7 = F7 * 0.1_f;
        R5 = 10;
    }
    F6 = F7 + F6;
    F0 = F6;
    F1 = 0.0_f;
    before_opponent();
    if (LEAVE) return;
    process_sleep(1, 0x004755C0u, 1);
}

/* ---- things in the scene --------------------------------------------------------------------------------------- */

/* A pool on the ground at (R0, R1): of blood where the motion AR1 is, or another. AR0 is it. */
static void lies_flat(ref script) {
    ref ar6 = AR6;
    fixed x = F0, z = F1;
    if (object_from_script(script)) {
        ref ar1 = AR1;
        struct object *pool = OBJECT(AR6);
        pool->light = effect_light;
        pool->kind = 127;
        object_show_world(AR0);
        if (LEAVE) return;
        AR1 = pool->parts;
        PART(AR1)->flags = R0 = PART(AR1)->flags & ~(uint32_t)CLOSE;
        if (script == REF(0x004EA898u)) AR1 = ar1;
        pool->angles.x = 1.5708_f;
        pool->angles.y = random_float(full_turn);
        pool->position = vector{x, -0.02_f, z};
        F0 = x;
    } else {
        if (LEAVE) return;
        F1 = z;
        F0 = x;
    }
    AR6 = ar6;
}
void pool_at(void) { lies_flat(REF(0x004EA898u)); }
PORT(004757b0) { pool_at(); }
void flat_pool(void) { lies_flat(REF(0x004EADE8u)); }
PORT(00475980) { flat_pool(); }
void pool_under(void) {
    F0 = MOTION(AR1)->place.x;
    F1 = MOTION(AR1)->place.z;
    pool_at();
}
PORT(00475780) { pool_under(); }
void blood_picture(void) {
    ref ar0 = AR0;
    fixed x = F0, y = F1;
    if (object_from_script(REF(0x004EAE38u))) {
        struct object *it = OBJECT(AR0);
        OBJECT(AR6)->light = effect_light;
        it->kind = 167;
        object_show_world(AR0);
        if (LEAVE) return;
        it->flags = R0 = it->flags | 1024;
        it->position = vector{x, y, F2};
        it->angles.z = random_float(6.283186_f);
    } else {
        if (LEAVE) return;
        F1 = y;
        F0 = x;
    }
    AR0 = ar0;
}
PORT(00475b20) { blood_picture(); }

/* What the screen shows of a fight, bars and names, flies off its upper edge: whatever is of a kind on this list. */
#define FLIES_OFF REF(0x004EAD98u)
static void kind_on_list(void) {                   /* R0 on the list AR1, which ends with 0. Zero is set if so */
    for (;;) {
        ref ar2 = *VIEW(uint32_t, AR1++);
        set_flag(ZERO, ar2 == R0);
        if (ar2 == R0 || !*VIEW(uint32_t, AR1)) return;
    }
}
PORT(00476740) { kind_on_list(); }
static void fly_off(ref first) {
    F1 = -1.0_f;
    AR0 = first;
    for (;;) {
        set_flag(ZERO, !AR0);
        if (!AR0) return;
        R0 = OBJECT(AR0)->kind;
        AR1 = FLIES_OFF;
        kind_on_list();
        if (FLAGS & ZERO) {
            OBJECT(AR0)->velocity.y = F1;
        } else {
        }
        AR0 = after(AR0);
    }
}
static void bars_go(ref first) {
    if (!step_now()) {
        processes_stop(R0 = 603);
        fly_off(first);
        process_sleep(60, 0x00475CF0u, 1);
        return;
    }
    fly_off(first_in_7178);
    all_unseen(drawn_fe10);
    end_by_itself();
}
PORT(00475cf0) { bars_go(first_in_7178); }
PORT(00475ea0) { bars_go(first_in_717c); }
void bars_away(void) { process_start(0x00475CF0u, 146); process_start(0x00475EA0u, 146); }
PORT(00475cc0) { bars_away(); }

/* The next one of the kind R0 after AR0, or the first. Zero is set if there is none. */
static void next_of_kind(ref first) {
    AR0 = AR0 ? after(AR0) : first;
    while (AR0 && OBJECT(AR0)->kind != R0) {
        AR0 = after(AR0);
    }
    set_flag(ZERO, !AR0);
}
void next_in_7174(void) { next_of_kind(first_in_7174); }
PORT(00476050) { next_in_7174(); }
void next_in_world(void) { next_of_kind(first_in_world); }
PORT(004760e0) { next_in_world(); }
void kind_goes(void) {
    ref ar0 = AR0;
    uint32_t kind = R0;
    for (;;) {
        find_kind();
        if (LEAVE) return;
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        object_free(AR0);
        R0 = kind;
    }
    R0 = kind;
    AR0 = ar0;
}
PORT(00476660) { kind_goes(); }

/* The place AR2 as the camera sees it. What the game takes for the depth are the bits of that number read as a whole one:
 * it is good for comparing it with 0 only. */
void depth_of_place(void) {
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2;
    uint32_t r2 = R2, r3 = R3;
    AR0 = the_camera;
    const struct vector *eye = &OBJECT(AR0)->position, *at = VIEW(struct vector, AR2);
    GLOBAL(struct vector, 0x005383A0u) = vector{eye->x - at->x, eye->y - at->y, eye->z - at->z};
    AR2 = REF(0x005383A0u);
    AR1 = camera_turn;
    AR0 = REF(0x00536018u);
    rotate(AR0, AR1, AR2);
    F0 = GLOBAL(fixed, 0x00536020u);
    R3 = r3;
    R2 = r2;
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(004764c0) { depth_of_place(); }

/* ---- parts ------------------------------------------------------------------------------------------------------ */

/* These do something with part number R0 of AR6, or with the part AR0, and with all that hangs from it. */
static void parts_below(uint32_t routine, void (*visit)(void)) {
    R0 = (uint32_t)PART(AR0)->children.count;
    if (R0) list_visit(AR0, R0 = routine, visit);
    FLAGS &= ~(uint32_t)CARRY;
}
void part_hides(void) {
    PART(AR0)->flags = R0 = PART(AR0)->flags | UNSEEN;
    parts_below(0x00476DF0u, part_hides);
}
void part_hides_with(uint32_t number) { AR0 = part_with(AR6, R0 = number); part_hides(); }
PORT(00476dd0) { part_hides_with(R0); }
PORT(00476df0) { part_hides(); }
PORT(00476e10) { parts_below(0x00476DF0u, part_hides); }

static void part_hides_unless_numbered(void) {     /* but not one that has a number itself */
    R0 = PART(AR0)->number;
    if ((int32_t)R0 > 0) {
        FLAGS &= ~(uint32_t)CARRY;
        return;
    }
    PART(AR0)->flags = R0 = PART(AR0)->flags | UNSEEN;
    parts_below(0x00476E80u, part_hides_unless_numbered);
}
void part_alone_hides_with(uint32_t number) {
    AR0 = part_with(AR6, R0 = number);
    PART(AR0)->flags = R0 = PART(AR0)->flags | UNSEEN;
    parts_below(0x00476E80u, part_hides_unless_numbered);
}
PORT(00476e50) { part_alone_hides_with(R0); }
PORT(00476e80) { part_hides_unless_numbered(); }
PORT(00476ec0) { parts_below(0x00476E80u, part_hides_unless_numbered); }

static void part_withdraws(void) {                 /* hidden, and where the part it hangs from is */
    PART(AR0)->flags |= UNSEEN;
    PART(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
    F0 = 0.0_f;
    R0 = (uint32_t)PART(AR0)->children.count;
    if (R0) list_visit(AR0, R0 = 0x00476F20u, part_withdraws);
    FLAGS &= ~(uint32_t)CARRY;
}
void part_withdraws_with(uint32_t number) { AR0 = part_with(AR6, R0 = number); part_withdraws(); }
PORT(00476f00) { part_withdraws_with(R0); }
PORT(00476f20) { part_withdraws(); }

void part_shows(void) {
    PART(AR0)->flags = R0 = PART(AR0)->flags & ~(uint32_t)UNSEEN;
    parts_below(0x00476FD0u, part_shows);
}
void part_shows_with(uint32_t number) { AR0 = part_with(AR6, R0 = number); part_shows(); }
PORT(00476fb0) { part_shows_with(R0); }
PORT(00476fd0) { part_shows(); }
PORT(00476ff0) { parts_below(0x00476FD0u, part_shows); }

/* The object AR0 takes on how AR6 stands: every part that both have by number. */
void takes_pose(void) {
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    R1 = he->flags & MIRRORED;
    it->flags = (it->flags & ~(uint32_t)MIRRORED) | R1;
    ref his = he->numbered, its = it->numbered;
    his++;
    R4 = *VIEW(uint32_t, its++);
    for (;;) {
        R1 = *VIEW(ref, his++);
        R0 = *VIEW(ref, its++);
        if (R1 && R0) {
            ref from = R1, to = R0;
            PART(to)->angles = PART(from)->angles;
            F0 = PART(to)->angles.z;
        }
        if (!--R4) break;
    }
}
PORT(00476310) { takes_pose(); }
/* A model of its own of what part 4 of AR6 shows, in the same pose and at the same place: AR0, or zero is set. */
void double_of(void) {
    ref ar1 = AR1, ar2 = AR2, ar6 = AR6;
    AR1 = PART(*VIEW(ref, OBJECT(AR6)->numbered + 4))->mesh;
    object_from_model_numbered();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        height_from_part();
        OBJECT(AR6)->ground = F0 = OBJECT(AR6)->position.y;
        object_draw_solid();
        AR6 = ar6;
        takes_pose();
        struct object *it = OBJECT(AR0);
        it->angles = OBJECT(AR6)->angles;
        it->position.x = OBJECT(AR6)->position.x;
        it->position.z = OBJECT(AR6)->position.z;
        R0 = 1;
        FLAGS &= ~(uint32_t)ZERO;
    }
    AR2 = ar2;
    AR1 = ar1;
}
PORT(00476170) { double_of(); }

/* ---- what is thrown --------------------------------------------------------------------------------------------- */

/* The angles AR0 for something that looks along the direction AR1: how far up, and to which side. */
static void look_along(void) {
    const struct vector *way = VIEW(struct vector, AR1);
    fixed x = -way->x, z = way->z;
    F3 = x;
    F2 = z;
    VECTOR(AR0)->y = direction_of(F2, F3);
    F2 = z * z;
    F3 = x * x;
    F2 = F3 + F2;
    F3 = root_of(F2);
    F2 = -way->y;
    VECTOR(AR0)->x = direction_of(F2, F3);
}
PORT(00476a10) { look_along(); }
PORT(00476920) {                              /* AR6 looks along AR1 */
    ref ar0 = AR0;
    AR0 = AR6 + offsetof(struct object, angles) / 4;
    look_along();
    AR0 = ar0;
}
PORT(004769a0) {                              /* the object AR0 looks where it flies */
    ref ar1 = AR1;
    AR1 = AR0 + offsetof(struct object, velocity) / 4;
    AR0 = AR1 - 3;
    look_along();
    AR0 = AR0 - offsetof(struct object, angles) / 4;
    AR1 = ar1;
}

/* AR6 is thrown to the place AR1, R1 far every frame on the ground, and falls faster by R2: so high that it lands there. */
static void time_to_land(void) {
    fixed f3 = F3;
    fixed times = divide_of(F0, F1);
    F1 = times;
    F0 = F3;
    F3 = divide_of(F0, F1);
    F0 = F3 - halved(F2 * times);
    F1 = times;
    F3 = f3;
}
PORT(004772f0) { time_to_land(); }
void thrown_to(void) {
    ref ar0 = AR0;
    fixed f2 = F2, f3 = F3;
    struct object *it = OBJECT(AR6);
    const struct vector *goal = VIEW(struct vector, AR1);
    it->fall = F2;
    it->velocity.x = goal->x - it->position.x;
    F3 = it->velocity.x * it->velocity.x;
    it->velocity.z = goal->z - it->position.z;
    F3 = it->velocity.z * it->velocity.z + F3;
    it->velocity.y = 0.0_f;
    AR0 = AR6 + offsetof(struct object, velocity) / 4;
    fixed speed = F2 = F1;
    vector_long();
    it->position.x = F1 = it->position.x + it->velocity.x;
    it->position.z = it->position.z + it->velocity.z;
    F2 = F3;
    root_of(F2);
    F3 = goal->y - it->position.y;
    F1 = speed;
    F2 = it->fall;
    time_to_land();
    it->velocity.y = F0;
    F3 = f3;
    F2 = f2;
    AR0 = ar0;
}
PORT(00477030) { thrown_to(); }

void first_is_no_fighter(void) {
    ref he = SELF->local[FIRST];
    if (fighter_1 == he) fighter_1 = 0;
    else if (fighter_2 == he) fighter_2 = 0;
}
PORT(004773f0) { first_is_no_fighter(); }

/* Drops from one part to another: AR5 is where the part R3 is, and AR2 the direction there from the part R0. */
static void from_part_to_part(void) {
    motion_with(R0);
    AR2 = AR1;
    motion_with(R0 = R3);
    AR2 += offsetof(struct motion, place) / 4;
    AR1 += offsetof(struct motion, place) / 4;
    AR5 = AR1;
    AR0 = scratch_a;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    AR2 = AR0;
}
PORT(00473f80) { from_part_to_part(); }
enum { SMALL_DROP = 123, POOL_DROP = 124, LOUD_DROP = 125, SPARK = 150 };
/* One of a kind (AR0) from AR5 in the direction AR2. Zero is set if there was none left. */
static void drop_flies(void) {
    uint32_t kind = AR0;
    AR0 = AR2;
    F2 = 0.14_f;
    F2 = random_float(0.03_f) + F2;
    vector_long();
    if (kind == SPARK) {
        if (object_from_script(REF(0x004EAA50u))) OBJECT(AR0)->spin.z = random_around(0.38_f);
    } else {
        AR1 = REF(0x005091E8u);
        object_from_model();
    }
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        AR0 = kind;
        return;
    }
    struct object *drop = OBJECT(AR0);
    drop->kind = R0 = kind;
    drop->position = *VIEW(struct vector, AR5);
    drop->velocity = *VIEW(struct vector, AR2);
    AR0 += offsetof(struct object, velocity) / 4;
    F2 = 0.03_f;
    vector_about();
    AR0 -= offsetof(struct object, velocity) / 4;
    AR6 = AR0;
    AR1 = AR2;
    R0 = drop->kind;
    if (R0 != SPARK) {
        ref ar0 = AR0;
        AR0 = AR6 + offsetof(struct object, angles) / 4;
        look_along();
        AR0 = ar0;
    }
    object_show_world(AR0);
    if (!LEAVE) R0 = 1;
}
PORT(00474380) { drop_flies(); }
PORT(004740c0) {                                   /* half as fast, with AR0 and AR6 on the arcade's stack */
    drop_flies();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        struct vector *v = &OBJECT(AR6)->velocity;
        *v = vector{v->x * 0.5_f, v->y * 0.5_f, F0 = v->z * 0.5_f};
    }
    AR6 = stack_pop();
    AR0 = stack_pop();
}
static void drop_times(uint32_t kind, fixed times) {
    ref ar6 = AR6, ar0 = AR0;
    AR0 = kind;
    drop_flies();
    if (LEAVE) return;
    if (!(FLAGS & ZERO) && times != 1.0_f) {
        struct vector *v = &OBJECT(AR6)->velocity;
        F0 = v->x * times;
        *v = vector{F0, v->y * times, v->z * times};
        F0 = v->z;
    }
    AR0 = ar0;
    AR6 = ar6;
}
static void drop_slow(uint32_t kind) { drop_times(kind, 0.5_f); }
static void drop_plain(uint32_t kind) { drop_times(kind, 1.0_f); }
static void drop_fast(void) { drop_times(LOUD_DROP, 1.75_f); }
PORT(00474000) { drop_slow(POOL_DROP); }
void drop_flies_slowly(void) { drop_slow(LOUD_DROP); }
PORT(00474040) { drop_flies_slowly(); }
PORT(00474080) { drop_slow(SMALL_DROP); }
PORT(00474160) { drop_fast(); }
void loud_drop_flies(void) { drop_plain(LOUD_DROP); }
PORT(00474280) { loud_drop_flies(); }
void small_drop_flies(void) { drop_plain(SMALL_DROP); }
PORT(00474300) { small_drop_flies(); }
void small_drop_slowly_between(void) { from_part_to_part(); drop_slow(SMALL_DROP); }
PORT(00473ee0) { small_drop_slowly_between(); }
void drop_slowly_between(void) { from_part_to_part(); drop_slow(LOUD_DROP); }
PORT(00473f00) { drop_slowly_between(); }
void pool_drop_between(void) { from_part_to_part(); drop_slow(POOL_DROP); }
PORT(00473f20) { pool_drop_between(); }
void drop_between(void) { from_part_to_part(); drop_plain(LOUD_DROP); }
PORT(00473f40) { drop_between(); }
void drop_fast_between(void) { from_part_to_part(); drop_fast(); }
PORT(00473f60) { drop_fast_between(); }
void drop_falls(void) {
    AR1 = REF(0x0050FFCCu);
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    struct object *drop = OBJECT(AR0);
    PART(drop->parts)->flags |= CLOSE;
    drop->kind = 149;
    drop->position = *VIEW(struct vector, AR5);
    drop->velocity.y = random_float(0.01_f) + 0.04_f;
    F2 = 0.003_f;
    AR0 += offsetof(struct object, velocity) / 4;
    vector_about();
    AR0 -= offsetof(struct object, velocity) / 4;
    object_show_world(AR0);
    if (!LEAVE) R0 = 1;
}
PORT(00474990) { drop_falls(); }

/* They fall, and a splash is where they reach the ground. */
static ref lands(ref script) {          /* AR0 has landed; the next one */
    AR1 = after(AR0);
    fixed x = OBJECT(AR0)->position.x, z = OBJECT(AR0)->position.z;
    R0 = OBJECT(AR0)->kind;
    if (script == REF(0x004EAA98u) && R0 == POOL_DROP) {
        ref drop = AR0;
        uint32_t kind = R0;
        F0 = x;
        F1 = OBJECT(AR0)->position.z;
        pool_at();
        if (LEAVE) return 0;
        R0 = kind;
        AR0 = drop;
    }
    if (script == REF(0x004EAA98u) && R0 == LOUD_DROP) {
        lands_loudly();
        if (LEAVE) return 0;
    }
    object_free(AR0);
    if (object_from_script(script)) {
        struct object *splash = OBJECT(AR0);
        splash->kind = 119;
        object_show_world(AR0);
        if (LEAVE) return 0;
        splash->position = vector{x, -0.03_f, z};
        F0 = -0.03_f;
    } else {
        F0 = x;
    }
    return AR1;
}
static void drops_fall(void) {
    ref ar1 = AR1;
    for (AR0 = first_in_world; ; ) {
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        struct object *drop = OBJECT(AR0);
        uint32_t kind = R1 = drop->kind;
        if (kind != SMALL_DROP && kind != POOL_DROP && kind != LOUD_DROP && kind != SPARK) {
            AR0 = after(AR0);
            continue;
        }
        if (kind != SPARK) {
            ref here = AR0;
            R0 = drop->parts;
            if (R0) part_step_particles(AR0 = R0);
            AR0 = here;
        }
        drop->velocity.y = F1 = drop->velocity.y + 0.02_f;
        if (kind != SPARK) {
            AR1 = AR0 + offsetof(struct object, velocity) / 4;
            AR0 = AR1 - 3;
            look_along();
            AR0 = AR0 - offsetof(struct object, angles) / 4;
        }
        F1 = drop->position.y;
        if (0.0_f > F1) {
            AR0 = after(AR0);
            continue;
        }
        AR0 = lands(REF(0x004EAA98u));
        if (LEAVE) return;
    }
    AR1 = ar1;
}
PORT(00474620) { drops_fall(); }
PORT(004745d0) { drops_fall(); if (!LEAVE) process_sleep(1, 0x004745D0u, 1); }

static void rain_goes_on(void);
static void rain_falls(void) {
    for (AR0 = after(first_in_world); ; ) {        /* the first one is left out */
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        struct object *drop = OBJECT(AR0);
        R1 = drop->kind;
        if (R1 != 149) {
            AR0 = after(AR0);
            continue;
        }
        F0 = 0.005_f;
        drop->velocity.y = drop->velocity.y + 0.005_f;
        F1 = drop->position.y;
        if (0.0_f > F1) {
            AR0 = after(AR0);
            continue;
        }
        AR0 = lands(REF(0x004EAAC8u));
        if (LEAVE) return;
    }
    rain_goes_on();
}
static void rain_goes_on(void) {
    if (step_now()) rain_falls();
    else process_sleep(1, 0x00474B00u, 1);
}
PORT(00474b40) { rain_falls(); }
PORT(00474b00) { rain_goes_on(); }
