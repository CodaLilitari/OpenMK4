/* Weapons: taking one out, losing it, and the blows with each.
 *
 * Once in a round a fighter takes out his weapon. From then on it is a part of his hand, and what his buttons do comes
 * from the weapon's own list. If he loses it, it is an object of its own, lies on the ground, and anybody may take it up
 * (stances.cpp). The kind of that object says which it is: 96 to 111.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- what there is to know about each ----------------------------------------------------------------------------- */

struct weapon {
    uint32_t kind;
    ref model;
    ref poses;                                     /* an animation: the second picture is how it is held */
    ref buttons;                                   /* what five buttons do, and 0 */
    ref animations[3];                             /* how he stands with it, and two for walking */
    fixed centre;                                  /* where along it it turns when it flies */
};
enum { FIRST_KIND = 96, WEAPONS_OF_ALL = REF(0x00541180u) };
#define WHEEL REF(0x004EFE20u)                     /* one of them has a motor: Sonya's, kind 98 */

static void weapon_of_kind(uint32_t kind) {        /* AR1 */
    ref at = WEAPONS_OF_ALL;
#ifdef OMK4_APART
    if (kind >= FIRST_GOLDS_WEAPON) at = by_character(0x00541180u, BARAKA) - (BARAKA - KITANA);
#endif
    while (VIEW(struct weapon, *VIEW(ref, at))->kind != kind) at++;
    AR1 = *VIEW(ref, at);
}
PORT(00493a10) { weapon_of_kind(R0); }

/* The motor of Sonya's: a part of it spins, and it can be heard. */
static void wheel_spins(void) {
    ref ar0 = AR0, ar1 = AR1;
    AR0 = part_with(AR6, R0 = 1);
    AR0 = PART(AR0)->children.last;
    part_add_motion(AR0);
    if (!(FLAGS & ZERO)) {
        R0 = MOTION(AR1)->flags |= TURNS;
        F0 = MOTION(AR1)->spin.z = 0.35_f;
        AR0 = part_with(AR6, R0 = 1);
        AR1 = PART(AR0)->motion;
        R0 = MOTION(AR1)->draw = 0x00494010u;
        motor_on();
    }
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00493ee0) { wheel_spins(); }
PORT(00494010) {                             /* and what draws it steps that part's motion too */
    struct pointers kept = POINTERS;
    AR0 = PART(AR0)->children.last;
    AR1 = PART(AR0)->motion;
    if (!paused_by) motion_step(AR0, AR1);
    kept.ar[5] = AR5;
    kept.ar[6] = AR6;
    kept.ar[7] = AR7;
    POINTERS = kept;
}
#ifdef OMK4_APART
#define SAW golds_ref(0x8C32F160)                  /* and Cyrax's */
static void saw_runs(void) {
    AR1 = golds_ref(0x8C32E454);
    AR0 = AR6;
    object_set_scripts();
    R2 = 0x1EC3;
    play_numbered();
    motor_on();
}
PORT(0013d0a0) { MOTION(AR1)->script = 0; }
#endif
static void motor_of(void) {                       /* the one that R0 tells about */
    GLOBAL(ref, 0x0053FD44u) = WHEEL;
    if (R0 == WHEEL) wheel_spins();
#ifdef OMK4_APART
    else if (R0 == SAW) saw_runs();
#endif
}
PORT(00493ec0) { motor_of(); }
static void own_motor(void) { R0 = SELF->weapon; motor_of(); }
PORT(00493ea0) { own_motor(); }
static void motor_of_object(void) {
    ref ar1 = AR1;
    weapon_of_kind(R0 = OBJECT(AR6)->kind);
    R0 = AR1;
    AR1 = ar1;
    motor_of();
}
PORT(00493e30) { motor_of_object(); }

/* ---- in his hand ------------------------------------------------------------------------------------------------------ */

/* The parts of AR0, a weapon in his hand, as it is held. */
static void hand_places(void) {
    ref part = AR0, ar1 = AR1;
    own_table(2);
    const struct animation *poses = VIEW(struct animation, AR0);
    R0 = poses->words;
    AR1 = REF(poses->frames) + poses->words;
    AR0 = part;
    part_unpack_places();
    AR1 = ar1;
}
PORT(004936e0) { hand_places(); }

/* He has number R0 of the list AR0 in his hand from now on. */
enum { HAND = 10, ARMED = 2 };
static void has_weapon(void) {
    AR0 = R0 + AR0;
    AR0 = SELF->weapon = *VIEW(ref, AR0);
    AR1 = own_table(R0 = 1);
    AR2 = own_table(R0 = 2);
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2, ar3 = AR3;
    parts_from_model();
    if (AR0) {
        ref part = AR3 = AR0;
        part_add_motion(part);
        if (FLAGS & ZERO) {
            part_free(AR0, part_object(AR0));
        } else {
            AR1 = OBJECT(AR6)->numbered;
            part_enter();
            AR0 = part;
            hand_places();
            AR1 = AR0 = part_with(AR6, R0 = HAND);
            AR0 = part;
            list_prepend(AR1, AR0);
            own_motor();
            if (LEAVE) return;
            R1 = OBJECT(AR6)->state |= ARMED;
        }
    }
    AR3 = ar3;
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}

