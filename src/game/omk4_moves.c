/*
 * OpenMK4 — Authentic MK4 Fighter Combat Profiles, Frame Data, Specials,
 *           Fatalities, and 35-Movie ECM Catalog.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_moves.h"

#define C_RGBA(r, g, b, a) \
    (((uint32_t)(r)) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

static const Omk4MoveFrameData k_move_table[OMK4_MOVE_COUNT] = {
    /* NONE */
    { OMK4_MOVE_NONE, "None", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, OMK4_HIT_MID, 0, 0, 0, 0, 0 },
    /* HIGH PUNCH */
    { OMK4_MOVE_HIGH_PUNCH, "High Punch", 4, 4, 8,
      3600, 600, 14, 9, 16000, 0, 74000, 34000, OMK4_HIT_HIGH, 0, 0, 3,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_LIGHT },
    /* LOW PUNCH */
    { OMK4_MOVE_LOW_PUNCH, "Low Punch", 4, 4, 8,
      3000, 500, 12, 8, 13000, 0, 70000, 34000, OMK4_HIT_MID, 0, 0, 2,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_LIGHT },
    /* HIGH KICK */
    { OMK4_MOVE_HIGH_KICK, "High Kick", 6, 5, 11,
      5400, 900, 17, 11, 24000, 0, 86000, 36000, OMK4_HIT_HIGH, 0, 0, 4,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_HEAVY },
    /* LOW KICK */
    { OMK4_MOVE_LOW_KICK, "Low Kick", 5, 4, 10,
      4400, 700, 15, 10, 18000, 0, 82000, 36000, OMK4_HIT_MID, 0, 0, 3,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_LIGHT },
    /* UPPERCUT (D+HP): iconic massive launcher + disarm! */
    { OMK4_MOVE_UPPERCUT, "Uppercut", 6, 6, 18,
      9800, 1500, 28, 14, 34000, 42000, 82000, 38000, OMK4_HIT_HIGH, 1, 1, 7,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_UPPERCUT },
    /* SWEEP (B+LK): low knockdown */
    { OMK4_MOVE_SWEEP, "Sweep", 7, 5, 15,
      6200, 900, 26, 12, 16000, 12000, 90000, 38000, OMK4_HIT_LOW, 1, 0, 5,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_SWEEP_FALL },
    /* ROUNDHOUSE (B+HK): heavy knockback + disarm */
    { OMK4_MOVE_ROUNDHOUSE, "Roundhouse", 8, 5, 16,
      8200, 1200, 24, 13, 40000, 26000, 90000, 38000, OMK4_HIT_HIGH, 1, 1, 6,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_HEAVY },
    /* CROUCH PUNCH */
    { OMK4_MOVE_CROUCH_PUNCH, "Crouch Punch", 4, 4, 9,
      3200, 500, 12, 8, 12000, 0, 70000, 34000, OMK4_HIT_MID, 0, 0, 2,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_LIGHT },
    /* CROUCH KICK */
    { OMK4_MOVE_CROUCH_KICK, "Crouch Kick", 5, 4, 10,
      4000, 650, 14, 9, 15000, 0, 80000, 34000, OMK4_HIT_LOW, 0, 0, 3,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_LIGHT },
    /* JUMP PUNCH */
    { OMK4_MOVE_JUMP_PUNCH, "Jump Punch", 3, 10, 8,
      5200, 800, 18, 12, 18000, 0, 78000, 40000, OMK4_HIT_OVERHEAD, 0, 0, 4,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_HIT_HEAVY },
    /* JUMP KICK */
    { OMK4_MOVE_JUMP_KICK, "Jump Kick", 4, 12, 10,
      6800, 1100, 22, 13, 28000, 18000, 88000, 40000, OMK4_HIT_OVERHEAD, 1, 0, 5,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_HEAVY },
    /* THROW (unblockable close bone-breaker!) */
    { OMK4_MOVE_THROW, "Bone Breaker Throw", 5, 4, 20,
      8500, 0, 32, 0, 46000, 28000, 64000, 34000, OMK4_HIT_UNBLOCKABLE, 1, 1, 8,
      OMK4_SFX_WHOOSH_LIGHT, OMK4_SFX_THROW_CRUNCH },
    /* WEAPON LIGHT */
    { OMK4_MOVE_WEAPON_LIGHT, "Weapon Slash", 5, 5, 11,
      6400, 1400, 18, 12, 22000, 0, 102000, 42000, OMK4_HIT_MID, 0, 0, 4,
      OMK4_SFX_WEAPON_DRAW, OMK4_SFX_WEAPON_HIT },
    /* WEAPON HEAVY */
    { OMK4_MOVE_WEAPON_HEAVY, "Weapon Smash", 8, 6, 17,
      9600, 2200, 26, 15, 36000, 26000, 108000, 44000, OMK4_HIT_OVERHEAD, 1, 1, 6,
      OMK4_SFX_WEAPON_DRAW, OMK4_SFX_WEAPON_HIT },
    /* PROP THROW */
    { OMK4_MOVE_PROP_THROW, "Arena Object Throw", 7, 4, 14,
      7800, 1600, 22, 12, 32000, 22000, 64000, 36000, OMK4_HIT_MID, 1, 0, 5,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_PROP_IMPACT },
    /* COMBO LAUNCHER (HP-HP-D+HP) */
    { OMK4_MOVE_COMBO_LAUNCHER, "Kombat Launcher", 5, 5, 12,
      5800, 1000, 30, 12, 14000, 40000, 72000, 36000, OMK4_HIT_MID, 0, 0, 5,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_UPPERCUT },
    /* COMBO FINISHER (4th hit slam) */
    { OMK4_MOVE_COMBO_FINISHER, "Kombat Finisher", 6, 5, 16,
      7600, 1300, 28, 14, 44000, 30000, 80000, 38000, OMK4_HIT_MID, 1, 1, 6,
      OMK4_SFX_WHOOSH_HEAVY, OMK4_SFX_HIT_UPPERCUT },
    /* SPECIAL 1 / 2 / FATALITY (filled dynamically from fighter profile) */
    { OMK4_MOVE_SPECIAL_1, "Special 1", 7, 8, 16, 7200, 1400, 22, 12, 26000, 14000, 78000, 36000, OMK4_HIT_MID, 0, 0, 5, OMK4_SFX_FIREBALL, OMK4_SFX_HIT_HEAVY },
    { OMK4_MOVE_SPECIAL_2, "Special 2", 7, 8, 16, 7600, 1500, 24, 12, 30000, 18000, 82000, 36000, OMK4_HIT_MID, 1, 0, 5, OMK4_SFX_TELEPORT, OMK4_SFX_HIT_HEAVY },
    { OMK4_MOVE_FATALITY, "Fatality", 10, 60, 40, 65536, 0, 90, 0, 0, 0, 180000, 90000, OMK4_HIT_UNBLOCKABLE, 1, 1, 10, OMK4_SFX_FATALITY_STING, OMK4_SFX_BLOOD_SPLASH }
};

