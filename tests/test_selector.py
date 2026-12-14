"""Functional comparison of the stock selector. No I/O except reading local files.
No cycle, nested interrupt or real radio model. Only the inner function and callees.
Python packages are local to ../tx-lab/audit_lib (versions in ../tx-lab/audit-deps.txt).
"""

import functools
import itertools
import random
import struct
import sys

from match import BASE, ELF, image, package, payload

sys.path.insert(0, str(BASE / "tx-lab/audit_lib"))
import capstone as cs
import unicorn as u
from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R4,
    UC_ARM_REG_R11,
    UC_ARM_REG_SP,
    UC_CPU_ARM_926,
)

if not __debug__:
    raise RuntimeError("assertions required")
START = 0x6B8
END = 0x7800


# Only map Thumb-1 instructions. Do not translate data or TC32 system ops.
# https://github.com/HackSucks/OpenTC32/blob/main/TC32_ARCH_DOCUMENTATION.md
@functools.lru_cache(None)
def convert(raw, start):
    md = cs.Cs(cs.CS_ARCH_ARM, cs.CS_MODE_THUMB)
    md.detail = True
    mem = bytearray(raw)
    todo = [start]
    codes = {}

    def half(p):
        x = int.from_bytes(raw[p : p + 2], "little")
        return (int("458976baef23dc10"[x >> 12], 16) << 12) | (x & 4095)

    while todo:
        p = todo.pop()
        if p in codes or p < 0x190 or p >= 0x680C:
            continue
        x = half(p)
        if 0xB000 <= x < 0xC000 and x >> 8 not in (0xB0, 0xB4, 0xB5, 0xBC, 0xBD):
            continue
        if 0xE800 <= x < 0xF000 or x >= 0xF800 or 0xDE00 <= x < 0xE000:
            continue
        op = struct.pack("<H", x)
        if x >= 0xF000:
            y = half(p + 2)
            if y < 0xF800:
                continue
            op += struct.pack("<H", y)
        ins = next(md.disasm(op, p, count=1), None)
        if not ins or ins.size != len(op):
            continue
        codes[p] = ins.mnemonic + " " + ins.op_str
        mem[p : p + ins.size] = op
        if p == 0x5050 and x == 0x469F:  # track_output dispatches through MOV PC, R3
            table = struct.unpack_from("<I", raw, 0x50A8)[0]
            targets = struct.unpack_from("<19I", raw, table)
            assert all(0x5010 <= addr < 0x50A8 and addr % 2 == 0 for addr in targets)
            todo.extend(targets)
            continue
        if 0xD000 <= x < 0xDE00 or x >= 0xE000:
            todo.append(ins.operands[0].imm)
            if 0xE000 <= x < 0xE800:
                continue
        if x & 0xFF80 == 0x4700 or x >> 8 == 0xBD:
            continue
        todo.append(p + len(op))
    return bytes(mem), codes


class Routine:
    def __init__(self, raw, start=START):
        self.start = start
        data, self.ops = convert(raw, start)
        c = self.c = u.Uc(u.UC_ARCH_ARM, u.UC_MODE_THUMB)
        c.ctl_set_cpu_model(UC_CPU_ARM_926)
        c.mem_map(0, 0x8000)
        c.mem_write(0, data)
        c.mem_protect(0, 0x8000, u.UC_PROT_READ | u.UC_PROT_EXEC)
        c.mem_map(0x840000, 0x4000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        c.hook_add(u.UC_HOOK_CODE, self.code)
        c.hook_add(u.UC_HOOK_MEM_WRITE, self.store)

    def code(self, c, pc, n, arg):
        if pc not in self.ops:
            raise ValueError(("unsupported TC32", hex(pc)))
        self.visited.add(pc)

    def store(self, c, mode, a, n, v, arg):
        if a < 0x843FC0:
            self.stores.append((a, n, v))

    def call(self, ram, r0=0):
        self.visited = set()
        self.stores = []
        c = self.c
        c.mem_write(0x840000, ram)
        c.reg_write(UC_ARM_REG_SP, 0x844000)
        c.reg_write(UC_ARM_REG_LR, END | 1)
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            c.reg_write(i, 0x11110000 + i)
        c.reg_write(UC_ARM_REG_R0, r0)
        c.emu_start(self.start | 1, END, count=5000)
        assert c.reg_read(UC_ARM_REG_SP) == 0x844000
        assert c.reg_read(UC_ARM_REG_PC) == END
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            assert c.reg_read(i) == 0x11110000 + i
        self.result = c.reg_read(UC_ARM_REG_R0)
        return self.stores, c.mem_read(0x840000, 0x3FC0)


def images():
    return image(), package(payload(ELF.read_bytes()))


def check():
    orig, new = map(Routine, images())
    rng = random.Random(1048)
    visits = [set(), set()]
    count = 0
    for flags in itertools.product((0, 1), repeat=5):
        for trial in range(8):
            ram = bytearray(rng.randbytes(16384))
            for addr, value in zip((0x31EB, 0x31EC, 0x3482, 0x3483, 0x2C24), flags):
                ram[addr] = value
            ram[0x3481] = 2 * trial
            before = orig.call(bytes(ram))
            after = new.call(bytes(ram))
            if before != after:
                raise ValueError(("different stores or RAM", flags, trial))
            for v, c in zip(visits, (orig, new)):
                v.update(c.visited)
            count += 1
    print(
        "selector:",
        count,
        "calls, 32 flag combinations x 8 payloads, identical ordered non-stack writes and final RAM",
    )
    for vk, m in zip(visits, (orig, new)):
        print("visited", len(vk), "of", len(m.ops), "translated instructions")
        if set(m.ops) != vk:
            print("unvisited", len(set(m.ops) - vk), "instructions")


if __name__ == "__main__":
    check()
