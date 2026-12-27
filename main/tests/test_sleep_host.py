"""The wireless idle countdown ignores lease renewal, not real activity."""
import struct

import pytest

from elf import field, sym
from test_command import BUFFER, PACKET


def frame(command, payload=b"", length=None):
    if length is None:
        length = len(payload) + 2
    raw = bytes([0x5a, 0xa5, command, length]) + payload
    raw = raw.ljust(31, b"\0")
    return raw + bytes([sum(raw[2:]) & 255])


SDL = b"SDL".ljust(20, b"\0")
ACQUIRE = frame(0x1c, b"\1" + SDL)
HEARTBEAT = (ACQUIRE, frame(1), frame(0x10, length=0))


def setup_idle(fw, mode=1, transport=1, linked=1, minutes=1, power=0, stage=0):
    config = fw.call(sym("settings"))
    fw.cpu.mem_write(config + field("Settings.global.sleep_minutes"), bytes([minutes]))
    fw.cpu.mem_write(config + field("Settings.global.third_party"), b"\1")
    for name, value in (("status_mode", mode), ("status_transport", transport),
                        ("status_link", linked), ("set_power_state", power),
                        ("set_startup_stage", stage), ("status_active", 1),
                        ("set_battery_state", 2)):
        fw.call(sym(name), value)
    fw.call(sym("init_sleep"))
    sleeps = []
    # GCC can inline begin_sleep(). Observe its actual effect at the
    # storage boundary, and stub the hardware-side effects only.
    fw.stub(sym("save_sleep_state"), sleeps.append, 1)
    for name in ("silence_outputs", "stop_effects", "request_reboot"):
        fw.stub(sym(name), lambda: None, 0)
    fw.stub(sym("delay_ms"), lambda ms: None, 1)
    return sleeps


def protocol(fw, rumble=False):
    """The actual receive queue, frame parser, claim and dispatcher run.
    Stub only unrelated output/stream consumers and the reply sink."""
    replies = []
    room = [4]
    for name in ("send_model_result", "process_signals", "transfer_tick",
                 "transfer_poll", "stream_poll", "event_poll", "control_notice",
                 "trace_read", "send_notice", "send_mapping_notice", "report_key_events",
                 "trace_log"):
        fw.stub(sym(name), lambda: 0, 0)
    if not rumble:
        fw.stub(sym("rumble_update"), lambda inputs: None, 1)
    fw.stub(sym("ticks"), lambda: 100000, 0)
    fw.stub(sym("send_capacity"), lambda priority: room[0], 1)
    fw.stub(sym("send_depth"), lambda priority: 1, 1)
    fw.stub(sym("send_reply"), lambda addr: replies.append(bytes(fw.cpu.mem_read(addr, 32))), 1)

    def send(data):
        fw.cpu.mem_write(PACKET, data)
        fw.call(sym("receive_frame"), PACKET, len(data), limit=50000)
        fw.call(sym("protocol_update"), BUFFER, limit=50000)

    return send, replies, room


def tick(fw, seconds=1):
    for _ in range(seconds):
        fw.call(sym("inactivity_tick"))


@pytest.mark.parametrize("linked,minutes", ((1, 1), (0, 1), (1, 255), (1, 0)))
def test_heartbeat(fw, linked, minutes):
    # The contract of the timer remains as on stock: 60 s unlinked or a
    # configured minute, 900 s for factory setting zero, disabled for 0xff.
    sleeps = setup_idle(fw, linked=linked, minutes=minutes)
    send, replies, _ = protocol(fw)
    send(ACQUIRE)
    assert replies[-1][3:7] == b"\1\0\1\0"
    timeout = 60 if not linked or minutes == 1 else 900 if minutes == 0 else None
    for second in range(1, (timeout or 120) + 1):
        if second % 30 == 0:
            n = len(replies)
            for packet in HEARTBEAT:
                send(packet)
            assert len(replies) == n + 3
            assert replies[n][3:7] == b"\1\0\1\0"
            assert replies[-1][5] == 1
        tick(fw)
        assert not sleeps
    tick(fw)
    assert sleeps == ([1] if timeout else [])
    assert fw.call(sym("third_party_active"))


@pytest.mark.parametrize("mode,transport,power,stage", ((2, 1, 0, 0), (1, 0, 0, 0),
                                                       (1, 1, 1, 0), (1, 1, 0, 1)))
