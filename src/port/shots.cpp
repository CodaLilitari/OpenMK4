/* The characters' special moves that throw or shoot something: those that do_move finds in the list with bit 2.
 *
 * A missile is an object with a process of its own. The thrower's script (moves.cpp) starts that process at the right
 * moment, and it does not matter any more what he does then. A list of four words says what a missile does: the blow it
 * strikes, and three routines, for each frame it flies, for when it hits, and for when it has left the arena.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- what they share ---------------------------------------------------------------------------------------------- */

enum { MISSILE = 67 };                             /* the kind of the object */
enum { AIM_X = 14, AIM_Z = 15 };                   /* of the thrower's numbers: the direction in which he throws */
enum { LEFT = 11, DIRECTION = 16, EVERY_THIRD = 17 };      /* of the missile's: frames, and where the opponent was */
struct flight { uint32_t blow, each_frame, hits, is_out; };

/* A move that begins with the aim, and a script for the rest. */
void aims(void) {
    F0 = towards[0].x;
    F1 = towards[0].z;
    if (AR6 != fighter_1) {
        F0 = towards[1].x;
        F1 = towards[1].z;
    }
    SELF->number[AIM_X] = F0;
    SELF->number[AIM_Z] = F1;
}
PORT(0049c660) { aims(); }
static void throws(uint32_t what, uint32_t script) {
    aims();
    if (what) doing(what);
    do_script(script);
}
static void throws_as(uint32_t what, uint32_t script) {
    doing(what);
    aims();
    do_script(script);
}
static void move_goes_over(uint32_t routine) {
    if (step_now()) {
        move_over();
        return;
    }
    doing(0x1016);
    process_call(play_from_here, routine, 1);
}

/* The missile's process begins: AR6 is who throws it. F6 and F7 say where to. */
void missile_begins(void) {
    AR1 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    F6 = VIEW(struct process, AR1)->number[AIM_X];
    F7 = VIEW(struct process, AR1)->number[AIM_Z];
    AR1 = fighter_2;
    AR2 = fighter_2_process;
    AR3 = GLOBAL(ref, 0x0053FF90u);                /* the direction to him is there */
    AR4 = GLOBAL(ref, 0x0053FF94u);
    if (AR1 == AR6) {
        AR1 = fighter_1;
        AR2 = fighter_1_process;
        AR3 = GLOBAL(ref, 0x0053FF98u);
        AR4 = GLOBAL(ref, 0x0053FF9Cu);
    }
    struct process *self = SELF;
    self->opponent = AR1;
    self->opponent_process = AR2;
    self->toward_x = AR3;
    self->toward_z = AR4;
}
PORT(0049c590) { missile_begins(); }

/* The missile AR0 is put in front of the thrower. AR3: how far, how much higher, and what its parts show. */
void set_off(void) {
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    F3 = *VIEW(fixed, AR3++);
    F4 = F6 * F3;
    F5 = F3 * F7;
    F0 = F4 + he->position.x;
    F2 = F5 + he->position.z;
    F1 = *VIEW(fixed, AR3++) + he->position.y;
    it->position = vector{F0, F1, F2};
    F0 = quarter_turn + he->angles.y;
    it->angles.y = angle_wrap_r0(F0);
    R0 = it->kind = MISSILE;
    R0 = 255;
    object_plain();
    object_show(drawn_fe0c, AR0);
    R0 = it->flags |= he->flags & MIRRORED;
    AR1 = *VIEW(ref, AR3++);
    if (AR1) object_set_scripts();
    set_flag(ZERO, !AR0);
}
PORT(0049c3c0) { set_off(); }
/* One from a model, which the list begins with: AR0, or 0 with zero set. */
int missile_from(uint32_t list) {
    AR3 = REF(list);
    AR1 = *VIEW(ref, AR3++);
    ref thrower = AR6;
    object_from_model_numbered();
    if (LEAVE) return 0;
    AR6 = thrower;
    if (FLAGS & ZERO) return 0;
    set_off();
    return 1;
}
PORT(0049c350) { missile_from(c->argument[0]); }

/* So fast, from the direction. It is AR6 from now on. */
static void at_speed(fixed speed) {
    F6 = F6 * speed;
    F7 = F7 * speed;
    OBJECT(AR0)->velocity.x = F6;
    OBJECT(AR0)->velocity.z = F7;
    AR6 = AR0;
}
/* An object from a script or a whole model at the thrower's place. */
static void at_his_place(void) {
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    R0 = it->kind = MISSILE;
    F0 = he->position.x;
    F1 = he->position.y;
    F2 = he->position.z;
    it->position = vector{F0, F1, F2};
}
static void same_side(void) { R0 = OBJECT(AR0)->flags |= VIEW(struct object, AR6)->flags & MIRRORED; }

/* Where the opponent is from here. */
static void notes_direction(void) {
    uint32_t r5 = R5;
    AR0 = SELF->opponent;
    const struct object *me = VIEW(struct object, AR6), *him = VIEW(struct object, AR0);
    F0 = me->position.x;
    F1 = me->position.z;
    F2 = him->position.x - F0;
    F3 = him->position.z - F1;
    F0 = direction_of(F2, F3);
    SELF->number[DIRECTION] = angle_wrap_r0(F0);
    R5 = r5;
}
PORT(0049ca00) { notes_direction(); }

/* It flies. AR4 is its list. If R5 is 0, it goes over the head of an opponent who ducks. */
#define FLIES 0x0049C700u
static void strikes_him(void) {                    /* if he is before it or behind it, and not beside it */
    uint32_t r0 = R0, r5 = R5;
    const struct object *it = VIEW(struct object, AR6);
    AR0 = SELF->opponent;
    F2 = OBJECT(AR0)->position.x - it->position.x;
    F3 = OBJECT(AR0)->position.z - it->position.z;
    direction_of(F2, F3);
    F1 = SELF->number[DIRECTION];
    F5 = angle_wrap_r0(F0);
    F0 = angle_wrap_r0(F0 + half_turn);
    fixed before = F5 - F1, behind = F0 - F1;
    if (0.0_f > before) before = -before;
    if (0.0_f > behind) behind = -behind;
    R5 = r5;
    R0 = r0;
    if (behind > 0.1_f && before > 0.1_f) FLAGS = (FLAGS & ~(uint32_t)CARRY) | ZERO;
    else try_blow(BLOWS_FROM_AFAR);
}
PORT(0049c860) { strikes_him(); }
static int is_at_him(uint32_t blow) {              /* and strikes */
    R0 = blow;
    strikes_him();
    return !LEAVE && FLAGS & CARRY;
}
static void flying(void) {
    if (!step_now()) notes_direction();
    const struct flight *its = VIEW(struct flight, AR4);
    if (R5 || opponent_doing() != 0x2001) {
        uint32_t r5 = R5;
        int hits = is_at_him(its->blow);
        if (LEAVE) return;
        R5 = r5;
        if (hits) {
            AR0 = its->hits;
            port_go_on(AR0);
            return;
        }
    }
    AR0 = its->each_frame;
    set_flag(ZERO, !AR0);
    if (AR0) port_call(AR0);
    if (!LEAVE) process_sleep(1, FLIES, 1);
}
PORT(0049c700) { flying(); }
static void flies(uint32_t list) { AR4 = REF(list); R5 = 0; flying(); }
static void flies_low(uint32_t list) { AR4 = REF(list); R5 = 1; flying(); }
PORT(0049c6e0) { flies(c->argument[0]); }
PORT(0049c6c0) { flies_low(c->argument[0]); }

/* And out of the arena. */
static void flown(void) { AR0 = VIEW(struct flight, AR4)->is_out; port_go_on(AR0); }
PORT(0049c840) { flown(); }
static int is_out(void) {
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    F0 = F0 * F0;
    F1 = F1 * F1 + F0;
    F2 = edge + 12.0_f;
    return F1 > F2;
}
PORT(0049bc50) { is_out(); }
static void flown_if_out(void) { if (is_out()) flown(); }
static void only_flies(void) { flown_if_out(); }

/* That was it. */
static void missile_ends(void) { object_free_quietly(AR6); process_end(); }
/* A number that goes 3, 2, 1, over and over: true once in three frames. */
static int third_frame(void) {
    uint32_t left = R0 = SELF->local[EVERY_THIRD] - 1;
    if (!left) R0 = 3;
    SELF->local[EVERY_THIRD] = R0;
    return !left;
}
static int time_is_up(void) { return !(R0 = --SELF->local[LEFT]); }
static void lives_for(uint32_t frames) { R0 = SELF->local[LEFT] = frames; }
/* The usual one: from a model, with a certain speed. */
static void thrown(uint32_t model, fixed speed, uint32_t frames, uint32_t flight) {
    missile_begins();
    if (!missile_from(model)) {
        if (!LEAVE) process_end();
        return;
    }
    at_speed(speed);
    if (frames) lives_for(frames);
    flies(flight);
}

/* ---- fireballs ------------------------------------------------------------------------------------------------------------ */

/* One from a script: AR0. A cloud flies out behind it. */
static void with_cloud(void) {
    AR2 = AR0;
    AR0 = OBJECT(AR0)->parts;
    part_add_particles(AR0, R0 = 1);
    if (!(FLAGS & ZERO)) {
        AR1 = scratch_a;
        F0 = VECTOR(AR1)->x = OBJECT(AR2)->velocity.x * -0.8_f;
        F0 = VECTOR(AR1)->y = 0.0_f;
        F0 = VECTOR(AR1)->z = OBJECT(AR2)->velocity.z * -0.8_f;
        particle_place(AR0, AR1);
    }
    AR0 = OBJECT(AR2)->parts;
    AR0 = PART(AR0)->motion;
    R0 = MOTION(AR0)->flags |= SIZED;
    F0 = MOTION(AR0)->size = 0.75_f;
    AR0 = AR2;
}
static void fifth_speed(void) { at_speed(0.2_f); }
PORT(00498de0) { fifth_speed(); }
static int ball_from(uint32_t script) {
    enum { IN_FRONT = REF(0x004F07F0u) };
    ref thrower = AR6;
    object_from_script(script);
    if (LEAVE) return 0;
    AR0 = AR6;
    AR6 = thrower;
    if (FLAGS & ZERO) {
        process_end();
        return 0;
    }
    AR3 = IN_FRONT;
    set_off();
    fifth_speed();
    F0 = OBJECT(AR0)->angles.y = 0.0_f;
    return 1;
}
static void ball(void) { if (ball_from(REF(0x004D4718u))) with_cloud(); }
PORT(00498c30) { ball(); }

/* Tanya's, and Noob Saibot's (2000a). It leaves a trail (projectiles.cpp). */
PORT(00498bc0) { throws(777, 0x004F0250u); }
PORT(00498c00) { missile_begins(); ball(); if (!LEAVE) flies(0x004F0298u); }
static void trail(uint32_t odd) { R0 = frames_passed; if ((R0 & 1) == odd) purple_trail(); }   /* every other frame */
PORT(00498e40) { trail(0); if (!LEAVE) flown_if_out(); }
PORT(00498e80) { purple_blast(); missile_ends(); }
PORT(00498ea0) { missile_ends(); }
/* From the air it flies down (2000b). */
PORT(00498ec0) { throws(778, 0x004F02A8u); }
static void lands_after(void) { F0 = 0.008_f; F1 = 0.0_f; hop_back(); }
PORT(00498f00) { lands_after(); }
PORT(00498f20) {
    missile_begins();
    ball();
    if (LEAVE) return;
    F0 = OBJECT(AR6)->velocity.y = 0.14_f;
    flies_low(0x004F02D0u);
}
PORT(00498f70) {
    trail(1);
    F0 = OBJECT(AR6)->position.y;
    if (F0 > 0.0_f) {                               /* onto the ground */
        shake(R4 = 0);
        play_from_list(SOUNDS_2, R0 = 26);
        if (LEAVE) return;
        purple_blast();
        object_free_quietly(AR6);
        process_end();
        return;
    }
    if (time_is_up()) flown();
}

