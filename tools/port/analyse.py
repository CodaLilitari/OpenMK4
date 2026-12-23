"""Works out from MK4.EXE what the lab has to know about its routines, and writes it into a folder:

    calls.txt      where the program calls or jumps from one routine to another, and its switches: the jump, the table and
                   its length
    after.tsv      which of the arcade CPU's registers somebody may read after each routine, and whether its result is read
    private.txt    words that never carry anything from one routine to another
    routines.txt   each routine's stretches of code, the variables, fields and numbers it uses, and what it compares with
                   what, for the trials

The game passes values in the arcade CPU's registers, which are words at fixed addresses (docs/port.md). Which of them
matter after a routine is a question of what its callers do next, so this follows every path through the whole program. A
call through a pointer may lead to any routine whose address is used somewhere. So the answer is an upper bound: a
register that is not listed can hold anything.

Needs capstone (pip install capstone). It only reads the program, and nothing it writes belongs into the repository.

SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
"""

import collections
import csv
import hashlib
from pathlib import Path
import struct

import capstone
from capstone import x86

ROOT = Path(__file__).resolve().parents[2]
SYMBOLS = ROOT / "symbols" / "mk4_cd.csv"
CD_BUILD = "45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5"

CODE = range(0x401000, 0x4CFEB4)
DATA = range(0x4D3000, 0xF9F000)
SOFTWARE_STACK = 0x4D37AC                           # the arcade's stack pointer
POINTERS = [0x53FFC4 + 4 * n for n in range(8)]     # AR0-7
REGISTERS = POINTERS + [0x53FFEC + 4 * n for n in range(8)] + [0x54000C]    # R0-7 and the flags
REGISTERS += [0x5380E8, 0x540010, 0x540014, 0x540018, 0x53FD44]             # not the arcade CPU's, but used in the same way
# RC, the arcade's loop counter. Eight routines still need their count after a call. All that they call is known by name, but
# for one: 0x4BA270 calls through a pointer, which from there (0x4069B0) leads to a routine that only compares a number.
COUNTER = 0x53812C
NOT_VARIABLES = {SOFTWARE_STACK, 0x53FDEC, *POINTERS[6:], *REGISTERS[16:]}

READ, WRITE = capstone.CS_AC_READ, capstone.CS_AC_WRITE
RESULT = "result"                                   # the lowest byte of eax, which every reader of a result reads
RESULT_PARTS = {x86.X86_REG_EAX, x86.X86_REG_AX, x86.X86_REG_AL}
EAX_PARTS = RESULT_PARTS | {x86.X86_REG_AH}
# What capstone does not say about the floating-point instructions.
FPU_ACCESS = {**dict.fromkeys("fst fstp fist fistp fnstsw fnstcw".split(), WRITE),
              **dict.fromkeys("fld fild fldcw fadd fmul fsub fsubr fdiv fdivr fcom fcomp fiadd fimul fisub fisubr fidiv fidivr ficom ficomp".split(), READ)}


class Program:
    """MK4.EXE as it lies in memory."""

    def __init__(self, path):
        raw = Path(path).read_bytes()
        if hashlib.sha256(raw).hexdigest() != CD_BUILD:
            raise SystemExit(f"{path} is not the 1998 CD build's MK4.EXE (SHA-256 {CD_BUILD})")
        header = struct.unpack_from("<I", raw, 0x3C)[0]
        base = struct.unpack_from("<I", raw, header + 52)[0]
        first = header + 24 + struct.unpack_from("<H", raw, header + 20)[0]
        self.sections = {}                          # address: bytes
        for n in range(struct.unpack_from("<H", raw, header + 6)[0]):
            size, address, stored, where = struct.unpack_from("<4I", raw, first + 40 * n + 8)
            self.sections[base + address] = raw[where:where + min(size, stored)].ljust(size, b"\0")
        self.imports = set()                        # the words that hold the addresses of Windows functions
        entry = base + struct.unpack_from("<I", raw, header + 128)[0]
        while (parts := struct.unpack("<5I", self.at(entry, 20)))[3]:
            names, table = base + (parts[0] or parts[4]), base + parts[4]
            while self.word(names):
                self.imports.add(table)
                names, table = names + 4, table + 4
            entry += 20
        self.decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.decoder.detail = True

    def at(self, address, size):
        for start, blob in self.sections.items():
            if start <= address < start + len(blob):
                return blob[address - start:address - start + size]
        return b""

    def word(self, address):
        return struct.unpack("<I", self.at(address, 4))[0]

    def decode(self, address):
        return next(self.decoder.disasm(self.at(address, 16), address), None)

    def words_in_data(self):
        for start, blob in self.sections.items():
            if start not in CODE:
                yield from struct.unpack_from(f"<{len(blob) // 4}I", blob)

    def begins_at(self, address):
        """Whether this looks like the first byte of a routine: a multiple of 16, behind a return, a jump or padding."""
        before = self.at(address - 5, 5).rjust(5, b"\x90")
        return address % 16 == 0 and (before[4] in (0x90, 0xCC, 0xC3) or before[2] == 0xC2 or before[0] == 0xE9)


