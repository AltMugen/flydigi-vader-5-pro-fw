"""Exercise settings, calibration and backup-register handling without flash hardware."""
from binascii import crc_hqx
from pathlib import Path
import struct
import sys

from test_command import BUFFER, Firmware, exchange
from elf import field, literal, status, sym

GET, SET = sym("ef_get_env_blob"), sym("ef_set_env_blob")
MODEL, STICKS = literal(b"f5.device_id_for_ip"), literal(b"fdg_stick_cal")
FACTORY, IMU = literal(b"fdg_stick_cal_factory"), literal(b"fdg_imu_cal")
SLEEP_KEY = sym("sleep_key")
LOAD_SLEEP, SAVE_SLEEP, WAKE, CLEAR = sym("load_sleep_state"), sym("save_sleep_state"), sym("consume_wake_flag"), sym("clear_sleep_state")
QUEUE, WRITES = sym("change_queue"), sym("pending_writes")
SCHEDULE, FLUSH, SAVE = sym("write_queue_schedule"), sym("write_queue_flush"), sym("save_record")

SAVE_NOW, SAVE_LATER, SAVE_NEVER = range(3)  # SavePolicy


def mock_storage(fw):
    values = {}

    def get(key, out, capacity, actual):
        assert not actual
        payload = values.get(key, b"")[:capacity]
        if payload:
            fw.cpu.mem_write(out, payload)
        return len(payload)

    def put(key, data, size):
        values[key] = bytes(fw.cpu.mem_read(data, size))
        return 0

    def read_blob(key, out, capacity):
        payload = values.get(key, b"")
        if not payload:
            return 1
        if len(payload) != capacity:
            return 2
        fw.cpu.mem_write(out, payload)
        return 0

    fw.stub(GET, get, 4)
    fw.stub(SET, put, 3)
    fw.stub(sym("read_named_blob"), read_blob, 3)
    return values


