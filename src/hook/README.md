# The hook DLL (Phase 2: M5–M7 + full subsystem replacements)

A 32-bit `dsound.dll` proxy: the CD build imports exactly one function from `dsound.dll` (`DirectSoundCreate`, see [binary notes](../../docs/binary-notes.md)), so a proxy of that name placed beside `MK4.EXE` is how our code gets loaded — the same arrangement as OpenOutwars' hook. The proxy never patches the exe file (the game hash-checks itself at audio init); all detours are in memory only.

**Status (Phase 2 verified live):** builds cleanly with MSVC x86 (`/W4 /WX`), **108/108 host-side checks pass**, loads live inside the unmodified 1998 CD `MK4.EXE` (`45791cdf…40f5`) under HKCU only (with the legacy `ADVAPI32` HKLM→HKCU IAT shim **retired by default in `OMK4_REPLACE=active`** and replaced natively by `Config_*`), records deterministic Arcade and 2P Versus observation traces ([traces.md](../../docs/traces.md)), and runs **66 active C replacements + 1 superseded core (`DeobfuscateConfig`)** ([replacements.md](../../docs/replacements.md)) with **0 mismatches** across >2.4 million live shadow calls and byte-identical M6 fight traces in active mode. Refuses detours cleanly inside GOG's `mk4.exe` (`ee349a25…`).

## What is here

| File | Role |
| --- | --- |
| `dsound_proxy.c` | The 12 dsound exports, forwarded to the real system DLL (loaded by absolute path from the system directory). `DllMain` arms the `WinMain` bootstrap for the CD build only; `DirectSoundCreate` has its real signature, logs first forwarding, and runs the gate idempotently when loaded dynamically; the other eleven are resolve-then-jump thunks (plus COM wrappers). |
| `hook.c` / `hook.h` | The log (`openmk4-hook.log` beside the host exe), the **SHA-256 gate**, the `WinMain` (`0x004C4050`) bootstrap, the legacy HKLM→HKCU fallback IAT shim (`RegOpenKeyExA` `0x004D000C` / `RegCreateKeyExA` `0x004D0000` — **retired by default in `OMK4_REPLACE=active`**; armed automatically in `shadow`/`off` modes or when `OMK4_REG_IAT_SHIM=1`), and the address-based detour installer (supporting leading 5-byte `0xE8`/`0xE9` relative displacement relocation and runtime prologue byte verification via `omk4_install_detour_checked`). |
| `mci_cue.c` / `mci_cue.h` | Optional read-only CUE/BIN CD-DA TOC provider (`mciSendCommandA` IAT `0x004D023C`), activated only when `OMK4_CD_CUE` points at the user's own `.cue` file beside its `.bin` tracks. |
| `trace.c` / `trace.h` | M6 deterministic input injection (`GetAsyncKeyState` IAT `0x004D01C0`) and per-frame fight-state observer (`GameLogicStep` `0x004B1BE0`), controlled by `OMK4_TRACE_OUT`, `OMK4_STOP_FRAME`, and `OMK4_INPUT_SCRIPT`; plus retail frame capture (`OMK4_SHOT_DIR` + `OMK4_SHOT_FRAMES`, e.g. `100-1200/10`) through `SetDIBitsToDevice` (GDI32 IAT `0x004D0030`, renderer 4) or the primary surface's `IDirectDrawSurface::Flip` (vtable +0x2C, renderers 2/5: primary `0x0058A718`/`0x0058A7CC`), written as BMPs named by frame; and `OMK4_CAM_OUT` (fight camera node position/rotation per logic step, packed index `0x00528A90`). |
| `replacements.c` / `replacements.h` | Phase 2 replacement coordinator, call/mismatch telemetry, `OMK4_REPLACE={active|shadow|off}` mode parser, `OMK4_REG_IAT_SHIM` policy, and `Renderer_GetMode` (`0x004B32B0`). |
| `reg_thunk.c` / `reg_thunk.h` | MSVC x86 `__declspec(naked)` register-argument (`__usercall` / `__fastcall`) thunk infrastructure: `struct omk4_reg_ctx`, `OMK4_DEFINE_REG_THUNK` / `OMK4_DEFINE_REG_THUNK_POP` entry macros, `omk4_reg_call_trampoline` shadow/forwarding bridge, and prologue verification helpers. |
| `rep_fsys.c` / `rep_fsys.h` | Complete 11-function `FSYS_*` archive & file I/O subsystem (`0x004B1260..0x004B171A`) using clean Win32 read-only file I/O (`CreateFileA`/`ReadFile`, zero MK4 CRT `FILE*` dependency). |
| `rep_config.c` / `rep_config.h` | Complete `Config_*` & registry install-check subsystem (`0x004AC9F0..0x004AD239`, 7 detours + portable `DeobfuscateConfig` core superseding `0x004ACFF0` without patching its `+2` loop target). Natively implements HKLM-first with HKCU fallback, retiring the M5 registry IAT shim in active mode. |
| `rep_audio.c` / `rep_audio.h` | 15 ESF audio decoding, MCI CD-DA loop/dispatch, and DirectSound 16-voice / 2,200-entry sound-bank replacements (`0x004AC190..0x004C2670`). |
| `rep_engine.c` / `rep_engine.h` | 32 core math, 3D Q12 matrix/trig, PRNG (`Crt_rand`), microsecond QPC timer, renderer mode, and naked-thunked fight-state-machine/engine replacements (`0x00404AF0..0x004C51A0`). |
| `sha256.c` / `sha256.h` | A compact FIPS 180-4 SHA-256 for the gate. |
| `dsound.def` | Export table mirroring the real `dsound.dll` (names and ordinals from `dumpbin /exports`). |
| `test_harness.c` | Host-side checks (**108/108 checks**, no running game required). |
| `build.bat` | Builds with **MSVC x86** (Visual Studio, found via `vswhere`). Output: `build/hook/` (gitignored). |

