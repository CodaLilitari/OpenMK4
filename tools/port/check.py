"""Checks the port, src/port, against MK4.EXE (docs/port.md has the method, and what to do when something differs).

Builds the lab, which runs the 1998 game inside a 32-bit Linux process, and then

  1. plays the two fights of docs/traces.md, with the original's code, with the port in its place, and with the port as the
     engine has it: alone, in 64 bits, with nothing of MK4.EXE but its data. Every frame has to be as it was recorded on
     Windows;
  2. plays them again with both versions of every routine, and compares what each call did. On the way it makes trial calls
     of routines that a fight seldom needs;
  3. lets the fighters begin each of their moves, some with a weapon, and play on for a second with random buttons, once with
     the original and once with the port. The game's memory has to end up the same. Then the calls within those moves are
     compared, too;
  4. lets random keys wander through the menus and into every kind of game, once with the original and once with the port, and
     compares all of the game's memory every ten frames.

GAME is a folder with MK4.EXE and FILESYS.DAT of the 1998 CD: its DATA folder, or an installed game. It is only read.
Needs gcc and g++ that can build 32-bit programs (g++-multilib on Debian and Ubuntu) and Python's capstone.

SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
"""

import argparse
import collections
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
PORT, LAB = ROOT / "src" / "port", ROOT / "tools" / "port" / "lab"
sys.path.insert(0, str(ROOT / "tools"))
from record_original_traces import SCENARIOS                                # the keys of both fights

RECORDED = {"arcade": "bf5ff83130e25c4909c8269de9b807b82769d0fc3eb84d453254c9f50aafe7fc",
            "versus": "08ed60cb7a4e948ca27bf92ed328b3853a012c94dc1783fbe65ca4c426f548fd"}

# 32 bits, because the game's pointers are addresses. No optimisation that would make a crash hard to read.
FLAGS = ["-m32", "-fno-pie", "-O1", "-g", "-Wall", "-Wextra", "-Wshadow"]
C_FLAGS = [*FLAGS, "-std=gnu11", "-Wstrict-prototypes", "-Wmissing-prototypes", "-Wno-pointer-to-int-cast"]
# The port's floating-point numbers have 53 bits, as the original's have on Windows (the lab sees to it that it gets them). The
# original calls it with a stack that is only aligned to four bytes.
CXX_FLAGS = [*FLAGS, "-msse2", "-mfpmath=sse", "-mstackrealign", "-std=c++20", "-Wpedantic", "-Wno-missing-braces", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]
# MK4.EXE wants the addresses from 0x400000 on, where Linux would put the lab itself.
LINK_FLAGS = ["-m32", "-no-pie", "-Wl,-Ttext-segment=0x60000000", "-Wl,-z,noexecstack"]
# The same port for the engine (src/port/CMakeLists.txt), with a small program that only plays what it is told.
APART_FLAGS = ["-O2", "-g", "-Wall", "-Wextra", "-Wshadow", f"-I{ROOT / 'src'}"]
APART_C_FLAGS = [*APART_FLAGS, "-std=c11", f"-I{ROOT / 'src' / 'core'}"]
APART_CXX_FLAGS = [*APART_FLAGS, "-DOMK4_APART", "-fwrapv", "-fno-strict-aliasing", "-ffp-contract=off", "-std=c++20", "-Wno-missing-braces",
                   "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics"]


# Behind the original's code there is room for a few routines that it never had (src/port/extras.cpp).
ADDED = range(0x4CFEB4, 0x4D0000)


def routines():
    """All of the port's routines: {address: file:line}."""
    found = {}
    for path in sorted(PORT.glob("*.cpp")):
        for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if m := re.match(r"PORT\(([0-9A-Fa-f]{8})\)", line):
                address = int(m[1], 16)
                if address in found:
                    raise SystemExit(f"{path.name}:{n}: 0x{address:08X} is already in {found[address]}")
                found[address] = f"{path.name}:{n}"
    return found


def ported():
    """Those that the original has as well. Mortal Kombat Gold's have lower addresses than anything of MK4.EXE's (roster.h)."""
    return {address: where for address, where in routines().items() if address >= 0x400000 and address not in ADDED}


def careful(compiler):
    """GCC (13.3 at least) forgets a write to a fixed address if only its upper half is read again, as in `R0 >> 16`. Clang
    does not, and has no such switch."""
    known = subprocess.run([*compiler, "-fno-dse", "-E", "-x", "c", os.devnull], capture_output=True).returncode == 0
    return ["-fno-dse"] if known else []


