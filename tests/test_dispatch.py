"""Differential checks for the remaining dispatchers, using virtual RAM only.

Capture I/O at call boundaries. The only data written by flash callbacks is in
a bytearray. Reboot, analogue I/O, USB and serial sends never leave Unicorn.
"""

import random
import struct
from itertools import product

from tc32 import Routine, images, u, watch_reserved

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


# Arguments used by the emulated call sites.
ANALOG_WRITE = 0x270
UART_REPLY = 0xF88
RESTART = 0x5AD4
VERSION, MODE, OTHER, REMEMBER = 0x59BC, 0x5930, 0x56BC, 0x519C
FILL_RANDOM, SET_CAP = 0x387C, 0x64CC
FLASH_READ, FLASH_WRITE, ERASE = 0x2760, 0x277C, 0x27B8
FINISH, CHECK_CRC = 0x3AA0, 0x5DA8
MODULO, DIVIDE = 0x2208, 0x220C


class Boundary(Routine):
    def __init__(self, raw, start):
        super().__init__(raw, start)
        watch_reserved(self.c)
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
        elif pc == FILL_RANDOM:
            assert a == 4 and b == RAM + 0x3940
            c.mem_write(b, U32(0x12345678))
        elif pc == SET_CAP:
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
            assert a + b <= len(self.flash) and RAM <= p <= RAM + 0x4000 - b
            assert b in (4, 16) or (pc, a, b) == (FLASH_READ, 0x1F000, 20)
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
        return self.trace, out[:0x3E00], registers, self.result if self.start in (0x3BA4, 0xCC8) else None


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


def settings():
    """Vary the ID and five optional bytes. Check the entire visible RAM against a model."""
    pair = Pair(0x38AC, {FLASH_READ, FLASH_WRITE, FILL_RANDOM, SET_CAP})
    rng = random.Random(0x38AC)
    for missing_id, *erased_fields in product((False, True), repeat=6):
        ram = bytearray(rng.randbytes(0x4000))
        ram[0x2B10:0x2B18] = U32(FLASH_READ | 1) + U32(FLASH_WRITE | 1)
        record = bytearray(rng.randbytes(20))
        record[:4] = U32(0xFFFFFFFF if missing_id else 0xABCD1234)
        for erased, offset in zip(erased_fields, (9, 10, 11, 13, 15)):
            record[offset] = 0xFF if erased else offset
        for vm in pair.pair:
            vm.flash[0x1F000:0x1F014] = record
        trace, out, *_ = pair.check(ram)
        calls = [(FLASH_READ, 0x1F000, 20, bytes(record))]
        if missing_id:
            record[:4] = U32(0x12345678)
            calls.append((FLASH_WRITE, 0x1F000, 4, bytes(record[:4])))
        if record[13] != 0xFF:
            calls.append((SET_CAP, record[13]))
        assert trace == calls
        for offset, default in ((9, 43), (10, 191), (11, 0xA8)):
            if record[offset] == 0xFF:
                record[offset] = default
        ram[0x3940:0x3954] = record
        ram[0x2B74] = 8 if record[15] == 0xFF else record[15]
        assert out == ram[: len(out)]
    pair.finish("load_settings")


def init():
    pair = Pair(0x4430, {ANALOG_WRITE})
    for ident, enabled, tick in product(
        (0, 1, 31, 32, 33, 0x01020304, 0xFFFFFFFE, 0xFFFFFFFF),
        range(2),
        (0, 0x12345678, 0xFFFFFFFF),
    ):
        ram = bytearray(0x4000)
        ram[0x2B78:0x2BB8] = bytes(range(64))
        ram[0x2BD4:0x2BD8] = U32(RAM + 0x2B7D)
        ram[0x3940:0x3944] = U32(0xAABBCCDD)
        ram[0x389C:0x38A0] = U32(ident)
        ram[0x31E5] = enabled
        trace, out, *_ = pair.check(ram, io={0x740: U32(tick)})
        ram[0x2B7D] = 4
        ram[0x2B80:0x2B84] = U32(0xAABBCC01)
        assert out[0x2B78:0x2BB8] == ram[0x2B78:0x2BB8]
        assert out[0x2BF6:0x2BFA] == U32(0xAABBCC01)
        assert bool(trace) == (ident in (0, 32, 0xFFFFFFFF))
        assert out[0x3090] == (2 if enabled or trace else 3)
    pair.finish("init_link")


