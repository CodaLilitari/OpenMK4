# Replacement ledger

Each entry below records a function from the 1998 CD `MK4.EXE` (SHA-256 `45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5`, image base `0x00400000`) replaced in clean C inside `src/hook/`. Every function was:

1. Disassembled directly from the CD `MK4.EXE` to verify its address, calling convention, globals, edge cases, exact stolen prologue byte length, and **zero stolen internal branch targets** (e.g., `DeobfuscateConfig` at `0x004ACFF0` is intentionally **never** patched because its loop jumps back to `+2 = 0x004ACFF2`; instead it is superseded cleanly via its only two callers).
2. Implemented as a portable, host-testable C core (`omk4_core_*`) covered by `src/hook/test_harness.c` (**108/108 checks pass** under MSVC x86 `/W4 /WX`, printed as `ALL 108 CHECKS PASSED`).
3. Checked live inside the running CD build in **shadow mode** (`OMK4_REPLACE=shadow`), running both the original trampoline and our C core and comparing return values, output buffers, registers, and global side effects (**0 mismatches** across **2,449,089** live calls).
4. Switched on in **active mode** (`OMK4_REPLACE=active`, the default) with the legacy `ADVAPI32` HKLM→HKCU IAT shim **retired** and verified against the M6 unmodified-game observation traces ([traces.md](traces.md)) — both the 1,200-frame Arcade fight and the 1,750-frame 2P Versus fight match **byte-for-byte**.

## Control and verification summary

The replacement runtime is controlled by `OMK4_REPLACE` and `OMK4_REG_IAT_SHIM`:

- `OMK4_REPLACE=active` (default): all **66 active C replacements** (+ superseded `DeobfuscateConfig`) execute directly; the legacy `ADVAPI32` `RegOpenKeyExA`/`RegCreateKeyExA` IAT shim is **retired** (handled natively by `CheckInstallPath`, `ValidateInstall`, and `Config_SaveToRegistry` with HKLM-first → HKCU-fallback).
- `OMK4_REPLACE=shadow`: both original trampolines and our C cores execute on every call; mismatches are counted and logged. Automatically arms the legacy `ADVAPI32` IAT shim so original HKLM-only trampolines run under HKCU.
- `OMK4_REPLACE=off` / `0`: no replacement detours installed (pure observation mode; arms legacy IAT shim for HKCU boot).
- `OMK4_REG_IAT_SHIM=1`: optional override flag forcing the legacy `ADVAPI32` HKLM→HKCU IAT shim even in `active` mode.

### Live verification receipts (CD `MK4.EXE`, Phase 2 — 66 active detours)

| Run | Mode | Registry IAT Shim | Live Calls | Mismatches | Trace SHA-256 | Matches M6 baseline |
| --- | --- | --- | ---: | ---: | --- | --- |
| Arcade fight (`1,200` frames, `376` active) | `shadow` | Armed (for orig trampoline) | 1,120,243 | **0** | `bf5ff83130e25c4909c8269de9b807b82769d0fc3eb84d453254c9f50aafe7fc` | **Exact match** |
| Versus fight (`1,750` frames, `476` active) | `shadow` | Armed (for orig trampoline) | 1,328,846 | **0** | `08ed60cb7a4e948ca27bf92ed328b3853a012c94dc1783fbe65ca4c426f548fd` | **Exact match** |
| Arcade fight (`1,200` frames, `376` active) | `active` | **Retired** (native C) | 1,114,385 | **0** | `bf5ff83130e25c4909c8269de9b807b82769d0fc3eb84d453254c9f50aafe7fc` | **Exact match** |
| Versus fight (`1,750` frames, `476` active) | `active` | **Retired** (native C) | 1,326,343 | **0** | `08ed60cb7a4e948ca27bf92ed328b3853a012c94dc1783fbe65ca4c426f548fd` | **Exact match** |

