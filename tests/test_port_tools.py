"""Tests of tools/port, and of what can be seen in the port's sources. None of them needs the game."""

import collections
from pathlib import Path
import re
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "port"))
import check

try:
    import analyse
except ModuleNotFoundError:                         # capstone is only needed to read the game's code
    analyse = None


class PortSources(unittest.TestCase):
    def test_every_routine_stands_at_an_address_of_its_own(self):
        ported = check.ported()                     # it stops at an address that is there twice
        self.assertGreater(len(ported), 1500)
        for address, where in ported.items():
            self.assertTrue(0x401000 <= address < 0x4CFEB4 and address % 16 == 0, f"{where}: 0x{address:08X}")

    def test_golds_routines_are_only_in_the_engine(self):
        golds = {address: where for address, where in check.routines().items() if address < 0x400000}
        self.assertGreater(len(golds), 200)
        for address, where in golds.items():
            self.assertTrue(0x5D000 <= address < 0x170000 and address % 4 == 0, f"{where}: 0x{address:08X}")
        for path in check.PORT.glob("*.cpp"):
            only_there = []                         # for each #if around the line: is it only for the engine?
            for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                if line.startswith("#if"):
                    only_there.append(line.split()[:2] == ["#ifdef", "OMK4_APART"])
                elif line.startswith("#else"):
                    only_there[-1] = False
                elif line.startswith("#endif"):
                    only_there.pop()
                elif f"{path.name}:{n}" in golds.values():
                    self.assertTrue(any(only_there), f"{path.name}:{n}")

    def test_a_variable_has_one_address(self):
        addresses = collections.defaultdict(set)
        for path in [*check.PORT.glob("*.h"), *check.PORT.glob("*.cpp")]:
            here = {}
            for name, address in re.findall(r"^#define (\w+)\s+GLOBAL\([\w ]+, 0x([0-9A-F]{8})u\)", path.read_text(encoding="utf-8"), re.M):
                self.assertNotIn(name, here, f"{path.name} defines it twice")
                here[name] = address
                addresses[name].add(address)
        self.assertGreater(len(addresses), 100)
        self.assertEqual({}, {name: of for name, of in addresses.items() if len(of) > 1})

    def test_nothing_from_the_game_is_in_the_sources(self):
        for path in [*check.PORT.iterdir(), *check.LAB.iterdir()]:
            if path.name == "CMakeLists.txt":
                continue
            self.assertIn(path.suffix, (".cpp", ".c", ".h"), path.name)
            self.assertLess(max(map(len, path.read_text(encoding="utf-8").splitlines())), 260, path.name)


@unittest.skipIf(analyse is None, "capstone is not installed")
class Analysis(unittest.TestCase):
    """A made-up program of five routines."""

    AR0, R0, R1, R2 = 0x53FFC4, 0x53FFEC, 0x53FFF0, 0x53FFF4
    PRIVATE, SHARED = 0x541000, 0x541010

    def setUp(self):
        code = bytearray(b"\x90" * 0x200)

        def put(at, *parts):
            for part in parts:
                code[at:at + len(part)] = part
                at += len(part)

        def set_to(address, value):
            return b"\xC7\x05" + struct.pack("<II", address, value)

        def load(address):                          # into eax
            return b"\xA1" + struct.pack("<I", address)

        def store(address):
            return b"\xA3" + struct.pack("<I", address)

        def call(at, target):
            return b"\xE8" + struct.pack("<i", target - (at + 5))

        ret = b"\xC3"
        put(0x000, set_to(self.R0, 5), call(0x40100A, 0x401040), load(self.R1), store(self.AR0), ret)
        put(0x040, load(self.R0), store(self.R1), store(self.R2), store(self.SHARED), store(self.PRIVATE), load(self.PRIVATE), ret)
        put(0x080, call(0x401080, 0x401040), load(self.SHARED), ret)
        put(0x0C0, call(0x4010C0, 0x401080), b"\x85\xC0", ret)              # test eax, eax
        put(0x100, ret)                                                     # only a move's script leads here
        sections = {0x401000: bytes(code), 0x4D3000: struct.pack("<II", 0x2A401100, 0x401000)}

        class MadeUp(analyse.Program):
            def __init__(self):
                self.sections, self.imports = sections, set()
                self.decoder = analyse.capstone.Cs(analyse.capstone.CS_ARCH_X86, analyse.capstone.CS_MODE_32)
                self.decoder.detail = True

        self.program = MadeUp()
        symbols, analyse.symbols = analyse.symbols, lambda: {0x4010C0}
        self.addCleanup(setattr, analyse, "symbols", symbols)
        self.routines = analyse.find_routines(self.program)

    def test_finds_routines(self):
        self.assertEqual([0x401000, 0x401040, 0x401080, 0x4010C0, 0x401100], list(self.routines))
        self.assertEqual({0x401040}, self.routines[0x401000].calls)
        self.assertEqual([0x401000, 0x401100], analyse.Liveness(self.program, self.routines, []).pointed_at)

    def test_registers(self):
        after = analyse.registers_after(self.program, self.routines)
        read = {start: {analyse.REGISTERS[n] for n in range(len(analyse.REGISTERS)) if mask >> n & 1} for start, (mask, _) in after.items()}
        self.assertEqual({self.R1}, read[0x401040])                         # by its first caller; nobody reads R2
        self.assertEqual({start: int(start == 0x401080) for start in self.routines}, {start: result for start, (_, result) in after.items()})

    def test_private_words(self):
        self.assertEqual([analyse.COUNTER, self.PRIVATE], sorted(analyse.private_words(self.program, self.routines)))


if __name__ == "__main__":
    unittest.main()
