/* The second fatality of Tanya: a kiss that breaks his bones, until he bursts. What it shares with the others is in
 * second_fatalities.cpp and scenes.cpp, and seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3 };
enum { PIECE_FALLS = 117, TO_CAMERA = 126, HAS_HIT = 148 };        /* kinds of objects */

/* ---- the camera --------------------------------------------------------------------------------------------------------- */

static void along(void) {
    if (step_now()) ends();
    else camera_along(AR5, F7, 0x0044F4A0u, 1);
}
PORT(0044f4a0) { along(); }
static void seen_from(uint32_t curve, fixed share) {
    F7 = share;
    AR5 = REF(curve);
    along();
}
PORT(0044f3c0) { seen_from(0x004E4CD8u, 0.15_f); }
PORT(0044f3e0) { seen_from(0x004E4D30u, 0.3_f); }
PORT(0044f400) { seen_from(0x004E4D88u, 0.3_f); }
PORT(0044f420) { seen_from(0x004E4DE0u, 0.3_f); }
PORT(0044f440) { seen_from(0x004E4E38u, 0.3_f); }
PORT(0044f460) { seen_from(0x004E4E90u, 0.3_f); }
PORT(0044f480) { seen_from(0x004E4EE8u, 0.1_f); }
PORT(0044f1d0) {                            /* another place for each of the blows (blows_heard) */
    static const struct { uint32_t view; uint8_t frames; } views[] = {
        {0x0044F3C0u, 243}, {0x0044F3E0u, 33}, {0x0044F400u, 38}, {0x0044F420u, 38}, {0x0044F440u, 30}, {0x0044F460u, 59}};
    uint32_t step = step_now();
    if (step > 5) {
        process_start_as_this(0x0044F480u);
        ends();
        return;
    }
    if (!step) {
        keep_two();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(1.0_f, -1.5_f);
    }
    process_start_as_this(views[step].view);
    process_sleep(views[step].frames, 0x0044F1D0u, step + 1);
}

/* ---- the kiss ----------------------------------------------------------------------------------------------------------- */

enum { WAY_X = 15, WAY_Z = 17 };                   /* the process's own words: the direction to the other one */
static void way_noted(void) {
    process_find_id(OBJECT(AR6)->kind);            /* his own process: it has the fighter's kind for an id */
    const struct process *his = VIEW(struct process, AR0);
    AR1 = his->toward_x;
    SELF->local[WAY_X] = *VIEW(uint32_t, AR1);
    AR1 = his->toward_z;
    SELF->local[WAY_Z] = R0 = *VIEW(uint32_t, AR1);
}
PORT(0044dcf0) { way_noted(); }
static void goes_that_way(fixed speed) {
    F0 = speed;
    const struct process *self = SELF;
    struct object *it = OBJECT(AR6);
    it->velocity.x = F0 * self->number[WAY_X];
    it->velocity.z = F1 = F0 * self->number[WAY_Z];
}
PORT(0044dd70) { goes_that_way(F0); }
PORT(0044d390) {
    switch (step_now()) {
    case 0:
        process_start_as_this(0x0044D5B0u);
        process_start_as_this(0x0044F1D0u);
        hangings_rise();
        if (LEAVE) return;
        AR6 = AR5;
        F6 = 1.15_f;
        comes_near();
        process_sleep(16, 0x0044D390u, 1);
        return;
    case 1:
        way_noted();
        R0 = 48;
        scene_sound();
        if (LEAVE) return;
        hangings_back();
        if (LEAVE) return;
        AR4 = REF(0x004FEFF0u);
        process_call(changes_to, 0x0044D390u, 2);
        return;
    default: do_script(0x004E4580u);
    }
}
PORT(0044d4f0) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 53);
    R0 = 39;
    scene_sound();
    if (LEAVE) return;
    R2 = 0x1D1F;
    play_numbered();
    if (!LEAVE) do_script(0x004E4590u);
}
PORT(0044d530) {                            /* she steps back */
    goes_that_way(-0.0165_f);
    do_script(0x004E45A0u);
}
static void steps_back(void) { script(0x004E45B8u); }
PORT(0044d570) { steps_back(); }
PORT(0044d560) {                            /* ten steps */
    AR4 = 9;
    steps_back();
}
PORT(0044d580) {
    if ((int32_t)--AR4 >= 0) {
        steps_back();
        return;
    }
    fighter_stop(AR6);
    ends();
}

/* ---- his bones ----------------------------------------------------------------------------------------------------------- */

