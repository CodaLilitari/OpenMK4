# Running the original (M4 — verified live, HKCU-only)

Status: **both copies run on this PC without admin elevation, HKLM writes,
or modifying either executable on disk.** Everything below is measured on
Windows 11 from a medium-integrity shell. Nothing system-wide has been
changed.

## The two copies

- **1998 CD build (reference):** `E:\OpenMK4-work\install\` holds a straight
  copy of the CD's `DATA\` contents (37 files, 271,626,416 bytes): `MK4.EXE`
  (SHA-256 `45791cdf…40f5`, unmodified on disk), `FILESYS.DAT` and the 35
  `.ECM` movies. The extracted 15-track CD image (`Mortal Kombat 4 (USA).cue`
  plus `Track 01..15.bin`) lives in `E:\OpenMK4-work\cd\image\`.
- **GOG 2.1 v2 build (comparison target):** `E:\OpenMK4-work\gog\` holds the
  `innoextract` extraction of `setup_mortal_kombat_4_2.1_gog_v2_(94595).exe`.
  Inspection of `gog\mk4.exe` confirms its three registry calls push
  `0x80000001` (`HKEY_CURRENT_USER`) at `gog:0x004AC9BC`, `gog:0x004AD0A9`
  and `gog:0x004AD1A4`, and never push `0x80000002` (`HKEY_LOCAL_MACHINE`).
  With `HKCU\Software\GT Interactive\Mortal Kombat 4\1.00` populated from
  `goggame-1752794474.script` (`Path` + 588-byte `Config` blob whose
  deobfuscated checksum matches `0xBCBD7A15`), `gog\mk4.exe` launches and
  runs natively (nGlide + `_inmm.dll` OGG music).

## How the CD build runs under HKCU only

In the CD build (`45791cdf…40f5`), the three registry calls push
`0x80000002` (`HKEY_LOCAL_MACHINE`):

- `CheckInstallPath` (`0x004AC9F0`, `push 0x80000002` at `0x004ACA0C`,
  `call [0x004D000C]` `RegOpenKeyExA`) reads `Path` from
  `Software\GT Interactive\Mortal Kombat 4\1.00` and `SetCurrentDirectoryA`s
  into it.
- `ValidateInstall` (`0x004AD010`, `push 0x80000002` at `0x004AD0F9`,
  `call [0x004D000C]` `RegOpenKeyExA`) verifies `DRIVE_FIXED`, then reads the
  588-byte `Config` blob (falling back to `ResetConfigToDefaults` when
  absent or invalid).
- `Config_SaveToRegistry` (`0x004AD1B0`, `push 0x80000002` at `0x004AD1F4`,
  `call [0x004D0000]` `RegCreateKeyExA`) saves settings back to the same key.

As proven in the earlier pass, Windows UAC registry virtualization does not
serve an HKCU VirtualStore key to a read-only HKLM open when the HKLM key
does not exist. Instead of requiring an elevated HKLM write, the M5
`dsound.dll` proxy ([src/hook/](../src/hook/)) bootstraps at CD `WinMain`
(`0x004C4050`, outside the loader lock), verifies the host exe against
SHA-256 `45791cdf…40f5`, and installs a transparent IAT fallback on
`RegOpenKeyExA` (`0x004D000C`) and `RegCreateKeyExA` (`0x004D0000`): real
HKLM is tried first, and only on `ERROR_FILE_NOT_FOUND` or
`ERROR_ACCESS_DENIED` for `Software\GT Interactive\Mortal Kombat 4*` does it
retry against `HKEY_CURRENT_USER`.

Set the per-user key once:

```bat
reg add "HKCU\Software\GT Interactive\Mortal Kombat 4\1.00" /v Path /t REG_SZ /d "E:\OpenMK4-work\install" /f
```

## Observed behaviour past stage 1

Tested with `E:\OpenMK4-work\OpenMK4\build\hook\dsound.dll` copied beside
`E:\OpenMK4-work\install\MK4.EXE` and no `Config` value in HKCU:

1. **ValidateInstall (stages 1–3):** `RegOpenKeyExA` fails on HKLM (`2`),
   succeeds via HKCU (`0`), `GetDriveTypeA("E:\\")` passes `DRIVE_FIXED`, and
   the missing `Config` value cleanly takes the `ResetConfigToDefaults` path.
2. **Renderer default:** `Gfx_Init` (`0x004B37A0`) brings up **Renderer 4**
   (GDI windowed software renderer, `Renderer4_PresentFrame` at `0x004B1D50`
   via `SetDIBitsToDevice`) in a 330×273 window (320×240 client area). It
   renders cleanly on Windows 11 with no DirectDraw or Glide wrapper needed.
3. **Audio & EXE integrity self-check:** `Helper_ComputeExeHash` reads the
   unmodified `MK4.EXE` from disk and passes; `DirectSoundCreate` forwards
   through the proxy with `HRESULT 0x00000000`.
4. **CD audio TOC check (`AppInit_Misc8`, `0x004C3EA0`):** without a CD
   inserted, `AppInit_Misc8` queries `mciSendCommandA` (`0x004D023C`) for a
   15-track disc matching the CD's track lengths (`0, 92×7, 122, 16, 56,
   92×3, 90` s ± 5 s), clears `g_cdValidFlag` (`0x004FDCFC`), opens the
   window titled `Mortal Kombat 4 - Demo Mode`, and displays the in-game
   `INSERT THE GAME CD / RESCAN CD / DEMO MODE / EXIT GAME` dialog.
5. **Full mode from the user's own CUE/BIN image:** setting
   `OMK4_CD_CUE=E:\OpenMK4-work\cd\image\Mortal Kombat 4 (USA).cue` activates
   the read-only CUE/BIN MCI TOC provider (`src/hook/mci_cue.c`), which reads
   the actual `.cue` and `.bin` byte sizes on disk (15 tracks: Track 01
   `MODE1/2352`, Tracks 02–15 `AUDIO` matching the CD lengths). `AppInit_Misc8`
   passes, the window title is `Mortal Kombat 4` (full mode), and the game
   proceeds straight into the Midway logo and intro cinematics.
6. **Negative gate check:** dropping the same `dsound.dll` beside
   `E:\OpenMK4-work\gog\mk4.exe` logs `host exe SHA-256 ee349a25… is not the
   CD build; refusing detours` and forwards `DirectSoundCreate` with
   `HRESULT 0x00000000` untouched.
