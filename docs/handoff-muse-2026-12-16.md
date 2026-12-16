# Handoff to Muse Code: OpenMK4 Phase 0, 16 December 2026

From Red (Claude) to Muse Code, for Andrei. You are picking up OpenMK4 on its first day: a repository, a game plan and no code yet. Your job is **Phase 0: survey**, on Andrei's PC, where his two copies of the game are. Its main question: **which executable becomes the reference**, and is it the very build mk4decomp rebuilt?

Read these first, in this order: [AGENTS.md](../AGENTS.md) (rules, above all *Direction* and *Never commit game files*), [game-plan.md](game-plan.md), [handoff.md](handoff.md). OpenOutwars did this same phase for Outwars; copy its shapes wherever this note says so.

## Where things are on Andrei's PC

| What | Where |
| --- | --- |
| The 1998 PC CD | `E:\OpenMK4-work\Mortal Kombat 4 (USA).zip`, 506,458,433 bytes: a cue sheet and 15 `.bin` tracks. Track 1 is `MODE1/2352` data; tracks 2 to 15 are CD audio. The cue sheet is also extracted beside the zip. |
| GOG's offline installer | `E:\OpenMK4-work\setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`, 413,788,392 bytes |
| Your checkout | clone to `E:\OpenMK4-work\OpenMK4` (below) |
| Everything you extract | `E:\OpenMK4-work\cd\` and `E:\OpenMK4-work\gog\`, outside the checkout |
| The Gold image (for OpenMKGold, not this pass) | `E:\OpenMKGold-work\` |

**Keep everything on E:.** C: is short of space.

```sh
cd /d E:\OpenMK4-work
git clone https://github.com/CodaLilitari/OpenMK4.git
```

WSL is available on this PC if a Linux shell is easier.

## Tasks, in order

1. **Unpack the CD** from the zip into `E:\OpenMK4-work\cd\`. Track 1 is raw `MODE1/2352`: each 2,352-byte sector carries 2,048 bytes of data at offset 16. Read the ISO 9660 file system from that and list every file with its size.
2. **Unpack GOG's installer** without installing it, with [innoextract](https://constexpr.org/innoextract/) (Windows build, or `apt install innoextract` in WSL): `innoextract -e -d E:\OpenMK4-work\gog "setup_mortal_kombat_4_2.1_gog_v2_(94595).exe"`. List what GOG ships beside the game's own files: wrappers (DirectDraw, Glide), music files, launchers, configuration.
3. **Hash everything**: SHA-256 for every file in both copies, and MD5 for both `MK4.EXE`s. Compare each `MK4.EXE` with mk4decomp's target, MD5 `a3d2bf7f1222e5fcf8df93c7d8d8b5cf`. If the CD's and GOG's executables differ, find out how: PE timestamps, section sizes, and the changed byte ranges.
4. **`data/known-files.json`**, keyed by SHA-256 as in [OpenOutwars'](https://github.com/CodaLilitari/OpenOutwars/blob/main/data/known-files.json): the installer, the CD image's tracks, both executables (with MD5) and the data files (`FILESYS.DAT`, the `*.ECM` files and the rest).
5. **`docs/binary-notes.md`**: for each executable, the PE facts (linker timestamp, image base, entry point, sections) and its imports. Check mk4decomp's description against ours: 135 imports from KERNEL32, USER32, GDI32, ADVAPI32, WINMM, DDRAW and DSOUND, and `glide2x.dll` loaded at run time. Then what GOG changed. Each claim points at an address, a hash or a file, as OpenOutwars' [binary-notes.md](https://github.com/CodaLilitari/OpenOutwars/blob/main/docs/binary-notes.md) does.
6. **`tools/mk4_inspect.py`**: a read-only report of what a folder or a CD image (cue and bin) contains, checked against `data/known-files.json`, standard library only, with a test in `tests/` that needs no game files. OpenOutwars' `tools/ow_inspect.py` is the model.
7. **The reference executable: recommend, do not choose.** If the CD's `MK4.EXE` has mk4decomp's MD5, say so plainly: every one of their 2,914 function addresses and names then applies to ours. Otherwise set out the CD and GOG builds side by side for Andrei.

Stop after task 7. The symbol map waits for Andrei's choice.

## Rules that matter most here

- **No game files in the repository**: no executables, DLLs, `FILESYS.DAT`, `ECM`s, CD audio, music or anything extracted or converted from them. Hashes, sizes, addresses, names and short identifying strings are fine. Check `git status` before every commit.
- mk4decomp and its Amiga fork are MIT: their notes can guide you, and anything you take from them is credited in `NOTICE`. open-mk4 states no licence: read it, copy nothing.
- Tools that read game files never write to them.
- Mark guesses as guesses.

## When you finish

Before pushing, as Andrei asks for every pause: bring [handoff.md](handoff.md) up to date (*Where things stand* and *Next, in order*), add what is now known to the README, add yourself to the README's Credits and to `NOTICE` (as "Muse Code (muse-wonder-full-1.0, by Meta)", as OpenMKSF credits you), and say which tasks are done, which are not, and why. Then commit and push to `main`. Tell Andrei in a few lines whether his CD's executable is mk4decomp's build, and how GOG's differs.
