/* M7 first C replacements for CD MK4.EXE (45791cdf...40f5).
 * Six small, well-understood __cdecl functions reimplemented in portable C:
 *   1. ComputeConfigHash  (0x004ACFB0)
 *   2. FSYS_NormalizePath (0x004B1430)
 *   3. FSYS_HashName      (0x004B14C0)
 *   4. FSYS_fclose        (0x004B1500)
 *   5. FSYS_ftell         (0x004B1670)
 *   6. Renderer_GetMode   (0x004B32B0)
 *
 * Control via OMK4_REPLACE:
 *   "active" (default) : our C replacement runs directly (original not called)
 *   "shadow"           : calls both original (via trampoline) and our C core,
 *                        compares return value and side effects, logs any diff
 *   "off"              : leaves originals untouched
 */
#ifndef OMK4_REPLACEMENTS_H
#define OMK4_REPLACEMENTS_H

#include <windows.h>
#include <stdint.h>

/* Portable, OS-free C cores (tested offline in test_harness.exe). */
int32_t  omk4_core_compute_config_hash(const uint8_t config_buf[588]);
char    *omk4_core_fsys_normalize_path(const char *path, char dst[1024], int *bad_prefix_out);
uint32_t omk4_core_fsys_hash_name(const char *s);
int32_t  omk4_core_fsys_fclose(uint32_t fh, int32_t *slots, uint32_t max_fh);
int32_t  omk4_core_fsys_ftell(uint32_t fh, const int32_t *slots, uint32_t max_fh);
int32_t  omk4_core_renderer_get_mode(const int32_t *mode_ptr);

/* Install all M7 detours (gated by omk4_gate_check, respects OMK4_REPLACE). */
void omk4_install_replacements(void);

/* Append per-function call and shadow-mismatch counts to openmk4-hook.log. */
void omk4_log_replacement_summary(void);

#endif
