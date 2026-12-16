/*
 * OpenMK4 — Authentic MK4 Fighter Movesets, Weapons, Specials, Fatalities,
 *           and Audio/Movie Catalogs.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_MOVES_H
#define OMK4_MOVES_H

#include "omk4_sim_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Direction token for special move motion recognizer (relative to facing). */
typedef enum Omk4MotionDir {
    OMK4_MDIR_NONE = 0,
    OMK4_MDIR_BACK,
    OMK4_MDIR_FWD,
    OMK4_MDIR_DOWN,
    OMK4_MDIR_UP
} Omk4MotionDir;

typedef struct Omk4MoveFrameData {
    Omk4MoveId    id;
    const char   *name;
    int32_t       startup;       /* Frames before hitbox activates */
    int32_t       active;        /* Hitbox active frames */
    int32_t       recovery;      /* Recovery frames after active */
    int32_t       damage;        /* 16.16 HP damage (65536 = 100%) */
    int32_t       chip_damage;   /* 16.16 HP chip damage on block */
    int32_t       hitstun;       /* Frames opponent is stunned on hit */
    int32_t       blockstun;     /* Frames opponent is stunned on block */
    int32_t       knockback_x;   /* Horizontal knockback velocity (16.16) */
    int32_t       launch_y;      /* Vertical launch velocity (16.16, 0=grounded) */
    int32_t       reach_x;       /* Horizontal reach from attacker center (16.16) */
    int32_t       reach_z;       /* Depth tolerance for 3D hit check (16.16) */
    Omk4HitHeight height;
    int32_t       knocks_down;   /* 1 = knockdown (sweep / roundhouse / throw) */
    int32_t       disarms;       /* 1 = knocks weapon out of opponent's hand */
    int32_t       hitstop;       /* Impact freeze frames */
    uint32_t      sfx_swing;     /* pcmkNNNN.esf ID on swing */
    uint32_t      sfx_hit;       /* pcmkNNNN.esf ID on hit */
} Omk4MoveFrameData;

typedef struct Omk4SpecialMoveDef {
    const char          *name;
    const char          *cmd_hint;    /* e.g. "B, B, LP" */
    Omk4MotionDir        dir1;        /* First required direction */
    Omk4MotionDir        dir2;        /* Second required direction */
    uint32_t             button_mask; /* Triggering button (LP/HP/LK/HK/RUN) */
    Omk4SpecialArchetype archetype;
    int32_t              startup;
    int32_t              active;
    int32_t              recovery;
    int32_t              damage;
    int32_t              chip_damage;
    int32_t              proj_speed;  /* 16.16 horizontal speed */
    uint32_t             color_rgba;
    uint32_t             sfx_id;
} Omk4SpecialMoveDef;

typedef struct Omk4FatalityDef {
    const char *name;
    const char *cmd_hint;
    uint32_t    color_rgba;
    uint32_t    sfx_id;
} Omk4FatalityDef;

typedef struct Omk4FighterCombatProfile {
    Omk4FighterId      id;
    const char        *weapon_name;
    int32_t            weapon_damage_bonus; /* 16.16 extra damage */
    int32_t            weapon_reach_bonus;  /* 16.16 extra reach */
    uint32_t           weapon_color_rgba;
    int32_t            walk_speed;          /* 16.16 per tick */
    int32_t            run_speed;           /* 16.16 per tick */
    int32_t            jump_vel;            /* 16.16 upward velocity */
    uint32_t           accent_rgba;         /* Signature HUD/aura/portrait color */
    Omk4SpecialMoveDef specials[2];
    Omk4FatalityDef    fatality;
} Omk4FighterCombatProfile;

typedef struct Omk4MovieEntry {
    const char *filename;
    const char *title;
    const char *category; /* "Cinematic", "Bio", "Ending" */
} Omk4MovieEntry;

/* Core ESF sound cue IDs verified present in CD FILESYS.DAT (pcmkNNNN.esf). */
enum {
    OMK4_SFX_WHOOSH_LIGHT   = 21u,
    OMK4_SFX_WHOOSH_HEAVY   = 24u,
    OMK4_SFX_HIT_LIGHT      = 30u,
    OMK4_SFX_HIT_HEAVY      = 35u,
    OMK4_SFX_HIT_UPPERCUT   = 40u,
    OMK4_SFX_BLOCK          = 45u,
    OMK4_SFX_SWEEP_FALL     = 50u,
    OMK4_SFX_WEAPON_DRAW    = 60u,
    OMK4_SFX_WEAPON_HIT     = 65u,
    OMK4_SFX_MENU_CONFIRM   = 74u,
    OMK4_SFX_MENU_NAV       = 160u,
    OMK4_SFX_FIREBALL       = 100u,
    OMK4_SFX_ICE_BLAST      = 110u,
    OMK4_SFX_SPEAR          = 120u,
    OMK4_SFX_LIGHTNING      = 130u,
    OMK4_SFX_TELEPORT       = 140u,
    OMK4_SFX_THROW_CRUNCH   = 150u,
    OMK4_SFX_BLOOD_SPLASH   = 200u,
    OMK4_SFX_PROP_IMPACT    = 210u,
    OMK4_SFX_MAX_DAMAGE     = 300u,
    OMK4_SFX_ROUND_ANNOUNCE = 600u,
    OMK4_SFX_FIGHT_ANNOUNCE = 610u,
    OMK4_SFX_FINISH_HIM     = 700u,
    OMK4_SFX_FATALITY_STING = 800u,
    OMK4_SFX_VICTORY_STING  = 900u,
    OMK4_SFX_FLAWLESS       = 1000u
};

const Omk4MoveFrameData        *omk4_move_frame_data(Omk4MoveId move_id);
const Omk4FighterCombatProfile *omk4_fighter_combat_profile(Omk4FighterId id);
const Omk4MovieEntry           *omk4_movie_catalog(uint32_t *out_count);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_MOVES_H */
