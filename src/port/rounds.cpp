/* The course of a match: its fighters are made, one round follows the other, and what comes when it is over.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "game.h"
#include "lost.h"
#include "roster.h"

#define CONTROLLER_REMOVED 0x004A42B0u             /* a process that looks whether both still have one */
#define NEXT_OF_PAIR       0x004694B0u             /* his partner takes over (own_moves.cpp) */

/* A word goes on the running process's own stack. */
static void keep(uint32_t value) {
    AR0 = SELF->stack;
    *EDIT(uint32_t, AR0) = value;
    SELF->stack = ++AR0;
}

enum {                                             /* routines that processes go on in */
    MATCH = 0x00420300u, AFTER_ROUND = 0x00421380u, WAITS_FOR_END = 0x00421D40u, WAITS_A_FRAME = 0x00421EF0u,
    WAITS_LONGER = 0x00421F30u, CLOCK_RUNS = 0x00421B00u, TIME_IS_UP = 0x004218B0u, NEXT_ARENA = 0x004200D0u,
    BEFORE_MATCH = 0x004201A0u, SECOND_STANDS = 0x00423620u, WORDS_FOR_WINNER = 0x004221F0u,
};
#define clock_left    GLOBAL(int32_t, 0x00538698u)

/* ---- the fighters are made -------------------------------------------------------------------------------------- */

/* A new body for place R1: character R0 in costume R2. */
void body_for_place(void) {
    R4 = reads_disc;
    if (R4) {
        uint32_t costume = R2, character = R0;
        textures_read();
        if (LEAVE) return;
        R0 = character;
        R2 = costume;
    }
    body_make();
}
PORT(004231e0) { body_for_place(); }
void body_read_and_made(void) {
    uint32_t costume = R2, character = R0;
    textures_read();
    if (LEAVE) return;
    R0 = character;
    R2 = costume;
    body_make();
}
PORT(00423260) { body_read_and_made(); }

/* One of the four that a match may have: where he stands, which way he looks and what lights him. */
enum { IN_FRONT = 0x1C0000 };                      /* flags of an object: the fighters are drawn in a way of their own (guess) */
static int read_and_make(uint32_t place, const uint32_t &character, const uint32_t &look) {     /* both are looked at again after the reading */
    R0 = character;
    R1 = place;
    body_read();
    if (LEAVE) return 0;
    R0 = character;
    R1 = place;
    R2 = look;
    body_for_place();
    return !LEAVE;
}
PORT(00422e10) {
    if (!read_and_make(0, character_1, look_1)) return;
    fighter_1 = AR6;
    struct object *he = OBJECT(AR6);
    he->kind = 1;
    he->flags |= IN_FRONT;
    he->position.x = -1.3_f;
    he->position.z = 0.0_f;
    he->light = R0 = light_1;
}
PORT(00422ee0) {
    if (!read_and_make(1, character_2, look_2)) return;
    fighter_2 = AR6;
    struct object *he = OBJECT(AR6);
    he->kind = 2;
    he->position.x = 1.3_f;
    he->position.z = 0.0_f;
    he->flags |= IN_FRONT | (uint32_t)MIRRORED;
    he->light = R0 = light_2;
}

/* Where the second one of a pair waits: behind his partner. */
static void second_waits(void) {
    AR0 = REF(0x004DCD70u);
    AR1 = REF(0x004DCD80u);
    if (plays_in_pairs()) AR0 = AR1;
    struct object *he = OBJECT(AR6);
    R0 = 2 * he->kind - 2;
    AR0 = AR0 + R0;
    he->position.x = VIEW(fixed, AR0)[0];
    he->position.z = VIEW(fixed, AR0)[1];
    he->angles.y = 4.71_f;
}
PORT(004237c0) { second_waits(); }
PORT(00422fb0) {
    if (!read_and_make(2, alternate_1, look_3)) return;
    ref ar0 = AR0;
    AR0 = AR6;
    object_unseen();
    AR0 = ar0;
    partner_1 = AR6;
    OBJECT(AR6)->kind = R0 = 3;
    OBJECT(AR6)->flags |= IN_FRONT;
    second_waits();
    OBJECT(AR6)->light = R0 = light_1;
}
PORT(004230a0) {
    if (!read_and_make(3, alternate_2, look_4)) return;
    ref ar0 = AR0;
    AR0 = AR6;
    object_unseen();
    AR0 = ar0;
    partner_2 = AR6;
    OBJECT(AR6)->kind = R0 = 4;
    second_waits();
    OBJECT(AR6)->flags |= IN_FRONT | (uint32_t)MIRRORED;
    OBJECT(AR6)->light = R0 = light_2;
}
PORT(004231a0) {
    process_start(0x004234E0u, 3);
    partner_1_process = AR0;
    process_start(0x00423560u, 4);
    partner_2_process = AR0;
}

