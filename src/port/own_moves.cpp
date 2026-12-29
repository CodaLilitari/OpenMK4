/* States a fighter can be put into by number (STATES, moves.cpp) that only some of the characters have a use for.
 *
 * Whose they are is to be seen in what they do, or in the lists the computer chooses its moves from (0x004E2850 on).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "roster.h"
#include "scenes.h"

/* ---- Scorpion's fire ----------------------------------------------------------------------------------------------- */

enum { BREATHES_FIRE = 277 };
PORT(00468660) { doing(BREATHES_FIRE); do_script(0x004E8B40u); }

#define FIRE_STRIKES 0x00468A00u
PORT(00468a00) {                            /* for 30 frames, unless he does something else before that */
    if (!step_now()) {
        missile_begins();
        R5 = 30;
    } else if (!--R5) {
        process_end();
        return;
    } else {
    }
    uint32_t frames = R5;
    R0 = 30;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = frames;
    if (!(FLAGS & CARRY)) {
        R0 = VIEW(struct process, AR4)->doing;
        if (R0 == BREATHES_FIRE) {
            process_sleep(1, FIRE_STRIKES, 1);
            return;
        }
    }
    process_end();
}
static void fire_strikes(void) {
    process_start(FIRE_STRIKES, 114);
    EDIT(struct process, AR0)->ar4 = AR7;
}
#define FIRE 0x00468690u
PORT(00468690) {                           /* faster if the opponent does not block low (guess: bit 4 of his state) */
    switch (step_now()) {
    case 0:
        R0 = 15;
        scene_sound();
        if (LEAVE) return;
        breathes_fire();
        AR0 = SELF->opponent;
        R1 = VIEW(struct object, AR0)->state;
        if (R1 & 4) {
            R5 = 16;
            process_call(play_until, FIRE, 1);
        } else {
            R5 = 18;
            process_call(play_faster_until, FIRE, 3);
        }
        return;
    case 1:
        fire_strikes();
        R5 = 28;
        process_call(play_until, FIRE, 2);
        return;
    case 3:
        fire_strikes();
        R5 = 28;
        process_call(play_faster_until, FIRE, 4);
        return;
    }
    mouth_closed();
    do_script(0x004E8B80u);
}
PORT(00468930) {
    uint32_t step = step_now();
    if (!step) {
        mask_on();
        process_call(play_from_next, 0x00468930u, 1);
    } else if (step == 1) {
        move_over();
    } else {
        process_sleep(1, 0x00468930u, 2);
    }
}

/* ---- Cage's blow below the belt -------------------------------------------------------------------------------------- */

#define LOW_BLOW 0x00468AF0u
static void in_vain(void) {
    switch (step_now()) {
    case 0: process_sleep(20, 0x00468EA0u, 1); return;
    case 1: process_call(play_back_from_here, 0x00468EA0u, 2); return;
    default: move_over();
    }
}
PORT(00468ea0) { in_vain(); }
PORT(00468af0) {
    uint32_t frames;
    switch (step_now()) {
    case 0:
        doing(272);
        play_from_list(SOUNDS_2, R0 = 9);
        if (LEAVE) return;
        animation_waits(GLOBAL(ref, 0x005409D0u));
        R5 = 5;
        process_call(play_from_first_until, LOW_BLOW, 1);
        return;
    case 1:
        AR0 = SELF->opponent_process;
        R0 = moves_like(VIEW(struct process, AR0)->character);
        if (!is_woman(R0)) {
            opponent_doing();
            if (R0 != 0x1014) {
                R5 = 11;
                process_call(play_until, LOW_BLOW, 2);
                return;
            }
        }
        in_vain();
        return;
    case 2:
        R5 = 3;
        break;
    case 3:
        frame_go_next();
        if (LEAVE) return;
        if (!--R5) goto done;
        break;
    case 4:
        R5 = 14;
        process_call(play_until, LOW_BLOW, 5);
        return;
    default:                                       /* some times up and down */
        if (!--R4) {
            do_script(0x004E8B90u);
            return;
        }
        goto again;
    }
    frames = R5;
    R0 = 27;
    try_blow(BLOWS_4);
    if (LEAVE) return;
    R5 = frames;
    if (!(FLAGS & CARRY)) {
        process_sleep(1, LOW_BLOW, 3);
        return;
    }
done:;
    frames = R7 == 1 ? 12 : 5;
    doing(0x100E);
    state_set(8);
    R4 = frames;
again:
    R5 = 12;
    process_call(play_back_until, LOW_BLOW, 4);
}

