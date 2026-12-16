#include "hook.h"
#include "mci_cue.h"
#include "replacements.h"
#include "sha256.h"
#include "trace.h"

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
    /* If the stolen prologue is a single 5-byte relative CALL (0xE8) or
     * JMP (0xE9), relocate its displacement to remain valid from tramp. */
    if (stolen_len == 5 && (tramp[0] == 0xE8 || tramp[0] == 0xE9)) {
        int32_t orig_rel;
        const uint8_t *orig_dest;
        int32_t new_rel;
        memcpy(&orig_rel, t + 1, 4);
        orig_dest = (t + 5) + orig_rel;
        new_rel = (int32_t)(orig_dest - (tramp + 5));
        memcpy(tramp + 1, &new_rel, 4);
    }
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

void *omk4_install_detour_checked(DWORD csv_va, const char *csv_name,
                                   void *replacement, SIZE_T stolen_len,
                                   const uint8_t *expected_prologue,
                                   SIZE_T expected_len)
{
    uintptr_t runtime;

    if (!omk4_gate_check()) {
        omk4_log("openmk4-hook: detour %s (%08x) refused by gate", csv_name, csv_va);
        return NULL;
    }
    runtime = (uintptr_t)GetModuleHandleA(NULL) + (csv_va - OMK4_CD_IMAGE_BASE);
    if (expected_prologue && expected_len > 0 &&
        memcmp((const void *)runtime, expected_prologue, expected_len) != 0) {
        omk4_log("openmk4-hook: detour %s (%08x) REFUSED: prologue mismatch",
                 csv_name, csv_va);
        return NULL;
    }
    return omk4_install_detour(csv_va, csv_name, replacement, stolen_len);
}

BOOL omk4_install_iat_hook(DWORD iat_va, const char *name,
                           void *replacement, void **orig_out)
{
    void **slot;
    DWORD old_protect;

    if (!replacement || !orig_out)
        return FALSE;
    if (!omk4_gate_check()) {
        omk4_log("openmk4-hook: iat %s (%08x) refused by gate", name, iat_va);
        return FALSE;
    }
    slot = (void **)((uintptr_t)GetModuleHandleA(NULL) +
                     (iat_va - OMK4_CD_IMAGE_BASE));
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old_protect)) {
        omk4_log("openmk4-hook: iat %s (%08x) VirtualProtect failed", name, iat_va);
        return FALSE;
    }
    *orig_out = *slot;
    *slot = replacement;
    VirtualProtect(slot, sizeof(void *), old_protect, &old_protect);
    omk4_log("openmk4-hook: iat %s (%08x) %p -> %p", name, iat_va, *orig_out, replacement);
    return TRUE;
}

/* Transparent HKLM -> HKCU fallback for the CD build's MK4 registry
 * key ("Software\\GT Interactive\\Mortal Kombat 4..."). Real HKLM is
 * tried first so an elevated HKLM install is untouched; if HKLM is
 * absent or denied on an unprivileged PC, retry under HKCU (matching
 * GOG's mk4.exe and the HKCU-only handoff goal). */
BOOL omk4_is_mk4_reg_subkey(const char *subkey)
{
    static const char prefix[] = "Software\\GT Interactive\\Mortal Kombat 4";
    size_t n = sizeof(prefix) - 1;
    if (!subkey)
        return FALSE;
    if (_strnicmp(subkey, prefix, n) != 0)
        return FALSE;
    return subkey[n] == '\0' || subkey[n] == '\\';
}

