"""Exercise tools/fsys.py with synthetic data only (no game files).

Hash vectors are computed by hand from the algorithm's statement
(position-shifted sum of sign-extended bytes, plus the length), and the
archive tests build a tiny FILESYS.DAT in a temp dir.
"""

import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fsys


class HashTest(unittest.TestCase):
    def test_hand_vectors(self):
        # "A": 0x41 at shift 0, + length 1 = 66
        self.assertEqual(fsys.fsys_hash("A"), 66)
        # "AB": 0x41 + (0x42 << 8) + 2
        self.assertEqual(fsys.fsys_hash("AB"), 0x41 + (0x42 << 8) + 2)
        # "ABCD": bytes at shifts 0, 8, 16, 24, + 4
        expect = 0x41 + (0x42 << 8) + (0x43 << 16) + (0x44 << 24) + 4
        self.assertEqual(fsys.fsys_hash("ABCD"), expect & 0xFFFFFFFF)
        # Shift wraps after 4 chars: "ABCDE" puts E at shift 0 again.
        self.assertEqual(fsys.fsys_hash("ABCDE"),
                         (expect - 4 + 0x45 + 5) & 0xFFFFFFFF)

    def test_normalizes_case(self):
        self.assertEqual(fsys.fsys_hash(r"c:\source\mk4\win\menu.tga"),
                         fsys.fsys_hash(r"C:\SOURCE\MK4\WIN\MENU.TGA"))

    def test_sign_extension(self):
        # Byte 0x80 enters the sum as (signed char)0x80 == -128.
        self.assertEqual(fsys.fsys_hash("A"),
                         (0x41 + (-128 << 8) + 2) & 0xFFFFFFFF)


def build_archive(dirpath, files):
    """files: {path: bytes}. Writes a synthetic FILESYS.DAT."""
    payload = bytearray()
    entries = []
    offset = fsys.HEADER_SIZE
    for path in sorted(files, key=fsys.fsys_hash):
        data = files[path]
        entries.append((fsys.fsys_hash(path), offset, len(data)))
        payload += data
        offset += len(data)
    header = bytearray(fsys.HEADER_SIZE)
    for i, entry in enumerate(entries):
        fsys.ENTRY.pack_into(header, i * fsys.ENTRY.size, *entry)
    dat = Path(dirpath) / "FILESYS.DAT"
    dat.write_bytes(bytes(header) + bytes(payload))
    return dat


class ArchiveTest(unittest.TestCase):
    def test_list_find_read(self):
        files = {
            r"c:\source\mk4\win\menu.tga": b"TGA-DATA" * 10,
            r"c:\source\mk4\win\sound\pcmk0021.esf": b"ESF\x06xxxx",
            r"C:\SOURCE\MK4\WIN\GEOGFX\SC_GEO.GEO": bytes(range(256)),
        }
        with tempfile.TemporaryDirectory() as td:
            with fsys.Archive(str(build_archive(td, files))) as arc:
                self.assertEqual(len(arc.entries), 3)
                # Lookup is case-insensitive through normalization.
                idx = arc.find(r"c:\source\mk4\win\geogfx\sc_geo.geo")
                self.assertIsNotNone(idx)
                self.assertEqual(arc.read(idx), bytes(range(256)))
                self.assertIsNone(arc.find(r"c:\source\mk4\win\missing.tga"))

    def test_extract_by_name(self):
        files = {r"c:\source\mk4\win\menu.tga": b"picture"}
        with tempfile.TemporaryDirectory() as td:
            with fsys.Archive(str(build_archive(td, files))) as arc:
                rc = fsys.cmd_extract(arc, td, None,
                                      r"c:\source\mk4\win\menu.tga",
                                      None, None, False)
            self.assertEqual(rc, 0)
            self.assertEqual((Path(td) / "menu.tga").read_bytes(), b"picture")

    def test_name_recovery_candidates(self):
        # A tiny "exe" carrying the same string shapes the real one has.
        strings = [
            r"c:\source\mk4\win\menu.tga",
            r"c:\source\mk4\win\geogfx\%s",
            r"c:\source\mk4\win\sound\pcmk%04ld.esf",
            "sc_geo.geo",
            "pcmk0021.esf",
        ]
        blob = b"\x00".join(s.encode() for s in strings) + b"\x00"
        files = {
            r"c:\source\mk4\win\menu.tga": b"a",
            r"c:\source\mk4\win\geogfx\sc_geo.geo": b"b",
            r"c:\source\mk4\win\sound\pcmk0021.esf": b"c",
            r"c:\source\mk4\win\sound\pcmk1234.esf": b"d",
        }
        with tempfile.TemporaryDirectory() as td:
            with fsys.Archive(str(build_archive(td, files))) as arc:
                exe = Path(td) / "fake.exe"
                exe.write_bytes(blob)
                names = fsys.recover_names(arc, str(exe))
                self.assertEqual(len(names), 4)


if __name__ == "__main__":
    unittest.main()
