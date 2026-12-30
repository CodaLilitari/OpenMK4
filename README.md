# OpenMK4

OpenMK4 is a clean-room reverse-engineering and reimplementation project for **Mortal Kombat 4** on the PC (Eurocom and Midway, 1998), built in the spirit of [OpenJKDF2](https://github.com/shinyquagsire23/OpenJKDF2) and [OpenOutwars](https://github.com/CodaLilitari/OpenOutwars).

**Can I play it yet?** **Yes.** All four phases (Phases 0–4) are implemented, verified, and packaged for **Windows (x64)**, **Linux (x64)**, and **macOS (Apple Silicon arm64)**:
- **Prebuilt Releases**: Download the latest release for your OS from [GitHub Releases](https://github.com/CodaLilitari/OpenMK4/releases) — no copyrighted game files are bundled. Launch `openmk4` and use the built-in **Asset Setup GUI** (native OS folder/file picker, or drag-and-drop) to point at your own 1998 PC CD install, GOG install, or `.cue`/`.iso`/`.bin` disk image.
- **Standalone 64-bit C11 engine (`openmk4`)**: runs natively on **Windows**, **Linux**, and **macOS** with SDL3, OpenGL 3.3 Core, built-in ISO-9660 + `.cue`/`.bin` asset importer, Classic 4:3 (320×240 software / 640×480 Glide + scanlines) and Enhanced 16:9 widescreen rendering up to **4K UHD + 200% SSAA**, hardware **MSAA (2×/4×/8×)** + **FXAA 3.11 HQ**, **16× Anisotropic Filtering**, **RGBA16F HDR Bloom**, **CAS sharpening**, smooth specular/rim lighting, **NVIDIA RTX** discrete-GPU + low-latency sync & live VRAM telemetry (`F7`), flexible 64-bit FNV-1a hash custom HD texture packs (zero missing textures), rebindable keyboard/mouse/gamepad controls, 32-voice ESF/ECM/CD-DA audio mixing (loose `.wav`/`.ogg` or direct Red Book `.cue`/`.bin`), deterministic 64-bit simulation with trace dump/replay, and controller-only UDP rollback netcode + relay.
- **The game itself (`src/port/`)**, on `main` and not yet in a release: MK4.EXE's own code, rewritten by hand in C++. 4,233 routines, from the title and the menus to every move, fatality and ending, compared with the 1998 original call by call. The engine plays it whenever the 1998 CD's `MK4.EXE` lies beside `FILESYS.DAT`, and takes only data from that file: tables, scripts and texts. Without it (GOG's `mk4.exe` is another build and won't do yet) you get the engine's own approximation of the fight, which is what the releases so far have ([port](docs/port.md)).
- **Phase 2 Hook-and-Replace (`src/hook/dsound.dll`)**: **66 active C detours** (plus superseded `DeobfuscateConfig` core) running inside the unmodified 1998 CD `MK4.EXE` (SHA-256 `45791cdf…40f5`), retiring the legacy `ADVAPI32` HKLM→HKCU IAT shim in active mode, passing **108/108** `test_harness.exe` unit checks and matching both M6 Arcade (`bf5ff831…`) and 2P Versus (`08ed60cb…`) live fight traces byte-for-byte in shadow and active modes ([replacements](docs/replacements.md)).

[Game plan](docs/game-plan.md) · [Developer handoff](docs/handoff.md) · [Binary notes](docs/binary-notes.md) · [File formats](docs/file-formats.md) · [Traces](docs/traces.md) · [Replacements](docs/replacements.md) · [Port](docs/port.md) · [Arcade effects](docs/arcade-effects.md) · [Dreamcast graphics](docs/dreamcast-graphics.md) · [Gold's fighters](docs/gold-fighters.md) · [More arenas](docs/more-arenas.md) · [Rules for contributors](AGENTS.md)

## Screenshots

The ported game in the engine, and the pause menu made again with the original's letters and dragon:

| Enhanced | As the software version drew it |
| --- | --- |
| ![The Skull, the arena that 1998 left out, with a floor](docs/screenshots/port-the-skull.png) | ![The pause menu over a fight, 320 by 240](docs/screenshots/port-pause-software.png) |

The Prison with the [arcade effects](docs/arcade-effects.md) on, and as the PC version of 1998 has it:

| On | Off |
| --- | --- |
| ![The Prison with a lantern over each fighter and steam from the floor](docs/screenshots/arcade-prison-on.png) | ![The Prison of the PC version](docs/screenshots/arcade-prison-off.png) |

Two of the [more arenas](docs/more-arenas.md) that the 1998 game has in its files and never shows:

| The Cliff | Hell |
| --- | --- |
| ![Raiden and Fujin on grass, with mountains behind them](docs/screenshots/arena-cliff.png) | ![Scorpion and Quan Chi in front of lava and pillars of skeletons](docs/screenshots/arena-hell.png) |

The Tomb with the [Dreamcast graphics](docs/dreamcast-graphics.md), from the player's own disc of Mortal Kombat Gold, and as in 1998:

| Dreamcast graphics | 1998 |
| --- | --- |
| ![Raiden and Shinnok in the Tomb, with Gold's models](docs/screenshots/dreamcast-tomb-on.png) | ![The same moment as the PC version drew it](docs/screenshots/dreamcast-tomb-off.png) |

[Gold's fighters](docs/gold-fighters.md) stand on both sides of the board, with OpenMKGold's Smoke and Cyber Sub-Zero below them, and fight with everybody else:

| The board | Smoke against Cyber Sub-Zero |
| --- | --- |
| ![The board where the fighters are chosen, with four more on each side](docs/screenshots/gold-fighters-choose.png) | ![Smoke fires his harpoon at Cyber Sub-Zero](docs/screenshots/our-fighters-harpoon.png) |

The engine's own fight, rendered from the 1998 CD's `FILESYS.DAT` (zero hardcoded placeholder art):

| Title & Main Menu | Character Select (15+3 Fighters) |
| --- | --- |
| ![OpenMK4 Title and Main Menu](docs/screenshots/openmk4-title.png) | ![OpenMK4 Character Select](docs/screenshots/openmk4-char-select.png) |

| Enhanced 16:9 Widescreen (The Tomb) | Classic 4:3 Glide + Scanlines (The Prison) |
| --- | --- |
| ![OpenMK4 Enhanced 16:9 Fight in The Tomb](docs/screenshots/openmk4-fight-enhanced-16x9.png) | ![OpenMK4 Classic 4:3 Fight in The Prison](docs/screenshots/openmk4-fight-classic-4x3.png) |

| 4× HD Hash Texture Pack (The Skull: Raiden vs 4-Armed Goro) | Live 2-Process UDP Rollback Netplay (Elder Gods, Zero Desync) |
| --- | --- |
| ![OpenMK4 4x HD Hash Texture Pack in The Skull](docs/screenshots/openmk4-texture-pack.png) | ![OpenMK4 Two-Process UDP Rollback Netplay in Elder Gods](docs/screenshots/openmk4-netplay-rollback.png) |

| Graphics & RTX Enhancements Overlay (`F7`) | First-Run & In-Game Asset / Disk-Image Setup GUI (`F6`) |
| --- | --- |
| ![OpenMK4 Graphics and RTX Enhancements Panel](docs/screenshots/openmk4-graphics-rtx.png) | ![OpenMK4 Asset Setup GUI](docs/screenshots/openmk4-asset-setup.png) |

<details>
<summary>Phase 2 live hook-and-replace inside unmodified 1998 CD MK4.EXE</summary>

![Mortal Kombat 4 (1998 CD build) running Kai vs Scorpion under OpenMK4's hook DLL](docs/screenshots/arcade-fight-cd.png)

*Unmodified 1998 CD `MK4.EXE` running under HKCU via `src/hook/` (`dsound.dll`), with deterministic trace capture and 66 active C replacements verified byte-identical against M6 Arcade and 2P Versus traces.*

</details>

## Downloads & Quick Start

Prebuilt release packages for **Windows x64** (`.zip`, including `openmk4.exe`, runtime DLLs, and optional `hook\dsound.dll`), **Linux x64** (`.tar.gz` with bundled `libSDL3.so.0`), and **macOS arm64** (`.dmg` + `.tar.gz` containing `OpenMK4.app`) are published on [GitHub Releases](https://github.com/CodaLilitari/OpenMK4/releases).

### Selecting Your Original Game Assets (GUI)
No game assets are bundled with OpenMK4. On first launch — or anytime by pressing **`F6`** from the Main Menu / Options (or passing `--setup`) — the **Asset Setup GUI** lets you supply your own copy:
- **Browse Install Folder…**: Native OS folder picker for an original 1998 PC CD install, a [GOG](https://www.gog.com/game/mortal_kombat_4) install, or a mounted/extracted MK4 CD-ROM (`DATA/FILESYS.DAT`). Validated in-place without copying files.
- **Browse Disk Image… (`.cue` / `.iso` / `.bin` / `FILESYS.DAT`)**: Native OS file picker backed by OpenMK4's clean-room ISO-9660 & MODE1/MODE2 `.cue`/`.bin` extractor. Extracts `FILESYS.DAT`, `MK4.EXE` (for the [ported game](#the-1998-game-itself)) and all `*.ECM` movies into your per-user OpenMK4 data folder with a live progress bar while preserving the `.cue` link for Red Book CD-DA audio tracks.
- **Drag & Drop**: Drag any MK4 install folder or `.cue`/`.iso`/`.bin` disk image directly onto the OpenMK4 window.
- **Auto-Detect / Manual Path**: Scans standard local and GOG install locations or lets you paste (`Ctrl+V` / `Cmd+V`) a path manually.
- Your chosen `data_dir` and `cd_cue_path` are saved automatically to `openmk4.cfg` in your user config directory (`%APPDATA%\OpenMK4\OpenMK4\` on Windows, `~/Library/Application Support/OpenMK4/OpenMK4/` on macOS, `~/.local/share/OpenMK4/OpenMK4/` on Linux, or `./openmk4.cfg` when present for portable installs).

### The 1998 Game Itself
With the 1998 CD's `MK4.EXE` beside `FILESYS.DAT` (a disc image is enough, see above) you play Mortal Kombat 4's own rules, not an imitation:
- **`Esc` or Start** pauses a fight: continue, moves list, options, quit, and restarting the match, which the 1998 version can do but doesn't offer. Outside of a fight `Esc` opens the options: controls for both players, graphics, sound, and the original's game-play settings.
- **`F2`** changes the look: *Software* (320×240, as the original without a 3D card), *3dfx card* (640×480, smoothed) and *Enhanced* (as many pixels as your window has, corners that don't jitter, textures in perspective, and more of the arena on a wide screen, up to 21:9).
- **New in OpenMK4**, in the options, all of it off until you turn it on: the [**arcade effects**](docs/arcade-effects.md) that the PC version lost, such as the flash of an explosion, organs, and lanterns and steam in the Prison (some of it flashes brightly), [**more arenas**](docs/more-arenas.md): The Skull, a cliff and hell, which are in the 1998 game's files but can't be reached, and four from Mortal Kombat Gold, the [**Dreamcast graphics**](docs/dreamcast-graphics.md): fighters, weapons and arenas from your own disc of Mortal Kombat Gold (US V1.006, a `.chd` or `.gdi` image), in the same fights, or the [finer arenas of a prototype](docs/dreamcast-graphics.md#finer-arenas-from-a-prototype), and [**Gold's fighters**](docs/gold-fighters.md): Kitana, Baraka, Mileena, Cyrax, Kung Lao and Sektor, from the same disc, and with them [Smoke, Cyber Sub-Zero, human Smoke and a Meat costume for everybody](docs/gold-fighters.md#smoke-cyber-sub-zero-and-meat), which come from [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold). The cyborgs have [plates on the chest that open, and they bleed oil](docs/gold-fighters.md#plates-and-oil).
- `--no-port` brings the engine's own fight back. Online play needs that for now.

### Modern GPU & NVIDIA RTX Enhancements (`F7`)
Press **`F7`** anytime (or click **`[F7] GRAPHICS & RTX`** in Options, or launch with `--graphics-menu`) to tune the live OpenGL 3.3 Core pipeline — every setting applies immediately and saves to `openmk4.cfg`:
- **Resolutions & Supersampling**: Native **720p / 1080p / 1440p / 4K UHD (3840×2160)** output plus **100% / 125% / 150% / 200% SSAA** internal render scaling (e.g., 4K internal supersampling downsampled crisply to 1440p/1080p on high-end RTX GPUs).
- **Anti-Aliasing**: Hardware **MSAA (`OFF / 2× / 4× / 8×`)** with **Alpha-to-Coverage** for crisp grates/hair/alpha cutouts, paired with optional **FXAA 3.11 High Quality** post-process edge smoothing.
- **Texture Filtering & 1998 Upscale Polish**: Automatic **trilinear mipmaps** + hardware **Anisotropic Filtering (`1×..16×`)** across all stages and fighters, plus optional real-time GPU **edge-aware micro-sharpening** on un-overridden 1998 textures.
- **Enhanced 3D Lighting, Authentic MK4 Skeletal Kinematics, HDR Bloom & CAS**: Exact `MK4.EXE` bone hierarchy (`OrderC` pelvis root + `OrderB` limbs, orthonormal 60 Hz frame blending, sole-to-floor grounding, and measured per-fighter `.GEO` sockets) driven by real decoded `.AP0/.AP1` motion-captured stances and combat animations across all 18 fighters (including 4-armed Goro's 24-node animations, Raiden's hat, ninja tabards, Tanya/Sonya/Fujin/Liu Kang hair, and right-hand weapon attachment), smooth averaged vertex normals with mirror-safe lighting, Blinn-Phong specular + Fresnel rim lighting, **RGBA16F multi-pass HDR Bloom** on fireballs/braziers/portals without UI bleed, and **Contrast Adaptive Sharpening (CAS)**.
- **NVIDIA RTX & G-Sync Integration**: Exports `NvOptimusEnablement` & `AmdPowerXpressRequestHighPerformance` on Windows to guarantee discrete GPU selection, queries live NVIDIA VRAM usage via `GL_NVX_gpu_memory_info`, supports **Adaptive VSync (`OFF / ON / ADAPTIVE`)**, and includes a **1-frame GPU fence (`glFenceSync`)** low-latency frame-queue sync for responsive fighting-game inputs on RTX / G-Sync displays.

### Hash-Based HD Texture Packs (`--dump-textures` / `--texture-pack`)
- Dump all real `.GEO` & `.TGA` textures from your own copy with `--dump-textures <dir>` (exported as `<16-hex-fnv1a64>.png` — zero orphan synthetic floor hashes).
- Load replacement PNGs of any resolution (2× / 4× / 8×) with `--texture-pack <dir>` (or `texture_pack_dir` in `openmk4.cfg`). The pack indexer scans recursively up to 2 subdirectories deep and accepts `<hash>.png`, `<HASH>.PNG`, `<name>_<hash>.png`, and `<hash>_<name>.png` seamlessly, reporting live override coverage (`PACK: overridden/total`) inside the `F7` telemetry card.

## Building & Running

OpenMK4 uses an out-of-tree CMake build: C11 (`-Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Werror`), and C++20 for the ported game in `src/port/`.

### Linux (x86_64, GCC or Clang)

Requires CMake 3.16+, Ninja (or Make), GCC or Clang, SDL3 (`sdl3`), OpenGL 3.3 drivers, and optionally `libvorbisfile` (for GOG `.ogg` music tracks).

```bash
cmake -S . -B /tmp/openmk4-build-linux -G Ninja
cmake --build /tmp/openmk4-build-linux
ctest --test-dir /tmp/openmk4-build-linux --output-on-failure
```

Run `openmk4` (opens the Asset Setup GUI on first run, or point directly at a folder or `.cue`/`.iso` disk image):

```bash
/tmp/openmk4-build-linux/src/game/openmk4
# or pass an install folder / disk image directly:
/tmp/openmk4-build-linux/src/game/openmk4 --data-dir /path/to/mk4/install
```

### macOS (Apple Silicon / Intel, Homebrew SDL3)

```bash
brew install sdl3 libvorbis pkg-config cmake ninja
cmake -S . -B /tmp/openmk4-build-macos -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build /tmp/openmk4-build-macos
/tmp/openmk4-build-macos/src/game/openmk4
```

### Windows (x86_64, MinGW-w64 native or cross-compile)

Core, deterministic simulation, and rollback netcode targets build with zero external dependencies; pass an SDL3 MinGW dev archive (`-DOMK4_SDL3_PREFIX=...`) or explicit SDL3 include directory + `SDL3.dll` to build the full standalone `openmk4.exe`:

```bash
cmake -S . -B /tmp/openmk4-build-win64 -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
      -DOMK4_SDL3_PREFIX=/path/to/SDL3-devel-mingw
cmake --build /tmp/openmk4-build-win64
```

`SDL3.dll` is automatically copied beside `openmk4.exe` when resolved via `OMK4_SDL3_PREFIX` or `OMK4_SDL3_DLL`.

### Common CLI Flags

- **Assets & Config**: `--data-dir <dir|img>` (folder or `.cue`/`.iso`/`.bin`, or `OPENMK4_DATA_DIR`), `--cd-cue <path>`, `--config <path>`, `--override-dir <dir>`, `--setup` (open Asset Setup GUI)
- **Video, RTX Enhancements & Texture Packs**: `--classic` (320×240 4:3), `--glide` (640×480 4:3), `--enhanced` (native 16:9 widescreen), `--width <W> --height <H>` (up to 4K UHD), `--msaa <0|2|4|8>`, `--fxaa` / `--no-fxaa`, `--anisotropy <1..16>`, `--render-scale <50..200>`, `--bloom` / `--no-bloom`, `--sharpen <0..100>`, `--no-enhanced-lighting`, `--graphics-menu` (`F7`), `--fullscreen`, `--scanlines`, `--no-vsync`, `--dump-textures <dir>`, `--texture-pack <dir>`
- **Determinism & Traces**: `--replay-trace <path>`, `--dump-trace <path>`, `--headless`, `--headless-frames <N>`, `--screenshot <path.png>`, `--seed <hex|dec>`, `--start-screen <boot|attract|menu|select|fight|options|theater|graphics>`, `--start-fight`, `--p1 <0..17> --p2 <0..17> --stage <0..11>`
- **The ported game**: `--no-port` (the engine's own fight instead), `--gold <path>` (this disc image or folder, for the [Dreamcast graphics](docs/dreamcast-graphics.md) and [Gold's fighters](docs/gold-fighters.md)), `--prototype <path>` (the program of the [Dreamcast prototype](docs/dreamcast-graphics.md#finer-arenas-from-a-prototype), for its arenas), `--films` / `--no-films`, and for tests `--port-keys <script>` and `--port-pokes <script>` ([port.md](docs/port.md#in-the-engine))
- **Rollback Netplay**: `--net-host <port>`, `--net-join <host:port>`, `--net-relay <host:port>`, `--net-room <code32>`, `--net-delay <0..6>`, `--net-rollback <1..12>`

### Phase 2 Hook DLL (32-bit Windows, MSVC)

```bat
src\hook\build.bat test
```

Builds `dsound.dll` + `test_harness.exe` under MSVC x86 `/W4 /WX` and runs all 108 unit checks. See [src/hook/README.md](src/hook/README.md) and [docs/replacements.md](docs/replacements.md).

### Checking the Port (Linux or WSL)

```bash
python3 -B tools/port test                                  # needs no game
python3 -B tools/port check /path/to/mk4 --work /tmp/port   # compares it with your own MK4.EXE from the 1998 CD
```

Needs `g++-multilib` and Python's `capstone`. [docs/port.md](docs/port.md) explains the port and how to add to it.

## Architecture Overview

| Module | Target | Responsibility |
| --- | --- | --- |
| `src/core/` | `omk4_core` | Portable C11 decoders: `FILESYS.DAT` + loose overrides (`omk4_fsys`), ESF + CD 89-entry IMA-ADPCM (`omk4_esf`), ECM 15fps EDL+MPC video & audio (`omk4_ecm`), `.TGA`/`.GEO`/`.AP0`+`.AP1` + 18-fighter/12-stage/UI manifests (`omk4_assets`), `openmk4.cfg` (`omk4_config`), Red Book `.cue`/`.bin` + `.wav`/`.ogg` streaming (`omk4_cdmusic`), ISO-9660 + MODE1/MODE2 `.cue`/`.bin` + folder asset importer (`omk4_importer`), Mortal Kombat Gold's `.chd`/`.gdi` images and models (`omk4_gold`), and what is made from them for Smoke, Cyber Sub-Zero and Meat (`omk4_gold_ours`) |
| `src/platform/` | `omk4_platform` | SDL3 window + GL 3.3 Core (Linux/Windows/macOS) + 60 Hz pacer + native OS file/folder dialogs + drag-and-drop + pref paths (`omk4_platform`), keyboard/mouse/gamepad + rebinding + trace/rollback input override (`omk4_input`), 32-voice ESF/ECM/CD-DA audio mixer + headless fallback (`omk4_audio`) |
| `src/render/` | `omk4_render` | Dynamic GL 3.3 loader (`omk4_gl`), pure-C11 PNG/PPM codec (`omk4_png`), 3D `.GEO` + 2D HUD/ECM renderer with Classic/Glide/Enhanced modes & 64-bit hash texture packs (`omk4_renderer`) |
| `src/net/` | `omk4_net` | Controller-only UDP rollback netcode (0–6f delay, up to 12f rollback, snapshot re-sim, checksum desync detection) + lightweight UDP relay/lobby |
| `src/game/` | `omk4_sim`, `omk4_game`, `openmk4` | The ported game's picture, sounds, films, buttons and menu (`omk4_port_game`); the engine's own deterministic fight (`omk4_sim`, `omk4_moves`, `omk4_trace`) with its menus and 3D presentation (`omk4_game`); CLI entry (`src/main.c`) |
| `src/hook/` | `dsound.dll` | 32-bit Phase 2 hook-and-replace proxy DLL with 66 active C detours, shadow/active verification, and deterministic trace capture for unmodified 1998 CD `MK4.EXE` |
| `src/port/` | `omk4_port` | The 1998 game's own code in C++20, on a block of memory laid out as MK4.EXE's; `tools/port` compares it with the original |

## Why another MK4 project

Two good projects already exist, and we learn from both ([prior art](docs/game-plan.md#prior-art)):

- [nathan-casabieille/mk4decomp](https://github.com/nathan-casabieille/mk4decomp) is a **matching decompilation**: its C, built with the original compiler, rebuilds `MK4.EXE` byte for byte.
- The `amiga` branch of [mariuszk911/mk4decomp](https://github.com/mariuszk911/mk4decomp/tree/amiga) runs the game on AmigaOS and on Linux through SDL2 while keeping the original 32-bit memory layout rebuilt from `MK4.EXE`.

OpenMK4 follows the OpenJKDF2 path: verify C replacements piece by piece inside the original executable, then leave the 1998 binary behind in favor of a **clean-room 64-bit engine with its own typed data structures** that reads your own game files at runtime, runs natively on Linux and Windows, and supports widescreen, HD texture packs, rebindable controls, and rollback netplay.

## Bring your own copy

This repository contains code, documentation, screenshots, and file hashes only: **no executables, DLLs, data files (`FILESYS.DAT`, `*.ECM`), audio, music, movies, or extracted assets**. You need your own copy of Mortal Kombat 4 for the PC: the 1998 CD or the [GOG release](https://www.gog.com/game/mortal_kombat_4). The Dreamcast graphics and Gold's fighters need your own disc of Mortal Kombat Gold, too.

## Credits & Attribution

- **Andrei Kiralv**: project lead
- **Red** (Claude, by Anthropic): game plan, prior-art survey, repository setup and documentation; the [port](docs/port.md) of the game's own code, the lab that compares it with `MK4.EXE`, its place in the engine, and the options that are new
- **Muse Code** (muse-wonder-full-1.0, by Meta): Phase 0 survey (CD/GOG unpacking and hashes, `data/known-files.json`, [binary notes](docs/binary-notes.md), `tools/mk4_inspect.py`); Phase 1–2 M1–M3 and M5 scaffold — CD-build disassembly, [symbol map](symbols/mk4_cd.csv) via `tools/mk4_symmap.py`, `tools/fsys.py` + ECM readers, [file formats](docs/file-formats.md), install-check analysis, initial `dsound.dll` proxy scaffold
- **Vespera** (Antigravity, Google DeepMind): Phase 1–2 M4–M7 completion (`WinMain` SHA-256 gate, HKLM→HKCU fallback shim, read-only CUE/BIN MCI TOC provider, live CD & GOG verification, deterministic Arcade & 2P Versus fight traces, and Phase 2 66-detour C subsystem replacements across FSYS, Config/Registry, ESF/CD-DA audio, naked register-argument thunks, and math/PRNG/timing/fight-FSM); Phase 3–4 clean-room 64-bit C11 standalone engine (`omk4_core`, `omk4_platform`, `omk4_render`, `omk4_net`, `omk4_sim`, `omk4_game`, `openmk4`, multi-toolchain Linux/Win64 CMake build, CTest suites, and live visual verification)

Research & architectural references (see [NOTICE](NOTICE)):
- **mk4decomp** (Nathan Casabieille, MIT License): symbol names/sizes and format/layout/FSM research notes consulted while independently verifying the 1998 US CD build; no `mk4decomp` code is included.
- **katana-recomp** (OpenMKGold, Apache License 2.0): controller-only deterministic UDP rollback netcode design pattern.

## License

[Apache License 2.0](LICENSE) with the [AI Attribution Addendum](LICENSE-ADDENDUM.md). Redistributions, modified or not, must keep the credits in [NOTICE](NOTICE), including those for the project's AI collaborators.

Mortal Kombat is a trademark of Warner Bros. Entertainment Inc. This project is not affiliated with or endorsed by Warner Bros., NetherRealm Studios, Midway, Eurocom or GOG, and it contains no game data.