class Block:
    """A stretch of code that runs as a whole. Its items are what matters of it, in order: ("reads", words), ("writes",
    words) and ("calls", routines), where None instead of the routines means that it calls through a pointer."""

    def __init__(self):
        self.items, self.next, self.length = [], [], 0


def fixed_address(operand):
    """The address of an operand like [0x53ffc4]."""
    m = operand.mem
    return m.disp & 0xFFFFFFFF if operand.type == x86.X86_OP_MEM and not (m.base or m.index or m.segment) else None


def effects(i):
    """The fixed words that an instruction reads and writes, and whether it reads or writes the result register."""
    reads, writes, ops, name = [], [], i.operands, i.mnemonic
    read, written = i.regs_access()
    same = name in ("xor", "sub") and ops[0].type == ops[1].type == x86.X86_OP_REG and ops[0].reg == ops[1].reg
    all_ones = name == "or" and ops[1].type == x86.X86_OP_IMM and ops[1].imm & 0xFFFFFFFF == 0xFFFFFFFF
    if RESULT_PARTS.intersection(read) and not same and not all_ones:
        reads.append(RESULT)
    narrow = [o.reg for o in ops if o.type == x86.X86_OP_REG and o.reg in EAX_PARTS and o.access & WRITE]
    if RESULT_PARTS.intersection(narrow or written):
        writes.append(RESULT)
    for o in ops:
        a = fixed_address(o)
        if a is None:
            continue
        access, words = FPU_ACCESS.get(name, o.access) or READ, range(a & ~3, a + max(o.size, 1), 4)
        if access & READ:
            reads += words
        if access & WRITE and o.size >= 4:
            writes += words
    return reads, writes


