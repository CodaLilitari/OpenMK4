/* The second fatalities of Fujin and Liu Kang: a storm, and the dragon. What they share with the others is in
 * second_fatalities.cpp and scenes.cpp, and seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { NECK = 3 };

/* What the camera does until a curve is over. */
static void once_along(ref curve, fixed by, uint32_t routine) {
    if (step_now()) ends();
    else camera_along(curve, by, routine, 1);
}

/* ---- Fujin ---------------------------------------------------------------------------------------------------------------- */

/* A storm takes him up, and a shot lets him burst. That is shown three times, each time from somewhere else. */
enum { STORM = 147, OF_CAMERA = 145, OF_PIECES = 146 };    /* STORM is a kind of object too */

PORT(0044fa00) {
    if (!step_now()) {
        arm();
        if (LEAVE) return;
    }
    process_sleep(60, 0x0044FA00u, 1);
}
PORT(00450350) {                            /* the camera rises with him, */
    switch (step_now()) {
    case 0:
        director_begins();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(1.3_f, -1.7_f);
        process_start_as_this(0x00450460u);
        process_sleep(115, 0x00450350u, 1);
        return;
    case 1:
        AR4 = 49;
        AR5 = look_at;
        break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    F0 = 0.012_f;
    OBJECT(AR5)->position.y = F1 = OBJECT(AR5)->position.y - 0.012_f;
    process_sleep(1, 0x00450350u, 2);
}
PORT(00450460) { once_along(REF(0x004E4FE8u), 0.021_f, 0x00450460u); }
static void once_from(ref curve, uint32_t routine) {
    if (step_now()) {
        ends();
        return;
    }
    AR5 = curve;
    AR4 = look_at;
    F6 = 3.5_f;
    process_call(curve_at_point, routine, 1);
}
PORT(00450510) { once_from(REF(0x004E5050u), 0x00450510u); }
PORT(004505c0) { once_from(REF(0x004E5088u), 0x004505C0u); }

/* The storm: 57 pictures, a new one every frame. All of them turn about the same place. */
#define storm_place (&GLOBAL(struct vector, 0x0052B6D0u))
static void storm_begins(void) {
    *storm_place = vector{F0, F1, F2};
    process_start(0x00450780u, STORM);
}
PORT(00450670) { storm_begins(); }
static void storm_goes_with_him(void) {
    const struct object *he = OBJECT(AR4);
    storm_place->y = he->position.y - he->ground;
    storm_place->x = he->position.x;
    storm_place->z = F0 = he->position.z;
    for (AR0 = 0;;) {
        R0 = STORM;
        next_in_7174();
        if (FLAGS & ZERO) return;
        goes_to(AR0, storm_place);
    }
}
PORT(004506b0) { storm_goes_with_him(); }
PORT(00450780) {
    enum { PLACES = REF(0x004E5210u), PICTURES = REF(0x00540370u) };       /* how many, and three numbers for each. Six pictures */
    if (!step_now()) {
        AR4 = PLACES;
        AR5 = *VIEW(uint32_t, AR4++);
        AR5--;
    } else {
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    R0 = random_below(R0 = 6);
    AR0 = PICTURES + R0;
    if (!object_from_script(*VIEW(ref, AR0))) {
        if (!LEAVE) ends();
        return;
    }
    object_show(drawn_fe0c, AR0);
    struct object *it = OBJECT(AR0);
    it->kind = STORM;
    AR1 = it->parts;
    struct part *picture_of = PART(AR1);
    picture_of->position.x = *VIEW(fixed, AR4++);
    picture_of->position.z = *VIEW(fixed, AR4++);
    picture_of->position.y = *VIEW(fixed, AR4++);
    it->position = *storm_place;
    it->spin.y = random_float(0.02_f) + 0.02_f;
    picture_of->flags = R0 = picture_of->flags | 0x1000;
    process_sleep(1, 0x00450780u, 1);
}

PORT(0044f540) {
    if (!step_now()) {
        process_start_as_this(0x0044FEE0u);
        process_start(0x00450350u, OF_CAMERA);
        AR6 = AR5;
        hangings_rise();
        if (LEAVE) return;
        AR4 = REF(0x004FF014u);
        process_call(changes_to, 0x0044F540u, 1);
        return;
    }
    hangings_back();
    if (!LEAVE) do_script(0x004E4F40u);
}
static void raises_storm(void) { script(0x004E4F50u); }
PORT(0044f660) { raises_storm(); }
PORT(0044f630) {
    process_start(0x0044FE30u, OF_CAMERA);
    AR4 = 13;
    raises_storm();
}
PORT(0044f670) {
    if (step_now()) {
        do_script(0x004E4F68u);
        return;
    }
    if ((int32_t)--AR4 >= 0) {
        raises_storm();
        return;
    }
    second_goes_on(0x004E4F68u);
    AR4 = REF(0x004FE744u);
    process_call(changes_to, 0x0044F670u, 1);
}
static void storm_howls(void) {               /* once a second */
    step_now();
    R0 = 38;
    scene_sound();
    if (!LEAVE) process_sleep(60, 0x0044FE80u, 1);
}
PORT(0044fe80) { storm_howls(); }
PORT(0044fe30) {
    if (step_now()) storm_howls();
    else process_sleep(25, 0x0044FE30u, 1);
}

/* The one it takes up. */
PORT(0044fee0) {
    switch (step_now()) {
    case 0:
        director_begins();
        process_sleep(80, 0x0044FEE0u, 1);
        return;
    case 1:
        process_start_as_this(0x0044FFB0u);
        process_start_as_this(0x00450090u);
        process_start_as_this(0x004500E0u);
        process_sleep(60, 0x0044FEE0u, 2);
        return;
    default:
        R0 = 5;
        first_speaks();
        if (!LEAVE) ends();
    }
}
PORT(0044ffb0) {                             /* he turns, faster and faster */
    if (!step_now()) {
        if (LEAVE) return;
        director_begins();
        AR5 = 60;
        F7 = 0.02_f;
        F6 = 1.0655_f;
        R0 = OBJECT(AR4)->flags;
        if (R0 & MIRRORED) F7 = -F7;
    } else {
        F7 = F6 * F7;
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    OBJECT(AR4)->spin.y = F7;
    process_sleep(1, 0x0044FFB0u, 1);
}
PORT(00450090) {
    director_begins();
    F0 = OBJECT(AR4)->position.x;
    F2 = OBJECT(AR4)->position.z;
    F1 = 0.0_f;
    storm_begins();
    ends();
}
PORT(004500e0) {                            /* and rises */
    switch (step_now()) {
    case 0:
        director_begins();
        process_sleep(10, 0x004500E0u, 1);
        return;
    case 1:
        AR0 = AR5;
        F3 = 2.3_f;
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        F6 = F3;
        F7 = F4;
        process_start_as_this(0x00450230u);
        processes_stop(R0 = 16);
        first_let_go();
        AR5 = 215;
        break;
    default:
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    OBJECT(AR4)->position.y = F0 = OBJECT(AR4)->position.y - 0.01_f;
    storm_goes_with_him();
    process_sleep(1, 0x004500E0u, 2);
}
PORT(00450230) {                             /* to a place before the other one */
    struct object *he;
    if (step_now()) {
        he = OBJECT(AR4);
        he->velocity.x = he->velocity.z = F0 = 0.0_f;
        ends();
        return;
    }
    director_begins();
    he = OBJECT(AR4);
    F6 = F6 - he->position.x;
    F7 = F7 - he->position.z;
    F0 = 0.005_f;
    he->velocity.x = F6 = F6 * 0.005_f;
    he->velocity.z = F7 = F7 * 0.005_f;
    process_sleep(200, 0x00450230u, 1);
}

/* The shot. */
static void as_before_the_shot(void) {
    enum { KINDS = REF(0x004E4FA0u), PROCESSES = REF(0x004E4FD8u) };       /* lists that end with 0 */
    for (AR4 = KINDS; (R0 = *VIEW(uint32_t, AR4++));) {
        kind_goes();
        if (LEAVE) return;
    }
    for (AR4 = PROCESSES; (R0 = *VIEW(uint32_t, AR4++));) processes_stop(R0);
    for (AR0 = 0;;) {
        R0 = STORM;
        next_in_7174();
        if (FLAGS & ZERO) break;
        OBJECT(AR0)->flags &= ~(uint32_t)HIDDEN;
    }
    AR6 = SELF->local[FIRST];
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
    process_start(0x0044FE80u, OF_CAMERA);
}
PORT(0044f8c0) { as_before_the_shot(); }
PORT(0044f740) {
    uint32_t step = step_now();
    if (step) {
        process_start_as_this(step == 1 ? 0x00450510u : 0x004505C0u);
        as_before_the_shot();
        if (LEAVE) return;
    }
    director_again();
    process_start_as_this(0x0044F860u);
    if (step < 2) {
        process_sleep(step ? 45 : 40, 0x0044F740u, step + 1);
        return;
    }
    AR6 = AR5;
    ends();
}
PORT(0044f860) {
    director_begins();
    AR6 = AR5;
    play_from_list(SOUNDS_2, R0 = 41);
    if (LEAVE) return;
    process_start_as_this(0x0044FA60u);
    AR6 = AR5;
    do_script(0x004E4F80u);
}
PORT(0044fa60) {
    if (!step_now()) {
        director_begins();
        AR1 = REF(0x00509DB8u);
        object_from_model();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        object_show(drawn_fe0c, AR0);
        struct object *bolt = OBJECT(AR0);
        const struct object *his = OBJECT(AR5);
        R1 = his->flags & MIRRORED;
        bolt->flags = (bolt->flags & ~(uint32_t)MIRRORED) | R1;
        bolt->angles.y = within_turn(quarter_turn + his->angles.y);
        bolt->angles.x = 0.0_f;
        bolt->angles.z = F0 = 1.0_f;
        AR6 = AR0;
        AR0 = AR5;
        F3 = 0.05_f;
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        bolt->position.x = F3;
        bolt->position.z = F4;
        bolt->position.y = F0 = -1.5_f;
        F3 = 0.0_f;                                 /* from the same place a fifth of a metre ahead every frame */
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        stack_push(R4);
        stack_push(R3);
        F3 = 0.2_f;
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        R0 = stack_pop();
        F3 = F3 - F0;
        R0 = stack_pop();
        F4 = F4 - F0;
        bolt->velocity.x = F3;
        bolt->velocity.z = F4;
        bolt->velocity.y = F0 = -0.18_f;
        AR0 = AR6;
        process_sleep(10, 0x0044FA60u, 1);
        return;
    }
    R0 = 1;
    first_speaks();
    if (LEAVE) return;
    object_free_quietly(AR6);
    play_from_list(SOUNDS_2, R0 = 67);
    if (LEAVE) return;
    director_again();
    AR6 = AR4;
    static const uint32_t bursting[] = {0x0044DEB0u, 0x0044E0E0u, 0x0044E270u, 0x0044E1B0u, 0x0044EA10u, 0x0044EB50u};
    for (unsigned i = 0; i < 6; i++) process_start(bursting[i], OF_PIECES);        /* as with Tanya's (seconds5.cpp) */
    processes_stop(R0 = OF_CAMERA);
    for (AR0 = 0;;) {
        R0 = STORM;
        next_in_7174();
        if (FLAGS & ZERO) break;
        OBJECT(AR0)->flags = R0 = OBJECT(AR0)->flags | HIDDEN;
    }
    ends();
}

/* ---- Liu Kang -------------------------------------------------------------------------------------------------------------- */

/* He goes up in flames, and the dragon stands there. It takes the other one up and bites him in two. */
static void looks_higher(void) {              /* for process_call: by R7 a frame */
    if (step_now()) {
        if ((int32_t)--AR4 < 0) {
            process_return();
            return;
        }
    }
    AR6 = look_at;
    OBJECT(AR6)->position.y = F0 = F7 + OBJECT(AR6)->position.y;
    process_sleep(1, 0x00452300u, 1);
}
PORT(00452300) { looks_higher(); }
#define SEES_DRAGON 0x00452050u
static void looks_on(uint32_t frames, fixed by, uint32_t step) {
    AR4 = frames;
    F7 = by;
    process_call(looks_higher, SEES_DRAGON, step);
}
PORT(00452050) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x004525D0u);
        director_begins();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.9_f, -1.55_f);
        process_sleep(40, SEES_DRAGON, 1);
        return;
    case 1: looks_on(79, -0.005_f, 2); return;
    case 2: process_sleep(80, SEES_DRAGON, 3); return;
    case 3:
        process_start_as_this(0x00452680u);
        looks_on(34, -0.005_f, 4);
        return;
    case 4: process_sleep(200, SEES_DRAGON, 5); return;
    case 5: looks_on(30, -0.01_f, 6); return;
    case 6: process_sleep(30, SEES_DRAGON, 7); return;
    case 7:
        director_again();
        process_start_as_this(0x00452380u);
        looks_on(75, 0.01_f, 8);
        return;
    default: ends();
    }
}
PORT(004525d0) { once_along(REF(0x004E5B08u), 0.025_f, 0x004525D0u); }
PORT(00452680) { once_along(REF(0x004E5B60u), 0.014_f, 0x00452680u); }
PORT(00452380) {                           /* and in the end it looks at the one who has fallen */
    switch (step_now()) {
    case 0: process_sleep(34, 0x00452380u, 1); return;
    case 1:
        director_begins();
        AR1 = REF(0x004EA8F8u);
        object_from_model();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            look_at = AR0;
            AR1 = curve_from;
            goes_to(look_at, &OBJECT(AR1)->position);
            object_show_world(AR0);
            if (LEAVE) return;
        }
        AR6 = AR4;
        AR4 = look_at;
        if (!places()) return;
        motion_with(R0 = NECK);
        OBJECT(AR4)->velocity.x = MOTION(AR1)->place.x - OBJECT(AR4)->position.x;
        OBJECT(AR4)->velocity.z = MOTION(AR1)->place.z - OBJECT(AR4)->position.z;
        OBJECT(AR4)->velocity.y = F0 = 0.0_f;
        AR0 = AR4 + offsetof(struct object, velocity) / 4;
        F2 = 0.015_f;
        vector_long();
        process_sleep(48, 0x00452380u, 2);
        return;
    default:
        OBJECT(AR4)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        ends();
    }
}

