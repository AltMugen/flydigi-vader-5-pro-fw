"""Exercise the companion board protocol and startup timing without an SPI device."""
import sys
from pathlib import Path

from test_command import BUFFER, PACKET, Firmware
from elf import field, status, sym, symbols

MAIN_VERSION = field("DeviceInfo.main_version")
SERIAL = field("DeviceInfo.serial")


def frame(command, payload):
    packet = bytearray([0x5a, 0xa5, command, 32]) + payload.ljust(27, b"\0")
    packet.append(sum(packet[2:]) & 255)
    return packet


def check_identity(fw):
    def transfer(tx, size, rx, reply_size):
        assert size == reply_size == 32
        assert fw.cpu.mem_read(tx, 32) == expected
        fw.cpu.mem_write(rx, bytes(reply))

    info = bytes(range(SERIAL + 13))
    fw.cpu.mem_write(PACKET, info)
    fw.stub(sym("device_info"), lambda: PACKET, 0)
    fw.stub(sym("display_bus_transfer"), transfer, 4)
    version = PACKET + MAIN_VERSION
    serial = PACKET + SERIAL
    expected = frame(0x23, info[MAIN_VERSION:MAIN_VERSION + 2] + b"\x42" + info[SERIAL:])
    for ready in (0, 1, 2):
        reply = frame(0x23, bytes([4, 7, ready]))
        fw.cpu.mem_write(BUFFER, b"\xcc" * 3)
        assert fw.call(sym("board_version"), version, BUFFER, 66) == 1
        assert fw.cpu.mem_read(BUFFER, 3) == b"\x04\x07\xcc"
    for offset in range(32):
        reply = frame(0x23, b"\x04\x07\x01")
        reply[offset] ^= 1
        assert fw.call(sym("board_version"), version, BUFFER, 66) == 0
    for command, entry, args, contents in (
        (0x20, sym("board_select"), (4, 2, serial, 13), b"\x04\x02"),
        (0x22, sym("board_pair"), (2,), b"\x02"),
    ):
        expected = frame(command, contents)
        for answer in (0, 1, 2):
            reply = frame(command, bytes([answer]))
            assert fw.call(entry, *args) == (answer == 1)
        reply = frame(0x23, b"\x01")
        assert not fw.call(entry, *args)
    assert not fw.call(sym("board_select"), 4, 2, serial, 14)
    print("Board version, serial, checksum and pairing frames passed")


def check_display(fw):
    def transfer(tx, size, rx, reply_size):
        assert size == reply_size == 32 and fw.cpu.mem_read(tx, size) == expected
        fw.cpu.mem_write(rx, bytes(reply))

    def receive(rx, size, mode):
        assert size == 32 and mode == slow
        fw.cpu.mem_write(rx, bytes(reply))

    fw.stub(sym("display_bus_transfer"), transfer, 4)
    fw.stub(sym("display_bus_receive"), receive, 3)
    for enabled in (0, 1, 2, 255):
        display = bytes([3, 4, enabled, 76, 5])
        fw.cpu.mem_write(PACKET, display)
        expected = frame(0x32, display) if enabled < 2 else None
        for ack in (0, 1, 2):
            reply = frame(0x32, bytes([ack]))
            assert fw.call(sym("board_display"), PACKET) == (enabled < 2 and ack == 1)

    output = bytes(range(24))
    report = bytes(range(10, 20))
    fw.cpu.mem_write(PACKET, output)
    for send, slow in ((True, 0), (False, 0), (False, 1)):
        expected = frame(0x24, output) if send else None
        for fault in (None, "command", "checksum"):
            reply = frame(0x20 if fault == "command" else 0x24, report)
            if fault == "checksum":
                reply[31] ^= 1
            fw.cpu.mem_write(BUFFER, b"\xcc" * 11)
            assert fw.call(sym("board_exchange"), PACKET if send else 0, BUFFER, slow) == (fault is None)
            wanted = report if fault is None else b"\xcc" * 10
            assert fw.cpu.mem_read(BUFFER, 11) == wanted + b"\xcc"
    print("Display settings, output frames and polling passed")


