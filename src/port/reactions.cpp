/* What is done to a fighter, and how he gets over it.
 *
 * A blow names reactions by number (blows.cpp): one for a man who stands, one for a man in the air and one for a man who
 * blocks. There are 216, and the numbers stand behind the routines here. Most let go of the weapon, push the attacker
 * away if it happens at the edge of the arena, and begin a script (moves.cpp). That goes on in a routine which makes him
 * get up again, or lie there if it was the last blow.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "outside.h"
#include "roster.h"

/* ---- what most of them begin with ------------------------------------------------------------------------------------ */

/* He lets go of his weapon, unless a kode says that he keeps it. */
void drop_weapon(void) {
    R0 = SELF->weapon;
    if (!R0) return;
    AR0 = R0;
    R0 = *VIEW(uint32_t, AR0);
    if (R0 != A_ROCK) {
        R0 = kodes;
        if (R0 & 1024) return;
    }
    lose_weapon();
    if (LEAVE) return;
    AR4 = AR0;
    process_start(WEAPON_FALLS, 96);
}
PORT(00494570) { drop_weapon(); }

/* Who hits somebody at the edge of the arena is pushed back himself. */
static void pushed_back(void) { R0 = 2; opponent_suffers(); }
static void edge_pushes_back(void) {
    F0 = from_centre_1;
    AR0 = fighter_1;
    if (AR6 != AR0) F0 = from_centre_2;
    F1 = edge - 10.0_f;
    if (F1 > F0) return;
    opponent_in_air();
    if (FLAGS & CARRY) return;
    R1 = OBJECT(AR6)->state;
    if (R1 & 16) return;
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->character;
    if (R0 == REPTILE || smokes(R0)) {
        AR0 = SELF->opponent;
        R0 = OBJECT(AR0)->flags;
        if (R0 & HIDDEN) {                         /* and stays unseen */
            pushed_back();
            if (LEAVE) return;
            AR0 = SELF->opponent;
            R0 = OBJECT(AR0)->flags |= HIDDEN;
            return;
        }
    }
    R0 = 2;
    opponent_suffers();
}
static void edge_pushes_back_from(uint32_t blows) {     /* once he has taken so many in a row */
    R0 = blows;
    R1 = SELF->blows;
    if ((int32_t)R1 >= (int32_t)R0) edge_pushes_back();
}
PORT(00489010) { pushed_back(); }
PORT(00488ef0) { edge_pushes_back(); }
PORT(00488ec0) { edge_pushes_back_from(R0); }

/* The blows that follow take only this part of what they would. */
static void hurts_less(fixed part) {
    F0 = part;
    AR1 = REF(0x005383F4u);
    AR0 = AR6 == fighter_1 ? REF(0x00538364u) : AR1;
    *EDIT(uint32_t, AR0) = R0;
}
PORT(00482aa0) { hurts_less(F0); }

static void opponent_out_of_breath(void) {
    AR2 = AR6;
    AR6 = SELF->opponent;
    F0 = 1.0_f;
    R1 = 60;
    empty_run_meter();
    AR6 = AR2;
}
PORT(00489020) { opponent_out_of_breath(); }

static void one_blow_less(void) {
    int32_t left = (int32_t)SELF->blows - 1;
    SELF->blows = R0 = left < 0 ? 0 : (uint32_t)left;
}
static void one_blow_more(void) { R0 = ++SELF->blows; }
PORT(00483b40) { one_blow_less(); }
PORT(00483b70) { one_blow_more(); }

static void was_ducked(void) {                     /* when he was hit */
    R0 = SELF->spare[WAS_DOING];
    set_flag(CARRY, R0 == 0x2001 || R0 == 0x2002);
}
PORT(004829a0) { was_ducked(); }
static void does_one_of_these(void) { one_of_these(R0 = SELF->doing); }
PORT(0048e7a0) { does_one_of_these(); }

static void slides(void) { set_hook(SLIDE); }
static void script(uint32_t address) { do_script(address); }
static void drops(uint32_t address) {
    drop_weapon();
    if (!LEAVE) do_script(address);
}
static void pushes(uint32_t address) {
    edge_pushes_back();
    if (!LEAVE) do_script(address);
}
static int pushes_and_drops(void) {           /* two calls; and may it go on? */
    edge_pushes_back();
    if (!LEAVE) drop_weapon();
    return !LEAVE;
}
static void pushes_drops(uint32_t address) {
    if (pushes_and_drops()) do_script(address);
}
static void hurts_less_from_now(fixed part, uint32_t address) {
    hurts_less(part);
    if (pushes_and_drops()) do_script(address);
}
static void opponent_ahead(fixed ahead, fixed up) {     /* he is put there */
    F0 = ahead;
    F1 = up;
    opponent_calls(0x004EF2ACu /* 0048FF30 */);
}

/* ---- on the ground --------------------------------------------------------------------------------------------------------- */

/* Has he lost, so that he stays there? Carry. Not while a finishing move goes on. */
static void has_been_hit(void) {
    if (R0 != 1) {
        R0 = struck;
        if (!R0) {
            set_flag(CARRY, 0);
            return;
        }
    }
    set_flag(CARRY, 1);
}
PORT(00488e80) { has_been_hit(); }
static void has_lost(void) {
    R0 = game_phase;
    if (R0 == 2 || !(R0 = round_winner)) {
        set_flag(CARRY, 0);
        return;
    }
    find_winner();
    if (AR6 != AR2) {
        has_been_hit();
        return;
    }
    process_find_id(0x1000);
    if (AR0) {
        AR1 = VIEW(struct process, AR0)->routine;
        AR2 = 0x00421F30u;
        if (AR1 == AR2) {
            set_flag(CARRY, 0);
            return;
        }
    }
    set_flag(CARRY, 1);
}
PORT(00488db0) { has_lost(); }
static void stays_if_lost(void) { has_lost(); if (FLAGS & CARRY) wait_forever(); }
PORT(00488d90) { stays_if_lost(); }

/* He gets up, or into the crouch if the player holds down. A list says how: speed and animation for the one, then for
 * the other. */
static void ducks_up(void) {
    if (step_now()) {
        fighter_free();
        if (LEAVE) return;
        fighter_stop(AR6);
        ducked_at_once();
        return;
    }
    F0 = VIEW(fixed, AR4)[2];
    go_towards(F0);
    AR1 = VIEW(ref, AR4)[3];
    OBJECT(AR6)->animation = AR1;
    process_call(play_from_first, 0x004916E0u, 1);
}
PORT(004916e0) { ducks_up(); }
#define GETS_UP 0x00491650u
static void goes_up(void);
static void one_up(void) {                    /* picture R0; the stick, or the computer, may do something else */
    OBJECT(AR6)->frame = (int32_t)R0;
    frame_show();
    if (LEAVE) return;
    if (is_human(AR6)) {
        by_stick(0x004EF2B8u);
        if (!LEAVE) goes_up();
    } else {
        stack_push(GETS_UP);
        look_and_go_on();
    }
}
PORT(004915e0) { one_up(); }
static void goes_up(void) {
    if (!step_now()) {
        process_sleep(1, GETS_UP, 1);
        return;
    }
    AR0 = OBJECT(AR6)->animation;
    R0 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R0 < (int32_t)VIEW(uint32_t, AR0)[1]) {
        one_up();
        return;
    }
    fighter_free();
    if (LEAVE) return;
    fighter_stop(AR6);
    next_move();
}
PORT(00491650) { goes_up(); }
static void gets_up(uint32_t list) {
    fighter_stand(AR6);
    AR4 = REF(list);
    stays_if_lost();
    if (LEAVE) return;
    if (is_human(AR6)) {
        test_down_held();
        if (FLAGS & CARRY) {
            ducks_up();
            return;
        }
    }
    doing(0x200E);
    F0 = *VIEW(fixed, AR4);
    go_towards(F0);
    AR1 = VIEW(ref, AR4)[1];
    OBJECT(AR6)->animation = AR1;
    R0 = 0;
    one_up();
}
PORT(00491510) { gets_up(c->argument[0]); }

static void up_1(void) { gets_up(0x004ED1E8u); }
static void up_2(void) { AR1 = REF(0x004FECCCu); R0 = 0; gets_up(0x004ED1F8u); }
static void up_3(void) { gets_up(0x004ED208u); }
static void turned_up_2(void) { turn_over(); up_2(); }
static void turned_up_3(void) { turn_over(); AR1 = REF(0x004FE660u); R0 = 0; up_3(); }
PORT(00488bc0) { up_1(); }
PORT(00488bf0) { up_2(); }
PORT(00488c50) { up_3(); }
PORT(00488bd0) { turned_up_2(); }
PORT(00488c20) { turned_up_3(); }
PORT(00485ac0) { turned_up_2(); }
PORT(00485b20) { turned_up_2(); }
PORT(00485b60) { turn_over(); up_3(); }
PORT(00485ba0) { turn_over(); turned_up_3(); }
PORT(00482590) { forget_seen(); up_2(); }

/* The same for one who may have lost: he rolls over, and lies there. */
#define LIES 0x00488C90u
static void lies(void) {
    if (step_now()) {
        wait_forever();
        return;
    }
    fighter_stop(AR6);
    animation_waits(REF(0x004FE39Cu));
    R0 = 20;
    OBJECT(AR6)->frame = 20;
    process_call(play_from_here, LIES, 1);
}
PORT(00488c90) { lies(); }
static void lies_or_up(void) {
    has_lost();
    if (FLAGS & CARRY) lies();
    else gets_up(0x004ED218u);
}
PORT(00488c60) { lies_or_up(); }
static void falls_or_up(void) {
    has_lost();
    if (!(FLAGS & CARRY)) up_1();
    else do_script(0x004ED1D0u);
}
PORT(00488b90) { falls_or_up(); }

static void picture_and(uint32_t routine) {     /* the rest of the animation, in which the computer may act */
    R1 = (uint32_t)OBJECT(AR6)->frame;
    process_call(play_or_think, routine, 1);
}
static void rest_and_up(uint32_t routine) {
    if (step_now()) up_2();
    else picture_and(routine);
}
static void rest_and_over(uint32_t routine) {
    if (step_now()) move_over();
    else picture_and(routine);
}
PORT(004827e0) { rest_and_up(0x004827E0u); }
PORT(00482fe0) { rest_and_up(0x00482FE0u); }
PORT(00483660) { rest_and_over(0x00483660u); }
PORT(00488b10) {
    if (step_now()) move_over();
    else process_call(play_or_think, 0x00488B10u, 1);
}

/* ---- who is hit ---------------------------------------------------------------------------------------------------------- */