/* Complete 18-character authentic MK4 combat profile table (aligned with Omk4FighterId). */
static const Omk4FighterCombatProfile k_fighter_profiles[OMK4_FIGHTER_COUNT] = {
    /* 0: KAI */
    { OMK4_FIGHTER_KAI, "Ghurka Knife", 1400, 16000, C_RGBA(220, 220, 240, 255),
      4200, 7600, 38500, C_RGBA(240, 190, 60, 255),
      { { "Falling Fireball", "B, B, LP", OMK4_MDIR_BACK, OMK4_MDIR_BACK, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 8, 6, 16, 6800, 1400, 9200, C_RGBA(255, 120, 30, 255), OMK4_SFX_FIREBALL },
        { "Super Roundhouse", "D, F, LK", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_DASH_KICK, 6, 12, 14, 7800, 1500, 10500, C_RGBA(255, 200, 80, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Body Rip", "U, F, U, B, HK", C_RGBA(255, 70, 30, 255), OMK4_SFX_FATALITY_STING } },

    /* 1: RAIDEN */
    { OMK4_FIGHTER_RAIDEN, "War Hammer", 2400, 22000, C_RGBA(120, 200, 255, 255),
      4000, 7200, 37500, C_RGBA(90, 180, 255, 255),
      { { "Lightning Bolt", "D, B, LP", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 7, 6, 16, 7400, 1600, 11000, C_RGBA(110, 210, 255, 255), OMK4_SFX_LIGHTNING },
        { "Electric Torpedo", "F, F, LK", OMK4_MDIR_FWD, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_DASH_KICK, 5, 16, 15, 8600, 1800, 13000, C_RGBA(140, 230, 255, 255), OMK4_SFX_LIGHTNING } },
      { "Electrocution", "F, B, U, U, HK", C_RGBA(120, 220, 255, 255), OMK4_SFX_LIGHTNING } },

    /* 2: SHINNOK */
    { OMK4_FIGHTER_SHINNOK, "Battle Staff", 2200, 24000, C_RGBA(190, 80, 255, 255),
      3900, 7100, 37500, C_RGBA(180, 70, 255, 255),
      { { "Netherrealm Bolt", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 8, 6, 15, 7800, 1700, 10200, C_RGBA(200, 70, 255, 255), OMK4_SFX_FIREBALL },
        { "Grim Tremor", "D, B, HK", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_HK,
          OMK4_SP_GROUND_POUND, 9, 10, 18, 8800, 1900, 0, C_RGBA(160, 40, 220, 255), OMK4_SFX_PROP_IMPACT } },
      { "The Grinder", "D, B, F, D, RUN", C_RGBA(210, 50, 255, 255), OMK4_SFX_FATALITY_STING } },

    /* 3: LIU KANG */
    { OMK4_FIGHTER_LIU_KANG, "Dragon Sword", 1900, 20000, C_RGBA(255, 90, 50, 255),
      4400, 8000, 39000, C_RGBA(240, 55, 45, 255),
      { { "High Fireball", "F, F, HP", OMK4_MDIR_FWD, OMK4_MDIR_FWD, OMK4_SIM_BTN_HP,
          OMK4_SP_PROJECTILE, 6, 6, 14, 7200, 1500, 11200, C_RGBA(255, 90, 20, 255), OMK4_SFX_FIREBALL },
        { "Flying Dragon Kick", "F, F, HK", OMK4_MDIR_FWD, OMK4_MDIR_FWD, OMK4_SIM_BTN_HK,
          OMK4_SP_DASH_KICK, 5, 14, 14, 8400, 1700, 12800, C_RGBA(255, 130, 40, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Dragon Morph", "F, F, F, D, HK+LK", C_RGBA(255, 80, 20, 255), OMK4_SFX_FIREBALL } },

    /* 4: REPTILE */
    { OMK4_FIGHTER_REPTILE, "Battle Axe", 2100, 19000, C_RGBA(90, 230, 70, 255),
      4300, 7800, 38500, C_RGBA(60, 210, 60, 255),
      { { "Acid Spit", "D, F, HP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_HP,
          OMK4_SP_PROJECTILE, 7, 6, 15, 7400, 1500, 10800, C_RGBA(80, 255, 60, 255), OMK4_SFX_BLOOD_SPLASH },
        { "Invisibility", "D, B, HK", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_HK,
          OMK4_SP_INVISIBILITY, 6, 6, 10, 0, 0, 0, C_RGBA(120, 255, 140, 255), OMK4_SFX_TELEPORT } },
      { "Acid Puke", "U, U, D, D, HP", C_RGBA(70, 255, 50, 255), OMK4_SFX_BLOOD_SPLASH } },

    /* 5: SCORPION */
    { OMK4_FIGHTER_SCORPION, "Broad Sword", 2000, 21000, C_RGBA(255, 210, 40, 255),
      4200, 7700, 38500, C_RGBA(255, 200, 30, 255),
      { { "Spear", "B, B, LP", OMK4_MDIR_BACK, OMK4_MDIR_BACK, OMK4_SIM_BTN_LP,
          OMK4_SP_SPEAR_PULL, 7, 6, 17, 5200, 1100, 12600, C_RGBA(255, 220, 60, 255), OMK4_SFX_SPEAR },
        { "Teleport Punch", "D, B, HP", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_HP,
          OMK4_SP_TELEPORT_STRIKE, 6, 10, 16, 7600, 1500, 11000, C_RGBA(255, 120, 20, 255), OMK4_SFX_TELEPORT } },
      { "Toasty!", "B, F, F, B, BLK", C_RGBA(255, 110, 10, 255), OMK4_SFX_FIREBALL } },

    /* 6: JAX */
    { OMK4_FIGHTER_JAX, "Spiked Club", 2500, 20000, C_RGBA(190, 160, 120, 255),
      3800, 7000, 36500, C_RGBA(160, 170, 195, 255),
      { { "Ground Pound", "F, F, D, LK", OMK4_MDIR_DOWN, OMK4_MDIR_DOWN, OMK4_SIM_BTN_LK,
          OMK4_SP_GROUND_POUND, 10, 10, 18, 9200, 2000, 0, C_RGBA(240, 180, 90, 255), OMK4_SFX_PROP_IMPACT },
        { "Energy Wave", "D, B, LP", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 8, 6, 16, 7600, 1600, 9800, C_RGBA(200, 130, 255, 255), OMK4_SFX_FIREBALL } },
      { "Arm Rip", "B, F, F, B, BLK", C_RGBA(220, 40, 40, 255), OMK4_SFX_THROW_CRUNCH } },

    /* 7: REIKO */
    { OMK4_FIGHTER_REIKO, "Spiked Club", 2100, 20000, C_RGBA(200, 60, 90, 255),
      4300, 7900, 38500, C_RGBA(195, 50, 80, 255),
      { { "Shuriken Toss", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 6, 5, 13, 6600, 1300, 12200, C_RGBA(220, 220, 255, 255), OMK4_SFX_WHOOSH_LIGHT },
        { "Flip Kick", "B, D, F, HK", OMK4_MDIR_BACK, OMK4_MDIR_FWD, OMK4_SIM_BTN_HK,
          OMK4_SP_DASH_KICK, 6, 12, 14, 8200, 1600, 11400, C_RGBA(230, 70, 95, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Torso Kick", "F, D, F, LP+BLK", C_RGBA(210, 30, 60, 255), OMK4_SFX_HIT_UPPERCUT } },

    /* 8: JOHNNY CAGE */
    { OMK4_FIGHTER_JOHNNY_CAGE, "Bowie Knife", 1600, 17000, C_RGBA(100, 240, 120, 255),
      4250, 7750, 38500, C_RGBA(70, 210, 100, 255),
      { { "Green Forceball", "D, F, HP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_HP,
          OMK4_SP_PROJECTILE, 7, 6, 15, 7000, 1400, 10600, C_RGBA(60, 255, 90, 255), OMK4_SFX_FIREBALL },
        { "Shadow Kick", "B, F, LK", OMK4_MDIR_BACK, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_DASH_KICK, 5, 13, 14, 8000, 1600, 12500, C_RGBA(80, 255, 110, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Decapitation Uppercut", "F, B, D, D, HK", C_RGBA(60, 255, 90, 255), OMK4_SFX_HIT_UPPERCUT } },

    /* 9: JAREK */
    { OMK4_FIGHTER_JAREK, "Black Dragon Sword", 2000, 20000, C_RGBA(230, 130, 60, 255),
      4150, 7600, 38000, C_RGBA(215, 115, 45, 255),
      { { "Tri-Blade", "D, B, LP", OMK4_MDIR_DOWN, OMK4_MDIR_BACK, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 7, 6, 15, 7200, 1500, 11400, C_RGBA(240, 190, 90, 255), OMK4_SFX_WEAPON_DRAW },
        { "Cannonball", "B, F, LK", OMK4_MDIR_BACK, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_DASH_KICK, 5, 14, 15, 8400, 1700, 12600, C_RGBA(255, 140, 50, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Heart Rip", "F, B, F, F, LK", C_RGBA(220, 30, 30, 255), OMK4_SFX_BLOOD_SPLASH } },

    /* 10: TANYA */
    { OMK4_FIGHTER_TANYA, "Boomerang", 1700, 19000, C_RGBA(255, 225, 60, 255),
      4450, 8100, 39500, C_RGBA(245, 205, 45, 255),
      { { "Fireball", "D, F, HP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_HP,
          OMK4_SP_PROJECTILE, 6, 6, 14, 7000, 1400, 11200, C_RGBA(255, 175, 40, 255), OMK4_SFX_FIREBALL },
        { "Human Cannonball", "F, F, LK", OMK4_MDIR_FWD, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_DASH_KICK, 5, 13, 14, 8000, 1600, 12800, C_RGBA(255, 230, 70, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Kiss of Deceit", "D, D, U, D, HP+BLK", C_RGBA(255, 210, 50, 255), OMK4_SFX_FATALITY_STING } },

    /* 11: FUJIN */
    { OMK4_FIGHTER_FUJIN, "Crossbow", 1800, 22000, C_RGBA(150, 240, 255, 255),
      4300, 7800, 39000, C_RGBA(120, 225, 245, 255),
      { { "Whirlwind Spin", "F, D, LP", OMK4_MDIR_FWD, OMK4_MDIR_DOWN, OMK4_SIM_BTN_LP,
          OMK4_SP_WHIRLWIND, 7, 14, 15, 7400, 1500, 0, C_RGBA(170, 245, 255, 255), OMK4_SFX_TELEPORT },
        { "Tornado Knee", "D, F, HK", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_HK,
          OMK4_SP_DASH_KICK, 6, 13, 14, 8200, 1600, 11800, C_RGBA(140, 235, 255, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Wind Skin", "RUN+BLK 5x", C_RGBA(160, 245, 255, 255), OMK4_SFX_TELEPORT } },

    /* 12: SUB-ZERO */
    { OMK4_FIGHTER_SUB_ZERO, "Ice Scepter", 2100, 21000, C_RGBA(100, 210, 255, 255),
      4150, 7600, 38000, C_RGBA(60, 165, 255, 255),
      { { "Ice Blast", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_ICE_FREEZE, 7, 6, 17, 3200, 900, 10400, C_RGBA(110, 225, 255, 255), OMK4_SFX_ICE_BLAST },
        { "Ice Slide", "B, F, LK", OMK4_MDIR_BACK, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_SLIDE, 5, 14, 15, 7600, 1500, 12200, C_RGBA(130, 235, 255, 255), OMK4_SFX_ICE_BLAST } },
      { "Spine Rip", "F, B, F, D, HP+BLK+RUN", C_RGBA(100, 220, 255, 255), OMK4_SFX_ICE_BLAST } },

    /* 13: QUAN CHI */
    { OMK4_FIGHTER_QUAN_CHI, "Mace", 2300, 20000, C_RGBA(90, 255, 140, 255),
      4100, 7500, 38000, C_RGBA(70, 225, 120, 255),
      { { "Green Skull", "F, F, LP", OMK4_MDIR_FWD, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 7, 6, 15, 7600, 1600, 10800, C_RGBA(70, 255, 110, 255), OMK4_SFX_FIREBALL },
        { "Sky Stomp", "F, D, LK", OMK4_MDIR_FWD, OMK4_MDIR_DOWN, OMK4_SIM_BTN_LK,
          OMK4_SP_SKY_STOMP, 8, 12, 16, 8600, 1800, 0, C_RGBA(110, 255, 150, 255), OMK4_SFX_TELEPORT } },
      { "Leg Beatdown", "F, D, F, LK", C_RGBA(80, 255, 120, 255), OMK4_SFX_THROW_CRUNCH } },

    /* 14: SONYA */
    { OMK4_FIGHTER_SONYA, "Wind Blade", 1700, 19000, C_RGBA(255, 120, 220, 255),
      4400, 8000, 39000, C_RGBA(80, 220, 150, 255),
      { { "Energy Rings", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 6, 6, 14, 7000, 1400, 11400, C_RGBA(255, 110, 230, 255), OMK4_SFX_LIGHTNING },
        { "Square Wave Flight", "F, B, HP", OMK4_MDIR_FWD, OMK4_MDIR_BACK, OMK4_SIM_BTN_HP,
          OMK4_SP_DASH_KICK, 6, 13, 14, 8000, 1600, 12200, C_RGBA(255, 150, 240, 255), OMK4_SFX_WHOOSH_HEAVY } },
      { "Kiss of Death", "D, D, U, D, RUN+BLK", C_RGBA(255, 100, 210, 255), OMK4_SFX_FIREBALL } },

    /* 15: GORO (Sub-Boss!) */
    { OMK4_FIGHTER_GORO, "Shokan Fists", 2800, 22000, C_RGBA(255, 170, 50, 255),
      3500, 6600, 36000, C_RGBA(230, 155, 55, 255),
      { { "Shokan Fireball", "F, B, HP", OMK4_MDIR_FWD, OMK4_MDIR_BACK, OMK4_SIM_BTN_HP,
          OMK4_SP_PROJECTILE, 9, 6, 17, 8800, 1900, 10000, C_RGBA(255, 140, 20, 255), OMK4_SFX_FIREBALL },
        { "Tremor Stomp", "F, F, B, HK", OMK4_MDIR_FWD, OMK4_MDIR_BACK, OMK4_SIM_BTN_HK,
          OMK4_SP_SKY_STOMP, 10, 12, 18, 9800, 2100, 0, C_RGBA(255, 180, 60, 255), OMK4_SFX_PROP_IMPACT } },
      { "Shokan Crush", "F, F, D, HK", C_RGBA(255, 120, 30, 255), OMK4_SFX_THROW_CRUNCH } },

    /* 16: NOOB SAIBOT */
    { OMK4_FIGHTER_NOOB_SAIBOT, "Scythe", 2200, 22000, C_RGBA(120, 120, 160, 255),
      4400, 8100, 39000, C_RGBA(95, 95, 140, 255),
      { { "Ghostball", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 6, 6, 14, 7200, 1500, 11400, C_RGBA(140, 140, 210, 255), OMK4_SFX_TELEPORT },
        { "Teleport Slam", "D, U, LK", OMK4_MDIR_DOWN, OMK4_MDIR_UP, OMK4_SIM_BTN_LK,
          OMK4_SP_TELEPORT_STRIKE, 6, 10, 15, 8400, 1700, 11800, C_RGBA(110, 110, 190, 255), OMK4_SFX_TELEPORT } },
      { "Shadow Execution", "B, B, F, HK", C_RGBA(120, 110, 200, 255), OMK4_SFX_FATALITY_STING } },

    /* 17: MEAT */
    { OMK4_FIGHTER_MEAT, "Cleaver", 2100, 18000, C_RGBA(220, 30, 30, 255),
      4300, 7800, 38500, C_RGBA(205, 35, 35, 255),
      { { "Blood Bolt", "D, F, LP", OMK4_MDIR_DOWN, OMK4_MDIR_FWD, OMK4_SIM_BTN_LP,
          OMK4_SP_PROJECTILE, 7, 6, 15, 7400, 1500, 10800, C_RGBA(220, 20, 20, 255), OMK4_SFX_BLOOD_SPLASH },
        { "Flesh Slide", "B, F, LK", OMK4_MDIR_BACK, OMK4_MDIR_FWD, OMK4_SIM_BTN_LK,
          OMK4_SP_SLIDE, 5, 14, 15, 7800, 1600, 12000, C_RGBA(230, 40, 40, 255), OMK4_SFX_BLOOD_SPLASH } },
      { "Bloodbath", "D, F, D, HK", C_RGBA(220, 15, 15, 255), OMK4_SFX_BLOOD_SPLASH } }
};

/* All 35 real CD *.ECM movie files verified in /mnt/e/OpenMK4-work/install/. */
static const Omk4MovieEntry k_movie_catalog[OMK4_SIM_MOVIE_COUNT] = {
    { "M_MIDWAY.ECM", "Midway Logo",          "Cinematic" },
    { "M_EURO.ECM",   "Eurocom Logo",         "Cinematic" },
    { "M_INTRO.ECM",  "MK4 Opening Intro",    "Cinematic" },
    { "M_KOMERC.ECM", "MK4 Promo Trailer",    "Cinematic" },
    { "B_KAI.ECM",    "Kai Bio",              "Bio" },
    { "B_RAIDEN.ECM", "Raiden Bio",           "Bio" },
    { "B_SHINOK.ECM", "Shinnok Bio",          "Bio" },
    { "B_LUKANG.ECM", "Liu Kang Bio",         "Bio" },
    { "B_REPTLE.ECM", "Reptile Bio",          "Bio" },
    { "B_SCORPN.ECM", "Scorpion Bio",         "Bio" },
    { "B_JAX.ECM",    "Jax Bio",              "Bio" },
    { "B_REIKO.ECM",  "Reiko Bio",            "Bio" },
    { "B_JNCAGE.ECM", "Johnny Cage Bio",      "Bio" },
    { "B_JAREK.ECM",  "Jarek Bio",            "Bio" },
    { "B_TANYA.ECM",  "Tanya Bio",            "Bio" },
    { "B_FUJIN.ECM",  "Fujin Bio",            "Bio" },
    { "B_SUBZRO.ECM", "Sub-Zero Bio",         "Bio" },
    { "B_QUANCH.ECM", "Quan Chi Bio",         "Bio" },
    { "B_SONYAB.ECM", "Sonya Bio",            "Bio" },
    { "B_GORO.ECM",   "Goro Bio",             "Bio" },
    { "E_KAI.ECM",    "Kai Ending",           "Ending" },
    { "E_RAIDEN.ECM", "Raiden Ending",        "Ending" },
    { "E_SHINOK.ECM", "Shinnok Ending",       "Ending" },
    { "E_LUKANG.ECM", "Liu Kang Ending",      "Ending" },
    { "E_REPTLE.ECM", "Reptile Ending",       "Ending" },
    { "E_SCORPN.ECM", "Scorpion Ending",      "Ending" },
    { "E_JAX.ECM",    "Jax Ending",           "Ending" },
    { "E_REIKO.ECM",  "Reiko Ending",         "Ending" },
    { "E_JNCAGE.ECM", "Johnny Cage Ending",   "Ending" },
    { "E_JAREK.ECM",  "Jarek Ending",         "Ending" },
    { "E_TANYA.ECM",  "Tanya Ending",         "Ending" },
    { "E_FUJIN.ECM",  "Fujin Ending",         "Ending" },
    { "E_SUBZRO.ECM", "Sub-Zero Ending",      "Ending" },
    { "E_QUANCH.ECM", "Quan Chi Ending",      "Ending" },
    { "E_SONYAB.ECM", "Sonya Ending",         "Ending" }
};

const Omk4MoveFrameData *omk4_move_frame_data(Omk4MoveId move_id)
{
    if ((uint32_t)move_id >= (uint32_t)OMK4_MOVE_COUNT) {
        return &k_move_table[OMK4_MOVE_NONE];
    }
    return &k_move_table[move_id];
}

const Omk4FighterCombatProfile *omk4_fighter_combat_profile(Omk4FighterId id)
{
    if ((uint32_t)id >= (uint32_t)OMK4_FIGHTER_COUNT) {
        return &k_fighter_profiles[OMK4_FIGHTER_KAI];
    }
    return &k_fighter_profiles[id];
}

const Omk4MovieEntry *omk4_movie_catalog(uint32_t *out_count)
{
    if (out_count) {
        *out_count = OMK4_SIM_MOVIE_COUNT;
    }
    return k_movie_catalog;
}
