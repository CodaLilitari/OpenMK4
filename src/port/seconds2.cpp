/* The second fatalities of Scorpion and Sub-Zero. What they share with the others is in second_fatalities.cpp and
 * scenes.cpp, and seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3, RIGHT_HAND = 10 };

/* ---- Scorpion takes his face off and breathes fire ---------------------------------------------------------------------- */

PORT(00445030) {                            /* the camera */
    if (step_now()) {
        ends();
        return;
    }
    keep_two();
    arrow_between();
    if (LEAVE) return;
    arrow_goes(1.55_f, -1.25_f);
    AR4 = curve_from;
    F4 = 0.0_f;
    F7 = 0.02_f;
    AR5 = REF(0x004E3E48u);
    process_call(curve_looking, 0x00445030u, 1);
}
static void fire_begins(uint32_t routine, uint32_t then) {
    if (!step_now()) {
        process_start_as_this(0x00445030u);
        process_start_as_this(0x00443F20u);
        hangings_rise();
        if (LEAVE) return;
        AR6 = AR5;
        AR4 = REF(0x004FEFB4u);
        process_call(changes_to, routine, 1);
        return;
    }
    hangings_back();
    if (!LEAVE) do_script(then);
}
PORT(00443890) { fire_begins(0x00443890u, 0x004E3260u); }

/* His head: the words of the process that say what it was like, and the one he gets for it. */
enum { OLD_HEAD = 0, ITS_MOTION = 2, ITS_PLACE = 3, ITS_FLAGS = 6, NEW_HEAD = 11, HANGS_FROM = 18 };

static void head_noted(void) {
    AR0 = part_with(AR6, R0 = HEAD);
    const struct part *head = VIEW(struct part, AR0);
    struct process *self = SELF;
    self->local[OLD_HEAD] = AR0;
    self->local[HANGS_FROM] = head->siblings.list;
    self->local[ITS_MOTION] = head->motion;
    self->number[ITS_PLACE] = head->position.x;
    self->number[ITS_PLACE + 1] = head->position.y;
    self->number[ITS_PLACE + 2] = head->position.z;
    self->local[ITS_FLAGS] = R0 = head->flags;
}
PORT(00446180) { head_noted(); }
static void own_head_noted(void) {
    AR6 = AR5;
    head_noted();
}
PORT(00445eb0) { own_head_noted(); }
static void head_goes(void) {
    AR6 = AR5;
    AR0 = SELF->local[OLD_HEAD];
    part_free(AR0, AR6);
}
PORT(00445ec0) { head_goes(); }
static void mask_made(void) {
    AR1 = REF(0x0050F3C4u);
#ifdef OMK4_APART
    if (who_is(AR5) == SMOKE) AR1 = ours_helmet(AR5 != fighter_1);
#endif
    parts_from_model();
    if (!(FLAGS & ZERO)) SELF->local[NEW_HEAD] = AR0;
}
PORT(00445ef0) { mask_made(); }
static void mask_plain(void) {
    AR0 = SELF->local[NEW_HEAD];
    struct part *mask = PART(AR0);
    mask->number = 0;
    mask->position = mask->angles = vector{0, 0, 0};
    F0 = 0.0_f;
}
PORT(00445f30) { mask_plain(); }
static void mask_in_hand(void) {
    AR6 = AR5;
    AR1 = part_with(AR6, R0 = RIGHT_HAND);
    AR0 = SELF->local[NEW_HEAD];
    part_attach();
}
PORT(00445fa0) { mask_in_hand(); }
static void skull_made(void) {
    AR1 = REF(0x0050F38Cu);
    parts_from_model();
    if (FLAGS & ZERO) return;
    SELF->local[NEW_HEAD] = AR0;
    part_add_motion(AR0);
}
PORT(00445ff0) { skull_made(); }
static void no_numbers(void) {                /* for the part AR0 and all that hangs from it */
    PART(AR0)->number = 0;
    if ((R0 = (uint32_t)PART(AR0)->children.count)) {
        R0 = 0x004460B0u;
        list_each(AR0, R0);
        if (LEAVE) return;
    }
    set_flag(CARRY, 0);
}
PORT(004460b0) { no_numbers(); }
static void skull_like_head(void) {
    const struct process *self = SELF;
    AR0 = self->local[NEW_HEAD];
    struct part *skull = PART(AR0);
    skull->position = vector{self->number[ITS_PLACE], self->number[ITS_PLACE + 1], self->number[ITS_PLACE + 2]};
    skull->flags = R0 = self->local[ITS_FLAGS];
    no_numbers();
    if (LEAVE) return;
    AR0 = SELF->local[NEW_HEAD];
    PART(AR0)->number = R0 = HEAD;
}
PORT(00446030) { skull_like_head(); }
static void skull_on(void) {
    AR6 = AR5;
    AR1 = SELF->local[HANGS_FROM];
    AR0 = SELF->local[NEW_HEAD];
    part_attach();
}
PORT(00446110) { skull_on(); }
static void numbered_again(void) {
    AR6 = AR5;
    AR0 = AR6;
    if (object_number_parts(AR0)) object_draw_solid();
}
PORT(00446140) { numbered_again(); }