/* ---- Jax's blow on the ground ------------------------------------------------------------------------------------------ */

#define GROUND_BLOW 0x00468F50u
PORT(00468f50) {
    switch (step_now()) {
    case 0:
        doing(257);
        animation_waits(REF(0x004FE27Cu));
        R5 = 15;
        process_call(play_until_fast, GROUND_BLOW, 1);
        return;
    case 1:
        process_start(0x00412CD0u, 139);
        R5 = 35;
        process_call(play_until, GROUND_BLOW, 2);
        return;
    case 2:
        process_start(0x00412920u, 138);
        play_from_list(SOUNDS_2, R0 = 80);
        if (LEAVE) return;
        shake(R4 = 3);
        opponent_in_air();
        if (!(FLAGS & CARRY)) {
            F0 = 0.14_f;
            take_health();
            if (LEAVE) return;
            R0 = 136;
            opponent_reacts();
            if (LEAVE) return;
        }
        R5 = 38;
        process_call(play_until, GROUND_BLOW, 3);
        return;
    case 3:
        R4 = 10;                                   /* he trembles */
        break;
    case 4:
        frame_go(R5 = 38);
        if (!LEAVE) process_sleep(1, GROUND_BLOW, 5);
        return;
    case 5:
        if (--R4) {
            break;
        }
        process_call(play_from_here, GROUND_BLOW, 6);
        return;
    default:
        move_over();
        return;
    }
    frame_go(R5 = 37);
    if (!LEAVE) process_sleep(1, GROUND_BLOW, 4);
}

/* ---- a step to the side ----------------------------------------------------------------------------------------------- */

#define side_wanted_1 GLOBAL(uint32_t, 0x00541804u)        /* which side, if the player of the fighter has asked for one: 1 or 2 */
#define side_wanted_2 GLOBAL(uint32_t, 0x00541808u)
static void side_step(void) {
    enum { ONE_SIDE = REF(0x004EA040u), OTHER_SIDE = REF(0x004EA050u) };       /* how fast, for go_four_ways */
    play_from_list(SOUNDS_2, R0 = 82);
    if (LEAVE) return;
    happens_now(10);
    uint32_t wanted;
    if (AR7 == fighter_1_process && (wanted = side_wanted_1)) {
        AR3 = wanted == 1 ? OTHER_SIDE : ONE_SIDE;
        side_wanted_1 = 0;
    } else if (AR7 == fighter_2_process && (wanted = side_wanted_2)) {
        AR3 = wanted == 1 ? OTHER_SIDE : ONE_SIDE;
        side_wanted_2 = 0;
    } else {
        AR2 = ONE_SIDE;
        AR3 = OTHER_SIDE;
        R5 = 0;
        test_down_held();
        if (FLAGS & CARRY) {
            R5 = 1;
            AR3 = AR2;
        }
    }
    AR0 = AR3;
    go_four_ways();
    animation_waits(REF(0x004FEB7Cu));
    opponent_in_air();
    if (FLAGS & CARRY) {
        speed_up(F0 = 0.3_f);
    }
    if (R5) play_from_first();
    else play_back();
}
PORT(00469330) { side_step(); }
PORT(00469320) { side_step(); }
PORT(004694a0) { speed_up(F0 = 0.3_f); }
PORT(004692a0) {
    if (step_now()) next_move();
    else process_call(side_step, 0x004692A0u, 1);
}

/* ---- the weapon out of the other's hand --------------------------------------------------------------------------------- */