static void arena_read(void);                      /* R0 */
/* Weapons that lie in the arena from the start: at AR5 there are a height, and for each a model, its kind and its place,
 * up to a -1. */
static void stands_there(void) {
    AR1 = *VIEW(uint32_t, AR5);
    AR5++;
    R2 = *VIEW(uint32_t, AR5);
    AR5++;
    for (;;) {
        R6 = *VIEW(uint32_t, AR5);
        AR5++;
        if (F6 == -1.0_f) return;
        R7 = *VIEW(uint32_t, AR5);
        AR5++;
        uint32_t r2 = R2, r1 = R1, ar1 = AR1;
        R0 = 108;
        port_call(0x00492FF0u);                 /* a weapon with the model AR1 at F6 and F7 */
        if (LEAVE) return;
        AR1 = ar1;
        R1 = r1;
        R2 = r2;
        if (F2 == 0.0_f) {
            continue;
        }
        OBJECT(AR6)->position.y = F2;
    }
}
PORT(00422cd0) { stands_there(); }

/* The first state of each: what his process keeps for him, and that he is as good as new. */
static void begins(void) {
    struct process *self = SELF;
    self->damage = 0.0_f;
    self->blows = 0;
    self->weapon = 0;
    self->on_landing = 0;
    R0 = OBJECT(AR6)->kind;
    if (R0 != 3 && R0 != 4) {
        fighter_free();
        if (LEAVE) return;
    }
    own_animations();
    OBJECT(AR6)->animation = R0;
    OBJECT(AR6)->frame = (int32_t)(R0 = 0);
}
PORT(00423710) { begins(); }
enum { STANDS_READY = 0x1002F };                   /* the number of a state */
static void first_begins(void) {
    begins();
    if (LEAVE) return;
    R0 = kodes;
    if (kodes & KODE_ARMED) {
        arm();
        if (LEAVE) return;
    }
    R4 = STANDS_READY;
    do_move();
}
PORT(004235e0) { first_begins(); }
static void second_begins(void) {
    if (step_now()) {
        port_go_on(0x00471000u);                /* he waits until it is his turn */
        return;
    }
    begins();
    if (LEAVE) return;
    sway();
    process_sleep(30, SECOND_STANDS, 1);
}
PORT(00423620) { second_begins(); }
static void is(ref he, uint32_t character, ref opponent, ref opponent_process, unsigned second) {
    AR6 = he;
    struct process *self = SELF;
    self->character = R0 = character;
    self->opponent = opponent;
    self->opponent_process = opponent_process;
    self->toward_x = second ? REF(0x00533DF0u) : REF(0x00533DF8u);
    self->toward_z = AR0 = self->toward_x + 1;
}
PORT(004233e0) { is(fighter_1, character_1, fighter_2, fighter_2_process, 0); first_begins(); }
PORT(00423460) { is(fighter_2, character_2, fighter_1, fighter_1_process, 1); first_begins(); }
PORT(004234e0) { is(partner_1, alternate_1, partner_2, partner_2_process, 0); second_begins(); }
PORT(00423560) { is(partner_2, alternate_2, partner_1, partner_1_process, 1); second_begins(); }

/* The arena. Goro has his own. */
#define ARENA_RADII REF(0x004DDD48u)
PORT(00423690) {
    if (character_1 == GORO || character_2 == GORO || alternate_1 == GORO || alternate_2 == GORO) {
        the_arena = 0;
        R0 = 0;
        arena_loads();
    }
    R1 = (uint32_t)the_arena;
    AR0 = R1 + ARENA_RADII;
    F1 = *VIEW(fixed, AR0);
#ifdef OMK4_APART
    if (R1 != arena_listed(R1)) F1 = arena_room(R1);
#endif
    arena_radius = F1;
    edge = F1 = arena_radius * arena_radius;
    port_go_on(0x00429B60u);
}

/* ---- pairs ---------------------------------------------------------------------------------------------------------- */

/* The one whose turn it is steps in for his partner, if there are two to fight. */
static void steps_in(ref other, ref other_process, ref he) {
    AR0 = other;
    AR1 = other_process;
    AR6 = he;
    if (!AR0 || !AR1 || !AR6) {
        process_end();
        return;
    }
    glow_add(0x806000);
    glow_from(AR6);
    struct process *self = SELF;
    self->opponent = AR0;
    self->opponent_process = AR1;
    self->damage = 0.0_f;
    self->blows = 0;
    self->weapon = R0 = 0;
    is_hit();
    if (LEAVE) return;
    R4 = 0x1002E;
    do_move();
}
PORT(00421620) { steps_in(fighter_2, fighter_2_process, fighter_1); }
PORT(00421660) { steps_in(fighter_1, fighter_1_process, fighter_2); }
PORT(004216a0) {
    glow_add(0x806000);
    glow_from(AR6);
    struct process *self = SELF;
    self->opponent = AR0;
    self->opponent_process = AR1;
    self->damage = 0.0_f;
    self->blows = 0;
    self->weapon = R0 = 0;
    is_hit();
    if (LEAVE) return;
    R4 = 0x1002E;
    do_move();
}