def check_icons(fw):
    displays = []

    def display(state):
        displays.append(bytes(fw.cpu.mem_read(state, 5)))
        return accepted

    fw.stub(sym("device_status"), lambda: PACKET, 0)
    fw.stub(sym("companion_mode"), lambda: companion, 0)
    fw.stub(sym("companion_power"), lambda: remote_power, 0)
    fw.stub(sym("board_display"), display, 1)
    accepted = True
    remote_power = 0
    for mode, icon in enumerate((1, 1, 1, 2, 2, 3, 4, 1)):
        for companion in (0, 2):
            for transport in (0, 1, 2):
                fw.cpu.mem_write(PACKET, status(mode=mode, transport=transport, link=3,
                                                percent=0x26, battery_level=1))
                fw.call(sym("update_display"), 1)
                direct = mode in (1, 3)
                local = not transport or (direct and companion == 2)
                group = 0x10 if local else 0x20 if direct else 0x30
                link = 1 if direct and local else 3
                assert displays[-1] == bytes([group | icon, link, 1, 6, 2])

    # A failed transmission must be retried even when the display is unchanged.
    # start_display() answers how many displays the board has taken.
    # Like display_invalidate(), it has the same display sent again.
    assert fw.call(sym("start_display"), 2) == 48
    displays.clear()
    fw.call(sym("update_display"), 0)
    fw.call(sym("display_invalidate"))
    fw.call(sym("update_display"), 0)
    assert len(displays) == 2
    displays.clear()
    fw.call(sym("update_display"), 0)
    assert not displays
    fw.cpu.mem_write(PACKET, status(mode=7, transport=2, link=3, percent=0x26))
    accepted = False
    fw.call(sym("update_display"), 0)
    accepted = True
    fw.call(sym("update_display"), 0)
    fw.call(sym("update_display"), 0)
    assert len(displays) == 2 and displays[0] == displays[1]
    assert displays[0][3] == 2
    assert fw.call(sym("start_display"), 1) == 51
    remote_power = 2
    for startup, active, charging, cable, transport, enabled, battery in (
            (0, 0, 0, 0, 1, 1, 0x26),
            (1, 1, 0, 0, 1, 0, 0x26),
            (0, 0, 1, 0, 1, 0, 0x26),
            (0, 0, 0, 1, 1, 0, 0x26),
            (0, 1, 1, 1, 1, 1, 0x02),
            (0, 1, 1, 1, 2, 1, 0x26)):
        fw.cpu.mem_write(PACKET, status(mode=2, transport=transport, link=3, active=active,
                                        resume=startup, charging=charging, cable=cable,
                                        percent=6))
        fw.call(sym("update_display"), 1)
        assert displays[-1][2:] == bytes([enabled, battery, 1])
    print("Transport, link and battery icons and display retries passed")


def check_poll(fw):
    def transfer(out, report, wait):
        assert not out and wait == slow
        fw.cpu.mem_write(report, bytes(range(10)))
        return ok

    events = []
    fw.stub(sym("device_status"), lambda: PACKET, 0)
    fw.stub(sym("companion_mode"), lambda: companion, 0)
    fw.stub(sym("board_exchange"), transfer, 3)
    fw.stub(sym("display_invalidate"), lambda: events.append("invalidate"), 0)
    fw.stub(sym("monitor_sent"), lambda port: events.append(("tx", port)), 1)
    fw.stub(sym("monitor_received"), lambda port: events.append(("rx", port)), 1)
    fw.stub(sym("monitor_error"), lambda port: events.append(("error", port)), 1)
    for mode, transport, companion, slow in ((1, 1, 2, 0), (1, 1, 1, 1), (2, 0, 1, 0),
                                             (2, 1, 2, 1), (3, 0, 2, 1)):
        fw.cpu.mem_write(PACKET, status(mode=mode, transport=transport, link=1))
        for ok in (0, 1):
            events.clear()
            fw.cpu.mem_write(BUFFER, b"!" * 8)
            assert fw.call(sym("poll_board"), BUFFER) == ok
            # After a failure the display is sent again.
            assert events == [("tx", 0)] + ([("rx", 0)] if ok else [("error", 0), "invalidate"])
            wake = bytes([7, 1, 5, 6, 1, 2, 3, 4]) if ok else b"!" * 8
            assert fw.cpu.mem_read(BUFFER, 8) == wake
    print("Board polling speed, wake data, counters and failure invalidation passed")


