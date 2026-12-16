/* Phase 2 C replacements framework for 1998 CD MK4.EXE (45791cdf...40f5).
 *
 * Subsystems:
 *   - rep_fsys.{h,c}   : Complete FSYS_* archive & file I/O (11 functions)
 *   - rep_config.{h,c} : Complete Config_* & registry install check (7 detours
 *                        + superseded DeobfuscateConfig core)
 *   - Renderer_GetMode (0x004B32B0)
 *
 * Control via OMK4_REPLACE:
 *   "active" (default) : our C replacements run directly; legacy HKLM->HKCU
 *                        ADVAPI32 IAT shim is retired (handled natively)
 *   "shadow"           : calls both original trampoline and our C core on every
 *                        call, comparing return values and side effects
 *   "off" / "0"        : leaves originals untouched (pure observation mode)
 *
 * Optional override:
 *   OMK4_REG_IAT_SHIM=1 : force the legacy ADVAPI32 HKLM->HKCU IAT shim even
 *                         in active mode.
 */
#ifndef OMK4_REPLACEMENTS_H
#define OMK4_REPLACEMENTS_H

#include <windows.h>
#include <stdint.h>

#include "rep_fsys.h"
#include "rep_config.h"
#include "reg_thunk.h"
#include "rep_audio.h"
#include "rep_engine.h"

enum omk4_rep_mode {
    OMK4_REP_OFF    = 0,
    OMK4_REP_SHADOW = 1,
    OMK4_REP_ACTIVE = 2
};

/* Mode & stats registry shared across replacement modules. */
int  omk4_rep_get_mode(void);
BOOL omk4_rep_need_reg_iat_shim(void);
int  omk4_rep_register_stat(const char *name, DWORD va);
void omk4_rep_record_call(int stat_id);
void omk4_rep_record_mismatch(int stat_id, const char *fmt, ...);

/* Portable Renderer_GetMode core. */
int32_t omk4_core_renderer_get_mode(const int32_t *mode_ptr);

/* Install all Phase 2 replacement detours (respects OMK4_REPLACE). */
void omk4_install_replacements(void);

/* Append per-function call and shadow-mismatch counts to openmk4-hook.log. */
void omk4_log_replacement_summary(void);

#endif
