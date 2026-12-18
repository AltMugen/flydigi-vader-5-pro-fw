"""Decode bare LGHT presets and stored profiles into ten frames of ten RGB LEDs."""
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


if __name__ == "__main__":
    fw = Firmware(Path(sys.argv[1]).read_bytes())
    check_modes(fw)
    check_rejections(fw)
    print("Lighting presets, stored profiles and invalid records passed")
