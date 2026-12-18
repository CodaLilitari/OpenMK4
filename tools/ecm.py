#!/usr/bin/env python3
"""Readers for Eurocom's ECM movies and the ESF sound files inside
FILESYS.DAT (they share one ADPCM decoder in the original).

ECM container: 0xE18-byte header ("ECM\\x02", u32 frame count, 900 u32
group sizes), then that many "SEC" groups back to back. Each group is
one second: "SEC\\0", 11,025 bytes of MS-IMA ADPCM (22,050 samples at
22,050 Hz) plus 3 pad bytes, then one "EDL" record whose payload is
either raw (mode 0) or LZ+Huffman (mode 1) video for the group's
15 frames bundled together.

Usage:
  python tools/ecm.py FILE.ECM info
  python tools/ecm.py FILE.ECM audio OUT.wav
  python tools/ecm.py FILE.ECM frames OUTDIR   # per-group decoded video .bin
  python tools/ecm.py FILE.esf esf2wav OUT.wav

docs/file-formats.md has the evidence trail (addresses are the CD
build's). Inputs are only read, never written.
"""
import argparse
import os
import struct
import sys
import wave

# ------------------------------------------------------------ IMA ADPCM
# ESF_DecodeADPCM (CD build 0x004AC190). Tables as read from the CD exe:
# step table at 0x004F2520, index table at 0x004F24E0. The step table is
# NOT canonical MS-IMA: it carries an extra small step at index 5 (12),
# shifting the rest by one (83 of 89 entries differ from the canonical
# table), so use exactly these values.
STEP_TABLE = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
    2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
    18500, 20350, 22385, 24623, 27086, 29794, 32767,
]
INDEX_TABLE = [-1, -1, -1, -1, 2, 4, 6, 8] * 2


def decode_adpcm(data, sample_count, predictor=0, step_index=0):
    """MS-IMA ADPCM, high nibble first, exactly as ESF_DecodeADPCM.
    Returns (int16-LE bytes, predictor, step_index)."""
    out = bytearray()
    pred, idx = predictor, step_index
    for n in range(sample_count):
        byte = data[n >> 1]
        nib = (byte >> 4) if n % 2 == 0 else (byte & 0xF)
        step = STEP_TABLE[idx]
        diff = step >> 3
        if nib & 4:
            diff += step
        if nib & 2:
            diff += step >> 1
        if nib & 1:
            diff += step >> 2
        if nib & 8:
            diff = -diff
        pred = max(-32768, min(32767, pred + diff))
        out += struct.pack("<h", pred)
        idx = max(0, min(88, idx + INDEX_TABLE[nib]))
    return bytes(out), pred, idx


# ------------------------------------------------------------------ ESF

ESF_MAGIC = b"ESF\x06"


def parse_esf(data):
    """Return (pcm_bytes, sample_width_bits, rate, channels). PCM is
    unsigned 8-bit for the raw form, int16-LE for the ADPCM form."""
    if data[:4] != ESF_MAGIC:
        raise ValueError("not an ESF file (magic is not 'ESF\\x06')")
    (word,) = struct.unpack_from("<I", data, 4)
    decoded_bytes = word & 0x1FFFFFFF
    adpcm = bool(word & (1 << 29))
    rate = 22050 if word & (1 << 30) else 11025
    channels = 2 if word & (1 << 31) else 1
    payload = data[8:]
    if not adpcm:
        if len(payload) < decoded_bytes:
            raise ValueError("ESF payload shorter than the header promises")
        return payload[:decoded_bytes], 8, rate, channels
    encoded_bytes = decoded_bytes >> 2  # ADPCM is 4:1 against 16-bit PCM
    if len(payload) < encoded_bytes:
        raise ValueError("ESF payload shorter than the header promises")
    pcm = bytearray()
    per_channel = encoded_bytes // channels
    # The original decodes one stream; stereo files are two sequential
    # halves in the only two shipped examples we can check later if a
    # stereo ESF shows up. Mono is by far the common case.
    for ch in range(channels):
        chunk = payload[ch * per_channel:(ch + 1) * per_channel]
        pcm += decode_adpcm(chunk, per_channel * 2)[0]
    return bytes(pcm), 16, rate, channels