/* Which one: his character's, or anybody's with a kode. The two ways to choose a costume that come after the first two give
 * him somebody else's. */
static void any_weapon(void) {
    R1 = finishing_move;
    if (!finishing_move) random_below(R0 = 14);
}
PORT(004933a0) { any_weapon(); }
void weapon_by_character(void) {
    enum { ANY_WEAPON = 32 };
    R1 = kodes;
    TESTED = R1 & ANY_WEAPON;
    if (TESTED) any_weapon();
    uint32_t chosen = finishing_move ? 0 : AR7 == fighter_1_process ? costume_1 : costume_2;
    if (chosen < 2) AR0 = WEAPONS_OF_ALL;
    if (chosen == 2) AR0 = REF(0x005411D0u);
    if (chosen == 3) AR0 = REF(0x00541220u);
#ifdef OMK4_APART
    if (from_gold(R0)) AR0 = by_character(0x00541180u, R0) - R0;                         /* it is always their own */
#endif
    has_weapon();
}
PORT(004930f0) { weapon_by_character(); }
void arm(void) {
    R0 = SELF->character;
    if (R0 != GORO) weapon_by_character();
}
PORT(004930d0) { arm(); }

/* ---- and out of it ------------------------------------------------------------------------------------------------------ */

/* The weapon is an object of its own now: AR0, or 0 if he had none. */
void lose_weapon(void) {
    AR0 = 0;
    R0 = SELF->weapon;
    if (!R0) return;
    ref ar1 = AR1, ar2 = AR2;
    object_create();
    if (AR0) {
        ref object = AR0;
        struct object *it = OBJECT(object);
        R0 = it->light = effect_light;
        AR1 = the_camera;
        F0 = -VIEW(struct object, AR1)->angles.y;
        it->angles.y = angle_wrap_r0(F0);
        AR1 = object;
        own_table(R0 = 0);
        R0 = it->kind = AR0;
        if (it->kind == WITH_MOTOR) motor_off();
        AR0 = part_with(AR6, R0 = 1);
        AR2 = PART(AR0)->siblings.list;
        AR2 = PART(AR2)->motion;                   /* that of his hand knows where it was drawn */
        part_detach(AR0, AR6);
        it->parts = AR0;
        PART(AR0)->siblings.next = AR1;
        motions_start_over();
        parts_find_places();
        if (LEAVE) return;
        it->position = VIEW(struct motion, AR2)->place;
        F0 = it->position.z;
        struct part *whole = PART(AR0);
        whole->angles = whole->position = vector{0, 0, 0};
        R0 = SELF->weapon = 0;
        object_show_world(AR1);
        if (LEAVE) return;
        set_flag(ZERO, !AR0);
    }
    AR2 = ar2;
    AR1 = ar1;
}
PORT(004933c0) { lose_weapon(); }

/* He takes the weapon AR0 into his hand, the part R0. */
void take_into_hand(void) {
    ref ar1 = AR1, ar2 = AR2, ar6 = AR6;
    R5 = OBJECT(AR0)->kind;
    if (R5 == WITH_MOTOR) {
        uint32_t r0 = R0, r1 = R1, r2 = R2;
        motor_on();
        R2 = r2;
        R1 = r1;
        R0 = r0;
    }
    AR2 = AR0;
    ref hand = AR0 = part_with(AR6, R0);
    AR0 = OBJECT(AR2)->parts;
    AR1 = OBJECT(AR6)->numbered;
    part_enter();
    AR6 = AR2;
    AR0 = OBJECT(AR6)->parts;
    part_detach(AR0, AR6);
    AR1 = hand;
    list_prepend(AR1, AR0);
    weapon_of_kind(R0 = R5);
    SELF->weapon = AR1;
    hand_places();
    AR0 = AR6;
    object_free(AR0);
    AR6 = ar6;
    AR2 = ar2;
    AR1 = ar1;
}
PORT(004937a0) { take_into_hand(); }

/* ---- in the air and on the ground ------------------------------------------------------------------------------------------ */

