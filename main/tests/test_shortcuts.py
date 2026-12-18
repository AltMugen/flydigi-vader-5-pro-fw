"""Check shortcut masks and actions on an emulated controller."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

TABLE = 0x08031bc4


def check_masks(fw):
    masks = []
    for i in range(41):
        row = fw.cpu.mem_read(TABLE + 20 * i, 20)
        masks.append(sum(1 << key for key in row[:row[3]]))
    fw.call(0x08018d5c, limit=10000)
    assert list(struct.unpack("<41I", fw.cpu.mem_read(0x200051c4, 164))) == masks
    assert fw.cpu.mem_read(0x200032f4, 5) == b"\xff" * 5
    for mask in range(256):
        fw.cpu.mem_write(BUFFER, struct.pack("<I", (mask << 16) | 0xffff))
        result = fw.call(0x08018f94, BUFFER, BUFFER + 4)
        if mask.bit_count() == 1:
            assert result == 0 and fw.cpu.mem_read(BUFFER + 4, 1)[0] == mask.bit_length() + 13
        else:
            assert result == 0xffffffff
    print("41 shortcut masks and 256 combinations of extra buttons passed")


def check_turbo(fw):
    requests = []
    fw.stub(0x08021ac0, lambda: BUFFER, 0)
    fw.stub(0x08020b40, lambda: None, 0)
    fw.stub(0x08022d78, lambda p: requests.append(bytes(fw.cpu.mem_read(p, 4))), 1)
    fw.cpu.mem_write(BUFFER + 1, b"\x03")
    targets = (9, 8, 255, 255, 5, 4, 3, 2, 1, 0, 12, 11, 13, 10)
    for enabled in (0, 1):
        fw.cpu.mem_write(BUFFER + 42, bytes((enabled,)))
        requests.clear()
        for index in range(14):
            fw.call(0x080189fc + index * 8)
        for index in range(8):
            fw.call(0x08018adc + index * 8)
        expected = [bytes((2, 3, t, t)) for t in targets if t != 255]
        expected += [bytes((2, 3, t, 0)) for t in range(21, 13, -1)]
        assert requests == (expected if enabled else [])
    print("Turbo callbacks, disabled local edits and unmapped trigger IDs passed")


def check_slots(fw):
    pulses = []
    slots = []
    fw.stub(0x08021ac0, lambda: BUFFER, 0)
    fw.stub(0x0801a2d0, lambda pattern: pulses.append(pattern), 1)
    fw.stub(0x080219c8, lambda source, slot: slots.append((source, slot)), 2)
    for enabled in (0, 1):
        fw.cpu.mem_write(BUFFER + 6, bytes((enabled,)))
        for handler in (0x08018d20, 0x08018c6c, 0x08018ca8, 0x08018ce4):
            fw.call(handler)
        assert slots == ([(0, n) for n in range(4)] if enabled else [])
        assert pulses == ([3] * 4 if enabled else [])
    print("Quick-switch setting, four slot indices and confirmation pulse passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_masks(Firmware(elf))
    check_turbo(Firmware(elf))
    check_slots(Firmware(elf))