def check_output_modes(fw):
    def probe(previous, version, model):
        assert previous == PACKET + MAIN_VERSION and model == 10
        if waits.count(10) != failures:
            return 0
        fw.cpu.mem_write(version, b"\x07\x31")
        return 1

    def select(group, action, serial, length):
        assert serial == PACKET + SERIAL and length == 13
        selections.append((group, action))

    waits, selections, pins, versions, pairings = [], [], [], [], []
    fw.cpu.mem_write(PACKET, bytes([10]))
    fw.stub(sym("board_pairing_begin"), lambda allowed: pairings.append(("begin", allowed)), 1)
    fw.stub(sym("board_pairing_wait"), lambda: pairings.append("wait"), 0)
    fw.stub(sym("board_pairing_stop"), lambda: pairings.append("stop"), 0)
    fw.stub(sym("device_info"), lambda: PACKET, 0)
    fw.stub(sym("device_status"), lambda: BUFFER, 0)
    fw.stub(sym("mode_pairing"), lambda mode: pairing, 1)
    fw.stub(sym("board_version"), probe, 3)
    fw.stub(sym("set_board_version"), lambda p: versions.append(bytes(fw.cpu.mem_read(p, 2))), 1)
    fw.stub(sym("board_select"), select, 4)
    fw.stub(sym("delay_ms"), waits.append, 1)
    fw.stub(sym("ticks"), lambda: 0xfffffff0, 0)
    fw.stub(sym("set_power_mode"), lambda value: pins.append(("mode", value)), 1)
    fw.stub(sym("set_board_power"), lambda value: pins.append(("power", value)), 1)
    fw.stub(sym("set_pin_mode"), lambda value: pins.append(("pin", value)), 1)
    for mode, group in enumerate((2, 2, 1, 4, 5), 1):
        for link, pairing in ((2, 2), (5, 2), (6, 2), (6, 1), (1, 2)):
            failures = 300 if link == 1 else 2
            fw.cpu.mem_write(BUFFER, status(mode=link))
            fw.call(sym("select_output"), mode, limit=20000)
            assert pins == [("mode", 3 if mode <= 3 else 0), ("power", 0),
                            ("pin", int(mode != 5)), ("power", 1)]
            assert waits == [500, 300] + [10] * failures
            assert versions == ([] if failures == 300 else [b"\x07\x31"])
            requested = pairing == 2 and (mode, link) in ((1, 2), (3, 5), (4, 6))
            assert selections == [(group, 2 if requested else 1)]
            assert fw.call(sym("board_output_mode")) == mode
            assert pairings == [("begin", int(group != 5))] + ["wait"] * requested
            for record in (pins, waits, versions, selections, pairings):
                record.clear()

    for mode in (7, 255):
        fw.call(sym("select_output"), mode)
    assert not pins and not selections and not pairings
    fw.call(sym("select_output"), 6)
    assert pins == [("mode", 3), ("power", 1)]
    assert fw.call(sym("board_output_mode")) == 6 and not pairings
    fw.call(sym("select_output"), 0)
    assert pins[-1] == ("power", 0)
    assert not waits and not selections and pairings == ["stop"]
    assert not fw.call(sym("board_output_mode"))
    print("Output modes, pairing eligibility and 300-attempt timeout passed")


