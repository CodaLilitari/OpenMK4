/* The fighters that only Mortal Kombat Gold has, as an option: Kitana, Baraka, Mileena, Cyrax, Kung Lao and Sektor, from the player's own
 * Dreamcast disc: extras.roster.
 *
 * Both games go the same way, so whatever everybody does is the PC version's. What only these six have comes from two places. Their
 * moves are routines at the end of the files that have everybody's (shots.cpp, specials.cpp and so on). What those need, scripts, animations,
 * lists of parts and of buttons, is read from Gold's program, and stands in our memory at a fixed distance from where it is on the Dreamcast.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_ROSTER_H
#define OMK4_PORT_ROSTER_H

#include "game.h"

#ifdef OMK4_APART
/* ---- Gold's data in our memory ----------------------------------------------------------------------------------------- */

/* The game's own addresses begin at 0x00400000. What is below has been free so far. */
enum : uint32_t { GOLDS_FROM = 0x8C300000, GOLDS_TO = 0x8C590000, GOLDS_PLACE = 0x00170000 };
constexpr uint32_t golds(uint32_t address) { return address - GOLDS_FROM + GOLDS_PLACE; }
constexpr ref golds_ref(uint32_t address) { return golds(address) >> 2; }
static_assert(golds(GOLDS_TO) == 0x00400000);
/* A little more room below that. drawing.cpp: what stands for the head of a mesh that only Gold has. buttons.cpp: a list. fighters.cpp: when
 * something happened last. */
enum : uint32_t { GOLDS_MESH = 0x0016F000, GOLDS_BUTTONS = 0x0016F020, GOLDS_TIMES = 0x0016F040 };
static inline bool is_golds(uint32_t address) { return address - GOLDS_PLACE < GOLDS_TO - GOLDS_FROM; }

/* A routine that only Gold has is called by the address it has there, without the highest byte. None of MK4.EXE's is as low. */
enum : uint32_t { GOLDS_CODE = 0x0005D000, GOLDS_CODE_END = 0x00170000 };

extern bool roster_there;                          /* Gold's data have been read, */
extern bool roster_on;                             /* and the player wants the six */
void roster_take(void);                            /* extras.roster counts from now on */

/* Is this one of the six? The PC version has a Kitana, too. She moves like Sonya, and nobody can choose her. */
static inline bool from_gold(uint32_t character) {
    return roster_there && ((character > NOOB_SAIBOT && character <= SEKTOR) || (character == KITANA && roster_on));
}

enum { GOLDS_FIGHTERS = 6 };
extern const uint8_t golds_fighters[GOLDS_FIGHTERS];                                     /* in the order of their numbers */

/* A row of a table that has one for each character, and of others that are longer in Gold. What the PC version does not have is Gold's. */
ref by_character(uint32_t table, uint32_t character);
ref in_table(uint32_t table, uint32_t row);

/* A move with this bit is in one of Gold's lists (moves.cpp). */
enum : uint32_t { GOLDS_LISTS = 0x00800000, GOLDS_MOVES_1 = 0x8C3275F0, GOLDS_MOVES_2 = 0x8C32FB2C, GOLDS_MOVES_4 = 0x8C329080 };
enum : uint32_t { GOLDS_LOOKS = 0x8C32CB78 };      /* looks.cpp */
enum { FIRST_GOLDS_WEAPON = 112 };                 /* weapons.cpp: the kinds from here on */
enum : uint32_t { GOLDS_FINISH = 0x80, GOLDS_SCENE_FRAMES = 0x8C3160AC };                /* finishing_move: Gold's numbers begin here */

/* Five towers with other opponents (ladder.cpp). */
enum : uint32_t { GOLDS_TOWERS = 0x8C3247EC };
enum : uint32_t { GOLDS_PORTRAITS = 0x8C32E314 };  /* before a match of two: the models (versus.cpp) */

