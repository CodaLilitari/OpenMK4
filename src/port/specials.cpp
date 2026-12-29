/* The characters' special moves that strike: those that do_move finds in the list with bit 4.
 *
 * Each character has two to five moves in this list or in the one with bit 2, whose missiles are in shots.cpp. Here he is
 * his own missile: he slides, spins or flies at the opponent. If the opponent blocks, he bounces off.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "roster.h"

/* ---- what several of them do --------------------------------------------------------------------------------------- */

/* A move that a script has the rest of. */
static void move_script(uint32_t what, uint32_t script) {
    doing(what);
    do_script(script);
}
static void script(uint32_t address) { do_script(address); }

/* What the end of such a script comes back to. */
static void lands_and_over(uint32_t routine) {
    if (step_now()) move_over();
    else process_call(landing, routine, 1);
}
static void arm_back_and_over(uint32_t routine) {
    if (step_now()) move_over();
    else process_call(play_back, routine, 1);
}

/* The stick moves him a little to its side meanwhile. F7 is how much. */
void steered(void) {
    F6 = 0.0_f;
    test_left_held();
    if (FLAGS & CARRY) F6 = -0.1_f;
    test_right_held();
    if (FLAGS & CARRY) F6 = 0.1_f;
    F6 = F7 * F6;
    go_right(F0 = F6);
}
PORT(00496d70) { steered(); }

/* For R5 frames he only gets slower (for process_call). */
void slows_down(void) {
    if (step_now()) {
        if (!--R5) {
            process_return();
            return;
        }
    }
    doing(0x100F);
    speed_up(F0 = 0.9_f);
    process_sleep(1, 0x004960D0u, 1);
}
PORT(004960d0) { slows_down(); }
#define SLOWER 0x0047BFA0u                          /* a hook */
PORT(0047bfa0) { speed_up(F0 = 0.9_f); }

/* Until he is higher than R4, or lower (for process_call). */
void until_higher(void) {
    if (step_now()) {
        F0 = OBJECT(AR6)->position.y;
        if (!(F0 > F4)) {
            process_return();
            return;
        }
    }
    process_sleep(1, 0x00480AB0u, 1);
}
PORT(00480ab0) { until_higher(); }
void until_lower(void) {
    if (step_now()) {
        F0 = OBJECT(AR6)->position.y;
        if (!(F4 > F0)) {
            process_return();
            return;
        }
    }
    process_sleep(1, 0x00480B10u, 1);
}
PORT(00480b10) { until_lower(); }

/* Where the opponent is: F0 and F1. And to the far side of a place, if the arena has room there. */
void opponent_place(void) {
    AR0 = SELF->opponent;
    F0 = OBJECT(AR0)->position.x;
    F1 = OBJECT(AR0)->position.z;
}
PORT(00480d10) { opponent_place(); }
static void appear_behind(void) {
    fixed x = F0, z = F1;
    direction_to_opponent();
    F0 = x = F4 + x;
    F1 = z = F5 + z;
    F2 = F4 + x;
    F3 = F5 + z;
    F2 = F2 * F2;
    F3 = F3 * F3 + F2;
    F2 = 5.0_f * 5.0_f;
    int room = F2 > F3;
    if (room) {
        F2 = x * x;
        F3 = z * z + F2;
        F2 = edge - 20.0_f;
        room = F2 > F3;
    }
    if (!room) {
        F0 = F0 - F4;
        F1 = F1 - F5;
        F0 = F0 - F4;
        F1 = F1 - F5;
    }
    OBJECT(AR6)->position.x = F0;
    OBJECT(AR6)->position.z = F1;
}
PORT(00480b70) { appear_behind(); }

/* He is blocked, and thrown back in a wide arc. */
static void tumbles(void) {
    show_last_picture(SOMERSAULT);
    F7 = OBJECT(AR6)->spin.x = -0.3_f;
    shift_height(F0 = 0.2_f);
    set_hook_at(0x004EB4B8u /* 00470830 */);
}
PORT(0047dbb0) { tumbles(); }
static void on_his_feet_script(uint32_t address) {
    object_stop_turning(AR6);
    look_straight();
    face_opponent();
    do_script(address);
}
static void until_nearly_down(uint32_t then) {
    F6 = -2.5_f;
    stack_push(then);
    wait_for_height();
}
static void falls(uint32_t then) { stack_push(then); wait_to_fall(); }
static void both_apart(fixed speed) {
    doing(0x1011);
    may_touch = R0 = 5;
    F0 = speed;
    F1 = 0.0_f;
    before_opponent();
}
static void bounce(void) { tumbles(); falls(0x0047FFA0u); }
PORT(0047ff70) { bounce(); }
PORT(0047ffa0) { until_nearly_down(0x0047FFD0u); }
PORT(0047ffd0) { on_his_feet_script(0x004EB800u); }
PORT(00480010) { lands_and_over(0x00480010u); }
static void bounce_off_low(void) {
    both_apart(0.5_f);
    if (LEAVE) return;
    leap(-0.01_f, -0.1_f, 0.007_f);
    bounce();
}
void bounce_off(void) {
    both_apart(0.5_f);
    if (LEAVE) return;
    leap(-0.01_f, -0.13_f, 0.007_f);
    bounce();
}
PORT(0047feb0) { bounce_off_low(); }
PORT(0047ff10) { bounce_off(); }

static void slower_ahead(void) { F0 = OBJECT(AR6)->velocity.x = OBJECT(AR6)->velocity.x * 0.6_f; }
void bounce_off_far(void) {
    doing(0x1010);
    clear_hook();
    may_touch = R0 = 5;
    F0 = 0.5_f;
    F1 = 0.0_f;
    before_opponent();
    if (LEAVE) return;
    leap(-0.05_f, -0.14_f, 0.0055_f);
    R0 = moves_like(SELF->character);
    if (R0 == REIKO) slower_ahead();
    if (R0 == CAGE) slower_ahead();
    if (R0 == JAREK) slower_ahead();
    if (R0 == TANYA) slower_ahead();
    tumbles();
    falls(0x0047DAC0u);
}
PORT(0047d990) { bounce_off_far(); }
PORT(0047dac0) { until_nearly_down(0x0047DAF0u); }
PORT(0047daf0) { on_his_feet_script(0x004EB4A0u); }
PORT(0047db30) { lands_and_over(0x0047DB30u); }

/* A blow that shakes both of them: a push on the opponent, four frames each way (for process_call). */
static void jolt(uint32_t routine, fixed up) {
    switch (step_now()) {
    case 0:
        F0 = 0.3_f;
        F1 = up;
        opponent_in_front();
        put_velocity_aside();
        process_sleep(4, routine, 1);
        break;
    case 1:
        take_velocity_back();
        speed_up(F0 = 0.9_f);
        process_sleep(4, routine, 2);
        break;
    default:
        R5 = 17;
        frame_go(17);
        if (!LEAVE) process_return();
    }
}

/* ---- Scorpion: gone on one side, and there from the other (40000) ------------------------------------------------------ */

PORT(0047fce0) {
    R0 = SELF->spare[6] = 1028;
    doing(521);
    face_away();
    state_set(0x40);
    do_script(0x004EB798u);
}
/* While he flies off, a hook waits until he is far enough out, or stands still, and puts him on the other side of the
 * opponent, from where he flies on towards him. */
static void to_place_near(void) {             /* F1 steps from the opponent, or right to him if that is outside */
    F4 = F4 * F1;
    F5 = F5 * F1;
    AR0 = SELF->opponent;
    F0 = OBJECT(AR0)->position.x;
    F1 = OBJECT(AR0)->position.z;
    F0 = F4 + F0;
    F1 = F5 + F1;
    OBJECT(AR6)->position.x = F0;
    OBJECT(AR6)->position.z = F1;
    F2 = F0 * F0;
    F3 = F1 * F1 + F2;
    F2 = edge;
    if (F3 > F2) {
        AR0 = SELF->opponent;
        F0 = OBJECT(AR0)->position.x;
        F1 = OBJECT(AR0)->position.z;
        OBJECT(AR6)->position.x = F0;
        OBJECT(AR6)->position.z = F1;
    }
    show_last();
    if (LEAVE) return;
    go_towards(F0 = -0.15_f);
    AR7 = stack_pop();
    clear_hook();
}
PORT(00480230) { to_place_near(); }
static void to_other_side(void) {
    stack_push(AR7);
    AR7 = AR6 == fighter_2 ? fighter_2_process : fighter_1_process;
    direction_to_opponent();
    fixed far = F0 = apart;
    F1 = 2.4_f;
    if (!(far > 4.0_f)) {
        F0 = far - 4.0_f;
        if (0.0_f > F0) F0 = -F0;
        F1 = F0 + 2.4_f;
    }
    to_place_near();
}
PORT(00480190) { to_other_side(); }
PORT(00480090) {
    AR0 = AR6;
    off_centre(AR0);
    if (!(F0 > 0.35_f)) {
        AR0 = REF(0x005386F4u);
        AR1 = REF(0x00533C84u);
        if (AR6 != fighter_1) AR0 = REF(0x00533C84u);
        F0 = *VIEW(fixed, AR0);
        F1 = edge - 5.0_f;
        if (!(F0 > F1)) {
            F0 = apart;
            F1 = fixed{0x5E667};                /* 5.9 and a little */
            if (F1 > F0) {
                F0 = OBJECT(AR6)->velocity.x;
                F1 = OBJECT(AR6)->velocity.z + F0;
                if (F1 != 0.0_f) {
                    AR0 = OBJECT(AR6)->animation;
                    R0 = (uint32_t)OBJECT(AR6)->frame;
                    if ((int32_t)R0 <= VIEW(struct animation, AR0)->count) frame_play();
                    return;
                }
            }
        }
    }
    to_other_side();
}
#define FLIES_ON 0x0047FD40u
PORT(0047fd40) {
    if (!step_now()) {
        happens_now(1);
        process_sleep(1, FLIES_ON, 1);
        return;
    }
    R0 = OBJECT(AR6)->hook;
    if (R0) {
        process_sleep(1, FLIES_ON, 1);
        return;
    }
    face_opponent();
    tries_from_air(0x004EB7C8u);
}
PORT(0047fde0) {                           /* he has hit */
    if (!step_now()) {
        state_clear(0x40);
        if (R7 == 1) {
            bounce_off();
            return;
        }
        fighter_stop(AR6);
        process_sleep(6, 0x0047FDE0u, 1);
        return;
    }
    F0 = OBJECT(AR6)->fall = 0.1_f;
    stack_push(0x0047FE90u);
    wait_to_land();
}
PORT(0047fe90) { face_opponent(); move_over(); }

/* ---- Sub-Zero: a copy of himself made of ice (40001), and a slide (40002) ------------------------------------------------- */

enum { ICE = REF(0x0050985Cu), ICE_CLONE = 115 };        /* its model, and its kind */
#define LEAPS_BACK 0x0047F720u
static void leaps_back(void) {
    switch (step_now()) {
    case 0:
        leap(-0.09_f, -0.16_f, 0.01_f);
        play_from_list(SOUNDS_2, 10);
        if (LEAVE) return;
        play_from_list(SOUNDS_4, 6);
        if (LEAVE) return;
        animation_waits(SOMERSAULT);
        R5 = 3;
        process_call(play_from_first_until, LEAPS_BACK, 1);
        break;
    case 1:
        F7 = OBJECT(AR6)->spin.x = -0.38_f;
        shift_height(F0 = 0.2_f);
        process_call(play_from_here, LEAPS_BACK, 2);
        break;
    default:
        falls(0x0047F8D0u);
    }
}
PORT(0047f720) { leaps_back(); }
PORT(0047f8d0) {
    if (step_now()) {
        stack_push(0x0047F9A0u);
        wait_to_land();
        return;
    }
    object_stop_turning(AR6);
    look_straight();
    face_opponent();
    process_call(play_back, 0x0047F8D0u, 1);
}
PORT(0047f9a0) { lands_and_over(0x0047F9A0u); }
PORT(0047f520) {
    happens_now(6);
    doing(1030);
    F0 = apart;
    if (!(1.0_f > F0)) {
        doing(1029);
        AR1 = ICE;
        ref me = AR6;
        object_from_model_numbered();
        if (LEAVE) return;
        AR6 = me;
        if (!(FLAGS & ZERO)) {
            object_draw_solid();
            struct object *clone = OBJECT(AR0);
            const struct object *he = VIEW(struct object, AR6);
            AR1 = clone->numbered;
            AR1 = *VIEW(ref, AR1 + 4);
            PART(AR1)->position.y = 0.0_f;
            clone->kind = ICE_CLONE;
            clone->position = he->position;
            clone->angles = he->angles;
            clone->flags = he->flags;
            clone->animation = he->animation;
            clone->frame = he->frame;
            R0 = clone->light = the_camera;
            AR4 = AR0;
            R2 = 69;
            R0 = SELF->id;
            if (R0 != 1) R2 = 70;
            AR2 = 0x0047FA20u;
            process_create(AR2);
            AR0 = AR4;
            if (FLAGS & CARRY) object_free(AR0);
        }
    }
    leaps_back();
}

