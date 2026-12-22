"""Check mapping envelopes and delayed writes without a physical flash device."""
from binascii import crc_hqx
import random
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym
from preempt import Flash, Preempted

SEAL = sym("seal_mapping")
ACTIVE, DIRTY, SLOT, SIZE = sym("cache_active"), sym("cache_dirty"), sym("cache_slot"), sym("cache_size")
DATA, CAPACITY, INVALIDATE, RESIZE = sym("cache_data"), sym("cache_capacity"), sym("cache_invalidate"), sym("cache_resize")
SCHEDULE, CANCEL, TICK = sym("cache_schedule"), sym("cache_cancel"), sym("cache_tick")
WRITE_BLOB = sym("write_blob")
STORAGE_KEY, RESET_RECORD, LOAD_RECORD, SAVE_RECORD = sym("storage_key"), sym("reset_record"), sym("load_record"), sym("save_record")
READ_ENV, WRITE_ENV = sym("ef_get_env_blob"), sym("ef_set_env_blob")

SAVE_NOW, SAVE_LATER, SAVE_NEVER = range(3)  # SavePolicy


def check_defaults(fw):
    model = fw.call(sym("device_info"))
    before = bytes(fw.cpu.mem_read(model, 1))
    length = BUFFER + 512
    for index, getter in ((1, 0), (3, sym("default_mapping")), (12, sym("default_lighting")),
                          (21, sym("default_slot")), (22, sym("default_audio")),
                          (30, sym("default_mode")), (31, sym("default_global")), (255, 0)):
        for variant in ((0, 0x90, 0x91) if index == 12 else (0,)):
            fw.cpu.mem_write(model, bytes([variant]))
            expected = b""
            if getter:
                args = (variant, length) if index == 12 else (length,)
                start = fw.call(getter, *args)
                size, = struct.unpack("<H", fw.cpu.mem_read(length, 2))
                expected = bytes(fw.cpu.mem_read(start, size))
            for capacity in (0, max(0, len(expected) - 1), len(expected), len(expected) + 13):
                fw.cpu.mem_write(BUFFER, b"?" * (capacity + 1))
                fw.call(RESET_RECORD, index, BUFFER, capacity, limit=10000)
                data = expected if len(expected) <= capacity else b""
                assert fw.cpu.mem_read(BUFFER, capacity + 1) == data.ljust(capacity, b"\0") + b"?"
    fw.cpu.mem_write(model, before)
    print("Model defaults, capacity checks and zero padding passed")


def check_records(fw):
    calls = []

    def read(name, out, size, actual):
        assert out == BUFFER and actual == 0
        calls.append((name, size))
        fw.cpu.mem_write(out, b"x" * min(size, count))
        return count

    def write(name, data, size):
        assert data == BUFFER
        calls.append((name, size))
        return error

    hooks = fw.stub(READ_ENV, read, 4), fw.stub(WRITE_ENV, write, 3)
    for index in (*range(34), 255):
        key = fw.call(STORAGE_KEY, index)
        name = int.from_bytes(fw.cpu.mem_read(key, 4), "little") if key else 0
        calibration = index in (1, 2, 32)
        mapping = 3 <= index < 12
        lights = 12 <= index < 21
        for size in (0, 1, 32, 80):
            invalid = index == 0 or mapping or (index == 21 and size != 1)
            for count in (0, 1, size, size + 1):
                calls.clear()
                fw.cpu.mem_write(BUFFER, b"?" * (size + 1))
                result = fw.call(LOAD_RECORD, index, BUFFER, size)
                if not key or invalid:
                    assert result == (0xfffffffd if key else 0xffffffff) and not calls
                    continue
                if lights:
                    ok = count > 0
                elif index == 31:
                    ok = count >= size
                else:
                    ok = count == size
                assert calls == [(name, size)] and result == int(not ok)
                loaded = fw.cpu.mem_read(BUFFER, size + 1)
                if ok:
                    expected = (b"x" * min(size, count)).ljust(size, b"?")
                else:
                    fw.call(RESET_RECORD, index, BUFFER, size)
                    expected = bytes(fw.cpu.mem_read(BUFFER, size))
                assert loaded == expected + b"?"
            for error in (0, 1):
                calls.clear()
                if not key:
                    status = -1
                elif calibration and not size:
                    status = -3
                elif mapping or (lights and not size):
                    status = -4
                elif invalid:
                    status = -6
                else:
                    status = (-5 if lights else -2) if error else 0
                assert fw.call(SAVE_RECORD, index, BUFFER, size) == status & 0xffffffff
                assert calls == ([(name, size)] if status in (0, -2, -5) else [])
    for hook in hooks:
        fw.cpu.hook_del(hook)
    print("Storage key dispatch, partial reads and write errors passed")