#define DRAGON 0x00450980u
static void dragon_goes_on(uint32_t frame) {
    OBJECT(AR6)->frame = (int32_t)(R0 = frame);
    R5 = 518;
    process_call(play_until, DRAGON, 5);
}
PORT(00450980) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x004511E0u);
        process_start_as_this(SEES_DRAGON);
        hangings_rise();
        if (LEAVE) return;
        F6 = 2.05_f;
        AR6 = AR5;
        comes_near();
        process_sleep(16, DRAGON, 1);
        return;
    case 1:
        hangings_back();
        if (!LEAVE) process_sleep(85, DRAGON, 2);
        return;
    case 2: {
        AR1 = REF(0x0050B1F4u);
        object_from_model_numbered();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        object_draw_solid();
        AR6 = AR0;
        process_start_as_this(0x00450DB0u);
        struct object *dragon = OBJECT(AR6);
        const struct object *winner = OBJECT(AR5);
        dragon->position = vector{winner->position.x, -1.173_f, winner->position.z};
        dragon->angles = winner->angles;
        dragon->light = winner->light;
        R1 = winner->flags & MIRRORED;
        dragon->flags = (dragon->flags & ~(uint32_t)MIRRORED) | R1;
        R0 = 36;
        scene_sound();
        if (!LEAVE) process_sleep(20, DRAGON, 3);
        return;
    }
    case 3:
        R0 = 46;
        scene_sound();
        if (LEAVE) return;
        process_start_as_this(0x00450D30u);
        show_in_world();
        if (LEAVE) return;
        processes_stop(R0 = 16);
        is_gone(AR5);
        OBJECT(AR6)->frame = 0;
        OBJECT(AR6)->animation = R0 = REF(0x004FF104u);
        R5 = 159;
        process_call(play_until, DRAGON, 4);
        return;
    case 4:
        two_again();
        process_start_as_this(0x00451350u);
        process_start_as_this(0x00451B90u);
        dragon_goes_on(160);
        return;
    default:                                       /* for ever */
        dragon_goes_on(446);
    }
}
PORT(00450d30) {
    if (!step_now()) {
        process_sleep(137, 0x00450D30u, 1);
        return;
    }
    R0 = 65;
    scene_sound();
    if (!LEAVE) ends();
}