def pairing_replies():
    """The receiver returns its ID and echoes the controller token."""
    pair = Pair(0xCC8, set())
    granted, token = 0x12345678, 0xAABBCC01
    for kind, echo, saved in product((1, 2), (token, token ^ 0x100), (0, granted, 0x11223344)):
        ram = bytearray(0x4000)
        ram[0x3090] = 2  # pairing
        ram[0x2BF6:0x2BFA] = U32(token)
        ram[0x389C:0x38A0] = U32(saved)
        struct.pack_into("<IBBII", ram, 0x38D0, 11, 10, kind, granted, echo)
        _, out, _, result = pair.check(ram, RAM + 0x38D0)
        accepted = kind == 1 and echo == token
        assert result == out[0x3894] == int(accepted)
        assert out[0x2FF8] == int(accepted and saved != granted)
        assert out[0x389C:0x38A0] == U32(granted if accepted else saved)
    pair.finish("accept_link pairing replies")


def hid_reports():
    """Trace the EP0 data register and the RAM used by SET_REPORT and GET_REPORT."""
    data_reg = 0x800101
    command = bytes(range(0xA0, 0xA8))

    def read_data(c, kind, addr, size, value, vm):
        i = len(vm.trace)
        vm.trace.append(command[i])
        c.mem_write(addr, command[i : i + 1])

    def write_data(c, kind, addr, size, value, vm):
        vm.trace.append(value)

    send = Pair(0x3110, set())
    get = Pair(0x31E8, set())
    for vm in send.pair:
        vm.c.hook_add(u.UC_HOOK_MEM_READ, read_data, vm, data_reg, data_reg)
    for vm in get.pair:
        vm.c.hook_add(u.UC_HOOK_MEM_WRITE, write_data, vm, data_reg, data_reg)
    for kind, rid, size, data in product(range(4), (0, 1, 5), (0, 1, 8, 64), (0, 1)):
        ram = bytearray(0x4000)
        ram[0x3840:0x385C] = bytes(range(28))
        info = b"\xea\xb7\x33\x27" if data else bytes(4)
        ram[0x386C:0x3870] = info
        value = kind << 8 | rid
        struct.pack_into("<BBHHH", ram, 0x2F38, 0x21, 9, value, 0, size)
        trace, out, *_ = send.check(ram, data)
        expected = b""
        if data and value == 0x200 and size == 1:
            expected = command[:1]
            ram[0x3840] = command[0]
        if data and kind == 3:
            expected = command
            ram[0x384C:0x3854] = command
        assert bytes(trace) == expected
        assert out[0x3840:0x3870] == ram[0x3840:0x3870]

        # GET_REPORT returns a separate four-byte field even after SET_REPORT.
        ram[: len(out)] = out
        struct.pack_into("<BBHHH", ram, 0x2F38, 0xA1, 1, value, 0, size)
        trace, out, *_ = get.check(ram)
        assert bytes(trace) == (b"\x04\x55\x91\x01" + info if value == 0x305 else b"")
        assert out[0x3840:0x3870] == ram[0x3840:0x3870]
    send.finish("set_hid")
    get.finish("get_hid")

    poll = Pair(0x3490, set())
    for reset in (0, 1):
        ram = bytearray(0x4000)
        ram[0x3840:0x385C] = bytes(range(28))
        _, out, *_ = poll.check(ram, io={0x648: U32(reset << 17)})
        if reset:
            ram[0x3854:0x385C] = bytes(8)
        assert out[0x3840:0x385C] == ram[0x3840:0x385C]
    poll.finish("poll_usb reset")


def radio_reports():
    """Check the cache boundary and which bytes affect duplicate suppression."""
    pair = Pair(0xAC4, {UART_REPLY})
    packet, cache, next_buffer = 0x38D0, 0x39B4, 0x39F8
    body = packet + 6
    report = bytes((0x5A, 0xA5, 0x21)) + bytes(range(3, 32))
    for size, case in product(range(2, 33), ("new", "same", "changed", "trailer")):
        ram = bytearray(0x4000)
        ram[cache:next_buffer] = b"\xb0" * (next_buffer - cache)
        ram[packet + 4] = size + 3  # kind, payload, sequence and status
        ram[body : body + size] = report[:size]
        ram[body + size : body + size + 2] = b"\x21\x00"
        if case != "new":
            ram[0x3448] = size
            ram[cache : cache + size] = report[:size]
        if case == "changed":
            ram[cache + size - 1] ^= 1
        if case == "trailer":
            ram[body + size : body + size + 2] = b"\x22\x80"
        trace, out, *_ = pair.check(ram, RAM + packet)
        ram[cache : cache + size] = report[:size]
        assert out[cache:next_buffer] == ram[cache:next_buffer]
        assert out[0x3448] == size and out[0x3082] == ram[body + size]
        assert len(trace) == int(case in ("new", "changed"))
    # Three commands bypass the duplicate cache even with the same report.
    for cmd in (0x21, 0x12, 0xFA, 0xBA):
        ram = bytearray(0x4000)
        data = report[:2] + bytes([cmd]) + report[3:]
        ram[packet + 4] = 35
        ram[body : body + 34] = data + b"\x21\x00"
        ram[0x3448] = 32
        ram[cache : cache + 32] = data
        trace, out, *_ = pair.check(ram, RAM + packet)
        reply = data[:31] + bytes([sum(data[2:31]) & 255])
        assert trace == ([] if cmd == 0x21 else [(UART_REPLY, 32, reply)])
        assert out[0x3082] == 0x21
    pair.finish("receive_payload report cache")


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


