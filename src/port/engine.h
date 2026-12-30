/* The port as a part of OpenMK4's engine: Mortal Kombat 4 itself, in a block of memory of its own. Nothing of the player's MK4.EXE
 * runs. Only its data are read: tables, scripts and texts.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_ENGINE_H
#define OMK4_PORT_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the game asks for while a frame is made. `user` comes along each time. */
typedef struct Omk4PortHost {
    void *user;
    /* All of a file, by the full name it has in FILESYS.DAT. From malloc, or NULL if there is none. */
    uint8_t *(*file)(void *user, const char *name, size_t *bytes);
    /* `sound` is the number in the name of its file, pcmkNNNN.esf, and `loud` is up to 1. Each that begins has a voice of its own. */
    void (*sound)(void *user, uint32_t sound, float loud, uint32_t voice);
    void (*sound_ends)(void *user, uint32_t sound);            /* all that play it */
    void (*voice_ends)(void *user, uint32_t voice);
    void (*sounds_end)(void *user);
    void (*music)(void *user, uint32_t track, uint32_t seconds);                          /* of the CD, and after so many over again. 0 is silence */
    /* `name` is that of the film's file, from the first picture to the last. Comes back when it is over. true: somebody has ended it. */
    bool (*film)(void *user, const char *name, uint32_t first, uint32_t last, bool may_end);
    void (*pause)(void *user);                                 /* somebody has paused: until omk4_port_go_on() the fight stands still */
    void (*leave)(void *user);                                 /* somebody has chosen EXIT GAME */
    void (*fails)(void *user, const char *why);                /* must not come back */
    /* One of Mortal Kombat Gold's models will be wanted: omk4_port_gold_file() has its name. False: it is not on the disc. May be NULL. */
    bool (*gold)(void *user, uint32_t file);
    /* What kind of mesh one of them is: the first byte of its head. -1: there is none with this number. */
    int (*gold_mesh)(void *user, uint32_t file, uint32_t mesh);
    /* The sounds of one of that game's 25 banks will be wanted (omk4_gold_bank_read). Those from 1420 on are not in FILESYS.DAT. May be NULL. */
    void (*gold_bank)(void *user, uint32_t bank);
    /* One of its films, by its name on the disc (omk4_gold_film_open). 0: it is over, 1: somebody has ended it, -1: there is none. May be NULL. */
    int (*gold_film)(void *user, const char *name, bool may_end);
} Omk4PortHost;

/* Reads the data of an MK4.EXE. False, and a reason, if it is not the one from the 1998 CD. */
bool omk4_port_load(const uint8_t *exe, size_t bytes, const char **why);
void omk4_port_start(const Omk4PortHost *host);

/* For the Dreamcast game's graphics (extras.h): 1ST_READ.BIN from the disc of Mortal Kombat Gold, the US version 1.006. Its bytes have to
 * stay where they are. NULL: there is no such disc (any more). */
void omk4_port_gold(const uint8_t *program, size_t bytes);
/* The lists of the prototype for the Dreamcast (omk4_proto_lists), or NULL: there is none. A file whose name begins with a star is the prototype's. */
void omk4_port_prototype(const uint8_t *lists, size_t bytes);
/* The names of the models from it, as on the disc but without .GEO or .IMG. NULL behind the last one. */
const char *omk4_port_gold_file(uint32_t file);
/* That game's fighters take part. When extras.roster changes, it counts from the main menu on. */
bool omk4_port_roster(void);

/* What the player sets. The game takes it over whenever the main menu comes. */
typedef struct Omk4PortSettings {
    uint8_t level;                                 /* how hard: 0 to 5 */
    uint8_t rounds;                                /* somebody has to win so many */
    uint8_t continues;
    bool versus_screen;                            /* before each match */
    bool blood;
    bool lamps;                                    /* "light sourcing": fighters and weapons are lit from where the light is */
    bool easy_fatalities;                          /* "keyboard friendly" */
} Omk4PortSettings;
#define OMK4_PORT_SETTINGS_1998 {2, 2, 3, true, true, true, false}
void omk4_port_set(const Omk4PortSettings *settings);

/* The best players and what has been unlocked, to be kept until the next time. The first bytes are what the 1998 version keeps. */
enum { OMK4_PORT_KEPT_BYTES_1998 = 0x151, OMK4_PORT_KEPT_BYTES = OMK4_PORT_KEPT_BYTES_1998 + 6 };
void omk4_port_keep(uint8_t kept[OMK4_PORT_KEPT_BYTES]);
bool omk4_port_recall(const uint8_t *kept, size_t bytes);                             /* before the first frame. One of these two lengths */

enum {                                             /* what a player can hold */
    OMK4_PORT_UP = 1, OMK4_PORT_DOWN = 2, OMK4_PORT_LEFT = 4, OMK4_PORT_RIGHT = 8, OMK4_PORT_HIGH_PUNCH = 0x10, OMK4_PORT_BLOCK = 0x20,
    OMK4_PORT_HIGH_KICK = 0x40, OMK4_PORT_LOW_PUNCH = 0x100, OMK4_PORT_LOW_KICK = 0x200, OMK4_PORT_RUN = 0x400, OMK4_PORT_START = 0x1000,
    OMK4_PORT_KEY_9 = 0x2000, OMK4_PORT_KEY_10 = 0x4000
};
/* One 60th of a second. `enter` is the Enter key, which chooses in menus. What is not drawn costs less. */
void omk4_port_frame(const uint16_t held[2], bool enter, bool drawn);
/* A film or something else had the buttons. The game gets them when all have been let go. */
void omk4_port_wait_for_release(void);

