/*
 * OpenMK4 — Deterministic 64-bit MK4 Game & Combat Simulation Engine
 *
 * Pure integer / 16.16 fixed-point simulation with ZERO global mutable state.
 * Every field lives inside Omk4SimState so rollback save/load and per-frame
 * determinism checksums are 100% reproducible across repeated runs and peers.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_sim.h"

#include <stdio.h>
#include <string.h>

#define OMK4_GRAVITY_FP      2750
#define OMK4_BODY_RADIUS_X   22000
#define OMK4_BODY_RADIUS_Z   24000
#define OMK4_HITBOX_HEIGHT   110000
#define OMK4_CROUCH_HEIGHT   68000

#define OMK4_RGBA_PACK(r, g, b, a) \
    (((uint32_t)(r)) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

/* ---- Deterministic integer math & PRNG ---- */

static uint64_t sim_rng_next(Omk4SimState *sim)
{
    uint64_t x = sim->rng_state;
    if (x == 0u) {
        x = UINT64_C(0x9E3779B97F4A7C15);
    }
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    sim->rng_state = x;
    return x * UINT64_C(0x2545F4914F6CDD1D);
}

static int32_t sim_rng_range(Omk4SimState *sim, int32_t lo, int32_t hi)
{
    if (hi <= lo) {
        return lo;
    }
    uint64_t span = (uint64_t)(int64_t)(hi - lo) + 1u;
    return lo + (int32_t)(sim_rng_next(sim) % span);
}

static int32_t i32_abs(int32_t v) { return v < 0 ? -v : v; }

static int32_t i32_clamp(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void emit_sfx(Omk4SimState *sim, uint32_t esf_id, int32_t world_x_fp, int32_t vol_fp)
{
    if (esf_id == 0u || sim->sound_event_count >= OMK4_SIM_MAX_SOUND_EVENTS) {
        return;
    }
    Omk4SoundEvent *ev = &sim->sound_events[sim->sound_event_count++];
    ev->esf_id = esf_id;
    /* Pan across arena width [-4..+4] -> [-65536..+65536] */
    ev->pan_fp = i32_clamp(world_x_fp / 4, -OMK4_FP_ONE, OMK4_FP_ONE);
    ev->volume_fp = i32_clamp(vol_fp, 0, OMK4_FP_ONE);
    ev->pitch_fp = OMK4_FP_ONE;
}

static void set_banner(Omk4SimState *sim, int32_t id, int32_t ticks)
{
    sim->announce_banner_id = id;
    sim->announce_banner_timer = ticks;
}

static void spawn_particle(Omk4SimState *sim,
                           Omk4ParticleKind kind,
                           int32_t x, int32_t y, int32_t z,
                           int32_t vx, int32_t vy, int32_t vz,
                           int32_t life, int32_t size_fp, uint32_t rgba)
{
    uint32_t slot = OMK4_SIM_MAX_PARTICLES;
    int32_t min_life = 0x7FFFFFFF;
    uint32_t victim = 0u;
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PARTICLES; i++) {
        if (!sim->particles[i].active) {
            slot = i;
            break;
        }
        if (sim->particles[i].life < min_life) {
            min_life = sim->particles[i].life;
            victim = i;
        }
    }
    if (slot == OMK4_SIM_MAX_PARTICLES) {
        slot = victim;
    }
    Omk4ParticleSim *p = &sim->particles[slot];
    p->active = 1;
    p->kind = (int32_t)kind;
    p->x = x;
    p->y = y;
    p->z = z;
    p->vx = vx;
    p->vy = vy;
    p->vz = vz;
    p->life = life;
    p->max_life = life;
    p->size_fp = size_fp;
    p->color_rgba = rgba;
}

static void spawn_blood_burst(Omk4SimState *sim, int32_t x, int32_t y, int32_t z,
                              int32_t dir_x, int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        int32_t vx = dir_x * sim_rng_range(sim, 1200, 6200) + sim_rng_range(sim, -2000, 2000);
        int32_t vy = sim_rng_range(sim, 3000, 14000);
        int32_t vz = sim_rng_range(sim, -2500, 2500);
        int32_t life = sim_rng_range(sim, 22, 46);
        uint32_t r = (uint32_t)sim_rng_range(sim, 165, 235);
        spawn_particle(sim, OMK4_PART_BLOOD, x, y, z, vx, vy, vz, life,
                       sim_rng_range(sim, 5000, 11000), OMK4_RGBA_PACK(r, 12, 18, 255));
    }
}

static void spawn_spark_burst(Omk4SimState *sim, Omk4ParticleKind kind,
                              int32_t x, int32_t y, int32_t z,
                              uint32_t rgba, int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        int32_t vx = sim_rng_range(sim, -7500, 7500);
        int32_t vy = sim_rng_range(sim, -4000, 9500);
        int32_t vz = sim_rng_range(sim, -4500, 4500);
        int32_t life = sim_rng_range(sim, 10, 22);
        spawn_particle(sim, kind, x, y, z, vx, vy, vz, life,
                       sim_rng_range(sim, 8000, 16000), rgba);
    }
}

/* ---- Movie & Stage Helpers ---- */

static void start_movie(Omk4SimState *sim, const char *filename)
{
    memset(sim->movie_filename, 0, sizeof(sim->movie_filename));
    if (filename && filename[0]) {
        snprintf(sim->movie_filename, sizeof(sim->movie_filename), "%s", filename);
        sim->movie_playing = 1;
        sim->movie_frame = 0;
        sim->movie_subframe = 0;
    } else {
        sim->movie_playing = 0;
    }
}

static void stop_movie(Omk4SimState *sim)
{
    sim->movie_playing = 0;
    sim->movie_frame = 0;
    sim->movie_subframe = 0;
    sim->movie_filename[0] = '\0';
}

static int32_t stage_cd_track(int32_t stage_id)
{
    /* Red Book audio tracks 2..15 on 1998 CD */
    static const int32_t k_stage_tracks[OMK4_STAGE_COUNT] = {
        4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    };
    if (stage_id < 0 || stage_id >= (int32_t)OMK4_STAGE_COUNT) {
        return 4;
    }
    return k_stage_tracks[stage_id];
}

/* ---- Fighter / Round / Tower Setup ---- */

static void reset_fighter_for_round(Omk4SimState *sim, int32_t slot)
{
    Omk4FighterSim *f = &sim->fighters[slot];
    int32_t saved_id = f->fighter_id;
    int32_t saved_costume = f->costume_idx;
    int32_t saved_cpu = f->is_cpu;
    int32_t saved_rounds = f->rounds_won;

    memset(f, 0, sizeof(*f));
    f->fighter_id = saved_id;
    f->costume_idx = saved_costume;
    f->is_cpu = saved_cpu;
    f->rounds_won = saved_rounds;
    f->x = (slot == 0) ? OMK4_START_X_P1 : OMK4_START_X_P2;
    f->y = 0;
    f->z = 0;
    f->facing = (slot == 0) ? 1 : -1;
    f->health = OMK4_MAX_HEALTH;
    f->display_health = OMK4_MAX_HEALTH;
    f->stamina = OMK4_MAX_STAMINA;
    f->state = OMK4_FSTATE_IDLE;
    f->holding_prop = -1;
    f->flawless_round = 1;
    f->ai_cooldown = 18;

    /* Kombat Kode 4-4-4 4-4-4: Armed & Dangerous (start with weapons drawn) */
    if (sim->kombat_kodes[0] == 4 && sim->kombat_kodes[1] == 4 &&
        sim->kombat_kodes[2] == 4 && sim->kombat_kodes[3] == 4 &&
        sim->kombat_kodes[4] == 4 && sim->kombat_kodes[5] == 4) {
        f->weapon_drawn = 1;
    }
}


/* ---- Retail fight camera ----
 * Measured from the 1998 CD MK4.EXE: the fight camera node (packed index at
 * 0x00528A90, mk4decomp g_camRecIdx) recorded every logic step with
 * tools/record_original_traces.py --cam-trace (docs/retail-comparison.md).
 * The sim keeps the camera in GL axes (x right, y up, z toward the viewer);
 * MK4's own axes are x right, y down, z into the screen.
 *  - The camera never yaws during a fight: it translates and looks straight
 *    ahead, level, from 1.5 units above the floor.
 *  - It settles 7.0 units in front of the fighters (6.945 after the Well
 *    fly-in, which ends on a 0.08/frame step) and only pulls back when they
 *    separate (mk4decomp CameraAimSplineDriver: clamp(sep * 1.7625, 7.05, 10.5)).
 *  - It pans only when the fighters' midpoint leaves a 1.6-unit dead zone,
 *    at up to 0.05 units/frame (fit to a recorded walk across the Elder Gods
 *    arena: rms error 0.10 units over 520 frames).
 *  - Round starts fly in per stage (mk4decomp arena_intro_band.c). */
enum {
    OMK4_CAM_INTRO_NONE = 0,
    OMK4_CAM_INTRO_APPROACH = 1, /* well: out of the back tunnel */
    OMK4_CAM_INTRO_TOWER = 2,    /* tomb, prison, forest, snake: drop from above */
    OMK4_CAM_INTRO_SKY = 3,      /* wind: swing round from behind the fighters */
    OMK4_CAM_INTRO_SPIN = 4      /* elder, lair, ice pit, shaolin, skull: quarter orbit */
};

#define OMK4_CAM_HEIGHT        98304   /* 1.5 */
#define OMK4_CAM_DIST_SETTLED  458752  /* 7.0 */
#define OMK4_CAM_DIST_MIN      454033  /* 6.928: mk4decomp keeps d^2 >= 48 (0x300000) */
#define OMK4_CAM_DIST_MAX      688128  /* 10.5 (0xA8000) */
#define OMK4_CAM_DIST_K        115507  /* 1.7625 (0x1C333) */
#define OMK4_CAM_PAN_DEAD      104858  /* 1.6 */
#define OMK4_CAM_PAN_STEP      3277    /* 0.05 per frame */
#define OMK4_FP_PI             205887
#define OMK4_FP_HALF_PI        102944

static int32_t fp_mul(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * (int64_t)b) >> 16);
}

/* Deterministic 16.16 sine (radians): odd 7th-order Taylor on [-pi/2, pi/2]. */
static int32_t fp_sin(int32_t a)
{
    const int32_t two_pi = 2 * OMK4_FP_PI;
    while (a > OMK4_FP_PI) a -= two_pi;
    while (a < -OMK4_FP_PI) a += two_pi;
    if (a > OMK4_FP_HALF_PI) a = OMK4_FP_PI - a;
    if (a < -OMK4_FP_HALF_PI) a = -OMK4_FP_PI - a;
    int64_t x = a;
    int64_t x2 = (x * x) >> 16;
    int64_t x3 = (x2 * x) >> 16;
    int64_t x5 = (x3 * x2) >> 16;
    int64_t x7 = (x5 * x2) >> 16;
    return (int32_t)(x - x3 / 6 + x5 / 120 - x7 / 5040);
}

static int32_t fp_cos(int32_t a) { return fp_sin(a + OMK4_FP_HALF_PI); }

/* Smoothstep 3t^2 - 2t^3 on a 16.16 t in [0, 1]. */
static int32_t fp_smooth(int32_t t)
{
    if (t <= 0) return 0;
    if (t >= OMK4_FP_ONE) return OMK4_FP_ONE;
    int32_t t2 = fp_mul(t, t);
    return 3 * t2 - 2 * fp_mul(t2, t);
}

static int32_t stage_cam_intro(int32_t stage)
{
    switch (stage) {
    case OMK4_STAGE_WELL_OF_SOULS: return OMK4_CAM_INTRO_APPROACH;
    case OMK4_STAGE_TOMB:
    case OMK4_STAGE_PRISON:
    case OMK4_STAGE_LIVING_FOREST:
    case OMK4_STAGE_REPTILES_LAIR:    return OMK4_CAM_INTRO_TOWER;
    case OMK4_STAGE_WIND_WORLD:    return OMK4_CAM_INTRO_SKY;
    default:                       return OMK4_CAM_INTRO_SPIN;
    }
}

/* Place the camera on a circle of radius 7 round the arena centre, at
 * MK4 yaw a (0 = in front of the fighters, pi/2 = on P1's side), looking at
 * the centre: MK4 pos (-7 sin a, -1.5, -7 cos a). */
static void cam_set_orbit(Omk4SimState *sim, int32_t a)
{
    sim->cam_x = -fp_mul(OMK4_CAM_DIST_SETTLED, fp_sin(a));
    sim->cam_y = OMK4_CAM_HEIGHT;
    sim->cam_z = fp_mul(OMK4_CAM_DIST_SETTLED, fp_cos(a));
    sim->cam_target_x = 0;
    sim->cam_target_y = OMK4_CAM_HEIGHT;
    sim->cam_target_z = 0;
}

static void cam_look_ahead(Omk4SimState *sim)
{
    sim->cam_target_x = sim->cam_x;
    sim->cam_target_y = sim->cam_y;
    sim->cam_target_z = sim->cam_z - OMK4_CAM_DIST_SETTLED;
}

static void start_cam_intro(Omk4SimState *sim)
{
    sim->cam_intro = stage_cam_intro(sim->selected_stage);
    sim->cam_intro_t = 0;
    sim->cam_intro_v = 0;
    sim->cam_intro_a = 0;
    switch (sim->cam_intro) {
    case OMK4_CAM_INTRO_APPROACH:
        /* Retail frame 825: MK4 (0, -1.5, -53.77). */
        sim->cam_x = 0;
        sim->cam_y = OMK4_CAM_HEIGHT;
        sim->cam_z = 3523871; /* 53.77 */
        cam_look_ahead(sim);
        break;
    case OMK4_CAM_INTRO_TOWER:
        /* mk4decomp ArenaIntro_Tower: MK4 (0, -11, -1), pitched to look down. */
        sim->cam_x = 0;
        sim->cam_y = 11 * OMK4_FP_ONE;
        sim->cam_z = OMK4_FP_ONE;
        sim->cam_target_x = 0;
        sim->cam_target_y = 0;
        sim->cam_target_z = 0;
        break;
    case OMK4_CAM_INTRO_SKY:
        sim->cam_intro_a = OMK4_FP_PI; /* MK4 (0, -1.5, +7): behind the fighters */
        cam_set_orbit(sim, sim->cam_intro_a);
        break;
    case OMK4_CAM_INTRO_SPIN:
    default:
        sim->cam_intro = OMK4_CAM_INTRO_SPIN;
        sim->cam_intro_a = OMK4_FP_HALF_PI; /* retail: MK4 (-7, -1.5, 0), yaw pi/2 */
        sim->cam_intro_v = 655;             /* 0.01 rad (0x28F) */
        cam_set_orbit(sim, sim->cam_intro_a);
        break;
    }
}

static void finish_cam_intro(Omk4SimState *sim)
{
    sim->cam_intro = OMK4_CAM_INTRO_NONE;
    sim->cam_y = OMK4_CAM_HEIGHT;
    cam_look_ahead(sim);
}

