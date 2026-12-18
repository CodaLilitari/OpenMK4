#!/usr/bin/env python3
"""Carry mk4decomp's function names onto the 1998 CD build of MK4.EXE.

mk4decomp (MIT, Copyright (c) 2026 Nathan Casabieille,
https://github.com/nathan-casabieille/mk4decomp) names and sizes all 2,914
functions of *its* build in config/symbols.yaml. The CD build is a different
link of the same sources, so addresses do not carry over. This tool matches
the two function inventories by evidence, in the order the handoff asks for:

  1. link order and size (a monotone sequence alignment over both
     inventories, scored by size agreement);
  2. string and import anchors (a CD function that calls the same rare
     IAT entry, or references the same string text, as a mk4decomp
     function is very likely that function);
  3. call-graph agreement (callers and callees should map to each other;
     used both to refine the alignment and to confirm rows).

Rows are `confirmed` only when strings, imports or the call graph pin them,
and `likely` when order and size agree (unless the import evidence directly
contradicts the pairing). Everything else stays unnamed. Within runs of
identical tiny stubs a `likely` row can still be off by one neighbour; the
evidence column says when a row rests on order+size alone.
mk4decomp's `PendingMatch_*` entries larger than 400 bytes are un-split
regions holding several functions, not single functions; they are never
carried as names.

Inputs (all outside the checkout except --out):
  --exe        the CD build's MK4.EXE (SHA-256 checked)
  --funcs      function inventory of the CD build: `addr name size=N` lines,
               as written by the Ghidra ListFuncs script used in M1
  --mk4decomp  a checkout of nathan-casabieille/mk4decomp
  --out        where to write symbols/mk4_cd.csv

Needs: pip install pefile capstone pyyaml numpy
"""
import argparse
import csv
import hashlib
import io
import os
import re
import sys
from collections import Counter, defaultdict

CD_SHA256 = "45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5"
IMAGE_BASE = 0x400000
PENDING_REGION_MIN = 400   # PendingMatch_* larger than this is a region
GRAPH_EVIDENCE_MAX = 60    # call sets bigger than this are file-level noise


# ---------------------------------------------------------------- CD build

class CdBuild:
    """Function inventory + per-function evidence for the CD exe."""

    def __init__(self, exe_path, funcs_path):
        import pefile

        with open(exe_path, "rb") as f:
            data = f.read()
        digest = hashlib.sha256(data).hexdigest()
        if digest != CD_SHA256:
            raise SystemExit(
                f"{exe_path} is not the CD reference build:\n"
                f"  SHA-256 {digest}\n  expected {CD_SHA256}")
        pe = pefile.PE(exe_path)
        if pe.OPTIONAL_HEADER.ImageBase != IMAGE_BASE:
            raise SystemExit("unexpected image base "
                             f"{pe.OPTIONAL_HEADER.ImageBase:#x}")
        self.sections = {
            s.Name.rstrip(b"\0").decode(): (s.get_data(),
                                             IMAGE_BASE + s.VirtualAddress)
            for s in pe.sections
        }
        self.iat = {}
        for entry in pe.DIRECTORY_ENTRY_IMPORT:
            for imp in entry.imports:
                if imp.name:
                    self.iat[imp.address] = imp.name.decode()
        sizes = {}
        with open(funcs_path) as f:
            func_lines = f.readlines()
        for line in func_lines:
            m = re.match(r"([0-9a-fA-F]{8}) \S+ size=(\d+)", line)
            if m:
                sizes[int(m.group(1), 16)] = int(m.group(2))
        self.addrs = sorted(sizes)
        self.index = {a: i for i, a in enumerate(self.addrs)}
        # A body may not run into the next function.
        self.sizes = []
        for i, a in enumerate(self.addrs):
            nxt = self.addrs[i + 1] if i + 1 < len(self.addrs) else a + sizes[a]
            self.sizes.append(min(sizes[a], nxt - a))
        self.strings = self._strings()
        self.calls, self.apis, self.str_refs = self._evidence()

    def bytes_at(self, va, n):
        for blob, base in self.sections.values():
            if base <= va < base + len(blob):
                return blob[va - base:va - base + n]
        return b""

    def _strings(self):
        out = {}
        for name in (".rdata", ".data"):
            if name not in self.sections:
                continue
            blob, base = self.sections[name]
            for m in re.finditer(rb"[\x20-\x7e]{5,}\x00", blob):
                out[base + m.start()] = m.group()[:-1].decode()
        return out

    def _resolve_api(self, va, depth=0):
        """Follow an import thunk (FF 25 [IAT] / E9 chain) to its API name."""
        b = self.bytes_at(va, 6)
        if len(b) >= 6 and b[0] == 0xFF and b[1] == 0x25:
            return self.iat.get(int.from_bytes(b[2:6], "little"))
        if len(b) >= 5 and b[0] == 0xE9 and depth < 3:
            rel = int.from_bytes(b[1:5], "little", signed=True)
            return self._resolve_api(va + 5 + rel, depth + 1)
        return None

    def _evidence(self):
        import capstone

        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        calls, apis, str_refs = [], [], []
        for i, a in enumerate(self.addrs):
            fcalls, fapis, fstrs = set(), set(), set()
            for ins in md.disasm(self.bytes_at(a, self.sizes[i]), a):
                op = ins.op_str
                if ins.mnemonic in ("call", "jmp"):
                    if op.startswith("0x"):
                        dst = int(op, 16)
                        api = self._resolve_api(dst)
                        if api:
                            fapis.add(api)
                        elif dst in self.index:
                            fcalls.add(self.index[dst])
                    elif op.startswith("dword ptr [0x"):
                        tgt = int(op[13:-1], 16)
                        if tgt in self.iat:
                            fapis.add(self.iat[tgt])
                for tok in re.findall(r"0x[0-9a-f]+", op):
                    v = int(tok, 16)
                    if v in self.strings:
                        fstrs.add(self.strings[v])
                    elif v in self.index and v != a:
                        fcalls.add(self.index[v])  # callback / table entry
            calls.append(fcalls)
            apis.append(fapis)
            str_refs.append(fstrs)
        return calls, apis, str_refs


