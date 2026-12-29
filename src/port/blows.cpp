/* Blows: whether one lands, what it takes off, and what the other one does.
 *
 * A blow is a box beside the fighter and one around his opponent. Where the opponent's is, his parts say: as far as they
 * reach to each side and up and down, less a little. The two are looked at from the side, so only the distance along the
 * line between the fighters counts.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

struct blow {
    fixed ahead, up, width, height;                /* the box, from where he stands */
    uint8_t standing, in_air, blocking;            /* how the opponent reacts */
    uint8_t flags;                                 /* LOW, SPECIAL */
    fixed damage;
};
static_assert(sizeof(struct blow) == 6 * 4, "a blow is 6 words");
enum { LOW = 1, SPECIAL = 2 };                     /* LOW: only who ducks can block it */

/* ---- the boxes --------------------------------------------------------------------------------------------- */

#define facing   GLOBAL(fixed, 0x00535E2Cu)        /* 1, or -1 if he looks away from the opponent */
struct reach { fixed right, left, top, bottom; };  /* of the opponent's parts */
#define REACH REF(0x00538668u)

static void misses(void) {
    R7 = 0;
    set_flag(ZERO, 1);
    set_flag(CARRY, 0);
}
PORT(0048ddf0) { misses(); }

/* A root that keeps the sign. */
static fixed signed_root(fixed of) {
    fixed sign = 0.0_f > of ? -1.0_f : 1.0_f, r2 = F2;
    fixed root = root_of(0.0_f > of ? -of : of);
    F2 = r2;
    return F0 = sign * root;
}
PORT(0048de10) { signed_root(F0); }

/* How far the opponent's parts reach, in the direction the two stand apart. */
static void measure(fixed direction) {
    const struct vector me = OBJECT(AR6)->position;
    ref numbered = OBJECT(AR2)->numbered;
    AR0 = numbered + 1;
    for (int32_t left = *VIEW(int32_t, numbered); left > 0; left--) {
        ref part = *VIEW(ref, AR0++);
        AR1 = part;
        if ((int32_t)part > 0) {
            AR1 = VIEW(struct part, part)->motion;
            const fixed *world = VIEW(fixed, AR1);   /* where the part is, in its motion */
            F6 = F2 = world[15] - me.x;
            F7 = F3 = world[17] - me.z;
            fixed turn = direction_of(F2, F3) - direction;
            fixed along = cosine_of(0.0_f > turn ? -turn : turn);
            F6 = F6 * F6;
            F7 = F7 * F7;
            along *= signed_root(F7 + F6);
            struct reach *reach = EDIT(struct reach, REACH);
            if (along > reach->right) reach->right = along;
            if (reach->left > along) reach->left = along;
            fixed y = F2 = world[16];
            if (y > reach->top) reach->top = y;
            F0 = reach->bottom = reach->bottom > y ? y : reach->bottom;
        }
    }
}

/* Is the opponent in the blow's box? AR0 and R0 are the list and the number in it, and AR0 is the blow afterwards. */
void test_blow(void) {
    R1 = no_blows;
    if (R1) {
        misses();
        return;
    }
    uint32_t ar3 = AR3;
    ref entry = in_table(ADDRESS(AR0), R0);
    AR2 = AR6;
    AR6 = SELF->opponent;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    ref him = AR6;
    AR6 = AR2;
    AR2 = him;
    *EDIT(struct reach, REACH) = reach{-50.0_f, 50.0_f, -50.0_f, 50.0_f};
    facing = looks_at_opponent() ? 1.0_f : -1.0_f;

    const struct vector me = OBJECT(AR6)->position, his = OBJECT(him)->position;
    measure(direction_of(his.x - me.x, his.z - me.z));
    const struct reach *reach = VIEW(struct reach, REACH);
    fixed right = reach->right, left = reach->left;
    fixed less = (me.x + left) - (right + me.x);
    less = (0.0_f > less ? -less : less) * 0.08_f;
    right = (right + me.x) - less;
    left = less + (me.x + left);

    AR0 = *VIEW(ref, entry);
    AR3 = ar3;
    const struct blow *blow = VIEW(struct blow, AR0);
    fixed far = me.x + blow->ahead * facing, near = far - blow->width * facing;
    if (near > far) {
        fixed x = far;
        far = near;
        near = x;
    }
    fixed low = blow->up + me.y, high = blow->height + low;
    F0 = far;
    F1 = near;
    F2 = low;
    F3 = high;
    F4 = right;
    F5 = left;
    F6 = reach->bottom;
    F7 = reach->top;
    if (low > reach->top || reach->bottom > high || left > far || near > right) misses();
    else FLAGS |= CARRY;
}
PORT(0048d7a0) { test_blow(); }

