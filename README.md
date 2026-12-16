# OpenMK4

OpenMK4 is a clean-room reverse-engineering and reimplementation project for **Mortal Kombat 4** on the PC (Eurocom and Midway, 1998), built in the spirit of [OpenJKDF2](https://github.com/shinyquagsire23/OpenJKDF2) and [OpenOutwars](https://github.com/CodaLilitari/OpenOutwars).

**Can I play it yet?** **Yes.** All four phases (Phases 0–4) are implemented and verified as of 16 December 2026:
- **Standalone 64-bit C11 engine (`openmk4`)**: runs natively on **Linux x86_64** and **Windows x86_64** with SDL3, OpenGL 3.3 Core, Classic 4:3 (320×240 software / 640×480 Glide + scanlines) and Enhanced 16:9 widescreen rendering, 64-bit FNV-1a hash custom texture packs, rebindable keyboard/mouse/gamepad controls, 32-voice ESF/ECM/CD-DA audio mixing (loose `.wav`/`.ogg` or direct Red Book `.cue`/`.bin`), deterministic 64-bit simulation with trace dump/replay, and controller-only UDP rollback netcode + relay.
- **Phase 2 Hook-and-Replace (`src/hook/dsound.dll`)**: **66 active C detours** (plus superseded `DeobfuscateConfig` core) running inside the unmodified 1998 CD `MK4.EXE` (SHA-256 `45791cdf…40f5`), retiring the legacy `ADVAPI32` HKLM→HKCU IAT shim in active mode, passing **105/105** `test_harness.exe` unit checks and matching both M6 Arcade (`bf5ff831…`) and 2P Versus (`08ed60cb…`) live fight traces byte-for-byte in shadow and active modes ([replacements](docs/replacements.md)).

[Game plan](docs/game-plan.md) · [Developer handoff](docs/handoff.md) · [Binary notes](docs/binary-notes.md) · [File formats](docs/file-formats.md) · [Traces](docs/traces.md) · [Replacements](docs/replacements.md) · [Rules for contributors](AGENTS.md)

## Screenshots

All standalone screenshots below were rendered directly from the user's own 1998 CD `FILESYS.DAT` by `openmk4` (zero hardcoded placeholder art):

| Title & Main Menu | Character Select (15+3 Fighters) |
| --- | --- |
| ![OpenMK4 Title and Main Menu](docs/screenshots/openmk4-title.png) | ![OpenMK4 Character Select](docs/screenshots/openmk4-char-select.png) |

| Enhanced 16:9 Widescreen (The Tomb) | Classic 4:3 Glide + Scanlines (The Prison) |
| --- | --- |
| ![OpenMK4 Enhanced 16:9 Fight in The Tomb](docs/screenshots/openmk4-fight-enhanced-16x9.png) | ![OpenMK4 Classic 4:3 Fight in The Prison](docs/screenshots/openmk4-fight-classic-4x3.png) |

| Hash-Based HD Texture Pack Override | Live 2-Process UDP Rollback Netplay (Zero Desync) |
| --- | --- |
| ![OpenMK4 Live 512x512 HD Texture Pack Override](docs/screenshots/openmk4-texture-pack.png) | ![OpenMK4 Two-Process UDP Rollback Netplay](docs/screenshots/openmk4-netplay-rollback.png) |

<details>
<summary>Phase 2 live hook-and-replace inside unmodified 1998 CD MK4.EXE</summary>

![Mortal Kombat 4 (1998 CD build) running Kai vs Scorpion under OpenMK4's hook DLL](docs/screenshots/arcade-fight-cd.png)

*Unmodified 1998 CD `MK4.EXE` running under HKCU via `src/hook/` (`dsound.dll`), with deterministic trace capture and 66 active C replacements verified byte-identical against M6 Arcade and 2P Versus traces.*

</details>

## Building & Running

OpenMK4 uses an out-of-tree C11 CMake build (`-Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Werror`).

### Linux (x86_64, GCC or Clang)

Requires CMake 3.16+, Ninja (or Make), GCC or Clang, SDL3 (`sdl3`), OpenGL 3.3 drivers, and optionally `libvorbisfile` (for GOG `.ogg` music tracks).

```bash
cmake -S . -B /tmp/openmk4-build-linux -G Ninja
cmake --build /tmp/openmk4-build-linux
ctest --test-dir /tmp/openmk4-build-linux --output-on-failure
```

Run `openmk4` pointing at your own MK4 CD install or GOG directory:

```bash
/tmp/openmk4-build-linux/src/game/openmk4 --data-dir /path/to/mk4/install
```

### Windows (x86_64, MinGW-w64 cross-compile)

Core, deterministic simulation, and rollback netcode targets build with zero external dependencies; pass an SDL3 MinGW dev archive (`-DOMK4_SDL3_PREFIX=...`) or explicit SDL3 include directory + `SDL3.dll` to build the full standalone `openmk4.exe`:

```bash
cmake -S . -B /tmp/openmk4-build-win64 -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
      -DOMK4_SDL3_PREFIX=/path/to/SDL3-devel-mingw
cmake --build /tmp/openmk4-build-win64
```

`SDL3.dll` is automatically copied beside `openmk4.exe` when resolved via `OMK4_SDL3_PREFIX` or `OMK4_SDL3_DLL`.

### Common CLI Flags

- **Assets & Config**: `--data-dir <dir>` (or `OPENMK4_DATA_DIR`), `--cd-cue <path>`, `--config <path>`, `--override-dir <dir>`
- **Video & Texture Packs**: `--classic` (320×240 4:3), `--glide` (640×480 4:3), `--enhanced` (native 16:9 widescreen), `--width <W> --height <H>`, `--fullscreen`, `--scanlines`, `--no-vsync`, `--dump-textures <dir>`, `--texture-pack <dir>`
- **Determinism & Traces**: `--replay-trace <path>`, `--dump-trace <path>`, `--headless`, `--headless-frames <N>`, `--screenshot <path.png>`, `--seed <hex|dec>`, `--start-screen <boot|attract|menu|select|fight|options|theater>`, `--start-fight`, `--p1 <0..17> --p2 <0..17> --stage <0..11>`
- **Rollback Netplay**: `--net-host <port>`, `--net-join <host:port>`, `--net-relay <host:port>`, `--net-room <code32>`, `--net-delay <0..6>`, `--net-rollback <1..12>`

### Phase 2 Hook DLL (32-bit Windows, MSVC)

```bat
src\hook\build.bat test
```

Builds `dsound.dll` + `test_harness.exe` under MSVC x86 `/W4 /WX` and runs all 105 unit checks. See [src/hook/README.md](src/hook/README.md) and [docs/replacements.md](docs/replacements.md).

## Architecture Overview

| Module | Target | Responsibility |
| --- | --- | --- |
| `src/core/` | `omk4_core` | Portable C11 decoders: `FILESYS.DAT` + loose overrides (`omk4_fsys`), ESF + CD 89-entry IMA-ADPCM (`omk4_esf`), ECM 15fps EDL+MPC video & audio (`omk4_ecm`), `.TGA`/`.GEO`/`.AP0`+`.AP1` + 18-fighter/12-stage/UI manifests (`omk4_assets`), `openmk4.cfg` (`omk4_config`), Red Book `.cue`/`.bin` + `.wav`/`.ogg` streaming (`omk4_cdmusic`) |
| `src/platform/` | `omk4_platform` | SDL3 window + GL 3.3 context + 60 Hz pacer (`omk4_platform`), keyboard/mouse/gamepad + rebinding + trace/rollback input override (`omk4_input`), 32-voice ESF/ECM/CD-DA audio mixer + headless fallback (`omk4_audio`) |
| `src/render/` | `omk4_render` | Dynamic GL 3.3 loader (`omk4_gl`), pure-C11 PNG/PPM codec (`omk4_png`), 3D `.GEO` + 2D HUD/ECM renderer with Classic/Glide/Enhanced modes & 64-bit hash texture packs (`omk4_renderer`) |
| `src/net/` | `omk4_net` | Controller-only UDP rollback netcode (0–6f delay, up to 12f rollback, snapshot re-sim, checksum desync detection) + lightweight UDP relay/lobby |
| `src/game/` | `omk4_sim`, `omk4_game`, `openmk4` | Pure deterministic 16.16 fixed-point MK4 fight state machine (`omk4_sim`, `omk4_moves`, `omk4_trace`), full menus/select/tower/theater/3D combat presentation (`omk4_game`), CLI entry (`src/main.c`) |
| `src/hook/` | `dsound.dll` | 32-bit Phase 2 hook-and-replace proxy DLL with 66 active C detours, shadow/active verification, and deterministic trace capture for unmodified 1998 CD `MK4.EXE` |

## Why another MK4 project

Two good projects already exist, and we learn from both ([prior art](docs/game-plan.md#prior-art)):

- [nathan-casabieille/mk4decomp](https://github.com/nathan-casabieille/mk4decomp) is a **matching decompilation**: its C, built with the original compiler, rebuilds `MK4.EXE` byte for byte.
- The `amiga` branch of [mariuszk911/mk4decomp](https://github.com/mariuszk911/mk4decomp/tree/amiga) runs the game on AmigaOS and on Linux through SDL2 while keeping the original 32-bit memory layout rebuilt from `MK4.EXE`.

OpenMK4 follows the OpenJKDF2 path: verify C replacements piece by piece inside the original executable, then leave the 1998 binary behind in favor of a **clean-room 64-bit engine with its own typed data structures** that reads your own game files at runtime, runs natively on Linux and Windows, and supports widescreen, HD texture packs, rebindable controls, and rollback netplay.

## Bring your own copy

This repository contains code, documentation, screenshots, and file hashes only: **no executables, DLLs, data files (`FILESYS.DAT`, `*.ECM`), audio, music, movies, or extracted assets**. You need your own copy of Mortal Kombat 4 for the PC: the 1998 CD or the [GOG release](https://www.gog.com/game/mortal_kombat_4).

## Credits & Attribution

- **Andrei Kiralv**: project lead
- **Red** (Claude, by Anthropic): game plan, prior-art survey, repository setup and documentation
- **Muse Code** (muse-wonder-full-1.0, by Meta): Phase 0 survey (CD/GOG unpacking and hashes, `data/known-files.json`, [binary notes](docs/binary-notes.md), `tools/mk4_inspect.py`); Phase 1–2 M1–M3 and M5 scaffold — CD-build disassembly, [symbol map](symbols/mk4_cd.csv) via `tools/mk4_symmap.py`, `tools/fsys.py` + ECM readers, [file formats](docs/file-formats.md), install-check analysis, initial `dsound.dll` proxy scaffold
- **Vespera** (Antigravity, Google DeepMind): Phase 1–2 M4–M7 completion (`WinMain` SHA-256 gate, HKLM→HKCU fallback shim, read-only CUE/BIN MCI TOC provider, live CD & GOG verification, deterministic Arcade & 2P Versus fight traces, and Phase 2 66-detour C subsystem replacements across FSYS, Config/Registry, ESF/CD-DA audio, naked register-argument thunks, and math/PRNG/timing/fight-FSM); Phase 3–4 clean-room 64-bit C11 standalone engine (`omk4_core`, `omk4_platform`, `omk4_render`, `omk4_net`, `omk4_sim`, `omk4_game`, `openmk4`, multi-toolchain Linux/Win64 CMake build, CTest suites, and live visual verification)

Research & architectural references (see [NOTICE](NOTICE)):
- **mk4decomp** (Nathan Casabieille, MIT License): symbol names/sizes and format/layout/FSM research notes consulted while independently verifying the 1998 US CD build; no `mk4decomp` code is included.
- **katana-recomp** (OpenMKGold, Apache License 2.0): controller-only deterministic UDP rollback netcode design pattern.

## License

[Apache License 2.0](LICENSE) with the [AI Attribution Addendum](LICENSE-ADDENDUM.md). Redistributions, modified or not, must keep the credits in [NOTICE](NOTICE), including those for the project's AI collaborators.

Mortal Kombat is a trademark of Warner Bros. Entertainment Inc. This project is not affiliated with or endorsed by Warner Bros., NetherRealm Studios, Midway, Eurocom or GOG, and it contains no game data.