# -------------------------------------------------------------- mk4decomp

class Decomp:
    """mk4decomp's inventory + evidence mined from its matched C sources."""

    def __init__(self, root):
        import yaml

        with open(os.path.join(root, "config", "symbols.yaml")) as f:
            doc = yaml.safe_load(f)
        self.funcs = []
        for spec in doc["functions"]:
            a = spec["addr"]
            a = int(a, 16) if isinstance(a, str) else int(a)
            self.funcs.append({"addr": a, "name": spec["name"],
                               "size": spec["size"], "file": spec.get("file")})
        self.funcs.sort(key=lambda t: t["addr"])
        self.index = {t["name"]: i for i, t in enumerate(self.funcs)}
        self.sizes = [t["size"] for t in self.funcs]
        self.calls, self.apis, self.str_refs = self._evidence(root)

    def _extract(self, src, names):
        src = "\n".join(l for l in src.splitlines()
                        if not l.lstrip().startswith("#include"))
        apis = set(re.findall(r"g_iat_(\w+)", src))
        called = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", src)) & names
        strs = set(re.findall(r'"([\x20-\x7e]{5,})"', src))
        return apis, called, strs

    def _body_span(self, src, name):
        """The `{...}` body of name's definition in src, or None."""
        m = re.search(r"(?<![A-Za-z_])" + re.escape(name)
                      + r"\s*\([^;{]*\)\s*\{", src)
        if not m:
            return None
        depth, j = 0, m.end() - 1
        start = j
        while j < len(src):
            if src[j] == "{":
                depth += 1
            elif src[j] == "}":
                depth -= 1
                if depth == 0:
                    return src[start:j + 1]
            j += 1
        return None

    def _evidence(self, root):
        names = set(self.index)
        by_file = defaultdict(list)
        for i, t in enumerate(self.funcs):
            by_file[t["file"]].append(i)
        calls = [set() for _ in self.funcs]
        apis = [set() for _ in self.funcs]
        str_refs = [set() for _ in self.funcs]
        for fn, idxs in by_file.items():
            src = ""
            if fn:
                try:
                    with open(os.path.join(root, fn.replace("/", os.sep)),
                              errors="replace") as f:
                        src = f.read()
                except OSError:
                    src = ""
            fapis, fcalled, fstrs = self._extract(src, names)
            for i in idxs:
                body = self._body_span(src, self.funcs[i]["name"])
                if body is not None:
                    a, c, s = self._extract(body, names)
                else:  # macro-built or unsplit: file-level evidence
                    a, c, s = fapis, fcalled, fstrs
                apis[i], str_refs[i] = a, s
                calls[i] = {self.index[n] for n in c
                            if n != self.funcs[i]["name"]}
        return calls, apis, str_refs


# --------------------------------------------------------------- matching

def _users(evidence):
    counts = Counter()
    for s in evidence:
        for x in s:
            counts[x] += 1
    return counts


