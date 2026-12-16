# The hook DLL (M5)

A 32-bit `dsound.dll` proxy: the CD build imports exactly one function from `dsound.dll` (`DirectSoundCreate`, see [binary notes](../../docs/binary-notes.md)), so a proxy of that name placed beside `MK4.EXE` is how our code gets loaded — the same arrangement as OpenOutwars' hook. The proxy never patches the exe file (the game hash-checks itself at audio init); all detours are in memory only.

**Status (M4 + M5 verified live):** builds with MSVC x86, 22 host-side checks pass, and the proxy loads and runs live inside the unmodified 1998 CD `MK4.EXE` (`45791cdf…40f5`) with `DirectSoundCreate` forwarding cleanly (`HRESULT 0x00000000`) and refusing detours inside GOG's `mk4.exe` (`ee349a25…`).

## What is here

| File | Role |
| --- | --- |
| `dsound_proxy.c` | The 12 dsound exports, forwarded to the real system DLL (loaded by absolute path from the system directory). `DllMain` arms the `WinMain` bootstrap for the CD build only; `DirectSoundCreate` has its real signature, logs first forwarding, and runs the gate idempotently when loaded dynamically; the other eleven are resolve-then-jump thunks (plus COM wrappers). |
| `hook.c` / `hook.h` | The log (`openmk4-hook.log` beside the host exe), the **SHA-256 gate**, the `WinMain` (`0x004C4050`) bootstrap, the transparent HKLM→HKCU fallback IAT shim (`RegOpenKeyExA` `0x004D000C` / `RegCreateKeyExA` `0x004D0000` for `Software\GT Interactive\Mortal Kombat 4*` only), and the address-based detour installer. |
| `mci_cue.c` / `mci_cue.h` | Optional read-only CUE/BIN CD-DA TOC provider (`mciSendCommandA` IAT `0x004D023C`), activated only when `OMK4_CD_CUE` points at the user's own `.cue` file beside its `.bin` tracks. |
| `sha256.c` / `sha256.h` | A compact FIPS 180-4 SHA-256 for the gate. |
| `dsound.def` | Export table mirroring the real `dsound.dll` (names and ordinals from `dumpbin /exports`). |
| `test_harness.c` | Host-side checks (22 checks, no running game required). |
| `build.bat` | Builds with **MSVC x86** (Visual Studio, found via `vswhere`). Output: `build/hook/` (gitignored). |

## The gate

`DllMain` checks only in-memory PE headers (entry RVA `0xC56D0`, `SizeOfImage` `0xBA0000`, `WinMain` prologue `55 8B EC 6A FF`) to place a bootstrap trampoline at `WinMain` (`0x004C4050`). Once `WinMain` starts (outside the loader lock, before `ValidateInstall`), or on first `DirectSoundCreate` when loaded dynamically, the hook hashes the host executable on disk and compares it with the CD build's SHA-256 (`45791cdf…40f5`, `data/known-files.json`). Only an exact match installs the IAT shims and detours; anything else (including GOG's `mk4.exe`) gets a clean forwarding proxy and a refusal in the log.

## Detours

`omk4_install_detour(csv_va, name, replacement, stolen_len)` patches a 5-byte relative jump at the function's CSV address (rebased on the host's load address), copying `stolen_len` whole instructions (≥5, verified against the disassembly) into a trampoline that reaches the original. The detour table in `hook.c` is **empty in M5** by design: M6 adds observation hooks, M7 the first replacements. Functions that take arguments in registers (rasterizer, fight state machine) will need assembly thunks, per AGENTS.md — none are hooked yet.

## Build and test

```bat
src\hook\build.bat          :: build only
src\hook\build.bat test     :: build + run test_harness.exe
```

The harness checks: SHA-256 against the FIPS vectors; the real CD `MK4.EXE` (read-only, from the install folder) against the gate constant; the gate and the gated installer refusing inside a non-CD host; the proxy loading and forwarding `DirectSoundCreate` to a real DirectSound object; and the raw jump patcher detouring a local `mov eax, 41; ret` stub (41 → 42 through the trampoline). What it cannot check until M4: the proxy loading inside the actual game, and any detour against the real binary.