/* ---- the opponent ---------------------------------------------------------------------------------------------- */

/* Calls a routine that works on a fighter for the other one. */
void for_opponent(uint32_t routine) {
    AR0 = routine;
    uint32_t ar4 = AR4, ar5 = AR5, ar6 = AR6, ar7 = AR7;
    AR6 = SELF->opponent;
    AR7 = SELF->opponent_process;
    port_call(routine);
    if (LEAVE) return;
    AR7 = ar7;
    AR6 = ar6;
    AR5 = ar5;
    AR4 = ar4;
}
PORT(0048fd50) { for_opponent(AR0); }
/* The same, where the routine's address stands in the program's data. */
void opponent_calls(uint32_t where) {
    AR3 = REF(where) + 1;
    for_opponent(*VIEW(uint32_t, REF(where)));
}
PORT(0048fd20) { opponent_calls(c->argument[0]); }

/* He is made to do something else: AR1 is the routine his process begins again with. */
void opponent_does(void) {
    AR0 = SELF->opponent_process;
    process_restart();
    for_opponent(0x0048FA10u);
}
PORT(0048f8d0) { opponent_does(); }

/* A routine for each. */
static ref reaction_numbered(uint32_t number) {
#ifdef OMK4_APART
    if (number >= REACTIONS_HERE) return golds_ref(GOLDS_REACTIONS) + reaction_in_gold(number);
#endif
    return REF(0x004ED4D0u) + number;
}
void opponent_begins(void) {
    AR0 = reaction_numbered(R0);
    AR1 = *VIEW(uint32_t, AR0);
    opponent_does();
}
PORT(00480fa0) { opponent_begins(); }

static void opponent_marked(void) { opponent_calls(0x004EB980u /* 00481060 */); }
PORT(00481050) { opponent_marked(); }
void opponent_reacts(void) {
    AR0 = reaction_numbered(R0);
    AR1 = *VIEW(uint32_t, AR0);
    opponent_does();
    if (!LEAVE) opponent_marked();
}
PORT(00480fd0) { opponent_reacts(); }

/* And another list: what he does in a throw. */
#define SUFFERINGS REF(0x004ED7D8u)
void opponent_suffers(void) {
    AR0 = R0 + SUFFERINGS;
    AR1 = *VIEW(uint32_t, AR0);
    opponent_does();
    if (!LEAVE) opponent_marked();
}
PORT(00481010) { opponent_suffers(); }

/* Before a blow with a weapon: he stops what he does, unless he is in the air. */
void interrupt_opponent(void) {
    AR0 = SELF->opponent;
    R0 = OBJECT(AR0)->state;
    uint32_t fixed = R5 = (R0 & 8) != 0;
    opponent_in_air();
    if (!(FLAGS & CARRY)) {
        R0 = 120;
        opponent_reacts();
        if (LEAVE) return;
    }
    R5 = fixed;
    if (fixed) opponent_calls(0x004EF400u /* 00490190 */);
}
PORT(00494740) { interrupt_opponent(); }

static void opponent_stands(void) {
    uint32_t ar0 = AR0, ar6 = AR6;
    AR6 = SELF->opponent;
    fighter_stand(AR6);
    AR0 = ar0;
    AR6 = ar6;
}
PORT(00490800) { opponent_stands(); }

