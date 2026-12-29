/* The two fighters: which one is which, what the players hold down, where the two stand, and how they are moved.
 *
 * Each is an object with a process that runs his moves. The process knows the other one (see struct process), and AR6 and
 * AR7 are the two while it runs. "First" and "second" are the players' sides, not the places on the screen.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- first or second ------------------------------------------------------------------------------------- */

/* One of two words in the program's data: the first is the first player's. */
ref of_player(uint32_t where) {
    AR3 = REF(where);
    return AR0 = VIEW(ref, AR3)[AR6 != fighter_1];
}
PORT(0048e540) { of_player(c->argument[0]); }

/* R0 says who plays a fighter; zero is set for the computer. */
int is_human(ref fighter) {
    if (fighter == fighter_1) {
        R0 = first_human;
    } else {
        R0 = second_human;
    }
    set_flag(ZERO, !R0);
    return R0 != 0;
}
PORT(0048f340) { is_human(AR6); }
PORT(0048f2d0) { is_human(AR0 = SELF->opponent); }
PORT(0048f3b0) { R0 = first_human; set_flag(ZERO, !R0); }

/* ---- what the players hold down ------------------------------------------------------------------------------ */

/* The first player's buttons are the low half and the second's the same 8 bits up. */
enum { DOWN = 2, LEFT = 4, RIGHT = 8, BLOCK = 32, SECOND = 8 };

/* All of them, in R0. The arcade's ports have a 0 for a button that is down. */
static uint32_t buttons(void) {
    return R0 = ~(input_2 << 16 | (input_1 & 0xFFFF));
}
PORT(00490640) { buttons(); }

/* Carry is set if fighter AR6's player holds it. */
static void test_button(uint32_t button) {
    R1 = button;
    R2 = button << SECOND;
    buttons();
    if (AR6 != fighter_1) R1 = R2;
    set_flag(CARRY, (R1 & R0) != 0);
}
void test_right_held(void) { test_button(RIGHT); AR0 = fighter_1; }
void test_left_held(void) { test_button(LEFT); AR0 = fighter_1; }
PORT(0048ed60) { test_right_held(); }
PORT(0048edd0) { test_left_held(); }
void test_block_held(void) {                       /* not by the computer */
    if (is_human(AR6)) test_button(BLOCK);
    else set_flag(CARRY, 0);
}
PORT(0048ece0) { test_block_held(); }
void test_down_held(void) {
    if (!is_human(AR6)) {
        set_flag(CARRY, 0);
        return;
    }
    buttons();
    AR0 = fighter_1;
    R1 = AR6 == AR0 ? DOWN : DOWN << SECOND;
    set_flag(CARRY, (R1 & R0) != 0);
}
PORT(0048eb90) { test_down_held(); }

/* ---- where the other one is ---------------------------------------------------------------------------------- */

/* Carry is set if the opponent is on the right. */
int opponent_on_right(void) {
    AR1 = SELF->opponent;
    F6 = OBJECT(AR1)->position.x;
    F7 = OBJECT(AR6)->position.x;
    if (sides_swapped) {
        fixed x = F6;
        F6 = F7;
        F7 = x;
    }
    int right = !(F7 > F6);
    set_flag(CARRY, right);
    return right;
}
PORT(0048f080) { opponent_on_right(); }

/* Carry is set if the fighter looks at him. A mirrored one looks to the left. */
int looks_at_opponent(void) {
    R0 = OBJECT(AR6)->flags;
    int right = opponent_on_right(), looks = right == !(R0 & MIRRORED);
    set_flag(CARRY, looks);
    return looks;
}
PORT(0048f010) { looks_at_opponent(); }

/* Does the player hold the stick away from the opponent? Not while the fighter may not turn. */
void holds_back(void) {
    R1 = OBJECT(AR6)->state;
    if (R1 & 8) {
        set_flag(CARRY, 0);
        return;
    }
    test_button(opponent_on_right() ? LEFT : RIGHT);
}
PORT(0048ec20) { holds_back(); }
/* And the opponent's player from him? */
void opponent_holds_back(void) { opponent_calls(0x004EF2A0u /* 0048EC20 */); }
PORT(0048ec10) { opponent_holds_back(); }

/* Carry is set if AR0 is in the air, and R6 is how high. R0 is 1 if he is in the ground. */
void test_in_air(ref fighter) {
    const struct object *o = OBJECT(fighter);
    fixed y = o->position.y;
    F7 = o->ground;
    R0 = 0;
    F6 = 0.0_f;
    if (y > F7) {
        R0 = 1;
        set_flag(CARRY, 0);
    } else if (y == F7) {
        set_flag(CARRY, 0);
    } else {
        F6 = y - F7;
        if (0.0_f > F6) F6 = -F6;
        set_flag(CARRY, 1);
    }
}
PORT(0048ef90) { test_in_air(AR0); }
PORT(0048ef80) { he_in_air(); }

/* Is the opponent? If the process has something else for its opponent, the other fighter counts. */
void opponent_in_air(void) {
    uint32_t ar0 = AR0, r6 = R6, r7 = R7;
    ref other = SELF->opponent;
    if (other != fighter_1 && other != fighter_2) other = AR6 == fighter_1 ? fighter_2 : fighter_1;
    AR0 = other;
    test_in_air(other);
    R7 = r7;
    R6 = r6;
    AR0 = ar0;
}
PORT(0048eeb0) { opponent_in_air(); }