typedef LONG (WINAPI *RegOpenKeyExA_fn)(
    HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
typedef LONG (WINAPI *RegCreateKeyExA_fn)(
    HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM,
    LPSECURITY_ATTRIBUTES, PHKEY, LPDWORD);

static RegOpenKeyExA_fn g_orig_RegOpenKeyExA;
static RegCreateKeyExA_fn g_orig_RegCreateKeyExA;
static volatile LONG g_logged_open_fallback;
static volatile LONG g_logged_create_fallback;

static LONG WINAPI omk4_RegOpenKeyExA(
    HKEY hKey, LPCSTR lpSubKey, DWORD ulOptions, REGSAM samDesired, PHKEY phkResult)
{
    LONG rc = g_orig_RegOpenKeyExA(hKey, lpSubKey, ulOptions, samDesired, phkResult);
    if (rc != ERROR_SUCCESS && hKey == HKEY_LOCAL_MACHINE &&
        (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_ACCESS_DENIED) &&
        omk4_is_mk4_reg_subkey(lpSubKey)) {
        LONG rc_cu = g_orig_RegOpenKeyExA(
            HKEY_CURRENT_USER, lpSubKey, ulOptions, samDesired, phkResult);
        if (InterlockedExchange(&g_logged_open_fallback, 1) == 0) {
            omk4_log("openmk4-hook: RegOpenKeyExA HKLM\\%s -> %ld; HKCU fallback -> %ld",
                     lpSubKey, rc, rc_cu);
        }
        if (rc_cu == ERROR_SUCCESS)
            return rc_cu;
    }
    return rc;
}

static LONG WINAPI omk4_RegCreateKeyExA(
    HKEY hKey, LPCSTR lpSubKey, DWORD Reserved, LPSTR lpClass,
    DWORD dwOptions, REGSAM samDesired, LPSECURITY_ATTRIBUTES lpSA,
    PHKEY phkResult, LPDWORD lpdwDisposition)
{
    LONG rc = g_orig_RegCreateKeyExA(
        hKey, lpSubKey, Reserved, lpClass, dwOptions,
        samDesired, lpSA, phkResult, lpdwDisposition);
    if (rc != ERROR_SUCCESS && hKey == HKEY_LOCAL_MACHINE &&
        (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_ACCESS_DENIED) &&
        omk4_is_mk4_reg_subkey(lpSubKey)) {
        LONG rc_cu = g_orig_RegCreateKeyExA(
            HKEY_CURRENT_USER, lpSubKey, Reserved, lpClass, dwOptions,
            samDesired, lpSA, phkResult, lpdwDisposition);
        if (InterlockedExchange(&g_logged_create_fallback, 1) == 0) {
            omk4_log("openmk4-hook: RegCreateKeyExA HKLM\\%s -> %ld; HKCU fallback -> %ld",
                     lpSubKey, rc, rc_cu);
        }
        if (rc_cu == ERROR_SUCCESS)
            return rc_cu;
    }
    return rc;
}

static void install_hkcu_registry_fallback(void)
{
    omk4_install_iat_hook(OMK4_CD_IAT_REGOPEN_VA, "RegOpenKeyExA",
                          (void *)omk4_RegOpenKeyExA,
                          (void **)&g_orig_RegOpenKeyExA);
    omk4_install_iat_hook(OMK4_CD_IAT_REGCREATE_VA, "RegCreateKeyExA",
                          (void *)omk4_RegCreateKeyExA,
                          (void **)&g_orig_RegCreateKeyExA);
}

typedef int (WINAPI *WinMain_fn)(HINSTANCE, HINSTANCE, LPSTR, int);
static WinMain_fn g_orig_WinMain;

static int WINAPI omk4_winmain_bootstrap(
    HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    omk4_on_host_ready("WinMain");
    return g_orig_WinMain(hInstance, hPrevInstance, lpCmdLine, nCmdShow);
}

void omk4_arm_winmain_bootstrap(void)
{
    static const uint8_t expected_prologue[5] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF };
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    const IMAGE_DOS_HEADER *dos;
    const IMAGE_NT_HEADERS32 *nt;
    uint8_t *winmain;

    if (!base)
        return;
    dos = (const IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    nt = (const IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    if (nt->OptionalHeader.AddressOfEntryPoint != OMK4_CD_ENTRY_RVA ||
        nt->OptionalHeader.SizeOfImage != OMK4_CD_SIZE_OF_IMAGE)
        return;

    winmain = base + (OMK4_CD_WINMAIN_VA - OMK4_CD_IMAGE_BASE);
    if (memcmp(winmain, expected_prologue, 5) != 0)
        return;

    g_orig_WinMain = (WinMain_fn)omk4_patch_jump(
        winmain, (void *)omk4_winmain_bootstrap, 5);
}

void omk4_on_host_ready(const char *trigger)
{
    static volatile LONG ran;
    if (InterlockedExchange(&ran, 1) != 0)
        return;
    omk4_log("openmk4-hook: active via %s; running gate", trigger ? trigger : "?");
    if (omk4_gate_check()) {
        if (omk4_rep_need_reg_iat_shim()) {
            install_hkcu_registry_fallback();
        } else {
            omk4_log("openmk4-hook: HKLM->HKCU registry IAT shim retired "
                     "(handled natively by Config_* replacements; set OMK4_REG_IAT_SHIM=1 to force)");
        }
        omk4_install_mci_cue_if_configured();
        omk4_install_trace_if_configured();
        omk4_install_replacements();
        omk4_install_all_detours();
    }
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