/* Cage's, high (20014) or in an arc (20013) */
static void cage_throws(void) {
    SELF->doing = R0;
    aims();
    light_gathers();
    do_script(0x004F00C0u);
}
PORT(004970e0) { cage_throws(); }
PORT(004970c0) { R0 = 786; cage_throws(); }
PORT(004970d0) { R0 = 785; cage_throws(); }
static int green_ball(void) {
    SELF->number[LEFT] = F6;
    SELF->number[LEFT + 1] = F7;
    uint32_t r5 = R5;
    if (!ball_from(REF(0x004D4788u))) return 0;
    R5 = r5;
    return 1;
}
PORT(00497460) { green_ball(); }
PORT(00497120) {
    missile_begins();
    AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    R5 = VIEW(struct process, AR0)->doing;
    if (!green_ball()) return;
    int high = R5 == 785;
    F2 = 0.01_f;
    F1 = high ? 0.006_f : F2;
    F0 = high ? -0.1_f : -0.2_f;
    OBJECT(AR0)->velocity.y = F0;
    OBJECT(AR0)->fall = F1;
    with_cloud();
    F6 = SELF->number[LEFT];
    F7 = SELF->number[LEFT + 1];
    F6 = F6 * 0.2_f;
    F7 = F7 * 0.2_f;
    OBJECT(AR0)->velocity.x = F6;
    OBJECT(AR0)->velocity.z = F7;
    glow_add(0x8000);
    glow_from(AR6);
    AR6 = AR0;
    lives_for(48);
    flies(0x004F00F0u);
}
static void falls_faster(void) {
    F1 = OBJECT(AR6)->fall;
    F0 = OBJECT(AR6)->velocity.y += F1;
}
PORT(00497390) {
    green_light();
    if (LEAVE) return;
    falls_faster();
    flown_if_out();
}
PORT(004973f0) {
    play_from_list(SOUNDS_2, R0 = R7 == 1 ? 97 : 96);
    if (LEAVE) return;
    green_flash_too();
    if (LEAVE) return;
    streaks();
    if (!LEAVE) missile_ends();
}
PORT(00497440) { missile_ends(); }

/* Liu Kang's: high (20001), and low (20002). From the air it is the high one. */
static void dragon(void) {                         /* it lives for 48 frames and glitters every third */
    at_speed(0.2_f);
    lives_for(48);
    R0 = SELF->local[EVERY_THIRD] = 1;
}
PORT(0049c210) { dragon(); }
static void dragon_flies(void) { dragon(); flies(0x004F0758u); }
PORT(0049c1f0) { dragon_flies(); }
static void dragon_thrown(uint32_t model) {
    missile_begins();
    if (missile_from(model)) dragon_flies();
    else if (!LEAVE) process_end();
}
static void dragon_low(uint32_t model, uint32_t flight) {
    missile_begins();
    if (missile_from(model)) {
        dragon();
        flies_low(flight);
    } else if (!LEAVE) {
        process_end();
    }
}
static void from_the_air(void) { doing(782); do_script(0x004F06E0u); }
PORT(0049c030) { from_the_air(); }
PORT(0049bfe0) {
    aims();
    he_in_air();
    if (FLAGS & CARRY) {
        from_the_air();
        return;
    }
    doing(780);
    do_script(0x004F06A8u);
}
PORT(0049bfa0) { throws_as(781, 0x004F0660u); }
PORT(0049c120) { dragon_thrown(0x004F0718u); }
PORT(0049c1b0) { dragon_thrown(0x004F0748u); }
PORT(0049c160) { dragon_low(0x004F0728u, 0x004F0738u); }
PORT(0049c060) { rise(0.0_f, 0.008_f); stack_push(0x0049C0A0u); wait_to_land(); }
PORT(0049c0a0) {
    if (step_now()) move_over();
    else process_call(landing, 0x0049C0A0u, 1);
}
static void glitters_and_flies(void) {
    TESTED = SELF->local[EVERY_THIRD] - 1;
    if (third_frame()) fire_trail();
    if (!LEAVE && time_is_up()) flown();
}
PORT(0049c290) { glitters_and_flies(); }
PORT(0049c300) {
    orange_flash();
    if (LEAVE) return;
    pieces_bounce();
    if (!LEAVE) missile_ends();
}
PORT(0049c330) { missile_ends(); }
/* Shinnok's, which nobody but the computer throws (20000 and 2001a) */
PORT(0049cac0) { throws(0, 0x004F0778u); }
PORT(0049cae0) { dragon_low(0x004F07B8u, 0x004F07C8u); }

/* ---- other things that are thrown ---------------------------------------------------------------------------------------------- */

/* Reiko: six stars (20018) */
PORT(00496e00) {
    happens_now(18);
    aims();
    doing(789);
    do_script(0x004F0020u);
}
static void star(void) {
    AR1 = REF(0x004E1AC8u);
    object_from_model();
    if (LEAVE) return;
    object_show_world(AR0);
    if (!LEAVE) at_his_place();
}
PORT(00496e50) {
    sprays();
    missile_begins();
    star();
    if (LEAVE) return;
    at_speed(0.19_f);
    flies(0x004F0068u);
}
PORT(00496f60) { only_flies(); }
PORT(00496f90) { play_from_list(SOUNDS_2, R0 = 101); if (!LEAVE) missile_ends(); }
PORT(00496fb0) { missile_ends(); }

/* Reptile: acid (2000c) */
PORT(00498920) {
    happens_now(7);
    aims();
    doing(779);
    do_script(0x004F01D0u);
}
PORT(00498970) {
    play_from_list(SOUNDS_2, R0 = 71);
    if (LEAVE) return;
    missile_begins();
    star();
    if (LEAVE) return;
    same_side();
    at_speed(0.14_f);
    flies(0x004F0240u);
}
PORT(00498ae0) { only_flies(); }
PORT(00498b10) {
    if (!step_now()) {
        object_free_quietly(AR6);
        play_from_list(SOUNDS_2, R0 = 72);
        if (!LEAVE) process_sleep(10, 0x00498B10u, 1);
        return;
    }
    play_from_list(SOUNDS_2, R0 = 73);
    if (!LEAVE) process_end();
}
PORT(00498ba0) { missile_ends(); }

/* Jax (20015) and Sonya (20005): rings, which glow */
PORT(00496fd0) { throws(788, 0x004F0078u); }
PORT(00497010) { thrown(0x004F00A0u, 0.2_f, 0, 0x004F00B0u); }
PORT(0049b9f0) { throws_as(787, 0x004F04A8u); }
PORT(0049ba30) {                           /* a flash at the hands first */
    missile_begins();
    if (missile_from(0x004F0540u)) {
        AR6 = AR0;
        glow_add(0x11FFF2);
        glow_from(AR6);
        AR0 = OBJECT(AR6)->parts;
    }
    if (!LEAVE) process_end();
}
PORT(0049baa0) { thrown(0x004F0550u, 0.2_f, 0, 0x004F0560u); }
PORT(0049bc20) { only_flies(); }
PORT(0049bb50) {
    play_from_list(SOUNDS_2, R0 = 94);
    if (LEAVE) return;
    bursts_on_him();
    missile_ends();
}
PORT(0049bb80) { missile_ends(); }
static void glows_and_flies(void) { glow_add(0x41F04); glow_from(AR6); flown_if_out(); }
PORT(0049bba0) { glows_and_flies(); }
PORT(0049bbe0) { glow_add_times(0x808, R0); glow_from(AR6); flown_if_out(); }

/* Sub-Zero: ice (20004) */
PORT(0049bcb0) {
    aims();
    doing(772);
    swarm_gathers();
    if (!LEAVE) do_script(0x004F0570u);
}
PORT(0049bd00) {
    missile_begins();
    if (!missile_from(0x004F05B8u)) {
        if (!LEAVE) process_end();
        return;
    }
    AR1 = OBJECT(AR0)->parts;
    AR1 = PART(AR1)->motion;
    R0 = MOTION(AR1)->script = REF(0x004F0880u);
    at_speed(0.2_f);
    flies(0x004F05C8u);
}
PORT(0049bde0) { play_from_list(SOUNDS_2, R0 = 14); if (!LEAVE) missile_ends(); }
PORT(0049be00) { missile_ends(); }

/* Raiden: lightning (20003) */
PORT(0049be20) { throws_as(773, 0x004F05D8u); }
PORT(0049be60) { thrown(0x004F0640u, 0.2_f, 48, 0x004F0650u); }
PORT(0049bf20) {
    if (is_out()) flown();
    else spark_near();
}
PORT(0049bf50) {
    slow_flash();
    if (LEAVE) return;
    bursts_slower();
    if (!LEAVE) missile_ends();
}
PORT(0049bf80) { missile_ends(); }

/* Quan Chi: a skull that lights up and burns (20007) */
PORT(00499790) { throws(774, 0x004F0388u); }
PORT(004997d0) {
    for (;;) {
        process_start(0x00499920u, 73);
        do_script(0x004F03A8u);
        if (LEAVE) break;
    }
}
/* These are for the scripts of its two jaws: they open and close. */
PORT(00499820) { F0 = MOTION(AR1)->spin.y = -0.2_f; }
PORT(00499840) { F0 = MOTION(AR1)->spin.y = 0.2_f; }
PORT(00499860) { F0 = MOTION(AR1)->spin.x = -0.3_f; }
PORT(00499880) { F0 = MOTION(AR1)->spin.x = 0.3_f; }
PORT(004998a0) {                              /* and then it goes five times as fast */
    ref ar6 = AR6;
    F0 = MOTION(AR1)->spin.x = 0.0_f;
    AR6 = part_object(AR0);
    OBJECT(AR6)->velocity.x *= 5.0_f;
    OBJECT(AR6)->velocity.z *= 5.0_f;
    AR6 = ar6;
}
static void turns_by(uint32_t part, ref script) {
    part_and_motion_with(R0 = part);
    R0 = MOTION(AR1)->flags |= TURNS;
    R0 = script;
    motion_set_script(AR1, R0);
}
PORT(00499920) {
    missile_begins();
    missile_from(0x00541278u);
    if (LEAVE) return;
    same_side();
    ref thrower = AR6;
    AR6 = AR0;
    face_camera();
    F0 = OBJECT(AR6)->angles.y + 1.1_f;
    OBJECT(AR6)->angles.y = angle_wrap_r0(F0);
    AR6 = thrower;
    at_speed(0.2_f);
    turns_by(1, REF(0x004F08F8u));
    turns_by(2, REF(0x004F0968u));
    R0 = SELF->local[EVERY_THIRD] = 1;
    flies(0x004F03E0u);
}
PORT(00499b30) {
    if (is_out()) {
        flown();
        return;
    }
    TESTED = SELF->local[EVERY_THIRD] - 1;
    if (third_frame()) skull_trail();
}
PORT(00499b90) {                           /* it bites, and flies on */
    R0 = 7;
    if (R7 != 1) {
        bleeds(AR6, SELF->opponent);       /* the blood comes from the skull, but it is his */
        bleed();
        if (LEAVE) return;
    }
    F0 = OBJECT(AR6)->velocity.x *= 0.4_f;
    F0 = OBJECT(AR6)->velocity.z *= 0.4_f;
    part_and_motion_with(R0 = 1);
    F0 = PART(AR0)->angles.y = 0.0_f;
    R0 = REF(0x004F0918u);
    motion_set_script(AR1, R0);
    process_end();
}
PORT(00499c50) { missile_ends(); }

