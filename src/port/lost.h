/* Arenas beyond the ten of 1998 (lost.cpp). Which ones there are stands in extras.h.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_LOST_H
#define OMK4_PORT_LOST_H

#ifdef OMK4_APART
#include "extras.h"
#include "game.h"

ref lost_arena(uint32_t arena);                    /* the record of one that has none in the game */
fixed arena_room(uint32_t arena);                  /* and so far from the middle the fighters can go there */
uint32_t lost_arena_name(uint32_t arena);          /* for the practice menu */
#endif
#endif
