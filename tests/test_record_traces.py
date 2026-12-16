"""Unit tests for tools/record_original_traces.py on synthetic TSV data (no game files)."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import record_original_traces as rot


class RecordTracesTest(unittest.TestCase):
    def test_parse_and_summarize_synthetic_trace(self) -> None:
        header = "\t".join(rot.EXPECTED_HEADER)
        rows = [
            header,
            "1\t1\t0\t0\t0\tffffffff\tffffffff\tffffffff\t0\t0\t0\t0\t0\t00000000\t0\t0\t0\t0\t0\t00000000",
            "100\t98\t99\t0\t0\tfffffff7\tffffffff\tffffffff\t65536\t-85196\t-74829\t0\t10\t00429520\t65536\t85196\t-76873\t0\t10\t00429520",
            "101\t99\t98\t0\t0\tfffffbff\tffffffff\tffffffff\t58328\t-30148\t-74829\t0\t14\t00438a00\t62260\t51120\t-76873\t0\t24\t0045fab0",
        ]
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "trace_synth.tsv"
            p.write_text("\n".join(rows) + "\n", encoding="utf-8")
            s = rot.summarize_trace(p)
        self.assertEqual(s["total_frames"], 3)
        self.assertEqual(s["active_fight_frames"], 2)
        self.assertEqual(s["first_fight_frame"], 100)
        self.assertEqual(s["timer_max"], 99)
        self.assertEqual(s["timer_min"], 98)
        self.assertEqual(s["p1_hp_max"], 65536)
        self.assertEqual(s["p1_hp_min"], 58328)
        self.assertEqual(s["p2_hp_max"], 65536)
        self.assertEqual(s["p2_hp_min"], 62260)
        self.assertEqual(s["p1_x_span"], [-85196, -30148])
        self.assertEqual(s["p2_x_span"], [51120, 85196])
        self.assertEqual(s["p1_unique_moves"], 2)
        self.assertEqual(s["p2_unique_moves"], 2)
        self.assertEqual(s["p1_input_frames"], 1)
        self.assertEqual(s["p2_input_frames"], 1)
        self.assertEqual(len(str(s["sha256"])), 64)

    def test_rejects_bad_header(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "bad.tsv"
            p.write_text("col1\tcol2\n1\t2\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                rot.parse_trace_tsv(p)

    def test_wsl_path_conversion(self) -> None:
        self.assertEqual(
            rot.to_windows_path("/mnt/e/OpenMK4-work/install"),
            r"E:\OpenMK4-work\install",
        )


if __name__ == "__main__":
    unittest.main()
