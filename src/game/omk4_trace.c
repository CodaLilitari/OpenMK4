/*
 * OpenMK4 — Trace & Determinism Engine
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_trace.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char k_m6_arcade_script[] =
    "190-200:0D,245-260:0D,290-305:0D,"
    "350-360:31,420-430:54,500-510:54,580-590:54,660-670:54,"
    "760-810:53,820-840:54,860-880:55,900-920:4A,950-1000:53,1010-1030:54";

static const char k_m6_versus_script[] =
    "190-200:0D,245-260:0D,290-305:0D,"
    "350-360:31,420-430:54,500-510:54,580-590:54,660-670:54,"
    "860-875:32,960-970:54,990-1000:67,1080-1090:54,1110-1120:67,"
    "1260-1320:53,1260-1320:25,1340-1360:54,1380-1400:67,"
    "1430-1470:53,1430-1470:25,1490-1510:55,1530-1550:69,"
    "1580-1610:54,1620-1650:67";

const char *omk4_trace_m6_arcade_script(void) { return k_m6_arcade_script; }
const char *omk4_trace_m6_versus_script(void) { return k_m6_versus_script; }

bool omk4_trace_vk_to_sim_btn(uint8_t vk, int *out_player, uint32_t *out_btn)
{
    int p = 0;
    uint32_t b = 0u;
    switch (vk) {
    /* Shared / P1 default CD MK4 keyboard table (0x004F2690) */
    case 0x0Du: p = 0; b = OMK4_SIM_BTN_START; break;  /* ENTER */
    case 0x20u: p = 0; b = OMK4_SIM_BTN_START; break;  /* SPACE */
    case 0x1Bu: p = 0; b = OMK4_SIM_BTN_SELECT; break; /* ESC */
    case 0x31u: p = 0; b = OMK4_SIM_BTN_START; break;  /* '1' P1 Start */
    case 0x57u: p = 0; b = OMK4_SIM_BTN_UP; break;     /* 'W' */
    case 0x5Au: p = 0; b = OMK4_SIM_BTN_DOWN; break;   /* 'Z' */
    case 0x41u: p = 0; b = OMK4_SIM_BTN_LEFT; break;   /* 'A' */
    case 0x53u: p = 0; b = OMK4_SIM_BTN_RIGHT; break;  /* 'S' */
    case 0x54u: p = 0; b = OMK4_SIM_BTN_HP; break;     /* 'T' */
    case 0x47u: p = 0; b = OMK4_SIM_BTN_LP; break;     /* 'G' */
    case 0x55u: p = 0; b = OMK4_SIM_BTN_HK; break;     /* 'U' */
    case 0x4Au: p = 0; b = OMK4_SIM_BTN_LK; break;     /* 'J' */
    case 0x59u: p = 0; b = OMK4_SIM_BTN_BLK; break;    /* 'Y' */
    case 0x48u: p = 0; b = OMK4_SIM_BTN_RUN; break;    /* 'H' */

    /* P2 default CD MK4 keyboard table */
    case 0x32u: p = 1; b = OMK4_SIM_BTN_START; break;  /* '2' P2 Start */
    case 0x26u: p = 1; b = OMK4_SIM_BTN_UP; break;     /* VK_UP */
    case 0x28u: p = 1; b = OMK4_SIM_BTN_DOWN; break;   /* VK_DOWN */
    case 0x25u: p = 1; b = OMK4_SIM_BTN_LEFT; break;   /* VK_LEFT */
    case 0x27u: p = 1; b = OMK4_SIM_BTN_RIGHT; break;  /* VK_RIGHT */
    case 0x67u: p = 1; b = OMK4_SIM_BTN_HP; break;     /* NUMPAD7 */
    case 0x64u: p = 1; b = OMK4_SIM_BTN_LP; break;     /* NUMPAD4 */
    case 0x69u: p = 1; b = OMK4_SIM_BTN_HK; break;     /* NUMPAD9 */
    case 0x66u: p = 1; b = OMK4_SIM_BTN_LK; break;     /* NUMPAD6 */
    case 0x68u: p = 1; b = OMK4_SIM_BTN_BLK; break;    /* NUMPAD8 */
    case 0x65u: p = 1; b = OMK4_SIM_BTN_RUN; break;    /* NUMPAD5 */
    default:
        return false;
    }
    if (out_player) *out_player = p;
    if (out_btn) *out_btn = b;
    return true;
}

