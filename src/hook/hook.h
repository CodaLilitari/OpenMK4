/* OpenMK4 hook core: log, the CD-build SHA-256 gate, and the
 * address-based detour installer. Addresses are CD-build VAs from
 * symbols/mk4_cd.csv (image base 0x00400000); nothing installs unless
 * the host executable hashes to the CD build. */
#ifndef OMK4_HOOK_H
#define OMK4_HOOK_H

#include <windows.h>

/* CD build MK4.EXE, SHA-256 (data/known-files.json). */
#define OMK4_CD_EXE_SHA256 \
    "45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5"
#define OMK4_CD_IMAGE_BASE 0x00400000u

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

/* Install every entry in the detour table (hook.c). M5 ships the
 * table empty; M6/M7 add rows. Logs what it did. */
void omk4_install_all_detours(void);

#endif
