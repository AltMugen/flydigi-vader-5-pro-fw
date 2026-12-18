"""Exercise the report readers with sentinel bytes around each output."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware


def check_keyboard(fw):
    cpu = fw.cpu
    for x, y in ((-32768, 32767), (-129, 128), (-128, 127), (-1, 0), (1, 2)):
        state = struct.pack("<6BhhbBH", 0xff, 1, 2, 3, 4, 5, x, y, -8, 9, 0x4321)
        cpu.mem_write(BUFFER, state)
        fw.call(0x0801ffd0, BUFFER)
        fw.call(0x0801fff0, BUFFER)
        cpu.mem_write(PACKET, b"!" * 25)
        assert fw.call(0x08020064, PACKET, 23) == 0
        assert cpu.mem_read(PACKET, 25) == b"!" * 25
        assert fw.call(0x08020064, PACKET, 24) == 24
        prefix = b"\0\xff\x09\x21\x43\x05"
        movement = struct.pack("bb", max(-128, x), min(127, y))
        expected = prefix + movement + state[1:5] + bytes(11) + b"\x80!"
        assert cpu.mem_read(PACKET, 25) == expected
        assert fw.call(0x08020028, 0) == 0
        assert fw.call(0x08020028, PACKET) == 1
        assert cpu.mem_read(PACKET, 14) == b"\x1e" + state[1:]
        assert fw.call(0x08020028, PACKET) == 0
        assert fw.call(0x08020064, PACKET, 24) == 24
        assert cpu.mem_read(PACKET + 23, 1) == b"\0"
    print("Signed mouse saturation, keyboard state and single-use overrides passed")


def check_snapshots(fw):
    data = bytearray(range(148))
    data[128] = 0  # Do not update the legacy report.
    data[54:66] = struct.pack("<6h", -2, -1, 0, 1, 2, -32768)
    fw.cpu.mem_write(BUFFER, bytes(data))
    fw.call(0x08020be4, BUFFER)

    def read(group, length):
        fw.cpu.mem_write(PACKET, b"!" * 32)
        args = [0x08020730, group, 0, 0, PACKET]
        size = PACKET + 31
        assert fw.call(*args, length - 1, size) == 0xff
        assert fw.cpu.mem_read(PACKET, 32) == b"!" * 31 + b"\0"
        assert fw.call(*args, length, size) == 0
        assert fw.cpu.mem_read(size, 1) == bytes([length])
        assert fw.cpu.mem_read(PACKET + length, 31 - length) == b"!" * (31 - length)
        return fw.cpu.mem_read(PACKET, length)

    for i in range(257):
        assert read(0x13, 14) == struct.pack("<H", i) + data[54:66]
        assert read(0x11, 24) == data[82:92] + data[94:106] + bytes([3, i & 255])
    assert read(0x17, 8) == bytes(8)
    assert read(0x14, 8) == bytes(8)
    assert read(0x12, 24) == bytes(24)
    assert read(0x20, 24) == bytes(24)
    assert fw.call(0x08020730, 0x15, 0, 0, PACKET, 26, BUFFER) == 0xfe

    subscribe = 0x08020778
    assert fw.call(subscribe, 0, 1, 1) == 0xfe
    for group in (0x10, 0x11, 0x12, 0x13):
        assert fw.call(subscribe, group, 0, 1) == 0
    assert fw.call(subscribe, 0x14, 1, 1) == 0xff
    assert fw.call(subscribe, 0x14, 0, 0) == 0
    assert fw.call(subscribe, 0x10, 50, 1) == 0
    assert fw.call(subscribe, 0x12, 0, 0) == 0
    assert fw.call(subscribe, 0x14, 2, 1) == 0
    print("Snapshot sizes, 8/16-bit counters, four subscriptions and slot reuse passed")


def check_priority(fw):
    fw.call(0x0801d724)
    fw.stub(0x0801d868, lambda frame: 1, 1)
    sent = []

    def serial_write(port, ptr, n, flags):
        sent.append(bytes(fw.cpu.mem_read(ptr, n)))

    fw.stub(0x080126bc, serial_write, 4)

    def poll(frame):
        fw.cpu.mem_write(BUFFER, frame)
        assert fw.call(0x08030208, 0x20003304, BUFFER, 32) == 0
        assert fw.call(0x0801d394, PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 32) == frame
        fw.cpu.mem_write(PACKET, b"!" * 32)
        return fw.call(0x0801d398, PACKET)

    priority = b"\x5a\xa5\xee" + bytes(29)
    other = priority[:3] + b"x" + bytes(28)
    assert poll(priority) == poll(priority) == 0
    assert poll(b"\x5a\xa5\xef" + bytes(29)) == 0
    assert fw.cpu.mem_read(PACKET, 32) == b"!" * 32
    assert poll(other) == 0
    assert fw.call(0x0801d430, 1) == fw.call(0x0801d43c, 1) == 2
    ordinary = b"\x5a\xa5\xa4" + bytes(29)
    assert poll(ordinary) == 1
    assert fw.cpu.mem_read(PACKET, 32) == ordinary
    assert fw.call(0x0801d398, PACKET) == 0
    for _ in range(3):
        fw.call(0x0801d6bc)
    assert sent == [priority, other]
    print("Companion acknowledgments, repeated responses and ordinary delivery passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    for test in (check_keyboard, check_snapshots, check_priority):
        test(Firmware(elf))