## All 66 active detours (+ 1 superseded core)

Full signatures, stolen prologue bytes, and live shadow/active verification tables live in [docs/replacements.md](../../docs/replacements.md).

- **FSYS archive & file I/O (11 — `rep_fsys.c`):** `FSYS_Init` (`0x004B1260`), `FSYS_Shutdown` (`0x004B1350`), `FSYS_fopen` (`0x004B1370`), `FSYS_NormalizePath` (`0x004B1430`), `FSYS_HashName` (`0x004B14C0`), `FSYS_fclose` (`0x004B1500`), `FSYS_fread` (`0x004B1520`), `FSYS_fseek` (`0x004B15E0`), `FSYS_ftell` (`0x004B1670`), `FSYS_fsize` (`0x004B1690`), `FSYS_fload` (`0x004B16D0`).
- **Config & registry install check (7 detours + 1 superseded — `rep_config.c`):** `CheckInstallPath` (`0x004AC9F0`), `Config_RestoreGlobals` (`0x004ACA80`), `Config_SnapshotGlobals` (`0x004ACC00`), `ResetConfigToDefaults` (`0x004ACD30`), `ComputeConfigHash` (`0x004ACFB0`), `ValidateInstall` (`0x004AD010`), `Config_SaveToRegistry` (`0x004AD1B0`), plus portable `DeobfuscateConfig` core superseding `0x004ACFF0` (never patched due to `+2` loop target `0x004ACFF2`).
- **ESF audio, CD-DA timer & DirectSound sound bank (15 — `rep_audio.c`):** `ESF_DecodeADPCM` (`0x004AC190`), `CD_IsReady` (`0x004AC2B0`), `Audio_TimerTick` (`0x004AC440`), `CD_Pause` (`0x004AC4B0`), `CD_Mute` (`0x004AC500`), `Audio_TimerTeardown` (`0x004AC580`), `Audio_TimerSet` (`0x004AC5E0`), `ESF_Open` (`0x004B0600`, `E8` reloc), `ESF_ReadData` (`0x004B06C0`), `ESF_Close` (`0x004B0770`), `DSound_GetContext` (`0x004C24F0`), `Audio_UpdateChannels` (`0x004C2500`), `Audio_GetActiveVoiceMask` (`0x004C25E0`), `Audio_AllocVoiceSlot` (`0x004C2610`), `Audio_PlaySoundId` (`0x004C2670`).
- **Naked register-argument thunked combat/engine (7 — `rep_engine.c` + `reg_thunk.c`):** `ExtractBitsToVec3` (`0x00407C00`), `ZeroTriple` (`0x00421C10`), `ClampP1HealthRun` (`0x00422690`), `ClampP2HealthRun` (`0x004226D0`), `IdentityMatrix` (`0x00424B60`), `TripleSubVec3` (`0x004250E0`), `TripleAddVec3` (`0x00425120`).
- **Core math, 3D Q12 matrix/trig, PRNG, timing, fight-FSM & renderer (26 — `rep_engine.c` + `replacements.c`):** `FixedMul16` (`0x00404AF0`), `Trig_Cos_Fixed` (`0x0041F1F0`), `Trig_Sin_Fixed` (`0x0041F230`), `NodeUnlink` (`0x0041F710`), `OrListLoop` (`0x0041FCC0`), `FightFrameStep` (`0x0045C5B0`), `FixedDiv16` (`0x004AB230`), `IntDiv_Globals` (`0x004AB290`), `FixedRecip32_Globals` (`0x004AB2B0`), `FpuSqrtMul` (`0x004AB2E0`), `Mat3x3VecMul6Bit` (`0x004B2A90`), `Mat3x3VecMul` (`0x004B2B30`), `BuildRotMatrix_OrderC` (`0x004B2BC0`), `BuildRotMatrix_OrderA` (`0x004B2D00`), `BuildRotMatrix_OrderB` (`0x004B2E40`), `MatrixScale3x3Q12` (`0x004B2F90`), `MatrixTranspose3x3` (`0x004B3030`), `MatrixTransform3x3Q12` (`0x004B3080`), `Min3_Globals` (`0x004B3270`), `Max3_Globals` (`0x004B3290`), `Renderer_GetMode` (`0x004B32B0`), `Renderer_SetReqMode` (`0x004B3540`), `Timer_Init` (`0x004C3180`), `Timer_Shutdown` (`0x004C3200`), `QueryMicroTimer` (`0x004C3220`), `Crt_rand` (`0x004C51A0`, `E8` reloc).