/* The clone stands there for a while, with a light that goes round it. Whoever touches it freezes. */
enum { TIME_LEFT = 11, LIGHT_ANGLE = 12 };
static void clone_ends(void) {
    object_free_quietly(AR6);
    ref light = AR4;
    if (light) {
        AR0 = light;
        object_free(AR0);
    }
    process_end();
}
PORT(0047fcb0) { clone_ends(); }
#define CLONE 0x0047FC20u
static void clone_goes_on(uint32_t left);
static void clone_waits(void) {
    if (!step_now()) {
        R0 = 5;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) clone_ends();
        else process_sleep(1, CLONE, 1);
        return;
    }
    AR0 = SELF->local[TIME_LEFT] - 1;
    if ((int32_t)AR0 < 0) clone_ends();
    else clone_goes_on(AR0);
}
PORT(0047fc20) { clone_waits(); }
/* A light goes round far away, and gets weaker. On the arcade it began at 36, which is as bright at that distance as 1 is here, and lost no
 * more every time: it was there for as long as the clone. */
static void clone_goes_on(uint32_t left) {
    SELF->local[TIME_LEFT] = left;
    ref light = AR4;
    if (light) {
        F2 = SELF->number[LIGHT_ANGLE] + 1.5_f;
        sine_and_cosine();
        SELF->number[LIGHT_ANGLE] = F2;
        F0 = fixed{F0.bits * 25};
        F1 = fixed{F1.bits * 25};
        OBJECT(light)->position.x = F0;
        OBJECT(light)->position.z = F1;
        OBJECT(light)->brightness = F0 = OBJECT(light)->brightness - (extras.arcade ? fixed{(0.05_f).bits / 36} : 0.05_f);
    }
    clone_waits();
}
PORT(0047fb60) { clone_goes_on(AR0); }
static void clone_shown(void) {
    AR0 = AR6;
    list_append(world_objects, AR0);
    AR0 = 74;
    uint32_t frames = AR0;
    int human = is_human(AR0 = SELF->opponent);
    AR0 = frames;
    if (!human) AR0 = 53;
    clone_goes_on(AR0);
}
PORT(0047fae0) { clone_shown(); }
PORT(0047fa20) {
    ref clone = AR4;
    missile_begins();
    AR6 = clone;
    frame_show();
    if (LEAVE) return;
    AR4 = object_create();
    if (AR4) {
        struct object *light = OBJECT(AR4);
        light->position.y = -25.0_f;
        F0 = 1.0_f;
        light->brightness = 1.0_f;
        OBJECT(AR6)->light = AR4;
    }
    clone_shown();
}

#define SLIDES 0x0047DC90u
static void slide_blocked(void) { script(0x004EB518u); }
static void slide_lands(void) {
    if (R7 == 1) {
        slide_blocked();
        return;
    }
    happens_now(2);
    may_touch = R0 = 15;
    do_script(0x004EB4E0u);
}
static void slide_over(void) { arm_back_and_over(0x0047DE50u); }
PORT(0047df20) { slide_blocked(); }
PORT(0047ded0) { slide_lands(); }
PORT(0047de50) { slide_over(); }
PORT(0047dc50) { R0 = SELF->spare[6] = 1031; doing(516); do_script(0x004EB4C0u); }
PORT(0047dc90) {
    switch (step_now()) {
    case 0:
        R5 = 8;
        process_call(play_from_first_until, SLIDES, 1);
        return;
    case 1:
        frame_go_next();
        if (!LEAVE) process_sleep(1, SLIDES, 2);
        return;
    case 2:
        R0 = 7;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            slide_lands();
            return;
        }
        R5 = 16;
        break;
    default: {
        uint32_t r5 = R5;
        R0 = 7;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            slide_lands();
            return;
        }
        if (!--R5) {
            fighter_stop(AR6);
            slide_over();
            return;
        }
    }
    }
    process_sleep(1, SLIDES, 3);
}

/* ---- Liu Kang: a flying kick (40003), and the bicycle (40004) ------------------------------------------------------------------ */

PORT(0047ee10) { R0 = SELF->spare[6] = 1036; doing(519); do_script(0x004EB690u); }
static void kick_blocked(void) { script(0x004EB700u); }
static void kick_lands(void) {
    if (R7 == 1) kick_blocked();
    else do_script(0x004EB6D0u);
}
PORT(0047ef50) { kick_blocked(); }
PORT(0047ef30) { kick_lands(); }
PORT(0047ef60) { lands_and_over(0x0047EF60u); }

/* Two pictures, and on in the routine that is on top of the arcade's stack. */
static void picture_and_on(void) {
    if (step_now()) {
        port_go_on(AR4);
        return;
    }
    AR4 = stack_pop();
    frame_play();
    if (LEAVE) return;
    may_touch = R0 = 2;
    process_sleep(1, 0x0047EFE0u, 1);
}
PORT(0047efe0) { picture_and_on(); }
#define KICKS 0x0047EE80u
static void next_kick(void) { stack_push(KICKS); picture_and_on(); }
PORT(0047ee60) { next_kick(); }
PORT(0047ee50) { R5 = 6; next_kick(); }
PORT(0047ee80) {
    if (!step_now()) {
        if (--R5) {
            next_kick();
            return;
        }
    } else {
        F0 = OBJECT(AR6)->fall;
        if (F0 == 0.0_f) {
            do_script(0x004EB6B8u);
            return;
        }
    }
    R0 = 12;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    if (FLAGS & CARRY) kick_lands();
    else process_sleep(1, KICKS, 1);
}

/* The bicycle carries the opponent along for a second. */
PORT(0047eb40) { R0 = SELF->spare[6] = 1030; doing(518); do_script(0x004EB5F8u); }
PORT(0047eb80) { tries_from_air(0x004EB640u); }
PORT(0047ed90) { lands_and_over(0x0047ED90u); }
static void bicycle_over(void) { script(0x004EB660u); }
static void bicycle_blocked(void) { script(0x004EB670u); }
PORT(0047ed70) { bicycle_over(); }
PORT(0047ed80) { bicycle_blocked(); }
static void pedal_sound(void) {
    EDIT(struct process, AR1)->spare[3] = 7;
    play_from_list(SOUNDS_1, 41);
}
PORT(00480f10) { pedal_sound(); }
static void pedals(void) {
    frame_run();
    if (LEAVE) return;
    if (FLAGS & ZERO) OBJECT(AR6)->frame = (int32_t)(R0 = 7);
}
PORT(00480ee0) { pedals(); }
PORT(00480f30) {                           /* the hook that keeps his legs going */
    pedals();
    if (LEAVE) return;
    own_process();
    int32_t left = (int32_t)VIEW(struct process, AR1)->spare[3] - 1;
    TESTED = (uint32_t)left;
    R0 = left < 0 ? 1 : (uint32_t)left;
    EDIT(struct process, AR1)->spare[3] = R0;
    if (!left) pedal_sound();
}
#define PEDALS 0x0047EBA0u
PORT(0047eba0) {
    if (!step_now()) {
        if (R7 == 1) {
            bicycle_blocked();
            return;
        }
        doing(518);
        R0 = 20;
        after_finish(0x004E19D8u /* 00431700 */);
        if (LEAVE) return;
        R0 = SELF->spare[3] = 1;
        set_hook_at(0x004EB658u /* 00480F30 */);
        F0 = OBJECT(AR6)->position.y;
        F2 = -1.35_f;
        if (F0 > -1.35_f) F0 = -1.35_f;
        OBJECT(AR6)->position.y = F0;
        speed_up(F0 = 0.5_f);
        F0 = OBJECT(AR6)->velocity.y = 0.0_f;
        OBJECT(AR6)->fall = 0.0_f;
        R4 = 58;
    } else {
        if (!--R4) {
            clear_hook();
            R0 = 81;
            opponent_reacts();
            if (LEAVE) return;
            fighter_stand(AR6);
            empty_whole_run_meter();
            bicycle_over();
            return;
        }
    }
    F0 = 0.9_f;
    F1 = 0.0_f;
    opponent_in_front();
    from_centre_of(AR0);
    F1 = edge;
    if (F0 > F1) fighter_stop(AR6);
    process_sleep(1, PEDALS, 1);
}

/* ---- Sonya and Kitana: up, and down on him in a flight (40005) ---------------------------------------------------------------------- */

#define THEN_LANDS 0x0047E9E0u
void flight_over(void) {
    switch (step_now()) {
    case 0:
        face_opponent();
        F0 = OBJECT(AR6)->fall = 0.005_f;
        R0 = 7;
        AR1 = REF(0x004FEBF4u);
        changes_to_ar1();
        frame_go(R0);
        if (!LEAVE) process_sleep(8, THEN_LANDS, 1);
        return;
    case 1:
        break;
    case 2:
        frame_go_on();
        if (LEAVE) return;
        he_in_air();
        if (!(FLAGS & CARRY)) {
            process_call(landing, THEN_LANDS, 3);
            return;
        }
        break;
    default:
        move_over();
        return;
    }
    process_sleep(1, THEN_LANDS, 2);
}
PORT(0047e9e0) { flight_over(); }
static void has_flown(void) {
    if (step_now()) {
        flight_over();
        return;
    }
    fighter_stop(AR6);
    show_last();
    if (!LEAVE) process_sleep(10, 0x0047E890u, 1);
}
PORT(0047e890) { has_flown(); }
static void flies_past(void) {
    if (!step_now()) {
        R5 = 12;
    } else {
        spark_near();
        if (LEAVE) return;
        uint32_t r5 = R5;
        R0 = 1;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            has_flown();
            return;
        }
        if (!--R5) {
            fighter_stop(AR6);
            flight_over();
            return;
        }
    }
    process_sleep(1, 0x0047E900u, 1);
}
PORT(0047e900) { flies_past(); }
static void flies(void) {
    if (step_now()) {
        spark_near();
        if (LEAVE) return;
        R0 = 1;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            has_flown();
            return;
        }
    }
    frame_play();
    if (LEAVE) return;
    if (FLAGS & CARRY) flies_past();
    else process_sleep(1, 0x0047E7F0u, 1);
}
PORT(0047e7f0) { flies(); }
PORT(0047e6a0) {
    if (!step_now()) {
        R0 = SELF->spare[6] = 1025;
        doing(517);
        play_from_list(SOUNDS_2, 6);
        if (LEAVE) return;
        play_from_list(SOUNDS_4, 12);
        if (LEAVE) return;
        show_first_picture(REF(0x004FEBF4u));
        if (LEAVE) return;
        F0 = OBJECT(AR6)->velocity.y = -0.15_f;
    } else {
        spark_near();
        if (LEAVE) return;
        F0 = OBJECT(AR6)->position.y;
        if (!(F0 > -2.5_f)) {
            fighter_stop(AR6);
            go_towards(F0 = 0.2_f);
            animation_waits(REF(0x004FE228u));
            flies();
            return;
        }
    }
    process_sleep(1, 0x0047E6A0u, 1);
}

/* ---- Sonya: a kick upwards (40006), a grip with the legs (40007), and a cartwheel (40013) ----------------------------------------------- */

