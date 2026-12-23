"""How much of MK4.EXE's code the port has, and the port's tests that need no game.

SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
"""

import argparse
import collections
from pathlib import Path
import subprocess
import tempfile

import check

# The first part is the game that was translated from the arcade's assembly. The second draws, plays sounds and films, reads
# files and has the menus around the game. Behind them are the C library and what the compiler added.
PARTS = {"from the arcade": range(0x401000, 0x4AC180), "for Windows": range(0x4AC180, 0x4C4140)}


def coverage(game):
    import analyse
    ported = check.ported()
    routines = analyse.find_routines(analyse.Program(game / "MK4.EXE"), ported)

    def code_of(starts):
        return {byte for start in starts for at, size in routines[start].sizes_of_code.items() for byte in range(at, at + size)}

    by_file = collections.defaultdict(list)
    for address, where in ported.items():
        by_file[where.split(":")[0]].append(address)
    for name, starts in sorted(by_file.items(), key=lambda item: -len(item[1])):
        print(f"{name:16} {len(starts):5} routines {len(code_of(starts)):8,} bytes")
    for name, part in PARTS.items():
        starts = [start for start in routines if start in part]
        ours = [start for start in starts if start in ported]
        whole, done = (len([byte for byte in code_of(of) if byte in part]) for of in (starts, ours))
        print(f"The code {name}: {len(ours):,} of {len(starts):,} routines, {done:,} of {whole:,} bytes ({done / whole:.1%})")


def test():
    """Runs tests/port. There the game's memory begins empty, so only what works on numbers, lists and processes can be
    tested. The lab has nothing to run without the game, but it has to build."""
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        check.build_lab(folder / "lab", folder)
        program = check.build([check.ROOT / "tests" / "port" / "test_port.cpp", *sorted(check.PORT.glob("*.cpp"))], folder / "test_port", folder)
        return subprocess.run([str(program)]).returncode


def main(command, argv):
    parser = argparse.ArgumentParser(prog=f"tools/port {command}", description=__doc__)
    if command == "coverage":
        parser.add_argument("game", type=Path, help="folder with the MK4.EXE of the 1998 CD")
    args = parser.parse_args(argv)
    return test() if command == "test" else coverage(args.game)
