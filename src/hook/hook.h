/* OpenMK4 hook core: log, the CD-build SHA-256 gate, and the
 * address-based detour installer. Addresses are CD-build VAs from
 * symbols/mk4_cd.csv (image base 0x00400000); nothing installs unless
 * the host executable hashes to the CD build. */
#ifndef OMK4_HOOK_H
#define OMK4_HOOK_H

#include <windows.h>
#include <stdint.h>

/* CD build MK4.EXE, SHA-256 (data/known-files.json). */
#define OMK4_CD_EXE_SHA256 \
    "45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5"
#define OMK4_CD_IMAGE_BASE        0x00400000u
#define OMK4_CD_ENTRY_RVA         0x000C56D0u
#define OMK4_CD_SIZE_OF_IMAGE     0x00BA0000u
#define OMK4_CD_WINMAIN_VA        0x004C4050u /* symbols/mk4_cd.csv: WinMain */
#define OMK4_CD_IAT_REGCREATE_VA  0x004D0000u /* ADVAPI32!RegCreateKeyExA */
#define OMK4_CD_IAT_REGOPEN_VA    0x004D000Cu /* ADVAPI32!RegOpenKeyExA */
#define OMK4_CD_IAT_MCISEND_VA    0x004D023Cu /* WINMM!mciSendCommandA */

/* Append one line to openmk4-hook.log beside the host exe (and to the
 * debugger output). Safe to call before omk4_gate_check. */
void omk4_log(const char *fmt, ...);

/* Hash the host executable and compare with the CD build. Logs the
 * verdict either way. Returns TRUE only on an exact match. Cached. */
BOOL omk4_gate_check(void);

/* Raw 5-byte relative-jump patcher (no gate): copies stolen_len bytes
 * (>= 5, whole instructions, caller-verified) from target into a fresh
 * executable trampoline ending with a jump back, then overwrites
 * target with a jump to replacement. Returns the trampoline (call it
 * to reach the original) or NULL on failure. Used by the gated
 * installer and directly by the host-side test harness. */
void *omk4_patch_jump(void *target, void *replacement, SIZE_T stolen_len);

/* Gated installer: csv_va is the function's address in
 * symbols/mk4_cd.csv. Refuses (returns NULL, logs) unless
 * omk4_gate_check passes. */
void *omk4_install_detour(DWORD csv_va, const char *csv_name,
                           void *replacement, SIZE_T stolen_len);

/* Gated installer with runtime prologue verification: refuses to patch
 * if the live bytes at csv_va do not exactly match expected_prologue. */
void *omk4_install_detour_checked(DWORD csv_va, const char *csv_name,
                                   void *replacement, SIZE_T stolen_len,
                                   const uint8_t *expected_prologue,
                                   SIZE_T expected_len);

/* Gated IAT slot patcher: replaces a single 32-bit import slot in the
 * host exe, storing the previous function pointer in *orig_out. */
BOOL omk4_install_iat_hook(DWORD iat_va, const char *name,
                           void *replacement, void **orig_out);

/* Called from DllMain(DLL_PROCESS_ATTACH) with loader lock held:
 * uses only in-memory PE header inspection and kernel32 memory ops to
 * place a bootstrap trampoline at CD WinMain (0x004C4050) if the host
 * header matches the CD build. Full SHA-256 verification and detour
 * installation happen when WinMain begins (outside loader lock). */
void omk4_arm_winmain_bootstrap(void);

/* Idempotent entry point called from WinMain bootstrap (before
 * ValidateInstall) or from DirectSoundCreate (when loaded dynamically):
 * verifies the CD SHA-256 gate, installs the HKLM->HKCU fallback shim
 * for the MK4 registry key, and installs the detour table. */
void omk4_on_host_ready(const char *trigger);

/* True when subkey targets the MK4 install key
 * ("Software\\GT Interactive\\Mortal Kombat 4..."), case-insensitive. */
BOOL omk4_is_mk4_reg_subkey(const char *subkey);

/* Install every entry in the detour table (hook.c). M5 ships the
 * table empty; M6/M7 add rows. Logs what it did. */
void omk4_install_all_detours(void);

#endif
