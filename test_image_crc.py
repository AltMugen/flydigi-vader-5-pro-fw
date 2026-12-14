"""Run the stock and reconstructed CRC routines on a virtual read-only image.
Only the flash read callback is intercepted. The CRC loop and table are from each image.
"""

import struct
import zlib

from test_selector import END, Routine, images

# test_selector sets up the local audit_lib path for Unicorn.
# isort: split
from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_SP,
)


class ImageCheck(Routine):
    def code(self, c, pc, n, arg):
        if pc != 0x2760:
            super().code(c, pc, n, arg)
            return
        off = c.reg_read(UC_ARM_REG_R0) - self.base
        size = c.reg_read(UC_ARM_REG_R1)
        dest = c.reg_read(UC_ARM_REG_R2)
        assert 0 <= off and 0 < size <= 256 and off + size <= len(self.data)
        assert 0x843C00 <= dest and dest + size <= 0x844000
        self.reads.append((off, size))
        c.mem_write(dest, self.data[off : off + size])
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def check(self, data, base, seed):
        self.base = base
        self.data = data
        self.visited = set()
        self.stores = []
        self.reads = []
        c = self.c
        c.mem_write(0x840000, bytes(0x4000))
        c.mem_write(0x842B10, struct.pack("<I", 0x2761))
        c.reg_write(UC_ARM_REG_SP, 0x844000)
        c.reg_write(UC_ARM_REG_LR, END | 1)
        c.reg_write(UC_ARM_REG_R0, seed)
        c.reg_write(UC_ARM_REG_R1, base)
        c.emu_start(self.start | 1, END, count=2000000)
        assert c.reg_read(UC_ARM_REG_SP) == 0x844000 and c.reg_read(UC_ARM_REG_PC) == END
        assert 0x5D88 in self.visited
        crc = struct.unpack("<I", c.mem_read(0x842D88, 4))[0]
        return c.reg_read(UC_ARM_REG_R0), crc, self.reads


def check():
    stock, rebuilt = images()
    a, b = [ImageCheck(raw, 0x5DA8) for raw in (stock, rebuilt)]

    def compare(data, base, seed):
        x = a.check(data, base, seed)
        y = b.check(data, base, seed)
        assert x == y
        result, crc, reads = x
        expected = zlib.crc32(data[:-4], (seed or 0xFFFFFFFF) ^ 0xFFFFFFFF) ^ 0xFFFFFFFF
        assert crc == expected, (hex(crc), hex(expected))
        bad = int(expected != int.from_bytes(data[-4:], "little"))
        assert result == bad and reads[-1] == (len(data) - 4, 4)
        return result, crc, len(reads)

    n = 0
    for length in (36, 252, 260, 272, 516, 1020):
        for seed in (0, 0xFFFFFFFF, 0x12345678):
            msg = bytearray(stock[: length - 4])
            struct.pack_into("<I", msg, 24, length)
            msg.extend(
                struct.pack("<I", zlib.crc32(msg, (seed or 0xFFFFFFFF) ^ 0xFFFFFFFF) ^ 0xFFFFFFFF)
            )
            assert compare(bytes(msg), 0, seed)[0] == 0
            msg[30] ^= 1
            assert compare(bytes(msg), 0x10000, seed)[0] == 1
            n += 2
    result, crc, count = compare(stock, 0x10000, 0xFFFFFFFF)
    assert result == 0
    print(f"CRC: {n} fixtures + factory {len(stock)} bytes, {count} reads, CRC 0x{crc:08x}")
    bad = bytearray(stock)
    bad[0x4A74] ^= 1
    assert compare(bytes(bad), 0, 0xFFFFFFFF)[0] == 1
    print("CRC: factory copy with one changed bit rejected by both emulated routines")


if __name__ == "__main__":
    check()
