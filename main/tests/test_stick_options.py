"""Restored 7.1 Main-side option selectors, against the compiled 7.2 image."""
from elf import field, sym
from test_command import BUFFER, PACKET, exchange

KEY = b"f5.stick_filters"
JITTER, CENTER, REBOUND = 0x10, 0x20, 0x40


def test_legacy_stick_options(fw):
    records = {}
    failed = False
    corrupt = False
    writes = []
    settings = fw.call(sym("settings"))
    global_cfg = settings + field("Settings.global")
    cpu = fw.cpu
    hidden = bytearray(range(80))
    hidden[field("GlobalConfig.auto_center")] = 1
    hidden[field("GlobalConfig.sleep_minutes")] = 15
    cpu.mem_write(global_cfg, bytes(hidden))

    def key(ptr):
        raw = bytes(cpu.mem_read(ptr, 40)).split(b"\0", 1)[0]
        assert raw == KEY
        return raw

    def read(name, out, capacity):
        data = records.get(key(name), b"")[:capacity]
        if data:
            cpu.mem_write(out, data)
        return len(data)

    def write(name, data, size):
        if failed:
            return 0
        raw = bytes(cpu.mem_read(data, size))
        if corrupt:
            raw = b"bad"
        records[key(name)] = raw
        writes.append(raw)
        return 1

    def update(address, save):
        assert save == 1
        cpu.mem_write(global_cfg, bytes(cpu.mem_read(address, 80)))

    fw.stub(sym("read_named"), read, 3)
    fw.stub(sym("write_named"), write, 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("update_global"), update, 2)

    def check(flags):
        # Main-side 0x03 layout: byte 5 capability, byte 6 states.
        assert exchange(fw, 3)[:10] == bytes([1, 0, 0x70, flags, 0, 0, 15, 0, 0, 0])
        assert fw.call(sym("stick_filters")) == (bool(flags & JITTER) | (bool(flags & REBOUND) << 1))
        assert cpu.mem_read(global_cfg + field("GlobalConfig.auto_center"), 1)[0] == bool(flags & CENTER)

    def change(selector, value):
        # Main-side 7.1 ACK retains the enabled byte, not the selector.
        assert exchange(fw, 0x13, bytes([selector, value]))[:3] == bytes([1, 0, value])

    def refused(code, data):
        request = bytes([0x5a, 0xa5, code, len(data) + 2]) + data
        request = request.ljust(31, b"\0") + bytes([sum(request[2:]) & 255])
        cpu.mem_write(BUFFER, request)
        cpu.mem_write(PACKET, b"!" * 33)
        assert not fw.call(sym("dispatch_command"), BUFFER, PACKET)
        assert cpu.mem_read(PACKET, 33) == b"!" * 33

    fw.call(sym("load_stick_filters"))
    check(0x70)
    for payload in (b"", b"\x03\x01", b"\x05", b"\x07\x02", b"\x05\0\0"):
        refused(0x13, payload)
    refused(3, b"\0")
    check(0x70)
    assert not writes

    # Debounce and rebound are independent global controls.
    change(5, 0); check(CENTER | REBOUND)
    change(7, 0); check(CENTER)
    assert not writes
    fw.call(sym("save_stick_filters"))
    assert records[KEY] == b"SF\1\0" and len(writes) == 1
    fw.call(sym("load_stick_filters")); check(CENTER)

    # Legacy auto-center is exactly the existing SS5 global field, not a
    # second calibration flag or a new coupling between the two controls.
    change(6, 0); check(0)
    assert exchange(fw, 0xa0, b"\x19\x01")[:3] == b"\1\0\0"
    check(CENTER)
    assert cpu.mem_read(global_cfg, 80) == hidden

    change(5, 1)
    fw.call(sym("save_stick_filters"))
    check(CENTER | JITTER)
    failed = True
    change(7, 1); check(0x70)
    fw.call(sym("save_stick_filters")); check(CENTER | JITTER)
    failed = False
    corrupt = True
    change(7, 1)
    fw.call(sym("save_stick_filters")); check(CENTER | JITTER)
    corrupt = False
    fw.call(sym("load_stick_filters")); check(0x70)

    # Missing/malformed/oversized records preserve the 7.2 default.
    for bad in (b"SF\1\0x", b"SF\2\0", b"SF\1\4", b""):
        records[KEY] = bad
        fw.call(sym("load_stick_filters")); check(0x70)
    change(7, 0); fw.call(sym("save_stick_filters")); check(CENTER | JITTER)
    # Reset wins against pending save, defaults are durable and no slot-specific
    # record is used; scope wiring is exercised in test_settings.test_resets.
    change(5, 0)
    fw.call(sym("reset_stick_filters"))
    fw.call(sym("save_stick_filters"))
    fw.call(sym("load_stick_filters")); check(0x70)
    assert records[KEY] == b"SF\1\3"