def build(sources, program, folder, c_flags=C_FLAGS, cxx_flags=CXX_FLAGS, link_flags=LINK_FLAGS):
    """Compiles what has changed, and links it."""
    folder.mkdir(parents=True, exist_ok=True)
    headers = max(p.stat().st_mtime for p in [*PORT.glob("*.h"), *LAB.glob("*.h"), Path(__file__)])
    c, cxx = shlex.split(os.environ.get("CC", "gcc")), shlex.split(os.environ.get("CXX", "g++"))
    more = [*careful(c), *shlex.split(os.environ.get("CFLAGS", ""))]

    def compile_one(source):
        o = folder / f"{source.parent.name}-{source.stem}.o"
        if not o.exists() or o.stat().st_mtime < max(source.stat().st_mtime, headers):
            compiler = [*c, *c_flags] if source.suffix == ".c" else [*cxx, *cxx_flags]
            subprocess.run([*compiler, *more, "-c", str(source), "-o", str(o)], check=True)
        return str(o)

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        objects = list(pool.map(compile_one, sources))
    subprocess.run([*cxx, *link_flags, "-o", str(program), *objects, "-lm"], check=True)
    return program


def build_lab(program, folder):
    return build([*sorted(LAB.glob("*.c")), LAB / "port.cpp", *sorted(PORT.glob("*.cpp"))], program, folder)


def build_alone(program, folder):
    sources = [ROOT / "tools" / "port" / "alone" / "alone.c", *(ROOT / "src" / "core" / f"omk4_{name}.c" for name in ("fsys", "lost")), *sorted(PORT.glob("*.cpp"))]
    return build(sources, program, folder, APART_C_FLAGS, APART_CXX_FLAGS, [])


class Lab:
    def __init__(self, game, work):
        work = work.resolve()
        if work == ROOT or ROOT in work.parents:
            raise SystemExit("choose --work outside the checkout: what the lab writes is made from the game")
        self.game, self.work, self.facts = game, work, work / "facts"
        self.program = build_lab(work / "lab", work / "build")
        # What is known about the game's routines only changes with the analysis, or if a routine is new to it.
        import analyse
        mark = hashlib.sha256(Path(analyse.__file__).read_bytes() + repr(sorted(ported())).encode()).hexdigest()
        done = self.facts / "made-by.txt"
        if not done.exists() or done.read_text() != mark:
            print("Reading MK4.EXE", flush=True)
            analyse.write_facts(game / "MK4.EXE", self.facts, ported())
            done.write_text(mark)

    def command(self, fight, *options):
        keys = SCENARIOS[fight]
        return [str(self.program), "--game", str(self.game), "--facts", str(self.facts), "--keys", str(keys["script"]),
                "--stop", str(keys["stop_frame"]), *map(str, options)]

    def play(self, fight, *options):
        result = subprocess.run(self.command(fight, *options), capture_output=True, text=True, errors="replace")
        if result.returncode:
            raise SystemExit(f"{shlex.join(self.command(fight, *options))}\nended with {result.returncode}: {result.stderr[-2000:]}")
        return result.stdout

    def play_all(self, runs):
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            return list(pool.map(lambda run: self.play(*run), runs))


def play_alone(program, lab, fight, trace):
    keys = SCENARIOS[fight]
    subprocess.run([str(program), "--game", str(lab.game), "--keys", str(keys["script"]), "--stop", str(keys["stop_frame"]), "--trace", str(trace)], check=True)


def check_fights(lab):
    ok = True
    alone = build_alone(lab.work / "alone", lab.work / "build-alone")
    for name, option in ("the original", []), ("the port", ["--port"]), ("the port alone, in 64 bits", None):
        for fight, recorded in RECORDED.items():
            trace = lab.work / f"{fight}.tsv"
            if option is None:
                play_alone(alone, lab, fight, trace)
            else:
                lab.play(fight, *option, "--trace", trace)
            same = hashlib.sha256(trace.read_bytes().replace(b"\n", b"\r\n")).hexdigest() == recorded
            print(f"{fight} fight with {name}: {'as recorded on Windows' if same else 'NOT as recorded, see ' + str(trace)}", flush=True)
            ok &= same
    return ok