def check_load(fw):
    events = []
    config = fw.call(sym("settings"))
    link = fw.call(sym("device_status"))

    def read(key, out, size):
        if key == 30:
            assert size == 1 and fw.cpu.mem_read(out, 1) == b"\x01"
            data = bytes([saved])
        elif key == 21:
            assert size == 1 and fw.cpu.mem_read(out, 1) == b"\0"
            data = bytes([slot])
        elif key == 31:
            data = bytes(43) + bytes([bits]) + bytes(36)
        else:
            assert key == 22 + active
            data = bytes([version]) + bytes(31)
        assert size == len(data)
        events.append(key)
        fw.cpu.mem_write(out, data)
        return int(key == 22 + active and missing)

    def save(key, data, size):
        assert (key, data, size) == (31, config + field("Settings.global"), 80)
        events.append(("save", fw.cpu.mem_read(data + field("GlobalConfig.stick_bits"), 1)[0]))
        return 0

    fw.stub(sym("load_record"), read, 3)
    fw.stub(SAVE, save, 3)
    fw.stub(sym("read_mode_switch"), lambda: position, 0)
    fw.stub(sym("load_calibration"), lambda: events.append("calibrate"), 0)
    fw.stub(sym("reset_record"), lambda key, out, n: events.append(("reset", key, n)), 3)
    fw.stub(sym("init_pairing"), lambda: events.append("init"), 0)

    legacy_bits = (10, 8, 10, 12, 12, 12, 9, 11)
    for bits in range(256):
        events.clear()
        saved, position = (bits // 4) % 8, bits % 4
        normalized = {2: 2, 4: 2, 5: 5, 6: 6}.get(saved, 1)
        mode = (normalized, 1, 6 if normalized == 6 else 2, 5)[position]
        slot = bits % 6
        active = slot if slot < 4 else 0
        version = 1 if bits % 3 == 0 else 2
        missing = bits % 5 == 0
        resolution = bits if 8 <= bits <= 12 else 10
        if bits < len(legacy_bits):
            resolution = legacy_bits[bits]
        fw.call(sym("load_settings"), limit=10000)
        assert fw.cpu.mem_read(config, 2) == bytes([mode, active])
        assert fw.cpu.mem_read(config + field("Settings.global.stick_bits"), 1) == bytes([resolution])
        assert fw.cpu.mem_read(link + field("DeviceStatus.battery_step"), 1) == b"\x05"
        assert fw.cpu.mem_read(sym("saved_targets"), 8) == b"\xff" * 8
        expected = [30, 21, 31]
        if resolution != bits:
            expected.append(("save", resolution))
        expected.extend(["calibrate", 22 + active])
        if version != 2 or missing:
            expected.append(("reset", 22 + active, 32))
        assert events == expected + ["init"]
    print("Boot mode, stick resolution migration and haptic profile fallback passed")


def note_calls(fw, events, *names):
    """Record each call of the named functions as (name, *arguments)."""
    for name, nargs in names:
        fw.stub(sym(name), lambda *args, name=name: events.append((name, *args)) or 0, nargs)


def check_load_order(fw):
    """What starts over when the settings are loaded, on the first load and on
    a later one, and what the first pass does with the selected slot."""
    events = []
    starts = [("change_queue_init", 0), ("write_queue_init", 0), ("local_edit_init", 0),
              ("input_step_init", 0), ("companion_power_init", 0)]
    note_calls(fw, events, *starts, ("read_mode_switch", 0), ("load_calibration", 0),
               ("init_pairing", 0), ("reset_record", 3), ("save_record", 3))
    fw.stub(sym("load_record"), lambda key, out, size: events.append(("load", key)) or 0, 3)
    loads = [("read_mode_switch",), ("load", 21), ("load", 31)]
    for _ in range(2):
        events.clear()
        fw.call(sym("load_settings"), limit=10000)
        assert [event[0] for event in events[:len(starts)]] == [name for name, _ in starts]
        rest = [event for event in events[len(starts):] if event[0] not in ("save_record", "reset_record")]
        assert rest == [("load", 30), *loads, ("load_calibration",), ("load", 22), ("init_pairing",)]

    # The slot's mapping is tried on every pass until it loads, which is told once.
    note_calls(fw, events, ("trace_log", 0), ("mapping_enqueue", 1), ("lighting_loaded", 0),
               ("post_link_ready", 0), ("notify_mapping", 0), ("queue_event", 0),
               ("change_queue_take", 0), ("write_queue_tick", 0), ("cache_tick", 0))
    fw.stub(sym("cache_load"), lambda slot: events.append(("cache", slot)) or failed, 1)
    fw.stub(sym("read_blob"), lambda key, out, size: events.append(("read", key)) or 0, 3)
    ticks = [("change_queue_take",), ("write_queue_tick",), ("cache_tick",)]
    slot = fw.call(sym("cache_slot")) & 255
    loaded = [("mapping_enqueue", slot), ("read", 12), ("lighting_loaded",), ("post_link_ready",)]
    for failed, expected in ((1, [("cache", 0), ("trace_log",)]), (1, [("cache", 0)]),
                             (0, [("cache", 0), *loaded]), (0, [])):
        events.clear()
        fw.call(sym("device_update"), 0)
        assert events == expected + ticks
    print("Order of a load of the settings and of the first profile passed")


def check_input_step(fw):
    """load_settings() makes the input step forget the last charging report."""
    at = sym("was_charging")
    assert fw.cpu.mem_read(at, 1) == b"\xff"
    for value in (b"\0", b"\1"):
        fw.cpu.mem_write(at, value)
        fw.stub(sym("load_record"), lambda *args: 1, 3)
        note_calls(fw, [], ("read_mode_switch", 0), ("load_calibration", 0), ("reset_record", 0),
                   ("save_record", 0), ("init_pairing", 0))
        fw.call(sym("load_settings"), limit=10000)
        assert fw.cpu.mem_read(at, 1) == b"\xff"


def check_slot_change(fw):
    """The order of a change of slot, and where a slot that is refused stops."""
    events = []
    config = fw.call(sym("settings"))
    note_calls(fw, events, ("write_queue_flush", 0), ("cache_schedule", 2), ("mapping_enqueue", 1),
               ("notify_mapping", 0), ("lighting_loaded", 0), ("post_link_ready", 0),
               ("reset_record", 1), ("request_haptics_reload", 1), ("queue_event", 6),
               ("write_queue_tick", 0), ("cache_tick", 0))
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("cache_dirty"), lambda: dirty, 0)
    fw.stub(sym("cache_slot"), lambda: 1, 0)
    fw.stub(sym("cache_load"), lambda slot: events.append(("cache", slot)) or failed, 1)
    fw.stub(sym("read_blob"), lambda key, out, size: events.append(("read", key)) or 0, 3)
    fw.stub(sym("load_record"), lambda key, out, size: events.append(("load", key)) or 1, 3)
    # The slot counts as selected before the write is queued.
    fw.stub(SCHEDULE, lambda key, data, size, delay: events.append(
        ("save", key, bytes(fw.cpu.mem_read(data, size)), delay)), 4)
    ticks = [("write_queue_tick",), ("cache_tick",)]
    for slot, dirty, failed in ((2, 1, 0), (3, 0, 0), (3, 1, 1), (4, 1, 0)):
        fw.cpu.mem_write(config + field("Settings.slot"), b"\1")
        events.clear()
        fw.call(sym("request_slot"), 9, slot)
        fw.call(sym("device_update"), 0)
        expected = []
        if slot < 4:
            expected.append(("write_queue_flush",))
            if dirty:
                expected.append(("cache_schedule", 1, 0))
            expected.append(("cache", slot))
            if not failed:
                expected.extend([
                    ("mapping_enqueue", 1), ("notify_mapping",), ("save", 21, bytes([slot]), 500),
                    ("read", 12 + slot), ("lighting_loaded",), ("post_link_ready",),
                    ("load", 22 + slot), ("reset_record", 22 + slot),
                    ("request_haptics_reload", 255), ("queue_event", 1, 0x10, 9, slot, 0, 0)])
        assert events == expected + ticks, (slot, dirty, failed, events)
        assert fw.cpu.mem_read(config + field("Settings.slot"), 1)[0] == (1 if failed or slot == 4 else slot)
    print("Order of a change of slot passed")