PORT(0044d5b0) {
    if (gets_ready(0x0044D5B0u, REF(0x004FF008u))) do_script(0x004E45C8u);
}
static void trembles(void) { script(0x004E45D8u); }
PORT(0044d790) { trembles(); }
PORT(0044d730) {
    two_again();
    process_start_as_this(0x0044D810u);
    R0 = 43;
    scene_sound();
    if (LEAVE) return;
    AR4 = 1;
    trembles();
}
PORT(0044d7a0) {
    if ((int32_t)--AR4 >= 0) {
        trembles();
        return;
    }
    two_again();
    process_start_as_this(0x0044D920u);
    do_script(0x004E45E8u);
}
PORT(0044d7f0) {
    process_start_as_this(0x0044DDE0u);
    do_script(0x004E46B8u);
}
PORT(0044d810) {                             /* he floats up and down, from his height R6 */
    uint32_t step = step_now();
    if (!step) {
        process_sleep(25, 0x0044D810u, 1);
        return;
    }
    if (step == 1) {
        keep_two();
        AR6 = SELF->local[FIRST];
        F6 = OBJECT(AR6)->position.y;
        F7 = 0.0_f;
    } else {
        F7 = within_turn(F7 + 0.05_f);
    }
    F2 = F7;
    sine_of(F2);
    OBJECT(AR6)->position.y = F0 = F6 + F0 * -0.07_f;
    process_sleep(1, 0x0044D810u, 2);
}
/* What can be heard while they break. The script he follows has the pictures. */
#define BLOWS_HEARD 0x0044D920u
PORT(0044d920) {
    static const struct { uint8_t sound, second_sound, voice, shake, frames; } blows[] = {
        {28, 0, 0, 7, 33}, {50, 0, 2, 7, 38}, {51, 0, 3, 7, 38}, {28, 43, 1, 7, 30}, {50, 0, 8, 7, 29}, {51, 0, 3, 0, 30}};
    uint32_t step = step_now();
    if (!step) {
        keep_two();
        R0 = 8;
        first_speaks();
        if (!LEAVE) process_sleep(3, BLOWS_HEARD, 1);
        return;
    }
    if (step > 6) {
        R0 = step == 7 ? 41 : 42;
        scene_sound();
        if (LEAVE) return;
        if (step == 7) process_sleep(25, BLOWS_HEARD, 8);
        else ends();
        return;
    }
    R0 = blows[step - 1].sound;
    scene_sound();
    if (LEAVE) return;
    if (blows[step - 1].second_sound) {
        R0 = blows[step - 1].second_sound;
        scene_sound();
        if (LEAVE) return;
    }
    if (blows[step - 1].voice) {
        R0 = blows[step - 1].voice;
        first_speaks();
        if (LEAVE) return;
    }
    if (blows[step - 1].shake) shake(R4 = blows[step - 1].shake);
    process_sleep(blows[step - 1].frames, BLOWS_HEARD, step + 1);
}

/* ---- he bursts ------------------------------------------------------------------------------------------------------------ */

PORT(0044dde0) {
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        process_sleep(88, 0x0044DDE0u, 1);
        return;
    }
    process_start_as_this(0x0044DEB0u);
    process_start_as_this(0x0044E0E0u);
    process_start_as_this(0x0044E1B0u);
    process_start_as_this(0x0044E270u);
    if (LEAVE) return;
    process_start_as_this(0x0044EA10u);
    process_start_as_this(0x0044EB50u);
    ends();
}
static const struct vector *place_of_part(void) {  /* number R0 of AR6 */
    motion_with(R0);
    return &MOTION(AR1)->place;
}
PORT(0044deb0) {                            /* a flash at each part of a list, four times */
    enum { WHERE = REF(0x004E4B48u) };
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        if (!places()) return;
        AR4 = 3;
        AR5 = WHERE;
    } else {
        AR5++;
    }
    R0 = *VIEW(uint32_t, AR5);
    if (!R0) {
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
        AR5 = WHERE;
    }
    ref ar6 = AR6;
    if (!object_from_script(REF(0x004E4B80u))) {
        if (LEAVE) return;
        AR6 = ar6;
        ends();
        return;
    }
    AR6 = ar6;
    object_show(drawn_fe0c, AR0);
    R0 = *VIEW(uint32_t, AR5);
    goes_to(AR0, place_of_part());
    glow_add(0x404000);
    glow_from(AR0);
    OBJECT(AR0)->kind = 145;
    OBJECT(AR0)->angles.z = F0 = random_float(full_turn);
    process_sleep(1, 0x0044DEB0u, 1);
}
PORT(0044e0e0) {
    switch (step_now()) {
    case 0: process_sleep(2, 0x0044E0E0u, 1); return;
    case 1:
        shake(R4 = 8);
        process_start_as_this(0x00473000u);
        process_sleep(6, 0x0044E0E0u, 2);
        return;
    default:
        process_start_as_this(0x00473000u);
        OBJECT(AR6)->flags = R0 = OBJECT(AR6)->flags | HIDDEN;
        ends();
    }
}
PORT(0044e1b0) {
    uint32_t step = step_now();
    R0 = step ? 28 : 21;
    scene_sound();
    if (LEAVE) return;
    if (step < 2) process_sleep(15, 0x0044E1B0u, step + 1);
    else ends();
}
PORT(0044e270) {
    switch (step_now()) {
    case 0:
        keep_two();
        AR6 = SELF->local[FIRST];
        process_start_as_this(0x004745D0u);
        process_start_as_this(0x0044E8E0u);
        if (places()) process_sleep(10, 0x0044E270u, 1);
        return;
    case 1:
        process_start_as_this(0x0044E370u);
        process_sleep(5, 0x0044E270u, 2);
        return;
    default:
        process_start_as_this(0x0044E570u);
        ends();
    }
}