/* Jarek: a blade (2000e). When it has hit, it falls and lies there, or stays in the opponent for a moment. */
PORT(00497590) { throws(784, 0x004F0100u); }
PORT(004975d0) {
    missile_begins();
    if (!missile_from(0x004F0158u)) {
        if (!LEAVE) process_end();
        return;
    }
    glow_add(0x800000);
    glow_from(AR6);
    struct object *it = OBJECT(AR0);
    R1 = ~it->flags & MIRRORED;
    F2 = R1 ? -0.6_f : 0.6_f;
    R0 = it->flags = (it->flags & ~(uint32_t)MIRRORED) | R1;
    it->spin.z = F2;
    at_speed(0.2_f);
    lives_for(48);
    R0 = SELF->local[EVERY_THIRD] = 1;
    flies(0x004F0168u);
}
PORT(00497700) {                           /* (it should glitter, but looks at the wrong number) */
    glow_add(0x100000);
    glow_from(AR6);
    third_frame();
    if (time_is_up()) flown();
}
#define BLADE_FALLS 0x00497780u
static void blade_falls(void) {
    struct object *it = OBJECT(AR6);
    if (!step_now()) {
        F0 = 0.1_f;
        F0 = it->velocity.x = random_around(0.1_f);
        F0 = 0.1_f;
        F0 = it->velocity.z = random_around(0.1_f);
        F0 = it->velocity.y = -0.14_f;
        F0 = it->spin.z = 0.3_f;
        F0 = it->spin.y = 0.01_f;
        F0 = it->spin.x = it->spin.y;
        AR4 = 90;
    } else {
        AR0 = it->parts;
        R0 = PART(AR0)->flags;
        TESTED = R0 & 0x2000;
        if (TESTED) {
            missile_ends();
            return;
        }
        F0 = it->velocity.y += 0.0055_f;
        F0 = it->position.y - 0.1_f;
        AR4--;
        int in_air = 0.0_f > F0;
        if (!in_air || (int32_t)AR4 < 0) {
            if (!in_air) {
                F0 = it->velocity.y = -0.06_f;
                F0 = it->position.y = -0.1_f;
                AR0 = AR6 + offsetof(struct object, position) / 4;
                AR1 = AR6 + offsetof(struct object, velocity) / 4;
                ice_there();
                play_one_of(0x004ED8C8u);
                if (LEAVE) return;
            }
            object_free_quietly(AR6);
            process_end();
            return;
        }
    }
    process_sleep(1, BLADE_FALLS, 1);
}
PORT(00497780) { blade_falls(); }
static void behind_him(void) {
    struct object *it = OBJECT(AR6);
    const struct object *him = VIEW(struct object, AR5);
    F0 = it->position.x = him->position.x + it->velocity.x * -2.0_f;
    F0 = it->position.z = him->position.z + it->velocity.z * -2.0_f;
}
PORT(00497930) {
    switch (step_now()) {
    case 0: {
        if (R7 == 1) {
            blade_falls();
            return;
        }
        play_from_list(SOUNDS_2, R0 = 8);
        if (LEAVE) return;
        ref blade = AR6;
        AR6 = SELF->opponent;
        R0 = 5;
        bleed();
        if (LEAVE) return;
        AR6 = blade;
        AR5 = SELF->opponent;
        AR4 = 10;
        break;
    }
    case 1:
        AR4--;
        if ((int32_t)AR4 < 0) {
            process_sleep(20, 0x00497930u, 2);
            return;
        }
        break;
    default:
        missile_ends();
        return;
    }
    behind_him();
    process_sleep(3, 0x00497930u, 1);
}
PORT(00497b00) { missile_ends(); }

/* Kai: a ball from the sky (20009), or out of the ground (20008), wherever the opponent is */
PORT(00499010) { throws(776, 0x004F02E0u); }
PORT(00499050) {
    switch (step_now()) {
    case 0:
        process_start(0x00499140u, 74);
        process_sleep(20, 0x00499050u, 1);
        break;
    case 1:
        process_call(play_back, 0x00499050u, 2);
        break;
    default:
        he_in_air();
        if (FLAGS & CARRY) flight_over();
        else move_over();
    }
}
enum { UNDER_X = 13, UNDER_Z = 14 };               /* where the opponent was */
static int ball_of_light(uint32_t model) {
    missile_begins();
    if (missile_from(model)) return 1;
    if (!LEAVE) process_end();
    return 0;
}
static void where_he_is(void) {
    AR0 = SELF->opponent;
    F0 = OBJECT(AR0)->position.x;
    F1 = OBJECT(AR0)->position.z;
    SELF->number[UNDER_X] = F0;
    SELF->number[UNDER_Z] = F1;
}
static void bursts(uint32_t effect, fixed up) { /* where it meets him, or the ground */
    play_from_list(SOUNDS_2, R0 = 52);
    if (LEAVE) return;
    shake(R4 = 0);
    port_call(effect);
    if (LEAVE) return;
    orange_flash();
    if (LEAVE) return;
    F0 = EDIT(struct object, AR0)->velocity.y = up;
    object_free_quietly(AR6);
    process_end();
}
#define FROM_SKY 0x00499140u
PORT(00499140) {
    switch (step_now()) {
    case 0:
        if (!ball_of_light(0x004F0308u)) return;
        glow_add(0x202020);
        glow_from(AR0);
        AR6 = AR0;
        F0 = OBJECT(AR6)->angles.z = 4.71_f;
        where_he_is();
        F0 = OBJECT(AR6)->velocity.y = 0.2_f;
        F6 = 1.0_f;
        process_call(glow_until_lower, FROM_SKY, 1);
        return;
    case 1:
        F0 = SELF->number[UNDER_X];
        F1 = SELF->number[UNDER_Z];
        OBJECT(AR6)->position.x = F0;
        OBJECT(AR6)->position.z = F1;
        F0 = SELF->number[UNDER_Z + 2] = 0.0_f;
        F0 = OBJECT(AR6)->velocity.y = -0.2_f;
        F0 = OBJECT(AR6)->angles.z = 1.57_f;
        F6 = 0.0_f;
        process_call(glow_while_above, FROM_SKY, 2);
        return;
    case 2:
        break;
    default:
        glow_add(0x201000);
        glow_from(AR6);
        if (is_at_him(9)) {
            bursts(0x0040E190u, -0.07_f);
            return;
        }
        if (LEAVE) return;
        F0 = OBJECT(AR6)->position.y;
        if (!(F0 > -4.0_f)) {
            object_free_quietly(AR6);
            process_end();
            return;
        }
    }
    process_sleep(1, FROM_SKY, 3);
}
PORT(00499460) { throws(775, 0x004F0318u); }
PORT(004994a0) { process_start(0x004994E0u, 72); do_script(0x004F0330u); }
PORT(004994c0) { happens_now(3); move_over(); }
#define FROM_GROUND 0x004994E0u
PORT(004994e0) {
    uint32_t next = 2;
    switch (step_now()) {
    case 0:
        if (!ball_of_light(0x004F0378u)) return;
        AR6 = AR0;
        F0 = OBJECT(AR6)->angles.z = 1.57_f;
        glow_add(0x202020);
        glow_from(AR0);
        where_he_is();
        F0 = OBJECT(AR6)->velocity.y = -0.2_f;
        next = 1;
        break;
    case 1:
        glow_add(0x201000);
        glow_from(AR6);
        F0 = OBJECT(AR6)->position.y;
        if (F0 > -4.0_f) {
            next = 1;
            break;
        }
        F0 = SELF->number[UNDER_X];
        F1 = SELF->number[UNDER_Z];
        OBJECT(AR6)->position.x = F0;
        OBJECT(AR6)->position.z = F1;
        F0 = SELF->number[DIRECTION] = 0.0_f;
        F0 = OBJECT(AR6)->velocity.y = 0.2_f;
        F0 = OBJECT(AR6)->angles.z = 4.71_f;
        break;
    default: {
        glow_add(0x201000);
        glow_from(AR6);
        int hits = is_at_him(8);
        if (LEAVE) return;
        if (!hits) {
            F0 = OBJECT(AR6)->position.y;
            hits = !(-0.4_f > F0);
        }
        if (hits) {
            bursts(0x0040E860u, 0.07_f);
            return;
        }
    }
    }
    process_sleep(1, FROM_GROUND, next);
}

/* ---- a weapon that flies ------------------------------------------------------------------------------------------------------------ */

/* The weapon leaves his hand and turns: AR4. */
static void leaves_hand(void) {
    lose_weapon();
    if (LEAVE) return;
    begins_to_turn();
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    F0 = it->position.y = -1.2_f;
    F0 = it->angles.z = 0.0_f;
    F0 = it->angles.z = he->angles.y;
    AR4 = AR0;
    F2 = F6 - fixed{F6.bits >> 2};                  /* three quarters */
    F3 = F7 - fixed{F7.bits >> 2};
    F0 = F2 + he->position.x;
    F1 = F3 + he->position.z;
    it->position.x = F0;
    it->position.z = F1;
}
PORT(004984d0) { leaves_hand(); }
static void weapon_begins(fixed speed) {           /* AR4, thrown by AR5 */
    ref weapon = AR4;
    missile_begins();
    AR6 = weapon;
    struct object *it = OBJECT(AR6);
    const struct object *he = VIEW(struct object, AR5);
    F2 = F6 * 0.6_f;
    F3 = F7 * 0.6_f;
    F0 = F2 + he->position.x;
    F1 = F3 + he->position.z;
    it->position.x = F0;
    it->position.z = F1;
    notes_direction();
    F6 = F6 * speed;
    F7 = F7 * speed;
    it->velocity.x = F6;
    it->velocity.z = F7;
}

