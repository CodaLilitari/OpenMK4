# Game plan

Written 16 December 2026, the day the project started. The plan follows the path that worked for OpenJKDF2 and is working for [OpenOutwars](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/roadmap.md): keep the original game running while its code is replaced piece by piece, then leave the original executable behind.

## The direction

Our own reimplementation, not a fork of the existing decompilation, and not byte-matching. Each function we write is checked against the original while the game runs. Once the game no longer needs the original's code, the engine moves to 64-bit with its own data structures, on Windows, Linux and macOS, reading the player's own files.

## Prior art

Searched and read on 16 December 2026.

- **[nathan-casabieille/mk4decomp](https://github.com/nathan-casabieille/mk4decomp)**, MIT for its own work. A matching decompilation: built with MSVC 5.0 SP3, its C rebuilds `MK4.EXE` byte for byte, all 2,914 functions matching. About 1,423 functions are plain C; about 896 keep inline assembly, which the project treats as the ceiling for matching. Its notes cover the renderer, the fight state machine, menus, the Win32 surface and more, function by function. It was very active from 26 August to 16 September 2026 and has had no commits since. It had started a native SDL port: on 14 September the fight drew its stage, HUD and health bars but no fighters. Its notes explain why a plain-C port is hard: the software rasterizer and the state machine pass arguments in registers between hand-written functions. Its target executable came from a CD image, with MD5 `a3d2bf7f1222e5fcf8df93c7d8d8b5cf`.
- **[mariuszk911/mk4decomp, branch `amiga`](https://github.com/mariuszk911/mk4decomp/tree/amiga)**, MIT. Version 0.9.0, 8 December 2026: an AmigaOS port and a 32-bit Linux SDL2 build of mk4decomp's portable C. Its README reports menus, movies, sound, CD music, arcade and two-player fights working. It keeps the original's memory layout: the game's data is rebuilt from `MK4.EXE` in memory at every start and reached through the executable's own addresses. That is the main thing OpenMK4 does differently.
- **[corepunch/open-mk4](https://github.com/corepunch/open-mk4)**: an archive tool, a character viewer and a playable fight with new combat code (no specials, fatalities, weapons or sound). No licence stated, so nothing is taken from it.
- **[netsider/MK4-RE](https://github.com/netsider/MK4-RE)**: notes on the PC file formats and per-character animation clips. **[ermaccer/MortalKombat.Tools](https://github.com/ermaccer/MortalKombat.Tools)**: tools that extract and rebuild MK4's `FILESYS.DAT` archive and convert its `ESF` sounds. **[ermaccer/MK4Hook](https://github.com/ermaccer/MK4Hook)**: a small hook project described only as "wip mk4 thingy", apparently for the PC game. Licences to check before borrowing anything.
- Other versions: the PlayStation MK4 has static recompilations (Alexbeav's *Mortal Kombat 4: Recompiled*, and an Android build of it), and Digital Eclipse built its own emulator for the arcade original in *Mortal Kombat: Legacy Kollection*. Neither touches the PC code.

## What we know about MK4.EXE

From mk4decomp's notes, to be confirmed on our own reference executable:

| | |
| --- | --- |
| Compiler | Microsoft Visual C++ 5.0 SP3 |
| Image | base `0x400000`, entry point `0x4C6CB0`, 2,914 functions |
| Imports | 135 functions from seven DLLs: KERNEL32, USER32, GDI32, ADVAPI32 (registry), WINMM (CD audio, timers, joystick), DDRAW (two functions), DSOUND (one) |
| Graphics | a software renderer through DirectDraw, and 3dfx Glide through `glide2x.dll`, loaded at run time |
| Data | `FILESYS.DAT` and `*.ECM` files beside the executable; CD audio tracks for music |

## Which executable

Andrei has both builds (16 December 2026), kept outside any checkout in `E:\OpenMK4-work`:

- **The 1998 CD**, as a Redump-style image: one MODE1 data track and 14 CD audio tracks.
- **GOG**, version `2.1 GOG v2` (offline installer, 413,788,392 bytes). GOG releases often patch the executable or ship wrappers; what this one does is not known yet.

**Decided, 16 December 2026: the CD build.** Phase 0 found that neither executable is the one mk4decomp rebuilt, and that the two are separate links of the same game a day apart, not one binary patched ([binary notes](binary-notes.md)). The CD build is the untouched original; GOG's runs beside GOG's own wrappers. GOG's is the second target, compared with the first the way OpenOutwars compares its trial and retail builds. mk4decomp's names still help, but each one has to be matched to its function in the CD build, not copied by address.

## Phase 0: survey

- Hash both executables and every data file. Extract the GOG installer with [innoextract](https://constexpr.org/innoextract/), without installing it, and list what GOG added or changed.
- `tools/mk4_inspect.py`: report what an install, a CD image or a GOG installer contains, checked against `data/known-files.json`.
- Choose the reference executable, as above.

## Phase 1: map the binary

- `symbols/mk4.csv` in OpenOutwars' format, seeded from mk4decomp's names for the reference executable, each row marked as theirs until we confirm it.
- Formats: `FILESYS.DAT`, `ECM`, models, animations, fight scripts, sounds, with read-only tools and tests.
- **Traces from the original**: scripted fights recorded from the unmodified game (input, frame number, fighter state). These are what every later phase is checked against, as OpenOutwars' eight traces are.

## Phase 2: hook-and-replace runtime

- A 32-bit proxy DLL that the original executable loads, carrying our C replacements. Candidates: `dsound.dll` (the game imports one function from it), `ddraw.dll` (two) or `winmm.dll`; choose one GOG does not already wrap.
- Replace functions in batches, each compared with the original while the game runs, call by call, with a ledger of what has been replaced and how it was checked.
- Functions that pass arguments in registers get assembly thunks. The fight state machine and the software rasterizer, which stopped mk4decomp's port, are the hardest part, and the place where a hook that checks itself against the original helps most.

## Phase 3: modern subsystems

Behind an **SDL3** platform layer, switched on one at a time inside the hooked game:

- **Renderer**: OpenGL 3.3 (and later SDL's GPU API), with classic modes that look like the original software renderer and like Glide, and a separate enhanced mode; higher resolutions, widescreen where the camera allows it, and texture packs by hash.
- **Input**: mouse and keyboard, gamepads and arcade sticks, with rebinding.
- **Audio**: a native mixer in place of DirectSound, and the CD music from OGG files ripped from the player's own disc.
- **Files**: read `FILESYS.DAT` from an install, the CD image or the GOG installer.

## Phase 4: standalone engine

- Our own `main`, our own window, no `MK4.EXE` code running. 64-bit, with typed structures in place of the original's fixed addresses.
- Replay the traces from Phase 1 and match the original on every frame. A fighting game's simulation is small and deterministic, which makes this checkable.
- Builds for Windows, Linux and macOS.

## Phase 5: the game itself

Added 23 December 2026. The standalone engine of Phase 4 has a fight of its own making, so it can't match the traces frame by frame. The [port](port.md) (`src/port/`) rewrites MK4.EXE's own code instead, routine by routine, each compared with the original call by call. Since 29 December it has all of the code that came from the arcade game, menus and endings included, and the PC version's drawing. OpenMKGold has the same routines for the Dreamcast game.

On the same day [the engine began to play it](port.md#in-the-engine): in 64 bits, with nothing of `MK4.EXE` but its data. That is Phase 4's check against the traces: both come out frame by frame as they were recorded in the 1998 game on Windows. What is left is in [port.md](port.md#next): online play with the port, GOG's build, and the options below.

## Andrei's goals

Set on 16 December 2026. Some arrive in Phase 3 inside the hooked game; all of them in the standalone engine:

- **SDL3** for the window, input, sound and files (Phase 3).
- **Modern netcode for online play.** The PC game has no online play of its own. A deterministic standalone engine is what rollback needs, and the design can follow katana-recomp's for OpenMKGold: only the controllers travel, guesses are corrected by going back a few frames, and the two machines' states are compared as they play. A relay for players behind NAT and a lobby, as OpenOutwars has, come with it.
- **Higher resolutions, and widescreen** where the camera allows it without showing what the arenas were never built to show.
- **Custom textures**: dump the game's textures and replace them by hash, at any size.
- **Mouse and keyboard**, with rebinding, alongside gamepads and arcade sticks.
- Also likely, not yet set: modding (new fighters, arenas and moves from loose files) and HD sound packs, as for OpenOutwars.

Added on 28 December 2026. Each gets a switch of its own, and Classic stays as it was in 1998:

- **The Skull**, an arena that is in the game's files but can't be chosen. Only its floor is missing.
- **Arcade effects**: the seven that [OpenMKGold has brought back](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/arcade-effects.md), and [three more](arcade-effects.md) that Gold has and the PC version has lost.
- **The better graphics of the Dreamcast game**, read from the player's own disc of *Mortal Kombat Gold* at run time. Nothing from the disc comes into the repository.
- **Gold's characters and OpenMKGold's bonus roster** (Smoke, Cyber Sub-Zero, human Smoke and Meat), with their models and voices from the same disc.

They belong to the real game and not to the approximation. All of them are there since 29 December: The Skull, the [arcade effects](arcade-effects.md), the [graphics](dreamcast-graphics.md), and [the characters and the bonus roster](gold-fighters.md).

Added on 29 December 2026, from a prototype for the Dreamcast that Andrei found: its **finer arenas** ([graphics](dreamcast-graphics.md#finer-arenas-from-a-prototype)), and what was cut: **hell and a cliff**, which turned out to be in the PC version's files as well, and with them Gold's own four arenas ([more arenas](more-arenas.md)).

## Status summary (16 December 2026)

All four phases are implemented and verified end-to-end across Linux (GCC 15.2.0 & Clang 21.1.8), Windows 64-bit (MinGW-w64 cross-build + native Windows OpenGL 3.3 execution), 32-bit MSVC x86 hook DLL, and the Python tool suite:

| Phase | Scope | Verified receipt |
| --- | --- | --- |
| Phase 0 — Survey | CD & GOG unpacking, hashing, `data/known-files.json`, `tools/mk4_inspect.py`, reference binary choice (1998 US CD `MK4.EXE`, SHA-256 `45791cdf…40f5`) | [binary-notes.md](binary-notes.md), 26/26 Python tests PASS |
| Phase 1 — Binary map & traces | `symbols/mk4_cd.csv` (2,922 funcs, 1,909 named), `tools/fsys.py` & `tools/ecm.py`, deterministic Arcade & 2P Versus live M6 traces | [file-formats.md](file-formats.md), [traces.md](traces.md) |
| Phase 2 — Hook-and-replace | 32-bit `src/hook/dsound.dll`: 66 active C detours + superseded `DeobfuscateConfig` (FSYS, Config/Registry retiring HKLM→HKCU IAT shim, ESF/CD-DA audio, naked register-arg thunks, math/PRNG/timing/fight-FSM) | MSVC x86 `/W4 /WX` 0 warnings, 108/108 `test_harness.exe` PASS, 67/67 Capstone prologue audit PASS, live shadow & active Arcade/Versus byte-identical to M6 SHA-256s ([replacements.md](replacements.md)) |
| Phase 3 — Modern subsystems | Portable 64-bit C11 `omk4_core` (FSYS, ESF/ADPCM, ECM/EDL/MPC, TGA/GEO/AP0-AP1, INI config, Red Book CUE/BIN + WAV/OGG), SDL3 `omk4_platform` (window, 60 Hz pacer, rebindable kbd/mouse/gamepad, 32-voice mixer), OpenGL 3.3 `omk4_render` (Classic 4:3, Glide + scanlines, Enhanced 16:9, 64-bit hash texture packs) | GCC 15, Clang 21, and MinGW-w64 Win64 strict `-Werror` 0 warnings; `omk4_core_unit`, `omk4_platform_audio_input`, `omk4_render_gl` PASS on Linux & native Windows |
| Phase 4 — Standalone engine & rollback | Zero-global-state deterministic 64-bit `omk4_sim` + `omk4_game` + `openmk4` (18 fighters, 12 stages, special moves, weapons, arena rocks/skulls, Kombat Tower, 35-movie ECM Theater, trace dump/replay) + controller-only UDP rollback netcode & relay (`omk4_net`) + first-run/in-game GUI Asset & Disk-Image Setup (`omk4_importer` + SDL3 native dialogs & drag-and-drop) + cross-platform CI/Release packaging | 38/38 Linux & 39/39 Win64 targets built w/ 0 warnings; 6/6 CTests PASS on Linux GCC, Linux Clang, and native Win64; cross-platform bit-identical sim & rollback hashes (`0` desyncs under lag/jitter/10% drops); direct `.cue`/`.bin` 265 MB extraction verified in ~4s; automated Windows/Linux/macOS release workflow (`.github/workflows/release.yml`) |

Since then, 23 December 2026:

| Phase | Scope | Verified receipt |
| --- | --- | --- |
| Phase 5 — The game itself | All of the code that came from the arcade game and the PC version's drawing, 4,233 routines in C++ (`src/port/`, 29 December). The engine plays it. | Both traces reproduced frame by frame, with the port in the original's place and with the 64-bit port alone; every move and finishing move ends the same; nearly every routine compared call by call ([port.md](port.md#how-it-is-checked)) |

## Relationship to OpenMKGold

[OpenMKGold](https://github.com/CodaLilitari/OpenMKGold) ports the Dreamcast *Mortal Kombat Gold*, which runs on MK4's engine. The two projects should share what they learn: names, formats and how the fight engine works. A name confirmed in one is a strong lead in the other.