PORT(00443d10) { ends(); }
PORT(00443980) {
    R0 = 14;
    scene_sound();
    if (LEAVE) return;
    R0 = 46;
    scene_sound();
    if (LEAVE) return;
    own_head_noted();
    head_goes();
#ifdef OMK4_APART
    if (who_is(AR5) == HUMAN_SMOKE) skull_made();         /* what is on his face can't come off alone */
    else
#endif
    {
        mask_made();
        if (!(FLAGS & ZERO)) {
            mask_plain();
            mask_in_hand();
            skull_made();
        }
    }
    if (FLAGS & ZERO) {
        ends();
        return;
    }
    skull_like_head();
    if (LEAVE) return;
    skull_on();
    numbered_again();
    process_start_as_this(0x00443D20u);
    do_script(0x004E3270u);
}

PORT(00443a80) {
    R0 = 15;
    scene_sound();
    if (LEAVE) return;
    process_start_as_this(0x00444570u);
    do_script(0x004E3280u);
}
static void leans(uint32_t routine, fixed by, fixed faster, uint32_t then) {
    if (step_now()) {
        do_script(then);
        return;
    }
    AR4 = REF(0x004FEFB4u);
    R5 = 105;
    F6 = by;
    F7 = faster;
    AR5 = 0;
    process_call(blend_into, routine, 1);
}
PORT(00443ac0) { leans(0x00443AC0u, 0.099_f, 0.1_f, 0x004E3290u); }
PORT(00443b90) { leans(0x00443B90u, 0.07499_f, 0.075_f, 0x004E32A0u); }
PORT(00443c60) {
    if (step_now()) {
        do_script(0x004E32B8u);
        return;
    }
    AR4 = REF(0x004FE2D0u);
    process_call(changes_to, 0x00443C60u, 1);
}
PORT(00443d00) { ends(); }

#define JAW 0x00443D20u
PORT(00443d20) {                            /* it opens before the fire, and closes again: R6 is the angle */
    uint32_t step = step_now();
    switch (step) {
    case 0: process_sleep(80, JAW, 1); return;
    case 1:
        AR6 = AR5;
        AR0 = part_with(AR6, R0 = HEAD);
        AR4 = VIEW(struct part, AR0)->children.last;
        F6 = 6.27_f;
        AR5 = 20;
        break;
    case 2:
        F6 = F6 + -0.026_f;
        if ((int32_t)--AR5 >= 0) {
            break;
        }
        process_sleep(65, JAW, 3);
        return;
    case 3:
        AR5 = 20;
        break;
    case 4:
        F6 = F6 + 0.026_f;
        if ((int32_t)--AR5 >= 0) {
            break;
        }
        PART(AR4)->angles.x = F0 = 0.0_f;
        ends();
        return;
    default:
        F0 = PART(AR4)->angles.x + 0.01_f;
        if (!(FULL_TURN > F0)) F0 = 0.0_f;
        PART(AR4)->angles.x = F0;
        process_sleep(1, JAW, 5);
        return;
    }
    PART(AR4)->angles.x = F6;
    process_sleep(1, JAW, step < 3 ? 2 : 4);
}

/* The one who burns. */
static void flames_on_him(void);
PORT(00443f20) {
    switch (step_now()) {
    case 0:
        keep_two();
        AR6 = SELF->local[FIRST];
        process_sleep(125, 0x00443F20u, 1);
        return;
    case 1:
        process_start_as_this(0x004444E0u);
        process_start_as_this(0x00444220u);
        if (LEAVE) return;
        flames_on_him();
        if (LEAVE) return;
        AR4 = REF(0x004FEFC0u);
        process_call(changes_to, 0x00443F20u, 2);
        return;
    default: do_script(0x004E32E8u);
    }
}
PORT(00444050) {
    R0 = 16;
    scene_sound();
    if (!LEAVE) do_script(0x004E32F8u);
}
PORT(00444080) {
    R0 = 12;
    first_speaks();
    if (!LEAVE) do_script(0x004E3308u);
}
PORT(004440b0) {
    if (step_now()) {
        do_script(0x004E3320u);
        return;
    }
    AR4 = REF(0x004FE714u);
    process_call(changes_on_ground, 0x004440B0u, 1);
}
PORT(00444150) {
    R0 = 18;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 5);
    first_is_no_fighter();
    do_script(0x004E3330u);
}
PORT(004441a0) {
    sound_1_or_2();
    if (LEAVE) return;
    shake(R4 = 5);
    do_script(0x004E3340u);
}
PORT(004441e0) {
    if (random_chance(R0 = 400)) {
        play_from_list(SOUNDS_4, R0 = 64);
        if (LEAVE) return;
    }
    ends();
}
PORT(004444e0) {                            /* the fire roars */
    if (!step_now()) {
        process_sleep(67, 0x004444E0u, 1);
        return;
    }
    R0 = 17;
    scene_sound();
    if (!LEAVE) process_sleep(326, 0x004444E0u, 2);
}