/* The theatre: pictures, dark and lit (theatre.cpp). */
enum : uint32_t { GOLDS_FACES = 0x8C3376E8 };
void golds_films_keep(uint8_t to[GOLDS_FIGHTERS]), golds_films_recall(const uint8_t from[GOLDS_FIGHTERS]);

/* The pages with their moves: a model, and what is seen of it (pause.cpp). */
enum : uint32_t { GOLDS_PAGES = 0x8C3366C8 };

/* Their names as text (options.cpp), and room for other words (pause.cpp). */
enum : uint32_t { GOLDS_NAMES = 0x0016F100, LONGEST_NAME = 12, GOLDS_WORDS = 0x0016F200 };

/* What a blow does to the opponent has a number (blows.cpp), and Gold has 14 more. */
enum { REACTIONS_HERE = 216, FIRST_NEW_REACTION = 193 };
enum : uint32_t { GOLDS_REACTIONS = 0x8C32AF18 };
constexpr uint32_t reaction(uint32_t in_gold) { return in_gold < FIRST_NEW_REACTION ? in_gold : REACTIONS_HERE + in_gold - FIRST_NEW_REACTION; }
constexpr uint32_t reaction_in_gold(uint32_t number) { return FIRST_NEW_REACTION + number - REACTIONS_HERE; }

/* For chance: one of the first characters, so many, or of these six. It is in R0. */
uint32_t any_fighter(uint32_t among);

/* Which of the two costumes. The PC version's fighters have a model for each player, and different colours. These have a model for each
 * costume, and two who are the same never wear the same one. */
uint32_t costume_now(uint32_t place);

/* Their sounds. The two games have the same numbers for those that both have. A call of banks_read() has GOLDS_BANKS and the character. */
enum : uint32_t { GOLDS_BANKS = 100, GOLDS_FIRST_SOUND = 7100 };
static inline uint32_t bank_of(uint32_t character) { return from_gold(character) ? GOLDS_BANKS + character : character; }
struct golds_sound { uint32_t number, loud; };
enum { GOLDS_MENU_SOUNDS = 1, GOLDS_FIRST_CHARACTER = 2 };                                /* of the banks on the disc */
bool golds_sound_in(uint32_t bank, uint32_t which, struct golds_sound *found);            /* false: there are no more */
uint32_t golds_voice(uint32_t character, uint32_t occasion);                              /* the number of a sound, or 0 */
uint32_t golds_sound_2(uint32_t which);            /* the PC version's second list goes on */

/* Its films (engine.cpp). For film_plays() they begin at GOLDS_FILMS: three first ones, and then a story and an end for each character. */
enum : uint32_t { GOLDS_FILMS = 100, GOLDS_STORIES = GOLDS_FILMS + 3, GOLDS_ENDS = GOLDS_FILMS + 26 };
const char *golds_film(uint32_t which);            /* the name on the disc. NULL: there is none */

uint32_t golds_name(uint32_t character);          /* wings.cpp: the number of the sound with his name */

/* Parts of their moves that other files need, too. */
void blades_out(void), blades_in(void);            /* specials.cpp: Baraka's */
void into_right_hand(void), lets_copies_go(void), bare_head(void), hat_again(void), door_opens(void);      /* shots.cpp */
void other_light(void);                            /* effects_moves.cpp */
void tears(void);                                  /* own_moves.cpp */
void pieces_burn(void);                            /* effects.cpp */
void screen_gets_light(void);                      /* credits.cpp */
void finish_him_again(void);                       /* fatalities.cpp */
#else
static inline bool from_gold(uint32_t) { return false; }
static inline ref by_character(uint32_t table, uint32_t character) { return REF(table) + character; }
static inline uint32_t golds_name(uint32_t) { return 0; }
static inline ref in_table(uint32_t table, uint32_t row) { return REF(table) + row; }
static inline uint32_t bank_of(uint32_t character) { return character; }
static inline uint32_t any_fighter(uint32_t among) { return random_below(R0 = among); }
#endif
#endif