/* Does the next step bring him nearer? Only along x. */
void test_nearer(void) {
    AR0 = AR6 == fighter_1 ? fighter_2 : fighter_1;
    F0 = OBJECT(AR0)->position.x;
    const struct object *o = OBJECT(AR6);
    fixed then = (o->velocity.x + o->position.x) - F0, now = o->position.x - F0;
    F1 = 0.0_f > now ? -now : now;
    F2 = 0.0_f > then ? -then : then;
    set_flag(CARRY, !(F2 > F1));
}
PORT(0048ea80) { test_nearer(); }

/* What the opponent is doing. */
uint32_t opponent_doing(void) {
    AR0 = SELF->opponent_process;
    return R0 = VIEW(struct process, AR0)->doing;
}
PORT(0048f900) { opponent_doing(); }
/* He takes a blow just now: what he does is one of those. */
void test_opponent_open(void) {
    AR0 = SELF->opponent_process;
    R0 = VIEW(struct process, AR0)->doing & 0xF000;
    set_flag(CARRY, R0 == 0x4000);
}
PORT(0048e730) { test_opponent_open(); }

/* How many blows he has taken in a row. */
uint32_t opponent_blows(void) {
    AR0 = SELF->opponent_process;
    return R0 = VIEW(struct process, AR0)->blows;
}
PORT(0048f920) { opponent_blows(); }
static void opponent_blocks(void) {
    opponent_doing();
    set_flag(CARRY, R0 == 0x2005 || R0 == 0x2002);
}
PORT(0048ea30) { opponent_blocks(); }

/* Does the opponent block? Not in the air. A player holds the button for it, the computer has a state. */
void opponent_guards(void) {
    opponent_in_air();
    if (FLAGS & CARRY) {
        set_flag(CARRY, 0);
        return;
    }
    if (!is_human(AR0 = SELF->opponent)) {
        opponent_blocks();
        return;
    }
    AR1 = SELF->opponent;
    R0 = OBJECT(AR1)->state;
    if (R0 & 1) {
        set_flag(CARRY, 0);
        return;
    }
    AR1 = fighter_1;
    R3 = AR0 == AR1 ? BLOCK : BLOCK << SECOND;
    buttons();
    R0 &= R3;
    set_flag(CARRY, R0 != 0);
}
PORT(0048e8e0) { opponent_guards(); }

/* And against a low blow? For that a player holds down as well. */
void opponent_guards_low(void) {
    if (!is_human(AR0 = SELF->opponent)) {
        opponent_blocks();
        return;
    }
    opponent_guards();
    if (!(FLAGS & CARRY)) return;
    buttons();
    AR0 = fighter_1;
    R1 = AR6 == AR0 ? DOWN << SECOND : DOWN;
    set_flag(CARRY, (R1 & R0) != 0);
}
PORT(0048e850) { opponent_guards_low(); }
/* Can nothing hurt him just now? */
void opponent_safe(void) {
    AR1 = SELF->opponent;
    R1 = OBJECT(AR1)->state;
    set_flag(CARRY, (R1 & 4) != 0);
}
PORT(0048e810) { opponent_safe(); }

/* ---- the edge of the arena -------------------------------------------------------------------------------------- */

/* His own in R0, and the opponent's in R1. */
static void both_from_centre(void) {
    AR0 = fighter_1;
    F0 = AR6 == AR0 ? from_centre_1 : from_centre_2;
    F1 = AR6 == AR0 ? from_centre_2 : from_centre_1;
}
PORT(0048f290) { both_from_centre(); }

/* Carry is set if he is at the edge, and further out than the opponent. */
void test_at_edge(void) {
    both_from_centre();
    if (F1 > F0) {
        set_flag(CARRY, 0);
        return;
    }
    F2 = edge - F0;
    F1 = edge - 10.0_f;
    set_flag(CARRY, F0 > F1);
}

PORT(0048f200) { test_at_edge(); }

/* The same of the opponent, from his side. */
void test_opponent_at_edge(void) {
    both_from_centre();
    if (F0 > F1) {
        both_from_centre();
        F2 = F1;
        set_flag(CARRY, 0);
        return;
    }
    AR0 = fighter_1;
    F0 = AR6 == AR0 ? from_centre_2 : from_centre_1;
    F2 = edge - F0;
    F1 = edge - 10.0_f;
    set_flag(CARRY, F0 > F1);
}
PORT(0048f150) { test_opponent_at_edge(); }

/* If he is further out than the opponent, and nearer to the edge than R2, both move away from it a little. */
#define MOVE_IN 0x0042B930u
void both_move_in(void) { process_start(MOVE_IN, 20); }
PORT(0042b920) { both_move_in(); }
void watch_edge(void) {
    both_from_centre();
    fixed mine = F0;
    if (F1 > mine) return;
    F3 = arena_radius - F2;
    F2 = mine;
    if (root_of(mine) > F3) both_move_in();
}
PORT(0042b8c0) { watch_edge(); }

