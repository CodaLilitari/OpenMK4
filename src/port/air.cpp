/* Jumps, and the blows a fighter can do in the air.
 *
 * Heights are negative: up is less. While he is in the air a hook runs for him every frame, for the sounds and for the
 * computer's choice of what to do there.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* ---- blows from the air ---------------------------------------------------------------------------------------------------------------------- */

/* A list of six: how many frames, the blow, the routine that tries it, and where to go on when it lands, when he is on
 * the ground, and when neither has come. */
struct tries { uint32_t frames, blow, tries, landed, grounded, over; };
#define TRYING 0x00470520u
#define lazy_blows GLOBAL(uint32_t, 0x005360A8u)   /* the number of frames is left to the routine */
static void try_from_air(void) {
    if (!step_now()) {
        R5 = VIEW(struct tries, AR4)->frames;
    } else {
        he_in_air();
        if (!(FLAGS & CARRY)) {
            doing_1006();
            AR0 = VIEW(struct tries, AR4)->grounded;
            port_go_on(AR0);
            return;
        }
        if (!--R5) {
            AR4 += 5;
            port_go_on(*VIEW(uint32_t, AR4));
            return;
        }
    }
    R0 = VIEW(struct tries, AR4)->blow;
    AR0 = VIEW(struct tries, AR4)->tries;
    R3 = lazy_blows;
    if (!lazy_blows) stack_push(R5);
    stack_push(AR4);
    port_call(AR0);
    if (LEAVE) return;
    AR4 = stack_pop();
    R5 = stack_pop();
    if (FLAGS & CARRY) {
        doing_1006();
        AR0 = VIEW(struct tries, AR4)->landed;
        port_go_on(AR0);
        return;
    }
    process_sleep(1, TRYING, 1);
}
PORT(00470520) { try_from_air(); }
void tries_from_air(uint32_t list) { AR4 = REF(list); try_from_air(); }
PORT(0046c840) { tries_from_air(0x004E9240u); }
PORT(0046dfe0) { tries_from_air(0x004E9420u); }
PORT(0046e0c0) { tries_from_air(0x004E9458u); }
PORT(0046e1a0) { tries_from_air(0x004E9490u); }

/* He comes down: in a flight like this the hooks do the rest. */
#define LANDS 0x0046E290u
static void lands_here(uint32_t routine) {      /* plays the landing, and the move is over */
    if (step_now()) move_over();
    else process_call(landing, routine, 1);
}
static void comes_down(void) {
    if (is_human(AR6)) {
        lands_here(0x0046E2D0u);
    } else {
        stack_push(0x0046E2D0u);
        look_and_go_on();
    }
}
PORT(0046e290) { comes_down(); }
PORT(0046e2d0) { lands_here(0x0046E2D0u); }
PORT(0046ab70) { lands_here(0x0046AB70u); }
PORT(0046c8c0) { lands_here(0x0046C8C0u); }
PORT(0046c940) { lands_here(0x0046C940u); }
PORT(0046e040) { lands_here(0x0046E040u); }
PORT(0046e120) { lands_here(0x0046E120u); }
PORT(0046e200) { lands_here(0x0046E200u); }
PORT(0046e4a0) { lands_here(0x0046E4A0u); }
PORT(0046e590) { lands_here(0x0046E590u); }
PORT(0046e680) { lands_here(0x0046E680u); }

/* What the opponent's process begins again with when he lands on him. */
#define ON_HIM 0x0046E350u
PORT(0046e350) {
    ref ar0 = AR0, ar1 = AR1;
    AR0 = AR1;
    AR1 = LANDS;
    process_restart();
    AR1 = ar1;
    AR0 = ar0;
}
static void on_landing(void) { SELF->on_landing = ON_HIM; }
static void air_script(uint32_t script) { on_landing(); do_script(script); }
PORT(0046e000) { state_clear(1); air_script(0x004E9440u); }
PORT(0046e0e0) { state_clear(1); air_script(0x004E9478u); }
PORT(0046e1c0) { state_clear(1); air_script(0x004E94B0u); }
PORT(0046e470) { air_script(0x004E9570u); }
PORT(0046e560) { air_script(0x004E95B8u); }
PORT(0046e650) { air_script(0x004E9600u); }
PORT(0046e7e0) { air_script(0x004E9688u); }
PORT(0046ef30) { air_script(0x004E9740u); }

