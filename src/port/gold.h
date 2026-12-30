/* The graphics of Mortal Kombat Gold in the PC version's fights, from the player's own Dreamcast disc: extras.gold.
 *
 * Both games came from the same arcade game. Their fighters have the same bones, and most of their models' files the same names, but
 * Gold's have seven to ten times as many triangles. So the PC version's game goes on as ever, and where it draws a mesh that has a
 * twin on the disc, that one is shown. The arenas are Gold's as a whole.
 *
 * This is only about what is seen. Nothing here writes into the game's memory, and a fight goes the same way with it and without.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_GOLD_H
#define OMK4_PORT_GOLD_H

#ifdef OMK4_APART
#include "engine.h"
#include "game.h"

struct gold_mesh { uint16_t file, number; };
enum { GOLD_AT_ONCE = 2 };                         /* some of the PC version's meshes are two of Gold's */
/* What stands for a mesh of the PC version's, and how many: 0 if there is nothing on the disc for it. */
int gold_twins(uint32_t model_record, uint32_t number, struct gold_mesh found[GOLD_AT_ONCE]);
enum { GOLD_HIDES = -1 };                          /* or this: Gold has nothing there, and the PC version's is not to be seen either */
int gold_only(uint32_t model_record, uint32_t number, struct gold_mesh *found);        /* a model that only Gold has (roster.h): the mesh's kind, or -1 */
uint32_t gold_file_named(const char *name);        /* for omk4_port_gold_file(): the number of the file with this name on the disc */

bool gold_has_plates(uint32_t file);               /* a cyborg's body, with the plates of omk4_gold_ours.h */
float gold_nearer(uint32_t file);                  /* a mesh from this file has to be so much nearer than it is: 256 for each of the game's units */
/* An empty place for one more in this picture, or NULL. */
Omk4PortPiece *gold_piece(struct gold_mesh mesh);

struct gold_place { float turn[9], place[3]; };    /* as the camera sees it, in the game's units */
bool gold_is_there(void);                          /* a disc, whatever it is wanted for */
bool gold_has_file(uint32_t file);                 /* it can be shown. The first time it is read, which takes a moment */
/* gold_arenas.cpp: where the lists of their parts are, Gold's program or a piece of the prototype's (omk4_proto.h), or null; and a frame has gone by. */
void gold_arenas_program(const uint8_t *program, size_t bytes), gold_arenas_prototype(const uint8_t *lists, size_t bytes), gold_arenas_tick(void);
bool gold_arena_light(uint32_t arena, float light[8]);                                   /* of one that only Gold has: words 7 to 14 of its record */
void gold_arena_begins(uint32_t arena);            /* the PC version has put this one up */
bool gold_has_arena(void);
void gold_arena(const struct gold_place *from, float light, float wheel);              /* where its first part hangs, and how far the Prison's wheel has turned */

void gold_file_comes(uint32_t model_record);       /* the PC version has read a model */
void gold_frame(bool drawn, bool paused);
int32_t gold_pieces(const Omk4PortPiece **first);  /* so many are in this picture */
int32_t gold_made_after(int32_t piece);            /* and when this one was made, there were so many triangles */
bool host_has_gold(uint32_t file);                 /* engine.cpp */
int host_gold_mesh(uint32_t file, uint32_t mesh);
void roster_program(const uint8_t *program, size_t bytes);                               /* roster.cpp: there is another disc, or none */
void roster_forget(void);                          /* and the game's memory is a new one */
#endif
#endif