/* ---- how he stands and moves -------------------------------------------------------------------------------------- */

/* The direction to the opponent: (R4, R5). */
void direction_to_opponent(void) {
    AR0 = SELF->toward_x;
    R4 = *VIEW(uint32_t, AR0);
    AR0 = SELF->toward_z;
    R5 = *VIEW(uint32_t, AR0);
}
PORT(004911e0) { direction_to_opponent(); }

/* That fast towards him, or away with a negative speed. */
void go_towards(fixed speed) {
    uint32_t ar0 = AR0;
    direction_to_opponent();
    F4 = F4 * speed;
    F5 = speed * F5;
    OBJECT(AR6)->velocity.x = F4;
    OBJECT(AR6)->velocity.z = F5;
    AR0 = ar0;
}
PORT(004903e0) { go_towards(F0); }

/* That fast to the right on the screen, along the line between the two. */
void go_right(fixed speed) {
    if (sides_swapped) speed = -speed;
    direction_to_opponent();
    int back = 0.0_f > speed, left = 0.0_f > F4;
    F0 = speed = back ? -speed : speed;
    if (back != left) {
        F4 = -F4;
        F5 = -F5;
    }
    F4 = F4 * speed;
    F5 = speed * F5;
    OBJECT(AR6)->velocity.x = F4;
    OBJECT(AR6)->velocity.z = F5;
}

PORT(004910a0) { go_right(F0); }

void speed_up(fixed times) {
    struct object *o = OBJECT(AR6);
    F1 = o->velocity.x * times;
    F2 = times * o->velocity.z;
    o->velocity.x = F1;
    o->velocity.z = F2;
}
PORT(004906a0) { speed_up(F0); }

/* Both go towards the middle of the arena for ten frames, and get slower. */
PORT(0042b930) {
    if (!step_now()) {
        AR5 = fighter_1;
        AR6 = fighter_2;
        F0 = -(OBJECT(AR5)->position.x * 0.03_f);
        F1 = -(OBJECT(AR5)->position.z * 0.03_f);
        OBJECT(AR5)->velocity.x = OBJECT(AR6)->velocity.x = F0;
        OBJECT(AR5)->velocity.z = OBJECT(AR6)->velocity.z = F1;
        R5 = 10;
    } else {
        AR6 = fighter_1;
        speed_up(F0 = 0.9_f);
        AR6 = fighter_2;
        speed_up(F0 = 0.9_f);
        if (!--R5) {
            fighter_stop(AR6 = fighter_1);
            fighter_stop(AR6 = fighter_2);
            process_end();
            return;
        }
    }
    process_sleep(1, MOVE_IN, 1);
}

/* Four numbers at AR0: how fast he goes towards the opponent, to the side and up, and how much faster he falls. */
void go_four_ways(void) {
    const fixed *speed = VIEW(fixed, AR0);
    AR1 = SELF->toward_x;
    AR2 = SELF->toward_z;
    fixed x = *VIEW(fixed, AR1), z = *VIEW(fixed, AR2);
    R4 = sides_swapped;
    F6 = speed[0];
    F7 = speed[1];
    F2 = z;
    F3 = x;
    int left = 0.0_f > x;
    if (left == !sides_swapped) F3 = -F3;
    else F2 = -F2;
    F2 = F2 * F7;
    F3 = F3 * F7;
    F0 = F6 * x + F2;
    F1 = F3 + F6 * z;
    struct object *o = OBJECT(AR6);
    o->velocity.x = F0;
    o->velocity.z = F1;
    o->velocity.y = speed[2];
    o->fall = F0 = speed[3];
    AR0 += 4;
}
PORT(00490960) { go_four_ways(); }

/* He is at once R0 higher, and R1 nearer to the opponent. */
void shift_towards(void) {
    struct object *o = OBJECT(AR6);
    o->position.y = F0 + o->position.y;
    fixed x = F0 = F1 * *VIEW(fixed, SELF->toward_x);
    AR0 = SELF->toward_z;
    F2 = F1 * *VIEW(fixed, AR0);
    o->position.x = o->position.x + x;
    o->position.z = F1 = F2 + o->position.z;
}
PORT(00490b60) { shift_towards(); }

/* The opponent goes that fast along the line between the two as the screen shows it, away from the fighter. */
static void far_from(fixed x, fixed z) {
    F3 = OBJECT(AR6)->position.x - x;
    F4 = OBJECT(AR6)->position.z - z;
    F3 = F3 * F3;
    F4 = F4 * F4 + F3;
}
void send_opponent_away(void) {
    fixed speed = F0;
    AR0 = SELF->opponent;
    F1 = OBJECT(AR0)->position.x;
    F2 = OBJECT(AR0)->position.z;
    far_from(F1, F2);
    F5 = F4;
    F1 = along_line.x * speed + F1;
    F2 = speed * along_line.z + F2;
    far_from(F1, F2);
    if (!(F4 > F5)) speed = -speed;
    F0 = speed;
    F3 = along_line.x * speed;
    F4 = speed * along_line.z;
    OBJECT(AR0)->velocity.x = F3;
    OBJECT(AR0)->velocity.z = F4;
}
PORT(0042ceb0) { send_opponent_away(); }

