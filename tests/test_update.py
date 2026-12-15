"""Exercise both OTA slots in memory with the linked block and image CRC routines."""

from itertools import product
from struct import pack, pack_into

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

from match import TARGET, package
from tc32 import IO, RAM, Routine, firmware, initial_ram, offset, symbols, u

SLOT = 65536
SECTOR = 4096
BEGIN = pack("<H", 0xFF01)
END = pack("<H", 0xFF02) + bytes(4)
MARKER = b"KNLT"


def block(index, payload):
    data = pack("<H", index) + payload.ljust(16, b"\xff")
    assert len(data) == 18
    crc = 0xFFFF
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    return data + pack("<H", crc)


STUBS = {symbols[name] for name in (
    "__umodsi3", "__udivsi3", "flash_erase_sector", "flash_page_program",
    "flash_read_data", "reply_and_restart",
)}


class Update(Routine):
    def __init__(self):
        super().__init__(firmware(), symbols["update_request"])
        self.c.mem_map(IO, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def reset(self, base, failure=None):
        self.base = base
        self.old = SLOT - base
        self.failure = failure
        self.restarts = []
        self.flash = bytearray(2 * SLOT)
        self.flash[self.old + 8:self.old + 12] = MARKER
        self.ram = initial_ram()
        pack_into("<I", self.ram, offset("image_slot"), base)

    def code(self, c, pc, n, arg):
        if pc not in STUBS:
            return super().code(c, pc, n, arg)
        a, b, ptr = (c.reg_read(UC_ARM_REG_R0 + i) for i in range(3))
        if pc in (symbols["__umodsi3"], symbols["__udivsi3"]):
            assert b == 20
            result = a % b if pc == symbols["__umodsi3"] else a // b
            c.reg_write(UC_ARM_REG_R0, result)
        elif pc == symbols["flash_erase_sector"]:
            assert a % SECTOR == 0 and self.base <= a < self.base + SLOT
            self.flash[a:a + SECTOR] = b"\xff" * SECTOR
        elif pc == symbols["flash_page_program"]:
            if a == self.old + 8:
                assert b == 4 and not self.failure
                assert symbols["check_image_crc"] in self.visited
            else:
                assert self.base <= a < self.base + SLOT and b == 16
            self.flash[a:a + b] = c.mem_read(ptr, b)
        elif pc == symbols["flash_read_data"]:
            assert 0 <= a < a + b <= len(self.flash)
            data = self.flash[a:a + b]
            if self.failure == "header" and a == self.base and b == 16:
                data[0] ^= 1
            c.mem_write(ptr, bytes(data))
        elif pc == symbols["reply_and_restart"]:
            self.restarts.append(a)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def request(self, data, expect=0):
        # The length can exceed the report capacity in a malformed request.
        msg = pack("<BBH", 5, 2, len(data)) + data[:60]
        self.ram[0x600:0x640] = msg.ljust(64, b"\0")
        _, state = self.call(bytes(self.ram), RAM + 0x600, limit=200000)
        self.ram[:len(state)] = state
        assert self.result == expect, (self.result, expect, self.failure)


def check():
    vm = Update()
    cases = [(32, None), (256, None), (SECTOR, None), (32, "header"), (256, "crc")]
    for base, (size, failure) in product((0, SLOT), cases):
        vm.reset(base, failure)
        raw = bytearray(size)
        raw[8:12] = MARKER
        pack_into("<I", raw, 24, size)
        image = bytearray(package(raw))
        if failure == "crc":
            image[-1] ^= 1
        vm.request(BEGIN)
        blocks = [block(i // 16, image[i:i + 16]) for i in range(0, len(image), 16)]
        for i in range(0, len(blocks), 3):
            vm.request(b"".join(blocks[i:i + 3]))
        assert vm.flash[base:base + 16] == b"\xff" * 16
        assert vm.flash[base + 16:base + len(image)] == image[16:]
        vm.request(END, {None: 0, "header": 4, "crc": 7}[failure])
        assert vm.flash[vm.old + 8:vm.old + 12] == (MARKER if failure else bytes(4))
        assert vm.restarts == ([] if failure else [0])
        if failure:
            assert vm.flash[base:base + SECTOR] == b"\xff" * SECTOR
        else:
            assert vm.flash[base:base + len(image)] == image

    first = block(0, bytes(16))
    for invalid, error in ((bytes(3), 9), (bytes(80), 9), (first[:-1] + bytes([first[-1] ^ 1]), 3),
                           (block(2, bytes(16)), 1)):
        vm.reset(SLOT)
        vm.request(BEGIN)
        vm.request(invalid, error)
        vm.request(first, error)
        vm.request(BEGIN)
        vm.request(first)
        vm.request(END, 10)
        assert vm.flash[8:12] == MARKER and not vm.restarts
    print(f"{TARGET} OTA: both slots, sector boundaries, header readback, CRC and transfer errors passed")


if __name__ == "__main__":
    check()
