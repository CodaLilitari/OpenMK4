#!/usr/bin/env python3
"""Read-only reader for FILESYS.DAT, MK4's asset archive.

Layout (docs/file-formats.md has the evidence trail): a 0x3000-byte
header of up to 1024 {hash, offset, size} u32 triples, sorted by hash and
terminated by a zero hash, followed by the payloads. Assets are addressed
only by the FSYS hash of their original dev-machine path (normalized to
upper case), so the archive stores no names. `list --exe MK4.EXE`
recovers names by hashing candidate paths built from the exe's own
strings (path prefixes, filename literals, the numbered sound pattern).

Usage:
  python tools/fsys.py FILESYS.DAT list [--exe MK4.EXE]
  python tools/fsys.py FILESYS.DAT extract DEST [--exe MK4.EXE]
                       [--name PATH | --hash 0xHASH | --index N | --all]
  python tools/fsys.py --hash-of "c:\\source\\mk4\\win\\menu.tga"

The archive is only ever opened read-only. Extracted files keep their
recovered relative name where known (the part after the source prefix),
else `entry-<index>-<hash>.bin`. Extract outside the checkout, please:
these are the game's files.
"""
import argparse
import os
import re
import struct
import sys

HEADER_SIZE = 0x3000
ENTRY = struct.Struct("<III")
MAX_ENTRIES = HEADER_SIZE // ENTRY.size


def normalize_path(path):
    """FSYS_NormalizePath (CD build 0x004B1430): upper-case ASCII a-z,
    byte by byte; truncate at 0x3FF chars. Nothing else is rewritten."""
    raw = path.encode("latin-1")[:0x3FF]
    return bytes(c - 0x20 if 0x61 <= c <= 0x7A else c for c in raw)


def fsys_hash(path):
    """FSYS_HashName (CD build 0x004B14C0): sum each byte (sign-extended,
    as a C char) shifted left by a position cycling 0, 8, 16, 24, then
    add the length. All arithmetic mod 2**32."""
    data = normalize_path(path) if isinstance(path, str) else path
    h = 0
    for i, c in enumerate(data):
        signed = c - 0x100 if c >= 0x80 else c
        h = (h + (signed << (8 * (i % 4)))) & 0xFFFFFFFF
    return (h + len(data)) & 0xFFFFFFFF


class Archive:
    def __init__(self, path):
        self._f = open(path, "rb")
        header = self._f.read(HEADER_SIZE)
        if len(header) < HEADER_SIZE:
            raise ValueError(f"{path}: shorter than the 0x3000-byte header")
        self.entries = []  # (hash, offset, size)
        for i in range(MAX_ENTRIES):
            h, off, size = ENTRY.unpack_from(header, i * ENTRY.size)
            if h == 0:
                break
            self.entries.append((h, off, size))
        self.by_hash = {h: i for i, (h, _, _) in enumerate(self.entries)}

    def read(self, index):
        h, off, size = self.entries[index]
        self._f.seek(off)
        data = self._f.read(size)
        if len(data) != size:
            raise ValueError(f"entry {index}: short read ({len(data)} of {size})")
        return data

    def close(self):
        self._f.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
        return False

    def find(self, path):
        """Index of the entry for a dev-machine path, or None."""
        return self.by_hash.get(fsys_hash(path))


# --------------------------------------------------------- name recovery

# Filename-looking strings (with a known asset extension) and full
# dev-machine paths inside the exe seed the candidate list. Directory
# prefixes come from the exe's own format strings (e.g. "geogfx\%s").
_EXT = r"(?:geo|tga|esf|anm|ani|anim|ap0|ap1|bmp|fnt|pal|dat|spr|tex|raw)"
_FILENAME_RE = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_. -]*\." + _EXT + r"$")
_STRING_RE = re.compile(rb"[\x20-\x7e]{4,}\x00")


def exe_strings(exe_path):
    with open(exe_path, "rb") as f:
        data = f.read()
    return [m.group()[:-1].decode("latin-1") for m in _STRING_RE.finditer(data)]