def check_shutdown(fw):
    start = 0xfffffff0
    now, accepted, answers = start, False, False
    calls = []

    def select(group, action, serial, length):
        calls.append((group, action))
        return accepted

    for entry in (sym("set_power_mode"), sym("set_board_power")):
        fw.stub(entry, lambda value: None, 1)
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("board_select"), select, 4)
    fw.stub(sym("link_probe"), lambda version: calls.append("probe") or answers, 1)

    def poll(elapsed):
        nonlocal now
        now = (start + elapsed) & 0xffffffff
        calls.clear()
        fw.call(sym("poll_shutdown"))
        return calls[:]

    def event():
        """The type and length of the display's oldest event."""
        if not fw.call(sym("take_display_event"), BUFFER, BUFFER + 8, 4, BUFFER + 1):
            return None
        return bytes(fw.cpu.mem_read(BUFFER, 2))

    # Without a shutdown nothing is sent. The board gets 4 s to settle, and is
    # then told to switch off every 100 ms, 50 times if it keeps refusing.
    assert poll(5000) == [] and event() is None
    for refusals in (50, 3):
        now = start
        fw.call(sym("select_output"), 6)
        accepted = answers = False
        assert poll(0) == poll(3999) == []
        elapsed = 4000
        for _ in range(refusals):
            assert poll(elapsed) == [(3, 0)]
            assert poll(elapsed + 99) == []
            elapsed += 100
        accepted = True
        assert poll(elapsed) == ([] if refusals == 50 else [(3, 0)])
        # Then it is asked for its version until it answers, which is an event.
        for answers in (False, True):
            elapsed += 100
            assert poll(elapsed) == ["probe"] and poll(elapsed + 99) == []
            assert event() == (b"\2\0" if answers else None)
        assert poll(elapsed + 5000) == [] and event() is None
    print("Shutdown of the board, its delays, 50 refusals and the event passed")


def check_lights(fw):
    calls = []
    output = field("Inputs.output")
    pending = bytes(range(24))
    report = bytes(range(10, 20))

    def transfer(out, rx, slow):
        calls.append(bytes(fw.cpu.mem_read(out, 24)) if out else None)
        assert not slow
        fw.cpu.mem_write(rx, report)
        return ok

    fw.cpu.mem_write(BUFFER, status(mode=2))
    fw.stub(sym("device_status"), lambda: BUFFER, 0)
    fw.stub(sym("power_state"), lambda: power, 0)
    fw.stub(sym("board_indicator"), lambda: 1, 0)
    fw.stub(sym("board_output_mode"), lambda: mode, 0)
    fw.stub(sym("display_invalidate"), lambda: calls.append("invalidate"), 0)
    fw.stub(sym("update_display"), lambda force: calls.append("display"), 1)
    fw.stub(sym("board_exchange"), transfer, 3)
    fw.stub(sym("monitor_sent"), lambda port: calls.append("tx"), 1)
    fw.stub(sym("monitor_received"), lambda port: calls.append("rx"), 1)
    fw.stub(sym("monitor_error"), lambda port: calls.append("error"), 1)
    for mode, flags, power in ((1, 0, 0), (2, 1, 0), (3, 0, 1), (4, 0, 0)):
        enabled = mode in (1, 2, 3)
        feedback = report[8:] if enabled and not flags and not power else b"\0\0"
        fw.cpu.mem_write(BUFFER, status(mode=2, flags=flags))
        fw.cpu.mem_write(PACKET, b"!" * output + pending + b"\1")
        for ok in (False, True):
            calls.clear()
            fw.call(sym("display_poll"), PACKET)
            # The failed send consumes the outgoing report. The next poll only reads.
            assert calls == ["display", "tx", None if ok else pending] + (["rx"] if ok else ["error", "invalidate"])
            state = report[1:8] + b"\1\1" + feedback if ok else b"!" * 8 + bytes(3)
            assert fw.cpu.mem_read(PACKET, output + 25) == state + bytes([enabled]) + pending + b"\0"
    calls.clear()
    fw.call(sym("display_poll"), 0)
    assert calls == ["display"]
    print("One-shot board output, feedback gating and input validity passed")