PORT(0047e1d0) { R0 = SELF->spare[6] = 1026; doing(513); state_set(0x20); do_script(0x004EB5A8u); }
static void height_and_wait(void) { may_touch = R0 = 3; own_height(); }
PORT(0047e680) { height_and_wait(); }
static void slows_all(void) { speed_up(F4); F0 = OBJECT(AR6)->velocity.y = F4 * OBJECT(AR6)->velocity.y; }
PORT(0047e630) { slows_all(); }
#define UP_KICK_ENDS 0x0047E300u
static void up_kick_ends(void) {
    switch (step_now()) {
    case 0:
        break;
    case 1:
        F0 = OBJECT(AR6)->velocity.y;
        if (0.0_f > F0) {
            break;
        }
        height_and_wait();
        if (F0 > 1.55_f) {
            break;
        }
        animation_hold();
        AR1 = REF(0x004FE0CCu);
        process_call(play_new_back, UP_KICK_ENDS, 2);
        return;
    default:
        move_over();
        return;
    }
    process_sleep(1, UP_KICK_ENDS, 1);
}
PORT(0047e300) { up_kick_ends(); }
static void up_kick_blocked(void) { doing(0x1017); state_clear(0x20); do_script(0x004EB5E0u); }
PORT(0047e5f0) { up_kick_blocked(); }
#define CARRIES_UP 0x0047E410u
static void carries_up(void) {                /* the opponent hangs on to his feet */
    switch (step_now()) {
    case 0:
        if (R7 == 1) {
            up_kick_blocked();
            return;
        }
        F4 = 0.6_f;
        slows_all();
        break;
    case 1:
        height_and_wait();
        if (!(2.1_f > F0)) {
            R5 = 32;
            goto holds;
        }
        break;
    case 2:
        if (--R5) {
            goto holds;
        }
        R0 = SELF->doing = R5;
        AR1 = REF(0x004FE0CCu);
        process_call(play_new_back, CARRIES_UP, 3);
        return;
    default:
        flight_over();
        return;
    }
    F0 = F1 = 0.1_f;
    opponent_in_front();
    process_sleep(1, CARRIES_UP, 1);
    return;
holds:
    F0 = F1 = 0.1_f;
    opponent_in_front();
    height_and_wait();
    F4 = 0.1_f;
    slows_all();
    process_sleep(1, CARRIES_UP, 2);
}
PORT(0047e410) { carries_up(); }
PORT(0047e220) {
    if (step_now()) {
        R0 = 2;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            carries_up();
            return;
        }
        height_and_wait();
        if (!(2.4_f > F0)) {
            state_clear(0x20);
            speed_up(F0 = 0.3_f);
            F0 = OBJECT(AR6)->fall = 0.01_f;
            up_kick_ends();
            return;
        }
    }
    process_sleep(1, 0x0047E220u, 1);
}

#define LEG_GRIP 0x0047DF30u
static void grip_misses(void) { doing(0x1012); state_set(8); do_script(0x004EB590u); }
PORT(0047e190) { grip_misses(); }
PORT(0047df30) {
    if (!step_now()) {
        R0 = SELF->spare[6] = 1027;
        doing(515);
        hook_with(0x004EB550u);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 9);
        if (LEAVE) return;
        animation_waits(REF(0x004FE234u));
        play_from_list(SOUNDS_4, 15);
        if (LEAVE) return;
        R5 = 11;
        process_call(play_frames, LEG_GRIP, 1);
        return;
    }
    R0 = 3;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    if (R7 == 0 || R7 == 1) {
        grip_misses();
        return;
    }
    F2 = 2.0_f;
    watch_edge();
    opponent_changes_back();
    if (LEAVE) return;
    take_hold();
    if (LEAVE) return;
    hook_timer();
    do_script(0x004EB560u);
}
PORT(0047e0f0) {
    if (step_now()) {
        clear_hook();
        move_over();
        return;
    }
    process_call(play_from_here, 0x0047E0F0u, 1);
}

#define CARTWHEEL 0x0047B710u
#define WHEEL_LANDS 0x0047B8F0u
PORT(0047b6e0) { move_script(531, 0x004EB1B8u); }
static void wheel_blocked(void) {
    switch (step_now()) {
    case 0:
        state_set(8);
        doing(0x100E);
        process_call(play_from_next, WHEEL_LANDS, 1);
        break;
    case 1:
        fighter_stop(AR6);
        AR4 = R0 = own_animations();
        R4 = 0;
        F6 = 0.05_f;
        process_call(blend_to, WHEEL_LANDS, 2);
        break;
    default:
        next_move();
    }
}
PORT(0047b8f0) { wheel_blocked(); }
PORT(0047b710) {
    switch (step_now()) {
    case 0:
        happens_now(9);
        frame_go_next();
        if (LEAVE) return;
        R0 = 18;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (R7 == 1) {
            wheel_blocked();
            return;
        }
        R5 = 6;
        process_call(play_frames, CARTWHEEL, 1);
        break;
    case 1: {
        frame_go_next();
        if (LEAVE) return;
        uint32_t before = R0 = struck;
        R0 = 18;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R0 = struck = before;                      /* the second hit does not count as one */
        if (R7 == 1) {
            wheel_blocked();
            return;
        }
        R0 = 18;
        process_call(play_from_next, CARTWHEEL, 2);
        break;
    }
    default:
        move_over();
    }
}

/* ---- Fujin: into a whirl (40008), a blow that shakes (40009), and a flying knee (40010, Kung Lao's too) ------------------------------------ */

#define WHIRLS 0x004803F0u
PORT(004803b0) { doing(522); whirlwind(); do_script(0x004EB818u); }
static void whirl_sound(void) {
    R0 = 62;
    R1 = SELF->spare[6] - 1;
    if (!R1) R1 = 70;
    SELF->spare[6] = R1;
    if (R1 == 20) play_from_list(SOUNDS_2, 62);
}
PORT(00480780) { whirl_sound(); }
static void whirl_blocked(void) {
    if (step_now()) {
        happens_now(8);
        move_over();
        return;
    }
    doing(0x1015);
    R0 = 7;
    opponent_reacts();
    if (LEAVE) return;
    state_set(8);
    fighter_stop(AR6);
    animation_runs(REF(0x004FDE08u));
    process_sleep(60, 0x004806B0u, 1);
}
PORT(004806b0) { whirl_blocked(); }
#define WHIRLS_HIM 0x00480560u
static void whirls_him(void) {
    switch (step_now()) {
    case 0:
        opponent_guards();
        if (FLAGS & CARRY) {
            whirl_blocked();
            return;
        }
        fighter_stop(AR6);
        R0 = 5;
        after_finish(0x004E19D8u /* 00431700 */);
        doing(0x1000);
        R0 = 98;
        opponent_reacts();
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 62);
        if (!LEAVE) process_sleep(51, WHIRLS_HIM, 1);
        break;
    case 1:
        doing(0);
        F0 = 0.12_f;
        take_health();
        if (LEAVE) return;
        happens_now(8);
        process_sleep(14, WHIRLS_HIM, 2);
        break;
    default:
        move_over();
    }
}
PORT(00480560) { whirls_him(); }
/* For as long as a player holds the button. Its bit is 0 then. */
static int lets_go(uint32_t bits) { R2 = AR6 == fighter_1 ? bits : bits << 4; return R2 & R1; }
PORT(004803f0) {
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 40;
        break;
    case 1:
        F0 = apart;
        if (1.0_f > F0) {
            whirls_him();
            return;
        }
        whirl_sound();
        if (LEAVE) return;
        speed_up(F0 = 0.6_f);
        F7 = 1.0_f;
        steered();
        both_ports();
        if (!lets_go(1)) {
            fighter_stop(AR6);
            state_set(8);
            process_sleep(12, WHIRLS, 2);
            return;
        }
        break;
    default:
        happens_now(8);
        move_over();
        return;
    }
    process_sleep(1, WHIRLS, 1);
}

#define SHOVES 0x0047F0C0u
#define SHAKES 0x0047F190u
#define SHOVE_OVER 0x0047F2D0u
PORT(0047f060) {
    R0 = SELF->spare[6] = 1033;
    doing(520);
    play_from_list(SOUNDS_2, 66);
    if (!LEAVE) do_script(0x004EB728u);
}
PORT(0047f0b0) { script(0x004EB758u); }
static void shove_over(void) {
    switch (step_now()) {
    case 0:
        R5 = 21;
        process_call(play_until, SHOVE_OVER, 1);
        break;
    case 1:
        fighter_stop(AR6);
        process_call(play_from_here, SHOVE_OVER, 2);
        break;
    default:
        move_over();
    }
}
PORT(0047f2d0) { shove_over(); }
static void jolt_down(void) { jolt(0x0047F3E0u, -0.3_f); }
PORT(0047f3e0) { jolt_down(); }
PORT(0047f4d0) { shake(R4 = 0); leap(-0.02_f, -0.1_f, 0.005_f); stack_push(0x0047EF60u); wait_to_land(); }
static void shakes_him(void) {
    uint32_t step = step_now();
    if (step == 0) {
        if (R7 == 1) {
            shake(R4 = 0);
            leap(-0.02_f, -0.1_f, 0.005_f);
            stack_push(0x0047EF60u);
            wait_to_land();
            return;
        }
    } else if (step <= 2) {
        R0 = step == 1 ? 94 : 95;
        opponent_reacts();
        if (LEAVE) return;
    } else {
        shove_over();
        return;
    }
    process_call(jolt_down, SHAKES, step + 1);
}
PORT(0047f190) { shakes_him(); }
PORT(0047f0c0) {
    if (!step_now()) {
        R5 = 4;
    } else {
        if (!--R5) {
            shove_over();
            return;
        }
    }
    frame_go_next();
    if (LEAVE) return;
    uint32_t r5 = R5;
    R0 = 9;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) shakes_him();
    else process_sleep(1, SHOVES, 1);
}

PORT(0047bfb0) { move_script(527, 0x004EB240u); }
PORT(0047bfe0) { tries_from_air(0x004EB268u); }
static void knee_lands(void) {
    if (R7 == 1) bounce_off();
    else do_script(0x004EB280u);
}
PORT(0047c000) { knee_lands(); }
PORT(0047c020) { lands_and_over(0x0047C020u); }

/* ---- Raiden: he flies at the opponent (4000a), and goes from one place to the other (4000c) ------------------------------------------------- */

static void torpedo_low(void) { script(0x004EB440u); }
static void torpedo(void) {
    R0 = SELF->spare[6] = 1024;
    doing(514);
    go_towards(F0 = 0.15_f);
    put_velocity_aside();
    may_touch = R0 = 10;
    he_in_air();
    if (FLAGS & CARRY) do_script(0x004EB428u);
    else torpedo_low();
}
PORT(0047d640) { torpedo(); }
static void torpedo_over(void) {
    speed_up(F0 = 0.25_f);
    clear_hook();
    he_in_air();
    F0 = 0.01_f;
    F1 = 0.0_f;
    if (FLAGS & CARRY) hop_back();
    else move_over();
}
PORT(0047d6d0) { torpedo_over(); }
PORT(0047d730) {
    may_touch = R0 = 2;
    frame_run();
    if (LEAVE) return;
    if (FLAGS & ZERO) OBJECT(AR6)->frame = (int32_t)(R0 = 20);
}
PORT(0047d770) {                           /* far out, and still on the way out? then it is over */
    const struct object *he = OBJECT(AR6);
    fixed x = he->position.x, z = he->position.z;
    fixed far = z * z + x * x;
    F0 = far;
    F1 = z * z;
    if (100.0_f > far) return;
    F1 = he->velocity.x;
    F2 = he->velocity.z;
    F3 = F1 + x;
    F4 = F2 + z;
    F3 = F3 * F3;
    F4 = F4 * F4 + F3;
    if (!(far > F4)) torpedo_over();
}
static void torpedo_and_away(void) { state_set(4); bounce_off_far(); }
PORT(0047d970) { torpedo_and_away(); }
PORT(0047d840) {                           /* he pushes him to the edge */
    int over = 0;
    if (!step_now()) {
        if (R7 == 1) {
            bounce_off_far();
            return;
        }
        play_from_list(SOUNDS_2, 13);
        if (LEAVE) return;
        R5 = 50;
    } else {
        over = !--R5;
    }
    if (!over) {
        F0 = 1.5_f;
        F1 = -0.1_f;
        opponent_in_front();
        AR0 = SELF->opponent;
        from_centre_of(AR0);
        F1 = edge;
        over = F0 > F1;
    }
    if (!over) {
        may_touch = R0 = 3;
        process_sleep(1, 0x0047D840u, 1);
        return;
    }
    R0 = 83;
    opponent_reacts();
    if (LEAVE) return;
    play_from_list(SOUNDS_2, 12);
    if (!LEAVE) torpedo_and_away();
}

#define TELEPORTS 0x0047CD50u
static void torpedo_instead(void) {           /* the computer, right after another move */
    frames_since(4);
    if ((int32_t)R0 <= 24) torpedo();
}
PORT(0047cf50) { torpedo_instead(); }
PORT(0047cd50) {
    switch (step_now()) {
    case 0:
        if (!is_human(AR6)) {
            torpedo_instead();
            if (LEAVE) return;
        }
        doing(524);
        sway();
        show_first();
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 48);
        if (LEAVE) return;
        F0 = OBJECT(AR6)->velocity.y = 0.3_f;
        process_sleep(1, TELEPORTS, 1);
        return;
    case 1:
        F0 = OBJECT(AR6)->position.y;
        if (1.0_f > F0) {
            process_sleep(1, TELEPORTS, 1);
            return;
        }
        opponent_place();
        appear_behind();
        face_opponent();
        state_set(8);
        F0 = OBJECT(AR6)->velocity.y = -0.27_f;
        break;
    case 2:
        F0 = OBJECT(AR6)->position.y;
        F1 = OBJECT(AR6)->ground;
        if (!(F0 > F1)) {
            fighter_stand(AR6);
            process_sleep(4, TELEPORTS, 3);
            return;
        }
        break;
    default:
        happens_now(4);
        next_move();
        return;
    }
    process_sleep(1, TELEPORTS, 2);
}

