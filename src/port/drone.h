/* What the files about the computer's fighter share: drone.cpp, thinking.cpp, answers.cpp and goro.cpp.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef MKG_DRONE_H
#define MKG_DRONE_H

#include "game.h"

#define difficulty   GLOBAL(int32_t, 0x00538340u)      /* as set, from 0 */
#define decided      GLOBAL(uint32_t, 0x005383F8u)     /* he has thought of something */
#define fight_began  GLOBAL(uint32_t, 0x00536058u)     /* the frame it did */

/* drone.cpp */
void plan_take_up(void);
void note(uint32_t doing);
void go_on(void);
void take_up_and_go_on(void);
void drone_answers(void);
int  run_too_long(void);
void run_over(void);
void run_at_opponent(void);
int  opponent_does_one(void);
void in_the_air(void);
void then_12(void);
void near_enough(void);
void close_in(void);
void move_from_list(uint32_t list);
void move_b(void);
enum { RUNNING = REF(0x004FEBD0u), STARTS_TO_RUN = REF(0x004FEC48u) };              /* animations */

/* drone_moves.cpp: what he can do, and ways to wait. Those with a routine and a step come back to it. */
void one_of(uint32_t list);
void one_by_number(uint32_t list);
void run_up(uint32_t routine, uint32_t step, fixed distance, uint32_t frames);
void walk_up_to(void);
void walk_up(uint32_t routine, uint32_t step, fixed distance, uint32_t frames);
void go_back(uint32_t routine, uint32_t step, fixed distance, uint32_t frames);
void duck(void);
void leap_over(void);
void ducked_kick(void);
void look_out(void);
void watch(uint32_t routine, uint32_t on);
void stand_still(void);
void walk_away(void);
void walk_closer(void);
void missile_comes(void);
void own_missile_gone(void);
void wait_for_missile(void);
void wait_until_near(void);
void wait_out_blow(void);
void run_through(void);
void wait_for(uint32_t list);
void wait_while(uint32_t list);
void back_off_until(uint32_t list);
void opponent_moves(void);
void opponent_closing_in(void);
void opponent_ducks(void);
void opponent_rises(void);
void blow_would_land(void);
void from_edge(void);
void goro_instead(uint32_t where);

void jump_at_him(void);
void get_up(void);
void uppercut_him(void);
void knee_him(void);
void sweep_him(void);
void block_it(void);
void block_missile(void);
void throw_or_punch(void);
void throw_him(void);
void throw_or_knee(void);

/* thinking.cpp, answers.cpp, goro.cpp */
#define DRONE_BEGINS 0x004335E0u
void thinks(void);
void run_and_knee(void);
void run_and_punch(void);
void run_and_throw(void);
void run_and_throw_or_knee(void);
void run_and_strike(void);
void run_and_uppercut(void);
void run_and_think(void);
void run_blocking(void);
void jump_and_uppercut(void);
void jump_over(void);
void pause_and_run(void);
void after_missile(void);
void move_c(void);
void finish_him(void);
void may_miss_it(void);
void leap_or_air_move(void);
void may_finish_him(void);
#define GORO_THINKS 0x0043AAA0u
void weapons_hop(void);

#endif