def check_pairing_wait(fw):
    calls = []
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("board_pair"), lambda action: calls.append(action), 1)
    fw.stub(sym("device_info"), lambda: BUFFER, 0)
    fw.stub(sym("board_version"), lambda *args: calls.append("probe") or ready, 3)
    fw.stub(sym("update_display"), lambda force: calls.append("display"), 1)
    # Switching the board off drops a request that was not sent yet.
    fw.call(sym("request_pairing_display"))
    fw.call(sym("board_pairing_stop"))
    assert not fw.call(sym("board_pairing_service")) and not calls
    for ready in (0, 1):
        calls.clear()
        now = start = 0xffffff00
        fw.call(sym("request_pairing_display"))
        fw.call(sym("display_poll"), 0)
        assert calls == [2]
        for delay in (899, 900, 909, 910, 2999, 3000, 3001):
            calls.clear()
            now = start + delay
            fw.call(sym("display_poll"), 0)
            if delay > (900 if ready else 3000):
                assert calls == ["display"]
            else:
                assert calls == (["probe"] if delay in (900, 910, 2999) else [])
            if delay == 899:  # A second request during the wait is dropped.
                fw.call(sym("request_pairing_display"))
    # Switching the board off ends the wait too.
    now = start
    fw.call(sym("board_pairing_wait"))
    assert fw.call(sym("board_pairing_service")) == 1
    fw.call(sym("board_pairing_stop"))
    assert not fw.call(sym("board_pairing_service"))
    print("Pairing probes, timeout and tick wraparound passed")