/* Pieces fly from him in all directions, and leave pools where they fall. */
static void flies_out(void) {
    struct object *it = OBJECT(AR0);
    it->kind = PIECE_FALLS;
    it->spin.x = random_around(0.13_f);
    it->spin.y = random_around(0.13_f);
    it->spin.z = random_around(0.13_f);
    F2 = random_float(full_turn);
    sine_and_cosine();
    F2 = F0 * 0.17_f;
    F1 = F1 * 0.17_f;
    F0 = random_float(0.7_f) + 0.3_f;
    F2 = F2 * F0;
    F1 = F0 * F1;
    it->velocity.x = F2;
    it->velocity.z = F1;
    it->velocity.y = F0 = -(random_float(0.07_f) + 0.11_f);
}
PORT(0044e740) { flies_out(); }
PORT(0044e370) {                           /* a list: for each part how far it is shifted, and -1 for a pause */
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        AR5 = REF(0x004E4BB8u);
    } else {
        AR5 += 2;
    }
    while ((R2 = *VIEW(uint32_t, AR5))) {
        if ((int32_t)R2 <= 0) {
            process_sleep(3, 0x0044E370u, 1);
            return;
        }
        AR0 = part_with(AR6, R0 = R2);
        AR1 = VIEW(struct part, AR0)->mesh;
        object_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        object_show_world(AR0);
        if (LEAVE) return;
        AR2 = OBJECT(AR0)->parts;
        PART(AR2)->position = vector{0.0_f, *VIEW(fixed, AR5 + 1), 0.0_f};
        R0 = *VIEW(uint32_t, AR5);
        goes_to(AR0, place_of_part());
        flies_out();
        AR5 += 2;
    }
    ends();
}
PORT(0044e570) {                           /* and models from another list, all from his neck */
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        if (!places()) return;
        AR4 = 16;
    } else {
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    AR5 = REF(0x00540338u);
    while ((R0 = *VIEW(uint32_t, AR5++))) {
        AR1 = R0;
        object_from_model();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        object_show_world(AR0);
        if (LEAVE) return;
        R0 = NECK;
        goes_to(AR0, place_of_part());
        flies_out();
    }
    process_sleep(6, 0x0044E570u, 1);
}
PORT(0044e8e0) {
    if (!step_now()) process_start_as_this(0x0043E690u);       /* they fall, and drip (second_fatalities.cpp) */
    AR0 = 0;
    for (;;) {
        R0 = PIECE_FALLS;
        next_in_world();
        if (FLAGS & ZERO) break;
        const struct object *it = OBJECT(AR0);
        F0 = it->position.y;
        if (0.0_f > F0) {
            continue;
        }
        R0 = (uint32_t)it->position.x.bits;
        R1 = (uint32_t)it->position.z.bits;
        uint32_t x = R0, z = R1;
        object_free(AR0);
        R1 = z;
        R0 = x;
        flat_pool();
        if (LEAVE) return;
        AR0 = 0;
    }
    process_sleep(1, 0x0044E8E0u, 1);
}
static void neck_bursts(void) {
    AR6 = SELF->local[FIRST];
    if (!places()) return;
    motion_with(R0 = NECK);
    AR1 += offsetof(struct motion, place) / 4;
    R1 = REF(0x004EA6B8u);
    bursts_at(BURSTS);
}
PORT(0044eae0) { neck_bursts(); }
PORT(0044ea10) {
    uint32_t step = step_now();
    if (!step) keep_two();
    neck_bursts();
    if (LEAVE) return;
    if (step < 2) process_sleep(15, 0x0044EA10u, step + 1);
    else ends();
}