/* Before any of them: whatever he was doing is over. */
static void undo_freeze(void);
void is_hit(void) {
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
    AR0 = SELF->weapon;
    if (AR0) {
        R0 = *VIEW(uint32_t, AR0);
        if (R0 == A_ROCK) {
            drop_weapon();
            if (LEAVE) return;
        }
    }
    no_moves();
    state_clear(0x20);
    state_clear(0x40);
    state_clear(0x80);
    state_clear(1);
    state_clear(8);
    state_set(4);
    if (LEAVE) return;
    if (!GLOBAL(uint32_t, 0x00541800u)) face_opponent();       /* unless the blow says that he need not */
    GLOBAL(uint32_t, 0x00541800u) = 0;
    undo_freeze();
    if (LEAVE) return;
    R0 = moves_like(SELF->character);
    if (R0 == SCORPION) {                          /* what he has about him */
        port_call(0x00481350u);
        if (LEAVE) return;
    }
#ifdef OMK4_APART
    if (R0 == BARAKA) blades_in();                 /* and others in their hands */
    if (R0 == KUNG_LAO) hat_again();
    if (R0 == KUNG_LAO || R0 == KITANA || R0 == MILEENA) lets_copies_go();
#endif
    struct process *self = SELF;
    self->spare[WAS_DOING] = self->doing;
    self->spare[3] = self->doing = self->on_landing = 0;
    struct object *me = OBJECT(AR6);
    me->hook = 0;
    F0 = 0.0_f;
    me->spin.x = me->spin.z = me->angles.x = me->angles.z = 0.0_f;
    settle_height();
    if (LEAVE) return;
    R0 = AR6 == fighter_1 ? character_1 : character_2;
    if (R0 == REPTILE) reptile_hurt();
    R0 = kodes;
    if (R0 & 0x2000) return;
    F0 = SELF->damage;
    if (!(F0 > 0.4_f)) return;
    port_call(0x00427B50u);                     /* a row of blows that took much off */
    if (LEAVE) return;
    R0 = SELF->blows;
    if ((int32_t)R0 > 2) {
        port_call(0x0048E2E0u);
        if (LEAVE) return;
    }
    SELF->damage = 0.0_f;
    SELF->blows = R0 = 0;
    process_start(0x00481330u, 49);
    AR1 = SELF->opponent_process;
    EDIT(struct process, AR0)->opponent_process = AR1;
    AR1 = SELF->opponent;
    EDIT(struct process, AR0)->opponent = AR1;
}
PORT(00481060) { is_hit(); }
PORT(00481330) { R0 = 46; opponent_reacts(); if (!LEAVE) process_end(); }

/* Frozen: he shows himself in other colours, shivers and comes to again. A second time it is the other one who freezes. */
enum { FROZEN = 0x1003 };
static void undo_freeze(void) {
    R0 = SELF->doing;
    if (R0 != FROZEN) return;
    own_colours();
    splinters_fly();
    if (LEAVE) return;
    play_from_list(SOUNDS_2, R0 = 59);
}
PORT(00486520) { undo_freeze(); }
#define SHIVER 0x00486600u
static void shiver(void) {                    /* there and back; then on in the routine on the arcade's stack */
    uint32_t step = step_now();
    if (step >= 2) {
        port_go_on(AR4);
        return;
    }
    if (step == 0) AR4 = stack_pop();
    else F6 = -F6;
    F0 = F6;
    R1 = R0;
    shift_towards();
    process_sleep(3, SHIVER, step + 1);
}
PORT(00486600) { shiver(); }
static void shivers(uint32_t then) {
    F6 = 0.05_f;
    stack_push(then);
    shiver();
}
PORT(00486360) { shivers(0x00486390u); }
PORT(00486400) { shivers(0x00486430u); }
PORT(00486390) {
    if (step_now()) {
        R5 = 3;
        shivers(0x00486430u);
    } else if (--R5) {
        shivers(0x00486390u);
    } else {
        process_sleep(88, 0x00486390u, 1);
    }
}
PORT(00486430) {
    if (--R5) {
        shivers(0x00486430u);
        return;
    }
    own_colours();
    if (R4 == 1) {
        script(0x004ECD20u);
        return;
    }
    fighter_stand(AR6);
    move_over();
}
PORT(00486570) { script(0x004ECD20u); }
static void hops_off(void) { F0 = 0.008_f; F1 = -0.02_f; hop_back(); }
PORT(00486500) { hops_off(); }
static void freezes_him(void) {
    if (!step_now()) {
        R0 = 67;
        opponent_reacts();
        if (!LEAVE) process_sleep(1, 0x00486480u, 1);
        return;
    }
    he_in_air();
    if (FLAGS & CARRY) hops_off();
    else next_move();
}
PORT(00486480) { freezes_him(); }
static void freezes(void) {
    F0 = 0.5_f;
    R1 = SELF->blows;
    if ((int32_t)R1 > 0) F0 = 0.3_f;
    hurts_less(F0);
    R0 = SELF->spare[WAS_DOING];
    if (R0 == FROZEN) {
        freezes_him();
        return;
    }
    doing(FROZEN);
    state_set(8);
    play_from_list(SOUNDS_2, R0 = 1);
    if (LEAVE) return;
    turns_to_ice();
    if (LEAVE) return;
    R4 = 0;
    he_in_air();
    if (FLAGS & CARRY) R4 = 1;
    R5 = 6;
    shivers(0x00486390u);
}
PORT(00486280) { freezes(); }                                     /* 67 */
PORT(00486260) {                                                   /* 151 */
    R0 = SELF->blows;
    if ((int32_t)R0 > 3) drops(0x004EC6C8u);
    else freezes();
}

/* ---- he blocks ------------------------------------------------------------------------------------------------------------- */

static void spark(void) {                          /* half way between the two */
    uint32_t r0 = R0, r1 = R1, r4 = R4, r5 = R5;
    direction_to_opponent();
    if (LEAVE) return;
    F4 = F4 * 0.5_f;
    F5 = F5 * 0.5_f;
    const struct vector *me = &VIEW(struct object, AR6)->position;
    F0 = F4 + me->x;
    F1 = F5 + me->z;
    F2 = -1.6_f;
    AR0 = AR7 + 25;
    *EDIT(struct vector, AR0) = vector{F0, F2, F1};
    AR1 = REF(0x004ECE3Cu);
    ice_there();
    R0 = r0;
    R1 = r1;
    R4 = r4;
    R5 = r5;
}
PORT(00486850) { spark(); }
static void block_sound(void) {               /* R5 is how hard the blow is */
    play_one_of((int32_t)R5 > 4 ? 0x004ED910u : 0x004ED900u);
}
static void blocks_bare(void) { block_sound(); if (!LEAVE) play_one_of(0x004ED8B0u); }
static void blocks_weapon(void) {
    R0 = SELF->weapon;
    if (!R0) {
        blocks_bare();
        return;
    }
    spark();
    if (!LEAVE) play_one_of(0x004ED8C8u);
}
static void blocks_blow(void) {
    R0 = SELF->weapon;
    if (R0) play_one_of(0x004ED8B0u);
    if (!LEAVE) block_sound();
}
PORT(004871c0) { block_sound(); }
PORT(004871a0) { blocks_bare(); }
PORT(00487140) { blocks_weapon(); }
PORT(00487170) { blocks_blow(); }
static void doing_2005(void) { doing(0x2005); }
PORT(00487110) { doing_2005(); }

#define BLOCKS_LOW 0x00486FE0u
static void blocks_low(void) {
    switch (step_now()) {
    case 0:
        OBJECT(AR6)->animation = animation_for(0x00540B48u);
        process_call(play_from_first, BLOCKS_LOW, 1);
        return;
    case 1:
        process_call(play_back, BLOCKS_LOW, 2);
        return;
    default:
        fighter_stop(AR6);
        blocking_low();
    }
}
PORT(00486fe0) { blocks_low(); }
static void blocks_standing(void) {
    uint32_t r4 = R4;
    if (!is_human(AR6)) doing_2005();
    R4 = r4;
    do_script(0x004ECE50u);
}
PORT(00486f10) { blocks_standing(); }
static void after_block(void) {
    fighter_stop(AR6);
    if (is_human(AR6)) port_go_on(0x004602A0u);
    else next_move();
}
PORT(00486fb0) { after_block(); }
PORT(00486f80) {                           /* once more, or enough? */
    if (R4 && --R4) blocks_standing();
    else after_block();
}
PORT(00487130) { script(0x004ECEB0u); }
static void blocks(void) {
    happens_now(R0 = 0);
    if ((int32_t)R5 > 15) blocks_weapon();
    else blocks_blow();
    if (LEAVE) return;
    test_down_held();
    if (FLAGS & CARRY) {
        blocks_low();
        return;
    }
    R0 = SELF->weapon;
    if (R0) {
        script(0x004ECEB0u);
        return;
    }
    if ((int32_t)R4 > 3) R4 = 3;
    blocks_standing();
}
PORT(00486e70) { blocks(); }
static void shake_2(void) { uint32_t r0 = R0; R4 = 2; shake(R4); R0 = r0; }
PORT(004871e0) { shake_2(); }

/* R0 is how fast he slides back, R1 if the ground shakes, R2 if the edge pushes the other one back. */
static void slides_back(void) {
    F0 = -F0;
    uint32_t r4 = R4, r5 = R5, r2 = R2;
    if (R1) shake_2();
    go_towards(F0);
    set_hook(SLIDE);
    R2 = r2;
    if (R2) {
        edge_pushes_back();
        if (LEAVE) return;
    }
    R5 = r5;
    R4 = r4;
    blocks();
}
PORT(00486d80) { slides_back(); }
static void blocks_with(fixed speed, uint32_t shakes, uint32_t edge_pushes, uint32_t times, uint32_t hard) {
    F0 = speed;
    R1 = shakes;
    R2 = edge_pushes;
    R4 = times;
    R5 = hard;
    slides_back();
}
PORT(00486d20) { blocks_with(0.0_f, 0, 1, 1, 0); }                 /* 0 */
PORT(00486c90) { blocks_with(0.24_f, 0, 1, 1, 1); }                /* 1 */
PORT(00486cf0) { blocks_with(0.13_f, 0, 0, 2, 5); }                /* 2 */
PORT(00486c00) { blocks_with(0.15_f, 0, 1, 2, 4); }                /* 4 */
PORT(00486bc0) { blocks_with(0.18_f, 0, 1, 2, 5); }                /* 5 */
PORT(00486b40) { blocks_with(0.2_f, 1, 1, 2, 6); }                 /* 6 */
PORT(00486b00) { blocks_with(0.25_f, 1, 1, 3, 7); }                /* 7 */
PORT(00486cc0) { blocks_with(0.0_f, 0, 0, 1, 0); }                 /* 8 */
PORT(00486b80) { blocks_with(0.2_f, 1, 0, 2, 6); }                 /* 9 */
PORT(00486a10) { blocks_with(0.0_f, 0, 1, 1, 16); }                /* 112 */
PORT(00486a40) { blocks_with(0.18_f, 0, 1, 2, 21); }               /* 117 */
PORT(00486a80) { blocks_with(0.2_f, 1, 1, 2, 22); }                /* 118 */
PORT(00486ac0) { blocks_with(0.25_f, 1, 1, 3, 23); }               /* 119 */
PORT(00486c40) { doing(0x4004); blocks_with(0.06_f, 1, 1, 2, 3); } /* 3 */
PORT(004869c0) { doing(0x4004); blocks_with(0.06_f, 1, 0, 2, 3); } /* 143 */
PORT(00486d50) { R1 = 1; R4 = 2; F0 = 0.0_f; R5 = 0; blocks(); }     /* 165 */
PORT(00487540) {                                                   /* 210 */
    play_from_list(SOUNDS_1, R0 = 39);
    if (LEAVE) return;
    R2 = 1;
    R4 = 2;
    F0 = 0.14_f;
    slides_back();
}

/* ---- he staggers ---------------------------------------------------------------------------------------------------------- */

PORT(00481350) {
    mask_on();
    process_kill_own(R0 = 181);
}
static void hurt_by_sound(int list, uint32_t which) { play_from_list(list, R0 = which); }

