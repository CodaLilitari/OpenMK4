/* The second fatality of Shinnok: he goes into the ground, and a hand of bones comes out of it. What it shares with the
 * others is in second_fatalities.cpp and scenes.cpp, and seconds1.cpp says how a scene is made.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3 };                       /* parts */
enum { THE_HAND = 145, HIS_HEAD = 146, SHAFT = 147 };      /* kinds of objects. The shaft is the light it comes up in */

/* ---- the camera --------------------------------------------------------------------------------------------------------- */

static void looks_towards(void) {             /* AR4 goes to (R3, R4) as seen from the winner, R5 high, in AR2 frames */
    AR0 = AR5;
    place_from();
    if (LEAVE) return;
    AR4 = look_at;
    struct object *it = OBJECT(AR4);
    F3 = F3 - it->position.x;
    F4 = F4 - it->position.z;
    F5 = F5 - it->position.y;
    F0 = fixed_of((int32_t)AR2);
    inverse_of(F0);
    F3 = F3 * F0;
    F4 = F4 * F0;
    F5 = F0 * F5;
    it->velocity = vector{F3, F5, F4};
}
PORT(004572c0) { looks_towards(); }
static void looks_there(void) {               /* the same for process_call */
    if (step_now()) {
        OBJECT(AR4)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        process_return();
        return;
    }
    looks_towards();
    if (!LEAVE) process_sleep(AR2, 0x00457230u, 1);
}
PORT(00457230) { looks_there(); }
#define SEES_HAND 0x00456BF0u
PORT(00456bf0) {
    static const struct { fixed side, ahead, height; uint32_t frames; } views[] = {
        {}, {0.5_f, 0.0_f, -0.4_f, 60}, {0.5_f, 2.0_f, -1.9_f, 40}, {}, {0.5_f, 0.0_f, -2.0_f, 51}, {}, {},
        {0.5_f, 0.0_f, -0.5_f, 120}, {0.0_f, 0.0_f, -2.0_f, 120}, {0.0_f, 0.0_f, -1.3_f, 50}};
    uint32_t step = step_now();
    switch (step) {
    case 0:
        director_begins();
        arrow_between();
        if (LEAVE) return;
        arrow_goes(0.5_f, -1.4_f);
        process_start_as_this(0x00457020u);
        process_sleep(40, SEES_HAND, 1);
        return;
    case 3: process_sleep(20, SEES_HAND, 4); return;
    case 5: process_sleep(171, SEES_HAND, 6); return;
    case 6:
        OBJECT(AR4)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        AR0 = AR5;
        F3 = 1.0_f;
        F4 = 0.0_f;
        place_from();
        if (LEAVE) return;
        OBJECT(AR4)->position = vector{F3, F0 = -1.7_f, F4};
        process_sleep(40, SEES_HAND, 7);
        return;
    default:
        if (step > 9) {
            ends();
            return;
        }
        F3 = views[step].side;
        F4 = views[step].ahead;
        F5 = views[step].height;
        AR2 = views[step].frames;
        process_call(looks_there, SEES_HAND, step + 1);
    }
}
PORT(00457020) {
    switch (step_now()) {
    case 0: camera_along(REF(0x004E62A8u), 0.016_f, 0x00457020u, 1); return;
    case 1: camera_along(REF(0x004E62E0u), 0.08_f, 0x00457020u, 2); return;
    case 2: process_sleep(140, 0x00457020u, 3); return;
    case 3: camera_along(REF(0x004E6360u), 0.02_f, 0x00457020u, 4); return;
    default: ends();
    }
}

/* ---- Shinnok himself ---------------------------------------------------------------------------------------------------- */