/* He straightens up out of a turn in the air. */
static void straighten(void) {
    object_stop_turning(AR6);
    look_ahead();
    face_opponent();
    settle_height();
}
PORT(004704f0) { straighten(); }
static void air_blow(uint32_t what, uint32_t script) {
    state_clear(1);
    doing(what);
    straighten();
    do_script(script);
}
PORT(0046dfa0) { doing(1537); straighten(); do_script(0x004E93C0u); }
PORT(0046e3d0) { air_blow(1538, 0x004E94E8u); }

/* An animation from its beginning, for so many frames or until he is on the ground: carry says which. */
#define FALLING 0x004709D0u
static void what_then(void) { port_go_on(*VIEW(uint32_t, AR4)); }
static void while_falling(void) {                    /* AR4: a list of the animation, the frames, and what then */
    switch (step_now()) {
    case 0:
        AR0 = AR6;
        object_stop(AR0);
        AR0 = OBJECT(AR6)->animation = *VIEW(ref, AR4++);
        OBJECT(AR6)->frame = 0;
        R5 = *VIEW(uint32_t, AR4++);
        frame_go(R0 = 0);
        if (!LEAVE) process_sleep(1, FALLING, 1);
        return;
    case 1:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            set_flag(CARRY, 1);
            what_then();
            return;
        }
        break;
    default:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            set_flag(CARRY, 1);
            what_then();
            return;
        }
        R0 = (uint32_t)OBJECT(AR6)->frame;
        AR0 = OBJECT(AR6)->animation;
        R1 = *VIEW(uint32_t, AR0 + 1) - 1;
        if ((int32_t)R0 >= (int32_t)R1 || !--R5) {
            set_flag(CARRY, 0);
            what_then();
            return;
        }
    }
    frame_go_next();
    if (!LEAVE) process_sleep(1, FALLING, 2);
}
PORT(004709d0) { while_falling(); }
static void falls_with(uint32_t list) { AR4 = REF(list); while_falling(); }

static void lands_or_tries(uint32_t list) {
    if (FLAGS & CARRY) comes_down();
    else tries_from_air(list);
}
PORT(0046e420) { falls_with(0x004E9540u); }
PORT(0046e440) {
    if (FLAGS & CARRY) {
        comes_down();
        return;
    }
    state_clear(1);
    tries_from_air(0x004E9550u);
}
PORT(0046e520) { falls_with(0x004E9588u); }
PORT(0046e540) { lands_or_tries(0x004E9598u); }
PORT(0046e610) { falls_with(0x004E95D0u); }
PORT(0046e630) { lands_or_tries(0x004E95E0u); }
PORT(0046e780) { falls_with(0x004E9658u); }
PORT(0046e7a0) {
    if (FLAGS & CARRY) {
        comes_down();
        return;
    }
    R0 = 9;
    frame_go(9);
    if (!LEAVE) tries_from_air(0x004E9668u);
}
PORT(0046eef0) { falls_with(0x004E9710u); }
PORT(0046ef10) { lands_or_tries(0x004E9720u); }

/* A punch or kick from a jump. What he was at before is kept, since the opponent may answer it. */
static void keep_doing(void) { R0 = SELF->unknown70 = SELF->doing; }
PORT(0046ea90) { keep_doing(); }
PORT(0046c7f0) {
    keep_doing();
    doing(1536);
    state_clear(1);
    do_script(0x004E91E0u);
}
static void jump_punch_script(void) { air_blow(1539, 0x004E96B8u); }
static void jump_kick_script(void) { air_blow(1540, 0x004E96D8u); }
PORT(0046eab0) { jump_punch_script(); }
PORT(0046ec10) { jump_kick_script(); }
PORT(0046e710) {
    keep_doing();
    doing(1539);
    R0 = SELF->weapon;
    if (R0) {
        jump_punch_script();
        return;
    }
    state_clear(1);
    straighten();
    do_script(0x004E9640u);
}
PORT(0046ee80) {
    keep_doing();
    doing(1540);
    R0 = SELF->weapon;
    if (R0) {
        jump_kick_script();
        return;
    }
    state_clear(1);
    straighten();
    do_script(0x004E96F8u);
}
PORT(0046c870) {
    F1 = 0.02_f;
    F0 = OBJECT(AR6)->fall;
    if (F0 == 0.0_f) F0 = F1;
    OBJECT(AR6)->fall = F0;
    stack_push(0x0046C8C0u);
    wait_to_land();
}

