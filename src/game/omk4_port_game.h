/*
 * OpenMK4 - The 1998 game itself (src/port) on this engine's screen, speakers and buttons, with a menu in its style.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_GAME_H
#define OMK4_PORT_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "omk4_audio.h"
#include "omk4_config.h"
#include "omk4_fsys.h"
#include "omk4_input.h"
#include "omk4_renderer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Omk4PortGame Omk4PortGame;

typedef enum Omk4PortWish {
    OMK4_WISH_SETTINGS, /* they have changed: to be applied and kept */
    OMK4_WISH_GRAPHICS, /* the engine's own menu for these */
    OMK4_WISH_FILES,    /* and the one for the game's files */
    OMK4_WISH_GOLD,     /* the disc of Mortal Kombat Gold has to be chosen: then omk4_port_game_gold() */
    OMK4_WISH_PROTOTYPE, /* the prototype's program has to be chosen: then omk4_port_game_prototype() */
    OMK4_WISH_LEAVE
} Omk4PortWish;

typedef struct Omk4PortGameParts {
    Omk4Renderer          *renderer;
    Omk4Audio             *audio; /* or NULL */
    Omk4Input             *input;
    Omk4Config            *cfg;
    const Omk4FsysArchive *fsys;
    const char            *data_dir;  /* with MK4.EXE and the films */
    const char            *kept_path; /* where the best players and what they have unlocked are kept, or NULL */
    bool                   films;
    void                  *user;
    /* Waits for the next 60th of a second and looks at the window and the buttons. False: the player leaves. */
    bool (*tick)(void *user);
    /* The picture is complete and can be shown. */
    void (*show)(void *user);
    void (*wishes)(void *user, Omk4PortWish wish);
} Omk4PortGameParts;

/* Is there an MK4.EXE it can play? Only the one from the 1998 CD will do. `why_not` may be NULL. */
bool omk4_port_game_can_play(const char *data_dir, const char **why_not);

/* There is one game at a time. NULL if it can't be played. */
Omk4PortGame *omk4_port_game_create(const Omk4PortGameParts *parts);
void          omk4_port_game_destroy(Omk4PortGame *game);

/* One 60th of a second. `enter` is that key's own meaning in the game's menus, besides what it is bound to. What is not drawn, because
 * the engine is late, costs less. */
void omk4_port_game_step(Omk4PortGame *game, bool enter, bool drawn);
/* The game's picture, and its menu above that, between the renderer's begin_frame and end_frame. */
void omk4_port_game_draw(Omk4PortGame *game);

/* The settings have changed somewhere else. */
void omk4_port_game_settings(Omk4PortGame *game);

/* The player has chosen this as the disc of Mortal Kombat Gold, and wants its graphics. False if it isn't: the menu says why. */
bool omk4_port_game_gold(Omk4PortGame *game, const char *path);
/* Does it look like one? */
bool omk4_port_game_is_gold(const char *path);
/* The same for the prototype of Mortal Kombat 4 for the Dreamcast: its program, or a folder with that. */
bool omk4_port_game_prototype(Omk4PortGame *game, const char *path);
bool omk4_port_game_is_prototype(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_PORT_GAME_H */