static void opponents_weapon(void) {          /* the sound of the one in his hand */
    AR0 = SELF->opponent_process;
    AR0 = VIEW(struct process, AR0)->weapon;
    R0 = *VIEW(uint32_t, AR0);
    if (R0 == 97) hurt_by_sound(SOUNDS_3, 2);
    else if (R0 != 105) play_one_of(0x004ED868u);
}
PORT(00482730) { opponents_weapon(); }
PORT(00482770) { hurt_by_sound(SOUNDS_3, 2); }
static void struck_sound(void) {              /* Jax's arms are metal */
    AR0 = SELF->opponent_process;
    R0 = moves_like(VIEW(struct process, AR0)->character);
    if (R0 != JAX) {
        hurt_by_sound(SOUNDS_3, 1);
        return;
    }
    play_one_of(0x004ED8B0u);
    if (!LEAVE) play_one_of(0x004ED858u);
}
PORT(00482af0) { struck_sound(); }
PORT(00482b50) { hurt_by_sound(SOUNDS_3, 1); }

static void staggers(void) { script(0x004EC220u); }
PORT(00482c20) { staggers(); }
static void staggers_edge(void) {
    play_from_list(SOUNDS_3, R0 = 1);
    if (LEAVE) return;
    hurts_less(0.6_f);
    edge_pushes_back();
    if (!LEAVE) staggers();
}
PORT(00482bd0) { staggers_edge(); }
PORT(00482bb0) { doing(0x4005); staggers_edge(); }
PORT(00482b60) {                                                   /* 43 */
    doing(0x4002);
    struck_sound();
    if (LEAVE) return;
    hurts_less(0.6_f);
    staggers();
}
PORT(00482c30) { doing(0x4001); hurts_less(0.6_f); do_script(0x004EC248u); }      /* 27 */

/* He goes on in the animation that his stance has for it. */
PORT(00482c70) {                                                   /* 120 */
    switch (step_now()) {
    case 0: {
        if (!is_human(AR6)) {
            R0 = SELF->spare[WAS_DOING];
            if (R0 == 0x2005) SELF->doing = R0;
        }
        AR0 = OBJECT(AR6)->animation;
        static const ref stays[] = {REF(0x004FE960u), REF(0x004FE7D4u), REF(0x004FE900u), REF(0x004FEC78u)};
        AR1 = REF(0x004FE5DCu);
        for (unsigned i = 0; i < 4; i++)
            if (AR0 == stays[i]) AR1 = stays[i];
        OBJECT(AR6)->animation = AR1;
        process_call(play_from_first, 0x00482C70u, 1);
        return;
    }
    case 1:
        process_call(play_from_first, 0x00482C70u, 2);
        return;
    default:
        move_over();
    }
}

static void if_opponent_may(uint32_t list) {    /* a routine to call if one of his blows has landed */
    AR3 = REF(list);
    AR1 = *VIEW(uint32_t, AR3++);
    AR0 = SELF->opponent;
    R0 = OBJECT(AR0)->state;
    if (R0 & 0x200) port_call(AR1);
}
PORT(00482de0) { if_opponent_may(c->argument[0]); }
PORT(00482a60) {                                                   /* 16 */
    if (!pushes_and_drops()) return;
    if_opponent_may(0x004EC1E8u);
    if (!LEAVE) do_script(0x004EC1F0u);
}

static void slides_off(void) { set_hook(SLIDE); do_script(0x004EC348u); }
PORT(00482ea0) { slides_off(); }
static void low_hit(void) {
    if (!pushes_and_drops()) return;
    does_one_of_these();
    if (FLAGS & CARRY) slides_off();
    else do_script(0x004EC2F0u);
}
PORT(00482e50) { low_hit(); }                                      /* 17 */
PORT(00482e30) { shake(R4 = 0); low_hit(); }      /* 126 */
static void staggers_4003(void) {
    hurts_less(0.5_f);
    drop_weapon();
    if (LEAVE) return;
    struck_sound();
    if (LEAVE) return;
    doing(0x4003);
    do_script(0x004EC370u);
}
PORT(00482ee0) { staggers_4003(); }                               /* 38 */
PORT(00482ed0) { staggers_4003(); }               /* 21 */

static void then_lies_or_up(uint32_t address) { do_script(address); if (!LEAVE) lies_or_up(); }
static void in_the_air_too(void) { then_lies_or_up(0x004EC418u); }
PORT(00483080) { in_the_air_too(); }
static void kicked(void) {
    play_from_list(SOUNDS_3, R0 = 16);
    if (LEAVE) return;
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) in_the_air_too();
    else then_lies_or_up(0x004EC390u);
}
PORT(00482f50) { kicked(); }                                      /* 22 */
PORT(00482f40) { kicked(); }                      /* 39 */
PORT(00488a70) { drop_weapon(); if (!LEAVE) then_lies_or_up(0x004ED118u); }  /* 86 */

/* ---- he flies ------------------------------------------------------------------------------------------------------------- */

static void then_up_3(uint32_t address) { do_script(address); if (!LEAVE) up_3(); }
static void then_up_2(uint32_t address) { do_script(address); if (!LEAVE) up_2(); }

static void thrown_high(void) {
    drop_weapon();
    if (!LEAVE) edge_pushes_back();
    if (!LEAVE) script(0x004EB988u);
}
PORT(00481370) { thrown_high(); }                                  /* 10 */
PORT(004813a0) { script(0x004EB988u); }                            /* 14 */
static void ground_shakes(void) {
    shake(R4 = 0);
    drop_weapon();
    if (!LEAVE) then_up_3(0x004EB9C0u);
}
PORT(00481d30) { ground_shakes(); }                               /* 123 */
PORT(00481d80) {                                                   /* 13 */
    hurts_less(0.6_f);
    if (!pushes_and_drops()) return;
    play_one_of(0x004ED858u);
    if (!LEAVE) then_up_3(0x004EBA00u);
}
PORT(00481de0) { if (pushes_and_drops()) then_up_3(0x004EBA30u); }           /* 160 */

static void sways(void) { script(0x004EBA60u); }                   /* and comes back */
PORT(00481ff0) { sways(); }
PORT(00482000) { process_return(); }
PORT(00481e20) {                                                   /* 46 */
    if (step_now()) move_over();
    else process_call(sways, 0x00481E20u, 1);
}
PORT(00481ea0) {
    if (step_now()) wait_forever();
    else process_call(sways, 0x00481EA0u, 1);
}
PORT(00481f20) {
    switch (step_now()) {
    case 0:
        process_call(sways, 0x00481F20u, 1);
        return;
    case 1:
        sway();
        process_sleep(40, 0x00481F20u, 2);
        return;
    default:
        next_move();
    }
}

PORT(00482010) {                                                    /* 23 */
    hurts_less(0.6_f);
    R0 = SELF->blows;
    if ((int32_t)R0 > 2) {
        F0 = from_centre_1;
        AR0 = fighter_1;
        if (AR6 != AR0) F0 = from_centre_2;
        F1 = edge - 10.0_f;
        if (!(F1 > F0)) {
            R0 = 14;
            opponent_reacts();
            if (LEAVE) return;
        }
    }
    drop_weapon();
    if (!LEAVE) do_script(0x004EBAA0u);
}
PORT(004820c0) {                                                    /* 11 */
    hurts_less(0.6_f);
    edge_pushes_back_from(2);
    if (LEAVE) return;
    drop_weapon();
    if (LEAVE) return;
    opponent_calls(0x004EF2A8u /* 0048FBC0 */);
    if (!LEAVE) do_script(0x004EBAE8u);
}
PORT(00482120) {                                                    /* 55 */
    opponent_ahead(1.7_f, -0.1_f);
    if (LEAVE) return;
    drop_weapon();
    if (!LEAVE) do_script(0x004EBB20u);
}
static void thrown_off(void) {
    drop_weapon();
    if (!LEAVE) edge_pushes_back();
    if (LEAVE) return;
    opponent_ahead(1.8_f, -0.5_f);
    if (!LEAVE) do_script(0x004EBB60u);
}
PORT(004821a0) { thrown_off(); }
PORT(00482160) { play_from_list(SOUNDS_3, R0 = 6); if (!LEAVE) thrown_off(); }          /* 142 */
PORT(00482180) { play_from_list(SOUNDS_2, R0 = 8); if (!LEAVE) thrown_off(); }          /* 54 */
PORT(004821f0) { drops(0x004EBB98u); }                           /* 170 */
PORT(00482210) { drops(0x004EBBA8u); }                           /* 96, 146 */
PORT(00482230) {                                                    /* 62, 148 */
    drop_weapon();
    if (LEAVE) return;
    opponent_ahead(1.7_f, 0.0_f);
    if (LEAVE) return;
    fighter_stand(AR6);
    do_script(0x004EBBF0u);
}
PORT(00482280) { pushes_drops(0x004EBC18u); }                    /* 58 */
PORT(004822b0) { script(0x004EBC60u); }                            /* 60 */
PORT(004822c0) { script(0x004EBC80u); }                            /* 137 */

/* To the end of the animation, for a player; the computer may do something else in it. */
static void one_more(void) {                  /* frame, and back */
    if (step_now()) process_return();
    else process_sleep(1, 0x00489120u, 1);
}
PORT(00489120) { one_more(); }
static void play_or_look_one(void) {
    if (!step_now()) {
        frame_play();
        if (LEAVE) return;
        if (!(FLAGS & CARRY)) {
            process_sleep(1, 0x004890A0u, 1);
            return;
        }
        one_more();
        return;
    }
    stack_push(0x004890A0u);
    look_and_go_on();
}
PORT(004890a0) { play_or_look_one(); }
static void play_or_look(void) {
    if (is_human(AR6)) play_from_first();
    else play_or_look_one();
}
PORT(00489070) { play_or_look(); }
PORT(004822d0) {
    if (step_now()) move_over();
    else process_call(play_or_look, 0x004822D0u, 1);
}

PORT(00482350) { hurts_less_from_now(0.5_f, 0x004EBCA8u); }       /* 144, 149 */
PORT(004823a0) { pushes_drops(0x004EBCF0u); }                    /* 140 */
PORT(004823d0) { if (pushes_and_drops()) then_up_3(0x004EBD20u); }           /* 63, 139 */
PORT(00482410) {                                                   /* 59 */
    hurts_less(0.5_f);
    if (pushes_and_drops()) then_up_3(0x004EBD58u);
}
PORT(00482460) { script(0x004EBD90u); }                            /* 99 */
PORT(00482470) { pushes_drops(0x004EBDB8u); }                    /* 51, 152, 189 */
PORT(004824a0) { pushes_drops(0x004EBE00u); }                    /* 53 */
static void out_of_breath(void) {
    hurts_less(0.4_f);
    if (!pushes_and_drops()) return;
    opponent_out_of_breath();
    do_script(0x004EBE38u);
}
PORT(004824f0) { out_of_breath(); }                                /* 52 */
PORT(004824d0) { shake(R4 = 6); out_of_breath(); }            /* 192 */
PORT(00482540) {
    F0 = -0.03_f;
    R1 = SELF->blows;
    if ((int32_t)R1 > 1) F0 = -0.06_f;
    go_towards(F0);
    do_script(0x004EBE68u);
}
PORT(004825b0) { drops(0x004EBE90u); }                           /* 12 */
PORT(004825d0) { drop_weapon(); if (LEAVE) return; set_hook(SLIDE); do_script(0x004EBEC8u); }    /* 48 */
PORT(00482610) { drops(0x004EBEF8u); }                           /* 49 */
static void hit_upwards(void) {
    if (!pushes_and_drops()) return;
    he_in_air();
    if (FLAGS & CARRY) {
        OBJECT(AR6)->fall = F0 = 0.01_f;
        OBJECT(AR6)->velocity.y = F0 = 0.1_f;
    }
    script(0x004EBF38u);
}
PORT(00482670) { hit_upwards(); }
PORT(004826e0) { script(0x004EBF38u); }
PORT(00482630) { play_from_list(SOUNDS_3, R0 = 6); if (!LEAVE) hit_upwards(); }         /* 44, 145 */
PORT(00482650) { play_from_list(SOUNDS_2, R0 = 8); if (!LEAVE) hit_upwards(); }         /* 56 */
PORT(004826f0) {                                                   /* 156 */
    drop_weapon();
    if (LEAVE) return;
    opponents_weapon();
    if (!LEAVE) then_up_2(0x004EBF68u);
}
PORT(00482fb0) {                                                   /* 155 */
    drop_weapon();
    if (LEAVE) return;
    opponents_weapon();
    if (!LEAVE) do_script(0x004EC3C0u);
}
PORT(00482780) { fighter_stand(AR6); do_script(0x004EBFD0u); }                   /* 61 */
PORT(004827a0) { drops(0x004EC030u); }                           /* 57 */
PORT(004827c0) { drops(0x004EC098u); }                           /* 50 */
PORT(00482880) { pushes(0x004EC0C8u); }                          /* 25 */
PORT(004828a0) { pushes(0x004EC0F8u); }                          /* 24 */

