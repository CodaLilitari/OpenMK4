/* M6 observation trace and optional frame-indexed input script for CD MK4.EXE.
 * Pure observation when OMK4_TRACE_OUT is set: records one TSV line per
 * GameLogicStep (0x004B1BE0) with frame counter, fight tick, top-level state,
 * P1/P2 input accumulators, and fighter core state (health, 16.16 XYZ, move).
 * All addresses are re-derived on the CD build (45791cdf...40f5). */
#ifndef OMK4_TRACE_H
#define OMK4_TRACE_H

#include <windows.h>
#include <stdint.h>

#define OMK4_MAX_INPUT_EVENTS 128

struct omk4_input_event {
    uint32_t start_frame;
    uint32_t end_frame; /* inclusive */
    uint8_t  vk;
};

struct omk4_input_script {
    int count;
    struct omk4_input_event events[OMK4_MAX_INPUT_EVENTS];
};

/* Parse "start-end:vk_hex,..." into out. Returns number of events parsed,
 * or -1 on syntax error. Empty/NULL string returns 0. */
int omk4_parse_input_script(const char *spec, struct omk4_input_script *out);

/* Return TRUE if vk is pressed at frame according to script. */
BOOL omk4_script_key_down(const struct omk4_input_script *script,
                          uint32_t frame, int vk);

#define OMK4_MAX_SHOT_RANGES 64

struct omk4_shot_range {
    uint32_t first;
    uint32_t last; /* inclusive */
    uint32_t step; /* >= 1 */
};

struct omk4_shot_frames {
    int count;
    struct omk4_shot_range ranges[OMK4_MAX_SHOT_RANGES];
};

/* Parse "N", "A-B" or "A-B/S" items separated by ',' ';' or ' ' into out
 * (OMK4_SHOT_FRAMES). Returns number of ranges parsed, or -1 on syntax
 * error. Empty/NULL string returns 0. */
int omk4_parse_shot_frames(const char *spec, struct omk4_shot_frames *out);

/* Return TRUE if frame is selected by the parsed shot frame list. */
BOOL omk4_shot_frame_selected(const struct omk4_shot_frames *frames,
                              uint32_t frame);

/* Install observation/script hooks if OMK4_TRACE_OUT or OMK4_INPUT_SCRIPT
 * is set in the environment. Must be called after omk4_gate_check() passes. */
void omk4_install_trace_if_configured(void);

#endif
