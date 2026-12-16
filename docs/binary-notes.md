# Binary notes: `MK4.EXE` (1998 CD) and `mk4.exe` (GOG 2.1 v2)

Everything here was read read-only from the two executables fingerprinted in
[data/known-files.json](../data/known-files.json) during the Phase 0 survey
(16 December 2026), cross-checked by three independent stdlib PE readers plus
`Get-FileHash`. No reference executable has been chosen yet (see the
recommendation at the end), so addresses always say which build they belong
to: plain `0x...` below means a virtual address in the build named in that
row or paragraph (image base `0x400000` in both); file offsets are labelled
"file". Guesses are marked as guesses.

## The two executables

| | CD build | GOG build |
|---|---|---|
| File | `DATA/MK4.EXE` on the CD | `mk4.exe` at the GOG install root |
| Size | 1,182,720 bytes | 1,168,896 bytes |
| SHA-256 | `45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5` | `ee349a252fc5d6790cc324ac0ba2fb9ca35ab62bf0c682bfd7d5fd0a106d8235` |
| MD5 | `a2559924cb8d704907c9517818bb850d` | `fe9c5c4890f7b451e65248b7dfe7d24e` |
| PE timestamp (COFF) | `0x358A78AE` = 1998-06-19T14:41:50Z | `0x35896C87` = 1998-06-18T19:37:43Z |
| Entry point | VA `0x4C56D0` (RVA `0xC56D0`) | VA `0x4C5240` (RVA `0xC5240`) |
| Header CheckSum | `0x00000000` | `0x001264A8` |
| Sections | 4 | 5 (adds `.rdata2`) |
| Imports | 139 functions, 7 DLLs (real `WINMM.dll`) | 126 functions, 7 DLLs (`_INMM.dll` in place of `WINMM.dll`) |

