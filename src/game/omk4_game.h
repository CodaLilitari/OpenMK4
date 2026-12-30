/*
 * OpenMK4 — Standalone Game Application (Core + Platform + Renderer + Audio +
 *           Deterministic Simulation + Rollback Netcode)
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_GAME_H
#define OMK4_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include "omk4_assets.h"
#include "omk4_audio.h"
#include "omk4_cdmusic.h"
#include "omk4_config.h"
#include "omk4_ecm.h"
#include "omk4_esf.h"
#include "omk4_fsys.h"
#include "omk4_importer.h"
#include "omk4_input.h"
#include "omk4_net.h"
#include "omk4_platform.h"
#include "omk4_renderer.h"
#include "omk4_sim.h"
#include "omk4_trace.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Omk4GameLaunchOpts {
    const char *data_dir;
    const char *cd_cue_path;
    const char *config_path;
    const char *override_dir;
    const char *replay_trace_path;
    const char *dump_trace_path;
    const char *screenshot_path;
    const char *dump_textures_dir;
    const char *texture_pack_dir;

    /* Network CLI options */
    bool        net_host;
    bool        net_join;
    bool        net_relay;
    uint16_t    net_port;
    const char *net_address;
    uint32_t    net_delay;
    uint32_t    net_max_rollback;
    uint32_t    net_room_code;

    /* Headless / automated verification options */
    bool        headless;
    uint64_t    headless_frames;
    uint64_t    seed;
    int         start_screen;   /* -1 = default boot, else Omk4Screen */
    bool        start_fight;
    int         p1_fighter;     /* Omk4FighterId */
    int         p2_fighter;     /* Omk4FighterId */
    int         stage_id;       /* Omk4StageId */
    int         video_mode;     /* -1 = config default, 0=SW, 1=Glide, 2=Enhanced */
    int         window_width;   /* 0 = config default */
    int         window_height;  /* 0 = config default */
    bool        scanlines;
    bool        fullscreen;
    bool        no_vsync;
    int         msaa_samples;     /* -1 = config default, else 0/2/4/8 */
    int         fxaa;             /* -1 = config default, 0=off, 1=on */
    int         anisotropy;       /* -1 = config default, else 1..16 */
    int         render_scale_pct; /* 0 = config default, else 50..200 */
    int         bloom;            /* -1 = config default, 0=off, 1=on */
    int         sharpen_pct;      /* -1 = config default, else 0..100 */
    int         enhanced_lighting;/* -1 = config default, 0=off, 1=on */
    bool        open_asset_setup; /* Launch directly into Asset Setup GUI */
    bool        open_graphics_menu; /* Launch directly into Graphics & RTX Settings */

    /* The ported 1998 game */
    bool        no_port;          /* the engine's own fight, even if there is an MK4.EXE to play */
    int         films;            /* -1 = unless headless, 0 = none, 1 = all */
    const char *port_keys;        /* "350-360:31": holds the key 0x31 from frame 350 to 360, for tests */
    const char *gold_disc;        /* Mortal Kombat Gold's disc, for its graphics in the 1998 game */
    const char *prototype;        /* and the prototype for the Dreamcast, for its arenas */
    const char *port_pokes;       /* "200-350:53849C=9": writes that word of the game's memory in these frames */
} Omk4GameLaunchOpts;

typedef struct Omk4Game Omk4Game;

void omk4_game_default_launch_opts(Omk4GameLaunchOpts *opts);

/* Parse full standalone openmk4 CLI arguments.
 * Returns 0 on success, 1 if --help printed (clean exit 0), -1 on error. */
int omk4_game_parse_cli(Omk4GameLaunchOpts *opts, int argc, char **argv);

/* Create and initialize all subsystems (assets, SDL3 window/GL, audio, input,
 * sim, optional trace replay/dumper, optional rollback netcode). */
Omk4Game *omk4_game_create(const Omk4GameLaunchOpts *opts);

/* Run the main 60 Hz fixed-timestep loop until quit or headless_frames done.
 * Returns 0 on success, non-zero on verification/desync error. */
int omk4_game_run(Omk4Game *game);

/* Execute a single deterministic simulation + presentation frame (for tests). */
bool omk4_game_step_and_render(Omk4Game *game);

/* Capture current rendered output to PNG (works in both windowed & headless). */
bool omk4_game_save_screenshot(Omk4Game *game, const char *path);

/* Accessors for tests & inspection. */
const Omk4SimState *omk4_game_sim(const Omk4Game *game);
Omk4SimState       *omk4_game_sim_mut(Omk4Game *game);
Omk4Renderer       *omk4_game_renderer(Omk4Game *game);
Omk4Input          *omk4_game_input(Omk4Game *game);
uint64_t            omk4_game_last_hash(const Omk4Game *game);
uint32_t            omk4_game_trace_mismatches(const Omk4Game *game);
bool                omk4_game_has_assets(const Omk4Game *game);
bool                omk4_game_plays_port(const Omk4Game *game); /* the 1998 game itself, not the engine's own fight */
bool                omk4_game_is_asset_setup_open(const Omk4Game *game);
bool                omk4_game_apply_asset_source(Omk4Game *game, const char *path);

void omk4_game_destroy(Omk4Game *game);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_GAME_H */
