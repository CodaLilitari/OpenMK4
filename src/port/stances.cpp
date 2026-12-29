/* What a fighter does between his moves: he stands, ducks, blocks, walks and runs, as the stick and the buttons say. And
 * whether he may begin one of the moves that are made with a row of buttons.
 *
 * Each stance is a routine that runs once a frame and looks for a reason to go on in another.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- may he? ------------------------------------------------------------------------------------------------- */

/* Before one of these moves begins, the game asks a routine, which answers with carry. */
static void allow(int so) { set_flag(CARRY, so); }

static uint32_t others_doing(void) {
    AR0 = AR6 == fighter_1 ? fighter_2_process : fighter_1_process;
    return R0 = VIEW(struct process, AR0)->doing;
}
static uint32_t others_blows(void) {               /* how many he has taken in a row */
    AR0 = AR6 == fighter_1 ? fighter_2_process : fighter_1_process;
    return R0 = VIEW(struct process, AR0)->blows;
}
PORT(0045f5c0) { others_doing(); }
PORT(0045f600) { others_blows(); }

/* These answer no for the routine that asks, and then return 1: it is to return at once. */
static int only_while(uint32_t doing) {
    R1 = doing;
    allow(others_doing() == doing);
    return !(FLAGS & CARRY);
}
static int not_while(uint32_t doing) {
    R1 = doing;
    allow(others_doing() != doing);
    return !(FLAGS & CARRY);
}
PORT(0045f560) { c->result = (uint32_t)only_while(R1); }
PORT(0045f590) { c->result = (uint32_t)not_while(R1); }

static void few_blows(uint32_t most) {
    R1 = most;
    allow((int32_t)others_blows() <= (int32_t)most);
}
static void two_blows(void) { few_blows(2); }
static void one_blow(void) { few_blows(1); }
PORT(0045ec00) { few_blows(R1); }
PORT(0045ebe0) { two_blows(); }
PORT(0045ebf0) { one_blow(); }

/* The last time he did it is some frames ago. */
static int long_ago(uint32_t what, int32_t frames) {
    allow((int32_t)frames_since(what) > frames);
    return FLAGS & CARRY;
}
PORT(0045e720) { long_ago(18, 79); }
PORT(0045e830) { long_ago(15, 79); }
PORT(0045e960) { long_ago(12, 59); }
PORT(0045e9e0) { long_ago(9, 47); }
PORT(0045ea20) { long_ago(7, 79); }
PORT(0045ea60) { long_ago(4, 31); }
PORT(0045eb90) { long_ago(3, 47); }
PORT(0045e7f0) { if (long_ago(16, 89)) few_blows(4); }
PORT(0045e920) { if (long_ago(13, 59)) few_blows(4); }
PORT(0045e9a0) { if (long_ago(11, 69)) few_blows(4); }
PORT(0045eab0) { if (long_ago(19, 89) && !not_while(0x1008)) few_blows(3); }
PORT(0045f110) {
    if ((int32_t)others_blows() > 2) allow(0);
    else allow((int32_t)frames_since(1) > 68);
}

PORT(0045eb60) { if (!not_while(0x100A)) few_blows(3); }
PORT(0045ec40) { if (!only_while(0x1001)) allow(1); }
PORT(0045ec60) {
    if (!not_while(0x100D) && !not_while(0x1001) && !not_while(0x1002)) few_blows(2);
}
PORT(0045ecb0) {
    two_blows();
    if (!(FLAGS & CARRY) || not_while(0x1001) || not_while(0x100D)) return;
    allow((int32_t)frames_since(8) > 89);
}

/* Something of his is on its way already, as a process with an id for each side. */
static void none_on_its_way(uint32_t ids) {
    of_player(ids);
    process_find_id(R0 = AR0);
    allow((FLAGS & ZERO) != 0);
}
PORT(0045ed30) {
    if ((int32_t)frames_since(6) <= 179) allow(0);
    else if (!not_while(0x1003)) none_on_its_way(0x004E71C0u);
}
PORT(0045f240) {
    one_blow();
    if (FLAGS & CARRY) none_on_its_way(0x004E7208u);
}

