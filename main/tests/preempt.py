"""Run a function of the main loop with an interrupt after every one of its
instructions, and collect what comes out of it at each place."""
import bisect
import math
import os
import struct
import sys
import traceback
from pathlib import Path

from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_PRIMASK, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12,
                               UC_ARM_REG_SP, UC_ARM_REG_XPSR)

from elf import SRAM, sections, sym, symbols
from test_command import END, STACK, Firmware

# PREEMPT_FULL=1 also delivers each of two interrupts at a place of its own,
# which takes the square of the time.
FULL = os.environ.get("PREEMPT_FULL", "0") not in ("", "0")

# Where an interrupt handler returns to. END is where the function does.
RETURN = END + 8

STACKED = (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12,
           UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_XPSR)

# Peripherals are plain memory: the timers, the UARTs, the ports, DMA and RCC.
PERIPHERALS = ((0x40000000, 0x2000), (0x40004000, 0x1000), (0x40010000, 0x4000),
               (0x40020000, 0x2000))
SYSTEM = (0xe000e000, 0x1000)
PAGE = 512

NZCV = 28  # the lowest of the four flags in xPSR


def holds(condition, xpsr):
    """Whether a condition code of the instruction set is true."""
    n, z, c, v = (xpsr >> bit & 1 for bit in (NZCV + 3, NZCV + 2, NZCV + 1, NZCV))
    true = (z, c, n, v, c and not z, n == v, n == v and not z, True)[condition >> 1]
    return bool(true) != (condition & 1 and condition < 14)


def compares(opcode):
    """Whether a 16-bit instruction is CMP, CMN or TST, which set the flags
    in an IT block as well. The others leave them alone there."""
    return opcode >> 11 == 5 or opcode >> 6 in (0x108, 0x10a, 0x10b) or opcode >> 8 == 0x45


class Interrupt:
    """One interrupt: raise_() does what the hardware does before it, such as
    the DMA channel filling a buffer, then the handler runs with args. With no
    handler only the hardware acts."""

    def __init__(self, handler=None, raise_=None, args=()):
        self.handler, self.raise_, self.args = handler, raise_, args


class Sweep:
    """What a sweep found. violations lists (place, outcome) for each place
    where the outcome is none of the allowed ones; a place names the
    instruction that the interrupt came before, as function+offset. skipped is
    about how many runs only FULL makes."""

    def __init__(self):
        self.instructions = self.runs = self.masked = self.skipped = 0
        self.violations = []