/* One logic step of the round-start fly-in. */
static void step_cam_intro(Omk4SimState *sim)
{
    int32_t t = ++sim->cam_intro_t;
    switch (sim->cam_intro) {
    case OMK4_CAM_INTRO_APPROACH:
        /* Recorded: +0.03/frame^2 up to 1.0/frame, braking -0.052/frame^2
         * (floor 0.08/frame) inside 18 units, stopping at 7.0 or nearer
         * (retail lands on 6.945). */
        if (sim->cam_z > 18 * OMK4_FP_ONE) {
            sim->cam_intro_v += 1966;                  /* 0.03 */
            if (sim->cam_intro_v > OMK4_FP_ONE) sim->cam_intro_v = OMK4_FP_ONE;
        } else {
            sim->cam_intro_v -= 3408;                  /* 0.052 */
            if (sim->cam_intro_v < 5243) sim->cam_intro_v = 5243; /* 0.08 */
        }
        sim->cam_z -= sim->cam_intro_v;
        cam_look_ahead(sim);
        if (sim->cam_z <= OMK4_CAM_DIST_SETTLED) finish_cam_intro(sim);
        break;
    case OMK4_CAM_INTRO_SPIN:
        /* Recorded on Elder Gods: hold 22 frames at yaw pi/2, then the yaw
         * step grows x1.08 (to 0.06) until yaw < pi/4 and shrinks x0.92
         * (to 0.009) after; lands at yaw 0 about 80 frames in. */
        if (t > 22) {
            if (sim->cam_intro_a > OMK4_FP_HALF_PI / 2) {
                sim->cam_intro_v = fp_mul(sim->cam_intro_v, 70779);  /* 1.08 */
                if (sim->cam_intro_v > 3932) sim->cam_intro_v = 3932; /* 0.06 */
            } else {
                sim->cam_intro_v = fp_mul(sim->cam_intro_v, 60293);  /* 0.92 */
                if (sim->cam_intro_v < 590) sim->cam_intro_v = 590;   /* 0.009 */
            }
            sim->cam_intro_a -= sim->cam_intro_v;
            if (sim->cam_intro_a <= 0) {
                sim->cam_intro_a = 0;
                cam_set_orbit(sim, 0);
                finish_cam_intro(sim);
                break;
            }
        }
        cam_set_orbit(sim, sim->cam_intro_a);
        break;
    case OMK4_CAM_INTRO_SKY: {
        /* mk4decomp ArenaIntro_Sky: hold 8 frames behind the fighters, then a
         * 100-frame S-curve to the front. Modelled as a smoothstep half orbit
         * (the decomp's ease tables 0x4E3AE0/0x4E3B38 are not reproduced). */
        if (t > 8) {
            int32_t u = fp_smooth(((t - 8) * OMK4_FP_ONE) / 100);
            sim->cam_intro_a = OMK4_FP_PI - fp_mul(OMK4_FP_PI, u);
        }
        cam_set_orbit(sim, sim->cam_intro_a);
        if (t >= 108) finish_cam_intro(sim);
        break;
    }
    case OMK4_CAM_INTRO_TOWER: {
        /* mk4decomp ArenaIntro_Tower: hold 16 frames high above the arena,
         * then descend along a spline at ~0.085/frame to the fight position.
         * Modelled as a 110-frame smoothstep from MK4 (0,-11,-1) looking down
         * to (0,-1.5,-7) looking level (spline 0x4E3A60 not reproduced). */
        if (t > 16) {
            int32_t u = fp_smooth(((t - 16) * OMK4_FP_ONE) / 110);
            sim->cam_y = 11 * OMK4_FP_ONE + fp_mul(OMK4_CAM_HEIGHT - 11 * OMK4_FP_ONE, u);
            sim->cam_z = OMK4_FP_ONE + fp_mul(OMK4_CAM_DIST_SETTLED - OMK4_FP_ONE, u);
            sim->cam_target_y = fp_mul(OMK4_CAM_HEIGHT, u);
            sim->cam_target_z = 0;
        }
        if (t >= 126) finish_cam_intro(sim);
        break;
    }
    default:
        finish_cam_intro(sim);
        break;
    }
}

static void spawn_stage_props(Omk4SimState *sim)
{
    memset(sim->props, 0, sizeof(sim->props));
    /* Place an authentic MK4 throwable rock and skull on opposite sides of the arena. */
    sim->props[0].active = 1;
    sim->props[0].kind = OMK4_PROP_ROCK;
    sim->props[0].owner_slot = -1;
    sim->props[0].x = -145000;
    sim->props[0].y = 0;
    sim->props[0].z = -26000;

    sim->props[1].active = 1;
    sim->props[1].kind = OMK4_PROP_SKULL;
    sim->props[1].owner_slot = -1;
    sim->props[1].x = 145000;
    sim->props[1].y = 0;
    sim->props[1].z = 26000;
}

static void setup_round(Omk4SimState *sim, int32_t round_num)
{
    sim->round_number = round_num;
    sim->fight_phase = OMK4_FIGHT_ROUND_INTRO;
    sim->phase_timer = 75; /* "ROUND N" -> "FIGHT!" */
    sim->round_timer_sec = (sim->mode == OMK4_MODE_PRACTICE) ? 99 : sim->options.round_time_sec;
    sim->round_timer_sub = 0;
    sim->hitstop_frames = 0;
    sim->winner_slot = -1;
    sim->fatality_performed = 0;
    sim->max_damage_banner_timer = 0;
    sim->sky_darken_fp = 0;

    memset(sim->projectiles, 0, sizeof(sim->projectiles));
    memset(sim->particles, 0, sizeof(sim->particles));
    spawn_stage_props(sim);
    reset_fighter_for_round(sim, 0);
    reset_fighter_for_round(sim, 1);

    /* Retail round-start camera fly-in (per stage) */
    sim->cam_shake_frames = 0;
    sim->cam_shake_mag = 0;
    start_cam_intro(sim);

    sim->desired_cd_track = stage_cd_track(sim->selected_stage);
    set_banner(sim, 1, 50); /* ROUND N */
    emit_sfx(sim, OMK4_SFX_ROUND_ANNOUNCE, 0, OMK4_FP_ONE);
}

static void build_arcade_tower(Omk4SimState *sim, int32_t p1_fighter)
{
    /* Build 7-fight Kombat Tower ending with Goro (stage 5) and Shinnok (stage 6). */
    static const int32_t k_base_order[15] = {
        OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO, OMK4_FIGHTER_REPTILE,
        OMK4_FIGHTER_TANYA, OMK4_FIGHTER_JOHNNY_CAGE, OMK4_FIGHTER_SONYA,
        OMK4_FIGHTER_JAX, OMK4_FIGHTER_REIKO, OMK4_FIGHTER_JAREK,
        OMK4_FIGHTER_FUJIN, OMK4_FIGHTER_LIU_KANG, OMK4_FIGHTER_RAIDEN,
        OMK4_FIGHTER_QUAN_CHI, OMK4_FIGHTER_KAI, OMK4_FIGHTER_SCORPION
    };
    int32_t start = (int32_t)(sim_rng_next(sim) % 5u);
    int32_t placed = 0;
    for (int32_t i = 0; i < 15 && placed < 5; i++) {
        int32_t cand = k_base_order[(start + i) % 15];
        if (cand == p1_fighter) {
            continue;
        }
        bool dup = false;
        for (int32_t j = 0; j < placed; j++) {
            if (sim->tower_opponents[j] == cand) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            sim->tower_opponents[placed] = cand;
            sim->tower_stages[placed] = (placed * 2 + sim->tower_tier) % 10;
            placed++;
        }
    }
    sim->tower_opponents[5] = OMK4_FIGHTER_GORO;
    sim->tower_stages[5] = OMK4_STAGE_GOROS_LAIR;
    sim->tower_opponents[6] = OMK4_FIGHTER_SHINNOK;
    sim->tower_stages[6] = OMK4_STAGE_SHINNOKS_SPIRE;
    sim->tower_index = 0;
}

static void begin_match_from_selection(Omk4SimState *sim)
{
    stop_movie(sim);
    sim->fighters[0].fighter_id = sim->cs_cursor[0];
    sim->fighters[0].costume_idx = sim->cs_costume[0];
    sim->fighters[0].rounds_won = 0;
    sim->fighters[1].costume_idx = sim->cs_costume[1];
    sim->fighters[1].rounds_won = 0;

    if (sim->mode == OMK4_MODE_ARCADE) {
        sim->fighters[0].is_cpu = 0;
        sim->fighters[1].is_cpu = 1;
        sim->fighters[1].fighter_id = sim->tower_opponents[sim->tower_index];
        sim->selected_stage = sim->tower_stages[sim->tower_index];
    } else if (sim->mode == OMK4_MODE_PRACTICE) {
        sim->fighters[0].is_cpu = 0;
        sim->fighters[1].is_cpu = (sim->options.practice_dummy == OMK4_DUMMY_CPU) ? 1 : 0;
        sim->fighters[1].fighter_id = sim->cs_cursor[1];
    } else if (sim->mode == OMK4_MODE_ATTRACT) {
        sim->fighters[0].is_cpu = 1;
        sim->fighters[1].is_cpu = 1;
        sim->fighters[0].fighter_id = (int32_t)(sim_rng_next(sim) % 15u);
        sim->fighters[1].fighter_id = (sim->fighters[0].fighter_id + 5) % 15;
        sim->selected_stage = (int32_t)(sim_rng_next(sim) % (uint64_t)OMK4_STAGE_COUNT);
    } else {
        sim->fighters[0].is_cpu = 0;
        sim->fighters[1].is_cpu = 0;
        sim->fighters[1].fighter_id = sim->cs_cursor[1];
    }

    sim->screen = OMK4_SCREEN_FIGHT;
    sim->screen_timer = 0;
    sim->fight_tick = 0;
    setup_round(sim, 1);
}

/* ---- Motion Recognition & Combat Helpers ---- */

static Omk4MotionDir buttons_to_mdir(uint32_t btn, int32_t facing)
{
    bool fwd = (facing > 0) ? ((btn & OMK4_SIM_BTN_RIGHT) != 0u)
                            : ((btn & OMK4_SIM_BTN_LEFT) != 0u);
    bool back = (facing > 0) ? ((btn & OMK4_SIM_BTN_LEFT) != 0u)
                             : ((btn & OMK4_SIM_BTN_RIGHT) != 0u);
    if (btn & OMK4_SIM_BTN_DOWN) return OMK4_MDIR_DOWN;
    if (btn & OMK4_SIM_BTN_UP)   return OMK4_MDIR_UP;
    if (fwd)  return OMK4_MDIR_FWD;
    if (back) return OMK4_MDIR_BACK;
    return OMK4_MDIR_NONE;
}

static bool match_special_motion(const Omk4FighterSim *f,
                                 const Omk4SpecialMoveDef *sp,
                                 uint32_t pressed)
{
    if ((pressed & sp->button_mask) == 0u) {
        return false;
    }
    /* Scan backwards up to 16 frames in input_hist looking for dir2 then dir1. */
    bool found_dir2 = false;
    for (uint32_t age = 0u; age < 16u; age++) {
        uint32_t idx = (f->input_hist_head + OMK4_SIM_INPUT_HIST - 1u - age) % OMK4_SIM_INPUT_HIST;
        Omk4MotionDir d = buttons_to_mdir(f->input_hist[idx], f->facing);
        if (!found_dir2) {
            if (d == sp->dir2) {
                found_dir2 = true;
            }
        } else {
            /* If dir1 == dir2 (like B,B or F,F), require a neutral/different gap OR earlier edge. */
            if (sp->dir1 == sp->dir2) {
                uint32_t prev_idx = (idx + 1u) % OMK4_SIM_INPUT_HIST;
                Omk4MotionDir after = buttons_to_mdir(f->input_hist[prev_idx], f->facing);
                if (d == sp->dir1 && after != sp->dir1) {
                    return true;
                }
            } else if (d == sp->dir1) {
                return true;
            }
        }
    }
    return false;
}

static void drop_fighter_weapon(Omk4SimState *sim, int32_t slot)
{
    Omk4FighterSim *f = &sim->fighters[slot];
    if (!f->weapon_drawn) {
        return;
    }
    f->weapon_drawn = 0;
    f->weapon_dropped = 1;

    /* Put dropped weapon into an open prop slot (preferring slots 2..3). */
    int32_t pslot = -1;
    for (uint32_t i = 2u; i < OMK4_SIM_MAX_PROPS; i++) {
        if (!sim->props[i].active) {
            pslot = (int32_t)i;
            break;
        }
    }
    if (pslot < 0) {
        pslot = (slot == 0) ? 2 : 3;
    }
    Omk4ArenaPropSim *prop = &sim->props[pslot];
    prop->active = 1;
    prop->kind = OMK4_PROP_DROPPED_WEAPON;
    prop->owner_fighter_id = f->fighter_id;
    prop->owner_slot = slot;
    prop->x = f->x;
    prop->y = 65000;
    prop->z = f->z;
    prop->vx = -f->facing * 4500;
    prop->vy = 18000;
    prop->vz = sim_rng_range(sim, -2000, 2000);
    prop->rot_bam = 0;
}

static void start_attack(Omk4SimState *sim, int32_t slot, Omk4MoveId move_id)
{
    Omk4FighterSim *f = &sim->fighters[slot];
    const Omk4MoveFrameData *md = omk4_move_frame_data(move_id);
    const Omk4FighterCombatProfile *prof = omk4_fighter_combat_profile((Omk4FighterId)f->fighter_id);

    f->state = (move_id == OMK4_MOVE_SPECIAL_1 || move_id == OMK4_MOVE_SPECIAL_2)
                   ? OMK4_FSTATE_SPECIAL
                   : (move_id == OMK4_MOVE_THROW ? OMK4_FSTATE_THROW : OMK4_FSTATE_ATTACK);
    f->active_move = (int32_t)move_id;
    f->state_frame = 0;
    f->move_hit_applied = 0;

    if (move_id == OMK4_MOVE_SPECIAL_1 || move_id == OMK4_MOVE_SPECIAL_2) {
        const Omk4SpecialMoveDef *sp = &prof->specials[move_id == OMK4_MOVE_SPECIAL_2 ? 1 : 0];
        f->state_duration = sp->startup + sp->active + sp->recovery;
        emit_sfx(sim, sp->sfx_id, f->x, OMK4_FP_ONE);
    } else {
        f->state_duration = md->startup + md->active + md->recovery;
        if (md->sfx_swing) {
            emit_sfx(sim, md->sfx_swing, f->x, 52000);
        }
    }
    f->anim_clip = 10 + (int32_t)move_id;
    f->anim_frame = 0;
}

static void spawn_projectile(Omk4SimState *sim, int32_t owner_slot,
                             int32_t archetype, int32_t prop_kind,
                             int32_t x, int32_t y, int32_t z,
                             int32_t vx, int32_t vy,
                             int32_t dmg, int32_t chip,
                             uint32_t rgba, int32_t sp_slot)
{
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES; i++) {
        if (!sim->projectiles[i].active) {
            Omk4ProjectileSim *pr = &sim->projectiles[i];
            memset(pr, 0, sizeof(*pr));
            pr->active = 1;
            pr->owner = owner_slot;
            pr->archetype = archetype;
            pr->prop_kind = prop_kind;
            pr->x = x;
            pr->y = y;
            pr->z = z;
            pr->vx = vx;
            pr->vy = vy;
            pr->vz = 0;
            pr->damage = dmg;
            pr->chip_damage = chip;
            pr->ttl = 95;
            pr->color_rgba = rgba;
            pr->radius = 28000;
            pr->special_slot = sp_slot;
            return;
        }
    }
}

static void trigger_fatality(Omk4SimState *sim, int32_t attacker_slot)
{
    int32_t victim_slot = 1 - attacker_slot;
    Omk4FighterSim *att = &sim->fighters[attacker_slot];
    Omk4FighterSim *vic = &sim->fighters[victim_slot];
    const Omk4FighterCombatProfile *prof = omk4_fighter_combat_profile((Omk4FighterId)att->fighter_id);

    sim->fight_phase = OMK4_FIGHT_FATALITY_EXEC;
    sim->phase_timer = 150;
    sim->fatality_performed = 1;
    att->state = OMK4_FSTATE_FATALITY_ACT;
    att->active_move = OMK4_MOVE_FATALITY;
    att->state_frame = 0;
    att->state_duration = 150;
    att->vx = att->vy = att->vz = 0;

    vic->state = OMK4_FSTATE_FATALITY_VICTIM;
    vic->state_frame = 0;
    vic->state_duration = 150;
    vic->vx = vic->vy = vic->vz = 0;

    sim->cam_shake_frames = 22;
    sim->cam_shake_mag = 9000;
    set_banner(sim, 4, 140); /* FATALITY! */
    emit_sfx(sim, prof->fatality.sfx_id, vic->x, OMK4_FP_ONE);
    emit_sfx(sim, OMK4_SFX_FATALITY_STING, 0, OMK4_FP_ONE);
    spawn_blood_burst(sim, vic->x, 62000, vic->z, -att->facing, 20);
    spawn_spark_burst(sim, OMK4_PART_FIRE, vic->x, 58000, vic->z, prof->fatality.color_rgba, 14);
}