/* When a button was pressed last. */
#define run_pressed_1        GLOBAL(uint32_t, 0x00528A38u)
#define run_pressed_2        GLOBAL(uint32_t, 0x00528A68u)
#define low_kick_pressed_1   GLOBAL(uint32_t, 0x0053FDBCu)
#define low_kick_pressed_2   GLOBAL(uint32_t, 0x00528A04u)
#define low_punch_pressed_1  GLOBAL(uint32_t, 0x0053FDC4u)
#define low_punch_pressed_2  GLOBAL(uint32_t, 0x00528A08u)
#define block_pressed_1      GLOBAL(uint32_t, 0x0053FD34u)
#define block_pressed_2      GLOBAL(uint32_t, 0x0053FD7Cu)
PORT(0045e870) {
    if ((int32_t)frames_since(10) <= 79) {
        allow(0);
        return;
    }
    R3 = AR6 == fighter_1 ? run_pressed_1 : run_pressed_2;
    uint32_t now = frames_passed;
    R0 = now - R3;
    allow((int32_t)R0 <= 8);
    if (!(FLAGS & CARRY)) return;
    if (AR6 == fighter_1) GLOBAL(uint32_t, 0x0054180Cu) = now;
    else GLOBAL(uint32_t, 0x00541810u) = now;
}
PORT(0045eb00) {                               /* held for two seconds */
    if (not_while(0x100B)) return;
    R0 = AR6 == fighter_1 ? low_kick_pressed_1 : low_kick_pressed_2;
    R1 = frames_passed - R0;
    allow((int32_t)R1 > 119);
}

/* What is held down on both ports, against a list: what each has to have, and which bits count. The list begins with the
 * four words for the first player, and those for the second follow. */
struct held { uint32_t port[2], counts[2]; };
void both_ports(void) {
    R0 = ~input_1 & 0xFFFF;
    R1 = ~input_2 & 0xFFFF;
}
PORT(0045f430) { both_ports(); }
static void test_held(const struct held *held) {
    R2 = held->port[0];
    R3 = held->port[1];
    R4 = held->counts[0];
    R5 = held->counts[1];
    both_ports();
    R0 &= R4;
    R1 &= R5;
    allow(R2 == R0 && R3 == R1);
}
#define any_buttons_do GLOBAL(uint32_t, 0x00540440u)    /* only while a finishing move is looked for, with a cheat of the PC version's */
void allow_if_held(uint32_t list) {
    ref own = REF(list);
    AR0 = fighter_1;
    if (AR6 != AR0) own += 4;
    AR3 = own + 4;
    test_held(VIEW(struct held, own));
    if (any_buttons_do) allow(1);
}
PORT(0045f300) { allow_if_held(c->argument[0]); }
static void only_these_held(uint32_t address) {    /* whatever the cheat says */
    ref list = REF(address);
    AR0 = fighter_1;
    AR3 = list + 8;
    test_held(VIEW(struct held, AR6 == AR0 ? list : list + 4));
}
PORT(0045f460) { only_these_held(c->argument[0]); }
PORT(0045eaa0) { allow_if_held(0x004E7180u); }
PORT(0045ebd0) { allow_if_held(0x004E71A0u); }
PORT(0045f2b0) { allow_if_held(0x004E7210u); }
PORT(0045f200) { if (long_ago(0, 63)) allow_if_held(0x004E71E8u); }
PORT(0045f2c0) { if (long_ago(2, 63)) allow_if_held(0x004E7230u); }
PORT(0045f170) {                               /* low punch and block at the same time */
    int first = AR6 == fighter_1;
    R2 = frames_passed;
    int32_t punch = (int32_t)((first ? low_punch_pressed_1 : low_punch_pressed_2) - R2);
    int32_t block = (int32_t)((first ? block_pressed_1 : block_pressed_2) - R2);
    R0 = (uint32_t)(punch < 0 ? -punch : punch);
    R1 = (uint32_t)(block < 0 ? -block : block);
    if ((int32_t)R0 > 4 || (int32_t)R1 > 4) allow(0);
    else allow_if_held(0x004E71C8u);
}