class Routine:
    """One routine: its blocks, the calls in it, and what it uses."""

    def __init__(self, program, start, starts):
        self.start, self.blocks = start, {}
        self.calls, self.jumps, self.call_sites = set(), set(), []          # the second within the routine, it seems
        self.constants, self.immediates = set(), set()                      # the second without distances and tables
        self.variables, self.fields, self.numbers, self.compared = set(), set(), set(), set()
        self.sizes = collections.defaultdict(set)   # of the accesses to each fixed word
        self.saved, self.put_back = set(), set()    # registers, on the arcade's stack
        self.switches = []                          # (the jump, its table, how many cases)
        self.sizes_of_code = {}                     # of each instruction, in bytes
        code, self.leads, todo = {}, {start}, [start]
        while todo:
            at, held = todo.pop(), {}
            while at not in code and (i := program.decode(at)):
                items, following, ends = self.look_at(program, i, starts)
                self.note(i, held)
                code[at], self.sizes_of_code[at] = (items, following), i.size
                if ends:
                    self.leads.update(following)
                    todo += following
                    break
                at += i.size
        for lead in self.leads & code.keys():
            block, at = Block(), lead
            while True:
                items, block.next = code[at]
                block.items += items
                block.length += 1
                if len(block.next) != 1 or block.next[0] in self.leads or block.next[0] not in code:
                    break
                at = block.next[0]
            block.next = [x for x in dict.fromkeys(block.next) if x in code]
            self.blocks[lead] = block

    def look_at(self, program, i, starts):
        """What an instruction does, where the program goes on, and whether the block ends here."""
        name, after = i.mnemonic, i.address + i.size
        if name != "call" and not name.startswith("j"):
            if name.startswith("ret") or name in ("int3", "hlt"):
                return [], [], True
            reads, writes = effects(i)
            return [(kind, words) for kind, words in (("reads", reads), ("writes", writes)) if words], [after], False
        o = i.operands[0]
        address = fixed_address(o)
        if o.type == x86.X86_OP_IMM:
            target = o.imm & 0xFFFFFFFF
            elsewhere = name == "jmp" and target in starts and target != self.start or target not in range(self.start - 0x1000, self.start + 0x8000)
            if name == "call" or name == "jmp" and elsewhere:
                self.calls.add(target)
                self.call_sites.append(i.address)
                return [("calls", [target])], [after] if name == "call" else [], name != "call"
            if name == "jmp":
                self.jumps.add(target)
                return [], [target], True
            return [], [after, target], True
        if name == "jmp" and o.type == x86.X86_OP_MEM and o.mem.index and not o.mem.base and o.mem.disp & 0xFFFFFFFF in CODE:
            table, targets = o.mem.disp & 0xFFFFFFFF, []                    # a switch
            while program.word(table) in range(self.start - 0x1000, self.start + 0x8000) and len(targets) < 600:
                targets.append(program.word(table))
                table += 4
            self.switches.append((i.address, o.mem.disp & 0xFFFFFFFF, len(targets)))
            return [], targets, True
        items = []
        if address in program.imports:
            items.append(("calls", []))
        else:
            if address is not None:
                items.append(("reads", [address]))
            elif o.type == x86.X86_OP_REG and o.reg == x86.X86_REG_EAX:
                items.append(("reads", [RESULT]))
            items.append(("calls", None))
        return items, [after] if name == "call" else [], name != "call"

    def note(self, i, held):
        """Which variables, fields and numbers it uses. `held` is what the processor's registers hold in this stretch."""
        ops, name = i.operands, i.mnemonic
        for o in ops:
            address = fixed_address(o)
            if address is not None:
                self.sizes[address].add(o.size)
                if address in DATA:
                    self.variables.add(address & ~3)
            elif o.type == x86.X86_OP_MEM:
                self.constants.add(o.mem.disp & 0xFFFFFFFF)
                what = held.get(o.mem.index or o.mem.base)
                if what in POINTERS and 0 <= o.mem.disp < 0x200:
                    self.fields.add((POINTERS.index(what), o.mem.disp & ~3))
            elif o.type == x86.X86_OP_IMM and name != "call" and not name.startswith("j"):
                self.constants.add(o.imm & 0xFFFFFFFF)
                self.immediates.add(o.imm & 0xFFFFFFFF)
                if name in ("cmp", "sub", "and", "test", "add", "or", "xor"):
                    self.numbers.add(o.imm & 0xFFFFFFFF)
        if name in ("cmp", "sub") and ops[1].type == x86.X86_OP_IMM:
            what = held.get(ops[0].reg) if ops[0].type == x86.X86_OP_REG else self.place(ops[0])
            if isinstance(what, int):               # a variable, or below 0x200 a field: how far it is from the start
                self.compared.add((what, ops[1].imm & 0xFFFFFFFF))
        self.follow_stack(i, held)
        if name == "call":
            for register in (x86.X86_REG_EAX, x86.X86_REG_ECX, x86.X86_REG_EDX):
                held.pop(register, None)
            held["a call"] = True
        elif name == "mov" and ops[0].type == x86.X86_OP_REG:
            what = self.place(ops[1])
            if ops[1].type == x86.X86_OP_MEM and held.get(ops[1].mem.index) == SOFTWARE_STACK and not ops[1].mem.disp:
                what = "from the stack"
            held[ops[0].reg] = held.get(ops[1].reg) if ops[1].type == x86.X86_OP_REG else what
        elif ops and ops[0].type == x86.X86_OP_REG and name not in ("cmp", "test", "push"):
            if held.get(ops[0].reg) != SOFTWARE_STACK or name not in ("inc", "dec", "add", "sub"):
                held.pop(ops[0].reg, None)

    @staticmethod
    def place(operand):
        """Where an operand in memory lies: the address of a variable, or how far a field is from the start of something."""
        address = fixed_address(operand)
        if address is None and operand.type == x86.X86_OP_MEM and 0 <= operand.mem.disp < 0x200:
            return operand.mem.disp & ~3
        return address

    def follow_stack(self, i, held):
        """Registers that the routine puts on the arcade's stack before it does anything else, and takes back later."""
        if i.mnemonic != "mov" or i.operands[1].type != x86.X86_OP_REG:
            return
        to, what = i.operands[0], held.get(i.operands[1].reg)
        if to.type == x86.X86_OP_MEM and held.get(to.mem.index) == SOFTWARE_STACK and not to.mem.disp:
            if len(self.leads) == 1 and "a call" not in held and what not in held.get("written", ()):
                self.saved.add(what)
        elif (address := fixed_address(to)) is not None:
            if what == "from the stack":
                self.put_back.add(address)
            held.setdefault("written", set()).add(address)