static void apply_hit_to_defender(Omk4SimState *sim,
                                  int32_t att_slot,
                                  int32_t damage,
                                  int32_t chip_damage,
                                  int32_t hitstun,
                                  int32_t blockstun,
                                  int32_t knockback_x,
                                  int32_t launch_y,
                                  Omk4HitHeight height,
                                  int32_t knocks_down,
                                  int32_t disarms,
                                  int32_t hitstop,
                                  uint32_t sfx_hit,
                                  Omk4SpecialArchetype sp_effect,
                                  bool is_special)
{
    int32_t def_slot = 1 - att_slot;
    Omk4FighterSim *att = &sim->fighters[att_slot];
    Omk4FighterSim *def = &sim->fighters[def_slot];

    if (def->invuln_frames > 0 && sim->fight_phase == OMK4_FIGHT_ACTIVE) {
        return;
    }

    /* During Finish Him, any connecting hit finishes the opponent cleanly! */
    if (sim->fight_phase == OMK4_FIGHT_FINISH_HIM) {
        def->health = 0;
        def->state = OMK4_FSTATE_KO;
        def->state_frame = 0;
        def->vx = att->facing * 32000;
        def->vy = 26000;
        spawn_blood_burst(sim, def->x, 58000, def->z, att->facing, 14);
        emit_sfx(sim, sfx_hit ? sfx_hit : OMK4_SFX_HIT_UPPERCUT, def->x, OMK4_FP_ONE);
        sim->fight_phase = OMK4_FIGHT_ROUND_OVER;
        sim->phase_timer = 110;
        att->state = OMK4_FSTATE_VICTORY;
        att->state_frame = 0;
        set_banner(sim, 5, 110);
        emit_sfx(sim, OMK4_SFX_VICTORY_STING, 0, OMK4_FP_ONE);
        return;
    }

    /* Check block validity (unblockable beats block; low beats stand block; overhead beats crouch block). */
    bool blocked = false;
    if (height != OMK4_HIT_UNBLOCKABLE && def->y == 0) {
        if (def->state == OMK4_FSTATE_BLOCK_HIGH && height != OMK4_HIT_LOW) {
            blocked = true;
        } else if (def->state == OMK4_FSTATE_BLOCK_LOW && height != OMK4_HIT_OVERHEAD) {
            blocked = true;
        }
    }

    int32_t hit_y = (def->state == OMK4_FSTATE_CROUCH || def->state == OMK4_FSTATE_BLOCK_LOW)
                        ? 42000 : 64000;

    if (blocked) {
        def->health -= chip_damage;
        if (def->health < 1 && sim->mode == OMK4_MODE_PRACTICE) {
            def->health = 1;
        }
        if (def->health < 0) {
            def->health = 0;
        }
        if (chip_damage > 0) {
            def->flawless_round = 0;
        }
        def->state = OMK4_FSTATE_BLOCKSTUN;
        def->state_frame = 0;
        def->stun_frames = blockstun > 0 ? blockstun : 10;
        def->vx = att->facing * (knockback_x / 2);
        sim->hitstop_frames = hitstop > 2 ? 2 : hitstop;
        emit_sfx(sim, OMK4_SFX_BLOCK, def->x, OMK4_FP_ONE);
        spawn_spark_burst(sim, OMK4_PART_BLOCK_SPARK,
                          (att->x + def->x) / 2, hit_y, def->z,
                          OMK4_RGBA_PACK(120, 200, 255, 255), 7);
    } else {
        /* Clear Reptile invisibility on hit. */
        def->invisible_frames = 0;
        def->flawless_round = 0;

        /* Combo scaling & tracking */
        bool extending_combo = (def->state == OMK4_FSTATE_HITSTUN ||
                                def->state == OMK4_FSTATE_LAUNCHED ||
                                def->state == OMK4_FSTATE_FROZEN);
        if (extending_combo) {
            att->combo_hits++;
        } else {
            att->combo_hits = 1;
            att->combo_damage = 0;
        }

        /* Slight combo scaling after hit 3 */
        int32_t scaled_dmg = damage;
        if (att->combo_hits >= 4) {
            scaled_dmg = (damage * 7) / 10;
        }
        att->combo_damage += scaled_dmg;
        if (att->combo_hits >= 2) {
            att->combo_banner_timer = 90;
        }

        def->health -= scaled_dmg;
        def->last_damage_taken = scaled_dmg;
        if (def->health < 0) {
            def->health = 0;
        }

        /* MK4 Authentic Maximum Damage Breaker! */
        if (att->combo_hits >= 3 && att->combo_damage >= OMK4_MAX_DAMAGE_THRESH &&
            def->health > 0) {
            att->vx = -att->facing * 38000;
            att->vy = 22000;
            att->state = OMK4_FSTATE_LAUNCHED;
            att->state_frame = 0;
            def->vx = att->facing * 42000;
            def->vy = 26000;
            def->state = OMK4_FSTATE_LAUNCHED;
            def->state_frame = 0;
            def->invuln_frames = 25;
            sim->max_damage_banner_timer = 90;
            set_banner(sim, 7, 90);
            sim->cam_shake_frames = 14;
            sim->cam_shake_mag = 7500;
            emit_sfx(sim, OMK4_SFX_MAX_DAMAGE, 0, OMK4_FP_ONE);
            spawn_spark_burst(sim, OMK4_PART_HIT_SPARK, def->x, hit_y, def->z,
                              OMK4_RGBA_PACK(255, 210, 60, 255), 18);
            return;
        }

        if (disarms && def->weapon_drawn) {
            drop_fighter_weapon(sim, def_slot);
        }

        sim->hitstop_frames = hitstop;
        if (hitstop >= 6) {
            sim->cam_shake_frames = hitstop + 4;
            sim->cam_shake_mag = 5500;
        }

        emit_sfx(sim, sfx_hit ? sfx_hit : OMK4_SFX_HIT_LIGHT, def->x, OMK4_FP_ONE);
        if (scaled_dmg >= 6500) {
            emit_sfx(sim, OMK4_SFX_BLOOD_SPLASH, def->x, 52000);
        }

        int32_t blood_count = (scaled_dmg >= 8000) ? 14 : (scaled_dmg >= 5000 ? 8 : 4);
        spawn_blood_burst(sim, def->x, hit_y, def->z, att->facing, blood_count);
        spawn_spark_burst(sim, OMK4_PART_HIT_SPARK,
                          (att->x + def->x) / 2, hit_y, def->z,
                          OMK4_RGBA_PACK(255, 225, 110, 255), 6);

        /* Special status effects */
        if (is_special && sp_effect == OMK4_SP_ICE_FREEZE && def->state != OMK4_FSTATE_FROZEN) {
            def->state = OMK4_FSTATE_FROZEN;
            def->state_frame = 0;
            def->stun_frames = 75;
            def->vx = 0;
            def->vy = 0;
            spawn_spark_burst(sim, OMK4_PART_ICE, def->x, hit_y, def->z,
                              OMK4_RGBA_PACK(120, 230, 255, 255), 14);
        } else if (is_special && sp_effect == OMK4_SP_SPEAR_PULL) {
            def->state = OMK4_FSTATE_HITSTUN;
            def->state_frame = 0;
            def->stun_frames = 44;
            /* Yank victim across the arena right in front of Scorpion! */
            def->x = i32_clamp(att->x + att->facing * 52000, OMK4_ARENA_MIN_X, OMK4_ARENA_MAX_X);
            def->z = att->z;
            def->vx = 0;
            def->vy = 0;
        } else if (launch_y > 0 || def->y > 0 || knocks_down) {
            def->state = OMK4_FSTATE_LAUNCHED;
            def->state_frame = 0;
            def->stun_frames = hitstun;
            def->vx = att->facing * (knockback_x / 3);
            def->vy = (launch_y > 0) ? launch_y : 18000;
            def->juggle_count++;
        } else {
            def->state = OMK4_FSTATE_HITSTUN;
            def->state_frame = 0;
            def->stun_frames = hitstun;
            def->vx = att->facing * (knockback_x / 3);
        }
    }

    /* Check KO (never KO in Practice mode — clamp at 1 HP). */
    if (sim->mode == OMK4_MODE_PRACTICE && def->health <= 0) {
        def->health = 1;
    }
    if (def->health <= 0 && sim->fight_phase == OMK4_FIGHT_ACTIVE) {
        att->rounds_won++;
        if (att_slot == 0 && sim->mode == OMK4_MODE_ARCADE) {
            sim->arcade_score += 10000 + (att->flawless_round ? 25000 : 0);
        }
        if (att->rounds_won >= sim->options.rounds_to_win) {
            /* Final round -> FINISH HIM! window */
            sim->fight_phase = OMK4_FIGHT_FINISH_HIM;
            sim->phase_timer = 240;
            sim->winner_slot = att_slot;
            def->health = 1;
            def->state = OMK4_FSTATE_DIZZY;
            def->state_frame = 0;
            def->y = 0;
            def->vx = def->vy = def->vz = 0;
            set_banner(sim, 3, 120); /* FINISH HIM! */
            emit_sfx(sim, OMK4_SFX_FINISH_HIM, 0, OMK4_FP_ONE);
        } else {
            sim->fight_phase = OMK4_FIGHT_ROUND_OVER;
            sim->phase_timer = 110;
            sim->winner_slot = att_slot;
            def->state = OMK4_FSTATE_KO;
            def->state_frame = 0;
            def->vx = att->facing * 26000;
            def->vy = 24000;
            att->state = OMK4_FSTATE_VICTORY;
            att->state_frame = 0;
            set_banner(sim, att->flawless_round ? 6 : 5, 110);
            emit_sfx(sim, att->flawless_round ? OMK4_SFX_FLAWLESS : OMK4_SFX_VICTORY_STING,
                     0, OMK4_FP_ONE);
        }
    }
}

/* ---- Deterministic Arcade AI Controller ---- */

static uint32_t compute_ai_buttons(Omk4SimState *sim, int32_t slot)
{
    Omk4FighterSim *me = &sim->fighters[slot];
    Omk4FighterSim *opp = &sim->fighters[1 - slot];
    int32_t diff = i32_clamp(sim->options.difficulty, 0, 5);

    if (sim->fight_phase == OMK4_FIGHT_FINISH_HIM) {
        if (sim->winner_slot == slot && sim->phase_timer < 180) {
            int32_t dist = i32_abs(opp->x - me->x);
            if (dist > 85000) {
                return (me->facing > 0) ? OMK4_SIM_BTN_RIGHT : OMK4_SIM_BTN_LEFT;
            }
            /* Trigger fatality or finishing blow! */
            return (diff >= 2) ? (OMK4_SIM_BTN_HP | OMK4_SIM_BTN_BLK) : OMK4_SIM_BTN_HP;
        }
        return 0u;
    }

    if (sim->fight_phase != OMK4_FIGHT_ACTIVE) {
        return 0u;
    }

    uint32_t fwd_btn = (me->facing > 0) ? OMK4_SIM_BTN_RIGHT : OMK4_SIM_BTN_LEFT;
    uint32_t back_btn = (me->facing > 0) ? OMK4_SIM_BTN_LEFT : OMK4_SIM_BTN_RIGHT;
    int32_t dx = i32_abs(opp->x - me->x);

    /* React to incoming projectiles: block or 3D sidestep! */
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES; i++) {
        const Omk4ProjectileSim *pr = &sim->projectiles[i];
        if (pr->active && pr->owner != slot && i32_abs(pr->x - me->x) < 110000) {
            int32_t react = sim_rng_range(sim, 0, 9);
            if (react < 2 + diff) {
                return (react == 0) ? OMK4_SIM_BTN_SIDESTEP_UP : OMK4_SIM_BTN_BLK;
            }
        }
    }

    /* Block opponent attacks reactively on higher difficulty */
    if ((opp->state == OMK4_FSTATE_ATTACK || opp->state == OMK4_FSTATE_SPECIAL) &&
        dx < 95000 && me->ai_cooldown <= 0) {
        if (sim_rng_range(sim, 0, 10) < 2 + diff) {
            me->ai_plan = 1; /* block */
            me->ai_plan_timer = 14;
        }
    }

    if (me->ai_plan_timer > 0) {
        me->ai_plan_timer--;
        if (me->ai_plan == 1) {
            return OMK4_SIM_BTN_BLK;
        }
        if (me->ai_plan == 2) {
            return fwd_btn | OMK4_SIM_BTN_RUN;
        }
        if (me->ai_plan == 3) {
            return back_btn;
        }
        /* Plan 4: execute special 1 directly on plan end */
        if (me->ai_plan == 4) {
            const Omk4FighterCombatProfile *prof =
                omk4_fighter_combat_profile((Omk4FighterId)me->fighter_id);
            const Omk4SpecialMoveDef *sp = &prof->specials[0];
            uint32_t d1 = (sp->dir1 == OMK4_MDIR_BACK) ? back_btn
                        : (sp->dir1 == OMK4_MDIR_FWD ? fwd_btn : OMK4_SIM_BTN_DOWN);
            uint32_t d2 = (sp->dir2 == OMK4_MDIR_BACK) ? back_btn
                        : (sp->dir2 == OMK4_MDIR_FWD ? fwd_btn : OMK4_SIM_BTN_DOWN);
            if (me->ai_plan_timer == 4) return d1;
            if (me->ai_plan_timer == 2) return 0u;
            if (me->ai_plan_timer == 1) return d2;
            if (me->ai_plan_timer == 0) return sp->button_mask;
            return 0u;
        }
    }

    if (me->ai_cooldown > 0) {
        me->ai_cooldown--;
        if (dx > 95000) {
            return fwd_btn;
        }
        return 0u;
    }

    /* Anti-air uppercut if opponent jumps in close */
    if (opp->y > 28000 && dx < 72000 && sim_rng_range(sim, 0, 8) < 2 + diff) {
        me->ai_cooldown = 24 - diff * 2;
        return OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP;
    }

    int32_t roll = sim_rng_range(sim, 0, 99);
    me->ai_cooldown = i32_clamp(26 - diff * 3 + sim_rng_range(sim, 0, 10), 6, 36);

    if (dx > 125000) {
        if (roll < 35) {
            me->ai_plan = 4; /* throw special projectile/dash */
            me->ai_plan_timer = 5;
            return 0u;
        }
        if (roll < 75) {
            me->ai_plan = 2; /* run forward */
            me->ai_plan_timer = 18;
            return fwd_btn | OMK4_SIM_BTN_RUN;
        }
        if (roll < 88 && !me->weapon_drawn && !me->weapon_dropped) {
            return OMK4_SIM_BTN_WEAPON;
        }
        return fwd_btn | OMK4_SIM_BTN_UP; /* jump in */
    }

    /* Close / mid combat */
    if (roll < 20) return OMK4_SIM_BTN_HP;
    if (roll < 36) return OMK4_SIM_BTN_HK;
    if (roll < 50) return back_btn | OMK4_SIM_BTN_LK; /* sweep */
    if (roll < 62) return OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP; /* uppercut */
    if (roll < 72 && dx < 54000) return OMK4_SIM_BTN_THROW;
    if (roll < 82) return back_btn | OMK4_SIM_BTN_HK; /* roundhouse */
    if (roll < 90) return OMK4_SIM_BTN_SIDESTEP_DOWN;
    me->ai_plan = 3;
    me->ai_plan_timer = 10;
    return back_btn;
}

