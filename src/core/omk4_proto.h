/*
 * OpenMK4 - The player's own copy of a prototype of Mortal Kombat 4 for the Dreamcast, of 13 October 1998: its models, and the lists of what its
 * arenas are made of. It was never sold. Its fighters are those that Mortal Kombat Gold got a year later, but its arenas have more and
 * larger pictures.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PROTO_H
#define OMK4_PROTO_H

#include "omk4_gold.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Omk4Proto Omk4Proto;

/* `path` is its program, MK4S4FL.elf, or a folder that has it, there or in EXE. The models are in GEOFL, beside the program or beside its folder.
 * If this is something else, NULL, and `why` points to a sentence for the player. */
Omk4Proto *omk4_proto_open(const char *path, const char **why);
/* The same without a look at which program it is. The tests' are made up. */
Omk4Proto *omk4_proto_open_any(const char *path, const char **why);
void       omk4_proto_close(Omk4Proto *proto);

/* A part of the program as it lies in the Dreamcast's memory, with the lists. The first byte has the address OMK4_PROTO_LISTS. */
#define OMK4_PROTO_LISTS     0x8CE5C000u
#define OMK4_PROTO_LISTS_END 0x8CE84000u
const uint8_t *omk4_proto_lists(const Omk4Proto *proto, size_t *bytes);

/* A model by its name without an ending, as those of Mortal Kombat Gold. HELL_GEO is one, too (omk4_lost.h). Flat pictures are only counted: they
 * have no triangles here. */
bool omk4_proto_model_read(Omk4Proto *proto, const char *name, Omk4GoldModel *model);
/* The same from the bytes of a file. */
bool omk4_proto_model_parse(const uint8_t *geo, size_t bytes, Omk4GoldModel *model);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_PROTO_H */