PORT(0045e760) {                              /* far away, and the opponent is not at the edge */
    F0 = apart;
    if (1.3_f > F0 || (int32_t)frames_since(17) <= 79) {
        allow(0);
        return;
    }
    test_opponent_at_edge();
    if (FLAGS & CARRY) allow(0);
    else if (!not_while(542)) allow(1);
}

/* High up. Heights are negative. */
static void high(ref fighter) {
    F0 = OBJECT(fighter)->position.y;
    allow(!(F0 > -2.2_f));
}
static void both_high_and_near(void) {
    high(AR0 = fighter_1);
    if (!(FLAGS & CARRY)) return;
    high(AR0 = fighter_2);
    if (!(FLAGS & CARRY)) return;
    AR0 = fighter_1;
    AR1 = fighter_2;
    const struct vector *a = &OBJECT(AR0)->position, *b = &OBJECT(AR1)->position;
    F0 = a->x - b->x;
    fixed y = a->y - b->y, z = a->z - b->z;
    F0 = F0 * F0;
    F1 = F0 + y * y;
    F2 = F1 + z * z;
    allow(!(F2 > 2.0_f));
}
PORT(0045ef40) { high(AR0); }
PORT(0045edd0) { both_high_and_near(); }
PORT(0045edc0) { both_high_and_near(); }
PORT(0045ef00) {
    F0 = OBJECT(AR6)->position.y;
    if (F0 > -1.8_f) allow(0);
    else few_blows(4);
}
PORT(0045ef70) { F0 = OBJECT(AR6)->fall; allow(F0 != 0.0_f); }

PORT(0045efa0) {
    AR3 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    R2 = VIEW(struct process, AR3)->weapon;
    if (!R2) {
        R2 = OBJECT(AR6)->state;
        if (R2 & 2) {
            allow(0);
            return;
        }
    }
    allow(1);
}
PORT(0045e6f0) { R0 = round_winner; allow(!R0); }

/* The round is won, the loser stands there dizzy, and he is near enough. */
void may_finish(void) {
    R0 = round_winner;
    if (!R0) {
        allow(0);
        return;
    }
    R0 = struck;
    if (struck || !GLOBAL(int8_t, 0x004F160Cu)) {
        allow(0);
        return;
    }
    find_winner();
    if (AR6 != AR2) {
        allow(0);
        return;
    }
    AR0 = VIEW(struct process, AR3)->opponent_process;
    AR0 = VIEW(struct process, AR0)->routine;
    AR1 = DIZZY;
    allow(AR0 == DIZZY);
}
PORT(0045e630) { may_finish(); }
static void near_to_finish(void) {
    F0 = apart;
    if (F0 > 1.0_f) allow(0);
    else may_finish();
}
static void only_in_arena(int32_t which) {
    R0 = (uint32_t)the_arena;
    if (the_arena == which) near_to_finish();
    else allow(0);
}
PORT(0045e5c0) { near_to_finish(); }
PORT(0045e5f0) { only_in_arena(8); }
PORT(0045e540) { only_in_arena(0); }

/* What goes with a character's buttons for a finishing move asks one of these: how far away the loser stands, and mostly what
 * else is held down. */