/* A weapon that flies turns about its middle: it gets a first part there. */
enum { MIDDLE = -10 };
void begins_to_turn(void) {
    ref ar0 = AR0, ar1 = AR1, ar6 = AR6;
    AR6 = AR0;
    F0 = OBJECT(AR6)->fall = -0.4_f;                /* how fast */
    part_create();
    if (AR0) {
        ref turning = AR0;
        PART(turning)->number = (uint32_t)MIDDLE;
        PART(turning)->flags = R0 = 4;
        weapon_of_kind(R0 = OBJECT(AR6)->kind);
        F0 = PART(turning)->position.y = VIEW(struct weapon, AR1)->centre;
        AR1 = turning;
        AR0 = OBJECT(AR6)->parts;
        F0 = PART(AR0)->position.y -= PART(turning)->position.y;
        PART(AR0)->siblings.next = R0 = 0;
        list_prepend(AR1, AR0);
        OBJECT(AR6)->parts = AR1;
        PART(AR1)->siblings.next = AR6;
    }
    AR6 = ar6;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00493ac0) { begins_to_turn(); }
void turns_on(void) {
    ref ar0 = AR0;
    AR0 = OBJECT(AR6)->parts;
    F0 = OBJECT(AR6)->fall + PART(AR0)->angles.z;
    PART(AR0)->angles.z = angle_wrap_r0(F0);
    AR0 = ar0;
}
PORT(00493c70) { turns_on(); }
void turns_no_more(void) {
    ref ar0 = AR0, ar1 = AR1;
    AR0 = OBJECT(AR6)->parts;
    F0 = PART(AR0)->angles.z = 0.0_f;
    R0 = PART(AR0)->number;
    if (R0 == (uint32_t)MIDDLE) {
        ref whole = AR0 = PART(AR0)->children.last;
        list_remove(whole, PART_SIBLINGS);
        AR1 = whole;
        AR0 = OBJECT(AR6)->parts;
        F0 = PART(AR1)->position.y += PART(AR0)->position.y;
        part_free(AR0, AR6);
        OBJECT(AR6)->parts = AR1;
        PART(AR1)->siblings.next = AR6;
    }
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00493cf0) { turns_no_more(); }

/* One lies somewhere: AR1 its model, R0 its kind, F6 and F7 the place. */
PORT(00492ff0) {
    R2 = R0;
    object_from_model_numbered();
    if (LEAVE || FLAGS & ZERO) return;
    weapon_of_kind(R0 = OBJECT(AR6)->kind = R2);
    AR2 = AR1;
    struct object *it = OBJECT(AR6);
    it->position.x = F6;
    it->position.z = F7;
    motor_of_object();
    if (LEAVE) return;
    R0 = it->light = effect_light;
    show_in_world();
    if (!LEAVE) set_flag(ZERO, !AR6);
}

/* It falls (for process_call): on a list for each kind there is the ground's height for it and, for each bounce, its spin,
 * its speed upwards and how it lies then. Between them are routines to call, each after a -2. At the end is a -1. */
static void bounce(void) {
    struct object *it = OBJECT(AR6);
    if (!step_now()) {
        it->spin.z = F2;
        it->velocity.y = F3;
        F0 = random_around(0.04_f);
        F1 = towards[0].x * F0;
        F2 = F0 * towards[0].z;
        it->velocity.x = F1;
        it->velocity.z = F2;
    } else {
        F0 = it->velocity.y += 0.01_f;
        if (!(0.0_f > F0)) {
            F0 = it->position.y;
            if (!(F6 > F0)) {
                it->position.y = F6;
                F0 = it->spin.z = 0.0_f;
                it->angles.z = F7;
                fighter_stop(AR6);
                process_return();
                return;
            }
        }
    }
    process_sleep(1, 0x004943E0u, 1);
}
PORT(004943e0) { bounce(); }
static void bounces(void) {
    if (step_now()) {
        R0 = OBJECT(AR6)->kind - FIRST_KIND;
        AR0 = in_table(0x004EFA20u, R0);
        play_from_list(SOUNDS_2, R0 = *VIEW(uint32_t, AR0));
        if (LEAVE) return;
    }
    for (;;) {
        F2 = *VIEW(fixed, AR4++);
        if (F2 == -1.0_f) {
            process_return();
            return;
        }
        if (F2 != -2.0_f) break;
        AR0 = *VIEW(uint32_t, AR4++);
        port_call(AR0);
        if (LEAVE) return;
    }
    F3 = *VIEW(fixed, AR4++);
    F7 = *VIEW(fixed, AR4++);
    process_call(bounce, 0x00494280u, 1);
}
PORT(00494280) { bounces(); }
PORT(00494560) { shake(R4 = 0); }            /* from such a list */
void weapon_comes_down(void) {                       /* the weapon AR4 */
    AR6 = AR4;
    struct object *it = OBJECT(AR6);
    F0 = 0.0_f;
    it->angles = vector{0, 0, 0};
    R0 = it->kind - FIRST_KIND;
    AR0 = in_table(0x00541140u, R0);
    AR4 = *VIEW(ref, AR0);
    F6 = *VIEW(fixed, AR4++);
    bounces();
}
PORT(00494200) { weapon_comes_down(); }
void weapon_falls(void) {                     /* its process */
    if (step_now()) process_end();
    else process_call(weapon_comes_down, WEAPON_FALLS, 1);
}
PORT(004945e0) { weapon_falls(); }