PORT(00455050) {
    if (!step_now()) {
        process_start_as_this(SEES_HAND);
        process_start_as_this(0x00455940u);
        hangings_rise();
        if (LEAVE) return;
        F6 = 1.4_f;
        AR6 = AR5;
        comes_near();
        process_sleep(16, 0x00455050u, 1);
        return;
    }
    hangings_back();
    if (LEAVE) return;
    process_start_as_this(0x00455720u);
    director_again();
    process_start_as_this(0x00455520u);
    R0 = 92;
    scene_sound();
    if (LEAVE) return;
    AR6 = AR5;
    do_script(0x004E5ED8u);
}
static void winner_gone(uint32_t then) {
    OBJECT(AR5)->flags = R0 = OBJECT(AR5)->flags | HIDDEN;
    do_script(then);
}
PORT(00455160) { winner_gone(0x004E5EE8u); }
PORT(00455380) { winner_gone(0x004E5FC0u); }
static void comes_back(void) {
    process_start_as_this(0x00455520u);
    do_script(0x004E5EF8u);
}
PORT(004551e0) { comes_back(); }
PORT(00455190) {
    if (step_now()) comes_back();
    else process_sleep(565, 0x00455190u, 1);
}
PORT(00455200) {                            /* he leaps out of the ground */
    struct object *he = OBJECT(AR6);
    he->frame = 19;
    he->flags &= ~(uint32_t)HIDDEN;
    he->fall = 0.01_f;
    he->velocity.y = F0 = -0.15_f;
    process_start_as_this(0x004554B0u);
    process_start_as_this(0x004553C0u);
    do_script(0x004E5F08u);
}
PORT(00455280) {
    if (step_now()) {
        do_script(0x004E5F18u);
        return;
    }
    AR4 = REF(0x004FF230u);
    F6 = 0.05_f;
    process_call(changes_on_ground_by, 0x00455280u, 1);
}
PORT(004553c0) {                             /* and lands */
    struct object *he = OBJECT(AR6);
    F0 = he->fall;
    if (F0 != 0.0_f) {
        he->velocity.y = F0 = he->velocity.y + he->fall;
        F0 = he->position.y - he->ground;
        if (F0 > 0.0_f) {
            he->velocity.y = 0.0_f;
            he->fall = 0.0_f;
            he->position.y = F0 = he->ground;
        }
    }
    process_sleep(1, 0x004553C0u, 1);
}
PORT(004554b0) {
    if (step_now()) {
        F0 = OBJECT(AR6)->fall;
        if (F0 == 0.0_f) {
            R0 = 71;
            scene_sound();
            if (!LEAVE) ends();
            return;
        }
    }
    process_sleep(1, 0x004554B0u, 1);
}
PORT(00455330) {
    director_again();
    process_start_as_this(0x00455520u);
    R0 = 92;
    scene_sound();
    if (LEAVE) return;
    AR6 = AR5;
    do_script(0x004E5FB0u);
}
PORT(004553b0) {
    process_return();
}
static void spark_at_hand(void) {             /* his right one */
    if (!places()) return;
    ref ar6 = AR6;
    if (!object_from_script(REF(0x004E6158u))) {
        if (!LEAVE) AR6 = ar6;
        return;
    }
    AR6 = ar6;
    object_show(drawn_fe0c, AR0);
    motion_with(R0 = 10);
    OBJECT(AR0)->position = MOTION(AR1)->place;
    OBJECT(AR0)->angles.z = F0 = random_float(full_turn);
}
PORT(004555e0) { spark_at_hand(); }
PORT(00455520) {
    switch (step_now()) {
    case 0: process_sleep(5, 0x00455520u, 1); return;
    case 1:
        R0 = 76;
        scene_sound();
        if (LEAVE) return;
        AR6 = AR5;
        AR4 = 40;
        break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    spark_at_hand();
    if (!LEAVE) process_sleep(1, 0x00455520u, 2);
}

/* ---- the hand ----------------------------------------------------------------------------------------------------------- */

static fixed before_winner(void) {            /* (R3, R4) is 1.4 metres before him */
    AR0 = AR5;
    F3 = 1.4_f;
    F4 = 0.0_f;
    place_from();
    return F3;
}
PORT(00455720) {
    if (!step_now()) {
        director_begins();
        process_sleep(65, 0x00455720u, 1);
        return;
    }
    AR1 = REF(0x0050B3B4u);
    object_from_model_numbered();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        ends();
        return;
    }
    AR6 = AR0;
    object_draw_solid();
    object_show_world(AR0);
    if (LEAVE) return;
    process_start_as_this(0x00456500u);
    before_winner();
    if (LEAVE) return;
    struct object *hand = OBJECT(AR6);
    const struct object *winner = OBJECT(AR5);
    hand->position = vector{F3, winner->ground, F4};
    hand->kind = THE_HAND;
    hand->angles.y = winner->angles.y;
    R1 = winner->flags & MIRRORED;
    hand->flags = R0 = (hand->flags & ~(uint32_t)MIRRORED) | R1 | 0x81000;
    hand->light = effect_light;
    do_script(0x004E5F28u);
}
/* It waits a while, 23 rounds of a script each time. */
static void hand_waits(void) { script(0x004E5F40u); }
PORT(00455910) { hand_waits(); }
PORT(00455900) {
    AR5 = 22;
    hand_waits();
}
PORT(00455920) {
    if ((int32_t)--AR5 >= 0) hand_waits();
    else do_script(0x004E5F50u);
}
/* The light. It is where the line through the hand's first two parts meets the ground. */
static void meets_ground(void) {              /* R1 and R2 */
    if (!places()) return;
    motion_with(R0 = 1);
    AR2 = AR1;
    motion_with(R0 = 2);
    const struct vector *first = &MOTION(AR2)->place, *second = &MOTION(AR1)->place;
    F1 = first->y - second->y;
    F0 = -second->y;
    F3 = divide_of(F0, F1);
    F1 = F3 * (first->x - second->x) + second->x;
    F0 = second->z;
    F2 = F3 * (first->z - second->z) + F0;
}
PORT(004568a0) { meets_ground(); }
PORT(004567a0) {
    if (!step_now()) {
        director_begins();
        AR4 = 500;
    } else {
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
    }
    meets_ground();
    if (LEAVE) return;
    for (AR0 = 0;;) {
        R0 = SHAFT;
        next_in_7174();
        if (FLAGS & ZERO) break;
        OBJECT(AR0)->position.x = F1;
        OBJECT(AR0)->position.z = F2;
    }
    process_sleep(1, 0x004567A0u, 1);
}
static void shaft_made(void) {
    AR1 = REF(0x00509584u);
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    object_show(drawn_fe0c, AR0);
    struct object *shaft = OBJECT(AR0);
    shaft->angles.y = within_turn(OBJECT(AR4)->angles.y + 4.712389_f);
    shaft->kind = SHAFT;
    shaft->position.y = F0 = -0.03_f;
    AR5 = AR0;
    AR6 = AR5;
    AR0 = shaft->parts;
    part_add_motion(AR0);
    motion_set_script(AR1, R0 = REF(0x004E6190u));
    AR0 = AR6;
    object_number_parts(AR0);
}
PORT(00456590) { shaft_made(); }
PORT(00456500) {
    director_begins();
    process_start_as_this(0x004567A0u);
    process_start_as_this(0x00456680u);
    shaft_made();
    if (LEAVE) return;
    glow(0x808080);
    AR0 = OBJECT(AR6)->parts;
    many(2);
    ends();
}
PORT(00456680) {                             /* it hums */
    static const struct { uint8_t sound, frames; } hums[] = {{73, 125}, {74, 189}, {74, 189}, {75, 0}};
    uint32_t step = step_now();
    if (step > 3) step = 3;
    R0 = hums[step].sound;
    scene_sound();
    if (LEAVE) return;
    if (step < 3) process_sleep(hums[step].frames, 0x00456680u, step + 1);
    else ends();
}

