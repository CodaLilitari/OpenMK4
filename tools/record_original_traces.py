#!/usr/bin/env python3
"""Record deterministic observation traces from the unmodified 1998 CD MK4.EXE.

Launches MK4.EXE from an external install folder (with the OpenMK4 dsound.dll
proxy beside it) under a scripted input schedule (OMK4_INPUT_SCRIPT) and
records per-frame fighter/input/state TSVs outside the checkout.

No game data is stored in or written to the repository. Tools stay read-only
on game files; trace outputs go under --out-dir (outside the checkout).

Usage:
    python3 tools/record_original_traces.py --install E:\\OpenMK4-work\\install \\
        --cue "E:\\OpenMK4-work\\cd\\image\\Mortal Kombat 4 (USA).cue" \\
        --out-dir E:\\OpenMK4-work\\traces --scenario all
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

# Expected CD MK4.EXE SHA-256 (data/known-files.json).
CD_EXE_SHA256 = "45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5"

# Virtual keys from the CD build's ResetConfigToDefaults table (0x004F2690):
#   0D = ENTER (skip intro movies)
#   31 = '1' (P1 Start)       32 = '2' (P2 Start / join-in)
#   53 = 'S' (P1 Right)       25 = VK_LEFT (P2 Left)
#   54 = 'T' (P1 HP/confirm)  67 = VK_NUMPAD7 (P2 HP/confirm)
#   55 = 'U' (P1 HK)          69 = VK_NUMPAD9 (P2 HK)
#   4A = 'J' (P1 LK)          66 = VK_NUMPAD6 (P2 LK)
SCENARIOS: dict[str, dict[str, object]] = {
    "arcade": {
        "description": "CD build: skip logos -> P1 start -> Arcade Kai vs Scorpion fight with movement and attacks",
        "stop_frame": 1200,
        "script": (
            "190-200:0D,245-260:0D,290-305:0D,"
            "350-360:31,420-430:54,500-510:54,580-590:54,660-670:54,"
            "760-810:53,820-840:54,860-880:55,900-920:4A,950-1000:53,1010-1030:54"
        ),
    },
    "versus": {
        "description": "CD build: skip logos -> P1 start -> P2 join-in -> 2P Versus fight with both P1 and P2 inputs",
        "stop_frame": 1750,
        "script": (
            "190-200:0D,245-260:0D,290-305:0D,"
            "350-360:31,420-430:54,500-510:54,580-590:54,660-670:54,"
            "860-875:32,960-970:54,990-1000:67,1080-1090:54,1110-1120:67,"
            "1260-1320:53,1260-1320:25,1340-1360:54,1380-1400:67,"
            "1430-1470:53,1430-1470:25,1490-1510:55,1530-1550:69,"
            "1580-1610:54,1620-1650:67"
        ),
    },
}

EXPECTED_HEADER = [
    "frame", "fight_tick", "timer", "game_state", "game_mode",
    "in_a4", "in_a8", "in_b0",
    "p1_hp", "p1_x", "p1_y", "p1_z", "p1_anim", "p1_move_fn",
    "p2_hp", "p2_x", "p2_y", "p2_z", "p2_anim", "p2_move_fn",
]


def parse_trace_tsv(path: Path) -> list[dict[str, str]]:
    """Parse an M6 TSV trace into a list of row dicts."""
    lines = path.read_text(encoding="utf-8").splitlines()
    if not lines:
        raise ValueError(f"empty trace file: {path}")
    header = lines[0].split("\t")
    if header != EXPECTED_HEADER:
        raise ValueError(f"unexpected header in {path}: {header!r}")
    rows: list[dict[str, str]] = []
    for lineno, line in enumerate(lines[1:], start=2):
        if not line.strip():
            continue
        parts = line.split("\t")
        if len(parts) != len(header):
            raise ValueError(f"malformed row {lineno} in {path}: expected {len(header)} cols, got {len(parts)}")
        rows.append(dict(zip(header, parts)))
    return rows


def summarize_trace(path: Path) -> dict[str, object]:
    """Compute a numeric summary + SHA-256 digest of a recorded trace TSV."""
    raw = path.read_bytes()
    rows = parse_trace_tsv(path)
    active = [r for r in rows if int(r["p1_hp"]) > 0 or int(r["p2_hp"]) > 0]
    p1_hps = [int(r["p1_hp"]) for r in active]
    p2_hps = [int(r["p2_hp"]) for r in active]
    p1_xs = [int(r["p1_x"]) for r in active]
    p2_xs = [int(r["p2_x"]) for r in active]
    timers = [int(r["timer"]) for r in active]
    p1_moves = sorted({r["p1_move_fn"] for r in active if r["p1_move_fn"] != "00000000"})
    p2_moves = sorted({r["p2_move_fn"] for r in active if r["p2_move_fn"] != "00000000"})
    p1_input_frames = sum(
        1 for r in rows
        if (int(r["in_a4"], 16) & 0x00FF) != 0x00FF
        or (int(r["in_a8"], 16) & 0x000F) != 0x000F
        or (int(r["in_b0"], 16) & 0x1804) != 0x1804
    )
    p2_input_frames = sum(
        1 for r in rows
        if (int(r["in_a4"], 16) & 0xFF00) != 0xFF00
        or (int(r["in_a8"], 16) & 0x00F0) != 0x00F0
        or (int(r["in_b0"], 16) & 0x0023) != 0x0023
    )
    return {
        "file": path.name,
        "sha256": hashlib.sha256(raw).hexdigest(),
        "total_frames": len(rows),
        "last_frame": int(rows[-1]["frame"]) if rows else 0,
        "active_fight_frames": len(active),
        "first_fight_frame": int(active[0]["frame"]) if active else None,
        "timer_max": max(timers) if timers else None,
        "timer_min": min(timers) if timers else None,
        "p1_hp_max": max(p1_hps) if p1_hps else None,
        "p1_hp_min": min(p1_hps) if p1_hps else None,
        "p2_hp_max": max(p2_hps) if p2_hps else None,
        "p2_hp_min": min(p2_hps) if p2_hps else None,
        "p1_x_span": [min(p1_xs), max(p1_xs)] if p1_xs else None,
        "p2_x_span": [min(p2_xs), max(p2_xs)] if p2_xs else None,
        "p1_unique_moves": len(p1_moves),
        "p2_unique_moves": len(p2_moves),
        "p1_input_frames": p1_input_frames,
        "p2_input_frames": p2_input_frames,
    }


def to_windows_path(p: str) -> str:
    """Convert /mnt/<drive>/... to <DRIVE>:\\... when invoked from WSL."""
    if len(p) >= 7 and p.startswith("/mnt/") and p[6] == "/":
        drive = p[5].upper()
        rest = p[7:].replace("/", "\\")
        return f"{drive}:\\{rest}"
    return p


def to_host_path(p: str) -> Path:
    """Convert <DRIVE>:\\... to /mnt/<drive>/... on POSIX/WSL."""
    if os.name != "nt" and len(p) >= 3 and p[1] == ":" and p[2] in ("\\", "/"):
        drive = p[0].lower()
        rest = p[3:].replace("\\", "/")
        return Path(f"/mnt/{drive}/{rest}")
    return Path(p)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def run_scenario(
    name: str,
    install_dir: str,
    cue_path: str,
    out_dir: str,
    timeout_sec: int,
    extra_env: dict[str, str] | None = None,
) -> dict[str, object]:
    spec = SCENARIOS[name]
    host_install = to_host_path(install_dir)
    exe_path = host_install / "MK4.EXE"
    if not exe_path.is_file():
        raise FileNotFoundError(f"MK4.EXE not found at {exe_path}")
    exe_hash = sha256_file(exe_path)
    if exe_hash != CD_EXE_SHA256:
        raise RuntimeError(f"refusing non-CD MK4.EXE (got {exe_hash}, expected {CD_EXE_SHA256})")
    if not (host_install / "dsound.dll").is_file():
        raise FileNotFoundError(f"hook dsound.dll not found beside MK4.EXE in {host_install}")

    host_out = to_host_path(out_dir)
    host_out.mkdir(parents=True, exist_ok=True)
    trace_host = host_out / f"trace_{name}.tsv"
    if trace_host.exists():
        trace_host.unlink()

    win_install = to_windows_path(install_dir)
    win_exe = f"{win_install}\\MK4.EXE"
    win_cue = to_windows_path(cue_path)
    win_trace = to_windows_path(str(trace_host))

    env_map = {
        "OMK4_CD_CUE": win_cue,
        "OMK4_TRACE_OUT": win_trace,
        "OMK4_INPUT_SCRIPT": str(spec["script"]),
        "OMK4_STOP_FRAME": str(spec["stop_frame"]),
    }
    if extra_env:
        env_map.update(extra_env)

    if os.name == "nt":
        env = os.environ.copy()
        env.update(env_map)
        proc = subprocess.run(
            [win_exe], cwd=win_install, env=env, timeout=timeout_sec, check=False
        )
        rc = proc.returncode
    else:
        ps_lines = [
            f"$env:{k} = '{v}'" for k, v in env_map.items()
        ]
        ps_lines += [
            f"$p = Start-Process -FilePath '{win_exe}' -WorkingDirectory '{win_install}' -PassThru",
            f"$ok = $p.WaitForExit({timeout_sec * 1000})",
            "if (-not $ok) { Stop-Process -Id $p.Id -Force; exit 124 }",
            "exit $p.ExitCode",
        ]
        proc = subprocess.run(
            ["/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe",
             "-NoProfile", "-Command", "; ".join(ps_lines)],
            stdin=subprocess.DEVNULL,
            check=False,
        )
        rc = proc.returncode

    if rc != 0:
        raise RuntimeError(f"scenario {name} exited with code {rc}")
    summary = summarize_trace(trace_host)
    summary["scenario"] = name
    summary["stop_frame"] = spec["stop_frame"]
    return summary


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--install", required=True, help="External CD MK4 install directory")
    ap.add_argument("--cue", required=True, help="Path to user's MK4 CD .cue file")
    ap.add_argument("--out-dir", required=True, help="Output directory (outside checkout)")
    ap.add_argument("--scenario", choices=[*SCENARIOS.keys(), "all"], default="all")
    ap.add_argument("--timeout", type=int, default=60, help="Per-scenario timeout (seconds)")
    ap.add_argument("--json", action="store_true", help="Emit JSON summary")
    ap.add_argument("--shot-frames", default="",
                    help="Also capture the frames the game presents at these frame "
                         "numbers (OMK4_SHOT_FRAMES, e.g. '100-1200/10,1185') as BMPs "
                         "under <out-dir>/shots_<scenario>/ for retail comparisons")
    ap.add_argument("--log-assets", action="store_true",
                    help="Log every FILESYS.DAT open/load with its frame number to "
                         "openmk4-hook.log (OMK4_LOG_FOPEN=1)")
    ap.add_argument("--cam-trace", action="store_true",
                    help="Also write the fight camera node (position + rotation, 16.16) "
                         "every logic step to <out-dir>/cam_<scenario>.tsv (OMK4_CAM_OUT)")
    args = ap.parse_args(argv)

    names = list(SCENARIOS.keys()) if args.scenario == "all" else [args.scenario]
    results = []
    for n in names:
        extra: dict[str, str] = {}
        if args.shot_frames:
            extra["OMK4_SHOT_FRAMES"] = args.shot_frames
            extra["OMK4_SHOT_DIR"] = to_windows_path(
                str(to_host_path(args.out_dir) / f"shots_{n}"))
        if args.log_assets:
            extra["OMK4_LOG_FOPEN"] = "1"
        if args.cam_trace:
            extra["OMK4_CAM_OUT"] = to_windows_path(
                str(to_host_path(args.out_dir) / f"cam_{n}.tsv"))
        results.append(run_scenario(n, args.install, args.cue, args.out_dir,
                                    args.timeout, extra))
    if args.json:
        print(json.dumps(results, indent=2))
    else:
        for r in results:
            print(
                f"[{r['scenario']}] frames={r['total_frames']} active={r['active_fight_frames']} "
                f"timer={r['timer_max']}->{r['timer_min']} "
                f"p1_hp={r['p1_hp_max']}->{r['p1_hp_min']} x={r['p1_x_span']} moves={r['p1_unique_moves']} "
                f"p2_hp={r['p2_hp_max']}->{r['p2_hp_min']} x={r['p2_x_span']} moves={r['p2_unique_moves']} "
                f"sha256={str(r['sha256'])[:16]}..."
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())