/* ---- a blow with it --------------------------------------------------------------------------------------------------------- */

/* A hook: a list has said when he begins to move, how fast, and for how long. */
PORT(004948b0) {
    own_process();
    struct process *his = EDIT(struct process, AR1);
    R0 = --his->spare[3];
    if (R0) return;
    F0 = OBJECT(AR6)->velocity.x;
    F1 = OBJECT(AR6)->velocity.z;
    if (0.0_f > F0) F0 = -F0;
    if (0.0_f > F1) F1 = -F1;
    F1 = F0 + F1;
    if (F1 != 0.0_f) {
        fighter_stop(AR6);
        clear_hook();
        return;
    }
    ref ar7 = AR7;
    AR7 = AR1;
    go_towards(F0 = SELF->number[12]);
    R0 = his->spare[3] = his->spare[5];
    AR7 = ar7;
}

void hook_with(uint32_t list) {
    AR0 = OBJECT(AR6)->hook = 0x004948B0u;
    AR0 = REF(list);
    R0 = SELF->spare[3] = *VIEW(uint32_t, AR0++);
    R0 = SELF->spare[4] = *VIEW(uint32_t, AR0++);
    R0 = SELF->spare[5] = *VIEW(uint32_t, AR0++);
}
PORT(00494820) { hook_with(c->argument[0]); }

/* What is written about such a blow. */
struct weapon_blow {
    ref animation;
    uint8_t after, tries, second, first;           /* pictures until the noise and until it can hit; then how many can */
    uint8_t blow, begin;                           /* the first picture */
    uint16_t noise;
    uint32_t next[2];                              /* routines: see below */
};
#define BLOW 0x00494A50u
#define AFTER_BY_NUMBER REF(0x004EFB68u)

static void misses(void) {
    if (step_now()) {
        next_move();
        return;
    }
    doing_1006();
    R5 = (uint32_t)++OBJECT(AR6)->frame;
    process_call(play_from_here, 0x00494D50u, 1);
}
PORT(00494d50) { misses(); }
static void after_blow(void) {
    doing_1006();
    R0 = VIEW(struct weapon_blow, AR4)->after;
    AR0 = R0 + AFTER_BY_NUMBER;
    AR0 = *VIEW(uint32_t, AR0);
    port_go_on(AR0);
}
PORT(00494e10) { after_blow(); }
static void blow(void) {
    const struct weapon_blow *its = VIEW(struct weapon_blow, AR4);
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = its->blow + 768u;
        R1 = 270;
        R0 = SELF->doing;
        if (R0 == 275 || R0 == 273 || R0 == 274 || R0 == 530) R1 = R0;
        SELF->doing = R1;
        OBJECT(AR6)->frame = (int32_t)(R0 = its->begin);
        OBJECT(AR6)->animation = AR0 = its->animation;
        R5 = its->first;
        process_call(play_until, BLOW, 1);
        return;
    case 1:
        play_from_list(SOUNDS_2, R0 = its->noise);
        if (LEAVE) return;
        R5 = (uint32_t)++OBJECT(AR6)->frame;
        R5 = its->second;
        process_call(play_until, BLOW, 2);
        return;
    case 2:
        R5 = its->tries;
        break;
    default:
        if (!--R5) {
            misses();
            return;
        }
    }
    frame_go_next();
    if (LEAVE) return;
    uint32_t r5 = R5;
    R0 = its->blow;
    try_blow(BLOWS_3);
    if (LEAVE) return;
    R5 = r5;
    if (R7) after_blow();
    else process_sleep(1, BLOW, 3);
}
PORT(00494a50) { blow(); }

/* The list has one routine more: what follows if the blow has hit and the list says so. */
static void blow_and(uint32_t list) {
    AR4 = REF(list);
    AR3 = AR4 + 3;
    SELF->otherwise = VIEW(struct weapon_blow, AR4)->next[0];
    AR3 = 0;
    blow();
}
PORT(004949a0) { blow_and(c->argument[0]); }
/* Or two: the first one is what he does instead if he holds the stick away from the opponent. */
static void blow_or(uint32_t list) {
    AR4 = REF(list);
    AR0 = AR4 + 4;
    SELF->otherwise = VIEW(struct weapon_blow, AR4)->next[1];
    AR3 = VIEW(struct weapon_blow, AR4)->next[0];
    if (AR3) {
        holds_back();
        if (FLAGS & CARRY) {
            port_go_on(AR3);
            return;
        }
    }
    blow();
}
PORT(004949e0) { blow_or(c->argument[0]); }