/* ---- the one whose head it takes ---------------------------------------------------------------------------------------- */

#define TAKEN 0x00455940u
PORT(00455940) {
    switch (step_now()) {
    case 0:
        director_begins();
        process_sleep(71, TAKEN, 1);
        return;
    case 1:
        process_start_as_this(0x004569E0u);
        process_sleep(100, TAKEN, 2);
        return;
    case 2:
        AR6 = AR4;
        process_call(faces_him, TAKEN, 3);
        return;
    case 3:
        AR4 = REF(0x004FF1D0u);
        process_call(changes_on_ground, TAKEN, 4);
        return;
    default:
        before_winner();
        if (LEAVE) return;
        OBJECT(AR4)->position.x = F3;
        OBJECT(AR4)->position.z = F4;
        AR6 = AR4;
        do_script(0x004E5F60u);
    }
}
PORT(00455b30) {
    ref he = SELF->local[FIRST];
    OBJECT(he)->flags = R0 = OBJECT(he)->flags | 0x1000;
    first_is_no_fighter();
    do_script(0x004E5F70u);
}
static void he_struggles(void) { script(0x004E5F80u); }
PORT(00455bc0) { he_struggles(); }
PORT(00455bb0) {
    AR5 = 22;
    he_struggles();
}
PORT(00455bd0) {
    if ((int32_t)--AR5 >= 0) he_struggles();
    else do_script(0x004E5F90u);
}
PORT(00455bf0) {
    OBJECT(AR6)->frame = (int32_t)(R0 = 139);
    sound_1_or_2();
    if (!LEAVE) falls_down(5, 0x004E5FA0u);
}
#define CRUSHES 0x004569E0u
PORT(004569e0) {                             /* what can be heard: a list of sounds, each with the frames until the next */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        director_begins();
        process_sleep(115, CRUSHES, 1);
        return;
    case 1:
        R0 = 11;
        first_speaks();
        if (LEAVE) return;
        AR6 = REF(0x004E61F0u);
        break;
    case 2: break;
    case 3:
        R0 = 43;
        scene_sound();
        if (!LEAVE) process_sleep(3, CRUSHES, 4);
        return;
    case 4:
        R0 = 42;
        scene_sound();
        if (!LEAVE) process_sleep(4, CRUSHES, 5);
        return;
    default:
        R0 = 43;
        scene_sound();
        if (!LEAVE) ends();
        return;
    }
    R0 = *VIEW(uint32_t, AR6++);
    if (R0) {
        scene_sound();
        if (LEAVE) return;
        AR2 = *VIEW(uint32_t, AR6++);
        process_sleep(AR2, CRUSHES, 2);
        return;
    }
    director_again();
    process_start_as_this(0x00455C40u);
    R0 = 70;
    scene_sound();
    if (!LEAVE) process_sleep(5, CRUSHES, 3);
}