class Preempted(Firmware):
    def __init__(self, elf):
        super().__init__(elf)
        for start, size in (*PERIPHERALS, SYSTEM):
            self.cpu.mem_map(start, size)
        self.regions = ((SRAM, 0x20000), *PERIPHERALS)
        # What stubs and hooks note down. It goes back along with the memory.
        self.log = []
        self.in_interrupt = False
        # Conditions of the instructions left in the IT block at hand.
        self.block = []
        code = [(start, start + len(data)) for _, start, data in sections(elf)]
        named = {address: name for name, address in symbols(elf).items()
                 if any(start <= address < end for start, end in code)}
        self.starts = sorted(named)
        self.names = named

    def call(self, entry, *args, limit=200000):
        return super().call(entry, *args, limit=limit)

    def place(self, pc):
        if pc == END:
            return "the return"
        start = self.starts[bisect.bisect(self.starts, pc) - 1]
        return f"{self.names[start]}+{pc - start:#x}"

    def save(self):
        return [bytes(self.cpu.mem_read(*region)) for region in self.regions], list(self.log)

    def restore(self, saved):
        """Only pages that changed are written, so that unicorn keeps its
        translation of the code in SRAM."""
        memory, log = saved
        for (start, size), old in zip(self.regions, memory):
            new = bytes(self.cpu.mem_read(start, size))
            if new == old:
                continue
            for at in range(0, size, PAGE):
                if new[at:at + PAGE] != old[at:at + PAGE]:
                    self.cpu.mem_write(start + at, old[at:at + PAGE])
        self.log[:] = log

    def interrupt(self, interrupt):
        """Runs the handler as the processor would: on the same stack, below
        the eight registers it saves there, and with every register and flag
        as before at the end."""
        cpu = self.cpu
        if interrupt.raise_:
            interrupt.raise_()
        if interrupt.handler is None:
            return
        context = cpu.context_save()
        sp = (cpu.reg_read(UC_ARM_REG_SP) - 32) & ~7
        cpu.mem_write(sp, struct.pack("<8I", *(cpu.reg_read(reg) for reg in STACKED)))
        cpu.reg_write(UC_ARM_REG_SP, sp)
        cpu.reg_write(UC_ARM_REG_LR, RETURN | 1)
        for i, value in enumerate(interrupt.args):
            cpu.reg_write(UC_ARM_REG_R0 + i, value)
        self.in_interrupt = True
        cpu.emu_start(interrupt.handler | 1, RETURN, count=200000)
        self.in_interrupt = False
        assert cpu.reg_read(UC_ARM_REG_PC) == RETURN and cpu.reg_read(UC_ARM_REG_SP) == sp
        cpu.context_restore(context)

    def _enter(self, function, args):
        cpu = self.cpu
        # Every run starts with the same registers: a function may save one
        # that it does not use.
        for i in range(13):
            cpu.reg_write(UC_ARM_REG_R0 + i, args[i] if i < len(args) else 0)
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        cpu.reg_write(UC_ARM_REG_PRIMASK, 0)
        cpu.reg_write(UC_ARM_REG_PC, function | 1)
        self.block = []

    def _step(self):
        """Runs one instruction, or skips it if its condition says so. unicorn
        runs an IT block as one step, though an interrupt can come inside it,
        so this takes the block apart and runs its instructions outside one."""
        cpu = self.cpu
        pc = cpu.reg_read(UC_ARM_REG_PC)
        opcode, = struct.unpack("<H", cpu.mem_read(pc, 2))
        if not self.block and opcode >> 8 == 0xbf and opcode & 15:
            first, mask = opcode >> 4 & 15, opcode & 15
            count = 4 - (mask & -mask).bit_length() + 1
            self.block = [first] + [first & ~1 | mask >> 4 - i & 1 for i in range(1, count)]
            cpu.reg_write(UC_ARM_REG_PC, pc + 2 | 1)
            return
        if not self.block:
            cpu.emu_start(pc | 1, END, count=1)
            return
        size = 4 if opcode >> 11 >= 29 else 2
        flags = cpu.reg_read(UC_ARM_REG_XPSR)
        if not holds(self.block.pop(0), flags):
            cpu.reg_write(UC_ARM_REG_PC, pc + size | 1)
            return
        cpu.emu_start(pc | 1, END, count=1)
        if size == 2 and not compares(opcode):
            cpu.reg_write(UC_ARM_REG_XPSR, flags)

    def _finish(self):
        cpu = self.cpu
        while self.block:
            self._step()
        pc = cpu.reg_read(UC_ARM_REG_PC)
        if pc != END:
            cpu.emu_start(pc | 1, END, count=200000)
        assert cpu.reg_read(UC_ARM_REG_PC) == END and cpu.reg_read(UC_ARM_REG_SP) == STACK
        assert not cpu.reg_read(UC_ARM_REG_PRIMASK) & 1, "interrupts stay masked"
        return cpu.reg_read(UC_ARM_REG_R0)

    def _walk(self):
        """Steps from the current instruction to END and yields the address of
        each instruction before it runs, END included. The caller puts memory
        and registers back before it asks for the next."""
        for _ in range(200000):
            pc = self.cpu.reg_read(UC_ARM_REG_PC)
            yield pc
            if pc == END:
                return
            self._step()
        raise AssertionError("the function does not return")

    def sweep(self, function, args, interrupts, observe, allowed=None):
        """Calls function(*args) from the state at hand, with the interrupts
        after each instruction, and calls observe(result) for the outcome.

        The outcome must be one that the interrupts could have had without
        cutting into the function: some of them before it, the rest after it.
        With FULL, the interrupts also come one by one, each at any place
        after the one before. A caller that knows better than this gives the
        allowed outcomes itself. Interrupts that find PRIMASK set wait for the
        next place where it is not, so a masked place is not run again."""
        found, cpu, begin = Sweep(), self.cpu, self.save()

        def outcome(before, after):
            for interrupt in before:
                self.interrupt(interrupt)
            self._enter(function, args)
            result = self._finish()
            for interrupt in after:
                self.interrupt(interrupt)
            value = observe(result)
            self.restore(begin)
            return value

        if allowed is None:
            allowed = [outcome(interrupts[:i], interrupts[i:])
                       for i in range(len(interrupts) + 1)]
        # Stepping, with every interrupt taken back, has to end where a run in
        # one go does.
        self._enter(function, args)
        plain = self._finish(), self.save()
        self.restore(begin)

        def observed():
            """The outcome, or the assertion that it broke in observe()."""
            result = self._finish()
            try:
                return observe(result)
            except AssertionError as error:
                line = traceback.extract_tb(error.__traceback__)[-1]
                return f"line {line.lineno}: {line.line} {error}".rstrip()

        def deliver(waiting, top):
            for pc in self._walk():
                if top:
                    found.instructions += 1
                if cpu.reg_read(UC_ARM_REG_PRIMASK) & 1:
                    found.masked += top
                    continue
                context, block, memory = cpu.context_save(), list(self.block), self.save()
                for now in range(1, len(waiting) + 1):
                    if now < len(waiting) and not FULL:
                        continue
                    for interrupt in waiting[:now]:
                        self.interrupt(interrupt)
                    if now < len(waiting):
                        places.append(self.place(pc))
                        deliver(waiting[now:], False)
                        places.pop()
                    else:
                        value = observed()
                        found.runs += 1
                        if value not in allowed:
                            found.violations.append((" ".join(places + [self.place(pc)]), value))
                    self.restore(memory)
                    cpu.context_restore(context)
                    self.block = list(block)

        places = []
        self._enter(function, args)
        deliver(interrupts, True)
        assert (cpu.reg_read(UC_ARM_REG_R0), self.save()) == plain, "stepping changes the outcome"
        if not FULL:
            # As if the first interrupt did not make the function any longer.
            together, count = found.runs, len(interrupts)
            found.skipped = math.comb(together + count - 1, count) - together
        self.restore(begin)
        return found


def load():
    return Preempted(Path(sys.argv[1]).read_bytes())


def linked(name):
    try:
        return sym(name)
    except KeyError:
        return None
