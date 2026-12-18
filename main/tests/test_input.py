"""Run the controller's input scan and SRAM filters with synthetic samples."""
import random
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

INPUTS = BUFFER + 256


def check_debounce(fw):
    assert fw.call(0x08017500, 0, 0) == 255
    for first in (0, 1):
        fw.call(0x080174f4, BUFFER)
        level = 255
        for pressed, count in ((first, 7), (1 - first, 2), (first, 12), (1 - first, 9)):
            for n in range(1, count + 1):
                if n == 8:
                    level = pressed
                assert fw.call(0x08017500, BUFFER, pressed) == level
    print("Eight-scan debounce, bounce cancellation and initial unknown state passed")


def check_scan(fw):
    axes = struct.pack("<6H", 1024, 2000, 1234, 4095, 1, 90)
    pins = [0, 0, 0, 1]
    fw.stub(0x08012248, lambda dest: fw.cpu.mem_write(dest, axes), 1)
    fw.stub(0x08012294, lambda dest: fw.cpu.mem_write(dest, struct.pack("<4I", *pins)), 1)
    fw.stub(0x080122bc, lambda: 3, 0)
    fw.call(0x080179f0)
    buttons = b"\x11\x42\x80\x00"
    fw.cpu.mem_write(INPUTS, buttons)
    fw.cpu.mem_write(INPUTS + 8, b"\x01")
    for missed in range(7):
        if missed:
            fw.cpu.mem_write(INPUTS, bytes(9))
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 76, 4) == (buttons if missed <= 5 else bytes(4))
        assert fw.cpu.mem_read(INPUTS + 80, 1) == b"\x01"
        assert fw.cpu.mem_read(INPUTS + 37, 1) == b"\x07"
        assert fw.cpu.mem_read(INPUTS + 40, 12) == axes

    pins[0] = 1
    for n in range(1, 10):
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 79, 1)[0] == (8 if n >= 8 else 0)

    values = bytes(range(1, 23))
    fw.cpu.mem_write(BUFFER, values)
    for flags in range(32):
        fw.cpu.mem_write(INPUTS, bytes(148))
        fw.call(0x080179f0)
        fw.call(0x08017964, flags, BUFFER, len(values))
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 76, 4) == (values[:4] if flags & 1 else bytes(4))
        assert fw.cpu.mem_read(INPUTS + 40, 12) == (values[6:18] if flags & 8 else axes)
        assert fw.cpu.mem_read(INPUTS + 37, 1)[0] == (11 if flags & 2 else 7)
        assert fw.cpu.mem_read(INPUTS + 4, 5) == (bytes((21, 20, 0, 22, 1)) if flags & 16 else bytes(5))
    print("Five missed scans, local Home key and 32 input override masks passed")


def check_input_defaults(fw):
    fw.call(0x08017550)
    assert fw.call(0x080177c8) == 255
    assert fw.call(0x080177d4) == 0
    assert fw.call(0x08017808, 3100) == 3100
    fw.call(0x080177f4, 3700, 2)
    assert fw.call(0x08017808, 3100) == 3700
    fw.call(0x080177f4, 0, 0)
    assert fw.call(0x08017808, 3100) == 3100
    print("Initial switch state and battery voltage override passed")


def check_motion(fw):
    def sample(accel, gyro):
        fw.cpu.mem_write(accel, struct.pack("<3h", 12, -24, 3000))
        fw.cpu.mem_write(gyro, struct.pack("<3h", 7, 42, 99))
        return 0

    fw.stub(0x080125a4, sample, 2)
    fw.call(0x080178fc, INPUTS)
    assert struct.unpack("<6hB", fw.cpu.mem_read(INPUTS + 54, 13)) == (-99, 7, 42, 12, -24, 3000, 1)
    print("Gyroscope orientation and accelerometer order passed")


def check_filter(fw):
    state = BUFFER + 64
    result = BUFFER + 128
    fw.call(0x080178e4, state)
    rng = random.Random(7228)
    expected = []
    for n in range(256):
        if n == 0:
            raw = [2048] * 6
        elif n == 1:
            raw = [2048 + d for d in (-801, -800, -41, 40, 41, 799)]
        else:
            raw = [rng.randint(-100, 4095) for _ in range(6)]
        fw.cpu.mem_write(BUFFER, struct.pack("<6i", *raw))
        fw.call(0x080301f0, BUFFER, state, result, limit=10000)
        if not expected:
            expected = raw.copy()
        else:
            for i, old in enumerate(expected):
                change = max(0, min(760, abs(raw[i] - old) - 40))
                weight = 3277 + (29491 * change) // 760
                expected[i] = old + ((weight * (raw[i] - old)) >> 15)
        assert struct.unpack("<6i", fw.cpu.mem_read(state, 24)) == tuple(expected)
        assert struct.unpack("<6I", fw.cpu.mem_read(result, 24)) == tuple(max(v, 0) for v in expected)
    print("256 six-axis filter samples including both weight boundaries passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_debounce(Firmware(elf))
    check_scan(Firmware(elf))
    check_input_defaults(Firmware(elf))
    check_motion(Firmware(elf))
    check_filter(Firmware(elf))
