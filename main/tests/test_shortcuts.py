"""Check shortcut masks and actions on an emulated controller."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

TABLE, ROW = sym("shortcuts"), 16
# ShortcutAction and ShortcutTrigger values from input/shortcuts.h.
FACTORY_RESET, SLOT, TURBO, EXTRA_TURBO, SHORT_PRESS = 1, 9, 10, 11, 0
EVENT = BUFFER + 512
HOME = 1 << 27
MENU = 1 << 24


def check_masks(fw):
    masks = []
    for i in range(41):
        row = fw.cpu.mem_read(TABLE + ROW * i, ROW)
        masks.append(sum(1 << key for key in row[:row[3]]))
    fw.call(sym("shortcuts_init"), limit=10000)
    assert list(struct.unpack("<41I", fw.cpu.mem_read((sym("combos") + 328), 164))) == masks
    for name in ("gesture.source", "gesture.target", "gesture.candidate", "gesture.direction",
                 "ignored"):
        assert fw.cpu.mem_read(sym("remap") + field("RemapState." + name), 1) == b"\xff"
    # With local mapping off, Mode and exactly one extra button are reported
    # as ignored, under the key of that button; the standard buttons held
    # with them do not count. A RemapEvent is kind, from, to in a byte each
    # (short enums).
    mode = 1 << 25
    ignored = []
    fw.stub(sym("on_remap"), lambda event: ignored.append(bytes(fw.cpu.mem_read(event, 3))), 1)

    def step(mask):
        fw.cpu.mem_write(BUFFER, struct.pack("<I", mask))
        return fw.call(sym("remap_update"), BUFFER, 0, 0, 1, 0, sym("on_remap") | 1, limit=5000)

    for mask in range(256):
        assert step(0) == 0
        ignored.clear()
        assert step(mode | (mask << 16) | 0xffff) == 0
        if mask.bit_count() == 1:
            key = mask.bit_length() + 13
            assert ignored == [bytes((0, key, key))]
        else:
            assert ignored == []
    print("41 shortcut masks and 256 combinations of extra buttons passed")


def check_shortcuts(fw):
    events = []
    masks = []
    fw.stub(sym("trace_log"), lambda fmt, index: None, 2)
    fw.stub(sym("settings"), lambda: BUFFER + 256, 0)
    for i in range(41):
        row = fw.cpu.mem_read(TABLE + ROW * i, ROW)
        masks.append(sum(1 << key for key in row[:row[3]]))
    # The detector reports each chord to its caller; record the table rows it names.
    sink = sym("on_shortcut")

    def record(event):
        index, trigger, action, argument = fw.cpu.mem_read(event, 4)
        assert bytes((trigger, action, argument)) == fw.cpu.mem_read(TABLE + ROW * index + 12, 3)
        events.append(index)

    fw.stub(sink, record, 1)
    handlers = BUFFER + 600
    fw.cpu.mem_write(handlers, struct.pack("<2I", sink | 1, sym("on_remap") | 1))
    local = BUFFER + 256 + field("Settings.global.local_mapping")
    fw.call(sym("shortcuts_init"), limit=10000)

    def step(mask, elapsed, valid=1):
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.buttons"), struct.pack("<I", mask))
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.buttons_valid"), bytes((valid,)))
        fw.call(sym("shortcuts_update"), elapsed, BUFFER + field("Inputs.controls"), fw.cpu.mem_read(local, 1)[0], handlers,
                limit=20000)

    def sequence(steps, expected):
        events.clear()
        step(0, 1, valid=0)
        for mask, elapsed in steps:
            step(mask, elapsed)
        step(0, 1)
        assert events == expected, (steps, events, expected)

    # Short presses trigger on release even at 1 ms, despite the 2 ms table entry.
    for duration in (1, 2, 399, 400):
        sequence([(HOME, duration)], [37] if duration < 400 else [])
    sequence([(HOME, 1999), (HOME, 1), (HOME, 2999), (HOME, 1), (HOME, 1000)], [38, 39])
    sequence([(HOME, 1), (HOME | MENU, 1), (HOME, 1)], [40])
    sequence([(HOME | MENU, 3000), (HOME, 1)], [1])

    for index, mask in enumerate(masks):
        row = fw.cpu.mem_read(TABLE + ROW * index, ROW)
        minimum, maximum, kind = struct.unpack_from("<IIB", row, 4)
        duration = maximum - 1 if kind == SHORT_PRESS else minimum
        if index == 39:
            sequence([(mask, duration)], [38, 39])
        else:
            sequence([(mask, duration)], [index])

    events.clear()
    step(HOME, 10)
    # Starting a real local binding cancels the pending Home tap.
    fw.cpu.mem_write(BUFFER + 256 + field("Settings.global.local_mapping"), b"\x01")
    step((1 << 25) | (1 << 16) | (1 << 4), 10)
    step(0, 1)
    assert not events
    print("41 shortcuts, tap and hold thresholds and overlapping buttons passed")


def check_factory_reset(fw):
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("settings"), lambda: BUFFER + 256, 0)
    fw.call(sym("shortcuts_init"), limit=10000)

    # The factory reset follows its pulse by 220 ms. A second chord while
    # one is pending is ignored; once it has been carried out, a new one
    # starts the delay again.
    resets = []
    pulses = []
    fw.stub(sym("request_reset"), resets.append, 1)
    fw.stub(sym("request_pulse"), pulses.append, 1)
    fw.cpu.mem_write(EVENT, bytes((0, SHORT_PRESS, FACTORY_RESET, 0)))
    # The delay runs without a sample of the buttons too.
    controls = BUFFER + field("Inputs.controls")
    fw.cpu.mem_write(BUFFER + field("Inputs.controls.buttons_valid"), bytes(1))
    for count in (1, 2):
        fw.call(sym("on_shortcut"), EVENT)
        fw.call(sym("on_shortcut"), EVENT)
        assert len(pulses) == count
        fw.call(sym("shortcuts_step"), 219, controls, 0)
        assert len(resets) == count - 1
        fw.call(sym("shortcuts_step"), 1, controls, 0)
        fw.call(sym("shortcuts_step"), 220, controls, 0)
        assert resets == [0xfd] * count
    print("Factory reset after its pulse, ignored repeat and a second reset passed")


def check_remapping(fw):
    mode = 1 << 25
    first = 1 << 16
    button_a = 1 << 4
    edits = []
    replies = []
    fw.stub(sym("settings"), lambda: BUFFER + 256, 0)
    fw.stub(sym("request_edit"), lambda p: edits.append(bytes(fw.cpu.mem_read(p, 4))), 1)
    fw.stub(sym("notify_mapping"), lambda: replies.append("report"), 0)
    fw.stub(sym("request_pulse"), lambda a, b, c: replies.append((a, b, c & 0xff)), 3)
    fw.cpu.mem_write(BUFFER + 256 + field("Settings.slot"), b"\x02")

    def step(mask, ms, axes=(0, 0, 0, 0), valid=True):
        fw.cpu.mem_write(BUFFER, struct.pack("<I4h", mask, *axes))
        enabled = fw.cpu.mem_read(BUFFER + 256 + field("Settings.global.local_mapping"), 1)[0]
        return fw.call(sym("remap_update"), BUFFER, BUFFER + 4, valid, ms, enabled,
                       sym("on_remap") | 1, limit=5000)

    def expect(operation, source, target):
        assert edits == [bytes((operation, 2, source, target))]
        assert replies == ["report", (0x808000, 200 << 16 | 200, 2)]
        edits.clear()
        replies.clear()
        assert step(0, 1) == 0

    assert step(mode | first | button_a, 1500) == 0 and not edits
    fw.cpu.mem_write(BUFFER + 256 + field("Settings.global.local_mapping"), b"\x01")
    for i in range(8):
        chord = mode | (first << i) | button_a
        assert step(chord, 1499) == 1 and not edits
        assert step(chord, 1) == 1
        assert step(chord, 1500) == 1
        expect(1, 14 + i, 0)

    assert step(mode | first, 100) == 0
    assert step(mode | button_a, 1500) == 1
    expect(1, 14, 0)
    for stick in range(2):
        for direction, xy in enumerate(((9829, 29490), (0, -32768), (-29490, 0), (32767, 0))):
            axes = [0] * 4
            axes[stick * 2:stick * 2 + 2] = xy
            assert step(mode | first, 1500, axes) == 1
            expect(4, 14, 4 * stick + direction)
    # Without a unique direction the extra button is mapped to itself.
    for axes, valid in (((0, 29489, 0, 0), True), ((9830, 29490, 0, 0), True),
                        ((0, 32767, -32768, 0), True), ((0, 32767, 0, 0), False)):
        assert step(mode | first, 1500, axes, valid) == 0
        expect(1, 14, 14)
    print("Local remapping, hold time, single-stick thresholds and feedback passed")


def check_turbo(fw):
    requests = []
    fw.stub(sym("settings"), lambda: BUFFER, 0)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("request_edit"), lambda p: requests.append(bytes(fw.cpu.mem_read(p, 4))), 1)
    fw.cpu.mem_write(BUFFER + field("Settings.slot"), b"\x03")
    targets = (9, 8, 255, 255, 5, 4, 3, 2, 1, 0, 12, 11, 13, 10)
    for enabled in (0, 1):
        fw.cpu.mem_write(BUFFER + field("Settings.global.local_mapping"), bytes((enabled,)))
        requests.clear()
        # THR, THL, RT, LT, RB, LB, Y, X, B, A and the D-pad, then M6 to M1, Z and C.
        for button in (15, 14, 13, 12, 11, 10, 8, 7, 5, 4, 3, 2, 1, 0):
            fw.cpu.mem_write(EVENT, bytes((0, SHORT_PRESS, TURBO, button)))
            fw.call(sym("on_shortcut"), EVENT)
        for button in range(23, 15, -1):
            fw.cpu.mem_write(EVENT, bytes((0, SHORT_PRESS, EXTRA_TURBO, button)))
            fw.call(sym("on_shortcut"), EVENT)
        expected = [bytes((2, 3, t, t)) for t in targets if t != 255]
        expected += [bytes((2, 3, t, 0)) for t in range(21, 13, -1)]
        assert requests == (expected if enabled else [])
    print("Turbo callbacks, disabled local edits and unmapped trigger IDs passed")


def check_slots(fw):
    pulses = []
    slots = []
    fw.stub(sym("settings"), lambda: BUFFER, 0)
    fw.stub(sym("request_pulse"), lambda pattern: pulses.append(pattern), 1)
    fw.stub(sym("request_slot"), lambda source, slot: slots.append((source, slot)), 2)
    fw.stub(sym("trace_log"), lambda: None, 0)
    for enabled in (0, 1):
        fw.cpu.mem_write(BUFFER + field("Settings.global.quick_switch"), bytes((enabled,)))
        for slot in range(4):
            fw.cpu.mem_write(EVENT, bytes((0, SHORT_PRESS, SLOT, slot)))
            fw.call(sym("on_shortcut"), EVENT)
        assert slots == ([(0, n) for n in range(4)] if enabled else [])
        assert pulses == ([3] * 4 if enabled else [])
    print("Quick-switch setting, four slot indices and confirmation pulse passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_masks(Firmware(elf))
    check_shortcuts(Firmware(elf))
    check_factory_reset(Firmware(elf))
    check_remapping(Firmware(elf))
    check_turbo(Firmware(elf))
    check_slots(Firmware(elf))