def check_queries(fw):
    values = mock_storage(fw)
    opcodes = (0x41, 0x42, 0x43, 0x44, 0x46, 0x47)
    out, written, transfer = BUFFER + 32, BUFFER + 48, BUFFER + 64
    events = []
    room = 4096

    def buffer(limit):
        fw.cpu.mem_write(limit, struct.pack("<H", room))
        return transfer

    def start(size, ident, chunks):
        fw.cpu.mem_write(ident, b"\x6a")
        fw.cpu.mem_write(chunks, b"\x23\x01")
        return 0

    def reply(op, key=0, length=5, capacity=5):
        frame = bytes([0, 0, 0, length, 0, op, key, 0x45, 0x12])
        fw.cpu.mem_write(BUFFER, frame)
        fw.cpu.mem_write(written, b"!")
        fw.cpu.mem_write(out, b"!" * 6)
        status = fw.call(sym("read_settings"), op, BUFFER, len(frame), out, capacity, written, limit=50000)
        count = fw.cpu.mem_read(written, 1)[0]
        assert count == (5 if not status and op in (0x41, 0x46, 0x47) else 0)
        assert fw.cpu.mem_read(out + count, 6 - count) == b"!" * (6 - count)
        return status

    def read(op, key, expected):
        status = reply(op, key)
        assert status == (0 if expected else 0xff), (op, key, status)
        if expected:
            source = {0x41: "F", 0x46: "R", 0x47: "B"}[op]
            assert events.pop() == (ord(source), key, 0x6a)
            assert fw.cpu.mem_read(out, 5) == struct.pack("<BHH", 0x6a, 0x123, len(expected))
            assert fw.cpu.mem_read(transfer, len(expected)) == expected
        assert not events

    fw.stub(sym("transfer_buffer"), buffer, 1)
    fw.stub(sym("transfer_start"), start, 3)
    fw.stub(sym("trace_log"), lambda fmt, *args: events.append(args), 4)
    fw.stub(sym("transfer_commit"), lambda key: 0 if key == 1 else 1, 1)
    fw.stub(sym("transfer_abort"), lambda key: 0 if key == 2 else 1, 1)
    fw.stub(sym("transfer_retry"), lambda key, index: 0 if (key, index) == (3, 0x1245) else 1, 2)

    for op in range(256):
        if op in opcodes:
            assert reply(op, length=4 if op == 0x44 else 2) == 0xfd
        else:
            assert reply(op) == 0xfe
    for key, op in enumerate((0x42, 0x43, 0x44), 1):
        assert reply(op, key) == 0
        assert reply(op) == 0xff

    # Flash records and the active slot deliberately hold different data.
    saved = {}
    for key in range(1, 33):
        entry = fw.call(sym("storage_key"), key)
        name, = struct.unpack("<I", fw.cpu.mem_read(entry, 4))
        values[name] = bytes([key]) * (91 if key == 31 else 7)
        saved[key] = values[name][:80]
    live = {1: bytes(range(60)), 2: bytes(range(16)), 5: b"mapping", 14: b"lights",
            21: b"\x02", 24: bytes(range(32)), 30: b"\x06", 31: bytes(range(80))}
    saved[21] = live[21]
    fw.cpu.mem_write(fw.call(sym("settings")), live[30] + live[21] + live[31])
    fw.cpu.mem_write(fw.call(sym("stick_record")), live[1])
    fw.cpu.mem_write(fw.call(sym("published_gyro")), live[2])
    fw.cpu.mem_write(fw.call(sym("haptic_profile")), live[24])
    fw.cpu.mem_write(BUFFER + 512, live[5])
    fw.cpu.mem_write(BUFFER + 544, live[14])
    fw.stub(sym("cache_size"), lambda: len(live[5]), 0)
    fw.stub(sym("cache_data"), lambda: BUFFER + 512, 0)
    fw.stub(sym("lighting_size"), lambda: len(live[14]), 0)
    fw.stub(sym("lighting_data"), lambda: BUFFER + 544, 0)
    for key in range(256):
        read(0x41, key, saved.get(key))
        read(0x46, key, live.get(key))
    read(0x47, 3, live[1])
    read(0x47, 7, live[2])
    assert reply(0x46, 1, capacity=4) == 0xff

    values.clear()
    read(0x41, 1, None)
    read(0x41, 30, live[30])
    # A record that flash does not hold reads as its factory value.
    model = fw.cpu.mem_read(fw.call(sym("device_info")) + field("DeviceInfo.model"), 1)[0]
    for key, entry, args in ((3, "default_mapping", ()), (12, "default_lighting", (model,)),
                             (22, "default_audio", ()), (31, "default_global", ())):
        record = fw.call(sym(entry), *args, out)
        size, = struct.unpack("<H", fw.cpu.mem_read(out, 2))
        assert size
        fw.cpu.mem_write(transfer, b"!" * size)
        read(0x41, key, bytes(fw.cpu.mem_read(record, size)))
    for key in live:
        room = len(live[key]) - 1
        read(0x46, key, None)
    print("Stored and live settings for all 256 IDs, defaults and blob replies passed")