#define DISARMS 0x00469CD0u
PORT(00469cd0) {
    switch (step_now()) {
    case 0:
        doing(1025);
        play_from_list(SOUNDS_2, R0 = 37);
        if (LEAVE) return;
        animation_waits(REF(0x004FDDC0u));
        R5 = 10;
        process_call(play_from_first_until, DISARMS, 1);
        return;
    case 1:
        AR0 = SELF->opponent_process;
        R0 = VIEW(struct process, AR0)->weapon;
        if (!R0) break;
        R0 = SELF->weapon;
        if (R0) break;
        R0 = 11;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (!(FLAGS & CARRY) || R7 == 1) break;
        R5 = 30;
        process_sleep(1, DISARMS, 2);
        return;
    case 2: {                                      /* he waits for it to fly past him */
        process_find_id(R0 = 112);
        if (FLAGS & ZERO) break;
        AR1 = VIEW(struct process, AR0)->ar6;
        AR2 = SELF->opponent;
        if (AR2 != AR1) break;
        ref flies = AR0;
        AR4 = VIEW(struct process, AR0)->ar4;
        F0 = OBJECT(AR6)->position.x;
        F1 = OBJECT(AR6)->position.z;
        F2 = OBJECT(AR4)->position.x;
        F3 = OBJECT(AR4)->position.z;
        F2 = F2 - F0;
        F3 = F3 - F1;
        F2 = F2 * F2;
        F3 = F3 * F3;
        F2 = F3 + F2;
        if (0.5_f > F2) {
            AR2 = flies;
            process_stop();
            AR0 = AR4;
            take_weapon();
        } else if (--R5) {
            process_sleep(1, DISARMS, 2);
            return;
        }
        if (!LEAVE) move_over();
        return;
    }
    case 3:
        process_sleep(32, DISARMS, 4);
        return;
    case 4:
        fighter_stop(AR6);
        process_sleep(16, DISARMS, 5);
        return;
    default:
        move_over();
        return;
    }
    fighter_stop(AR6);
    process_call(play_from_here, DISARMS, 3);
}
PORT(0046a070) {                           /* with a weapon in his hand (guess: he ducks with it) */
    switch (step_now()) {
    case 0:
        AR0 = SELF->weapon;
        R0 = *VIEW(uint32_t, AR0);
        if (R0 == A_ROCK) {
            R4 = 0x20012;
            do_move();
            return;
        }
        doing(0x2006);
        animation_waits(REF(0x004FE738u));
        process_call(play_three, 0x0046A070u, 1);
        return;
    case 1:
        state_clear(8);
        process_call(play_from_here, 0x0046A070u, 2);
        return;
    default:
        ducked_at_once();
    }
}

/* ---- somebody else --------------------------------------------------------------------------------------------------------- */

/* The announcer says his name. */
static void say_name(uint32_t character) {
    static const int16_t names[] = {3105, 3390, 3150, 3130, 3120, 3350, 3140, 3435, 3155, 3365, 3110, 3360, 3400, 3420, 3410, 3160};
    if (character < 16) play_sound(names[character]);
}
static void read_two(uint32_t first, uint32_t second) {     /* what belongs to two characters, from the disc */
    characters_read(first, second);
}

/* A picture asks for patience meanwhile, and nothing else moves. */
#define SHOWS_PATIENCE 0x004AA830u
void patience_over(void) {
    ref ar0 = AR0;
    AR0 = be_patient;
    object_free(AR0);
    be_patient = 0;
    AR0 = ar0;
}
PORT(004aa8d0) { patience_over(); }
void shows_patience(void) {
    if (step_now()) {
        paused_by = 0;
        process_return();
        return;
    }
    if (be_patient) {
        process_return();
        return;
    }
    patience_over();
    menu_centre(0x004D0250u, 100.0_f);
    be_patient = AR0;
    all_light = 256;
    paused_by = SHOWS_PATIENCE;
    process_sleep(4, SHOWS_PATIENCE, 1);
}
PORT(004aa830) { shows_patience(); }

/* He becomes another character. We know of nothing in the game that asks for one of these. */
static void becomes(void) {
    if (!step_now()) {
        SELF->character = GLOBAL(uint32_t, 0x00540A34u) = R0;
        process_call(shows_patience, 0x00469B30u, 1);
        return;
    }
    say_name(GLOBAL(uint32_t, 0x00540A34u));
    read_two(VIEW(struct process, fighter_1_process)->character, VIEW(struct process, fighter_2_process)->character);
    patience_over();
    happens_now(5);
    if (!LEAVE) next_move();
}
PORT(00469b30) { becomes(); }
PORT(00469a50) { R0 = SCORPION; becomes(); }
PORT(00469a60) { R0 = RAIDEN; becomes(); }
PORT(00469a70) { R0 = SONYA; becomes(); }
PORT(00469a80) { R0 = LIU_KANG; becomes(); }
PORT(00469a90) { R0 = SUB_ZERO; becomes(); }
PORT(00469aa0) { R0 = FUJIN; becomes(); }
PORT(00469ab0) { R0 = REIKO; becomes(); }
PORT(00469ac0) { R0 = JAREK; becomes(); }
PORT(00469ad0) { R0 = QUAN_CHI; becomes(); }
PORT(00469ae0) { R0 = TANYA; becomes(); }
PORT(00469af0) { R0 = REPTILE; becomes(); }
PORT(00469b00) { R0 = JAX; becomes(); }
PORT(00469b10) { R0 = CAGE; becomes(); }
PORT(00469b20) { R0 = KAI; becomes(); }