static void further_to_finish(fixed least) {
    F0 = apart;
    if (F0 < least || F0 > 3.0_f) allow(0);
    else may_finish();
}
PORT(0045e500) { further_to_finish(1.0_f); }
PORT(0045e580) { further_to_finish(1.8_f); }
#define finishing_is_easy GLOBAL(uint32_t, 0x00541A00u)        /* the cheat */
static void and_held(uint32_t list) {              /* carry: so far it is right */
    if (LEAVE || !(FLAGS & CARRY)) return;
    any_buttons_do = finishing_is_easy;
    allow_if_held(list);
    any_buttons_do = 0;
}
static void near_and_held(uint32_t list) {
    near_to_finish();
    and_held(list);
}
PORT(0045e270) {
    near_to_finish();
    if (!LEAVE && FLAGS & CARRY) allow_if_held(0x004E70A0u);
}
PORT(0045e2a0) { near_and_held(0x004E70C0u); }
PORT(0045e2f0) { near_and_held(0x004E70E0u); }
PORT(0045e3b0) { near_and_held(0x004E7100u); }
PORT(0045e4b0) { near_and_held(0x004E7160u); }
PORT(0045e460) {
    further_to_finish(1.8_f);
    and_held(0x004E7140u);
}
PORT(0045e400) {                                   /* the fourteenth time it is asked, all of them held */
    further_to_finish(1.8_f);
    if (LEAVE || !(FLAGS & CARRY)) return;
    only_these_held(0x004E7120u);
    if (!(FLAGS & CARRY)) return;
    GLOBAL(uint32_t, 0x00538678u) = R0 = GLOBAL(uint32_t, 0x00538678u) + 1;
    allow(R0 == 14);
}
static void near_and_low_kick_held(void) {         /* for four seconds */
    near_to_finish();
    if (LEAVE || !(FLAGS & CARRY)) return;
    R0 = AR6 == fighter_1 ? low_kick_pressed_1 : low_kick_pressed_2;
    R1 = frames_passed - R0;
    allow((int32_t)R1 > 239);
}
PORT(0045e200) { near_and_low_kick_held(); }
PORT(0045e340) { near_and_low_kick_held(); }

/* ---- a weapon on the ground ----------------------------------------------------------------------------------- */

/* One that lies still within a step of him: AR0, and carry. */
enum { WEAPONS = 96, WEAPONS_END = 111 };         /* their kinds */
void find_weapon(void) {
    AR0 = first_in_world;
    for (;;) {
        const struct object *o = VIEW(struct object, AR0);
        R1 = o->kind;
        if ((int32_t)R1 >= WEAPONS && (int32_t)R1 <= WEAPONS_END) {
            F0 = o->velocity.x;
            if (F0 != 0.0_f) break;
            F0 = o->velocity.y;
            if (F0 != 0.0_f) break;
            F0 = o->velocity.z;
            if (F0 != 0.0_f) break;
            const struct vector *me = &VIEW(struct object, AR6)->position;
            fixed x = me->x - o->position.x, z = me->z - o->position.z;
            F0 = o->position.z;
            F2 = z * z;
            F1 = F2 + x * x;
            if (!(F1 > 1.0_f)) {
                set_flag(CARRY, 1);
                return;
            }
        }
        AR0 = o->shown.previous;
        set_flag(ZERO, !AR0);
        if (!AR0) break;
    }
    set_flag(CARRY, 0);
}
PORT(0045f940) { find_weapon(); }

/* He takes it up. */
void take_weapon(void) {
    R0 = 10;
    take_into_hand();
    if (LEAVE) return;
    play_from_list(SOUNDS_2, AR6 == fighter_1 ? 38 : 39);
}
PORT(0046a1d0) { take_weapon(); }
PORT(0045f010) {                           /* he ducks, and has none yet */
    AR3 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    AR1 = fighter_1;
    const struct process *p = VIEW(struct process, AR3);
    R1 = p->doing;
    if (R1 != 0x2001 || (R1 = p->weapon)) {
        allow(0);
        return;
    }
    find_weapon();
    if (!(FLAGS & CARRY)) return;
    stack_push(AR7);
    AR7 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    take_weapon();
    if (LEAVE) return;
    AR7 = stack_pop();
    allow(1);
}

/* ---- the stick and the buttons ------------------------------------------------------------------------------------ */

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8 };
uint32_t stick(void) {                      /* those of fighter AR6: R0, with the punches and kicks */
    R0 = nobody_plays;
    if (R0) return R0 = 0;
    R0 = ~input_1;
    R1 = OBJECT(AR6)->kind;
    if (R1 != 1) R0 >>= 8;
    return R0;
}
PORT(00460d70) { stick(); }

/* A routine for each way the stick can be held, or 0. The computer has none. */
void by_stick(uint32_t list) {
    if (!is_human(AR6)) return;
    AR0 = REF(list);
    stick();
    R0 &= 15;
    AR3 = *VIEW(uint32_t, AR0 + R0);
    if (AR3) port_call(AR3);
}
PORT(00460e30) { by_stick(c->argument[0]); }