/* Whoever has lost and his partner: AR0 is his process, AR1 he, and AR6 the partner. Zero is set if he has none. */
static void partner_of_loser(void) {
    F0 = health_1;
    int first = F0 == 0.0_f;
    AR0 = first ? fighter_1_process : fighter_2_process;
    AR1 = first ? fighter_1 : fighter_2;
    AR6 = first ? partner_1 : partner_2;
    set_flag(ZERO, !AR6);
}
PORT(00421c90) { partner_of_loser(); }

/* A round with the kode for explosions is over, or one of a pair is beaten: he, or both, burst to pieces.
 * R4 and R5 are sticky: they say who has exploded already. The arcade's were 0 by then, and the winner was blown off his feet. Here there
 * is something else in them, which reads as if both had exploded, and he stands still. */
static void last_blow_near(void) {
    if (extras.arcade) R4 = R5 = 0;
    R0 = rounds_1;
    if (R0 == rounds_to_win) return;
    R0 = rounds_2;
    if (R0 == rounds_to_win) return;

    R2 = 38;
    AR2 = 0x00421620u;
    F0 = health_1;
    if (F0 == 0.0_f) {
        R4 = 1;
        process_create(AR2);
        if (LEAVE) return;
    }
    AR2 = 0x00421660u;
    F0 = health_2;
    if (F0 == 0.0_f) {
        R5 = 1;
        process_create(AR2);
        if (LEAVE) return;
    }

    AR1 = 0x00421830u;
    if (!!R4 == !!R5) return;
    AR0 = R4 ? fighter_2_process : fighter_1_process;
    R0 = VIEW(struct process, AR0)->doing;
    if (R0 != 0x2012) {
        process_restart();
    }
}
PORT(00421500) { last_blow_near(); }

/* ---- the clock ---------------------------------------------------------------------------------------------------------- */

static void clock_goes_on(void) {
    R5 = 40;
    clock_left = (int32_t)(R0 = (uint32_t)clock_left - 1);
    if ((int32_t)R0 <= 19) {
        play_from_list(SOUNDS_2, 50);
        if (LEAVE) return;
    }
    clock_show();
}
PORT(00421bd0) { clock_goes_on(); }
/* For process_call: until the round has a winner, and R1 is 1, or the time is up, and it is 0. */
static void clock_runs(void) {
    if (!step_now()) {
        SELF->tag = 0x1000;
        clock_left = (int32_t)(R0 = 99);
        R5 = 35;
    } else {
        if (!practising) R5--;
        if (!R5) {
            clock_goes_on();
            if (LEAVE) return;
        }
        uint32_t left = R0;
        if (!left || (R0 = round_winner)) {
            R1 = left != 0;
            process_return();
            return;
        }
    }
    process_sleep(1, CLOCK_RUNS, 1);
}
PORT(00421b00) { clock_runs(); }

/* Neither moves any more: this is where both processes go on then. */
enum { NEITHER_MOVES = 0x004214A0u };
PORT(004214a0) {
    no_moves();
    AR0 = AR6;
    object_stop(AR0);
    clear_hook();
    fighter_stop(AR6);
    state_set(1);
    state_set(4);
    wait_forever();
}

static void goes_on_in(ref process, uint32_t routine) {        /* another process does */
    AR0 = process;
    AR1 = routine;
    process_restart();
}

/* The time is up: whoever has more health left has won, and chance decides if both have the same. For process_call. */
static uint32_t who_has_more(void) {
    F0 = health_1;
    F1 = health_2;
    if (F0 > F1) return 1;
    if (F1 > F0) return 2;
    if (F0 == 1.0_f) return 0;                      /* neither has touched the other */
    random_word();
    return R0 & 1 ? 2 : 1;
}
static void time_is_up(void) {
    uint32_t step = step_now();
    if (step == 0) {
        R2 = 0;
        play_numbered();
        if (LEAVE) return;
        no_blows = R0 = 1;
        goes_on_in(fighter_1_process, NEITHER_MOVES);
        goes_on_in(fighter_2_process, NEITHER_MOVES);
        R0 = 587;
        R1 = 4;
        F3 = 0.0_f;
        F4 = -55.0_f;
        AR1 = REF(0x004D36D8u);                          /* TIME IS UP ! */
        text_make_centred();
        if (LEAVE) return;
        R2 = 72;
        play_numbered();
        if (!LEAVE) process_sleep(16, TIME_IS_UP, 1);
    } else if (step == 1) {
        play_from_list(SOUNDS_2, 45);
        if (!LEAVE) process_sleep(144, TIME_IS_UP, 2);
    } else if (step == 2) {
        object_free_kind(587);
        process_sleep(8, TIME_IS_UP, 3);
    } else {
        uint32_t winner;                                 /* in pairs, whoever is the only one who still has a partner */
        if (plays_in_pairs() && !partner_1 != !partner_2) winner = partner_1 ? 1 : 2;
        else winner = who_has_more();
        if (winner) round_winner = R0 = winner;
        process_return();
    }
}
PORT(004218b0) { time_is_up(); }