/* The flames when he changes: a list says which kind of flame, where, how high, and how long until the next one. */
struct flame_at { int32_t which; fixed side, ahead, height; uint32_t wait; };
enum { IT = 7 };                                   /* the process's own word with the object */
static void flames_by_list(void) {            /* R5: the routines for the kinds */
    if (!step_now()) {
        director_begins();
        SELF->local[IT] = AR6;
        AR5 = SELF->local[IT];
        AR4 = REF(0x004E5528u);
    } else {
        AR4 += sizeof(struct flame_at) / 4;
    }
    for (;;) {
        R0 = (uint32_t)VIEW(struct flame_at, AR4)->which;
        if ((int32_t)R0 < 0) {
            ends();
            return;
        }
        AR0 = R5 + R0;
        AR0 = *VIEW(uint32_t, AR0);
        port_call(AR0);
        if (LEAVE) return;
        R0 = VIEW(struct flame_at, AR4)->wait;
        if (R0) break;
        AR4 += sizeof(struct flame_at) / 4;
    }
    process_sleep(R0, 0x00450DD0u, 1);
}
PORT(00450dd0) { flames_by_list(); }
static void flames_of(ref kinds) {
    R5 = kinds;
    flames_by_list();
}
PORT(00450d90) { flames_of(REF(0x004E5518u)); }
PORT(00450db0) { flames_of(REF(0x004E5508u)); }
static void one_flame(ref which) {      /* zero is set if there is none */
    if (!object_from_script(which)) return;
    object_show(drawn_fe0c, AR0);
    AR6 = AR0;
    AR0 = AR5;
    const struct flame_at *at = VIEW(struct flame_at, AR4);
    F3 = at->side;
    F4 = at->ahead;
    place_from();
    if (LEAVE) return;
    OBJECT(AR6)->position = vector{F3, F0 = at->height, F4};
    AR0 = AR6 + offsetof(struct object, position) / 4;
    F2 = 0.1_f;
    vector_about();
    set_flag(ZERO, !AR0);
}
static void more_of_it(void) {                     /* six of them, a bit apart from one another */
    enum { APART = REF(0x004E54C0u) };
    if (FLAGS & ZERO) return;
    AR0 = AR6;
    AR0 = OBJECT(AR0)->parts;
    many(6);
    if (!R0) return;
    AR1 = R0 = R0 - 1;
    AR2 = APART;
    for (;;) {
        struct particle *one = EDIT(struct particle, AR0);
        one->position = *VIEW(struct vector, AR2);
        F0 = one->position.z;
        AR2 += 3;
        AR0 = one->next;
        if ((int32_t)--AR1 < 0) return;
    }
}
PORT(00451050) { more_of_it(); }
PORT(00450f00) { one_flame(R0); }
static void flame_there(ref which) {
    one_flame(which);
}
#define SMALL_FLAME REF(0x004E5C90u)
#define LARGE_FLAME REF(0x004E5C48u)
PORT(00450ec0) { flame_there(SMALL_FLAME); }
PORT(00450ee0) { flame_there(LARGE_FLAME); }
static void flames_there(ref which) {
    flame_there(which);
    if (!LEAVE) more_of_it();
}
PORT(00451010) { flames_there(SMALL_FLAME); }
PORT(00451030) { flames_there(LARGE_FLAME); }