def check_upload(fw):
    def transfer(tx, size, rx, reply_size):
        nonlocal index
        assert size == reply_size == 32
        chunk = data[24 * index:24 * (index + 1)]
        header = bytes([index, count, len(chunk)])
        assert fw.cpu.mem_read(tx, size) == frame(command, header + chunk)
        # Acknowledgements are matched by index alone after validating the frame.
        reply = frame(0x00, bytes([index + (index == 1 and fault == "index")]))
        if index == 1 and fault == "checksum":
            reply[31] ^= 1
        fw.cpu.mem_write(rx, bytes(reply))
        index += 1

    fw.stub(sym("display_bus_transfer_slow"), transfer, 4)
    for entry, command in ((sym("upload_animation"), 0x31), (sym("upload_colors"), 0x33)):
        for length in (0, 1, 23, 24, 25, 73, 24 * 255, 24 * 256, 24 * 256 + 1):
            data = bytes(i & 255 for i in range(length))
            fw.cpu.mem_write(PACKET, data)
            count = ((length + 23) // 24) & 255
            for fault in ([None, "checksum", "index"] if length == 73 else [None]):
                index = 0
                ok = fw.call(entry, PACKET, length, limit=160000)
                assert ok == (0 < length <= 24 * 255 and fault is None)
                assert index == (2 if fault else (count if length <= 24 * 256 else 256))
    print("Animation and color uploads, partial chunks and index overflow passed")


def check_stream_chunks(fw):
    data = bytes(range(30))
    fw.cpu.mem_write(PACKET, data)
    sent = []

    def transfer(tx, size, rx, reply_size):
        assert size == reply_size == 32
        part = data[index * 24:(index + 1) * 24]
        assert fw.cpu.mem_read(tx, size) == frame(0x33, bytes([index, 2, len(part)]) + part)
        sent.append(index)
        answer = frame(0, bytes([index ^ (fault == "index")]))
        answer[-1] ^= fault == "checksum"
        fw.cpu.mem_write(rx, bytes(answer))

    fw.stub(sym("display_bus_transfer"), transfer, 4)
    for fault in (None, "checksum", "index"):
        for index in (0, 1):
            assert fw.call(sym("upload_rgb_chunk"), PACKET, index) == (fault is None)
    assert not fw.call(sym("upload_rgb_chunk"), PACKET, 2)
    assert sent == [0, 1] * 3


def check_startup(fw):
    waits, updates, versions = [], [], []

    def probe(main, out, model):
        assert main == PACKET + MAIN_VERSION and model == 42
        versions.append(1)
        fw.cpu.mem_write(out, b"\x03\x19")
        return int(len(versions) > failures)

    def read(out):
        item = next(reports)
        if item is None:
            return 0
        fw.cpu.mem_write(out, bytes([0, *item, 0, 0, 0, 0]))
        return 1

    fw.stub(sym("delay_ms"), waits.append, 1)
    fw.stub(sym("device_info"), lambda: PACKET, 0)
    fw.cpu.mem_write(PACKET, b"\x2a")
    fw.stub(sym("board_version"), probe, 3)
    fw.stub(sym("set_board_version"), lambda p: updates.append(bytes(fw.cpu.mem_read(p, 2))), 1)
    fw.stub(sym("update_display"), lambda force: updates.append(force), 1)
    fw.stub(sym("poll_board"), read, 1)
    fw.stub(sym("companion_status"), lambda *args: updates.append(args), 3)
    awake, idle = (1, 2, 1), (1, 0, 0)
    for failures, samples, result in (
        (0, [awake] * 6, 1),
        (2, [idle] * 5 + [awake] * 3 + [None] + [awake] * 3, 1),
        (30, [idle, awake] * 15, 0),
        (1, [None] * 30, 0),
    ):
        waits.clear()
        versions.clear()
        updates.clear()
        reports = iter(samples)
        assert fw.call(sym("startup_indicator"), limit=8000) == result
        assert len(versions) == min(30, failures + 1)
        assert waits == [10] * failures + [20] * (len(samples) - result)
        assert updates == ([b"\x03\x19"] if failures < 30 else []) + [1] + [awake] * result
    for samples, result in (([idle] * 10, 1), ([idle, awake], 0), ([None], 0)):
        waits.clear()
        updates.clear()
        reports = iter(samples)
        assert fw.call(sym("check_wake_input")) == result
        assert waits == [20] * samples.count(idle)
        assert updates == ([awake] if awake in samples else [])
    print("Display startup retry limits, stable readings and wake polling passed")


def check_pairing(fw):
    actions = []
    fw.stub(sym("mark_paired"), lambda: actions.append("mark"), 0)
    fw.stub(sym("reset_current_pairing"), lambda: actions.append("reset"), 0)
    fw.stub(sym("request_pairing"), lambda radio, state: actions.append((radio, state)), 2)

    assert fw.call(sym("pairing_enabled")) == 0
    fw.call(sym("board_pairing_begin"), 1)
    assert fw.call(sym("pairing_enabled")) == 1
    changes = 0
    for code in range(256):
        actions.clear()
        kind, state = divmod(code, 16)
        fw.call(sym("handle_pairing_code"), code)
        if kind in (1, 3) and state < 4:
            changes += 1
            assert fw.call(sym("pairing_code")) == code
            expected = ["reset"] if state == 2 else ["mark"] if kind == 3 and state == 1 else []
            assert actions == expected + [(int(kind == 3), state)]
            actions.clear()
            fw.call(sym("handle_pairing_code"), code)
        assert not actions
        assert fw.call(sym("pairing_changes")) == changes
        assert fw.call(sym("pairing_repeats")) == changes

    # A new output forgets the last code, so the same one is acted on again.
    code = fw.call(sym("pairing_code"))
    actions.clear()
    fw.call(sym("board_pairing_begin"), 1)
    fw.call(sym("handle_pairing_code"), code)
    assert actions == [(1, code & 15)]
    actions.clear()

    fw.call(sym("board_pairing_stop"))
    assert fw.call(sym("pairing_enabled")) == 0

    # Muting pairing actions leaves both diagnostic counters active.
    fw.call(sym("board_pairing_begin"), 0)
    assert fw.call(sym("pairing_enabled")) == 0
    for i in range(300):
        fw.call(sym("handle_pairing_code"), 0x10 + i % 2)
        fw.call(sym("handle_pairing_code"), 0x10 + i % 2)
    assert not actions
    assert fw.call(sym("pairing_changes")) == fw.call(sym("pairing_repeats")) == 255
    print("All pairing codes, repeat suppression and saturating counters passed")


if __name__ == "__main__":
    elf = Path(sys.argv[1]).read_bytes()
    check_identity(Firmware(elf))
    check_display(Firmware(elf))
    check_icons(Firmware(elf))
    check_poll(Firmware(elf))
    check_output_modes(Firmware(elf))
    check_shutdown(Firmware(elf))
    check_lights(Firmware(elf))
    check_pairing_wait(Firmware(elf))
    check_upload(Firmware(elf))
    if "upload_rgb_chunk" in symbols(elf):
        check_stream_chunks(Firmware(elf))
    check_startup(Firmware(elf))
    check_pairing(Firmware(elf))
