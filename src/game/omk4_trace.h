/*
 * OpenMK4 — Trace & Determinism Engine
 *
 * Supports:
 *   - Parsing CD MK4 M6 input scripts ("190-200:0D,350-360:31,...")
 *   - Parsing recorded CD MK4 M6 TSV traces (trace_arcade.tsv, trace_versus.tsv)
 *   - Writing & replaying OpenMK4 per-frame deterministic TSV traces with
 *     64-bit omk4_sim_hash verification per frame.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_TRACE_H
#define OMK4_TRACE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "omk4_sim.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Omk4TraceFrame {
    uint64_t frame;
    uint32_t p1_buttons;
    uint32_t p2_buttons;
    uint64_t expected_hash; /* 0 if not present (e.g. script or M6 trace) */
    bool     has_expected_hash;
} Omk4TraceFrame;

typedef struct Omk4TraceReplay {
    Omk4TraceFrame *frames;
    size_t          count;
    size_t          capacity;
    uint64_t        max_frame;
    bool            is_m6_format;
} Omk4TraceReplay;

typedef struct Omk4TraceDumper {
    FILE    *fp;
    uint64_t rows_written;
    uint64_t last_hash;
} Omk4TraceDumper;

/* Parse an inline M6 script string (e.g. from tools/record_original_traces.py)
 * into a dense per-frame replay schedule of length total_frames. */
bool omk4_trace_parse_m6_script(const char *script,
                                uint64_t total_frames,
                                Omk4TraceReplay *out_replay);

/* Auto-detect and load a trace file (OpenMK4 TSV, M6 TSV, or M6 script file). */
bool omk4_trace_load_file(const char *path, Omk4TraceReplay *out_replay);

void omk4_trace_replay_free(Omk4TraceReplay *replay);

/* Lookup deterministic P1/P2 inputs for 1-based sim frame.
 * Returns true if frame is within replay range. */
bool omk4_trace_get_inputs(const Omk4TraceReplay *replay,
                           uint64_t frame,
                           uint32_t *out_p1,
                           uint32_t *out_p2,
                           uint64_t *out_expected_hash,
                           bool *out_has_hash);

/* Map a CD MK4 Win32 virtual key code to (player, OMK4_SIM_BTN_*). */
bool omk4_trace_vk_to_sim_btn(uint8_t vk, int *out_player, uint32_t *out_btn);

/* Dump per-frame simulation telemetry + 64-bit omk4_sim_hash to a TSV file. */
bool omk4_trace_dumper_open(Omk4TraceDumper *d, const char *path);
void omk4_trace_dumper_write(Omk4TraceDumper *d,
                             const Omk4SimState *sim,
                             uint32_t p1_buttons,
                             uint32_t p2_buttons);
void omk4_trace_dumper_close(Omk4TraceDumper *d);

/* Built-in M6 Arcade and 2P Versus input scripts from tools/record_original_traces.py. */
const char *omk4_trace_m6_arcade_script(void);
const char *omk4_trace_m6_versus_script(void);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_TRACE_H */