/* Anybody can throw his (2000d), some of them well (20012). */
#define THROWS_IT 0x004982E0u
static void throws_weapon(void) {
    enum { KEEPS_IT = 1024 };                      /* a kode */
    switch (step_now()) {
    case 0:
        aims();
        doing(783);
        animation_waits(REF(0x004FE72Cu));
        R5 = 10;
        process_call(play_from_first_until, THROWS_IT, 1);
        break;
    case 1:
        R5 = 20;
        process_call(play_until, THROWS_IT, 2);
        break;
    case 2:
        R0 = kodes;
        if (!(R0 & KEEPS_IT)) {
            leaves_hand();
            if (LEAVE) return;
            process_start(0x004985A0u, 77);
            EDIT(struct process, AR0)->ar5 = AR6;
        }
        process_call(play_from_next, THROWS_IT, 3);
        break;
    default:
        move_over();
    }
}
PORT(004982e0) { throws_weapon(); }
PORT(004982a0) { play_from_list(SOUNDS_2, R0 = 83); if (!LEAVE) throws_weapon(); }
PORT(004982c0) { play_from_list(SOUNDS_2, R0 = 77); if (!LEAVE) throws_weapon(); }
PORT(004985a0) {
    weapon_begins(0.2_f);
    R0 = OBJECT(AR6)->kind;
    if (R0 == A_ROCK) {
        flies(0x004F01C0u);
    } else {
        flies(0x004F01B0u);
    }
}
PORT(00498710) { flies(0x004F01C0u); }
PORT(00498720) { turns_on(); flown_if_out(); }
PORT(00498760) { missile_ends(); }
PORT(00498780) {                           /* it breaks now and then, or falls down */
    if (step_now()) {
        turns_no_more();
        R0 = OBJECT(AR6)->kind;
        if (R0 == WITH_MOTOR) motor_off();
        process_end();
        return;
    }
    AR4 = AR6;
    R0 = OBJECT(AR4)->kind;
    if (R0 != A_ROCK && random_chance(R0 = 300)) process_call(into_the_camera, 0x00498780u, 1);
    else process_call(weapon_comes_down, 0x00498780u, 2);
}

/* Tanya's and Kitana's fly low (20016) or high (20017), and come back to his hand. */
static void returning(void) {
    doing(790);
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = R5;                     /* which of the two */
    SELF->stack = ++AR0;
    aims();
    do_script(0x004F0178u);
}
PORT(00497b40) { returning(); }
PORT(00497b20) { R5 = 1; returning(); }
PORT(00497b30) { R5 = 0; returning(); }
PORT(00497bb0) {
    if (step_now()) {
        move_over();
        return;
    }
    leaves_hand();
    if (LEAVE) return;
    AR0 = SELF->stack - 1;
    R5 = *VIEW(uint32_t, AR0);
    SELF->stack = AR0;
    process_start(0x00497CA0u, 81);
    EDIT(struct process, AR0)->ar5 = AR6;
    process_call(play_from_next, 0x00497BB0u, 1);
}
enum { UNTIL_NOISE = 14 };
PORT(00497ca0) {
    enum { RISES = REF(0x004F01A0u) };
    weapon_begins(0.24_f);
    AR0 = R5 + RISES;
    F0 = OBJECT(AR6)->velocity.y = *VIEW(fixed, AR0);
    R0 = SELF->local[UNTIL_NOISE] = 1;
    flies(0x004F0190u);
}
static void whirrs(void) {                         /* (it should be heard every tenth frame, but never is) */
    R0 = 90;
    R1 = SELF->local[UNTIL_NOISE] - 1;
    if (!R1) R1 = 10;
    SELF->local[UNTIL_NOISE] = R1;
}
PORT(00497e70) { whirrs(); }
PORT(00497e30) { whirrs(); turns_on(); flown_if_out(); }
#define COMES_BACK 0x00497EB0u
static void comes_back(void) {
    switch (step_now()) {
    case 0:
        speed_up(F0 = -0.2_f);
        F0 = OBJECT(AR6)->velocity.y = -0.2_f;
        R5 = 8;
        break;
    case 1:
        if (--R5) {
            break;
        }
        AR5 = fighter_1;
        AR0 = SELF->opponent;
        if (AR0 == AR5) AR5 = fighter_2;
        process_sleep(1, COMES_BACK, 2);
        return;
    default: {
        whirrs();
        turns_on();
        F5 = 0.1_f;
        towards_ar5();
        struct object *it = OBJECT(AR6);
        const struct vector *his = &VIEW(struct object, AR5)->position;
        F0 = 0.05_f;
        F1 = it->position.y;
        if (F1 > -1.5_f) F0 = 0.0_f;
        it->velocity.y = F0;
        F0 = it->position.x;
        F1 = it->position.y;
        F2 = it->position.z;
        F3 = his->x - F0;
        F4 = his->y - F1;
        F5 = his->z - F2;
        F3 = F3 * F3;
        F4 = F3 + F4 * F4;
        F5 = F4 + F5 * F5;
        if (F5 > 0.5_f) {
            process_sleep(1, COMES_BACK, 2);
            return;
        }
        fighter_stop(AR6);
        AR1 = fighter_1_process;
        AR2 = fighter_1;
        if (AR5 != AR2) {
            AR1 = fighter_2_process;
            AR2 = fighter_2;
        }
        R0 = VIEW(struct process, AR1)->weapon;
        if (!R0) R0 = VIEW(struct object, AR2)->state & 0x85;
        int catches = !R0;
        if (catches) {
            test_in_air(AR0 = AR2);
            catches = !(FLAGS & CARRY);
        }
        if (catches) {
            ref he = AR0, process = AR1;
            AR0 = process;
            AR1 = NEXT_MOVE;
            process_restart();
            AR1 = process;
            AR0 = he;
            turns_no_more();
            ref own = AR7;
            AR0 = AR6;
            AR7 = AR1;
            AR6 = AR2;
            take_weapon();
            if (LEAVE) return;
            AR7 = own;
            process_end();
            return;
        }
        play_one_of(0x004ED900u);
        if (LEAVE) return;
        turns_no_more();
        AR4 = AR6;
        weapon_falls();
        return;
    }
    }
    turns_on();
    whirrs();
    process_sleep(1, COMES_BACK, 1);
}
PORT(00497eb0) { comes_back(); }

/* ---- weapons that shoot ------------------------------------------------------------------------------------------------------------------------ */

/* Fujin's: straight on (2000f), three in a row (20019), or up (20011) and down (20010), and then it bounces */
static void twang(void) { play_from_list(SOUNDS_2, R0 = 41); }
PORT(00499c70) { twang(); }
static int bolt_begins(void) { missile_begins(); return missile_from(0x004F0420u); }
PORT(0049a660) { bolt_begins(); }
PORT(0049a570) {
    bolt_begins();
    if (LEAVE) return;
    at_speed(0.2_f);
    glow_add(0x23FB23);
    glow_from(AR6);
    flies(0x004F0410u);
}
static void bolt_ends(void) { missile_ends(); }
PORT(0049a640) { bolt_ends(); }
static void bolt_hits(void) {
    play_from_list(SOUNDS_2, R0 = 67);
    if (LEAVE) return;
    orange_flash();
    if (!LEAVE) bolt_ends();
}
PORT(0049a610) { bolt_hits(); }
static void after_shot(void) { move_goes_over(0x0049A4D0u); }
PORT(0049a4d0) { after_shot(); }
static void shoots_on(void) {
    if (!step_now()) {
        R5 = 4;
        process_call(play_from_first_until, 0x0049A400u, 1);
        return;
    }
    process_start(0x0049A570u, 71);
    doing(0x1016);
    do_script(0x004F03F0u);
}
PORT(0049a400) { shoots_on(); }
PORT(0049a3c0) {
    aims();
    twang();
    if (LEAVE) return;
    animation_waits(REF(0x004FE750u));
    shoots_on();
}
static void one_shot(void) {                  /* for process_call */
    if (step_now()) {
        process_start(0x0049A570u, 71);
        do_script(0x004F0770u);
        return;
    }
    twang();
    if (LEAVE) return;
    animation_waits(REF(0x004FE750u));
    R5 = 4;
    process_call(play_from_first_until, 0x0049A2E0u, 1);
}
PORT(0049a2e0) { one_shot(); }
PORT(0049a1e0) {
    uint32_t step = step_now();
    if (step > 2) {
        shoots_on();
        return;
    }
    if (!step) aims();
    process_call(one_shot, 0x0049A1E0u, step + 1);
}
static void shoots_at_angle(uint32_t routine, uint32_t what, ref first, ref second, uint32_t bolt) {
    switch (step_now()) {
    case 0:
        aims();
        doing(what);
        play_from_list(SOUNDS_2, R0 = 41);
        if (LEAVE) return;
        animation_waits(first);
        process_call(play_fast, routine, 1);
        break;
    case 1:
        animation_waits(second);
        R5 = 4;
        process_call(play_from_first_until, routine, 2);
        break;
    default:
        process_start(bolt, 71);
        after_shot();
    }
}
PORT(00499c80) { shoots_at_angle(0x00499C80u, 770, REF(0x004FE774u), REF(0x004FE780u), 0x00499F80u); }
PORT(00499e00) { shoots_at_angle(0x00499E00u, 769, REF(0x004FE75Cu), REF(0x004FE768u), 0x00499FE0u); }
static void at_an_angle(void) {
    struct object *it = OBJECT(AR6);
    it->angles.z = F0;
    F6 = F6 * 0.15_f;
    F7 = F7 * 0.15_f;
    it->velocity.x = F6;
    it->velocity.z = F7;
    glow_add(0x23FB23);
    glow_from(AR6);
}
PORT(0049a0e0) { at_an_angle(); }
static void bounces_off(void) {               /* the ground, and as high up as the camera sees */
    struct object *it = OBJECT(AR6);
    F1 = -3.0_f;
    F0 = it->position.y;
    if (!(F1 > F0)) {
        F1 = 0.0_f;
        if (0.0_f > F0) return;
    }
    glow_add(0x117D11);
    glow_from(AR6);
    it->position.y = F1;
    F0 = it->velocity.y = -it->velocity.y;
    F0 = it->angles.z = -it->angles.z;
    play_one_of(0x004ED878u);
}
PORT(0049a160) { bounces_off(); }
static void bouncing(void) {
    step_now();
    bounces_off();
    if (LEAVE) return;
    if (is_out()) {
        bolt_ends();
        return;
    }
    if (is_at_him(16)) bolt_hits();
    else if (!LEAVE) process_sleep(1, 0x0049A040u, 1);
}
PORT(0049a040) { bouncing(); }
static void bolt_at_angle(fixed angle, fixed up) {
    bolt_begins();
    if (LEAVE) return;
    AR6 = AR0;
    notes_direction();
    F0 = angle;
    at_an_angle();
    F0 = OBJECT(AR6)->velocity.y = up;
    bouncing();
}
PORT(00499f80) { bolt_at_angle(-1.0_f, 0.2_f); }
PORT(00499fe0) { bolt_at_angle(1.0_f, -0.2_f); }

/* ---- Scorpion: a spear on a rope (20006) ------------------------------------------------------------------------------------------------------------- */

/* The rope is made of the spear's own parts. They are taken off it at first, and put back one after the other as it flies;
 * then more pieces come in between. When he pulls it in, they go away one by one. */
enum { TIP_OF_ROPE = 0, SPEED_X = 1, SPEED_Z = 2, ROPE_1 = 4, ROPE_2 = 5, ROPE_3 = 6 };       /* of the spare words */
#define ROPE_PIECE REF(0x005093FCu)
#define SHORT_PIECE REF(0x00509434u)
PORT(0049a680) { throws_as(768, own_script(0x004F0430u)); }
#define PULLS 0x0049A6C0u
PORT(0049a6c0) { do_script(own_script(0x004F0490u)); }
PORT(0049a6d0) { happens_now(19); move_over(); }