def check_record_updates(fw):
    config = fw.call(sym("settings"))
    sticks, gyro, audio = (fw.call(sym(name)) for name in ("stick_record", "gyro_record", "haptic_profile"))
    events = []
    fw.stub(sym("write_queue_schedule"), lambda *args: events.append(args), 4)
    fw.stub(sym("startup_stage"), lambda: stage, 0)
    fw.stub(sym("notify_mapping"), lambda: events.append("mapping"), 0)
    fw.stub(sym("signal_connected"), lambda: events.append("connected"), 0)

    payload = bytes(range(4, 84))
    fw.cpu.mem_write(BUFFER, payload)
    # A calibration is always saved on the next pass. The sticks are written
    # from the live copy, the gyro from what the caller passed.
    for entry, address, size, written in (
        ("update_sticks", sticks, 60, (1, sticks)), ("update_sticks", sticks, 60, (32, sticks)),
        ("update_gyro", gyro, 16, (2, BUFFER)),
    ):
        stage = 2 if written[0] == 32 else 0
        events.clear()
        fw.cpu.mem_write(address, b"!" * size)
        fw.call(sym(entry), BUFFER)
        assert fw.cpu.mem_read(address, size) == payload[:size]
        assert events == [(*written, size, 0)]

    # The mapping follows every change of the global settings, and the host is
    # told when the stick resolution is a new one.
    shared = config + field("Settings.global")
    for policy, delay in ((SAVE_NOW, 0), (SAVE_LATER, 10000), (SAVE_NEVER, None)):
        for bits in (payload[field("GlobalConfig.stick_bits")], 0x21):
            events.clear()
            fw.cpu.mem_write(shared, b"!" * 80)
            fw.cpu.mem_write(shared + field("GlobalConfig.stick_bits"), bytes([bits]))
            fw.call(sym("update_global"), BUFFER, policy)
            assert fw.cpu.mem_read(shared, 80) == payload
            assert events == (["mapping"] + (["connected"] if bits == 0x21 else []) +
                              ([] if delay is None else [(31, shared, 80, delay)]))

    fw.cpu.mem_write(config + field("Settings.slot"), b"\3")
    fw.stub(sym("request_haptics_reload"), lambda group: events.append(("refresh", group)), 1)
    events.clear()
    fw.cpu.mem_write(audio, b"!" * 32)
    fw.call(sym("save_haptic_profile"), BUFFER)
    assert fw.cpu.mem_read(audio, 32) == payload[:32]
    assert events == [(25, audio, 32, 30000)]
    # A trigger type is saved at once, and only when it is a new one.
    fw.cpu.mem_write(audio, bytes(32))
    for side, kind, changes in ((0, 5, True), (0, 5, False), (1, 3, True), (2, 1, False), (0, 6, False)):
        events.clear()
        before = bytes(fw.cpu.mem_read(audio, 32))
        fw.call(sym("set_trigger_type"), side, kind)
        after = bytes(fw.cpu.mem_read(audio, 32))
        assert sum(old != new for old, new in zip(before, after)) == changes
        assert events == ([(25, audio, 32, 0), ("refresh", 1)] if changes else [])
    print("Record updates, save policies and trigger type changes passed")