/* The head flies off, and bounces. */
PORT(00455c40) {
    director_begins();
    AR6 = AR4;
    process_start_as_this(0x00456240u);
    process_start_as_this(0x00455EF0u);
    if (LEAVE || !places()) return;
    part_hides_with(HEAD);
    part_and_motion_with(R0 = HEAD);
    ref motion = AR1;
    AR1 = VIEW(struct part, AR0)->mesh;
    object_from_model();
    if (LEAVE) return;
    AR1 = motion;
    if (FLAGS & ZERO) {
        ends();
        return;
    }
    object_show_world(AR0);
    if (LEAVE) return;
    OBJECT(AR0)->angles.x = OBJECT(AR6)->angles.x; /* three times in the original, which will have meant all three (guess) */
    R1 = OBJECT(AR6)->flags & MIRRORED;
    OBJECT(AR0)->flags = R0 = (OBJECT(AR0)->flags & ~(uint32_t)MIRRORED) | R1;
    AR6 = AR0;
    neck_of();
    AR0 = OBJECT(AR6)->parts;
    PART(AR0)->position.y = 0.0_f;
    struct object *head = OBJECT(AR6);
    head->position = MOTION(AR1)->place;
    head->kind = HIS_HEAD;
    head->fall = 0.008_f;
    head->velocity.y = -0.205_f;
    head->spin = vector{0.4_f, -0.18_f, -0.7_f};
    F0 = -0.7_f;
    director_again();
    AR0 = AR5;
    F3 = 0.0037_f;
    F4 = -0.012_f;
    place_from();
    if (LEAVE) return;
    F3 = F3 - OBJECT(AR0)->position.x;
    F4 = F4 - OBJECT(AR0)->position.z;
    head->velocity.x = F3;
    head->velocity.z = F4;
    ends();
}
PORT(00456240) {
    step_now();
    for (AR0 = 0;;) {
        R0 = HIS_HEAD;
        next_in_world();
        if (FLAGS & ZERO) break;
        struct object *head = OBJECT(AR0);
        F1 = head->fall;
        if (F1 == 0.0_f) {
            continue;
        }
        head->velocity.y = F1 = head->velocity.y + head->fall;
        int above = 0.0_f > F1;
        if (!above) {
            F0 = head->position.y;
            above = 0.0_f > F0;
        }
        if (above) {
            drips_often();
            if (LEAVE) return;
            continue;
        }
        head->position.y = F0 = 0.0_f;
        if (F1 > 0.05_f) {
            head->velocity.y = F1 = -0.45_f * F1;
            sound_66_to_69();
            if (LEAVE) return;
            stack_push(AR0);
            shake(R4 = 7);
            AR0 = stack_pop();
            head->velocity.x = head->velocity.x * 0.8_f;
            head->velocity.z = head->velocity.z * 0.8_f;
            head->spin.x = -head->spin.x;
            head->spin.y = head->spin.y * -0.9_f;
            head->spin.z = F0 = head->spin.z * -1.1_f;
            continue;
        }
        head->velocity = head->spin = vector{0.0_f, 0.0_f, 0.0_f};
        head->fall = 0.0_f;
        head->position.y = -0.08_f;
        R0 = 23;
        scene_sound();
        if (LEAVE) return;
        R0 = (uint32_t)head->position.x.bits;
        R1 = (uint32_t)head->position.z.bits;
        flat_pool();
        if (LEAVE) return;
    }
    process_sleep(1, 0x00456240u, 1);
}