/* Smoke and sparks rise from him. */
static void rises_from_him(void) {
    random_chance(R0 = 512);
    if (!(FLAGS & CARRY)) OBJECT(AR0)->flags = R0 = OBJECT(AR0)->flags | MIRRORED;
    const struct vector *his = &OBJECT(AR4)->position;
    OBJECT(AR0)->position = vector{his->x, F0 = -0.4_f, his->z};
    AR0 += 21;                                     /* the place */
    F2 = 0.2_f;
    vector_about();
    AR0 -= 21;
    OBJECT(AR0)->velocity = vector{0.0_f, F0 = -0.06_f, 0.0_f};
    AR0 += 27;                                     /* the velocity */
    F2 = 0.008_f;
    vector_about();
    AR0 -= 27;
}
PORT(00444380) { rises_from_him(); }
PORT(00444220) {
    if (!step_now()) {
        keep_two();
        AR5 = 12;
    } else {
        glow(0x200800);
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    for (int i = 0; i < 2; i++) {
        if (!object_from_script(i ? REF(0x004E3C08u) : REF(0x004E4190u))) {
            if (!LEAVE) ends();
            return;
        }
        object_show(drawn_fe0c, AR0);
        rises_from_him();
    }
    OBJECT(AR0)->position.y = OBJECT(AR0)->velocity.y = F0 = 0.0_f;
    process_sleep(4, 0x00444220u, 1);
}
/* The fire: 45 or 51 frames of flames. A glow is where they hit. Scorpion's sweep up and down. */
#define sweep    GLOBAL(fixed, 0x005381CCu)
#define hit_glow GLOBAL(ref, 0x005382DCu)
static void flame_from(uint32_t part, fixed height);
static void flame_from_mouth(void) {
    flame_from(HEAD, -0.04_f);
}
PORT(00444850) { flame_from_mouth(); }
static void flame_from_chest(void) {
    R0 = 15;
    scene_sound();
    if (!LEAVE) flame_from(NECK, -0.4_f);
}
#ifdef OMK4_APART
enum : uint32_t { FROM_CHEST = 0x000C3520 };                  /* Sektor's (roster.h) */
#else
enum : uint32_t { FROM_CHEST = 0x004444E0 };                  /* nobody's */
#endif
static void fire(int mouth) {
    if (!step_now()) {
        keep_two();
        sweep = F0 = mouth ? 0.27_f : -0.4_f;
        if (mouth) process_start_as_this(0x00444760u);
        hit_glow = R0 = 0;
        if (object_from_script(REF(0x004E3CC0u))) {
            hit_glow = AR0;
            R0 = OBJECT(AR5)->flags & MIRRORED;
            OBJECT(AR0)->flags = R0 = OBJECT(AR0)->flags | R0;
            ref light = AR0;
            AR0 = OBJECT(AR0)->parts;
            many(2);
            AR0 = light;
            object_show(drawn_fe0c, AR0);
        } else if (LEAVE) {
            return;
        }
        AR6 = AR5;
        AR4 = mouth ? 44 : 50;
    } else {
        AR6 = SELF->local[SECOND];
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    stack_push(AR4);
    if (mouth) flame_from_mouth();
    else flame_from_chest();
    if (LEAVE) return;
    AR4 = stack_pop();
    process_sleep(1, mouth ? 0x00444570u : FROM_CHEST, 1);
}
PORT(00444570) { fire(1); }
#define SWEEPS 0x00444760u
PORT(00444760) {
    uint32_t step = step_now();
    int up = 0;
    switch (step) {
    case 0:
        F7 = 0.04_f;
        AR5 = 8;
        AR4 = 10;
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            break;
        }
        AR4 = 10;
        up = 1;
        break;
    default:
        if ((int32_t)--AR4 >= 0) {
            up = 1;
            break;
        }
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
        AR4 = 10;
    }
    F0 = up ? F7 + sweep : sweep - F7;
    sweep = F0;
    process_sleep(1, SWEEPS, up ? 2 : 1);
}
static void part_place(ref scratch) {              /* where the motion AR1 is, to the vector there */
    *VECTOR(scratch) = MOTION(AR1)->place;
    F0 = VECTOR(scratch)->z;
}
static void flame_from(uint32_t part, fixed height) {
    motion_with(R0 = 5);                           /* the velocities of two parts serve as vectors to work with */
    AR1 += 12;
    AR3 = AR1;
    motion_with(R0 = 6);
    AR1 += 12;
    AR4 = AR1;
    motion_with(R0 = part);
    ref from = AR1;
    stack_push(AR1);
    struct motion *m = MOTION(AR1);
    m->flags = R0 = m->flags | PLACED;
    m->point = vector{0.0_f, height, -0.1_f};
    F0 = -0.1_f;
    parts_find_places();
    if (LEAVE) return;
    AR1 = from;
    part_place(AR3);
    MOTION(AR1)->point = vector{-0.2_f, sweep, -1.0_f};
    parts_find_places();
    if (LEAVE) return;
    AR1 = stack_pop();
    part_place(AR4);

    AR0 = scratch_a;
    AR1 = AR4;
    AR2 = AR3;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    AR5 = AR3;
    AR2 = AR0;
    AR0 = hit_glow;
    const struct vector *way = VECTOR(AR2);
    if (AR0) {
        OBJECT(AR0)->position = *VECTOR(AR5);
        F0 = way->z * way->z;
        F2 = way->x * way->x + F0;
        F2 = root_of(F2);
        F3 = -way->y;
        OBJECT(AR0)->angles.z = direction_of(F2, F3);
    }
    ref ar6 = AR6;
    if (!object_from_script(REF(0x004E40E0u))) {
        if (!LEAVE) AR6 = ar6;
        return;
    }
    AR6 = ar6;
    object_show(drawn_fe0c, AR0);
    ref flame = AR0;
    AR0 = OBJECT(AR0)->parts;
    AR1 = PART(AR0)->motion;
    MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | SIZED;
    MOTION(AR1)->size = F0 = random_around(0.05_f) + 1.0_f;
    many(1);
    AR0 = flame;
    struct object *it = OBJECT(AR0);
    it->velocity = *way;
    AR0 += 27;                                     /* the velocity */
    F2 = 0.06_f;
    vector_long();
    AR0 -= 27;
    const struct vector *mouth = VECTOR(AR5);      /* it starts three frames ahead */
    it->position.x = it->velocity.x + (it->velocity.x + (it->velocity.x + mouth->x));
    it->position.y = it->velocity.y + (it->velocity.y + (it->velocity.y + mouth->y));
    it->position.z = F0 = it->velocity.z + (it->velocity.z + (it->velocity.z + mouth->z));
}
PORT(00444d80) {
    hit_glow = R0 = 0;
    ref part = AR0;
    object_free(part_object(part));
    AR0 = part;
}

/* Smoke or a spark from the flame AR6, with a third of its velocity, a bit to all sides. */
static void comes_off_flame(ref which) {      /* AR0 and R2 are on the stack */
    ref ar6 = AR6;
    R0 = which;
    if (object_from_script(R0)) {
        AR6 = ar6;
        object_show(drawn_fe0c, AR0);
        const struct object *flame = OBJECT(AR6);
        struct object *it = OBJECT(AR0);
        it->position = flame->position;
        it->velocity = vector{flame->velocity.x * 0.3_f, F0 = -0.04_f, flame->velocity.z * 0.3_f};
        F2 = 0.01_f;
        AR0 += 27;                                 /* the velocity */
        vector_about();
    } else if (LEAVE) {
        return;
    }
    AR6 = ar6;
    R2 = stack_pop();
    AR0 = stack_pop();
}
PORT(00444ee0) { comes_off_flame(R0); }
static void one_comes_off(void) {
    stack_push(AR0);
    stack_push(R2);
    comes_off_flame(REF(0x004E3E28u));
}
PORT(00444da0) { one_comes_off(); }
static void some_come_off(void) {
    stack_push(AR0);
    stack_push(R2);
    ref which = REF(0x004E3DF8u);
    if (random_chance(R0 = 100))
        which = random_chance(R0 = 350) ? REF(0x004E3D58u) : random_chance(R0 = 512) ? REF(0x004E3D90u) : REF(0x004E3DC8u);
    comes_off_flame(which);
}
PORT(00444df0) { some_come_off(); }

/* The routines the flames are drawn with. When they have flown for a while they get faster or slower, no two of them
 * alike, and stay above the ground. */
static void faster_or_slower(fixed times) {        /* F1 */
    F1 = F1 * times;
    F0 = random_around(0.06_f) + 1.0_f;
    F1 = F0 * F1;
}
PORT(00446970) { faster_or_slower(1.2_f); }
PORT(00446be0) { faster_or_slower(0.4_f); }
static void flame_flies(fixed times, void (*comes_off)(void)) {
    ref ar6 = AR6;
    AR6 = part_object(AR0);
    if (random_chance(R0 = 300)) {
        comes_off();
        if (LEAVE) return;
    }
    struct object *flame = OBJECT(AR6);
    F1 = flame->velocity.x;
    faster_or_slower(times);
    flame->velocity.x = F1;
    F1 = flame->velocity.y;
    faster_or_slower(times);
    flame->velocity.y = F1;
    F1 = flame->velocity.z;
    faster_or_slower(times);
    flame->velocity.z = F1;
    F0 = flame->position.y;
    if (!(-0.15_f > F0)) {
        flame->position.y = -0.15_f;
        flame->velocity.y = F0 = 0.0_f;
    }
    AR6 = ar6;
}
static void drawn_as(ref what) {
    MOTION(AR1)->draw = 0;
    MOTION(AR1)->shade = R0 = what;
}
PORT(004444b0) {
    drawn_as(REF(0x004E4070u));
}
PORT(004469d0) {
    flame_flies(1.2_f, some_come_off);
    if (!LEAVE) drawn_as(REF(0x004E4070u));
}
static void flame_slows(void) { flame_flies(0.4_f, one_comes_off); }
PORT(00446c40) { flame_slows(); }
static void next_flame(void) {
    flame_slows();
    if (!LEAVE) MOTION(AR1)->draw = 0;
}
PORT(00446b00) { next_flame(); }
static void next_flame_as(ref what) {
    next_flame();
    if (!LEAVE) MOTION(AR1)->shade = R0 = what;
}
PORT(00446b20) { next_flame_as(REF(0x004E4080u)); }
PORT(00446b40) { next_flame_as(REF(0x004E4090u)); }
PORT(00446b60) { next_flame_as(REF(0x004E40A0u)); }
PORT(00446b80) { next_flame_as(REF(0x004E40B0u)); }
PORT(00446ba0) { next_flame_as(REF(0x004E40C0u)); }
PORT(00446bc0) { next_flame_as(REF(0x004E40D0u)); }

/* Flames on him: one hangs from each part that a list names, and grows and shrinks. */
enum { FLAME_FLAGS = 0x0A001000, NO_FLAGS = 0x0F000000 };
static void flame_begins(void) {              /* the part AR0, if its number is one of theirs, and all below it */
    struct part *flame = PART(AR0);
    R0 = flame->number;
    if ((int32_t)R0 >= (int32_t)R3) {
        AR1 = flame->motion;
        struct motion *m = MOTION(AR1);
        m->velocity.z = number_in(R0 = (uint32_t)flame->angles.x.bits);        /* the part it burns on */
        F0 = flame->angles.y;
        if (F0 != 0.0_f) {
            m->size = F0 = 0.1_f * F0;
            m->flags = R0 = m->flags | SIZED;
        }
        m->velocity.x = F0 = random_around(1.0_f);
        m->velocity.y = F0 = random_float(0.05_f) + 0.05_f;
        flame->angles = vector{0, 0, 0};
        F0 = 0.0_f;
        motion_set_script(AR1, R0 = REF(0x004EAC38u));
        m->draw = 0;
        m->shade = R0 = REF(0x004EA950u);
    }
    if ((R0 = (uint32_t)flame->children.count)) {
        R0 = 0x00473470u;
        list_each(AR0, R0);
        if (LEAVE) return;
    }
    set_flag(CARRY, 0);
}
PORT(00473470) { flame_begins(); }
static void flames_begin(void) {
    R0 = OBJECT(AR6)->parts;
    if (!R0) {
        set_flag(CARRY, 0);
        return;
    }
    AR0 = R0;
    flame_begins();
}
PORT(00473440) { flames_begin(); }
static void flames_on_him(void) {
    process_start_as_this(0x00473890u);
    process_start_as_this(0x00473A70u);
    AR2 = OBJECT(AR6)->numbered;
    R2 = *VIEW(uint32_t, AR2) + 1;                 /* they get the numbers after his own */
    AR2 = REF(0x004EAB58u);                              /* on which part, and how big */
    R3 = R2;
    while ((R0 = *VIEW(uint32_t, AR2))) {
        AR0 = part_with(AR6, R0);
        AR3 = AR0;
        AR1 = REF(0x005128D0u);
        parts_from_model();
        if (FLAGS & ZERO) return;
        struct part *flame = PART(AR0);
        const struct part *his = VIEW(struct part, AR3);
        flame->angles.x = number_in(*VIEW(uint32_t, AR2++));
        flame->angles.y = *VIEW(fixed, AR2++);
        flame->position = vector{his->position.x * 0.5_f, his->position.y * 0.5_f, his->position.z * 0.5_f};
        flame->flags = R0 = (flame->flags & ~(uint32_t)NO_FLAGS) | FLAME_FLAGS;
        AR1 = his->siblings.list;
        part_attach();
        PART(AR0)->number = R2;
        R2++;
    }
    AR0 = AR6;
    if (!object_number_parts(AR0)) return;
    if (!object_add_motions(AR0)) return;
    flames_begin();
}
PORT(00473210) { flames_on_him(); }

/* The routine a flame is drawn with: it goes from nothing to its whole size and back, each time at another speed. */
static void flame_flickers(void) {
    uint32_t r1 = R1, ar3 = AR3, ar6 = AR6;
    struct motion *m = MOTION(AR1);
    F0 = m->velocity.x;
    int turns = 0.0_f > F0;
    if (turns) {
        F1 = F0 + m->velocity.y;
        turns = !(0.0_f > F1);
    } else {
        F1 = m->velocity.y + F0;
        turns = F1 > 1.0_f;
    }
    if (turns) {
        F1 = -F0;
        m->velocity.y = F0 = random_float(0.05_f) + 0.05_f;
    }
    m->velocity.x = F1;
    AR6 = part_object(AR0);
    R0 = (uint32_t)m->velocity.z.bits;
    AR3 = part_with(AR6, R0);
    if (0.0_f > F1) F1 = -F1;
    const struct vector *his = &VIEW(struct part, AR3)->position;
    PART(AR0)->position = vector{F1 * his->x, F1 * his->y, F1 * his->z};
    F0 = F1 * his->z;
    AR6 = ar6;
    AR3 = ar3;
    R1 = r1;
}
PORT(00473630) { flame_flickers(); }
PORT(004735f0) {
    MOTION(AR1)->size = F0 = MOTION(AR1)->size * 1.246906_f;
    flame_flickers();
}
PORT(00473860) {
    MOTION(AR1)->script = REF(0x004EAD18u);
    MOTION(AR1)->next = R0 = 0;
}

/* Sparks come off his parts, and smoke. */
static void he_again(void) {
    AR6 = SELF->local[SECOND];
}
PORT(00473ec0) { he_again(); }
static void comes_off(ref which) {      /* the part number AR4 */
    R0 = which;
    if (object_from_script(R0)) {
        object_show(drawn_fe0c, AR0);
        R0 = AR4;
        AR6 = SELF->local[SECOND];
        motion_with(R0);
        struct object *it = OBJECT(AR0);
        it->position = MOTION(AR1)->place;
        it->velocity.y = F0 = -0.045_f;
        it->velocity.x = F0 = random_around(0.021_f);
        it->velocity.z = F0 = random_around(0.021_f);
    } else if (LEAVE) {
        return;
    }
    he_again();
}
PORT(00473d90) { comes_off(R0); }
static void smokes(void) {
    not_busy();
    if (!(FLAGS & ZERO)) {
        he_again();
        return;
    }
    if (places()) comes_off(REF(0x004EA9E8u));
}
PORT(00473d40) { smokes(); }
#define SMOKES 0x00473890u
PORT(00473890) {
    static const uint8_t parts[] = {3, 5, 6, 7, 8, 2};
    uint32_t step = step_now();
    if (!step) SELF->local[SECOND] = AR6;
    if (step > 5) step = 0;
    AR4 = parts[step];
    smokes();
    if (!LEAVE) process_sleep(3, SMOKES, step + 1);
}
static void sparks(void) {
    not_busy();
    random_chance(R0 = FLAGS & ZERO ? 350 : 10);
    if (!(FLAGS & CARRY)) return;
    ref which = REF(0x004EA960u);
    if (!random_chance(R0 = 100)) which = random_chance(R0 = 512) ? REF(0x004EA9C0u) : REF(0x004EA990u);
    comes_off(which);
}
PORT(00473c80) { sparks(); }
PORT(00473a70) {
    static const uint8_t parts[] = {8, 14, 11, 16, 7, 3, 6, 9, 2, 10, 12, 15, 5, 13};
    if (!step_now()) {
        SELF->local[SECOND] = AR6;
    } else {
        glow_add_times(0x100000, R0);
        glow_from(AR6);
    }
    if (!places()) return;
    for (unsigned i = 0; i < sizeof parts; i++) {
        AR4 = parts[i];
        sparks();
        if (LEAVE) return;
    }
    process_sleep(1, 0x00473A70u, 1);
}

/* ---- Sub-Zero: he tears the head off with the spine on it ------------------------------------------------------------ */

static void sees_him(uint32_t routine) {        /* the camera comes close */
    keep_two();
    arrow_between();
    if (LEAVE) return;
    arrow_goes(0.9_f, -1.25_f);
    AR4 = curve_from;
    F4 = 0.0_f;
    F7 = 0.05_f;
    AR5 = REF(0x004E3EE8u);
    process_call(curve_looking, routine, 1);
}
PORT(00445970) {
    switch (step_now()) {
    case 0: sees_him(0x00445970u); return;
    case 1: process_sleep(50, 0x00445970u, 2); return;
    case 2:
        two_again();
        process_start_as_this(0x00445B40u);
        AR4 = curve_from;
        F4 = 0.0_f;
        F7 = 0.017_f;
        AR5 = REF(0x004E3F40u);
        process_call(curve_looking, 0x00445970u, 3);
        return;
    default: ends();
    }
}
PORT(00445b40) {                            /* what the camera looks at goes to his neck */
    if (step_now()) {
        ends();
        return;
    }
    keep_two();
    AR6 = SELF->local[SECOND];
    if (!places()) return;
    motion_with(R0 = NECK);
    const struct vector *neck = &MOTION(AR1)->place;
    F4 = neck->x;
    F1 = neck->y - 0.25_f;
    F2 = neck->z;
    R3 = 80;
    AR6 = curve_from;
    process_call(gets_there, 0x00445B40u, 1);
}

PORT(00445150) {
    process_start_as_this(0x00445970u);
    hangings_rise();
    if (LEAVE) return;
    F6 = 1.45_f;
    comes_near();
    AR6 = AR5;
    do_script(0x004E3350u);
}
PORT(004451a0) {
    if (!step_now()) {
        AR4 = REF(0x004FEF78u);
        process_call(changes_to, 0x004451A0u, 1);
        return;
    }
    hangings_back();
    if (LEAVE) return;
    R0 = 48;
    scene_sound();
    if (!LEAVE) do_script(0x004E3360u);
}
PORT(00445270) {
    process_start_as_this(0x004453D0u);
    do_script(0x004E3370u);
}
PORT(00445290) {
    R0 = 27;
    scene_sound();
    if (LEAVE) return;
    R0 = 41;
    scene_sound();
    if (!LEAVE) do_script(0x004E3380u);
}
PORT(004452d0) { sound_then(0, 43, 0x004E3390u); }
PORT(00445300) { sound_then(0, 42, 0x004E33A0u); }
PORT(00445330) {
    R0 = 27;
    scene_sound();
    if (LEAVE) return;
    if (!LEAVE) do_script(0x004E33B0u);
}
PORT(00445360) {
    process_start_as_this(0x00445790u);
    R0 = 28;
    scene_sound();
    if (LEAVE) return;
    R0 = 0;
    scene_sound();
    if (LEAVE) return;
    R0 = 1;
    first_speaks();
    if (!LEAVE) do_script(0x004E33C0u);
}

/* The one it is done to. */
PORT(004453d0) {
    switch (step_now()) {
    case 0:
        keep_two();
        AR6 = SELF->local[FIRST];
        process_call(faces_him, 0x004453D0u, 1);
        return;
    case 1:
        AR4 = REF(0x004FEF90u);
        process_call(changes_on_ground, 0x004453D0u, 2);
        return;
    default:
        first_body();
        if (R0 != 1) OBJECT(AR4)->position.y = F1 = OBJECT(AR4)->position.y - 0.1_f;
        stands_like(AR4, AR5);
        do_script(0x004E33D8u);
    }
}
PORT(00445560) {                            /* three pictures, one into the next */
    switch (step_now()) {
    case 0:
        AR5 = 0;
        AR4 = REF(0x004FEF90u);
        R5 = 46;
        F6 = F7 = 0.025_f;
        process_call(blend_into, 0x00445560u, 1);
        return;
    case 1:
        OBJECT(AR6)->frame = (int32_t)(R0 = 46);
        R5 = 49;
        F6 = F7 = 0.0166_f;
        process_call(blend_into, 0x00445560u, 2);
        return;
    case 2:
        OBJECT(AR6)->frame = (int32_t)(R0 = 49);
        R5 = 50;
        F6 = 0.0166_f;
        F7 = 0.0333_f;
        process_call(blend_into, 0x00445560u, 3);
        return;
    default:
        OBJECT(AR6)->frame = (int32_t)(R0 = 50);
        do_script(0x004E3408u);
    }
}
PORT(00445710) {
    R0 = 24;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 5);
    do_script(0x004E3418u);
}
PORT(00445750) {
    if (!places()) return;
    motion_with(R0 = HEAD);
    pool_under();
    if (!LEAVE) ends();
}