static bool ensure_capacity(Omk4TraceReplay *r, size_t needed)
{
    if (needed <= r->capacity) {
        return true;
    }
    size_t cap = r->capacity ? r->capacity : 256u;
    while (cap < needed) {
        cap *= 2u;
    }
    Omk4TraceFrame *nf = (Omk4TraceFrame *)realloc(r->frames, cap * sizeof(*nf));
    if (!nf) {
        return false;
    }
    r->frames = nf;
    r->capacity = cap;
    return true;
}

bool omk4_trace_parse_m6_script(const char *script,
                                uint64_t total_frames,
                                Omk4TraceReplay *out_replay)
{
    if (!script || !out_replay) {
        return false;
    }
    memset(out_replay, 0, sizeof(*out_replay));
    out_replay->is_m6_format = true;

    typedef struct Ev {
        uint64_t s, e;
        int player;
        uint32_t btn;
    } Ev;
    Ev events[256];
    size_t ev_count = 0u;
    uint64_t max_e = total_frames;

    const char *p = script;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == ';' || *p == '\r' || *p == '\n' || *p == '\t') {
            p++;
        }
        if (!*p) break;
        if (ev_count >= 256u) {
            return false;
        }
        char *endp = NULL;
        unsigned long s = strtoul(p, &endp, 10);
        if (endp == p || *endp != '-') return false;
        p = endp + 1;
        unsigned long e = strtoul(p, &endp, 10);
        if (endp == p || *endp != ':' || e < s) return false;
        p = endp + 1;
        unsigned long vk = strtoul(p, &endp, 16);
        if (endp == p || vk > 0xFFul) return false;
        p = endp;

        int player = 0;
        uint32_t btn = 0u;
        if (omk4_trace_vk_to_sim_btn((uint8_t)vk, &player, &btn)) {
            events[ev_count].s = (uint64_t)s;
            events[ev_count].e = (uint64_t)e;
            events[ev_count].player = player;
            events[ev_count].btn = btn;
            ev_count++;
        }
        if ((uint64_t)e > max_e) {
            max_e = (uint64_t)e;
        }
    }

    if (max_e == 0u) {
        max_e = 1u;
    }
    if (!ensure_capacity(out_replay, (size_t)max_e)) {
        return false;
    }
    for (uint64_t f = 1u; f <= max_e; f++) {
        Omk4TraceFrame *tf = &out_replay->frames[f - 1u];
        tf->frame = f;
        tf->p1_buttons = 0u;
        tf->p2_buttons = 0u;
        tf->expected_hash = 0u;
        tf->has_expected_hash = false;
        for (size_t i = 0u; i < ev_count; i++) {
            if (f >= events[i].s && f <= events[i].e) {
                if (events[i].player == 0) tf->p1_buttons |= events[i].btn;
                else tf->p2_buttons |= events[i].btn;
            }
        }
    }
    out_replay->count = (size_t)max_e;
    out_replay->max_frame = max_e;
    return true;
}

/* Decode CD MK4 active-low input accumulator columns (in_a4, in_a8, in_b0) into
 * deterministic OMK4_SIM_BTN_* masks for replaying recorded M6 TSV traces. */
static void decode_m6_accumulators(uint32_t in_a4, uint32_t in_a8, uint32_t in_b0,
                                   uint32_t *out_p1, uint32_t *out_p2)
{
    uint32_t p1 = 0u;
    uint32_t p2 = 0u;
    uint32_t a4 = ~in_a4;
    uint32_t a8 = ~in_a8;
    uint32_t b0 = ~in_b0;

    /* P1 active bits in low byte of a4, low nibble of a8, and b0 & 0x1804 */
    if (a4 & 0x01u) p1 |= OMK4_SIM_BTN_UP;
    if (a4 & 0x02u) p1 |= OMK4_SIM_BTN_DOWN;
    if (a4 & 0x04u) p1 |= OMK4_SIM_BTN_LEFT;
    if (a4 & 0x08u) p1 |= OMK4_SIM_BTN_RIGHT;
    if (a4 & 0x10u) p1 |= OMK4_SIM_BTN_HP;
    if (a4 & 0x20u) p1 |= OMK4_SIM_BTN_BLK;
    if (a4 & 0x40u) p1 |= OMK4_SIM_BTN_HK;
    if (a4 & 0x80u) p1 |= OMK4_SIM_BTN_LK;
    if (a8 & 0x01u) p1 |= OMK4_SIM_BTN_LP;
    if (a8 & 0x02u) p1 |= OMK4_SIM_BTN_RUN;
    if (b0 & 0x0004u) p1 |= OMK4_SIM_BTN_START;
    if (b0 & 0x1800u) p1 |= OMK4_SIM_BTN_START;

    /* P2 active bits in high byte of a4, high nibble of a8, and b0 & 0x0023 */
    if (a4 & 0x0100u) p2 |= OMK4_SIM_BTN_UP;
    if (a4 & 0x0200u) p2 |= OMK4_SIM_BTN_DOWN;
    if (a4 & 0x0400u) p2 |= OMK4_SIM_BTN_LEFT;
    if (a4 & 0x0800u) p2 |= OMK4_SIM_BTN_RIGHT;
    if (a4 & 0x1000u) p2 |= OMK4_SIM_BTN_HP;
    if (a4 & 0x2000u) p2 |= OMK4_SIM_BTN_BLK;
    if (a4 & 0x4000u) p2 |= OMK4_SIM_BTN_HK;
    if (a4 & 0x8000u) p2 |= OMK4_SIM_BTN_LK;
    if (a8 & 0x0010u) p2 |= OMK4_SIM_BTN_LP;
    if (a8 & 0x0020u) p2 |= OMK4_SIM_BTN_RUN;
    if (b0 & 0x0023u) p2 |= OMK4_SIM_BTN_START;

    *out_p1 = p1;
    *out_p2 = p2;
}

