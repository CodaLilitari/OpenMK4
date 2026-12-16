# Replacement ledger

Each entry below records a function from the 1998 CD `MK4.EXE` (SHA-256 `45791cdf…40f5`, image base `0x00400000`) replaced in C inside `src/hook/replacements.c`. Every function was:

1. Disassembled directly from the CD `MK4.EXE` to verify its address, calling convention, globals, edge cases, and stolen prologue byte length.
2. Implemented as a portable, host-testable C core (`omk4_core_*`) covered by `src/hook/test_harness.c` (35/35 checks pass under MSVC x86 `/W4 /WX`).
3. Checked live inside the running CD build in **shadow mode** (`OMK4_REPLACE=shadow`), calling both the trampoline to the original function and our C core and comparing every return value and side effect (**0 mismatches** across all live calls).
4. Switched on in **active mode** (`OMK4_REPLACE=active`, the default) and verified against the M6 unmodified-game observation traces ([traces.md](traces.md)) — both the 1,200-frame Arcade fight and the 1,750-frame Versus fight match **byte-for-byte**.

## Control and verification summary

The replacement set is controlled by `OMK4_REPLACE`:

- `active` (default): our C implementations execute directly; the original function bodies do not run.
- `shadow`: both the original trampoline and our C core run on every call; any return-value or buffer/slot mismatch is counted and logged.
- `off` / `0`: no replacement detours are installed (pure observation mode).

### Live verification receipts (CD `MK4.EXE`, 16 December 2026)

| Run | Mode | Calls | Mismatches | Trace SHA-256 | Matches M6 baseline |
| --- | --- | ---: | ---: | --- | --- |
| HKCU `Config` present (boot + 120 frames) | `shadow` | 3,745 (incl. `ComputeConfigHash` ×1) | **0** | `ff6415cc71ab764f…` | Exact match vs active |
| HKCU `Config` present (boot + 120 frames) | `active` | 3,745 (incl. `ComputeConfigHash` ×1) | **0** | `ff6415cc71ab764f…` | Exact match vs shadow |
| Arcade fight (`1,200` frames, 376 active) | `shadow` | 10,546 | **0** | `bf5ff83130e25c4909c8269de9b807b82769d0fc3eb84d453254c9f50aafe7fc` | **Exact match** |
| Arcade fight (`1,200` frames, 376 active) | `active` | 10,547 | **0** | `bf5ff83130e25c4909c8269de9b807b82769d0fc3eb84d453254c9f50aafe7fc` | **Exact match** |
| Versus fight (`1,750` frames, 476 active) | `active` | 13,916 | **0** | `08ed60cb7a4e948ca27bf92ed328b3853a012c94dc1783fbe65ca4c426f548fd` | **Exact match** |

Note: `ComputeConfigHash` only runs during `ValidateInstall` when an HKCU/HKLM `Config` value already exists; fresh default-config runs skip straight to `ResetConfigToDefaults`. Its live shadow verification therefore ran with a valid 588-byte `Config` blob in HKCU, while the full Arcade and Versus fight runs exercised the remaining five functions under default bindings.

---

## Replaced functions (6 active)

### 1. `ComputeConfigHash` — `0x004ACFB0`

- **Calling convention / signature:** `int32_t __cdecl ComputeConfigHash(void)`
- **Stolen prologue:** 8 bytes (`53 56 57 BF 29 47 46 43`)
- **Game data read:** `0x00541890` (588-byte global config buffer)
- **What it does:** Computes the 32-bit checksum stored at `config_buf[0..3]` over bytes `4..0x247` (`580` bytes): seed `0x43464729` (`'CFG)'`), summing `((uint32_t)(int32_t)(int8_t)config_buf[i]) << (i % 23)`. Note the signed byte extension before shifting, matching `movsx` in the CD binary.
- **How checked:**
  - Offline: `test_harness.c` verifies all-zero input (`0x43464729`), high-bit sign-extension cases (`0xFF`, `0x80`), and the GOG-installed 588-byte config pattern (`0xBCBD7A15`).
  - Live shadow: 1 call during `ValidateInstall` with `Config` present, **0 mismatches**.
  - Live active: 1 call, trace matched shadow byte-for-byte.
- **Note on neighbour `DeobfuscateConfig` (`0x004ACFF0`):** deliberately skipped in M7 because its loop jumps back to `+2` (`0x004ACFF2`), inside a 5-byte prologue patch window.

### 2. `FSYS_NormalizePath` — `0x004B1430`

- **Calling convention / signature:** `char * __cdecl FSYS_NormalizePath(const char *path)`
- **Stolen prologue:** 5 bytes (`8B 4C 24 04 56`)
- **Game data / callees:** static 1,024-byte buffer at `0x007ACFC8`; error popup `ShowErrorMessage` (`0x004C35D0`) with `"Partial filename"` (`0x004F2A8C`).
- **What it does:** Returns `NULL` for `NULL` or empty string. Otherwise copies up to `0x3FF` bytes into the static buffer while uppercasing ASCII `'a'..'z'` (`c - 0x20`), NUL-terminates, flags `"Partial filename"` if `dst[1] != ':' || dst[2] != '\\'`, and returns the static buffer pointer.
- **How checked:**
  - Offline: `test_harness.c` tests `NULL`, empty string, mixed-case absolute path (`e:\OpenMK4-work\install\data`), partial relative path flagging, and 1,023-char truncation.
  - Live shadow: 66 calls (boot+Config) + 318 calls (full Arcade fight) = **384 shadow calls, 0 mismatches**.
  - Live active: 318 calls (Arcade) + 356 calls (Versus), both fight traces byte-identical to M6.