/* ---- Quan Chi: up, and down on the opponent's head (4000b), and a slide (4001a) ------------------------------------------------------------------ */

enum { TARGET_X = 11, TARGET_Z = 12 };             /* where in the process the place is */
#define STAMPS 0x0047CF80u
PORT(0047d5a0) {                             /* the hook puts him over him when he is high enough */
    struct object *he = OBJECT(AR6);
    F0 = he->position.y;
    if (0.6_f > F0) return;
    AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    F0 = VIEW(struct process, AR0)->number[TARGET_X];
    F1 = VIEW(struct process, AR0)->number[TARGET_Z];
    he->position.x = F0;
    he->position.z = F1;
    he->position.y = -4.0_f;
    F0 = he->fall = 0.04_f;
    clear_hook();
}
static void stamp_misses(void) {
    shake(R4 = 0);
    play_from_list(SOUNDS_1, 19);
    if (LEAVE) return;
    play_then(0x004EB420u);
    if (!LEAVE) move_over();
}
PORT(0047d550) { stamp_misses(); }
PORT(0047cf80) {
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 1034;
        doing(1024);
        set_hook_at(0x004EB3F8u /* 0047D5A0 */);
        play_from_list(SOUNDS_2, 36);
        if (LEAVE) return;
        play_from_list(SOUNDS_4, 22);
        if (LEAVE) return;
        F0 = OBJECT(AR6)->velocity.y = 0.1_f;
        animation_waits(REF(0x004FE180u));
        R5 = 15;
        process_call(play_from_first_until, STAMPS, 1);
        return;
    case 1:
        AR0 = SELF->opponent;
        F0 = OBJECT(AR0)->position.x;
        F1 = OBJECT(AR0)->position.z;
        SELF->number[TARGET_X] = F0;
        SELF->number[TARGET_Z] = F1;
        process_sleep(1, STAMPS, 2);
        return;
    case 2:
        R0 = OBJECT(AR6)->hook;
        if (R0) {
            process_sleep(1, STAMPS, 2);
            return;
        }
        break;
    default:
        F0 = OBJECT(AR6)->fall;
        if (F0 == 0.0_f) {
            stamp_misses();
            return;
        }
        R0 = 10;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            if (R7 == 1) {
                bounce_off_low();
                return;
            }
            set_hook_at(0x004EB3FCu /* 00480F90 */);
            play_then(0x004EB400u);
            return;
        }
    }
    process_sleep(1, STAMPS, 3);
}
PORT(00480f90) { may_touch = R0 = 1; }
#define STAMPS_ON 0x0047D1F0u
static void stamp_sound(void) {
    uint32_t r4 = R4;
    play_from_list(SOUNDS_3, 12);
    if (!LEAVE) R4 = r4;
}
PORT(0047d500) { stamp_sound(); }
PORT(0047d1f0) {                           /* three times */
    switch (step_now()) {
    case 0:
        R4 = 3;
        break;
    case 1:
        stamp_sound();
        if (LEAVE) return;
        R0 = (uint32_t)++OBJECT(AR6)->frame;
        process_call(play_from_here, STAMPS_ON, 2);
        return;
    default:
        stamp_sound();
        if (LEAVE) return;
        if (!--R4) {
            play_then(0x004EB408u);
            return;
        }
    }
    animation_waits(REF(0x004FE198u));
    R5 = 7;
    process_call(play_frames, STAMPS_ON, 1);
}
#define OFF_HIS_HEAD 0x0047D370u
PORT(0047d370) {
    switch (step_now()) {
    case 0:
        doing(0);
        AR0 = SELF->opponent;
        F0 = OBJECT(AR0)->position.x;
        F1 = OBJECT(AR0)->position.z;
        F0 = F0 * 0.98_f;
        F1 = F1 * 0.98_f;
        OBJECT(AR6)->position.x = F0;
        OBJECT(AR6)->position.z = F1;
        process_sleep(1, OFF_HIS_HEAD, 1);
        break;
    case 1:
        leap(-0.1_f, -0.2_f, 0.01_f);
        show_last_of(SOMERSAULT);
        if (LEAVE) return;
        F7 = OBJECT(AR6)->spin.x = 0.3_f;
        process_call(somersault, OFF_HIS_HEAD, 2);
        break;
    default:
        move_over();
    }
}

#define SLIDING 0x0047A400u
PORT(0047a3c0) { doing(535); set_hook_at(0x004EB0E0u /* SLOWER */); do_script(0x004EB0E8u); }
static void slide_ends(void) {
    if (step_now()) move_over();
    else process_call(play_from_here, 0x0047A660u, 1);
}
PORT(0047a660) { slide_ends(); }
static void slide_waits(void) {
    if (step_now()) slide_ends();
    else process_sleep(10, 0x0047A610u, 1);
}
PORT(0047a610) { slide_waits(); }
static void slide_may_hit(void) {
    if (!step_now()) {
        R0 = 24;
        try_blow(BLOWS_4);
        if (LEAVE || !(FLAGS & CARRY)) return;
        R5 = 19;
        frame_go(19);
        if (LEAVE) return;
        fighter_stop(AR6);
        state_set(8);
        if (R7 == 1) {
            process_sleep(5, 0x0047A550u, 1);
            return;
        }
    }
    slide_waits();
}
PORT(0047a550) { slide_may_hit(); }
PORT(0047a400) {
    uint32_t step = step_now();
    if (step > 3) {
        slide_ends();
        return;
    }
    slide_may_hit();
    if (LEAVE) return;
    frame_go_next();
    if (!LEAVE) process_sleep(step == 3 ? 8 : 1, SLIDING, step + 1);
}

/* ---- Kai: a walk on his hands, with kicks from there (4000d), a kick from a leap (40011), and a blow (40021) ----------------------------------------- */

enum { ON_HANDS = REF(0x004FDD9Cu), ON_HANDS_STILL = REF(0x004FDDA8u), HAND_KICK = REF(0x004FDD84u) };
#define ON_HANDS_WAITS 0x0047C670u
#define HAND_KICKS 0x0047C8E0u
static void off_his_hands(void) { script(0x004EB3D0u); }
PORT(0047cd40) { off_his_hands(); }
static uint32_t hand_sound(void) {
    play_from_list(SOUNDS_2, 55);
    if (!LEAVE) R0 = 7;
    return R0;
}
PORT(0047c870) { hand_sound(); }
static void walks_on_hands(void);
static void on_hands_waits(void) {
    if (!step_now()) {
        if (is_human(AR6)) process_sleep(1, ON_HANDS_WAITS, 1);
        else off_his_hands();
        return;
    }
    R0 = round_winner;
    if (R0) {
        off_his_hands();
        return;
    }
    uint32_t held = stick();
    R1 = held & 9;
    if (R1 == 9) {
        jump_right();
        return;
    }
    R1 = held & 5;
    if (R1 == 5) {
        jump_left();
        return;
    }
    speed_up(F0 = 0.7_f);
    F7 = 1.5_f;
    steered();
    test_nearer();
    F0 = FLAGS & CARRY ? 1.0_f : 0.5_f;
    speed_up(F0);
    AR0 = REF(0x0052B6CCu);
    AR1 = REF(0x00535FE8u);
    if (AR6 != fighter_1) AR0 = REF(0x00535FE8u);
    F0 = *VIEW(fixed, AR0);
    if (F0 == 0.0_f) {
        walks_on_hands();
        return;
    }
    AR0 = OBJECT(AR6)->animation = ON_HANDS_STILL;
    R0 = SELF->spare[6] - 1;
    if (!R0) {
        hand_sound();
        if (LEAVE) return;
    }
    SELF->spare[6] = R0;
    on_hands_waits();
}
PORT(0047c670) { on_hands_waits(); }
static void walks_on_hands(void) {
    R0 = SELF->spare[6] = 1;
    AR1 = ON_HANDS;
    AR0 = OBJECT(AR6)->animation;
    if (AR0 != ON_HANDS) animation_runs(ON_HANDS);
    on_hands_waits();
}
PORT(0047c610) { walks_on_hands(); }
static void on_his_hands(void) {
    doing(0x200D);
    AR0 = REF(0x004EB3E0u);
    set_moves();
    walks_on_hands();
}
PORT(0047c5d0) { on_his_hands(); }
static void from_a_row(void) { interrupt_opponent(); if (!LEAVE) do_script(0x004EB8B0u); }
PORT(0047cc40) { from_a_row(); }
PORT(0047c570) {
    state_clear(0x200);
    face_opponent();
    doing(0x200D);
    test_opponent_open();
    if (FLAGS & CARRY) from_a_row();
    else do_script(0x004EB308u);
}

PORT(0047c8a0) { move_script(1032, 0x004EB320u); }
static void try_hand_kick(void) {
    AR5 = stack_pop();
    R0 = opponent_doing() & 0xF00;
    if (R0 != 512) {
        R0 = 13;
        try_blow(BLOWS_4);
        if (LEAVE) return;
    }
    stack_push(AR5);
    play_from_list(SOUNDS_2, 53);
    if (!LEAVE) R5 = 8;
}
PORT(0047caf0) { try_hand_kick(); }
static void hand_kick_blocked(void);
static void hand_kick_on(void);
static void hand_kicks(void) {
    if (!step_now()) {
        process_sleep(1, HAND_KICKS, 1);
        return;
    }
    R7 = 0;
    if (!--R5) {
        try_hand_kick();
        if (LEAVE) return;
    }
    if (R7 == 1) {
        hand_kick_blocked();
        return;
    }
    if ((int32_t)R7 > 0) {
        opponent_blows();
        if ((int32_t)R0 > 2) {
            hand_kick_blocked();
            return;
        }
    }
    hand_kick_on();
}
PORT(0047c8e0) { hand_kicks(); }
PORT(0047c8d0) { R5 = 8; hand_kicks(); }
static void hand_kick_on(void) {              /* as long as he holds the button */
    if (step_now()) {
        on_his_hands();
        return;
    }
    R0 = round_winner;
    if (R0) {
        off_his_hands();
        return;
    }
    uint32_t r5 = R5;
    speed_up(F0 = 0.7_f);
    F7 = 1.1_f;
    steered();
    R5 = r5;
    both_ports();
    if (lets_go(1)) {
        hand_kicks();
        return;
    }
    AR0 = OBJECT(AR6)->animation = HAND_KICK;
    process_call(play_back, 0x0047C980u, 1);
}
PORT(0047c980) { hand_kick_on(); }
static void hand_kick_blocked(void) {
    if (step_now()) {
        R5 = 8;
        hand_kicks();
        return;
    }
    go_back(0x004EB338u);
    R5 = 12;
    process_call(slows_down, 0x0047CB80u, 1);
}
PORT(0047cb80) { hand_kick_blocked(); }

static void hand_blow(uint32_t what, uint32_t script) {
    doing(what);
    animation_hold();
    do_script(script);
}
PORT(0047cc60) { hand_blow(271, 0x004EB340u); }
PORT(0047cca0) { show_frames(0x004EB358u); }
PORT(0047ccc0) { script(0x004EB378u); }
PORT(0047ccd0) { hand_blow(276, 0x004EB388u); }
PORT(0047cd10) { show_frames(0x004EB3A0u); }
PORT(0047cd30) { script(0x004EB3C0u); }

PORT(0047bd60) { move_script(528, 0x004EB1F8u); }
PORT(0047bd90) { tries_from_air(0x004EB220u); }
static void hops_off(void) { F0 = 0.01_f; F1 = OBJECT(AR6)->velocity.y; hop_back(); }
PORT(0047bdb0) {
    if (step_now()) {
        clear_hook();
        hops_off();
        return;
    }
    set_hook_at(0x004EB238u /* SLOWER */);
    F0 = OBJECT(AR6)->fall = 0.01_f;
    process_call(play_from_here, 0x0047BDB0u, 1);
}
PORT(0047bea0) {
    if (step_now()) {
        hops_off();
        return;
    }
    fighter_stop(AR6);
    process_sleep(10, 0x0047BEA0u, 1);
}
PORT(0047bf20) { lands_and_over(0x0047BF20u); }

PORT(00478e40) { move_script(523, 0x004EB858u); }
PORT(00478e70) { show_frames(0x004EB888u); }
PORT(00478e90) {
    if (step_now()) {
        move_over();
        return;
    }
    fighter_stop(AR6);
    process_call(play_from_next, 0x00478E90u, 1);
}

/* ---- Reiko and Noob Saibot: from below, and down on the opponent (4000e). Reiko: a dash (4001f), and round him (40020) --------------------------------- */

