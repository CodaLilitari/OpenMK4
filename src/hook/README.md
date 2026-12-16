# The hook DLL (M5)

A 32-bit `dsound.dll` proxy: the CD build imports exactly one function from `dsound.dll` (`DirectSoundCreate`, see [binary notes](../../docs/binary-notes.md)), so a proxy of that name placed beside `MK4.EXE` is how our code gets loaded — the same arrangement as OpenOutwars' hook. The proxy never patches the exe file (the game hash-checks itself at audio init); all detours are in memory only.

**Status (M5, build side):** builds and host-tests pass; the live check inside the running game waits on M4 (the install gate needs one HKLM value only Andrei can approve — [running-the-original.md](../../docs/running-the-original.md)).

## What is here

| File | Role |
| --- | --- |
| `dsound_proxy.c` | The 12 dsound exports, forwarded to the real system DLL (loaded by absolute path from the system directory). `DirectSoundCreate` has its real signature and runs the gate + detour install on first call; the other eleven are resolve-then-jump thunks that need no signature knowledge. |
| `hook.c` / `hook.h` | The log (`openmk4-hook.log` beside the host exe), the **SHA-256 gate**, and the detour installer. |
| `sha256.c` / `sha256.h` | A compact FIPS 180-4 SHA-256 for the gate. |
| `dsound.def` | Export table mirroring the real `dsound.dll` (names and ordinals from `dumpbin /exports`). |
| `test_harness.c` | Host-side checks that need no running game (below). |
| `build.bat` | Builds with **MSVC x86** (Visual Studio, found via `vswhere`). Output: `build/hook/` (gitignored). |

## The gate

On first `DirectSoundCreate`, the hook hashes the host executable and compares it with the CD build's SHA-256 (`45791cdf…40f5`, `data/known-files.json`). Only an exact match installs detours; anything else gets a clean forwarding proxy and a refusal in the log. The `GOG` build will get its own gate entry when it becomes a target — it is refused today, deliberately.

## Detours

`omk4_install_detour(csv_va, name, replacement, stolen_len)` patches a 5-byte relative jump at the function's CSV address (rebased on the host's load address), copying `stolen_len` whole instructions (≥5, verified against the disassembly) into a trampoline that reaches the original. The detour table in `hook.c` is **empty in M5** by design: M6 adds observation hooks, M7 the first replacements. Functions that take arguments in registers (rasterizer, fight state machine) will need assembly thunks, per AGENTS.md — none are hooked yet.

## Build and test

```bat
src\hook\build.bat          :: build only
src\hook\build.bat test     :: build + run test_harness.exe
```

The harness checks: SHA-256 against the FIPS vectors; the real CD `MK4.EXE` (read-only, from the install folder) against the gate constant; the gate and the gated installer refusing inside a non-CD host; the proxy loading and forwarding `DirectSoundCreate` to a real DirectSound object; and the raw jump patcher detouring a local `mov eax, 41; ret` stub (41 → 42 through the trampoline). What it cannot check until M4: the proxy loading inside the actual game, and any detour against the real binary.