/* ---- after a round --------------------------------------------------------------------------------------------------------- */

static void one_more_round(void) {
    find_winner();
    *EDIT(uint32_t, AR1) = ++R0;
    rounds_show();
}
PORT(00422870) { one_more_round(); }

/* Music for the arena: three pieces in a row after the one that is played during the fight. */
#define ARENA_MUSIC REF(0x004DDD18u)
static void piece_of_music(uint32_t which) {
    R0 = arena_listed((uint32_t)the_arena);
    AR0 = R0 + ARENA_MUSIC;
    R2 = *VIEW(uint32_t, AR0) + which;
}
void last_music(void) {
    piece_of_music(3);
    play_numbered();
    if (LEAVE) return;
    uint32_t r0 = R0, r1 = R1, r2 = R2;
    motor_off();
    port_call(0x0048A210u);
    if (LEAVE) return;
    R2 = r2;
    R1 = r1;
    R0 = r0;
    GLOBAL(uint32_t, 0x00538730u) = R0 = 0;
}
PORT(00422100) { last_music(); }
PORT(004221f0) {
    if (!step_now()) {
        process_sleep(40, WORDS_FOR_WINNER, 1);
        return;
    }
    R0 = kodes;
    if (!(kodes & KODE_SILENT)) {
        R0 = finishing_move;
        if (!finishing_move) {
            piece_of_music(2);
            play_numbered();
            if (LEAVE) return;
        }
    }
    process_end();
}
/* FINISH HIM! is announced. */
void announce_finish(void) {
    process_start(0x004573D0u, 41);
    process_start(WORDS_FOR_WINNER, 44);
    set_flag(CARRY, 1);
}
PORT(00422040) { announce_finish(); }
/* May he be finished? Carry is set if so: the match is won, not by time, and it is not Goro. */
static void may_be_finished(void) {
    R0 = (uint32_t)clock_left;
    if (clock_left) {
        find_winner();
        if (R0 == rounds_to_win) {
            AR0 = fighter_1_process;
            if (AR3 == AR0) AR0 = fighter_2_process;
            R0 = VIEW(struct process, AR0)->character;
            if (R0 != GORO) {
                announce_finish();
                return;
            }
        }
    }
    set_flag(CARRY, 0);
}
PORT(00421fd0) { may_be_finished(); }

/* For process_call: as long as the scene goes on that somebody has begun. */
#define SCENE_FRAMES REF(0x004DDC98u)                   /* how many frames each number stands for */
static void waits_longer(void) {
    if (!step_now()) {
        R0 = finishing_move;
        if (finishing_move) {
            R0 = (int32_t)finishing_move - 1 < 0 ? 0 : finishing_move - 1;
            AR0 = R0 + SCENE_FRAMES;
#ifdef OMK4_APART
            if (R0 >= GOLDS_FINISH) AR0 = R0 - GOLDS_FINISH + golds_ref(GOLDS_SCENE_FRAMES);
#endif
            process_sleep(*VIEW(uint32_t, AR0), WAITS_LONGER, 1);
            return;
        }
    } else {
        struck = R0 = 0;
        R5 = 1;
    }
    process_return();
}
PORT(00421f30) { waits_longer(); }
static void waits_a_frame(void) {
    if (!step_now()) process_sleep(1, WAITS_A_FRAME, 1);
    else waits_longer();
}
PORT(00421ef0) { waits_a_frame(); }

/* The winner has a second to begin his fatality and, once he has touched the other one, four more. Then the process goes on
 * in the routine that is on the arcade's stack. */
static void waits_for_end(void) {
    uint32_t step = step_now();
    if (step == 0) {
        AR1 = stack_pop();
        keep(AR1);
        struck = R0 = 0;
        R5 = 60;
        process_call(waits_a_frame, WAITS_FOR_END, 1);
        return;
    }
    if (step == 1) {
        if (--R5) {
            process_call(waits_a_frame, WAITS_FOR_END, 1);
            return;
        }
        R0 = finishing_move;
        if (!finishing_move) {
            struck = 0;
            R5 = 240;
            process_call(waits_a_frame, WAITS_FOR_END, 2);
            return;
        }
    } else {
        R0 = struck;
        if (struck) {
            waits_longer();
            return;
        }
        if (--R5) {
            process_call(waits_a_frame, WAITS_FOR_END, 2);
            return;
        }
    }
    process_return();
}
PORT(00421d40) { waits_for_end(); }

