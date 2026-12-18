"""Run service commands in the MCU emulator with radio and motor outputs stubbed."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware

INVALID = 0xfd
UNKNOWN = 0xfe


def inject(fw, group, operation, payload=b"", capacity=0):
    fw.cpu.mem_write(BUFFER, payload)
    fw.cpu.mem_write(PACKET, b"!" * 64)
    result = fw.call(0x0801ff80, group, operation, BUFFER, len(payload),
                     PACKET, capacity, PACKET + 63)
    reply = fw.cpu.mem_read(PACKET, 64)
    size = reply[-1]
    assert size <= capacity and reply[size:63] == b"!" * (63 - size)
    return result, reply[:size]


def check_commands(fw):
    events, commands, pulses = [], [], []
    fw.stub(0x08023e04, lambda *args: events.append(args), 3)
    fw.stub(0x08023e68, lambda cmd, ptr, n: commands.append((cmd, fw.cpu.mem_read(ptr, n))) or 0, 3)
    fw.stub(0x08020b40, lambda: None, 0)
    fw.stub(0x0801a2d0, lambda *words: pulses.append(struct.pack("<3I", *words)), 3)
    assert fw.call(0x0801ff80, 8, 1, BUFFER, 2, PACKET, 0, 0) == INVALID
    assert inject(fw, 0xff, 1)[0] == UNKNOWN

    ranges = {1: (1, 2), 5: (0, 0), 6: (0, 1), 7: (0, 1), 8: (0, 1), 11: (0, 0),
              12: (0, 1), 13: (0, 5), 14: (0, 4), 15: (0, 1), 16: (0, 1), 17: (0, 0)}
    for op in range(19):
        for value in range(8):
            for detail in (0, 1):
                result, _ = inject(fw, 8, op, bytes([value, detail]))
                if op not in ranges:
                    assert result == UNKNOWN
                elif detail or not ranges[op][0] <= value <= ranges[op][1]:
                    assert result == INVALID
                else:
                    assert result == 0 and events.pop() == (op, value, detail)
                assert not events

    for cmd in (0x31, 0x3f):
        payload = bytes([cmd, 2, 9, 7])
        assert inject(fw, 8, 0x80, b"\x00", 1) == (0, b"\0")
        assert inject(fw, 8, 0x81, payload)[0] == INVALID
        assert inject(fw, 8, 0x80, b"\xff", 1) == (0, b"\1")
        assert inject(fw, 8, 0x81, payload[:-1])[0] == INVALID
        assert not commands
        assert inject(fw, 8, 0x81, payload)[0] == 0
        assert commands.pop() == (cmd, b"\x09\x07")

    pulse = struct.pack("<3B2HB", 1, 23, 45, 512, 321, 254)
    assert inject(fw, 7, 2, pulse[:-1])[0] == INVALID
    assert inject(fw, 7, 2, b"\2" + pulse[1:])[0] == INVALID
    assert not pulses
    assert inject(fw, 7, 2, pulse)[0] == 0
    assert struct.unpack_from("<3Bx2HB", pulses.pop()) == (1, 23, 45, 512, 321, 254)
    print("Service event ranges, dry-run commands and pulse layout passed")


def check_mapping(fw):
    fw.stub(0x08020b40, lambda: None, 0)
    fw.stub(0x08021a24, lambda: 0, 0)
    assert inject(fw, 4, 1, capacity=3) == (0xff, b"")
    assert inject(fw, 4, 0)[0] == UNKNOWN

    def version(out):
        fw.cpu.mem_write(out, struct.pack("<BBxxI", 3, 7, BUFFER))

    fw.stub(0x08018624, version, 1)
    for size in range(12):
        expected = b"\3\7build"[:size] if size >= 2 else b""
        assert inject(fw, 4, 2, b"build\0", size) == (0, expected)

    frame = bytes([0xff, 2, 4, 5, 6, 1, 0x80, 127, 3, 0x34, 0x12])
    assert inject(fw, 4, 3, frame[:-1])[0] == INVALID
    assert not fw.call(0x08020028, BUFFER)
    for wheel in (b"", b"\xf8"):
        assert inject(fw, 4, 3, frame + wheel, 1) == (0, b"\x1e")
        assert fw.call(0x08020028, BUFFER) == 1
        state = struct.unpack("<6BhhbBH", fw.cpu.mem_read(BUFFER, 14))
        assert state == (30, 2, 4, 5, 6, 1, -128, 127, -8 if wheel else 0, 3, 0x1234)
        assert not fw.call(0x08020028, BUFFER)
    print("Mapping version bounds and one-shot keyboard and mouse reports passed")


def check_lighting(fw):
    now = 0xffffff00
    forced = []
    fw.stub(0x08011594, lambda: now, 0)
    fw.stub(0x08026538, forced.append, 1)
    fw.stub(0x08026560, lambda mode: 42, 1)
    fw.call(0x08024420)
    assert fw.call(0x08024504) == 0
    fw.call(0x080244a0, 0)
    assert fw.cpu.mem_read(0x200073b8 + 90, 2) == b"\1\0"
    fw.call(0x080244d0)
    assert fw.call(0x08024504) == 1
    now = (now + 3999) & 0xffffffff
    assert fw.call(0x08024504) == 1
    now += 1
    assert fw.call(0x08024504) == 0
    fw.call(0x08024534, 2)
    fw.call(0x08024534, 0)
    assert forced == [0]
    for i, rgb in enumerate((0, 0x00ff00, 0xff0000, 0x0000ff, 0xffffff, 0)):
        fw.call(0x0802457c, i)
        assert fw.cpu.mem_read(0x200073b8 + 44, 31) == b"\1" + rgb.to_bytes(3, "big") * 10
    print("Lighting deadlines across tick rollover, mute and ten-LED factory colors passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_commands, check_mapping, check_lighting):
        check(Firmware(image))
