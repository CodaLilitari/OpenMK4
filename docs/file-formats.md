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