def test_other_modes_unchanged(fw, mode, transport, power, stage):
    sleeps = setup_idle(fw, mode=mode, transport=transport, power=power, stage=stage)
    send, _, _ = protocol(fw)
    for _ in range(3):
        for packet in HEARTBEAT:
            send(packet)
        tick(fw, 30)
    assert not sleeps
    tick(fw, 31)
    # Bluetooth's original protocol activity resets the still-running idle
    # timer. Cable, standby and service stages never count it in the first place.
    assert sleeps == ([1] if mode == 2 else [])


@pytest.mark.parametrize("packet", (
    ACQUIRE,
    frame(0x1c, b"\0" + SDL),
    frame(0x1c, b"\1other"),
    frame(0x1c, b"\1"),
    frame(0x11, b"\0\1"),
    frame(0x12, b"\x01\0\0\0"),
    frame(0xa3, b"\1\1"),  # explicit profile digest read
    frame(0xa0, b"\x14\1"),  # change quick-switch setting
    frame(1, length=1),
    frame(0x10, b"\1"),
    frame(0xd0),
))
def test_active_or_unrecognised_requests_reset(fw, packet):
    # First acquisition is activity too; all commands other than the narrow
    # passive allowlist keep the original behaviour, even if a command is refused.
    sleeps = setup_idle(fw)
    send, _, _ = protocol(fw)
    if packet != ACQUIRE:
        send(ACQUIRE)
    tick(fw, 60)
    # The setting command's action is still dispatched. No simulated flash
    # access is necessary to observe the request and its idle side effect.
    if packet[2] == 0xa0:
        changes = []
        fw.stub(sym("update_global"), lambda addr, save: changes.append(
            bytes(fw.cpu.mem_read(addr, 80))), 2)
    send(packet)
    if packet[2] == 0xa0:
        assert len(changes) == 1 and changes[0][4] == 1
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


@pytest.mark.parametrize("blocked", (False, True))
def test_waiting_frame_and_bad_checksum_do_not_reset(fw, blocked):
    sleeps = setup_idle(fw)
    send, _, room = protocol(fw)
    tick(fw, 60)
    if blocked:
        room[0] = 0
        send(ACQUIRE)
    else:
        bad = ACQUIRE[:-1] + bytes([ACQUIRE[-1] ^ 1])
        send(bad)
    tick(fw)
    assert sleeps == [1]


@pytest.mark.parametrize("busy", ("calibration_active", "transfer_active", "stream_active",
                                  "settings_busy"))
def test_busy_operations_delay_sleep(fw, busy):
    sleeps = setup_idle(fw)
    state = [1]
    fw.stub(sym(busy), lambda: state[0], 0)
    tick(fw, 120)
    assert not sleeps
    state[0] = 0
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


@pytest.mark.parametrize("flag,where,data,active", (
    ("buttons_valid", "buttons", b"\x10\0\0\0", True),
    ("buttons_valid", "buttons", b"\0\0\0\0", False),
    ("axes_valid", "sticks", struct.pack("<h", 4096), False),
    ("axes_valid", "sticks", struct.pack("<h", -4097), True),
    ("axes_valid", "sticks", struct.pack("<h", -32768), True),
    ("axes_valid", "lt", b"\x10", False),
    ("axes_valid", "rt", b"\x11", True),
    ("imu_valid", "gyro", struct.pack("<h", 128), False),
    ("imu_valid", "gyro", struct.pack("<h", -129), True),
    (None, "gyro", struct.pack("<h", -32768), False),
))
def test_actual_controls_still_keep_lease_owner_awake(fw, flag, where, data, active):
    sleeps = setup_idle(fw)
    send, _, _ = protocol(fw)
    send(ACQUIRE)
    fw.cpu.mem_write(BUFFER, bytes(field("Inputs")))
    fw.cpu.mem_write(BUFFER + field("Inputs.controls." + where), data)
    if flag:
        fw.cpu.mem_write(BUFFER + field("Inputs.controls." + flag), b"\1")
    tick(fw, 60)
    fw.call(sym("activity_update"), BUFFER)
    tick(fw)
    assert sleeps == ([] if active else [1])


