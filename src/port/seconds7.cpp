/* The second fatalities of Reiko and Reptile. What they share with the others is in second_fatalities.cpp and scenes.cpp, and
 * seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3, CHEST = 4 };            /* parts */
#define NO_MESH REF(0x004EA8F8u)

/* ---- Reiko: a kick, and head, arms and legs fly apart ------------------------------------------------------------------ */

PORT(004538a0) {                            /* the camera */
    switch (step_now()) {
    case 0:
        director_begins();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.9_f, -1.05_f);
        camera_along(REF(0x004E5FD0u), 0.025_f, 0x004538A0u, 1);
        return;
    case 1: camera_along(REF(0x004E6020u), 0.008_f, 0x004538A0u, 2); return;
    default: ends();
    }
}
PORT(00452780) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x004529A0u);
        process_start_as_this(0x004538A0u);
        F6 = 1.3_f;
        AR6 = AR5;
        comes_near();
        process_sleep(16, 0x00452780u, 1);
        return;
    case 1:
        hangings_rise();
        if (LEAVE) return;
        AR4 = REF(0x004FF158u);
        process_call(changes_to, 0x00452780u, 2);
        return;
    case 2:
        hangings_back();
        if (!LEAVE) process_sleep(20, 0x00452780u, 3);
        return;
    default:
        R5 = 32;
        do_script(0x004E5CD8u);
    }
}
PORT(004528f0) {
    if (step_now()) {
        do_script(0x004E5D00u);
        return;
    }
    AR4 = REF(0x004FF230u);
    F6 = 0.05_f;
    process_call(changes_on_ground_by, 0x004528F0u, 1);
}

/* The one he kicks. */
PORT(004529a0) {
    uint32_t step = step_now();
    if (!step) {
        director_begins();
        process_sleep(63, 0x004529A0u, 1);
    } else if (step < 3) {
        ready_from_1(0x004529A0u, step, REF(0x004FF17Cu));
    } else {
        stands_like(AR4, AR5);
        AR6 = AR4;
        do_script(0x004E5D10u);
    }
}
PORT(00452b10) {
    static const uint32_t pieces[] = {0x00452E70u, 0x00452F20u, 0x00453000u, 0x004530B0u, 0x004531F0u, 0x004745D0u};
    for (unsigned i = 0; i < 6; i++) process_start_as_this(pieces[i]);
    R0 = 24;
    scene_sound();
    if (LEAVE) return;
    R0 = 58;
    scene_sound();
    if (LEAVE) return;
    R0 = 6;
    first_speaks();
    if (LEAVE) return;
    shake(R4 = 7);
    process_start_as_this(0x00452CE0u);
    part_withdraws_with(3);
    do_script(0x004E5D20u);
}
PORT(00452c00) {
    R0 = 64;
    scene_sound();
    if (LEAVE) return;
    shake(R4 = 6);
    OBJECT(AR6)->frame = (int32_t)(R0 = 118);
    do_script(0x004E5D30u);
}
static void falls_loudly(uint32_t how, uint32_t then) {
    sound_1_or_2();
    if (!LEAVE) falls_down(how, then);
}
PORT(00452c60) { falls_loudly(2, 0x004E5D40u); }
PORT(00452ca0) {
    if (!places()) return;
    motion_with(R0 = NECK);
    pool_under();
    if (!LEAVE) ends();
}
PORT(00452ce0) {                             /* what can be heard of the pieces, five times */
    static const struct { uint8_t sound, frames; } heard[] = {{56, 4}, {52, 11}, {57, 4}, {52, 11}};
    uint32_t step = step_now();
    if (step > 4) {
        R0 = 52;
        scene_sound();
        if (!LEAVE) ends();
        return;
    }
    if (!step) {
        AR4 = 4;
    } else if (step == 4) {
        if ((int32_t)--AR4 < 0) {
            process_sleep(4, 0x00452CE0u, 5);
            return;
        }
        step = 0;
    }
    R0 = heard[step].sound;
    scene_sound();
    if (!LEAVE) process_sleep(heard[step].frames, 0x00452CE0u, step + 1);
}