static uint32_t compute_practice_dummy_buttons(Omk4SimState *sim)
{
    switch (sim->options.practice_dummy) {
    case OMK4_DUMMY_CROUCH:    return OMK4_SIM_BTN_DOWN;
    case OMK4_DUMMY_BLOCK_ALL: return OMK4_SIM_BTN_BLK;
    case OMK4_DUMMY_JUMP:      return (sim->fight_tick % 45 == 0) ? OMK4_SIM_BTN_UP : 0u;
    case OMK4_DUMMY_CPU:       return compute_ai_buttons(sim, 1);
    case OMK4_DUMMY_STAND:
    default:                   return 0u;
    }
}

/* ---- Single-Fighter Fight Tick ---- */

static void step_fighter(Omk4SimState *sim, int32_t slot, uint32_t btn)
{
    Omk4FighterSim *f = &sim->fighters[slot];
    Omk4FighterSim *opp = &sim->fighters[1 - slot];
    const Omk4FighterCombatProfile *prof = omk4_fighter_combat_profile((Omk4FighterId)f->fighter_id);

    uint32_t pressed = btn & ~f->prev_buttons;
    f->prev_buttons = btn;

    /* Push into circular motion history ring */
    f->input_hist[f->input_hist_head] = btn;
    f->input_hist_head = (f->input_hist_head + 1u) % OMK4_SIM_INPUT_HIST;

    /* Smooth display health bar trailing */
    if (f->display_health > f->health) {
        int32_t diff = f->display_health - f->health;
        int32_t step = diff > 900 ? diff / 8 : 220;
        f->display_health -= step;
        if (f->display_health < f->health) {
            f->display_health = f->health;
        }
    } else {
        f->display_health = f->health;
    }

    if (f->invuln_frames > 0) f->invuln_frames--;
    if (f->invisible_frames > 0) f->invisible_frames--;
    if (f->combo_banner_timer > 0) f->combo_banner_timer--;
    if (f->combo_window > 0) {
        f->combo_window--;
        if (f->combo_window == 0) {
            f->combo_step = 0;
        }
    }

    f->state_frame++;
    f->anim_frame++;

    /* Regenerate run stamina when not running */
    if (f->state != OMK4_FSTATE_RUN && f->stamina < OMK4_MAX_STAMINA) {
        f->stamina = i32_clamp(f->stamina + 420, 0, OMK4_MAX_STAMINA);
    }

    /* Update facing toward opponent when grounded & neutral */
    if (f->y == 0 && (f->state == OMK4_FSTATE_IDLE ||
                      f->state == OMK4_FSTATE_WALK_FWD ||
                      f->state == OMK4_FSTATE_WALK_BACK ||
                      f->state == OMK4_FSTATE_CROUCH ||
                      f->state == OMK4_FSTATE_BLOCK_HIGH ||
                      f->state == OMK4_FSTATE_BLOCK_LOW)) {
        if (opp->x > f->x + 6000) f->facing = 1;
        else if (opp->x < f->x - 6000) f->facing = -1;
    }

    /* Passive states: KO, Victory, Dizzy, Fatality, Intro */
    if (f->state == OMK4_FSTATE_KO || f->state == OMK4_FSTATE_VICTORY ||
        f->state == OMK4_FSTATE_DIZZY || f->state == OMK4_FSTATE_FATALITY_ACT ||
        f->state == OMK4_FSTATE_FATALITY_VICTIM) {
        if (f->y > 0 || f->vy > 0) {
            f->x += f->vx;
            f->y += f->vy;
            f->vy -= OMK4_GRAVITY_FP;
            if (f->y <= 0) {
                f->y = 0;
                f->vx = 0;
                f->vy = 0;
            }
        }
        return;
    }

    /* Stun / Frozen */
    if (f->state == OMK4_FSTATE_HITSTUN ||
        f->state == OMK4_FSTATE_BLOCKSTUN ||
        f->state == OMK4_FSTATE_FROZEN) {
        f->x += f->vx;
        f->vx = (f->vx * 7) / 10;
        if (f->stun_frames > 0) {
            f->stun_frames--;
        }
        if (f->stun_frames <= 0) {
            f->state = OMK4_FSTATE_IDLE;
            f->state_frame = 0;
            f->vx = 0;
        }
        return;
    }

    /* Launched / Knockdown / Getup */
    if (f->state == OMK4_FSTATE_LAUNCHED) {
        f->x += f->vx;
        f->y += f->vy;
        f->vy -= OMK4_GRAVITY_FP;
        if (f->y <= 0) {
            f->y = 0;
            f->vx = 0;
            f->vy = 0;
            f->juggle_count = 0;
            f->state = OMK4_FSTATE_KNOCKDOWN;
            f->state_frame = 0;
            f->state_duration = 26;
            emit_sfx(sim, OMK4_SFX_SWEEP_FALL, f->x, 52000);
            spawn_spark_burst(sim, OMK4_PART_DUST, f->x, 6000, f->z,
                              OMK4_RGBA_PACK(180, 170, 150, 200), 6);
        }
        return;
    }
    if (f->state == OMK4_FSTATE_KNOCKDOWN) {
        if (f->state_frame >= f->state_duration) {
            f->state = OMK4_FSTATE_GETUP;
            f->state_frame = 0;
            f->state_duration = 14;
            f->invuln_frames = 16;
        }
        return;
    }
    if (f->state == OMK4_FSTATE_GETUP || f->state == OMK4_FSTATE_WEAPON_DRAW ||
        f->state == OMK4_FSTATE_PROP_PICKUP) {
        if (f->state_frame >= f->state_duration) {
            f->state = OMK4_FSTATE_IDLE;
            f->state_frame = 0;
        }
        return;
    }

    /* 3D Sidestep arc */
    if (f->state == OMK4_FSTATE_SIDESTEP) {
        f->z += f->sidestep_dir * 6200;
        f->z = i32_clamp(f->z, OMK4_ARENA_MIN_Z, OMK4_ARENA_MAX_Z);
        if (f->state_frame >= f->state_duration) {
            f->state = OMK4_FSTATE_IDLE;
            f->state_frame = 0;
            f->vz = 0;
        }
        return;
    }

    /* Active Attack / Special / Throw */
    if (f->state == OMK4_FSTATE_ATTACK ||
        f->state == OMK4_FSTATE_SPECIAL ||
        f->state == OMK4_FSTATE_THROW) {
        /* Apply airborne gravity if jump-attacking */
        if (f->y > 0 || f->vy != 0) {
            f->x += f->vx;
            f->y += f->vy;
            f->vy -= OMK4_GRAVITY_FP;
            if (f->y <= 0) {
                f->y = 0;
                f->vx = 0;
                f->vy = 0;
                f->state = OMK4_FSTATE_IDLE;
                f->active_move = OMK4_MOVE_NONE;
                f->state_frame = 0;
                return;
            }
        }

        if (f->active_move == OMK4_MOVE_SPECIAL_1 || f->active_move == OMK4_MOVE_SPECIAL_2) {
            int32_t sp_idx = (f->active_move == OMK4_MOVE_SPECIAL_2) ? 1 : 0;
            const Omk4SpecialMoveDef *sp = &prof->specials[sp_idx];
            if (f->state_frame == sp->startup && !f->move_hit_applied) {
                switch (sp->archetype) {
                case OMK4_SP_PROJECTILE:
                case OMK4_SP_SPEAR_PULL:
                case OMK4_SP_ICE_FREEZE:
                    spawn_projectile(sim, slot, (int32_t)sp->archetype, OMK4_PROP_NONE,
                                     f->x + f->facing * 42000, 62000, f->z,
                                     f->facing * sp->proj_speed, 0,
                                     sp->damage, sp->chip_damage, sp->color_rgba, sp_idx);
                    f->move_hit_applied = 1;
                    break;
                case OMK4_SP_TELEPORT_STRIKE:
                    spawn_spark_burst(sim, OMK4_PART_FIRE, f->x, 55000, f->z, sp->color_rgba, 10);
                    f->x = i32_clamp(opp->x - opp->facing * 56000, OMK4_ARENA_MIN_X, OMK4_ARENA_MAX_X);
                    f->z = opp->z;
                    f->facing = (opp->x >= f->x) ? 1 : -1;
                    spawn_spark_burst(sim, OMK4_PART_FIRE, f->x, 55000, f->z, sp->color_rgba, 10);
                    break;
                case OMK4_SP_SKY_STOMP:
                    f->x = opp->x;
                    f->z = opp->z;
                    f->y = 140000;
                    f->vy = -16000;
                    break;
                case OMK4_SP_INVISIBILITY:
                    f->invisible_frames = 300;
                    f->move_hit_applied = 1;
                    spawn_spark_burst(sim, OMK4_PART_DUST, f->x, 55000, f->z, sp->color_rgba, 10);
                    break;
                case OMK4_SP_GROUND_POUND:
                    sim->cam_shake_frames = 14;
                    sim->cam_shake_mag = 6500;
                    spawn_spark_burst(sim, OMK4_PART_DUST, f->x, 8000, f->z, sp->color_rgba, 14);
                    if (opp->y == 0 && i32_abs(opp->x - f->x) < 220000) {
                        apply_hit_to_defender(sim, slot, sp->damage, sp->chip_damage,
                                              26, 12, 24000, 34000, OMK4_HIT_LOW,
                                              1, 0, 6, sp->sfx_id, sp->archetype, true);
                    }
                    f->move_hit_applied = 1;
                    break;
                case OMK4_SP_WHIRLWIND:
                    spawn_spark_burst(sim, OMK4_PART_ICE, opp->x, 50000, opp->z, sp->color_rgba, 12);
                    if (i32_abs(opp->x - f->x) < 160000) {
                        opp->x = (opp->x + f->x + f->facing * 55000) / 2;
                        apply_hit_to_defender(sim, slot, sp->damage, sp->chip_damage,
                                              30, 12, 8000, 38000, OMK4_HIT_MID,
                                              0, 0, 5, sp->sfx_id, sp->archetype, true);
                    }
                    f->move_hit_applied = 1;
                    break;
                case OMK4_SP_DASH_KICK:
                case OMK4_SP_SLIDE:
                default:
                    break;
                }
            }

            /* Active frames for dash/slide/teleport/stomp melee specials */
            if (f->state_frame >= sp->startup &&
                f->state_frame < sp->startup + sp->active) {
                if (sp->archetype == OMK4_SP_DASH_KICK || sp->archetype == OMK4_SP_SLIDE) {
                    f->x += f->facing * sp->proj_speed;
                    spawn_particle(sim, OMK4_PART_FIRE, f->x, 45000, f->z,
                                   -f->facing * 1500, 800, 0, 10, 9000, sp->color_rgba);
                }
                if (!f->move_hit_applied &&
                    (sp->archetype == OMK4_SP_DASH_KICK ||
                     sp->archetype == OMK4_SP_SLIDE ||
                     sp->archetype == OMK4_SP_TELEPORT_STRIKE ||
                     sp->archetype == OMK4_SP_SKY_STOMP)) {
                    int32_t dx = (opp->x - f->x) * f->facing;
                    int32_t dz = i32_abs(opp->z - f->z);
                    if (dx >= -24000 && dx <= 76000 && dz <= 42000) {
                        Omk4HitHeight hh = (sp->archetype == OMK4_SP_SLIDE) ? OMK4_HIT_LOW
                                         : (sp->archetype == OMK4_SP_SKY_STOMP ? OMK4_HIT_OVERHEAD : OMK4_HIT_MID);
                        apply_hit_to_defender(sim, slot, sp->damage, sp->chip_damage,
                                              24, 12, 34000, 26000, hh,
                                              1, 0, 6, OMK4_SFX_HIT_HEAVY, sp->archetype, true);
                        f->move_hit_applied = 1;
                    }
                }
            }
        } else {
            /* Standard / Weapon / Throw / Combo melee moves */
            const Omk4MoveFrameData *md = omk4_move_frame_data((Omk4MoveId)f->active_move);
            if (f->active_move == OMK4_MOVE_PROP_THROW && f->state_frame == md->startup && !f->move_hit_applied) {
                int32_t pkind = OMK4_PROP_ROCK;
                if (f->holding_prop >= 0 && f->holding_prop < (int32_t)OMK4_SIM_MAX_PROPS) {
                    pkind = sim->props[f->holding_prop].kind;
                    sim->props[f->holding_prop].active = 0;
                }
                f->holding_prop = -1;
                spawn_projectile(sim, slot, -1, pkind,
                                 f->x + f->facing * 36000, 64000, f->z,
                                 f->facing * 10800, 4200,
                                 md->damage, md->chip_damage,
                                 (pkind == OMK4_PROP_SKULL) ? OMK4_RGBA_PACK(235, 225, 200, 255)
                                                            : OMK4_RGBA_PACK(140, 130, 120, 255),
                                 0);
                f->move_hit_applied = 1;
            } else if (!f->move_hit_applied &&
                       f->state_frame >= md->startup &&
                       f->state_frame < md->startup + md->active) {
                int32_t reach_x = md->reach_x;
                int32_t dmg = md->damage;
                if (f->active_move == OMK4_MOVE_WEAPON_LIGHT ||
                    f->active_move == OMK4_MOVE_WEAPON_HEAVY) {
                    reach_x += prof->weapon_reach_bonus;
                    dmg += prof->weapon_damage_bonus;
                }
                int32_t dx = (opp->x - f->x) * f->facing;
                int32_t dz = i32_abs(opp->z - f->z);
                int32_t dy = i32_abs(opp->y - f->y);
                if (dx >= -12000 && dx <= reach_x && dz <= md->reach_z && dy <= 95000) {
                    /* High punches whiff crouching opponents unless crouching/mid/low/uppercut */
                    bool whiff_high = (md->height == OMK4_HIT_HIGH &&
                                       f->active_move != OMK4_MOVE_UPPERCUT &&
                                       f->active_move != OMK4_MOVE_ROUNDHOUSE &&
                                       opp->state == OMK4_FSTATE_CROUCH);
                    if (!whiff_high) {
                        apply_hit_to_defender(sim, slot, dmg, md->chip_damage,
                                              md->hitstun, md->blockstun,
                                              md->knockback_x, md->launch_y,
                                              md->height, md->knocks_down,
                                              md->disarms, md->hitstop,
                                              md->sfx_hit, OMK4_SP_PROJECTILE, false);
                        f->move_hit_applied = 1;
                        /* Open dial-a-combo cancel window on hit! */
                        if (f->active_move == OMK4_MOVE_HIGH_PUNCH ||
                            f->active_move == OMK4_MOVE_LOW_PUNCH ||
                            f->active_move == OMK4_MOVE_HIGH_KICK ||
                            f->active_move == OMK4_MOVE_LOW_KICK) {
                            f->combo_window = 16;
                            if (f->combo_step < 3) {
                                f->combo_step++;
                            }
                        }
                    }
                }
            }

            /* Allow dial-a-combo chain cancel during recovery after connecting! */
            if (f->move_hit_applied && f->combo_window > 0 && f->combo_step > 0 &&
                f->state_frame >= md->startup + 2) {
                if (f->combo_step >= 2 && (btn & OMK4_SIM_BTN_DOWN) && (pressed & OMK4_SIM_BTN_HP)) {
                    f->combo_step = 0;
                    f->combo_window = 0;
                    start_attack(sim, slot, OMK4_MOVE_COMBO_LAUNCHER);
                    return;
                }
                if (f->combo_step >= 3 && (pressed & (OMK4_SIM_BTN_HK | OMK4_SIM_BTN_HP))) {
                    f->combo_step = 0;
                    f->combo_window = 0;
                    start_attack(sim, slot, OMK4_MOVE_COMBO_FINISHER);
                    return;
                }
                if (f->combo_step == 1 && (pressed & OMK4_SIM_BTN_HP)) {
                    start_attack(sim, slot, OMK4_MOVE_HIGH_PUNCH);
                    return;
                }
                if (f->combo_step == 2 && (pressed & OMK4_SIM_BTN_HK)) {
                    start_attack(sim, slot, OMK4_MOVE_HIGH_KICK);
                    return;
                }
            }
        }

        if (f->state_frame >= f->state_duration) {
            f->state = (f->y > 0) ? OMK4_FSTATE_JUMP : OMK4_FSTATE_IDLE;
            f->active_move = OMK4_MOVE_NONE;
            f->state_frame = 0;
        }
        return;
    }

    /* No fighter actions during round intro */
    if (sim->fight_phase != OMK4_FIGHT_ACTIVE && sim->fight_phase != OMK4_FIGHT_FINISH_HIM) {
        return;
    }

    /* During Finish Him, check Fatality trigger! */
    if (sim->fight_phase == OMK4_FIGHT_FINISH_HIM && sim->winner_slot == slot) {
        bool fatality_input = ((btn & OMK4_SIM_BTN_BLK) && (pressed & (OMK4_SIM_BTN_HP | OMK4_SIM_BTN_HK))) ||
                              ((pressed & OMK4_SIM_BTN_THROW) != 0u) ||
                              ((pressed & OMK4_SIM_BTN_WEAPON) != 0u);
        if (fatality_input && i32_abs(opp->x - f->x) < 165000) {
            trigger_fatality(sim, slot);
            return;
        }
    }

    /* Airborne jump physics + jump attacks */
    if (f->state == OMK4_FSTATE_JUMP || f->y > 0) {
        if (pressed & (OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
            start_attack(sim, slot, OMK4_MOVE_JUMP_PUNCH);
            return;
        }
        if (pressed & (OMK4_SIM_BTN_HK | OMK4_SIM_BTN_LK)) {
            start_attack(sim, slot, OMK4_MOVE_JUMP_KICK);
            return;
        }
        f->x += f->vx;
        f->y += f->vy;
        f->vy -= OMK4_GRAVITY_FP;
        if (f->y <= 0) {
            f->y = 0;
            f->vx = 0;
            f->vy = 0;
            f->state = OMK4_FSTATE_IDLE;
            f->state_frame = 0;
            spawn_spark_burst(sim, OMK4_PART_DUST, f->x, 4000, f->z,
                              OMK4_RGBA_PACK(170, 160, 140, 180), 4);
        }
        return;
    }

    /* ---- Grounded Neutral Decision Tree ---- */

    bool holding_fwd = (f->facing > 0) ? ((btn & OMK4_SIM_BTN_RIGHT) != 0u)
                                       : ((btn & OMK4_SIM_BTN_LEFT) != 0u);
    bool holding_back = (f->facing > 0) ? ((btn & OMK4_SIM_BTN_LEFT) != 0u)
                                        : ((btn & OMK4_SIM_BTN_RIGHT) != 0u);
    bool holding_down = (btn & OMK4_SIM_BTN_DOWN) != 0u;
    bool holding_up   = (btn & OMK4_SIM_BTN_UP) != 0u;
    bool holding_blk  = (btn & OMK4_SIM_BTN_BLK) != 0u;
    bool holding_run  = (btn & OMK4_SIM_BTN_RUN) != 0u;

    /* 1. Check character-authentic Special Moves first! */
    if (match_special_motion(f, &prof->specials[0], pressed)) {
        start_attack(sim, slot, OMK4_MOVE_SPECIAL_1);
        return;
    }
    if (match_special_motion(f, &prof->specials[1], pressed)) {
        start_attack(sim, slot, OMK4_MOVE_SPECIAL_2);
        return;
    }

    /* 2. Throw held arena prop (rock/skull) on any attack button! */
    if (f->holding_prop >= 0 &&
        (pressed & (OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP | OMK4_SIM_BTN_HK | OMK4_SIM_BTN_LK))) {
        start_attack(sim, slot, OMK4_MOVE_PROP_THROW);
        return;
    }

    /* 3. Pick up nearby floor prop / dropped weapon (D + RUN or WEAPON near prop) */
    if ((holding_down && (pressed & OMK4_SIM_BTN_RUN)) || (pressed & OMK4_SIM_BTN_WEAPON)) {
        for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROPS; i++) {
            Omk4ArenaPropSim *pr = &sim->props[i];
            if (!pr->active || pr->y > 12000) continue;
            if (i32_abs(pr->x - f->x) < 52000 && i32_abs(pr->z - f->z) < 42000) {
                if (pr->kind == OMK4_PROP_DROPPED_WEAPON) {
                    f->weapon_drawn = 1;
                    f->weapon_dropped = 0;
                    pr->active = 0;
                } else {
                    f->holding_prop = (int32_t)i;
                }
                f->state = OMK4_FSTATE_PROP_PICKUP;
                f->state_frame = 0;
                f->state_duration = 12;
                emit_sfx(sim, OMK4_SFX_WEAPON_DRAW, f->x, OMK4_FP_ONE);
                return;
            }
        }
    }

    /* 4. Draw or sheathe signature weapon */
    if ((pressed & OMK4_SIM_BTN_WEAPON) && !f->weapon_dropped) {
        f->weapon_drawn = f->weapon_drawn ? 0 : 1;
        f->state = OMK4_FSTATE_WEAPON_DRAW;
        f->state_frame = 0;
        f->state_duration = 14;
        emit_sfx(sim, OMK4_SFX_WEAPON_DRAW, f->x, OMK4_FP_ONE);
        return;
    }

    /* 5. Close Throw (dedicated THROW button or close F+LP) */
    int32_t dist_x = i32_abs(opp->x - f->x);
    if ((pressed & OMK4_SIM_BTN_THROW) ||
        (holding_fwd && (pressed & OMK4_SIM_BTN_LP) && dist_x < 52000)) {
        start_attack(sim, slot, OMK4_MOVE_THROW);
        return;
    }

    /* 6. Attack buttons (Weapon attacks when weapon drawn, else authentic MK4 normals) */
    if (f->weapon_drawn) {
        if (pressed & (OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
            start_attack(sim, slot, OMK4_MOVE_WEAPON_LIGHT);
            return;
        }
        if (pressed & (OMK4_SIM_BTN_HK | OMK4_SIM_BTN_LK)) {
            start_attack(sim, slot, OMK4_MOVE_WEAPON_HEAVY);
            return;
        }
    } else {
        if (holding_down && (pressed & OMK4_SIM_BTN_HP)) {
            start_attack(sim, slot, OMK4_MOVE_UPPERCUT);
            return;
        }
        if (holding_back && (pressed & OMK4_SIM_BTN_LK)) {
            start_attack(sim, slot, OMK4_MOVE_SWEEP);
            return;
        }
        if (holding_back && (pressed & OMK4_SIM_BTN_HK)) {
            start_attack(sim, slot, OMK4_MOVE_ROUNDHOUSE);
            return;
        }
        if (holding_down && (pressed & OMK4_SIM_BTN_LP)) {
            start_attack(sim, slot, OMK4_MOVE_CROUCH_PUNCH);
            return;
        }
        if (holding_down && (pressed & (OMK4_SIM_BTN_LK | OMK4_SIM_BTN_HK))) {
            start_attack(sim, slot, OMK4_MOVE_CROUCH_KICK);
            return;
        }
        if (pressed & OMK4_SIM_BTN_HP) {
            start_attack(sim, slot, OMK4_MOVE_HIGH_PUNCH);
            return;
        }
        if (pressed & OMK4_SIM_BTN_LP) {
            start_attack(sim, slot, OMK4_MOVE_LOW_PUNCH);
            return;
        }
        if (pressed & OMK4_SIM_BTN_HK) {
            start_attack(sim, slot, OMK4_MOVE_HIGH_KICK);
            return;
        }
        if (pressed & OMK4_SIM_BTN_LK) {
            start_attack(sim, slot, OMK4_MOVE_LOW_KICK);
            return;
        }
    }

    /* 7. 3D Sidestep (dedicated buttons OR RUN + UP/DOWN) */
    if ((pressed & OMK4_SIM_BTN_SIDESTEP_UP) || (holding_run && (pressed & OMK4_SIM_BTN_UP))) {
        f->state = OMK4_FSTATE_SIDESTEP;
        f->state_frame = 0;
        f->state_duration = 16;
        f->sidestep_dir = -1;
        f->invuln_frames = 8;
        emit_sfx(sim, OMK4_SFX_WHOOSH_LIGHT, f->x, 42000);
        return;
    }
    if ((pressed & OMK4_SIM_BTN_SIDESTEP_DOWN) || (holding_run && (pressed & OMK4_SIM_BTN_DOWN))) {
        f->state = OMK4_FSTATE_SIDESTEP;
        f->state_frame = 0;
        f->state_duration = 16;
        f->sidestep_dir = 1;
        f->invuln_frames = 8;
        emit_sfx(sim, OMK4_SFX_WHOOSH_LIGHT, f->x, 42000);
        return;
    }

    /* 8. Block (standing / crouching) */
    if (holding_blk) {
        f->state = holding_down ? OMK4_FSTATE_BLOCK_LOW : OMK4_FSTATE_BLOCK_HIGH;
        f->vx = 0;
        return;
    }

    /* 9. Jump (neutral / forward / backward) */
    if (holding_up) {
        f->state = OMK4_FSTATE_JUMP;
        f->state_frame = 0;
        f->vy = prof->jump_vel;
        f->vx = holding_fwd ? (f->facing * (prof->walk_speed + 1200))
              : (holding_back ? (-f->facing * prof->walk_speed) : 0);
        emit_sfx(sim, OMK4_SFX_WHOOSH_LIGHT, f->x, 36000);
        return;
    }

    /* 10. Crouch */
    if (holding_down) {
        f->state = OMK4_FSTATE_CROUCH;
        f->vx = 0;
        return;
    }

    /* 11. Run (requires stamina) / Walk */
    if (holding_fwd && holding_run && f->stamina > 2000) {
        f->state = OMK4_FSTATE_RUN;
        f->x += f->facing * prof->run_speed;
        f->stamina = i32_clamp(f->stamina - 680, 0, OMK4_MAX_STAMINA);
        /* Gently realign Z toward opponent while running */
        if (opp->z > f->z + 2500) f->z += 2200;
        else if (opp->z < f->z - 2500) f->z -= 2200;
    } else if (holding_fwd) {
        f->state = OMK4_FSTATE_WALK_FWD;
        f->x += f->facing * prof->walk_speed;
        if (opp->z > f->z + 3000) f->z += 1200;
        else if (opp->z < f->z - 3000) f->z -= 1200;
    } else if (holding_back) {
        f->state = OMK4_FSTATE_WALK_BACK;
        f->x -= f->facing * ((prof->walk_speed * 4) / 5);
    } else {
        f->state = OMK4_FSTATE_IDLE;
        f->vx = 0;
    }
}

/* ---- Projectiles, Props, Particles, Body Push & Camera ---- */

static void step_projectiles(Omk4SimState *sim)
{
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES; i++) {
        Omk4ProjectileSim *pr = &sim->projectiles[i];
        if (!pr->active) continue;

        pr->x += pr->vx;
        pr->y += pr->vy;
        pr->z += pr->vz;
        if (pr->archetype < 0) {
            /* Thrown arena rock/skull arcs under gravity */
            pr->vy -= 900;
        }
        pr->ttl--;

        /* Trail particle */
        if ((sim->frame & 1u) == 0u) {
            spawn_particle(sim, OMK4_PART_FIRE, pr->x, pr->y, pr->z,
                           -pr->vx / 5, sim_rng_range(sim, -600, 1200), 0,
                           10, 8000, pr->color_rgba);
        }

        /* Hit opponent check */
        int32_t def_slot = 1 - pr->owner;
        Omk4FighterSim *def = &sim->fighters[def_slot];
        int32_t def_h = (def->state == OMK4_FSTATE_CROUCH || def->state == OMK4_FSTATE_BLOCK_LOW)
                            ? OMK4_CROUCH_HEIGHT : OMK4_HITBOX_HEIGHT;
        if (i32_abs(pr->x - def->x) <= pr->radius + 26000 &&
            i32_abs(pr->z - def->z) <= 38000 &&
            pr->y >= def->y && pr->y <= def->y + def_h) {
            bool is_sp = (pr->archetype >= 0);
            Omk4SpecialArchetype arch = is_sp ? (Omk4SpecialArchetype)pr->archetype
                                              : OMK4_SP_PROJECTILE;
            apply_hit_to_defender(sim, pr->owner, pr->damage, pr->chip_damage,
                                  22, 11, 24000,
                                  (pr->archetype < 0) ? 24000 : 0,
                                  OMK4_HIT_MID,
                                  (pr->archetype < 0) ? 1 : 0,
                                  0, 5,
                                  is_sp ? OMK4_SFX_HIT_HEAVY : OMK4_SFX_PROP_IMPACT,
                                  arch, is_sp);
            pr->active = 0;
            continue;
        }

        if (pr->ttl <= 0 || pr->x < OMK4_ARENA_MIN_X - 40000 ||
            pr->x > OMK4_ARENA_MAX_X + 40000 || pr->y < 0) {
            pr->active = 0;
        }
    }
}

