"""Run a function of the main loop with an interrupt after every one of its
instructions, and collect what comes out of it at each place."""
import bisect
import math
import os
import struct
import sys
import traceback
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_PRIMASK, UC_ARM_REG_R0,
                               UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R12,
                               UC_ARM_REG_SP, UC_ARM_REG_XPSR)

from elf import SRAM, field, sections, sym, symbols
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

# The set-enable and clear-enable registers of the interrupt controller.
ENABLE, DISABLE = 0xe000e100, 0xe000e180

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
    handler only the hardware acts. An interrupt with a number waits while it
    is disabled in the interrupt controller."""

    def __init__(self, handler=None, raise_=None, args=(), irq=None):
        self.handler, self.raise_, self.args, self.irq = handler, raise_, args, irq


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
        # Devices that are more than memory, with save() and restore().
        self.devices = []
        # The interrupts enabled in the controller, a bit for each.
        self.enabled = 0
        for start, change in ((ENABLE, lambda bits: self.enabled | bits),
                              (DISABLE, lambda bits: self.enabled & ~bits)):
            self.cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self._switch, (start, change),
                              begin=start, end=start + 7)
            self.cpu.hook_add(uc.UC_HOOK_MEM_READ, self._show, start, begin=start, end=start + 7)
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

    def _switch(self, cpu, access, address, size, value, data):
        start, change = data
        assert size == 4
        self.enabled = change((value & 0xffffffff) << 8 * (address - start))

    def _show(self, cpu, access, address, size, value, start):
        cpu.mem_write(start, struct.pack("<Q", self.enabled))

    def waits(self, interrupt):
        """Whether the processor would not take the interrupt here."""
        if self.cpu.reg_read(UC_ARM_REG_PRIMASK) & 1:
            return True
        return interrupt.irq is not None and not self.enabled >> interrupt.irq & 1

    def call(self, entry, *args, limit=200000):
        return super().call(entry, *args, limit=limit)

    def place(self, pc):
        if pc == END:
            return "the return"
        start = self.starts[bisect.bisect(self.starts, pc) - 1]
        return f"{self.names[start]}+{pc - start:#x}"

    def save(self):
        devices = [device.save() for device in self.devices]
        memory = [bytes(self.cpu.mem_read(*region)) for region in self.regions]
        return memory, list(self.log), self.enabled, devices

    def restore(self, saved):
        """Only pages that changed are written, so that unicorn keeps its
        translation of the code in SRAM."""
        memory, log, self.enabled, devices = saved
        for (start, size), old in zip(self.regions, memory):
            new = bytes(self.cpu.mem_read(start, size))
            if new == old:
                continue
            for at in range(0, size, PAGE):
                if new[at:at + PAGE] != old[at:at + PAGE]:
                    self.cpu.mem_write(start + at, old[at:at + PAGE])
        self.log[:] = log
        for device, state in zip(self.devices, devices):
            device.restore(state)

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
        self.entered = self.enabled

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

    def _finish(self, limit=200000):
        cpu = self.cpu
        while self.block:
            self._step()
        pc = cpu.reg_read(UC_ARM_REG_PC)
        if pc != END:
            cpu.emu_start(pc | 1, END, count=limit)
        assert cpu.reg_read(UC_ARM_REG_PC) == END and cpu.reg_read(UC_ARM_REG_SP) == STACK
        assert not cpu.reg_read(UC_ARM_REG_PRIMASK) & 1, "interrupts stay masked"
        assert self.enabled == self.entered, "an interrupt stays disabled or gets enabled"
        return cpu.reg_read(UC_ARM_REG_R0)

    def interrupted(self, function, args, inner, count, interrupt, limit):
        """Calls function(*args) with the interrupt before the call number
        count, from 0, of the function inner, or as soon after it as the
        interrupt is not disabled. Returns the result and the place, or None
        for the place when there are not that many calls."""
        def entered(cpu, address, size, data):
            nonlocal count
            if not count:
                cpu.emu_stop()
            count -= 1

        self._enter(function, args)
        hook = self.cpu.hook_add(uc.UC_HOOK_CODE, entered, begin=inner, end=inner)
        # unicorn hooks only the code it translates from now on.
        self.cpu.ctl_remove_cache(inner, inner + 2)
        self.cpu.emu_start(function | 1, END, count=limit)
        self.cpu.hook_del(hook)
        if self.cpu.reg_read(UC_ARM_REG_PC) == END:
            return self._finish(), None
        while self.waits(interrupt):
            self._step()
        place = self.place(self.cpu.reg_read(UC_ARM_REG_PC))
        block, self.block = self.block, []
        self.interrupt(interrupt)
        self.block = block
        return self._finish(limit), place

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
        allowed outcomes itself. Interrupts that find PRIMASK set or themselves
        disabled wait for the next place where they are not, so a masked place
        is not run again."""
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
                if any(map(self.waits, waiting)):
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