/* The pieces: each is an object of its own that follows a script. Zero is set if there was no place for it. */
static void piece_stands(void) {              /* AR6, where he does */
    show_in_world();
    if (LEAVE) return;
    struct object *piece = OBJECT(AR6);
    const struct object *he = OBJECT(AR4);
    piece->position = vector{he->position.x, -1.173_f, he->position.z};
    piece->angles = he->angles;
    R1 = he->flags & MIRRORED;
    piece->flags = (piece->flags & ~(uint32_t)MIRRORED) | R1;
    AR0 = piece->parts;
    PART(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
    F0 = 0.0_f;
    set_flag(ZERO, !AR6);
}
PORT(00453790) { piece_stands(); }
static void solid_piece_stands(void) {
    object_draw_solid();
    piece_stands();
}
PORT(00453770) { solid_piece_stands(); }
static void piece_from_part(void) {           /* number R0 of AR6 and all below it */
    AR0 = part_with(AR6, R0);
    AR1 = VIEW(struct part, AR0)->mesh;
    object_from_model_numbered();
}
PORT(00453740) { piece_from_part(); }
static void leg_made(uint32_t part) {
    R0 = part;
    piece_from_part();
    if (!LEAVE && !(FLAGS & ZERO)) solid_piece_stands();
}
PORT(004534d0) { leg_made(5); }
PORT(00453500) { leg_made(6); }
static void head_made(void) {
    R0 = HEAD;
    piece_from_part();
    if (LEAVE || FLAGS & ZERO) return;
    solid_piece_stands();
    if (!LEAVE) neck_of();
}
PORT(004535d0) { head_made(); }
static void drip_added(void) {                     /* AR6 gets a part without a mesh, for its last number, to drip from */
    AR1 = NO_MESH;
    parts_from_model();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = 0;
    PART(AR0)->position = vector{0.0_f, -1.0_f, 0.0_f};
    F0 = -1.0_f;
    part_add_motion(AR0);
    if (FLAGS & ZERO) return;
    AR1 = OBJECT(AR6)->parts;
    part_attach();
    AR2 = OBJECT(AR6)->numbered;
    PART(AR0)->number = R0 = *VIEW(uint32_t, AR2) + 1;
    AR0 = AR6;
    object_number_parts(AR0);
    set_flag(ZERO, !AR0);
}
PORT(00453610) { drip_added(); }
static void body_made(void) {
    AR0 = part_with(AR6, R0 = NECK);
    AR1 = VIEW(struct part, AR0)->mesh;
    object_from_mesh();
    if (LEAVE || FLAGS & ZERO) return;
    AR6 = AR0;
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->position.x = number_in(R0 = 1);     /* meant to be its number (guess); piece_stands puts a 0 there */
    AR0 = AR6;
    if (object_number_parts(AR0)) object_add_motions(AR0);
    if (FLAGS & ZERO) return;
    piece_stands();
    if (!LEAVE) drip_added();
}
PORT(00453530) { body_made(); }
static void piece_begins(void (*made)(void), uint32_t then) {
    made();
    if (LEAVE) return;
    if (FLAGS & ZERO) ends();
    else do_script(then);
}
static void left_leg_made(void) { leg_made(5); }
static void right_leg_made(void) { leg_made(6); }
PORT(00452e70) { piece_begins(body_made, 0x004E5D50u); }
PORT(00452f20) { piece_begins(head_made, 0x004E5D70u); }
PORT(00453000) { piece_begins(left_leg_made, 0x004E5DC8u); }
PORT(004530b0) { piece_begins(right_leg_made, 0x004E5E00u); }
static void piece_pool(void) {
    if (!places()) return;
    AR0 = OBJECT(AR6)->parts;
    AR0 = VIEW(struct part, AR0)->motion;
    R0 = (uint32_t)VIEW(struct motion, AR0)->place.x.bits;
    R1 = (uint32_t)VIEW(struct motion, AR0)->place.z.bits;
    flat_pool();
}
PORT(00453160) { piece_pool(); }
static void piece_sound(void) {               /* one of four */
    R0 = random_below(4) + 59;
    scene_sound();
}
PORT(004531c0) { piece_sound(); }
static void piece_lies(void) {
    piece_pool();
    if (!LEAVE) ends();
}
PORT(00452fe0) { piece_lies(); }
PORT(00453090) { piece_lies(); }
PORT(00453140) { piece_lies(); }
static void piece_bounces(uint32_t frame, uint32_t then) {
    piece_sound();
    if (LEAVE) return;
    if (frame) OBJECT(AR6)->frame = (int32_t)(R0 = frame);
    do_script(then);
}
PORT(00453030) { piece_bounces(56, 0x004E5DE0u); }
PORT(00453070) { piece_bounces(0, 0x004E5DF0u); }
PORT(004530e0) { piece_bounces(44, 0x004E5E28u); }
PORT(00453120) { piece_bounces(0, 0x004E5E38u); }
PORT(00452ea0) { falls_loudly(7, 0x004E5D60u); }
PORT(00452ee0) {
    sound_1_or_2();
    if (LEAVE) return;
    shake(R4 = 7);
    piece_pool();
    if (!LEAVE) ends();
}
PORT(00452f50) {
    R0 = 63;
    scene_sound();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)(R0 = 59);
    do_script(0x004E5DA8u);
}
PORT(00452f90) {
    piece_sound();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)(R0 = 83);
    piece_sound();
    if (!LEAVE) do_script(0x004E5DB8u);
}