static void step_props_and_particles(Omk4SimState *sim)
{
    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROPS; i++) {
        Omk4ArenaPropSim *pr = &sim->props[i];
        if (!pr->active) continue;
        /* Follow carrier if held */
        bool held = false;
        for (int32_t s = 0; s < 2; s++) {
            if (sim->fighters[s].holding_prop == (int32_t)i) {
                pr->x = sim->fighters[s].x + sim->fighters[s].facing * 22000;
                pr->y = sim->fighters[s].y + 68000;
                pr->z = sim->fighters[s].z;
                held = true;
            }
        }
        if (held) continue;
        if (pr->y > 0 || pr->vy != 0) {
            pr->x = i32_clamp(pr->x + pr->vx, OMK4_ARENA_MIN_X, OMK4_ARENA_MAX_X);
            pr->y += pr->vy;
            pr->z = i32_clamp(pr->z + pr->vz, OMK4_ARENA_MIN_Z, OMK4_ARENA_MAX_Z);
            pr->vy -= OMK4_GRAVITY_FP;
            pr->rot_bam = (pr->rot_bam + 180) & 4095;
            if (pr->y <= 0) {
                pr->y = 0;
                pr->vx = pr->vy = pr->vz = 0;
            }
        }
    }

    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PARTICLES; i++) {
        Omk4ParticleSim *p = &sim->particles[i];
        if (!p->active) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->z += p->vz;
        if (p->kind == OMK4_PART_BLOOD || p->kind == OMK4_PART_BONE_GORE) {
            p->vy -= 950;
            if (p->y < 0) {
                p->y = 0;
                p->vx /= 2;
                p->vy = 0;
                p->vz /= 2;
            }
        }
        p->life--;
        if (p->life <= 0) {
            p->active = 0;
        }
    }
}

static void resolve_body_push_and_bounds(Omk4SimState *sim)
{
    Omk4FighterSim *a = &sim->fighters[0];
    Omk4FighterSim *b = &sim->fighters[1];

    /* Prevent overlapping when on same ground plane */
    if (i32_abs(a->y - b->y) < 60000 && i32_abs(a->z - b->z) < OMK4_BODY_RADIUS_Z) {
        int32_t dx = b->x - a->x;
        int32_t min_sep = OMK4_BODY_RADIUS_X * 2;
        if (i32_abs(dx) < min_sep) {
            int32_t push = (min_sep - i32_abs(dx)) / 2 + 1;
            if (dx >= 0) {
                a->x -= push;
                b->x += push;
            } else {
                a->x += push;
                b->x -= push;
            }
        }
    }

    for (int32_t i = 0; i < 2; i++) {
        sim->fighters[i].x = i32_clamp(sim->fighters[i].x, OMK4_ARENA_MIN_X, OMK4_ARENA_MAX_X);
        sim->fighters[i].z = i32_clamp(sim->fighters[i].z, OMK4_ARENA_MIN_Z, OMK4_ARENA_MAX_Z);
    }
}

