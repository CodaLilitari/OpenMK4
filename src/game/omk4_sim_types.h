/*
 * OpenMK4 — Pure Deterministic 64-bit Simulation Types
 *
 * ZERO global mutable state; ZERO pointers inside Omk4SimState; ZERO floating-
 * point state inside Omk4SimState (all physics/coords/health use exact 16.16
 * fixed-point int32_t matching MK4's 0x10000 = 1.0 scale).
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_SIM_TYPES_H
#define OMK4_SIM_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "omk4_assets.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed-point 16.16 scale matching original MK4 engine (0x10000 = 1.0). */
#define OMK4_FP_SHIFT          16
#define OMK4_FP_ONE            65536
#define OMK4_FP_HALF           32768
#define OMK4_MAX_HEALTH        65536   /* CD MK4 p1_hp/p2_hp = 0x10000 (100%) */
#define OMK4_MAX_STAMINA       65536   /* Run meter = 100% */
#define OMK4_MAX_DAMAGE_THRESH 26214   /* 40% single-combo Maximum Damage breaker */

/* Initial fight spacing verified against CD MK4 M6 trace_arcade.tsv. */
#define OMK4_START_X_P1       (-85196) /* -1.30 units */
#define OMK4_START_X_P2       ( 85196) /* +1.30 units */
#define OMK4_ARENA_MIN_X      (-262144)/* -4.00 units */
#define OMK4_ARENA_MAX_X      ( 262144)/* +4.00 units */
#define OMK4_ARENA_MIN_Z      (-98304) /* -1.50 units */
#define OMK4_ARENA_MAX_Z      ( 98304) /* +1.50 units */

#define OMK4_SIM_MAX_PLAYERS       2u
#define OMK4_SIM_INPUT_HIST        24u
#define OMK4_SIM_MAX_PROJECTILES   8u
#define OMK4_SIM_MAX_PROPS         4u
#define OMK4_SIM_MAX_PARTICLES     64u
#define OMK4_SIM_MAX_SOUND_EVENTS  16u
#define OMK4_SIM_TOWER_STAGES      7u
#define OMK4_SIM_KOMBAT_KODE_SLOTS 6u
#define OMK4_SIM_MOVIE_COUNT       35u

/* Deterministic 32-bit player input masks (aligned bit-for-bit with OMK4_BTN_*). */
enum {
    OMK4_SIM_BTN_UP            = (1u << 0),
    OMK4_SIM_BTN_DOWN          = (1u << 1),
    OMK4_SIM_BTN_LEFT          = (1u << 2),
    OMK4_SIM_BTN_RIGHT         = (1u << 3),
    OMK4_SIM_BTN_HP            = (1u << 4),
    OMK4_SIM_BTN_LP            = (1u << 5),
    OMK4_SIM_BTN_HK            = (1u << 6),
    OMK4_SIM_BTN_LK            = (1u << 7),
    OMK4_SIM_BTN_BLK           = (1u << 8),
    OMK4_SIM_BTN_RUN           = (1u << 9),
    OMK4_SIM_BTN_START         = (1u << 10),
    OMK4_SIM_BTN_SELECT        = (1u << 11),
    OMK4_SIM_BTN_SIDESTEP_UP   = (1u << 12),
    OMK4_SIM_BTN_SIDESTEP_DOWN = (1u << 13),
    OMK4_SIM_BTN_THROW         = (1u << 14),
    OMK4_SIM_BTN_WEAPON        = (1u << 15)
};

typedef enum Omk4GameMode {
    OMK4_MODE_ATTRACT  = 0,
    OMK4_MODE_ARCADE   = 1,
    OMK4_MODE_VERSUS   = 2,
    OMK4_MODE_PRACTICE = 3,
    OMK4_MODE_ONLINE   = 4
} Omk4GameMode;

typedef enum Omk4Screen {
    OMK4_SCREEN_BOOT_MOVIE = 0,
    OMK4_SCREEN_ATTRACT,
    OMK4_SCREEN_MAIN_MENU,
    OMK4_SCREEN_CHAR_SELECT,
    OMK4_SCREEN_TOWER,
    OMK4_SCREEN_VS_SCREEN,
    OMK4_SCREEN_FIGHT,
    OMK4_SCREEN_ENDING,
    OMK4_SCREEN_OPTIONS,
    OMK4_SCREEN_ONLINE_LOBBY,
    OMK4_SCREEN_MOVIE_THEATER,
    OMK4_SCREEN_PAUSE
} Omk4Screen;

