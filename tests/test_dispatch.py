"""Differential checks for the remaining dispatchers, using virtual RAM only.

Capture I/O at call boundaries. The only data written by flash callbacks is in
a bytearray. Reboot, analogue I/O, USB and serial sends never leave Unicorn.
"""

import random
import struct
from itertools import product

from test_selector import Routine, images, u

# test_selector sets up the local audit_lib path for Unicorn.
# isort: split
from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
)

RAM = 0x840000
SCRATCH = RAM + 0x600
CONFIG = 0x385C


def U32(v):
    return struct.pack("<I", v)


def U16(v):
    return struct.pack("<H", v)


# Arguments used by the specific call sites in these four routines.
ANALOG_WRITE = 0x270
UART_REPLY = 0xF88
RESTART = 0x5AD4
VERSION, MODE, OTHER, REMEMBER = 0x59BC, 0x5930, 0x56BC, 0x519C
FLASH_READ, FLASH_WRITE, ERASE = 0x2760, 0x277C, 0x27B8
FINISH, CHECK_CRC = 0x3AA0, 0x5DA8
MODULO, DIVIDE = 0x2208, 0x220C


class Boundary(Routine):
    def __init__(self, raw, start):
        super().__init__(raw, start)
        self.c.mem_map(0x800000, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.flash = bytearray(b"\xff" * 0x20000)
        self.reject_crc = False
        self.fail_header = False
        self.covered = set()

    def code(self, c, pc, n, arg):
        if pc not in self.intercept:
            super().code(c, pc, n, arg)
            return
        self.covered.add(pc)
        a, b, p = [c.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
        ret = 0
        if pc in (MODULO, DIVIDE):
            assert b == 20
            ret = a % b if pc == MODULO else a // b
        elif pc == RESTART:
            self.trace.append((pc,))
        elif pc == FINISH:
            self.trace.append((pc, a))
        elif pc == ANALOG_WRITE:
            self.trace.append((pc, a, b))
        elif pc == UART_REPLY:
            self.trace.append((pc, a, bytes(c.mem_read(b, a))))
        elif pc in (MODE, VERSION, OTHER, REMEMBER):
            self.trace.append((pc, b, bytes(c.mem_read(a, 32))))
        elif pc == CHECK_CRC:
            self.trace.append((pc, a, b))
            ret = int(self.reject_crc)
        elif pc == ERASE:
            assert not a % 4096 and a + 4096 <= len(self.flash)
            self.flash[a : a + 4096] = b"\xff" * 4096
            self.trace.append((pc, a))
        elif pc in (FLASH_READ, FLASH_WRITE):
            assert a + b <= len(self.flash) and b in (4, 16) and RAM <= p <= RAM + 0x4000 - b
            if pc == FLASH_READ:
                block = bytes(self.flash[a : a + b])
                if self.fail_header:
                    block = bytes(b)
                c.mem_write(p, block)
            else:
                self.flash[a : a + b] = c.mem_read(p, b)
            self.trace.append((pc, a, b, bytes(self.flash[a : a + b])))
        c.reg_write(UC_ARM_REG_R0, ret)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def invoke(self, ram, r0, r1, io):
        self.trace = []
        self.c.mem_write(0x800000, bytes(4096))
        for offset, v in io.items():
            self.c.mem_write(0x800000 + offset, v)
        self.c.reg_write(UC_ARM_REG_R1, r1)
        _, out = self.call(bytes(ram), r0)
        registers = bytes(self.c.mem_read(0x800000, 4096))
        # The two builds can place scratch data at different stack depths.
        # All globals end before 0x843b00. Reserve the top 512 bytes for calls.
        return self.trace, out[:0x3E00], registers, self.result if self.start == 0x3BA4 else None


class Pair:
    def __init__(self, start, intercept):
        self.start = start
        self.pair = [Boundary(raw, start) for raw in images()]
        self.intercept = intercept
        self.cases = 0
        for vm in self.pair:
            vm.intercept = intercept

    def check(self, ram, r0=0, r1=0, io=None):
        self.cases += 1
        x, y = [m.invoke(ram, r0, r1, io or {}) for m in self.pair]
        if x != y:
            diff = [hex(RAM + i) for i, (a, b) in enumerate(zip(x[1], y[1])) if a != b]
            raise AssertionError((hex(self.start), self.cases, x[0], y[0], diff[:10], x[-1], y[-1]))
        return x

    def finish(self, name):
        for vm in self.pair:
            assert vm.covered == self.intercept, (name, self.intercept - vm.covered)
        print(name, self.cases, "matching calls, RAM and emulated registers")


def paths():
    pair = Pair(0x45F4, {RESTART})
    for mode, active, old, bits in product(range(3), range(4), range(4), range(16)):
        ram = bytearray(0x4000)
        ram[CONFIG + 10] = mode
        ram[0x2C26] = active
        ram[0x2F55] = old
        trace, out, *_ = pair.check(
            ram,
            io={
                0x508: bytes([64 if bits & 1 else 0]),
                0x10B: bytes([128 if bits & 2 else 0]),
                0x648: U32(8 if bits & 4 else 0),
                0x10A: bytes([4 if bits & 8 else 0]),
            },
        )
        want = active if mode == 2 else (3 if bits & 1 else 2 if bits == 14 else active)
        assert out[0x2C26] == want
        assert bool(trace) == (mode != 2 and old == 1 and old != want)
    pair.finish("update_path")


def init():
    pair = Pair(0x4430, {ANALOG_WRITE})
    for ident, enabled, tick in product(
        (0, 1, 31, 32, 33, 0x01020304, 0xFFFFFFFE, 0xFFFFFFFF),
        range(2),
        (0, 0x12345678, 0xFFFFFFFF),
    ):
        ram = bytearray(0x4000)
        ram[0x2BD4:0x2BD8] = U32(RAM + 0x2B7D)
        ram[0x3940:0x3944] = U32(0xAABBCCDD)
        ram[0x389C:0x38A0] = U32(ident)
        ram[0x31E5] = enabled
        trace, out, *_ = pair.check(ram, io={0x740: U32(tick)})
        assert out[0x2B80:0x2B84] == U32(0xAABBCC01)
        assert bool(trace) == (ident in (0, 32, 0xFFFFFFFF))
        assert out[0x3090] == (2 if enabled or trace else 3)
    pair.finish("init_link")


def output():
    pair = Pair(0x5A04, {UART_REPLY, REMEMBER, OTHER, MODE, VERSION})
    rng = random.Random(0x5A04)
    for prefix, n in product(
        ("0008", "0007", "5aa5f3", "5aa5e0", "5aa501", "5a0102", "aaab11", "aaab12", "ff"),
        (0, 1, 2, 3, 8, 20, 31, 32, 33, 64, 255),
    ):
        ram = bytearray(0x4000)
        start = bytes.fromhex(prefix)
        ram[0x600:0x620] = start + rng.randbytes(32 - len(start))
        trace, out, *_ = pair.check(ram, SCRATCH, n)
        assert out[0x3A7C:0x3AA9] == bytes(45)
        if n > 32:
            assert not trace
    pair.finish("handle_output")


def block(index, payload):
    data = U16(index) + payload
    assert len(data) == 18
    crc = 0xFFFF
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    return data + U16(crc)


def requests():
    pair = Pair(0x3BA4, {MODULO, DIVIDE, FLASH_READ, FLASH_WRITE, ERASE, CHECK_CRC, FINISH})
    first = block(0, bytes(8) + b"KNLT" + bytes(4))
    second = block(1, bytes(8) + U32(32) + bytes(4))
    start = U16(0xFF01)
    finish = U16(0xFF02) + bytes(4)
    for base, fail, bad in product((0, 0x10000), range(2), range(2)):
        ram = bytearray(0x4000)
        ram[0x2B10:0x2B18] = U32(FLASH_READ | 1) + U32(FLASH_WRITE | 1)
        ram[0x3898:0x389C] = U32(base)
        for vm in pair.pair:
            vm.fail_header = fail
            vm.reject_crc = bad

        def request(data, expect, ram=ram):
            msg = bytes(2) + U16(len(data)) + data
            ram[0x600 : 0x600 + len(msg)] = msg
            trace, out, _, result = pair.check(ram, SCRATCH, io={0x740: U32(0x98765432)})
            assert result == expect, (trace, result, expect)
            assert pair.pair[0].flash == pair.pair[1].flash
            ram[: len(out)] = out

        request(start, 0)
        request(first + second, 0)
        request(finish, 4 if fail else 7 if bad else 0)
        request(start, 0)
        request(b"\x00" * 3, 9)
        request(start, 0)
        request(first[:-1] + bytes([first[-1] ^ 1]), 3)
        request(start, 0)
        request(block(2, bytes(16)), 1)
    pair.finish("update_request (synthetic records, stubbed flash, restart and final CRC)")


if __name__ == "__main__":
    paths()
    init()
    output()
    requests()