static void sound_104(void) { play_one_of(0x004ED920u); }
static void ducked_or(uint32_t address) {
    if (!pushes_and_drops()) return;
    was_ducked();
    if (FLAGS & CARRY) {
        address = 0x004EC158u;
    }
    sound_104();
    if (!LEAVE) do_script(address);
}
PORT(004828c0) { ducked_or(0x004EC118u); }                      /* 28 */
PORT(00482920) { ducked_or(0x004EC138u); }                      /* 29 */
PORT(00482980) { sound_104(); if (!LEAVE) do_script(0x004EC158u); }

PORT(004829f0) {                                                      /* 30 */
    face_opponent();
    if (LEAVE) return;
    OBJECT(AR6)->angles.y = F0 = OBJECT(AR6)->angles.y + 3.14286_f;
    do_script(0x004EC188u);
}
PORT(00482a30) { script(0x004EC1A8u); }
PORT(00482a40) { script(0x004EC1B8u); }
PORT(00482a50) { script(0x004EC1D0u); }

#define VOICE_128 0x004ED8E0u                      /* lists of what he may cry */
#define VOICE_018 0x004ED810u
PORT(004830a0) {                                                   /* 18, 141 */
    drop_weapon();
    if (LEAVE) return;
    play_one_of(VOICE_128);
    if (LEAVE) return;
    fighter_stand(AR6);
    do_script(0x004EC448u);
}
PORT(004830e0) { script(0x004EC480u); }

/* The rest of the animation; the computer may do something else. */
#define SEES 0x00483170u
static void sees(void) {
    forget_seen();
    if (LEAVE) return;
    frame_play();
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        move_over();
        return;
    }
    stack_push(SEES);
    look_and_go_on();
}
PORT(00483120) { sees(); }
PORT(00483170) { if (step_now()) sees(); else process_sleep(1, SEES, 1); }
static void whole_and_over(void) {
    if (step_now()) move_over();
    else process_call(play_from_first, 0x004831B0u, 1);
}
PORT(004831b0) { whole_and_over(); }
PORT(004830f0) { if (is_human(AR6)) whole_and_over(); else sees(); }

/* Pressed into the ground, and out of it. */
static void sound_1(uint32_t which) { play_from_list(SOUNDS_1, R0 = which); }
PORT(00483230) {                                                   /* 19, 150 */
    switch (step_now()) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        play_one_of(VOICE_128);
        if (LEAVE) return;
        fighter_stand(AR6);
        do_script(0x004EC498u);
        if (LEAVE) return;
        sound_1(13);
        sound_1(7);
        AR5 = REF(0x004FEC6Cu);
        R5 = 29;
        process_call(play_new_frames, 0x00483230u, 1);
        return;
    case 1:
        shake(R4 = 0);
        sound_1(21);
        sound_1(7);
        R5 = 25;
        process_call(play_new_frames, 0x00483230u, 2);
        return;
    case 2:
        shake(R4 = 0);
        sound_1(19);
        process_sleep(8, 0x00483230u, 3);
        return;
    case 3:
        AR5 = REF(0x004FEC3Cu);
        process_call(play_new_from_first, 0x00483230u, 4);
        return;
    default:
        R0 = 1;
        stack_push(MOVE_OVER);
        go_through(1);
    }
}
PORT(004834a0) { if (pushes_and_drops()) then_up_2(0x004EC4F0u); }           /* 15 */
PORT(004834e0) { if (pushes_and_drops()) then_up_2(0x004EC550u); }           /* 20 */
static void drops_and_cries(uint32_t address) {
    drop_weapon();
    if (LEAVE) return;
    play_one_of(VOICE_128);
    if (!LEAVE) do_script(address);
}
PORT(00483520) { drops_and_cries(0x004EC5B0u); }                              /* 136 */
PORT(00483550) { hurts_less(0.6_f); drops_and_cries(0x004EC5D8u); }            /* 122, 158 */
PORT(004835a0) { drops(0x004EC608u); }                           /* 40 */
PORT(004835c0) { drops(0x004ED3C8u); }           /* 190 */
PORT(004835d0) { drops(0x004ED3C8u); }                           /* 188 */
PORT(004835f0) { drops(0x004EC640u); }                           /* 42 */
PORT(00483610) { drops(0x004EC678u); }                           /* 159 */
PORT(00483630) { script(0x004EC6B0u); }                            /* 154 */
PORT(00483640) { drops(0x004EC6C8u); }                           /* 31, 147 */
PORT(00483700) { drops(0x004EC700u); }                           /* 162 */

/* ---- finished off ----------------------------------------------------------------------------------------------------------- */

PORT(00483720) { script(0x004ED2E0u); }                            /* 182 */
PORT(00483730) {                                                    /* 175 */
    the_loser = AR7;                /* nothing reads it here */
    no_edge = R0 = 1800;
    drop_weapon();
    if (!LEAVE) do_script(0x004ED2E8u);
}
PORT(00483770) {
    if (!step_now()) {
        F6 = -5.6_f;
        process_call(glow_while_above, 0x00483770u, 1);
        return;
    }
    do_script(0x004ED318u);
}

/* For a second the other player chooses with the stick what becomes of him. The computer leaves it to chance. */
static void waits_40(void);
static void drifts(void) { OBJECT(AR6)->fall = F0 = 0.01_f; do_script(0x004ED350u); }
static void drifts_perhaps(void) {
    if (random_chance(500)) waits_40();
    else drifts();
}
PORT(004838f0) { drifts(); }
PORT(004838c0) { drifts_perhaps(); }
PORT(00483810) {
    if (!step_now()) {
        R5 = 60;
    } else {
        if (!is_human(AR0 = SELF->opponent)) {
            drifts_perhaps();
            return;
        }
        opponent_calls(0x004ED348u /* 0048EB90 */);
        if (FLAGS & CARRY) {
            drifts();
            return;
        }
        if (!--R5) {
            waits_40();
            return;
        }
    }
    process_sleep(1, 0x00483810u, 1);
}
static void waits_40(void) { step_now(); process_sleep(40, 0x00487500u, 1); }
PORT(00487500) { waits_40(); }                                        /* 211 */
PORT(00483920) { do_script(0x004ED370u); }

static void frees_577(void) { process_replace(0x00426AF0u, 577); }
PORT(00426ad0) { frees_577(); }
PORT(00483930) {                                                   /* 26, 34, 171 */
    frees_577();
    hurts_less(0.4_f);
    if (pushes_and_drops()) do_script(0x004EC740u);
}

/* A picture twice as fast for some frames; then he may stay down in the crouch. */
#define FAST_ON 0x00483A10u
#define FAST_DOWN 0x00483AD0u
static void next_on(void);
static void next_down(void);
static void fast_down(void) {
    frame_play_fast();
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        up_2();
    } else if (is_human(AR6)) {
        next_down();
    } else {
        stack_push(FAST_DOWN);
        look_and_go_on();
    }
}
PORT(00483a70) { fast_down(); }
static void next_down(void) {
    if (!step_now()) {
        process_sleep(1, FAST_DOWN, 1);
        return;
    }
    test_down_held();
    if (FLAGS & CARRY) ducked_at_once();
    else fast_down();
}
PORT(00483ad0) { next_down(); }
static void fast_on(void) {
    frame_play_fast();
    if (LEAVE) return;
    if (is_human(AR6)) {
        next_on();
    } else {
        stack_push(FAST_ON);
        look_and_go_on();
    }
}
PORT(004839c0) { fast_on(); }
static void next_on(void) {
    if (!step_now()) process_sleep(1, FAST_ON, 1);
    else if (--R5) fast_on();
    else fast_down();
}
PORT(00483a10) { next_on(); }
PORT(00483980) {
    F3 = OBJECT(AR6)->position.x;
    F4 = OBJECT(AR6)->position.z;
    port_call(0x00427380u);
    if (LEAVE) return;
    R5 = 9;
    fast_on();
}

/* ---- he falls --------------------------------------------------------------------------------------------------------------------- */

static void falls_hard(void) { pushes(0x004EC7B8u); }
PORT(00483c80) { falls_hard(); }
PORT(00483b90) {                                                   /* 37 */
    play_one_of(VOICE_128);
    if (LEAVE) return;
    was_ducked();
    if (FLAGS & CARRY) {
        slides_off();
        return;
    }
    one_blow_less();
    state_clear(8);
    F5 = 0.2_f;
    holds_back();
    if (FLAGS & CARRY) F5 = 0.15_f;                 /* holding away softens it, and the computer always does */
    if (!is_human(AR6)) F5 = 0.15_f;
    F0 = SELF->damage;
    if (F5 > F0) {
        R0 = SELF->character;
        if (R0 != GORO) {
            do_script(0x004EC780u);
            return;
        }
    }
    falls_hard();
}
static void hit_as(uint32_t what) {     /* 2013, 1013 */
    R0 = SELF->doing = what;
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) {
        thrown_high();
        return;
    }
    fighter_stand(AR6);
    set_hook(SLIDE);
    do_script(0x004EC7E0u);
}
PORT(00483dd0) { hit_as(R0); }
PORT(00483d90) { is_hit(); if (!LEAVE) hit_as(0x2013); }                     /* 45 */
PORT(00483db0) { is_hit(); if (!LEAVE) hit_as(0x1013); }                     /* 41 */
PORT(00483ca0) {                                                   /* 173 */
    if (step_now()) {
        next_move();
        return;
    }
    is_hit();
    if (LEAVE) return;
    smoke_rises();
    he_in_air();
    R0 = 0;
    if (!(FLAGS & CARRY)) {
        hit_as(0);
        return;
    }
    R0 = 1;
    play_voice();
    if (!LEAVE) process_call(sways, 0x00483CA0u, 1);
}

/* Shaken: some pictures over and over, while the computer may think. */
#define SHAKEN 0x00483FF0u
static void shaken_less(void);
static void shaken(void) {
    if (!step_now()) {
        R5 = 4;
        process_call(play_frames, 0x00483F20u, 1);
        return;
    }
    if (is_human(AR6)) {
        shaken_less();
    } else {
        stack_push(SHAKEN);
        look_and_go_on();
    }
}
PORT(00483f20) { shaken(); }
PORT(00483f10) { R4 = 10; shaken(); }
static void shaken_less(void) {
    if (step_now()) {
        move_over();
    } else if (--R4) {
        shaken();
    } else {
        fighter_free();
        if (LEAVE) return;
        R1 = (uint32_t)OBJECT(AR6)->frame;
        process_call(play_or_think, SHAKEN, 1);
    }
}
PORT(00483ff0) { shaken_less(); }
PORT(00483e40) {
    if (!step_now()) {
        R5 = 20;
        process_call(play_frames, 0x00483E40u, 1);
        return;
    }
    if (!is_human(AR6)) {
        stack_push(0x00483F10u);
        look_and_go_on();
        return;
    }
    R4 = 10;
    shaken();
}

