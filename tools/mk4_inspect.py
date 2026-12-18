#!/usr/bin/env python3
"""Inspect a Mortal Kombat 4 (PC) install folder and/or CD image and report what it is.

Read-only: it never modifies, runs or copies any game file.

    python tools/mk4_inspect.py "C:/GOG Games/Mortal Kombat 4"
    python tools/mk4_inspect.py "Mortal Kombat 4 (USA).cue"
    python tools/mk4_inspect.py path/to/install --json

Each target is either a folder (walked recursively) or a cue sheet whose
file's MODE1/2352 data track is read as ISO 9660.  Every file found is
SHA-256 hashed and checked against data/known-files.json: known digests are
reported as matches, anything else as unknown, and known entries never seen
as missing.

Exit codes: 0 = every file seen is known; 1 = unknown files were seen (or no
MK4 executable was found); 2 = bad arguments, unreadable target or unparsable
image.  Standard library only; Python 3.10+.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_KNOWN = REPO_ROOT / "data" / "known-files.json"

SECTOR = 2352        # raw MODE1/2352 sector size
USER_OFF = 16        # user data starts after sync (12) + header (4)
USER_LEN = 2048      # ISO 9660 logical block


# ---------------------------------------------------------------- hashing

def sha256_stream(chunks) -> str:
    h = hashlib.sha256()
    for chunk in chunks:
        h.update(chunk)
    return h.hexdigest()


def sha256_file(path: Path) -> str:
    def gen():
        with open(path, "rb") as f:
            while True:
                b = f.read(1 << 20)
                if not b:
                    break
                yield b
    return sha256_stream(gen())


# ------------------------------------------------------------- cue parsing

class InspectError(Exception):
    pass


def parse_cue(cue_path: Path) -> list[dict]:
    """Return [{'file': Path, 'mode': str}] per TRACK line, in cue order."""
    tracks: list[dict] = []
    current: Path | None = None
    for raw in cue_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if line.upper().startswith("FILE "):
            rest = line[5:].strip()
            if rest.startswith('"'):
                end = rest.find('"', 1)
                name = rest[1:end]
            else:
                name = rest.split()[0]
            current = cue_path.parent / name
        elif line.upper().startswith("TRACK "):
            if current is None:
                raise InspectError(f"TRACK before FILE in {cue_path}")
            parts = line.split()
            tracks.append({"file": current, "mode": parts[2] if len(parts) > 2 else ""})
    if not tracks:
        raise InspectError(f"no tracks in cue sheet: {cue_path}")
    return tracks


# ------------------------------------------------- MODE1/2352 ISO 9660 read

class Mode1Image:
    """Random access to the 2048-byte user data of a MODE1/2352 track file."""

    def __init__(self, path: Path):
        self.path = path
        self._f = open(path, "rb")
        size = path.stat().st_size
        if size % SECTOR:
            raise InspectError(f"{path.name}: size {size} is not a multiple of {SECTOR}")
        self.block_count = size // SECTOR

    def close(self):
        self._f.close()

    def block(self, lba: int) -> bytes:
        if not 0 <= lba < self.block_count:
            raise InspectError(f"{self.path.name}: LBA {lba} out of range")
        self._f.seek(lba * SECTOR + USER_OFF)
        data = self._f.read(USER_LEN)
        if len(data) != USER_LEN:
            raise InspectError(f"{self.path.name}: short sector at LBA {lba}")
        return data

    def read_extent(self, lba: int, size: int):
        """Yield the file bytes of an ISO extent, block by block."""
        remaining = size
        while remaining > 0:
            blk = self.block(lba)
            yield blk[: min(USER_LEN, remaining)]
            remaining -= min(USER_LEN, remaining)
            lba += 1


def _both32(buf: bytes) -> int:  # ISO 9660 both-endian: little half is canonical here
    return struct.unpack_from("<I", buf)[0]


def _dir_record(buf: bytes, off: int) -> dict | None:
    ln = buf[off]
    if ln == 0 or off + ln > len(buf) or ln < 34:
        return None
    rec = buf[off:off + ln]
    name_len = rec[32]
    return {
        "len": ln,
        "lba": _both32(rec[2:10]),
        "size": _both32(rec[10:18]),
        "flags": rec[25],
        "unit": rec[26],
        "gap": rec[27],
        "name_raw": rec[33:33 + name_len],
    }


def _iso_name(raw: bytes) -> str:
    if raw == b"\x00":
        return "."
    if raw == b"\x01":
        return ".."
    return raw.decode("ascii", "replace").split(";")[0]


def walk_iso(img: Mode1Image, lba: int, size: int, prefix: str, out: list[dict]):
    data = b"".join(img.read_extent(lba, size))
    off = 0
    while off < len(data):
        if data[off] == 0:  # padding to the next logical block
            off = (off // USER_LEN + 1) * USER_LEN
            continue
        rec = _dir_record(data, off)
        if rec is None:
            break
        off += rec["len"]
        name = _iso_name(rec["name_raw"])
        if name in (".", ".."):
            continue
        if rec["unit"] or rec["gap"]:
            raise InspectError(f"interleaved ISO file not supported: {prefix}/{name}")
        if rec["flags"] & 0x80:
            raise InspectError(f"multi-extent ISO file not supported: {prefix}/{name}")
        path = f"{prefix}/{name}" if prefix else name
        if rec["flags"] & 2:
            walk_iso(img, rec["lba"], rec["size"], path, out)
        else:
            out.append({"path": path, "lba": rec["lba"], "size": rec["size"]})


def iso_entries(img: Mode1Image) -> tuple[str, list[dict]]:
    pvd = None
    for lba in range(16, 64):
        d = img.block(lba)
        if d[1:6] != b"CD001":
            break
        if d[0] == 1 and pvd is None:
            pvd = d
        if d[0] == 255:
            break
    if pvd is None:
        raise InspectError(f"{img.path.name}: no ISO 9660 primary volume descriptor")
    volume = pvd[40:72].decode("ascii", "replace").rstrip(" \x00")
    root = _dir_record(pvd, 156)
    if root is None:
        raise InspectError(f"{img.path.name}: bad root directory record")
    entries: list[dict] = []
    walk_iso(img, root["lba"], root["size"], "", entries)
    return volume, entries


# ------------------------------------------------------------------ report

def load_known(path: Path) -> dict:
    if not path.exists():
        return {"installers": {}, "files": {}}
    doc = json.loads(path.read_text(encoding="utf-8"))
    return {"installers": doc.get("installers", {}), "files": doc.get("files", {})}


def classify(seen: list[dict], known: dict) -> dict:
    known_files = known["files"]
    known_all = {**known["installers"], **known_files}
    matched, unknown = [], []
    found_digests = set()
    for item in seen:
        entry = known_all.get(item["sha256"])
        if entry is None:
            unknown.append(item)
        else:
            found_digests.add(item["sha256"])
            matched.append({**item, "known_name": entry.get("name"),
                            "build": entry.get("build") or entry.get("source")})
    missing = [
        {"sha256": digest, "name": e.get("name"), "build": e.get("build"), "size": e.get("size")}
        for digest, e in known_files.items() if digest not in found_digests
    ]
    return {"matched": matched, "unknown": unknown, "missing": missing}


def inspect_folder(folder: Path) -> list[dict]:
    seen = []
    for p in sorted(q for q in folder.rglob("*") if q.is_file()):
        seen.append({"path": p.relative_to(folder).as_posix(),
                     "size": p.stat().st_size, "sha256": sha256_file(p), "origin": str(folder)})
    return seen


def inspect_cue(cue_path: Path) -> tuple[list[dict], dict]:
    tracks = parse_cue(cue_path)
    # The cue sheet is itself a known file (data/known-files.json), so hash it
    # too; otherwise a complete image always reports its own cue as missing.
    seen: list[dict] = [{"path": cue_path.name, "size": cue_path.stat().st_size,
                         "sha256": sha256_file(cue_path), "origin": str(cue_path)}]
    info: dict = {"cue": str(cue_path), "tracks": []}
    data_track = None
    for t in tracks:
        bin_path: Path = t["file"]
        if not bin_path.is_file():
            raise InspectError(f"cue references missing file: {bin_path}")
        digest = sha256_file(bin_path)
        seen.append({"path": bin_path.name, "size": bin_path.stat().st_size,
                     "sha256": digest, "origin": str(cue_path)})
        info["tracks"].append({"file": bin_path.name, "mode": t["mode"], "sha256": digest})
        if t["mode"].upper().startswith("MODE1") and data_track is None:
            data_track = bin_path
    if data_track is not None:
        img = Mode1Image(data_track)
        try:
            volume, entries = iso_entries(img)
            info["volume"] = volume
            for e in entries:
                digest = sha256_stream(img.read_extent(e["lba"], e["size"]))
                seen.append({"path": e["path"], "size": e["size"], "sha256": digest,
                             "origin": f"{cue_path}!{data_track.name}"})
        finally:
            img.close()
    return seen, info


def build_report(targets: list[Path], known: dict) -> dict:
    seen: list[dict] = []
    images = []
    for target in targets:
        if target.is_dir():
            seen += inspect_folder(target)
        elif target.suffix.lower() == ".cue":
            items, info = inspect_cue(target)
            seen += items
            images.append(info)
        else:
            raise InspectError(f"target is neither a folder nor a .cue file: {target}")
    result = classify(seen, known)
    exe = any(Path(i["path"]).name.lower() == "mk4.exe" for i in seen)
    return {
        "targets": [str(t) for t in targets],
        "images": images,
        "files_seen": len(seen),
        "matched": result["matched"],
        "unknown": result["unknown"],
        "missing": result["missing"],
        "mk4_exe_found": exe,
    }


def print_text(report: dict):
    print("Targets:")
    for t in report["targets"]:
        print(f"  {t}")
    for img in report["images"]:
        print(f"Image: {img['cue']} (volume {img.get('volume', '?')}, {len(img['tracks'])} tracks)")
    print(f"Files seen: {report['files_seen']}  matched: {len(report['matched'])}  "
          f"unknown: {len(report['unknown'])}  missing (known, not seen): {len(report['missing'])}")
    for m in report["matched"]:
        print(f"  OK      {m['sha256'][:16]}... {m['path']} [{m['build']}]")
    for u in report["unknown"]:
        print(f"  UNKNOWN {u['sha256'][:16]}... {u['path']} ({u['size']} bytes)")
    for m in report["missing"]:
        print(f"  MISSING {m['sha256'][:16]}... {m['name']} [{m['build']}]")
    print(f"MK4 executable found: {'yes' if report['mk4_exe_found'] else 'no'}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(
        description="Inspect an MK4 install folder and/or CD image (read-only).")
    ap.add_argument("targets", nargs="+", type=Path,
                    help="install folder(s) and/or .cue file(s) to inspect")
    ap.add_argument("--json", action="store_true", help="print the report as JSON")
    ap.add_argument("--known", type=Path, default=DEFAULT_KNOWN,
                    help=f"known-files JSON (default: {DEFAULT_KNOWN})")
    args = ap.parse_args(argv)
    for t in args.targets:
        if not t.exists():
            print(f"not found: {t}", file=sys.stderr)
            return 2
    try:
        report = build_report(args.targets, load_known(args.known))
    except (InspectError, OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print_text(report)
    if report["unknown"] or not report["mk4_exe_found"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