bool omk4_trace_load_file(const char *path, Omk4TraceReplay *out_replay)
{
    if (!path || !out_replay) {
        return false;
    }
    memset(out_replay, 0, sizeof(*out_replay));

    FILE *fp = fopen(path, "r");
    if (!fp) {
        return false;
    }

    char line[2048];
    if (!fgets(line, sizeof(line), fp)) {
        fclose(fp);
        return false;
    }

    /* Case 1: Native OpenMK4 trace TSV */
    if (strncmp(line, "frame\tscreen\tfight_tick\t", 24) == 0) {
        while (fgets(line, sizeof(line), fp)) {
            unsigned long long fr = 0;
            char scr[32];
            int ft = 0, tm = 0;
            unsigned int p1_in = 0, p2_in = 0;
            unsigned long long sim_hash = 0;
            /* Parse prefix and final hex hash column */
            if (sscanf(line, "%llu\t%31[^\t]\t%d\t%d\t%x\t%x",
                       &fr, scr, &ft, &tm, &p1_in, &p2_in) == 6) {
                const char *last_tab = strrchr(line, '\t');
                bool has_hash = false;
                if (last_tab && sscanf(last_tab + 1, "%llx", &sim_hash) == 1) {
                    has_hash = true;
                }
                if (!ensure_capacity(out_replay, out_replay->count + 1u)) {
                    fclose(fp);
                    omk4_trace_replay_free(out_replay);
                    return false;
                }
                Omk4TraceFrame *tf = &out_replay->frames[out_replay->count++];
                tf->frame = (uint64_t)fr;
                tf->p1_buttons = p1_in;
                tf->p2_buttons = p2_in;
                tf->expected_hash = (uint64_t)sim_hash;
                tf->has_expected_hash = has_hash;
                if ((uint64_t)fr > out_replay->max_frame) {
                    out_replay->max_frame = (uint64_t)fr;
                }
            }
        }
        fclose(fp);
        return out_replay->count > 0u;
    }

    /* Case 2: Recorded CD MK4 M6 TSV trace */
    if (strncmp(line, "frame\tfight_tick\ttimer\tgame_state\t", 34) == 0) {
        out_replay->is_m6_format = true;
        while (fgets(line, sizeof(line), fp)) {
            unsigned long long fr = 0;
            unsigned int ft = 0, tm = 0, gs = 0;
            int gm = 0;
            unsigned int a4 = 0xFFFFFFFFu, a8 = 0xFFFFFFFFu, b0 = 0xFFFFFFFFu;
            if (sscanf(line, "%llu\t%u\t%u\t%u\t%d\t%x\t%x\t%x",
                       &fr, &ft, &tm, &gs, &gm, &a4, &a8, &b0) == 8) {
                if (!ensure_capacity(out_replay, out_replay->count + 1u)) {
                    fclose(fp);
                    omk4_trace_replay_free(out_replay);
                    return false;
                }
                Omk4TraceFrame *tf = &out_replay->frames[out_replay->count++];
                tf->frame = (uint64_t)fr;
                decode_m6_accumulators(a4, a8, b0, &tf->p1_buttons, &tf->p2_buttons);
                tf->expected_hash = 0u;
                tf->has_expected_hash = false;
                if ((uint64_t)fr > out_replay->max_frame) {
                    out_replay->max_frame = (uint64_t)fr;
                }
            }
        }
        fclose(fp);
        return out_replay->count > 0u;
    }

    /* Case 3: Plain M6 input script text file */
    char script_buf[8192];
    size_t len = strlen(line);
    if (len >= sizeof(script_buf)) len = sizeof(script_buf) - 1u;
    memcpy(script_buf, line, len);
    size_t pos = len;
    while (pos + 1u < sizeof(script_buf) && fgets(line, sizeof(line), fp)) {
        size_t n = strlen(line);
        if (pos + n >= sizeof(script_buf)) n = sizeof(script_buf) - 1u - pos;
        memcpy(script_buf + pos, line, n);
        pos += n;
    }
    script_buf[pos] = '\0';
    fclose(fp);
    return omk4_trace_parse_m6_script(script_buf, 0u, out_replay);
}