/* His weapon is pulled out of his hand, and flies to the other one. */
PORT(004840b0) {                                                   /* 108 */
    R0 = 3;
    play_voice();
    if (LEAVE) return;
    lose_weapon();
    if (LEAVE) return;
    AR4 = AR0;
    if (!AR0) {
        next_move();
        return;
    }
    process_start(0x00484150u, 112);
    AR1 = SELF->opponent_process;
    EDIT(struct process, AR0)->opponent_process = AR1;
    he_in_air();
    if (FLAGS & CARRY) script(0x004EC820u);
    else do_script(0x004EC800u);
}
PORT(00484150) {                             /* the weapon's process */
    step_now();
    AR1 = SELF->opponent_process;
    R0 = VIEW(struct process, AR1)->doing;
    if (R0 != 1025) {
        weapon_falls();
        return;
    }
    AR0 = AR1 == fighter_1_process ? fighter_1 : fighter_2;
    const struct vector *it = &VIEW(struct object, AR4)->position, *to = &VIEW(struct object, AR0)->position;
    F4 = to->x - it->x;
    F5 = to->z - it->z;
    F2 = F4 * F4;
    F3 = F5 * F5;
    F2 = F3 + F2;
    F1 = F6 = root_of(F2);
    F3 = divide_of(F4, F6);
    F0 = divide_of(F5, F6);
    F0 = F0 * 0.15_f;
    F3 = F3 * 0.15_f;
    OBJECT(AR4)->velocity.x = F3;
    OBJECT(AR4)->velocity.z = F0;
    process_sleep(1, 0x00484150u, 1);
}
static void up_if_in_air(void) { OBJECT(AR6)->velocity.y = OBJECT(AR6)->fall = F0 = 0.1_f; }
PORT(00484320) {                                                    /* 191 */
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) up_if_in_air();
    do_script(0x004ED3E8u);
}
PORT(00484400) {                                                    /* 106 */
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) up_if_in_air();
    script(0x004EC850u);
}
PORT(00484460) { script(0x004EC850u); }

/* Struck again and again while the other one keeps at it. */
static void let_go(void) {
    if (step_now()) {
        up_2();
        return;
    }
    process_forget_callers();
    process_sleep(20, 0x00484640u, 1);
}
PORT(00484640) { let_go(); }
static void struck_once(void) {
    if (!step_now()) {
        shake(R4 = 0);
        R0 = 13;
        bleed();
        if (LEAVE) return;
        R0 = 15;
        OBJECT(AR6)->frame = 15;
        process_call(play_from_here, 0x004846A0u, 1);
        return;
    }
    R0 = opponent_doing();
    if (R0 == 1033 || R0 == 1024) process_return();
    else let_go();
}
PORT(004846a0) { struck_once(); }
static void struck_five_times(void) {
    uint32_t step = step_now();
    if (step > 3) let_go();
    else process_call(struck_once, 0x00484470u, step + 1);
}
PORT(00484470) { struck_five_times(); }
PORT(00484380) {
    if (step_now()) struck_five_times();
    else process_call(struck_once, 0x00484380u, 1);
}

/* ---- held and thrown --------------------------------------------------------------------------------------------------------------- */

PORT(004847b0) {                                                    /* 105 */
    drop_weapon();
    if (LEAVE) return;
    fighter_stand(AR6);
    state_clear(0x80);
    do_script(0x004EC868u);
}
PORT(004847f0) {                                                      /* 85 */
    R0 = may_touch = 0;
    opponent_ahead(-1.0_f, 1.5_f);
    if (!LEAVE) do_script(0x004EC888u);
}
static void lands_thinking(void) {
    uint32_t step = step_now();
    if (step > 1) {
        move_over();
        return;
    }
    if (step == 0) {
        R1 = (uint32_t)OBJECT(AR6)->frame;
    } else {
        animation_waits(REF(0x004FE6A8u));
        R1 = 0;
    }
    process_call(play_or_think, 0x00484940u, step + 1);
}
PORT(00484940) { lands_thinking(); }
PORT(00484830) {
    switch (step_now()) {
    case 0:
        if (is_human(AR6)) process_call(play_from_here, 0x00484830u, 1);
        else lands_thinking();
        return;
    case 1:
        fighter_stop(AR6);
        animation_waits(REF(0x004FE6A8u));
        process_call(play_from_here, 0x00484830u, 2);
        return;
    default:
        move_over();
    }
}
static void freed(uint32_t address) { state_clear(0x80); do_script(address); }
PORT(00484a60) { freed(0x004EC8D0u); }                             /* 166 */
PORT(00484b90) { freed(0x004EC8F8u); }                             /* 89 */

/* He runs on, and may turn it into a jump. */
#define RUNS_ON 0x00484B30u
static void runs_on(void);
static void run_ends(void) { R0 = 2; stack_push(NEXT_MOVE); go_through(2); }
static void runs_on_unless(void) {
    if (!step_now()) {
        process_sleep(1, 0x00484A80u, 1);
        return;
    }
    R0 = round_winner;
    if (!R0) {
        port_call(0x0048EB10u);                 /* up */
        if (FLAGS & CARRY) {
            run_ends();
            return;
        }
    }
    if (is_human(AR6)) {
        runs_on();
    } else {
        stack_push(RUNS_ON);
        look_and_go_on();
    }
}
static void runs_on(void) {
    frame_run();
    if (LEAVE) return;
    if (FLAGS & ZERO) move_over();
    else runs_on_unless();
}
PORT(00484b60) { run_ends(); }
PORT(00484a80) { runs_on_unless(); }
PORT(00484af0) {
    if (is_human(AR6)) {
        runs_on();
    } else {
        stack_push(RUNS_ON);
        look_and_go_on();
    }
}
PORT(00484b30) { runs_on(); }

static void let_fall(void) {                  /* in the last picture of the hold */
    AR1 = REF(0x004FE618u);
    R0 = 0;
    object_animate(AR6, AR1, 0);
    frame_show();
    if (LEAVE) return;
    turn_over();
    drop_weapon();
    if (!LEAVE) falls_or_up();
}
PORT(00484bb0) { let_fall(); }
PORT(00484c10) {                                                    /* 90 */
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) script(0x004EC968u);
    else do_script(0x004EC920u);
}
PORT(00484d80) { script(0x004EC958u); }
PORT(00484d90) { script(0x004EC968u); }

/* The computer thinks 13 times before it goes on. */
#define THINKS 0x00484CE0u
static void thinks_on(void) {
    if (!step_now()) {
        process_sleep(1, 0x00484C80u, 1);
        return;
    }
    stack_push(THINKS);
    look_and_go_on();
}
PORT(00484c80) { thinks_on(); }
PORT(00484ce0) {
    if (step_now()) move_over();
    else if (--R5) thinks_on();
    else process_call(play_from_next, THINKS, 1);
}
PORT(00484c50) {
    if (is_human(AR6)) {
        script(0x004EC958u);
        return;
    }
    R5 = 13;
    thinks_on();
}

PORT(00484da0) {                                                   /* 78 */
    switch (step_now()) {
    case 0: {
        uint32_t frame = R5 = (uint32_t)OBJECT(AR6)->frame;
        AR1 = REF(0x004FE6F0u);
        R0 = R5;
        object_animate(AR6, AR1, (int32_t)R0);
        state_clear(0x80);
        R5 = frame;
        OBJECT(AR6)->frame = (int32_t)R5;
        AR0 = OBJECT(AR6)->animation = REF(0x004FE6F0u);
        R5 = 7;
        process_call(play_slowly_frames, 0x00484DA0u, 1);
        return;
    }
    case 1:
        process_call(play_from_here, 0x00484DA0u, 2);
        return;
    default:
        stand_as_first();
        if (LEAVE) return;
        onto_line(1.0_f);
        move_over();
    }
}
PORT(00484f60) {                                                   /* 77 */
    if (!step_now()) {
        AR1 = REF(0x004FF8E4u);
        R0 = 65;
        object_animate(AR6, AR1, 65);
        fighter_stand(AR6);
        AR1 = REF(0x004FF8E4u);
        OBJECT(AR6)->animation = AR1;
        R0 = 65;
        OBJECT(AR6)->frame = 65;
        process_call(play_from_here, 0x00484F60u, 1);
        return;
    }
    fighter_stand(AR6);
    stand_as_first();
    if (LEAVE) return;
    face_opponent();
    move_over();
}
static void starts_as(ref animation) {
    AR1 = animation;
    R0 = 0;
    object_animate(AR6, animation, 0);
    animation_waits(animation);
}
PORT(00485090) {                                                   /* 111 */
    switch (step_now()) {
    case 0:
        R0 = 0;
        bleed();
        if (LEAVE) return;
        starts_as(REF(0x004FE558u));
        go_back(0x004EC9A4u);
        if (LEAVE) return;
        R5 = 26;
        process_call(play_from_first_until, 0x00485090u, 1);
        return;
    case 1:
        fighter_stop(AR6);
        fighter_lands();
        if (!LEAVE) process_call(play_from_here, 0x00485090u, 2);
        return;
    default:
        move_over();
    }
}
PORT(00485220) {                                                   /* 134 */
    switch (step_now()) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        starts_as(REF(0x004FE534u));
        process_call(play_from_first, 0x00485220u, 1);
        return;
    case 1:
        process_sleep(10, 0x00485220u, 2);
        return;
    default:
        turned_up_2();
    }
}
PORT(00485330) {                                                   /* 135 */
    switch (step_now()) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        state_clear(0x80);
        process_sleep(1, 0x00485330u, 1);
        return;
    case 1:
        go_towards(F0 = -0.2_f);
        slides();
        process_call(play_from_next, 0x00485330u, 2);
        return;
    case 2:
        AR4 = own_animations();
        F6 = 0.2_f;
        R4 = 0;
        process_call(blend_to, 0x00485330u, 3);
        return;
    default:
        fighter_stand(AR6);
        next_move();
    }
}
PORT(004854d0) {                                                    /* 174 */
    drop_weapon();
    if (LEAVE) return;
    F0 = OBJECT(AR6)->position.y -= 0.3_f;
    do_script(0x004ED380u);
}
PORT(00485510) { script(0x004ED3A8u); }
PORT(00485520) { script(0x004ED3B8u); }
PORT(00485530) {                                                    /* 153 */
    drop_weapon();
    if (LEAVE) return;
    state_clear(0x80);
    do_script(0x004EC9A8u);
}
PORT(00485560) { fighter_stand(AR6); next_move(); }
PORT(00485580) {                                                   /* 133 */
    switch (step_now()) {
    case 0:
        starts_as(REF(0x004FE540u));
        R5 = 45;
        process_call(play_from_first_until, 0x00485580u, 1);
        return;
    case 1:
        fighter_lands();
        if (!LEAVE) process_call(play_from_here, 0x00485580u, 2);
        return;
    case 2:
        process_sleep(8, 0x00485580u, 3);
        return;
    default:
        up_3();
    }
}
PORT(004856f0) {                                                   /* 132 */
    switch (step_now()) {
    case 0:
        state_clear(0x80);
        process_sleep(2, 0x004856F0u, 1);
        return;
    case 1:
        go_towards(F0 = -0.2_f);
        slides();
        process_call(play_from_next, 0x004856F0u, 2);
        return;
    default:
        fighter_stand(AR6);
        next_move();
    }
}
PORT(00485800) {                                                   /* 131 */
    state_clear(0x80);
    AR1 = REF(0x004FE54Cu);
    R0 = 0;
    object_animate(AR6, AR1, 0);
    slides();
    play_one_of(0x004ED888u);
    if (!LEAVE) do_script(0x004EC9C8u);
}
PORT(00485860) {                                                     /* 110 */
    state_clear(0x80);
    AR1 = REF(0x004FE5B8u);
    R0 = 0;
    object_animate(AR6, AR1, 0);
    put_velocity_aside();
    do_script(0x004EC9D8u);
}
PORT(004858b0) {                                                      /* 91 */
    state_clear(0x80);
    fighter_stand(AR6);
    turn_over();
    do_script(0x004ECA08u);
}
PORT(004858f0) { R0 = may_touch = 0; state_clear(0x80); do_script(0x004ECA50u); }         /* 79 */
PORT(00485920) {
    R0 = 0;
    AR1 = REF(0x004FE618u);
    object_animate(AR6, AR1, 0);
    fighter_stand(AR6);
    turned_up_2();
}
static void both_same_way(void) {                  /* the other one, as he does */
    AR0 = AR6;
    AR6 = SELF->opponent;
    look_same_way(AR0);
    AR6 = AR0;
}
PORT(00485960) { both_same_way(); do_script(0x004ECA78u); }                      /* 80 */
PORT(00485980) { script(0x004ECA98u); }
PORT(00485990) { turn_over(); move_over(); }

