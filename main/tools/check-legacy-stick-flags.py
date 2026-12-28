#!/usr/bin/env python3
"""Verify the old Main-side stick selectors and representative filter traces.

Pass the independently acquired, original Main 7.1.5.4 binary as the sole
argument. This tool runs only its isolated functions in Unicorn, not its
startup or peripheral code; no device access or flash writes.
"""
from hashlib import sha256
from pathlib import Path
import struct
import sys

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

EXPECTED = "3b81a4ad188da14afd97384dae24f5bbd1e1434468a850ec5555eaf1fa3c637d"
FLASH = 0x08005000
END = 0x08000400
RAM = 0x20000000
BUFFER = RAM + 0x10000
STACK = RAM + 0x1f000
OPTIONS = RAM + 0x854
SAVE_PENDING = RAM + 0x6f0 + 335
MODE = RAM + 0x1b4


def scatter(image):
    """Expand the pinned image's initial scatter-loaded RAM region."""
    source = iter(image[0x1bb8c:])
    result = bytearray()
    while len(result) < 0x610:
        op = next(source)
        literal = (op & 7) or next(source)
        repeat = (op >> 4) or next(source)
        result.extend(next(source) for _ in range(literal - 1))
        if op & 8:
            distance = next(source)
            for _ in range(repeat + 2):
                result.append(result[-distance])
        else:
            result.extend(bytes(repeat))
    assert len(result) == 0x610
    return bytes(result)


def main(path):
    image = Path(path).read_bytes()
    if sha256(image).hexdigest() != EXPECTED:
        raise SystemExit("Not the pinned original Main 7.1.5.4 image")
    initial = scatter(image)
    cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    cpu.mem_map(0x08000000, 0x40000)
    cpu.mem_map(RAM, 0x20000)
    cpu.mem_write(FLASH, image)

    def fresh():
        cpu.mem_write(RAM, bytes(0x20000))
        cpu.mem_write(RAM, initial)

    def call(function, *args):
        for i, arg in enumerate(args):
            cpu.reg_write(UC_ARM_REG_R0 + i, arg)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.emu_start(function | 1, END, count=200000)
        assert cpu.reg_read(UC_ARM_REG_PC) == END
        assert cpu.reg_read(UC_ARM_REG_SP) == STACK

    def request(command, data=b""):
        frame = (bytes([0x5a, 0xa5, command, len(data) + 2]) + data).ljust(31, b"\0")
        frame += bytes([sum(frame[2:]) & 255])
        cpu.mem_write(BUFFER, frame)
        call(0x0800c42c, BUFFER, 32)
        reply = bytes(cpu.mem_read(BUFFER, 32))
        assert reply[:3] == frame[:3]
        assert reply[31] == sum(reply[2:31]) & 255
        return reply

    # These bytes belong to the stock dispatch table, from its own scatter data.
    assert struct.unpack_from("<I", initial, 0x204 + 4*3)[0] == 0x0800b805
    for selector, bit, offset in ((3, 0, None), (5, 0x10, 280),
                                  (6, 0x20, 274), (7, 0x40, 279)):
        for enabled in (0, 1):
            fresh()
            cpu.mem_write(OPTIONS + 274, bytes([1, 0, 0, 0, 0, 1, 1]))
            reply = request(0x13, bytes([selector, enabled]))
            assert reply[:6] == bytes([0x5a, 0xa5, 0x13, 1, 0, enabled])
            flags = request(3)
            assert flags[5] == 0xfb
            assert flags[6] & 0x70 == (0x70 if enabled else 0x70 & ~bit)
            assert cpu.mem_read(SAVE_PENDING, 1) == b"\1"
            record = bytearray([1, 0, 0, 0, 0, 1, 1])
            if offset is not None:
                record[offset - 274] = enabled
            assert cpu.mem_read(OPTIONS + 274, 7) == record
            print(f"selector {selector}, value {enabled}: caps {flags[5]:02x}, state {flags[6]:02x}")

    def axis(function, value):
        cpu.mem_write(BUFFER, struct.pack("<4H", value, 12000, 12000, 12000))
        cpu.mem_write(BUFFER + 8, struct.pack("<2H", 10000, 10000))
        call(function, BUFFER, BUFFER + 8)
        return struct.unpack("<H", cpu.mem_read(BUFFER, 2))[0]

    fresh()
    cpu.mem_write(MODE, b"\x11")
    jitter_samples = [12000]*10 + [12001]*6 + [12010]*6 + [12060]*3
    jitter = [axis(0x08006f08, x) for x in jitter_samples]
    assert jitter[10:] == [12000]*14 + [12060]
    print("Original raw debounce: 12001/12010 held; 12060 passed on third sample")

    fresh()
    cpu.mem_write(0x20006e90, struct.pack("<4H", 12000, 12000, 12000, 12000))
    rebound_samples = [12000]*4 + [17000]*8 + [14000, 12000, 11000]
    rebound = [axis(0x080067b4, x) for x in rebound_samples]
    assert rebound[-3:] == [16850, 16607, 16326]
    print("Original raw rebound during release:", rebound[-3:])


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(f"usage: {sys.argv[0]} original-Main-7.1.5.4.bin")
    main(sys.argv[1])
