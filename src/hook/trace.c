#include "trace.h"
#include "hook.h"
#include "replacements.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CD build (45791cdf...40f5) addresses verified from disassembly and live
 * memory diffs (docs/traces.md):
 *   GameLogicStep      0x004B1BE0 (6-byte prologue: 8B 0D 10 D8 7A 00)
 *   GetAsyncKeyState   0x004D01C0 (USER32 IAT slot)
 *   g_frameCounter     0x007AD810 (GameLogicStep: monotonic 60 Hz counter)
 *   g_gameStateResult  0x007AD800 (GameLogicStep: GameStateMachine return)
 *   g_gameState        0x00AB226C (GameStateMachine: top-level UI state)
 *   g_gameMode         0x00541780 (GameTick: 0 = active fight)
 *   g_gtFightTick      0x00538418 (GameTick: active-fight tick counter)
 *   g_roundTimer       0x00538698 (99 down to 0 during active rounds)
 *   input accumulators 0x004D30A4, 0x004D30A8, 0x004D30B0 (active-low masks)
 *   g_p1Health         0x0053865C (16.16 fixed point, 0x10000 = 100%)
 *   g_p2Health         0x00535EAC (16.16 fixed point, 0x10000 = 100%)
 *   g_player1NodeIdx   0x005360D8 (packed ptr << 2: +0x28 anim, +0x54/58/5C XYZ)
 *   g_player2NodeIdx   0x005360DC (packed ptr << 2: +0x28 anim, +0x54/58/5C XYZ)
 *   g_gtPlayerProbe1   0x00535FBC (packed ptr << 2: +0x08 active move-FSM PC)
 *   g_gtPlayerProbe2   0x00535FB8 (packed ptr << 2: +0x08 active move-FSM PC)
 */
#define OMK4_CD_GAMELOGICSTEP_VA   0x004B1BE0u
#define OMK4_CD_IAT_GETASYNCKEY_VA 0x004D01C0u
#define OMK4_CD_DATA_MIN           0x004D3000u
#define OMK4_CD_DATA_MAX           0x00B9E000u

#define OMK4_VA_FRAME_COUNTER      0x007AD810u
#define OMK4_VA_STATE_RESULT       0x007AD800u
#define OMK4_VA_GAME_STATE         0x00AB226Cu
#define OMK4_VA_GAME_MODE          0x00541780u
#define OMK4_VA_FIGHT_TICK         0x00538418u
#define OMK4_VA_ROUND_TIMER        0x00538698u
#define OMK4_VA_IN_A4              0x004D30A4u
#define OMK4_VA_IN_A8              0x004D30A8u
#define OMK4_VA_IN_B0              0x004D30B0u
#define OMK4_VA_P1_HEALTH          0x0053865Cu
#define OMK4_VA_P2_HEALTH          0x00535EACu
#define OMK4_VA_P1_NODE            0x005360D8u
#define OMK4_VA_P2_NODE            0x005360DCu
#define OMK4_VA_P1_PROBE           0x00535FBCu
#define OMK4_VA_P2_PROBE           0x00535FB8u

int omk4_parse_input_script(const char *spec, struct omk4_input_script *out)
{
    const char *p;
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (!spec || !spec[0])
        return 0;

    p = spec;
    while (*p) {
        unsigned long s, e, vk;
        char *endp = NULL;
        while (*p == ' ' || *p == ',' || *p == ';')
            p++;
        if (!*p)
            break;
        if (out->count >= OMK4_MAX_INPUT_EVENTS)
            return -1;
        s = strtoul(p, &endp, 10);
        if (endp == p || *endp != '-')
            return -1;
        p = endp + 1;
        e = strtoul(p, &endp, 10);
        if (endp == p || *endp != ':' || e < s)
            return -1;
        p = endp + 1;
        vk = strtoul(p, &endp, 16);
        if (endp == p || vk > 0xFFul)
            return -1;
        p = endp;
        if (*p && *p != ',' && *p != ';' && *p != ' ')
            return -1;

        out->events[out->count].start_frame = (uint32_t)s;
        out->events[out->count].end_frame = (uint32_t)e;
        out->events[out->count].vk = (uint8_t)vk;
        out->count++;
    }
    return out->count;
}