/* His neck bleeds, and his hands. */
static void neck_fast(void) {
    if (!places()) return;
    R3 = HEAD;
    R0 = NECK;
    drop_fast_between();
}
PORT(00456170) { neck_fast(); }
static void drops_from(uint32_t part) {
    R0 = part;
    stack_push(R0);
    if (!places()) return;
    R0 = stack_pop();
    R3 = HEAD;
    drop_between();
}
PORT(004561e0) {
    stack_push(R0);
    if (!places()) return;
    R0 = stack_pop();
    R3 = HEAD;
    drop_between();
}
PORT(004561b0) { drops_from(NECK); }
PORT(004561c0) { drops_from(9); }
PORT(004561d0) { drops_from(10); }
#define ALL_BLEEDS 0x00455EF0u
PORT(00455ef0) {
    uint32_t step = step_now(), next = step + 1;
    switch (step) {
    case 0:
        director_begins();
        process_start_as_this(0x004745D0u);
        AR6 = AR4;
        AR4 = 10;
        break;
    case 1:
        not_busy();
        if (FLAGS & ZERO) {
            drops_from(9);
            if (LEAVE) return;
            drops_from(10);
        }
        break;
    case 2:
        if ((int32_t)--AR4 >= 0) {
            step = 0;
            next = 1;
            break;
        }
        AR4 = 60;
        step = 7;
        break;
    case 3:
    case 4:
        drops_from(NECK);
        next = 5;
        break;
    case 5: neck_fast(); break;
    case 6: drops_from(10); break;
    default:
        if ((int32_t)--AR4 < 0) {
            ends();
            return;
        }
        step = 7;
    }
    if (LEAVE) return;
    if (!step) {
        drops_from(NECK);
        if (LEAVE) return;
        not_busy();
        if (FLAGS & ZERO) neck_fast();
    } else if (step == 7) {
        not_busy();
        next = 3;
        if (FLAGS & ZERO) {
            drops_from(9);
            next = 4;
        }
    }
    if (!LEAVE) process_sleep(1, ALL_BLEEDS, next);
}