def pair_scores(cd, dc):
    """Base alignment scores: size agreement plus rare string/API anchors
    plus a nudge where the two links coincide at the same address+size."""
    import numpy as np

    osizes = np.array(cd.sizes, dtype=np.int32)
    tsizes = np.array(dc.sizes, dtype=np.int32)
    delta = np.abs(osizes[:, None] - tsizes[None, :])
    pair = np.where(delta == 0, 3,
                    np.where(delta <= 4, 1,
                             np.where(delta <= 16, 0, -2))).astype(np.int16)
    for oev, tev, limit, bonus in ((cd.apis, dc.apis, 4, 6),
                                   (cd.str_refs, dc.str_refs, 3, 6)):
        ou, tu = _users(oev), _users(tev)
        by_token = defaultdict(list)
        for j, s in enumerate(tev):
            for x in s:
                by_token[x].append(j)
        for i, s in enumerate(oev):
            for x in s:
                if ou[x] <= limit and tu.get(x, 99) <= limit:
                    for j in by_token.get(x, []):
                        pair[i, j] += bonus
    taddr = {t["addr"]: j for j, t in enumerate(dc.funcs)}
    for a, i in cd.index.items():
        j = taddr.get(a)
        if j is not None and cd.sizes[i] == dc.sizes[j]:
            pair[i, j] += 4
    return pair


def align(pair, n, m):
    """Monotone (Needleman-Wunsch) alignment; returns [(cd_i, decomp_j)]."""
    import numpy as np

    GAP = -2
    H = np.zeros((n + 1, m + 1), dtype=np.int32)
    H[:, 0] = GAP * np.arange(n + 1)
    H[0, :] = GAP * np.arange(m + 1)
    direction = np.zeros((n, m), dtype=np.int8)
    for i in range(n):
        diag = H[i, :m] + pair[i].astype(np.int32)
        up = H[i, 1:m + 1] + GAP
        row, drow = H[i + 1], direction[i]
        left = H[i + 1, 0] + GAP
        for j in range(m):
            best, d = diag[j], 0
            if up[j] > best:
                best, d = up[j], 1
            if left > best:
                best, d = left, 2
            row[j + 1] = best
            drow[j] = d
            left = best + GAP
    pairs = []
    i, j = n, m
    while i > 0 and j > 0:
        d = direction[i - 1, j - 1]
        if d == 0:
            pairs.append((i - 1, j - 1))
            i, j = i - 1, j - 1
        elif d == 1:
            i -= 1
        else:
            j -= 1
    pairs.reverse()
    return pairs


def callers_of(calls, count):
    out = [set() for _ in range(count)]
    for i, cs in enumerate(calls):
        for c in cs:
            out[c].add(i)
    return out


def agreement(cd, dc, i, j, t2o, ocallers, tcallers):
    """How many of decomp function j's neighbours, carried through the
    current mapping, are also neighbours of CD function i."""
    if len(dc.calls[j]) > GRAPH_EVIDENCE_MAX:
        return 0
    exp = {t2o[c] for c in dc.calls[j] if c in t2o}
    n = len(exp & cd.calls[i])
    if len(tcallers[j]) <= GRAPH_EVIDENCE_MAX:
        exp = {t2o[c] for c in tcallers[j] if c in t2o}
        n += len(exp & ocallers[i])
    return n


def refine(cd, dc, pair, pairs, rounds=2):
    n, m = len(cd.addrs), len(dc.funcs)
    ocallers = callers_of(cd.calls, n)
    tcallers = callers_of(dc.calls, m)
    for _ in range(rounds):
        t2o = {j: i for i, j in pairs}
        filled, last = [], 0
        pos = dict(pairs)
        for i in range(n):
            last = pos.get(i, last)
            filled.append(last)
        p2 = pair.copy()
        for i in range(n):
            c = filled[i]
            for j in range(max(0, c - 24), min(m, c + 25)):
                ag = agreement(cd, dc, i, j, t2o, ocallers, tcallers)
                if ag:
                    p2[i, j] += min(ag, 5) * 3
        pairs = align(p2, n, m)
    return pairs, ocallers, tcallers


