# OpenMK4 handoff, December 2026

Andrei started OpenMK4 on 16 December 2026. Read [AGENTS.md](../AGENTS.md) before contributing, and [Direction](../AGENTS.md#direction-openjkdf2-style) before anything else. The plan is in [game-plan.md](game-plan.md).

## Why this project

While planning [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold), Andrei bought MK4 on GOG to use as a reference for Gold's engine, and asked whether anyone had decompiled MK4 for the PC. Someone had: mk4decomp is a complete matching decompilation, and a fork of it runs the game on AmigaOS and Linux. Both keep the original's memory layout and need `MK4.EXE` at every start ([prior art](game-plan.md#prior-art)). Andrei's call: learn from them, but do our own, OpenJKDF2-style, as OpenOutwars is.

## The approach

- **Hook, replace, then stand alone**, as in OpenOutwars: a proxy DLL runs our C inside the original 32-bit executable, each replacement checked against the original; then a 64-bit standalone engine with its own structures ([game plan](game-plan.md)).
- **One repository**, with no toolkit submodule.
- **Licence:** the OpenOutwars arrangement: Apache-2.0 plus the AI Attribution Addendum, with the AI collaborators credited in `NOTICE`. mk4decomp is MIT, so its names and notes can guide us, and any code adapted from it keeps its notice ([AGENTS.md](../AGENTS.md#learning-from-other-projects)).

## Where things stand

- **The repository**: README, rules, licence, `.gitignore`, the game plan and this note. No tools, data or code yet.
- **Andrei's copies**, in `E:\OpenMK4-work` on his PC (16 December), none of it in any repository:
  - `Mortal Kombat 4 (USA).zip`, 506,458,433 bytes: the 1998 PC CD as a Redump-style image, 15 tracks (track 1 `MODE1/2352` data, tracks 2 to 15 audio) and a cue sheet. The cue sheet is also extracted beside the zip.
  - `setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`, 413,788,392 bytes: GOG's offline installer, downloaded from Andrei's GOG library by Red the same night.
- Nothing has been hashed, extracted or installed yet.

## Open questions for Andrei

1. **The reference executable.** Proposed: the CD's `MK4.EXE`, if its MD5 matches mk4decomp's target (`a3d2bf7f1222e5fcf8df93c7d8d8b5cf`); otherwise decide between the CD and GOG builds once both are hashed ([game plan](game-plan.md#which-executable)).
2. **Goals: set.** Andrei set them on 16 December 2026: SDL3, modern netcode for online play, higher resolutions and widescreen, custom textures, mouse and keyboard ([game plan](game-plan.md#andreis-goals)). Modding and HD sound packs are likely but not yet set.
3. **Contact.** Whether to send Nathan Casabieille and mariuszk911 a direct message about OpenMK4 (Andrei prefers a direct message to an unsolicited GitHub issue).

## Next, in order

Steps 1 to 3 are handed to Muse Code in [handoff-muse-2026-12-16.md](handoff-muse-2026-12-16.md).

1. **Hash both executables.** Pull `MK4.EXE` from the CD image's data track and from the GOG installer (`innoextract -e -d mk4-gog setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`), outside any checkout. Record SHA-256 and MD5 for every file in `data/known-files.json`, and list what GOG added (wrappers, patched files, OGG music).
2. **Choose the reference** (question 1) and write it into [AGENTS.md](../AGENTS.md#addresses).
3. **`tools/mk4_inspect.py`**: read-only report of an install, CD image or GOG installer against `data/known-files.json`.
4. **Seed `symbols/mk4.csv`** from mk4decomp's names for the reference executable, each marked as theirs.
5. **Record the first traces** from the unmodified game: a scripted arcade fight and a two-player fight.
6. **The proxy DLL**: pick the DLL to stand in for, and make the first replacement a small, well-understood function, checked live against the original.

## Publishing

Published on 16 December 2026: [CodaLilitari/OpenMK4](https://github.com/CodaLilitari/OpenMK4), public. Red created the repository through Andrei's browser and pushed from the cloud workspace. No GitLab mirror yet.

## Setting up

- Keep the game files and everything extracted from them outside the checkout.
- No build yet. Phase 2 will add the 32-bit Windows build of the proxy DLL; Phase 4 the 64-bit SDL3 build.
