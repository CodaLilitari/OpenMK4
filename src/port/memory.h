/* Memory for models, and the models in it.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_MEMORY_H
#define OMK4_PORT_MEMORY_H

#include "game.h"

/* What a block is for. The last one is given back when there is time. */
enum { MODEL_DATA = 1, FACES_READY = 2, NOT_NEEDED = 4 };
uint32_t memory_take(uint32_t owner, uint32_t bytes, uint32_t kind);       /* its address, which is written to `owner`, too */
void memory_give(uint32_t data);
void memory_give_kind(uint32_t kind);
void memory_begin(void);
void models_forget(void);
void leftovers_give(void);                         /* once a frame */
void faces_drop(ref part);                         /* the triangles that were made ready for a part */
void parts_drop(ref part);                         /* and for all that hang on it */

/* A model's file. All distances count from the place they stand at. */
struct mesh_head { uint16_t kind, count; int32_t corners, strips, faces; };
struct corner { int16_t x, y, z, normal_z, normal_x, normal_y; };
struct face { uint8_t page, unused, texture[3][2]; };
struct model_file { uint32_t magic; uint32_t pages; uint32_t bytes; };      /* then a mesh_head for each mesh */
/* Pages are 256 by 256, with five bits for each colour. They are unpacked in one place and then put into theirs. */
#define the_pages     GLOBAL(uint32_t, 0x00F83A00u)                                /* sixteen, one after the other */
#define UNPACKED_PAGE 0x00F4AF18u
#define six_bits_green GLOBAL(uint32_t, 0x004FDCCCu)       /* if the PC's screen has as many */
void page_put(uint32_t slot, int32_t x, int32_t y, int32_t width, int32_t height);
#ifdef OMK4_APART
/* Sixteen more, for what the PC version has no place for: a page without one shows whatever is on another. They are only used when the
 * original's are full. Their bookkeeping is behind the game's data, with engine.cpp's. */
enum : uint32_t { MORE_SLOTS = 16, MORE_PAGES = 0x01200000, MORE_TAKEN = 0x00FA0C00, MORE_CHANGED = 0x00FA0C40 };
/* And a second place for models, when the original's is full (memory.cpp). */
enum : uint32_t { MORE_MODELS = 0x01400000 };
static_assert(MORE_PAGES + MORE_SLOTS * 0x20000 <= MORE_MODELS && MORE_MODELS + 0x300000 <= MEMORY_BYTES);
#endif
enum { MODEL_NUMBERS = 111 };                      /* each model has one, whatever its colours are */
enum : uint32_t { MODEL_COLOURS = 0x00FA0B00 };    /* a byte for each number, also behind the game's data: which of the model's files it was read from */
enum : uint32_t { MORE_PARTICLES = 0x00FA1000 };   /* also of the engine's own: for 800, when effects take as many as on the arcade */
void frames_forget(void);                          /* unpacking.cpp */
ref animation_frame(ref animation, int32_t frame, int only_pose);

struct page_slot { uint16_t slot, same; };         /* where a page of the file is now, or 0xFFFF */

/* A model's record: a list of its files, and the one that has been read, or 0. */
struct file_entry { uint32_t name; uint16_t group, number; uint32_t far; };            /* far: its triangles go by their farthest corner */
struct model_record { uint32_t files, data; };
#endif