BOOL omk4_script_key_down(const struct omk4_input_script *script,
                          uint32_t frame, int vk)
{
    int i;
    if (!script || vk < 0 || vk > 0xFF)
        return FALSE;
    for (i = 0; i < script->count; i++) {
        if (script->events[i].vk == (uint8_t)vk &&
            frame >= script->events[i].start_frame &&
            frame <= script->events[i].end_frame) {
            return TRUE;
        }
    }
    return FALSE;
}

typedef void (__cdecl *GameLogicStep_fn)(void);
typedef SHORT (WINAPI *GetAsyncKeyState_fn)(int);

static GameLogicStep_fn g_orig_GameLogicStep;
static GetAsyncKeyState_fn g_orig_GetAsyncKeyState;
static FILE *g_trace_fp;
static struct omk4_input_script g_script;
static BOOL g_script_active;
static uint32_t g_stop_frame;
static uint32_t g_key_polls_pre_loop;

static uint32_t read_u32(uint32_t va)
{
    return *(const volatile uint32_t *)(uintptr_t)va;
}

static int32_t read_i32(uint32_t va)
{
    return *(const volatile int32_t *)(uintptr_t)va;
}

static void read_fighter(uint32_t node_idx_va, uint32_t probe_idx_va,
                         int32_t *x, int32_t *y, int32_t *z,
                         uint32_t *anim_frame, uint32_t *move_fn)
{
    uint32_t packed = read_u32(node_idx_va);
    uintptr_t ptr = (uintptr_t)packed << 2;
    if (packed != 0 && ptr >= OMK4_CD_DATA_MIN && ptr + 0x80u <= OMK4_CD_DATA_MAX) {
        *anim_frame = *(const volatile uint32_t *)(ptr + 0x28u);
        *x          = *(const volatile int32_t *)(ptr + 0x54u);
        *y          = *(const volatile int32_t *)(ptr + 0x58u);
        *z          = *(const volatile int32_t *)(ptr + 0x5Cu);
    } else {
        *anim_frame = 0;
        *x = *y = *z = 0;
    }

    packed = read_u32(probe_idx_va);
    ptr = (uintptr_t)packed << 2;
    if (packed != 0 && ptr >= OMK4_CD_DATA_MIN && ptr + 0x10u <= OMK4_CD_DATA_MAX)
        *move_fn = *(const volatile uint32_t *)(ptr + 0x08u);
    else
        *move_fn = 0;
}

static SHORT WINAPI omk4_GetAsyncKeyState(int vk)
{
    if (g_script_active) {
        uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
        if (frame == 0) {
            g_key_polls_pre_loop++;
            if (g_key_polls_pre_loop > 300 && omk4_script_key_down(&g_script, 0, vk))
                return (SHORT)-32767; /* 0x8001 */
            return 0;
        }
        return omk4_script_key_down(&g_script, frame, vk) ? (SHORT)-32767 : 0;
    }
    return g_orig_GetAsyncKeyState(vk);
}