def check_envelope(fw):
    rng = random.Random(7228)
    for length in (0, 1, 3, 4, 13, 178, 255, 256, 4092, 4093):
        payload = (b"XMUL" + rng.randbytes(length))[:length]
        record = struct.pack("<HH", length + 4, crc_hqx(payload, 0xffff)) + payload
        fw.cpu.mem_write(BUFFER, bytes(4) + payload + b"!")
        fw.call(SEAL, BUFFER, length, limit=400000)
        assert fw.cpu.mem_read(BUFFER, length + 5) == record + b"!"
    print("Mapping envelope length and CRC-16 passed")


def check_cache(fw):
    writes = []

    def write_blob(key, data, size):
        writes.append((key, bytes(fw.cpu.mem_read(data, size))))
        return 1

    hook = fw.stub(WRITE_BLOB, write_blob, 3)
    assert fw.call(ACTIVE) == 0 and fw.call(RESIZE, 0, 10) == 2
    assert fw.call(CAPACITY) == 4096
    data = fw.call(DATA)
    # Seed an active slot without going through EasyFlash.
    fw.cpu.mem_write(sym("cache"), struct.pack("<h", 2))
    fw.cpu.mem_write(data, b"example")
    assert fw.call(ACTIVE) == 1 and fw.call(SLOT) == 2
    for slot, size in ((1, 7), (2, 0), (2, 4097)):
        assert fw.call(RESIZE, slot, size) == 2
    assert fw.call(RESIZE, 2, 7) == 0 and fw.call(SIZE) == 7
    fw.call(SCHEDULE, 2, 100)
    fw.call(TICK, 99)
    assert fw.call(DIRTY) == 1 and not writes
    fw.call(CANCEL, 1)
    fw.call(TICK, 1)
    assert fw.call(DIRTY) == 0 and writes == [(5, b"example")]
    fw.call(SCHEDULE, 2, 10)
    fw.call(CANCEL, 2)
    fw.call(TICK, 20)
    assert len(writes) == 1
    fw.call(SCHEDULE, 2, 0)
    assert len(writes) == 2
    fw.call(INVALIDATE)
    assert fw.call(ACTIVE) == 0 and fw.call(SLOT) == 0
    fw.cpu.hook_del(hook)
    print("Mapping cache validity, deferred save and cancellation passed")


