# Running the original (M4 — blocked on one registry value)

Status: **the install folder is ready, but the game stops at its own
install check**. Everything below is measured on this PC (Windows,
medium-integrity shell); the one remaining step needs an elevated
registry write to HKLM, which the Phase 1 handoff reserves for
Andrei's go-ahead. Nothing system-wide has been changed.

## The install folder

`E:\OpenMK4-work\install\` holds a straight copy of the CD's `DATA\`
contents (37 files, 271,626,416 bytes): `MK4.EXE` (SHA-256
`45791cdf…40f5`, re-verified after copying), `FILESYS.DAT` and the 35
`.ECM` movies. The CD's `SETUP.EXE` was not run.

## The check that stops it

Launching `MK4.EXE` from that folder opens the game's window and
immediately blocks on its dialog (class `#32770`, title
"Mortal Kombat 4 Error"):

> Mortal Kombat 4 is not installed.
> Run SETUP from the CD.

Evidence trail:

- `CheckInstallPath` (CD `0x004AC9F0`, `likely` in
  [symbols/mk4_cd.csv](../symbols/mk4_cd.csv)) calls
  `RegOpenKeyExA(0x80000002, "Software\\GT Interactive\\Mortal Kombat 4\\1.00", …)`
  — `0x80000002` is `HKEY_LOCAL_MACHINE`, pushed at `0x004ACA0C`; the
  key string is at `0x004F2700`. It then reads the `Path` value and
  `SetCurrentDirectoryA`s into it. There is no HKCU fallback in the CD
  build, so the handoff's "registry under HKCU only" cannot be met as
  stated for this build.
- The gate is three-stage (`ValidateInstall`, CD `0x004AD010`):
  stage 1 is the lookup above; stage 2 rejects non-`DRIVE_FIXED`
  exe drives; stage 3 reads a 588-byte `Config` value from the same
  key and hash-checks it, falling back to defaults on mismatch
  (mk4decomp's `analysis/notes/install.md` maps the same chain for its
  build). We are stopped at stage 1; stages 2–3 are untested here.
- All four candidate keys are absent on this PC (queried
  `HKLM\SOFTWARE\GT Interactive\…`, `…\Wow6432Node\…`, and both HKCU
  spellings — nothing).

## The HKCU-only route, tried and disproven

A 1998 32-bit exe reads HKLM through two compatibility layers —
Wow6432Node redirection and UAC registry virtualization (per-user,
under `HKCU\Software\Classes\VirtualStore`) — so one route stays
within HKCU in principle. It doesn't work, proved twice:

1. Seeded `VirtualStore\MACHINE\SOFTWARE\Wow6432Node\GT Interactive\
   Mortal Kombat 4\1.00\Path` (and the no-Wow6432Node spelling) under
   HKCU: the game shows the same dialog.
2. A 15-line 32-bit probe (MSVC x86, no manifest) confirms
   `TokenVirtualizationEnabled = 1` yet
   `RegOpenKeyExA(HKLM, …)` still returns `ERROR_FILE_NOT_FOUND`:
   a key that exists only in the VirtualStore is not served to a
   read-only open. The seeded keys were removed again.

## The one step that unblocks it

Create, elevated, exactly:

```
HKLM\SOFTWARE\Wow6432Node\GT Interactive\Mortal Kombat 4\1.00
    Path    REG_SZ    E:\OpenMK4-work\install
```

(`reg add` from an administrator shell; the 32-bit game is redirected
to the Wow6432Node view automatically.) The game's own
`Config_SaveToRegistry` (CD `0x004AD1B0`, confirmed) also writes its
588-byte `Config` value to this key when settings are saved; running
unelevated, that write may virtualize into the per-user VirtualStore
or fail quietly — to be observed on the first successful run, not
assumed. The alternative is running the CD's `SETUP.EXE` elevated
(unknown further changes; decline its DirectX 5 / 3dfx offers).

## Still unknown (next time)

- Behavior past stage 1: the fixed-drive check (E: is fixed, fine)
  and the missing-`Config` path.
- Which renderer comes up by default (software vs DirectDraw/Glide)
  and whether the 1998 DirectDraw path is happy on this Windows —
  the window at 330×273 behind the dialog tells us nothing yet.
- The separate exe-integrity self-check (`Helper_ComputeExeHash`,
  run at audio init): our M5 hook must leave the exe file untouched.
  It does — detours are in-memory only.