typedef enum Omk4FightPhase {
    OMK4_FIGHT_ROUND_INTRO = 0,
    OMK4_FIGHT_ACTIVE,
    OMK4_FIGHT_FINISH_HIM,
    OMK4_FIGHT_FATALITY_EXEC,
    OMK4_FIGHT_ROUND_OVER,
    OMK4_FIGHT_MATCH_OVER
} Omk4FightPhase;

typedef enum Omk4PracticeDummyMode {
    OMK4_DUMMY_STAND = 0,
    OMK4_DUMMY_CROUCH,
    OMK4_DUMMY_BLOCK_ALL,
    OMK4_DUMMY_JUMP,
    OMK4_DUMMY_CPU,
    OMK4_DUMMY_MODE_COUNT
} Omk4PracticeDummyMode;

typedef enum Omk4FighterAction {
    OMK4_FSTATE_IDLE = 0,
    OMK4_FSTATE_WALK_FWD,
    OMK4_FSTATE_WALK_BACK,
    OMK4_FSTATE_RUN,
    OMK4_FSTATE_CROUCH,
    OMK4_FSTATE_JUMP,
    OMK4_FSTATE_SIDESTEP,
    OMK4_FSTATE_BLOCK_HIGH,
    OMK4_FSTATE_BLOCK_LOW,
    OMK4_FSTATE_ATTACK,
    OMK4_FSTATE_SPECIAL,
    OMK4_FSTATE_THROW,
    OMK4_FSTATE_THROWN,
    OMK4_FSTATE_WEAPON_DRAW,
    OMK4_FSTATE_PROP_PICKUP,
    OMK4_FSTATE_HITSTUN,
    OMK4_FSTATE_BLOCKSTUN,
    OMK4_FSTATE_FROZEN,
    OMK4_FSTATE_LAUNCHED,
    OMK4_FSTATE_KNOCKDOWN,
    OMK4_FSTATE_GETUP,
    OMK4_FSTATE_DIZZY,        /* Finish Him! state */
    OMK4_FSTATE_FATALITY_ACT,
    OMK4_FSTATE_FATALITY_VICTIM,
    OMK4_FSTATE_VICTORY,
    OMK4_FSTATE_KO
} Omk4FighterAction;

typedef enum Omk4MoveId {
    OMK4_MOVE_NONE = 0,
    OMK4_MOVE_HIGH_PUNCH,
    OMK4_MOVE_LOW_PUNCH,
    OMK4_MOVE_HIGH_KICK,
    OMK4_MOVE_LOW_KICK,
    OMK4_MOVE_UPPERCUT,
    OMK4_MOVE_SWEEP,
    OMK4_MOVE_ROUNDHOUSE,
    OMK4_MOVE_CROUCH_PUNCH,
    OMK4_MOVE_CROUCH_KICK,
    OMK4_MOVE_JUMP_PUNCH,
    OMK4_MOVE_JUMP_KICK,
    OMK4_MOVE_THROW,
    OMK4_MOVE_WEAPON_LIGHT,
    OMK4_MOVE_WEAPON_HEAVY,
    OMK4_MOVE_PROP_THROW,
    OMK4_MOVE_COMBO_LAUNCHER,
    OMK4_MOVE_COMBO_FINISHER,
    OMK4_MOVE_SPECIAL_1,
    OMK4_MOVE_SPECIAL_2,
    OMK4_MOVE_FATALITY,
    OMK4_MOVE_COUNT
} Omk4MoveId;

typedef enum Omk4HitHeight {
    OMK4_HIT_HIGH = 0,
    OMK4_HIT_MID,
    OMK4_HIT_LOW,
    OMK4_HIT_OVERHEAD,
    OMK4_HIT_UNBLOCKABLE
} Omk4HitHeight;