/* He stops where he is, or on the ground. */
void fighter_stop(ref object) {
    struct object *o = OBJECT(object);
    o->velocity = vector{0, 0, 0};
    o->fall = 0.0_f;
    object_stop_turning(object);
}
void fighter_stand(ref object) {
    OBJECT(object)->position.y = OBJECT(object)->ground;
    fighter_stop(object);
}
PORT(00490770) { object_stop_turning(AR6); }
PORT(00490730) { fighter_stop(AR6); }
PORT(00490710) { fighter_stand(AR6); }
PORT(004907a0) { fighter_stop(SELF->opponent); }
void look_straight(void) {
    OBJECT(AR6)->angles = OBJECT(AR6)->spin = vector{0, 0, 0};
    R0 = 0;
}
PORT(00490e30) { look_straight(); }
void look_ahead(void) {
    OBJECT(AR6)->angles = vector{0.0_f, F0 = 4.78_f, 0.0_f};
}

/* What the buttons do for a player now: AR0 has a routine for each of high punch, low punch, block, high kick, low kick and
 * run, or 0. */
void set_moves(void) {
    if (!is_human(AR6)) return;
    AR1 = AR6 == fighter_1 ? GLOBAL(ref, 0x0053FFB8u) : GLOBAL(ref, 0x0053FFBCu);
    *EDIT(uint32_t, AR1) = AR0;
}

#define NO_MOVES REF(0x00540F30u)
void no_moves(void) { AR0 = NO_MOVES; set_moves(); }

void clear_hook(void) { R0 = OBJECT(AR6)->hook = 0; }
PORT(004914f0) { clear_hook(); }
void set_hook(uint32_t routine) { AR2 = OBJECT(AR6)->hook = routine; }
void set_hook_at(uint32_t where) {                 /* the routine's address stands in the program's data */
    AR3 = REF(where) + 1;
    set_hook(*VIEW(uint32_t, REF(where)));
}

PORT(00490b30) { set_hook_at(c->argument[0]); }

/* A hook that lets him slide to a stop. */
PORT(004913e0) { set_hook_at(0x004EF2B0u /* SLIDE */); }
PORT(004913f0) {
    struct object *o = OBJECT(AR6);
    F0 = o->velocity.x * 0.9_f;
    F1 = o->velocity.z * 0.9_f;
    o->velocity.x = F0;
    o->velocity.z = F1;
    F1 = F1 * F1 + F0 * F0;
    AR3 = REF(0x004EF2B4u);                        /* 0.001 */
    F0 = *VIEW(fixed, AR3++);
    if (F1 > F0) return;
    clear_hook();
    F0 = 0.0_f;
    o->velocity.x = o->velocity.z = 0.0_f;
}

/* He turns to the opponent. */
void turn_to_opponent(void) {
    AR0 = AR6 == fighter_1 ? fighter_2 : fighter_1;
    struct object *o = OBJECT(AR6);
    const struct object *other = OBJECT(AR0);
    F3 = other->position.x - o->position.x;
    F2 = other->position.z - o->position.z;
    fixed angle = direction_of(F2, F3);
    R1 = o->flags;
    if (!(o->flags & MIRRORED)) angle = -angle;
    o->angles.y = angle_wrap_r0(angle);
}
PORT(00491280) { turn_to_opponent(); }

/* The opponent is put where he is, turned the same way. */
void opponent_to_him(void) {
    AR4 = SELF->opponent;
    struct object *to = OBJECT(AR4);
    const struct object *from = OBJECT(AR6);
    to->position = from->position;
    to->angles = from->angles;
    to->spin = from->spin;
    F0 = to->spin.z;
}
PORT(0048f970) { opponent_to_him(); }

/* ---- flags ---------------------------------------------------------------------------------------------------------- */

/* Bits of his state. The original keeps R4 on its stack meanwhile. */
void state_set(uint32_t bits) {
    R1 = OBJECT(AR6)->state |= bits;
}
void state_clear(uint32_t bits) {
    R1 = OBJECT(AR6)->state &= ~bits;
}
PORT(00490280) {
    R1 = OBJECT(AR6)->state |= R4;
    R4 = stack_pop();
}
PORT(00490130) { state_set(0x200); }
PORT(00490160) { state_set(0x80); }
PORT(00490190) { state_set(8); }
PORT(00490220) { state_set(4); }
PORT(00490250) { state_set(1); }
PORT(004902e0) { state_clear(0x80); }
PORT(00490300) { state_clear(8); }
PORT(00490320) { state_clear(0x20); }
PORT(00490340) { state_clear(0x40); }
PORT(00490360) { state_clear(4); }
PORT(00490380) { state_clear(1); }

void turn_over(void) { R0 = OBJECT(AR6)->flags ^= MIRRORED; }
PORT(004903a0) { turn_over(); }
PORT(004903c0) { R0 = OBJECT(AR6)->flags |= MIRRORED; }
PORT(00490120) { OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN; }

PORT(0048fa10) {
    AR0 = AR6;
    object_stop(AR0);
    fighter_stop(AR6);
    state_set(4);
}