static void update_fight_camera(Omk4SimState *sim)
{
    const Omk4FighterSim *p1 = &sim->fighters[0];
    const Omk4FighterSim *p2 = &sim->fighters[1];

    if (sim->cam_shake_frames > 0) {
        sim->cam_shake_frames--;
    }
    if (sim->cam_intro != OMK4_CAM_INTRO_NONE) {
        step_cam_intro(sim);
        return;
    }

    int32_t mid_x = (p1->x + p2->x) / 2;
    int32_t mid_z = (p1->z + p2->z) / 2;
    int32_t sep = i32_abs(p2->x - p1->x) + i32_abs(p2->z - p1->z) / 2;
    int32_t want_dist = i32_clamp(fp_mul(sep, OMK4_CAM_DIST_K), OMK4_CAM_DIST_MIN, OMK4_CAM_DIST_MAX);

    if (sim->fight_phase == OMK4_FIGHT_FATALITY_EXEC) {
        int32_t vic = (sim->winner_slot == 0) ? 1 : 0;
        want_dist = OMK4_CAM_DIST_MIN;
        if (sim->sky_darken_fp < 54000) {
            sim->sky_darken_fp += 2200;
        }
        if ((sim->phase_timer % 18) == 0 && sim->phase_timer > 30) {
            spawn_blood_burst(sim, sim->fighters[vic].x, 58000, sim->fighters[vic].z,
                              sim_rng_range(sim, -1, 1), 8);
        }
    }

    /* Pan only outside the dead zone, at most 0.05 units/frame. */
    int32_t err = mid_x - sim->cam_x;
    int32_t step = 0;
    if (err > OMK4_CAM_PAN_DEAD) {
        step = (err - OMK4_CAM_PAN_DEAD) / 2;
        if (step > OMK4_CAM_PAN_STEP) step = OMK4_CAM_PAN_STEP;
    } else if (err < -OMK4_CAM_PAN_DEAD) {
        step = (err + OMK4_CAM_PAN_DEAD) / 2;
        if (step < -OMK4_CAM_PAN_STEP) step = -OMK4_CAM_PAN_STEP;
    }
    sim->cam_x += step;

    /* Pull back / come in at 0.05 units/frame when the wanted distance moves
     * more than 0.1 away from the current one. */
    int32_t dist = sim->cam_z - mid_z;
    int32_t ddist = want_dist - dist;
    if (ddist > 6554 || ddist < -6554) {
        dist += (ddist > 0) ? OMK4_CAM_PAN_STEP : -OMK4_CAM_PAN_STEP;
    } else if (dist < OMK4_CAM_DIST_MIN) {
        dist = OMK4_CAM_DIST_MIN;
    }
    sim->cam_z = mid_z + dist;
    sim->cam_y = OMK4_CAM_HEIGHT;
    sim->cam_target_x = sim->cam_x;
    sim->cam_target_y = OMK4_CAM_HEIGHT;
    sim->cam_target_z = mid_z;
}

/* ---- Fight Screen Tick ---- */