/* What follows a hit, by its number in the list. */
PORT(00495160) {                           /* 1 */
    if (step_now()) {
        state_clear(1);
        move_over();
    } else {
        process_call(play_from_next, 0x00495160u, 1);
    }
}
static void on_until(void) {                  /* 2 and 3 */
    switch (step_now()) {
    case 0:
        doing_1006();
        process_call(play_until, 0x00495470u, 1);
        break;
    case 1:
        state_clear(1);
        process_call(play_from_here, 0x00495470u, 2);
        break;
    default:
        move_over();
    }
}
PORT(00495470) { on_until(); }
PORT(00495200) { R5 = 23; on_until(); }
PORT(00495210) { AR4 = SELF->otherwise; port_go_on(AR4); }   /* 4: the next blow */
static void to_the_end(void) {                /* 5 */
    if (step_now()) move_over();
    else process_call(play_from_here, 0x004952D0u, 1);
}
PORT(004952d0) { to_the_end(); }
PORT(00495230) {                           /* 6 */
    if (step_now()) {
        fighter_free();
        if (!LEAVE) to_the_end();
    } else {
        R5 = 10;
        process_call(play_frames, 0x00495230u, 1);
    }
}
PORT(00494f80) {                           /* 7: the opponent is on it, and is thrown over */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        F0 = 1.8_f;
        F1 = 0.0_f;
        opponent_in_front();
        R5 = 11;
        frame_go(R5);
        break;
    case 1: case 2:
        frame_go_next();
        break;
    case 3: {
        frame_go_next();
        if (LEAVE) return;
        uint32_t was = struck;
        R0 = 27;
        try_blow(BLOWS_3);
        if (LEAVE) return;
        R0 = struck = was;
        process_call(play_from_next, 0x00494F80u, 4);
        return;
    }
    default:
        move_over();
        return;
    }
    if (!LEAVE) process_sleep(2, 0x00494F80u, step + 1);
}
PORT(00494e60) {                           /* 8 */
    switch (step_now()) {
    case 0:
        doing(0x100E);
        process_call(play_from_here, 0x00494E60u, 1);
        break;
    case 1:
        F6 = 0.1_f;
        R4 = 0;
        AR4 = REF(0x004FEAD4u);
        process_call(blend_to, 0x00494E60u, 2);
        break;
    default:
        next_move();
    }
}
PORT(00495350) {                           /* 9 */
    switch (step_now()) {
    case 0:
        process_call(play_from_here, 0x00495350u, 1);
        break;
    case 1:
        AR4 = own_animations();
        F6 = 0.1_f;
        R4 = 0;
        process_call(blend_to, 0x00495350u, 2);
        break;
    default:
        next_move();
    }
}

/* The blow for one who comes near, or from further away, whatever is in his hand. */
static void by_kind(void) {
    AR0 = SELF->weapon;
    R0 = VIEW(struct weapon, AR0)->kind - FIRST_KIND;
    AR1 = in_table(ADDRESS(AR1), R0);
    AR0 = *VIEW(uint32_t, AR1);
    port_go_on(AR0);
}
PORT(004955c0) { by_kind(); }
PORT(00495580) { AR1 = REF(0x004EFBA0u); by_kind(); }
PORT(004955a0) { AR1 = REF(0x004EFBE8u); by_kind(); }

/* He takes it out and strikes with it. Whoever has lost his is told, and if the opponent has just taken more than three
 * blows in a row, this one takes less off him. */
PORT(00494660) {
    arm();
    if (LEAVE) return;
    interrupt_opponent();
    if (LEAVE) return;
    AR0 = REF(0x00538364u);
    AR1 = REF(0x005383F4u);
    if (AR6 != fighter_1) AR1 = AR0;
    F0 = *VIEW(fixed, AR1);
    AR0 = SELF->opponent_process;
    R1 = VIEW(struct process, AR0)->blows;
    if ((int32_t)R1 > 3) F0 = 0.3_f;
    *EDIT(fixed, AR1) = F0;
    AR0 = SELF->weapon;
    R0 = VIEW(struct weapon, AR0)->kind - FIRST_KIND;
    AR0 = in_table(0x004EFB28u, R0);
    AR0 = *VIEW(uint32_t, AR0);
    port_go_on(AR0);
}

/* ---- the blows with each --------------------------------------------------------------------------------------------------------- */

/* 96 is Scorpion's, 97 Raiden's, 98 Sonya's, 99 Kai's, 100 Shinnok's, 102 Liu Kang's, 103 Reptile's, 104 Fujin's, 105 Jax's and
 * Reiko's, 106 Jarek's and Noob Saibot's, 107 Sub-Zero's, 108 Goro's rock, 109 Tanya's and Kitana's, 110 Cage's and 111 Quan
 * Chi's. A blow has a list for each of four occasions: the high punch, the low punch, the one with which he takes the weapon
 * out, and what the computer does from nearby or from further away. Many weapons share theirs. */