static void free_spear(void) { AR0 = AR6; object_free(AR0); }
static void pulled_in(void) {                 /* the opponent stands in front of him now, and is dizzy */
    free_spear();
    AR4 = SELF->opponent;
    F3 = OBJECT(AR4)->velocity.x;
    F4 = OBJECT(AR4)->velocity.z;
    R0 = 72;
    opponent_begins();
    if (LEAVE) return;
    OBJECT(AR4)->velocity.x = F3;
    OBJECT(AR4)->velocity.z = F4;
    process_end();
}
PORT(0049b720) { pulled_in(); }
static void rope_shorter(void) {              /* the last piece goes */
    AR0 = SELF->spare[ROPE_1];
    for (;;) {
        R0 = PART(AR0)->children.last;
        if (!R0) break;
        AR0 = R0;
    }
    part_free(AR0, AR6);
    if (AR0 == SELF->spare[ROPE_1]) pulled_in();
}
PORT(0049b6c0) { rope_shorter(); }
static void short_piece(void) {                    /* a piece at the end of the second part */
    AR1 = SHORT_PIECE;
    AR0 = part_from_mesh(AR1);
    AR1 = SELF->spare[ROPE_2];
    for (;;) {
        R0 = PART(AR1)->children.last;
        if (!R0) break;
        AR1 = R0;
    }
    F1 = -0.3_f;
    R0 = PART(AR1)->number;
    if (R0 == 4) F1 = -0.6_f;
    PART(AR0)->position.z = F1;
    list_prepend(AR1, AR0);
}
PORT(0049b7b0) { short_piece(); }
static void piece_shortens(void) {
    R0 = PART(AR0)->children.last;
    if (!R0) return;
    AR0 = R0;
    F0 = -0.3_f;
    F1 = PART(AR0)->position.z;
    PART(AR0)->position.z = F0;
    F0 = F0 - F1;
    if (F0 > 0.1_f) short_piece();
}
PORT(0049b840) { piece_shortens(); }
static void piece_goes(void) {                     /* one from the third part. Zero is set when it has none left */
    R0 = SELF->spare[ROPE_3];
    if (R0) {
        AR0 = R0;
        AR1 = PART(AR0)->children.last;
    }
    if (!R0 || !AR1) {
        set_flag(ZERO, 1);
        return;
    }
    R0 = PART(AR1)->number;
    if (R0 != 3) AR1 = 0;
    SELF->spare[ROPE_3] = AR1;
    ref part = AR2 = AR0;
    AR1 = PART_SIBLINGS;
    AR0 = PART(part)->children.last;
    set_flag(ZERO, !AR0);
    if (AR0) list_remove(AR0, PART_SIBLINGS);
    AR3 = AR0;
    AR0 = part;
    part_free(AR0, AR6);
    AR0 = AR3;
    F0 = PART(AR0)->position.z = -0.58068_f;
    AR1 = SELF->spare[ROPE_2];
    if (AR3) list_prepend(AR1, AR0);
    short_piece();
    R0 = 1;
    set_flag(ZERO, 0);
}
PORT(0049b8a0) { piece_goes(); }

/* It was blocked, or did not hit him while he does something: it only jerks away from there, and back. */
#define JERKS 0x0049B110u
static void jerks(void) {                     /* for process_call */
    switch (step_now()) {
    case 0:
        put_place_aside();
        F0 = OBJECT(AR6)->position.y = 50.0_f;      /* out of sight */
        process_sleep(3, JERKS, 1);
        break;
    case 1:
        take_place_back();
        process_sleep(3, JERKS, 2);
        break;
    default:
        process_return();
    }
}
PORT(0049b110) { jerks(); }
#define FLICKERS 0x0049AFF0u
static void flickers(void) {
    uint32_t step = step_now();
    if (step > 2) {
        free_spear();
        process_end();
        return;
    }
    if (!step) fighter_stop(AR6);
    process_call(jerks, FLICKERS, step + 1);
}
PORT(0049aff0) { flickers(); }
static void only_reacts(void) { R0 = 124; opponent_reacts(); if (!LEAVE) flickers(); }
PORT(0049afd0) { only_reacts(); }

static int free_loose(uint32_t which) {            /* a part that was not put back yet: is there another? */
    ref part = AR0 = which == ROPE_3 + 1 ? SELF->otherwise : SELF->spare[which];
    R0 = PART(part)->siblings.list;
    if (R0) return 0;
    part_free(AR0, part_object(AR0));
    R0 = 0;
    if (which == ROPE_3 + 1) SELF->otherwise = 0;
    else SELF->spare[which] = 0;
    return 1;
}
#define SPEAR_HOLDS 0x0049B1C0u
static void spear_hits(void) {
    uint32_t next;
    uint32_t step = step_now();
    switch (step) {
    case 0: {
        AR0 = SELF->stack - 1;
        R0 = *VIEW(uint32_t, AR0);
        SELF->stack = AR0;
        if (R7 == 1) {
            flickers();
            return;
        }
        AR0 = fighter_1_process;
        if (AR0 == SELF->opponent_process) AR0 = fighter_2_process;
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 != 0x1007 && R0 != 768) {
            only_reacts();
            return;
        }
        AR0 = SELF->opponent_process;
        EDIT(struct process, AR0)->ar4 = AR6;
        object_stand_still(AR6);
        object_stop_turning(AR6);
        if (free_loose(TIP_OF_ROPE) && free_loose(ROPE_3 + 1) && free_loose(ROPE_3)) free_loose(ROPE_2);
    }
    /* fall through */
    case 1:
        piece_goes();
        if (!(FLAGS & ZERO)) {
            piece_goes();
            if (!(FLAGS & ZERO)) {
                next = 1;
                break;
            }
        }
        AR0 = SELF->otherwise;
        set_flag(ZERO, !AR0);
        if (AR0) {
            R0 = PART(AR0)->mesh = SHORT_PIECE;
            piece_shortens();
            next = 2;
            break;
        }
    /* fall through */
    case 2:
        AR0 = SELF->spare[ROPE_2];
        set_flag(ZERO, !AR0);
        if (AR0) {
            R0 = PART(AR0)->mesh = SHORT_PIECE;
            piece_shortens();
            next = 3;
            break;
        }
    /* fall through */
    case 3:
        AR0 = fighter_1_process;
        if (AR0 == SELF->opponent_process) AR0 = fighter_2_process;
        R0 = VIEW(struct process, AR0)->doing;
        if (R0 == 0x1003) {
            pulled_in();
            return;
        }
        AR1 = PULLS;
        process_restart();
        process_sleep(20, SPEAR_HOLDS, 4);
        return;
    case 4: {
        F1 = F0 = -0.2_f;
        F0 = SELF->number[8 + SPEED_X] * F1;
        F1 = SELF->number[8 + SPEED_Z] * F1;
        OBJECT(AR6)->velocity.x = F0;
        OBJECT(AR6)->velocity.z = F1;
        AR0 = SELF->opponent;
        OBJECT(AR0)->velocity.x = F0;
        OBJECT(AR0)->velocity.z = F1;
        rope_shorter();
        next = 5;
        break;
    }
    case 5:
        rope_shorter();
        if (!LEAVE) process_sleep(2, SPEAR_HOLDS, 6);
        return;
    default:
        rope_shorter();
        next = 5;
    }
    if (!LEAVE) process_sleep(1, SPEAR_HOLDS, next);
}
PORT(0049b1c0) { spear_hits(); }

/* It flies for R4 frames (for process_call). */
#define SPEAR_FLIES 0x0049AEE0u
static void spear_flies(void) {
    if (step_now()) {
        uint32_t r4 = R4, r5 = R5;
        int hits = is_at_him(6);
        if (LEAVE) return;
        R5 = r5;
        R4 = r4;
        if (hits) {
            spear_hits();
            return;
        }
        if (!--R4) {
            process_return();
            return;
        }
    }
    process_sleep(1, SPEAR_FLIES, 1);
}
PORT(0049aee0) { spear_flies(); }

static ref part_off(uint32_t number) {
    AR0 = part_with(AR6, R0 = number);
    ref part = AR0;
    return part;
}
static void detach_own(void) { part_detach(AR0, part_object(AR0)); }
static int spear_begins(void) {
    missile_begins();
    SELF->number[8 + SPEED_X] = F6;
    SELF->number[8 + SPEED_Z] = F7;
    AR1 = REF(0x005093C4u);
    ref thrower = AR6;
    object_from_model_numbered();
    if (LEAVE) return 0;
    AR6 = thrower;
    if (FLAGS & ZERO) {
        process_end();
        return 0;
    }
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    R0 = it->light = effect_light;
    F0 = it->angles.y = he->angles.y;
    same_side();
    fixed ahead = SELF->number[8 + SPEED_X];
    F0 = it->position.x = he->position.x + (ahead - fixed{ahead.bits >> 2});
    F0 = it->position.z = he->position.z + SELF->number[8 + SPEED_Z] * 0.75_f;
    F0 = it->position.y = -1.4_f;
    F0 = it->spin.z = 0.6_f;
    F0 = it->velocity.x = SELF->number[8 + SPEED_X] * 0.2_f;
    F0 = it->velocity.z = SELF->number[8 + SPEED_Z] * 0.2_f;
#ifdef OMK4_APART
    if (who_is(AR6) == SMOKE) harpoon_begins();
#endif
    object_show_world(AR0);
    if (LEAVE) return 0;
    AR6 = AR0;
    R0 = it->kind = MISSILE;
    SELF->spare[TIP_OF_ROPE] = part_off(5);
    detach_own();
    SELF->otherwise = part_off(4);
    detach_own();
    SELF->spare[ROPE_3] = part_off(3);
    detach_own();
    SELF->spare[ROPE_2] = part_off(2);
    detach_own();
    SELF->spare[ROPE_1] = part_off(1);
    notes_direction();
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = R0;
    SELF->stack = ++AR0;
    int hits = is_at_him(6);
    if (LEAVE) return 0;
    if (hits) {
        spear_hits();
        return 0;
    }
    AR0 = SELF->stack - 1;
    R0 = *VIEW(uint32_t, AR0);
    SELF->stack = AR0;
    return 1;
}
#define SPEAR 0x0049A6F0u
PORT(0049a6f0) {
    uint32_t step = step_now(), frames = 2;
    switch (step) {
    case 0:
        if (!spear_begins()) return;
        frames = 1;
        break;
    case 1:
        AR0 = SELF->spare[ROPE_2];
        AR1 = SELF->spare[ROPE_1];
        part_attach();
        break;
    case 2:
        AR0 = SELF->spare[ROPE_3];
        AR1 = SELF->spare[ROPE_2];
        part_attach();
        break;
    case 3:
        AR0 = SELF->otherwise;
        AR1 = SELF->spare[ROPE_3];
        part_attach();
        break;
    case 4: case 5:
        if (step == 4) {
            R5 = 13;
        } else {
            if ((int32_t)--R5 <= 0) {
                R4 = 1;
                process_call(spear_flies, SPEAR, 6);
                return;
            }
        }
        AR1 = ROPE_PIECE;
        AR0 = part_from_mesh(AR1);
        if (!AR0) {
            free_spear();
            process_end();
            return;
        }
        F0 = PART(AR0)->position.z = -0.3_f;
        AR3 = AR0;
        AR1 = SELF->spare[ROPE_3];
        AR0 = PART(AR1)->children.last;
        AR2 = AR0;
        AR1 = PART_SIBLINGS;
        list_remove(AR0, PART_SIBLINGS);
        AR1 = SELF->spare[ROPE_3];
        AR0 = AR3;
        part_attach();
        AR0 = AR2;
        AR1 = AR3;
        list_prepend(AR1, AR0);
        R4 = R5 & 1 ? 1 : 2;
        process_call(spear_flies, SPEAR, 5);
        return;
    case 6:
        AR0 = SELF->spare[TIP_OF_ROPE];
        AR1 = SELF->otherwise;
        part_attach();
        process_sleep(30, SPEAR, 7);
        return;
    default:
        free_spear();
        process_end();
        return;
    }
    R4 = frames;
    process_call(spear_flies, SPEAR, step + 1);
}

