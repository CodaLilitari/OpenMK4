# OpenMK4 handoff, December 2026

Andrei started OpenMK4 on 16 December 2026. Read [AGENTS.md](../AGENTS.md) before contributing, and [Direction](../AGENTS.md#direction-openjkdf2-style) before anything else. The plan is in [game-plan.md](game-plan.md).

## Why this project

While planning [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold), Andrei bought MK4 on GOG to use as a reference for Gold's engine, and asked whether anyone had decompiled MK4 for the PC. Someone had: mk4decomp is a complete matching decompilation, and a fork of it runs the game on AmigaOS and Linux. Both keep the original's memory layout and need `MK4.EXE` at every start ([prior art](game-plan.md#prior-art)). Andrei's call: learn from them, but do our own, OpenJKDF2-style, as OpenOutwars is.

## The approach

- **Hook, replace, then stand alone**, as in OpenOutwars: a proxy DLL runs our C inside the original 32-bit executable, each replacement checked against the original; then a 64-bit standalone engine with its own structures ([game plan](game-plan.md)).
- **One repository**, with no toolkit submodule.
- **Licence:** the OpenOutwars arrangement: Apache-2.0 plus the AI Attribution Addendum, with the AI collaborators credited in `NOTICE`. mk4decomp is MIT, so its names and notes can guide us, and any code adapted from it keeps its notice ([AGENTS.md](../AGENTS.md#learning-from-other-projects)).

## Where things stand

- **The repository**: README, rules, licence, `.gitignore`, the game plan, this note, `data/known-files.json`, [binary-notes.md](binary-notes.md), `tools/mk4_inspect.py`, `symbols/mk4_cd.csv`, `tools/mk4_symmap.py`, `tools/fsys.py`, `tools/ecm.py`, `tools/record_original_traces.py`, `src/hook/` (32-bit `dsound.dll` proxy + M6 tracer + 66 active Phase 2 C replacements), [traces.md](traces.md), [replacements.md](replacements.md), the 64-bit standalone engine (`src/core/`, `src/platform/`, `src/render/`, `src/net/`, `src/game/`, CMake), the [port](port.md) of the game's own code (`src/port/`) with the lab that compares it with `MK4.EXE` (`tools/port/`), CI and release workflows (`.github/workflows/`), and tests (33 Python tests, 108 hook host checks in `src/hook/test_harness.c`, 7 CTest suites under `tests/core`, `tests/render`, `tests/game`, and `tests/port`, which `tools/port test` runs).
- **The port (Red, 23 to 29 December 2026):** the game's own code in C++, 4,233 routines: all that came from the arcade game, and the PC version's drawing. Most were carried over from OpenMKGold's port (Red and Coda), the rest written from the original, and all made to agree with `MK4.EXE` call by call and move by move, and in long sessions of random keys. Those, and reading all that no comparison had reached, found [seven mistakes](port.md#how-it-is-checked) on 29 December, among them a crash in fights two on two. The 1998 game runs for this in a Linux process, without Windows. [port.md](port.md) has everything: what is there, how it is checked, what is next.
- **The engine plays it** (`src/game/omk4_port_game.c`, 29 December) when the 1998 CD's `MK4.EXE` lies beside `FILESYS.DAT`. Three looks, wide screens, sounds, music, films, the pause and options menus, and the options of [Andrei's list](game-plan.md#andreis-goals): The Skull, the [arcade effects](arcade-effects.md), and the [Dreamcast graphics](dreamcast-graphics.md) and [Gold's six fighters](gold-fighters.md), with Smoke, Cyber Sub-Zero, human Smoke and Meat from OpenMKGold, which need the player's own disc of Mortal Kombat Gold. The importer takes `MK4.EXE` from a disc image too. Tried on Linux without a sound card or a pad, and not yet by anyone at a real PC: **somebody has to sit down and play it** before it goes into a release.
- **Andrei's copies**, in `E:\OpenMK4-work` on his PC (16 December), none of it in any repository:
  - `Mortal Kombat 4 (USA).zip`, 506,458,433 bytes: the 1998 PC CD as a Redump-style image, 15 tracks (track 1 `MODE1/2352` data, tracks 2 to 15 audio) and a cue sheet, extracted to `E:\OpenMK4-work\cd\image\` with `DATA\` copied to `E:\OpenMK4-work\install\`.
  - `setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`, 413,788,392 bytes: GOG's offline installer, extracted to `E:\OpenMK4-work\gog\`; registered in HKCU (`goggame-1752794474.script`) and verified booting cleanly.
- **Phase 1–2 milestones M1–M7 complete (16 December 2026):**
  - **M1–M3 & M5 build (Muse Code):** CD build disassembled in Ghidra (`E:\OpenMK4-work\re`, **2,922 functions**); [symbols/mk4_cd.csv](../symbols/mk4_cd.csv) (**872 confirmed + 1,037 likely** of 2,914 mk4decomp names); [tools/fsys.py](../tools/fsys.py) (797/799 names) + [tools/ecm.py](../tools/ecm.py) (all 35 movies + 674 sounds verified); initial 32-bit `dsound.dll` proxy build.
  - **M4–M7 live completion (Vespera):** Unblocked M4 cleanly under **HKCU only** (zero elevated/HKLM writes, unmodified CD `MK4.EXE` on disk) by arming a `WinMain` (`0x004C4050`) bootstrap in `dsound.dll` that runs the SHA-256 gate before `ValidateInstall` and shims `RegOpenKeyExA`/`RegCreateKeyExA` with transparent `HKLM→HKCU` fallback for `Software\GT Interactive\Mortal Kombat 4*`, plus an optional read-only CUE/BIN `mciSendCommandA` provider (`OMK4_CD_CUE`) that unlocks full non-demo mode ([running-the-original.md](running-the-original.md)). Verified M5 live inside CD `MK4.EXE` (Renderer 4 GDI 320×240, `DirectSoundCreate` `0x00000000`) and negative-tested on GOG's `mk4.exe`. Completed M6 deterministic observation traces ([traces.md](traces.md), `tools/record_original_traces.py`, Arcade 1,200 frames + Versus 1,750 frames, real combat damage/movement/moves confirmed, live screenshot `docs/screenshots/arcade-fight-cd.png`). Completed M7 with **6 C replacements** (`ComputeConfigHash`, `FSYS_NormalizePath`, `FSYS_HashName`, `FSYS_fclose`, `FSYS_ftell`, `Renderer_GetMode` in `src/hook/replacements.c`, [replacements.md](replacements.md)): **0 mismatches** across all live shadow calls, and **byte-identical SHA-256** traces in active mode for both Arcade and Versus fights. **Nothing system-wide has been changed.**
- **Phase 0 done by Muse Code (16 December 2026), per [handoff-muse-2026-12-16.md](handoff-muse-2026-12-16.md) tasks 1–7:** CD unzipped and its MODE1/2352 ISO 9660 tree extracted (318 files) and GOG's installer unpacked with innoextract 1.9 (330 files) into `E:\OpenMK4-work\cd\` and `E:\OpenMK4-work\gog\`; everything hashed (survey manifests live there; repo fingerprints in `data/known-files.json`, installer machinery deliberately excluded); both executables' PE facts, imports and byte differences, mk4decomp claims and GOG's wrappers recorded in [binary-notes.md](binary-notes.md); `tools/mk4_inspect.py` (stdlib-only, read-only) + `tests/test_mk4_inspect.py` (5 tests, no game files) written and run against both real copies. Headline: **neither executable matches mk4decomp's MD5** — CD `MK4.EXE` is `a2559924cb8d704907c9517818bb850d`, GOG `mk4.exe` is `fe9c5c4890f7b451e65248b7dfe7d24e`, not `a3d2bf7f1222e5fcf8df93c7d8d8b5cf` — and the game data files (`FILESYS.DAT` + 35 `*.ECM`) are byte-identical between the copies. Nothing further in Phase 0 was left undone; the reference-executable choice and the symbol map remain Andrei's next step, verbatim per the assignment ("recommend, do not choose").

## Open questions for Andrei

1. **The reference executable: decided.** Andrei chose the 1998 CD build on 16 December 2026, as Phase 0 recommended; GOG's is the second target ([AGENTS.md](../AGENTS.md#addresses)).
2. **Goals: set.** Andrei set them on 16 December 2026: SDL3, modern netcode for online play, higher resolutions and widescreen, custom textures, mouse and keyboard ([game plan](game-plan.md#andreis-goals)). Modding and HD sound packs are likely but not yet set.
3. **Contact.** Whether to send Nathan Casabieille and mariuszk911 a direct message about OpenMK4 (Andrei prefers a direct message to an unsolicited GitHub issue).
4. ~~**The one HKLM value (blocking M4–M7).**~~ **Resolved without HKLM writes (16 December 2026):** `src/hook/`'s gated `WinMain` bootstrap redirects `HKLM\Software\GT Interactive\Mortal Kombat 4*` to `HKCU` in-process, so the unmodified CD `MK4.EXE` runs cleanly under HKCU only ([running-the-original.md](running-the-original.md)).

## Next, in order

M1–M7 of [handoff-muse-2026-12-16-phase1.md](handoff-muse-2026-12-16-phase1.md) are complete.

1. ~~**Hash both executables** and inventory both copies~~ — done: `data/known-files.json` + [binary notes](binary-notes.md).
2. ~~**Choose the reference**~~ — done: the CD build, in [AGENTS.md](../AGENTS.md#addresses).
3. ~~**`tools/mk4_inspect.py`**~~ — done: read-only report of an install folder or CD cue/bin image against `data/known-files.json`, with tests.
4. ~~**Seed `symbols/mk4.csv`** from mk4decomp's names~~ — done as `symbols/mk4_cd.csv` (872 confirmed + 1,037 likely).
5. ~~**Run the original + proxy DLL (M4–M5)**~~ — done: `src/hook/` builds `dsound.dll` (MSVC x86), runs unmodified CD `MK4.EXE` under HKCU + CUE/BIN TOC.
6. ~~**Record the first traces (M6)**~~ — done: `tools/record_original_traces.py` + [traces.md](traces.md) (Arcade 1,200 frames + Versus 1,750 frames).
7. ~~**First verified C replacements (M7)**~~ — done: 6 functions in `src/hook/replacements.c` + [replacements.md](replacements.md), shadow-checked (0 mismatches) and byte-identical in active mode.
8. ~~**Phase 2 continuation, then Phases 3–4**~~ — done (16 December 2026): 66 active detours across FSYS, config/registry, ESF/CD-DA audio, register-argument thunks and math/PRNG/timing/fight-FSM ([replacements.md](replacements.md), [src/hook/README.md](../src/hook/README.md)); the standalone 64-bit SDL3 engine, rollback netcode and asset importer shipped as releases v1.0.0 to v1.1.3 ([README](../README.md), [game-plan status](game-plan.md#status-summary-16-december-2026)).
9. ~~**Put the port into the engine**~~ — done (29 December 2026): [port.md](port.md#in-the-engine).
10. ~~**The options** that Andrei asked for on 28 December~~ — done (29 December 2026), OpenMKGold's own additions to the roster included ([order](game-plan.md#andreis-goals), [Gold's fighters](gold-fighters.md)). The [plates on a cyborg's chest, and oil instead of blood](gold-fighters.md#plates-and-oil), came the same evening. Next: online play with the port, and GOG's `mk4.exe` ([port.md](port.md#next)). [retail-comparison.md](retail-comparison.md) lists how the engine's own fight differs from the CD build. The port has none of these differences.
11. **Open:** Andrei's open questions above (contact with the mk4decomp authors; whether modding and HD sound packs become goals).

Setup check (Vespera, 17 December 2026): fresh clone of `main` at v1.1.3 builds with 0 warnings under GCC 15 and Clang 21 against SDL3 3.4, 6/6 CTest suites and 26/26 Python tests pass, the standalone engine renders fights headless from both `E:\OpenMK4-work\install` and the CD `.cue`, `tools/fsys.py` still recovers 797 of 799 names, and `tools/mk4_symmap.py` regenerates `symbols/mk4_cd.csv` byte for byte from `E:\OpenMK4-work\re\mk4cd-funcs3.txt` and mk4decomp `af8800788` (its current `main`).

## Publishing

Published on 16 December 2026: [CodaLilitari/OpenMK4](https://github.com/CodaLilitari/OpenMK4), public. Red created the repository through Andrei's browser and pushed from the cloud workspace. No GitLab mirror yet.

## Setting up

- Keep the game files and everything extracted from them outside the checkout (`E:\OpenMK4-work`).
- 32-bit Windows hook build: `src\hook\build.bat` (MSVC x86 via `vswhere`) and `src\hook\build.bat test` (108 C checks); Python tools suite: `python3 -B -m unittest discover tests` (33 checks, 3 of them only with `capstone`).
- The port, on Linux or WSL with `g++-multilib` and Python's `capstone`: `python3 -B tools/port test` needs no game, `python3 -B tools/port check GAME --work FOLDER` compares all of it with your own `MK4.EXE` ([port.md](port.md#how-it-is-checked)).
- 64-bit standalone engine: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build && ctest --test-dir build` (8 suites; with `OPENMK4_DATA_DIR` and `OPENMK4_GOLD_DISC` set to your own copies, two of them do more); the binary is `build/src/game/openmk4`. See the [README](../README.md#building--running) for Windows and macOS.