typedef void blow_with(uint32_t list);
enum { NO_THROW, MAY_THROW };                      /* a low punch near the opponent throws him instead */
static void strikes(int throws, uint32_t what, uint32_t moves, blow_with *with, uint32_t list) {
    if (throws) may_throw();
    if (LEAVE) return;
    if (what) doing(what);
    if (moves) hook_with(moves);
    with(list);
}
static void scripted(uint32_t blow, uint32_t what, uint32_t moves, uint32_t script) {
    R0 = SELF->spare[6] = blow;
    doing(what);
    if (moves) hook_with(moves);
    do_script(script);
}
static void scripted_too(uint32_t blow, uint32_t what, uint32_t moves, uint32_t script) {
    doing(what);
    R0 = SELF->spare[6] = blow;
    if (moves) hook_with(moves);
    do_script(script);
}
static void shoots(uint32_t what, uint32_t shot) {              /* shots.cpp has them */
    if (what) doing(what);
    R4 = shot;
    do_move();
}
static void goes_on(uint32_t routine) {                         /* it did not hit, or that is all */
    if (step_now()) {
        move_over();
        return;
    }
    doing_1006();
    process_call(play_from_here, routine, 1);
}
static void blow_over(void) { goes_on(0x00496890u); }
PORT(00496890) { blow_over(); }
static void tries(uint32_t blow, uint32_t pictures, uint32_t routine, void (*hits)(void)) {
    if (!step_now()) {
        R5 = pictures;
    } else {
        if (!--R5) {
            blow_over();
            return;
        }
    }
    uint32_t r5 = R5;
    R0 = blow;
    try_blow(BLOWS_3);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) {
        hits();
        return;
    }
    frame_go_next();
    if (!LEAVE) process_sleep(1, routine, 1);
}

/* Scorpion */
PORT(00496c70) { strikes(NO_THROW, 0, 0, blow_or, 0x004EF868u); }
PORT(00496c80) { strikes(MAY_THROW, 0, 0, blow_or, 0x004EF880u); }
PORT(00496ca0) { scripted(770, 274, 0, 0x004EF898u); }
PORT(00496ce0) { scripted_too(771, 274, 0, 0x004EF900u); }

/* Raiden's hammer shakes the ground */
static void hammers(void) {
    doing(274);
    AR4 = AR7;
    process_start(0x00496B20u, 38);
    hook_with(0x004EF810u);
    blow_and(0x004EF820u);
}
PORT(00496ac0) { hammers(); }
PORT(00496b20) {                           /* a process that waits until it lands, if he is still at it */
    switch (step_now()) {
    case 0:
        process_sleep(24, 0x00496B20u, 1);
        break;
    case 1:
        R0 = VIEW(struct process, AR4)->doing;
        if (R0 == 270) process_sleep(7, 0x00496B20u, 2);
        else {
            process_end_self();
        }
        break;
    default:
        shake(R4 = 0);
        play_from_list(SOUNDS_3, R0 = 3);
        if (!LEAVE) process_end();
    }
}
PORT(00496a90) { strikes(NO_THROW, 274, 0, blow_or, 0x004EF7F8u); }
PORT(00496bf0) {
    doing(274);
    may_throw();
    if (!LEAVE) blow_or(0x004EF830u);
}
PORT(00496c30) { strikes(NO_THROW, 274, 0x004EF848u, blow_and, 0x004EF858u); }

/* Quan Chi, who has the hammer's blow too, and Cage */
static void overhead(void) { scripted(801, 275, 0x004EF4C8u, 0x004EF4D8u); }
PORT(004958b0) { overhead(); }
PORT(00495900) { tries(33, 2, 0x00495900u, blow_over); }
PORT(004957d0) {
    holds_back();
    if (FLAGS & CARRY) blow_and(0x004EF9C0u);
    else hammers();
}
PORT(00495800) {
    holds_back();
    if (!(FLAGS & CARRY)) {
        overhead();
        return;
    }
    doing(273);
    blow_and(0x004EF9D0u);
}
PORT(00495850) { strikes(NO_THROW, 273, 0, blow_or, 0x004EF9E0u); }

/* Jarek, Reiko and Noob Saibot */
PORT(00495880) { strikes(NO_THROW, 273, 0, blow_or, 0x004EF4B0u); }
PORT(004959d0) { strikes(MAY_THROW, 273, 0, blow_or, 0x004EF4F8u); }

/* Sonya */
PORT(00496700) { strikes(NO_THROW, 273, 0, blow_or, 0x004EF748u); }
PORT(00496730) { strikes(MAY_THROW, 273, 0, blow_or, 0x004EF760u); }
PORT(00496770) { scripted_too(778, 274, 0x004EF778u, 0x004EF788u); }
static void cut_blocked(void) { doing_1006(); do_script(0x004EF7C0u); }
PORT(00496950) { cut_blocked(); }
static void cuts(void) {
    if (R7 == 1) cut_blocked();
    else do_script(0x004EF7A8u);
}
PORT(00496930) { cuts(); }
PORT(004967c0) { tries(10, 7, 0x004967C0u, cuts); }
PORT(00496970) { scripted(779, 274, 0x004EF7C8u, 0x004EF7D8u); }
PORT(004969c0) { tries(11, 2, 0x004969C0u, blow_over); }