Both are PE32 i386 (machine `0x014C`, optional-header magic `0x010B`), PE
header at file `0xB0`, `SizeOfHeaders 0x400`, subsystem 2 (Windows GUI), no
overlay, no certificate, no exports, no debug directory. Neither MD5 equals
mk4decomp's target `a3d2bf7f1222e5fcf8df93c7d8d8b5cf`
([game plan, Prior art](game-plan.md#prior-art)): **neither copy on hand is
mk4decomp's build**, so its function addresses cannot be applied verbatim to
either one.

## Toolchain: Microsoft Visual C++ 5.0 family

Evidence, identical in kind in both executables:

- Optional-header linker version **5.10** (the VC++ 5.0-era linker; VC++ 6.0
  stamps 6.00).
- Rich header: decoded `DanS` at file `0x80`, `Rich` at file `0xA0`, XOR key
  `0x000C0D88` in both; entries compid `0x00060684` x1 and `0x00000000` x439
  (CD) / x377 (GOG). Same toolchain fingerprint; the count gap fits the
  different code sizes.
- Statically linked MSVC CRT (no `MSVCRT` import): the string
  `Microsoft Visual C++ Runtime Library` in `.rdata` at CD file `0xD02BC`
  (VA `0x4D0EBC`), GOG file `0xCDC8C` (VA `0x4CEE8C`).

So "Visual C++ 5.0" is corroborated for both builds. The "SP3" part of
mk4decomp's claim is **not pinned** by anything extracted here; no
service-pack-level evidence was taken (open question below).

## Sections

Raw file ranges are `PointerToRawData/SizeOfRawData`; RVA is
`VirtualAddress`.

| Section | CD raw (RVA) | GOG raw (RVA) |
|---|---|---|
| `.text` | `0x400/0xCF000` | `0x400/0xCCA00` |
| `.rdata` | `0xCF400/0x2600` (RVA `0xD0000`) | `0xCCE00/0x1C00` (RVA `0xCE000`) |
| `.data` | `0xD1A00/0x4EC00` (RVA `0xD3000`, vsize `0xACBDB8`) | `0xCEA00/0x4E000` (RVA `0xD0000`, vsize `0xACC000`) |
| `.rsrc` | `0x120600/0x600` (RVA `0xB9F000`, vsize `0x508`) | `0x11CA00/0x800` (RVA `0xB9C000`, vsize `0x1000`) |
| `.rdata2` | — | `0x11D200/0x400` (RVA `0xB9D000`, vsize `0x300`, chars `0xC0000000`) |

`SizeOfImage` is `0xBA0000` (CD) vs `0xB9E000` (GOG); COFF characteristics
`0x010F` (CD) vs `0x012F` (GOG, adding `0x20`); import directories at RVA
`0xD1890`/160 with IAT `0xD0000`/584 (CD) vs `0xCF038`/160 with IAT
`0xCE000`/532 (GOG).

GOG's `.rdata2` has 264 of 1024 raw bytes nonzero (file
`0x11D200..0x11D464`) and no printable strings of 4+ chars. Its purpose was
not determined — guess: later patch/added data. It needs a code-reference
search in Phase 1.

## Imports by purpose

Counts per DLL (full ordered lists with IAT addresses were recorded in the
Phase 0 survey outside this repo):

| DLL | CD | GOG | Purpose |
|---|---:|---:|---|
| KERNEL32 | 75 | 62 | Win32 core, statically-linked-CRT support, `LoadLibraryA`/`GetProcAddress` |
| USER32 | 39 | 39 | Window, input messages |
| GDI32 | 6 | 6 | GDI |
| ADVAPI32 | 5 | 5 | Registry |
| WINMM / `_INMM.dll` | 11 (WINMM) | 11 (`_INMM.dll`) | CD audio (MCI), timers, joystick, aux volume |
| DDRAW | 2 | 2 | `DirectDrawCreate`, `DirectDrawEnumerateA` |
| DSOUND | 1 | 1 | `DirectSoundCreate` |

Decisive IAT addresses: `DirectDrawCreate` CD VA `0x4D0018`, GOG `0x4CE01C`;
`DirectDrawEnumerateA` CD `0x4D001C`, GOG `0x4CE018`; `DirectSoundCreate` CD
`0x4D0024`, GOG `0x4CE024`. By function name, GOG's 126 imports are a strict
subset of the CD's 139: the 11 multimedia names move unchanged from
`WINMM.dll` to GOG's `_INMM.dll` wrapper, and 13 CD-only KERNEL32 names are
absent in GOG (`DeleteCriticalSection`, `EnterCriticalSection`,
`InitializeCriticalSection`, `LeaveCriticalSection`, `GetCurrentThreadId`,
`GetLocaleInfoA`, `GetLocaleInfoW`, `InterlockedDecrement`,
`InterlockedIncrement`, `SetLastError`, `TlsAlloc`, `TlsGetValue`,
`TlsSetValue`).

**Glide is loaded at run time in both builds.** Neither import table lists
`glide2x.dll`. The string occurs once per exe, in `.data`, next to a
decorated Glide name: CD `glide2x.dll` file `0xF17A0` (VA `0x4F2DA0`),
`_grAlphaBlendFunction@16` file `0xF1784`; GOG file `0xEE7B8`
(VA `0x4EFDB8`), `_grAlphaBlendFunction@16` file `0xEE79C`. Loader imports
are present (CD `LoadLibraryA` IAT `0x4D0080`, `GetProcAddress` `0x4D0084`;
GOG `0x4CE04C` / `0x4CE05C`). That the surrounding 29 `_gr` and 5 `@16`
strings form a `GetProcAddress` name table is an inference from counts and
context, not a traced call site.

CD-check strings fingerprint the builds: CD has `RESCAN CD` (VA `0x4F3F68`)
and `INSERT THE GAME CD` (VA `0x4F3F74`); GOG keeps `RESCAN CD`
(VA `0x4F0F80`) but the next string reads `INERT THE GAME CD` — the `S` is
missing. Whether that is a Sold-Out-era source typo or a later 1-byte edit
is a guess.

## mk4decomp claims checked against both executables

The "claim" column is what [the game plan](game-plan.md#what-we-know-about-mk4exe)
recorded from mk4decomp's notes before either exe was hashed.

| Claim | CD build | GOG build | Evidence |
|---|---|---|---|
| Built with MSVC 5.0 SP3 | VC++ 5.0 family corroborated; SP3 not pinned | Same | Linker 5.10; Rich `DanS`@file `0x80`, key `0x000C0D88`; CRT string CD VA `0x4D0EBC` / GOG `0x4CEE8C` |
| Image base `0x400000` | Verified | Verified | Optional header `ImageBase` in both (`45791cdf...`, `ee349a25...`) |
| Entry point `0x4C6CB0` | Refuted: `0x4C56D0` (−`0x15E0`) | Refuted: `0x4C5240` (−`0x1A70`) | `AddressOfEntryPoint` RVA `0xC56D0` / `0xC5240` |
| 135 imports from 7 DLLs | 139 from the same 7 DLLs | 126 from 7 DLLs (`_INMM` for `WINMM`) | Import tables; 135 matches neither build |
| DDRAW two functions, DSOUND one | Verified | Verified | IAT VAs in "Imports by purpose" above |
| Glide via run-time `glide2x.dll` | Verified | Verified | `glide2x.dll` CD VA `0x4F2DA0` / GOG `0x4EFDB8`; no static import |
| Target MD5 `a3d2bf7f1222e5fcf8df93c7d8d8b5cf` | No: `a2559924...` | No: `fe9c5c48...` | MD5 + SHA-256 in [known-files.json](../data/known-files.json), three routes agree |
| 2,914 functions | Not checked | Not checked | A property of mk4decomp's rebuild; not countable from PE headers (Phase 1 disassembly) |

## How the two executables differ, byte by byte

They are **two separate links, not one binary with bytes patched**: over the
common 1,168,896 bytes, 838,415 bytes differ (71.73%). First differing file
offset `0x9C` (CD `0x3F`, GOG `0xF1`, in the PE headers), last `0x11D464`
(CD `.data` / GOG `.rdata2`); the CD-only tail is file
`0x11D600..0x120BFF`. There are 98,918 contiguous differing ranges (1,946
when merging across ≤16 equal bytes); the largest merged span is file
`0x8C651–0xC3A46` (226,294 bytes) and the longest equal run anywhere is 661
bytes. Per-section difference rates against each file's own layout: headers
6.1%, `.text` 74.2% (CD layout) / 73.9% (GOG), `.rdata` 86.5% / 97.5%,
`.data` 64.8% / 65.8%, `.rsrc` 64.3% (GOG layout), `.rdata2` 25.8%. With
COFF timestamps ~19 hours apart and different section sizes and entry
points, a uniform address shift between the builds (or to mk4decomp's build)
cannot be assumed across a re-link — that caution is a guess-level warning,
to be settled by disassembly.

## What GOG changed besides the executable

Compared against the CD's file list (318 files: 37 in `DATA/`, 278 in
`DIRECTX/`, `SETUP.EXE`, `AUTORUN.INF`, `3DFX/GRTVGR.EXE`), with every
same-named game file re-hashed live:

1. **The game data is untouched.** All 35 `*.ECM` files and `FILESYS.DAT`
   (24,099,408 bytes, SHA-256
   `5c35fe36267039f5fc3aec4f52a8160f62e62f6dc289704174ff62f59c976d4f`) are
   byte-identical between CD `DATA/` and the GOG root. The executable is the
   only changed-content game file (and it moved from `DATA/MK4.EXE` to root
   `mk4.exe`).
2. **Glide is wrapped by nGlide**: `glide2x.dll` 1,107,456 bytes (SHA-256
   `68388eb8...`, posing as 3Dfx Glide 2.61.00.0658), `nglide_config.exe`,
   `nglide_config.ini`, `nglide_readme.txt`; plus `3DfxSpl2.dll` (genuine-era
   splash DLL, COFF 1999-10-16; it is not on the CD). No `ddraw.dll` or
   `dsound.dll` wrapper and no dgVoodoo files ship — the game plan's
   proxy-DLL candidates stay open on both targets.
3. **CD audio became OGG through the WinMM redirect**: the exe's 11 WinMM
   imports resolve to `_inmm.dll` 141,824 bytes (`6a946c4e...`, GOG WinMM
   wrapper 1.0.0.1318) with `libogg.dll` / `libvorbis.dll` /
   `libvorbisfile.dll`, serving `Music/Track02.ogg`…`Track15.ogg` (14 files,
   44,579,123 bytes) in place of the CD's 14 audio tracks. Correspondence is
   by name and count only; CD-DA vs OGG content was not compared.
4. **Input is wrapped**: `dinput.dll` 873,472 bytes (`11aea6ea...`, GOG Input
   wrapper 1.1.0.1713) plus `goginput.ini`.
5. **Packaging**: `goggame-1752794474.info` (buildId `60134674203711184`),
   `.script`, `.hashdb`, `manual.pdf`, and `Readme.txt` whose line 7 reads
   `Sold Out Software Readme V.2.1 ENGLISH` — the GOG build's lineage runs
   through that Sold Out release. `__redist/` (158 files) and `tmp/` (102
   files) are installer machinery, not game content; the install script
   creates `HKCU\Software\GT Interactive\Mortal Kombat 4\1.00` (`Path` plus
   a 588-byte `Config` blob) at install time.
6. **Removed**: `SETUP.EXE` 435,200 bytes, `AUTORUN.INF` 50 bytes,
   `3DFX/GRTVGR.EXE` 1,590,896 bytes, all 278 `DIRECTX/` files, and the CD
   audio tracks as disc tracks.

Which traits of the GOG *executable* (`.rdata2`, stamped CheckSum, the
`0x20` COFF characteristic, `INERT`, the 13 dropped imports) are GOG's own
edits versus inherited Sold-Out-era build differences cannot be separated
without a third build. Only the `_INMM.dll` import redirect is certainly
GOG's, because its wrapper ships in the package.

## Reference executable: recommendation (not a decision)

Handoff task 7 asks this survey to recommend and explicitly not to choose.
Plain answer first: **neither copy on hand has mk4decomp's MD5**, so the
unlock in the game plan — all 2,914 mk4decomp addresses and names applying
directly — does not trigger for either executable Andrei currently has. If
a copy with MD5 `a3d2bf7f1222e5fcf8df93c7d8d8b5cf` is later obtained, it
should become the reference immediately, for exactly that reason.

Until then, the recommendation is: **make the CD build the primary
reference and the GOG build the second/comparison target** (the
OpenOutwars trial-vs-retail pattern). Rationale, from the evidence above:
the CD exe is the un-redirected build — real `WINMM.dll` import, no added
section, CheckSum 0, the fuller 139-import surface, intact CD-check
strings — so behaviour observed under the Phase 2 hook is the game's own,
and GOG's runtime neighbours (nGlide already occupying `glide2x.dll`,
`dinput.dll`, the `_INMM.dll` import) cannot be mistaken for game
behaviour. The GOG build remains essential as the copy players can actually
obtain today, and its import-level deltas are now small and fully
enumerated (11 renamed + 13 dropped), which makes it a tractable second
target. The game data files are identical either way (36 of 37), so the
choice only anchors addresses, not data formats. Choosing the reference —
and with it starting `symbols/mk4.csv` and writing the choice into
[AGENTS.md](../AGENTS.md#addresses) — waits for Andrei.

## Open questions

- "SP3" granularity: VC++ 5.0 is corroborated; pinning the service pack
  needs a Rich prodid/build lookup or mk4decomp's toolchain notes.
- GOG `.rdata2` purpose (264 nonzero bytes, no strings; guess: patch data)
  and which GOG-exe traits are GOG-era vs Sold-Out-era.
- Any function-level address mapping between the CD build, the GOG build
  and mk4decomp's build (Phase 1, after the reference is chosen). The
  2,914-function count belongs to the same work.
- Whether each GOG `Music/TrackNN.ogg` is a 1:1 rip of the matching CD-DA
  track (name/count correspondence only so far).
- The CD's `DIRECTX/` tree (278 files) and GOG's `__redist/` + `tmp/`
  machinery are deliberately not fingerprinted in
  [known-files.json](../data/known-files.json); full per-file hashes exist
  in the Phase 0 survey manifests kept outside this repo.