#ifdef OMK4_APART
/* ---- those who are only in Gold (roster.h) ----------------------------------------------------------------------------- */

/* Sektor's: one pulse (20024, 20025, 20026), or three (20027). They all fly straight on. */
static void pulse_sound(void) { play_from_list(SOUNDS_2, R0 = 41); }
PORT(0014ed00) { pulse_sound(); }
static void pulse(fixed speed) {
    missile_begins();
    missile_from(golds(0x8C32FF34));
    if (LEAVE) return;
    at_speed(speed);
    glow_add(0x23FB23);
    glow_from(AR6);
    flies(golds(0x8C32FF24));
}
PORT(0014f4a0) { missile_begins(); missile_from(golds(0x8C32FF34)); }
PORT(0014f220) { pulse(0.2_f); }
PORT(0014f2c0) { pulse(0.1_f); }
PORT(0014f360) { pulse(0.3_f); }
PORT(0014f4e0) { glows_and_flies(); }
PORT(0014f400) {
    play_from_list(SOUNDS_2, R0 = 67);
    if (LEAVE) return;
    orange_flash();
    if (!LEAVE) missile_ends();
}
PORT(0014f460) { missile_ends(); }
static void after_pulse(void) { move_goes_over(0x0014F140u); }
PORT(0014f140) { after_pulse(); }
#define PULSES 0x0014ED80u
static void pulses(uint32_t missile) {
    if (!step_now()) {
        R5 = 4;
        process_call(play_from_first_until, PULSES, 1);
        return;
    }
    process_start(missile, 71);
    doing(0x1016);
    after_pulse();
}
PORT(0014ed80) { pulses(0x0014F220u); }
PORT(0014ee80) { pulses(0x0014F2C0u); }
PORT(0014ef80) { pulses(0x0014F2C0u); }
static void one_pulse(void) {
    aims();
    pulse_sound();
    if (LEAVE) return;
    animation_waits(REF(0x004FE750u));
    pulses(0x0014F220u);
}
PORT(0014ed20) { one_pulse(); }
PORT(0014f080) { one_pulse(); }
PORT(0014f0e0) { one_pulse(); }
static void quick_pulse(void) {               /* for process_call */
    if (step_now()) {
        process_start(0x0014F220u, 71);
        do_script(golds(0x8C32FF1C));
        return;
    }
    pulse_sound();
    if (LEAVE) return;
    animation_waits(REF(0x004FE750u));
    R5 = 4;
    process_call(play_from_first_until, 0x0014EBE0u, 1);
}
PORT(0014ebe0) { quick_pulse(); }
PORT(0014ea80) {
    uint32_t step = step_now();
    if (step > 1) {
        after_shot();
        return;
    }
    if (!step) aims();
    process_call(quick_pulse, 0x0014EA80u, step + 1);
}

/* Baraka: a spark from his blades (2001b), slow or fast */
PORT(0014a640) {
    aims();
    doing(791);
    blades_out();
    do_script(golds(0x8C32FD4C));
}
static void double_speed(void) { at_speed(0.4_f); }
PORT(0014aa20) { double_speed(); }
PORT(0014a9c0) { fifth_speed(); }
static int spark(void (*speed)(void)) {
    enum { SPARK = golds_ref(0x8C33AA50), IN_FRONT = golds_ref(0x8C32FD90) };
    ref thrower = AR6;
    object_from_script(SPARK);
    if (LEAVE) return 0;
    AR0 = AR6;
    AR6 = thrower;
    if (FLAGS & ZERO) {
        process_end();
        return 0;
    }
    AR3 = IN_FRONT;
    set_off();
    speed();
    F0 = OBJECT(AR0)->angles.y = 0.0_f;
    AR0 = AR2;
    return 1;
}
PORT(0014a780) { spark(fifth_speed); }
PORT(0014a8a0) { spark(double_speed); }
PORT(0014a6c0) { missile_begins(); if (spark(fifth_speed)) flies(golds(0x8C32FD80)); }
PORT(0014a720) { missile_begins(); if (spark(double_speed)) flies(golds(0x8C32FD80)); }
PORT(0014aa80) { only_flies(); }
static void one_of_two_sounds(uint32_t hit, uint32_t blocked) {
    R2 = R7 == 1 ? blocked : hit;
    play_numbered();
}
PORT(0014aac0) {
    one_of_two_sounds(0x1C52, 0x1C57);
    slow_flash();
    if (!LEAVE) missile_ends();
}
PORT(0014ab20) { missile_ends(); }

/* What some hold in their hands while they do it: a copy of the missile. */
enum { IN_HAND = -30, ON_HEAD = -20, RIGHT_HAND = 10, LEFT_HAND = 9 };
static int has_none(int32_t number) {
    R0 = (uint32_t)number;
    return !object_find_part(AR6, R0);
}
static void into_hand(uint32_t hand, int shown) {  /* the model AR1 */
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2, ar3 = AR3;
    AR0 = part_with(AR6, R0 = hand);
    AR2 = AR0;
    parts_from_model();
    if (!(FLAGS & ZERO)) {
        PART(AR0)->number = (uint32_t)IN_HAND;
        AR1 = AR2;
        if (shown) {
            list_prepend(AR1, AR0);
        }
    }
    AR3 = ar3;
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0014ab60) { /* (these are made, but nothing shows them) */
    if (!has_none(IN_HAND)) return;
    AR1 = golds_ref(0x8C570B2C);
    AR2 = golds_ref(0x8C571500);
    into_hand(RIGHT_HAND, 0);
    into_hand(LEFT_HAND, 0);
}
PORT(0014bd40) {
    if (!has_none(IN_HAND)) return;
    AR1 = golds_ref(0x8C57058C);
    AR2 = golds_ref(0x8C5713BC);
    into_hand(RIGHT_HAND, 1);
    into_hand(LEFT_HAND, 1);
}
static void holds_copy(ref model, ref poses) {
    AR1 = model;
    AR2 = poses;
    if (has_none(IN_HAND)) into_hand(RIGHT_HAND, 1);
}
void into_right_hand(void) { if (has_none(IN_HAND)) into_hand(RIGHT_HAND, 1); }
PORT(0014bf40) { into_right_hand(); }
void lets_copies_go(void) {
    for (int i = 0; i < 2; i++)
        if (!has_none(IN_HAND)) part_free(AR0, AR6);
}
PORT(0014c080) { lets_copies_go(); }
PORT(0014b0e0) { }
PORT(0014b100) { }

/* Mileena: a sai (2001c), from the air as well */
PORT(0014ad40) {
    aims();
    doing(792);
    he_in_air();
    do_script(FLAGS & CARRY ? golds(0x8C32FD9C) : golds(0x8C32FDD4));
}
PORT(0014af80) { fifth_speed(); }
enum { SHINES = 0x600 };
static void shines(void) {                         /* the whole of it, whose first part is AR1 */
    PART(AR1)->number = R0 = 1;
    PART(AR1)->flags = R0 = PART(AR1)->flags | SHINES;
}
static int sai(void) {
    enum { IN_FRONT = golds_ref(0x8C32FE34) };
    ref thrower = AR6;
    R2 = 0x1DFB;
    play_numbered();
    AR1 = golds_ref(0x8C570B4C);
    object_from_model();
    if (LEAVE) return 0;
    AR6 = thrower;
    if (FLAGS & ZERO) {
        process_end();
        return 0;
    }
    AR3 = IN_FRONT;
    set_off();
    fifth_speed();
    F0 = OBJECT(AR0)->angles.y = 0.0_f;
    AR1 = OBJECT(AR0)->parts;
    shines();
    AR0 = AR2;
    return 1;
}
PORT(0014ae40) { sai(); }
PORT(0014ade0) { missile_begins(); if (sai()) flies(golds(0x8C32FE24)); }
PORT(0014afe0) { R0 = frames_passed; flown_if_out(); }
PORT(0014b040) {
    one_of_two_sounds(0x1E00, 0x1E05);
    purple_blast();
    missile_ends();
}
PORT(0014b0a0) { missile_ends(); }

/* A missile from a whole model that spins: Kung Lao's hat and Kitana's fans. */
static void looks_as_he_does(void) {               /* a quarter turn on, because it was made that way */
    F0 = quarter_turn + VIEW(struct object, AR6)->angles.y;
    OBJECT(AR0)->angles.y = angle_wrap_r0(F0);
}
static int spinning(uint32_t sound, ref model, fixed spin, uint32_t frames) {
    R2 = sound;
    play_numbered();
    missile_begins();
    AR1 = model;
    object_from_model();
    if (LEAVE) return 0;
    object_show_world(AR0);
    if (LEAVE) return 0;
    at_his_place();
    looks_as_he_does();
    F0 = OBJECT(AR0)->spin.z = spin;
    ref thrower = AR6;
    at_speed(0.15_f);
    ref it = AR6;
    AR6 = thrower;
    if (model == golds_ref(0x8C570ACC)) {
        F0 = OBJECT(AR0)->velocity.y = -0.025_f;
        F0 = OBJECT(AR0)->fall = 0.002_f;
    }
    same_side();
    AR6 = it;
    lives_for(frames);
    R0 = SELF->local[EVERY_THIRD] = 1;
    return 1;
}
static void sticks(uint32_t routine, uint32_t hit, uint32_t blocked, unsigned turn) {   /* in the opponent */
    struct object *it = OBJECT(AR6);
    switch (step_now()) {
    case 0: {
        if (turn == 52) F0 = it->fall = it->velocity.y = 0.0_f;
        if (R7 == 1) {
            R2 = blocked;
            play_numbered();
            leap(-0.25_f, -0.25_f, 0.0_f);
            process_sleep(20, routine, 2);
            return;
        }
        R2 = hit;
        play_numbered();
        ref own = AR6;
        AR6 = SELF->opponent;
        R0 = 5;
        bleed();
        if (LEAVE) return;
        AR6 = own;
        AR5 = SELF->opponent;
        AR4 = 20;
        it->velocity.x = 0.0_f;
        it->velocity.z = 0.0_f;
        break;
    }
    case 1:
        AR4--;
        if ((int32_t)AR4 < 0) {
            leap(-0.25_f, -0.25_f, 0.0_f);
            process_sleep(20, routine, 2);
            return;
        }
        break;
    default:
        missile_ends();
        return;
    }
    F0 = it->position.x = OBJECT(AR5)->position.x;
    F0 = it->position.z = OBJECT(AR5)->position.z;
    process_sleep(3, routine, 1);
}

