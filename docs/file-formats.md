# File formats

What lives inside the game's data files, and how we know. Every claim
points at its evidence: a function address in the CD build (see
[symbols/mk4_cd.csv](../symbols/mk4_cd.csv)), a file offset, or a hash.
Readers: [tools/fsys.py](../tools/fsys.py) for the archive,
[tools/ecm.py](../tools/ecm.py) for the movies and sounds.

Two sources agreed throughout: the CD build's own code, disassembled in
M1–M2, and [mk4decomp](https://github.com/nathan-casabieille/mk4decomp)
(MIT; its `include/engine/fsys.h`, `include/engine/ecm.h` and
`analysis/notes/` mapped both formats for its build first — see
[NOTICE](../NOTICE)). Where the two builds differ we say so. The other
community tools the handoff named (ermaccer's MortalKombat.Tools,
netsider's MK4-RE) were not needed and were not consulted.

## FILESYS.DAT — the asset archive

One flat archive for almost everything the game loads at runtime
(`DATA\FILESYS.DAT` on the CD: 24,099,408 bytes). Loaded by
`AppInit_PreInstall` (mk4decomp's name for `FSYS_Init`, CD
`0x004B1260`; the FSYS family runs `0x004B1370`–`0x004B16D0` in
`mk4_cd.csv`), which reads the header and checks it is sorted
(error strings `FSYS_Init(1..3)` in the exe's `.rdata`).

```
0x0000  header table, 0x3000 bytes:
          up to 1024 entries of { u32 hash, u32 offset, u32 size },
          sorted ascending by hash, terminated by a zero hash
0x3000  payloads, each at its entry's absolute file offset
```

On the CD: 799 entries, the terminator is entry 799, payloads are
contiguous with no gaps (entry 0: hash `0x2da2df95`, offset `0x3000`,
size 2,964; the last payload ends exactly at EOF). Verified by
`tools/fsys.py` parsing the whole file.

### Names are hashes

The archive stores no filenames. `FSYS_fopen` (CD `0x004B1370`)
normalizes the requested path (`FSYS_NormalizePath`, CD `0x004B1430`:
upper-case ASCII `a`–`z` in place, truncate at 0x3FF chars, expect an
`X:\…` form — anything else earns a "Partial filename" error but is
still hashed), hashes it (`FSYS_HashName`, CD `0x004B14C0`) and
binary-searches the table. A miss is a fatal `FSYS_fopen("<path>")`
error. **The hashed names are the developers' own absolute paths**,
which is why the exe still carries strings like
`c:\source\mk4\win\menu.tga` and `c:\source\mk4\win\geogfx\%s`.

The hash itself (read from `FSYS_HashName`, and mk4decomp's matched
`src/engine/fsys.c` agrees):

```python
h = 0
for i, byte in enumerate(path.upper()):
    h += signed_char(byte) << (8 * (i % 4))   # positions cycle 0,8,16,24
hash = (h + len(path)) & 0xffffffff
```

### Recovering the names

`tools/fsys.py FILESYS.DAT list --exe MK4.EXE` rebuilds candidate paths
from the exe's own strings only: full paths verbatim, directory
prefixes from its format strings, every filename-looking literal under
each prefix, and the numbered sound pattern
`c:\source\mk4\win\sound\pcmk%04ld.esf` expanded 0–9999. Measured on
the CD build: **797 of 799 entries named** —

- 674 × `…\sound\pcmkNNNN.esf` (numbers present from 0021 to 2100,
  with gaps; hash collisions over 10,000 candidates are ~0.002
  expected, so these are real),
- 122 × `…\geogfx\*.geo` (character and stage model files),
- 1 × `c:\source\mk4\win\menu.tga` (entry 790, 131,611 bytes).

The two unnamed entries (0 and 1) are the animation pack mk4decomp
identified as `<anim-dir><name>.AP0`/`.AP1` (`Anim_LoadPackFile`,
CD `0x00401120`, format strings `"%s%s.AP0"` / `"%s%s.AP1"` over the
prefix `c:\source\mk4\win\anim\`): entry 0 is the directory
(512-byte header, then `{u16 id|flag, u16 size}` records ended by
`0xffff`), entry 1 the concatenated per-id blobs. mk4decomp proved the
record sizes sum exactly to entry 1's 1,138,516 bytes (its
`analysis/notes/architecture.md`, "Entries 0 and 1"); the `<name>`
itself is built at runtime and never appears whole in the exe, so our
recovery honestly stops at 797/799. Extract them by index or hash.

## ESF — the sound files (in FILESYS.DAT)

Header: 8 bytes — magic `"ESF\x06"`, then one u32 format word
(`ESF_Open`, CD `0x004B0600`):

| bits    | meaning                                             |
|---------|-----------------------------------------------------|
| 0..28   | decoded (output) byte count                        |
| 29      | 0 = raw 8-bit unsigned PCM, 1 = 16-bit IMA ADPCM   |
| 30      | 0 = 11025 Hz, 1 = 22050 Hz                          |
| 31      | 0 = mono, 1 = stereo                                |

Raw form: unsigned 8-bit samples straight after the header. ADPCM
form: `(word >> 2)` encoded bytes (ADPCM is 4:1 against 16-bit PCM),
decoded by `ESF_DecodeADPCM` (CD `0x004AC190`) — canonical MS-IMA
nibbles (high first, initial predictor 0, step index 0) **except the
step table**: the 89 u32s at CD `0x004F2520` carry an extra step 12 at
index 5, shifting the rest one place (83 of 89 entries differ from the
canonical table; the index table at `0x004F24E0` is canonical). The
values are embedded in `tools/ecm.py` (`STEP_TABLE`) as read from the
CD exe. mk4decomp's notes claim its build's table is canonical; the CD
build's is measurably not, so re-deriving it from the reference build
mattered.

Measured across all 674 recovered `.esf` payloads (decoded with
`tools/ecm.py`, zero failures): 577 are 8-bit mono at 11025 Hz, 83 are
ADPCM mono at 22050 Hz, 11 are ADPCM stereo at 22050 Hz, 2 are 8-bit
stereo at 11025 Hz, and 1 is ADPCM mono at 11025 Hz. (mk4decomp's
notes count 354/29/2 of 385 files; the CD archive holds more sounds
than that sample covered.)

## ECM — Eurocom Custom Movies

The 35 `*.ECM` files in `DATA\` (16 character bios `B_*.ECM`, 15 endings
`E_*.ECM`, 4 large cinematics `M_*.ECM`) are streamed movies at 15 fps
with one second of audio per group (`ECM_Open`, CD `0x004AFC60`;
playback thread and `ECM_Cleanup` beside it in `mk4_cd.csv`).

```
0x0000  header, 0xE18 (3,608) bytes:
          u32 magic "ECM\x02" (0x024D4345)
          u32 frame count (225 in B_FUJIN.ECM = 15 s)
          900 × u32 group sizes in bytes (zero-padded past the last)
0x0E18  the groups, back to back, each:
          "SEC\0" magic
          11,025 bytes of MS-IMA ADPCM + 3 zero pad bytes
          one EDL video record (below)
```

Group count = ceil(frames / 15); the sizes sum exactly to the file
size minus the header in every file we checked (the reader asserts
it). `ECM_Open`'s start-frame seek sums these sizes (asm at
mk4decomp's `0x004B06F0`; the CD function is byte-size-identical at
2,423 bytes for the decoder below, which is how the carry was spotted).

**Audio.** Each group carries exactly one second: 22,050 mono samples
at 22,050 Hz as ADPCM nibbles, decoded with the same `ESF_DecodeADPCM`
(and the same non-canonical step table), predictor and step index
starting at 0 for each group. The playback thread asks for `0xAC44`
(44,100) output bytes = 22,050 samples per group, which is what pins
the 11,025-byte input size; the 3 bytes after it are padding before
the video record (zeros in B_FUJIN.ECM group 0).

**EDL video record.** One per group, starting at group+11,032:

```
+0   "EDL"
+3   u8: bit 7 = flag (purpose not yet traced), bits 0..6 = mode
+4   u32 on-disk record size, including this 12-byte header
+8   u32 decoded size
+12  payload
```

`ECM_ParseFrameHeader` (CD `0x004B11A0`) rejects a bad magic (status
-3) or a mode outside 0..1 (status -4). Mode 0 is raw: `decoded size`
bytes copied verbatim (`ECM_DecodeFrame_Raw`, CD `0x004B0790` — a
memmove). The playback thread requires the decoded size to be the same
constant for every group (it compares against `0x58044` = 360,516 for
B_FUJIN.ECM), so all 15 frames of a group are decoded as one blob; the
blob's internal pixel layout is still open (see below).

**Mode 1 — the compressed stream** (`ECM_DecodeFrame_Huffman`, CD
`0x004B07E0`, 2,423 bytes). Translated to Python in `tools/ecm.py`
(`decode_edl`) from the CD disassembly; mk4decomp's asm transcription of
its build (`src/engine/ecm_decode_frame_huffman.c`) matches it
instruction for instruction. The original first memmoves the
compressed data to the tail of the output buffer so it can decompress
in place; with separate buffers that step changes nothing.

- Bits are read LSB-first out of little-endian dwords: `read(n)` takes
  the next n bits with the first bit read at the value's bit 0.
  Huffman codes are the exception: they are matched bit by bit,
  most-significant first (canonical codes, as in DEFLATE).
- The stream is a sequence of blocks. Each block starts with 1 type
  bit; after each block comes 1 continuation bit (1 = stream over,
  0 = another block follows).
  - Type 0, *literal*: a 15-bit count, then that many bytes read as
    8-bit values from the bitstream. Count 0 is legal (an empty block).
  - Type 1, *coded*: two Huffman alphabets are built from the stream,
    then symbols decode until the end-of-block symbol 256.
- Alphabet header: a 9-bit symbol count N (0 = alphabet unused), then
  N code lengths, each as 1 flag bit: 1 reads a fresh 4-bit length,
  0 reuses the previous symbol's length. **The "previous length"
  carries across both alphabets and across blocks** within one record,
  starting at 0 — the easiest detail to get wrong.
- Codes are canonical: symbols sorted by (length, symbol), counts
  incrementing, shifted left between lengths. The game materializes
  two-level lookup tables (10-bit root for literals/lengths, 8-bit for
  distances, 7 extra bits of subtable); the observable behavior is
  exactly canonical decoding with a 15-bit length cap.
- Symbols 0–255 are literal bytes; 256 ends the block; 257–285 are
  copy lengths: `length = base + read(extra_bits) + 3`, then a
  distance symbol (0–29) from the second alphabet:
  `distance = base + read(extra_bits)`, and the copy reads from
  `output[-distance-1]` forward (distance 0 therefore repeats the last
  byte; overlapping copies are byte-by-byte). The base/extra tables,
  read from the CD exe (`0x004F2897`, `0x004F28B7`, `0x004F29D8`,
  `0x004F2A18`), are DEFLATE's with the biases folded in (length bases
  stored minus 3, distance bases minus 1).

**Verification.** Every group of every shipped movie decodes to the
byte: 35 files, 1,113 groups, 16,571 frames, all mode 1 (no raw
records ship), each producing exactly its header's decoded size —
360,516 bytes in all 1,113 cases, final partial groups included.
Audio checks at 44,100 PCM bytes per group throughout.

**Still open.** (1) The decoded blob's layout: 360,516 bytes per group
does not divide by 15 frames into whole 320-wide rows, and it begins
with a structured `4D 50 43 0C` ("MPC\x0c") header — a sub-format of
its own, for a later pass. (2) The EDL flag bit's meaning (0 in all
shipped groups). (3) Whether the 13 stereo ESF files interleave or
concatenate their channels (`tools/ecm.py` currently concatenates,
documented in the code; ECM audio itself is always mono).

## AP0 / AP1 — Skeletal Animations & Kinematics

`FILESYS.DAT` entries 0 (`.AP0` directory) and 1 (`.AP1` concatenated
blob stream) hold the motion-captured skeletal animations for all
fighters, bosses, and cinematics. Implemented in
[src/core/omk4_assets.c](../src/core/omk4_assets.c) and consumed by the
standalone 3D fighter renderer in
[src/game/omk4_game.c](../src/game/omk4_game.c).

### Packed bone format

Each animation frame stores a root translation plus `N` packed 32-bit
bone angle words (`N = 15` for standard 18-node humanoid clips,
`N = 21` for Goro's 24-node four-armed clips), decoded from either raw
uncompressed frames or the compressed bitstream (`Anim_DecodeBitstream`,
CD `0x004013A0`). Each 32-bit bone word packs signed 11/11/10-bit BAM
(Binary Angle Measurement, `4096 = 2π`) Euler angles (`UnpackBone`, CD
`0x00407C00`):

| bits    | axis | decode to signed 12-bit BAM |
|---------|------|-----------------------------|
| 0..10   | X    | `sign_extend_11(w & 0x7FF) << 1` |
| 11..21  | Y    | `sign_extend_11((w >> 11) & 0x7FF) << 1` |
| 22..31  | Z    | `sign_extend_10((w >> 22) & 0x3FF) << 2` |

### Trig table and rotation orders

`AppInit_PostJoy` (CD `0x004B4E10`, mk4decomp `0x004B5A10`) fills the
4096-entry lookup table (`g_sinTable`, CD `0x007AE080`) using `fcos`:

- `tab[a & 0xFFF] = cos(2π * a / 4096)`
- `tab[(a - 0x400) & 0xFFF] = +sin(2π * a / 4096)`

*(Note: some earlier community notes labelled this table `sin(a)`, which
inverts all rotations; disassembly of `AppInit_PostJoy` confirms `fcos`.)*

The scene-graph Direct BAM rotation handlers (dispatch table CD
`0x004F5810`, indices 8–10, triggered when node `flags & 0x100`) negate
all three unpacked BAM angles `(-x, -y, -z)` before calling one of three
matrix builders (standard column-vector composition `M_world = M_parent * M_local`,
matching OpenGL):

| Builder | CD address | Matrix product (with Direct BAM negation) | Usage |
|---------|------------|-------------------------------------------|-------|
| `BuildRotMatrix_OrderA` | `0x004B2D00` | `Ry(-y) * Rx(-x) * Rz(-z)` | General objects / cameras |
| `BuildRotMatrix_OrderB` | `0x004B2E40` | `Rz(-z) * Ry(-y) * Rx(-x)` | All child fighter limbs (`b00, b01, b03..b20`) |
| `BuildRotMatrix_OrderC` | `0x004B2BC0` | `Rx(-x) * Ry(-y) * Rz(-z)` | Root Pelvis (`b02`) |

### Fighter skeleton hierarchy, `.GEO` vertex normals & joint offsets

In native MK4 `.GEO` limb space, `-Y` is up on Pelvis/Torso/Head and
proximal→distal on arm/leg segments, `-Z` is face/front, and `+X` is the
fighter's left side. Each 12-byte `.GEO` vertex stores three signed
16-bit positions `(x=+0, y=+2, z=+4)` followed by a smooth 1.12
fixed-point unit normal (`len ≈ 4095`) packed in **`(nz=+6, nx=+8, ny=+10)`**
order (verified in `DrawMeshBlock @ 0x004BB250`: `TransformVertex(vtx+8, vtx+10, vtx+6)`),
matching 99.7%–100% outward face alignment across both fighters and stages.

Every fighter's exact 3D joint offsets and accessory attachments live in
the 28-byte skeleton descriptor records referenced by `MK4.EXE`
`0x004DAE60`–`0x004DB158` (`raw_s32 / 256.0` in native `.GEO` units,
right limbs mirroring `X`), where each node's `bid = word0 >> 20` maps
directly to `anim_bone_index + 2`:

| Limb | Parent | `MK4.EXE` `bid` | Anim bone | Rotation order | Notes |
|------|--------|-----------------|-----------|----------------|-------|
| `0` Pelvis | *(root)* | `0x004` | `b02` | `OrderC` | Root transform; front tabards/loincloths & Raiden sash (`sub[16]`) attach at `(0, 0, 0)` |
| `1` Torso | `0` | `0x003` | `b01` | `OrderB` | Per-fighter waist offset (usually `(0, 0, 0)`; non-zero for Kai, Liu Kang, Jax, Goro) |
| `2` Head | `1` | `0x002` | `b00` | `OrderB` | Exact neck offset; Raiden hat at `(0, -32.00, -2.56)`, Sonya ponytail at `(0, -16.12, +24.86)` |
| `3..5` Left Arm (`+X`) | `1 → 3 → 4` | `0x005, 0x007, 0x009` | `b03, b05, b07` | `OrderB` | Exact 3D shoulder/elbow/wrist offsets; Reiko L hand guard (`sub[6]`) on `5` |
| `6..8` Right Arm (`-X`) | `1 → 6 → 7` | `0x006, 0x008, 0x00A` | `b04, b06, b08` | `OrderB` | X-mirrored offsets; Reiko R hand guard (`sub[10]`) & drawn weapon on `8` |
| `9..11` Left Leg (`+X`) | `0 → 9 → 10` | `0x00B, 0x00D, 0x00F` | `b09, b11, b13` | `OrderB` | Exact 3D hip/knee/ankle offsets; Sub-Zero L knee pad (`sub[13]`, `0xFFC`) bisects Thigh/Shin |
| `12..14` Right Leg (`-X`) | `0 → 12 → 13` | `0x00C, 0x00E, 0x010` | `b10, b12, b14` | `OrderB` | X-mirrored offsets; Sub-Zero R knee pad (`sub[17]`, `0xFFD`) bisects Thigh/Shin |
| Goro Lower Left Arm (`+X`) | `1` | `0x011..0x013` | `b15, b16, b17` | `OrderB` | 24-node clips only (`go_geo.geo` `sub[10..12]`, shoulder `(+55.93, -73.60, +20.61)`) |
| Goro Lower Right Arm (`-X`) | `1` | `0x014..0x016` | `b18, b19, b20` | `OrderB` | 24-node clips only (`go_geo.geo` `sub[13..15]`, shoulder `(-55.93, -73.60, +20.61)`) |

In decoded MK4 mocap world space, **`+Z_mk4`** is fight forward (toward
the opponent), **`-Y_mk4`** is up, and **`+X_mk4`** is the open chest /
guard side facing the camera. Mapping into right-handed OpenGL world
space uses a pure rotation (`det = +1`, zero triangle winding flip for
P1):

```text
X_gl = +Z_mk4   (facing right; negate to -Z_mk4 to mirror P2 while keeping guard open to camera)
Y_gl = -Y_mk4   (up)
Z_gl = +X_mk4   (toward camera)
```

Because `b02` (Pelvis) frequently sits near `ry ≈ ±85°` gimbal lock
(where `(x, z)` can jump by 180° across adjacent 30 fps mocap frames),
OpenMK4 interpolates consecutive frames to 60 Hz via Gram-Schmidt
orthonormal matrix blending rather than Euler interpolation, and tracks
`det(mat3(uModel))` in the 3D shader so horizontally mirrored P2
fighters invert `gl_FrontFacing` cleanly and match P1's smooth lighting.

### Verified per-fighter animation clip IDs (`MK4.EXE` `0x004DB67C`–`0x004DB7EC`)

| Fighter | Idle stance | Walk forward | Walk back |
|---------|-------------|--------------|-----------|
| Kai | `288` | `265` | `270` |
| Raiden, Johnny Cage, Fujin | `291` | `267` | `272` |
| Shinnok, Quan Chi, Meat | `283` | `267` | `272` |
| Liu Kang | `287` | `266` | `271` |
| Reptile | `289` | `268` | `273` |
| Scorpion | `290` | `269` | `274` |
| Jax | `284` | `265` | `270` |
| Reiko, Jarek, Noob Saibot | `284` | `267` | `272` |
| Tanya, Sonya | `439` | `267` | `272` |
| Sub-Zero | `292` | `267` | `272` |
| Goro (24-node 4-armed) | `587` | `590` | `589` |

## Mortal Kombat Gold's models

For the [Dreamcast graphics](dreamcast-graphics.md) and [Gold's fighters](gold-fighters.md). The disc is the player's own, US V1.006. Its files are in the high-density area of the GD-ROM, which begins at sector 45,000, in the root of an ISO 9660 file system. [`omk4_gold.c`](../src/core/omk4_gold.c) reads them from a `.gdi` (a list of tracks, each in a file), from a `.chd` (through [libchdr](../third_party/libchdr/README.md)) or from a folder. It knows the right disc by `1ST_READ.BIN`: 6,326,337 bytes, SHA-256 `05185248…d1e37a`.

There are 149 models, each in two files. All numbers are little-endian, and both files begin with `0.1v`, their size, how many meshes or pages there are, and 20 bytes of nothing. Checked with all 298 files.

**`NAME.GEO`** has the meshes:

```text
0x20  32 bytes for each mesh:
        u16  kind: 0x80 is a flat picture, on 1 and 2 the light falls
        u16  how many strips of triangles
        u32  from here to the first of them
      A strip:
+0x00   u16  its page
+0x04   u16  which way round the first triangle is
+0x06   u16  how many corners
+0x0A   u16  0 solid, 1 cut out by the texture, 2 added to what is behind it
+0x20   32 bytes for each corner: normal (x, y, z), place (x, y, z), u, v, all of them floats
```

x goes to the right, y down and z away. One unit is one of the game's. With the way round taken into account, the triangles agree with their normals (97% and more).

**`NAME.IMG`** has the textures: for each page a head of 32 bytes, which begins with its width and height as `u16`, and then its texels row by row, 16 bits each: one that says whether there is something, and 5 for red, green and blue. Fighters have a page of 512 by 256, arenas two of 512 by 512.

**A flat picture** (kind `0x80`) has a rectangle instead of strips, and may have several, each with a page of its own: portraits, flames, letters. It is drawn in the order of the game's lists, not by its distance. Besides the four ways above there is `3`: what is behind it gets darker, the more so the brighter the picture is. The shadows on the screen before a match are made that way.

## The Dreamcast prototype's models

For the [finer arenas](dreamcast-graphics.md#finer-arenas-from-a-prototype). The files are the player's own: `MK4S4FL.elf` (7,281,681 bytes, SHA-256 `4f142d83…fe66b15`) and 112 models in `GEOFL`. [`omk4_proto.c`](../src/core/omk4_proto.c) reads them. Checked with all of them.

They are still built like the PC version's: one `.GEO` file for each, with the meshes first and the textures behind them, and nearly always the same meshes under the same numbers. What was a whole number is a float now. Every distance counts from the place where it stands.

```text
+0x00  "0.1v", then two u32: where the textures are, counted from 0x04, and how long the file is
+0x0C  16 bytes for each mesh:
         u16  kind: 0x80 is a flat picture
         u16  how many triangles
         i32  to its corners, i32 to its strips, i32 to its faces
       A strip: u16 how (1: the first triangle goes the other way round, 0x100: added to what is behind it),
         i16 how many triangles after the first. Below 0: that was the last one
       A corner, 24 bytes: place (x, y, z) and normal (z, x, y), all of them floats
       A face, 28 bytes: u32 its page (and 0x100: black is a hole. Otherwise it is a colour), and u, v for each corner, 0 to 1
```

**Textures**: how many (u32), and for each its width and height (u16), how many bytes (u32), and its texels, packed as in the PC version: 5 bits for a colour, and if the uppermost bit is set, a byte follows that says how often the texel comes. All are 256 by 256, up to 19 in a file. Some files end a byte early.

**A flat picture** has its width, height and place in 16 bits, 256 to a unit, as in the PC version. Where the PC version has its place on the page there is the distance to four floats: u, v, how wide and how high. Fire, smoke and blood have 1.4 to 3.3 times as many texels as the PC version's. OpenMK4 doesn't show them yet.

**The lists of parts** are the PC version's, too, 28 bytes for each part, with floats for the ball around it and its place. They lie from `0x8CE5C000` to `0x8CE84000` in the Dreamcast's memory. The program's symbols are gone, but it has kept the information for a debugger (DWARF 1), with the names of 4,487 routines and 8,952 variables.

## Mortal Kombat Gold's sounds

A bank is a `.KAT` file. It begins with how many sounds there are, and 44 bytes for each follow: `+0x04` where it is, `+0x08` how many bytes, `+0x0C` samples a second, `+0x14` the kind (4). Each is ADPCM as the Dreamcast's sound chip has it, two samples to a byte. Which number a sound of a bank has in the game stands in lists in `1ST_READ.BIN`. There are 25 banks: one for all fights, one for the menus, and one for each character. The numbers are the PC version's, five times the number in the name of its file; from 7,100 on they are the new fighters'.

## Mortal Kombat Gold's films

The 49 `.SFD` files are streams in sectors of 2,048 bytes, each with a packet of picture (`0xE0`) or sound (`0xC0`): MPEG-1 with 320 by 240 points and 30 pictures a second, and ADX with 44,100 samples a second on two sides. The names stand in a list at `0x8C21F050`. A character's story is number + 3, his ending number + 26. [`omk4_gold_film.c`](../src/core/omk4_gold_film.c) reads them sector by sector while they are shown.