def add_up(reports):
    """{routine: [where it is, calls compared, different, given up, the first difference]}"""
    totals = {}
    for report in reports:
        for line in report.read_text().splitlines():
            address, where, *counts, note = line.split("\t")
            total = totals.setdefault(address, [where, 0, 0, 0, ""])
            for n, count in enumerate(counts, 1):
                total[n] += int(count)
            total[4] = total[4] or note
    return totals


def print_totals(totals, what):
    different = {address: total for address, total in totals.items() if total[2]}
    for address, (where, compared, wrong, _, note) in list(different.items())[:40]:
        print(f"  {address} {where}: {wrong} of {compared} calls differ, first: {note}")
    print(f"{what}: {sum(t[1] for t in totals.values()):,} calls to {sum(1 for t in totals.values() if t[1]):,} routines compared, "
          f"{len(different)} routines differ", flush=True)
    return not different


def left_by_all(paths):
    """What none of the runs has reached, as {(routine, stretch of code)}."""
    left = [{(line.split("\t")[0], block) for line in path.read_text().splitlines() for block in line.split("\t")[3].split()} for path in paths]
    return set.intersection(*left)


def compare_calls(lab, seeds, trials, more):
    """One run for each seed: the reports, and what none of them has reached."""
    reports = [lab.work / f"calls-{seed}.tsv" for seed in seeds]
    unseen = [lab.work / f"unseen-{seed}.tsv" for seed in seeds]
    lab.play_all([(("arcade", "versus")[n % 2], "--check", r, "--trials", trials, "--unseen", u, "--seed", seed, *more)
                  for n, (r, u, seed) in enumerate(zip(reports, unseen, seeds))])
    return reports, left_by_all(unseen)


def check_calls(lab, seeds, trials, more):
    reports, left = compare_calls(lab, seeds, trials, more)
    if left:                                        # once more, only for those with something left
        only = ["--only", ",".join(sorted({address for address, _ in left}))]
        again, still_left = compare_calls(lab, [seed + 1000 for seed in seeds], trials, only)
        reports += again
        left &= still_left
    totals = add_up(reports)
    same = print_totals(totals, "Call by call")
    return same, totals, left


def report_unseen(lab, totals, left):
    if missing := [address for address, total in totals.items() if not total[1]]:
        print(f"{len(missing)} routines were never compared: {' '.join(missing[:24])}{' ...' if len(missing) > 24 else ''}")
    lengths = {}
    for line in (lab.facts / "routines.txt").read_text().splitlines():
        address, blocks, *_ = line.split()
        if address in totals:
            numbers = line.split()[7:7 + 2 * int(blocks)]
            lengths.update(((address, b), int(n, 16)) for b, n in zip(numbers, numbers[int(blocks):]))
    whole, missed = sum(lengths.values()), sum(lengths[b] for b in left)
    print(f"{whole - missed:,} of the originals' {whole:,} instructions ran in a comparison ({1 - missed / whole:.1%}); "
          f"the others are in {lab.work / 'unseen.txt'}", flush=True)
    by_routine = collections.defaultdict(list)
    for address, block in sorted(left):
        by_routine[address].append(f"{block}+{lengths[address, block]}")
    (lab.work / "unseen.txt").write_text("".join(f"{a} {totals[a][0]}: {' '.join(blocks)}\n" for a, blocks in by_routine.items()))


