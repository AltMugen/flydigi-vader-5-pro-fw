"""Exercise the lighting decoder, dock events and display transitions."""
from binascii import crc_hqx
from pathlib import Path
import struct
import sys

from test_command import BUFFER, SRAM, Firmware
from elf import field, sym

DECODE = sym("decode_lighting")
OUT = BUFFER + 128
SENTINEL = b"!" * 321


def preset(body):
    header = struct.pack("<4sHI", b"LGHT", 2, len(body))
    return header + struct.pack("<H", sum(header)) + body + struct.pack("<H", sum(body))


def stored(data):
    return struct.pack("<HH", len(data) + 4, crc_hqx(data, 0xffff)) + data


def decode(fw, data, valid=True):
    fw.cpu.mem_write(BUFFER, data)
    fw.cpu.mem_write(OUT, SENTINEL)
    assert fw.call(DECODE, BUFFER, len(data), OUT, limit=100000) == valid
    animation = fw.cpu.mem_read(OUT, len(SENTINEL))
    assert animation[-1] == SENTINEL[-1]
    if not valid:
        assert animation == SENTINEL
    return animation[:-1]


def frames(colors):
    return b"".join(bytes.fromhex(color) * 10 for color in colors.split())


def check_modes(fw):
    rainbow = bytes.fromhex("ff0000 ff6000 ffc000 a0ff00 00ff00 00ffa0 00c0ff 0040ff 6000ff e000ff")
    pulse = frames("000000 031010 51271f 0b3030 a34e3f 135051 a34e3f 0b3030 51271f 031010")
    fade = frames("c4193b a6234d 882d61 6a3873 4c4286 2e4d9a 4c4286 6a3873 882d61 a6234d")
    cases = [
        ([0, 0], 10, bytes(300)),
        ([1, 210, 24, 3, 83, 1], 10, bytes([174, 19, 2]) * 100),
        ([2, 80, 33, 2, 255, 123, 99, 24, 100, 102, 1], 7, pulse),
        ([3, 77, 0, 2, 255, 33, 77, 60, 100, 200, 0], 10, fade),
        ([4, 100, 26, 0], 8, b"".join(rainbow[i:] + rainbow[:i] for i in range(0, 30, 3))),
        ([5, 100, 22, 1], 4, fw.cpu.mem_read(sym("gradient"), 300)),
    ]
    for body, interval, pixels in cases:
        raw = preset(bytes(body))
        gradient = body[0] == 5
        header = bytes([0, 3, 0, 0, 9, interval, 20 if gradient else 100, 10, gradient, 0])
        mask = bytes([255 if gradient else 0]) * 10
        for data in (raw, stored(raw)):
            assert decode(fw, data) == header + mask + pixels


def check_rejections(fw):
    raw = preset(bytes([4, 50, 100, 0]))
    for data in (raw, stored(raw)):
        for i in range(len(data)):
            decode(fw, data[:i], False)
            decode(fw, data[:i] + bytes([data[i] ^ 1]) + data[i + 1:], False)
    for body in ([6, 0], [1, 1], [2, 50, 100, 0, 0], [3, 30, 60, 9] + [0] * 28):
        decode(fw, preset(bytes(body)), False)
    assert fw.call(DECODE, 0, 32, OUT) == 0

    # A solid colour cut short is refused before its brightness is read: the
    # record ends on the last mapped byte, and a read past it stops the emulator.
    short = preset(bytes([1]))
    end = SRAM + 0x20000
    fw.cpu.mem_write(end - len(short), short)
    assert fw.call(DECODE, end - len(short), len(short), OUT) == 0
    assert fw.call(DECODE, BUFFER, 32, 0) == 0


