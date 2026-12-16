/* Phase 2 complete Config_* & registry install-check subsystem replacement
 * for 1998 CD MK4.EXE (SHA-256 45791cdf...40f5, base 0x00400000).
 *
 * Replaces all 7 hookable functions in 0x004AC9F0..0x004AD239 and supersedes
 * DeobfuscateConfig (0x004ACFF0, whose loop targets +2 = 0x004ACFF2 and is
 * therefore NEVER patched) via its only two callers:
 *   1. CheckInstallPath       (0x004AC9F0)
 *   2. Config_RestoreGlobals  (0x004ACA80)
 *   3. Config_SnapshotGlobals (0x004ACC00)
 *   4. ResetConfigToDefaults  (0x004ACD30)
 *   5. ComputeConfigHash      (0x004ACFB0)
 *   6. ValidateInstall        (0x004AD010)
 *   7. Config_SaveToRegistry  (0x004AD1B0)
 *   [superseded core] DeobfuscateConfig (0x004ACFF0 — never hooked)
 *
 * When OMK4_REPLACE=active (default), CheckInstallPath / ValidateInstall /
 * Config_SaveToRegistry natively try HKLM first and fall back to HKCU,
 * retiring the M5 ADVAPI32 RegOpenKeyExA/RegCreateKeyExA IAT shim cleanly
 * (override: set OMK4_REG_IAT_SHIM=1 to force the legacy IAT shim).
 */
#ifndef OMK4_REP_CONFIG_H
#define OMK4_REP_CONFIG_H

#include <stdint.h>

#define OMK4_CONFIG_SIZE 588u /* 0x24C bytes */

/* Structured view of all scattered MK4 globals synchronized with the
 * 588-byte Config blob by Config_RestoreGlobals / Config_SnapshotGlobals. */
struct omk4_config_globals {
    /* Restored & snapshotted (inside the guarded block): */
    uint32_t table_5384bc[60]; /* 0x005384BC (0x3C dwords = 240 bytes, cfg +0x00C) */
    uint8_t  block_4f1f28[21]; /* 0x004F1F28 (5 dwords + 1 byte = 21b, cfg +0x144) */
    uint8_t  b_4f1238;         /* 0x004F1238 (cfg +0x0FC) */
    uint32_t u_4f11cc;         /* 0x004F11CC (cfg +0x100) */
    uint32_t u_4f11d0;         /* 0x004F11D0 (cfg +0x104) */
    uint32_t u_541778;         /* 0x00541778 (cfg +0x108) */
    uint32_t u_54177c;         /* 0x0054177C (cfg +0x10C) */
    uint32_t u_4f1234;         /* 0x004F1234 (cfg +0x110) */
    uint8_t  b_5416a4;         /* 0x005416A4 (cfg +0x114) */
    uint8_t  b_5416ac;         /* 0x005416AC (cfg +0x115) */
    uint8_t  b_5416b0;         /* 0x005416B0 (cfg +0x116) */
    uint32_t u_5416b4;         /* 0x005416B4 (cfg +0x118) */
    uint32_t u_5416b8;         /* 0x005416B8 (cfg +0x11C) */
    uint32_t u_5416bc;         /* 0x005416BC (cfg +0x120) */
    uint32_t u_5416c0;         /* 0x005416C0 (cfg +0x124) */
    uint32_t u_4f1814;         /* 0x004F1814 (cfg +0x128) */
    uint32_t u_4f1818;         /* 0x004F1818 (cfg +0x12C) */
    uint32_t u_4f181c;         /* 0x004F181C (cfg +0x130) */
    uint32_t u_4f1820;         /* 0x004F1820 (cfg +0x134) */
    uint32_t u_4f1ae4;         /* 0x004F1AE4 (cfg +0x138) */
    uint32_t u_4f1ae8;         /* 0x004F1AE8 (cfg +0x13C) */
    uint32_t u_528ac0;         /* 0x00528AC0 (cfg +0x140) */
    /* Always written by Config_RestoreGlobals (tail block): */
    uint8_t  b_4f160c;         /* 0x004F160C (cfg +0x18C) */
    uint8_t  b_4f1610;         /* 0x004F1610 (cfg +0x18C) */
    uint32_t u_4f1608;         /* 0x004F1608 (cfg +0x188) */
    uint32_t u_4f1404;         /* 0x004F1404 (cfg +0x184) */
    uint32_t u_538170;         /* 0x00538170 (cfg +0x174) */
    uint32_t u_4f161c;         /* 0x004F161C (cfg +0x178) */
};

/* ---- Portable, OS-free C cores (tested offline in test_harness.exe) ---- */

int32_t omk4_core_compute_config_hash(const uint8_t config_buf[OMK4_CONFIG_SIZE]);
void    omk4_core_deobfuscate_config(uint8_t config_buf[OMK4_CONFIG_SIZE]);
void    omk4_core_reset_config_to_defaults(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                           const uint8_t joy_present[16]);
void    omk4_core_config_snapshot_globals(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                          uint32_t restored_flag,
                                          const struct omk4_config_globals *g);
void    omk4_core_config_restore_globals(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                         uint32_t *restored_flag,
                                         struct omk4_config_globals *g);
void    omk4_core_extract_drive_root(const char *exe_path, char out_root[4]);

/* Decode & validate a raw 588-byte registry Config blob in place.
 * Returns 1 if checksum matches (or 0xFFFFFFFF bypass) and increments
 * launch_count (+0x004); returns 0 if corrupt. */
int     omk4_core_validate_config_blob(uint8_t config_buf[OMK4_CONFIG_SIZE]);

/* Finalize (snapshot + hash + obfuscate) a 588-byte Config blob for saving. */
void    omk4_core_prepare_config_for_save(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                          uint32_t restored_flag,
                                          const struct omk4_config_globals *g);

/* Install all 7 Config_* & install-check detours. */
void omk4_install_config_replacements(void);

#endif
