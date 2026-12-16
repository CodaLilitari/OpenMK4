#include "hook.h"
#include "sha256.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char g_log_path[MAX_PATH];
static int g_gate_result = -1; /* -1 unknown, 0 refused, 1 passed */

static const char *log_path(void)
{
    if (!g_log_path[0]) {
        char *slash;
        GetModuleFileNameA(NULL, g_log_path, MAX_PATH);
        slash = strrchr(g_log_path, '\\');
        if (slash)
            slash[1] = '\0';
        else
            g_log_path[0] = '\0';
        strcat_s(g_log_path, MAX_PATH, "openmk4-hook.log");
    }
    return g_log_path;
}

void omk4_log(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    FILE *f;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
    f = fopen(log_path(), "a");
    if (f) {
        fputs(buf, f);
        fputc('\n', f);
        fclose(f);
    }
}

BOOL omk4_gate_check(void)
{
    char exe_path[MAX_PATH];
    uint8_t digest[32];
    char hex[65];

    if (g_gate_result >= 0)
        return g_gate_result == 1;
    g_gate_result = 0;

    if (!GetModuleFileNameA(NULL, exe_path, MAX_PATH)) {
        omk4_log("openmk4-hook: gate: cannot get host exe path; refusing detours");
        return FALSE;
    }
    if (!omk4_sha256_file(exe_path, digest)) {
        omk4_log("openmk4-hook: gate: cannot hash %s; refusing detours", exe_path);
        return FALSE;
    }
    omk4_sha256_hex(digest, hex);
    if (strcmp(hex, OMK4_CD_EXE_SHA256) == 0) {
        g_gate_result = 1;
        omk4_log("openmk4-hook: gate: host exe is the CD build (%s)", exe_path);
        return TRUE;
    }
    omk4_log("openmk4-hook: gate: host exe SHA-256 %s is not the CD build; refusing detours", hex);
    return FALSE;
}

static void write_rel_jump(uint8_t *at, const void *dest)
{
    int32_t rel = (int32_t)((const uint8_t *)dest - (at + 5));
    at[0] = 0xE9;
    memcpy(at + 1, &rel, 4);
}

void *omk4_patch_jump(void *target, void *replacement, SIZE_T stolen_len)
{
    uint8_t *tramp;
    uint8_t *t = (uint8_t *)target;
    DWORD old_protect;
    SIZE_T i;

    if (!target || !replacement || stolen_len < 5)
        return NULL;

    tramp = (uint8_t *)VirtualAlloc(NULL, stolen_len + 5, MEM_COMMIT | MEM_RESERVE,
                                    PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return NULL;
    memcpy(tramp, t, stolen_len);
    write_rel_jump(tramp + stolen_len, t + stolen_len);
    FlushInstructionCache(GetCurrentProcess(), tramp, stolen_len + 5);

    if (!VirtualProtect(t, stolen_len, PAGE_EXECUTE_READWRITE, &old_protect)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        return NULL;
    }
    write_rel_jump(t, replacement);
    for (i = 5; i < stolen_len; i++)
        t[i] = 0x90; /* NOP-pad the rest of the last stolen instruction */
    VirtualProtect(t, stolen_len, old_protect, &old_protect);
    FlushInstructionCache(GetCurrentProcess(), t, stolen_len);
    return tramp;
}

void *omk4_install_detour(DWORD csv_va, const char *csv_name,
                           void *replacement, SIZE_T stolen_len)
{
    uintptr_t runtime;
    void *tramp;

    if (!omk4_gate_check()) {
        omk4_log("openmk4-hook: detour %s (%08x) refused by gate", csv_name, csv_va);
        return NULL;
    }
    runtime = (uintptr_t)GetModuleHandleA(NULL) + (csv_va - OMK4_CD_IMAGE_BASE);
    tramp = omk4_patch_jump((void *)runtime, replacement, stolen_len);
    if (tramp)
        omk4_log("openmk4-hook: detour %s csv %08x -> runtime %p, trampoline %p",
                 csv_name, csv_va, (void *)runtime, tramp);
    else
        omk4_log("openmk4-hook: detour %s (%08x) FAILED to patch", csv_name, csv_va);
    return tramp;
}

/* Detour table. One row per hooked function:
 *   { csv_va, "Name (symbols/mk4_cd.csv)", replacement_fn, stolen_len, NULL }
 * stolen_len covers whole instructions at csv_va (verify in the
 * disassembly; >= 5). M5 ships this empty by design: M6 adds the
 * observation hooks, M7 the first replacements. */
struct omk4_detour_row {
    DWORD csv_va;
    const char *csv_name;
    void *replacement;
    SIZE_T stolen_len;
    void *trampoline;
};

static struct omk4_detour_row g_detours[] = {
    { 0, NULL, NULL, 0, NULL }
};

void omk4_install_all_detours(void)
{
    size_t i, n = 0;
    for (i = 0; g_detours[i].csv_va; i++) {
        g_detours[i].trampoline = omk4_install_detour(
            g_detours[i].csv_va, g_detours[i].csv_name,
            g_detours[i].replacement, g_detours[i].stolen_len);
        n++;
    }
    omk4_log("openmk4-hook: detour table: %u row(s) processed", (unsigned)n);
}
