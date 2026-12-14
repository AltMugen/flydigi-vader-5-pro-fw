"""Differential check of one stock application cycle, with calls at its boundaries
intercepted in Unicorn. No clock, device or radio access. byte_sum executes normally.
"""

import random
import struct

from io_stats import check_io_stats, stats_tick
from tc32 import Routine, images, u

from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_R3,
)

# Boundary addresses with their argument counts. All other code must be decodable.
STUB = {
    0x50B8: 0,
    0x3490: 0,
    0x3FE0: 0,
    0x45F4: 0,
    0x5AC: 1,
    0x230: 1,
    0x270: 2,
    0x1C00: 4,
    0x36B4: 1,
    0x36C8: 1,
    0x36C0: 1,
    0x3710: 3,
    0x48C0: 0,
    0x4310: 0,
    0x51D0: 0,
    0x2744: 0,
    0x2628: 2,
    0x4FC0: 0,
    0x41D8: 0,
    0xF88: 2,
}


class Cycle(Routine):
    def __init__(self, raw):
        super().__init__(raw, 0x4A74)
        self.c.mem_map(0x800000, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.seen = set()

    def code(self, c, pc, n, arg):
        if pc not in STUB:
            super().code(c, pc, n, arg)
            return
        self.seen.add(pc)
        args = [
            c.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)
        ][: STUB[pc]]
        if pc in (0xF88, 0x3710):
            assert (args[0] if pc == 0xF88 else args[2]) == 32
            args[1] = bytes(c.mem_read(args[1], 32))
            if pc == 0xF88:
                assert args[1][:4] == bytes.fromhex("5aa5eef0")
                assert args[1][31] == sum(args[1][2:31]) & 255
                mode = c.mem_read(0x843866, 1)[0]
                if mode == 0:
                    assert args[1][4:6] == bytes((1, 2))
                else:
                    paired = c.mem_read(0x843090, 1)[0] >= 3
                    synced = c.mem_read(0x842FEC, 1)[0] != 0
                    peer = int(synced) if paired else 2
                    assert args[1][4:6] == bytes((2, peer))
                    assert c.mem_read(0x842F93, 1)[0] == (1, 3, 2)[peer]
                assert args[1][6:8] == bytes.fromhex("4810")
            elif args[1][:4] == bytes.fromhex("5aa5fb01"):
                sent, received = struct.unpack("<HH", c.mem_read(0x843084, 4))
                assert args[1][5:11] == struct.pack("<H2xH", (sent + 1) & 0xFFFF, received)
            elif args[1][:4] == bytes.fromhex("5aa5f801"):
                assert args[1][5:7] == c.mem_read(0x842FF6, 2)
                assert args[1][7:17] == c.mem_read(0x842F70, 20)[::2]
                assert args[1][17] == 2
        self.events.append((pc, *args))
        if pc == 0x36C0:
            self.queued = 0
        result = {0x230: 0xD2, 0x36B4: self.queued, 0x36C8: 0x840400, 0x3710: self.accept}.get(
            pc, 0
        )
        c.reg_write(UC_ARM_REG_R0, result)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run_one(self, ram, tick, gpio, queued, accept):
        self.events = []
        self.queued = queued
        self.accept = accept
        self.c.mem_write(0x800508, bytes([gpio]))
        self.c.mem_write(0x800740, struct.pack("<I", tick))
        start = struct.unpack_from("<I", ram, stats_tick - 0x840000)[0]
        writes, out = self.call(bytes(ram))
        check_io_stats(writes, ((tick - start) & 0xFFFFFFFF) > 16000000)
        assert [e[0] for e in self.events[:4]] == [0x50B8, 0x3490, 0x3FE0, 0x45F4]
        return self.events, out


def check():
    rng = random.Random(0x4A74)
    a, b = map(Cycle, images())
    for i in range(1536):
        ram = bytearray(rng.randbytes(0x4000))
        struct.pack_into("<I", ram, 0x3ADC, 0x1C01)
        tick = rng.getrandbits(32)
        for off in (0x3068, 0x305C, 0x2F6C, 0x31D8):
            delay = rng.choice([0, 8000000, 8000001, 16000000, 16000001, 0xFFFFFFFF])
            struct.pack_into("<I", ram, off, (tick - delay) & 0xFFFFFFFF)
        for off, m in (
            (0x2C25, 3),
            (0x3090, 5),
            (0x2FEC, 3),
            (0x2F93, 4),
            (0x2F54, 2),
            (0x401, 3),
            (0x31E6, 2),
            (0x2FF4, 7),
            (0x31E0, 4),
        ):
            ram[off] = rng.randrange(m)
        ram[0x3866] = i % 4
        ram[0x3867:0x386C] = bytes(rng.randrange(m) for m in (2, 2, 2, 2, 4))
        args = (ram, tick, rng.randrange(2), rng.randrange(2), rng.randrange(2))
        left = a.run_one(*args)
        right = b.run_one(*args)
        if left != right:
            diffs = [hex(0x840000 + j) for j, (x, y) in enumerate(zip(left[1], right[1])) if x != y]
            raise AssertionError((i, diffs[:12], left[0], right[0]))
    assert a.seen == b.seen == set(STUB), set(STUB) - a.seen
    print(
        "run_cycle: 1536 states, matching call traces, messages and non-stack RAM,",
        len(STUB),
        "boundary calls covered",
    )


if __name__ == "__main__":
    check()