static void in_air_and_over(uint32_t routine) {      /* he can do nothing more until he is down */
    if (step_now()) {
        he_in_air();
        if (!(FLAGS & CARRY)) {
            move_over();
            return;
        }
    }
    process_sleep(1, routine, 1);
}
static void comes_from_above(void) { in_air_and_over(0x0047C280u); }
PORT(0047c280) { comes_from_above(); }
#define SINKS 0x0047C0F0u
static void through_the_ground(void) {
    doing(526);
    do_script(0x004EB2A0u);
}
PORT(0047c0c0) { through_the_ground(); }
PORT(0047c0a0) { SELF->doing = R0; through_the_ground(); }
PORT(0047c0f0) {
    switch (step_now()) {
    case 0:
        opponent_place();
        F6 = F0;
        F7 = F1;
        F4 = -4.0_f;
        process_call(until_higher, SINKS, 1);
        return;
    case 1:
        F0 = OBJECT(AR6)->position.y = 0.0_f;
        F0 = F6;
        F1 = F7;
        appear_behind();
        face_opponent();
        break;
    default:
        F0 = OBJECT(AR6)->position.y;
        F1 = OBJECT(AR6)->ground;
        if (!(F0 > F1)) {
            AR0 = REF(0x004EB8D8u);
            set_moves();
            F0 = OBJECT(AR6)->fall = 0.02_f;
            comes_from_above();
            return;
        }
    }
    process_sleep(1, SINKS, 2);
}
/* From up there he can take hold of the opponent and drop him. */
PORT(0047c2f0) {
    F0 = OBJECT(AR6)->velocity.y;
    if (0.0_f > F0) {
        F0 = OBJECT(AR6)->position.y;
        if (!(-2.2_f > F0)) {
            R0 = 14;
            try_blow(BLOWS_4);
            if (LEAVE) return;
            if (FLAGS & CARRY) {
                if (R7 == 1) {
                    bounce_off();
                    return;
                }
                face_opponent();
                may_touch = R0 = 90;
                R0 = 8;
                opponent_suffers();
                if (LEAVE) return;
                take_hold();
                if (!LEAVE) do_script(0x004EB2C8u);
                return;
            }
        }
    }
    comes_from_above();
}
static void both_fall(fixed faster) {              /* a hook: he and the one he holds */
    AR0 = AR6 == fighter_1 ? fighter_2 : fighter_1;
    F0 = OBJECT(AR6)->velocity.y + faster;
    OBJECT(AR6)->velocity.y = F0;
    OBJECT(AR0)->velocity.y = F0;
}
PORT(0047c520) { both_fall(0.02_f); }
PORT(0047c3b0) { set_hook_at(0x004EB2F0u /* 0047C520 */); do_script(0x004EB2F8u); }
PORT(0047c3e0) {
    if (!step_now()) {
        F4 = 3.0_f;
        process_call(until_lower, 0x0047C3E0u, 1);
        return;
    }
    clear_hook();
    AR0 = SELF->opponent;
    F0 = OBJECT(AR6)->position.y = -4.0_f;
    OBJECT(AR0)->position.y = F0;
    F0 = OBJECT(AR6)->fall = 0.02_f;
    OBJECT(AR0)->fall = F0;
    stack_push(0x0047C500u);
    wait_to_land();
}
static void hurts_and_jumps_back(void) {
    F0 = 0.11_f;
    take_health();
    if (!LEAVE) jump_back_after();
}
PORT(0047c500) { hurts_and_jumps_back(); }

#define DASHES 0x004791F0u
PORT(004791f0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        happens_now(16);
        play_from_list(SOUNDS_2, 98);
        if (LEAVE) return;
        doing(542);
        go_towards(F0 = 0.2_f);
        set_hook_at(0x004EB080u /* SLOWER */);
        animation_waits(REF(0x004FE294u));
        R5 = 7;
        process_call(play_from_first_until, DASHES, 1);
        return;
    case 1:
        break;
    case 2:
    case 3:
    case 4:                                        /* three pictures can hit */
        R0 = 29;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            if (R7 == 1) {
                state_set(8);
                process_call(play_from_next, DASHES, 6);
                return;
            }
            step = 4;
        }
        if (step < 4) break;
        process_call(play_from_next, DASHES, 5);
        return;
    case 6:
        process_sleep(16, DASHES, 7);
        return;
    default:
        move_over();
        return;
    }
    R5 = 7 + step;
    frame_go(R5);
    if (!LEAVE) process_sleep(1, DASHES, step + 1);
}

#define CIRCLES 0x00478F30u
PORT(00478f30) {
    enum { DISTANCE = 11 };                        /* where in the process that is */
    switch (step_now()) {
    case 0:
        happens_now(17);
        doing(0x2014);
        R0 = (uint32_t)(keep_side = 22);
        play_from_list(SOUNDS_2, 99);
        if (LEAVE) return;
        animation_runs(REF(0x004FEBC4u));
        AR5 = SELF->opponent;
        F0 = OBJECT(AR6)->position.x;
        F1 = OBJECT(AR6)->position.z;
        F2 = OBJECT(AR5)->position.x;
        F3 = OBJECT(AR5)->position.z;
        F2 = F2 - F0;
        F3 = F3 - F1;
        direction_of(F2, F3);
        F3 = half_turn;
        F0 = F0 + F3;
        F7 = F0;
        F5 = apart;
        F6 = (F5 - 1.2_f) * 0.05_f;
        SELF->number[DISTANCE] = F5;
        R4 = 20;
        break;
    case 1:
        F5 = SELF->number[DISTANCE];
        F7 = F7 - 0.15714_f;
        if (!--R4) {
            face_opponent();
            sway();
            process_sleep(20, CIRCLES, 2);
            return;
        }
        break;
    default:
        next_move();
        return;
    }
    uint32_t r4 = R4;
    F2 = F7;
    F3 = OBJECT(AR5)->position.x;
    F4 = OBJECT(AR5)->position.z;
    on_spiral();
    OBJECT(AR6)->position.x = F1;
    OBJECT(AR6)->position.z = F0;
    R4 = r4;
    F5 = F5 - F6;
    SELF->number[DISTANCE] = F5;
    process_sleep(1, CIRCLES, 1);
}

/* ---- Tanya: a split kick (40012), and a drill (4001e) ----------------------------------------------------------------------------------------------------- */

#define SPLIT_ENDS 0x0047BC20u
PORT(0047ba40) { move_script(529, 0x004EB1D8u); }
static void split_ends(void) {
    switch (step_now()) {
    case 0:
        frame_play();
        if (LEAVE) return;
        R5 = 20;
        process_call(play_until, SPLIT_ENDS, 1);
        break;
    case 1:
        fighter_stop(AR6);
        play_one_of(0x004ED8F0u);
        if (LEAVE) return;
        shake(R4 = 0);
        process_call(play_from_next, SPLIT_ENDS, 2);
        break;
    default:
        next_move();
    }
}
PORT(0047bc20) { split_ends(); }
static void split_lands(void) {               /* and hits a second time if he stood */
    if (!step_now()) {
        shake(R4 = 0);
        if (R7 != 1) {
            opponent_in_air();
            if (!(FLAGS & CARRY)) {
                R5 = 6;
                process_call(play_frames, 0x0047BAE0u, 1);
                return;
            }
        }
    } else {
        AR0 = SELF->opponent_process;
        R0 = ++EDIT(struct process, AR0)->blows;
        shake(R4 = 0);
        R0 = 95;
        opponent_reacts();
        if (LEAVE) return;
    }
    split_ends();
}
PORT(0047bae0) { split_lands(); }
PORT(0047ba70) {
    for (int i = 0; i < 2; i++) {
        frame_go_next();
        if (LEAVE) return;
        R0 = 17;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            split_lands();
            return;
        }
    }
    split_ends();
}

#define DRILLS 0x00479570u
PORT(00479810) {                            /* the hook: pictures 14 to 28, over and over */
    R5 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R5 > 28) R5 = 14;
    OBJECT(AR6)->frame = (int32_t)R5;
    frame_go(R5);
}
PORT(00479570) {
    switch (step_now()) {
    case 0:
        happens_now(13);
        doing(539);
        animation_waits(REF(0x004FE288u));
        set_hook_at(0x004EB084u /* 00479810 */);
        go_towards(F0 = 0.15_f);
        process_sleep(8, DRILLS, 1);
        return;
    case 1:
        play_from_list(SOUNDS_4, 53);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 87);
        if (LEAVE) return;
        R5 = 15;
        process_sleep(1, DRILLS, 2);
        return;
    case 2: {
        uint32_t r5 = R5;
        R0 = 28;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            if (R7 == 1) bounce_off_far();
            else process_sleep(12, DRILLS, 4);
            return;
        }
        if (--R5) {
            process_sleep(1, DRILLS, 2);
            return;
        }
        break;
    }
    case 3:
        move_over();
        return;
    }
    clear_hook();
    fighter_stop(AR6);
    state_set(8);
    R0 = 10;
    OBJECT(AR6)->frame = 10;
    process_call(play_back_from_here, DRILLS, 3);
}

/* ---- Jarek: the ground shakes (40014), a ball (40015), and one from above (4001d) ------------------------------------------------------------------------------- */

PORT(0047b620) { move_script(261, 0x004EB190u); }
static void after_shake(void) { script(0x004EB1B0u); }
PORT(0047b6d0) { after_shake(); }
PORT(0047b650) {                           /* whoever stands on it */
    doing(0x200F);
    ring_of_flames();
    opponent_in_air();
    if (!(FLAGS & CARRY)) {
        F0 = 0.14_f;
        take_health();
        if (LEAVE) return;
        R0 = 136;
        opponent_reacts();
        if (LEAVE) return;
    }
    after_shake();
}

/* He is upright again. */
static void unrolled(void) {
    struct object *he = OBJECT(AR6);
    settle_height();
    fighter_free();
    if (LEAVE) return;
    F0 = 0.0_f;
    he->spin.x = he->spin.z = 0.0_f;
    he->angles.x = he->angles.z = 0.0_f;
}
#define ROLLS 0x0047B360u
static void rolls(void) {
    switch (step_now()) {
    case 0:
        doing(532);
        play_from_list(SOUNDS_4, 34);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 69);
        if (LEAVE) return;
        animation_waits(SOMERSAULT);
        process_call(play_fast, ROLLS, 1);
        return;
    case 1:
        shift_height(F0 = 0.2_f);
        F7 = OBJECT(AR6)->spin.x = 0.3_f;
        go_towards(F0 = 0.2_f);
        R5 = 19;
        break;
    case 2: {
        uint32_t r5 = R5;
        R0 = 19;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            bounce_off_far();
            return;
        }
        if (!--R5) {
            unrolled();
            if (LEAVE) return;
            fighter_stop(AR6);
            fighter_stand(AR6);
            process_call(play_back_from_here, ROLLS, 3);
            return;
        }
        break;
    }
    default:
        face_opponent();
        move_over();
        return;
    }
    process_sleep(1, ROLLS, 2);
}
PORT(0047b360) { rolls(); }
PORT(00479a60) {
    if (step_now()) {
        move_over();
        return;
    }
    struct object *he = OBJECT(AR6);
    F0 = 0.0_f;
    he->spin.x = he->spin.z = 0.0_f;
    he->angles.x = he->angles.z = 0.0_f;
    settle_height();
    fighter_free();
    if (!LEAVE) process_call(landing, 0x00479A60u, 1);
}
static void rolls_above(void) {
    if (step_now()) {
        R0 = 19;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            bounce_off_far();
            return;
        }
        F0 = OBJECT(AR6)->velocity.y;
        if (!(-0.01_f > F0)) {
            stack_push(0x00479A60u);
            wait_to_land();
            return;
        }
    }
    process_sleep(1, 0x004799B0u, 1);
}
PORT(004799b0) { rolls_above(); }
PORT(00479840) {
    if (!step_now()) {
        doing(538);
        play_from_list(SOUNDS_4, 34);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 69);
        if (LEAVE) return;
        go_towards(F0 = 0.16_f);
        animation_waits(SOMERSAULT);
        process_call(play_fast, 0x00479840u, 1);
        return;
    }
    shift_height(F0 = 0.2_f);
    F7 = OBJECT(AR6)->spin.x = 0.4_f;
    F0 = OBJECT(AR6)->velocity.y = -0.2_f;
    F0 = OBJECT(AR6)->fall = 0.009_f;
    set_hook_at(0x004EB088u /* SLOWER */);
    rolls_above();
}

/* ---- Reptile: a slide (40016), and a run at the opponent (40018) ------------------------------------------------------------------------------------------------------- */