/* Kung Lao: his hat (2001d). Without it he has a bare head. */
PORT(0014b360) {
    happens_now(18);
    aims();
    doing(794);
    do_script(golds(0x8C32FE40));
}
void bare_head(void) {
    enum { HEAD = 2 };
    is_meat();
    if (!(FLAGS & ZERO)) return;
    test_character(SHINNOK);
    if (FLAGS & ZERO) return;
    test_character(QUAN_CHI);
    if (FLAGS & ZERO) return;
    if (!has_none(ON_HEAD)) return;
    AR0 = part_with(AR6, R0 = HEAD);
    AR2 = AR0;
    own_costume();
    if (R0 < 4) AR1 = R0 & 1 ? golds_ref(0x8C567F78) : golds_ref(0x8C567B18);
    parts_from_model();
    if (FLAGS & ZERO) return;
    PART(AR0)->number = R0 = (uint32_t)ON_HEAD;
    F0 = PART(AR0)->angles.y = 5.9_f;
    R0 = PART(AR2)->flags |= UNSEEN;
    AR1 = AR2;
    list_prepend(AR1, AR0);
}
PORT(0014b120) { bare_head(); }
void hat_again(void) {
    test_character(SHINNOK);
    if (FLAGS & ZERO) return;
    test_character(QUAN_CHI);
    if (FLAGS & ZERO) return;
    AR0 = part_with(AR6, R0 = 2);
    if (!AR0) return;
    PART(AR0)->flags &= ~4u;
    if (!has_none(ON_HEAD)) part_free(AR0, AR6);
}
PORT(0014b2a0) { hat_again(); }
enum { HAT = golds_ref(0x8C570A8C), HAT_POSES = golds_ref(0x8C5714D0) };
static void hat_flies(void) {
    process_start(0x0014B8A0u, 163);
    EDIT(struct process, AR0)->ar5 = AR6;
}
PORT(0014b3e0) {
    uint32_t next = 1;
    switch (step_now()) {
    case 0:
        animation_waits(golds_ref(0x8C558D8C));
        R5 = 0;
        break;
    case 1:
        if (!((int32_t)R5 > 11)) {
            break;
        }
        holds_copy(HAT, HAT_POSES);
        bare_head();
        next = 2;
        break;
    case 2:
        if (!((int32_t)R5 > 39)) {
            next = 2;
            break;
        }
        lets_copies_go();
        hat_flies();
        process_call(play_from_here_fast, 0x0014B3E0u, 3);
        return;
    default:
        hat_again();
        move_over();
        return;
    }
    R5 += 4;
    OBJECT(AR6)->frame = (int32_t)R5;
    pose();
    if (!LEAVE) process_sleep(1, 0x0014B3E0u, next);
}
PORT(0014b640) {
    switch (step_now()) {
    case 0:
        animation_waits(golds_ref(0x8C558D8C));
        R5 = 10;
        process_call(play_until_fast, 0x0014B640u, 1);
        break;
    case 1:
        holds_copy(HAT, HAT_POSES);
        bare_head();
        R5 = 40;
        process_call(play_until_fast, 0x0014B640u, 2);
        break;
    case 2:
        lets_copies_go();
        hat_flies();
        process_call(play_from_next, 0x0014B640u, 3);
        break;
    default:
        hat_again();
        move_over();
    }
}
PORT(0014b8a0) { if (spinning(0x1D92, golds_ref(0x8C570ACC), -0.4_f, 48)) flies_low(golds(0x8C32FE58)); }
PORT(0014ba60) {
    other_light();
    if (LEAVE) return;
    falls_faster();
    flown_if_out();
}
PORT(0014bb00) { sticks(0x0014BB00u, 0x1D97, 0x1D9C, 52); }
PORT(0014bd00) { missile_ends(); }

/* Kitana: a fan (2001e), from the air as well */
PORT(0014c100) {
    switch (step_now()) {
    case 0:
        happens_now(18);
        aims();
        doing(793);
        R2 = 0x1D3D;
        play_numbered();
        he_in_air();
        animation_waits(FLAGS & CARRY ? golds_ref(0x8C558D74) : golds_ref(0x8C558D80));
        R5 = 10;
        process_call(play_until_fast, 0x0014C100u, 1);
        break;
    case 1:
        holds_copy(golds_ref(0x8C57058C), golds_ref(0x8C5713BC));
        R5 = 20;
        process_call(play_until_fast, 0x0014C100u, 2);
        break;
    case 2:
        lets_copies_go();
        process_start(0x0014C420u, 162);
        EDIT(struct process, AR0)->ar5 = AR6;
        process_call(play_from_here_fast, 0x0014C100u, 3);
        break;
    default:
        he_in_air();
        if (FLAGS & CARRY) lands_after();
        else move_over();
    }
}
PORT(0014c420) { if (spinning(0x1D06, golds_ref(0x8C5705AC), 0.3_f, 16)) flies(golds(0x8C32FE78)); }
PORT(0014c5c0) {
    R0 = --SELF->local[LEFT];
    if ((int32_t)R0 <= 0) {
        R2 = 0x1D06;
        play_numbered();
        SELF->local[LEFT] = 16;
    }
    flown_if_out();
}
PORT(0014c660) { sticks(0x0014C660u, 0x1D0B, 0x1D10, 47); }
PORT(0014c840) { missile_ends(); }

/* What comes out of the cyborgs' chests: the door opens, something flies out, and it closes. */
void door_opens(void) { animation_waits(golds_ref(0x8C558E1C)); }
PORT(0014c880) { door_opens(); }
static void door_closes(void) { do_script(golds(0x8C32FE88)); }
PORT(0014c8c0) { door_closes(); }
static void from_chest(uint32_t what, uint32_t frames, uint32_t routine) {
    doing(what);
    aims();
    door_opens();
    R5 = frames;
    process_call(play_until_fast, routine, 1);
}
static void one_out(uint32_t what, uint32_t frames, uint32_t missile, uint32_t id, uint32_t routine) {
    switch (step_now()) {
    case 0:
        from_chest(what, frames, routine);
        break;
    case 1:
        if (id == 164) AR5 = AR7;
        process_start(missile, id);
        process_sleep(10, routine, 2);
        break;
    default:
        door_closes();
    }
}

/* Sektor: a rocket (2001f), one that turns after him (20020), or two (20028) */
#define ROCKET 0x0014CCC0u
PORT(0014c8e0) { one_out(798, 19, ROCKET, 165, 0x0014C8E0u); }
PORT(0014cb80) { one_out(798, 19, 0x0014CE60u, 165, 0x0014CB80u); }
PORT(0014ca20) {
    switch (step_now()) {
    case 0:
        from_chest(798, 19, 0x0014CA20u);
        break;
    case 1:
        process_start(ROCKET, 165);
        process_sleep(10, 0x0014CA20u, 2);
        break;
    case 2:
        process_start(ROCKET, 165);
        process_sleep(20, 0x0014CA20u, 3);
        break;
    default:
        door_closes();
    }
}
static int rocket(void) {
    missile_begins();
    AR1 = golds_ref(0x8C570A2C);
    object_from_model();
    if (LEAVE) return 0;
    object_show_world(AR0);
    if (LEAVE) return 0;
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    R0 = it->kind = MISSILE;
    F0 = he->position.x;
    F1 = he->position.y + -0.25_f;
    F2 = he->position.z;
    it->position = vector{F0, F1, F2};
    looks_as_he_does();
    ref thrower = AR6;
    at_speed(0.15_f);
    ref own = AR6;
    AR6 = thrower;
    same_side();
    AR6 = own;
    return 1;
}
PORT(0014ccc0) {
    if (!rocket()) return;
    lives_for(48);
    R0 = SELF->local[EVERY_THIRD] = 1;
    R2 = 0x1E78;
    play_numbered();
    flies(golds(0x8C32FE98));
}
enum { MARK = 15, CLIMB_X = 12, CLIMB_Y = 13, CLIMB_Z = 14 };              /* of the homing one's numbers */
PORT(0014ce60) { /* a mark on the opponent shows whom it is after */
    if (!rocket()) return;
    R0 = SELF->local[EVERY_THIRD] = 1;
    AR1 = golds_ref(0x8C570A0C);
    object_from_model();
    if (LEAVE) return;
    object_show_world(AR0);
    if (LEAVE) return;
    SELF->local[MARK] = AR0;
    AR1 = SELF->local[MARK];
    OBJECT(AR1)->position.y = OBJECT(AR6)->position.y;
    opponent_place();
    OBJECT(AR1)->position.x = F0;
    OBJECT(AR1)->position.z = F1;
    AR1 = OBJECT(AR0)->parts;                      /* (the opponent's by now) */
    shines();
    R2 = 0x1E78;
    play_numbered();
    R2 = 0x1E96;
    play_numbered();
    SELF->local[LEFT] = 0;
    for_opponent(0x004901C0u);
    if (!LEAVE) flies_low(golds(0x8C32FEA8));
}
PORT(0014d0c0) {
    if (is_out()) {
        flown();
        return;
    }
    TESTED = SELF->local[EVERY_THIRD] - 1;
    if (third_frame()) fire_trail();
    if (!LEAVE) R0 = --SELF->local[LEFT];
}
static void straight_at_him(void) {                /* F0, F1 and F2: the direction, of length 1 */
    AR0 = SELF->opponent;
    const struct vector *his = &VIEW(struct object, AR0)->position, *my = &VIEW(struct object, AR6)->position;
    F0 = his->x - my->x;
    F1 = his->y - my->y;
    F2 = his->z - my->z;
    AR0 = scratch_a;
    *VECTOR(AR0) = vector{F0, F1, F2};
    vector_normalize();
    F0 = VECTOR(AR0)->x;
    F1 = VECTOR(AR0)->y;
    F2 = VECTOR(AR0)->z;
}
PORT(0014d1a0) { straight_at_him(); }
static void turns_after_him(void) {
    struct process *self = SELF;
    struct object *it = OBJECT(AR6);
    R6 = ++self->local[LEFT];
    for_opponent((int32_t)R6 > 15 ? 0x00490320u : 0x004901C0u);
    R6 = self->local[LEFT];
    if ((int32_t)R6 > 65) {
        F0 = 0.0_f;
        it->velocity = vector{0, 0, 0};
        straight_at_him();
        F0 = F0 + (self->number[CLIMB_X] - self->number[CLIMB_X] * 0.0625_f);
        F1 = F1 + (self->number[CLIMB_Y] - self->number[CLIMB_Y] * 0.0625_f);
        F2 = F2 + (self->number[CLIMB_Z] - self->number[CLIMB_Z] * 0.0625_f);
        AR0 = scratch_a;
        *VECTOR(AR0) = vector{F0, F1, F2};
        vector_normalize();
        F0 = VECTOR(AR0)->x * 0.075_f;
        F1 = VECTOR(AR0)->y * 0.075_f;
        F2 = VECTOR(AR0)->z * 0.075_f;
        self->number[CLIMB_X] = F0;
        self->number[CLIMB_Y] = F1;
        self->number[CLIMB_Z] = F2;
        it->position.x = F0 + it->position.x;
        it->position.y = F1 + it->position.y;
        it->position.z = F2 + it->position.z;
        F0 = 0.0_f;
        it->angles = vector{0, 0, 0};
        F2 = self->number[CLIMB_X];
        F3 = self->number[CLIMB_Z];
        F2 = direction_of(F2, F3);
        cosine_of(F2);
        F0 = self->number[CLIMB_X] * F0;
        F3 = F0;
        sine_of(F2);
        F0 = self->number[CLIMB_Z] * F0;
        F3 = F3 + F0;
        F2 = F3;
        F3 = self->number[CLIMB_Y];
        F0 = direction_of(F2, F3) + HALF_TURN;
        it->angles.z = F0;
    } else {
        if (R6 == 1) {
            F0 = self->number[CLIMB_X] = 0.0_f;
            it->velocity.x = it->velocity.x * 0.7_f;
            it->velocity.y = it->velocity.y * 0.7_f;
            it->velocity.z = it->velocity.z * 0.7_f;
        }
        F0 = self->number[CLIMB_X] - 0.0025_f;
        self->number[CLIMB_X] = F0;
        it->position.y = F0 + it->position.y;
        if (R6 == 65) {
            straight_at_him();
            F0 = F0 * 0.075_f;
            F1 = F1 * 0.075_f;
            F2 = F2 * 0.075_f;
            self->number[CLIMB_X] = F0;
            F1 = self->number[CLIMB_Y] = 0.0_f;
            self->number[CLIMB_Z] = F2;
        }
        it->angles.z = it->angles.z + 0.02_f;
    }
    is_out();
    if ((int32_t)R6 > 249) flown();
}
PORT(0014d280) { turns_after_him(); }
PORT(0014d600) {
    TESTED = SELF->local[EVERY_THIRD] - 1;
    if (third_frame()) fire_trail();
    if (LEAVE) return;
    AR1 = SELF->local[MARK];
    AR0 = SELF->opponent;
    F0 = OBJECT(AR0)->position.x;
    F1 = OBJECT(AR0)->position.z;
    F2 = OBJECT(AR0)->position.y;
    OBJECT(AR1)->position.x = F0;
    OBJECT(AR1)->position.z = F1;
    OBJECT(AR1)->position.y = F2;
    notes_direction();
    turns_after_him();
}
static int rocket_bursts(void) {
    one_of_two_sounds(0x1E82, 0x1E87);
    orange_flash();
    if (LEAVE) return 0;
    pieces_bounce();
    return !LEAVE;
}
PORT(0014d700) { if (rocket_bursts()) missile_ends(); }
static void both_end(void) {
    object_free_quietly(AR6);
    AR6 = SELF->local[MARK];
    object_free_quietly(AR6);
    process_end();
}
PORT(0014d780) { if (rocket_bursts()) both_end(); }
PORT(0014d800) { missile_ends(); }
PORT(0014d840) { both_end(); }