/* Pauses the fight in the next frame, if there is one, as the start button does. While it stands still the game has to have its
 * frames all the same. The 1998 version can begin the match again, but its menu does not offer it. */
void omk4_port_wants_pause(void);
bool omk4_port_is_paused(void);
typedef enum Omk4PortGoOn { OMK4_PORT_CONTINUE, OMK4_PORT_MOVES_LIST, OMK4_PORT_MATCH_AGAIN, OMK4_PORT_QUIT_MATCH } Omk4PortGoOn;
void omk4_port_go_on(Omk4PortGoOn with);

/* What is to be seen: triangles, which are drawn one over the other in this order. */
typedef struct Omk4PortTriangle {
    int16_t place[3][2];                           /* on a screen of 640 by 480 */
    uint8_t texture[3][2];                         /* on its page */
    uint16_t depth;
    uint16_t colour[3];                            /* 5 bits each for red, green and blue. Without OMK4_PORT_SHADED the first counts for all */
    uint16_t how;
} Omk4PortTriangle;
enum {
    OMK4_PORT_PAGE = 15, OMK4_PORT_MORE_PAGE = 0x800,                             /* 16 farther on */
    OMK4_PORT_SHADED = 0x10, OMK4_PORT_UPRIGHT = 0x20,                            /* UPRIGHT: a rectangle from the first corner to the last */
    OMK4_PORT_MIXING = 0x180, OMK4_PORT_ADDED = 0x80, OMK4_PORT_CHECKED = 0x100, OMK4_PORT_HALF = 0x180,
    OMK4_PORT_FRONTS = 0x200, OMK4_PORT_BACKDROP = 0x400, OMK4_PORT_IN_ORDER = 0x800,                         /* only of pieces (below) */
    OMK4_PORT_FLASHED = 0x3000,                    /* so many times it gets the flash's colour (below): 0, or 0x1000 for once */
    OMK4_PORT_OILY = 0x4000                        /* a picture of blood, but this is oil */
};
enum { OMK4_PORT_PAGES = 32, OMK4_PORT_OWN_PAGE = 15 };                                /* OWN: the program's letters and the dragon for its menus */
typedef struct Omk4PortCorner {                    /* the same, but not rounded */
    float x, y;
    float away;                                    /* how far. The textures of a triangle whose corners differ are in perspective */
    float u, v;                                    /* in the middle of a texel is so many and a half */
    float behind;                                  /* how far, compared with pieces (below): 256 for each of the game's units. 0 is in front of
                                                      all of them, and below 0 behind */
} Omk4PortCorner;
typedef struct Omk4PortPiece {                     /* a mesh of one of the Dreamcast game's models */
    uint16_t file, mesh;
    uint16_t how;                                  /* OMK4_PORT_FLASHED; OMK4_PORT_OILY; OMK4_PORT_SHADED: the two lamps shine on it; OMK4_PORT_FRONTS: those of
                                                      its triangles that look away from the camera are not there; OMK4_PORT_BACKDROP: it is seen
                                                      only where nothing else is; OMK4_PORT_IN_ORDER: a flat picture. It hides only what is
                                                      before it in the order of the triangles */
    uint16_t depth;                                /* as a triangle's, */
    int32_t after;                                 /* and it follows so many of them, if it is a picture or does not hide what is behind it */
    float turn[9], place[3];                       /* to how the camera sees it: x to the right, y down, z away, 256 for each of the game's units */
    float light;                                   /* 0 to 1, for all of it */
    float dark[3], lamp[2][3], lamp_colour[2][3];  /* how bright it is where no lamp shines; where the lamps are, and their light */
} Omk4PortPiece;
typedef struct Omk4PortPicture {
    int32_t count;
    const Omk4PortTriangle *triangle;
    const Omk4PortCorner (*corner)[3];
    const uint16_t *order;                         /* the farthest comes first */
    const uint16_t *page[OMK4_PORT_PAGES];         /* 256 by 256, 5 bits for each colour. 0 is nothing at all */
    uint32_t changed;                              /* a bit for each page that has got something else since the last call */
    uint16_t flash;                                /* a colour. What it falls on is multiplied by it, */
    uint8_t flash_light;                           /* and is as bright as before if this is 128, or twice as bright */
    int32_t pieces;                                /* besides the triangles. What is nearer hides what is behind it */
    const Omk4PortPiece *piece;
} Omk4PortPicture;
Omk4PortPicture omk4_port_picture(void);
/* How many of these 640 points a wider screen has room for on each side. Only from the next frame on is something there. */
void omk4_port_widen(int32_t points);

/* A word of the game's memory, for traces and tests. */
uint32_t omk4_port_word(uint32_t address);
void omk4_port_set_word(uint32_t address, uint32_t value);

#ifdef __cplusplus
}
#endif
#endif