def leads_to(words):
    """The addresses in the program's code that these words may stand for. In a move's script the top byte is a command."""
    return {a for word in words for a in (word, word & 0xFFFFFF) if a in CODE}


def symbols():
    with open(SYMBOLS, encoding="utf-8") as f:
        return {int(row["address"], 16) for row in csv.DictReader(line for line in f if not line.startswith("#")) if row["kind"] == "func"}


def find_routines(program, known=()):
    """All of them: what the symbol map lists, what those call, and what the data or the code have the address of."""
    starts = {a for a in set(known) | symbols() if a in CODE} | set(filter(program.begins_at, leads_to(program.words_in_data())))
    routines, todo = {}, set(starts)
    while todo:
        found = set()
        for start in todo:
            routines[start] = r = Routine(program, start, starts)
            found |= {a for a in r.calls if a in CODE} | set(filter(program.begins_at, leads_to(r.immediates | r.jumps)))
        todo = found - starts
        starts |= todo
    # Once more, now that all are known: a jump to one of them is a call.
    return {start: Routine(program, start, starts) for start in sorted(starts)}


class Liveness:
    """What each routine reads from others and leaves for others, as far as these words go."""

    def __init__(self, program, routines, words):
        self.bit = {word: 1 << n for n, word in enumerate(words)}
        self.all = (1 << len(words)) - 1
        self.result = self.bit.get(RESULT, 0)
        self.code = {}                              # routine: {block: (items with masks, the blocks that may follow)}
        for start, r in routines.items():
            self.code[start] = {at: ([x for x in map(self.with_mask, b.items) if x[1] != 0], b.next) for at, b in r.blocks.items()}
        self.order = {start: sorted(blocks, reverse=True) for start, blocks in self.code.items()}
        self.saved = {start: self.mask(r.saved) for start, r in routines.items()}
        self.kept = {start: self.mask(r.saved & r.put_back) for start, r in routines.items()}
        used = leads_to(set(program.words_in_data()).union(*(r.immediates for r in routines.values())))
        self.pointed_at = [start for start in routines if start in used]

    def mask(self, words):
        return sum(self.bit.get(word, 0) for word in set(words))

    def with_mask(self, item):
        kind, what = item
        return item if kind == "calls" else (kind, self.mask(what))

    def forget_saving(self, saved):
        """The reading that only saves a register is not a use of it."""
        for start, left in saved.items():
            (items, following), new = self.code[start][start], []
            for kind, what in items:
                if kind == "reads" and what & left:
                    left, what = left & ~what, what & ~left
                if what != 0:
                    new.append((kind, what))
            self.code[start][start] = new, following

    def before_call(self, targets, live):
        """What is live before a call if `live` is what is live after it, and what the call surely overwrites."""
        if targets is None:
            taken, overwritten = self.any_takes, 0
        elif not targets:
            taken = overwritten = 0
        else:
            taken, overwritten = 0, self.all
            for t in targets:
                taken |= self.takes.get(t, 0)
                overwritten &= self.overwrites.get(t, 0)
        overwritten |= self.result
        return live & ~overwritten | taken, overwritten

    def from_below(self):
        """takes: what a routine reads as another has left it; overwrites: what it writes on every way through."""
        self.takes = dict.fromkeys(self.code, 0)
        self.overwrites = dict.fromkeys(self.code, self.all)
        changed = True
        while changed:
            changed = False
            self.any_takes = 0
            for start in self.pointed_at:
                self.any_takes |= self.takes[start]
            for start, blocks in self.code.items():
                live, gone, again = dict.fromkeys(blocks, 0), dict.fromkeys(blocks, self.all), True
                while again:
                    again = False
                    for at in self.order[start]:
                        items, following = blocks[at]
                        now, dead = 0, self.all if following else 0
                        for x in following:
                            now |= live[x]
                            dead &= gone[x]
                        for kind, what in reversed(items):
                            if kind == "reads":
                                now |= what
                            elif kind == "writes":
                                now &= ~what
                                dead |= what
                            else:
                                now, overwritten = self.before_call(what, now)
                                dead |= overwritten
                        if (now, dead) != (live[at], gone[at]):
                            live[at], gone[at], again = now, dead, True
                new = live[start] & ~self.result, gone[start] & ~self.kept[start]
                if new != (self.takes[start], self.overwrites[start]):
                    self.takes[start], self.overwrites[start] = new
                    changed = True

    def after_calls(self, start, at_the_end):
        """The calls in a routine, each with what may be read after it, if `at_the_end` is what may be read when it is done."""
        blocks, calls = self.code[start], []

        def through(at, seen):
            items, following = blocks[at]
            now = 0 if following else at_the_end
            for x in following:
                now |= live[x]
            for kind, what in reversed(items):
                if kind == "reads":
                    now |= what
                elif kind == "writes":
                    now &= ~what
                else:
                    seen.append((what, now))
                    now, _ = self.before_call(what, now)
            return now

        live, again = dict.fromkeys(blocks, 0), True
        while again:
            again = False
            for at in self.order[start]:
                now = through(at, [])
                if now != live[at]:
                    live[at], again = now, True
        for at in blocks:
            through(at, calls)
        return calls

    def from_above(self):
        """after: what somebody may read when a routine is done, before anything else has written it."""
        self.after = dict.fromkeys(self.code, 0)
        after_pointer, changed = 0, True            # results of calls through pointers are read from Windows, not from the game
        while changed:
            changed = False
            for start in self.pointed_at:
                self.after[start] |= after_pointer & ~self.result
            for start in self.code:
                for targets, live in self.after_calls(start, self.after[start]):
                    if targets is None and live & ~after_pointer:
                        after_pointer |= live
                        changed = True
                    for t in targets or ():
                        if t in self.after and live & ~self.after[t]:
                            self.after[t] |= live
                            changed = True

    def handed_over(self):
        """What one routine may find in these words that another has left there: before it writes them itself, or after a
        call that may have changed them."""
        changes, changed = dict.fromkeys(self.code, 0), True
        while changed:
            changed = False
            for start, blocks in self.code.items():
                new = 0
                for items, _ in blocks.values():
                    for kind, what in items:
                        if kind == "writes":
                            new |= what
                        elif kind == "calls":
                            new |= self.all if what is None else self.mask_of_calls(changes, what)
                new &= ~self.kept[start]
                if new != changes[start]:
                    changes[start], changed = new, True
        found = 0
        for start in self.code:
            found |= self.takes[start]
            for targets, live in self.after_calls(start, 0):
                found |= live & (self.all if targets is None else self.mask_of_calls(changes, targets))
        return found

    @staticmethod
    def mask_of_calls(of, targets):
        mask = 0
        for t in targets:
            mask |= of.get(t, 0)
        return mask


