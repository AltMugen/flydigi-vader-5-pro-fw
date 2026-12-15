"""Run bounded TC32 routines from either firmware using Thumb-1 in Unicorn.

The caller supplies RAM, emulated registers and any peripheral callbacks.
Execution time, interrupt timing and real devices are outside this model.
"""

import functools
import struct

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

from match import ELF, TARGET, elf_rows, image, package, payload, read_object, sections

if not __debug__:
    raise RuntimeError("assertions required")
END = 0x7800
RAM = 0x840000
RAM_SIZE = 0x4000
IO = 0x800000


def initial_ram(elf):
    """Load initialized RAM sections at their run addresses and zero the rest."""
    ram = bytearray(RAM_SIZE)
    for _, vma, _, data in elf_rows(elf):
        if RAM <= vma < RAM + RAM_SIZE:
            assert vma + len(data) <= RAM + RAM_SIZE
            ram[vma - RAM:vma - RAM + len(data)] = data
    return ram


def symbol_addresses(elf):
    """Clear the TC32 tag in executable sections and preserve odd data addresses."""
    executable = {i for i, (_, _, _, hdr) in enumerate(sections(elf)) if hdr[2] & 4}  # SHF_EXECINSTR
    return {
        name: (value & ~1 if section in executable else value)
        for name, value, size, section in read_object(elf)[1] if name and size
    }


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
        if TARGET == "controller" and p == 0x5050 and x == 0x469F:  # track_output dispatches through MOV PC, R3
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


@functools.lru_cache(maxsize=1)
def reserved_spans():
    return [(addr, addr + size, name) for name, addr, size, _ in read_object(ELF.read_bytes())[1]
            if size and (name.startswith("reserved_") or name in ("custom_reg_cmd", "custom_read_dat"))]


def watch_reserved(cpu):
    """Check guest accesses in the dispatch tests, including indexed loads and stores."""
    spans = reserved_spans()

    def access(c, mode, addr, size, value, arg):
        for start, end, name in spans:
            if addr < end and start < addr + size:
                raise AssertionError((name, hex(c.reg_read(UC_ARM_REG_PC)), mode, hex(addr), size))

    # Include word accesses that begin up to three bytes before the first span.
    cpu.hook_add(u.UC_HOOK_MEM_READ | u.UC_HOOK_MEM_WRITE, access,
                 begin=min(start for start, _, _ in spans) - 3,
                 end=max(end for _, end, _ in spans) - 1)


class Routine:
    def __init__(self, raw, start):
        self.start = start
        data, self.ops = convert(raw, start)
        c = self.c = u.Uc(u.UC_ARCH_ARM, u.UC_MODE_THUMB)
        c.ctl_set_cpu_model(UC_CPU_ARM_926)
        c.mem_map(0, 0x8000)
        c.mem_write(0, data)
        c.mem_protect(0, 0x8000, u.UC_PROT_READ | u.UC_PROT_EXEC)
        c.mem_map(RAM, RAM_SIZE, u.UC_PROT_READ | u.UC_PROT_WRITE)
        c.hook_add(u.UC_HOOK_CODE, self.code)
        c.hook_add(u.UC_HOOK_MEM_WRITE, self.store)

    def code(self, c, pc, n, arg):
        if pc not in self.ops:
            raise ValueError(("unsupported TC32", hex(pc)))
        self.visited.add(pc)

    def store(self, c, mode, a, n, v, arg):
        if a < RAM + RAM_SIZE - 64:
            self.stores.append((a, n, v))

    def call(self, ram, r0=0, *args, limit=5000):
        assert len(args) <= 3, "only register arguments supported"
        self.visited = set()
        self.stores = []
        c = self.c
        c.mem_write(RAM, ram)
        c.reg_write(UC_ARM_REG_SP, RAM + RAM_SIZE)
        c.reg_write(UC_ARM_REG_LR, END | 1)
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            c.reg_write(i, 0x11110000 + i)
        for i, value in enumerate((r0, *args)):
            c.reg_write(UC_ARM_REG_R0 + i, value)
        c.emu_start(self.start | 1, END, count=limit)
        assert c.reg_read(UC_ARM_REG_SP) == RAM + RAM_SIZE
        assert c.reg_read(UC_ARM_REG_PC) == END
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            assert c.reg_read(i) == 0x11110000 + i
        self.result = c.reg_read(UC_ARM_REG_R0)
        return self.stores, c.mem_read(RAM, RAM_SIZE - 64)


def images():
    return image(), package(payload(ELF.read_bytes()))