/* It landed: he hangs in the air for a moment, and a player can go on. */
static void falls_slowly(void) {
    F0 = OBJECT(AR6)->fall = 0.01_f;
    stack_push(LANDS);
    wait_to_land();
}
static void was_blocked(void) {               /* out of a jump away, into something that only he can do */
    if (R7 != 1) return;
    R0 = SELF->unknown70;
    if (R0 == 526) port_call(0x0047D970u);
}
PORT(0046ea60) { was_blocked(); }
static void hang(uint32_t moves, uint32_t routine, uint32_t step) {
    AR0 = moves;
    set_moves();
    process_sleep(12, routine, step);
}
PORT(0046cb60) {
    if (step_now()) {
        falls_slowly();
        return;
    }
    was_blocked();
    if (LEAVE) return;
    fighter_stop(AR6);
    own_height();
    if (F0 > 0.8_f) {
        do_script(0x004E9268u);
        return;
    }
    fighter_stand(AR6);
    state_set(0x200);
    hang(REF(0x004EA0A8u), 0x0046CB60u, 1);
}
PORT(0046e810) {
    switch (step_now()) {
    case 0:
        break;
    case 1:
        falls_slowly();
        return;
    default:
        do_script(0x004E96A0u);
        return;
    }
    was_blocked();
    if (LEAVE) return;
    fighter_stop(AR6);
    own_height();
    if (!(F0 > 0.8_f)) {
        opponent_in_air();
        if (!(FLAGS & CARRY)) {
            fighter_stand(AR6);
            state_set(0x200);
            hang(REF(0x004EA0A8u), 0x0046E810u, 1);
            return;
        }
    }
    state_clear(1);
    hang(REF(0x004E9EC8u), 0x0046E810u, 2);
}
PORT(0046ef60) { was_blocked(); if (!LEAVE) do_script(0x004E9758u); }
PORT(0046edf0) {
    if (step_now()) {
        falls_slowly();
        return;
    }
    fighter_stop(AR6);
    process_sleep(12, 0x0046EDF0u, 1);
}

/* Picture R5 with blow R4, and then on in the routine on top of the arcade's stack: carry says whether it landed. */
#define ONE_TRY 0x0046E990u
static void one_try(void) {
    if (!step_now()) {
        AR5 = stack_pop();
        uint32_t r0 = R0;
        frame_go(R5);
        if (LEAVE) return;
        R0 = r0;
        process_sleep(1, ONE_TRY, 1);
        return;
    }
    uint32_t blow = R4;
    he_in_air();
    if (!(FLAGS & CARRY)) {
        comes_down();
        return;
    }
    R0 = blow;
    try_blow(BLOWS_1);
    if (!LEAVE) port_go_on(AR5);
}
PORT(0046e990) { one_try(); }
static void next_try(uint32_t frame, uint32_t blow, uint32_t then) {
    R5 = frame;
    R4 = blow;
    stack_push(then);
    one_try();
}
static void falls_from_him(void) { stack_push(0x0046ED50u); wait_to_land(); }
PORT(0046ed30) { falls_from_him(); }
PORT(0046ed50) {
    if (step_now()) {
        move_over();
        return;
    }
    on_landing();
    process_call(landing, 0x0046ED50u, 1);
}
#define PUNCH_LANDED 0x0046EDF0u
#define KICK_LANDED  0x0046EF60u
static void go_on_at(uint32_t routine) { port_go_on(routine); }
PORT(0046eb00) { air_sound(); if (!LEAVE) falls_with(0x004E96C8u); }
PORT(0046eb30) { if (FLAGS & CARRY) comes_down(); else next_try(7, 7, 0x0046EB70u); }
PORT(0046eb70) { if (FLAGS & CARRY) go_on_at(PUNCH_LANDED); else next_try(8, 7, 0x0046EBB0u); }
PORT(0046ebb0) { if (FLAGS & CARRY) go_on_at(PUNCH_LANDED); else next_try(9, 7, 0x0046EBF0u); }
PORT(0046ebf0) { if (FLAGS & CARRY) go_on_at(PUNCH_LANDED); else falls_from_him(); }
PORT(0046ec60) { air_sound(); if (!LEAVE) falls_with(0x004E96E8u); }
PORT(0046ec90) { if (FLAGS & CARRY) comes_down(); else next_try(8, 8, 0x0046ECD0u); }
PORT(0046ecd0) { if (FLAGS & CARRY) go_on_at(KICK_LANDED); else next_try(9, 8, 0x0046ED10u); }
PORT(0046ed10) { if (FLAGS & CARRY) go_on_at(KICK_LANDED); else falls_from_him(); }