def check_resets(fw):
    config = fw.call(sym("settings"))
    events = []

    def read(key, out, size):
        assert (key, size) == (22 + active, 32)
        events.append(("read", key))
        fw.cpu.mem_write(out, bytes([version]) + bytes(31))
        return int(missing)

    fw.stub(sym("delete_blob"), lambda key: events.append(("delete", key)), 1)
    fw.stub(sym("reset_record"), lambda key, out, n: events.append(("reset", key, n)), 3)
    fw.stub(sym("load_record"), read, 3)
    fw.stub(sym("load_calibration"), lambda: events.append("calibrate"), 0)
    fw.stub(sym("cache_invalidate"), lambda: events.append("invalidate"), 0)
    fw.stub(sym("cache_cancel"), lambda slot: events.append(("cancel", slot)), 1)
    fw.stub(sym("cache_select"), lambda slot: events.append(("select", slot)), 1)
    # The slot's lighting record is read from flash into the live buffer.
    fw.stub(sym("read_blob"), lambda key, out, size: events.append(("lights", key - 12)) or 0, 3)
    fw.stub(sym("lighting_loaded"), lambda length, model: None, 2)
    fw.stub(sym("request_haptics_reload"), lambda group: events.append(("refresh", group)), 1)

    for mask in range(256):
        events.clear()
        slot = mask % 7
        active = slot if slot < 4 else 0
        version, missing = (1 if mask == 0xfe else 2), mask == 0x80
        fw.cpu.mem_write(config + field("Settings.slot"), bytes([slot]))
        keys = [1, 2, 31, 12 + active, 22 + active, 19, 3 + active, 12 + active]
        writes = bytearray()
        for key in keys:
            writes.extend(struct.pack("<B3xIHHB3x", key, BUFFER, 16, 40, 1))
        fw.cpu.mem_write(WRITES, bytes(writes))
        fw.call(sym("reset_records"), mask, limit=30000)

        expected, cancelled = [], set()
        if mask == 0x80 or mask >= 0xfd:
            expected.extend([("delete", 31), ("reset", 31, 80)])
            cancelled.add(31)
        slots = range(8 if mask == 0xfd else 4) if mask >= 0xfd else []
        for index in [mask] if mask < 4 else slots:
            expected.append(("cancel", index))
            expected.extend(("delete", base + index) for base in (3, 12, 22))
            cancelled.update((12 + index, 22 + index))
        if mask == 0xff:
            expected.extend([("delete", 1), ("delete", 2), "calibrate"])
            cancelled.update((1, 2))
        if expected:
            expected.extend(["invalidate", ("select", active), ("lights", active),
                             ("read", 22 + active)])
            if version != 2 or missing:
                expected.append(("reset", 22 + active, 32))
            expected.append(("refresh", 255))
            slot = active
        assert events == expected
        assert fw.cpu.mem_read(config + field("Settings.slot"), 1)[0] == slot
        for i, key in enumerate(keys):
            if key in cancelled:
                writes[16 * i + 12] = 0
        assert fw.cpu.mem_read(WRITES, len(writes)) == writes
    print("Reset scopes, pending write cancellation and reload order passed")


def check_options(fw):
    events = []
    address = fw.call(sym("settings")) + field("Settings.global")

    def save(config, policy):
        assert policy == SAVE_LATER
        events.append(bytes(fw.cpu.mem_read(config, 80)))

    fw.stub(sym("update_global"), save, 2)
    fw.stub(sym("request_sleep_update"), lambda: events.append("sleep"), 0)
    fw.stub(sym("revoke_control"), lambda: events.append("revoke"), 0)
    original = bytes(range(80))
    fw.cpu.mem_write(address, original)
    for data in (b"", b"\x01", b"\x14\x01\x01", b"\x21\xff", b"\x22\x07", b"\x22\x0d", b"\xff\x01"):
        assert exchange(fw, 0xa0, data) == b"\0\0\2" + bytes(25)
        assert not events

    def change(key, data, offset, value):
        assert exchange(fw, 0xa0, bytes([key]) + data) == bytes([1, 0, 0, key]) + bytes(24)
        expected = bytearray(original)
        expected[offset:offset + len(value)] = value
        before = ["revoke"] if key == 0x25 and original[47] and not data[0] else []
        after = ["sleep"] if key == 0x20 else []
        assert events == before + [expected] + after
        assert fw.cpu.mem_read(address, 80) == original
        events.clear()

    change(0x01, b"Vader", 7, b"Vader".ljust(32, b"\0"))
    for key, offset in ((0x14, 4), (0x17, 40), (0x19, 39), (0x25, 47), (0x26, 52)):
        change(key, b"\xff", offset, b"\1")
        change(key, b"\0", offset, b"\0")
    change(0x20, b"\x1e", 3, b"\x1e")
    change(0x21, b"\xe8\x03", 41, b"\xe8\x03")
    for bits in range(8, 13):
        change(0x22, bytes([bits]), 43, bytes([bits]))
    original = bytes(80)
    fw.cpu.mem_write(address, original)
    change(0x25, b"\0", 47, b"\0")
    print("Global settings dispatch, record updates and side effects passed")