/* The head and what hangs from it become an object of their own. His head stays where it is, without a number, and a
 * part without a mesh takes its place on him; another one is what the new object begins with. */
enum { TROPHY = 7, ITS_FIRST = 12, NO_MESH = REF(0x004EA8F8u) };

static void first_head_noted(void) {
    AR6 = AR4;
    head_noted();
}
PORT(00446170) { first_head_noted(); }
static void head_comes_off(void) {
    AR6 = AR4;
    AR0 = SELF->local[OLD_HEAD];
    part_detach(AR0, AR6);
}
PORT(00446200) { head_comes_off(); }
static void empty_part(unsigned word) {            /* zero is set if there is none left */
    AR1 = NO_MESH;
    part_from_mesh(AR1);
    if (!(FLAGS & ZERO)) SELF->local[word] = AR0;
}
PORT(00446230) { empty_part(NEW_HEAD); }
PORT(00446570) { empty_part(ITS_FIRST); }
static struct part *new_head(void) {
    AR0 = SELF->local[NEW_HEAD];
    return PART(AR0);
}
static void new_head_there(void) {
    struct part *head = new_head();
    const fixed *place = &SELF->number[ITS_PLACE];
    head->position = vector{place[0], place[1], place[2]};
    F0 = place[2];
}
PORT(00446270) { new_head_there(); }
static void new_head_moves(void) { new_head()->motion = R0 = SELF->local[ITS_MOTION]; }
PORT(004462b0) { new_head_moves(); }
static void new_head_animated(void) {
    struct part *head = new_head();
    head->flags = R0 = head->flags | ANIMATED;
}
PORT(004462e0) { new_head_animated(); }
static void new_head_numbered(void) { new_head()->number = R0 = HEAD; }
PORT(00446310) { new_head_numbered(); }
static void new_head_on(void) {
    AR0 = SELF->local[NEW_HEAD];
    AR1 = SELF->local[HANGS_FROM];
    AR6 = AR4;
    part_attach();
}
PORT(00446340) { new_head_on(); }
static void trophy_made(void) {
    object_create();
    if (!(FLAGS & ZERO)) SELF->local[TROPHY] = AR0;
}
PORT(00446370) { trophy_made(); }
static struct object *trophy(void) {
    AR0 = SELF->local[TROPHY];
    return OBJECT(AR0);
}
static void trophy_lit(void) { trophy()->light = R0 = OBJECT(AR5)->light; }
PORT(004463a0) { trophy_lit(); }
static void trophy_there(void) {
    struct object *it = trophy();
    const struct object *his = OBJECT(AR5);
    it->position = vector{his->position.x, his->position.y - 0.05_f, his->position.z};
    F0 = his->position.z;
}
PORT(004463f0) { trophy_there(); }
static void trophy_turned(void) {
    struct object *it = trophy();
    it->angles = OBJECT(AR5)->angles;
    R0 = OBJECT(AR4)->flags & MIRRORED;
    it->flags = R1 = (it->flags & ~(uint32_t)MIRRORED) | R0;
}
PORT(00446460) { trophy_turned(); }
static struct part *old_head(void) {
    AR0 = SELF->local[OLD_HEAD];
    return PART(AR0);
}
static void old_head_still(void) { old_head()->motion = R0 = 0; }
PORT(004464e0) { old_head_still(); }
static void old_head_there(void) {
    struct part *head = old_head();
    head->position = vector{0.0_f, 0.169_f, 0.0_f};
    head->angles = vector{0.12_f, 0.0_f, 0.0_f};
    F0 = 0.169_f;
}
PORT(00446510) { old_head_there(); }
static void first_part_made(void) {
    AR0 = SELF->local[ITS_FIRST];
    struct part *first = PART(AR0);
    first->number = 1;
    first->flags = first->flags | ANIMATED;
    first->position.z = F0 = 0.077_f;
}
PORT(004465f0) { first_part_made(); }
static void first_part_on(void) {
    AR0 = SELF->local[ITS_FIRST];
    AR1 = SELF->local[TROPHY];
    OBJECT(AR1)->parts = AR0;
    PART(AR0)->siblings.next = AR1;
}
PORT(004465b0) { first_part_on(); }
static void old_head_unnumbered(void) {
    struct part *head = old_head();
    head->number = 0;
    head->flags = R0 = head->flags & ~(uint32_t)ANIMATED;
}
PORT(00446630) { old_head_unnumbered(); }
static void spine_on(void) {                       /* a head of his own costume, and the neck. Zero is set if it failed */
    AR0 = SELF->local[OLD_HEAD];
    AR1 = SELF->local[ITS_FIRST];
    AR6 = SELF->local[TROPHY];
    part_attach();
    stack_push(AR6);
    AR6 = AR5;
    own_costume();
    AR1 = FLAGS & ZERO ? REF(0x005175ACu) : REF(0x00517A60u);
#ifdef OMK4_APART
    if (who_is(AR5) == CYBER_SUB_ZERO) AR1 = ours_spine();           /* the other ones are in Sub-Zero's file, which isn't here */
#endif
    AR6 = stack_pop();
    parts_from_model();
    if (FLAGS & ZERO) return;
    AR1 = SELF->local[OLD_HEAD];
    list_prepend(AR1, AR0);
    neck_of();
    set_flag(ZERO, !AR0);
}
PORT(00446670) { spine_on(); }
static void trophy_done(void) {
    trophy();
    if (!object_number_parts(AR0)) return;
    object_add_motions(AR0);
    object_draw_solid();
    R0 = OBJECT(AR0)->numbered;
    if (!R0) return;
    AR0 = R0;
    R0 = *VIEW(uint32_t, AR0 + HEAD);
    if (!R0) return;
    AR0 = R0;
    PART(AR0)->flags = R0 = (PART(AR0)->flags & 0xF0FFFFFFu) | 0x0B000000u;
    set_flag(ZERO, 0);
}
PORT(00446780) { trophy_done(); }
static void trophy_shown(void) {
    trophy();
    object_show_world(AR0);
}
PORT(00446870) { trophy_shown(); }
PORT(00445790) {
    first_head_noted();
    head_comes_off();
    empty_part(NEW_HEAD);
    if (!(FLAGS & ZERO)) {
        new_head_there();
        new_head_moves();
        new_head_animated();
        new_head_numbered();
        new_head_on();
        trophy_made();
    }
    if (!(FLAGS & ZERO)) {
        trophy_lit();
        trophy_there();
        trophy_turned();
        old_head_still();
        old_head_there();
        empty_part(ITS_FIRST);
    }
    if (!(FLAGS & ZERO)) {
        first_part_made();
        first_part_on();
        old_head_unnumbered();
        spine_on();
    }
    if (!(FLAGS & ZERO)) {
        trophy_done();
        trophy_shown();
        if (LEAVE) return;
        process_start_as_this(0x00445C90u);
        AR6 = SELF->local[TROPHY];
        do_script(0x004E3428u);
        if (LEAVE) return;
    }
    ends();
}