/* The one who is bitten. */
PORT(004511e0) {
    switch (step_now()) {
    case 0:
        director_begins();
        process_sleep(269, 0x004511E0u, 1);
        return;
    case 1:
        AR6 = AR4;
        process_call(faces_him, 0x004511E0u, 2);
        return;
    case 2:
        AR4 = REF(0x004FF110u);
        process_call(changes_on_ground, 0x004511E0u, 3);
        return;
    default:
        stands_like(AR4, AR5);
        do_script(0x004E4F90u);
    }
}
#define BITES 0x00451B90u
static void drops_from_him(void);
PORT(00451b90) {                           /* what can be heard */
    static const struct { uint8_t sound, second_sound, voice, frames; } steps[] = {
        {53, 43, 0, 18}, {54, 0, 0, 18}, {55, 42, 0, 17}, {54, 0, 0, 95}, {0, 0, 8, 15}, {55, 0, 0, 4}};
    uint32_t step = step_now();
    if (!step) {
        director_begins();
        shake(R4 = 6);
        process_sleep(85, BITES, 1);
        return;
    }
    if (step > 8) {
        R0 = 18;
        scene_sound();
        if (LEAVE) return;
        if (!LEAVE) ends();
        return;
    }
    if (step > 6) {                                /* he falls */
        first_in_dust();
        if (LEAVE) return;
        sound_1_or_2();
        if (LEAVE) return;
        drops_from_him();
        if (LEAVE) return;
        shake(R4 = step == 7 ? 5 : 7);
        process_sleep(step == 7 ? 27 : 7, BITES, step + 1);
        return;
    }
    if (steps[step - 1].sound) {
        R0 = steps[step - 1].sound;
        scene_sound();
        if (LEAVE) return;
    }
    if (steps[step - 1].second_sound) {
        R0 = steps[step - 1].second_sound;
        scene_sound();
        if (LEAVE) return;
    }
    if (steps[step - 1].voice) {
        R0 = steps[step - 1].voice;
        first_speaks();
        if (LEAVE) return;
    }
    process_sleep(steps[step - 1].frames, BITES, step + 1);
}