/* The right way round, and turned to the opponent. */
void face_opponent(void) {
    if (!looks_at_opponent()) turn_over();
    turn_to_opponent();
}
PORT(00490c20) { face_opponent(); }

/* With his back to the opponent. */
void face_away(void) { face_opponent(); turn_over(); }
PORT(00490c50) { face_away(); }

/* A blow drives him R0 fast: negative is away from the opponent. If that one looks the other way the blow was from
 * behind him, so it goes the other way too, and he turns his back. */
static int opponent_on_right_kept(void) {
    uint32_t r0 = R0, r1 = R1;
    int right = opponent_on_right();
    R1 = r1;
    R0 = r0;
    return right;
}
PORT(004905d0) { opponent_on_right_kept(); }
void driven(void) {
    fixed speed = F0;
    F1 = -speed;
    AR0 = SELF->opponent;
    R2 = OBJECT(AR0)->flags;
    int left = (OBJECT(AR0)->flags & MIRRORED) != 0;
    if (opponent_on_right_kept() != left) {
        speed = -speed;
        face_away();
    }
    go_towards(F0 = speed);
}
PORT(004904b0) { driven(); }

/* His first part goes up by R0 and he himself down, so that he stays where he is. */
void shift_height(fixed by) {
    struct object *o = OBJECT(AR6);
    AR0 = o->parts;
    PART(AR0)->position.y = by + PART(AR0)->position.y;
    o->position.y = F1 = o->position.y - by;
}
PORT(00470330) { shift_height(F0); }

/* An animation may have lifted the part. That height becomes his own. */
void settle_height(void) {
    AR0 = OBJECT(AR6)->parts;
    F0 = PART(AR0)->position.y;
    if (PART(AR0)->position.y != 0.0_f) shift_height(F0 = -F0);
}
PORT(00470300) { settle_height(); }

/* He is about to do something else. */
void fighter_ready(void) {
    AR0 = AR6;
    object_stop(AR0);
    state_set(1);
    no_moves();
    clear_hook();
    F0 = OBJECT(AR6)->angles.x = 0.0_f;
    settle_height();
    face_opponent();
}
PORT(0045f8c0) { fighter_ready(); }

/* The same, but he looks the way he did. */
void fighter_ready_kept(void) {
    R0 = OBJECT(AR6)->flags & MIRRORED;
    uint32_t mirrored = R0;
    fighter_ready();
    R0 = mirrored;
    R1 = (OBJECT(AR6)->flags & ~(uint32_t)MIRRORED) | mirrored;
    OBJECT(AR6)->flags = R1;
}
PORT(0045dc50) { fighter_ready_kept(); }

/* A ring of dust where the process says. */
PORT(00426b90) {
    never_busy();
    if (FLAGS & ZERO && object_from_script(REF(0x004E06D0u))) {
        struct object *dust = OBJECT(AR6);
        dust->kind = 610;
        motion_with(R0 = 1);
        MOTION(AR1)->flags |= SIZED;
        MOTION(AR1)->size = 0.5_f;
        F2 = 0.0_f;
        F3 = SELF->number[0];
        F4 = SELF->number[1];
        F5 = 0.75_f;
        on_circle();
        dust->position = vector{F6 = F0, 0.0_f, F7 = F1};
        PART(dust->parts)->angles.x = 0.75_f;
        AR0 = AR6;
        R0 = 255;
        object_plain();
        list_append(drawn_fe0c, AR0);
    }
    if (!LEAVE) process_end();
}
PORT(00426af0) {                                   /* a sound half a second later */
    if (!step_now()) {
        process_sleep(30, 0x00426AF0u, 1);
        return;
    }
    port_call(0x0048A260u);
    if (!LEAVE) process_end();
}

/* He comes down on the ground, with a cloud of dust, a shake and a sound. */
void dust_at(void) {
    process_start(0x00426B90u, 562);
    EDIT(struct process, AR0)->local[0] = R3;
    EDIT(struct process, AR0)->local[1] = R4;
}
PORT(00426b50) { dust_at(); }
void fighter_lands(void) {
    uint32_t ar7 = AR7;
    AR7 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    R0 = 1;
    play_by_character();
    if (LEAVE) return;
    AR7 = ar7;
    F3 = OBJECT(AR6)->position.x;
    F4 = OBJECT(AR6)->position.z;
    dust_at();
    shake(0);
    play_from_list(SOUNDS_1, 19);
}
PORT(00457d00) { fighter_lands(); }

/* ---- his animations --------------------------------------------------------------------------------------------------- */

/* His tables are the character's, or those of the weapon in his hand. */
ref own_table(uint32_t number) {
    return AR0 = *VIEW(ref, SELF->weapon + number);
}
PORT(004947f0) { own_table(R0); }

/* The table of his animations: R0. */
ref own_animations(void) {
    if (SELF->weapon) return R0 = own_table(4);
    R0 = moves_like(AR7 == fighter_1_process ? character_1 : character_2);
    AR0 = by_character(0x00540FC8u, R0);
    return R0 = *VIEW(ref, AR0);
}
PORT(00490fb0) { own_animations(); }