/* Zero is clear if he holds run. */
static void test_run(void) {
    AR0 = fighter_1;
    R1 = AR6 == AR0 ? 4 : 64;
    R0 = ~input_2;
    set_flag(CARRY, 0);
    set_flag(ZERO, !(R1 & R0));
}
PORT(00460ea0) { test_run(); }

/* Does he go on running? Carry says so: the meter is not empty, and the stick is held the way he runs. */
static void test_running(void) {
    AR2 = of_player(0x00540910u);
    set_flag(CARRY, 0);
    F0 = *VIEW(fixed, AR2);
    if (F0 == 0.0_f) return;
    AR1 = 0x0048EDD0u;                             /* the routines for the two ways */
    R0 = SELF->otherwise;
    AR0 = R0 ? 0x0048ED60u : 0x0048EDD0u;
    if (R0) test_right_held();
    else test_left_held();
}
PORT(00460f10) { test_running(); }

/* The original has two sets of tables for how a fighter looks: with a weapon, he holds it. */

/* ---- standing -------------------------------------------------------------------------------------------------------- */

#define STAND 0x0045FAB0u
void sway(void) {                           /* his own way to stand, which goes on by itself */
    OBJECT(AR6)->animation = own_animations();
    AR0 = AR6;
    object_start(AR6);
}
PORT(00461210) { sway(); }

static void wait_for_players(void) {
    if (step_now()) {
        step_now();
    }
    R4 = 0;
    process_sleep(40, 0x00460DC0u, 1);
}
PORT(00460dc0) { wait_for_players(); }

static void block(void);
static void duck(void);
static void walk_right(void);
static void walk_left(void);
static void jump_up(void);
void jump_right(void);
void jump_left(void);

/* He keeps facing the opponent, unless that one is just passing him. */
static void face_unless_passing(void) {
    opponent_doing();
    if (R0 != 0x1010 && R0 != 0x1011 && R0 != 0x400) keep_facing();
}
PORT(00460900) { face_unless_passing(); }

static void stand(void) {
    if (!step_now()) {
        if (round_is_over()) return;
        R1 = nobody_plays;
        if (R1) wait_for_players();
        else process_sleep(1, STAND, 1);
        return;
    }
    if (!is_human(AR6)) {
        next_move();
        return;
    }
    test_block_held();
    if (FLAGS & CARRY) {
        block();
        return;
    }
    uint32_t held = stick();
    R1 = held & (RIGHT | UP);
    if (R1 == (RIGHT | UP)) { jump_right(); return; }
    R1 = held & (LEFT | UP);
    if (R1 == (LEFT | UP)) { jump_left(); return; }
    R1 = held & UP;
    if (R1) { jump_up(); return; }
    R1 = held & RIGHT;
    if (R1) { walk_right(); return; }
    R1 = held & LEFT;
    if (R1) { walk_left(); return; }
    if (held & DOWN) { duck(); return; }
    F0 = 0.0_f;
    OBJECT(AR6)->velocity = vector{0, 0, 0};
    face_unless_passing();
    if (!LEAVE) stand();
}
PORT(0045fab0) { stand(); }
void stand_anew(void) {
    R0 = 0;
    OBJECT(AR6)->frame = 0;
    sway();
    stand();
}
PORT(0045fa80) { stand_anew(); }

/* ---- ducking ----------------------------------------------------------------------------------------------------------- */

#define DUCKED 0x0045FD20u
#define DUCK_MOVES REF(0x004E8058u)                     /* the moves he has there */
static void block_low(void);

void show_ducked(void) { animation_for(0x00540900u); animation_run(); }
PORT(00460460) { show_ducked(); }

/* He turns round without getting up. */
static void turn_ducked(void) {
    if (!step_now()) {
        AR5 = OBJECT(AR6)->animation;
        AR1 = REF(0x004FE948u);
        process_call(play_new, 0x0045FEA0u, 1);
        return;
    }
    show_last_of(REF(0x004FEBE8u));
    face_opponent();
    animation_for(0x005408E0u);
    animation_run();
    OBJECT(AR6)->animation = AR5;
    process_return();
}
PORT(0045fea0) { turn_ducked(); }