/* Drops from him, as many from each part as a list says. */
static void drops_as_listed(void) {           /* AR4 */
    enum { DOWN = REF(0x004E5A68u) };
    while ((int32_t)(R0 = *VIEW(uint32_t, AR4++)) >= 0) {
        motion_with(R0);
        AR3 = *VIEW(uint32_t, AR4++);
        AR2 = DOWN;
        AR5 = AR1 + offsetof(struct motion, place) / 4;
        for (;;) {
            loud_drop_flies();
            if (LEAVE) return;
            if ((int32_t)--AR3 < 0) break;
        }
    }
}
PORT(00451fb0) { drops_as_listed(); }
void drops_by_list(ref list) {
    AR6 = SELF->local[FIRST];
    if (!places()) return;
    AR4 = list;
    drops_as_listed();
}
static void drops_from_him(void) { drops_by_list(REF(0x004E5A78u)); }
PORT(00451f60) { drops_from_him(); }
PORT(00451f10) { drops_by_list(REF(0x004E5AE8u)); }

/* And from the wound: between his head, neck and shoulders, another pair every frame, and later his hips. */
static void one_towards(uint32_t to) {  /* from part number R0 */
    R3 = to;
    drop_slowly_between();
}
PORT(00451ac0) { one_towards(6); }
PORT(00451b00) { one_towards(5); }
PORT(00451b40) { one_towards(12); }
PORT(00451b80) { one_towards(11); }
static void one_between(uint32_t from, uint32_t to) {
    R0 = from;
    one_towards(to);
}
PORT(00451a90) { one_between(5, 6); }
PORT(00451aa0) { one_between(2, 6); }
PORT(00451ab0) { one_between(3, 6); }
PORT(00451ad0) { one_between(6, 5); }
PORT(00451ae0) { one_between(2, 5); }
PORT(00451af0) { one_between(3, 5); }
PORT(00451b10) { one_between(5, 12); }
PORT(00451b20) { one_between(2, 12); }
PORT(00451b30) { one_between(3, 12); }
PORT(00451b50) { one_between(6, 11); }
PORT(00451b60) { one_between(2, 11); }
PORT(00451b70) { one_between(3, 11); }
static const uint8_t pairs[12][2] = {{5, 6}, {6, 5}, {2, 6}, {2, 5}, {3, 6}, {3, 5}, {5, 12}, {6, 11}, {2, 12}, {2, 11}, {3, 12}, {3, 11}};
static void next_between(unsigned which) { one_between(pairs[which][0], pairs[which][1]); }
static void bleeds_a_lot(void) {              /* for process_call: four frames */
    static const uint8_t which[4][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {9, 10, 11}};
    uint32_t step = step_now();
    if (step > 3) {
        process_return();
        return;
    }
    if (!step && !places()) return;
    next_between(which[step][0]);
    if (LEAVE) return;
    not_busy();
    if (FLAGS & ZERO) {
        next_between(which[step][1]);
        if (LEAVE) return;
        next_between(which[step][2]);
        if (LEAVE) return;
    }
    process_sleep(1, 0x004515B0u, step + 1);
}
PORT(004515b0) { bleeds_a_lot(); }
static void places_if_not_busy(void) {        /* zero is set if not */
    not_busy();
    if (FLAGS & ZERO && places()) R0 = 0;
}
PORT(00451a50) { places_if_not_busy(); }
static void bleeds_less(void) {               /* the same: six frames */
    uint32_t step = step_now();
    if (step > 5) {
        process_return();
        return;
    }
    places_if_not_busy();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        next_between(2 * step);
        if (LEAVE) return;
        next_between(2 * step + 1);
        if (LEAVE) return;
    }
    process_sleep(1, 0x004517D0u, step + 1);
}
PORT(004517d0) { bleeds_less(); }
static void pool_at_part(uint32_t part) {
    motion_with(R0 = part);
    pool_under();
}
PORT(00451590) { pool_at_part(R0); }
static void two_pools(void) {
    if (!places()) return;
    pool_at_part(5);
    if (!LEAVE) pool_at_part(6);
}
PORT(00451540) { two_pools(); }
#define WOUND 0x00451350u
PORT(00451350) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        director_begins();
        R0 = 37;
        scene_sound();
        if (LEAVE) return;
        if (!LEAVE) process_sleep(4, WOUND, 1);
        return;
    case 1:
        R0 = 12;
        first_speaks();
        if (LEAVE) return;
        process_start_as_this(0x004745D0u);
        AR6 = AR4;
        AR4 = 22;
        process_call(bleeds_a_lot, WOUND, 2);
        return;
    case 2:
        if ((int32_t)--AR4 >= 0) {
            process_call(bleeds_a_lot, WOUND, 2);
            return;
        }
        AR4 = 25;
        process_call(bleeds_less, WOUND, 3);
        return;
    case 3:
        if ((int32_t)--AR4 >= 0) {
            process_call(bleeds_less, WOUND, 3);
            return;
        }
        process_sleep(8, WOUND, 4);
        return;
    default:
        two_pools();
        if (!LEAVE) ends();
    }
}
