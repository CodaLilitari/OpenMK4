/*
 * OpenMK4 — Deterministic 64-bit MK4 Game & Combat Simulation Engine
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_SIM_H
#define OMK4_SIM_H

#include "omk4_moves.h"
#include "omk4_sim_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_SIM_MAGIC   UINT32_C(0x344D4953) /* "SIM4" */
#define OMK4_SIM_VERSION 1u

/* Initialize clean simulation state at boot movie sequence. */
void omk4_sim_init(Omk4SimState *sim, uint64_t seed);

/* Jump directly into an active 3D fight (used by Online Rollback, tests, and CLI). */
void omk4_sim_start_quick_fight(Omk4SimState *sim,
                                Omk4GameMode mode,
                                Omk4FighterId p1,
                                Omk4FighterId p2,
                                Omk4StageId stage,
                                uint64_t seed);

/* Jump directly to a specific UI screen (useful for CLI/testing). */
void omk4_sim_enter_screen(Omk4SimState *sim, Omk4Screen screen);

/* Advance simulation by exactly one deterministic 60 Hz frame. */
void omk4_sim_step(Omk4SimState *sim, uint32_t p1_buttons, uint32_t p2_buttons);

/* Notify simulation that the currently playing ECM movie finished playback. */
void omk4_sim_notify_movie_finished(Omk4SimState *sim);

/* Snapshot save/load for rollback netcode (exact bit-for-bit state copy). */
size_t omk4_sim_save(const Omk4SimState *sim, void *dst, size_t max_bytes);
bool   omk4_sim_load(Omk4SimState *sim, const void *src, size_t size);

/* Canonical 64-bit deterministic FNV-1a checksum of simulation state
 * (padding-independent, identical across compilers/architectures). */
uint64_t omk4_sim_hash(const Omk4SimState *sim);

/* Human-readable helpers for HUD/debug/traces. */
const char *omk4_sim_screen_name(Omk4Screen screen);
const char *omk4_sim_fighter_action_name(Omk4FighterAction action);
void        omk4_sim_announce_text(const Omk4SimState *sim, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_SIM_H */