/* What still stands bleeds. */
static void head_far_below(void) {            /* where his head was: the drops come from ten metres below it */
    motions_start_over();
    motion_with(R0 = HEAD);
    MOTION(AR1)->flags = R0 = MOTION(AR1)->flags | PLACED;
    MOTION(AR1)->point.y = F0 = 10.0_f;
    parts_find_places();
}
PORT(00453410) { head_far_below(); }
static void drops_to_chest(uint32_t from) {
    R0 = from;
    R3 = CHEST;
    drop_between();
}
PORT(00453470) { drops_to_chest(HEAD); }
PORT(00453490) { drops_to_chest(13); }
PORT(004534b0) { drops_to_chest(14); }
#define STUMP 0x004531F0u
PORT(004531f0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        AR4 = 4;
        for (;;) {                                 /* 20 at once */
            head_far_below();
            for (int i = 0; i < 4 && !LEAVE; i++) drops_to_chest(i & 1 ? 14 : 13);
            if (LEAVE) return;
            if ((int32_t)--AR4 < 0) break;
        }
        AR4 = 4;
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            step = 0;
            break;
        }
        AR4 = 51;
        break;
    case 2:
    case 3: break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
        step = 1;
    }
    head_far_below();
    if (LEAVE) return;
    if (!step) {
        drops_to_chest(13);
        if (LEAVE) return;
    }
    static const uint8_t from[] = {14, HEAD, 13, 14};
    drops_to_chest(from[step]);
    if (!LEAVE) process_sleep(1, STUMP, step + 1);
}

/* ---- Reptile: his tongue takes the head off, and he eats it ------------------------------------------------------------ */

#define SEES_TONGUE 0x00454A50u
PORT(00454a50) {
    switch (step_now()) {
    case 0:
        director_begins();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(1.5_f, -1.6_f);
        camera_along(REF(0x004E6060u), 0.03_f, SEES_TONGUE, 1);
        return;
    case 1: process_sleep(30, SEES_TONGUE, 2); return;
    case 2:
        director_again();
        process_start_as_this(0x00454DA0u);
        process_start_as_this(0x00454CF0u);
        camera_along(REF(0x004E6098u), 0.032_f, SEES_TONGUE, 3);
        return;
    case 3:
        R0 = 2819;
        find_kind();
        if (LEAVE) return;
        if (AR0) object_free(AR0);
        director_again();
        process_start_as_this(0x00454F00u);
        AR5 = REF(0x004E6118u);
        AR4 = curve_from;
        F4 = 0.0_f;
        F7 = 0.016_f;
        process_call(curve_slow, SEES_TONGUE, 4);
        return;
    default: ends();
    }
}
PORT(00454cf0) {                             /* AR4 rises by twelve centimetres */
    if (!step_now()) {
        process_sleep(30, 0x00454CF0u, 1);
        return;
    }
    for (AR5 = 10;;) {
        OBJECT(AR4)->position.y = F0 = OBJECT(AR4)->position.y - 0.011_f;
        if ((int32_t)--AR5 < 0) break;
    }
    ends();
}
PORT(00454da0) {
    switch (step_now()) {
    case 0:
        director_begins();
        process_sleep(178, 0x00454DA0u, 1);
        return;
    case 1:                                        /* the arrow goes to a place before the winner */
        AR0 = AR5;
        F3 = 0.38_f;
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        AR4 = curve_from;
        F3 = F3 - OBJECT(AR4)->position.x;
        F4 = F4 - OBJECT(AR4)->position.z;
        F3 = F3 * 0.025_f;
        F4 = F4 * 0.025_f;
        OBJECT(AR4)->velocity.x = F3;
        OBJECT(AR4)->velocity.z = F4;
        process_sleep(40, 0x00454DA0u, 2);
        return;
    default:
        OBJECT(AR4)->velocity.x = OBJECT(AR4)->velocity.z = F0 = 0.0_f;
        ends();
    }
}
PORT(00454f00) {                            /* what the camera looks at stays with the loser's head */
    if (!step_now()) {
        director_begins();
        AR1 = NO_MESH;
        object_from_model();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        object_show_world(AR0);
        if (LEAVE) return;
        look_at = AR0;
    }
    AR6 = AR4;
    if (!places()) return;
    motion_with(R0 = HEAD);
    AR2 = look_at;
    goes_to(AR2, &MOTION(AR1)->place);
    process_sleep(1, 0x00454F00u, 1);
}