typedef enum Omk4SpecialArchetype {
    OMK4_SP_PROJECTILE = 0,
    OMK4_SP_SPEAR_PULL,
    OMK4_SP_ICE_FREEZE,
    OMK4_SP_TELEPORT_STRIKE,
    OMK4_SP_DASH_KICK,
    OMK4_SP_SLIDE,
    OMK4_SP_GROUND_POUND,
    OMK4_SP_WHIRLWIND,
    OMK4_SP_INVISIBILITY,
    OMK4_SP_SKY_STOMP
} Omk4SpecialArchetype;

typedef enum Omk4PropKind {
    OMK4_PROP_NONE = 0,
    OMK4_PROP_ROCK,
    OMK4_PROP_SKULL,
    OMK4_PROP_DROPPED_WEAPON
} Omk4PropKind;

typedef enum Omk4ParticleKind {
    OMK4_PART_NONE = 0,
    OMK4_PART_BLOOD,
    OMK4_PART_HIT_SPARK,
    OMK4_PART_BLOCK_SPARK,
    OMK4_PART_FIRE,
    OMK4_PART_ICE,
    OMK4_PART_LIGHTNING,
    OMK4_PART_DUST,
    OMK4_PART_BONE_GORE
} Omk4ParticleKind;

/* One deterministic audio trigger emitted by a simulation tick. */
typedef struct Omk4SoundEvent {
    uint32_t esf_id;     /* pcmkNNNN.esf sound ID from FILESYS.DAT */
    int32_t  pan_fp;     /* -65536 (left) .. 0 (center) .. +65536 (right) */
    int32_t  volume_fp;  /* 0 .. 65536 */
    int32_t  pitch_fp;   /* 65536 = 1.0x */
} Omk4SoundEvent;

/* Deterministic fighter state (no pointers, no floats). */
typedef struct Omk4FighterSim {
    int32_t  fighter_id;       /* Omk4FighterId 0..17 */
    int32_t  costume_idx;      /* 0=base, 1=alt, 2=third */
    int32_t  is_cpu;           /* 0=human, 1=AI */

    /* 16.16 fixed-point world coordinates and velocities */
    int32_t  x, y, z;
    int32_t  vx, vy, vz;
    int32_t  facing;           /* +1 = facing right (+X), -1 = facing left (-X) */

    /* Meters & rounds */
    int32_t  health;           /* 0 .. OMK4_MAX_HEALTH (65536) */
    int32_t  display_health;   /* Smoothly trails health for authentic red bar drain */
    int32_t  stamina;          /* 0 .. OMK4_MAX_STAMINA (65536) */
    int32_t  rounds_won;

    /* State & animation */
    int32_t  state;            /* Omk4FighterAction */
    int32_t  state_frame;      /* Ticks elapsed in current state */
    int32_t  state_duration;   /* Total duration of current timed state */
    int32_t  anim_clip;        /* Semantic animation clip ID (mapped to .AP0/.AP1) */
    int32_t  anim_frame;       /* Current animation frame index */

    /* Active combat move & combo state */
    int32_t  active_move;      /* Omk4MoveId */
    int32_t  move_hit_applied; /* 1 if current swing already connected */
    int32_t  combo_step;       /* Current dial-a-combo step (0..3) */
    int32_t  combo_window;     /* Remaining frames to chain next hit */
    int32_t  combo_hits;       /* Hits in current uninterrupted combo ON opponent */
    int32_t  combo_damage;     /* Accumulated 16.16 damage in current combo */
    int32_t  combo_banner_timer;/* Remaining ticks to show combo readout */
    int32_t  juggle_count;     /* Air hits received before touching ground */

    /* Status timers & equipment */
    int32_t  stun_frames;      /* Remaining hitstun/blockstun/freeze frames */
    int32_t  invuln_frames;    /* Wakeup/sidestep invulnerability frames */
    int32_t  invisible_frames; /* Reptile invisibility timer */
    int32_t  sidestep_dir;     /* -1 or +1 Z direction during sidestep */
    int32_t  weapon_drawn;     /* 1 if currently holding signature weapon */
    int32_t  weapon_dropped;   /* 1 if weapon is currently on arena floor */
    int32_t  holding_prop;     /* Prop index (0..3) or -1 */
    int32_t  last_damage_taken;
    int32_t  flawless_round;   /* 1 until any damage is taken this round */

    /* Input history ring for special move motion recognition */
    uint32_t prev_buttons;
    uint32_t input_hist[OMK4_SIM_INPUT_HIST];
    uint32_t input_hist_head;

    /* Deterministic AI state (when is_cpu == 1) */
    int32_t  ai_cooldown;
    int32_t  ai_plan;
    int32_t  ai_plan_timer;
} Omk4FighterSim;

