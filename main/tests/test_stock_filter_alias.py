"""Both native and older private commands address the exact same saved settings."""
import struct
import zlib
from elf import field, sym
from test_command import BUFFER, PACKET, exchange


def test_stock_filter_alias(fw):
    cpu = fw.cpu
    settings = BUFFER + 1024
    global_cfg = settings + field("Settings.global")
    saved, writes = {}, []
    fault = False
    corrupted = False
    flags = {13: (b"DBCF", b"f5.dbcf", "dbcf", 5, 0x10),
             14: (b"RBCF", b"f5.rbcf", "rbcf", 7, 0x40)}
    original = bytearray(range(80))
    original[field("GlobalConfig.auto_center")] = 1
    original[field("GlobalConfig.sleep_minutes")] = 15
    cpu.mem_write(global_cfg, bytes(original))
    cpu.mem_write(settings + field("Settings.slot"), b"\0")

    def name(ptr):
        key = bytes(cpu.mem_read(ptr, 24)).split(b"\0", 1)[0]
        assert key in (b"f5.dbcf", b"f5.rbcf")
        return key

    def read(key, out, capacity):
        data = saved.get(name(key), b"")
        if not data:
            return 1
        if len(data) != capacity:
            return 2
        cpu.mem_write(out, data)
        return 0

    def write(key, ptr, size):
        key = name(key)
        if fault:
            return 0
        value = bytes(cpu.mem_read(ptr, size))
        if corrupted:
            value = value[:-1] + bytes([value[-1] ^ 1])
        saved[key] = value
        writes.append(key)
        return 1

    def update(address, save):
        assert save == 1
        cpu.mem_write(global_cfg, bytes(cpu.mem_read(address, 80)))

    fw.stub(sym("settings"), lambda: settings, 0)
    fw.stub(sym("read_named_blob"), read, 3)
    fw.stub(sym("write_named"), write, 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("update_global"), update, 2)

    def rec(kind, enabled, status=0):
        return flags[kind][0] + bytes([1, enabled, status, 0])

    def private_enabled(kind, enabled, status=0):
        page = exchange(fw, 0xA3, bytes([0, kind, 0, 20]))
        digest = exchange(fw, 0xA3, bytes([1, kind]))
        assert page[:8] == bytes([0, 0, kind, 0, 8, 0, 0, 8])
        assert page[8:16] == rec(kind, enabled, status)
        assert digest[:6] == bytes([1, 0, kind, 0, 8, 0])
        assert struct.unpack_from("<I", digest, 6)[0] == zlib.crc32(rec(kind, enabled, status))

    def state(bits):
        assert exchange(fw, 3)[:10] == bytes([1, 0, 0x70, bits, 0, 0, 15, 0, 0, 0])

    def native(selector, enabled):
        return exchange(fw, 0x13, bytes([selector, enabled]))[:3]

    def refused(op, payload, bad_crc=False):
        req = (bytes([0x5a, 0xa5, op, len(payload) + 2]) + payload).ljust(31, b"\0")
        req += bytes([(sum(req[2:]) + bad_crc) & 255])
        cpu.mem_write(BUFFER, req)
        cpu.mem_write(PACKET, b"!" * 33)
        assert not fw.call(sym("dispatch_command"), BUFFER, PACKET)
        assert cpu.mem_read(PACKET, 33) == b"!" * 33

    def load(kind):
        fw.call(sym(flags[kind][2] + "_load"))

    def service(kind):
        fw.call(sym(flags[kind][2] + "_service"))

    def generation(kind):
        return fw.call(sym(flags[kind][2] + "_generation"))

    def begin(kind, raw):
        return exchange(fw, 0xA4, bytes([0, kind]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    def chunk(raw):
        return exchange(fw, 0xA4, bytes([1]) + struct.pack("<HB", 0, len(raw)) + raw)[1]

    def commit(raw):
        return exchange(fw, 0xA4, bytes([2]) + struct.pack("<HI", len(raw), zlib.crc32(raw)))[1]

    for payload in (b"", b"\x05", b"\x03\x01", b"\x07\x02", b"\x05\0\0"):
        refused(0x13, payload)
    refused(3, b"\0")
    refused(0x13, b"\x05\0", True)
    assert native(5, 0) == b"\0\0\5"  # not yet loaded
    load(13); load(14)
    state(0x70)
    assert not writes
    # Native requests queue, generation invalidates a concurrent private upload.
    for kind, (_, key, _, selector, mask) in flags.items():
        raw = rec(kind, 0)
        assert begin(kind, raw) == chunk(raw) == 0
        gen = generation(kind)
        assert native(selector, 0) == b"\1\0\0"
        assert generation(kind) == gen + 1
        state(0x70)
        private_enabled(kind, 1, 1)
        assert native(selector, 1) == b"\0\0\5"
        assert commit(raw) != 0
        count = len(writes)
        service(kind)
        assert writes[count:] == [key]
        assert generation(kind) == gen + 2
        private_enabled(kind, 0)
        state(0x70 ^ mask)
        assert saved[key] == raw + struct.pack("<I", zlib.crc32(raw))
        load(kind)
        state(0x70 ^ mask)
        assert native(selector, 0) == b"\1\0\0"
        service(kind)
        assert len(writes) == count + 1
        # Private route updates native readback only after verified persistence.
        raw = rec(kind, 1)
        assert begin(kind, raw) == chunk(raw) == commit(raw) == 0
        state(0x70 ^ mask)
        assert native(selector, 0) == b"\0\0\5"
        service(kind)
        state(0x70)
        private_enabled(kind, 1)
        assert writes[count:] == [key, key]
    # Adjacent filters remain independent, including across simultaneous requests.
    assert native(5, 0) == native(7, 0) == b"\1\0\0"
    service(13); state(0x60)
    service(14); state(0x20)
    fault = True
    assert native(5, 1) == b"\1\0\1"
    service(13); private_enabled(13, 0, 2); state(0x20)
    fault = False
    corrupted = True
    assert native(7, 1) == b"\1\0\1"
    service(14); private_enabled(14, 0, 2); state(0x20)
    corrupted = False
    # Retry only on explicit request; corrupt storage defaults to enabled on reboot.
    load(14); private_enabled(14, 1, 2); state(0x60)
    assert native(7, 1) == b"\1\0\1"
    service(14); private_enabled(14, 1); state(0x60)
    assert native(6, 0) == b"\1\0\0"
    state(0x40)
    assert exchange(fw, 0xA0, b"\x19\x01")[:3] == b"\1\0\0"
    state(0x60)
    assert cpu.mem_read(global_cfg, 80) == original
    assert native(5, 1) == b"\1\0\1"
    service(13); state(0x70)
    load(13); load(14); state(0x70)
