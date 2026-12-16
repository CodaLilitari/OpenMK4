"""Exercise tools/mk4_symmap.py's matcher on synthetic inventories only.

No game files and no mk4decomp checkout needed: fake evidence objects
stand in for the two builds. Covers the monotone alignment (size-scored,
with a gap), the confidence bands (confirmed needs graph/import/string
evidence; likely is order+size; contradicting imports stay unnamed) and
the PendingMatch-region exclusion.
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import mk4_symmap as sm


class FakeCd:
    def __init__(self, sizes, calls, apis, strs):
        self.addrs = [0x401000 + 0x100 * i for i in range(len(sizes))]
        self.index = {a: i for i, a in enumerate(self.addrs)}
        self.sizes = sizes
        self.calls = calls
        self.apis = apis
        self.str_refs = strs


class FakeDc:
    def __init__(self, specs, calls, apis, strs):
        # specs: [(name, size)]
        self.funcs = [{"addr": 0x401000 + 0x100 * j, "name": n, "size": s,
                       "file": "src/x.c"} for j, (n, s) in enumerate(specs)]
        self.sizes = [s for _, s in specs]
        self.calls = calls
        self.apis = apis
        self.str_refs = strs


def run(cd, dc):
    pair = sm.pair_scores(cd, dc)
    pairs = sm.align(pair, len(cd.addrs), len(dc.funcs))
    pairs, oc, tc = sm.refine(cd, dc, pair, pairs, rounds=1)
    return sm.classify(cd, dc, pairs, oc, tc)


class MatcherTest(unittest.TestCase):
    def test_aligns_with_gap_and_bands(self):
        # CD build has an extra function (index 2, size 77) the other lacks.
        cd = FakeCd(
            sizes=[100, 50, 77, 200, 30],
            calls=[{1, 3}, set(), set(), {4}, set()],
            apis=[set(), set(), set(), {"CreateFileA"}, set()],
            strs=[set(), set(), set(), set(), {"A UNIQUE STRING"}],
        )
        dc = FakeDc(
            specs=[("Alpha", 100), ("Beta", 50), ("Gamma", 200),
                   ("Delta", 30)],
            calls=[{1, 2}, set(), {3}, set()],
            apis=[set(), set(), {"CreateFileA"}, set()],
            strs=[set(), set(), set(), {"A UNIQUE STRING"}],
        )
        rows = {(r[0], dc.funcs[r[1]]["name"]): r[2] for r in run(cd, dc)}
        self.assertEqual(rows.get((0, "Alpha")), "confirmed")   # graph >= 2
        self.assertEqual(rows.get((3, "Gamma")), "confirmed")   # rare import
        self.assertEqual(rows.get((4, "Delta")), "confirmed")   # rare string
        self.assertIn(rows.get((1, "Beta")), ("likely", "confirmed"))
        self.assertFalse(any(i == 2 for i, _ in rows))          # extra CD fn

    def test_contradicting_imports_stay_unnamed(self):
        cd = FakeCd(sizes=[60], calls=[set()], apis=[{"Sleep"}],
                    strs=[set()])
        dc = FakeDc(specs=[("Only", 60)], calls=[set()],
                    apis=[{"RegCloseKey"}], strs=[set()])
        self.assertEqual(run(cd, dc), [])

    def test_pending_region_not_carried(self):
        cd = FakeCd(sizes=[900], calls=[set()], apis=[set()], strs=[set()])
        dc = FakeDc(specs=[("PendingMatch_BigRegion", 900)], calls=[set()],
                    apis=[set()], strs=[set()])
        self.assertEqual(run(cd, dc), [])

    def test_size_mismatch_not_carried(self):
        cd = FakeCd(sizes=[10, 500], calls=[set(), set()],
                    apis=[set(), set()], strs=[set(), set()])
        dc = FakeDc(specs=[("Tiny", 10), ("Huge", 900)],
                    calls=[set(), set()], apis=[set(), set()],
                    strs=[set(), set()])
        rows = run(cd, dc)
        names = {dc.funcs[r[1]]["name"] for r in rows}
        self.assertIn("Tiny", names)
        self.assertNotIn("Huge", names)


if __name__ == "__main__":
    unittest.main()