def candidate_paths(exe_path):
    """Yield candidate dev-machine paths derived only from the exe."""
    strings = exe_strings(exe_path)
    prefixes = set()
    filenames = set()
    seen = set()

    def emit(path):
        key = path.upper()
        if key not in seen:
            seen.add(key)
            return path
        return None

    out = []
    for s in strings:
        low = s.lower()
        if ":\\" in s:  # a full path or a path with a %s tail
            if "%" not in s:
                p = emit(s)
                if p:
                    out.append(p)
            head = s.split("%")[0]
            if head.endswith("\\"):
                prefixes.add(head)
            elif "\\" in head:
                prefixes.add(head[: head.rfind("\\") + 1])
        elif _FILENAME_RE.match(s) and "\\" not in s:
            filenames.add(s)
    # Numbered sound pattern, e.g. c:\source\mk4\win\sound\pcmk%04ld.esf
    for s in strings:
        m = re.search(r"%0(\d+)l?d", s)
        if m and ":\\" in s:
            width = int(m.group(1))
            stem, tail = s[: m.start()], s[m.end():]
            for n in range(10 ** width):
                p = emit(f"{stem}{n:0{width}d}{tail}")
                if p:
                    out.append(p)
    # Every bare filename under every discovered directory prefix.
    for prefix in sorted(prefixes):
        for fn in sorted(filenames):
            p = emit(prefix + fn)
            if p:
                out.append(p)
    return out


def recover_names(archive, exe_path):
    """{entry_index: dev-machine path} for every candidate that hits."""
    found = {}
    for cand in candidate_paths(exe_path):
        idx = archive.find(cand)
        if idx is not None and idx not in found:
            found[idx] = cand
    return found


# ------------------------------------------------------------------- CLI

def cmd_list(archive, exe):
    names = recover_names(archive, exe) if exe else {}
    for i, (h, off, size) in enumerate(archive.entries):
        name = names.get(i, "-")
        print(f"{i:5d}  hash=0x{h:08x}  off=0x{off:08x}  size={size:9d}  {name}")
    if exe:
        print(f"# {len(names)} of {len(archive.entries)} names recovered "
              f"from {exe}", file=sys.stderr)
    return 0


def _dest_name(archive, index, names):
    h, _, _ = archive.entries[index]
    path = names.get(index)
    if path:
        rel = path.split("\\win\\", 1)[-1] if "\\win\\" in path.lower() else \
            path.replace(":", "").lstrip("\\")
        return rel.replace("\\", os.sep)
    return f"entry-{index}-0x{h:08x}.bin"


def cmd_extract(archive, dest, exe, name, hash_hex, index, everything):
    names = recover_names(archive, exe) if exe else {}
    if everything:
        wanted = list(range(len(archive.entries)))
    elif name is not None:
        idx = archive.find(name)
        if idx is None:
            print(f"no entry hashes from {name!r} "
                  f"(hash 0x{fsys_hash(name):08x})", file=sys.stderr)
            return 1
        wanted = [idx]
        names.setdefault(idx, name)
    elif hash_hex is not None:
        idx = archive.by_hash.get(int(hash_hex, 16))
        if idx is None:
            print(f"no entry with hash {hash_hex}", file=sys.stderr)
            return 1
        wanted = [idx]
    elif index is not None:
        wanted = [index]
    else:
        print("choose --all, --name, --hash or --index", file=sys.stderr)
        return 2
    for idx in wanted:
        rel = _dest_name(archive, idx, names)
        target = os.path.join(dest, rel)
        os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
        with open(target, "wb") as f:
            f.write(archive.read(idx))
        print(f"entry {idx}: {target}")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("archive", nargs="?", help="FILESYS.DAT")
    ap.add_argument("command", nargs="?", choices=("list", "extract"))
    ap.add_argument("dest", nargs="?", help="extract: destination directory")
    ap.add_argument("--exe", help="MK4.EXE, for name recovery")
    ap.add_argument("--name", help="extract: by dev-machine path")
    ap.add_argument("--hash", dest="hash_hex", help="extract: by hash (hex)")
    ap.add_argument("--index", type=int, help="extract: by entry index")
    ap.add_argument("--all", action="store_true", help="extract: every entry")
    ap.add_argument("--hash-of", metavar="PATH",
                    help="print the FSYS hash of a path and exit")
    args = ap.parse_args(argv)

    if args.hash_of is not None:
        print(f"0x{fsys_hash(args.hash_of):08x}")
        return 0
    if not args.archive or not args.command:
        ap.print_usage(sys.stderr)
        return 2
    archive = Archive(args.archive)
    if args.command == "list":
        return cmd_list(archive, args.exe)
    if not args.dest:
        print("extract needs a destination directory", file=sys.stderr)
        return 2
    return cmd_extract(archive, args.dest, args.exe, args.name,
                       args.hash_hex, args.index, args.all)


if __name__ == "__main__":
    sys.exit(main())
