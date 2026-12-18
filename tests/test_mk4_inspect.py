"""Exercise tools/mk4_inspect.py with synthetic data only (no game files).

Builds a tiny MODE1/2352 ISO 9660 image in a temp dir, a synthetic
known-files.json, and a synthetic install folder; checks match/unknown/
missing classification and exit codes.
"""

import hashlib
import io
import json
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import mk4_inspect as insp

BLOCK = 2048
SECTOR = 2352


def sector(user: bytes) -> bytes:
    assert len(user) == BLOCK
    return b"\x00" + b"\xff" * 10 + b"\x00" + b"\x00\x02\x00\x01" + user + bytes(SECTOR - 16 - BLOCK)


def both32(n: int) -> bytes:
    return struct.pack("<I", n) + struct.pack(">I", n)


def both16(n: int) -> bytes:
    return struct.pack("<H", n) + struct.pack(">H", n)


def dir_record(name: bytes, lba: int, size: int, is_dir: bool) -> bytes:
    ln = 33 + len(name) + (0 if len(name) % 2 else 1)
    rec = bytearray(ln)
    rec[0] = ln
    rec[2:10] = both32(lba)
    rec[10:18] = both32(size)
    rec[25] = 2 if is_dir else 0
    rec[28:32] = both16(1)
    rec[32] = len(name)
    rec[33:33 + len(name)] = name
    return bytes(rec)


def build_image(root: Path) -> tuple[Path, dict[str, bytes]]:
    """Write track01.bin + test.cue; return (cue, {iso_path: content})."""
    contents = {
        "MK4.EXE": b"MZ synthetic exe" * 10,
        "DATA/FILESYS.DAT": bytes(range(256)) * 12,
    }
    # Layout: 0-15 zero, 16 PVD, 17 terminator, 18 root dir, 19 DATA dir,
    # 20 MK4.EXE, 21-22 FILESYS.DAT.
    blocks: dict[int, bytes] = {}
    blocks[20] = contents["MK4.EXE"].ljust(BLOCK, b"\x00")
    dat = contents["DATA/FILESYS.DAT"]
    blocks[21] = dat[:BLOCK]
    blocks[22] = dat[BLOCK:].ljust(BLOCK, b"\x00")

    data_dir = (dir_record(b"\x00", 19, BLOCK, True)
                + dir_record(b"\x01", 18, BLOCK, True)
                + dir_record(b"FILESYS.DAT;1", 21, len(dat), False))
    blocks[19] = data_dir.ljust(BLOCK, b"\x00")
    root_dir = (dir_record(b"\x00", 18, BLOCK, True)
                + dir_record(b"\x01", 18, BLOCK, True)
                + dir_record(b"MK4.EXE;1", 20, len(contents["MK4.EXE"]), False)
                + dir_record(b"DATA", 19, BLOCK, True))
    blocks[18] = root_dir.ljust(BLOCK, b"\x00")

    pvd = bytearray(BLOCK)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[40:72] = b"MK4TEST".ljust(32, b" ")
    pvd[156:156 + 34] = dir_record(b"\x00", 18, BLOCK, True)
    blocks[16] = bytes(pvd)
    term = bytearray(BLOCK)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1
    blocks[17] = bytes(term)

    bin_path = root / "track01.bin"
    with open(bin_path, "wb") as f:
        for lba in range(23):
            f.write(sector(blocks.get(lba, bytes(BLOCK))))
    cue = root / "test.cue"
    cue.write_text('FILE "track01.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n',
                   encoding="utf-8")
    return cue, contents


def known_doc(entries: list[tuple[bytes, str]], extra_missing=True) -> dict:
    files = {}
    for content, name in entries:
        files[hashlib.sha256(content).hexdigest()] = {
            "name": name, "build": "synthetic", "note": "test", "size": len(content)}
    if extra_missing:
        files["f" * 64] = {"name": "NEVER_SEEN.ECM", "build": "synthetic",
                           "note": "test", "size": 1}
    return {"_comment": "synthetic", "installers": {}, "files": files}


class FolderTests(unittest.TestCase):
    def test_match_unknown_missing(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            install = root / "install"
            install.mkdir()
            known_bytes = b"known exe bytes"
            (install / "mk4.exe").write_bytes(known_bytes)
            (install / "surprise.bin").write_bytes(b"not in the list")
            known_path = root / "known.json"
            known_path.write_text(json.dumps(known_doc([(known_bytes, "mk4.exe")])),
                                  encoding="utf-8")
            report = insp.build_report([install], insp.load_known(known_path))
            self.assertEqual([m["path"] for m in report["matched"]], ["mk4.exe"])
            self.assertEqual([u["path"] for u in report["unknown"]], ["surprise.bin"])
            self.assertEqual([m["name"] for m in report["missing"]], ["NEVER_SEEN.ECM"])
            self.assertTrue(report["mk4_exe_found"])
            with redirect_stdout(io.StringIO()):
                self.assertEqual(insp.main([str(install), "--known", str(known_path)]), 1)

    def test_clean_folder_exits_zero(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td) / "install"
            root.mkdir()
            (root / "mk4.exe").write_bytes(b"only file")
            known_path = Path(td) / "known.json"
            known_path.write_text(
                json.dumps(known_doc([(b"only file", "mk4.exe")], extra_missing=False)),
                encoding="utf-8")
            with redirect_stdout(io.StringIO()):
                self.assertEqual(insp.main([str(root), "--known", str(known_path)]), 0)

    def test_missing_target_exits_two(self):
        with redirect_stderr(io.StringIO()):
            self.assertEqual(insp.main(["definitely-not-here-12345"]), 2)


class CueImageTests(unittest.TestCase):
    def test_mode1_iso_walk_and_hashes(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            cue, contents = build_image(root)
            entries = [(c, p) for p, c in contents.items()]
            track_bytes = (root / "track01.bin").read_bytes()
            entries.append((track_bytes, "track01.bin"))
            # The cue sheet is a known file too (as in data/known-files.json).
            entries.append((cue.read_bytes(), cue.name))
            known_path = root / "known.json"
            known_path.write_text(json.dumps(known_doc(entries, extra_missing=False)),
                                  encoding="utf-8")
            seen, info = insp.inspect_cue(cue)
            self.assertEqual(info["volume"], "MK4TEST")
            by_path = {s["path"]: s["sha256"] for s in seen}
            self.assertEqual(by_path[cue.name], hashlib.sha256(cue.read_bytes()).hexdigest())
            for path, content in contents.items():
                self.assertEqual(by_path[path], hashlib.sha256(content).hexdigest(), path)
            report = insp.build_report([cue], insp.load_known(known_path))
            self.assertEqual(report["unknown"], [])
            self.assertEqual(report["missing"], [])
            self.assertTrue(report["mk4_exe_found"])
            with redirect_stdout(io.StringIO()):
                self.assertEqual(insp.main([str(cue), "--known", str(known_path)]), 0)

    def test_cue_with_missing_bin_exits_two(self):
        with tempfile.TemporaryDirectory() as td:
            cue = Path(td) / "broken.cue"
            cue.write_text('FILE "nope.bin" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n',
                           encoding="utf-8")
            with redirect_stderr(io.StringIO()):
                self.assertEqual(insp.main([str(cue)]), 2)


if __name__ == "__main__":
    unittest.main()
