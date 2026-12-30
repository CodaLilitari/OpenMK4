/*
 * OpenMK4 - The player's own copy of Mortal Kombat Gold, the Dreamcast game of 1999: its disc, and the models on it.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_GOLD_H
#define OMK4_GOLD_H

#include "omk4_esf.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the disc ---- */

typedef struct Omk4GoldDisc Omk4GoldDisc;

/* `path` is a .chd or .gdi image, or a folder with the files of the disc. It has to be the US version, V1.006. If not, NULL, and `why`
 * points to a sentence for the player. */
Omk4GoldDisc *omk4_gold_open(const char *path, const char **why);
/* The same without a look at which game it is. The tests' discs are made up. */
Omk4GoldDisc *omk4_gold_open_any(const char *path, const char **why);
void          omk4_gold_close(Omk4GoldDisc *disc);
/* All of a file, by its name on the disc. From malloc, or NULL. */
uint8_t *omk4_gold_read(Omk4GoldDisc *disc, const char *name, size_t *bytes);
/* One that is too long to be read at once: a film. */
enum { OMK4_GOLD_SECTOR = 2048 };
typedef struct Omk4GoldFile {
    uint32_t lba, bytes;
    void    *file; /* if the disc is a folder */
} Omk4GoldFile;
bool omk4_gold_file_open(Omk4GoldDisc *disc, const char *name, Omk4GoldFile *file);
bool omk4_gold_file_read(Omk4GoldDisc *disc, const Omk4GoldFile *file, uint32_t sector, uint8_t to[OMK4_GOLD_SECTOR]);
void omk4_gold_file_close(Omk4GoldFile *file);
/* Any file of the player's. `path` is UTF-8. From malloc, or NULL. */
uint8_t *omk4_file_read_all(const char *path, size_t *bytes);
/* The program 1ST_READ.BIN, which belongs to the disc. */
const uint8_t *omk4_gold_program(const Omk4GoldDisc *disc, size_t *bytes);

/* ---- models: NAME.GEO has their meshes, NAME.IMG their textures ---- */

typedef struct Omk4GoldCorner {
    float normal[3];
    float place[3]; /* x to the right, y down, z away */
    float u, v;     /* 0 to 1 */
} Omk4GoldCorner;

typedef enum Omk4GoldMode {
    OMK4_GOLD_SOLID = 0,
    OMK4_GOLD_CUT_OUT = 1, /* what is transparent on the page is not there */
    OMK4_GOLD_ADDED = 2,   /* to what is behind it */
    OMK4_GOLD_DARKENS = 3  /* what is behind it, the more the brighter it is itself: a shadow. Only pictures do */
} Omk4GoldMode;

typedef struct Omk4GoldRun { /* triangles with the same page and mode */
    uint32_t first, count;   /* in `index` */
    uint8_t  page, mode;
} Omk4GoldRun;

typedef struct Omk4GoldMesh {
    bool     flat; /* a picture that faces the camera: a rectangle */
    uint8_t  kind; /* 1 and 2: the light falls on it */
    uint32_t first_run, runs;
} Omk4GoldMesh;

typedef struct Omk4GoldPage {
    uint32_t width, height;
    uint8_t *rgba; /* alpha is 0 or 255 */
} Omk4GoldPage;

enum { OMK4_GOLD_PAGES = 3 };                      /* the disc's have two at most, and those of the prototype (omk4_proto.h) three */
typedef struct Omk4GoldModel {
    uint32_t        meshes, runs, corners, indices, pages;
    Omk4GoldMesh   *mesh;
    Omk4GoldRun    *run;
    Omk4GoldCorner *corner;
    uint32_t       *index;
    Omk4GoldPage    page[OMK4_GOLD_PAGES];
} Omk4GoldModel;

/* `name` without an ending. */
bool omk4_gold_model_read(Omk4GoldDisc *disc, const char *name, Omk4GoldModel *model);
/* The same from the two files' bytes. */
bool omk4_gold_model_parse(const uint8_t *geo, size_t geo_bytes, const uint8_t *img, size_t img_bytes, Omk4GoldModel *model);
void omk4_gold_model_free(Omk4GoldModel *model);

/* ---- sounds ---- */

/* The program knows 25 banks: 0 for all fights, 1 for the menus, and then one for each character. */
enum { OMK4_GOLD_BANKS = 25 };
/* Gives each of a bank's sounds with the number that the PC version's have in the names of their files (pcmkNNNN.esf). */
typedef void Omk4GoldSound(void *user, uint32_t number, const Omk4PcmBuffer *sound);
bool omk4_gold_bank_read(Omk4GoldDisc *disc, uint32_t bank, Omk4GoldSound *give, void *user);
/* The same from the bytes of a .KAT file. `numbers` has one for each sound. */
bool omk4_gold_bank_parse(const uint8_t *kat, size_t bytes, const uint32_t *numbers, uint32_t count, Omk4GoldSound *give, void *user);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_GOLD_H */
