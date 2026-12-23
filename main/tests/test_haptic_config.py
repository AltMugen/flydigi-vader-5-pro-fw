"""Exact Main GPA6 HCFG commands against emulated named flash records."""
from pathlib import Path
import struct
import sys
import zlib

from elf import field, sym
from test_command import Firmware, BUFFER, exchange

KIND, SIZE = 12, 8


def test(fw):
    cpu = fw.cpu
    settings = BUFFER + 1024
    records = {}
    writes = []
    fault = False
    unavailable = False

    def name(ptr):
        out = bytearray()
        while byte := cpu.mem_read(ptr + len(out), 1)[0]:
            out.append(byte)
            assert len(out) < 30
        assert bytes(out) in {f"f5.hcfg.{i}".encode() for i in range(4)}
        return bytes(out)

    def read(key, out, capacity):
        data = records.get(name(key), b"")[:capacity]
        cpu.mem_write(out, data)
        return len(data)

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
        records[key] = bytes(cpu.mem_read(data, size))
        writes.append(key)
        return 1

    fw.stub(sym("settings"), lambda: settings, 0)
    fw.stub(sym("read_named_blob"), read_blob, 3)
    fw.stub(sym("write_named"), write, 3)
    fw.stub(sym("triggers_silence"), lambda: None, 0)
    fw.stub(sym("trace_log"), lambda: None, 0)

    def select(slot):
        cpu.mem_write(settings + field("Settings.slot"), bytes([slot]))
        fw.call(sym("hcfg_load"), slot)

    def config(policy):
        return b"HCFG\x01" + bytes([policy, 0, 0])

    def snapshot(slot, expected):
        digest = exchange(fw, 0xA3, bytes([1, KIND]))
        assert digest[:6] == bytes([1, 0, KIND, slot, SIZE, 0])
        assert struct.unpack_from("<I", digest, 6)[0] == zlib.crc32(expected)
        page = exchange(fw, 0xA3, bytes([0, KIND, 0, 20]))
        assert page[:8] == bytes([0, 0, KIND, slot, SIZE, 0, 0, SIZE])
        assert page[8:16] == expected
        assert exchange(fw, 0xA3, bytes([0, KIND, 0, 4]))[1] != 0

    def begin(raw):
        return exchange(fw, 0xA4, bytes([0, KIND]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    def chunk(raw, offset=0):
        return exchange(fw, 0xA4, bytes([1]) + struct.pack("<HB", offset, len(raw)) + raw)[1]

    def commit(raw):
        return exchange(fw, 0xA4, bytes([2]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    def apply(raw):
        assert begin(raw) == chunk(raw) == commit(raw) == 0

    select(0)
    snapshot(0, config(0))
    apply(config(3))
    snapshot(0, config(3))
    assert writes == [b"f5.hcfg.0"]
    assert records[b"f5.hcfg.0"] == config(3) + struct.pack("<I", zlib.crc32(config(3)))
    select(1)
    snapshot(1, config(0))
    apply(config(1))
    select(0)
    snapshot(0, config(3))
    # A full write cannot cross a slot change even when restored before commit.
    before = len(writes)
    assert begin(config(2)) == chunk(config(2)) == 0
    select(1)
    select(0)
    assert commit(config(2)) != 0 and len(writes) == before
    snapshot(0, config(3))
    # Partial writes/invalid schema/abort fail closed, without touching storage.
    assert begin(config(2)) == chunk(config(2)[:6]) == chunk(config(2)[7:], 7) == 0
    assert commit(config(2)) != 0 and len(writes) == before
    assert begin(config(4)) == chunk(config(4)) == 0
    assert commit(config(4)) != 0 and len(writes) == before
    assert begin(config(2)) == 0
    exchange(fw, 0xA4, bytes([3]))
    aborted = exchange(fw, 0xA4, bytes([2]) + struct.pack("<HI", SIZE, zlib.crc32(config(2))))
    assert aborted[2] != 0 and len(writes) == before
    fault = True
    assert begin(config(2)) == chunk(config(2)) == 0
    assert commit(config(2)) != 0 and len(writes) == before
    snapshot(0, config(3))
    fault = False
    # Explicit Auto is a verified reset of this policy only.
    apply(config(0))
    select(0)
    snapshot(0, config(0))
    select(1)
    snapshot(1, config(1))
    # Factory reset helper resets exactly the named profile policy.
    assert fw.call(sym("hcfg_reset"), 1)
    select(1)
    snapshot(1, config(0))
    records[b"f5.hcfg.1"] = b"invalid"
    select(1)
    snapshot(1, config(3))
    unavailable = True
    select(2)
    snapshot(2, config(3))
    unavailable = False
    select(2)
    snapshot(2, config(0))
    print("GPA6 HCFG A3/A4 exact schema, slot switch, commit flash fault, persistent readback and reset passed")


if __name__ == "__main__":
    test(Firmware(Path(sys.argv[1]).read_bytes()))
