"""Run service commands in the MCU emulator with radio and motor outputs stubbed."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware
from elf import field, sym

INVALID = 0xfd
UNKNOWN = 0xfe


def inject(fw, group, operation, payload=b"", capacity=0):
    fw.cpu.mem_write(BUFFER, payload)
    fw.cpu.mem_write(PACKET, b"!" * 64)
    result = fw.call(sym("inject"), group, operation, BUFFER, len(payload),
                     PACKET, capacity, PACKET + 63)
    reply = fw.cpu.mem_read(PACKET, 64)
    size = reply[-1]
    assert size <= capacity and reply[size:63] == b"!" * (63 - size)
    return result, reply[:size]


def check_commands(fw):
    events, commands, pulses = [], [], []
    fw.stub(sym("output_command"), lambda cmd, ptr, n: commands.append((cmd, fw.cpu.mem_read(ptr, n))), 3)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("request_pulse"), lambda *words: pulses.append(struct.pack("<3I", *words)), 3)
    assert fw.call(sym("inject"), 8, 1, BUFFER, 2, PACKET, 0, 0) == INVALID
    assert inject(fw, 0xff, 1)[0] == UNKNOWN

    ranges = {1: (1, 2), 5: (0, 0), 6: (0, 1), 7: (0, 1), 8: (0, 1), 11: (0, 0),
              12: (0, 1), 13: (0, 5), 14: (0, 4), 15: (0, 1), 16: (0, 1), 17: (0, 0)}
    for op in range(19):
        for value in range(8):
            for detail in (0, 1):
                result, _ = inject(fw, 8, op, bytes([value, detail]))
                if op not in ranges:
                    assert result == UNKNOWN
                elif detail or not ranges[op][0] <= value <= ranges[op][1]:
                    assert result == INVALID
                else:
                    assert result == 0
                assert not events

    for cmd in (0x31, 0x3f):
        payload = bytes([cmd, 2, 9, 7])
        assert inject(fw, 8, 0x80, b"\x00", 1) == (0, b"\0")
        assert inject(fw, 8, 0x81, payload)[0] == INVALID
        assert inject(fw, 8, 0x80, b"\xff", 1) == (0, b"\1")
        assert inject(fw, 8, 0x81, payload[:-1])[0] == INVALID
        assert not commands
        assert inject(fw, 8, 0x81, payload)[0] == 0
        assert commands.pop() == (cmd, b"\x09\x07")

    pulse = struct.pack("<3B2HB", 1, 23, 45, 512, 321, 254)
    assert inject(fw, 7, 2, pulse[:-1])[0] == INVALID
    assert inject(fw, 7, 2, b"\2" + pulse[1:])[0] == INVALID
    assert not pulses
    assert inject(fw, 7, 2, pulse)[0] == 0
    assert struct.unpack_from("<3Bx2HB", pulses.pop()) == (1, 23, 45, 512, 321, 254)
    print("Service event ranges, dry-run commands and pulse layout passed")


def check_mapping(fw):
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("cache_active"), lambda: 0, 0)
    assert inject(fw, 4, 1, capacity=3) == (0xff, b"")
    assert inject(fw, 4, 0)[0] == UNKNOWN

    def version(out):
        fw.cpu.mem_write(out, struct.pack("<BBxxI", 3, 7, BUFFER))

    fw.stub(sym("mapping_info"), version, 1)
    for size in range(12):
        expected = b"\3\7build"[:size] if size >= 2 else b""
        assert inject(fw, 4, 2, b"build\0", size) == (0, expected)

    frame = bytes([0xff, 2, 4, 5, 6, 1, 0x80, 127, 3, 0x34, 0x12])
    assert inject(fw, 4, 3, frame[:-1])[0] == INVALID
    assert not fw.call(sym("take_keyboard"), BUFFER)
    for wheel in (b"", b"\xf8"):
        assert inject(fw, 4, 3, frame + wheel, 1) == (0, b"\x1e")
        assert fw.call(sym("take_keyboard"), BUFFER) == 1
        state = struct.unpack("<6BhhbBH", fw.cpu.mem_read(BUFFER, 14))
        assert state == (30, 2, 4, 5, 6, 1, -128, 127, -8 if wheel else 0, 3, 0x1234)
        assert not fw.call(sym("take_keyboard"), BUFFER)
    print("Mapping version bounds and one-shot keyboard and mouse reports passed")


def record(fw, calls, name, nargs=0):
    fw.stub(sym(name), lambda *args: calls.append((name,) + args), nargs)


def check_status(fw):
    calls = []
    for name in ("indicate_scan", "indicate_pairing", "indicate_disconnected", "indicate_connected",
                 "post_link_ready", "indicate_link", "refresh_indication", "clear_indication"):
        record(fw, calls, name)
    record(fw, calls, "status_extra", 1)
    record(fw, calls, "override_indication", 1)
    extra = {1: (2, "indicate_scan"), 2: (4, "indicate_pairing"), 3: (0, "indicate_disconnected"),
             4: (1, "indicate_connected"), 6: (1, "indicate_link"), 7: (4, "refresh_indication")}
    expected = {op: [("status_extra", value), (name,)] for op, (value, name) in extra.items()}
    expected.update({5: [("post_link_ready",)], 8: [("clear_indication",)]})
    for op, mode in zip(range(9, 14), (0, 1, 2, 4, 5)):
        expected[op] = [("override_indication", mode)]
    for op in range(16):
        result, reply = inject(fw, 9, op, b"\7", 8)
        assert (result, reply) == ((0, b"") if op in expected else (UNKNOWN, b""))
        assert calls == expected.get(op, [])
        calls.clear()
    print("Every status injection records its indication before it brings it up passed")


def check_requests(fw):
    calls = []

    def expect(group, op, payload, result, *made):
        assert inject(fw, group, op, payload, 8) == (result, b"")
        assert calls == list(made)
        calls.clear()

    for name, nargs in (("request_slot", 2), ("request_reset", 1), ("save_stick_calibration", 0),
                        ("request_mode", 1), ("override_battery", 2), ("clear_overrides", 0),
                        ("request_reboot", 0), ("status_percent", 1), ("signal_pairing", 0),
                        ("signal_connected", 0), ("request_pairing_display", 0),
                        ("request_pairing", 2), ("request_calibration", 0),
                        ("request_calibration_end", 0), ("request_haptics_reload", 1)):
        record(fw, calls, name, nargs)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("request_edit"), lambda edit: calls.append(("request_edit", fw.cpu.mem_read(edit, 4))), 1)
    fw.stub(sym("override_controls"),
            lambda flags, values, n: calls.append(("override_controls", flags, fw.cpu.mem_read(values, n))), 3)
    for group in (0, 5, 6, 10, 0x0f, 0x11):
        expect(group, 1, b"\1\1", UNKNOWN)

    # The requests to the settings.
    expect(1, 1, b"\3", INVALID)
    expect(1, 1, b"\3\2", 0, ("request_slot", 3, 2))
    expect(1, 2, b"", INVALID)
    expect(1, 2, b"\5", 0, ("request_reset", 5))
    expect(1, 3, b"", 0, ("save_stick_calibration",))
    expect(1, 4, b"", INVALID)
    for mode in range(8):
        if 1 <= mode <= 6:
            expect(1, 4, bytes([mode]), 0, ("request_mode", mode))
        else:
            expect(1, 4, bytes([mode]), INVALID)
    slot = fw.call(sym("settings")) + field("Settings.slot")
    fw.cpu.mem_write(slot, b"\2")
    expect(1, 5, b"\1\2\3\0", INVALID)
    for operation in range(6):
        for source, target in ((21, 7), (22, 7), (21, 8), (21, 13), (21, 14), (99, 99)):
            last = 7 if operation == 4 else 13
            edit = bytes([operation, source, target, 0, 0])
            if not 1 <= operation <= 4:
                expect(1, 5, edit, INVALID)
            elif operation == 3:
                expect(1, 5, edit, 0, ("request_edit", bytes([3, 2, source, 0])))
            elif source > 21 or target > last:
                expect(1, 5, edit, INVALID)
            else:
                expect(1, 5, edit, 0, ("request_edit", bytes([operation, 2, source, target])))
    fw.cpu.mem_write(slot, b"\4")
    expect(1, 5, b"\1\0\0\0\0", INVALID)
    expect(1, 6, b"\1", UNKNOWN)

    # The overrides of the sampled controls and battery.
    expect(2, 1, b"\x74\x0e", INVALID)
    expect(2, 1, b"\x74\x0e\2", 0, ("override_battery", 3700, 1))
    expect(2, 1, b"\x74\x0e\0", 0, ("override_battery", 3700, 0))
    expect(2, 2, b"", INVALID)
    expect(2, 2, b"\5", 0, ("override_controls", 5, b""))
    expect(2, 2, b"\5\1\2", 0, ("override_controls", 5, b"\1\2"))
    expect(2, 3, b"", 0, ("clear_overrides",))
    expect(2, 4, b"", UNKNOWN)

    # Power, pairing signals, the pairing request and the stick calibration.
    expect(0x0b, 1, b"", 0, ("request_reboot",))
    expect(0x0b, 2, b"", INVALID)
    expect(0x0b, 2, b"\7", 0, ("status_percent", 7))
    expect(0x0b, 2, b"\x0b", 0, ("status_percent", 10))
    expect(0x0b, 3, b"", UNKNOWN)
    expect(0x0e, 1, b"", 0, ("signal_pairing",))
    expect(0x0e, 2, b"", 0, ("signal_connected",))
    expect(0x0e, 3, b"", INVALID)
    expect(0x0e, 3, b"\0", 0)
    expect(0x0e, 4, b"", UNKNOWN)
    expect(0x10, 1, b"", 0, ("request_pairing_display",))
    expect(0x10, 2, b"\0", INVALID)
    for transport in range(4):
        for link in range(5):
            if transport <= 2 and link <= 3:
                expect(0x10, 2, bytes([transport, link]), 0, ("request_pairing", transport, link))
            else:
                expect(0x10, 2, bytes([transport, link]), INVALID)
    expect(0x10, 3, b"", UNKNOWN)
    expect(3, 1, b"", 0, ("request_calibration",))
    expect(3, 2, b"", 0, ("request_calibration_end",))
    expect(3, 3, b"", UNKNOWN)

    # The haptic reload takes the groups that HapticReload names, and 3.
    expect(7, 1, b"", INVALID)
    for group in range(256):
        if group in (1, 2, 3, 255):
            expect(7, 1, bytes([group]), 0, ("request_haptics_reload", group))
        else:
            expect(7, 1, bytes([group]), INVALID)
    expect(7, 3, b"", UNKNOWN)
    print("Injection ranges of the settings, overrides, power, pairing and calibration passed")


def check_lighting(fw):
    now = 0xffffff00
    forced = []
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("force_display"), forced.append, 1)
    fw.stub(sym("start_display"), lambda mode: 42, 1)
    fw.call(sym("indication_init"))
    assert fw.call(sym("transition_busy")) == 0
    fw.call(sym("indicate_after"), 0)
    # indication.c has no getter for its state, so the test reads it in memory.
    duration = sym("indication") + field("Indication.transition.duration")
    assert fw.cpu.mem_read(duration, 2) == b"\1\0"
    fw.call(sym("indicate_now"))
    assert fw.call(sym("transition_busy")) == 1
    now = (now + 3999) & 0xffffffff
    assert fw.call(sym("transition_busy")) == 1
    now += 1
    assert fw.call(sym("transition_busy")) == 0
    fw.call(sym("mute_output"), 1)
    fw.call(sym("mute_output"), 0)
    assert forced == [0]
    for i, rgb in enumerate((0, 0x00ff00, 0xff0000, 0x0000ff, 0xffffff, 0)):
        fw.call(sym("test_color"), i)
        colors = sym("indication") + field("Indication.test")
        assert fw.cpu.mem_read(colors, 31) == b"\1" + rgb.to_bytes(3, "big") * 10
    print("Lighting deadlines across tick rollover, mute and ten-LED factory colors passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_commands, check_mapping, check_status, check_requests, check_lighting):
        check(Firmware(image))