/* Active special projectile / thrown arena object. */
typedef struct Omk4ProjectileSim {
    int32_t  active;
    int32_t  owner;            /* 0=P1, 1=P2 */
    int32_t  archetype;        /* Omk4SpecialArchetype or -1 for arena prop */
    int32_t  prop_kind;        /* Omk4PropKind if thrown prop */
    int32_t  x, y, z;
    int32_t  vx, vy, vz;
    int32_t  damage;
    int32_t  chip_damage;
    int32_t  ttl;
    uint32_t color_rgba;
    int32_t  radius;
    int32_t  special_slot;     /* 0 or 1 */
} Omk4ProjectileSim;

/* Interactive floor props (arena rocks, skulls, dropped fighter weapons). */
typedef struct Omk4ArenaPropSim {
    int32_t  active;
    int32_t  kind;             /* Omk4PropKind */
    int32_t  owner_fighter_id; /* For dropped weapon visual/damage lookup */
    int32_t  owner_slot;       /* 0 or 1 for dropped weapon, -1 for neutral */
    int32_t  x, y, z;
    int32_t  vx, vy, vz;
    int32_t  rot_bam;          /* 0..4095 BAM rotation */
} Omk4ArenaPropSim;

/* Deterministic visual particles (blood droplets, hit/block sparks, fire/ice). */
typedef struct Omk4ParticleSim {
    int32_t  active;
    int32_t  kind;             /* Omk4ParticleKind */
    int32_t  x, y, z;
    int32_t  vx, vy, vz;
    int32_t  life;
    int32_t  max_life;
    int32_t  size_fp;
    uint32_t color_rgba;
} Omk4ParticleSim;

/* Settings mirrored inside sim for Options screen editing. */
typedef struct Omk4SimOptions {
    int32_t  video_mode;       /* 0=Classic SW, 1=Classic Glide, 2=Enhanced 16:9 */
    int32_t  scanlines;        /* 0/1 */
    int32_t  sfx_volume;       /* 0..100 */
    int32_t  music_volume;     /* 0..100 */
    int32_t  difficulty;       /* 0=Very Easy .. 5=Ultimate */
    int32_t  round_time_sec;   /* 60, 99, 0=infinite */
    int32_t  rounds_to_win;    /* 1..3 (default 2) */
    int32_t  net_input_delay;  /* 0..6 */
    int32_t  practice_dummy;   /* Omk4PracticeDummyMode */
} Omk4SimOptions;

/* Complete self-contained deterministic MK4 simulation state.
 * Safe to memcpy for rollback snapshots and hash bit-for-bit! */