static void match(void);
static void after_round(void) {
    if (!step_now()) {
        no_blows = R0 = 1;
        R0 = kodes;
        if (!(kodes & KODE_SILENT)) {
            last_music();
            if (LEAVE) return;
        }
        process_call(winner_is_said, AFTER_ROUND, 1);
        return;
    }
    find_winner();
    if (R0 == rounds_to_win) {
        after_match();
        return;
    }
    round_number = (int32_t)(R0 = (uint32_t)round_number + 1);
    objects_reset();
    process_kill_others();
    match();
}
PORT(00421380) { after_round(); }

/* ---- the match ----------------------------------------------------------------------------------------------------------------- */

/* When a player has beaten everybody: the loser is let go, and the winner is no longer steered. */
enum { LOSER_AT_END = 0x00421790u, OTHER_AT_END = 0x00421870u, WINNER_AT_END = 0x00421740u };
PORT(00421740) {
    first_human = second_human = R0 = 0;
    port_call(0x0048FA10u);
    state_set(1);
    no_moves();
    wait_forever();
}

static void lets_go(void) {
    process_kill_id(20);
    is_hit();
}
PORT(00421830) { lets_go(); if (!LEAVE) port_go_on(0x00481F20u); }
PORT(00421870) { lets_go(); if (!LEAVE) port_go_on(0x00481EA0u); }
PORT(00421790) {
    goes_on_in(SELF->opponent_process, OTHER_AT_END);
    process_kill_id(67);
    R0 = 113;
    objects_free_kind();
    if (LEAVE) return;
    fighter_stop(AR6);
    clear_hook();
    opponent_calls(0x004DCD68u /* 004914F0 */);
    if (!LEAVE) port_go_on(0x00418170u);
}

/* ---- how it is set up --------------------------------------------------------------------------------------------------------- */

#define kode_arena  GLOBAL(uint32_t, 0x00538758u)          /* the arena a kode has chosen, from 1 on, or 0 */
static int kode_in_force(uint32_t flag) {
    R0 = kodes;
    TESTED = R0 & flag;
    return (R0 & flag) != 0;
}

/* The weapons already lying on the floor have a separate list for each of three arenas. */
static void loose_weapons(void) {
    if (character_1 == GORO || character_2 == GORO || alternate_1 == GORO || alternate_2 == GORO) return;
    if (kode_in_force(KODE_MANY_WEAPONS)) return;

    R1 = (uint32_t)the_arena;
    AR5 = REF(0x004DDC60u);
    if (R1 == 0) {
        stands_there();
        if (LEAVE) return;
    }
    AR5 = REF(0x004DDC28u);
    if (R1 == 1) {
        stands_there();
        if (LEAVE) return;
    }
    AR5 = REF(0x004DDBF0u);
    if (R1 == 3) stands_there();
}

/* For process_call: the arena and everybody in it. */
static void models_let_go(void) { port_go_on(0x004647E0u); }
static void arena_and_everybody(void) {
    if (!step_now()) {
        process_call(models_let_go, 0x004228A0u, 1);
        return;
    }

    R0 = kode_arena;
    if (R0) {
        the_arena = (int32_t)--R0;
        arena_read();
        if (LEAVE) { return; }
    }
    port_call(0x004223D0u);
    if (LEAVE) { return; }
    meat_comes();
    if (plays_in_pairs()) nobody_is_meat();
    if (kode_in_force(KODE_CHANGELINGS)) nobody_is_meat();

    R0 = character_1;
    R1 = character_2;
    lights_init();
    if (LEAVE) { return; }
    camera_begin();
    if (LEAVE) { return; }

    body_loads = 1;
    port_call(0x00422E10u);
    if (LEAVE) return;
    port_call(0x00422EE0u);
    if (LEAVE) return;
    if (plays_in_pairs()) {
        port_call(0x00422FB0u);
        if (LEAVE) return;
    }
    if (plays_in_pairs()) {
        port_call(0x004230A0u);
        if (LEAVE) return;
    }
    body_loads = 0;
    R1 = reads_disc;
    if (R1) {
        R0 = (uint32_t)the_arena;
        arena_read();
        if (LEAVE) return;
    }
    R0 = (uint32_t)the_arena;
    port_call(0x00423690u);
    if (LEAVE) return;
    port_call(0x004232D0u);
    if (LEAVE) return;

    process_start(0x004233E0u, 1);
    fighter_1_process = AR0;
    process_start(0x00423460u, 2);
    fighter_2_process = AR0;
    if (plays_in_pairs()) {
        port_call(0x004231A0u);
        if (LEAVE) return;
    }
    process_start(0x00430420u, 18);
    camera_process = AR0;
    if (!kode_in_force(KODE_NO_RAIN)) {
        R0 = 2;
        R1 = (uint32_t)the_arena;
        if (R1 == 4) {
            port_call(0x0048A180u);
            if (LEAVE) return;
            port_call(0x0048A1B0u);
        }
    }
    loose_weapons();
    if (LEAVE) return;
    port_call(0x004613A0u);
    if (LEAVE) return;
    port_call(0x00461B60u);
    if (LEAVE) return;
    if (!practising && game_phase != 2) {
        port_call(0x004776A0u);
        if (LEAVE) return;
    }
    process_return();
}
PORT(004228a0) { arena_and_everybody(); }