*Note on previously shadow-checked boot-with-Config path:* `ComputeConfigHash` (`0x004ACFB0`) only runs during `ValidateInstall` when an HKCU/HKLM `Config` value already exists; fresh default-config M6 runs take `ResetConfigToDefaults`. `ComputeConfigHash` was additionally live shadow-verified in M7 with a valid 588-byte HKCU `Config` blob (**1 call, 0 mismatches**), and all exit-only or rarely hit helpers (`FSYS_Shutdown`, `Config_SaveToRegistry`, `CD_Pause`, `CD_Mute`, `Audio_GetActiveVoiceMask`, `Trig_Cos_Fixed`, `Trig_Sin_Fixed`, `ClampP1HealthRun`, `ClampP2HealthRun`, `IdentityMatrix`, `Timer_Shutdown`) are fully unit-tested offline in `test_harness.exe` (108/108 checks).

---

## 1. Complete `FSYS_*` archive & file I/O subsystem (`src/hook/rep_fsys.{h,c}` — 11/11 functions)

Every function in the `FSYS_*` compilation unit (`0x004B1260..0x004B171A`) is replaced with a clean portable C archive engine backed by Win32 read-only `CreateFileA`/`SetFilePointer`/`ReadFile`/`CloseHandle` in live mode (zero dependency on `MK4.EXE`'s 1998 MSVC 5.0 CRT `FILE*`, while still mirroring globals `0x007A8FC8..0x007AD3D0` & `0x004F2A38` for diagnostic visibility). Static analysis confirmed **zero references** to any FSYS global outside `0x004B1260..0x004B1720`.

| # | Function (CD CSV name) | CD VA | Signature / ABI | Stolen Prologue | Shadow Calls (Arc / Ver) | Active Calls (Arc / Ver) | Status |
| ---: | --- | --- | --- | --- | ---: | ---: | --- |
| 1 | `FSYS_Init` (`AppInit_PreInstall`) | `0x004B1260` | `void __cdecl FSYS_Init(void)` | 9b (`53 55 56 57 b9 00 0c 00 00`) | 1 / 1 | 1 / 1 | Shadow 0 diff, Active verified |
| 2 | `FSYS_Shutdown` (`TestCallZero`) | `0x004B1350` | `void __cdecl FSYS_Shutdown(void)` | 5b (`a1 c8 d3 7a 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 3 | `FSYS_fopen` | `0x004B1370` | `uint32_t __cdecl FSYS_fopen(const char *path, const char *mode)` | 6b (`81 ec 00 04 00 00`) | 318 / 356 | 292 / 320 | Shadow 0 diff, Active verified |
| 4 | `FSYS_NormalizePath` | `0x004B1430` | `char *__cdecl FSYS_NormalizePath(const char *path)` | 5b (`8b 4c 24 04 56`) | 318 / 356 | 0 / 0* | Shadow 0 diff, Active verified |
| 5 | `FSYS_HashName` | `0x004B14C0` | `uint32_t __cdecl FSYS_HashName(const char *s)` | 6b (`56 57 8b 7c 24 0c`) | 318 / 356 | 0 / 0* | Shadow 0 diff, Active verified |
| 6 | `FSYS_fclose` | `0x004B1500` | `int32_t __cdecl FSYS_fclose(uint32_t fh)` | 9b (`8b 44 24 04 3d 00 04 00 00`) | 318 / 356 | 292 / 320 | Shadow 0 diff, Active verified |
| 7 | `FSYS_fread` | `0x004B1520` | `uint32_t __cdecl FSYS_fread(void *dst, uint32_t size, uint32_t count, uint32_t fh)` | 5b (`56 8b 74 24 14`) | 1,138 / 1,227 | 836 / 892 | Shadow 0 diff, Active verified |
| 8 | `FSYS_fseek` | `0x004B15E0` | `int32_t __cdecl FSYS_fseek(uint32_t fh, int32_t off, int32_t origin)` | 9b (`8b 44 24 04 3d 00 04 00 00`) | 596 / 657 | 294 / 322 | Shadow 0 diff, Active verified |
| 9 | `FSYS_ftell` | `0x004B1670` | `int32_t __cdecl FSYS_ftell(uint32_t fh)` | 9b (`8b 44 24 04 3d 00 04 00 00`) | 15 / 20 | 2 / 2 | Shadow 0 diff, Active verified |
| 10 | `FSYS_fsize` | `0x004B1690` | `int32_t __cdecl FSYS_fsize(const char *path)` | 5b (`8b 44 24 04 56`) | 13 / 18 | 13 / 18 | Shadow 0 diff, Active verified |
| 11 | `FSYS_fload` | `0x004B16D0` | `void __cdecl FSYS_fload(const char *path, void *dst, uint32_t size)` | 5b (`8b 44 24 04 56`) | 13 / 18 | 13 / 18 | Shadow 0 diff, Active verified |

*\*In active mode, `FSYS_fopen`, `FSYS_fsize`, and `FSYS_fload` call our portable `omk4_core_fsys_*` functions directly in C rather than bouncing through the hooked entry points.*

---

## 2. Complete `Config_*` & registry install-check subsystem (`src/hook/rep_config.{h,c}` — 7 detours + 1 superseded core)

Static analysis confirmed that `ADVAPI32!RegOpenKeyExA` (`0x004D000C`) and `ADVAPI32!RegCreateKeyExA` (`0x004D0000`) are called **only** by `CheckInstallPath`, `ValidateInstall`, and `Config_SaveToRegistry`, and that `DeobfuscateConfig` (`0x004ACFF0`) is called **only** by `ValidateInstall` and `Config_SaveToRegistry`. Replacing these 7 functions natively handles HKLM-first → HKCU-fallback and cleanly retires both the M5 registry IAT shim and `0x004ACFF0` without ever patching `0x004ACFF2`.

| # | Function | CD VA | Signature / ABI | Stolen Prologue | Shadow Calls (Arc / Ver) | Active Calls (Arc / Ver) | Status |
| ---: | --- | --- | --- | --- | ---: | ---: | --- |
| 12 | `CheckInstallPath` | `0x004AC9F0` | `int32_t __cdecl CheckInstallPath(void)` | 7b (`83 ec 08 8d 44 24 00`) | 1 / 1 | 0 / 0* | Shadow 0 diff, Active verified (via `ValidateInstall`) |
| 13 | `Config_RestoreGlobals` | `0x004ACA80` | `void __cdecl Config_RestoreGlobals(void)` | 5b (`a1 98 18 54 00`) | 38 / 38 | 38 / 38 | Shadow 0 diff, Active verified |
| 14 | `Config_SnapshotGlobals` | `0x004ACC00` | `void __cdecl Config_SnapshotGlobals(void)` | 5b (`a1 98 18 54 00`) | 1 / 1 | 0 / 0* | Shadow 0 diff, Active verified (via `RestoreGlobals`) |
| 15 | `ResetConfigToDefaults` | `0x004ACD30` | `void __cdecl ResetConfigToDefaults(void)` | 8b (`53 57 8b 15 94 26 4f 00`) | 1 / 1 | 0 / 0* | Shadow 0 diff, Active verified (via `ValidateInstall`) |
| 16 | `ComputeConfigHash` | `0x004ACFB0` | `int32_t __cdecl ComputeConfigHash(void)` | 8b (`53 56 57 bf 29 47 46 43`) | 0 / 0 (M7: 1) | 0 / 0 (M7: 1) | Shadow 0 diff (M7), Unit-tested |
| — | `DeobfuscateConfig` *(superseded, NEVER hooked)* | `0x004ACFF0` | `void omk4_core_deobfuscate_config(uint8_t[588])` | **NOT PATCHED** (`+2` loop target `0x004ACFF2`) | — | — | Superseded in C, Unit-tested |
| 17 | `ValidateInstall` | `0x004AD010` | `int32_t __cdecl ValidateInstall(void)` | 6b (`81 ec 18 04 00 00`) | 1 / 1 | 1 / 1 | Shadow 0 diff, Active verified |
| 18 | `Config_SaveToRegistry` | `0x004AD1B0` | `void __cdecl Config_SaveToRegistry(void)` | 8b (`83 ec 08 a1 e0 1e 54 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |

*\*Called internally inside our native C `ValidateInstall` / `Config_RestoreGlobals` in active mode.*

---

## 3. ESF audio decoding, CD-DA timer/MCI & DirectSound sound-bank dispatch (`src/hook/rep_audio.{h,c}` — 15 functions)

- **Relocated prologue support:** `omk4_patch_jump` (`src/hook/hook.c`) cleanly relocates a leading 5-byte relative `CALL` (`0xE8`) or `JMP` (`0xE9`) inside the trampoline, enabling `ESF_Open` (`0x004B0600`) and `Crt_rand` (`0x004C51A0`) to run cleanly in both shadow and active modes.
- **Exact CD IMA-ADPCM table:** embeds the CD binary's non-canonical 89-entry step table (`0x004F2520`, where `step[5] == 12`) and 16-entry index table (`0x004F24E0`).
- **Odd-sample ESF discovery:** live shadow verification caught that for odd-sample ADPCM ESF clips (`decoded_bytes % 4 == 2`, e.g., `88850`, `57642`, `34622`), `ESF_ReadData` reads `decoded_bytes >> 2` bytes into `dst + decoded_bytes - enc - 1`, so the final nibble consumes `dst[decoded_bytes - 1]` untouched from before the call.
- **CD-DA MCI compatibility:** all MCI calls route through the exe's IAT slot (`0x004D023C`), preserving transparent interception by `src/hook/mci_cue.c`.

| # | Function | CD VA | Signature / ABI | Stolen Prologue | Shadow Calls (Arc / Ver) | Active Calls (Arc / Ver) | Status |
| ---: | --- | --- | --- | --- | ---: | ---: | --- |
| 19 | `ESF_DecodeADPCM` | `0x004AC190` | `void __cdecl ESF_DecodeADPCM(const uint8_t *src, int16_t *dst, int32_t out_bytes, uint32_t *state)` | 7b (`83 ec 08 8b 44 24 10`) | 53 / 54 | 12 / 12 | Shadow 0 diff, Active verified |
| 20 | `CD_IsReady` | `0x004AC2B0` | `int32_t __cdecl CD_IsReady(void)` | 5b (`a1 80 18 54 00`) | 21 / 21 | 18 / 18 | Shadow 0 diff, Active verified |
| 21 | `Audio_TimerTick` | `0x004AC440` | `void __cdecl Audio_TimerTick(void)` | 5b (`a1 64 18 54 00`) | 1,200 / 1,750 | 1,200 / 1,750 | Shadow 0 diff, Active verified |
| 22 | `CD_Pause` | `0x004AC4B0` | `void __cdecl CD_Pause(void)` | 5b (`a1 7c 18 54 00`) | 0 / 0 | 0 / 0 | Active armed |
| 23 | `CD_Mute` | `0x004AC500` | `void __cdecl CD_Mute(void)` | 5b (`a1 84 18 54 00`) | 0 / 0 | 0 / 0 | Active armed |
| 24 | `Audio_TimerTeardown` | `0x004AC580` | `void __cdecl Audio_TimerTeardown(void)` | 5b (`a1 7c 18 54 00`) | 14 / 16 | 12 / 14 | Shadow 0 diff, Active verified |
| 25 | `Audio_TimerSet` | `0x004AC5E0` | `void __cdecl Audio_TimerSet(uint32_t track, int32_t start_s, int32_t end_s, uint32_t loop)` | 6b (`83 ec 18 53 56 57`) | 2 / 2 | 2 / 2 | Shadow 0 diff, Active verified |
| 26 | `ESF_Open` | `0x004B0600` | `uint32_t __cdecl ESF_Open(const char *path, uint32_t *bits, uint32_t *rate, uint32_t *stereo)` | 5b (`e8 6b 01 00 00`, `E8` reloc) | 289 / 317 | 289 / 317 | Shadow 0 diff, Active verified |
| 27 | `ESF_ReadData` | `0x004B06C0` | `void __cdecl ESF_ReadData(void *dst)` | 6b (`51 a1 78 8f 7a 00`) | 289 / 317 | 289 / 317 | Shadow 0 diff, Active verified |
| 28 | `ESF_Close` | `0x004B0770` | `void __cdecl ESF_Close(void)` | 5b (`a1 78 8f 7a 00`) | 578 / 634 | 289 / 317 | Shadow 0 diff, Active verified |
| 29 | `DSound_GetContext` | `0x004C24F0` | `void *__cdecl DSound_GetContext(void)` | 5b (`a1 90 ce f9 00`) | 3 / 3 | 3 / 3 | Shadow 0 diff, Active verified |
| 30 | `Audio_UpdateChannels` | `0x004C2500` | `void __cdecl Audio_UpdateChannels(void)` | 5b (`51 53 55 56 57`) | 1,200 / 1,750 | 1,200 / 1,750 | Shadow 0 diff, Active verified |
| 31 | `Audio_GetActiveVoiceMask` | `0x004C25E0` | `uint32_t __cdecl Audio_GetActiveVoiceMask(void)` | 5b (`56 33 c9 33 c0`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 32 | `Audio_AllocVoiceSlot` | `0x004C2610` | `int8_t __cdecl Audio_AllocVoiceSlot(void)` | 7b (`0f be 05 a4 ce f9 00`) | 19 / 28 | 0 / 0* | Shadow 0 diff, Active verified |
| 33 | `Audio_PlaySoundId` | `0x004C2670` | `int8_t __cdecl Audio_PlaySoundId(uint16_t id, uint8_t vol_l, uint8_t vol_r)` | 8b (`53 55 56 66 8b 74 24 10`) | 19 / 29 | 19 / 29 | Shadow 0 diff, Active verified |

---

## 4. Naked register-argument thunk infrastructure (`src/hook/reg_thunk.{h,c}`) & Core Math / PRNG / Timing / Engine / Fight-FSM replacements (`src/hook/rep_engine.{h,c}` + `replacements.c` — 33 functions)

`reg_thunk.{h,c}` provides MSVC x86 `__declspec(naked)` entry stubs (`OMK4_DEFINE_REG_THUNK` / `OMK4_DEFINE_REG_THUNK_POP`) capturing all 8 GPRs + `EFLAGS` into `struct omk4_reg_ctx`, paired with the naked `omk4_reg_call_trampoline` bridge (safe for both caller-cleanup `ret` and callee-cleanup `ret N`) and runtime prologue-byte verification (`omk4_install_detour_checked`). Seven hot combat-FSM/engine functions marked `[reg_thunk]` below run through this naked thunk infrastructure live in both shadow and active modes.

| # | Function (CD CSV name) | CD VA | Signature / ABI | Stolen Prologue | Shadow Calls (Arc / Ver) | Active Calls (Arc / Ver) | Status |
| ---: | --- | --- | --- | --- | ---: | ---: | --- |
| 34 | `FixedMul16` | `0x00404AF0` | `int32_t __cdecl FixedMul16(int32_t a, int32_t b)` | 9b (`8b 44 24 04 b9 10 00 00 00`) | 16,678 / 21,792 | 16,678 / 21,792 | Shadow 0 diff, Active verified |
| 35 | `ExtractBitsToVec3` | `0x00407C00` | `[reg_thunk]` VM regs `0x53FFEC/CC/F0` | 5b (`a1 ec ff 53 00`) | 11,700 / 14,970 | 11,700 / 14,970 | Shadow 0 diff, Active verified |
| 36 | `Trig_Cos_Fixed` (`RandSarMod0xFFFSub400`) | `0x0041F1F0` | VM regs `0x53FFF4 -> 0x53FFEC` | 5b (`a1 f4 ff 53 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 37 | `Trig_Sin_Fixed` (`RandSarMod0xFFF`) | `0x0041F230` | VM regs `0x53FFF4 -> 0x53FFEC` | 5b (`a1 f4 ff 53 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 38 | `NodeUnlink` | `0x0041F710` | `void __cdecl NodeUnlink(void *node)` | 9b (`8b 54 24 04 a1 bc 8a 52 00`) | 33 / 48 | 33 / 48 | Shadow 0 diff, Active verified |
| 39 | `OrListLoop` | `0x0041FCC0` | `void __cdecl OrListLoop(const uint32_t *pairs)` | 5b (`8b 44 24 04 56`) | 1 / 1 | 1 / 1 | Shadow 0 diff, Active verified |
| 40 | `ZeroTriple` | `0x00421C10` | `[reg_thunk]` clears `0x53FFEC/53FD68/53FD6C` | 7b (`33 c0 a3 ec ff 53 00`) | 1 / 1 | 1 / 1 | Shadow 0 diff, Active verified |
| 41 | `ClampP1HealthRun` (`ClampTwoToMax_004226a0`) | `0x00422690` | `[reg_thunk]` clamps `0x53865C` & `0x5382A8 <= 0x10000` | 5b (`a1 5c 86 53 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 42 | `ClampP2HealthRun` (`ClampTwoToMax_004226e0`) | `0x004226D0` | `[reg_thunk]` clamps `0x535EAC` & `0x53C2C8 <= 0x10000` | 5b (`a1 ac 5e 53 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 43 | `IdentityMatrix` | `0x00424B60` | `[reg_thunk]` writes Q16 3×3 identity to `r_c4 << 2` | 5b (`a1 c4 ff 53 00`) | 0 / 0 | 0 / 0 | Unit-tested, Active armed |
| 44 | `TripleSubVec3` | `0x004250E0` | `[reg_thunk]` `*(r_c4<<2) = *(r_c8<<2) - *(r_cc<<2)` | 6b (`8b 0d c8 ff 53 00`) | 756 / 956 | 756 / 956 | Shadow 0 diff, Active verified |
| 45 | `TripleAddVec3` | `0x00425120` | `[reg_thunk]` `*(r_c4<<2) = *(r_c8<<2) + *(r_cc<<2)` | 6b (`8b 0d c8 ff 53 00`) | 376 / 476 | 376 / 476 | Shadow 0 diff, Active verified |
| 46 | `FightFrameStep` | `0x0045C5B0` | `void __cdecl FightFrameStep(void)` | 5b (`b8 20 84 53 00`) | 1,184 / 1,734 | 1,184 / 1,734 | Shadow 0 diff, Active verified |
| 47 | `FixedDiv16` | `0x004AB230` | VM regs `0x53FFEC = (EC << 16) / F0` | 7b (`56 8b 35 f0 ff 53 00`) | 756 / 956 | 756 / 956 | Shadow 0 diff, Active verified |
| 48 | `IntDiv_Globals` | `0x004AB290` | VM regs `0x53FFEC = EC / F0` | 6b (`8b 0d f0 ff 53 00`) | 2 / 3 | 2 / 3 | Shadow 0 diff, Active verified |
| 49 | `FixedRecip32_Globals` | `0x004AB2B0` | VM regs `0x53FFEC = (1LL << 32) / EC` | 5b (`a1 ec ff 53 00`) | 8 / 8 | 8 / 8 | Shadow 0 diff, Active verified |
| 50 | `FpuSqrtMul` | `0x004AB2E0` | VM regs `0x53FFEC = sqrt_q16(0x53FFF4)` | 5b (`a1 f4 ff 53 00`) | 440 / 597 | 440 / 597 | Shadow 0 diff, Active verified |
| 51 | `Mat3x3VecMul6Bit` | `0x004B2A90` | `void __cdecl Mat3x3VecMul6Bit(const int32_t in[3], int32_t out[3])` | 5b (`8b 54 24 04 53`) | 123,697 / 154,539 | 123,697 / 154,539 | Shadow 0 diff, Active verified |
| 52 | `Mat3x3VecMul` | `0x004B2B30` | `void __cdecl Mat3x3VecMul(const int32_t in[3], int32_t out[3])` | 5b (`8b 54 24 04 53`) | 14,920 / 18,920 | 14,800 / 18,920 | Shadow 0 diff, Active verified |
| 53 | `BuildRotMatrix_OrderC` | `0x004B2BC0` | `void __cdecl BuildRotMatrix_OrderC(const int16_t ang[3], int16_t out[9])` | 5b (`8b 44 24 04 53`) | 1,956 / 2,710 | 1,956 / 2,710 | Shadow 0 diff, Active verified |
| 54 | `BuildRotMatrix_OrderA` | `0x004B2D00` | `void __cdecl BuildRotMatrix_OrderA(const int16_t ang[3], int16_t out[9])` | 5b (`51 8b 44 24 08`) | 41,650 / 48,835 | 41,650 / 48,835 | Shadow 0 diff, Active verified |
| 55 | `BuildRotMatrix_OrderB` | `0x004B2E40` | `void __cdecl BuildRotMatrix_OrderB(const int16_t ang[3], int16_t out[9])` | 5b (`51 8b 54 24 08`) | 10,584 / 13,440 | 10,584 / 13,440 | Shadow 0 diff, Active verified |
| 56 | `MatrixScale3x3Q12` | `0x004B2F90` | `void __cdecl MatrixScale3x3Q12(int16_t mat[9], const int32_t sc[3])` | 8b (`8b 44 24 04 8b 4c 24 08`) | 64 / 56 | 64 / 56 | Shadow 0 diff, Active verified |
| 57 | `MatrixTranspose3x3` | `0x004B3030` | `void __cdecl MatrixTranspose3x3(const int16_t src[9], int16_t dst[9])` | 8b (`8b 44 24 04 8b 4c 24 08`) | 13,542 / 16,918 | 13,443 / 16,918 | Shadow 0 diff, Active verified |
| 58 | `MatrixTransform3x3Q12` | `0x004B3080` | `void __cdecl MatrixTransform3x3Q12(const int16_t src[9], int16_t dst[9])` | 7b (`83 ec 14 8b 44 24 18`) | 52,986 / 63,255 | 52,986 / 63,255 | Shadow 0 diff, Active verified |
| 59 | `Min3_Globals` | `0x004B3270` | `int32_t __cdecl Min3_Globals(void)` | 5b (`a1 64 d8 7a 00`) | 337,742 / 389,692 | 335,095 / 389,692 | Shadow 0 diff, Active verified |
| 60 | `Max3_Globals` | `0x004B3290` | `int32_t __cdecl Max3_Globals(void)` | 5b (`a1 64 d8 7a 00`) | 475,111 / 557,801 | 473,824 / 557,148 | Shadow 0 diff, Active verified |
| 61 | `Renderer_GetMode` | `0x004B32B0` | `int32_t __cdecl Renderer_GetMode(void)` | 5b (`a1 24 2b 4f 00`) | 6,613 / 9,053 | 6,579 / 9,065 | Shadow 0 diff, Active verified |
| 62 | `Renderer_SetReqMode` (`Helper_GSM_PlayMusic`) | `0x004B3540` | `int32_t __cdecl Renderer_SetReqMode(int32_t mode)` | 7b (`8b 44 24 04 83 f8 01`) | 2 / 2 | 2 / 2 | Shadow 0 diff, Active verified |
| 63 | `Timer_Init` | `0x004C3180` | `void __cdecl Timer_Init(void)` | 5b (`a1 d0 ce f9 00`) | 1 / 1 | 1 / 1 | Shadow 0 diff, Active verified |
| 64 | `Timer_Shutdown` | `0x004C3200` | `void __cdecl Timer_Shutdown(void)` | 5b (`a1 d0 ce f9 00`) | 0 / 0 | 0 / 0 | Active armed |
| 65 | `QueryMicroTimer` | `0x004C3220` | `int32_t __cdecl QueryMicroTimer(void)` | 6b (`dd 05 d8 ce f9 00`) | 2,381 / 3,472 | 2,372 / 3,477 | Shadow 0 diff, Active verified |
| 66 | `Crt_rand` | `0x004C51A0` | `int32_t __cdecl Crt_rand(void)` | 5b (`e8 ab 40 00 00`, `E8` reloc) | 282 / 282 | 282 / 282 | Shadow 0 diff, Active verified |

---

## Verified CD `MK4.EXE` struct layouts & global addresses discovered in Phase 2

- **FSYS table (`0x007A8FC8`, 0x3000 bytes):** 1,024 entries × `{ uint32_t hash, uint32_t offset, uint32_t size }` sorted ascending by unsigned `hash`; 1-based handles `1..count` index `int32_t slots[1024]` at `0x007ABFC8` (`slots_base[fh]` at `0x007ABFC4`); count at `0x007AD3CC`; active archive `FILE*` at `0x007AD3C8`; normalized path scratch at `0x007ACFC8` (1,024 bytes).
- **Config blob (`0x00541890`, `588 = 0x24C` bytes):** `+0x000` checksum (seed `0x43464729`, `movsx` bytes `4..0x247` `<< (i % 23)`), `+0x004` launch count, `+0x008` globals-saved flag, `+0x00C..+0x0FB` 60-dword game table (`0x005384BC`), `+0x0FC..+0x143` 20 synced globals, `+0x144..+0x158` 21-byte block (`0x004F1F28`), `+0x15C..+0x18F` audio/video/difficulty options (`+0x17C` renderer mode default `4`), `+0x190..+0x1F7` 26 P1/P2 VK bindings (`0x004F2690`), `+0x1F8..+0x23F` 18 gamepad button bindings, `+0x240/+0x244` P1/P2 joystick indices (`-1` unassigned; scanned from `uint8_t[16]` at `0x007AE068`). Obfuscation XOR mask: `(uint8_t)(i * 0x7B)`.
- **Audio & CD-DA state:**
  - Sound bank at `0x00F8D990`: `2,200` (`0x898`) entries × 28 bytes `{ IDirectSoundBuffer *bufs[4], uint32_t size_bytes, int16_t next_buf, uint8_t flags /* bit0=loop, bit1=pending_unload */, uint8_t playing[4], uint8_t pad }`.
  - Voice table at `0x00F9CA48`: `16` entries × `{ int16_t sound_id, int16_t buf_idx }` with circular cursor `int8_t` at `0x00F9CEA4` and pause byte at `0x00F9CE9C`.
  - Volume/pan LUT at `0x00F83A28`: `101 × 101` × `{ int16_t ds_volume, int16_t ds_pan }`.
  - CD-DA MCI timer state at `0x00541860..0x00541884`: `{ mci_dev_id, track, start_sec, end_sec, loop_param, play_start_ms, pause_start_ms, playing, opened, muted }`.
- **Math / 3D / Fight-FSM globals:**
  - 4,096-entry Q12-in-high-16 sin/cos table at `0x007AE080` (`cos(a) = tbl[a & 0xFFF] >> 16`, `sin(a) = tbl[(a - 0x400) & 0xFFF] >> 16`); active Q12 3×3 matrix at `0x007AD870`.
  - 64-entry process/entity node pool (`0xE8` bytes/node) at `0x0053C2E8..0x0053FCE7` (`next` at `+0xE4`, active flag at `+0xD8`, head at `0x00528ABC`, count at `0x0053FDE4`).
  - P1/P2 health & run bars (16.16 fixed point, `0x10000 = 100%`): P1 health `0x0053865C`, P1 run `0x005382A8`, P2 health `0x00535EAC`, P2 run `0x0053C2C8`.