/* Cyrax: a net (20021) */
enum { NET = 167, NETTED = 0x1018 };               /* its process, and what he is doing who is in it */
PORT(0014d8c0) {
    switch (step_now()) {
    case 0:
        SELF->local[LEFT] = 26;
        from_chest(797, 19, 0x0014D8C0u);
        return;
    case 1:
        doing(0x1007);
        process_look_for(NET);
        if (!(FLAGS & CARRY)) process_start(0x0014DA80u, NET);
        break;
    default:
        R0 = --SELF->local[LEFT];
        if ((int32_t)R0 <= 0) {
            door_closes();
            return;
        }
    }
    pose();
    if (!LEAVE) process_sleep(1, 0x0014D8C0u, 2);
}
PORT(0014da80) {
    missile_begins();
    missile_from(golds(0x8C32FEC8));
    if (LEAVE) return;
    ref it = AR0;
    F6 = F6 * 0.125_f;
    F7 = F7 * 0.125_f;
    OBJECT(AR0)->velocity.x = F6;
    OBJECT(AR0)->velocity.z = F7;
    AR1 = OBJECT(AR0)->parts;
    shines();
    AR6 = it;
    R2 = 0x1C98;
    play_numbered();
    flies(golds(0x8C32FEB8));
}
PORT(0014db60) { only_flies(); }
static void net_over_him(void) {
    OBJECT(AR4)->position.x = OBJECT(AR6)->position.x;
    OBJECT(AR4)->position.z = OBJECT(AR6)->position.z;
}
PORT(0014dba0) { /* the net round him, as long as he hangs in it */
    if (!step_now()) {
        missile_from(golds(0x8C32FED8));
        if (LEAVE) return;
        OBJECT(AR0)->position = OBJECT(AR6)->position;
        AR1 = OBJECT(AR0)->parts;
        shines();
        AR4 = AR0;
    } else {
        net_over_him();
        if (VIEW(struct process, AR5)->doing != NETTED) {
            AR6 = AR4;
            object_free_quietly(AR6);
            process_end();
            return;
        }
    }
    process_sleep(1, 0x0014DBA0u, 1);
}
#define HANGS_ON GLOBAL(int32_t, golds(0x8C32FEE8))       /* for so many frames */
#define SLIDES   GLOBAL(fixed, golds(0x8C32FEEC))         /* and so fast at first */
static void swings_net(int32_t *at) {   /* he struggles: the pictures 9 to 18, up and down */
    if (*at > 18) AR4 = (uint32_t)-1;
    if (*at <= 9) AR4 = 1;
}
PORT(0014dd00) { /* what happens to him: a reaction (reactions.c) */
    uint32_t next = 1;
    uint32_t step = step_now();
    if (step > 2) {
        SELF->doing = R0 = 0;
        he_in_air();
        if (FLAGS & CARRY) {
            do_script(golds(0x8C32B318));
            return;
        }
        face_opponent();
        next_move();
        return;
    }
    if (step == 0) {
        HANGS_ON = 32;
        drop_weapon();
        if (LEAVE) return;
        R0 = 5;
        play_voice();
        if (LEAVE) return;
        doing(NETTED);
        state_set(0x80);
        AR5 = AR7;
        process_start(0x0014DBA0u, NET);
        animation_waits(REF(0x004FE5F4u));
        AR5 = SELF->opponent;
        F0 = OBJECT(AR5)->position.x;
        F1 = OBJECT(AR5)->position.z;
        F2 = OBJECT(AR6)->position.x - F0;
        F3 = OBJECT(AR6)->position.z - F1;
        F0 = direction_of(F2, F3);
        F7 = F0;
        F6 = 0.5_f;
        HANGS_ON = 8;
        go_towards(F0 = -0.1_f);
        SLIDES = F0;
        HANGS_ON = 32;
        AR4 = 1;
    }
    if (step == 0 || (step == 1 && !(1.0_f > apart))) {
        SLIDES = SLIDES + 0.01_f;
        go_towards(F0 = SLIDES);
        pose();
        if (LEAVE) return;
        int32_t at = OBJECT(AR6)->frame + (int32_t)AR4;
        R0 = (uint32_t)at;
        swings_net(&at);
        state_set(8);
        OBJECT(AR6)->frame = at;
        process_sleep(1, 0x0014DD00u, next);
        return;
    }
    if (step == 1) {
        fighter_stop(AR6);
    } else {
        state_set(8);
        if (--HANGS_ON <= 0) {
            state_clear(0x80);
            process_sleep(1, 0x0014DD00u, 3);
            return;
        }
    }
    pose();
    if (LEAVE) return;
    int32_t at = OBJECT(AR6)->frame + (int32_t)AR4;
    R0 = (uint32_t)at;
    swings_net(&at);
    OBJECT(AR6)->frame = at;
    process_sleep(1, 0x0014DD00u, 2);
}
PORT(0014e0e0) {
    R0 = 1;
    if (R7 == 1) {
        R2 = 0x1CCA;
        play_numbered();
    }
    object_free_quietly(AR6);
    process_end();
}
PORT(0014e140) { missile_ends(); }

/* His bombs roll near (20022) or far (20023), and go off after a while. There are never more than two. */
#define BOMBS GLOBAL(int32_t, golds(0x8C32FF18))
PORT(0014e8e0) { one_out(795, 12, 0x0014E180u, 164, 0x0014E8E0u); }
PORT(0014e720) { one_out(796, 12, 0x0014E180u, 164, 0x0014E720u); }
#define BOMB 0x0014E180u
enum { WHOSE = 11, BOUNCES = 12, NOISES = 13, WHICH = 14 };
static void bomb(void) {
    enum { FAR = 796, NEAR_BOUNCES = golds_ref(0x8C32FF04), FAR_BOUNCES = golds_ref(0x8C32FEF0), TICKS = 24 };
    struct process *self = SELF;
    switch (step_now()) {
    case 0: {
        process_look_for(NET);
        if (FLAGS & CARRY || BOMBS > 1) {
            process_end();
            return;
        }
        missile_begins();
        R5 = VIEW(struct process, AR5)->doing;
        self->local[BOUNCES] = R5 == FAR ? FAR_BOUNCES : NEAR_BOUNCES;
        self->local[WHOSE] = AR6;
        self->local[WHICH] = R5;
        AR1 = who_is(AR6) == CYBER_SUB_ZERO ? freeze_bomb() : golds_ref(0x8C570A4C);
        port_call(0x00407030u);
        if (LEAVE) return;
        BOMBS++;
        object_show_world(AR0);
        if (LEAVE) return;
        at_his_place();
        AR6 = AR0;
        process_sleep(10, BOMB, 1);
        return;
    }
    case 1:
        F0 = 0.0_f;
        OBJECT(AR6)->angles = vector{0, 0, 0};
        AR4 = self->local[BOUNCES];
        F6 = *VIEW(fixed, AR4++);
        self->local[NOISES] = 0;
        break;
    case 2: {
        struct object *it = OBJECT(AR6);
        F0 = it->velocity.y += 0.01_f;
        if (0.0_f > F0) {
            process_sleep(1, BOMB, 2);
            return;
        }
        F0 = it->position.y;
        if (-0.1_f > F0) {
            process_sleep(1, BOMB, 2);
            return;
        }
        it->position.y = -0.1_f;
        F0 = it->spin.z = 0.0_f;
        fighter_stop(AR6);
        R2 = self->local[NOISES];
        R0 = R2 ? 113 : 114;
        self->local[NOISES] = ++R2;
        play_from_list(SOUNDS_2, R0);
        if (LEAVE) return;
        break;
    }
    default:
        if (time_is_up()) {
            const bool freezes = PART(OBJECT(AR6)->parts)->mesh == freeze_bomb();
            if (!freezes || game_phase != 11) {            /* nobody can be frozen while he is finished off */
                notes_direction();
                R0 = freezes ? (uint32_t)FREEZES : (uint32_t)TICKS;
                port_call(0x0049C860u);
                if (LEAVE) return;
            }
            R2 = 0x1CBB;
            play_numbered();
            if (freezes) bursts_into_ice();
            else orange_flash();
            if (LEAVE) return;
            if (!freezes) pieces_bounce();
            if (LEAVE) return;
            BOMBS--;
            object_free_quietly(AR6);
            process_end();
            return;
        }
        process_sleep(1, BOMB, 3);
        return;
    }
    F3 = *VIEW(fixed, AR4++);
    if (F3 == -1.0_f) {
        F0 = OBJECT(AR6)->spin.y = -0.2_f;
        self->local[LEFT] = 64;
        process_sleep(1, BOMB, 3);
        return;
    }
    OBJECT(AR6)->spin.z = 0.0_f;
    OBJECT(AR6)->velocity.y = F3;
    F0 = 0.1_f;
    R5 = self->local[WHICH];
    if (R5 == FAR) F0 = 0.04_f;
    ref own = AR6, list = AR4;
    AR6 = self->local[WHOSE];
    missile_begins();
    AR4 = list;
    AR6 = own;
    F6 = F6 * F0;
    F7 = F0 * F7;
    OBJECT(AR6)->velocity.x = F6;
    OBJECT(AR6)->velocity.z = F7;
    process_sleep(1, BOMB, 2);
}
PORT(0014e180) { bomb(); }
#endif