def registers_after(program, routines):
    live = Liveness(program, routines, [*REGISTERS, RESULT])
    live.forget_saving(live.kept)
    live.from_below()
    live.from_above()
    return {start: (after & ~live.result, int(after & live.result != 0)) for start, after in live.after.items()}


def private_words(program, routines):
    """Words that MK4 writes only for itself: no routine finds anything in them that another has left."""
    sizes = collections.defaultdict(set)
    constants = set(program.words_in_data())
    for r in routines.values():
        constants |= r.constants
        for address, of in r.sizes.items():
            sizes[address] |= of
    # Only those that no pointer leads to, neither one that counts bytes nor one that counts words.
    words = [a for a, of in sizes.items() if a in DATA and of == {4} and a % 4 == 0 and a not in REGISTERS and not {a, a >> 2} & constants]
    live = Liveness(program, routines, words)
    live.forget_saving(live.saved)                  # what nobody uses can still be saved and put back
    live.from_below()
    shared = live.handed_over()
    written = {word for r in routines.values() for b in r.blocks.values() for kind, of in b.items if kind == "writes" for word in of}
    return sorted({COUNTER} | {a for a in words if a in written and not live.bit[a] & shared})


def constant_words(routines):
    """Words that a routine reads by name and none ever writes: tables, and the pointers to them."""
    named, changed = set(), set()
    for r in routines.values():
        changed |= r.immediates                     # somebody may write through a pointer
        for address, of in r.sizes.items():
            named.add(address)
            if of != {4}:
                changed.add(address)
        for b in r.blocks.values():
            for kind, words in b.items:
                if kind == "writes":
                    changed.update(words)
    return {a for a in named if a not in changed and a >> 2 not in changed}


