/* What the two files for choosing the characters share.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_CHOOSING_H
#define OMK4_PORT_CHOOSING_H
#include "game.h"

/* The places a frame can be at: 1 to 15 are characters, and the boxes follow. A pair's second begins somewhere else. */
enum { CHARACTERS = 15, RANDOM_ONE, ALL_IN_TURN, HIDDEN_ONE, LEFT_WING, RIGHT_WING = LEFT_WING + 4, WINGS_END = RIGHT_WING + 4 };
static inline uint32_t PLACE_2_OF(uint32_t side) { return side ? 4 : 2; }
enum { CHOOSING, CHOSEN };                         /* states */
enum { PLAYS = 1, STILL_CHOOSES = 2 };             /* first_human and second_human */
enum { BOARD = 6, FRAME_1, FRAME_2 };              /* kinds of objects */
enum {                                             /* ids of processes: of the first player, and the next is the second's */
    CONFIRMS = 21, BLINKS = 559, TURNS_TILE = 568, DRAWS = 573, TAKES_TURNS = 578, TIME_IS_UP = 594 };

#define place_1        GLOBAL(uint32_t, 0x00535F08u)
#define place_2        GLOBAL(uint32_t, 0x00535E10u)
#define state_1        GLOBAL(uint32_t, 0x0053FD08u)
#define state_2        GLOBAL(uint32_t, 0x00535E28u)
#define hidden_1       GLOBAL(uint32_t, 0x0053FD54u)
#define hidden_2       GLOBAL(uint32_t, 0x00538268u)
#define is_second_1    GLOBAL(uint32_t, 0x0053813Cu)
#define is_second_2    GLOBAL(uint32_t, 0x005382D4u)
#define seconds_left   GLOBAL(uint32_t, 0x00536064u)
#define SOUND_CHOSEN(side) GLOBAL(int16_t, 0x004E0860u + 4 * (side))

struct side {                                      /* a player's: routines, addresses of variables, and the kind of his frame */
    uint32_t confirms, settles;
    uint32_t human, place, state, hidden, is_second, not_yet, partner;
    uint32_t frame;
};
extern const struct side sides[2];

/* wings.cpp: the places behind the boxes are characters, too, if Gold's fighters are there. */
#ifdef OMK4_APART
bool is_on_wing(uint32_t place);
uint32_t places_on_wings(void);
uint32_t wing_character(uint32_t place);
uint32_t wing_name(uint32_t place);                /* the number of a sound */
uint32_t wing_tile(uint32_t place);                /* the number of the board's part */
uint32_t board_beside(uint32_t place), wing_beside(uint32_t place);                     /* the place next to it on the board, and the other way round */
fixed board_distance(void);                        /* of the camera */
void wings_add(void), wings_ready(void);           /* to the board AR0 */
void frame_fits(uint32_t place);                   /* the frame AR1, when it goes there */
void costume_shows(uint32_t side, bool other);     /* his tile is turned round now */
bool costume_turns(uint32_t side, uint32_t place); /* he gets the next one. False: as in the 1998 game */
void meat_stays_here(uint32_t side);
#else
static inline bool is_on_wing(uint32_t) { return false; }
static inline uint32_t places_on_wings(void) { return 0; }
static inline uint32_t wing_character(uint32_t) { return 0; }
static inline uint32_t wing_name(uint32_t) { return 0; }
static inline uint32_t wing_tile(uint32_t) { return 0; }
static inline uint32_t board_beside(uint32_t) { return 0; }
static inline uint32_t wing_beside(uint32_t) { return 0; }
static inline fixed board_distance(void) { return 10.0_f; }
static inline void wings_add(void) {}
static inline void wings_ready(void) {}
static inline void frame_fits(uint32_t) {}
static inline void costume_shows(uint32_t, bool) {}
static inline bool costume_turns(uint32_t, uint32_t) { return false; }
static inline void meat_stays_here(uint32_t) {}
#endif
static inline bool is_box(uint32_t place) { return place > CHARACTERS && !is_on_wing(place); }

void camera_comes(void);                           /* for process_call */
void both_choose_again(void);
void selection_begins(void);
void board_makes(void);
void put_at_place(void);
void frame_of(void);
void next_frame_1(void);
void next_frame_2(void);
void frames_show(void);                            /* selection.cpp, like the two below */
void player_chooses(uint32_t side);
void choice_counts(uint32_t side);
void is_choosing(void);
void all_have_chosen(void);
void hidden_ones(void);
void not_yet_had(void);
void choice_settles(uint32_t side);
void all_in_turn(void);
#endif