PORT(00469900) {                           /* he glows, and turns to the other side */
    switch (step_now()) {
    case 0:
        glow_add(smokes(who_is(AR6)) ? 0x303030 : 0x8000);
        glow_from(AR6);
        light_rises();
        R5 = 40;
        process_call(play_until, 0x00469900u, 1);
        return;
    case 1:
        R0 = OBJECT(AR6)->flags ^= HIDDEN;
        process_call(play_from_next, 0x00469900u, 2);
        return;
    default:
        next_move();
    }
}

/* Fights in pairs: whoever has lost makes room for the other one of his pair, who comes in with a leap. */
#define NEXT_OF_PAIR 0x004694B0u
PORT(004694b0) {
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        self->weapon = R0 = 0;
        process_sleep(4, NEXT_OF_PAIR, 1);
        return;
    }
    if (step == 1) {
        AR6 = AR5;
        if (AR5 != partner_1) {
            GLOBAL(uint32_t, 0x00533D30u) = 0;
            AR3 = fighter_2;
            fighter_2_process = AR7;
            fighter_2 = AR5;
            partner_2 = 0;
            R1 = character_2 = alternate_2;
            R0 = 2;
            AR0 = fighter_1_process;
            AR1 = fighter_1;
        } else {
            GLOBAL(uint32_t, 0x00538250u) = 0;
            AR3 = fighter_1;
            fighter_1_process = AR7;
            fighter_1 = AR5;
            partner_1 = 0;
            R1 = character_1 = alternate_1;
            R0 = 1;
            AR0 = fighter_2_process;
            AR1 = fighter_2;
        }
        self->character = R1;
        self->opponent_process = AR0;
        self->opponent = AR1;
        struct object *he = OBJECT(AR6);
        he->kind = R0;
        EDIT(struct process, self->opponent_process)->opponent = AR6;
        EDIT(struct process, self->opponent_process)->opponent_process = AR7;
        F1 = self->number[12];
        he->position.x = self->number[11];
        he->position.z = F1;
        he->position.y = F0 = -3.5_f;
        port_call(0x00478110u);                 /* the pictures beside the bars */
        if (LEAVE) return;
        fighter_free();
        if (LEAVE) return;
        fighter_ready();
        state_set(0x40);
        process_sleep(40, NEXT_OF_PAIR, 2);
        return;
    }
    if (step == 2) {
        process_call(shows_patience, NEXT_OF_PAIR, 3);
        return;
    }
    uint32_t first = VIEW(struct process, fighter_1_process)->character, second = VIEW(struct process, fighter_2_process)->character;
    if (first == SHINNOK || second == SHINNOK) read_two(character_1, character_2);          /* he may be somebody else at the moment */
    else read_two(first, second);
    patience_over();
    R2 = 0x1B58;
    play_numbered();
    R2 = 210;
    play_numbered();
    R2 = 185;
    play_numbered();
    wanted_begin();
    R0 = self->character;
    if (golds_name(R0)) play_sound((int32_t)golds_name(R0));
    else if (R0 != GORO && R0 != KITANA && R0 != NOOB_SAIBOT) play_from_list(SOUNDS_4, R0 = R0 + 38);
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
    state_clear(0x40);
    F0 = 0.009_f;
    F1 = 0.01_f;
    hop_back();
}

/* ---- he hangs in the air --------------------------------------------------------------------------------------------------- */

#define HANGS 0x0046A3D0u
static void sinks(void) {
    OBJECT(AR6)->fall = F0 = 0.002_f;
    stack_push(HANGS);
    wait_to_fall();
}
PORT(0046a390) { sinks(); }
PORT(0046a3d0) {                             /* slowly down and up again */
    uint32_t step = step_now();
    if (!step) {
        process_sleep(10, HANGS, 1);
    } else if (step == 1) {
        OBJECT(AR6)->fall = F0 = -0.002_f;
        process_call(wait_until_rising, HANGS, 2);
    } else if (step == 2) {
        process_sleep(10, HANGS, 3);
    } else {
        sinks();
    }
}
PORT(0046a2d0) {                             /* first he is carried up */
    uint32_t step = step_now();
    if (!step) {
        OBJECT(AR6)->fall = F0 = -0.01_f;
        process_sleep(1, 0x0046A2D0u, 1);
        return;
    }
    if (step == 1) {
        R5 = 10;
    } else {
        F0 = OBJECT(AR6)->fall;
        F1 = 0.001_f;
        OBJECT(AR6)->fall = F0 = F0 + F1;
        if (!--R5) {
            sinks();
            return;
        }
    }
    process_sleep(1, 0x0046A2D0u, 2);
}

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