#define CRAWLS 0x0047B060u
PORT(0047b030) { move_script(525, 0x004EB160u); }
/* Picture R5, unless one has hit already. R4 is 1 then. It does not count as a blow of this round. */
static void crawl_picture(void) {
    if (R4) return;
    uint32_t r4 = R4;
    frame_go(R5);
    if (LEAVE) return;
    uint32_t before = R0 = struck;
    R0 = 21;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R0 = struck = before;
    R4 = r4;
    if (R7) R4 = 1;
}
PORT(0047b2b0) { crawl_picture(); }
PORT(0047b060) {
    uint32_t step = step_now();
    if (step == 0) R4 = 0;
    switch (step) {
    case 0:
    case 1:
    case 2:
        R5 = step == 1 ? 19 : 18;
        crawl_picture();
        if (!LEAVE) process_sleep(1, CRAWLS, step + 1);
        return;
    case 3:
        R4 = 6;
        break;
    case 4:
        R5 = 19;
        process_call(play_back_until, CRAWLS, 5);
        return;
    case 5:
        if (!--R4) {
            process_call(play_back_from_here, CRAWLS, 6);
            return;
        }
        break;
    default:
        move_over();
        return;
    }
    process_call(play_from_next, CRAWLS, 4);
}

/* So fast that he leaves the opponent no time: F7 is 1 if the opponent blocks. */
#define RUSHES 0x0047A720u
static void rush_over(void) {
    if (step_now()) {
        next_move();
        return;
    }
    animation_hold();
    animation_waits(REF(0x004FEB94u));
    process_call(play_back, 0x0047A830u, 1);
}
PORT(0047a830) { rush_over(); }
static void nudge(void) { F0 = OBJECT(AR6)->position.x = F6 + OBJECT(AR6)->position.x; }
PORT(0047aae0) { nudge(); }
#define TREMBLES 0x0047AA30u
static void trembles(void) {                  /* for process_call */
    switch (step_now()) {
    case 0:
        F6 = 0.05_f;
        nudge();
        process_sleep(2, TREMBLES, 1);
        break;
    case 1:
        F6 = -F6;
        nudge();
        process_sleep(2, TREMBLES, 2);
        break;
    default:
        process_return();
    }
}
PORT(0047aa30) { trembles(); }
static void rush_blocked(void) {
    if (!step_now()) {
        doing(0x100E);
        fighter_stop(AR6);
        state_set(8);
        animation_hold();
        R5 = 8;
    } else {
        if (!--R5) {
            rush_over();
            return;
        }
    }
    process_call(trembles, 0x0047A940u, 1);
}
PORT(0047a940) { rush_blocked(); }
static void rush_lands(void) {
    if (step_now()) rush_over();
    else if (R7 == 1) rush_blocked();
    else process_sleep(8, 0x0047A8E0u, 1);
}
PORT(0047a8e0) { rush_lands(); }
PORT(0047ab00) {                           /* the hook: a step sounds every fifth frame */
    AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    uint32_t left = VIEW(struct process, AR0)->spare[3] - 1;
    TESTED = left;
    R0 = left ? left : 5;
    EDIT(struct process, AR0)->spare[3] = R0;
    if (!left) play_random_step();
}
PORT(0047a6e0) { happens_now(11); doing(534); do_script(0x004EB110u); }
PORT(0047a720) {
    if (!step_now()) {
        R0 = SELF->spare[3] = 1;
        set_hook_at(0x004EB130u /* 0047AB00 */);
        R5 = 16;
    } else {
        uint32_t r5 = R5;
        face_opponent();
        R0 = 23;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            rush_lands();
            return;
        }
        if (!--R5) {
            rush_over();
            return;
        }
    }
    process_sleep(1, RUSHES, 1);
}

/* ---- Jax: a dash with a fist that drills (40017) ----------------------------------------------------------------------------------------------------------------------- */

#define FISTS 0x0047ABA0u
#define FIST_DRILLS 0x0047AD10u
PORT(0047ab60) { happens_now(12); doing(533); do_script(0x004EB138u); }
static void fist_slows(void) {
    speed_up(F0 = 0.9_f);
    frame_play();
    if (LEAVE) return;
    if (FLAGS & CARRY) OBJECT(AR6)->frame = (int32_t)(R0 = 23);
}
PORT(0047afe0) { fist_slows(); }
static void fist_ends(void) {
    if (step_now()) {
        move_over();
        return;
    }
    R0 = 168;
    opponent_reacts();
    if (LEAVE) return;
    fighter_stop(AR6);
    process_sleep(20, 0x0047AEE0u, 1);
}
PORT(0047aee0) { fist_ends(); }
static void fist_blocked(void) {
    if (step_now()) {
        move_over();
        return;
    }
    fighter_stop(AR6);
    state_set(8);
    doing(0x100E);
    process_sleep(40, 0x0047AF60u, 1);
}
PORT(0047af60) { fist_blocked(); }
static void fist_drills(void) {               /* twice, with a push each time */
    switch (step_now()) {
    case 0:
        if (R7 == 1) {
            fist_blocked();
            return;
        }
        opponent_in_air();
        if (FLAGS & CARRY) {
            fist_ends();
            return;
        }
        R0 = (uint32_t)OBJECT(AR6)->frame;
        if ((int32_t)R0 <= 24) R0 = 24;
        OBJECT(AR6)->frame = (int32_t)R0;
        R5 = 2;
        break;
    case 1:
        take_velocity_back();
        speed_up(F0 = 0.9_f);
        process_sleep(5, FIST_DRILLS, 2);
        return;
    default:
        R0 = 157;
        opponent_reacts();
        if (LEAVE) return;
        AR0 = SELF->stack - 1;
        R5 = *VIEW(uint32_t, AR0);
        SELF->stack = AR0;
        if (!--R5) {
            fist_ends();
            return;
        }
    }
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = R5;
    SELF->stack = ++AR0;
    shake(R4 = 6);
    put_velocity_aside();
    process_sleep(5, FIST_DRILLS, 1);
}
PORT(0047ad10) { fist_drills(); }
PORT(0047aba0) {
    switch (step_now()) {
    case 0:
        set_hook_at(0x004EB15Cu /* 0047AFE0 */);
        R5 = 15;
        break;
    case 1:
        fist_slows();
        if (LEAVE) return;
        if (!--R5) {
            state_set(8);
            clear_hook();
            process_call(play_back, FISTS, 2);
            return;
        }
        break;
    default:
        move_over();
        return;
    }
    uint32_t r5 = R5;
    R0 = 22;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) fist_drills();
    else process_sleep(1, FISTS, 1);
}

/* ---- Cage: a kick with his shadow behind him (4001b), and a punch like that (4001c) ------------------------------------------------------------------------------------- */

static void shadow_colour(void) {                  /* by how often he has done it */
    R0 = GLOBAL(uint32_t, AR6 == fighter_1 ? 0x0053FE44u : 0x0053FE48u) & 1;
    shadow_is_other = R0;
}
PORT(00479b40) { shadow_colour(); }
#define SHADOW_KICK 0x00479BC0u
#define SHADOW_LANDS 0x00479E30u
PORT(00479b70) {
    doing(536);
    shadow_colour();
    process_start(0x00413490u, 141);               /* the shadow */
    do_script(0x004EB090u);
}
static void shadow_kick_lands(void) {
    switch (step_now()) {
    case 0:
        fighter_stop(AR6);
        R5 = 24;
        frame_go(24);
        if (!LEAVE) process_sleep(10, SHADOW_LANDS, 1);
        break;
    case 1:
        process_call(play_back, SHADOW_LANDS, 2);
        break;
    default:
        move_over();
    }
}
PORT(00479e30) { shadow_kick_lands(); }
PORT(00479bc0) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
    case 1:
        break;
    case 2:
        set_hook_at(0x004EB0B0u /* SLOWER */);
        R5 = 12;
        break;
    case 3:
        if (!--R5) {
            doing_1006();
            process_sleep(10, SHADOW_KICK, 4);
            return;
        }
        break;
    case 4:
        fighter_stop(AR6);
        process_call(play_back, SHADOW_KICK, 5);
        return;
    default:
        move_over();
        return;
    }
    uint32_t r5 = R5;
    R0 = 25;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    if (step >= 2) R5 = r5;
    if (FLAGS & CARRY) {
        shadow_kick_lands();
        return;
    }
    if (step < 2) {
        frame_go_next();
        if (LEAVE) return;
    }
    process_sleep(1, SHADOW_KICK, step < 2 ? step + 1 : 3);
}

#define SHADOW_PUNCH 0x00479F50u
#define SHADOW_SHAKES 0x0047A080u
#define SHADOW_FALLS 0x0047A1B0u
PORT(00479f10) { doing(537); shadow_colour(); do_script(0x004EB0B8u); }
static void shadow_falls(void) {
    switch (step_now()) {
    case 0:
        state_clear(0x20);
        set_hook_at(0x004EB0DCu /* SLOWER */);
        R5 = 29;
        process_call(play_until, SHADOW_FALLS, 1);
        break;
    case 1:
        process_call(play_from_here, SHADOW_FALLS, 2);
        break;
    default:
        move_over();
    }
}
PORT(0047a1b0) { shadow_falls(); }
static void jolt_up(void) { jolt(0x0047A2D0u, -0.6_f); }
PORT(0047a2d0) { jolt_up(); }
static void shadow_shakes(void) {
    switch (step_now()) {
    case 0:
        state_clear(0x20);
        if (R7 == 1) {
            bounce_off_far();
            return;
        }
        process_call(jolt_up, SHADOW_SHAKES, 1);
        break;
    case 1:
        R0 = 94;
        opponent_reacts();
        if (!LEAVE) process_call(jolt_up, SHADOW_SHAKES, 2);
        break;
    default:
        R0 = 95;
        opponent_reacts();
        if (LEAVE) return;
        F0 = OBJECT(AR6)->fall = 0.02_f;
        shadow_falls();
    }
}
PORT(0047a080) { shadow_shakes(); }
PORT(00479f50) {
    if (!step_now()) {
        process_start(0x00413690u, 142);           /* the shadow */
        state_set(0x20);
        F0 = OBJECT(AR6)->velocity.y = -0.12_f;
        F0 = OBJECT(AR6)->fall = -0.01_f * 0.1_f;
        R5 = 6;
    } else {
        if (!--R5) {
            F0 = OBJECT(AR6)->fall = 0.01_f;
            shadow_falls();
            return;
        }
    }
    uint32_t r5 = R5;
    R0 = 26;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) shadow_shakes();
    else process_sleep(1, SHADOW_PUNCH, 1);
}

/* ---- moves that nobody has the buttons for ---------------------------------------------------------------------------------- */

/* He hits every twelve frames for as long as the button is held, and the stick steers him. */
enum { HITS_ON = 0x00480830u, HITS_ARE_OVER = 0x004809D0u, EVERY = 12 };
PORT(004807c0) {
    SELF->spare[6] = 790;
    doing(1031);
    do_script(0x004EB838u);
}
static void hits_are_over(void) {
    switch (step_now()) {
    case 0:
        state_set(8);
        if (LEAVE) return;
        doing(0x100F);
        go_back(0x004EB850u);
        if (LEAVE) return;
        object_stop(AR6);
        if (!LEAVE) process_sleep(4, HITS_ARE_OVER, 1);
        return;
    case 1:
        fighter_stop(AR6);
        if (!LEAVE) process_sleep(8, HITS_ARE_OVER, 2);
        return;
    }
    move_over();
}
PORT(004809d0) { hits_are_over(); }
static void hits_again(void) {
    play_from_list(SOUNDS_2, R0 = 29);
    if (LEAVE) return;
    R0 = 22;
    try_blow(BLOWS_3);
}
PORT(004809a0) { hits_again(); }
static void hits_on(void) {
    while (step_now()) {
        if (round_is_over()) return;
        R5--;
        MATCHES = !R5;
        int now = !R5;
        if ((int32_t)R5 <= 0) R5 = EVERY;
        uint32_t frames = R5;
        if (now) {
            hits_again();
            if (LEAVE) return;
        }
        if (R7 == 1 || (int32_t)opponent_blows() >= 3) {
            if (!LEAVE) hits_are_over();
            return;
        }
        speed_up(F0 = 0.7_f);
        if (LEAVE) return;
        F7 = 0.6_f;
        steered();
        if (LEAVE) return;
        both_ports();
        R5 = frames;
        R2 = AR6 == fighter_1 ? 1 : 16;
        TESTED = R2 & R1;
        if (!TESTED) {
            move_over();
            return;
        }
    }
    process_sleep(1, HITS_ON, 1);
}
PORT(00480830) { hits_on(); }
PORT(00480800) {
    play_from_list(SOUNDS_2, R0 = 29);
    if (LEAVE) return;
    R5 = EVERY;
    hits_on();
}
PORT(0047d6c0) { do_script(0x004EB440u); }
PORT(00484140) { do_script(0x004EC820u); }
PORT(0047dc10) { OBJECT(AR6)->velocity.x = F0 = OBJECT(AR6)->velocity.x * 0.6_f; }

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