/* Kai */
PORT(00495a10) { strikes(NO_THROW, 0, 0x004EF510u, blow_and, 0x004EF520u); }
PORT(00495a40) { strikes(NO_THROW, 0, 0x004EF9F0u, blow_and, 0x004EFA00u); }
PORT(00495a70) { strikes(NO_THROW, 0, 0x004EF530u, blow_or, 0x004EF540u); }
PORT(00495aa0) { strikes(MAY_THROW, 0, 0x004EF558u, blow_or, 0x004EF568u); }
PORT(00495ae0) { scripted(801, 270, 0x004EF580u, 0x004EF590u); }
PORT(00495b30) { tries(33, 2, 0x00495B30u, blow_over); }

/* Shinnok */
PORT(00495c00) { strikes(NO_THROW, 0, 0x004EF5B0u, blow_or, 0x004EF5C0u); }
PORT(00495c30) { strikes(MAY_THROW, 0, 0x004EF5D8u, blow_or, 0x004EF5E8u); }
PORT(00495c70) { strikes(NO_THROW, 0, 0, blow_and, 0x004EF600u); }

/* Liu Kang: two blows after one another, if the button is pressed again in time */
static void again_into(uint32_t moves, uint32_t blow, uint32_t routine, uint32_t over) {
    if (!step_now()) {
        pressed_again();
        if (LEAVE) return;
        if (FLAGS & ZERO) goes_on(over);
        else process_call(play_from_here_fast, routine, 1);
        return;
    }
    hook_with(moves);
    blow_and(blow);
}
static void back_to_stand(uint32_t routine) {
    if (step_now()) {
        next_move();
        return;
    }
    F6 = 0.15_f;
    R4 = 0;
    AR4 = REF(0x004FEAD4u);
    process_call(blend_to, routine, 1);
}
static void two_blows(void (*other)(void), uint32_t script) {
    doing(540);
    holds_back();
    if (FLAGS & CARRY) {
        other();
        return;
    }
    pressed_again();
    if (!LEAVE) do_script(script);
}
static void first_of_two(uint32_t blow) {
    may_throw();
    if (LEAVE) return;
    pressed_again();
    if (!LEAVE) blow_or(blow);
}
static void liu_kang_wide(void) { strikes(NO_THROW, 530, 0x004EF728u, blow_and, 0x004EF738u); }
PORT(004966c0) { liu_kang_wide(); }
PORT(00496430) { two_blows(liu_kang_wide, 0x004EF668u); }
PORT(00496480) { back_to_stand(0x00496480u); }
PORT(00496520) { first_of_two(0x004EF6F0u); }
PORT(00496550) { again_into(0x004EF708u, 0x004EF718u, 0x00496550u, 0x00496620u); }
PORT(00496620) { goes_on(0x00496620u); }

/* Reptile: one of his keeps him running at the opponent for as long as the button is held */
static void swings(void) { blow_or(0x004EF610u); }
PORT(00495db0) { swings(); }
static void swings_first(void) { doing(273); swings(); }
PORT(00495d90) { swings_first(); }
PORT(00495d70) {
    blow_and(0x004EFA10u);
    if (!LEAVE) swings_first();
}
PORT(00495dc0) { scripted_too(788, 1028, 0, 0x004EF628u); }
#define DRIVES 0x00495E00u
PORT(00495e00) {
    enum { FIRST_BUTTON = 0x10, SECOND_BUTTON = 0x1000 };
    int blocked = 0;
    switch (step_now()) {
    case 0:
        R0 = 20;
        try_blow(BLOWS_3);
        if (LEAVE) return;
        blocked = R7 == 1;
        break;
    case 1:
        play_from_list(SOUNDS_2, R0 = 31);
        if (LEAVE) return;
        animation_waits(REF(0x004FE918u));
        R5 = 6;
        process_call(play_from_first_until, DRIVES, 2);
        return;
    case 2:
        R0 = 20;
        try_blow(BLOWS_3);
        if (LEAVE) return;
        blocked = R7 == 1;
        if ((int32_t)R7 > 1) blocked = opponent_blows() > 2;
        if (blocked) break;
        speed_up(F0 = 0.9_f);
        F7 = 1.0_f;
        steered();
        both_ports();
        R2 = AR6 == fighter_1 ? FIRST_BUTTON : SECOND_BUTTON;
        if (!(R2 & R0)) {
            doing_1006();
            move_over();
            return;
        }
        break;
    }
    if (blocked) {
        go_back(0x004EF63Cu);
        R5 = 8;
        process_call(slows_down, DRIVES, 3);
        return;
    }
    if (round_is_over()) return;
    frame_next();
    process_call(play_from_here, DRIVES, 1);
}
PORT(00496150) {
    doing(273);
    may_throw();
    if (!LEAVE) blow_or(0x004EF640u);
}
PORT(00496190) {
    switch (step_now()) {
    case 0:
        R0 = SELF->spare[6] = 787;
        doing(270);
        hook_with(0x004EF658u);
        animation_waits(REF(0x004FE858u));
        R5 = 4;
        process_call(play_from_first_until, 0x00496190u, 1);
        return;
    case 1:
        play_from_list(SOUNDS_2, R0 = 31);
        if (LEAVE) return;
        R5 = 13;
        process_call(play_until_fast, 0x00496190u, 2);
        return;
    case 2:
        R5 = 16;
        process_call(play_until, 0x00496190u, 3);
        return;
    case 3:
        R5 = 4;
        break;
    default:
        if (!--R5) {
            blow_over();
            return;
        }
    }
    uint32_t r5 = R5;
    R0 = 19;
    try_blow(BLOWS_3);
    if (LEAVE) return;
    R5 = r5;
    if (FLAGS & CARRY) {
        blow_over();
        return;
    }
    frame_go_next();
    if (!LEAVE) process_sleep(1, 0x00496190u, 4);
}

