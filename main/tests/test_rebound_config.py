"""Private rebound GPA6 transaction against the real compiled firmware."""
import struct
import zlib

from elf import field, sym
from test_command import BUFFER, exchange

KIND, SIZE = 14, 8


def test_rbcf(fw):
    cpu = fw.cpu
    settings = BUFFER + 1024
    records = {}
    writes = []
    fault = False
    unavailable = False
    corrupt_readback = False

    def name(ptr):
        out = bytearray()
        while byte := cpu.mem_read(ptr + len(out), 1)[0]:
            out.append(byte)
            assert len(out) < 30
        assert bytes(out) == b"f5.rbcf"
        return bytes(out)

    def read_blob(key, out, size):
        if unavailable:
            return 2
        data = records.get(name(key), b"")
        if not data:
            return 1
        if len(data) != size:
            return 2
        cpu.mem_write(out, data)
        return 0

    def write(key, data, size):
        if fault or unavailable:
            return 0
        key = name(key)
        stored = bytes(cpu.mem_read(data, size))
        if corrupt_readback:
            stored = stored[:-1] + bytes([stored[-1] ^ 1])
        records[key] = stored
        writes.append(key)
        return 1

    fw.stub(sym("settings"), lambda: settings, 0)
    fw.stub(sym("read_named_blob"), read_blob, 3)
    fw.stub(sym("write_named"), write, 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    cpu.mem_write(settings + field("Settings.slot"), b"\x00")

    def config(enabled, status=0):
        return b"RBCF\x01" + bytes([enabled, status, 0])

    def snapshot(expected, slot=0):
        digest = exchange(fw, 0xA3, bytes([1, KIND]))
        assert digest[:6] == bytes([1, 0, KIND, slot, SIZE, 0])
        assert struct.unpack_from("<I", digest, 6)[0] == zlib.crc32(expected)
        page = exchange(fw, 0xA3, bytes([0, KIND, 0, 20]))
        assert page[:8] == bytes([0, 0, KIND, slot, SIZE, 0, 0, SIZE])
        assert page[8:16] == expected
        assert exchange(fw, 0xA3, bytes([0, KIND, 0, 4]))[1] != 0
        assert exchange(fw, 0xA3, bytes([0, KIND, 1, 20]))[1] != 0
        assert fw.call(sym("stick_rebound_enabled")) == expected[5]

    def begin(raw):
        return exchange(fw, 0xA4, bytes([0, KIND]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    def chunk(raw, offset=0):
        return exchange(fw, 0xA4, bytes([1]) + struct.pack("<HB", offset, len(raw)) + raw)[1]

    def commit(raw):
        return exchange(fw, 0xA4, bytes([2]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    def apply(raw):
        before = len(writes)
        assert begin(raw) == chunk(raw) == commit(raw) == 0
        # No flash write can happen in PROFILE_WRITE, even on a valid commit.
        assert len(writes) == before
        fw.call(sym("rbcf_service"))

    assert fw.call(sym("stick_rebound_enabled")) == 1
    assert begin(config(0)) != 0
    fw.call(sym("rbcf_load"))
    snapshot(config(1))
    assert begin(config(0)) == chunk(config(0)) == commit(config(0)) == 0
    assert not writes
    snapshot(config(1, 1))
    assert begin(config(0)) != 0
    fw.call(sym("rbcf_service"))
    snapshot(config(0))
    assert records[b"f5.rbcf"] == config(0) + struct.pack("<I", zlib.crc32(config(0)))
    assert len(writes) == 1
    apply(config(0))
    assert len(writes) == 1
    fw.call(sym("rbcf_load"))
    snapshot(config(0))
    cpu.mem_write(settings + field("Settings.slot"), b"\x02")
    snapshot(config(0), slot=2)
    cpu.mem_write(settings + field("Settings.slot"), b"\x00")
    # Invalid policy, version, reserved, CRC and sparse upload all fail.
    for bad in (config(2), b"RBCF\x02\x00\x00\x00", config(1)[:-1] + b"\x01",
                config(1, 1), b"DBCF\x01\x00\x00\x00"):
        assert begin(bad) == chunk(bad) == 0
        assert commit(bad) != 0
    assert begin(config(1)) == chunk(config(1)[:6]) == 0
    assert commit(config(1)) != 0
    assert begin(config(1)) == chunk(config(1)) == 0
    assert commit(config(0)) != 0
    assert len(writes) == 1
    fault = True
    assert begin(config(1)) == chunk(config(1)) == commit(config(1)) == 0
    snapshot(config(0, 1))
    fw.call(sym("rbcf_service"))
    assert len(writes) == 1
    snapshot(config(0, 2))
    fault = False
    corrupt_readback = True
    assert begin(config(1)) == chunk(config(1)) == commit(config(1)) == 0
    snapshot(config(0, 1))
    fw.call(sym("rbcf_service"))
    snapshot(config(0, 2))
    corrupt_readback = False
    fw.call(sym("rbcf_load"))
    snapshot(config(1, 2))
    apply(config(0))
    assert begin(config(0)) == chunk(config(0)) == 0
    assert fw.call(sym("rbcf_reset"))
    assert commit(config(0)) != 0
    snapshot(config(1))
    # Reset wins against a queued, not-yet-durable command too.
    assert begin(config(0)) == chunk(config(0)) == commit(config(0)) == 0
    snapshot(config(1, 1))
    assert fw.call(sym("rbcf_reset"))
    count = len(writes)
    fw.call(sym("rbcf_service"))
    assert len(writes) == count
    snapshot(config(1))
    records[b"f5.rbcf"] = b"bad"
    fw.call(sym("rbcf_load"))
    snapshot(config(1, 2))
    unavailable = True
    fw.call(sym("rbcf_load"))
    snapshot(config(1, 2))
    apply(config(0))
    snapshot(config(1, 2))
    unavailable = False
    records.clear()
    count = len(writes)
    assert fw.call(sym("rbcf_reset")) and len(writes) == count
    print("RBCF v1: capability, global persistence, CRC/readback, fault, reset, invalidated writes passed")