static void step_fight_screen(Omk4SimState *sim, uint32_t p1_btn, uint32_t p2_btn)
{
    uint32_t p1_pressed = p1_btn & ~sim->prev_raw_buttons[0];
    uint32_t p2_pressed = p2_btn & ~sim->prev_raw_buttons[1];

    /* Attract demo exits back to Main Menu on any button press */
    if (sim->mode == OMK4_MODE_ATTRACT) {
        if ((p1_pressed | p2_pressed) != 0u) {
            sim->screen = OMK4_SCREEN_MAIN_MENU;
            sim->screen_timer = 0;
            sim->desired_cd_track = 2;
            emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
            return;
        }
        if (sim->fight_tick >= 900) {
            sim->screen = OMK4_SCREEN_ATTRACT;
            sim->screen_timer = 0;
            sim->attract_idle_frames = 0;
            return;
        }
    }

    /* Arcade 2P Join-In when P2 presses START! */
    if (sim->mode == OMK4_MODE_ARCADE && (p2_pressed & OMK4_SIM_BTN_START)) {
        sim->mode = OMK4_MODE_VERSUS;
        sim->screen = OMK4_SCREEN_CHAR_SELECT;
        sim->screen_timer = 0;
        sim->cs_confirmed[0] = 0;
        sim->cs_confirmed[1] = 0;
        sim->cs_stage_select = 0;
        sim->desired_cd_track = 3;
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
        return;
    }

    /* Practice mode quick controls: SELECT cycles dummy, START+SELECT resets round */
    if (sim->mode == OMK4_MODE_PRACTICE) {
        if ((p1_btn & OMK4_SIM_BTN_START) && (p1_pressed & OMK4_SIM_BTN_SELECT)) {
            setup_round(sim, 1);
            return;
        }
        if (p1_pressed & OMK4_SIM_BTN_SELECT) {
            sim->options.practice_dummy = (sim->options.practice_dummy + 1) % OMK4_DUMMY_MODE_COUNT;
            sim->fighters[1].is_cpu = (sim->options.practice_dummy == OMK4_DUMMY_CPU) ? 1 : 0;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
    }

    /* Pause menu (local modes only; never pause during Online Rollback) */
    if (sim->mode != OMK4_MODE_ONLINE && sim->mode != OMK4_MODE_ATTRACT &&
        (p1_pressed & OMK4_SIM_BTN_START)) {
        sim->prev_screen = OMK4_SCREEN_FIGHT;
        sim->screen = OMK4_SCREEN_PAUSE;
        sim->pause_cursor = 0;
        sim->pause_show_movelist = 0;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        return;
    }

    sim->fight_tick++;
    if (sim->announce_banner_timer > 0) {
        sim->announce_banner_timer--;
        if (sim->announce_banner_timer == 0) {
            sim->announce_banner_id = 0;
        }
    }
    if (sim->max_damage_banner_timer > 0) {
        sim->max_damage_banner_timer--;
    }

    /* Hitstop freeze frames */
    if (sim->hitstop_frames > 0) {
        sim->hitstop_frames--;
        step_props_and_particles(sim);
        update_fight_camera(sim);
        return;
    }

    /* Phase management */
    if (sim->fight_phase == OMK4_FIGHT_ROUND_INTRO) {
        sim->phase_timer--;
        if (sim->phase_timer == 25) {
            set_banner(sim, 2, 35); /* FIGHT! */
            emit_sfx(sim, OMK4_SFX_FIGHT_ANNOUNCE, 0, OMK4_FP_ONE);
        }
        if (sim->phase_timer <= 0) {
            sim->fight_phase = OMK4_FIGHT_ACTIVE;
        }
    } else if (sim->fight_phase == OMK4_FIGHT_ACTIVE) {
        /* 99-second countdown timer (disabled in Practice or if round_time_sec == 0) */
        if (sim->mode != OMK4_MODE_PRACTICE && sim->options.round_time_sec > 0) {
            sim->round_timer_sub++;
            if (sim->round_timer_sub >= 60) {
                sim->round_timer_sub = 0;
                if (sim->round_timer_sec > 0) {
                    sim->round_timer_sec--;
                }
                if (sim->round_timer_sec == 0) {
                    int32_t win = (sim->fighters[0].health >= sim->fighters[1].health) ? 0 : 1;
                    sim->fighters[win].rounds_won++;
                    sim->winner_slot = win;
                    sim->fight_phase = OMK4_FIGHT_ROUND_OVER;
                    sim->phase_timer = 110;
                    sim->fighters[win].state = OMK4_FSTATE_VICTORY;
                    set_banner(sim, 5, 110);
                    emit_sfx(sim, OMK4_SFX_VICTORY_STING, 0, OMK4_FP_ONE);
                }
            }
        }
        /* Practice mode auto-heal when idle */
        if (sim->mode == OMK4_MODE_PRACTICE) {
            for (int32_t i = 0; i < 2; i++) {
                Omk4FighterSim *fi = &sim->fighters[i];
                if (fi->state == OMK4_FSTATE_IDLE && fi->state_frame > 75 &&
                    fi->health < OMK4_MAX_HEALTH) {
                    fi->health = i32_clamp(fi->health + 1200, 0, OMK4_MAX_HEALTH);
                }
            }
        }
    } else if (sim->fight_phase == OMK4_FIGHT_FINISH_HIM) {
        sim->phase_timer--;
        if (sim->phase_timer <= 0) {
            int32_t win = sim->winner_slot >= 0 ? sim->winner_slot : 0;
            int32_t lose = 1 - win;
            sim->fighters[lose].health = 0;
            sim->fighters[lose].state = OMK4_FSTATE_KO;
            sim->fighters[win].state = OMK4_FSTATE_VICTORY;
            sim->fight_phase = OMK4_FIGHT_ROUND_OVER;
            sim->phase_timer = 100;
            set_banner(sim, 5, 100);
            emit_sfx(sim, OMK4_SFX_VICTORY_STING, 0, OMK4_FP_ONE);
        }
    } else if (sim->fight_phase == OMK4_FIGHT_FATALITY_EXEC) {
        sim->phase_timer--;
        if (sim->phase_timer <= 0) {
            int32_t win = sim->winner_slot >= 0 ? sim->winner_slot : 0;
            sim->fighters[1 - win].health = 0;
            sim->fighters[1 - win].state = OMK4_FSTATE_KO;
            sim->fighters[win].state = OMK4_FSTATE_VICTORY;
            sim->fight_phase = OMK4_FIGHT_ROUND_OVER;
            sim->phase_timer = 90;
        }
    } else if (sim->fight_phase == OMK4_FIGHT_ROUND_OVER) {
        sim->phase_timer--;
        if (sim->phase_timer <= 0) {
            int32_t need = sim->options.rounds_to_win;
            if (sim->fighters[0].rounds_won >= need || sim->fighters[1].rounds_won >= need) {
                sim->fight_phase = OMK4_FIGHT_MATCH_OVER;
                sim->phase_timer = 60;
            } else {
                setup_round(sim, sim->round_number + 1);
                return;
            }
        }
    } else if (sim->fight_phase == OMK4_FIGHT_MATCH_OVER) {
        sim->phase_timer--;
        if (sim->phase_timer <= 0) {
            if (sim->mode == OMK4_MODE_ARCADE) {
                if (sim->fighters[0].rounds_won >= sim->options.rounds_to_win) {
                    sim->arcade_wins++;
                    sim->tower_index++;
                    if (sim->tower_index >= (int32_t)OMK4_SIM_TOWER_STAGES) {
                        /* Beat Shinnok -> play fighter's authentic Ending ECM! */
                        const Omk4FighterInfo *fi =
                            omk4_fighter_by_id((Omk4FighterId)sim->fighters[0].fighter_id);
                        sim->screen = OMK4_SCREEN_ENDING;
                        sim->screen_timer = 0;
                        start_movie(sim, (fi && fi->ending_ecm) ? fi->ending_ecm : "E_KAI.ECM");
                    } else {
                        sim->screen = OMK4_SCREEN_TOWER;
                        sim->screen_timer = 0;
                    }
                } else {
                    /* Lost arcade match -> back to Character Select / Main Menu */
                    sim->screen = OMK4_SCREEN_CHAR_SELECT;
                    sim->cs_confirmed[0] = 0;
                    sim->cs_confirmed[1] = 0;
                    sim->screen_timer = 0;
                }
            } else if (sim->mode == OMK4_MODE_ONLINE) {
                /* Rematch seamlessly in online mode */
                sim->fighters[0].rounds_won = 0;
                sim->fighters[1].rounds_won = 0;
                setup_round(sim, 1);
            } else {
                /* Versus -> return to Character Select for rematch */
                sim->screen = OMK4_SCREEN_CHAR_SELECT;
                sim->cs_confirmed[0] = 0;
                sim->cs_confirmed[1] = 0;
                sim->cs_stage_select = 0;
                sim->screen_timer = 0;
                sim->desired_cd_track = 3;
            }
            return;
        }
    }

    /* Gather deterministic per-fighter control inputs */
    uint32_t eff_btn[2];
    eff_btn[0] = sim->fighters[0].is_cpu ? compute_ai_buttons(sim, 0) : p1_btn;
    if (sim->mode == OMK4_MODE_PRACTICE) {
        eff_btn[1] = compute_practice_dummy_buttons(sim);
    } else {
        eff_btn[1] = sim->fighters[1].is_cpu ? compute_ai_buttons(sim, 1) : p2_btn;
    }

    step_fighter(sim, 0, eff_btn[0]);
    step_fighter(sim, 1, eff_btn[1]);
    resolve_body_push_and_bounds(sim);
    step_projectiles(sim);
    step_props_and_particles(sim);
    update_fight_camera(sim);
}

/* ---- Menu / Front-End Screen Handlers ---- */

static uint32_t menu_nav_edges(Omk4SimState *sim, int32_t slot, uint32_t btn)
{
    uint32_t dirs = btn & (OMK4_SIM_BTN_UP | OMK4_SIM_BTN_DOWN |
                           OMK4_SIM_BTN_LEFT | OMK4_SIM_BTN_RIGHT);
    uint32_t prev_dirs = sim->prev_raw_buttons[slot] &
                         (OMK4_SIM_BTN_UP | OMK4_SIM_BTN_DOWN |
                          OMK4_SIM_BTN_LEFT | OMK4_SIM_BTN_RIGHT);
    uint32_t pressed = btn & ~sim->prev_raw_buttons[slot];

    if (dirs != 0u && dirs == prev_dirs) {
        sim->nav_repeat_timer[slot]++;
        if (sim->nav_repeat_timer[slot] >= 18 && (sim->nav_repeat_timer[slot] % 5) == 0) {
            pressed |= dirs;
        }
    } else {
        sim->nav_repeat_timer[slot] = 0;
    }
    return pressed;
}

static void step_boot_movie(Omk4SimState *sim, uint32_t p1_edge, uint32_t p2_edge)
{
    static const char *const k_boot_movies[3] = {
        "M_MIDWAY.ECM", "M_EURO.ECM", "M_INTRO.ECM"
    };
    static const int32_t k_boot_fallback_ticks[3] = { 180, 160, 420 };

    if (!sim->movie_playing && sim->boot_movie_idx < 3) {
        start_movie(sim, k_boot_movies[sim->boot_movie_idx]);
    }
    sim->movie_subframe++;
    if (sim->movie_subframe >= 4) {
        sim->movie_subframe = 0;
        sim->movie_frame++;
    }

    uint32_t skip_mask = OMK4_SIM_BTN_START | OMK4_SIM_BTN_SELECT |
                         OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP;
    bool skip = ((p1_edge | p2_edge) & skip_mask) != 0u;
    if (skip || sim->screen_timer >= k_boot_fallback_ticks[sim->boot_movie_idx]) {
        sim->boot_movie_idx++;
        sim->screen_timer = 0;
        stop_movie(sim);
        if (sim->boot_movie_idx >= 3) {
            sim->screen = OMK4_SCREEN_ATTRACT;
            sim->attract_idle_frames = 0;
            sim->desired_cd_track = 2;
        } else {
            start_movie(sim, k_boot_movies[sim->boot_movie_idx]);
        }
    }
}

static void step_attract(Omk4SimState *sim, uint32_t p1_edge, uint32_t p2_edge)
{
    sim->desired_cd_track = 2;
    if ((p1_edge | p2_edge) != 0u) {
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->screen_timer = 0;
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
        return;
    }
    sim->attract_idle_frames++;
    if (sim->attract_idle_frames >= 360) {
        sim->mode = OMK4_MODE_ATTRACT;
        begin_match_from_selection(sim);
    }
}

static void step_main_menu(Omk4SimState *sim, uint32_t p1_edge, uint32_t p2_edge)
{
    enum { MENU_ITEMS = 7 };
    uint32_t nav = p1_edge | p2_edge;
    if (nav & OMK4_SIM_BTN_UP) {
        sim->main_menu_cursor = (sim->main_menu_cursor + MENU_ITEMS - 1) % MENU_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (nav & OMK4_SIM_BTN_DOWN) {
        sim->main_menu_cursor = (sim->main_menu_cursor + 1) % MENU_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (nav & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
        sim->screen_timer = 0;
        switch (sim->main_menu_cursor) {
        case 0: /* ARCADE */
            sim->mode = OMK4_MODE_ARCADE;
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
            sim->arcade_score = 0;
            sim->arcade_wins = 0;
            sim->desired_cd_track = 3;
            break;
        case 1: /* 2P VERSUS */
            sim->mode = OMK4_MODE_VERSUS;
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
            sim->desired_cd_track = 3;
            break;
        case 2: /* PRACTICE */
            sim->mode = OMK4_MODE_PRACTICE;
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
            sim->desired_cd_track = 3;
            break;
        case 3: /* ONLINE ROLLBACK */
            sim->mode = OMK4_MODE_ONLINE;
            sim->screen = OMK4_SCREEN_ONLINE_LOBBY;
            sim->online_cursor = 0;
            break;
        case 4: /* OPTIONS */
            sim->prev_screen = OMK4_SCREEN_MAIN_MENU;
            sim->screen = OMK4_SCREEN_OPTIONS;
            sim->options_cursor = 0;
            break;
        case 5: /* MOVIE THEATER */
            sim->screen = OMK4_SCREEN_MOVIE_THEATER;
            sim->theater_cursor = 0;
            stop_movie(sim);
            break;
        case 6: /* EXIT */
            sim->pending_quit = 1;
            break;
        default:
            break;
        }
    } else if (nav & OMK4_SIM_BTN_SELECT) {
        sim->screen = OMK4_SCREEN_ATTRACT;
        sim->attract_idle_frames = 0;
    }
}

static void step_char_select(Omk4SimState *sim, uint32_t p1_edge, uint32_t p2_edge)
{
    int32_t count = sim->cs_secrets_unlocked ? (int32_t)OMK4_FIGHTER_COUNT : 15;
    int32_t cols = 5;

    /* Stage Select sub-mode */
    if (sim->cs_stage_select) {
        uint32_t nav = p1_edge | p2_edge;
        if (nav & (OMK4_SIM_BTN_LEFT | OMK4_SIM_BTN_UP)) {
            sim->selected_stage = (sim->selected_stage + (int32_t)OMK4_STAGE_COUNT - 1) % (int32_t)OMK4_STAGE_COUNT;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (nav & (OMK4_SIM_BTN_RIGHT | OMK4_SIM_BTN_DOWN)) {
            sim->selected_stage = (sim->selected_stage + 1) % (int32_t)OMK4_STAGE_COUNT;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (nav & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
            emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
            sim->screen = OMK4_SCREEN_VS_SCREEN;
            sim->screen_timer = 0;
            memset(sim->kombat_kodes, 0, sizeof(sim->kombat_kodes));
        } else if (nav & OMK4_SIM_BTN_SELECT) {
            sim->cs_stage_select = 0;
            sim->cs_confirmed[0] = 0;
            sim->cs_confirmed[1] = 0;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
        return;
    }

    /* Toggle hidden fighters (Goro, Noob Saibot, Meat) with BLK on char select */
    if ((p1_edge | p2_edge) & OMK4_SIM_BTN_BLK) {
        sim->cs_secrets_unlocked = sim->cs_secrets_unlocked ? 0 : 1;
        count = sim->cs_secrets_unlocked ? (int32_t)OMK4_FIGHTER_COUNT : 15;
        for (int32_t p = 0; p < 2; p++) {
            if (sim->cs_cursor[p] >= count) sim->cs_cursor[p] = count - 1;
        }
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
    }

    /* Back to main menu if neither confirmed and SELECT pressed */
    if (!sim->cs_confirmed[0] && !sim->cs_confirmed[1] &&
        ((p1_edge | p2_edge) & OMK4_SIM_BTN_SELECT)) {
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->screen_timer = 0;
        sim->desired_cd_track = 2;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        return;
    }

    /* In Practice mode, P1 picks P1 first, then picks the dummy fighter! */
    int32_t active_slots = (sim->mode == OMK4_MODE_ARCADE) ? 1 : 2;
    uint32_t edges[2] = { p1_edge, p2_edge };
    if (sim->mode == OMK4_MODE_PRACTICE && sim->cs_confirmed[0] && !sim->cs_confirmed[1]) {
        edges[1] |= p1_edge;
    }

    for (int32_t p = 0; p < active_slots; p++) {
        if (sim->cs_confirmed[p]) {
            if (edges[p] & OMK4_SIM_BTN_SELECT) {
                sim->cs_confirmed[p] = 0;
                emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
            }
            continue;
        }
        if (edges[p] & OMK4_SIM_BTN_LEFT) {
            sim->cs_cursor[p] = (sim->cs_cursor[p] + count - 1) % count;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (edges[p] & OMK4_SIM_BTN_RIGHT) {
            sim->cs_cursor[p] = (sim->cs_cursor[p] + 1) % count;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (edges[p] & OMK4_SIM_BTN_UP) {
            sim->cs_cursor[p] = (sim->cs_cursor[p] + count - cols) % count;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (edges[p] & OMK4_SIM_BTN_DOWN) {
            sim->cs_cursor[p] = (sim->cs_cursor[p] + cols) % count;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (edges[p] & OMK4_SIM_BTN_RUN) {
            sim->cs_costume[p] = (sim->cs_costume[p] + 1) % 3;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (edges[p] & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
            sim->cs_confirmed[p] = 1;
            emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
        }
    }

    if (sim->mode == OMK4_MODE_ARCADE && sim->cs_confirmed[0]) {
        build_arcade_tower(sim, sim->cs_cursor[0]);
        sim->screen = OMK4_SCREEN_TOWER;
        sim->screen_timer = 0;
    } else if (sim->mode != OMK4_MODE_ARCADE && sim->cs_confirmed[0] && sim->cs_confirmed[1]) {
        sim->cs_stage_select = 1;
    }
}

static void step_tower_screen(Omk4SimState *sim, uint32_t p1_edge)
{
    if (sim->tower_index == 0) {
        if (p1_edge & OMK4_SIM_BTN_LEFT) {
            sim->tower_tier = (sim->tower_tier + 2) % 3;
            sim->options.difficulty = sim->tower_tier * 2;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        } else if (p1_edge & OMK4_SIM_BTN_RIGHT) {
            sim->tower_tier = (sim->tower_tier + 1) % 3;
            sim->options.difficulty = sim->tower_tier * 2;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
    }
    if ((p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) ||
        sim->screen_timer >= 90) {
        sim->screen = OMK4_SCREEN_VS_SCREEN;
        sim->screen_timer = 0;
        memset(sim->kombat_kodes, 0, sizeof(sim->kombat_kodes));
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
    }
}

static void step_vs_screen(Omk4SimState *sim, uint32_t p1_edge, uint32_t p2_edge)
{
    /* Authentic 6-box Kombat Kodes cycling on VS screen */
    if (p1_edge & OMK4_SIM_BTN_HP)  sim->kombat_kodes[0] = (sim->kombat_kodes[0] + 1) % 10;
    if (p1_edge & OMK4_SIM_BTN_LP)  sim->kombat_kodes[1] = (sim->kombat_kodes[1] + 1) % 10;
    if (p1_edge & OMK4_SIM_BTN_BLK) sim->kombat_kodes[2] = (sim->kombat_kodes[2] + 1) % 10;
    if (p2_edge & OMK4_SIM_BTN_HP)  sim->kombat_kodes[3] = (sim->kombat_kodes[3] + 1) % 10;
    if (p2_edge & OMK4_SIM_BTN_LP)  sim->kombat_kodes[4] = (sim->kombat_kodes[4] + 1) % 10;
    if (p2_edge & OMK4_SIM_BTN_BLK) sim->kombat_kodes[5] = (sim->kombat_kodes[5] + 1) % 10;

    if (((p1_edge | p2_edge) & OMK4_SIM_BTN_START) || sim->screen_timer >= 85) {
        begin_match_from_selection(sim);
    }
}

static void step_options_screen(Omk4SimState *sim, uint32_t p1_edge)
{
    enum { OPT_ROWS = 10 };
    if (p1_edge & OMK4_SIM_BTN_UP) {
        sim->options_cursor = (sim->options_cursor + OPT_ROWS - 1) % OPT_ROWS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_DOWN) {
        sim->options_cursor = (sim->options_cursor + 1) % OPT_ROWS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & (OMK4_SIM_BTN_LEFT | OMK4_SIM_BTN_RIGHT | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_START)) {
        int32_t delta = (p1_edge & OMK4_SIM_BTN_LEFT) ? -1 : 1;
        switch (sim->options_cursor) {
        case 0: /* Video Mode */
            sim->options.video_mode = (sim->options.video_mode + 3 + delta) % 3;
            sim->options_dirty = 1;
            break;
        case 1: /* Scanlines */
            sim->options.scanlines = sim->options.scanlines ? 0 : 1;
            sim->options_dirty = 1;
            break;
        case 2: /* SFX Volume */
            sim->options.sfx_volume = i32_clamp(sim->options.sfx_volume + delta * 10, 0, 100);
            sim->options_dirty = 1;
            break;
        case 3: /* Music Volume */
            sim->options.music_volume = i32_clamp(sim->options.music_volume + delta * 10, 0, 100);
            sim->options_dirty = 1;
            break;
        case 4: /* Difficulty */
            sim->options.difficulty = i32_clamp(sim->options.difficulty + delta, 0, 5);
            sim->options_dirty = 1;
            break;
        case 5: /* Round Timer */
            sim->options.round_time_sec = (sim->options.round_time_sec == 99) ? 60
                                        : (sim->options.round_time_sec == 60 ? 0 : 99);
            sim->options_dirty = 1;
            break;
        case 6: /* Netcode Input Delay */
            sim->options.net_input_delay = i32_clamp(sim->options.net_input_delay + delta, 0, 6);
            sim->options_dirty = 1;
            break;
        case 7: /* Rebind P1 High Punch (cycles interactive rebind slot) */
            sim->rebind_request_player = 0;
            sim->rebind_request_slot = (sim->rebind_request_slot + 1) % 10;
            break;
        case 8: /* Rebind P2 High Punch */
            sim->rebind_request_player = 1;
            sim->rebind_request_slot = (sim->rebind_request_slot + 1) % 10;
            break;
        case 9: /* Back */
            sim->screen = sim->prev_screen;
            sim->screen_timer = 0;
            break;
        default:
            break;
        }
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_SELECT) {
        sim->screen = sim->prev_screen;
        sim->screen_timer = 0;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    }
}

static void step_movie_theater(Omk4SimState *sim, uint32_t p1_edge)
{
    uint32_t movie_count = 0u;
    const Omk4MovieEntry *cat = omk4_movie_catalog(&movie_count);

    if (sim->movie_playing) {
        sim->movie_subframe++;
        if (sim->movie_subframe >= 4) {
            sim->movie_subframe = 0;
            sim->movie_frame++;
        }
        if (p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_SELECT | OMK4_SIM_BTN_HP)) {
            stop_movie(sim);
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
        return;
    }

    if (p1_edge & OMK4_SIM_BTN_UP) {
        sim->theater_cursor = (sim->theater_cursor + (int32_t)movie_count - 1) % (int32_t)movie_count;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_DOWN) {
        sim->theater_cursor = (sim->theater_cursor + 1) % (int32_t)movie_count;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP | OMK4_SIM_BTN_LP)) {
        start_movie(sim, cat[sim->theater_cursor].filename);
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_SELECT) {
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->screen_timer = 0;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    }
}

static void step_online_lobby(Omk4SimState *sim, uint32_t p1_edge)
{
    enum { LOBBY_ITEMS = 4 };
    if (p1_edge & OMK4_SIM_BTN_UP) {
        sim->online_cursor = (sim->online_cursor + LOBBY_ITEMS - 1) % LOBBY_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_DOWN) {
        sim->online_cursor = (sim->online_cursor + 1) % LOBBY_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & (OMK4_SIM_BTN_LEFT | OMK4_SIM_BTN_RIGHT)) {
        if (sim->online_cursor == 2) {
            int32_t d = (p1_edge & OMK4_SIM_BTN_LEFT) ? -1 : 1;
            sim->options.net_input_delay = i32_clamp(sim->options.net_input_delay + d, 0, 6);
            sim->options_dirty = 1;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
    } else if (p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP)) {
        if (sim->online_cursor == 0) {
            sim->online_is_host = 1;
            sim->mode = OMK4_MODE_ONLINE;
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
        } else if (sim->online_cursor == 1) {
            sim->online_is_host = 0;
            sim->mode = OMK4_MODE_ONLINE;
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
        } else if (sim->online_cursor == 3) {
            sim->screen = OMK4_SCREEN_MAIN_MENU;
        }
        sim->screen_timer = 0;
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_SELECT) {
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->screen_timer = 0;
    }
}

static void step_pause_screen(Omk4SimState *sim, uint32_t p1_edge)
{
    enum { PAUSE_ITEMS = 5 };
    if (sim->pause_show_movelist) {
        if (p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_SELECT | OMK4_SIM_BTN_HP)) {
            sim->pause_show_movelist = 0;
            emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
        }
        return;
    }
    if (p1_edge & OMK4_SIM_BTN_UP) {
        sim->pause_cursor = (sim->pause_cursor + PAUSE_ITEMS - 1) % PAUSE_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & OMK4_SIM_BTN_DOWN) {
        sim->pause_cursor = (sim->pause_cursor + 1) % PAUSE_ITEMS;
        emit_sfx(sim, OMK4_SFX_MENU_NAV, 0, OMK4_FP_ONE);
    } else if (p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_HP)) {
        emit_sfx(sim, OMK4_SFX_MENU_CONFIRM, 0, OMK4_FP_ONE);
        switch (sim->pause_cursor) {
        case 0: /* Resume */
            sim->screen = OMK4_SCREEN_FIGHT;
            break;
        case 1: /* Move List */
            sim->pause_show_movelist = 1;
            break;
        case 2: /* Options */
            sim->prev_screen = OMK4_SCREEN_PAUSE;
            sim->screen = OMK4_SCREEN_OPTIONS;
            sim->options_cursor = 0;
            break;
        case 3: /* Character Select */
            sim->screen = OMK4_SCREEN_CHAR_SELECT;
            sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
            sim->cs_stage_select = 0;
            sim->desired_cd_track = 3;
            break;
        case 4: /* Main Menu */
            sim->screen = OMK4_SCREEN_MAIN_MENU;
            sim->desired_cd_track = 2;
            break;
        default:
            break;
        }
    } else if (p1_edge & OMK4_SIM_BTN_SELECT) {
        sim->screen = OMK4_SCREEN_FIGHT;
    }
}

static void step_ending_screen(Omk4SimState *sim, uint32_t p1_edge)
{
    if (sim->movie_playing) {
        sim->movie_subframe++;
        if (sim->movie_subframe >= 4) {
            sim->movie_subframe = 0;
            sim->movie_frame++;
        }
    }
    if ((p1_edge & (OMK4_SIM_BTN_START | OMK4_SIM_BTN_SELECT)) || sim->screen_timer >= 600) {
        stop_movie(sim);
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->screen_timer = 0;
        sim->desired_cd_track = 2;
    }
}

/* ---- Public API ---- */

void omk4_sim_init(Omk4SimState *sim, uint64_t seed)
{
    if (!sim) {
        return;
    }
    memset(sim, 0, sizeof(*sim));
    sim->magic = OMK4_SIM_MAGIC;
    sim->version = OMK4_SIM_VERSION;
    sim->rng_state = seed ? seed : UINT64_C(0x199806244D4B3401);

    sim->screen = OMK4_SCREEN_BOOT_MOVIE;
    sim->prev_screen = OMK4_SCREEN_MAIN_MENU;
    sim->mode = OMK4_MODE_ARCADE;
    sim->boot_movie_idx = 0;

    sim->cs_cursor[0] = OMK4_FIGHTER_KAI;
    sim->cs_cursor[1] = OMK4_FIGHTER_SCORPION;
    sim->selected_stage = OMK4_STAGE_TOMB;
    sim->winner_slot = -1;
    sim->rebind_request_player = -1;
    sim->rebind_request_slot = -1;

    sim->options.video_mode = 2; /* Enhanced 16:9 default */
    sim->options.scanlines = 0;
    sim->options.sfx_volume = 85;
    sim->options.music_volume = 75;
    sim->options.difficulty = 2; /* Medium */
    sim->options.round_time_sec = 99;
    sim->options.rounds_to_win = 2;
    sim->options.net_input_delay = 2;
    sim->options.practice_dummy = OMK4_DUMMY_STAND;

    sim->fighters[0].fighter_id = OMK4_FIGHTER_KAI;
    sim->fighters[1].fighter_id = OMK4_FIGHTER_SCORPION;
    sim->fighters[0].holding_prop = -1;
    sim->fighters[1].holding_prop = -1;

    start_movie(sim, "M_MIDWAY.ECM");
}

void omk4_sim_start_quick_fight(Omk4SimState *sim,
                                Omk4GameMode mode,
                                Omk4FighterId p1,
                                Omk4FighterId p2,
                                Omk4StageId stage,
                                uint64_t seed)
{
    omk4_sim_init(sim, seed);
    sim->mode = (int32_t)mode;
    sim->cs_cursor[0] = (int32_t)p1;
    sim->cs_cursor[1] = (int32_t)p2;
    sim->selected_stage = (int32_t)stage;
    if (mode == OMK4_MODE_ARCADE) {
        build_arcade_tower(sim, (int32_t)p1);
        sim->tower_opponents[0] = (int32_t)p2;
        sim->tower_stages[0] = (int32_t)stage;
    }
    begin_match_from_selection(sim);
}

void omk4_sim_enter_screen(Omk4SimState *sim, Omk4Screen screen)
{
    if (!sim) return;
    stop_movie(sim);
    sim->screen = (int32_t)screen;
    sim->screen_timer = 0;
    if (screen == OMK4_SCREEN_MAIN_MENU || screen == OMK4_SCREEN_ATTRACT) {
        sim->desired_cd_track = 2;
    } else if (screen == OMK4_SCREEN_CHAR_SELECT) {
        sim->cs_confirmed[0] = sim->cs_confirmed[1] = 0;
        sim->cs_stage_select = 0;
        sim->desired_cd_track = 3;
    }
}

void omk4_sim_notify_movie_finished(Omk4SimState *sim)
{
    if (!sim || !sim->movie_playing) {
        return;
    }
    if (sim->screen == OMK4_SCREEN_BOOT_MOVIE) {
        sim->boot_movie_idx++;
        sim->screen_timer = 0;
        stop_movie(sim);
        if (sim->boot_movie_idx >= 3) {
            sim->screen = OMK4_SCREEN_ATTRACT;
            sim->desired_cd_track = 2;
        }
    } else if (sim->screen == OMK4_SCREEN_MOVIE_THEATER) {
        stop_movie(sim);
    } else if (sim->screen == OMK4_SCREEN_ENDING) {
        stop_movie(sim);
        sim->screen = OMK4_SCREEN_MAIN_MENU;
        sim->desired_cd_track = 2;
    }
}

void omk4_sim_step(Omk4SimState *sim, uint32_t p1_buttons, uint32_t p2_buttons)
{
    if (!sim) {
        return;
    }

    sim->frame++;
    sim->screen_timer++;
    sim->sound_event_count = 0u;
    sim->rebind_request_player = -1;

    uint32_t p1_edge = menu_nav_edges(sim, 0, p1_buttons);
    uint32_t p2_edge = menu_nav_edges(sim, 1, p2_buttons);

    switch ((Omk4Screen)sim->screen) {
    case OMK4_SCREEN_BOOT_MOVIE:    step_boot_movie(sim, p1_edge, p2_edge); break;
    case OMK4_SCREEN_ATTRACT:       step_attract(sim, p1_edge, p2_edge); break;
    case OMK4_SCREEN_MAIN_MENU:     step_main_menu(sim, p1_edge, p2_edge); break;
    case OMK4_SCREEN_CHAR_SELECT:   step_char_select(sim, p1_edge, p2_edge); break;
    case OMK4_SCREEN_TOWER:         step_tower_screen(sim, p1_edge); break;
    case OMK4_SCREEN_VS_SCREEN:     step_vs_screen(sim, p1_edge, p2_edge); break;
    case OMK4_SCREEN_FIGHT:         step_fight_screen(sim, p1_buttons, p2_buttons); break;
    case OMK4_SCREEN_ENDING:        step_ending_screen(sim, p1_edge); break;
    case OMK4_SCREEN_OPTIONS:       step_options_screen(sim, p1_edge); break;
    case OMK4_SCREEN_ONLINE_LOBBY:  step_online_lobby(sim, p1_edge); break;
    case OMK4_SCREEN_MOVIE_THEATER: step_movie_theater(sim, p1_edge); break;
    case OMK4_SCREEN_PAUSE:         step_pause_screen(sim, p1_edge); break;
    default:                        sim->screen = OMK4_SCREEN_MAIN_MENU; break;
    }

    sim->prev_raw_buttons[0] = p1_buttons;
    sim->prev_raw_buttons[1] = p2_buttons;
}

size_t omk4_sim_save(const Omk4SimState *sim, void *dst, size_t max_bytes)
{
    if (!sim || !dst || max_bytes < sizeof(*sim)) {
        return 0u;
    }
    memcpy(dst, sim, sizeof(*sim));
    return sizeof(*sim);
}

bool omk4_sim_load(Omk4SimState *sim, const void *src, size_t size)
{
    if (!sim || !src || size != sizeof(*sim)) {
        return false;
    }
    const Omk4SimState *in = (const Omk4SimState *)src;
    if (in->magic != OMK4_SIM_MAGIC || in->version != OMK4_SIM_VERSION) {
        return false;
    }
    memcpy(sim, src, sizeof(*sim));
    return true;
}

static uint64_t hash_u32(uint64_t h, uint32_t v)
{
    uint8_t b[4] = {
        (uint8_t)(v & 0xFFu),
        (uint8_t)((v >> 8) & 0xFFu),
        (uint8_t)((v >> 16) & 0xFFu),
        (uint8_t)((v >> 24) & 0xFFu)
    };
    return omk4_fnv1a64_update(h, b, sizeof(b));
}

static uint64_t hash_u64(uint64_t h, uint64_t v)
{
    h = hash_u32(h, (uint32_t)(v & 0xFFFFFFFFu));
    h = hash_u32(h, (uint32_t)(v >> 32));
    return h;
}

uint64_t omk4_sim_hash(const Omk4SimState *sim)
{
    if (!sim) {
        return 0u;
    }
    uint64_t h = OMK4_FNV1A_64_OFFSET_BASIS;
    h = hash_u32(h, sim->magic);
    h = hash_u32(h, sim->version);
    h = hash_u64(h, sim->frame);
    h = hash_u64(h, sim->rng_state);
    h = hash_u32(h, (uint32_t)sim->screen);
    h = hash_u32(h, (uint32_t)sim->mode);
    h = hash_u32(h, (uint32_t)sim->screen_timer);
    h = hash_u32(h, (uint32_t)sim->selected_stage);
    h = hash_u32(h, (uint32_t)sim->fight_tick);
    h = hash_u32(h, (uint32_t)sim->fight_phase);
    h = hash_u32(h, (uint32_t)sim->phase_timer);
    h = hash_u32(h, (uint32_t)sim->round_number);
    h = hash_u32(h, (uint32_t)sim->round_timer_sec);
    h = hash_u32(h, (uint32_t)sim->round_timer_sub);
    h = hash_u32(h, (uint32_t)sim->hitstop_frames);
    h = hash_u32(h, (uint32_t)sim->winner_slot);
    h = hash_u32(h, (uint32_t)sim->fatality_performed);
    h = hash_u32(h, (uint32_t)sim->tower_index);
    h = hash_u32(h, (uint32_t)sim->arcade_score);

    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PLAYERS; i++) {
        const Omk4FighterSim *f = &sim->fighters[i];
        h = hash_u32(h, (uint32_t)f->fighter_id);
        h = hash_u32(h, (uint32_t)f->x);
        h = hash_u32(h, (uint32_t)f->y);
        h = hash_u32(h, (uint32_t)f->z);
        h = hash_u32(h, (uint32_t)f->vx);
        h = hash_u32(h, (uint32_t)f->vy);
        h = hash_u32(h, (uint32_t)f->vz);
        h = hash_u32(h, (uint32_t)f->facing);
        h = hash_u32(h, (uint32_t)f->health);
        h = hash_u32(h, (uint32_t)f->stamina);
        h = hash_u32(h, (uint32_t)f->rounds_won);
        h = hash_u32(h, (uint32_t)f->state);
        h = hash_u32(h, (uint32_t)f->state_frame);
        h = hash_u32(h, (uint32_t)f->active_move);
        h = hash_u32(h, (uint32_t)f->move_hit_applied);
        h = hash_u32(h, (uint32_t)f->combo_hits);
        h = hash_u32(h, (uint32_t)f->combo_damage);
        h = hash_u32(h, (uint32_t)f->stun_frames);
        h = hash_u32(h, (uint32_t)f->weapon_drawn);
        h = hash_u32(h, (uint32_t)f->weapon_dropped);
        h = hash_u32(h, (uint32_t)f->holding_prop);
        h = hash_u32(h, (uint32_t)f->invisible_frames);
        h = hash_u32(h, f->prev_buttons);
    }

    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROJECTILES; i++) {
        const Omk4ProjectileSim *pr = &sim->projectiles[i];
        h = hash_u32(h, (uint32_t)pr->active);
        if (pr->active) {
            h = hash_u32(h, (uint32_t)pr->owner);
            h = hash_u32(h, (uint32_t)pr->x);
            h = hash_u32(h, (uint32_t)pr->y);
            h = hash_u32(h, (uint32_t)pr->z);
            h = hash_u32(h, (uint32_t)pr->ttl);
        }
    }

    for (uint32_t i = 0u; i < OMK4_SIM_MAX_PROPS; i++) {
        const Omk4ArenaPropSim *pr = &sim->props[i];
        h = hash_u32(h, (uint32_t)pr->active);
        if (pr->active) {
            h = hash_u32(h, (uint32_t)pr->kind);
            h = hash_u32(h, (uint32_t)pr->x);
            h = hash_u32(h, (uint32_t)pr->y);
            h = hash_u32(h, (uint32_t)pr->z);
        }
    }

    h = hash_u32(h, (uint32_t)sim->cam_x);
    h = hash_u32(h, (uint32_t)sim->cam_y);
    h = hash_u32(h, (uint32_t)sim->cam_z);
    h = hash_u32(h, (uint32_t)sim->cam_intro);
    h = hash_u32(h, (uint32_t)sim->cam_intro_t);
    h = hash_u32(h, (uint32_t)sim->cam_intro_v);
    h = hash_u32(h, (uint32_t)sim->cam_intro_a);
    return h;
}

const char *omk4_sim_screen_name(Omk4Screen screen)
{
    switch (screen) {
    case OMK4_SCREEN_BOOT_MOVIE:    return "BOOT_MOVIE";
    case OMK4_SCREEN_ATTRACT:       return "ATTRACT";
    case OMK4_SCREEN_MAIN_MENU:     return "MAIN_MENU";
    case OMK4_SCREEN_CHAR_SELECT:   return "CHAR_SELECT";
    case OMK4_SCREEN_TOWER:         return "TOWER";
    case OMK4_SCREEN_VS_SCREEN:     return "VS_SCREEN";
    case OMK4_SCREEN_FIGHT:         return "FIGHT";
    case OMK4_SCREEN_ENDING:        return "ENDING";
    case OMK4_SCREEN_OPTIONS:       return "OPTIONS";
    case OMK4_SCREEN_ONLINE_LOBBY:  return "ONLINE_LOBBY";
    case OMK4_SCREEN_MOVIE_THEATER: return "MOVIE_THEATER";
    case OMK4_SCREEN_PAUSE:         return "PAUSE";
    default:                        return "UNKNOWN";
    }
}

const char *omk4_sim_fighter_action_name(Omk4FighterAction action)
{
    switch (action) {
    case OMK4_FSTATE_IDLE:            return "IDLE";
    case OMK4_FSTATE_WALK_FWD:        return "WALK_FWD";
    case OMK4_FSTATE_WALK_BACK:       return "WALK_BACK";
    case OMK4_FSTATE_RUN:             return "RUN";
    case OMK4_FSTATE_CROUCH:          return "CROUCH";
    case OMK4_FSTATE_JUMP:            return "JUMP";
    case OMK4_FSTATE_SIDESTEP:        return "SIDESTEP";
    case OMK4_FSTATE_BLOCK_HIGH:      return "BLOCK_HIGH";
    case OMK4_FSTATE_BLOCK_LOW:       return "BLOCK_LOW";
    case OMK4_FSTATE_ATTACK:          return "ATTACK";
    case OMK4_FSTATE_SPECIAL:         return "SPECIAL";
    case OMK4_FSTATE_THROW:           return "THROW";
    case OMK4_FSTATE_THROWN:          return "THROWN";
    case OMK4_FSTATE_WEAPON_DRAW:     return "WEAPON_DRAW";
    case OMK4_FSTATE_PROP_PICKUP:     return "PROP_PICKUP";
    case OMK4_FSTATE_HITSTUN:         return "HITSTUN";
    case OMK4_FSTATE_BLOCKSTUN:       return "BLOCKSTUN";
    case OMK4_FSTATE_FROZEN:          return "FROZEN";
    case OMK4_FSTATE_LAUNCHED:        return "LAUNCHED";
    case OMK4_FSTATE_KNOCKDOWN:       return "KNOCKDOWN";
    case OMK4_FSTATE_GETUP:           return "GETUP";
    case OMK4_FSTATE_DIZZY:           return "FINISH_HIM";
    case OMK4_FSTATE_FATALITY_ACT:    return "FATALITY";
    case OMK4_FSTATE_FATALITY_VICTIM: return "FATALITY_VICTIM";
    case OMK4_FSTATE_VICTORY:         return "VICTORY";
    case OMK4_FSTATE_KO:              return "KO";
    default:                          return "UNKNOWN";
    }
}

void omk4_sim_announce_text(const Omk4SimState *sim, char *buf, size_t cap)
{
    if (!sim || !buf || cap == 0u) {
        return;
    }
    buf[0] = '\0';
    if (sim->announce_banner_timer <= 0) {
        return;
    }
    const Omk4FighterInfo *win_fi = NULL;
    if (sim->winner_slot >= 0 && sim->winner_slot < 2) {
        win_fi = omk4_fighter_by_id((Omk4FighterId)sim->fighters[sim->winner_slot].fighter_id);
    }
    const char *wname = (win_fi && win_fi->display_name) ? win_fi->display_name : "KOMBATANT";

    switch (sim->announce_banner_id) {
    case 1: snprintf(buf, cap, "ROUND %d", sim->round_number); break;
    case 2: snprintf(buf, cap, "FIGHT!"); break;
    case 3: snprintf(buf, cap, "FINISH HIM!"); break;
    case 4: snprintf(buf, cap, "FATALITY!"); break;
    case 5: snprintf(buf, cap, "%s WINS", wname); break;
    case 6: snprintf(buf, cap, "%s WINS - FLAWLESS VICTORY", wname); break;
    case 7: snprintf(buf, cap, "MAXIMUM DAMAGE!"); break;
    default: break;
    }
}