/* He stands as in the first of them. */
void stand_as_first(void) {
    AR1 = own_animations();
    R0 = 0;
    object_animate(AR6, AR1, 0);
    frame_show();
    if (!LEAVE) fighter_stand(AR6);
}
PORT(0048fed0) { stand_as_first(); }

/* Walking: one animation towards the opponent, and another away from him, more slowly. */
void walks(void) {
    AR0 = AR6;
    object_start(AR6);
    test_nearer();
    int nearer = (FLAGS & CARRY) != 0;
    fixed pace = F0 = nearer ? 1.0_f : 0.7_f;
    speed_up(pace);
    R1 = SELF->weapon;
    if (R1) {
        AR2 = R1;
        AR3 = nearer ? VIEW(ref, R1)[5] : VIEW(ref, R1)[6];
    } else {
        if (!nearer) R1 = 16;
        const uint32_t table = 0x00540F48u + 4 * R1;
        R1 = moves_like(SELF->character);
        AR3 = by_character(table, R1);
        AR3 = *VIEW(ref, AR3);
    }
    OBJECT(AR6)->animation = AR3;
    OBJECT(AR6)->frame = 0;
    R0 = 0;
}

PORT(004917d0) { walks(); }

/* One of two or three things, as he has a weapon or not: AR1. */
ref animation_for(uint32_t where) {
    AR3 = REF(where);
    R0 = SELF->weapon;
    return AR1 = VIEW(ref, AR3)[R0 != 0];
}
PORT(00494130) { animation_for(c->argument[0]); }
void animation_of_three(uint32_t where) {
    const ref *of = VIEW(ref, AR3 = REF(where));
    AR1 = of[0];
    R0 = SELF->weapon;
    if (!R0) return;
    own_table(R0 = 4);
    AR1 = GLOBAL(ref, 0x0053FDE8u) == AR0 ? of[2] : of[1];
}
PORT(00494170) { animation_of_three(c->argument[0]); }

/* ---- small things ------------------------------------------------------------------------------------------------------- */

/* How fast he goes up, and how much faster he falls every frame. */
void rise(fixed up, fixed fall) { OBJECT(AR6)->velocity.y = up; OBJECT(AR6)->fall = F0 = fall; }
void leap(fixed ahead, fixed up, fixed fall) {
    go_towards(F0 = ahead);
    OBJECT(AR6)->velocity.y = up;
    OBJECT(AR6)->fall = F0 = fall;
}
PORT(004908e0) {
    const fixed *how = VIEW(fixed, AR0 = REF(c->argument[0]));
    leap(how[0], how[1], how[2]);
    AR0 += 3;
}

PORT(0048f6c0) { set_moves(); }
PORT(0048f710) { no_moves(); }

/* Two words for each thing that happens to fighters, one for either of them. */
static ref when_it_was(uint32_t what) {
#ifdef OMK4_APART
    enum { SO_MANY = 20 };
    if (what >= SO_MANY) return REF(GOLDS_TIMES) + 2 * (what - SO_MANY);                 /* Gold's moves have two more (roster.h) */
#endif
    return REF(0x0053FE68u) + 2 * what;
}
/* How long ago something happened to him, by number: R0. */
uint32_t frames_since(uint32_t what) {
    AR0 = when_it_was(what) + (AR6 != fighter_1);
    R1 = *VIEW(uint32_t, AR0);
    return R0 = frames_passed - R1;
}
PORT(0048e440) { frames_since(R0); }
void happens_now(uint32_t what) {
    AR0 = when_it_was(what);
    R0 = AR6 != fighter_1;
    AR0 += R0;
    *EDIT(uint32_t, AR0) = R0 = frames_passed;
}
PORT(0048e3f0) { happens_now(R0); }

/* Shinnok can borrow another fighter's moves. After ten seconds, or when the round is over, he is himself again. */
void shinnok_again(void) {
    R0 = AR6 == fighter_1 ? character_1 : character_2;
    if (R0 != SHINNOK) return;
    R1 = SELF->character;
    if (R1 == SHINNOK) return;
    R0 = GLOBAL(uint32_t, 0x00535F14u);
    if (!R0) {
        frames_since(5);
        if ((int32_t)R0 <= 599) return;
    }
    GLOBAL(uint8_t, 0x00541814u) = 1;
    SELF->character = SHINNOK;
    play_from_list(SOUNDS_4, 44);
    if (LEAVE) return;
    OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
}

PORT(0048e230) { shinnok_again(); }

/* Running takes R0 off his meter, which begins to fill again after R1 frames. One of the kodes makes it endless. */
void empty_run_meter(void) {
    R2 = kodes;
    if (R2 & KODE_ENDLESS_RUN) return;
    of_player(0x00540F20u);
    *EDIT(uint32_t, AR0) = R1;
    of_player(0x00540F28u);
    fixed *meter = EDIT(fixed, AR0);
    fixed left = *meter - F0;
    *meter = F1 = 0.0_f > left ? 0.0_f : left;
}
PORT(0048fb30) { empty_run_meter(); }
void empty_whole_run_meter(void) { F0 = 1.0_f; R1 = 40; empty_run_meter(); }
PORT(0048fbc0) { empty_whole_run_meter(); }
PORT(0048fbb0) { opponent_calls(0x004EF2A8u /* 0048FBC0 */); }