def check_device(fw, values):
    uid = bytes(range(12))
    fw.stub(sym("read_uid"), lambda out: fw.cpu.mem_write(out, uid), 1)
    fw.stub(sym("reset_reason"), lambda: 5, 0)
    config = fw.call(sym("settings"))
    for model, slot in ((b"", 0), (b"\0", 3), (b"\xff", 4), (b"\x90", 255)):
        values[MODEL] = model
        fw.cpu.mem_write(config + field("Settings.slot"), bytes([slot]))
        fw.call(sym("device_init"))
        identity = fw.cpu.mem_read(fw.call(sym("device_info")), 59)
        assert identity[0] == (0x90 if model == b"\x90" else 0x82)
        assert identity[1:13] == uid
        assert identity[13:21] == b"\x28\x72" + bytes(6)
        assert identity[21:26] == bytes([0, 5, 4, 1, 0x27])
        assert identity[26:46] == b"F5".ljust(20, b"\0")
        assert identity[46:] == bytes([20, 32]) + uid[1:]
        assert fw.cpu.mem_read(config + field("Settings.slot"), 1)[0] == (slot if slot < 4 else 0)
    print("Device identity, firmware version and slot passed")


def check_calibration(fw, values):
    user, factory, imu = bytes(range(60)), b"F" * 60, b"I" * 16
    for stored, fallback, gyro, expected in (
        (user, factory, imu, user),
        (user[:59], factory, imu[:15], factory),
        (b"", factory[:59], b"", bytes(60)),
    ):
        values.update({STICKS: stored, FACTORY: fallback, IMU: gyro})
        fw.call(sym("load_calibration"))
        gyro = gyro if len(gyro) == 16 else bytes(16)
        assert fw.cpu.mem_read(fw.call(sym("stick_record")), 60) == expected
        assert fw.cpu.mem_read(fw.call(sym("gyro_record")), 16) == gyro
        for kind, record in ((3, expected), (7, gyro)):
            fw.cpu.mem_write(BUFFER, b"!" * 61)
            assert fw.call(sym("get_snapshot"), kind, BUFFER, len(record) - 1) == 0
            assert fw.cpu.mem_read(BUFFER, 61) == b"!" * 61
            assert fw.call(sym("get_snapshot"), kind, BUFFER, len(record)) == len(record)
            assert fw.cpu.mem_read(BUFFER, len(record) + 1) == record + b"!"
    print("Stick and gyro calibration including truncated and missing records passed")


def check_sleep(fw, values):
    backup = 0x40006cb8
    fw.cpu.mem_map(0x40006000, 4096)
    fw.stub(sym("RCC_APB1PeriphClockCmd"), lambda clock, enabled: None, 2)
    fw.stub(sym("PWR_BackupAccessCmd"), lambda enabled: None, 1)
    assert not fw.call(LOAD_SLEEP, BUFFER)
    for state in range(6):
        assert fw.call(SAVE_SLEEP, state) == 1
        assert fw.cpu.mem_read(backup, 8) == struct.pack("<II", 0xf5a5 if state else 0, state)
        assert values[SLEEP_KEY] == struct.pack("<I", 0 if state == 2 else state)
        assert fw.call(LOAD_SLEEP, BUFFER) == 1
        assert fw.cpu.mem_read(BUFFER, 1)[0] == state
        assert fw.call(WAKE) == (state == 2)
        assert fw.call(WAKE) == 0
        fw.call(CLEAR)
        assert fw.cpu.mem_read(backup, 8) == bytes(8) and values[SLEEP_KEY] == bytes(4)
    for state in (1, 2, 5, 6, 0xffffffff):
        values[SLEEP_KEY] = struct.pack("<I", state)
        assert fw.call(LOAD_SLEEP, BUFFER)
        assert fw.cpu.mem_read(BUFFER, 1)[0] == (state if state in (1, 5) else 0)
    print("Backup signature, one-shot wake and flash fallback passed")


def check_changes(fw):
    for i in range(16):
        fw.call(sym("request_slot"), i, i % 4)
    queued = fw.cpu.mem_read(QUEUE, field("ChangeQueue.read") + 3)
    for i in range(16):
        change = queued[field("Change") * i:field("Change") * (i + 1)]
        source = field("Change.source")
        assert change[field("Change.operation")] == 1 and change[source:source + 2] == bytes([i, i % 4])
    assert queued[field("ChangeQueue.read"):] == bytes([0, 0, 16])
    fw.call(sym("request_reset"), 255)
    assert fw.cpu.mem_read(QUEUE, field("ChangeQueue.read") + 3) == queued

    saves = []
    fw.stub(SAVE, lambda key, data, size: saves.append((key, data, size)), 3)
    audio = fw.call(sym("haptic_profile"))
    for key in range(22, 30):
        fw.call(SCHEDULE, key, audio, 32, 100)
    fw.call(SCHEDULE, 31, BUFFER, 1, 0)
    fw.call(SCHEDULE, 24, audio, 32, 25)
    for i in range(8):
        record = fw.cpu.mem_read(WRITES + i * 16, 16)
        assert struct.unpack("<B3xIHHB3x", record) == (22 + i, audio, 32, 25 if i == 2 else 100, 1)
    fw.call(FLUSH)
    fw.call(FLUSH)
    assert saves == [(i, audio, 32) for i in range(22, 30)]
    print("Settings queue overflow, delayed save coalescing and flushing passed")