/* Jax */
PORT(00496d20) { strikes(NO_THROW, 0, 0, blow_or, 0x004EF970u); }
PORT(00496d30) { strikes(NO_THROW, 0, 0, blow_and, 0x004EF988u); }
PORT(00496d40) { strikes(MAY_THROW, 0, 0, blow_or, 0x004EF998u); }
PORT(00496d60) { strikes(NO_THROW, 0, 0, blow_and, 0x004EF9B0u); }

/* Sub-Zero */
static void stabs(void) { blow_and(0x004EF468u); }
PORT(00495760) { stabs(); }
PORT(00495710) { strikes(NO_THROW, 273, 0, blow_or, 0x004EF440u); }
PORT(00495740) { hook_with(0x004EF458u); stabs(); }
PORT(00495770) { strikes(MAY_THROW, 0, 0, blow_or, 0x004EF478u); }
PORT(00495790) { strikes(NO_THROW, 275, 0x004EF490u, blow_and, 0x004EF4A0u); }

/* Tanya and Kitana, who throw theirs */
PORT(00495600) { strikes(NO_THROW, 273, 0, blow_or, 0x004EF408u); }
PORT(00495630) { strikes(NO_THROW, 0, 0x004EF420u, blow_and, 0x004EF430u); }
PORT(00495660) {
    enum { HIGH = 0x20016, LOW = 0x20017 };
    may_throw();
    if (LEAVE) return;
    holds_back();
    R5 = LOW;
    R4 = FLAGS & CARRY ? LOW : HIGH;
    do_move();
}
PORT(00496df0) { shoots(0, 0x2000D); }                         /* anybody can */

/* Fujin's shoots: at the opponent, up or down */
PORT(00495c80) { shoots(769, 0x20010); }
static void crossbow_ahead(void) { shoots(771, 0x2000F); }
static void crossbow_up(void) { shoots(770, 0x20011); }
PORT(00495ce0) { crossbow_ahead(); }
PORT(00495d10) { crossbow_up(); }
PORT(00495d40) { shoots(771, 0x20019); }
static void two_ways(void (*one)(void), void (*back)(void)) {
    may_throw();
    if (LEAVE) return;
    holds_back();
    if (FLAGS & CARRY) back();
    else one();
}
PORT(00495cb0) { two_ways(crossbow_ahead, crossbow_up); }

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

/* Cyrax's is a saw. */
static void cyrax_wide(void) { strikes(NO_THROW, 530, golds(0x8C32E8BC), blow_and, golds(0x8C32E8C8)); }
PORT(00140020) { cyrax_wide(); }
PORT(0013fbe0) { two_blows(cyrax_wide, golds(0x8C32E808)); }
PORT(0013fc80) { back_to_stand(0x0013FC80u); }
PORT(0013fd80) { first_of_two(golds(0x8C32E88C)); }
PORT(0013fde0) { again_into(golds(0x8C32E8A0), golds(0x8C32E8AC), 0x0013FDE0u, 0x0013FF20u); }
PORT(0013ff20) { goes_on(0x0013FF20u); }

/* Sektor's shoots (shots.cpp): one pulse, three, or one upwards. */
PORT(0013fa00) { shoots(802, GOLDS_LISTS | 0x20025); }
static void pulse_ahead(void) { shoots(800, GOLDS_LISTS | 0x20024); }
static void pulse_up(void) { shoots(801, GOLDS_LISTS | 0x20026); }
PORT(0013fac0) { pulse_ahead(); }
PORT(0013fb20) { pulse_up(); }
PORT(0013fb80) { shoots(800, GOLDS_LISTS | 0x20027); }
PORT(0013fa60) { two_ways(pulse_ahead, pulse_up); }
#endif
