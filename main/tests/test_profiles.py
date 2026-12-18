"""Run profile commands through the firmware's request dispatcher."""
from binascii import crc_hqx, crc32
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware

LIGHTING, MAPPING = 4, 5
GET_SNAPSHOT, SET_SNAPSHOT = 0x080228b0, 0x080228b4
SLOT = 2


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


def check_slots(fw):
    changes, notifications = [], []

    def header(slot, out):
        fw.cpu.mem_write(out, struct.pack("<HH", 256, 0x1234 + slot))
        return 3 if slot == 1 else 4

    def send(port, frame, priority):
        assert (port, priority) == (0, 1)
        notifications.append(fw.cpu.mem_read(frame, 32))

    config = bytes(range(80))
    fw.cpu.mem_write(fw.call(0x08021ac0) + 2, config)
    fw.stub(0x08021a40, header, 2)
    fw.stub(0x080219c8, lambda source, slot: changes.append((source, slot)), 2)
    fw.stub(0x0801d36c, send, 3)
    crc = crc_hqx(b"XMUL" + config, 0xffff)
    checksums = struct.pack("<5H", 0x1234, 0, 0x1236, 0x1237, crc)
    listing = exchange(fw, 0xa1)
    assert listing == b"\1\0" + bytes([SLOT]) + checksums + bytes(15)
    for slot in range(4):
        reply = exchange(fw, 0xa2, bytes([slot]))
        assert reply == b"\1\0" + bytes([slot]) + checksums + bytes(15)
    assert exchange(fw, 0xa2)[:3] == b"\0\0\2"
    assert exchange(fw, 0xa2, b"\4")[:3] == b"\0\0\1"
    assert changes == [(0, 0), (0, 1), (0, 3)]
    for entry in (0x0801ebd0, 0x0801ebd0, 0x0801ebdc, 0x0801ebdc):
        fw.call(entry, limit=12000)
    assert len(notifications) == 1 and notifications[0][3:31] == listing
    print("Profile checksums, slot selection and coalesced notifications passed")


def check_read(fw, records):
    def page(kind, index, count, status, size, payload=b""):
        reply = exchange(fw, 0xa3, bytes([0, kind, index, count]))
        expected = struct.pack("<4BHBB", 0, status, kind, SLOT, size, index, len(payload))
        assert reply == (expected + payload).ljust(28, b"\0")

    original = bytes(range(45))
    records[MAPPING] = original
    page(MAPPING, 0, 0, 0, 45, original[:20])
    records[MAPPING] = b"H" * 33
    page(MAPPING, 1, 255, 0, 45, original[20:40])
    page(MAPPING, 2, 20, 0, 45, original[40:])
    page(MAPPING, 3, 15, 2, 45)
    digest = exchange(fw, 0xa3, bytes([1, MAPPING]))
    assert digest == struct.pack("<4BHI", 1, 0, MAPPING, SLOT, 33, crc32(b"H" * 33)) + bytes(18)
    page(MAPPING, 1, 20, 0, 33, b"H" * 13)
    page(LIGHTING, 1, 8, 4, 0)
    records[LIGHTING] = b"L" * 9
    page(LIGHTING, 1, 8, 0, 9, b"L")
    records[LIGHTING] = b"X" * 4096
    page(LIGHTING, 0, 16, 0, 4096, b"X" * 16)
    page(LIGHTING, 255, 16, 0, 4096, b"X" * 16)
    page(LIGHTING, 255, 20, 2, 4096)
    print("Profile page boundaries, cache refresh and CRC32 digest passed")


def check_write(fw, records):
    writes = []
    reject = False

    def save(kind, data, size, delay):
        assert delay == 10000
        writes.append((kind, bytes(fw.cpu.mem_read(data, size))))
        return int(reject)

    fw.stub(SET_SNAPSHOT, save, 4)

    def send(data, kind, size, crc=0, status=0, offset=0):
        reply = exchange(fw, 0xa4, data)
        expected = struct.pack("<4BHIH", data[0], status, kind, SLOT, size, crc, offset)
        assert reply == expected.ljust(28, b"\0"), (data, reply, expected)

    def begin(kind, data):
        size, crc = len(data), crc32(data)
        send(struct.pack("<BBHI", 0, kind, size, crc), kind, size, crc)

    def commit(kind, data, status=0, actual=None):
        actual = data if actual is None else actual
        send(struct.pack("<BHI", 2, len(data), crc32(data)), kind, len(actual), crc32(actual), status)

    # Out-of-order chunks, a short final chunk and per-transfer high-water mark.
    data = bytes(range(37))
    begin(LIGHTING, data)
    send(b"\1\x14\0\x17" + data[20:], LIGHTING, 37)
    send(b"\1\0\0\x14" + data[:20], LIGHTING, 37)
    commit(LIGHTING, data)
    assert writes == [(LIGHTING, data)]
    begin(LIGHTING, data)
    send(b"\1\x24\0\2XY", LIGHTING, 0, status=2)
    assert exchange(fw, 0xa4, b"\1\0\0\1Z")[:3] == b"\0\0\2"
    begin(MAPPING, data)
    send(b"\3", 0, 0)
    begin(MAPPING, b"abc")
    send(b"\1\0\0\3abX", MAPPING, 3)
    commit(MAPPING, b"abc", 4, b"abX")
    assert writes == [(LIGHTING, data)]

    base, changed = b"ABCDEFG", b"AB123FG"
    records[MAPPING] = base

    def delta(source, result):
        return struct.pack("<BBHIHIxx", 16, MAPPING, len(source), crc32(source),
                           len(result), crc32(result))

    send(delta(b"ABCDEFGH", changed), MAPPING, len(base), crc32(base), 1)
    send(delta(b"ABCXEFG", changed), MAPPING, len(base), crc32(base), 1)
    send(delta(base, changed), MAPPING, len(base), crc32(base))
    send(b"\x11\2\0\3\0\1X", MAPPING, 5, offset=2)
    send(b"\x11\2\0\1\0\x05123", MAPPING, 7, offset=2)
    commit(MAPPING, changed)
    assert writes.pop() == (MAPPING, changed)
    send(delta(base, changed), MAPPING, len(base), crc32(base))
    send(b"\x11\6\0\2\0\0", MAPPING, 7, status=2)
    # A splice may replace the last byte of a full buffer but cannot grow it.
    full = b"F" * 4096
    records[MAPPING] = full
    send(delta(full, full), MAPPING, 4096, crc32(full))
    send(struct.pack("<BHHB", 17, 4095, 1, 1) + b"F", MAPPING, 4096, offset=4095)
    send(struct.pack("<BHHB", 17, 4096, 0, 1) + b"F", MAPPING, 4096, status=2)
    records[MAPPING] = base
    reject = True
    send(delta(base, base), MAPPING, len(base), crc32(base))
    commit(MAPPING, base, 4)
    assert writes == [(LIGHTING, data), (MAPPING, base)]
    print("Full and delta transfers, CRC mismatches, aborts and failed saves passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    firmware.stub(0x08020b40, lambda: None, 0)
    firmware.cpu.mem_write(firmware.call(0x08021ac0) + 1, bytes([SLOT]))
    firmware.call(0x0801eb80)
    check_slots(firmware)
    profiles = {}

    def get_snapshot(kind, out, capacity):
        data = profiles.get(kind, b"")[:capacity]
        if data:
            firmware.cpu.mem_write(out, data)
        return len(data)

    firmware.stub(GET_SNAPSHOT, get_snapshot, 3)
    check_read(firmware, profiles)
    check_write(firmware, profiles)