/* Back to the title. */
static void game_over(void) {
    nobody_is_meat();
    port_go_on(0x00401B70u);
}
PORT(004200b0) { game_over(); }
/* If nobody has touched anybody, nobody is playing. */
static int abandoned(void) {
    F0 = health_1;
    if (F0 != 1.0_f) return 0;
    F0 = health_2;
    if (F0 != 1.0_f) return 0;
    first_human = second_human = R0 = 0;
    game_over();
    return 1;
}
PORT(00421c40) { c->result = (uint32_t)abandoned(); }
/* Both begin the last round with a hundredth of their health. */
static void one_blow(void) {
    health_1 = health_2 = 0.01_f;
    rounds_1 = rounds_2 = R0 = rounds_to_win - 1;
}
PORT(00421d10) { one_blow(); }
static void changelings_begin(void) { process_start(0x0048CA90u, 113); }
PORT(00421c30) { changelings_begin(); }

static void words(ref text, fixed y) {
    AR1 = text;
    R0 = 10;
    R1 = 4;
    F3 = 0.0_f;
    F4 = y;
    text_make_centred();
    if (LEAVE) return;
    F0 = 1.0_f;
    OBJECT(AR0)->position.z = F0;
}
static void round_begins(void) {              /* the clock runs from now on */
    R0 = 6;
    picture_set_layer(6);
    fights_go_on = R0 = 1;
    R0 = kodes;
    if (kodes & KODE_CHANGELINGS) changelings_begin();
    R1 = 0;
    R0 = kodes;
    if (kodes & KODE_RED_RAIN) R1 = 1;
    GLOBAL(uint32_t, 0x0053FF80u) = R1;
    R0 = kodes;
    if (kodes & KODE_NO_POWER) one_blow();
    process_call(clock_runs, MATCH, 5);
}
static void after_the_fight(void) {
    plays_in_pairs();
    if (!(FLAGS & CARRY)) {
        R0 = kodes;
        if (kodes & KODE_EXPLOSIVE) {
            last_blow_near();
            if (LEAVE) return;
        }
    }
    if (!is_endurance || is_ultimate) {
        may_be_finished();
        if (FLAGS & CARRY) {
            stack_push(AFTER_ROUND);
            waits_for_end();
            return;
        }
    }
    after_round();
}
/* Somebody has won the round. */
static void round_is_won(void) {
    one_more_round();
    if (LEAVE) return;
    winner_has_one_more();
    if (LEAVE) return;
    both_are_players();
    if (FLAGS & CARRY) {
        find_winner();
        if (R0 == rounds_to_win) {
            int first = AR2 == fighter_1;
            AR0 = first ? REF(0x0053FD68u) : REF(0x0053FD6Cu);
            AR1 = REF(0x0053FD6Cu);
            AR3 = first ? REF(0x00538694u) : REF(0x00536028u);
            AR4 = REF(0x00536028u);
            R0 = *VIEW(uint32_t, AR3);
            if (R0 == 15) *EDIT(uint32_t, AR0) = R0 = 1;       /* he is Meat from now on */
        }
    }
    the_loser = round_winner == 1 ? fighter_1_process : fighter_2_process;
    both_are_players();
    if (!(FLAGS & CARRY)) {
        R1 = rung;
        port_call(0x00463EC0u);
        if (LEAVE) return;
        if (GLOBAL(uint32_t, 0x005416B4u) || (int32_t)R1 >= (int32_t)R0) {
            find_winner();
            if (R0 == rounds_to_win) {
                R0 = AR2 == fighter_1 ? first_human : second_human;
                if (R0 == 1) {                     /* a player has beaten everybody */
                    nobody_is_meat();
                    game_phase = R0 = 10;
                    find_winner();
                    R5 = AR3 == fighter_1_process ? character_1 : character_2;
                    AR0 = fighter_1_process;
                    AR4 = fighter_2_process;
                    if (AR3 == AR0) {
                        AR0 = AR4;
                        AR4 = AR3;
                    }
                    GLOBAL(uint8_t, 0x0054178Cu) = 1;
                    R2 = (uint32_t)-2;
                    play_numbered();
                    goes_on_in(AR0, LOSER_AT_END);
                    goes_on_in(AR4, WINNER_AT_END);
                    models_go(1);
                    process_sleep(540, MATCH, 7);
                    return;
                }
            }
        }
    }
    after_the_fight();
}
#define film_is_on GLOBAL(uint32_t, 0x005416C4u)
static void match(void) {
    struct process *self = SELF;
    switch (step_now()) {
    case 0:
    case 1:
        models_go(4);
        models_for_fight();
        models_read_now();
        scene_clear();
        game_phase = R0 = 0;
        if (in_pairs == 1) {
            R0 = (uint32_t)round_number;
            character_1 = chosen_1;
            character_2 = chosen_2;
            alternate_1 = chosen_other_1;
            alternate_2 = chosen_other_2;
            if (R0 & 1) {
                characters_read(character_1, character_2);
            } else {                               /* they have changed places */
                character_1 = chosen_other_1;
                character_2 = chosen_other_2;
                characters_read(chosen_other_1, chosen_other_2);
                character_1 = chosen_1;
                character_2 = chosen_2;
            }
        } else {
            characters_read(character_1, character_2);
        }
        process_call(arena_and_everybody, MATCH, 2);
        return;
    case 2:
        process_sleep(1, MATCH, 3);
        return;
    case 3:
        R1 = nobody_plays;
        game_phase = R1 ? 6 : 4;
        R0 = kodes;
        if (!(kodes & KODE_SILENT)) {
            arena_music();
            if (LEAVE) return;
        }
        if (!practising) process_start(0x0045C280u, 29);
        process_sleep(150, MATCH, 4);
        return;
    case 4:
        if (practising && GLOBAL(int8_t, 0x004F1238u)) {
            int8_t who = (int8_t)active_player;
            int both = GLOBAL(uint32_t, 0x004F1234u) == 2;
            if (both || who == 1) {
                AR4 = fighter_1_process;
                process_start(0x004AA6E0u, 0);
            }
            if (both || who == 2) {
                AR4 = fighter_2_process;
                process_start(0x004AA6E0u, 0);
            }
        }
        process_start(CONTROLLER_REMOVED, 0x4000);
        round_begins();
        return;
    case 5: {
        if (!R1) {
            process_call(time_is_up, MATCH, 6);
            return;
        }
        if (abandoned()) return;
        if (!plays_in_pairs()) break;
        find_winner();
        R0 = *VIEW(uint32_t, AR1);
        if ((int32_t)R0 >= (int32_t)rounds_to_win - 1) {
            partner_of_loser();
            if (FLAGS & ZERO) break;
        }
        R4 = R5 = 0;
        last_blow_near();
        if (LEAVE) return;
        partner_of_loser();
        if (FLAGS & ZERO) break;
        partner_of_loser();                        /* he steps in, where the other one lies */
        R6 = EDIT(uint32_t, AR1)[0x54 / 4];
        R7 = EDIT(uint32_t, AR1)[0x5C / 4];
        goes_on_in(AR0, NEXT_OF_PAIR);
        struct process *his = EDIT(struct process, AR0);
        his->ar5 = AR6;
        his->doing = 0x2012;
        his->spare[3] = R6;
        his->spare[4] = R7;
        F1 = 1.0_f;
        AR0 = REF(0x0053865Cu);
        AR1 = REF(0x00535EACu);
        if (health_1 != 0.0_f) AR0 = AR1;
        *EDIT(fixed, AR0) = 1.0_f;
        round_winner = fights_go_on = 0;
        round_begins();
        return;
    }
    case 6:
        if (abandoned()) return;
        break;
    case 7:
        process_sleep(60, MATCH, 8);
        return;
    case 8:                                        /* the champion's end */
        keep(R5);
        scene_clear();
        R0 = 0;
        scene_is_plain();
        port_call(0x00464820u);
        process_sleep(2, MATCH, 9);
        return;
    case 9:
        R2 = 62;
        play_numbered();
        if (LEAVE) return;
        first_human = second_human = R0 = 0;
        port_call(0x00403B10u);
        if (LEAVE) return;
        static const struct { ref text; fixed y; } lines[] = {
            {REF(0x004DCDA0u), -70.0_f}, {REF(0x004DCDC0u), -20.0_f}, {REF(0x004DCDD8u), 10.0_f}, {REF(0x004DCDE8u), 40.0_f}};
        for (unsigned i = 0; i < 4; i++) {
            words(lines[i].text, lines[i].y);
            if (LEAVE) return;
        }
        port_call(0x004A98A0u);
        process_sleep(720, MATCH, 10);
        return;
    case 10:
        R1 = 4;
        process_call(screen_gets_dark, MATCH, 11);
        return;
    case 11:
        models_go(9);
        nobody_is_meat();
        for (uint32_t group = 2; group <= 7; group++) models_go(group);
        scene_clear();
        AR0 = self->stack - 1;
        R4 = *VIEW(uint32_t, AR0);
        self->stack = AR0;
        notes_height = 1;
        film_is_on = 1;
        port_call_with(0x004AB200u, R4);           /* what the film needs is read (guess) */
        process_call(film_of_end, MATCH, 12);
        return;
    case 12: {
        film_is_on = 0;
        models_go(8);
        int first = round_winner == 1;
        R0 = first ? streak_1 : streak_2;
        is_among_best();
        if (FLAGS & CARRY && !is_endurance) {
            if (first) first_human = 1, streak_1++;
            else second_human = 1, streak_2++;
            R2 = !first;
            process_call(enters_initials, MATCH, first ? 13 : 14);
            return;
        }
        goto to_credits;
    }
    case 13:
        first_human = 0;
        goto to_credits;
    case 14:
        second_human = 0;
    to_credits:
        game_phase = 2;
        scene_number = 1;
        REGISTER(0x0053FE40u) = 1;
        process_call(credits, MATCH, 15);
        return;
    case 15:
        process_call(more_credits, MATCH, 16);
        return;
    case 16:
        REGISTER(0x0053FE40u) = 0;
        process_call(names_pass, MATCH, 17);
        return;
    case 17:
    case 18:
        R0 = first_human;
        if (!first_human) R0 = second_human;
        if (R0) {
            if (first_human) R0 = streak_1, R2 = 0;
            R1 = second_human;
            if (R1) R0 = streak_2, R2 = 1;
            is_among_best();
            if (FLAGS & CARRY) {
                R0 = R2;
                process_call(enters_initials, MATCH, 19);
                return;
            }
        }
        game_over();
        return;
    default:
        game_over();
        return;
    }
    round_is_won();
}
PORT(00420300) { match(); }