def write_wav(path, pcm, bits, rate, channels):
    with wave.open(path, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(bits // 8)
        w.setframerate(rate)
        w.writeframes(pcm)


# --------------------------------------------------------- EDL video LZ
# ECM_DecodeFrame_Huffman (CD build 0x004B07E0). Tables read from the CD
# exe; with the +3 / +1 biases the code adds, these are DEFLATE's length
# and distance alphabets.
#
# length = LEN_BASE[sym] + extra(LEN_EXTRA[sym] bits) + 3, sym in 257..285
LEN_BASE = {257 + i: v for i, v in enumerate(
    [0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48,
     56, 64, 80, 96, 112, 128, 160, 192, 224, 255])}          # @0x004F2897
LEN_EXTRA = {257 + i: v for i, v in enumerate(
    [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
     4, 5, 5, 5, 5, 0])}                                     # @0x004F28B7
# distance = DIST_BASE[sym] + extra; copy source is dst - distance - 1
DIST_BASE = [0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192,
             256, 384, 512, 768, 1024, 1536, 2048, 3072, 4096, 6144, 8192,
             12288, 16384, 24576]                            # @0x004F29D8
DIST_EXTRA = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
              9, 9, 10, 10, 11, 11, 12, 12, 13, 13]          # @0x004F2A18


class BitReader:
    """LSB-first bit reader over little-endian dwords, as in the game:
    the next bit is bit 0 of the accumulator. read(n) returns the next
    n bits with the first bit read in the value's bit 0."""

    def __init__(self, data):
        self._data = data
        self._pos = 0        # byte position of the next load
        self._acc = 0        # bit accumulator (low bits are next)
        self._nbits = 0

    def read(self, n):
        while self._nbits < n:
            chunk = self._data[self._pos:self._pos + 4]
            if len(chunk) < 4:
                chunk = chunk + b"\0" * (4 - len(chunk))
            (word,) = struct.unpack("<I", chunk)
            self._acc |= word << self._nbits
            self._nbits += 32
            self._pos += 4
        value = self._acc & ((1 << n) - 1) if n else 0
        self._acc >>= n
        self._nbits -= n
        return value


def _read_code_lengths(reader, prev_len):
    """One alphabet header: 9-bit symbol count, then per symbol a flag
    bit; 1 reads a fresh 4-bit code length, 0 reuses the previous one
    (carried across alphabets and blocks by the caller)."""
    count = reader.read(9)
    lengths = []
    for _ in range(count):
        if reader.read(1):
            prev_len = reader.read(4)
        lengths.append(prev_len)
    return lengths, prev_len


def _canonical_decoder(lengths):
    """{(code_length, code): symbol} with DEFLATE-style canonical codes,
    assigned in (length, symbol) order like the game's table builder."""
    table = {}
    code = 0
    order = sorted((l, s) for s, l in enumerate(lengths) if l)
    prev_len = 0
    for length, sym in order:
        code <<= (length - prev_len)
        table[(length, code)] = sym
        code += 1
        prev_len = length
    return table


def _decode_symbol(reader, table):
    code = 0
    for length in range(1, 16):
        code = (code << 1) | reader.read(1)
        sym = table.get((length, code))
        if sym is not None:
            return sym
    raise ValueError("bitstream does not match the block's Huffman codes")


def decode_edl(payload, expected_size):
    """Decode one mode-1 EDL payload (the bytes after the 12-byte frame
    header) and check it against the header's decoded size."""
    reader = BitReader(payload)
    out = bytearray()
    prev_len = 0
    while True:
        if reader.read(1) == 0:
            # Literal block: 15-bit count, then that many raw bytes.
            for _ in range(reader.read(15)):
                out.append(reader.read(8))
        else:
            # Coded block: literal/length alphabet first, then distance.
            lit_lengths, prev_len = _read_code_lengths(reader, prev_len)
            dist_lengths, prev_len = _read_code_lengths(reader, prev_len)
            lit = _canonical_decoder(lit_lengths)
            dist = _canonical_decoder(dist_lengths)
            while True:
                sym = _decode_symbol(reader, lit)
                if sym < 0x100:
                    out.append(sym)
                elif sym == 0x100:
                    break
                else:
                    length = (LEN_BASE[sym]
                              + reader.read(LEN_EXTRA[sym]) + 3)
                    dsym = _decode_symbol(reader, dist)
                    distance = DIST_BASE[dsym] + reader.read(DIST_EXTRA[dsym])
                    src = len(out) - distance - 1
                    if src < 0:
                        raise ValueError("copy distance reaches before output")
                    for _ in range(length):
                        out.append(out[src])
                        src += 1
                if len(out) > expected_size:
                    raise ValueError("decoded past the header's frame size")
        if reader.read(1) == 1:  # 1 = stream finished, 0 = another block
            break
    if len(out) != expected_size:
        raise ValueError(f"decoded {len(out)} bytes, header promises "
                         f"{expected_size}")
    return bytes(out)


# ------------------------------------------------------------ ECM movie

ECM_MAGIC = 0x024D4345          # "ECM\x02"
ECM_HEADER_SIZE = 0xE18
SEC_MAGIC = b"SEC\x00"
EDL_MAGIC = b"EDL"
AUDIO_BYTES = 11025             # ADPCM per group: 22,050 samples
SAMPLES_PER_GROUP = 22050       # one second at 22,050 Hz
GROUP_AUDIO_END = 4 + AUDIO_BYTES + 3    # SEC magic + audio + 3 pad bytes


class Ecm:
    def __init__(self, path):
        with open(path, "rb") as f:
            self._data = f.read()
        if len(self._data) < ECM_HEADER_SIZE:
            raise ValueError(f"{path}: shorter than the ECM header")
        magic, self.frame_count = struct.unpack_from("<II", self._data, 0)
        if magic != ECM_MAGIC:
            raise ValueError(f"{path}: magic 0x{magic:08x}, expected "
                             f"'ECM\\x02' (0x{ECM_MAGIC:08x})")
        sizes = struct.unpack_from("<900I", self._data, 8)
        self.group_sizes = [s for s in sizes if s]
        offsets = []
        pos = ECM_HEADER_SIZE
        for s in self.group_sizes:
            offsets.append(pos)
            pos += s
        if pos != len(self._data):
            raise ValueError(f"{path}: group sizes end at {pos}, file is "
                             f"{len(self._data)} bytes")
        self.group_offsets = offsets

    def group(self, index):
        start = self.group_offsets[index]
        blob = self._data[start:start + self.group_sizes[index]]
        if blob[:4] != SEC_MAGIC:
            raise ValueError(f"group {index}: missing 'SEC\\0' magic")
        return blob

    def group_audio_pcm(self, index):
        blob = self.group(index)
        return decode_adpcm(blob[4:4 + AUDIO_BYTES], SAMPLES_PER_GROUP)[0]

    def group_video(self, index):
        """(mode, flag, decoded bytes) for the group's EDL record."""
        blob = self.group(index)
        rec = blob[GROUP_AUDIO_END:]
        if rec[:3] != EDL_MAGIC:
            raise ValueError(f"group {index}: missing 'EDL' magic at "
                             f"group+{GROUP_AUDIO_END}")
        flag = rec[3] >> 7
        mode = rec[3] & 0x7F
        on_disk, decoded_size = struct.unpack_from("<II", rec, 4)
        if on_disk != len(rec):
            raise ValueError(f"group {index}: EDL record is {len(rec)} "
                             f"bytes, header says {on_disk}")
        if mode == 0:
            body = rec[12:12 + decoded_size]
            if len(body) != decoded_size:
                raise ValueError(f"group {index}: raw frame truncated")
            return mode, flag, bytes(body)
        if mode == 1:
            return mode, flag, decode_edl(rec[12:on_disk], decoded_size)
        raise ValueError(f"group {index}: unknown EDL mode {mode}")


# ------------------------------------------------------------------- CLI

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("input", help="FILE.ECM or FILE.esf")
    ap.add_argument("command", choices=("info", "audio", "frames", "esf2wav"))
    ap.add_argument("output", nargs="?",
                    help="audio/esf2wav: WAV path; frames: directory")
    args = ap.parse_args(argv)

    if args.command == "esf2wav":
        if not args.output:
            print("esf2wav needs an output WAV path", file=sys.stderr)
            return 2
        with open(args.input, "rb") as f:
            pcm, bits, rate, channels = parse_esf(f.read())
        write_wav(args.output, pcm, bits, rate, channels)
        print(f"{args.output}: {rate} Hz, {bits}-bit, {channels} ch, "
              f"{len(pcm)} bytes PCM")
        return 0

    movie = Ecm(args.input)
    if args.command == "info":
        print(f"frames: {movie.frame_count} "
              f"({movie.frame_count / 15:.1f} s at 15 fps)")
        print(f"groups: {len(movie.group_sizes)}")
        for i, (off, size) in enumerate(
                zip(movie.group_offsets, movie.group_sizes)):
            blob = movie.group(i)
            rec = blob[GROUP_AUDIO_END:]
            on_disk, decoded = struct.unpack_from("<II", rec, 4)
            print(f"  group {i:3d} @0x{off:08x} size={size:7d}  "
                  f"EDL mode={rec[3] & 0x7F} flag={rec[3] >> 7} "
                  f"video {on_disk} -> {decoded} bytes")
        return 0
    if not args.output:
        print(f"{args.command} needs an output", file=sys.stderr)
        return 2
    if args.command == "audio":
        pcm = b"".join(movie.group_audio_pcm(i)
                       for i in range(len(movie.group_sizes)))
        write_wav(args.output, pcm, 16, 22050, 1)
        print(f"{args.output}: {len(pcm)} bytes PCM "
              f"({len(pcm) / 2 / 22050:.1f} s)")
        return 0
    # frames
    os.makedirs(args.output, exist_ok=True)
    for i in range(len(movie.group_sizes)):
        mode, flag, body = movie.group_video(i)
        name = os.path.join(args.output, f"group-{i:03d}-video.bin")
        with open(name, "wb") as f:
            f.write(body)
        print(f"group {i}: mode {mode}, {len(body)} bytes -> {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