def facts(routines, r, constant):
    """What the trials know about a routine: also what those that it calls use, unless it is too much."""
    variables, fields, numbers, compared = set(r.variables), set(r.fields), set(r.numbers), set(r.compared)
    seen, level = {r.start}, r.calls
    for _ in range(2):
        deeper = set()
        for start in sorted(level - seen):
            seen.add(start)
            if (other := routines.get(start)) and len(variables) < 60:
                variables |= other.variables
                fields |= other.fields
                numbers |= other.numbers
                compared |= other.compared
            deeper |= other.calls if other else set()
        level = deeper
    blocks = sorted(r.blocks)
    compared = sorted((where, value) for where, value in compared if where < 0x200 or where in variables - NOT_VARIABLES - constant)
    return (blocks, [r.blocks[b].length for b in blocks], sorted(variables - NOT_VARIABLES - constant),
            [n << 16 | distance for n, distance in sorted(fields)], sorted(numbers - {4, 0xFFFFFFFF}),
            [where for where, _ in compared], [value for _, value in compared])


def write_facts(exe, folder, known=()):
    program, folder = Program(exe), Path(folder)
    folder.mkdir(parents=True, exist_ok=True)
    routines = find_routines(program, known)
    after, private = registers_after(program, routines), private_words(program, routines)
    sites = sorted({site for r in routines.values() for site in r.call_sites})
    switches = sorted({switch for r in routines.values() for switch in r.switches})
    (folder / "calls.txt").write_text("".join([f"{a:x}\n" for a in sites] + [f"{a:x} {table:x} {count}\n" for a, table, count in switches]))
    (folder / "after.tsv").write_text("".join(f"{a:06x}\t{registers:06x}\t{result}\n" for a, (registers, result) in after.items()))
    (folder / "private.txt").write_text("".join(f"{a:06x}\n" for a in private))
    constant = constant_words(routines)
    with open(folder / "routines.txt", "w") as f:
        for r in routines.values():
            lists = facts(routines, r, constant)
            cases = max((count for _, _, count in r.switches), default=0)               # mostly the steps of what it does
            blocks, _, variables, fields, numbers, compared, _ = map(len, lists)
            f.write(f"{r.start:06x} {blocks} {variables} {fields} {numbers} {compared} {cases}")
            f.write("".join(f" {x:x}" for of in lists for x in of) + "\n")
    print(f"{len(routines)} routines, {len(sites)} calls from one to another, {len(switches)} switches, {len(private)} private words")
