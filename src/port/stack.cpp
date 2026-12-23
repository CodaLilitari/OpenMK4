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