static void get_up(void) { R0 = 1; stack_push(NEXT_MOVE); go_through(1); }

static void ducked(void) {
    switch (step_now()) {
    case 0:
        state_clear(1);
        AR0 = DUCK_MOVES;
        set_moves();
        show_ducked();
        process_sleep(1, DUCKED, 1);
        return;
    case 1:
        if (round_is_over()) return;
        test_block_held();
        if (FLAGS & CARRY) {
            block_low();
            return;
        }
        if (!looks_at_opponent()) {
            process_call(turn_ducked, DUCKED, 2);
            return;
        }
    }
    test_down_held();
    if (FLAGS & CARRY) {
        process_sleep(1, DUCKED, 1);
        return;
    }
    state_set(1);
    get_up();
}
PORT(0045fd20) { ducked(); }
void ducked_at_once(void) {
    fighter_free();
    if (LEAVE) return;
    R0 = SELF->doing = 0x2001;
    show_last_of(REF(0x004FEBE8u));
    ducked();
}
PORT(0045fc90) { ducked_at_once(); }
static void duck(void) {
    process_forget_callers();
    stack_push(DUCKED);
    go_through(0);
}
PORT(0045fce0) { duck(); }

/* ---- blocking ------------------------------------------------------------------------------------------------------------- */

/* The arms come down again. */
static void unblock_low(void) {
    if (step_now()) {
        ducked_at_once();
        return;
    }
    R0 = SELF->doing = 0x2001;
    animation_for(0x005408F0u);
    process_call(play_new_back, 0x00460180u, 1);
}
PORT(00460180) { unblock_low(); }

#define BLOCKING_LOW 0x0045FFF0u
void blocking_low(void) {
    switch (step_now()) {
    case 0:
        fighter_free();
        if (LEAVE) return;
        R0 = SELF->doing = 0x2002;
        no_moves();
        animation_for(0x005408E8u);
        animation_run();
        process_sleep(1, BLOCKING_LOW, 1);
        return;
    case 1:
        if (round_is_over()) return;
        if (!looks_at_opponent()) {
            process_call(turn_ducked, BLOCKING_LOW, 2);
            return;
        }
    }
    test_block_held();
    if (!(FLAGS & CARRY)) {
        unblock_low();
        return;
    }
    test_down_held();
    if (FLAGS & CARRY) {
        process_sleep(1, BLOCKING_LOW, 1);
        return;
    }
    get_up();
}
PORT(0045fff0) { blocking_low(); }
static void block_low(void) {
    no_moves();
    stack_push(BLOCKING_LOW);
    go_through(9);
}
PORT(0045ffb0) { block_low(); }

void show_block(void) {
    animation_for(0x005408F8u);
    OBJECT(AR6)->animation = AR1;
    R0 = 0;
    OBJECT(AR6)->frame = 0;
    object_start(AR6);
}
PORT(00460410) { show_block(); }

/* While he goes back to standing, the stick already counts. */
PORT(00460480) {
    if (!is_human(AR6)) return;
    AR3 = REF(0x004E8000u);
    stick();
    R0 &= 15;
    AR3 = *VIEW(uint32_t, AR3 + R0);
    port_go_on(AR3);
}
void lower_block(void) {
    F6 = F7 = 0.2_f;
    AR5 = 0x00460480u;
    blend_into_stand();
}
PORT(004603f0) { lower_block(); }

#define BLOCKING 0x004602A0u
static void blocking(void) {
    switch (step_now()) {
    case 0:
        fighter_free();
        if (LEAVE) return;
        no_moves();
        show_block();
        process_sleep(1, BLOCKING, 1);
        return;
    case 1:
        if (round_is_over()) return;
        test_block_held();
        if (!(FLAGS & CARRY)) {
            fighter_free();
            if (!LEAVE) process_call(lower_block, BLOCKING, 2);
            return;
        }
        test_down_held();
        if (FLAGS & CARRY) {
            duck();
            return;
        }
        face_unless_passing();
        if (!LEAVE) process_sleep(1, BLOCKING, 1);
        return;
    default:
        next_move();
    }
}
PORT(004602a0) { blocking(); }
static void block(void) {
    fighter_stop(AR6);
    no_moves();
    stack_push(BLOCKING);
    go_through(12);
}
PORT(00460250) { block(); }
PORT(00460240) { block(); }