void omk4_trace_replay_free(Omk4TraceReplay *replay)
{
    if (!replay) return;
    free(replay->frames);
    memset(replay, 0, sizeof(*replay));
}

bool omk4_trace_get_inputs(const Omk4TraceReplay *replay,
                           uint64_t frame,
                           uint32_t *out_p1,
                           uint32_t *out_p2,
                           uint64_t *out_expected_hash,
                           bool *out_has_hash)
{
    if (out_p1) *out_p1 = 0u;
    if (out_p2) *out_p2 = 0u;
    if (out_expected_hash) *out_expected_hash = 0u;
    if (out_has_hash) *out_has_hash = false;
    if (!replay || replay->count == 0u || frame == 0u) {
        return false;
    }

    /* Fast path: dense 1-based frame table */
    if (frame <= replay->count && replay->frames[frame - 1u].frame == frame) {
        const Omk4TraceFrame *tf = &replay->frames[frame - 1u];
        if (out_p1) *out_p1 = tf->p1_buttons;
        if (out_p2) *out_p2 = tf->p2_buttons;
        if (out_expected_hash) *out_expected_hash = tf->expected_hash;
        if (out_has_hash) *out_has_hash = tf->has_expected_hash;
        return true;
    }

    /* Binary search fallback for sparse traces */
    size_t lo = 0u;
    size_t hi = replay->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;
        if (replay->frames[mid].frame < frame) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (lo < replay->count && replay->frames[lo].frame == frame) {
        const Omk4TraceFrame *tf = &replay->frames[lo];
        if (out_p1) *out_p1 = tf->p1_buttons;
        if (out_p2) *out_p2 = tf->p2_buttons;
        if (out_expected_hash) *out_expected_hash = tf->expected_hash;
        if (out_has_hash) *out_has_hash = tf->has_expected_hash;
        return true;
    }
    return false;
}

bool omk4_trace_dumper_open(Omk4TraceDumper *d, const char *path)
{
    if (!d || !path || !path[0]) {
        return false;
    }
    memset(d, 0, sizeof(*d));
    d->fp = fopen(path, "w");
    if (!d->fp) {
        return false;
    }
    fputs("frame\tscreen\tfight_tick\ttimer\tp1_in\tp2_in\t"
          "p1_hp\tp1_x\tp1_y\tp1_z\tp1_state\tp1_move\t"
          "p2_hp\tp2_x\tp2_y\tp2_z\tp2_state\tp2_move\tsim_hash\n", d->fp);
    return true;
}

void omk4_trace_dumper_write(Omk4TraceDumper *d,
                             const Omk4SimState *sim,
                             uint32_t p1_buttons,
                             uint32_t p2_buttons)
{
    if (!d || !d->fp || !sim) {
        return;
    }
    uint64_t h = omk4_sim_hash(sim);
    d->last_hash = h;
    d->rows_written++;
    const Omk4FighterSim *p1 = &sim->fighters[0];
    const Omk4FighterSim *p2 = &sim->fighters[1];

    fprintf(d->fp,
            "%llu\t%s\t%d\t%d\t%08x\t%08x\t"
            "%d\t%d\t%d\t%d\t%d\t%d\t"
            "%d\t%d\t%d\t%d\t%d\t%d\t%016llx\n",
            (unsigned long long)sim->frame,
            omk4_sim_screen_name((Omk4Screen)sim->screen),
            sim->fight_tick,
            sim->round_timer_sec,
            p1_buttons,
            p2_buttons,
            p1->health, p1->x, p1->y, p1->z, p1->state, p1->active_move,
            p2->health, p2->x, p2->y, p2->z, p2->state, p2->active_move,
            (unsigned long long)h);
}

void omk4_trace_dumper_close(Omk4TraceDumper *d)
{
    if (!d) return;
    if (d->fp) {
        fflush(d->fp);
        fclose(d->fp);
        d->fp = NULL;
    }
}