def rumble():
    """Check the XInput output conversion, periodic sends and cancellation."""
    convert = Pair(0x5A04, {UART_REPLY})
    repeat = Pair(0x51D0, {UART_REPLY})
    # The wired path treats both receiver one-shot pairs as continuous.
    levels = (0, 1, 0x88, 0xA9, 0xAA, 0xAB, 0xBA, 0xBB, 0xBC, 0xCC, 0xFF)
    for low, high in product(levels, repeat=2):
        ram = bytearray(0x4000)
        ram[0x600:0x608] = bytes((0, 8, 0, low, high, 0, 0, 0))
        msg = bytearray(32)
        msg[:5] = bytes((0x5A, 0xA5, 0xBA, low, high))
        msg[31] = sum(msg[2:31]) & 255
        expected = [(UART_REPLY, 32, bytes(msg))]
        trace, out, *_ = convert.check(ram, SCRATCH, 8)
        assert trace == expected and out[0x3238:0x3258] == msg
        running = bool(low or high)
        assert out[0x3869] == (255 if running else 2)
        ram[: len(out)] = out
        for i in range(1, 17):
            if i == 16:
                ram[0x32FC] = 1
            trace, out, *_ = repeat.check(ram, io={0x740: U32(160001 * i)})
            send = i % 5 == 0 and (running or i <= 10)
            assert trace == (expected if send else [])
            ram[: len(out)] = out
        assert ram[0x3869] == ram[0x3274] == 0
    convert.finish("XInput rumble")
    repeat.finish("repeat_output")


def output_flags():
    track = Pair(0x5010, set())
    expire = Pair(0x50B8, set())
    flags = 0x32FC
    for target, state, previous in product(range(20), range(4), (0, 15)):
        ram = bytearray(0x4000)
        ram[flags] = previous
        ram[0x600:0x607] = bytes((0x5A, 0xA5, 0x53, 5, 1, target, state))
        _, out, *_ = track.check(ram, SCRATCH, 32)
        mask = {0: 1, 1: 2, 2: 3, 16: 4, 17: 8, 18: 12}.get(target, 0)
        active = state == (3 if target < 16 else 2)
        assert out[flags] == (previous | mask if active else previous & ~mask)

    # The length inside the report and the USB transfer length are independent.
    for length, operation, size in product((4, 5, 29, 30), (0, 1), (31, 32)):
        ram = bytearray(0x4000)
        ram[0x600:0x607] = bytes([0x5A, 0xA5, 0x53, length, operation, 2, 3])
        _, out, *_ = track.check(ram, SCRATCH, size)
        assert out[flags] == (3 if size == 32 and operation and 5 <= length < 30 else 0)
    for length in (26, 28):
        ram = bytearray(0x4000)
        ram[0x600:0x604] = bytes([0x5A, 0xA5, 0x57, length])
        _, out, *_ = track.check(ram, SCRATCH, 32)
        assert not out[flags]

    ram = bytearray(0x4000)
    ram[flags] = 15
    ram[0x600:0x604] = bytes.fromhex("5aa5571b")
    start = 0xFFFF0000
    _, out, *_ = track.check(ram, SCRATCH, 32, io={0x740: U32(start)})
    assert out[flags] == 31
    ram[: len(out)] = out
    for ticks, expected in ((800000, 31), (800001, 0)):
        _, out, *_ = expire.check(ram, io={0x740: U32((start + ticks) & 0xFFFFFFFF)})
        assert out[flags] == expected
    track.finish("track_output")
    expire.finish("expire_output across timer wrap")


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
    settings()
    init()
    pairing_replies()
    hid_reports()
    radio_reports()
    output()
    rumble()
    output_flags()
    requests()