/* The jump straight up has its own. */
#define UP_KICK 0x0046C9C0u
static void up_kick_lands(void) { port_go_on(0x0046CB60u); }
static void after_up_kick(void) {
    if (step_now()) {
        next_move();
        return;
    }
    play_random_step();
    if (LEAVE) return;
    R1 = 23;
    process_call(play_from_frame, 0x0046CC70u, 1);
}
PORT(0046cc70) { after_up_kick(); }
PORT(0046c9c0) {
    switch (step_now()) {
    case 0:
        R5 = 3;
        break;
    case 1:
        if (--R5) {
            break;
        }
        state_clear(1);
        doing_1006();
        process_sleep(1, UP_KICK, 2);
        return;
    default:
        he_in_air();
        if (!(FLAGS & CARRY)) {
            after_up_kick();
            return;
        }
        frame_play();
        if (LEAVE) return;
        F1 = 0.02_f;
        F0 = OBJECT(AR6)->fall;
        if (F0 == 0.0_f) F0 = F1;
        OBJECT(AR6)->fall = F0;
        state_clear(1);
        doing_1006();
        process_sleep(1, UP_KICK, 2);
        return;
    }
    frame_go_next();
    if (LEAVE) return;
    uint32_t r5 = R5;
    R0 = 39;
    try_blow(BLOWS_2);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) {
        up_kick_lands();
        return;
    }
    he_in_air();
    if (FLAGS & CARRY) process_sleep(1, UP_KICK, 1);
    else after_up_kick();
}

/* ---- jumps --------------------------------------------------------------------------------------------------------------------------------- */

#define SOMERSAULTS 0x004700D0u
enum { JUMP_UP_MOVES = REF(0x004E9EB0u), JUMP_MOVES = REF(0x004EA0C0u) };

/* Down on both feet, while the stick already counts for what comes next. */
void landing(void) {
    doing(0x2008);
    fighter_free();
    if (LEAVE) return;
    play_random_step();
    if (LEAVE) return;
    animation_waits(JUMP);
    R1 = 18;
    play_unless_moved();
}
PORT(0046fde0) { landing(); }

/* The turn in the air: up, over, and the feet down again. */
void somersault(void) {
    if (!step_now()) {
        shift_height(F0 = 0.2_f);
        process_call(play_from_here, SOMERSAULTS, 1);
        return;
    }
    stack_push(0x00470190u);
    wait_to_fall();
}
PORT(004700d0) { somersault(); }
PORT(00470190) { F6 = -2.3_f; stack_push(0x004701C0u); wait_for_height(); }
PORT(004701c0) {
    if (!step_now()) {
        object_stop_turning(AR6);
        look_straight();
        face_opponent();
        AR0 = OBJECT(AR6)->animation;
        R5 = *VIEW(uint32_t, AR0 + 1) - 2;
        OBJECT(AR6)->frame = (int32_t)R5;
    } else {
        he_in_air();
        if (!(FLAGS & CARRY)) no_moves();
        if (!--R5) {
            play_random_step();
            if (LEAVE) return;
            stack_push(0x004702E0u);
            wait_to_land();
            return;
        }
    }
    frame_run_back();
    if (!LEAVE) process_sleep(1, 0x004701C0u, 1);
}
PORT(004702e0) { clear_hook(); process_return(); }

#define LEAPS 0x0046FF70u
static void leaps(void) {
    switch (step_now()) {
    case 0:
        animation_waits(SOMERSAULT);
        AR5 = SOMERSAULT;
        R5 = 2;
        process_call(play_new_frames, LEAPS, 1);
        return;
    case 1:
        AR0 = JUMP_MOVES;
        set_moves();
        R5 = 4;
        process_call(play_new_frames, LEAPS, 2);
        return;
    default:
        OBJECT(AR6)->spin.x = F7;
        somersault();
    }
}
PORT(0046ff70) { leaps(); }
static void leaps_with_voice(void) { R0 = 4; play_voice(); if (!LEAVE) leaps(); }
PORT(0046ff50) { leaps_with_voice(); }