PORT(00453a00) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x00453FF0u);
        process_start_as_this(SEES_TONGUE);
        hangings_rise();
        if (LEAVE) return;
        F6 = 1.5_f;
        AR6 = AR5;
        comes_near();
        process_sleep(31, 0x00453A00u, 1);
        return;
    case 1:
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FF1ACu);
        process_call(changes_to, 0x00453A00u, 2);
        return;
    default: do_script(0x004E5E48u);
    }
}
PORT(00453b30) {
    R0 = 4;
    second_speaks();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)(R0 = 11);
    do_script(0x004E5E58u);
}
PORT(00453b70) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 169);
    R0 = 4;
    second_speaks();
    if (LEAVE) return;
    R0 = 12;
    first_speaks();
    if (LEAVE) return;
    director_again();
    process_start_as_this(0x00453C40u);
    first_is_no_fighter();
    do_script(0x004E5E80u);
}
PORT(00453bf0) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 294);
    do_script(0x004E5E90u);
}
PORT(00453c20) {
    if (LEAVE) return;
    R0 = 72;
    scene_sound();
    if (!LEAVE) ends();
}

/* While he eats it, drops fall from his mouth, and then from his hand. */
static void mouth_added(void) {                    /* a part to drip from. Zero is set if it failed */
    AR1 = NO_MESH;
    parts_from_model();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = 0;
    PART(AR0)->position = vector{0.0_f, -0.04_f, 0.0_f};
    F0 = 0.0_f;
    part_add_motion(AR0);
    if (FLAGS & ZERO) return;
    ref mouth = AR0;
    AR1 = part_with(AR6, R0 = HEAD);
    AR0 = mouth;
    part_attach();
    AR2 = OBJECT(AR6)->numbered;
    PART(AR0)->number = *VIEW(uint32_t, AR2) + 1;
    R1 = 0x0A000000;
    R0 = (PART(AR0)->flags & 0x0F000000u) | R1;
    PART(AR0)->children.first = R0;                /* meant to be its flags (guess); without children it does not matter */
    AR0 = AR6;
    object_number_parts(AR0);
    set_flag(ZERO, !AR0);
}
PORT(00453e60) { mouth_added(); }
static void drop_from_part(uint32_t in_a_thousand, uint32_t part) {         /* 0: the last one there is */
    if (!random_chance(R0 = in_a_thousand)) return;
    if (!places()) return;
    if (!part) {
        AR0 = OBJECT(AR6)->numbered;
        part = *VIEW(uint32_t, AR0);
    }
    motion_with(R0 = part);
    AR5 = AR1 + offsetof(struct motion, place) / 4;
    drop_falls();
}
#define EATS 0x00453C40u
PORT(00453c40) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        AR6 = AR5;
        mouth_added();
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        AR4 = 50;
        process_start_as_this(0x00474B40u);
        break;
    case 1:
        if ((int32_t)--AR4 < 0) {
            process_sleep(20, EATS, 2);
            return;
        }
        break;
    case 2: AR4 = 16; break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    if (step < 2) drop_from_part(250, 0);
    else drop_from_part(700, 10);
    if (!LEAVE) process_sleep(1, EATS, step < 2 ? 1 : 3);
}

