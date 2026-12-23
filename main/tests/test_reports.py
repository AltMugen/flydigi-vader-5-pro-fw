"""Exercise the report readers with sentinel bytes around each output."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware
from elf import field, literal, status, sym


def span(name, size):
    """The bytes of a struct image that start at a field."""
    start = field(name)
    return slice(start, start + size)


def check_keyboard(fw):
    cpu = fw.cpu
    for x, y in ((-32768, 32767), (-129, 128), (-128, 127), (-1, 0), (1, 2)):
        state = struct.pack("<6BhhbBH", 0xff, 1, 2, 3, 4, 5, x, y, -8, 9, 0x4321)
        cpu.mem_write(BUFFER, state)
        fw.call(sym("save_keyboard"), BUFFER)
        fw.call(sym("inject_keyboard"), BUFFER)
        cpu.mem_write(PACKET, b"!" * 25)
        assert fw.call(sym("keyboard_report"), PACKET, 23) == 0
        assert cpu.mem_read(PACKET, 25) == b"!" * 25
        assert fw.call(sym("keyboard_report"), PACKET, 24) == 24
        prefix = b"\0\xff\x09\x21\x43\x05"
        movement = struct.pack("bb", max(-128, x), min(127, y))
        expected = prefix + movement + state[1:5] + bytes(11) + b"\x80!"
        assert cpu.mem_read(PACKET, 25) == expected
        assert fw.call(sym("take_keyboard"), PACKET) == 1
        assert cpu.mem_read(PACKET, 14) == b"\x1e" + state[1:]
        assert fw.call(sym("take_keyboard"), PACKET) == 0
        assert fw.call(sym("keyboard_report"), PACKET, 24) == 24
        assert cpu.mem_read(PACKET + 23, 1) == b"\0"
    print("Signed mouse saturation, keyboard state and single-use overrides passed")


def check_key_events(fw):
    down, up = literal(b"KEY_DOWN %s"), literal(b"KEY_UP %s")
    names = struct.unpack("<32I", fw.cpu.mem_read(sym("button_names"), 128))
    notices = []
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("queue_notice"), lambda fmt, key: notices.append((fmt, names.index(key))), 2)
    fw.call(sym("key_events_init"))

    def command(text, status=0):
        fw.cpu.mem_write(BUFFER, text)
        assert fw.call(sym("key_command"), 0x20, BUFFER, len(text), PACKET) == 32
        reply = fw.cpu.mem_read(PACKET, 32)
        assert reply[5] == status and reply[31] == sum(reply[2:31]) & 255

    def sample(buttons, lt=0, rt=0):
        notices.clear()
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.buttons"), struct.pack("<I", buttons))
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.lt"), bytes([lt, rt]))
        fw.call(sym("report_key_events"), BUFFER)
        return notices

    command(b"unknown", 3)
    command(b"ENABLE_KEY_EVENT")
    assert sample(0xffffffff) == []
    assert sample(0) == [(up, i) for i in range(32)]
    assert sample(0xffffffff) == [(down, i) for i in range(32)]
    assert sample(0xffffffff) == []
    command(b"DISABLE_KEY_EVENT")
    assert sample(0) == []
    command(b"ENABLE_KEY_EVENT")
    assert sample(0, 127, 128) == []
    assert sample(0, 128, 113) == [(down, 12)]
    assert sample(0, 113, 112) == [(up, 13)]
    assert sample(0, 112, 128) == [(up, 12), (down, 13)]
    print("Key event subscription, button ordering and trigger hysteresis passed")


def check_input_frames(fw):
    """One frame of each kind. test_reports.c takes every flag and button."""
    link, config = BUFFER + 512, BUFFER + 640
    fw.stub(sym("device_status"), lambda: link, 0)
    fw.stub(sym("settings"), lambda: config, 0)
    fw.stub(sym("factory_raw_axes"), lambda: 0, 0)
    fw.stub(sym("display_event_pending"), lambda: 0, 0)
    fw.cpu.mem_write(link, status(mode=2, percent=67))
    motion = struct.pack("<6h", -32768, 32767, 27, -23, -4, 0)
    sticks = struct.pack("<4hBB", -32768, -1, 0, 32767, 64, 65)
    mapped = struct.pack("<H4hBB", 0x0201, 0, -32768, -1, 32767, 127, 128)
    data = bytearray(field("Inputs"))
    data[span("Inputs.raw.gyro", 12)] = motion
    data[span("Inputs.controls.sticks", 10)] = sticks
    data[span("Inputs.controls.buttons", 4)] = b"\x11\x42\x84\0"
    data[span("Inputs.controls.mapped", 12)] = mapped
    fw.cpu.mem_write(BUFFER, bytes(data))

    def check(entry, body):
        fw.cpu.mem_write(PACKET, b"!" * 33)
        assert fw.call(entry, PACKET, BUFFER) == 1
        frame = bytearray(b"\x5a\xa5" + body.ljust(29, b"\0"))
        frame.append(sum(frame[2:]) & 255)
        assert fw.cpu.mem_read(PACKET, 33) == frame + b"!"

    # Both triggers count as digital. Only RT is past the travel of a button.
    check(sym("build_dinput"), b"\xef" + sticks[:8] + b"\x11\x62\x84\0" + sticks[8:] + struct.pack("<6h", 32767, 27, -32768, -23, -4, 0) + b"\0\6")

    # Without a mapping there is neither of the other two.
    fw.cpu.mem_write(PACKET, b"!" * 32)
    assert fw.call(sym("build_xinput"), PACKET, BUFFER) == 0
    assert fw.cpu.mem_read(PACKET, 32) == b"!" * 32
    fw.call(sym("companion_reports_update"), BUFFER)
    assert fw.cpu.mem_read(BUFFER + field("Inputs.output"), 25) == bytes(25)
    data[field("Inputs.controls.mapped.valid")] = 1
    fw.cpu.mem_write(BUFFER, bytes(data))
    # The mapped keys are A and RS; the byte of extra buttons is M1 to Mode.
    check(sym("build_xinput"), b"\xee\x10\1\x80\x10\x21\0" + mapped[10:] + mapped[2:10])
    fw.call(sym("companion_reports_update"), BUFFER)
    report = bytes((67, 128, 255, 127, 0, 0x10, 0xa0, 0x84, 0, 0)) + bytes(12) + b"\x7f\x80"
    assert fw.cpu.mem_read(BUFFER + field("Inputs.output"), 25) == report + b"\1"
    print("A DInput, an XInput and a display board report passed")


def check_snapshots(fw):
    data = bytearray(range(field("Inputs")))
    data[span("Inputs.raw.gyro", 12)] = struct.pack("<6h", -2, -1, 0, 1, 2, -32768)
    fw.cpu.mem_write(BUFFER, bytes(data))
    fw.call(sym("save_inputs"), BUFFER)

    def read(group, length):
        fw.cpu.mem_write(PACKET, b"!" * 32)
        args = [sym("snapshot"), group, 0, 0, PACKET]
        size = PACKET + 31
        assert fw.call(*args, length - 1, size) == 0xff
        assert fw.cpu.mem_read(PACKET, 32) == b"!" * 31 + b"\0"
        assert fw.call(*args, length, size) == 0
        assert fw.cpu.mem_read(size, 1) == bytes([length])
        assert fw.cpu.mem_read(PACKET + length, 31 - length) == b"!" * (31 - length)
        return fw.cpu.mem_read(PACKET, length)

    for i in range(257):
        assert read(0x13, 14) == struct.pack("<H", i) + data[span("Inputs.raw.gyro", 12)]
        controls = data[span("Inputs.controls.sticks", 10)] + data[span("Inputs.controls.gyro", 12)]
        assert read(0x11, 24) == controls + bytes([3, i & 255])
    assert read(0x17, 8) == bytes(8)
    # The pattern counts as a valid mapping, so it is in the legacy reports too.
    legacy = read(0x12, 24)
    assert legacy[:12] == data[span("Inputs.controls.mapped", 12)] and any(legacy[12:16])
    assert read(0x14, 8) == bytes(2) + legacy[12:16] + bytes(2)
    assert read(0x20, 24)[23] == 0
    assert fw.call(sym("snapshot"), 0x15, 0, 0, PACKET, 26, BUFFER) == 0xfe

    subscribe = sym("subscribe")
    assert fw.call(subscribe, 0, 1, 1) == 0xfe
    for group in (0x10, 0x11, 0x12, 0x13):
        assert fw.call(subscribe, group, 0, 1) == 0
    assert fw.call(subscribe, 0x14, 1, 1) == 0xff
    assert fw.call(subscribe, 0x14, 0, 0) == 0
    assert fw.call(subscribe, 0x10, 50, 1) == 0
    assert fw.call(subscribe, 0x12, 0, 0) == 0
    assert fw.call(subscribe, 0x14, 2, 1) == 0
    print("Snapshot sizes, 8/16-bit counters, four subscriptions and slot reuse passed")


def check_polling(fw):
    subscribe, poll = sym("subscribe"), sym("poll_snapshots")

    def expect(group, data):
        assert fw.call(poll, PACKET, 32) == 32
        frame = bytes([0x5a, 0xa5, 0x3e, len(data) + 1, group]) + data
        assert fw.cpu.mem_read(PACKET, 32) == frame.ljust(31, b"\0") + bytes([sum(frame[2:]) & 255])

    assert fw.call(subscribe, 0x17, 2, 1) == 0
    assert not fw.call(poll, PACKET, 31)
    assert not fw.call(poll, PACKET, 32)
    expect(0x17, bytes(8))
    assert fw.call(subscribe, 0x20, 1, 1) == 0
    expect(0x20, bytes(24))

    # The unchanged first group still consumes its turn.
    fw.cpu.mem_write(BUFFER, b"\4" + bytes(13))
    fw.call(sym("save_keyboard"), BUFFER)
    fw.cpu.mem_write(PACKET, b"!" * 32)
    assert not fw.call(poll, PACKET, 32)
    assert fw.cpu.mem_read(PACKET, 32) == b"!" * 32
    expect(0x20, b"\0\4" + bytes(22))
    assert fw.call(subscribe, 0x17, 0, 0) == 0
    assert not fw.call(poll, PACKET, 32)
    assert fw.call(subscribe, 0x17, 0, 1) == 0
    expect(0x17, bytes(8))
    print("Snapshot periods, round-robin selection and duplicate suppression passed")


def check_companion(fw):
    versions, requests = [], []
    link = BUFFER
    fw.stub(sym("device_status"), lambda: link, 0)
    fw.stub(sym("set_radio_version"), lambda p: versions.append(bytes(fw.cpu.mem_read(p, 2))), 1)
    fw.stub(sym("request_pairing"), lambda radio, state: requests.append((radio, state)), 2)
    fw.stub(sym("companion_mode"), lambda: companion_mode, 0)

    def handle(op, source, state=0, accepted=True):
        frame = bytes([0x5a, 0xa5, 0xee, op, source, state, 0x12, 0x34]).ljust(32, b"!")
        fw.cpu.mem_write(PACKET, frame)
        assert fw.call(sym("handle_companion"), PACKET) == accepted
        result = fw.cpu.mem_read(PACKET, 32)
        if accepted:
            assert result[-1] == sum(result[2:31]) & 255
        else:
            assert result == frame
        return result

    handle(3, 1, accepted=False)
    assert handle(4, 1)[4:31] == bytes(27)
    for mode in range(5):
        fw.cpu.mem_write(link, status(mode=mode))
        for companion_mode in (1, 2):
            for source in range(4):
                for state in range(4):
                    valid = source == 1 or (source == 2 and state < 3)
                    accepted = valid and (source == 1 or (companion_mode != 2 and mode in (1, 3)))
                    handle(0xf0, source, state, accepted)
                    assert versions == ([b"\x12\x34"] if valid else [])
                    versions.clear()
                    if accepted:
                        assert requests.pop() == (source - 1, 1 if source == 1 else state)
                    assert not requests
    print("Companion requests, radio versions and pairing states passed")


def check_priority(fw):
    fw.call(sym("transport_init"))
    sent = []

    def serial_write(ptr, n):
        sent.append(bytes(fw.cpu.mem_read(ptr, n)))

    fw.stub(sym("serial_write"), serial_write, 2)

    def poll(frame):
        fw.cpu.mem_write(BUFFER, frame)
        assert fw.call(sym("queue_push"), sym("rx_queue"), BUFFER, 32) == 0
        assert fw.call(sym("peek_frame"), PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 32) == frame
        fw.cpu.mem_write(PACKET, b"!" * 32)
        return fw.call(sym("poll_frame"), PACKET)

    priority = b"\x5a\xa5\xee\x04" + bytes(27) + b"\xf2"
    other = b"\x5a\xa5\xee\x06" + bytes(27) + b"\xf4"
    assert poll(priority) == poll(priority) == 0
    assert poll(b"\x5a\xa5\xef" + bytes(29)) == 0
    assert fw.cpu.mem_read(PACKET, 32) == b"!" * 32
    assert poll(other) == 0
    assert fw.call(sym("send_depth"), 1) == fw.call(sym("send_capacity"), 1) == 2
    ordinary = b"\x5a\xa5\xa4" + bytes(29)
    assert poll(ordinary) == 1
    assert fw.cpu.mem_read(PACKET, 32) == ordinary
    assert fw.call(sym("poll_frame"), PACKET) == 0
    for _ in range(3):
        fw.call(sym("transport_update"))
    assert sent == [priority, other]
    print("Companion acknowledgments, repeated responses and ordinary delivery passed")


def check_controller(fw):
    cpu = fw.cpu
    state = BUFFER + 160
    cpu.mem_write(state, status(active=1))
    fw.stub(sym("device_status"), lambda: state, 0)
    fw.stub(sym("power_state"), lambda: power, 0)
    fw.stub(sym("ticks"), lambda: now, 0)
    for address in (sym("control_tick"), sym("send_model_result"), sym("peek_frame"), sym("process_signals"), sym("transfer_tick")):
        fw.stub(address, lambda: 0, 0)
    fw.stub(sym("transfer_active"), lambda: transfer, 0)
    fw.stub(sym("stream_active"), lambda: stream, 0)
    fw.stub(sym("send_capacity"), lambda priority: slots, 1)
    fw.stub(sym("send_depth"), lambda priority: 1, 1)
    fw.stub(sym("settings"), lambda: state + 64, 0)
    polled, sent, notices = [], [], []

    def poll(name, frame):
        polled.append(name)
        cpu.mem_write(frame, name.encode() * 32)
        return 32 if name in available else 0

    def post(frame):
        sent.append(bytes(cpu.mem_read(frame, 32)))

    fw.stub(sym("transfer_poll"), lambda p: poll("T", p), 1)
    fw.stub(sym("stream_poll"), lambda p: poll("S", p), 1)
    fw.stub(sym("event_poll"), lambda p: poll("E", p), 1)
    fw.stub(sym("control_notice"), lambda p: bool(poll("C", p)), 1)
    fw.stub(sym("trace_read"), lambda discard, p: poll("L", p), 2)
    fw.stub(sym("send_reply"), post, 1)
    for address in (sym("send_notice"), sym("send_mapping_notice"), sym("report_key_events")):
        fw.stub(address, lambda a=address: notices.append(a), 0)

    power, now = 0, 1499
    for transfer, stream, order in ((1, 1, "T"), (1, 0, "T"), (0, 1, "TS"), (0, 0, "TSECL")):
        for available in ("TSECL", "SE", "CL", "L", ""):
            for slots in range(6):
                polled.clear()
                sent.clear()
                notices.clear()
                fw.call(sym("protocol_update"), BUFFER)
                expected = [name for name in order if name in available][:slots]
                assert sent == [name.encode() * 32 for name in expected]
                end = order.index(expected[-1]) + 1 if slots and len(expected) == slots else len(order)
                assert "".join(polled) == (order[:end] if slots else "")
                assert notices == ([] if transfer or stream else [sym("send_notice"), sym("send_mapping_notice"), sym("report_key_events")])

    slots = 0
    cpu.mem_write(PACKET, bytes(3) + b"\5\6")
    fw.call(sym("apply_rumble"), PACKET)
    assert cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2) == bytes(2)
    now = 1500
    fw.call(sym("apply_rumble"), PACKET)
    for _ in range(99):
        fw.call(sym("protocol_update"), BUFFER)
        assert cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2) == bytes((5, 6))
    fw.call(sym("protocol_update"), BUFFER)
    assert cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2) == bytes(2)
    for active, power in ((0, 0), (1, 1)):
        cpu.mem_write(state, status(active=active))
        fw.call(sym("apply_rumble"), PACKET)
        fw.call(sym("protocol_update"), BUFFER)
        assert cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2) == bytes(2)
    cpu.mem_write(state, status(active=1, power=0))
    power, now = 0, 2000
    # Dispatch exactly the SDL length-six 0x12 frame.
    request = bytearray(32)
    request[:8] = bytes((0x5a, 0xa5, 0x12, 6, 11, 22, 33, 44))
    request[31] = sum(request[2:31]) & 255
    cpu.mem_write(PACKET, bytes(request))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    def levels():
        return (bytes(cpu.mem_read(BUFFER + field("Inputs.feedback.left"), 2)),
                bytes(cpu.mem_read(BUFFER + field("Inputs.feedback.lt"), 3)))
    assert levels() == (bytes((11, 22)), bytes((33, 44, 1))), levels()
    now = 4249
    fw.call(sym("protocol_update"), BUFFER)
    assert levels() == (bytes((11, 22)), bytes((33, 44, 1))), levels()
    now = 4250
    fw.call(sym("protocol_update"), BUFFER)
    assert levels() == (bytes(2), bytes((0, 0, 1)))
    now = 5000
    cpu.mem_write(PACKET, bytes(request))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    request[4:8] = bytes((11, 22, 0, 44))
    request[31] = sum(request[2:31]) & 255
    cpu.mem_write(PACKET, bytes(request))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    assert levels() == (bytes((11, 22)), bytes((0, 44, 1)))
    request[4:8] = bytes(4)
    request[31] = sum(request[2:31]) & 255
    cpu.mem_write(PACKET, bytes(request))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    assert levels() == (bytes(2), bytes((0, 0, 1)))
    cpu.mem_write(PACKET, bytes(3) + b"\5\6")
    fw.call(sym("apply_rumble"), PACKET)
    assert levels() == (bytes((5, 6)), bytes(3))
    # A two-second refresh extends only V2 and works across wrap.
    now = 0xfffff000
    request[4:8] = bytes((0, 0, 255, 1))
    request[31] = sum(request[2:31]) & 255
    cpu.mem_write(PACKET, bytes(request))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    now = (now + 2000) & 0xffffffff
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    now = (now + 2249) & 0xffffffff
    fw.call(sym("protocol_update"), BUFFER)
    assert levels() == (bytes(2), bytes((255, 1, 1)))
    now = (now + 1) & 0xffffffff
    fw.call(sym("protocol_update"), BUFFER)
    assert levels() == (bytes(2), bytes((0, 0, 1)))
    # An inactive device or an explicit output clear silences all four.
    now = 20000
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    assert levels() == (bytes(2), bytes((255, 1, 1)))
    fw.call(sym("clear_output"))
    assert levels() == (bytes(2), bytes((0, 0, 1)))
    fw.call(sym("dispatch_command"), PACKET, BUFFER + 2048)
    cpu.mem_write(state, status(active=0))
    fw.call(sym("protocol_update"), BUFFER)
    assert levels() == (bytes(2), bytes((0, 0, 1)))
    print("Frame priority, queue limits, idle notices and feedback timeout passed")


def check_reserved(fw):
    for op, capacity, result in ((0, 8, 0xfe), (16, 7, 0xff), (16, 8, 0)):
        fw.cpu.mem_write(PACKET, b"!" * 9)
        assert fw.call(sym("read_empty_group"), op, 0, 0, PACKET, capacity, BUFFER) == result
        size = 0 if result else 8
        assert fw.cpu.mem_read(BUFFER, 1) == bytes([size])
        assert fw.cpu.mem_read(PACKET, 9) == bytes(size) + b"!" * (9 - size)
    # The host's byte goes through the dry run injection, which makes it a truth value.
    for enabled in (0, 1, 2, 255, 0):
        fw.cpu.mem_write(BUFFER, bytes([enabled]))
        assert fw.call(sym("inject"), 8, 0x80, BUFFER, 1, PACKET, 0, BUFFER + 1) == 0
        assert fw.call(sym("dry_run")) == bool(enabled)
    print("Optional diagnostic groups and dry-run mode flag passed")


def check_events(fw):
    for round_number in range(2):
        for i in range(18):
            fw.cpu.mem_write(BUFFER, bytes(range(32)))
            fw.call(sym("queue_event"), 1, i, 2, round_number, BUFFER if i != 3 else 0, i + 10)
        assert fw.call(sym("event_poll"), PACKET, 31) == 0
        for i in range(2, 18):
            assert fw.call(sym("event_poll"), PACKET, 32) == 32
            data = fw.cpu.mem_read(PACKET, 32)
            n = min(i + 10, 22) if i != 3 else 0
            assert data[:8] == bytes((90, 165, 0x36, n + 4, 1, i, 2, round_number))
            assert data[8:8+n] == bytes(range(n))
            assert data[8+n:31] == bytes(23-n)
            assert data[31] == sum(data[2:31]) & 255
        assert fw.call(sym("event_poll"), PACKET, 32) == 0
    print("Event queue limit, 22-byte payload cap and wraparound passed")


def check_stream(fw):
    state = sym("test_stream")
    now = 0xfffffff0
    fw.stub(sym("ticks"), lambda: now, 0)
    for length in (0, 13, 23, 27, 255):
        now = 0xfffffff0
        fw.cpu.mem_write(state, struct.pack("<BxHH2xII4HB", 1, 100, 10, 5,
                                            0, 0xffff, 4, 3, 2, length))
        assert fw.call(sym("stream_active")) == 1
        assert fw.call(sym("stream_poll"), PACKET, 31) == 0
        assert fw.call(sym("stream_poll"), PACKET, 32) == 32
        frame = fw.cpu.mem_read(PACKET, 32)
        n = max(13, min(27, length))
        assert frame[:4] == bytes([90, 165, 0x3c, n])
        assert frame[4:17] == struct.pack("<BHI3H", 0x80, 0xffff, now, 100, 2, 3)
        assert frame[17:n+4] == bytes(range(12, n-1))
        assert frame[31] == sum(frame[2:31]) & 255
        now += 9
        assert fw.call(sym("stream_poll"), PACKET, 32) == 0
        now += 1
        assert fw.call(sym("stream_poll"), PACKET, 32) == 32
        assert fw.cpu.mem_read(PACKET + 5, 2) == bytes(2)
        now = 5
        assert fw.call(sym("stream_poll"), PACKET, 32) == 0
        assert fw.call(sym("stream_active")) == 0
    print("Test stream pacing, packet length, sequence and deadline wraparound passed")


def check_website_shortcut(fw):
    # Observe the report bytes only. No keyboard events leave the emulator.
    start, read = sym("start_website_shortcut"), sym("website_shortcut")
    now = 0xffffff00
    fw.stub(sym("ticks"), lambda: now, 0)
    assert not fw.call(read, PACKET)
    fw.call(start)
    keys = fw.cpu.mem_read(sym("website_keys"), 168)
    release = b"\x04" + bytes(13)
    previous = bytes(14)
    delays = {6: 100, 8: 80, 12: 200, 82: 150, 83: 20}
    for step in range(84):
        for _ in range(delays.get(step, 5)):
            now = (now + 1) & 0xffffffff
            assert fw.call(read, PACKET) == 1
            assert fw.cpu.mem_read(PACKET, 14) == previous
        previous = b"\x04" + keys[step*2:step*2+2] + bytes(11)
        assert fw.call(read, PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 14) == previous
    for _ in range(6):
        assert fw.call(read, PACKET)
    assert not fw.call(read, PACKET)
    fw.call(start)
    now += 500
    assert fw.call(read, PACKET)
    now += 501
    assert fw.call(read, PACKET)
    assert fw.cpu.mem_read(PACKET, 14) == release and not fw.call(read, PACKET)
    print("Website shortcut key timing, tick wrap and timeout release passed")


def check_identity(fw):
    info = fw.call(sym("device_info"))
    link = fw.call(sym("device_status"))
    calls = []
    fw.stub(sym("trace_log"), lambda fmt, chip, found, minimum: calls.append((found, minimum)), 4)

    def read(handler, command, expected):
        assert fw.call(handler, command, 0, 0, PACKET) == 32
        frame = fw.cpu.mem_read(PACKET, 32)
        assert frame[:5] == bytes((90, 165, command, 1, 0))
        assert frame[5:31] == expected.ljust(26, b"\0")
        assert frame[31] == sum(frame[2:31]) & 255

    identity = bytearray(field("DeviceInfo"))
    identity[0] = 0x82
    identity[span("DeviceInfo.main_version", 6)] = bytes.fromhex("287201020304")
    identity[span("DeviceInfo.revision", 4)] = bytes.fromhex("05040127")
    identity[span("DeviceInfo.serial", 13)] = bytes(range(13))
    fw.cpu.mem_write(info, bytes(identity))
    read(sym("get_product"), 15, b"\x82F5")
    read(sym("get_serial"), 4, bytes(range(13)))
    identity[span("DeviceInfo.name", 20)] = b"x" * 20
    fw.cpu.mem_write(info, bytes(identity))
    read(sym("get_product"), 15, b"\x82" + b"x" * 20)
    for mode in range(1, 7):
        minimum = 0x1038 if mode in (1, 3) else 0x0102
        for radio in (0, 1, minimum - 1, minimum, 0xffff):
            for transport in (0, 1, 2, 15):
                calls.clear()
                fw.cpu.mem_write(BUFFER, struct.pack("<H", radio))
                fw.call(sym("set_radio_version"), BUFFER)
                fw.cpu.mem_write(link, status(mode=mode, transport=transport, charging=2,
                                              percent=99, battery_step=5))
                result = bytearray(25)
                result[0:2] = bytes([0x82, transport if transport < 3 else 1])
                result[6:9] = b"\x45\x45\x01"
                result[10:12] = b"\x72\x28"
                result[14:16] = b"\x02\x01"
                result[18:20] = b"\x04\x03"
                result[22:25] = struct.pack(">HB", radio, 0x27)
                read(sym("get_versions"), 1, result)
                assert calls == ([(radio, minimum)] if 0 < radio < minimum else [])
    print("Device ID, full-length name, version encoding and radio warnings passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    for test in (check_keyboard, check_key_events, check_input_frames,
                 check_snapshots, check_polling, check_companion,
                 check_priority, check_controller, check_reserved,
                 check_events, check_stream, check_website_shortcut, check_identity):
        test(Firmware(elf))
