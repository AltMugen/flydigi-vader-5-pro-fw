"""Run the linked CRC routine against zlib with a virtual flash read callback."""

import struct
import zlib

from tc32 import Routine, firmware, initial_ram, symbols

from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
)


INITIAL = bytes(initial_ram())


class ImageCheck(Routine):
    def code(self, c, pc, n, arg):
        if pc != symbols["flash_read_data"]:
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
        self.reads = []
        self.call(INITIAL, seed, base, limit=2000000)
        return self.result, self.reads


def check():
    image = firmware()
    vm = ImageCheck(image, symbols["check_image_crc"])

    def compare(data, base, seed):
        result, reads = vm.check(data, base, seed)
        expected = zlib.crc32(data[:-4], (seed or 0xFFFFFFFF) ^ 0xFFFFFFFF) ^ 0xFFFFFFFF
        bad = int(expected != int.from_bytes(data[-4:], "little"))
        assert result == bad
        length = len(data) - 4
        pages = [(i, min(256, length - i)) for i in range(0, length, 256)]
        assert reads == [(24, 4), *pages, (length, 4)]
        return result, expected, len(reads)

    for size in (0, 1, 3, 65537, 0xFFFFFFFF):
        invalid = bytearray(image[:32])
        struct.pack_into("<I", invalid, 24, size)
        assert vm.check(bytes(invalid), 0, 0) == (1, [(24, 4)])

    n = 0
    for length in (36, 252, 256, 257, 260, 272, 516, 1020):
        for seed in (0, 0xFFFFFFFF, 0x12345678):
            msg = bytearray(image[: length - 4])
            struct.pack_into("<I", msg, 24, length)
            msg.extend(
                struct.pack("<I", zlib.crc32(msg, (seed or 0xFFFFFFFF) ^ 0xFFFFFFFF) ^ 0xFFFFFFFF)
            )
            assert compare(bytes(msg), 0, seed)[0] == 0
            msg[30] ^= 1
            assert compare(bytes(msg), 0x10000, seed)[0] == 1
            n += 2
    result, crc, count = compare(image, 0x10000, 0xFFFFFFFF)
    assert result == 0
    print(f"CRC: {n} fixtures + firmware {len(image)} bytes, {count} reads, CRC 0x{crc:08x}")
    bad = bytearray(image)
    bad[len(image) // 2] ^= 1
    assert compare(bytes(bad), 0, 0xFFFFFFFF)[0] == 1
    print("CRC: firmware copy with one changed bit rejected")


if __name__ == "__main__":
    check()