def check_moves(lab, seeds, frames, more):
    """Whether they end the same, and how often each routine was compared in them, and what none has reached. The original makes
    them from the copy of its code that counts what has run."""
    same, made = True, 0
    options = ["--moves", frames, "--rounds", 60]           # in each of the 8 or 10 pauses of a fight: every move at least once
    paths = [(seed, ("arcade", "versus")[n % 2], way, lab.work / f"moves-{seed}-{way or 'original'}.tsv")
             for n, seed in enumerate(seeds) for way in ("", "port")]
    left = [lab.work / f"moves-unseen-{seed}.tsv" for seed in seeds]
    lab.play_all([(fight, *options, "--seed", seed, "--sums", path, *([f"--{way}", *more] if way else ["--original", "--unseen", left[n // 2]]))
                  for n, (seed, fight, way, path) in enumerate(paths)])
    for (seed, fight, _, original), (*_, port) in zip(paths[::2], paths[1::2]):
        sums, ours = original.read_text().splitlines(), port.read_text().splitlines()
        made += len(sums)
        for n, (a, b) in enumerate(zip(sums, ours), 1):
            if a != b:
                print(f"  {fight}, seed {seed}: move {n} ends otherwise with the port ({a.split()[2]} {a.split()[3]})")
                same = False
                break
        same &= len(sums) == len(ours)
    print(f"Moves: {made:,}{', all with the same end' if same else ''}", flush=True)
    reports = [lab.work / f"move-calls-{seed}.tsv" for seed in seeds]
    unseen = [lab.work / f"move-unseen-{seed}.tsv" for seed in seeds]
    lab.play_all([(("arcade", "versus")[n % 2], "--moves", frames, "--rounds", 8, "--seed", seed, "--check", r, "--unseen", u, *more)
                  for n, (seed, r, u) in enumerate(zip(seeds, reports, unseen))])
    totals = add_up(reports)
    alike = print_totals(totals, "Call by call within such moves")
    return alike and same, totals, left_by_all(unseen + left if same else unseen)


def check_sessions(lab, seeds, frames, more):
    """Whether the game's memory is the same all the time, whatever is pressed, and what the original has not reached."""
    seeds, same = [0, *seeds], True                         # 0 presses nothing, and sees what is shown while nobody plays
    paths = [(seed, way, lab.work / f"session-{seed}-{way or 'original'}.tsv") for seed in seeds for way in ("", "port")]
    left = {seed: lab.work / f"session-unseen-{seed}.tsv" for seed in seeds}
    lab.play_all([("arcade", "--wander", seed, "--stop", frames, "--worlds", path, *([f"--{way}", *more] if way else ["--original", "--unseen", left[seed]]))
                  for seed, way, path in paths])
    for (seed, _, original), (*_, port) in zip(paths[::2], paths[1::2]):
        sums, ours = original.read_text().splitlines(), port.read_text().splitlines()
        first = next((a.split()[0] for a, b in zip(sums, ours) if a != b), None)
        if first or len(sums) != len(ours):
            print(f"  random keys, seed {seed}: something is different in frame {first or 10 * min(len(sums), len(ours))}, or up to nine before")
            same = False
    print(f"Random keys: {frames * len(seeds):,} frames{', all alike' if same else ''}", flush=True)
    return same, left_by_all(left.values()) if same else None


def main(command, argv):
    parser = argparse.ArgumentParser(prog=f"tools/port {command}", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("game", type=Path)
    parser.add_argument("--work", type=Path, required=True, help="folder outside the checkout for the build and the results")
    if command == "lab":
        parser.add_argument("fight", choices=RECORDED)
        parser.add_argument("options", nargs=argparse.REMAINDER, help="the lab's own; without any it lists them")
        args = parser.parse_args(argv)
        lab = Lab(args.game, args.work)
        return subprocess.run(lab.command(args.fight, *args.options) if args.options else [str(lab.program)]).returncode
    parser.add_argument("--seeds", default="1,2,3,4", help="one run for each, which differ in their random numbers (1,2,3,4)")
    parser.add_argument("--trials", type=int, default=600, help="rounds of trials every 50 frames of a fight (600)")
    parser.add_argument("--moves", type=int, default=60, help="frames for each of the moves, and 16 times that for a finishing move (60; 0: no moves)")
    parser.add_argument("--wander", type=int, default=12000, help="frames with random keys (12000; 0: none)")
    parser.add_argument("--only", help="only these routines or files of the port, such as 0046cd20,hits.cpp")
    args = parser.parse_args(argv)
    started = time.time()
    seeds = [int(seed) for seed in args.seeds.split(",")]
    more = ["--only", re.sub(r"\b(0x)?00(?=[0-9a-f]{6}\b)", "", args.only.lower())] if args.only else []
    lab = Lab(args.game, args.work)
    ok = check_fights(lab)
    same, totals, left = check_calls(lab, seeds, args.trials, more)
    ok &= same
    if args.moves:
        same, in_moves, left_in_moves = check_moves(lab, seeds, args.moves, more)
        ok &= same
        left &= left_in_moves
        for address, total in in_moves.items():
            totals[address][1] += total[1]
    if args.wander:
        same, left_in_sessions = check_sessions(lab, seeds, args.wander, more)
        ok &= same
        if same:
            left &= left_in_sessions
    report_unseen(lab, totals, left)
    print(f"{'Everything agrees' if ok else 'SOMETHING DIFFERS'} ({time.time() - started:.0f} s). Reports: {lab.work}")
    return 0 if ok else 1