## The gate and registry policy

`DllMain` checks only in-memory PE headers (entry RVA `0xC56D0`, `SizeOfImage` `0xBA0000`, `WinMain` prologue `55 8B EC 6A FF`) to place a bootstrap trampoline at `WinMain` (`0x004C4050`). Once `WinMain` starts (outside the loader lock, before `ValidateInstall`), or on first `DirectSoundCreate` when loaded dynamically, the hook hashes the host executable on disk and compares it with the CD build's SHA-256 (`45791cdf…40f5`, `data/known-files.json`). Only an exact match installs detours; anything else (including GOG's `mk4.exe`) gets a clean forwarding proxy and a refusal in the log.

In `OMK4_REPLACE=active` (the default), our C replacements of `CheckInstallPath`, `ValidateInstall`, and `Config_SaveToRegistry` natively check `HKLM` first and fall back to `HKCU`, so the legacy `ADVAPI32` HKLM→HKCU IAT shim (`RegOpenKeyExA` / `RegCreateKeyExA`) is **retired (not installed)**. Set `OMK4_REG_IAT_SHIM=1` to force the legacy IAT shim if needed; in `OMK4_REPLACE=shadow` and `OMK4_REPLACE=off` modes it is enabled automatically so the original trampolines can run under HKCU.

## Detours and register-argument thunks

`omk4_install_detour(csv_va, name, replacement, stolen_len)` patches a 5-byte relative jump at the function's CSV address (rebased on the host's load address), copying `stolen_len` whole instructions (≥5, audited against CD disassembly for zero stolen internal branch targets) into an executable trampoline, relocating a leading 5-byte `0xE8`/`0xE9` relative branch when present.

For functions that pass or return arguments in x86 registers or interface with hand-written combat-FSM assembly, `reg_thunk.{h,c}` provides `OMK4_DEFINE_REG_THUNK` / `OMK4_DEFINE_REG_THUNK_POP` naked stubs plus `omk4_reg_call_trampoline` so C replacements can inspect/modify all GPRs + stack args and shadow-verify against the original trampoline while preserving every callee-saved register and flag.

## Build and test

```bat
src\hook\build.bat          :: build only
src\hook\build.bat test     :: build + run test_harness.exe (108/108 checks)
```

The harness checks: SHA-256 FIPS vectors; real CD `MK4.EXE` gate match and non-CD refusal; proxy `DirectSoundCreate` forwarding; raw jump patcher (`mov eax, 41; ret` and leading `E8` relative `CALL` relocation); naked register-argument thunk + shadow trampoline marshaling; registry filter, HKLM→HKCU IAT shim retirement & `OMK4_REG_IAT_SHIM=1` override, CUE/BIN TOC parser, and input-script parser; and portable C cores for all 66 active Phase 2 replacements (+ superseded `DeobfuscateConfig`) across FSYS, Config, ESF/Audio/CD-DA, Math/Matrix/Trig, PRNG, Timer, and Fight-FSM helpers.