/* ---- Kung Lao: through the ground (40022, from there 4002a), and a spin with his hat (40025) ------------------------------------------------------------------------------- */

static void falls_and_over(void) { in_air_and_over(0x0011B3C0u); }
PORT(0011b3c0) { falls_and_over(); }
#define DIVES 0x0011B1A0u
static void dives(void) {
    switch (step_now()) {
    case 0:
        opponent_place();
        F6 = F0;
        F7 = F1;
        animation_waits(JUMP);
        R5 = 17;
        frame_go(17);
        if (LEAVE) return;
        F4 = -4.0_f;
        process_call(until_higher, DIVES, 1);
        return;
    case 1:
        F0 = OBJECT(AR6)->position.y = 0.0_f;
        F0 = F6;
        F1 = F7;
        appear_behind();
        face_opponent();
        break;
    default:
        F0 = OBJECT(AR6)->position.y;
        F1 = OBJECT(AR6)->ground;
        if (!(F0 > F1)) {
            AR0 = golds_ref(0x8C32917C);
            set_moves();
            F0 = OBJECT(AR6)->fall = 0.02_f;
            falls_and_over();
            return;
        }
    }
    process_sleep(1, DIVES, 2);
}
PORT(0011b1a0) { dives(); }
static void dive_begins(void) {
    sway();
    show_first();
    if (LEAVE) return;
    doing(547);
    R2 = 0x1DA1;
    play_numbered();
    OBJECT(AR6)->velocity.y = -0.2_f;
}
PORT(0011b460) { dive_begins(); if (!LEAVE) dives(); }
PORT(0011b500) {
    if (!step_now()) {
        dive_begins();
        if (LEAVE) return;
        F4 = -4.0_f;
        process_call(until_higher, 0x0011B500u, 1);
        return;
    }
    F0 = OBJECT(AR6)->position.y = 0.0_f;
    OBJECT(AR6)->velocity.y = -0.2_f;
    dives();
}

/* What goes round him while he spins. */
#define SPIN_CLOUD 0x0011B680u
PORT(0011b680) {
    if (!step_now()) {
        AR1 = golds_ref(0x8C5709CC);
        object_from_model();
        if (LEAVE) return;
        OBJECT(AR0)->position = OBJECT(AR6)->position;
        AR1 = OBJECT(AR0)->parts;
        PART(AR1)->number = 1;
        R0 = PART(AR1)->flags |= 0x600;
        object_show_world(AR0);
        if (LEAVE) return;
        AR4 = AR0;
    } else {
        AR0 = AR4;
        F0 = OBJECT(AR6)->position.x;
        F1 = OBJECT(AR6)->position.z;
        OBJECT(AR0)->position.x = F0;
        OBJECT(AR0)->position.z = F1;
        R0 = VIEW(struct process, AR5)->doing;
        if (R0 != 548) {
            object_free(AR0);
            process_end();
            return;
        }
    }
    process_sleep(1, SPIN_CLOUD, 1);
}
#define SPINS 0x0011B880u
#define SPIN_HITS 0x0011BA60u
PORT(0011b800) {
    doing(548);
    R2 = 0x1DA6;
    play_numbered();
    AR5 = AR7;
    process_start(SPIN_CLOUD, 169);
    do_script(golds(0x8C329194));
}
static void spin_blocked(void) {
    if (step_now()) {
        happens_now(8);
        move_over();
        return;
    }
    doing(0x1015);
    R0 = 7;
    opponent_reacts();
    if (LEAVE) return;
    state_set(8);
    fighter_stop(AR6);
    animation_runs(REF(0x004FDE08u));
    process_sleep(60, 0x0011BC20u, 1);
}
PORT(0011bc20) { spin_blocked(); }
static void spin_hits(void) {
    switch (step_now()) {
    case 0:
        opponent_guards();
        if (FLAGS & CARRY) {
            spin_blocked();
            return;
        }
        R0 = 5;
        after_finish(0x004E19D8u /* 00431700 */);
        R0 = 34;
        opponent_reacts();
        if (LEAVE) return;
        play_from_list(SOUNDS_2, 62);
        if (!LEAVE) process_sleep(2, SPIN_HITS, 1);
        break;
    case 1:
        doing(0);
        F0 = 0.12_f;
        take_health();
        if (LEAVE) return;
        happens_now(8);
        AR0 = SELF->opponent;
        R0 = EDIT(struct process, AR0)->blows += 1;             /* the game means his process, but this is his object */
        process_sleep(1, SPIN_HITS, 2);
        break;
    default:
        move_over();
    }
}
PORT(0011ba60) { spin_hits(); }
static void spin_sound(void) {
    R1 = SELF->spare[6] - 1;
    if (!R1) R1 = 20;
    SELF->spare[6] = R1;
    if (R1 != 20) return;
    R2 = 0x1DA6;
    play_numbered();
}
PORT(0011bd40) { spin_sound(); }
PORT(0011b880) {
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 40;
        break;
    case 1:
        F0 = apart;
        if (1.0_f > F0) {
            spin_hits();
            return;
        }
        spin_sound();
        if (LEAVE) return;
        speed_up(F0 = 0.6_f);
        F7 = 1.0_f;
        steered();
        both_ports();
        if (lets_go(2)) {                          /* either of two buttons keeps it going */
        } else if (lets_go(4)) {
        } else {
            fighter_stop(AR6);
            state_set(8);
            process_sleep(12, SPINS, 2);
            return;
        }
        break;
    default:
        happens_now(20);
        move_over();
        return;
    }
    process_sleep(1, SPINS, 1);
}

/* ---- Cyrax: he falls to pieces and is somewhere else (40023), and grips from above (4002b) ----------------------------------------------------------------------------------- */

/* The pieces: a list of models, each with a process of its own. */
enum { PIECES = golds(0x8C32946C) };
static void piece_ahead(fixed speed) {
    F0 = speed;
    AR0 = VIEW(struct process, AR5)->toward_x;
    F6 = *VIEW(fixed, AR0);
    AR0 = VIEW(struct process, AR5)->toward_z;
    F7 = *VIEW(fixed, AR0);
    F6 = F6 * speed;
    F7 = speed * F7;
    OBJECT(AR6)->velocity.x = F6;
    OBJECT(AR6)->velocity.z = F7;
}
PORT(0011c3a0) { piece_ahead(F0); }
#define PIECE 0x0011C420u
PORT(0011c420) {
    if (!step_now()) {
        R0 = R4;
        part_to_model();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            AR6 = AR0;
            piece_ahead(R5 & 1 ? -0.1_f : 0.1_f);
            OBJECT(AR6)->velocity.y = (int32_t)R5 > 5 ? 0.1_f : -0.1_f;
            process_sleep(45, PIECE, 1);
            return;
        }
    } else {
        object_free_quietly(AR6);
    }
    process_end();
}
static void to_pieces(void) {
    F6 = OBJECT(AR6)->velocity.x;
    F7 = OBJECT(AR6)->velocity.z;
    R5 = 0;
    for (uint32_t at = PIECES; GLOBAL(uint32_t, at) != 0xFFFFFFFFu; at += 4) {
        R4 = GLOBAL(uint32_t, at);
        R5++;
        AR2 = PIECE;
        R2 = 0;
        AR5 = AR7;
        process_create(AR2);
    }
}
PORT(0011c580) { to_pieces(); }
#define VANISHES 0x0011C660u
PORT(0011c660) {
    switch (step_now()) {
    case 0:
        animation_runs(golds_ref(0x8C558E34));
        doing(546);
        process_sleep(10, VANISHES, 1);
        break;
    case 1:
        R2 = 0x1CC0;
        play_numbered();
        orange_flash();
        if (LEAVE) return;
        to_pieces();
        R0 = OBJECT(AR6)->flags ^= HIDDEN;
        process_sleep(20, VANISHES, 2);
        break;
    case 2:
        fighter_stop(AR6);
        opponent_place();
        appear_behind();
        face_opponent();
        fighter_stand(AR6);
        process_sleep(10, VANISHES, 3);
        break;
    case 3:
        R2 = 0x1CC0;
        play_numbered();
        process_sleep(5, VANISHES, 4);
        break;
    default:
        R0 = OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
        happens_now(4);
        next_move();
    }
}

PORT(0011d440) {
    doing(552);
    R2 = 0x1E0A;
    play_numbered();
    do_script(golds(0x8C3294D8));
}
static void drops_and_over(void) { in_air_and_over(0x0011D520u); }
PORT(0011d520) { drops_and_over(); }
PORT(0011d4a0) {
    AR0 = golds_ref(0x8C3294F8);
    set_moves();
    F0 = OBJECT(AR6)->fall = 0.02_f;
    drops_and_over();
}
PORT(0011d5c0) {
    R0 = 14;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    if (!(FLAGS & CARRY)) {
        drops_and_over();
        return;
    }
    if (R7 == 1) {
        bounce_off();
        return;
    }
    face_opponent();
    may_touch = R0 = 90;
    R0 = 8;
    opponent_suffers();
    if (LEAVE) return;
    take_hold();
    if (LEAVE) return;
    R2 = 0x1CE3;
    play_numbered();
    do_script(golds(0x8C329510));
}
PORT(0011d7e0) { both_fall(0.02_f); }
PORT(0011d6c0) { set_hook(0x0011D7E0u); do_script(golds(0x8C329534)); }
PORT(0011d700) {
    clear_hook();
    AR0 = SELF->opponent;
    F0 = OBJECT(AR6)->fall = 0.02_f;
    OBJECT(AR0)->fall = F0;
    stack_push(0x0011D7A0u);
    wait_to_land();
}
PORT(0011d7a0) { hurts_and_jumps_back(); }

/* ---- Mileena: a roll (40024), and down from above on his other side (40026) ------------------------------------------------------------------------------------------------------ */

static void bounce_off_flat(void) {
    both_apart(0.5_f);
    if (LEAVE) return;
    leap(-0.0075_f, -0.075_f, 0.007_f);
    falls(0x0047FFA0u);
}
#define MILEENA_ROLLS 0x0011CDC0u
PORT(0011cdc0) {
    uint32_t next = 2;
    switch (step_now()) {
    case 0:
        happens_now(21);
        doing(544);
        R2 = 0x1E0F;
        play_numbered();
        animation_waits(SOMERSAULT);
        process_call(play_fast, MILEENA_ROLLS, 1);
        return;
    case 1:
        F0 = OBJECT(AR6)->position.y = -0.5_f;
        F7 = OBJECT(AR6)->spin.x = 0.4_f;
        go_towards(F0 = 0.2_f);
        R5 = 24;
        break;
    case 2: {
        uint32_t r5 = R5;
        R0 = 39;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        R5 = r5;
        if (FLAGS & CARRY) {
            if (R7 == 1) {
                bounce_off();
                return;
            }
            R5 = 8;
            next = 3;
        } else {
            if (!--R5) goto over;
        }
        break;
    }
    case 3:
        if (!--R5) goto over;
        next = 3;
        break;
    default:
        face_opponent();
        move_over();
        return;
    }
    process_sleep(1, MILEENA_ROLLS, next);
    return;
over:
    unrolled();
    if (LEAVE) return;
    fighter_stop(AR6);
    fighter_stand(AR6);
    process_call(play_back_from_here, MILEENA_ROLLS, 4);
}

PORT(0011d240) { tries_from_air(golds(0x8C3294A0)); }
PORT(0011d200) {
    if (R7 == 1) bounce_off_flat();
    else do_script(0x004EB280u);
}
PORT(0011d280) {
    if (!step_now()) {
        sway();
        show_first();
        if (LEAVE) return;
        doing(545);
        R2 = 0x1E0A;
        play_numbered();
        OBJECT(AR6)->velocity.y = 0.2_f;
        F4 = 0.0_f;
        process_call(until_lower, 0x0011D280u, 1);
        return;
    }
    OBJECT(AR6)->position.y = -4.0_f;
    happens_now(4);
    F0 = 0.8_f;
    F1 = 0.0_f;
    before_opponent();
    if (LEAVE) return;
    face_opponent();
    do_script(golds(0x8C3294B8));
}

/* ---- Kitana: her fans lift the opponent (40027) ------------------------------------------------------------------------------------------------------------------------------------ */

