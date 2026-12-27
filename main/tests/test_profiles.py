"""Run profile commands through the firmware's request dispatcher."""
from binascii import crc_hqx, crc32
import struct

import pytest

from test_command import Firmware, exchange
from test_lighting import preset, stored
from test_settings import SAVE_LATER, mock_storage
from test_storage import STORAGE_KEY
from test_stock_app_compat import post_slot, slot_result
from elf import field, sym

@pytest.fixture(autouse=True)
def absent_hcfg_named_storage(fw):
    # These pre-existing tests exercise standard records with no private HCFG
    # record. Dedicated HCFG tests cover actual named persistence and faults.
    fw.stub(sym("read_named_blob"), lambda *args: 1, 3)

LIGHTING, MAPPING = 4, 5
GET_SNAPSHOT, SET_SNAPSHOT = sym("get_snapshot"), sym("set_snapshot")
SLOT = 2


def check_slots(fw):
    changes, notifications = [], []

    def header(slot, out):
        fw.cpu.mem_write(out, struct.pack("<HH", 256, 0x1234 + slot))
        return slot != 1

    def send(frame):
        notifications.append(fw.cpu.mem_read(frame, 32))

    config = bytes(range(80))
    fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.global"), config)
    fw.stub(sym("cache_header"), header, 2)
    fw.stub(sym("request_host_slot"), lambda slot: (changes.append(slot) or 1), 1)
    fw.stub(sym("send_reply"), send, 1)
    crc = crc_hqx(b"XMUL" + config, 0xffff)
    checksums = struct.pack("<5H", 0x1234, 0, 0x1236, 0x1237, crc)
    listing = exchange(fw, 0xa1)
    assert listing == b"\1\0" + bytes([SLOT]) + checksums + bytes(15)
    for slot in range(4):
        post_slot(fw, slot)
        fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.slot"), bytes([slot]))
        fw.call(sym("profile_select_done"), slot, 1)
        fw.call(sym("send_profile_select_result"), limit=12000)
        assert notifications.pop()[3:31] == b"\1\0" + bytes([slot]) + checksums + bytes(15)
    fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.slot"), bytes([SLOT]))
    assert exchange(fw, 0xa2)[:3] == b"\0\0\2"
    assert exchange(fw, 0xa2, b"\4")[:3] == b"\0\0\1"
    assert changes == [0, 1, 2, 3]
    for entry in (sym("notify_mapping"), sym("notify_mapping"), sym("send_mapping_notice"), sym("send_mapping_notice")):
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

    def save(kind, data, size, policy):
        assert policy == SAVE_LATER
        writes.append((kind, bytes(fw.cpu.mem_read(data, size))))
        return int(not reject)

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


def test_profile_tasks(fw):
    def lighting_key(slot):
        entry = fw.call(STORAGE_KEY, 12 + slot)
        return int.from_bytes(fw.cpu.mem_read(entry, 4), "little")

    def tick():
        fw.call(sym("device_update"), 0, limit=200000)  # device_update

    def page(slot, index, block):
        part = block[16 * index:16 * (index + 1)]
        header = struct.pack("<4BHBB", 0, 0, LIGHTING, slot, len(block), index, len(part))
        reply = exchange(fw, 0xa3, bytes([0, LIGHTING, index, 16]))
        assert reply == (header + part).ljust(28, b"\0")

    def upload(block):
        meta = struct.pack("<HI", len(block), crc32(block))
        assert exchange(fw, 0xa4, bytes([0, LIGHTING]) + meta)[:2] == b"\0\0"
        for offset in range(0, len(block), 16):
            chunk = block[offset:offset + 16]
            command = struct.pack("<BHB", 1, offset, len(chunk)) + chunk
            assert exchange(fw, 0xa4, command)[:2] == b"\1\0"
        assert exchange(fw, 0xa4, b"\2" + meta)[:2] == b"\2\0"

    original = stored(preset(bytes([4, 25, 51, 0])))
    other = stored(preset(bytes([1, 10, 20, 30, 80, 0])))
    updated = stored(preset(bytes([4, 30, 42, 1])))
    records = mock_storage(fw)
    records[lighting_key(0)] = original
    records[lighting_key(1)] = other
    fw.stub(sym("read_mode_switch"), lambda: 0, 0)  # mode switch
    fw.stub(sym("reset_reason"), lambda: 0, 0)  # reset reason
    fw.stub(sym("read_uid"), lambda uid: fw.cpu.mem_write(uid, bytes(12)), 1)
    fw.call(sym("device_init"))  # device_init
    fw.call(sym("load_settings"), limit=100000)  # load_settings
    tick()
    identity = exchange(fw, 1)
    assert identity[2] == 130 and identity[26] == 0x27
    assert exchange(fw, 7)[2:8] == struct.pack("<3H", 22, 110, 10)

    # A2 is acknowledged only after the storage task applies it.
    page(0, 0, original)
    listing = exchange(fw, 0xa1)
    assert listing[:3] == b"\1\0\0"
    post_slot(fw, 1)
    assert exchange(fw, 0xa1) == listing
    tick()
    assert slot_result(fw) == exchange(fw, 0xa1)
    assert exchange(fw, 0xa1)[:3] == b"\1\0\1"

    # A changed profile invalidates later pages until the host refreshes.
    stale = exchange(fw, 0xa3, bytes([0, LIGHTING, 1, 16]))
    assert stale[1] != 0 and stale[7] == 0
    digest = exchange(fw, 0xa3, bytes([1, LIGHTING]))
    assert digest[:10] == struct.pack("<4BHI", 1, 0, LIGHTING, 1, len(other), crc32(other))
    page(1, 1, other)

    # A7 with a stale slot still saves the edited lighting for the active slot.
    upload(updated)
    page(1, 0, updated)
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    assert records[lighting_key(1)] == other
    tick()
    assert records[lighting_key(1)] == updated
    assert records[lighting_key(0)] == original
    print("Deferred slot selection, cross-slot reads and active profile saves passed")


@pytest.fixture
def chosen(fw):
    """The firmware with a profile slot chosen and its trace switched off."""
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.slot"), bytes([SLOT]))
    return fw


@pytest.fixture
def records(chosen):
    """Profiles by kind, which the firmware reads in place of the stored ones."""
    profiles = {}

    def get_snapshot(kind, out, capacity):
        data = profiles.get(kind, b"")[:capacity]
        if data:
            chosen.cpu.mem_write(out, data)
        return len(data)

    chosen.stub(GET_SNAPSHOT, get_snapshot, 3)
    return profiles


def test_slots(chosen):
    check_slots(chosen)


def test_read(chosen, records):
    check_read(chosen, records)


def test_write(chosen, records):
    check_write(chosen, records)
