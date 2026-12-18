"""Exercise the controller side of the mapping interface on the Cortex-M3."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

INPUTS = BUFFER + 512
CONTROLS = INPUTS + 76


def check_requests(fw):
    calls = []

    def load(data, size):
        calls.append((data, size))
        return 0

    fw.stub(0x08028208, lambda: 0, 0)
    fw.stub(0x080283b8, load, 2)
    fw.stub(0x08020b40, lambda: None, 0)
    fw.call(0x08018614)
    for count in (2, 5, 3, 4):
        for slot in range(count):
            fw.call(0x08018708, slot, BUFFER + slot * 32, 10 + slot)
        fw.call(0x08018690, 1, 0)
        assert calls == [(BUFFER + slot * 32 + 4, 6 + slot) for slot in range(min(4, count))]
        calls.clear()
    fw.call(0x08018708, 1, 0, 64)
    fw.call(0x08018708, 2, BUFFER, 4)
    fw.call(0x08018748)
    assert not calls
    print("Mapping request order, wraparound, overflow and four-byte header passed")


def check_frames(fw):
    def process(frame, elapsed):
        assert elapsed == 7
        raw = fw.cpu.mem_read(frame, 72)
        assert raw[:5] == struct.pack("<IB", 0x12345678, 1)
        assert struct.unpack_from("<4h", raw, 6) == (-32768, 32767, 50, -40)
        assert struct.unpack_from("<HHB", raw, 14) == tuple(
            1023 if v == 255 else v * 4 for v in (travel, 255 - travel)) + (1,)
        assert struct.unpack_from("<6hB4B", raw, 20) == (1, 2, 3, -4, -5, -6, 1, 10, 11, 12, 13)
        assert raw[38:] == bytes(34)
        fw.cpu.mem_write(frame + 38, struct.pack("<H4hHH5B", 0x55aa, 5, 6, -7, -8,
                                               output, 1023 - output, 17, 18, 19, 20, 1))
        fw.cpu.mem_write(frame + 58, bytes(range(14)))
        return error

    fw.stub(0x080283ec, process, 2)
    fw.cpu.mem_write(CONTROLS, struct.pack("<IBx4h", 0x12345678, 1, -32768, 32767, 50, -40))
    fw.cpu.mem_write(CONTROLS + 18, struct.pack("<6hB4B", 1, 2, 3, -4, -5, -6, 1, 10, 11, 12, 13))
    assert fw.call(0x080187f0, 0, 7) == 2
    cases = [(value, 0) for value in range(1024)] + [(1023, 5)]
    for output, error in cases:
        travel = output & 255
        fw.cpu.mem_write(CONTROLS + 14, bytes((travel, 255 - travel, 1)))
        fw.cpu.mem_write(CONTROLS + 36, b"\xcc" * 32)
        assert fw.call(0x080187f0, CONTROLS, 7) == error
        result = fw.cpu.mem_read(CONTROLS + 36, 32)
        if error:
            assert result == b"\xcc" * 32
        else:
            assert struct.unpack_from("<H4h7B", result) == (
                0x55aa, 5, 6, -7, -8, output >> 2, (1023 - output) >> 2, 17, 18, 19, 20, 1)
            assert result[18:] == bytes(range(14))
    print("All 8-bit trigger inputs and 10-bit outputs, motion data and engine errors passed")


def check_feedback(fw):
    def process(frame, elapsed):
        fw.cpu.mem_write(frame + 52, b"\x23\x42")
        return 0

    fw.stub(0x080283b8, lambda data, size: 0, 2)
    fw.stub(0x080283ec, process, 2)
    fw.call(0x08018708, 0, BUFFER, 16)
    for remote in (0, 1):
        for left, right in ((0, 0), (0, 7), (12, 0), (100, 200)):
            fw.cpu.mem_write(INPUTS + 67, bytes((left, right)))
            fw.cpu.mem_write(INPUTS + 9, bytes((right, left, remote)))
            fw.call(0x08018690, 1, INPUTS)
            a, b = (right, left) if remote else (left, right)
            assert fw.cpu.mem_read(INPUTS + 69, 1)[0] == bool(a | b)
            assert fw.cpu.mem_read(INPUTS + 107, 4) == (
                bytes((a, b, 0, 0)) if remote else bytes((a, b, a, b)))
            assert fw.cpu.mem_read(INPUTS + 124, 2) == bytes((35 if a else 0, 66 if b else 0))
    print("Local and companion feedback selection, including independent mute, passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_requests(Firmware(elf))
    check_frames(Firmware(elf))
    check_feedback(Firmware(elf))
