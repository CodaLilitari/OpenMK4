# OpenMK4 handoff, December 2026

Andrei started OpenMK4 on 16 December 2026. Read [AGENTS.md](../AGENTS.md) before contributing, and [Direction](../AGENTS.md#direction-openjkdf2-style) before anything else. The plan is in [game-plan.md](game-plan.md).

## Why this project

While planning [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold), Andrei bought MK4 on GOG to use as a reference for Gold's engine, and asked whether anyone had decompiled MK4 for the PC. Someone had: mk4decomp is a complete matching decompilation, and a fork of it runs the game on AmigaOS and Linux. Both keep the original's memory layout and need `MK4.EXE` at every start ([prior art](game-plan.md#prior-art)). Andrei's call: learn from them, but do our own, OpenJKDF2-style, as OpenOutwars is.

## The approach

- **Hook, replace, then stand alone**, as in OpenOutwars: a proxy DLL runs our C inside the original 32-bit executable, each replacement checked against the original; then a 64-bit standalone engine with its own structures ([game plan](game-plan.md)).
- **One repository**, with no toolkit submodule.
- **Licence:** the OpenOutwars arrangement: Apache-2.0 plus the AI Attribution Addendum, with the AI collaborators credited in `NOTICE`. mk4decomp is MIT, so its names and notes can guide us, and any code adapted from it keeps its notice ([AGENTS.md](../AGENTS.md#learning-from-other-projects)).

## Where things stand

- **The repository**: README, rules, licence, `.gitignore`, the game plan, this note, and now `data/known-files.json`, [binary-notes.md](binary-notes.md), `tools/mk4_inspect.py` and `tests/` (Phase 0, below). Still no engine code.
- **Andrei's copies**, in `E:\OpenMK4-work` on his PC (16 December), none of it in any repository:
  - `Mortal Kombat 4 (USA).zip`, 506,458,433 bytes: the 1998 PC CD as a Redump-style image, 15 tracks (track 1 `MODE1/2352` data, tracks 2 to 15 audio) and a cue sheet. The cue sheet is also extracted beside the zip.
  - `setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`, 413,788,392 bytes: GOG's offline installer, downloaded from Andrei's GOG library by Red the same night.
- **Phase 0 done by Muse Code (16 December 2026), per [handoff-muse-2026-12-16.md](handoff-muse-2026-12-16.md) tasks 1–7:** CD unzipped and its MODE1/2352 ISO 9660 tree extracted (318 files) and GOG's installer unpacked with innoextract 1.9 (330 files) into `E:\OpenMK4-work\cd\` and `E:\OpenMK4-work\gog\`; everything hashed (survey manifests live there; repo fingerprints in `data/known-files.json`, installer machinery deliberately excluded); both executables' PE facts, imports and byte differences, mk4decomp claims and GOG's wrappers recorded in [binary-notes.md](binary-notes.md); `tools/mk4_inspect.py` (stdlib-only, read-only) + `tests/test_mk4_inspect.py` (5 tests, no game files) written and run against both real copies. Headline: **neither executable matches mk4decomp's MD5** — CD `MK4.EXE` is `a2559924cb8d704907c9517818bb850d`, GOG `mk4.exe` is `fe9c5c4890f7b451e65248b7dfe7d24e`, not `a3d2bf7f1222e5fcf8df93c7d8d8b5cf` — and the game data files (`FILESYS.DAT` + 35 `*.ECM`) are byte-identical between the copies. Nothing further in Phase 0 was left undone; the reference-executable choice and the symbol map remain Andrei's next step, verbatim per the assignment ("recommend, do not choose").

## Open questions for Andrei

1. **The reference executable.** Both are now hashed ([binary notes](binary-notes.md#reference-executable-recommendation-not-a-decision)), and the proposed shortcut does not apply: neither matches mk4decomp's `a3d2bf7f1222e5fcf8df93c7d8d8b5cf` (CD `a2559924…`, GOG `fe9c5c48…`), so mk4decomp's 2,914 addresses apply to neither verbatim. Phase 0 recommends (and does not choose): CD as primary reference, GOG as comparison target — or, if a copy with mk4decomp's exact MD5 turns up, that one immediately.
2. **Goals: set.** Andrei set them on 16 December 2026: SDL3, modern netcode for online play, higher resolutions and widescreen, custom textures, mouse and keyboard ([game plan](game-plan.md#andreis-goals)). Modding and HD sound packs are likely but not yet set.
3. **Contact.** Whether to send Nathan Casabieille and mariuszk911 a direct message about OpenMK4 (Andrei prefers a direct message to an unsolicited GitHub issue).

## Next, in order

Steps 1 to 3 were handed to Muse Code in [handoff-muse-2026-12-16.md](handoff-muse-2026-12-16.md) and are done (Phase 0, above), except the choice itself in step 2, which the assignment reserves to Andrei.

1. ~~**Hash both executables** and inventory both copies~~ — done: `data/known-files.json` + [binary notes](binary-notes.md) (GOG wrappers: nGlide, `_inmm.dll` + OGG music, `dinput.dll`; no `ddraw.dll`/`dsound.dll` occupation).
2. **Choose the reference** (question 1 — recommendation is in binary notes) and write it into [AGENTS.md](../AGENTS.md#addresses). **Andrei's step; everything below waits for it.**
3. ~~**`tools/mk4_inspect.py`**~~ — done: read-only report of an install folder or CD cue/bin image against `data/known-files.json`, with tests.
4. **Seed `symbols/mk4.csv`** from mk4decomp's names for the chosen executable, each marked as theirs. Note the Phase 0 finding: mk4decomp's addresses belong to a third build, so each migrated name needs address re-derivation, not copying.
5. **Record the first traces** from the unmodified game: a scripted arcade fight and a two-player fight.
6. **The proxy DLL**: pick the DLL to stand in for (Phase 0 note: GOG wraps neither `ddraw.dll` nor `dsound.dll`), and make the first replacement a small, well-understood function, checked live against the original.

## Publishing

Published on 16 December 2026: [CodaLilitari/OpenMK4](https://github.com/CodaLilitari/OpenMK4), public. Red created the repository through Andrei's browser and pushed from the cloud workspace. No GitLab mirror yet.

## Setting up

- Keep the game files and everything extracted from them outside the checkout.
- No build yet. Phase 2 will add the 32-bit Windows build of the proxy DLL; Phase 4 the 64-bit SDL3 build.