static void thrown(void) {                    /* F6 is how high he is */
    doing(0x100B);
    he_in_air();
    if (F6 > 0.2_f) {
        script(0x004ECAD0u);
        return;
    }
    fighter_stand(AR6);
    set_hook(SLIDE);
    do_script(0x004ECAB4u);
}
PORT(00485a00) { thrown(); }                                         /* 81 */
PORT(00485a70) { script(0x004ECAD0u); }
PORT(004859b0) {                                                   /* 83 */
    sound_1(42);
    if (LEAVE) return;
    shake(R4 = 0);
    drop_weapon();
    if (!LEAVE) thrown();
}
static void hits_ground(void) {
    drop_weapon();
    if (LEAVE) return;
    play_one_of(VOICE_018);
    if (LEAVE) return;
    shake(R4 = 0);
    R0 = 6;
    play_voice();
    if (LEAVE) return;
    F3 = OBJECT(AR6)->position.x;
    F4 = OBJECT(AR6)->position.z;
    dust_at();
    if (LEAVE) return;
    OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->ground;
}
PORT(00485cb0) { hits_ground(); }

/* To a place on the line between the two: F6 is how far along it, seen from F0, F1. */
static void along(void) {
    F2 = apart;
    F4 = along_line.x;
    F5 = along_line.z;
    F4 = F2 * F4;
    F5 = F2 * F5;
    F6 = F3 * F6;
    F4 = F6 * F4;
    F5 = F6 * F5;
    F0 = F0 + F4;
    F1 = F5 + F1;
    OBJECT(AR6)->position.x = F0;
    OBJECT(AR6)->position.z = F1;
}
static void along_from_throw(void) {
    F0 = held_at_x;
    F1 = held_at_z;
    along();
}
static void along_whole(fixed part) { F6 = part; F3 = 1.0_f; along_from_throw(); }
PORT(00485d80) { along(); }
PORT(00485d60) { along_from_throw(); }
PORT(00485d50) { along_whole(F6); }
static void on_ground_script(int moved, uint32_t address) {
    hits_ground();
    if (LEAVE) return;
    if (moved) along_whole(1.0_f);
    do_script(address);
}
PORT(00485a80) { on_ground_script(1, 0x004ECB00u); }            /* 109 */
PORT(00485ae0) { on_ground_script(1, 0x004ECB28u); }            /* 107 */
PORT(00485b40) { on_ground_script(0, 0x004ECB50u); }            /* 104 */
PORT(00485b80) { on_ground_script(0, 0x004ECB70u); }            /* 103 */
static void stops_and_up(void) { fighter_stop(AR6); turned_up_2(); }
PORT(00485c90) { stops_and_up(); }
static void on_ground_then(int moved, uint32_t list) {
    hits_ground();
    if (LEAVE) return;
    if (moved) along_whole(1.0_f);
    play_then(list);
    if (!LEAVE) stops_and_up();
}
PORT(00485bc0) { on_ground_then(0, 0x004ECBA0u); }              /* 102 */
PORT(00485bf0) { on_ground_then(1, 0x004ECBA8u); }              /* 125 */
PORT(00485c40) {                                                   /* 100 */
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->character;
    if (R0 == GORO) {
        port_call(0x0043A610u);
        if (LEAVE) return;
    }
    hits_ground();
    if (!LEAVE) play_then(0x004ECBB0u);
}

/* ---- blows in a row ------------------------------------------------------------------------------------------------------------------- */

static void third_pushes(void) { state_clear(8); edge_pushes_back_from(3); }
PORT(00485e60) { third_pushes(); }
static void next_of_row(int goro_falls, uint32_t address) {
    one_blow_less();
    state_clear(8);
    F0 = SELF->damage;
    int falls = !(0.2_f > F0);
    if (!falls && goro_falls) {
        R0 = SELF->character;
        falls = R0 == GORO;
    }
    if (falls) {
        falls_hard();
        return;
    }
    third_pushes();
    if (!LEAVE) do_script(address);
}
PORT(00485e80) { next_of_row(1, 0x004ECC10u); }                  /* 32 */
PORT(00485ef0) { next_of_row(0, 0x004ECC28u); }                  /* 33 */
PORT(00485f50) { script(0x004ECC40u); }                            /* 36 */
PORT(00485f60) {                                                   /* 129 */
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) in_the_air_too();
    else do_script(0x004ECC68u);
}
PORT(00485fa0) { drop_weapon(); if (LEAVE) return; doing(0x100A); do_script(0x004ECC90u); }  /* 130 */
PORT(00485fe0) { drops(0x004ECCC0u); }                           /* 128 */
PORT(00486000) {                                                    /* 70 */
    hurts_less(0.6_f);
    fighter_stand(AR6);
    drop_weapon();
    if (!LEAVE) do_script(0x004ECCE8u);
}
static void up_and_down(void) {            /* he and object AR4, by F6 */
    uint32_t step = step_now();
    if (step > 1) {
        process_return();
        return;
    }
    fixed by = step ? F6 : -F6;
    OBJECT(AR6)->position.y = OBJECT(AR6)->position.y + by;
    OBJECT(AR4)->position.y = F0 = OBJECT(AR4)->position.y + by;
    process_sleep(3, 0x00486120u, step + 1);
}
PORT(00486120) { up_and_down(); }
PORT(00486050) {
    switch (step_now()) {
    case 0:
        R5 = 10;
        break;
    case 1:
        if (!--R5) {
            process_sleep(15, 0x00486050u, 2);
            return;
        }
        break;
    default:
        move_over();
        return;
    }
    F6 = 0.08_f;
    process_call(up_and_down, 0x00486050u, 1);
}
PORT(00486220) {                                                   /* 124 */
    blocks_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) thrown_high();
    else do_script(0x004ECD08u);
}
PORT(00486580) {
    if (step_now()) move_over();
    else process_call(landing, 0x00486580u, 1);
}
PORT(004866e0) { set_hook(SLIDE); drop_weapon(); if (!LEAVE) do_script(0x004ECD38u); }    /* 66 */
static void drops_and_slides(uint32_t address) {
    drop_weapon();
    if (LEAVE) return;
    set_hook(SLIDE);
    do_script(address);
}
PORT(00486720) { drops_and_slides(0x004ECD70u); }                /* 65 */
PORT(00486760) { drops(0x004ECDA0u); }                           /* 169 */
PORT(00486780) { play_from_list(SOUNDS_2, R0 = 92); if (!LEAVE) drops(0x004ECDD0u); }  /* 64, 69, 73-76 */
PORT(004867a0) { drops(0x004ECDD0u); }                           /* 68 */
PORT(004867c0) { drops_and_slides(0x004ECDF8u); }                /* 101 */
PORT(00488ad0) { drops_and_slides(0x004ED1A8u); }                /* 167 */
PORT(00486800) {                                                   /* 168 */
    drop_weapon();
    if (LEAVE) return;
    he_in_air();
    if (FLAGS & CARRY) {
        ground_shakes();
        return;
    }
    set_hook(SLIDE);
    do_script(0x004ECE20u);
}
PORT(00487230) {                                                      /* 214 */
    keep_side = R0 = 120;
    both_same_way();
    slides();
    do_script(0x004ECEC8u);
}
PORT(00487270) {
    if (!step_now()) {
        starts_as(REF(0x004FE6CCu));
        process_call(play_from_first, 0x00487270u, 1);
        return;
    }
    AR1 = own_animations();
    R0 = 0;
    object_animate(AR6, AR1, 0);
    fighter_stand(AR6);
    next_move();
}

/* ---- dizzy, held, waiting ---------------------------------------------------------------------------------------------------------------- */

PORT(00487380) { state_set(8); do_script(0x004ECEF0u); }                         /* 71 */
static void dizzy_1008(void) {
    state_set(8);
    doing(0x1008);
    fighter_stand(AR6);
    do_script(0x004ECF08u);
}
PORT(00487420) { dizzy_1008(); }
PORT(004873a0) {                                                      /* 72: once he is near, or stands */
    if (step_now()) {
        F0 = OBJECT(AR6)->velocity.x;
        F1 = OBJECT(AR6)->velocity.z + F0;
        if (F1 == 0.0_f || !((F0 = apart) > 0.8_f)) {
            dizzy_1008();
            return;
        }
    }
    process_sleep(1, 0x004873A0u, 1);
}
PORT(00487470) {                           /* until the other one is down, but not for ever */
    if (!step_now()) {
        R5 = 64;
    } else {
        opponent_in_air();
        if ((FLAGS & CARRY) || !--R5) {
            move_over();
            return;
        }
    }
    process_sleep(1, 0x00487470u, 1);
}
PORT(00487580) { set_hook(SLIDE); state_set(4); do_script(0x004ECF20u); }        /* 209 */
static void can_be_hit(void) { state_clear(4); state_clear(1); }
PORT(004876e0) { can_be_hit(); }
PORT(004875c0) {
    switch (step_now()) {
    case 0:
        process_sleep(8, 0x004875C0u, 1);
        return;
    case 1:
        R0 = SELF->spare[WAS_DOING];
        if (R0 == 266) can_be_hit();
        if (R0 == 267) can_be_hit();
        process_sleep(5, 0x004875C0u, 2);
        return;
    case 2:
        process_sleep(1, 0x004875C0u, 3);
        return;
    default:
        opponent_safe();
        if (FLAGS & CARRY) {
            opponent_in_air();
            if (FLAGS & CARRY) {
                process_sleep(1, 0x004875C0u, 3);
                return;
            }
        }
        move_over();
    }
}
PORT(00487700) {                                                   /* 207 */
    if (step_now()) {
        next_move();
        return;
    }
    R0 = own_animations();
    OBJECT(AR6)->animation = R0;
    OBJECT(AR6)->frame = (int32_t)R0;              /* so it is; the picture is set again before it is shown */
    AR0 = AR6;
    object_start(AR6);
    process_sleep(40, 0x00487700u, 1);
}