/* And it drips: often at first. */
static void neck_drips(void) {
    if (!places()) return;
    R0 = NECK;
    R3 = HEAD;
    drop_between();
}
PORT(00445e70) { neck_drips(); }
#define DRIPS 0x00445C90u
PORT(00445c90) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        process_start_as_this(0x004745D0u);
        AR6 = AR4;
        AR4 = 10;
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            step = 0;
        } else {
            AR4 = 10;
        }
        break;
    case 2:
        if ((int32_t)--AR4 >= 0) {
            step = 1;
        } else {
            AR4 = 12;
        }
        break;
    case 3: break;
    case 4:
        if ((int32_t)--AR4 >= 0) {
            step = 2;
        } else {
            AR4 = 70;
        }
        break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
        step = 4;
    }
    if (!step) {
        neck_drips();
        if (LEAVE) return;
    }
    neck_drips();
    if (!LEAVE) process_sleep(step == 2 || step == 4 ? 2 : 1, DRIPS, step + 1);
}

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

/* Sektor's fire comes from his chest. */
PORT(000c2fa0) { fire_begins(0x000C2FA0u, golds(0x8C31F868)); }        /* Sektor's */
PORT(000c30e0) { flame_from_chest(); }
PORT(000c3520) { fire(0); }
PORT(000c3700) { /* Sektor's chest opens */
    switch (step_now()) {
    case 0:
        R0 = 46;
        scene_sound();
        if (!LEAVE) process_sleep(20, 0x000C3700u, 1);
        return;
    case 1:
        process_start_as_this(0x000C3520u);
        process_sleep(80, 0x000C3700u, 2);
        return;
    default: script(0x004E9A28u);
    }
}
PORT(000c1380) {
    switch (step_now()) {
    case 0: sees_him(0x000C1380u); return;
    case 1: process_sleep(50, 0x000C1380u, 2); return;
    default:
        R0 = 5;
        after_finish(0x004E19D8u /* 00431700 */);
        ends();
    }
}
#endif
