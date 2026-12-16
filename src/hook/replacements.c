#include "replacements.h"
#include "hook.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define OMK4_CD_RENDERER_GET_MODE_VA 0x004B32B0u
#define OMK4_VA_RENDERER_MODE        0x004F2B24u /* int32_t */
#define OMK4_MAX_REP_STATS           128

struct rep_stat_row {
    const char *name;
    DWORD va;
    volatile LONG calls;
    volatile LONG mismatches;
};

static int g_rep_mode = -1;
static struct rep_stat_row g_stats[OMK4_MAX_REP_STATS];
static int g_stat_count = 0;

static void ensure_mode_parsed(void)
{
    char mode_buf[32];
    DWORD n;
    if (g_rep_mode >= 0)
        return;
    n = GetEnvironmentVariableA("OMK4_REPLACE", mode_buf, sizeof(mode_buf));
    g_rep_mode = OMK4_REP_ACTIVE;
    if (n > 0 && n < sizeof(mode_buf)) {
        if (_stricmp(mode_buf, "off") == 0 || strcmp(mode_buf, "0") == 0)
            g_rep_mode = OMK4_REP_OFF;
        else if (_stricmp(mode_buf, "shadow") == 0)
            g_rep_mode = OMK4_REP_SHADOW;
        else
            g_rep_mode = OMK4_REP_ACTIVE;
    }
}

int omk4_rep_get_mode(void)
{
    ensure_mode_parsed();
    return g_rep_mode;
}

BOOL omk4_rep_need_reg_iat_shim(void)
{
    char shim_buf[32];
    DWORD n;
    ensure_mode_parsed();

    n = GetEnvironmentVariableA("OMK4_REG_IAT_SHIM", shim_buf, sizeof(shim_buf));
    if (n > 0 && n < sizeof(shim_buf)) {
        if (strcmp(shim_buf, "1") == 0 || _stricmp(shim_buf, "true") == 0 ||
            _stricmp(shim_buf, "on") == 0) {
            return TRUE;
        }
    }
    /* In active mode, CheckInstallPath/ValidateInstall/Config_SaveToRegistry
     * natively perform HKLM-first with HKCU fallback; only keep the legacy
     * ADVAPI32 IAT shim when original trampolines also execute (shadow/off). */
    return g_rep_mode != OMK4_REP_ACTIVE;
}

int omk4_rep_register_stat(const char *name, DWORD va)
{
    int idx;
    if (g_stat_count >= OMK4_MAX_REP_STATS)
        return -1;
    idx = g_stat_count++;
    g_stats[idx].name = name;
    g_stats[idx].va = va;
    g_stats[idx].calls = 0;
    g_stats[idx].mismatches = 0;
    return idx;
}

void omk4_rep_record_call(int stat_id)
{
    if (stat_id >= 0 && stat_id < g_stat_count)
        InterlockedIncrement(&g_stats[stat_id].calls);
}

void omk4_rep_record_mismatch(int stat_id, const char *fmt, ...)
{
    LONG m;
    char detail[512];
    va_list ap;

    if (stat_id < 0 || stat_id >= g_stat_count)
        return;
    m = InterlockedIncrement(&g_stats[stat_id].mismatches);
    if (m > 3)
        return;

    va_start(ap, fmt);
    vsnprintf(detail, sizeof(detail), fmt ? fmt : "", ap);
    va_end(ap);
    omk4_log("openmk4-hook: MISMATCH %s @ 0x%08lx: %s",
             g_stats[stat_id].name, (unsigned long)g_stats[stat_id].va, detail);
}

/* ---- Renderer_GetMode (0x004B32B0) --------------------------------------- */

int32_t omk4_core_renderer_get_mode(const int32_t *mode_ptr)
{
    return *mode_ptr;
}

typedef int32_t (__cdecl *Renderer_GetMode_fn)(void);
static Renderer_GetMode_fn g_orig_Renderer_GetMode;
static int g_st_renderer_mode = -1;

static int32_t __cdecl hook_Renderer_GetMode(void)
{
    const int32_t *mode_ptr = (const int32_t *)(uintptr_t)OMK4_VA_RENDERER_MODE;
    int32_t ours = omk4_core_renderer_get_mode(mode_ptr);
    omk4_rep_record_call(g_st_renderer_mode);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_Renderer_GetMode();
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_renderer_mode,
                "ours=%d orig=%d", ours, orig);
        }
    }
    return ours;
}

void omk4_install_replacements(void)
{
    int mode = omk4_rep_get_mode();

    if (mode == OMK4_REP_OFF) {
        omk4_log("openmk4-hook: Phase 2 replacements disabled (OMK4_REPLACE=off)");
        return;
    }

    omk4_log("openmk4-hook: installing Phase 2 replacements (mode=%s)",
             mode == OMK4_REP_SHADOW ? "shadow" : "active");

    omk4_install_fsys_replacements();
    omk4_install_config_replacements();
    omk4_install_audio_replacements();
    omk4_install_engine_replacements();

    /* 0x004B32B0 Renderer_GetMode : 5b (a1 24 2b 4f 00) */
    g_st_renderer_mode = omk4_rep_register_stat("Renderer_GetMode", OMK4_CD_RENDERER_GET_MODE_VA);
    g_orig_Renderer_GetMode = (Renderer_GetMode_fn)omk4_install_detour(
        OMK4_CD_RENDERER_GET_MODE_VA, "Renderer_GetMode",
        (void *)hook_Renderer_GetMode, 5);

    omk4_log("openmk4-hook: %d Phase 2 replacement(s) armed", g_stat_count);
}

void omk4_log_replacement_summary(void)
{
    int i;
    LONG total_calls = 0;
    LONG total_mismatches = 0;

    if (omk4_rep_get_mode() == OMK4_REP_OFF)
        return;
    omk4_log("openmk4-hook: Phase 2 replacement summary (mode=%s, count=%d):",
             g_rep_mode == OMK4_REP_SHADOW ? "shadow" : "active", g_stat_count);
    for (i = 0; i < g_stat_count; i++) {
        total_calls += g_stats[i].calls;
        total_mismatches += g_stats[i].mismatches;
        omk4_log("openmk4-hook:   %-24s @ 0x%08lx : calls=%ld mismatches=%ld",
                 g_stats[i].name, (unsigned long)g_stats[i].va,
                 (long)g_stats[i].calls, (long)g_stats[i].mismatches);
    }
    omk4_log("openmk4-hook:   TOTAL                    : calls=%ld mismatches=%ld",
             (long)total_calls, (long)total_mismatches);
}
