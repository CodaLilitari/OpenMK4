/* The arcade CPU's software stack, for the part of the game that is still MK4.EXE's own code. The port keeps such things
 * in variables, so all of this goes when it has the last of the callers.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

#define AR(i) REGISTER(0x0053FFC4u + 4u * (uint32_t)(i))
#define R(i)  REGISTER(0x0053FFECu + 4u * (uint32_t)(i))

PORT(004ab720) { for (int i = 0; i < 8; i++) stack_push(AR(i)); }
PORT(004ab7f0) { for (int i = 7; i >= 0; i--) AR(i) = stack_pop(); }
PORT(004ab890) { for (int i = 1; i < 8; i++) stack_push(R(i)); }
PORT(004ab940) { for (int i = 7; i > 0; i--) R(i) = stack_pop(); }
PORT(004049c0) { SP = 0x005360E8u >> 2; }    /* empty */

/* All of them, with the index registers and the flags. The eight numbers go twice: the arcade's CPU keeps them in two halves. */
static const uint32_t others[] = {0x0054000C, 0x005380E8, 0x005360B8, 0x00533DC8, 0x00533DD0, 0x0053812C, 0x005381BC, 0x00538130};
void registers_push(void) {
    for (uint32_t other : others) stack_push(REGISTER(other));
    for (int i = 0; i < 8; i++) stack_push(AR(i));
    for (int i = 0; i < 16; i++) stack_push(R(i & 7));
    REGISTER(0x0053FFE8) = REGISTER(0x0053C2D8);      /* which nothing ever writes: 0 */
}
PORT(004ab9d0) { registers_push(); }
void registers_pop(void) {
    for (int i = 15; i >= 0; i--) R(i & 7) = stack_pop();
    for (int i = 7; i >= 0; i--) AR(i) = stack_pop();
    for (int i = 7; i >= 0; i--) REGISTER(others[i]) = stack_pop();
}
PORT(004abce0) { registers_pop(); }

/* A process's stack has an address and a step in one word: AR1 and R1. */
PORT(004abf50) { R1 = R0 >> 24; AR1 = R0 & 0xFFFFFF; }