/* Where a jump towards the opponent will end: two places for each side. */
static void note_target(void) {
    AR0 = REF(0x0052B6A8u);
    AR1 = AR6 == fighter_1 ? REF(0x00536040u) : AR0;
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    struct flat *place = EDIT(struct flat, AR1);
    place[0] = flat{F0, F1};
    direction_to_opponent();
    F4 = F4 * 2.45_f;
    F5 = F5 * 2.45_f;
    F0 = F0 + F4;
    F1 = F5 + F1;
    place[1] = flat{F0, F1};
}
PORT(00470380) { note_target(); }
PORT(0046fe40) {
    note_target();
    R0 = SELF->spare[3] = 1;
    set_hook_at(0x004E98F8u /* 00470740 */);
    doing(0x2009);
    state_clear(1);
    leap(0.055_f, -0.19_f, 0.009_f);
    F7 = 0.3_f;
    leaps_with_voice();
}
PORT(0046fed0) {
    R0 = SELF->spare[3] = 1;
    set_hook_at(0x004E990Cu /* 004706A0 */);
    doing(0x200A);
    state_clear(1);
    leap(-0.055_f, -0.18_f, 0.009_f);
    F7 = -0.3_f;
    leaps_with_voice();
}

/* Straight up. For three frames the stick can still make it a jump to one side. */
#define JUMPING 0x0046F830u
static void jump_becomes(fixed speed) {
    go_towards(F0 = speed);
    F3 = speed;
    fixed down = 0.009_f;
    R0 = SELF->doing = 0.0_f > speed ? 0x200A : 0x2009;
    F0 = OBJECT(AR6)->fall = down;
    state_clear(1);
    set_hook_at(0x004E98F0u /* 00470830 */);
    F7 = 0.3_f;
    leaps();
}
PORT(0046fc50) { jump_becomes(F0); }
static void jump_to_right(void) { F0 = opponent_on_right() ? 0.055_f : -0.055_f; jump_becomes(F0); }
static void jump_to_left(void) { F0 = opponent_on_right() ? -0.055_f : 0.055_f; jump_becomes(F0); }
PORT(0046fbd0) { jump_to_right(); }
PORT(0046fc10) { jump_to_left(); }
static void watch_from_above(void) {
    R0 = GLOBAL(uint32_t, 0x00538340u);
    if ((int32_t)R0 > 1) set_hook_at(0x004E98F4u /* 0046FD20 */);
}
PORT(0046fd00) { watch_from_above(); }
PORT(0046f830) {
    uint32_t step = step_now();
    if (step > 3) {
        stack_push(0x0046FB50u);
        wait_to_land();
        return;
    }
    if (!step) {
        doing(0x2007);
        state_clear(1);
        animation_waits(JUMP);
        rise(-0.19_f, 0.01_f);
        R0 = 4;
        play_voice();
        if (LEAVE) return;
        AR0 = JUMP_UP_MOVES;
        set_moves();
        if (!is_human(AR6)) watch_from_above();
        else step = 1;
    } else {
        test_left_held();
        if (FLAGS & CARRY) {
            jump_to_left();
            return;
        }
        test_right_held();
        if (FLAGS & CARRY) {
            jump_to_right();
            return;
        }
        step = step < 3 ? step + 1 : 0;
    }
    if (!step) {
        R5 = 17;
        process_call(play_until, JUMPING, 4);
        return;
    }
    R5 = step - 1;
    frame_go(R5);
    if (!LEAVE) process_sleep(1, JUMPING, step);
}
PORT(0046fb50) {
    if (step_now()) process_return();
    else process_call(landing, 0x0046FB50u, 1);
}