### 3. `FSYS_HashName` — `0x004B14C0`

- **Calling convention / signature:** `uint32_t __cdecl FSYS_HashName(const char *s)`
- **Stolen prologue:** 6 bytes (`56 57 8B 7C 24 0C`)
- **Game data:** none (pure function).
- **What it does:** Computes the `FILESYS.DAT` lookup hash: walks `s` byte-by-byte with sign extension (`movsx`), accumulates `((uint32_t)(int32_t)(int8_t)s[len]) << shift` with `shift` cycling `0, 8, 16, 24, 0, …`, and returns `acc + len` (matching `tools/fsys.py` and [file-formats.md](file-formats.md)).
- **How checked:**
  - Offline: `test_harness.c` verifies empty string, `MENU.TGA`, `GEOGFX\KAI.GEO`, and signed high-byte strings against reference values.
  - Live shadow: 66 calls (boot+Config) + 318 calls (full Arcade fight) = **384 shadow calls, 0 mismatches**.
  - Live active: 318 calls (Arcade) + 356 calls (Versus), both fight traces byte-identical to M6.

### 4. `FSYS_fclose` — `0x004B1500`

- **Calling convention / signature:** `int32_t __cdecl FSYS_fclose(uint32_t fh)`
- **Stolen prologue:** 9 bytes (`8B 44 24 04 3D 00 04 00 00`)
- **Game data written:** `0x007ABFC4` (`int32_t[0x401]` open-file offset slot table).
- **What it does:** If `fh <= 0x400`, sets `slots[fh] = -1`; always returns `0`.
- **How checked:**
  - Offline: `test_harness.c` verifies valid slot (`0`, `0x400`) clearing to `-1` and out-of-range handle (`0x401`, `0xFFFFFFFF`) no-op safety.
  - Live shadow: saves slot value, runs original, restores slot, runs our C core, and compares both return value and resulting slot value — 66 calls (boot+Config) + 318 calls (full Arcade fight) = **384 shadow calls, 0 mismatches**.
  - Live active: 318 calls (Arcade) + 356 calls (Versus), both fight traces byte-identical to M6.

### 5. `FSYS_ftell` — `0x004B1670`

- **Calling convention / signature:** `int32_t __cdecl FSYS_ftell(uint32_t fh)`
- **Stolen prologue:** 9 bytes (`8B 44 24 04 3D 00 04 00 00`)
- **Game data read:** `0x007ABFC4` (`int32_t[0x401]` open-file offset slot table).
- **What it does:** Returns `-1` when `fh > 0x400`, otherwise returns `slots[fh]`.
- **How checked:**
  - Offline: `test_harness.c` verifies valid active slot, closed slot (`-1`), boundary `0x400`, and out-of-range `0x401`.
  - Live shadow: 8 calls (boot+Config) + 15 calls (full Arcade fight) = **23 shadow calls, 0 mismatches**.
  - Live active: 15 calls (Arcade) + 20 calls (Versus), both fight traces byte-identical to M6.

### 6. `Renderer_GetMode` — `0x004B32B0`

- **Calling convention / signature:** `int32_t __cdecl Renderer_GetMode(void)`
- **Stolen prologue:** 5 bytes (`A1 24 2B 4F 00`)
- **Game data read:** `0x004F2B24` (`int32_t` active renderer mode, `4` for GDI windowed software renderer).
- **What it does:** Returns the current renderer mode enum from `0x004F2B24`.
- **How checked:**
  - Offline: `test_harness.c` checks reads across renderer enum values (`0`, `4`, `-1`).
  - Live shadow: 3,596 calls (boot+Config) + 9,577 calls (full Arcade fight) = **13,173 shadow calls, 0 mismatches**.
  - Live active: 9,578 calls (Arcade) + 12,828 calls (Versus), both fight traces byte-identical to M6.

## Next replacement candidates (Phase 2 continuation)

- Remaining `FSYS_*` functions (`FSYS_fopen`, `FSYS_fread`, `FSYS_fseek`, `FSYS_Init` at `0x004B1260..0x004B16D0`) so the archive layer becomes our first completely replaced subsystem, ready for Phase 3's SDL3 file backend.
- Config / registry helpers (`CheckInstallPath`, `Config_LoadFromRegistry`, `Config_SaveToRegistry`, `ResetConfigToDefaults` around `0x004AC9F0..0x004AD2C0`) — once replaced in C, the HKLM→HKCU IAT shim can be retired into native config I/O.
- Keep the software rasterizer and fight state machine out until the register-argument thunk conventions are settled.