/* ---- jumping ---------------------------------------------------------------------------------------------------------------- */

static void jump(uint32_t state) {      /* 3 is towards the opponent, and 4 away from him */
    process_forget_callers();
    stack_push(NEXT_MOVE);
    go_through(state);
}
void jump_right(void) { jump(opponent_on_right() ? 3 : 4); }
void jump_left(void) { jump(opponent_on_right() ? 4 : 3); }
PORT(00460cf0) { jump(3); }
PORT(00460d30) { jump(4); }
PORT(00460c90) { jump_right(); }
PORT(00460cc0) { jump_left(); }
static void jump_up(void) {
    process_forget_callers();
    if (round_is_over()) return;
    stack_push(MOVE_OVER);
    go_through(2);
}
PORT(00460c50) { jump_up(); }

/* ---- walking and running -------------------------------------------------------------------------------------------------------- */

static void walk_at(fixed speed) { go_right(F0 = speed); walks(); }
PORT(004605a0) { walk_at(F0); }
static void begin_run(int right);

static void walking(int right, uint32_t routine) {
    if (!step_now()) {
        walk_at(right ? 0.06_f : -0.06_f);
        process_sleep(1, routine, 1);
        return;
    }
    if (round_is_over()) {
        return;
    }
    test_block_held();
    if (FLAGS & CARRY) {
        block();
        return;
    }
    if (opponent_on_right() == right) {            /* he can only run at the opponent */
        R0 = SELF->otherwise = (uint32_t)right;
        test_run();
        if (!(FLAGS & ZERO)) test_running();
        if (FLAGS & CARRY) {
            begin_run(right);
            return;
        }
    }
    uint32_t held = stick();
    R1 = held & (RIGHT | UP);
    if (R1 == (RIGHT | UP)) { jump_right(); return; }
    R1 = held & (LEFT | UP);
    if (R1 == (LEFT | UP)) { jump_left(); return; }
    face_unless_passing();
    if (LEAVE) return;
    test_down_held();
    if (FLAGS & CARRY) {
        duck();
        return;
    }
    if (right) test_right_held();
    else test_left_held();
    if (FLAGS & CARRY) {
        process_sleep(1, routine, 1);
        return;
    }
    AR0 = AR6;
    object_stop(AR0);
    stand_anew();
}
static void walk_right(void) { walking(1, 0x004605C0u); }
static void walk_left(void) { walking(0, 0x00460760u); }
PORT(004605c0) { walk_right(); }
PORT(00460760) { walk_left(); }

static void run_sound(void) { play_random_step(); if (!LEAVE) R5 = 13; }
PORT(00461250) { run_sound(); }
static void use_run(fixed share) { F0 = share; R1 = 40; empty_run_meter(); }

/* Two steps to begin with, and then on in a routine. The stick may end it at any time. */
#define STICK_AT_START 0x004E7FC0u
static void running_start(void) {
    by_stick(STICK_AT_START);
    if (LEAVE) return;
    stack_push(0x00460C30u);
    show_one_new();
}
PORT(00460bf0) { running_start(); }
PORT(00460c30) {
    if (FLAGS & ZERO) process_return();
    else running_start();
}
static void start_with(ref animation, uint32_t then) {
    AR0 = AR6;
    object_stop(AR0);
    AR5 = animation;
    struct process *self = SELF;
    AR0 = self->stack;
    *EDIT(uint32_t, AR0) = then;
    self->stack = ++AR0;
    OBJECT(AR6)->animation = AR5;
    R0 = 0;
    OBJECT(AR6)->frame = 0;
    running_start();
}
PORT(00460b50) {
    const uint32_t *with = VIEW(uint32_t, REF(c->argument[0]));
    AR4 = REF(c->argument[0]) + 1;
    start_with(with[0], with[1]);
}

