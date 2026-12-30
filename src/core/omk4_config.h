/*
 * OpenMK4 - Portable INI configuration (openmk4.cfg).
 */
#ifndef OMK4_CONFIG_H
#define OMK4_CONFIG_H

#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Omk4VideoMode {
    OMK4_VIDEO_CLASSIC_4_3   = 0,
    OMK4_VIDEO_ENHANCED_16_9 = 1
} Omk4VideoMode;

typedef enum Omk4FilterMode {
    OMK4_FILTER_NEAREST  = 0,
    OMK4_FILTER_BILINEAR = 1
} Omk4FilterMode;

typedef enum Omk4VsyncMode {
    OMK4_VSYNC_OFF      = 0,
    OMK4_VSYNC_ON       = 1,
    OMK4_VSYNC_ADAPTIVE = 2  /* SwapInterval(-1) with automatic fallback to ON */
} Omk4VsyncMode;

typedef enum Omk4Action {
    OMK4_ACT_UP = 0,
    OMK4_ACT_DOWN,
    OMK4_ACT_LEFT,
    OMK4_ACT_RIGHT,
    OMK4_ACT_HP,
    OMK4_ACT_LP,
    OMK4_ACT_HK,
    OMK4_ACT_LK,
    OMK4_ACT_BLK,
    OMK4_ACT_RUN,
    OMK4_ACT_START,
    OMK4_ACT_SELECT,
    OMK4_ACT_SIDESTEP_UP,
    OMK4_ACT_SIDESTEP_DOWN,
    OMK4_ACTION_COUNT
} Omk4Action;

typedef struct Omk4VideoConfig {
    Omk4VideoMode  mode;
    uint32_t       width;
    uint32_t       height;
    uint32_t       classic_internal_width;  /* 320 or 640 */
    uint32_t       classic_internal_height; /* 240 or 480 */
    bool           fullscreen;
    bool           vsync;
    Omk4VsyncMode  vsync_mode;              /* 0=OFF, 1=ON, 2=ADAPTIVE */
    bool           low_latency_sync;        /* 1-frame GPU fence for minimal input lag */
    bool           integer_scale;
    bool           scanlines;
    Omk4FilterMode filter_mode;
    uint32_t       msaa_samples;            /* 0 (OFF), 2, 4, or 8 */
    bool           fxaa;                    /* Post-process FXAA 3.11 High Quality */
    uint32_t       anisotropy;              /* 1, 2, 4, 8, or 16 */
    uint32_t       render_scale_pct;        /* 100, 125, 150, 200 (SSAA supersampling) */
    bool           bloom;                   /* Multi-pass HDR bloom on flames & projectiles */
    uint32_t       sharpen_pct;             /* Contrast Adaptive Sharpening (CAS) 0..100 */
    bool           enhanced_lighting;       /* Smooth normals + Blinn-Phong + rim + ACES */
    bool           texture_upscale;         /* Real-time GPU edge-aware sharpen on 1998 tex */
    bool           dump_textures;
    char           texture_pack_dir[OMK4_MAX_PATH];
    char           dump_textures_dir[OMK4_MAX_PATH];
} Omk4VideoConfig;

typedef struct Omk4AudioConfig {
    uint32_t master_volume; /* 0..100 */
    uint32_t sfx_volume;    /* 0..100 */
    uint32_t music_volume;  /* 0..100 */
    uint32_t voice_volume;  /* 0..100 */
    bool     muted;
} Omk4AudioConfig;

typedef struct Omk4PlayerBindings {
    int32_t key_scancode[OMK4_ACTION_COUNT]; /* SDL_Scancode numeric value */
    int32_t pad_button[OMK4_ACTION_COUNT];   /* SDL_GamepadButton numeric value (-1 = unbound) */
    int32_t gamepad_index;                   /* -1 = auto */
} Omk4PlayerBindings;

typedef struct Omk4NetConfig {
    uint32_t input_delay;           /* 0..6 frames */
    uint32_t max_rollback;          /* 1..12 frames */
    uint16_t port;                  /* Default 19980 */
    uint16_t relay_port;
    uint32_t desync_check_interval; /* Frames between checksum exchanges */
    char     relay_host[256];
} Omk4NetConfig;

/* The 1998 game itself (src/port), which plays when the CD's MK4.EXE is there. Difficulty and rounds are below. */
typedef struct Omk4PlayConfig {
    bool     original;        /* false: the engine's own fight, as before */
    uint32_t continues;       /* 0..9 */
    bool     versus_screen;
    bool     blood;
    bool     easy_fatalities; /* "KEYB FRIENDLY" */
    bool     light_sourcing;
    bool     wide_screen;     /* Enhanced shows what is beside the 1998 picture, if the window has room for it */
    bool     arcade_effects;  /* what the arcade's board showed, and the PC version does not */
    bool     lost_arenas;     /* The Skull, the cliff and hell can be chosen like any other arena */
    bool     gold_graphics;   /* fighters, weapons and arenas as in Mortal Kombat Gold, the Dreamcast game, */
    bool     gold_fighters;   /* and the fighters that only that game has, */
    bool     gold_arenas;     /* and its four arenas, */
    char     gold_disc[OMK4_MAX_PATH]; /* whose disc is there: a .chd or .gdi image, or a folder with its files */
    bool     cyborg_oil;      /* the cyborgs among those fighters bleed oil */
    bool     prototype_graphics; /* arenas as in a prototype for the Dreamcast, */
    char     prototype[OMK4_MAX_PATH]; /* whose program is there, or a folder with it */
} Omk4PlayConfig;

typedef struct Omk4Config {
    Omk4VideoConfig    video;
    Omk4AudioConfig    audio;
    Omk4PlayerBindings bindings[2]; /* 0 = P1, 1 = P2 */
    Omk4NetConfig      net;
    char               data_dir[OMK4_MAX_PATH];
    char               cd_cue_path[OMK4_MAX_PATH];
    char               override_dir[OMK4_MAX_PATH];
    uint32_t           difficulty;     /* 0..5 */
    uint32_t           round_time_sec; /* 99 default */
    uint32_t           rounds_to_win;  /* 2 default */
    Omk4PlayConfig     play;
} Omk4Config;

void omk4_config_set_defaults(Omk4Config *cfg);
Omk4Result omk4_config_load(Omk4Config *cfg, const char *path);
Omk4Result omk4_config_save(const Omk4Config *cfg, const char *path);
const char *omk4_action_name(Omk4Action action);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_CONFIG_H */