class Flash:
    """The flash controller with its two banks, as ST describes the STM32F10x
    of this size in PM0075; nothing of it was checked on the MH2113. A locked
    bank ignores its control register. The two keys in order unlock it, and
    anything else locks it until the next reset. A program or an erase keeps
    the bank busy for some reads of its status. Of a halfword that is not
    erased only a write of zero is taken. What code must never do is noted in
    trouble. The flash itself is memory, and only the pages under regions."""

    REGISTERS, PAGE = 0x40022000, 0x1000
    BANKS = ((0x04, 0x0c, 0x10, 0x14), (0x44, 0x4c, 0x50, 0x54))  # KEYR, SR, CR, AR
    SECOND_BANK = 0x08080000
    KEYS = 0x45670123, 0xcdef89ab
    PROGRAM, ERASE, START, LOCK = 1, 2, 0x40, 0x80
    BUSY, REFUSED, ERRORS_AND_DONE = 1, 4, 0x34
    POLLS = 3  # reads of the status that find an operation still going on

    def __init__(self, fw, regions):
        self.fw, self.regions = fw, regions
        self.banks = [dict(key=0, control=self.LOCK, status=0, busy=0, address=0)
                      for _ in self.BANKS]
        self.trouble = []
        self.halfword = None  # stored by the emulator, and what is to stay there
        self.erased = 0
        fw.cpu.mmio_map(self.REGISTERS, 0x1000, self._read, None, self._write, None)
        for start, size in regions:
            fw.cpu.hook_add(uc.UC_HOOK_MEM_WRITE, self._program, begin=start, end=start + size - 1)
        fw.regions += tuple(regions)
        fw.devices.append(self)

    def save(self):
        self.settle()
        return [dict(bank) for bank in self.banks], list(self.trouble), self.erased

    def restore(self, state):
        banks, trouble, self.erased = state
        self.banks, self.trouble = [dict(bank) for bank in banks], list(trouble)
        self.halfword = None

    def settle(self):
        """The emulator stores what the code writes after the hook, so what
        the flash makes of it is put there afterwards."""
        if self.halfword:
            self.fw.cpu.mem_write(*self.halfword)
            self.halfword = None

    def _program(self, cpu, access, address, size, value, data):
        self.settle()
        bank = self.banks[address >= self.SECOND_BANK]
        before = bytes(cpu.mem_read(address & ~1, 2))
        value &= 0xffff
        stays = before
        if size != 2 or address & 1:
            self.trouble.append(f"a write of {size} bytes at {address:#x}")
        elif bank["busy"]:
            self.trouble.append(f"a write at {address:#x} to a busy bank")
        elif bank["control"] & (self.LOCK | self.PROGRAM) == self.PROGRAM:
            if before == b"\xff\xff" or not value:
                stays = struct.pack("<H", value)
            else:
                bank["status"] |= self.REFUSED
            bank["busy"] = self.POLLS
        self.halfword = address & ~1, stays

    def _erase(self, bank):
        page = bank["address"] & ~(self.PAGE - 1)
        if not any(start <= page < start + size for start, size in self.regions):
            self.trouble.append(f"an erase at {page:#x}")
            return
        self.fw.cpu.mem_write(page, b"\xff" * self.PAGE)
        self.erased += 1
        bank["busy"] = self.POLLS

    def _read(self, cpu, offset, size, data):
        self.settle()
        for bank, (_, status, control, _) in zip(self.banks, self.BANKS):
            if offset == control:
                return bank["control"]
            if offset == status:
                busy = bool(bank["busy"])
                bank["busy"] -= busy
                return bank["status"] | busy
        return 0

    def _write(self, cpu, offset, size, value, data):
        self.settle()
        value &= 0xffffffff
        for bank, (key, status, control, address) in zip(self.banks, self.BANKS):
            if offset in (key, control, address) and bank["busy"]:
                self.trouble.append(f"a write to register {offset:#x} of a busy bank")
            if offset == key and bank["control"] & self.LOCK:
                if bank["key"] < 2 and value == self.KEYS[bank["key"]]:
                    bank["key"] += 1
                    if bank["key"] == 2:
                        bank["control"] &= ~self.LOCK
                        bank["key"] = 0
                else:
                    bank["key"] = 2
                    self.trouble.append("a wrong key")
            elif offset == status:
                bank["status"] &= ~(value & self.ERRORS_AND_DONE)
            elif offset == address:
                bank["address"] = value
            elif offset == control and not bank["control"] & self.LOCK:
                bank["control"] = value & ~self.START
                if value & self.START and value & self.ERASE:
                    self._erase(bank)

    def idle(self):
        """Whether both banks are locked, finished and without an operation
        chosen."""
        return all(bank["control"] == self.LOCK and not bank["busy"] for bank in self.banks)