PORT(00103e00) {
    doing(278);
    blades_out();
    if (!LEAVE) do_script(golds(0x8C327834));
}
/* Every AR3 frames a sound from a list of three, and with AR1 other than 1 blood as well. */
void tears(void) {
    if ((int32_t)--AR4 > 0) return;
    AR4 = AR3;
    AR0 = SELF->local[11] + 1;
    if ((int32_t)AR0 >= (int32_t)AR2) AR0 = 0;
    SELF->local[11] = AR0;
    if (AR1 == 1) {
        R2 = GLOBAL(uint32_t, golds(0x8C32785C) + 4 * AR0);
        play_numbered();
        return;
    }
    R0 = 16;
    uint32_t which = AR0;
    bleed();
    if (LEAVE) return;
    R2 = GLOBAL(uint32_t, golds(0x8C327868) + 4 * which);
    play_numbered();
}
/* He turns and turns with the blades out, for 129 frames at most: seven pictures of an animation of nineteen (0 to 18). */
#define BLADE_SPIN 0x00103F20u
static void next_of_spin(void) {
    pose();
    if (LEAVE) return;
    R0 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R0 > 18) R0 = 0;
    OBJECT(AR6)->frame = (int32_t)R0;
}
static int spins_on(void) {
    R0 = --SELF->spare[4];
    return (int32_t)R0 >= 0;
}
static void spin_over(void) {
    blades_in();
    do_script(golds(0x8C32784C));
}
PORT(00103f20) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        SELF->spare[4] = 128;
        SELF->spare[3] = 0;
        AR4 = 1;
        break;
    case 1:
        next_of_spin();
        if (LEAVE) return;
        R0 = 36;
        try_blow(BLOWS_4);
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            if (R7 == 1) {
                step = 2;                          /* blocked: he only turns on */
                break;
            }
            AR4 = 7;
            F6 = 0.8_f;
            goto cuts;
        }
        if (!spins_on()) {
            spin_over();
            return;
        }
        step = 0;
        break;
    case 2:
        next_of_spin();
        if (LEAVE) return;
        if (!spins_on()) {
            spin_over();
            return;
        }
        break;
    default:
        if (!spins_on()) {
            spin_over();
            return;
        }
    cuts:
        AR1 = 160;
        AR2 = 3;
        AR3 = 5;
        tears();
        next_of_spin();
        process_sleep(1, BLADE_SPIN, 3);
        return;
    }
    AR1 = 1;
    AR2 = 2;
    AR3 = 7;
    tears();
    process_sleep(1, BLADE_SPIN, step ? 2 : 1);
}

PORT(00104260) { blades_out(); if (!LEAVE) do_script(golds(0x8C327874)); }
PORT(001042a0) {
    switch (step_now()) {
    case 0:
        R4 = 3;
        R5 = 38;
        process_call(may_hit, 0x001042A0u, 1);
        return;
    case 1: process_call(play_from_next, 0x001042A0u, 2); return;
    default:
        blades_in();
        move_over();
    }
}
#define FAN_BLOW 0x00104400u
PORT(00104400) {
    enum { FAN = golds_ref(0x8C57058C), FAN_ITS_SIZE = golds_ref(0x8C5713BC) };      /* the second is a guess */
    switch (step_now()) {
    case 0:
        animation_waits(golds_ref(0x8C558DC8));
        AR1 = FAN;
        AR2 = FAN_ITS_SIZE;
        into_right_hand();
        play_from_list(SOUNDS_2, R0 = 29);
        if (LEAVE) return;
        R5 = 16;
        process_call(play_until_fast, FAN_BLOW, 1);
        return;
    case 1:
        AR1 = FAN;
        AR2 = FAN_ITS_SIZE;
        R4 = 3;
        R5 = 38;
        process_call(may_hit, FAN_BLOW, 2);
        return;
    case 2: process_call(play_from_next, FAN_BLOW, 3); return;
    default:
        lets_copies_go();
        move_over();
    }
}
PORT(00104760) {
    if (step_now()) move_over();
    else process_call(landing, 0x00104760u, 1);
}
#endif