/* ---- the end of a move, and of a round -------------------------------------------------------------------------------------- */

/* A move is over: he can do anything again, and has not been hit yet. */
enum { TRANSFORMED = 0x2E8 };                      /* bits of his state */
#define MOVES_THEN REF(0x004E8040u)
void fighter_free(void) {
    R1 = 0;
    R0 = SELF->blows;
    if ((int32_t)R0 > 2) {                         /* the other one's blows are counted on the screen */
        port_call(0x0048E2E0u);
        if (LEAVE) return;
    }
    state_clear(1);
    state_clear(4);
    R1 = OBJECT(AR6)->state &= ~(uint32_t)TRANSFORMED;
    face_opponent();
    OBJECT(AR6)->hook = 0;
    SELF->blows = 0;
    SELF->doing = 0;
    SELF->damage = 0.0_f;
    F0 = 1.0_f;
    AR1 = REF(0x005383F4u);
    AR0 = AR6 == fighter_1 ? REF(0x00538364u) : AR1;
    *EDIT(fixed, AR0) = 1.0_f;                      /* and blows take off as much as ever */
    shinnok_again();
    if (LEAVE) return;
    AR0 = MOVES_THEN;
    R0 = SELF->weapon;
    if (R0) own_table(R0 = 3);
    set_moves();
}
PORT(0048e0d0) { fighter_free(); }

/* Who has won the round: AR2, and his process AR3. R0 is how many he has won now. */
void find_winner(void) {
    R0 = round_winner;
    int first = round_winner == 1;
    AR0 = REF(0x00535E24u);
    AR2 = first ? fighter_1 : fighter_2;
    AR3 = first ? fighter_1_process : fighter_2_process;
    AR1 = first ? REF(0x00538660u) : AR0;
    R0 = *VIEW(uint32_t, AR1);
    if (is_endurance) R0 = rounds_to_win;
}
PORT(0048fbe0) { find_winner(); }

/* If the round has a winner, the loser falls or stands dizzy, and the winner stops. Then whoever asks is to return. */
static void go_into_r0(void) { go_into(R0); }
int round_is_over(void) {
    R0 = round_winner;
    if (round_winner) {
        uint32_t ar0 = AR0;
        find_winner();
        AR0 = ar0;
        R0 = 63;
        if (AR6 == AR2) {
            R0 = no_blows;
            if (no_blows) R0 = 62;
        }
        if (R0) {
            set_flag(ZERO, 0);
            go_into_r0();
            return 1;
        }
    }
    set_flag(ZERO, 1);
    return 0;
}
PORT(0048fc70) { c->result = (uint32_t)round_is_over(); }

/* Goes into another state from the outside: R0 of the list. */
void put_into(uint32_t state) {
    AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process;
    AR1 = *VIEW(uint32_t, STATES + state);
    process_restart();
    uint32_t ar7 = AR7;
    AR7 = AR0;
    fighter_ready();
    AR7 = ar7;
}
PORT(00491340) { put_into(R0); }

/* ---- the opponent, and where the two are ------------------------------------------------------------------------------------- */

/* For a throw: both stop, the opponent stands where he does and looks the same way, and cannot be hit. */
void take_hold(void) {
    state_set(1);
    fighter_stop(AR6);
    fighter_stop(SELF->opponent);
    AR0 = SELF->opponent;
    R0 = OBJECT(AR0)->flags;
    R1 = OBJECT(AR6)->flags & MIRRORED;
    R0 = (R0 & ~(uint32_t)MIRRORED) | R1;
    OBJECT(AR0)->flags = R0;
    opponent_to_him();
    opponent_calls(0x004EF2A4u /* 00490160 */);
    if (LEAVE) return;
    direction_to_opponent();
    along_line.x = F4;
    along_line.z = F5;
    held_at_x = OBJECT(AR6)->position.x;
    F0 = held_at_z = OBJECT(AR6)->position.z;
}
PORT(0048fa40) { take_hold(); }

/* R0 in front of him, and R1 higher. */
void opponent_in_front(void) {
    AR0 = SELF->opponent;
    struct object *other = OBJECT(AR0);
    const struct object *o = VIEW(struct object, AR6);
    if (F1 != 0.0_f) other->position.y = F2 = o->position.y + F1;
    AR1 = SELF->toward_x;
    AR2 = SELF->toward_z;
    F2 = F0 * *VIEW(fixed, AR1);
    F3 = F0 * *VIEW(fixed, AR2);
    F1 = F3 + o->position.z;
    other->position.x = F0 = F2 + o->position.x;
    other->position.z = F1;
}
PORT(0048ff30) { opponent_in_front(); }
void before_opponent(void) { opponent_calls(0x004EF2ACu /* 0048FF30 */); }
PORT(0048ff20) { before_opponent(); }