/* While the other one does R4, he stays as he is, and a routine (AR4) may be called every frame. */
static void is_free(void) {
    clear_hook();
    he_in_air();
    if (FLAGS & CARRY) do_script(0x004ECF30u);
    else next_move();
}
PORT(004879d0) { is_free(); }
static void held_while(void) {
    if (step_now()) {
        uint32_t r4 = R4;
        if (AR4) {
            port_call(AR4);
            if (LEAVE) return;
        }
        R4 = r4;
        if (!R4) {
            is_free();
            return;
        }
        AR0 = SELF->opponent_process;
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 != R4) {
            is_free();
            return;
        }
    }
    process_sleep(1, 0x00487910u, 1);
}
PORT(00487910) { held_while(); }
PORT(004878b0) { R4 = 1281; AR4 = 0; held_while(); }  /* 208 */
static void held_by_that(void) { AR4 = 0; held_while(); }
PORT(00487900) { held_by_that(); }                                   /* 212 */
PORT(004878d0) { AR0 = SELF->opponent_process; R4 = VIEW(struct process, AR0)->doing; held_by_that(); }        /* 88, 215 */
PORT(004877a0) {                                                    /* 87 */
    drop_weapon();
    if (LEAVE) return;
    face_opponent();
    SELF->spare[3] = R0 = 1;
    animation_waits(REF(0x004FE3CCu));
    R4 = 513;
    AR4 = 0x00487810u;
    held_while();
}
static void strangled_picture(void) {
    frame_play();
    if (LEAVE || !(FLAGS & CARRY)) return;
    R0 = 4;
    OBJECT(AR6)->frame = 4;
}
PORT(00487880) { strangled_picture(); }
PORT(00487810) {                           /* and blood every eighth frame */
    int32_t left = (int32_t)SELF->spare[3] - 1;
    R0 = left ? (uint32_t)left : 8;
    SELF->spare[3] = R0;
    if (!left) {
        R0 = 15;
        bleed();
        if (LEAVE) return;
        play_from_list(SOUNDS_3, R0 = 5);
        if (LEAVE) return;
    }
    strangled_picture();
}
PORT(00487a10) {                                                    /* 164 */
    doing(0x1014);
    drop_weapon();
    if (LEAVE) return;
    fighter_stand(AR6);
    slides();
    do_script(0x004ECF60u);
}

/* Whirled round the other one, on a spiral outwards: F7 is the angle, F6 how far away. */
#define WHIRLED 0x00487A60u
void on_spiral(void) {
    fixed angle = F2;
    F1 = cosine_of(F2);
    sine_of(F2);
    F1 = F1 * F5;
    F0 = F0 * F5;
    F0 = F4 + F0;
    F1 = F3 + F1;
    F2 = angle;
}
static void whirl(void) {
    may_touch = R0 = 2;
    F5 = F6;
    F2 = F7;
    F3 = OBJECT(AR5)->position.x;
    F4 = OBJECT(AR5)->position.z;
    on_spiral();
    OBJECT(AR6)->position.x = F1;
    OBJECT(AR6)->position.z = F0;
    F7 = F7 + 0.3_f;
    F6 = F6 + 0.01_f;
    if (F6 > 3.0_f) F6 = 5.0_f;
}
PORT(00487dc0) { whirl(); }
static fixed out_from_middle(void) {               /* the direction from the other one to the middle of the arena */
    F2 = -OBJECT(AR5)->position.x;
    F3 = -OBJECT(AR5)->position.z;
    return direction_of(F2, F3);
}
PORT(00487a60) {                                                   /* 98 */
    switch (step_now()) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        R0 = 5;
        play_voice();
        if (LEAVE) return;
        doing(0x100D);
        state_set(0x80);
        animation_runs_at(0x00540B58u);
        AR5 = SELF->opponent;
        F0 = OBJECT(AR5)->position.x;
        F1 = OBJECT(AR5)->position.z;
        F2 = OBJECT(AR6)->position.x - F0;
        F3 = OBJECT(AR6)->position.z - F1;
        F7 = direction_of(F2, F3);
        F6 = 0.5_f;
        break;
    case 1:
        whirl();
        F0 = OBJECT(AR6)->position.y - 0.01_f;
        if (-2.8_f > F0) F0 = -2.8_f;
        OBJECT(AR6)->position.y = F0;
        opponent_doing();
        if (R0 != 0x1000) {
            process_sleep(1, WHIRLED, 2);
            return;
        }
        break;
    case 2:                                        /* let go when that throws him to the middle */
        whirl();
        out_from_middle();
        R1 = R0;
        F0 = angle_wrap_r0(F7);
        F0 = F0 - F1;
        if (0.0_f > F0) F0 = -F0;
        if (F0 > 0.31_f) {
            process_sleep(1, WHIRLED, 2);
            return;
        }
        F2 = out_from_middle();
        F5 = F6;
        F3 = OBJECT(AR5)->position.x;
        F4 = OBJECT(AR5)->position.z;
        on_spiral();
        OBJECT(AR6)->position.x = F1;
        OBJECT(AR6)->position.z = F0;
        state_clear(0x80);
        process_sleep(1, WHIRLED, 3);
        return;
    default:
        face_opponent();
        do_script(0x004ECF98u);
        return;
    }
    process_sleep(1, WHIRLED, 1);
}

/* ---- lifted -------------------------------------------------------------------------------------------------------------------------------- */

#define HANGS 0x00488240u
PORT(00488240) {
    switch (step_now()) {
    case 0: process_sleep(8, HANGS, 1); return;
    case 1:
        play_from_list(SOUNDS_2, R0 = 64);
        if (LEAVE) return;
        OBJECT(AR6)->fall = F0 = -0.002_f;
        process_call(wait_until_rising, HANGS, 2);
        return;
    case 2: process_sleep(8, HANGS, 3); return;
    default: process_return();
    }
}
static void falls_slowly(void) {
    OBJECT(AR6)->fall = F0 = 0.002_f;
    stack_push(HANGS);
    wait_to_fall();
}
PORT(00488200) { falls_slowly(); }
PORT(004881d0) {
    show_last_picture(REF(0x004FE690u));
    if (!LEAVE) do_script(0x004ECFC8u);
}
#define LIFTED 0x00487F20u
PORT(00487f20) {                                                   /* 92 */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        doing(0x1001);
        R0 = 5;
        play_voice();
        if (LEAVE) return;
        animation_runs(REF(0x004FDDCCu));
        whirled();
        OBJECT(AR6)->fall = F0 = -0.01_f;
        process_sleep(10, LIFTED, 1);
        return;
    case 1:
        OBJECT(AR6)->fall = F0 = 0.0_f;
        R5 = 20;
        process_sleep(1, LIFTED, 2);
        return;
    case 2:
        OBJECT(AR6)->velocity.y = F0 = OBJECT(AR6)->velocity.y * 0.9_f;
        if (--R5) {
            process_sleep(1, LIFTED, 2);
            return;
        }
        play_from_list(SOUNDS_2, R0 = 64);
        if (LEAVE) return;
        break;
    case 3:
    case 4:
    case 5:
        break;
    default:
        doing(0x1002);
        OBJECT(AR6)->fall = F0 = 0.05_f;
        stack_push(0x004881D0u);
        wait_to_land();
        return;
    }
    process_call(falls_slowly, LIFTED, step < 3 ? 3 : step + 1);
}
PORT(00488360) {                                                      /* 97 */
    if (!step_now()) {
        doing(0x1002);
        OBJECT(AR6)->fall = F0 = -0.07_f;
        process_sleep(4, 0x00488360u, 1);
        return;
    }
    OBJECT(AR6)->fall = F0 = 0.06_f;
    stack_push(0x00488400u);
    wait_to_land();
}
PORT(00488400) {
    show_last_picture(REF(0x004FE690u));
    if (LEAVE) return;
    one_blow_more();
    do_script(0x004ECFD8u);
}
PORT(00488440) { script(0x004ED010u); }                            /* 157 */
static void bleeds(uint32_t how) {
    R0 = how;
    bleed();
    if (!LEAVE) script(0x004ED028u);
}
PORT(00488450) { bleeds(15); }                                   /* 163 */
PORT(00488470) { bleeds(9); }                                    /* 93 */
PORT(00488490) { script(0x004ED028u); }
PORT(004884a0) { script(0x004ED038u); }                            /* 94 */
PORT(004884b0) {                                                   /* 161 */
    switch (step_now()) {
    case 0:
        process_call(play_from_here, 0x004884B0u, 1);
        return;
    case 1:
        sway();
        process_sleep(64, 0x004884B0u, 2);
        return;
    default:
        next_move();
    }
}

/* Flung out of the picture, towards the camera. */
static void to_camera(void) {
    F5 = 0.3_f;
    AR5 = the_camera;
    port_call(0x00490EB0u);
}
PORT(004887f0) { to_camera(); }
PORT(00488580) {                                                   /* 47 */
    if (!pushes_and_drops()) return;
    state_set(0x40);
    R0 = 161;
    opponent_reacts();
    if (LEAVE) return;
    to_camera();
    if (!LEAVE) do_script(0x004ED050u);
}
static void cries(uint32_t address) { play_one_of(VOICE_018); if (!LEAVE) do_script(address); }
static void stands_and_cries(void) { fighter_stand(AR6); cries(0x004ED080u); }
PORT(00488730) { cries(0x004ED068u); }
PORT(004887c0) { stands_and_cries(); }
PORT(004885e0) {
    if (!step_now()) {
        R5 = 20;
        process_sleep(1, 0x004885E0u, 1);
        return;
    }
    uint32_t left = R5;
    to_camera();
    R5 = left - 1;
    if (R5) {
        F0 = OBJECT(AR6)->velocity.x;
        if (F0 == 0.0_f) {
            F1 = OBJECT(AR6)->velocity.z;
            if (F1 == 0.0_f) {
                stands_and_cries();
                return;
            }
        }
        AR5 = the_camera;
        const struct vector *me = &OBJECT(AR6)->position, *it = &OBJECT(AR5)->position;
        F0 = me->x;
        F1 = me->z;
        F2 = it->x - F0;
        F3 = it->z - F1;
        F2 = F2 * F2;
        F3 = F3 * F3 + F2;
        if (F3 > 8.0_f) {
            process_sleep(1, 0x004885E0u, 1);
            return;
        }
    }
    cries(0x004ED068u);
}
PORT(00488750) {
    if (!step_now()) {
        OBJECT(AR6)->velocity.y = F0 = 0.05_f;
        process_sleep(40, 0x00488750u, 1);
        return;
    }
    fighter_stand(AR6);
    next_move();
}

static void bleeding(void) { drops(0x004ED0A0u); }
PORT(004888a0) { bleeding(); }
PORT(00488810) {                                                   /* 121 */
    edge_pushes_back();
    if (LEAVE) return;
    R0 = 9;
    bleed();
    if (LEAVE) return;
    hurts_less(0.4_f);
    bleeding();
}
static void bleeding_at_edge(void) { edge_pushes_back(); if (!LEAVE) bleeding(); }
PORT(00488880) { bleeding_at_edge(); }                             /* 95 */
PORT(00488860) { R0 = 0; bleed(); if (!LEAVE) bleeding_at_edge(); }            /* 138 */
PORT(004888c0) { drops(0x004ED0E0u); }                           /* 84 */
PORT(004888e0) {                           /* as long as the other one does 518 */
    if (step_now()) {
        opponent_doing();
        if (R0 != 518) {
            is_free();
            return;
        }
    }
    R0 = 14;
    bleed();
    if (LEAVE) return;
    animation_waits(REF(0x004FE3CCu));
    R0 = 4;
    OBJECT(AR6)->frame = 4;
    process_call(play_from_here, 0x004888E0u, 1);
}
PORT(004889e0) { face_opponent(); do_script(0x004ED0F0u); }                      /* 82 */
PORT(00488a00) {                              /* a hook: he falls when the other one lets go of him */
    int first = AR6 == fighter_1;
    AR0 = first ? fighter_1_process : fighter_2_process;
    AR1 = first ? fighter_2_process : fighter_1_process;
    R0 = VIEW(struct process, AR1)->doing;
    if (R0 == 514) return;
    clear_hook();
    AR1 = 0x004859B0u;
    process_restart();
}
PORT(00488aa0) { pushes_drops(0x004ED158u); }                    /* 127 */
PORT(00488d60) {                                                    /* 172 */
    object_start(AR6);
    drop_weapon();
    if (LEAVE) return;
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
    wait_forever();
}

