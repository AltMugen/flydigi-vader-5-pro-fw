"""Exercise the lighting decoder, dock events and display transitions."""
from binascii import crc_hqx
from pathlib import Path
import struct
import sys

from test_command import BUFFER, Firmware

DECODE = 0x080248b8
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
        ([5, 100, 22, 1], 4, fw.cpu.mem_read(0x0803575c, 300)),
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
    assert fw.call(DECODE, BUFFER, 32, 0) == 0


def check_indication(fw):
    notices, displays, colors = [], [], []
    now, ready = 0xfffffff0, False
    link = fw.call(0x08021ab8)
    fw.stub(0x08023ea0, notices.append, 1)
    fw.stub(0x08026510, lambda mode: displays.append(("set", mode)), 1)
    fw.stub(0x08026538, lambda mode: displays.append(("force", mode)), 1)
    fw.stub(0x08026560, lambda mode: 42, 1)
    fw.stub(0x08026598, lambda mode, seq: ready and (mode, seq) == (1, 42), 2)
    fw.stub(0x080268b0, lambda addr, size: colors.append(fw.cpu.mem_read(addr, size)), 2)
    fw.stub(0x08011594, lambda: now, 0)

    for old in range(12):
        for new in range(12):
            fw.call(0x08024420)
            fw.call(0x08024288, *divmod(old, 6))
            notices.clear()
            charging, mode = divmod(new, 6)
            fw.call(0x08024288, charging, mode)
            assert fw.cpu.mem_read(link + 10, 1) == bytes([mode])
            expected = [25 if charging and old < 6 else 24]
            if mode in (1, 5):
                expected.append(5)
            elif mode == 0:
                expected.append(6)
            assert notices == ([] if new == old else expected)

    def step(elapsed=1):
        displays.clear()
        fw.call(0x080245dc, elapsed)
        assert len(displays) == 1
        return displays[0]

    fw.call(0x08024420)
    fw.cpu.mem_write(link, bytes(11))
    notices.clear()
    fw.call(0x08024db4, 1, 1, 0, 0)
    assert step(1999) == ("set", 3)
    assert step() == ("set", 3)
    assert step() == ("set", 4)
    assert notices == [24, 6, 24, 5]

    # A dock frame contains two extra RGB values before the ten controller LEDs.
    frame = bytes(range(36))
    fw.cpu.mem_write(fw.call(0x08025260), frame)
    fw.call(0x08025270)
    fw.call(0x08024e3c, 0)
    step()
    step()
    assert not colors
    step()
    assert colors == [frame[6:]]

    fw.cpu.mem_write(link + 3, b"\x01")
    fw.call(0x08024db4, 1, 0, 0, 1)
    assert step() == ("set", 0)
    assert notices[-2:] == [25, 5]
    fw.call(0x08024db4, 0, 0, 0, 0)
    assert step() == ("set", 2)
    fw.call(0x0802457c, 2)
    fw.call(0x08024550, 4)
    assert step() == ("force", 4)
    assert colors[-1] == frame[6:] and colors[-2] == bytes.fromhex("ff0000") * 10
    fw.call(0x0802456c)
    fw.call(0x08024520, 1)
    assert step() == ("set", 5)
    fw.call(0x08024534, 1)
    assert step() == ("force", 0)
    fw.call(0x08024534, 0)
    fw.call(0x08024520, 0)

    # Start the timer only after the transition is visible, across tick wrap.
    fw.call(0x080244d0)
    assert fw.call(0x08024504)
    assert step() == ("force", 1)
    now += 10
    ready = True
    assert step() == ("force", 1)
    now += 1599
    assert step() == ("force", 1)
    now += 1
    assert step() == ("set", 2)
    assert not fw.call(0x08024504)


if __name__ == "__main__":
    fw = Firmware(Path(sys.argv[1]).read_bytes())
    check_modes(fw)
    check_rejections(fw)
    check_indication(fw)
    print("Lighting presets, invalid records, dock events and display transitions passed")