class Loader:
    """The USB controller as far as it takes for the end of an update report:
    the host has sent it, and the packet that ends the request makes the
    interrupt carry it out. Endpoint 0 alone, without toggles."""

    REGISTERS, PACKETS, UNIQUE_ID = 0x40005000, 0x40006000, 0x1ffff000
    ENDPOINT, STATUS = 0xc00, 0xc44
    SENT, RECEIVED, TRANSFER = 0x80, 0x8000, 0x8000
    WAITS_FOR_STATUS = 6  # ControlState in usb/control.h
    SET_REPORT = 9
    IRQ = 20

    def __init__(self, fw):
        self.fw, self.registers = fw, {}
        fw.cpu.mem_map(self.PACKETS, 0x1000)
        fw.cpu.mem_map(self.UNIQUE_ID, 0x1000)
        fw.cpu.mem_map(0x42420000, 0x1000)  # RCC by single bits
        fw.cpu.mmio_map(self.REGISTERS, 0x1000, self._read, None, self._write, None)
        fw.devices.append(self)
        fw.call(sym("usb_hardware_init"))

    def save(self):
        return dict(self.registers)

    def restore(self, state):
        self.registers = dict(state)

    def _read(self, cpu, offset, size, data):
        done = self.registers.get(self.ENDPOINT, 0) & (self.SENT | self.RECEIVED)
        if offset == self.STATUS:
            return self.TRANSFER if done else 0
        return self.registers.get(offset, 0)

    def _write(self, cpu, offset, size, value, data):
        if offset == self.ENDPOINT:
            value &= self.registers.get(offset, 0) | ~(self.SENT | self.RECEIVED)
        self.registers[offset] = value & 0xffff

    def report(self, data):
        """The interrupt that carries out a feature report, its ID first."""
        control = sym("control")

        def sent():
            cpu = self.fw.cpu
            cpu.mem_write(sym("hid_report_buffer"), data.ljust(63, b"\0"))
            cpu.mem_write(sym("hid_pending_request"), bytes([self.SET_REPORT]))
            cpu.mem_write(control + field("UsbControl.device"),
                          struct.pack("<BBHHH", 0x21, self.SET_REPORT, 0x300 | data[0], 0, 63))
            cpu.mem_write(control + field("UsbControl.device") + field("UsbDevice.state"),
                          bytes([self.WAITS_FOR_STATUS]))
            self.registers[self.ENDPOINT] = 0x200 | self.SENT

        return Interrupt(sym("USB_LP_CAN1_RX0_IRQHandler"), sent, irq=self.IRQ)


def load():
    return Preempted(Path(sys.argv[1]).read_bytes())


def linked(name):
    try:
        return sym(name)
    except KeyError:
        return None