/* One looks the same way as the other, or the opposite. */
static void look_back(ref object) { R0 = OBJECT(object)->flags ^= MIRRORED; }
void look_same_way(ref object) {
    OBJECT(object)->angles.y = OBJECT(AR6)->angles.y;
    R0 = OBJECT(AR6)->flags & MIRRORED;
    R1 = OBJECT(object)->flags & MIRRORED;
    if (R1 != R0) look_back(object);
}
void opponent_same_way(void) { AR0 = SELF->opponent; look_same_way(AR0); }
PORT(00490080) { look_same_way(AR0); }
PORT(00490060) { opponent_same_way(); }
PORT(004900e0) { look_back(AR0); }
PORT(00490020) { AR0 = AR6; AR6 = SELF->opponent; look_same_way(AR0); AR6 = AR0; }
PORT(00490100) { R0 = OBJECT(AR6)->flags |= HIDDEN; }

PORT(004901c0) { state_set(0x20); }
PORT(004901f0) { state_set(0x40); }
PORT(004902c0) { state_clear(0x200); }

/* How high he is over the ground, or the other one. */
static void height_of(ref fighter) {
    F1 = OBJECT(fighter)->position.y;
    F0 = OBJECT(fighter)->ground - F1;
}
void own_height(void) { AR0 = AR6; height_of(AR0); }
PORT(0048ee80) { height_of(AR0); }
PORT(0048ee70) { own_height(); }
void opponent_height(void) {
    AR0 = fighter_2;
    if (AR6 == AR0) AR0 = fighter_1;
    height_of(AR0);
}
PORT(0048ee40) { opponent_height(); }

void own_from_centre(void) { F0 = AR6 == fighter_1 ? from_centre_1 : from_centre_2; }
PORT(0048f260) { own_from_centre(); }
void closing_in(void) { R0 = GLOBAL(uint32_t, AR6 == fighter_1 ? 0x0052B6CCu : 0x00535FE8u); }
PORT(0048f940) { closing_in(); }
/* The square of how far something is from the middle of the arena. */
void from_centre_of(ref object) {
    F0 = OBJECT(object)->position.x;
    F1 = OBJECT(object)->position.z;
    F0 = F0 * F0;
    F1 = F1 * F1;
    F0 = F1 + F0;
}

/* As an angle about the upright axis: to the opponent, or R7 more than of (R2, R3). */
PORT(004911b0) { direction_to_opponent(); F2 = F4; F3 = F5; direction_of(F2, F3); }
/* He goes to object AR5 with speed R5. */
void towards_ar5(void) {
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    F2 = OBJECT(AR5)->position.x - F0;
    F3 = OBJECT(AR5)->position.z - F1;
    F2 = direction_of(F2, F3);
    F3 = F2;
    fixed across = F1 = sine_of(F2);
    F0 = F3;
    fixed along = cosine_of(F2);
    F0 = along * F5;
    F1 = F5 * across;
    OBJECT(AR6)->velocity.x = F0;
    OBJECT(AR6)->velocity.z = F1;
}
PORT(00490eb0) { towards_ar5(); }

/* He looks to the camera's side. */
PORT(00490e80) { look_ahead(); }

/* His velocity, or his place, is put aside while he does not move, and comes back. */
static void put_aside(const struct vector *v) {
    memcpy(&SELF->spare[3], v, sizeof *v);
    R0 = SELF->spare[5];
    fighter_stop(AR6);
}
void put_velocity_aside(void) { put_aside(&OBJECT(AR6)->velocity); }
PORT(0048f730) { put_velocity_aside(); }
void put_place_aside(void) { put_aside(&OBJECT(AR6)->position); }
PORT(0048f800) { put_place_aside(); }
void take_velocity_back(void) { memcpy(&OBJECT(AR6)->velocity, &SELF->spare[3], 12); R0 = SELF->spare[5]; }
PORT(0048f7a0) { take_velocity_back(); }
void take_place_back(void) { memcpy(&OBJECT(AR6)->position, &SELF->spare[3], 12); R0 = SELF->spare[5]; }
PORT(0048f870) { take_place_back(); }

/* ---- small things about characters ------------------------------------------------------------------------------------------- */

void test_character(uint32_t which) {       /* zero is set if he is that one */
    R0 = AR6 == fighter_1 ? character_1 : character_2;
    set_flag(ZERO, R0 == which);
}
PORT(0048e320) { test_character(SHINNOK); }

PORT(0048e2e0) {                           /* a combination of blows, for the side it was not done to */
    of_player(0x004EF290u);
    R0 = SELF->blows;
    F6 = SELF->damage;
    port_go_on(AR0);
}
PORT(0048eb10) {                               /* does the player hold up? */
    if (!is_human(AR6)) {
        set_flag(CARRY, 0);
        return;
    }
    buttons();
    AR0 = fighter_1;
    R1 = AR6 == AR0 ? 1 : 1 << SECOND;
    set_flag(CARRY, (R1 & R0) != 0);
}
PORT(0048e3d0) { R0 = game_phase; if (R0 != 2) R0 = game_phase = 11; }
void finish_music(void) {
    camera_does(0x004EF2F8u /* 0048E3B0 */);
    R2 = 60;
    play_numbered();
    if (!LEAVE) R0 = may_touch = 4095;
}
PORT(0048e370) { finish_music(); }
PORT(0048e3b0) { port_call(0x00431350u); if (!LEAVE) wait_forever(); }

/* A blow that only makes the opponent stagger: he gets R4 and AR4 to work with. */