def check_indication(fw):
    notices, displays, colors = [], [], []
    now, ready = 0xfffffff0, False
    link = fw.call(sym("device_status"))
    fw.stub(sym("send_indication"), notices.append, 1)
    fw.stub(sym("set_display"), lambda mode: displays.append(("set", mode)), 1)
    fw.stub(sym("force_display"), lambda mode: displays.append(("force", mode)), 1)
    fw.stub(sym("start_display"), lambda mode: 42, 1)
    fw.stub(sym("display_ready"), lambda mode, seq: ready and (mode, seq) == (1, 42), 2)
    fw.stub(sym("send_colors"), lambda addr, size: colors.append(fw.cpu.mem_read(addr, size)), 2)
    fw.stub(sym("ticks"), lambda: now, 0)

    # The dock's events reach the lights through these two functions.
    dock_events = []

    def next_dock_event(kind, data, capacity, length):
        if not dock_events:
            return 0
        event, payload = dock_events.pop(0)
        payload = payload[:capacity]
        fw.cpu.mem_write(kind, bytes([event]))
        fw.cpu.mem_write(data, payload)
        fw.cpu.mem_write(length, bytes([len(payload)]))
        return 1

    fw.stub(sym("dock_active"), lambda: len(dock_events) != 0, 0)
    fw.stub(sym("next_dock_event"), next_dock_event, 4)

    for old in range(12):
        for new in range(12):
            fw.call(sym("indication_init"))
            fw.call(sym("set_indication"), *divmod(old, 6))
            notices.clear()
            charging, mode = divmod(new, 6)
            fw.call(sym("set_indication"), charging, mode)
            assert fw.cpu.mem_read(link + field("DeviceStatus.extra"), 1) == bytes([mode])
            expected = [25 if charging and old < 6 else 24]
            if mode in (1, 5):
                expected.append(5)
            elif mode == 0:
                expected.append(6)
            assert notices == ([] if new == old else expected)

    def step(elapsed=1):
        displays.clear()
        fw.call(sym("indication_update"), elapsed)
        assert len(displays) == 1
        return displays[0]

    fw.call(sym("indication_init"))
    fw.cpu.mem_write(link, bytes(field("DeviceStatus")))
    notices.clear()
    dock_events.append((2, bytes([1, 1, 0, 0])))
    assert step(1999) == ("set", 3)
    assert step() == ("set", 3)
    assert step() == ("set", 4)
    assert notices == [24, 6, 24, 5]

    # A dock frame contains two extra RGB values before the ten controller LEDs.
    frame = bytes(range(36))
    dock_events.append((1, frame))
    step()
    step()
    assert not colors
    step()
    assert colors == [frame[6:]]

    fw.cpu.mem_write(link + field("DeviceStatus.active"), b"\x01")
    dock_events.append((2, bytes([1, 0, 0, 1])))
    assert step() == ("set", 0)
    assert notices[-2:] == [25, 5]
    dock_events.append((2, bytes(4)))
    assert step() == ("set", 2)
    fw.call(sym("test_color"), 2)
    fw.call(sym("override_indication"), 4)
    assert step() == ("force", 4)
    assert colors[-1] == frame[6:] and colors[-2] == bytes.fromhex("ff0000") * 10
    fw.call(sym("clear_indication"))
    fw.call(sym("indicate_calibration"), 1)
    assert step() == ("set", 5)
    fw.call(sym("mute_output"), 1)
    assert step() == ("force", 0)
    fw.call(sym("mute_output"), 0)
    fw.call(sym("indicate_calibration"), 0)

    # Start the timer only after the transition is visible, across tick wrap.
    fw.call(sym("indicate_now"))
    assert fw.call(sym("transition_busy"))
    assert step() == ("force", 1)
    now += 10
    ready = True
    assert step() == ("force", 1)
    now += 1599
    assert step() == ("force", 1)
    now += 1
    assert step() == ("set", 2)
    assert not fw.call(sym("transition_busy"))


if __name__ == "__main__":
    fw = Firmware(Path(sys.argv[1]).read_bytes())
    check_modes(fw)
    check_rejections(fw)
    check_indication(fw)
    print("Lighting presets, invalid records, dock events and display transitions passed")