#define RUNNING 0x00460A40u
static void begin_run(int right) {
    R0 = SELF->otherwise = (uint32_t)right;
    go_towards(F0 = 0.13_f);
    run_sound();
    use_run(0.02_f);
    start_with(REF(0x004FEC48u), RUNNING);
}
PORT(004609d0) { begin_run((int)R0); }
PORT(004609b0) { begin_run(0); }
PORT(004609c0) { begin_run(1); }
PORT(00460a40) {
    if (!step_now()) {
        AR1 = REF(0x004FEBD0u);
        animation_run();
        R0 = 11;
        OBJECT(AR6)->frame = 11;
        R5 = 1;
        process_sleep(1, RUNNING, 1);
        return;
    }
    by_stick(0x004E7F80u);
    if (LEAVE) return;
    test_running();
    if (FLAGS & CARRY) {
        use_run(0.02_f);
        if (F1 > 0.0_f) {
            if (!--R5) {
                run_sound();
                if (LEAVE) return;
            }
            process_sleep(1, RUNNING, 1);
            return;
        }
    }
    stand_anew();
}

/* The stick while something else goes on: he drops that, and whoever called it. */
PORT(004604e0) { process_forget_callers(); jump_up(); }
PORT(00460500) { process_forget_callers(); duck(); }
PORT(00460520) { process_forget_callers(); walk_left(); }
PORT(00460540) { process_forget_callers(); jump_left(); }
PORT(00460560) { process_forget_callers(); walk_right(); }
PORT(00460580) { process_forget_callers(); jump_right(); }

/* ---- the plain moves of the buttons ---------------------------------------------------------------------------------------------- */

static void plain(uint32_t state) { R0 = state; go_into(state); }
void high_punch(void) {
    R1 = 11;
    test_opponent_open();
    if (!(FLAGS & CARRY)) {
        F0 = apart;
        if (!(F0 > 0.8_f)) R1 = 9;
        opponent_in_air();
        if (FLAGS & CARRY) R1 = 11;
    }
    plain(R1);
}
PORT(00460f90) { high_punch(); }
PORT(00461000) { plain(8); }
void low_kick(void) {                         /* with the stick held back a sweep */
    R1 = 4;
    holds_back();
    R1 = FLAGS & CARRY ? 6 : 4;
    plain(R1);
}
PORT(00461010) { low_kick(); }
void high_kick(void) {                        /* and a roundhouse */
    holds_back();
    if (FLAGS & CARRY) {
        plain(7);
        return;
    }
    F0 = apart;
    if (!(F0 > 0.8_f)) {
        opponent_in_air();
        if (!(FLAGS & CARRY)) {
            opponent_doing();
            if (R0 != 0x4005 && R0 != 0x4001) {
                plain(12);
                return;
            }
        }
    }
    plain(5);
}
PORT(00461080) { high_kick(); }

/* And of a fighter who ducks: he is ducked again afterwards, but for the uppercut. */
PORT(00461110) { plain(1); }
static void ducked_move(uint32_t state) { stack_push(0x0045FC90u); go_through(state); }
PORT(00461120) {
    AR0 = SELF->weapon;
    if (AR0) {
        R0 = *VIEW(uint32_t, AR0);
        if (R0 == 96) {
            R4 = 0x40019;
            do_move();
            return;
        }
    }
    ducked_move(8);
}
PORT(00461180) { ducked_move(9); }
PORT(004611b0) { ducked_move(6); }
PORT(004611e0) { ducked_move(7); }

#ifdef OMK4_APART
/* ==== the six who are only in Gold (roster.h) ======================================================================== */

PORT(000e4860) { allow((int32_t)others_blows() <= 4); }
PORT(000e48c0) { allow((int32_t)others_blows() <= 3); }
PORT(000e3a60) { if (long_ago(21, 31)) few_blows(4); }
PORT(000e3b60) { allow_if_held(golds(0x8C323B58)); }
PORT(000e3ac0) { /* high punch, held for one */
    if (not_while(792)) return;
    R0 = AR6 == fighter_1 ? GLOBAL(uint32_t, 0x0053FDA4u) : GLOBAL(uint32_t, 0x0053FDC0u);         /* (buttons.cpp) */
    R1 = frames_passed - R0;
    allow((int32_t)R1 > 59);
}
#endif