def test_button_edge_remains_activity_without_a_claim(fw):
    sleeps = setup_idle(fw)
    tick(fw, 60)
    fw.cpu.mem_write(BUFFER, bytes(field("Inputs")))
    fw.cpu.mem_write(BUFFER + field("Inputs.changed"), b"\1")
    fw.call(sym("activity_update"), BUFFER)
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


@pytest.mark.parametrize("polls", ((frame(0x10),), (frame(1), frame(0x07), frame(0x10))))
def test_space_station_and_basic_app_poll_without_owner(fw, polls):
    """SS5 explicitly polls GET_CONTROL every 30 s; the app's device-info and
    access status are the other two known read-only paths. No claim is needed."""
    sleeps = setup_idle(fw)
    send, replies, _ = protocol(fw)
    for _ in range(2):
        tick(fw, 30)
        for packet in polls:
            send(packet)
    assert len(replies) == 2 * len(polls)
    assert not sleeps and not fw.call(sym("third_party_active"))
    tick(fw)
    assert sleeps == [1]


def test_nonzero_haptics_still_delivered_and_delay_sleep(fw):
    sleeps = setup_idle(fw)
    send, _, _ = protocol(fw, rumble=True)
    send(ACQUIRE)
    tick(fw, 60)
    send(frame(0x12, bytes([10, 20, 30, 40])))
    assert fw.cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2) == b"\x0a\x14"
    assert fw.cpu.mem_read(BUFFER + field("Inputs.feedback.lt"), 2) == b"\x1e\x28"
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


def test_actual_transfer_abort_allows_sleep_again(fw):
    sleeps = setup_idle(fw)
    assert fw.call(sym("transfer_start"), 48, PACKET, PACKET + 2) == 0
    transfer_id = int(fw.cpu.mem_read(PACKET, 1)[0])
    tick(fw, 120)
    assert not sleeps and fw.call(sym("transfer_active"))
    assert fw.call(sym("transfer_abort"), transfer_id) == 0
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


def test_real_diagnostic_stream_stop_allows_sleep_again(fw):
    sleeps = setup_idle(fw)
    send, _, _ = protocol(fw)
    send(frame(0x3c, bytes([1, 120, 0, 0, 0, 16])))
    assert fw.call(sym("stream_active"))
    tick(fw, 120)
    assert not sleeps
    send(frame(0x3c, b"\2"))
    assert not fw.call(sym("stream_active"))
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


def test_real_calibration_cancel_allows_sleep_again(fw):
    sleeps = setup_idle(fw)
    for name in ("trace_log", "calibration_cue", "queue_notice", "calibration_indicate"):
        fw.stub(sym(name), lambda: None, 0)
    fw.call(sym("request_calibration"))
    fw.call(sym("calibration_handle_requests"), limit=50000)
    assert fw.call(sym("calibration_active"))
    # Advance only the idle clock, not the calibration session: emulate an
    # unfinished calibration right at an otherwise expired idle boundary.
    tick(fw, 120)
    assert not sleeps
    fw.call(sym("request_calibration_cancel"))
    fw.call(sym("calibration_handle_requests"), limit=50000)
    assert not fw.call(sym("calibration_active"))
    tick(fw, 60)
    assert not sleeps
    tick(fw)
    assert sleeps == [1]


@pytest.mark.parametrize("side", ("lt", "rt"))
@pytest.mark.parametrize("analog,travel,active", ((1, 0, False), (1, 16, False), (1, 17, True),
                                                  (0, 0, False), (0, 255, True)))
def test_calibrated_trigger_travel_and_digital_stop(fw, side, analog, travel, active):
    """The *_analog field is a flag; actual travel is lt/rt. An analog
    trigger partly held or a digital stop held must count as real activity."""
    sleeps = setup_idle(fw)
    send, _, _ = protocol(fw)
    send(ACQUIRE)
    fw.cpu.mem_write(BUFFER, bytes(field("Inputs")))
    fw.cpu.mem_write(BUFFER + field("Inputs.controls.axes_valid"), b"\1")
    fw.cpu.mem_write(BUFFER + field("Inputs.controls." + side), bytes([travel]))
    fw.cpu.mem_write(BUFFER + field("Inputs.controls." + side + "_analog"), bytes([analog]))
    tick(fw, 60)
    fw.call(sym("activity_update"), BUFFER)
    tick(fw)
    assert sleeps == ([] if active else [1])