def check_port(elf):
    """The USB interrupt is off while the flash controller is open, for one
    page or word at a time, and afterwards as it was, whatever happens."""
    fw = Preempted(elf)
    cpu, settings, page, usb, others = fw.cpu, 0x080e0000, 0x1000, 1 << 20, 1 << 39 | 1 << 54
    cpu.mem_map(settings, 0x20000)
    cpu.mem_map(0x40003000, 0x1000)  # the watchdog
    steps, state = [], {}

    def note(step, *args):
        # Everything the port asks of the controller is asked without USB.
        assert fw.enabled == others, (step, hex(fw.enabled))
        steps.append((step, *args))

    def erase(address):
        note("erase", address)
        state["left"] -= 1
        return 4 if state["left"] >= 0 else 5  # FLASH_COMPLETE, FLASH_TIMEOUT

    def program(address, value):
        note("program", address)
        state["left"] -= 1
        stored = value if state["left"] >= 0 else ~value & 0xffffffff
        cpu.mem_write(address, struct.pack("<I", stored))
        return 4

    fw.stub(sym("FLASH_Unlock"), lambda: note("unlock"), 0)
    fw.stub(sym("FLASH_Lock"), lambda: note("lock"), 0)
    fw.stub(sym("FLASH_ClearFlag"), lambda flags: note("clear", flags), 1)
    fw.stub(sym("FLASH_ErasePage"), erase, 1)
    fw.stub(sym("FLASH_ProgramWord"), program, 2)

    def opened(kind, start, stride, count):
        """What the port asks for in count pages or words."""
        expected = []
        for i in range(count):
            clear = [("clear", 0x80000034)] if i == 0 else []
            expected += [("unlock",), *clear, (kind, start + stride * i), ("lock",)]
        return expected

    cpu.mem_write(BUFFER, bytes(range(1, 17)))
    for before in (others | usb, others):
        for kind, function, stride, sizes, error in (
                ("erase", "ef_port_erase", page, (0, 1, page, page + 1, 3 * page), 1),
                ("program", "ef_port_write", 4, (0, 1, 4, 16), 3)):
            for size in sizes:
                count = -(-size // stride)
                for left in range(count + 1):
                    fw.enabled, state["left"] = before, left
                    steps.clear()
                    args = (settings, size) if kind == "erase" else (settings, BUFFER, size)
                    result = fw.call(sym(function), *args)
                    assert result == (0 if left == count else error), (function, size, left, result)
                    assert steps == opened(kind, settings, stride, min(left + 1, count))
                    assert fw.enabled == before, (function, size, left)

    # Two holds nest: the inner one leaves the interrupt off.
    hold, release = sym("irq_hold"), sym("irq_release")
    for irq in (0, 20, 31, 32, 39):
        every = 1 << irq | 1 << 5 | 1 << 54
        for before in (every, every & ~(1 << irq)):
            fw.enabled = before
            outer = fw.call(hold, irq)
            assert outer & 0xff == (before >> irq & 1) and fw.enabled == every & ~(1 << irq)
            inner = fw.call(hold, irq)
            assert not inner & 0xff
            fw.call(release, irq, inner)
            assert fw.enabled == every & ~(1 << irq)
            fw.call(release, irq, outer)
            assert fw.enabled == before
    print("Settings flash: USB is off for one page or word and back on every way out, passed")


def check_blank_area(elf):
    """Boot with a settings area that has no valid sector: it gets formatted,
    boot goes on and settings can be stored. The next boot keeps them."""
    start, size, limit = 0x080e0000, 0x20000, 20_000_000
    slot, mode = 21, 30

    def boot(area):
        fw = Preempted(elf)
        fw.cpu.mem_map(start, size)
        fw.cpu.mem_map(0x40003000, 0x1000)  # the watchdog
        flash = Flash(fw, ((start, size),))
        fw.cpu.mem_write(start, area)
        fw.call(sym("storage_init"), limit=limit)
        return fw, flash

    def stored(fw, index):
        fw.cpu.mem_write(BUFFER, b"?")
        count = fw.call(sym("read_blob"), index, BUFFER, 1, limit=limit)
        return bytes(fw.cpu.mem_read(BUFFER, count))

    areas = {"erased": b"\xff" * size, "zeroed": bytes(size),
             "random": random.Random(1).randbytes(size)}
    for name, area in areas.items():
        fw, flash = boot(area)
        assert flash.erased >= size // flash.PAGE, name
        # The one setting EasyFlash is given has its default value.
        assert stored(fw, slot) == b"\0" and stored(fw, mode) == b"", name
        for index, value in ((slot, b"\2"), (mode, b"\1")):
            fw.cpu.mem_write(BUFFER, value)
            assert fw.call(sym("write_blob"), index, BUFFER, 1, limit=limit) == 1, name
        # A1 needs the first four bytes of inactive slots, including absent
        # records. Exercise write, restart, replacement and deletion.
        mapping = 4
        def header():
            n = fw.call(sym("read_blob"), mapping, BUFFER, 4, limit=limit)
            return bytes(fw.cpu.mem_read(BUFFER, n))

        assert header() == b""
        fw.cpu.mem_write(BUFFER, b"abcdEF")
        assert fw.call(WRITE_BLOB, mapping, BUFFER, 6, limit=limit)
        assert header() == b"abcd"
        assert not flash.trouble, (name, flash.trouble)

        fw, flash = boot(bytes(fw.cpu.mem_read(start, size)))
        assert not flash.erased, name
        assert header() == b"abcd"
        fw.cpu.mem_write(BUFFER, b"123456")
        assert fw.call(WRITE_BLOB, mapping, BUFFER, 6, limit=limit)
        assert header() == b"1234"
        assert fw.call(sym("delete_blob"), mapping, limit=limit)
        assert header() == b""
        assert stored(fw, slot) == b"\2" and stored(fw, mode) == b"\1", name
    print("Boot with an erased, a zeroed and a random settings area passed")


def check_conversion(fw):
    convert = sym("convert_mapping")
    output, written = BUFFER + 1024, BUFFER + 2048

    def run(data, result, expected=None, capacity=1024, dest=output):
        fw.cpu.mem_write(BUFFER, data)
        fw.cpu.mem_write(written, b"\xff" * 4)
        fw.cpu.mem_write(output, b"!" * 256)
        rc = fw.call(convert, BUFFER, len(data), dest, capacity, written, limit=50000)
        assert rc == result & 0xffffffff, (data, hex(rc), result)
        length, = struct.unpack("<I", fw.cpu.mem_read(written, 4))
        if result < 0:
            assert length == 0xffffffff
        elif result == 0:
            assert length == len(data)
        else:
            assert length == len(expected)
            if dest:
                assert fw.cpu.mem_read(dest, length) == expected
        if result <= 0 or dest != output:
            assert fw.cpu.mem_read(output, 256) == b"!" * 256

    end = b"\xff\0"
    tail = bytes([6, 2, 3, 4]) + end
    curve = bytes([0, 0, 255, 255, 2, 80, 100, 200, 160])
    action = bytes([2, 1, 0, 0, 1, 2, 3, 4])
    layer = struct.pack("<4H", 0, 1, 0, 0)
    for version in range(6, 10):
        header = b"XMUL" + bytes([version, 0, 0, 0, 1]) + bytes(15) + bytes([1, 0, 0, 0])
        old = header + layer + action
        if version >= 8:
            old += b"\0"
        if version >= 7:
            old += bytes(4)
        new = b"XMUL\x0a" + header[5:] + layer + action + bytes(5)
        for size in (15, 21, 23, 24):
            count = 1 if size == 15 else 2
            keys = bytes([1, 7, 0, 255 if count == 1 else 23])
            axes = [(1, 2)] if size < 23 else [(x, y) for x in range(1, 4) for y in range(1, 4)]
            for x, y in axes:
                gyro = curve + bytes([0, 0, 2, 1]) + keys + bytes([0, 255] * 2 + [x, y, 32])
                data = old + bytes([5, size]) + gyro[:size] + tail
                invert = 2 ^ (x != 1) ^ ((y == 1) << 1)
                item = bytes([33, 18, x - 1, y - 1, 0, invert]) + curve + bytes([count]) + keys
                expected = new + item + tail
                run(data, 1, expected)
                run(data, 1, expected, dest=0)
                run(data, 1, expected, dest=BUFFER)
                run(data, -3, capacity=max(len(expected), len(data)) - 1)

    # v7 mixes variable-length trigger zones with fixed eight-way stick
    # tables. Insert action bytes before the macro suffix and the next layer.
    def layered(version):
        header = b"XMUL" + bytes([version, 0, 0, 0, 1]) + bytes(15) + bytes([2, 0, 0, 0])
        pad = b"" if version == 7 else b"\0"
        macro = bytes([1, 2, 3, 4, 1, 5, 6, 7, 8, 9]) + pad + bytes([10, 11])
        trigger = bytes([1, 1, 15, 90, 4, 5, 6]) + pad
        stick = bytes([1, 1, 1]) + b"".join(bytes([i, 20, 30, 4, 5, 6]) + pad for i in range(8))
        second = bytes([1]) + bytes(11)
        return (header + struct.pack("<4H", 0, 0, 1, 0) + macro + trigger + b"\0" +
                stick + b"\0" + second)

    source = layered(7) + bytes([5, 24]) + gyro + tail
    result = layered(10) + item + tail
    run(source, 1, result, dest=BUFFER)
    run(source, 1, result, capacity=len(result))
    run(old + end, 0)
    run(old, 0)
    run(old + bytes([5, 15]) + bytes(15) + end, 0)
    run(data[:-2], -1)
    run(old + bytes([33, 0]) + end, -1)
    run(old + bytes([5, 16]) + bytes(16) + end, -1)
    run(old + bytes([5, 24]) + gyro + bytes([5, 24]) + gyro + end, -1)
    for index, value in ((0, 255), (4, 3), (7, 1), (13, 2), (14, 24), (18, 3), (21, 0), (22, 4)):
        bad = bytearray(gyro)
        bad[index] = value
        run(old + bytes([5, 24]) + bytes(bad) + end, -2)
    print("XMUL 6–9 action widths, gyro axes, bindings and in-place conversion passed")


def check_snapshots(fw):
    get_snapshot, set_snapshot = sym("get_snapshot"), sym("set_snapshot")
    lighting, mapping = 4, 5
    events = []
    fw.stub(sym("post_link_ready"), lambda: events.append("ready"), 0)
    fw.stub(sym("write_queue_schedule"), lambda *args: events.append(args), 4)
    fw.stub(sym("mapping_enqueue"), lambda *args: events.append(args), 3)
    fw.stub(sym("notify_mapping"), lambda: events.append("mapping"), 0)
    fw.stub(SCHEDULE, lambda *args: events.append(args), 2)
    fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.slot"), b"\2")
    fw.cpu.mem_write(BUFFER, bytes(range(256)))
    for args in ((lighting, BUFFER, 0), (lighting, BUFFER, 257),
                 (mapping, BUFFER, 16), (3, BUFFER, 32)):
        assert fw.call(set_snapshot, *args, SAVE_NOW) == 0
    assert not events

    for policy, delay in ((SAVE_NOW, 0), (SAVE_LATER, 10000), (SAVE_NEVER, None)):
        assert fw.call(set_snapshot, lighting, BUFFER, 256, policy) == 1
        assert events.pop(0) == "ready"
        if delay is not None:
            # The write is queued from the live copy, not from the caller's bytes.
            assert events.pop(0) == (14, fw.call(sym("lighting_data")), 256, delay)
        assert not events
    assert fw.call(get_snapshot, lighting, BUFFER + 256, 255) == 0
    assert fw.call(get_snapshot, lighting, BUFFER + 256, 256) == 256
    assert fw.cpu.mem_read(BUFFER + 256, 256) == bytes(range(256))

    # No format upgrade is needed for the factory v8 mapping.
    default = fw.call(sym("default_mapping"), 0)
    assert fw.call(set_snapshot, mapping, default, 182, SAVE_NOW, limit=30000) == 1
    assert events == [(0, 0), "mapping"]
    events.clear()
    fw.cpu.mem_write(sym("cache"), struct.pack("<h", 2))
    for policy, writes in ((SAVE_LATER, [(2, 10000)]), (SAVE_NEVER, [])):
        assert fw.call(set_snapshot, mapping, default, 182, policy, limit=30000) == 1
        assert events == [(2, fw.call(DATA), 182), *writes, "mapping"]
        events.clear()
    assert fw.call(get_snapshot, mapping, BUFFER, 182) == 182
    assert fw.cpu.mem_read(BUFFER, 182) == fw.cpu.mem_read(default, 182)
    print("Lighting and mapping snapshot round trips and save delays passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    firmware = Firmware(elf)
    check_defaults(firmware)
    check_records(firmware)
    check_envelope(firmware)
    check_cache(firmware)
    check_port(elf)
    check_blank_area(elf)
    check_conversion(Firmware(elf))
    check_snapshots(firmware)
