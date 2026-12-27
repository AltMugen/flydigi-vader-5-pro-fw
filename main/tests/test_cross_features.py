"""Integration-only tests: private records coexist; idle policy and stick toggle.

These complement the independently tested sleep host path and DBCF mechanism.
No device, USB driver or persistent storage is touched; the compiled ARM image
executes against named-memory fixture callbacks.
"""
import struct
import zlib

import pytest

from elf import field, sym
from test_command import BUFFER, exchange
from test_sleep_host import ACQUIRE, HEARTBEAT, frame, protocol, setup_idle, tick


def test_private_configs_do_not_alias_upload_or_storage(fw):
    cpu = fw.cpu
    settings = BUFFER + 1024
    records = {}
    writes = []

    def name(ptr):
        raw = bytearray()
        for offset in range(32):
            value = cpu.mem_read(ptr + offset, 1)[0]
            if not value:
                break
            raw.append(value)
        key = bytes(raw)
        assert key in {b"f5.dbcf", *(f"f5.hcfg.{i}".encode() for i in range(4))}
        return key

    def read_blob(key, out, size):
        data = records.get(name(key), b"")
        if not data:
            return 1
        if len(data) != size:
            return 2
        cpu.mem_write(out, data)
        return 0

    def write(key, data, size):
        key = name(key)
        records[key] = bytes(cpu.mem_read(data, size))
        writes.append(key)
        return 1

    fw.stub(sym("settings"), lambda: settings, 0)
    fw.stub(sym("read_named_blob"), read_blob, 3)
    fw.stub(sym("write_named"), write, 3)
    fw.stub(sym("triggers_silence"), lambda: None, 0)
    fw.stub(sym("trace_log"), lambda: None, 0)
    hidden = bytes((0x31 + i) & 255 for i in range(80))
    cpu.mem_write(settings + field("Settings.global"), hidden)

    def select(slot):
        cpu.mem_write(settings + field("Settings.slot"), bytes([slot]))
        fw.call(sym("hcfg_load"), slot)

    def hcfg(policy):
        return b"HCFG\x01" + bytes([policy, 0, 0])

    def dbcf(enabled, status=0):
        return b"DBCF\x01" + bytes([enabled, status, 0])

    def read(kind, expected, slot):
        q = exchange(fw, 0xA3, bytes([1, kind]))
        assert q[:6] == bytes([1, 0, kind, slot, 8, 0])
        assert struct.unpack_from("<I", q, 6)[0] == zlib.crc32(expected)
        p = exchange(fw, 0xA3, bytes([0, kind, 0, 20]))
        assert p[:8] == bytes([0, 0, kind, slot, 8, 0, 0, 8])
        assert p[8:16] == expected

    def begin(kind, raw):
        return exchange(fw, 0xA4, bytes([0, kind]) + struct.pack("<HI", 8, zlib.crc32(raw)))[1]

    def chunk(raw, offset=0):
        return exchange(fw, 0xA4, bytes([1]) + struct.pack("<HB", offset, len(raw)) + raw)[1]

    def commit(raw):
        return exchange(fw, 0xA4, bytes([2]) + struct.pack("<HI", 8, zlib.crc32(raw)))[1]

    def apply(kind, raw):
        assert begin(kind, raw) == chunk(raw) == commit(raw) == 0

    select(0)
    fw.call(sym("dbcf_load"))
    read(12, hcfg(0), 0)
    read(13, dbcf(1), 0)
    assert not writes
    # HCFG v1 remains synchronous and independent of pending DBCF writes.
    apply(13, dbcf(0))
    assert not writes
    read(13, dbcf(1, 1), 0)
    apply(12, hcfg(3))
    assert writes == [b"f5.hcfg.0"]
    read(12, hcfg(3), 0)
    read(13, dbcf(1, 1), 0)
    fw.call(sym("dbcf_service"))
    assert writes == [b"f5.hcfg.0", b"f5.dbcf"]
    read(13, dbcf(0), 0)

    # A new HCFG BEGIN supersedes an unfinished DBCF upload; old COMMIT cannot
    # use its digest to change the other kind. The inverse direction too.
    for first, a, second, b in ((13, dbcf(1), 12, hcfg(1)), (12, hcfg(1), 13, dbcf(1))):
        before = len(writes)
        assert begin(first, a) == chunk(a) == begin(second, b) == chunk(b) == 0
        assert commit(a) != 0
        fw.call(sym("dbcf_service"))
        assert len(writes) == before
        read(12, hcfg(3), 0)
        read(13, dbcf(0), 0)

    # Slot change leaves global DBCF and vendor settings intact. HCFG v1
    # still refuses a stale profile generation even if the user switches back.
    assert begin(12, hcfg(2)) == chunk(hcfg(2)) == 0
    select(1)
    read(12, hcfg(0), 1)
    read(13, dbcf(0), 1)
    select(0)
    before = len(writes)
    assert commit(hcfg(2)) != 0 and len(writes) == before
    assert fw.call(sym("hcfg_reset"), 0)
    read(12, hcfg(0), 0)
    read(13, dbcf(0), 0)
    assert fw.call(sym("dbcf_reset"))
    read(13, dbcf(1), 0)
    read(12, hcfg(0), 0)
    assert bytes(cpu.mem_read(settings + field("Settings.global"), 80)) == hidden


@pytest.mark.parametrize("enabled", (0, 1))
def test_idle_timer_vs_debounce_noise(fw, enabled):
    """The sleep activity input is calibrated controls. Small jitter in the
    vicinity of center cannot reach claimed activity threshold in either
    mode; an actually deflected stick must still prevent sleep."""
    sleeps = setup_idle(fw)
    send, replies, _ = protocol(fw)
    send(ACQUIRE)
    fw.call(sym("stick_debounce_enable"), enabled)
    assert fw.call(sym("stick_debounce_enabled")) == enabled
    fw.cpu.mem_write(BUFFER, bytes(field("Inputs")))
    fw.cpu.mem_write(BUFFER + field("Inputs.controls.axes_valid"), b"\1")
    for second in range(60):
        if second % 30 == 0:
            for packet in HEARTBEAT:
                send(packet)
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.sticks"), struct.pack("<h", -4097))
        fw.call(sym("activity_update"), BUFFER)
        tick(fw)
        assert not sleeps
    # The 24-count suppressed-jitter band is far inside the 4096 threshold.
    # With passive SDL status queries, this quiet trace still sleeps.
    for second in range(59):
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.sticks"), struct.pack("<h", 24 * (-1 if second % 2 else 1)))
        fw.call(sym("activity_update"), BUFFER)
        if second % 30 == 0:
            n = len(replies)
            send(frame(0x07, length=0)); send(frame(0x10, length=0))
            assert len(replies) == n + 2
        tick(fw)
        assert not sleeps
    tick(fw)
    assert sleeps == [1]
