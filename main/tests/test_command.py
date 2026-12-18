"""Execute the rebuilt command parser and reply formatter without hardware."""
import random
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

from compare import SRAM, sections

END = 0x08000400
PACKET = SRAM + 0x10000
BUFFER = PACKET + 64
STACK = SRAM + 0x1f000


class Firmware:
    def __init__(self, elf):
        cpu = self.cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
        cpu.mem_map(0x08000000, 0x40000, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
        cpu.mem_map(SRAM, 0x20000)
        for _, address, data in sections(elf):
            cpu.mem_write(address, data)

    def call(self, entry, *args):
        cpu = self.cpu
        for i, value in enumerate(args[:4]):
            cpu.reg_write(UC_ARM_REG_R0 + i, value)
        for i, value in enumerate(args[4:]):
            cpu.mem_write(STACK + 4 * i, struct.pack("<I", value))
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        cpu.emu_start(entry | 1, END, count=3000)
        assert cpu.reg_read(UC_ARM_REG_PC) == END
        assert cpu.reg_read(UC_ARM_REG_SP) == STACK
        return cpu.reg_read(UC_ARM_REG_R0)


def check_requests(fw):
    rng = random.Random(7228)
    sentinel = b"\xcc" * 8
    for size in range(256):
        frame = bytearray([0x5a, 0xa5, rng.randrange(256), size]) + rng.randbytes(27)
        frame.append(sum(frame[2:]) & 255)
        for corrupt in (None, 0, 1, 31):
            packet = frame.copy()
            if corrupt is not None:
                packet[corrupt] ^= 1
            fw.cpu.mem_write(PACKET, bytes(packet))
            fw.cpu.mem_write(BUFFER, sentinel)
            result = fw.call(0x0801dd84, PACKET, BUFFER, BUFFER + 4, BUFFER + 1)
            assert fw.cpu.mem_read(PACKET, 32) == packet
            outputs = fw.cpu.mem_read(BUFFER, 8)
            if corrupt is None and 2 <= size <= 29:
                assert result == 0
                assert outputs == struct.pack("<BBHI", packet[2], size - 2, 0xcccc, PACKET + 4)
            else:
                assert result == 0xffffffff and outputs == sentinel
    print("1,024 request cases passed")


def check_replies(fw):
    payload = bytes(range(1, 256))
    fw.cpu.mem_write(BUFFER, payload)
    for size in range(256):
        for status in (0, 1, 255):
            reply = bytearray(32)
            reply[:3] = b"\x5a\xa5\xa1"
            if status:
                reply[5] = status
            else:
                reply[3] = 1
                n = min(size, 26)
                reply[5:5+n] = payload[:n]
            reply[31] = sum(reply[2:31]) & 255
            fw.cpu.mem_write(PACKET, b"\xff" * 33)
            fw.call(0x0801dde0, 0xa1, status, BUFFER, size, PACKET)
            assert fw.cpu.mem_read(PACKET, 33) == reply + b"\xff"
    print("768 reply cases passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_requests(firmware)
    check_replies(firmware)
