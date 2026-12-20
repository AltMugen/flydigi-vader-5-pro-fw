"""Run service commands in the MCU emulator with radio and motor outputs stubbed."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware
from elf import field, sym

INVALID = 0xfd
UNKNOWN = 0xfe


def inject(fw, group, operation, payload=b"", capacity=0):
    fw.cpu.mem_write(BUFFER, payload)
    fw.cpu.mem_write(PACKET, b"!" * 64)
    result = fw.call(sym("inject"), group, operation, BUFFER, len(payload),
                     PACKET, capacity, PACKET + 63)
    reply = fw.cpu.mem_read(PACKET, 64)
    size = reply[-1]
    assert size <= capacity and reply[size:63] == b"!" * (63 - size)
    return result, reply[:size]


def check_commands(fw):
    events, commands, pulses = [], [], []
    fw.stub(sym("output_command"), lambda cmd, ptr, n: commands.append((cmd, fw.cpu.mem_read(ptr, n))), 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("request_pulse"), lambda *words: pulses.append(struct.pack("<3I", *words)), 3)
    assert fw.call(sym("inject"), 8, 1, BUFFER, 2, PACKET, 0, 0) == INVALID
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
                    assert result == 0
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
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("cache_active"), lambda: 0, 0)
    assert inject(fw, 4, 1, capacity=3) == (0xff, b"")
    assert inject(fw, 4, 0)[0] == UNKNOWN

    def version(out):
        fw.cpu.mem_write(out, struct.pack("<BBxxI", 3, 7, BUFFER))

    fw.stub(sym("mapping_info"), version, 1)
    for size in range(12):
        expected = b"\3\7build"[:size] if size >= 2 else b""
        assert inject(fw, 4, 2, b"build\0", size) == (0, expected)

    frame = bytes([0xff, 2, 4, 5, 6, 1, 0x80, 127, 3, 0x34, 0x12])
    assert inject(fw, 4, 3, frame[:-1])[0] == INVALID
    assert not fw.call(sym("take_keyboard"), BUFFER)
    for wheel in (b"", b"\xf8"):
        assert inject(fw, 4, 3, frame + wheel, 1) == (0, b"\x1e")
        assert fw.call(sym("take_keyboard"), BUFFER) == 1
        state = struct.unpack("<6BhhbBH", fw.cpu.mem_read(BUFFER, 14))
        assert state == (30, 2, 4, 5, 6, 1, -128, 127, -8 if wheel else 0, 3, 0x1234)
        assert not fw.call(sym("take_keyboard"), BUFFER)
    print("Mapping version bounds and one-shot keyboard and mouse reports passed")


def check_lighting(fw):
    now = 0xffffff00
    forced = []
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("force_display"), forced.append, 1)
    fw.stub(sym("start_display"), lambda mode: 42, 1)
    fw.call(sym("indication_init"))
    assert fw.call(sym("transition_busy")) == 0
    fw.call(sym("indicate_after"), 0)
    duration = sym("indication.c:status") + field("Indication.transition.duration")
    assert fw.cpu.mem_read(duration, 2) == b"\1\0"
    fw.call(sym("indicate_now"))
    assert fw.call(sym("transition_busy")) == 1
    now = (now + 3999) & 0xffffffff
    assert fw.call(sym("transition_busy")) == 1
    now += 1
    assert fw.call(sym("transition_busy")) == 0
    fw.call(sym("mute_output"), 1)
    fw.call(sym("mute_output"), 0)
    assert forced == [0]
    for i, rgb in enumerate((0, 0x00ff00, 0xff0000, 0x0000ff, 0xffffff, 0)):
        fw.call(sym("test_color"), i)
        colors = sym("indication.c:status") + field("Indication.test")
        assert fw.cpu.mem_read(colors, 31) == b"\1" + rgb.to_bytes(3, "big") * 10
    print("Lighting deadlines across tick rollover, mute and ten-LED factory colors passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_commands, check_mapping, check_lighting):
        check(Firmware(image))
