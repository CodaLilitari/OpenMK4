/* The PC version's way to turn things: rotations of nine short numbers, with twelve bits behind the point.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_TURNS_H
#define OMK4_PORT_TURNS_H

#include "game.h"

#define COSINES 0x007AE080u                        /* 4,096 to a turn, with 28 bits behind the point */
struct turn { int16_t m[9]; uint16_t unused; };    /* row by row. 4,096 is one */
static_assert(sizeof(struct turn) == 20);
struct whole { int32_t x, y, z; };                 /* a place in the drawing's units: 256 of them are one of the game's, mostly */

#define turn_now GLOBAL(struct turn, 0x007AD870u)  /* what the routines below work with */
static inline void turn_use(const struct turn *t) { memcpy(turn_now.m, t->m, sizeof t->m); }

/* The turn below each part while one goes through an object, from the first part's on. */
#define TURN_STACK 0x00AB2798u
#define the_turns (&GLOBAL(struct turn, TURN_STACK))
#define spare_turn GLOBAL(struct turn, 0x00AB2718u)
#define SPARE_TURN 0x00AB2718u
#define camera_turn_drawn GLOBAL(struct turn, 0x00AB2758u)
#define camera_turn_back  GLOBAL(struct turn, 0x00AB2C18u)      /* the other way */

enum { NEW_TURN = 0x10, IS_TURNED = 0x20 };        /* in FLAGS */
/* Ways to make one from three angles. A part's flags name its own in their top byte; ROUND adds the ones for whole numbers. */
enum { UNLESS_ZERO = 0, ALWAYS = 8, ROUND = 16 };
#define TURN_WAYS 0x004F57F0u
void turn_by(uint32_t way);                        /* at AR0, from the angles at AR1 */
void turn_for_camera(ref turn, ref angles);

struct vector turned_place(const struct vector *v);                                 /* by turn_now */
struct whole turned_whole(int32_t x, int32_t y, int32_t z);
struct vector placed(ref turn, const struct vector *at, struct vector from);
void turn_times(const struct turn *by, struct turn *to);                            /* to = turn_now * by */
void turn_back(const struct turn *of, struct turn *to);                             /* the other way round */
void turn_stretch(struct turn *t, int32_t x, int32_t y, int32_t z);
void turn_mirror(struct turn *t);
int32_t cut_to_whole(double number);               /* towards zero, as C does it */
#endif
