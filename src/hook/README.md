# The hook DLL (M5–M7)

A 32-bit `dsound.dll` proxy: the CD build imports exactly one function from `dsound.dll` (`DirectSoundCreate`, see [binary notes](../../docs/binary-notes.md)), so a proxy of that name placed beside `MK4.EXE` is how our code gets loaded — the same arrangement as OpenOutwars' hook. The proxy never patches the exe file (the game hash-checks itself at audio init); all detours are in memory only.

**Status (M4–M7 verified live):** builds cleanly with MSVC x86 (`/W4 /WX`), **35 host-side checks pass**, loads live inside the unmodified 1998 CD `MK4.EXE` (`45791cdf…40f5`) under HKCU only, records deterministic Arcade and 2P Versus observation traces ([traces.md](../../docs/traces.md)), and runs **6 active C replacements** ([replacements.md](../../docs/replacements.md)) with zero mismatches in shadow mode and byte-identical fight traces in active mode. Refuses detours cleanly inside GOG's `mk4.exe` (`ee349a25…`).

## What is here

| File | Role |
| --- | --- |
| `dsound_proxy.c` | The 12 dsound exports, forwarded to the real system DLL (loaded by absolute path from the system directory). `DllMain` arms the `WinMain` bootstrap for the CD build only; `DirectSoundCreate` has its real signature, logs first forwarding, and runs the gate idempotently when loaded dynamically; the other eleven are resolve-then-jump thunks (plus COM wrappers). |
| `hook.c` / `hook.h` | The log (`openmk4-hook.log` beside the host exe), the **SHA-256 gate**, the `WinMain` (`0x004C4050`) bootstrap, the transparent HKLM→HKCU fallback IAT shim (`RegOpenKeyExA` `0x004D000C` / `RegCreateKeyExA` `0x004D0000` for `Software\GT Interactive\Mortal Kombat 4*` only), and the address-based detour installer. |
| `mci_cue.c` / `mci_cue.h` | Optional read-only CUE/BIN CD-DA TOC provider (`mciSendCommandA` IAT `0x004D023C`), activated only when `OMK4_CD_CUE` points at the user's own `.cue` file beside its `.bin` tracks. |
| `trace.c` / `trace.h` | M6 deterministic input injection (`GetAsyncKeyState` IAT `0x004D01C0`) and per-frame fight-state observer (`GameLogicStep` `0x004B1BE0`), controlled by `OMK4_TRACE_OUT`, `OMK4_TRACE_STOP`, and `OMK4_INPUT_SCRIPT`. |
| `replacements.c` / `replacements.h` | M7 first 6 portable C replacements (`ComputeConfigHash`, `FSYS_NormalizePath`, `FSYS_HashName`, `FSYS_fclose`, `FSYS_ftell`, `Renderer_GetMode`) with `OMK4_REPLACE={active|shadow|off}` verification. |
| `sha256.c` / `sha256.h` | A compact FIPS 180-4 SHA-256 for the gate. |
| `dsound.def` | Export table mirroring the real `dsound.dll` (names and ordinals from `dumpbin /exports`). |
| `test_harness.c` | Host-side checks (35 checks, no running game required). |
| `build.bat` | Builds with **MSVC x86** (Visual Studio, found via `vswhere`). Output: `build/hook/` (gitignored). |

## The gate

`DllMain` checks only in-memory PE headers (entry RVA `0xC56D0`, `SizeOfImage` `0xBA0000`, `WinMain` prologue `55 8B EC 6A FF`) to place a bootstrap trampoline at `WinMain` (`0x004C4050`). Once `WinMain` starts (outside the loader lock, before `ValidateInstall`), or on first `DirectSoundCreate` when loaded dynamically, the hook hashes the host executable on disk and compares it with the CD build's SHA-256 (`45791cdf…40f5`, `data/known-files.json`). Only an exact match installs the IAT shims and detours; anything else (including GOG's `mk4.exe`) gets a clean forwarding proxy and a refusal in the log.

## Detours

`omk4_install_detour(csv_va, name, replacement, stolen_len)` patches a 5-byte relative jump at the function's CSV address (rebased on the host's load address), copying `stolen_len` whole instructions (≥5, verified against the disassembly) into a trampoline that reaches the original. M6 hooks `GameLogicStep` (`0x004B1BE0`) and `GetAsyncKeyState` (`0x004D01C0`) when tracing is enabled; M7 installs 6 verified C replacements (`OMK4_REPLACE=active|shadow|off`, see [docs/replacements.md](../../docs/replacements.md)). Functions that take arguments in registers (rasterizer, fight state machine) will need assembly thunks, per AGENTS.md — none are hooked yet.

## Build and test

```bat
src\hook\build.bat          :: build only
src\hook\build.bat test     :: build + run test_harness.exe
```

The harness checks: SHA-256 against the FIPS vectors; the real CD `MK4.EXE` (read-only, from the install folder) against the gate constant; the gate and the gated installer refusing inside a non-CD host; the proxy loading and forwarding `DirectSoundCreate` to a real DirectSound object; the raw jump patcher detouring a local `mov eax, 41; ret` stub (41 → 42 through the trampoline); CUE/BIN parser and input-script parser edge cases; and all 6 M7 portable C cores.