/* The hooks of a jump. Every twelve frames there is a sound, and the computer looks whether it should kick or punch. */
static void whoosh(void) { R0 = AR1; EDIT(struct process, AR1)->spare[3] = R0 = 12; play_from_list(SOUNDS_2, 88); }
PORT(00470890) { whoosh(); }
static void whoosh_now_and_then(void) {
    AR0 = fighter_1;
    AR1 = AR6 == AR0 ? fighter_1_process : fighter_2_process;
    struct process *p = EDIT(struct process, AR1);
    int32_t left = (int32_t)p->spare[3] - 1;
    R0 = left < 0 ? 1 : (uint32_t)left;
    p->spare[3] = R0;
    if (!left) whoosh();
}
PORT(00470830) { whoosh_now_and_then(); }
void own_process(void) {
    int first = AR6 == fighter_1;
    AR0 = first ? fighter_1 : fighter_2;
    AR1 = first ? fighter_1_process : fighter_2_process;
}
PORT(00470970) { own_process(); }
static void other_fighter(void) { AR0 = AR6 == fighter_1 ? fighter_2 : fighter_1; }
PORT(004709b0) { other_fighter(); }

/* Some characters have a blow for an opponent in the air: a list with the character and the state, up to -1. */
static int air_answer(void) {
    opponent_in_air();
    if (!(FLAGS & CARRY)) return 0;
    F0 = apart;
    if (F0 > 1.0_f) return 0;
    own_process();
    AR0 = REF(0x004E9E90u);
    for (;;) {
        R2 = *VIEW(uint32_t, AR0++);
        if ((int32_t)R2 < 0) return 0;
        R1 = VIEW(struct process, AR1)->character;
        if (R1 == R2) break;
        R2 = *VIEW(uint32_t, AR0++);
    }
    R0 = *VIEW(uint32_t, AR0++);
    put_into(R0);
    fighter_stop(AR6);
    return 1;
}
PORT(004708b0) { c->result = (uint32_t)air_answer(); }
static void air_blow_now(void) {
    F0 = apart;
    uint32_t state = 17;
    if (!(0.8_f > F0)) {
        other_fighter();
        F2 = OBJECT(AR0)->position.y;
        F1 = OBJECT(AR6)->position.y;
        F2 = F2 - F1;
        if (!(F2 > 0.4_f)) state = 16;
    }
    put_into(R0 = state);
}
PORT(0046fd60) { air_blow_now(); }
PORT(0046fd20) {
    own_height();
    if (0.8_f > F0) return;
    if (air_answer()) return;
    F0 = apart;
    if (!(F0 > 1.5_f)) air_blow_now();
}
static int drone_jumps(void) {                     /* and it is not the easiest game, and he is high enough */
    if (is_human(AR6)) return 0;
    R0 = GLOBAL(uint32_t, 0x00538340u);
    if ((int32_t)R0 <= 1) return 0;
    own_height();
    return !(0.5_f > F0);
}
PORT(004706a0) {
    if (drone_jumps()) {
        opponent_in_air();
        if (FLAGS & CARRY) {
            if (air_answer()) return;
            F0 = apart;
            if (!(F0 > 1.0_f)) {
                air_blow_now();
                return;
            }
        }
    }
    whoosh_now_and_then();
}
PORT(00470740) {
    if (drone_jumps()) {
        opponent_in_air();
        int now;
        if (FLAGS & CARRY) {
            if (air_answer()) return;
            F0 = apart;
            now = !(F0 > 2.0_f);
            if (now) {
                closing_in();
                now = !(0.0_f > F0);
            }
        } else {
            F0 = OBJECT(AR6)->velocity.y;
            now = !(0.0_f > F0);
            if (now) {
                F0 = apart;
                now = !(F0 > 2.0_f);
            }
        }
        if (now) {
            air_blow_now();
            return;
        }
    }
    whoosh_now_and_then();
}

/* Jumps back out of the picture, and that process ends. */
PORT(00471000) {
    switch (step_now()) {
    case 0:
        leap(-0.055_f, -0.18_f, 0.009_f);
        R0 = 4;
        play_voice();
        if (LEAVE) return;
        animation_waits(SOMERSAULT);
        process_call(play_from_first, 0x00471000u, 1);
        return;
    case 1:
        F7 = OBJECT(AR6)->spin.x = -0.3_f;
        shift_height(F0 = 0.2_f);
        process_sleep(10, 0x00471000u, 2);
        return;
    default:
        R0 = OBJECT(AR6)->flags |= HIDDEN;
        fighter_stop(AR6);
        settle_height();
        process_end();
    }
}
