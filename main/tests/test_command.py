"""Execute the rebuilt command parser and reply formatter without hardware."""
from binascii import crc_hqx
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

    def stub(self, entry, function, nargs):
        def handler(cpu, address, size, data):
            args = [cpu.reg_read(UC_ARM_REG_R0 + i) for i in range(min(4, nargs))]
            if nargs > 4:
                sp = cpu.reg_read(UC_ARM_REG_SP)
                args.extend(struct.unpack(f"<{nargs - 4}I", cpu.mem_read(sp, 4 * (nargs - 4))))
            result = function(*args)
            if result is not None:
                cpu.reg_write(UC_ARM_REG_R0, result & 0xffffffff)
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        return self.cpu.hook_add(uc.UC_HOOK_CODE, handler, begin=entry, end=entry)

    def call(self, entry, *args, limit=3000):
        cpu = self.cpu
        for i, value in enumerate(args[:4]):
            cpu.reg_write(UC_ARM_REG_R0 + i, value)
        for i, value in enumerate(args[4:]):
            cpu.mem_write(STACK + 4 * i, struct.pack("<I", value))
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        cpu.emu_start(entry | 1, END, count=limit)
        assert cpu.reg_read(UC_ARM_REG_PC) == END
        assert cpu.reg_read(UC_ARM_REG_SP) == STACK
        return cpu.reg_read(UC_ARM_REG_R0)


def exchange(fw, command, data=b""):
    request = bytes([0x5a, 0xa5, command, len(data) + 2]) + data
    assert len(request) <= 31
    request = request.ljust(31, b"\0") + bytes([sum(request[2:]) & 255])
    fw.cpu.mem_write(BUFFER, request)
    fw.cpu.mem_write(PACKET, b"!" * 33)
    assert fw.call(0x0801de70, BUFFER, PACKET, limit=500000) == 32
    reply = fw.cpu.mem_read(PACKET, 33)
    assert reply[:3] == request[:3] and reply[32] == ord("!")
    assert reply[31] == sum(reply[2:31]) & 255
    return reply[3:31]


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


def check_profiles(fw):
    def fetch(entry, *args):
        fw.cpu.mem_write(BUFFER, b"\xff\xff")
        addr = fw.call(entry, *args, BUFFER)
        size, = struct.unpack("<H", fw.cpu.mem_read(BUFFER, 2))
        assert addr and size < 256
        assert fw.call(entry, *args, 0) == addr
        return fw.cpu.mem_read(addr, size)

    def unwrap(block):
        size, crc = struct.unpack_from("<HH", block)
        assert size == len(block) and crc == crc_hqx(block[4:], 0xffff)
        return block[4:]

    mapping = unwrap(fetch(0x08023d1c))
    assert struct.unpack_from("<4sIIHH", mapping) == (b"XMUL", 8, 1, 300, 400)
    assert mapping[-2:] == b"\xff\x00"
    for model in (0, 0x90, 0x91, 0xff):
        block = fetch(0x08023d2c, model)
        if model not in (0x90, 0x91):
            block = unwrap(block)
        magic, version, size, checksum = struct.unpack_from("<4sHIH", block)
        assert (magic, version, size) == (b"LGHT", 2, len(block) - 14)
        assert sum(block[:10]) == checksum
        assert sum(block[12:-2]) == int.from_bytes(block[-2:], "little")
    cfg = fetch(0x08023d48)
    assert len(cfg) == 80 and cfg[3] == 15 and cfg[39] == 1
    assert struct.unpack_from("<HB", cfg, 41) == (1000, 10)
    assert fetch(0x08023d58) == b"\x01"
    assert fetch(0x08023d68) == b"\x00"
    assert len(fetch(0x08023d78)) == 32
    print("Factory profile and lighting checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_requests(firmware)
    check_replies(firmware)
    check_profiles(firmware)