/* ---- what the last blow does to him ------------------------------------------------------------------------------------------------------------ */

PORT(004813b0) {                                                     /* 176 */
    turn_over();
    no_edge = R0 = 600;
    animation_runs_at(0x00540B68u);
    AR1 = the_camera;
    F0 = OBJECT(AR1)->position.y += 1.5_f;
    AR1 += offsetof(struct object, position) / 4;
    F1 = 0.2_f;
    F2 = 0.001_f;
    port_call(0x00477030u);
    if (LEAVE) return;
    AR1 = the_camera;
    F0 = OBJECT(AR1)->position.y -= 1.5_f;
    wait_forever();
}
static void five_at_once(void) {
    if (step_now()) {
        process_return();
        return;
    }
    process_start(0x0044DEB0u, 615);
    process_start(0x0044E0E0u, 615);
    process_start(0x0044E270u, 615);
    process_start(0x0044E1B0u, 615);
    process_start(0x0044EA10u, 615);
    process_sleep(160, 0x00489160u, 1);
}
PORT(00489160) { five_at_once(); }
static void six_at_once(void) { process_start(0x0044EB50u, 615); five_at_once(); }
PORT(00489210) { six_at_once(); }
PORT(00481470) {                                                    /* 177 */
    if (step_now()) {
        wait_forever();
        return;
    }
    AR4 = AR6;
    AR5 = SELF->opponent;
    process_call(six_at_once, 0x00481470u, 1);
}
PORT(00481510) {                                                    /* 178 */
    AR4 = AR6;
    port_call(0x00452730u);
    if (LEAVE) return;
    AR6 = AR4;
    AR5 = AR6;
    process_start_as_this(0x00455C40u);
    do_script(0x004ED228u);
}
PORT(00481560) { process_start(0x0046A2D0u, 38); do_script(0x004ED258u); }      /* 179 */
static void looks_away(void) {
    OBJECT(AR6)->flags &= ~(uint32_t)MIRRORED;
    direction_to_opponent();
    F2 = F4;
    F3 = F5;
    direction_of(F2, F3);
    OBJECT(AR6)->angles.y = F0 = F0 - 1.57_f;
}
PORT(004816c0) { looks_away(); }
PORT(00481580) {                                                     /* 180 */
    if (!step_now()) {
        process_sleep(28, 0x00481580u, 1);
        return;
    }
    looks_away();
    do_script(0x004ED278u);
}
/* His pieces fly off one after the other: a list of numbers, meshes and routines for each. */
#define PIECES 0x00481940u
static void pieces(void) {
    if (!step_now()) AR5 = REF(0x004ED408u);
    R4 = *VIEW(uint32_t, AR5++);
    if (!R4) {
        process_return();
        return;
    }
    R5 = *VIEW(uint32_t, AR5++);
    AR2 = *VIEW(uint32_t, AR5++);
    R2 = 0;
    process_create(AR2);
    process_sleep(5, PIECES, 1);
}
PORT(00481940) { pieces(); }
static void is_bones(void) {                  /* another object takes his place */
    AR5 = AR6;
    fighter_stop(AR6);
    port_call(0x0041D770u);
    if (LEAVE) return;
    AR1 = REF(0x005360DCu);
    AR0 = AR5 == fighter_1 ? REF(0x005360D8u) : AR1;
    *EDIT(ref, AR0) = AR6;
}
PORT(004818d0) { is_bones(); }
static void to_pieces(int stops, uint32_t routine, uint32_t address) {
    if (!step_now()) {
        R6 = *(const uint32_t *)&OBJECT(AR6)->velocity.x;
        R7 = *(const uint32_t *)&OBJECT(AR6)->velocity.z;
        if (stops) fighter_stop(AR6);
        process_call(pieces, routine, 1);
        return;
    }
    is_bones();
    if (!LEAVE) do_script(address);
}
PORT(004815e0) { to_pieces(1, 0x004815E0u, 0x004ED2B8u); }
PORT(00481740) { to_pieces(0, 0x00481740u, 0x004ED290u); }
PORT(00481700) {                                                    /* 181 */
    looks_away();
    process_start(0x00481A00u, 38);
    process_start(0x00481A70u, 38);
    do_script(0x004ED2C0u);
}
PORT(00481810) {
    if (!step_now()) {
        R2 = 61;
        play_numbered();
        if (LEAVE) return;
        F0 = OBJECT(AR6)->position.y -= 0.08_f;
        process_sleep(60, 0x00481810u, 1);
        return;
    }
    outside_sound_ends(5010);
    AR0 = the_camera;
    OBJECT(AR0)->velocity.y = F0 = -0.01_f;
    wait_forever();
}
PORT(00481a00) {                              /* he shivers up and down */
    if (!step_now()) {
        F6 = -0.03_f;
    }
    OBJECT(AR6)->velocity.y = F6;
    F6 = -F6;
    process_sleep(5, 0x00481A00u, 1);
}
PORT(00481a70) {                           /* a sound, three times */
    if (!step_now()) {
        R5 = 3;
    } else {
        if (!--R5) {
            wait_forever();
            return;
        }
    }
    play_from_list(SOUNDS_2, R0 = 63);
    if (!LEAVE) process_sleep(59, 0x00481A70u, 1);
}
/* A part of his (R4), with another mesh, is an object of its own for a while. */
static void flies_off(void) {
    if (step_now()) {
        object_free_quietly(AR6);
        process_end();
        return;
    }
    play_one_of(0x004ED980u);
    if (LEAVE) return;
    F6 = F6 * 10.0_f;
    F7 = F7 * 10.0_f;
    OBJECT(AR6)->velocity.x = F6;
    OBJECT(AR6)->velocity.z = F7;
    OBJECT(AR6)->spin.z = F0 = 0.1_f;
    process_sleep(45, 0x00481C60u, 1);
}
PORT(00481c60) { flies_off(); }
PORT(00481af0) {
    R0 = R4;
    part_to_object();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        process_end();
        return;
    }
    ref piece = AR0;
    AR0 = part_with(AR6, R0 = R4);
    R0 = R5;
    part_set_mesh(AR0, R0);
    AR5 = AR0;
    while ((R0 = *VIEW(uint32_t, AR5))) {          /* what hangs from it */
        AR0 = R0;
        part_free(AR0, AR6);
    }
    AR6 = piece;
    flies_off();
}
PORT(00481bd0) {
    R0 = R4;
    part_to_model();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        process_end();
        return;
    }
    ref piece = AR0;
    AR0 = part_with(AR6, R0 = R4);
    R0 = R5;
    part_set_mesh(AR0, R0);
    AR6 = piece;
    flies_off();
}

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h). The numbers are Gold's ======================================================================== */

PORT(00122a80) { /* 202 */
    frees_577();
    hurts_less(0.4_f);
    drop_weapon();
    if (!LEAVE) do_script(0x004EC740u);
}
PORT(0012a9e0) { on_ground_then(0, golds(0x8C32B278)); }              /* 193 */
PORT(0012aa40) { on_ground_then(0, golds(0x8C32B280)); }              /* 198 */
PORT(0012aaa0) { script(golds(0x8C32B288)); }                            /* 203 */
PORT(0012aac0) {
    if (!step_now()) {
        missile_begins();
        go_towards(F0 = 0.02_f);
        process_sleep(1, 0x0012AAC0u, 1);
        return;
    }
    F0 = apart;
    if (F0 > 0.8_f) {
        process_sleep(1, 0x0012AAC0u, 1);
        return;
    }
    OBJECT(AR6)->velocity.x = 0.0_f;
    OBJECT(AR6)->velocity.z = 0.0_f;
    process_end();
}
PORT(0012aba0) { /* 194 */
    if (!step_now()) {
        drop_weapon();
        if (LEAVE) return;
        animation_runs(golds_ref(0x8C558E10));
        state_set(0x80);
        process_start(0x0012AAC0u, 38);
    } else {
        opponent_doing();
        if (R0 != 278) {
            state_clear(0x80);
            script(golds(0x8C32B2E8));
            return;
        }
    }
    process_sleep(1, 0x0012ABA0u, 1);
}
PORT(0012aca0) { /* he shivers to and fro, while he is held up there */
    if (!step_now()) {
        F6 = -0.02_f;
    } else {
        AR0 = VIEW(struct process, AR5)->opponent_process;
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 != 279) {
            F0 = OBJECT(AR6)->position.y;
            if (!(F0 > -2.8_f)) {
                process_end();
                return;
            }
        }
    }
    OBJECT(AR6)->velocity.x = F6;
    OBJECT(AR6)->velocity.z = F6;
    F6 = -F6;
    process_sleep(5, 0x0012ACA0u, 1);
}
#define HELD_UP 0x0012ADC0u
PORT(0012adc0) { /* 195 */
    switch (step_now()) {
    case 0:
        drop_weapon();
        if (LEAVE) return;
        animation_runs(golds_ref(0x8C558E58));
        state_set(0x80);
        process_sleep(8, HELD_UP, 1);
        return;
    case 1:
        AR5 = AR7;
        process_start(0x0012ACA0u, 38);
        animation_runs(golds_ref(0x8C558E64));
        leap(-0.0_f, -0.01_f, 0.0_f);
        process_sleep(1, HELD_UP, 2);
        return;
    case 2:
        opponent_doing();
        if (R0 == 279) {
            process_sleep(1, HELD_UP, 2);
            return;
        }
        F0 = OBJECT(AR6)->position.y;
        if (F0 > -2.8_f) {
            process_sleep(1, HELD_UP, 2);
            return;
        }
        OBJECT(AR6)->velocity.x = 0.0_f;
        OBJECT(AR6)->velocity.z = 0.0_f;
        leap(-0.025_f, -0.0_f, 0.0_f);
        AR4 = 32;
        AR5 = 0;
        F6 = -0.02_f;
        break;
    }
    OBJECT(AR6)->velocity.y = F6;                  /* up and down, and then he drops */
    if ((int32_t)++AR5 > 3) {
        F6 = -F6;
        AR5 = 0;
    }
    if (--AR4) {
        process_sleep(1, HELD_UP, 3);
        return;
    }
    OBJECT(AR6)->velocity.y = 0.0_f;
    OBJECT(AR6)->fall = F0 = 0.06_f;
    show_last_picture(REF(0x004FE690u));
    if (!LEAVE) do_script(golds(0x8C32B2A4));
}
PORT(0012b020) { freed(golds(0x8C32B2C0)); }                             /* 196 */
PORT(0012b0e0) { script(golds(0x8C32B2E8)); }                            /* 199 */
PORT(0012b100) { script(golds(0x8C32B318)); }
PORT(0012b120) { script(golds(0x8C32B348)); }
PORT(0012b140) { drops(golds(0x8C32B370)); }                           /* 200 */
PORT(0012b180) { drops(golds(0x8C32B3BC)); }                           /* 201 */
PORT(0012b1c0) { one_blow_more(); if (pushes_and_drops()) do_script(golds(0x8C32B408)); }       /* 206 */
PORT(0012b220) { drops(golds(0x8C32B454)); }                           /* 204 */
PORT(0012b060) { let_fall(); }
#endif
