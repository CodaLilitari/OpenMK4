#!/usr/bin/env python3
"""Work on the port, src/port: the game's own code rewritten in C++ (docs/port.md).

    python3 -B tools/port check GAME --work FOLDER                   compare all of it with MK4.EXE
    python3 -B tools/port lab GAME --work FOLDER versus OPTIONS ...  run the game in the lab, to look into a difference
    python3 -B tools/port coverage GAME                              how much of the game's code the port has
    python3 -B tools/port test                                       the tests that need no game

GAME is a folder with MK4.EXE and FILESYS.DAT of the 1998 CD: its DATA folder, or an installed game. The tools only read
it, and nothing made from it is written inside the checkout. They run on Linux; WSL will do.

SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
"""

import importlib
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
COMMANDS = {"check": "check", "lab": "check", "coverage": "coverage", "test": "coverage"}


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in COMMANDS:
        print(__doc__)
        return 0 if len(sys.argv) > 1 and sys.argv[1] in ("-h", "--help") else 2
    return importlib.import_module(COMMANDS[sys.argv[1]]).main(sys.argv[1], sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