typedef struct Omk4SimState {
    uint32_t magic;            /* 0x344D4953 "SIM4" */
    uint32_t version;          /* 1 */
    uint64_t frame;            /* Monotonic 60 Hz frame counter */
    uint64_t rng_state;        /* Deterministic xorshift64* PRNG */

    /* High-level game flow */
    int32_t  screen;           /* Omk4Screen */
    int32_t  prev_screen;      /* For Pause/Options return */
    int32_t  mode;             /* Omk4GameMode */
    int32_t  screen_timer;     /* Frames spent in current screen */
    int32_t  boot_movie_idx;   /* 0=MIDWAY, 1=EURO, 2=INTRO */
    int32_t  attract_idle_frames;
    int32_t  pending_quit;

    /* Menus & selection cursors */
    int32_t  main_menu_cursor;
    int32_t  options_cursor;
    int32_t  pause_cursor;
    int32_t  pause_show_movelist;
    int32_t  theater_cursor;
    int32_t  online_cursor;
    int32_t  online_is_host;
    int32_t  online_ready;

    /* Character & stage selection */
    int32_t  cs_cursor[2];       /* 0..17 roster cursor */
    int32_t  cs_confirmed[2];    /* 0/1 locked in */
    int32_t  cs_costume[2];      /* 0..2 alt costume */
    int32_t  cs_secrets_unlocked;/* 1 unlocks Goro/Noob/Meat on grid */
    int32_t  cs_stage_select;    /* 1 when picking arena after chars */
    int32_t  selected_stage;     /* Omk4StageId 0..11 */
    int32_t  kombat_kodes[OMK4_SIM_KOMBAT_KODE_SLOTS];

    /* Arcade Kombat Tower progression */
    int32_t  tower_tier;         /* 0=Novice, 1=Warrior, 2=Master */
    int32_t  tower_index;        /* 0..OMK4_SIM_TOWER_STAGES-1 */
    int32_t  tower_opponents[OMK4_SIM_TOWER_STAGES];
    int32_t  tower_stages[OMK4_SIM_TOWER_STAGES];
    int32_t  arcade_score;
    int32_t  arcade_wins;

    /* Active fight state */
    int32_t  fight_tick;
    int32_t  fight_phase;        /* Omk4FightPhase */
    int32_t  phase_timer;
    int32_t  round_number;       /* 1..3 */
    int32_t  round_timer_sec;    /* 99..0 */
    int32_t  round_timer_sub;    /* 0..59 frames per second */
    int32_t  hitstop_frames;     /* Freeze frames on heavy impacts */
    int32_t  winner_slot;        /* -1=none/draw, 0=P1, 1=P2 */
    int32_t  fatality_performed; /* 0/1 */
    int32_t  max_damage_banner_timer;
    int32_t  announce_banner_id; /* 0=none, 1=ROUND, 2=FIGHT, 3=FINISH, 4=FATALITY, 5=WINS, 6=FLAWLESS, 7=MAX_DMG */
    int32_t  announce_banner_timer;
    int32_t  sky_darken_fp;      /* 0..65536 darkness during Fatality */

    /* Combatants & world entities */
    Omk4FighterSim    fighters[OMK4_SIM_MAX_PLAYERS];
    Omk4ProjectileSim projectiles[OMK4_SIM_MAX_PROJECTILES];
    Omk4ArenaPropSim  props[OMK4_SIM_MAX_PROPS];
    Omk4ParticleSim   particles[OMK4_SIM_MAX_PARTICLES];

    /* Deterministic 16.16 camera state */
    int32_t  cam_x, cam_y, cam_z;
    int32_t  cam_target_x, cam_target_y, cam_target_z;
    int32_t  cam_shake_frames;
    int32_t  cam_shake_mag;
    /* Retail round-start fly-in (0 = done/none, else Omk4CamIntro) */
    int32_t  cam_intro;
    int32_t  cam_intro_t;      /* frames since the round started */
    int32_t  cam_intro_v;      /* 16.16 speed (units or radians per frame) */
    int32_t  cam_intro_a;      /* 16.16 orbit angle (radians) */

    /* Options & UI sync */
    Omk4SimOptions options;
    int32_t  options_dirty;
    int32_t  rebind_request_player; /* -1 = none, 0 = P1, 1 = P2 */
    int32_t  rebind_request_slot;   /* 0..15 action slot */

    /* Media cues read by omk4_game presentation layer (suppressed during rollback) */
    int32_t        desired_cd_track; /* 0 = stop, 2..15 = CD track */
    int32_t        movie_playing;
    int32_t        movie_frame;
    int32_t        movie_subframe;   /* 4 sim ticks per 15fps ECM frame */
    char           movie_filename[32];
    uint32_t       sound_event_count;
    Omk4SoundEvent sound_events[OMK4_SIM_MAX_SOUND_EVENTS];

    /* Menu navigation repeat tracking (deterministic) */
    uint32_t prev_raw_buttons[OMK4_SIM_MAX_PLAYERS];
    int32_t  nav_repeat_timer[OMK4_SIM_MAX_PLAYERS];
} Omk4SimState;

#ifdef __cplusplus
}
#endif

#endif /* OMK4_SIM_TYPES_H */