/* His head and two others go for the camera. What hits it falls off and leaves blood on it. */
PORT(0044eb50) {
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        process_start_as_this(0x0044EF40u);
        if (!places()) return;
        AR4 = REF(0x004E4CB8u);
    }
    int made = 0;
    R0 = *VIEW(uint32_t, AR4);
    if (R0) {
        AR0 = part_with(AR6, R0);
        AR1 = VIEW(struct part, AR0)->mesh;
        R0 = *VIEW(uint32_t, AR4);
        int head = R0 == HEAD;
        port_call(head ? 0x00407030u : 0x00407400u);        /* from a model or from a mesh */
        if (LEAVE) return;
        made = !(FLAGS & ZERO);
        if (made && head) {
            stack_push(AR0);
            stack_push(AR4);
            stack_push(AR6);
            AR4 = AR6;
            AR6 = AR0;
            neck_of();
            AR6 = stack_pop();
            AR4 = stack_pop();
            AR0 = stack_pop();
            made = !(FLAGS & ZERO);
        }
    }
    if (!made) {
        ends();
        return;
    }
    R0 = *VIEW(uint32_t, AR4);
    goes_to(AR0, place_of_part());
    AR1 = OBJECT(AR0)->parts;
    PART(AR1)->position.y = *VIEW(fixed, AR4 + 1);
    OBJECT(AR0)->kind = R0 = TO_CAMERA;
    object_show_world(AR0);
    if (LEAVE) return;
    ref ar6 = AR6;
    AR6 = AR0;
    AR1 = the_camera + offsetof(struct object, position) / 4;
    F1 = 0.17_f;
    F2 = 0.001_f;
    thrown_to();
    AR6 = ar6;
    F2 = 0.13_f;
    AR0 += offsetof(struct object, spin) / 4;
    vector_about();
    AR0 -= offsetof(struct object, spin) / 4;
    F2 = 0.006_f;
    AR0 += offsetof(struct object, velocity) / 4;
    vector_about();
    AR0 -= offsetof(struct object, velocity) / 4;
    AR4 += 2;
    process_sleep(5, 0x0044EB50u, 1);
}
static void falls_on(void) {                       /* the object AR0 */
    struct object *it = OBJECT(AR0);
    it->velocity.y = F0 = it->velocity.y + it->fall;
}
static void at_camera(void);
static void at_camera_again(void) {
    if (step_now()) at_camera();
    else process_sleep(1, 0x0044EF00u, 1);
}
static void at_camera(void) {
    for (AR0 = 0;;) {
        R0 = TO_CAMERA;
        next_in_world();
        if (FLAGS & ZERO) break;
        falls_on();
        AR2 = AR0 + offsetof(struct object, position) / 4;
        depth_of_place();
        if (-1.2_f > F0) {
            continue;
        }
        struct object *it = OBJECT(AR0);
        it->kind = HAS_HIT;
        it->fall = 0.007_f;
        R0 = (uint32_t)it->position.x.bits;
        R1 = (uint32_t)it->position.y.bits;
        R2 = (uint32_t)it->position.z.bits;
        blood_picture();
        if (LEAVE) return;
        R0 = 23;
        scene_sound();
        if (LEAVE) return;
        it->velocity.x = it->velocity.x * -0.2_f;
        it->velocity.z = it->velocity.z * -0.2_f;
        it->velocity.y = F0 = it->velocity.y * 0.4_f;
        spin_times(-0.9_f);
    }
    for (AR0 = 0;;) {
        R0 = HAS_HIT;
        next_in_world();
        if (FLAGS & ZERO) break;
        falls_on();
    }
    for (AR0 = 0;;) {
        R0 = HAS_HIT;
        next_in_world();
        if (FLAGS & ZERO) break;
        F0 = OBJECT(AR0)->position.y;
        if (0.0_f > F0) {
            continue;
        }
        object_free(AR0);
        AR0 = 0;
    }
    at_camera_again();
}
PORT(0044ef00) { at_camera_again(); }
PORT(0044ef40) { at_camera(); }