/* ---- before it ------------------------------------------------------------------------------------------------------------------- */

void characters_chosen(void);

/* For each arena 16 words: the models it is made of are the first two. */
void arena_words(void) {                           /* those of arena R0; behind the last one is a -1, and then it is the first */
#ifdef OMK4_APART
    if (R0 != arena_listed(R0)) {
        AR5 = lost_arena(R0);
        R0 = *VIEW(uint32_t, AR5);
        return;
    }
#endif
    skull_models(R0);
    int32_t at = (int32_t)(R0 << 4);
    AR5 = REF(ARENA_RECORDS);
    for (;;) {
        R0 = VIEW(uint32_t, AR5)[at];
        if (!R0) at += 16;
        else if ((int32_t)R0 < 0) at = 0;
        else break;
    }
    AR5 += (uint32_t)at;
}
PORT(00429a30) { arena_words(); }
static void arena_read(void) {
    models_go(7);
    struct pointers kept = POINTERS;
    uint32_t r0 = R0;
    arena_words();
    AR0 = VIEW(uint32_t, AR5)[0];
    model_read();
    if (LEAVE) return;
    AR0 = VIEW(uint32_t, AR5)[1];
    model_read();
    if (LEAVE) return;
    R0 = r0;
    POINTERS = kept;
}
PORT(00429ab0) { arena_read(); }
/* The original has this twice, once with a place where each of the two is noted. */
void arena_loads(void) {
    models_go(7);
    struct pointers kept = POINTERS;
    uint32_t r0 = R0;
    arena_words();
    AR2 = REF(0x00533CE4u);
    AR0 = VIEW(uint32_t, AR5)[0];
    port_call(0x004BC6F0u);
    if (LEAVE) return;
    AR2 = REF(0x00535E60u);
    AR0 = VIEW(uint32_t, AR5)[1];
    port_call(0x004BC6F0u);
    if (LEAVE) return;
    R0 = r0;
    POINTERS = kept;
}
PORT(00429e20) { arena_loads(); }

static void begins_match(void) {
    if (!step_now()) port_call(0x0048A1A0u);       /* the first voice is let go */
    glow_reset();
    choice_is_kept();
    match();
}
PORT(004202c0) { begins_match(); }
static void before_match(void) {
    if (!step_now()) {
        kodes_reset();
        if (has_versus) process_call(versus_if_two, BEFORE_MATCH, 1);
        else process_call(shows_patience, BEFORE_MATCH, 2);
        return;
    }
    models_go(5);
    scene_clear();
    begins_match();
}
PORT(004201a0) { before_match(); }
PORT(004200d0) {
    if (step_now()) {
        before_match();
        return;
    }
    models_go(8);
    arena_next();
    R0 = (uint32_t)the_arena;
    arena_read();
    if (LEAVE) return;
    is_silent = R0 = 0;
    process_call(characters_chosen, NEXT_ARENA, 1);
}