static void __cdecl omk4_GameLogicStep_observer(void)
{
    g_orig_GameLogicStep();

    if (g_trace_fp) {
        uint32_t frame      = read_u32(OMK4_VA_FRAME_COUNTER);
        uint32_t fight_tick = read_u32(OMK4_VA_FIGHT_TICK);
        uint32_t timer      = read_u32(OMK4_VA_ROUND_TIMER);
        uint32_t game_state = read_u32(OMK4_VA_GAME_STATE);
        int32_t  game_mode  = read_i32(OMK4_VA_GAME_MODE);
        uint32_t in_a4      = read_u32(OMK4_VA_IN_A4);
        uint32_t in_a8      = read_u32(OMK4_VA_IN_A8);
        uint32_t in_b0      = read_u32(OMK4_VA_IN_B0);
        int32_t  p1_hp      = read_i32(OMK4_VA_P1_HEALTH);
        int32_t  p2_hp      = read_i32(OMK4_VA_P2_HEALTH);
        int32_t  p1x, p1y, p1z, p2x, p2y, p2z;
        uint32_t p1anim, p1move, p2anim, p2move;

        read_fighter(OMK4_VA_P1_NODE, OMK4_VA_P1_PROBE,
                     &p1x, &p1y, &p1z, &p1anim, &p1move);
        read_fighter(OMK4_VA_P2_NODE, OMK4_VA_P2_PROBE,
                     &p2x, &p2y, &p2z, &p2anim, &p2move);

        fprintf(g_trace_fp,
                "%u\t%u\t%u\t%u\t%d\t%08x\t%08x\t%08x\t"
                "%d\t%d\t%d\t%d\t%u\t%08x\t"
                "%d\t%d\t%d\t%d\t%u\t%08x\n",
                frame, fight_tick, timer, game_state, game_mode,
                in_a4, in_a8, in_b0,
                p1_hp, p1x, p1y, p1z, p1anim, p1move,
                p2_hp, p2x, p2y, p2z, p2anim, p2move);
        if ((frame & 63u) == 0)
            fflush(g_trace_fp);

        if (g_stop_frame && frame >= g_stop_frame) {
            fflush(g_trace_fp);
            fclose(g_trace_fp);
            g_trace_fp = NULL;
            omk4_log_replacement_summary();
            omk4_log("openmk4-hook: trace reached stop frame %u; exiting cleanly", frame);
            ExitProcess(0);
        }
    } else if (g_stop_frame) {
        uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
        if (frame >= g_stop_frame) {
            omk4_log_replacement_summary();
            omk4_log("openmk4-hook: reached stop frame %u; exiting cleanly", frame);
            ExitProcess(0);
        }
    }
}

void omk4_install_trace_if_configured(void)
{
    char trace_path[MAX_PATH];
    char script_buf[4096];
    char stop_buf[32];
    DWORD n;

    n = GetEnvironmentVariableA("OMK4_STOP_FRAME", stop_buf, sizeof(stop_buf));
    if (n > 0 && n < sizeof(stop_buf))
        g_stop_frame = (uint32_t)strtoul(stop_buf, NULL, 10);

    n = GetEnvironmentVariableA("OMK4_INPUT_SCRIPT", script_buf, sizeof(script_buf));
    if (n > 0 && n < sizeof(script_buf)) {
        int ev = omk4_parse_input_script(script_buf, &g_script);
        if (ev >= 0) {
            if (omk4_install_iat_hook(OMK4_CD_IAT_GETASYNCKEY_VA, "GetAsyncKeyState",
                                      (void *)omk4_GetAsyncKeyState,
                                      (void **)&g_orig_GetAsyncKeyState)) {
                g_script_active = TRUE;
                omk4_log("openmk4-hook: input script active (%d event(s))", ev);
            }
        } else {
            omk4_log("openmk4-hook: OMK4_INPUT_SCRIPT parse error");
        }
    }

    n = GetEnvironmentVariableA("OMK4_TRACE_OUT", trace_path, sizeof(trace_path));
    if (n > 0 && n < sizeof(trace_path)) {
        g_trace_fp = fopen(trace_path, "w");
        if (!g_trace_fp) {
            omk4_log("openmk4-hook: cannot open OMK4_TRACE_OUT=%s", trace_path);
            return;
        }
        fputs("frame\tfight_tick\ttimer\tgame_state\tgame_mode\t"
              "in_a4\tin_a8\tin_b0\t"
              "p1_hp\tp1_x\tp1_y\tp1_z\tp1_anim\tp1_move_fn\t"
              "p2_hp\tp2_x\tp2_y\tp2_z\tp2_anim\tp2_move_fn\n", g_trace_fp);
        fflush(g_trace_fp);
    }

    if (g_trace_fp || g_stop_frame) {
        /* 0x004B1BE0: 8B 0D 10 D8 7A 00 (6 bytes: mov ecx, [0x7AD810]) */
        g_orig_GameLogicStep = (GameLogicStep_fn)omk4_install_detour(
            OMK4_CD_GAMELOGICSTEP_VA, "GameLogicStep",
            (void *)omk4_GameLogicStep_observer, 6);
        if (g_orig_GameLogicStep)
            omk4_log("openmk4-hook: observation trace active (out=%s, stop=%u)",
                     g_trace_fp ? trace_path : "<none>", g_stop_frame);
    }
}