def check_updates(fw):
    config, link = fw.call(sym("settings")), fw.call(sym("device_status"))
    update = sym("device_update")
    events = []

    def save(key, data, size):
        events.append((key, bytes(fw.cpu.mem_read(data, size))))
        return 0

    fw.stub(SAVE, save, 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("power_state"), lambda: 1, 0)
    fw.stub(sym("restart_pairing"), lambda: events.append("restart"), 0)
    fw.stub(sym("reset_records"), lambda mask: events.append(("reset", mask)), 1)
    fw.stub(sym("reset_mode_pairing"), lambda mode: events.append(("unpair", mode)), 1)
    fw.stub(sym("request_reboot"), lambda: events.append("reboot"), 0)
    fw.stub(sym("queue_event"), lambda *args: events.append(args), 6)

    # A mode request persists, a hardware switch event only changes the live mode.
    for request in (sym("request_mode"), sym("request_mode_switch")):
        for current in (1, 2, 5, 6):
            for value in range(256):
                events.clear()
                fw.cpu.mem_write(link + field("DeviceStatus.mode"), bytes([current]))
                fw.cpu.mem_write(config, bytes([current]))
                fw.call(request, value)
                fw.call(update, 0)
                wanted = {1: 1, 2: 2, 3: 1, 4: 2, 5: 5, 6: 6}.get(value, current)
                assert fw.cpu.mem_read(link + field("DeviceStatus.mode"), 1)[0] == fw.cpu.mem_read(config, 1)[0] == wanted
                persisted = request == sym("request_mode") and wanted != current
                assert events == ([(30, bytes([wanted])), "restart"] if persisted else [])

    for mask in range(256):
        events.clear()
        fw.cpu.mem_write(config, b"\x05\x03")
        fw.call(sym("request_reset"), mask)
        fw.call(update, 0)
        expected = []
        if mask in (0xfd, 0xff):
            expected.append((30, b"\x01"))
        if mask >= 0xfd:
            expected.append((21, b"\x00"))
        expected.append(("reset", mask))
        if mask == 0xfd:
            expected.extend(("unpair", mode) for mode in (2, 5, 6))
        expected.extend(["reboot", (1, 0x30, mask, 0, 0, 0)])
        assert events == expected

    events.clear()
    fw.call(SCHEDULE, 21, config + field("Settings.slot"), 1, 2)
    fw.call(update, 0)
    assert not events
    fw.cpu.mem_write(config + field("Settings.slot"), b"\x02")
    fw.call(update, 0)
    fw.call(update, 0)
    assert events == [(21, b"\x02")]
    print("Mode persistence, queue wraparound, all reset masks and delayed writes passed")


def check_local_edits(fw):
    mapping = fw.call(sym("cache_data"))
    targets = sym("saved_targets")
    events = []

    def button(data, length, capacity, source, target, flags):
        assert data == mapping + 4 and capacity == 4092 and not flags
        assert struct.unpack("<I", fw.cpu.mem_read(length, 4))[0] == 4
        events.append((source, target))
        return error

    def binding(data, size, source, kind, target):
        assert (data, size, source) == (mapping + 4, 4, 14)
        fw.cpu.mem_write(kind, struct.pack("<I", 1))
        fw.cpu.mem_write(target, b"\xff")
        return 0

    def edit(op, source, target):
        fw.cpu.mem_write(BUFFER, bytes([op, 2, source, target]))
        fw.call(sym("request_edit"), BUFFER)
        fw.call(sym("device_update"), 0)

    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("power_state"), lambda: 1, 0)
    fw.stub(sym("xmul_set_button"), button, 6)
    fw.stub(sym("xmul_binding"), binding, 5)
    fw.stub(sym("xmul_set_turbo"), lambda data, size, limit, src, dst: events.append(("turbo", src, dst)) or 0, 5)
    fw.stub(sym("notify_mapping"), lambda: events.append("notify"), 0)
    fw.stub(sym("mapping_enqueue"), lambda *args: events.append(args), 3)
    fw.stub(sym("request_pulse"), lambda a, b, c: events.append(("pulse", b, c & 255)), 3)

    fw.cpu.mem_write(targets, b"\xff" * 8)
    # The cache header precedes its data. Install an active slot with a minimal XMUL body.
    fw.cpu.mem_write(mapping - 16, struct.pack("<hH", 2, 8))
    fw.cpu.mem_write(mapping + 4, b"XMUL")
    error = -1
    edit(1, 14, 7)
    assert events == [(14, 7)] and fw.cpu.mem_read(targets, 1) == b"\xff"
    events.clear()
    error = 0
    edit(1, 14, 7)
    assert events == [(14, 7), "notify", (2, mapping, 8)]
    assert fw.cpu.mem_read(targets, 1) == b"\x07"
    assert fw.cpu.mem_read(mapping, 8) == struct.pack("<HH", 8, crc_hqx(b"XMUL", 0xffff)) + b"XMUL"
    events.clear()
    edit(2, 14, 0)
    assert events == [("turbo", 14, 7), "notify", (2, mapping, 8), ("pulse", 200, 1)]
    events.clear()
    edit(2, 22, 0)
    edit(2, 3, 14)
    fw.cpu.mem_write(mapping - 14, b"\x03\x00")
    edit(1, 14, 5)
    assert not events
    print("Local button edits, saved turbo targets, feedback and truncated records passed")


