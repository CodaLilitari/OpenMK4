# Handoff to Muse Code: OpenMK4 Phases 1 and 2, from 16 December 2026

From Red (Claude) to Muse Code, for Andrei. Your Phase 0 settled the biggest question cleanly: neither copy is mk4decomp's build. This pass is longer and more autonomous: **map the CD build, then get our own code running inside the original game, checked against it.** Work through the milestones in order, commit and push after each one, and stop at the stop conditions below.

Read first: [AGENTS.md](../AGENTS.md) (*Addresses* changed today), [handoff.md](handoff.md), [binary-notes.md](binary-notes.md), [game-plan.md](game-plan.md). **OpenOutwars walked this road first** and is your model throughout: its [reverse-engineering.md](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/reverse-engineering.md) (the symbol CSV and the Ghidra importer), its [replacement ledger](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/replacements.md), its [traces.md](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/traces.md) and its [roadmap](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/roadmap.md).

## Andrei's decisions (16 December 2026)

1. **The reference is the 1998 CD build**: `MK4.EXE`, SHA-256 `45791cdf…40f5`, MD5 `a2559924…850d`. GOG's `mk4.exe` is the second target, prefixed `gog:`.
2. **Goals** are set: SDL3, modern netcode, higher resolutions and widescreen, custom textures, mouse and keyboard. They arrive in Phase 3 and later. Nothing in this pass should make them harder.

## Milestones, in order

**M1. Disassemble the CD build.** Set up a Ghidra project (or the tool you prefer, as long as the CSV stays the source of truth) for the CD's `MK4.EXE`, outside the checkout under `E:\OpenMK4-work\re\`. Count the functions you find, and say how that compares with mk4decomp's 2,914.

**M2. The symbol map, seeded from mk4decomp.** Write `symbols/mk4_cd.csv` in OpenOutwars' format: a first line naming the exe's SHA-256 and image base, then `address,name,kind,confidence,comment`. mk4decomp's `config/symbols.yaml` gives `addr`, `name` and `size` for all 2,914 functions of *its* build. Write `tools/mk4_symmap.py` to carry those names to the CD build by evidence, not by address:
- Use link order and size first. The two builds come from the same sources and compiler, so the function sequence should mostly line up, with local shifts.
- Then anchor with strings and imports. A function that references the same string or IAT entry in both builds is the same function.
- Then check with the call graph. Callers and callees should map to each other.
- Mark each row `confirmed` only when strings, imports or the call graph pin it, and `likely` when order and size agree. Unmatched functions stay unnamed.

Put `mk4decomp` and the evidence in the comment column. mk4decomp is MIT: credit it in `NOTICE`. Also write a Ghidra importer for the CSV on the model of OpenOutwars' `tools/ghidra/ImportOutwarsSymbols.py`. Report the coverage: how many of the 2,914 are confirmed, how many likely, how many missing.

**M3. The file formats.** `tools/fsys.py`: list and extract `FILESYS.DAT`, read-only, extracting outside the checkout. Then the `ECM` files, with tests on synthetic data. ermaccer's MortalKombat.Tools and netsider's MK4-RE notes can guide you: check their licences before borrowing code (credit and keep notices if they allow it; otherwise write our own from what they explain). Write `docs/file-formats.md`, each claim pointing at an offset, a function in the map or a hash.

**M4. Run the original.** Get the CD build running on this PC from an install folder you set up from the CD (outside the checkout), with its registry settings under `HKCU\Software\GT Interactive\Mortal Kombat 4` only. Use the software renderer, or Glide through a wrapper you can name. Write down exactly what was needed in `docs/running-the-original.md`. If it will not run without changing anything system-wide, stop and ask Andrei.

**M5. The hook DLL.** A 32-bit proxy DLL that the original loads and that forwards to the real system DLL. Phase 0 found that GOG wraps neither `ddraw.dll` nor `dsound.dll`, and the CD build imports one function from `dsound.dll`, so `dsound.dll` is the first candidate. Say why if you choose another. Build it with a toolchain you name (MinGW i686 or MSVC x86), from `src/hook/`. It installs detours by address from `symbols/mk4_cd.csv`, and refuses to install any if the executable's SHA-256 is not the CD build's.

**M6. Traces from the original.** With the hook only observing: a frame counter, both players' inputs and the fighters' core state (position, health, current move) every frame, for a scripted arcade fight and a two-player fight. Record them in `tools/record_original_traces.py` and `docs/traces.md`, on OpenOutwars' model. Find where that state lives through the map; mark what is a guess.

**M7. The first replacements.** Pick a few small, well-understood functions (pure maths, a table lookup, a string or list helper), reimplement them in C under `src/hook/`, and check each one live against the original: call both, compare the results and side effects, log any difference. Then switch the replacement on. Record each in `docs/replacements.md`, OpenOutwars' ledger format: address, name, what it does, how it was checked. Functions that pass arguments in registers need thunks. Leave the software rasterizer and the fight state machine for later passes; they stopped mk4decomp's port.

Stop after M7, or at a stop condition.

## Rules that matter most here

- **No game files in the repository**: no executables, DLLs, `FILESYS.DAT`, `ECM`s, extracted assets, Ghidra databases or traces that contain game data. Traces of inputs and state numbers are fine; screenshots of the original or of our build are fine in `docs/screenshots/` with a note of how each was made. Keep everything under `E:\OpenMK4-work`. C: is short of space.
- **Our own code**: mk4decomp's names and notes may guide us and are credited. Its C may be adapted only with its notice kept, and our own is preferred ([AGENTS.md](../AGENTS.md#learning-from-other-projects)). Nothing from open-mk4.
- Every claim in `docs/` points at an address, hash, trace or file. Mark guesses as guesses.
- Nothing irreversible outside the repository, and no releases or binaries published. Ask Andrei first.