/* The one whose head it is. */
#define LOSES_HEAD 0x00453FF0u
PORT(00453ff0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        director_begins();
        process_sleep(11, LOSES_HEAD, 1);
        return;
    case 1:
    case 2: ready_from_1(LOSES_HEAD, step, REF(0x004FF1A0u)); return;
    case 3:
        stands_like(AR4, AR5);
        process_sleep(30, LOSES_HEAD, 4);
        return;
    default:
        AR6 = AR4;
        do_script(0x004E5E98u);
    }
}
static void neck_shows(void) {                     /* another part comes to the place of his head */
    AR1 = REF(0x0050B398u);
    parts_from_model();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = 0;
    ref stump = AR0;
    AR0 = part_with(AR6, R0 = HEAD);
    ref head = AR0;
    part_hides();
    AR1 = head;
    AR0 = stump;
    part_attach();
}
PORT(00454500) { neck_shows(); }
PORT(00454180) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 86);
    process_start_as_this(0x00453C20u);
    neck_shows();
    director_again();
    R0 = 1;
    first_speaks();
    if (LEAVE) return;
    process_start_as_this(0x004545D0u);
    do_script(0x004E5EA8u);
}
PORT(00454200) { sound_then(0, 48, 0x004E5EB8u); }
#define STAGGERS 0x00454230u
PORT(00454230) {
    switch (step_now()) {
    case 0:
        R5 = 113;
        process_call(play_frames, STAGGERS, 1);
        return;
    case 1:
        OBJECT(AR6)->frame = (int32_t)(R0 = 146);
        R5 = 100;
        process_call(play_frames, STAGGERS, 2);
        return;
    case 2:
        R5 = 20;
        process_call(play_slowly_frames, STAGGERS, 3);
        return;
    case 3:
        director_again();
        process_start_as_this(0x00454450u);
        R5 = 119;
        process_call(play_frames, STAGGERS, 4);
        return;
    case 4: process_call(play_slowly_on, STAGGERS, 5); return;
    default: ends();
    }
}
PORT(00454450) {
    if (!step_now()) {
        director_begins();
        process_sleep(24, 0x00454450u, 1);
        return;
    }
    R0 = 6;
    first_speaks();
    if (LEAVE) return;
    sound_1_or_2();
    if (LEAVE) return;
    shake(R4 = 6);
    drops_by_list(REF(0x004E5AE8u));
    if (!LEAVE) ends();
}

/* His neck: where it is, every frame, a fountain, drops, and five pools. */
#define neck_x GLOBAL(fixed, 0x00528A60u)
#define neck_y GLOBAL(fixed, 0x00528A5Cu)
#define neck_z GLOBAL(fixed, 0x00528A58u)
PORT(00454980) {
    if (!step_now()) {
        director_begins();
        AR6 = AR4;
    }
    if (!places()) return;
    motion_with(R0 = HEAD);
    neck_x = MOTION(AR1)->place.x;
    neck_y = MOTION(AR1)->place.y;
    neck_z = F0 = MOTION(AR1)->place.z;
    process_sleep(1, 0x00454980u, 1);
}
#define FOUNTAIN 0x004545D0u
PORT(004545d0) {
    switch (step_now()) {
    case 0:
        director_begins();
        process_start_as_this(0x00454980u);
        process_start_as_this(0x00454750u);
        process_start_as_this(0x00454840u);
        process_start_as_this(0x004745D0u);
        process_sleep(1, FOUNTAIN, 1);
        return;
    case 1: AR5 = 22; break;
    default:
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    not_busy();
    if (FLAGS & ZERO) {
        fountain();
        if (!(FLAGS & ZERO)) {
            struct process *of_it = EDIT(struct process, AR0);
            of_it->place = vector{neck_x, neck_y, neck_z};
            of_it->velocity = vector{0.0_f, 0.0_f, 0.0_f};
            F0 = 0.0_f;
        }
    }
    process_sleep(8, FOUNTAIN, 2);
}
PORT(00454750) {
    if (!step_now()) {
        AR5 = 60;
        AR6 = AR4;
    } else {
        if ((int32_t)--AR5 < 0) {
            ends();
            return;
        }
    }
    stack_push(AR5);
    R3 = HEAD;
    R0 = 5;
    drop_between();
    if (LEAVE) return;
    R3 = HEAD;
    R0 = 6;
    drop_between();
    if (LEAVE) return;
    AR5 = stack_pop();
    process_sleep(3, 0x00454750u, 1);
}
PORT(00454840) {
    static const struct flat around[] = {{0, 0}, {0, 0.5_f}, {0, -0.5_f}, {0.5_f, 0}, {-0.5_f, 0}};
    if (!step_now()) {
        director_begins();
        process_sleep(15, 0x00454840u, 1);
        return;
    }
    for (unsigned i = 0; i < 5; i++) {
        F0 = neck_x + around[i].x;
        F1 = neck_z + around[i].z;
        pool_at();
        if (LEAVE) return;
    }
    ends();
}
