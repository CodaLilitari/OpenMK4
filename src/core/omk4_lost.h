/*
 * OpenMK4 - Hell, as a place to fight in.
 *
 * ENDINGS_.GEO has it as the backdrop of Scorpion's ending: a strip of cracked rock, then lava, and a wall with pillars of skeletons behind it,
 * 25 units wide. An arena goes all the way round. So the same pictures are laid on other shapes: sixteen pieces of the wall in a ring, the lava
 * in front of them, and a floor in the middle. The pictures stay in the player's files, and what is made of them is made when it is wanted.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_LOST_H
#define OMK4_LOST_H

#include "omk4_fsys.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The pictures. The wall and the shore are as wide as one piece of the ring, and half of it. */
typedef enum Omk4HellPicture {
    OMK4_HELL_ABOVE, /* the upper half of the wall, */
    OMK4_HELL_BELOW, /* and the lower one */
    OMK4_HELL_LAVA,
    OMK4_HELL_SHORE, /* rock with lava at its upper edge */
    OMK4_HELL_ROCK,
    OMK4_HELL_PICTURES
} Omk4HellPicture;
/* Where one is: its page, and there its left, upper, right and lower edge, in texels. */
typedef struct Omk4HellTile { uint32_t page; float left, top, right, bottom; } Omk4HellTile;

typedef struct Omk4HellTriangle {
    float    place[3][3]; /* x to the right, y down, z away, in the game's units. Clockwise, as somebody in the middle sees it */
    float    uv[3][2];    /* in texels */
    uint32_t page;
    uint32_t mesh;        /* 0 the floor, 1 shore and lava, 2 the wall */
} Omk4HellTriangle;
enum { OMK4_HELL_MESHES = 3, OMK4_HELL_GROUND = 2 /* and so many of them are ground */, OMK4_HELL_MOST = 512 };

/* All of its triangles, mesh by mesh. How many there are. */
uint32_t omk4_hell_triangles(const Omk4HellTile tile[OMK4_HELL_PICTURES], Omk4HellTriangle to[OMK4_HELL_MOST]);

/* A model for the 1998 game, in the format of its .GEO files, out of the bytes of its ENDINGS_.GEO. Or in the format of the prototype for the
 * Dreamcast (omk4_proto.h), and out of that one's. From malloc, or NULL. */
uint8_t *omk4_hell_geo(const uint8_t *endings, size_t bytes, bool prototype, size_t *made);

/* A file for the 1998 game, by the full name that it has in FILESYS.DAT. No archive has a hell_geo.geo: that is the model from above. And the only
 * mesh of cliff_ge.geo becomes ground, like the floors of the game's own arenas. From malloc, or NULL if there is no such file. */
uint8_t *omk4_lost_file(const Omk4FsysArchive *fsys, const char *name, size_t *bytes);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_LOST_H */