def check_pairing(fw):
    config = fw.call(sym("settings"))
    live = fw.call(sym("device_status"))
    states = config + field("Settings.global.pairing")
    updates = []

    def update(src, policy):
        assert policy == SAVE_NOW
        fw.cpu.mem_write(config + field("Settings.global"), bytes(fw.cpu.mem_read(src, 80)))
        updates.append(bytes(fw.cpu.mem_read(states, 4)))

    hook = fw.stub(sym("update_global"), update, 2)
    fw.cpu.mem_write(config, b"\x05")
    fw.cpu.mem_write(states, bytes([0, 1, 255, 0]))
    fw.call(sym("init_pairing"))
    assert updates == [bytes([2, 1, 2, 0])]
    assert [fw.cpu.mem_read(live + field("DeviceStatus." + name), 1)[0]
            for name in ("mode", "transport", "link")] == [5, 1, 0]
    fw.call(sym("init_pairing"))
    assert len(updates) == 1
    for mode in range(256):
        slot = {2: 0, 5: 1, 6: 2}.get(mode)
        fw.cpu.mem_write(live + field("DeviceStatus.mode"), bytes([mode]))
        for value in (0, 1, 2, 3, 255):
            fw.cpu.mem_write(states, bytes([value]) * 4)
            expected = 1 if slot is None else 2 if value in (0, 255) else value
            assert fw.call(sym("mode_pairing"), mode) == expected
            fw.call(sym("mark_paired"))
            paired = bytearray([value]) * 4
            if slot is not None and value in (0, 2, 255):
                paired[slot] = 1
            assert fw.cpu.mem_read(states, 4) == paired
            fw.call(sym("reset_current_pairing"))
            if slot is not None:
                paired[slot] = 2
            assert fw.cpu.mem_read(states, 4) == paired
    fw.cpu.hook_del(hook)
    print("Pairing migration and per-mode state isolation passed")


def check_link_record(fw):
    # A host reads the link record as these eleven bytes in this order, wherever
    # the firmware keeps the values.
    order = ("mode", "transport", "link", "active", "resume", "charging", "cable", "percent",
             "battery_step", "flags", "extra")
    values = {name: 0x21 + i for i, name in enumerate(order)}
    fw.cpu.mem_write(fw.call(sym("device_status")),
                     status(stage=0xee, power=0xee, connected=0xee, battery_level=0xee, **values))
    for capacity in (0, 10, 11, 64):
        fw.cpu.mem_write(BUFFER, b"!" * 64)
        size = fw.call(sym("get_snapshot"), 0, BUFFER, capacity)
        assert size == (11 if capacity >= 11 else 0)
        assert fw.cpu.mem_read(BUFFER, 64) == bytes(range(0x21, 0x21 + size)).ljust(64, b"!")
    print("Link record layout for the host passed")


def settings_firmware(elf):
    fw = Firmware(elf)
    # These synthetic pre-existing tests model an initialized environment
    # without any custom HCFG record. Fault handling has its dedicated test.
    fw.stub(sym("read_named_blob"), lambda *_: 1, 3)
    return fw


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_load(settings_firmware(elf))
    check_load_order(settings_firmware(elf))
    check_input_step(settings_firmware(elf))
    check_slot_change(settings_firmware(elf))
    check_options(Firmware(elf))
    check_queries(Firmware(elf))
    check_record_updates(Firmware(elf))
    check_resets(settings_firmware(elf))
    firmware = Firmware(elf)
    storage = mock_storage(firmware)
    check_device(firmware, storage)
    check_calibration(firmware, storage)
    check_sleep(firmware, storage)
    check_changes(firmware)
    check_pairing(firmware)
    check_updates(settings_firmware(elf))
    check_local_edits(Firmware(elf))
    check_link_record(Firmware(elf))