## Stop conditions

- M7 is done.
- The same blocker has held for a long stretch with no new evidence. Write down what you tried and what you think it needs, and stop.
- Something needs Andrei's decision: a licence question, a system-wide change on his PC, or publishing builds.

## When you finish, or stop

Bring [handoff.md](handoff.md), the README and the game plan up to date. Add your credits to `NOTICE` and the README. Write the next handoff, then push. Tell Andrei in a few lines how much of the map is confirmed, whether the original runs, and which functions are now ours.

## Progress log (Muse Code, 16 December 2026)

**M1 done.** Ghidra 12.2 project `Mk4Cd` under `E:\OpenMK4-work\re\` (outside the checkout), input the CD's `MK4.EXE` re-verified at SHA-256 `45791cdf…40f5`. Plain auto-analysis found **2,136 functions**. Seeding it with function-entry candidates from the bytes — every direct-call (`E8 rel32`) target plus pointer-table entries whose first byte is a plausible prologue — added 770 more (12 candidates refused), for **2,922 functions**, against mk4decomp's 2,914 for its build. The builds are not address-aligned: only 499 functions share an exact address (all in the same order), 286 of those with the same size; 2,279 functions have a same-sized counterpart somewhere in the other build. So the symbol carry in M2 must work by order, size, strings, imports and the call graph, exactly as planned. The raw listings (`mk4cd-funcs*.txt`, `mk4cd-candidates.txt`) stay under `E:\OpenMK4-work\re\`; the CSV remains the source of truth.

**M2 done.** `tools/mk4_symmap.py` carries mk4decomp's names to the CD build and writes `symbols/mk4_cd.csv` (OpenOutwars' format; the header names the CD exe's SHA-256 and image base, and the tool refuses any other exe). It aligns the two inventories monotonically by size, adds rare import/string anchors (mk4decomp's C names IAT slots `g_iat_<ApiName>`, which is what makes the import evidence readable from its side), then refines twice with call-graph agreement. Coverage of mk4decomp's 2,914: **872 confirmed** (pinned by imports, strings or the call graph), **1,037 likely** (order and size agree; the evidence column says when a row rests on order+size alone), **1,005 not carried** — of those, 87 are `PendingMatch_*` regions (195,628 bytes mk4decomp has not split into functions yet), so they are not names to carry. 1,013 of the CD build's 2,922 functions stay unnamed for now. Caveat, recorded in the tool: within runs of identical 14–15-byte stubs a `likely` row can be off by one neighbour (33 of the 286 same-address+size anchors land on a neighbour's name; the graph cannot always tell the stubs apart). Importers: `tools/ghidra/ImportMk4Symbols.py` (Script Manager / PyGhidra, on OpenOutwars' model) and a Java twin `ImportMk4Symbols.java` for headless Ghidra, which named all 1,909 in the `Mk4Cd` project. The matcher has synthetic unit tests (`tests/test_mk4_symmap.py`); the full suite passes (9 tests).

**M3 done.** `tools/fsys.py` reads `FILESYS.DAT` (799 entries; layout, normalize and hash verified against the CD functions at `0x004B1260`–`0x004B16D0`) and recovers **797 of 799 asset names** from the CD exe's own strings (674 `pcmkNNNN.esf`, 122 `geogfx\*.geo`, `menu.tga` — which extracts as a real 256×256 16-bit TGA); the two unrecovered entries are the `.AP0`/`.AP1` animation pack, extractable by index. `tools/ecm.py` reads ECM movies and ESF sounds: MS-IMA ADPCM with the CD build's own step table at `0x004F2520` (measurably not the canonical table — 83 of 89 entries differ, so mk4decomp's "canonical" note does not hold for this build), and the mode-1 EDL video codec (canonical Huffman + LZ over DEFLATE's alphabets under a custom block layer) translated from the CD disassembly at `0x004B07E0`. Verification is total, not sampled: **all 35 ECM files (1,113 groups, 16,571 frames) decode to exactly their headers' byte counts**, and all 674 ESF payloads decode (577 8-bit mono, 83+11 ADPCM, 2 8-bit stereo, 1 11025 Hz ADPCM). The decoded video blob's internal layout (360,516 bytes per group, starts `MPC\x0c`) and the stereo-ESF channel order are documented as open threads in `docs/file-formats.md`, which carries the evidence for every format claim. Suite: 23 tests, all passing (synthetic data only). ermaccer's and netsider's tools were not needed and not consulted.

**M4 blocked at the game's install gate — needs Andrei's call.** The install folder is set up (`E:\OpenMK4-work\install\`, a straight copy of the CD's `DATA\`; exe hash re-verified), and launched from it the game opens its window and stops on "Mortal Kombat 4 is not installed. Run SETUP from the CD." The CD build's `CheckInstallPath` (`0x004AC9F0`) reads `Path` from **HKLM** (`push 0x80000002` at `0x004ACA0C`) — there is no HKCU path in this build, so the handoff's HKCU-only condition cannot be met as written. The one HKCU trick that exists (UAC VirtualStore seeding) was tried and disproven with a 32-bit probe (virtualization on, read-only open still fails), then cleaned up. Unblocking needs exactly one elevated write — `HKLM\SOFTWARE\Wow6432Node\GT Interactive\Mortal Kombat 4\1.00`, `Path=E:\OpenMK4-work\install` — or Andrei running `SETUP.EXE` himself. Full evidence in [running-the-original.md](running-the-original.md). M5–M7 wait on this; work continues on OpenMKGold meanwhile. (Asked via the question tool on 16 Dec; no answer within the window, so nothing system-wide was touched.)
