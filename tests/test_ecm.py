"""Exercise tools/ecm.py with synthetic data only (no game files).

Covers the ADPCM step/predictor walk on hand-computed nibbles, the ESF
header, an ECM container built in memory, a raw (mode 0) EDL record and
a mode-1 EDL stream produced by a small test encoder (literal block +
coded block with a back-reference).
"""

import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import ecm


# --------------------------------------------------------------- ADPCM

class AdpcmTest(unittest.TestCase):
    def test_first_samples_by_hand(self):
        # state (pred=0, idx=0), step=7.
        # nibble 0: diff = 7>>3 = 0 -> pred 0; idx -> max(0, 0-1) = 0
        # nibble 7: diff = 0 + 7 + 3 + 1 = 11 -> pred 11; idx -> 8
        # nibble 15 (sign): step=STEP[8]=16, diff = -(2+16+8+4) = -30
        #   -> pred -19; idx -> 8+8 = 16
        pcm, pred, idx = ecm.decode_adpcm(bytes([0x07, 0xF0]), 3)
        self.assertEqual(struct.unpack("<3h", pcm), (0, 11, -19))
        self.assertEqual((pred, idx), (-19, 16))

    def test_step_table_shape(self):
        self.assertEqual(len(ecm.STEP_TABLE), 89)
        self.assertEqual(ecm.STEP_TABLE[0], 7)
        self.assertEqual(ecm.STEP_TABLE[-1], 32767)
        self.assertEqual(ecm.STEP_TABLE[5], 12)  # the non-canonical entry


class EsfTest(unittest.TestCase):
    def test_raw_8bit(self):
        payload = bytes(range(16))
        word = len(payload)  # mono, 11025 Hz, raw
        data = ecm.ESF_MAGIC + struct.pack("<I", word) + payload
        pcm, bits, rate, ch = ecm.parse_esf(data)
        self.assertEqual((pcm, bits, rate, ch), (payload, 8, 11025, 1))

    def test_adpcm_esf(self):
        nibbles = bytes([0x07, 0xF0, 0x00, 0x00])     # 4 B encoded
        word = (len(nibbles) * 4) | (1 << 29) | (1 << 30)  # ADPCM 22050
        data = ecm.ESF_MAGIC + struct.pack("<I", word) + nibbles
        pcm, bits, rate, ch = ecm.parse_esf(data)
        self.assertEqual((bits, rate, ch), (16, 22050, 1))
        self.assertEqual(struct.unpack("<3h", pcm[:6]), (0, 11, -19))
        self.assertEqual(len(pcm), 16)  # 8 samples


# ------------------------------------------------------------- EDL codec

class BitWriter:
    """LSB-first writer matching ecm.BitReader (and the game's reader)."""

    def __init__(self):
        self._acc = 0
        self._nbits = 0
        self._out = bytearray()

    def write(self, value, n):
        self._acc |= (value & ((1 << n) - 1)) << self._nbits
        self._nbits += n
        while self._nbits >= 8:
            self._out.append(self._acc & 0xFF)
            self._acc >>= 8
            self._nbits -= 8

    def write_code(self, code, n):
        """Canonical Huffman code: bits go in most-significant first."""
        for k in range(n - 1, -1, -1):
            self.write((code >> k) & 1, 1)

    def bytes(self):
        if self._nbits:
            self._out.append(self._acc & 0xFF)
        return bytes(self._out)


def encode_lengths(w, lengths):
    """One alphabet header, tracking the running previous length."""
    w.write(len(lengths), 9)
    prev = encode_lengths.prev
    for length in lengths:
        if length != prev:
            w.write(1, 1)
            w.write(length, 4)
            prev = length
        else:
            w.write(0, 1)
    encode_lengths.prev = prev


encode_lengths.prev = 0


class EdlTest(unittest.TestCase):
    def test_literal_block_only(self):
        w = BitWriter()
        w.write(0, 1)                    # literal block
        w.write(5, 15)
        for b in b"HELLO":
            w.write(b, 8)
        w.write(1, 1)                    # finished
        self.assertEqual(ecm.decode_edl(w.bytes(), 5), b"HELLO")

    def test_coded_block_with_backreference(self):
        # Literal/length alphabet over symbols 0..257: give 'A'(65),
        # 'B'(66), end(256) and length-sym 257 a 2-bit code each:
        # canonical order (length, symbol): 65->0b00, 66->0b01,
        # 256->0b10, 257->0b11. Distance alphabet: symbol 0, 1-bit code 0.
        lit = [0] * 258
        for s in (65, 66, 256, 257):
            lit[s] = 2
        dist = [1]
        w = BitWriter()
        encode_lengths.prev = 0
        w.write(1, 1)                    # coded block
        encode_lengths(w, lit)
        encode_lengths(w, dist)
        w.write_code(0b00, 2)            # 'A'
        w.write_code(0b01, 2)            # 'B'
        w.write_code(0b11, 2)            # length symbol 257 (len 3, 0 extra)
        w.write_code(0, 1)               # distance symbol 0 -> back 1
        w.write_code(0b10, 2)            # end of block
        w.write(1, 1)                    # finished
        # 'A','B', then copy 3 from distance 1 -> 'B','B','B'
        self.assertEqual(ecm.decode_edl(w.bytes(), 5), b"ABBBB")

    def test_size_check_fires(self):
        w = BitWriter()
        w.write(0, 1)
        w.write(2, 15)
        w.write(65, 8)
        w.write(66, 8)
        w.write(1, 1)
        with self.assertRaises(ValueError):
            ecm.decode_edl(w.bytes(), 3)


# ------------------------------------------------------------ ECM file

class EcmFileTest(unittest.TestCase):
    def build_movie(self, path):
        # One group: silent audio (nibble 0 keeps pred at 0), raw video.
        video = bytes(range(64))
        edl = (ecm.EDL_MAGIC + bytes([0x00])
               + struct.pack("<II", 12 + len(video), len(video)) + video)
        group = (ecm.SEC_MAGIC + bytes(ecm.AUDIO_BYTES) + b"\0\0\0" + edl)
        header = bytearray(ecm.ECM_HEADER_SIZE)
        struct.pack_into("<II", header, 0, ecm.ECM_MAGIC, 15)
        struct.pack_into("<I", header, 8, len(group))
        Path(path).write_bytes(bytes(header) + group)

    def test_container_round_trip(self):
        with tempfile.TemporaryDirectory() as td:
            path = str(Path(td) / "x.ECM")
            self.build_movie(path)
            movie = ecm.Ecm(path)
            self.assertEqual(movie.frame_count, 15)
            mode, flag, body = movie.group_video(0)
            self.assertEqual((mode, flag), (0, 0))
            self.assertEqual(body, bytes(range(64)))
            pcm = movie.group_audio_pcm(0)
            self.assertEqual(len(pcm), 44100)
            self.assertTrue(all(b == 0 for b in pcm))  # silence in, silence out


if __name__ == "__main__":
    unittest.main()