/* ---- what a blow does ------------------------------------------------------------------------------------------------ */

/* Takes R0 off the opponent's health. R7 is what he has left, and who has nothing left has lost. */
void take_health(void) {
    struck = 1;
    R7 = round_winner;
    if (round_winner) return;
    AR2 = SELF->opponent_process;
    uint32_t character = VIEW(struct process, AR2)->character;
    fixed damage = (character == GORO ? 0.5_f : 1.0_f) * F0;
    AR2 = SELF->opponent;
    fixed part = AR2 == fighter_2 ? part_taken_2 : part_taken_1;
    if (0.0_f > part || part > 1.0_f) part = 1.0_f;
    F0 = damage = part * damage;
    AR1 = SELF->opponent_process;
    EDIT(struct process, AR1)->damage = damage + EDIT(struct process, AR1)->damage;

    AR1 = SELF->opponent;
    AR2 = fighter_1;
    int first = AR1 == AR2;
    set_flag(ZERO, first);
    R1 = first ? 2 : 1;
    AR3 = first ? REF(0x0053865Cu) : REF(0x00535EACu);
    AR2 = REF(0x00535EACu);
    fixed left = *VIEW(fixed, AR3);
    if (!practising) left = left - damage;
    if (0.0_f > left) left = 0.0_f;
    *EDIT(fixed, AR3) = F7 = left;
    if (left == 0.0_f) round_winner = R1;
}
PORT(0048ded0) { take_health(); }

/* Tries a blow: AR0 is a list, and R0 the number in it. Carry is set if it landed, or was blocked, and then R7 is 1 for a
 * blocked one, 2 for one that hit him on the ground, and 3 for one in the air. */
static void strike(void) {
    test_blow();
    if (LEAVE || !(FLAGS & CARRY)) return;
    struck = 1;
    ref which = AR0;
    const struct blow *blow = VIEW(struct blow, which);
    R7 = blow->flags & SPECIAL ? 16 : 0;
    AR1 = SELF->opponent;
    struct object *him = OBJECT(AR1);
    if (him->state & 32) {
        R0 = him->state;
        misses();
        return;
    }
    him->state = R0 = R7 | (him->state & ~16u);
    R1 = him->state;
    int blocked = 0;
    if (!(him->state & 8)) {
        AR2 = 0x0048E850u;                         /* the routines for the two */
        AR1 = 0x0048E8E0u;
        if (blow->flags & LOW) {
            AR1 = AR2;
            opponent_guards_low();
        } else {
            opponent_guards();
        }
        AR0 = which;
        blocked = FLAGS & CARRY;
    }
    if (blocked) {
        F0 = 0.2_f * blow->damage;
        take_health();
        if (LEAVE) return;
        if (F7 == 0.0_f) {                          /* even that was too much */
            blocked = 0;
        }
    }
    if (blocked) {
        R7 = 1;
        R0 = blow->blocking;
    } else {
        F0 = blow->damage;
        take_health();
        if (LEAVE) return;
        opponent_in_air();
        if (FLAGS & CARRY) {
            R7 = 3;
            R0 = blow->in_air;
        } else {
            if (R0) opponent_stands();             /* he is in the ground a little */
            R7 = 2;
            R0 = blow->standing;
        }
        AR0 = SELF->opponent_process;
        R1 = ++EDIT(struct process, AR0)->blows;
    }
    uint32_t r7 = R7;
    opponent_reacts();
    if (LEAVE) return;
    R7 = r7;
    FLAGS |= CARRY;
}
PORT(0048d4f0) { strike(); }

void try_blow(ref list) {
    AR0 = list;
    strike();
}
PORT(0048d420) { try_blow(BLOWS_1); }
PORT(0048d440) { try_blow(BLOWS_2); }
PORT(0048d460) { try_blow(BLOWS_FROM_AFAR); }
PORT(0048d480) { try_blow(BLOWS_3); }
PORT(0048d4a0) { try_blow(BLOWS_4); }