def classify(cd, dc, pairs, ocallers, tcallers):
    """[(cd_i, decomp_j, confidence, evidence_text)] for carried names."""
    t2o = {j: i for i, j in pairs}
    oapi_u, tapi_u = _users(cd.apis), _users(dc.apis)
    ostr_u, tstr_u = _users(cd.str_refs), _users(dc.str_refs)
    rows = []
    for i, j in pairs:
        t = dc.funcs[j]
        d = abs(cd.sizes[i] - dc.sizes[j])
        if d > 16:
            continue
        if (t["name"].startswith("PendingMatch")
                and dc.sizes[j] > PENDING_REGION_MIN):
            continue
        shared_api = sorted(x for x in cd.apis[i] & dc.apis[j]
                            if oapi_u[x] <= 4 and tapi_u[x] <= 4)
        shared_str = sorted(x for x in cd.str_refs[i] & dc.str_refs[j]
                            if ostr_u[x] <= 3 and tstr_u[x] <= 3)
        ag = agreement(cd, dc, i, j, t2o, ocallers, tcallers)
        graph_empty = (not cd.calls[i] and not ocallers[i]
                       and not dc.calls[j] and not tcallers[j])
        ev = [f"size {cd.sizes[i]} vs {dc.sizes[j]}"]
        if ag:
            ev.append(f"call graph {ag}")
        if shared_api:
            ev.append("imports " + ", ".join(shared_api[:3]))
        if shared_str:
            ev.append("strings " + ", ".join(repr(s) for s in shared_str[:2]))
        if d <= 4 and (shared_api or shared_str or ag >= 3
                       or (ag >= 2 and d == 0)):
            rows.append((i, j, "confirmed", "; ".join(ev)))
        elif d <= 4:
            # The handoff's `likely` band: order and size agree. The one
            # exception is hard contradicting evidence (both sides call
            # imports, with none in common).
            if cd.apis[i] and dc.apis[j] and not (cd.apis[i] & dc.apis[j]):
                continue
            if ag == 0 and not graph_empty:
                ev.append("order+size only")
            rows.append((i, j, "likely", "; ".join(ev)))
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--exe", required=True, help="CD build MK4.EXE")
    ap.add_argument("--funcs", required=True,
                    help="Ghidra ListFuncs inventory of the CD build")
    ap.add_argument("--mk4decomp", required=True, help="mk4decomp checkout")
    ap.add_argument("--out", required=True, help="symbols/mk4_cd.csv to write")
    args = ap.parse_args(argv)

    cd = CdBuild(args.exe, args.funcs)
    dc = Decomp(args.mk4decomp)
    print(f"CD functions: {len(cd.addrs)}; mk4decomp functions: {len(dc.funcs)}")
    pair = pair_scores(cd, dc)
    pairs = align(pair, len(cd.addrs), len(dc.funcs))
    pairs, ocallers, tcallers = refine(cd, dc, pair, pairs)
    rows = classify(cd, dc, pairs, ocallers, tcallers)

    buf = io.StringIO()
    buf.write(f"# Mortal Kombat 4 (1998 CD build) MK4.EXE SHA-256 {CD_SHA256} "
              f"image base 0x{IMAGE_BASE:08X}\n")
    buf.write("# Seeded from mk4decomp (MIT, Copyright (c) 2026 Nathan "
              "Casabieille) config/symbols.yaml by tools/mk4_symmap.py - "
              "see NOTICE. Names are mk4decomp's; a name's embedded address "
              "(..._004xxxxx), if any, is mk4decomp's build address, "
              "not this row's.\n")
    w = csv.writer(buf, lineterminator="\n")
    w.writerow(["address", "name", "kind", "confidence", "comment"])
    for i, j, conf, ev in sorted(rows, key=lambda r: cd.addrs[r[0]]):
        t = dc.funcs[j]
        comment = (f"mk4decomp {t['name']} @{t['addr']:08X} "
                   f"({t['file']}); evidence: {ev}")
        w.writerow([f"{cd.addrs[i]:08X}", t["name"], "func", conf, comment])
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", newline="") as f:
        f.write(buf.getvalue())

    conf = Counter(r[2] for r in rows)
    carried = {r[1] for r in rows}
    pending_regions = sum(
        1 for j, t in enumerate(dc.funcs)
        if t["name"].startswith("PendingMatch")
        and dc.sizes[j] > PENDING_REGION_MIN)
    print(f"wrote {args.out}: {len(rows)} named rows "
          f"({conf['confirmed']} confirmed, {conf['likely']} likely)")
    print(f"of mk4decomp's {len(dc.funcs)}: {len(carried)} carried, "
          f"{len(dc.funcs) - len(carried)} not carried "
          f"({pending_regions} are PendingMatch regions, not functions)")
    print(f"CD functions left unnamed: {len(cd.addrs) - len(rows)} "
          f"of {len(cd.addrs)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