static void go_backwards(fixed speed) { F0 = -speed; go_towards(F0); }
#define LIFTS 0x0011A960u
#define FAN_WIND 0x0011AD60u
enum { LIFT_LEFT = 12 };                           /* where in the process the time is */
PORT(0011a900) { doing(279); may_touch = R0 = 1; do_script(golds(0x8C329130)); }
PORT(0011ace0) { /* what each ring of the wind does by itself: it fades and grows */
    part_shade(AR1);
    if (paused_by) return;
    R0 = MOTION(AR1)->shade -= 8;
    F0 = MOTION(AR1)->size += 0.05_f;
}
static void wind_ring(void) {
    ref she = AR6;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    R0 = 10;
    motion_with(10);
    if (!(FLAGS & ZERO)) {
        AR2 = AR1;
        if (object_from_script(golds_ref(0x8C32914C))) {
            struct object *ring = OBJECT(AR6);
            const fixed *hand = VIEW(fixed, AR2);
            ring->kind = 171;
            F0 = ring->position.x = hand[15];
            F0 = ring->position.y = hand[16];
            F0 = ring->position.z = hand[17];
            ring->velocity.y = -0.01_f;
            ref made = AR0;
            go_backwards(-0.01_f);
            AR0 = made;
            ring->fall = 0.4_f;
            R5 = OBJECT(she)->flags & MIRRORED;
            R0 = ring->flags |= R5;
            AR1 = OBJECT(AR0)->parts;
            PART(AR1)->number = 1;
            R0 = PART(AR1)->flags |= 0x600;
            AR0 = ring->parts;
            AR1 = PART(AR0)->motion;
            MOTION(AR1)->flags |= SIZED;
            MOTION(AR1)->size = 0.7_f;
            MOTION(AR1)->shade = 255;
            R0 = MOTION(AR1)->draw = 0x0011ACE0u;
            AR0 = AR6;
            list_append(drawn_fe0c, AR0);
        }
        if (LEAVE) return;
    }
    AR6 = she;
}
PORT(0011afa0) { wind_ring(); }
static int wind_ring_now(void) {              /* every sixteenth frame */
    if (!--AR4) {
        wind_ring();
        AR4 = 16;
    }
    return !LEAVE;
}
static void fan_picture(void) {               /* the next of 18 */
    pose();
    if (LEAVE) return;
    R0 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R0 > 18) R0 = 0;
}
PORT(0011a960) {
    switch (step_now()) {
    case 0:
        AR5 = AR7;
        process_start(FAN_WIND, 129);
        SELF->local[LIFT_LEFT] = 96;
        R2 = 0x1D15;
        play_numbered();
        AR4 = 1;
        process_sleep(1, LIFTS, 1);
        return;
    case 1:
        if (!wind_ring_now()) return;
        fan_picture();
        if (LEAVE) return;
        R0 = opponent_doing() & 0xF00;
        if (R0 != 512) {
            OBJECT(AR6)->frame = (int32_t)R0;
            R0 = 37;
            try_blow(BLOWS_4);
            if (LEAVE) return;
            if (FLAGS & CARRY) {
                if (R7 != 1) SELF->local[LIFT_LEFT] = 48;
                break;
            }
        }
        R0 = --SELF->local[LIFT_LEFT];
        if ((int32_t)R0 >= 0) {
            process_sleep(1, LIFTS, 1);
            return;
        }
        goto over;
    case 2:
        R0 = --SELF->local[LIFT_LEFT];
        if ((int32_t)R0 < 0) {
            AR5 = SELF->opponent;
            F0 = OBJECT(AR5)->position.y;
            if (!(F0 > -2.8_f)) goto over;
        }
        break;
    default:
        doing(0);
        move_over();
        return;
    }
    if (!wind_ring_now()) return;
    fan_picture();
    if (LEAVE) return;
    OBJECT(AR6)->frame = (int32_t)R0;
    process_sleep(1, LIFTS, 2);
    return;
over:
    animation_waits(golds_ref(0x8C558FB4));
    R5 = 13;
    frame_go(13);
    if (!LEAVE) process_call(play_back_from_here, LIFTS, 3);
}
/* The wind round her, as long as she is at it. */
PORT(0011ad60) {
    switch (step_now()) {
    case 0: {
        missile_begins();
        aims();
        AR1 = golds_ref(0x8C5705CC);
        object_from_model();
        if (LEAVE) return;
        object_show_world(AR0);
        if (LEAVE) return;
        OBJECT(AR0)->kind = 67;
        OBJECT(AR0)->spin.z = -0.2_f;
        const struct vector *she = &OBJECT(AR6)->position;
        F0 = she->x;
        F1 = she->y + -0.2_f;
        F2 = she->z;
        OBJECT(AR0)->position = vector{F0, F1, F2};
        AR1 = OBJECT(AR0)->parts;
        PART(AR1)->number = 1;
        R0 = PART(AR1)->flags |= 0x600;
        AR4 = AR6;
        AR6 = AR0;
        process_sleep(1, FAN_WIND, 1);
        return;
    }
    case 1:
        break;
    default: {
        AR0 = AR6;
        AR6 = AR4;
        const struct vector *she = &OBJECT(AR6)->position;
        F0 = she->x;
        F1 = she->y + -0.2_f;
        F2 = she->z;
        OBJECT(AR0)->position = vector{F0, F1, F2};
        AR4 = AR6;
        AR6 = AR0;
        R0 = VIEW(struct process, AR5)->doing;
        if (R0 != 279) {
            object_free_quietly(AR6);
            process_end();
            return;
        }
    }
    }
    process_sleep(1, FAN_WIND, 2);
}

/* ---- Sektor: up from under the ground, with a fist (40028) ------------------------------------------------------------------------------------------------------------------------------ */

#define FROM_UNDER 0x0011CAA0u
#define FIST_FALLS 0x0011C860u
static void still_up(void) { F0 = OBJECT(AR6)->position.y; F1 = OBJECT(AR6)->ground; }
static void falls_on(fixed fall) { animation_runs(golds_ref(0x8C558DEC)); F0 = OBJECT(AR6)->fall = fall; }
static void fist_falls(void) {
    uint32_t next;
    switch (step_now()) {
    case 0:
        R2 = 0x40000000;                           /* 2.0 */
        if (R7 == 1) {
            state_clear(0x20);
            next = 1;
            break;
        }
        R0 = 202;
        opponent_reacts();
        if (LEAVE) return;
        state_set(0x20);
        next = 2;
        break;
    case 1:
        still_up();
        if (F0 > F1) {
            state_clear(0x20);
            next = 1;
            break;
        }
        falls_on(0.01_f);
        next = 3;
        break;
    case 2:
        still_up();
        if (F0 > F1) {
            next = 2;
            break;
        }
        falls_on(0.02_f);
        next = 3;
        break;
    default:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            state_clear(0x20);
            face_opponent();
            move_over();
            return;
        }
        next = 3;
    }
    process_sleep(1, FIST_FALLS, next);
}
PORT(0011c860) { fist_falls(); }
static void from_under(void) {
    uint32_t next = 2;
    switch (step_now()) {
    case 0:
        show_first_picture(golds_ref(0x8C558F60));
        if (LEAVE) return;
        R2 = 0x1E9B;
        play_numbered();
        doing(551);
        state_set(0x20);
        OBJECT(AR6)->velocity.y = 0.1_f;
        F4 = 0.0_f;
        process_call(until_lower, FROM_UNDER, 1);
        return;
    case 1:
        animation_runs(golds_ref(0x8C558DD4));
        F0 = OBJECT(AR6)->position.y = 0.0_f;
        opponent_place();
        appear_behind();
        F0 = -0.2_f;
        F1 = 0.0_f;
        before_opponent();
        if (LEAVE) return;
        OBJECT(AR6)->velocity.y = -0.15_f;
        F0 = OBJECT(AR6)->fall = 0.0_f;
        animation_runs(golds_ref(0x8C558DE0));
        break;
    case 2:
        R0 = 40;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            fist_falls();
            return;
        }
        still_up();
        if (F0 > F1) {
            break;
        }
        falls_on(0.01_f);
        next = 3;
        break;
    default:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            state_clear(0x20);
            face_opponent();
            move_over();
            return;
        }
        next = 3;
    }
    process_sleep(1, FROM_UNDER, next);
}
PORT(0011caa0) { from_under(); }

/* ---- Baraka: his blades (40029) ------------------------------------------------------------------------------------------------------------------------------------------------------------- */

/* They are parts of their own, with numbers below zero, that take the place of his hands. */
struct blade { uint32_t hand; int32_t number; ref model; };
static const struct blade blades[2] = {{8, -28, golds_ref(0x8C570B6C)}, {7, -29, golds_ref(0x8C570B8C)}};
void blades_out(void) {
    for (int i = 0; i < 2; i++) {
        for (;;) {
            R0 = (uint32_t)blades[i].number;
            object_find_part(AR6, R0);
            if (!(FLAGS & ZERO)) break;
            R0 = blades[i].hand;
            AR0 = part_with(AR6, R0);
            AR2 = AR0;
            AR1 = blades[i].model;
            parts_from_model();
            if (FLAGS & ZERO) {
                if (i == 0) break;
                /* the second one it tries again and again */
                continue;
            }
            R0 = PART(AR0)->number = (uint32_t)blades[i].number;
            R0 = PART(AR2)->flags |= UNSEEN;
            AR1 = AR2;
            list_prepend(AR1, AR0);
            break;
        }
    }
    R2 = 0x1C02;
    play_numbered();
}
PORT(0014f540) { blades_out(); }
void blades_in(void) {
    for (int i = 0; i < 2; i++) {
        R0 = blades[i].hand;
        AR0 = part_with(AR6, R0);
        if (!AR0) continue;
        PART(AR0)->flags &= ~4u;
        R0 = (uint32_t)blades[i].number;
        object_find_part(AR6, R0);
        if (!(FLAGS & ZERO)) part_free(AR0, AR6);
    }
}
PORT(0014f6c0) { blades_in(); }

#define BLADES 0x0011BE20u
#define BLADES_HIT 0x0011C060u
PORT(0011bdc0) { move_script(550, golds(0x8C3291AC)); }
static void blade_sound(void) {
    R0 = 34;
    R1 = SELF->spare[6] - 1;
    if (!R1) R1 = 10;
    SELF->spare[6] = R1;
    if (R1 == 10) play_from_list(SOUNDS_2, 34);
}
PORT(0011c320) { blade_sound(); }
static void blades_blocked(void) {
    if (step_now()) {
        happens_now(8);
        move_over();
        return;
    }
    doing(0x1015);
    R0 = 7;
    opponent_reacts();
    if (LEAVE) return;
    state_set(8);
    fighter_stop(AR6);
    blades_in();
    animation_runs(REF(0x004FDE08u));
    process_sleep(60, 0x0011C200u, 1);
}
PORT(0011c200) { blades_blocked(); }
static void blades_on(void);
static void blades_hit(void) {
    switch (step_now()) {
    case 0:
        opponent_guards();
        if (FLAGS & CARRY) {
            blades_blocked();
            return;
        }
        R0 = 5;
        after_finish(0x004E19D8u /* 00431700 */);
        R0 = 206;
        opponent_reacts();
        if (LEAVE) return;
        R2 = 0x1C48;
        play_numbered();
        process_sleep(2, BLADES_HIT, 1);
        break;
    case 1:
        doing(0);
        F0 = 0.12_f;
        take_health();
        if (LEAVE) return;
        happens_now(8);
        process_sleep(1, BLADES_HIT, 2);
        break;
    default:
        opponent_blows();
        if ((int32_t)R0 > 2) {
            blades_in();
            move_over();
        } else {
            blades_on();
        }
    }
}
PORT(0011c060) { blades_hit(); }
static void blades_on(void) {
    enum { UNTIL_NEXT = 15 };                      /* where in the process the frames are until he may hit again */
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 20;
        R5 = SELF->local[UNTIL_NEXT] = 8;
        process_sleep(1, BLADES, 1);
        return;
    case 1:
        R5 = --SELF->local[UNTIL_NEXT];
        if (!R5) {
            R5 = SELF->local[UNTIL_NEXT] = 8;
            R0 = opponent_doing() & 0xF00;
            if (R0 != 512) {
                F0 = apart;
                if (1.5_f > F0) {
                    blades_hit();
                    return;
                }
            }
        }
        blade_sound();
        if (LEAVE) return;
        opponent_blows();
        if ((int32_t)R0 <= 2) {
            speed_up(F0 = 0.6_f);
            F7 = 1.0_f;
            steered();
            both_ports();
            R2 = AR6 == fighter_1 ? 32 : 0x2000;
            if (R2 & R0) {
                process_sleep(1, BLADES, 1);
                return;
            }
        }
        fighter_stop(AR6);
        state_set(8);
        blades_in();
        process_sleep(1, BLADES, 2);
        return;
    default:
        happens_now(20);
        move_over();
    }
}
PORT(0011be20) { blades_on(); }
#endif
