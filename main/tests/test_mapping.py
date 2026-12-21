"""Run the mapping engine and the checks and edits of a stored mapping on the
Cortex-M3. tests/native takes the stages of the engine apart, where their
fields have names; here a whole profile runs through the built image."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

# Room for what a test hands to the mapping: the controller's state, a runtime
# and a stored mapping, which stays in place while the engine uses it.
CONTROLS, RUNTIME, RECORD = BUFFER + 0x200, BUFFER + 0x4000, BUFFER + 0x5000


def check_requests(fw):
    calls = []

    def load(data, size):
        calls.append((data, size))
        return 0

    fw.stub(sym("engine_init"), lambda: 0, 0)
    fw.stub(sym("engine_load"), load, 2)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.call(sym("mapping_init"))
    for count in (2, 5, 3, 4):
        for slot in range(count):
            fw.call(sym("mapping_enqueue"), slot, BUFFER + slot * 32, 10 + slot)
        fw.call(sym("mapping_drain"))
        assert calls == [(BUFFER + slot * 32 + 4, 6 + slot) for slot in range(min(4, count))]
        calls.clear()
    fw.call(sym("mapping_enqueue"), 2, BUFFER, 4)
    fw.call(sym("mapping_drain"))
    assert not calls
    print("Mapping request order, wraparound, overflow and four-byte header passed")


# The keys of the engine, as mapping/pad_keys.h numbers them, and the bit of
# Controls.buttons behind each digital one.
PAD_A, PAD_B, PAD_X, PAD_Y = range(4)
PAD_C, PAD_Z, PAD_M1, PAD_M2, PAD_M3, PAD_M4, PAD_M5 = range(14, 21)
BUTTON_ORDER = (4, 5, 7, 8, 10, 11, 6, 9, 14, 15, 0, 2, 3, 1, *range(16, 24))


def profile_record():
    """A version 10 mapping with something for every stage of the engine."""
    def action(kind, a=0, b=0):
        return bytes([kind, a & 255, b & 255, 0])

    def on(key, act, when=0):
        return bytes([key, 1, 0, 0, when]) + act

    bindings = [
        on(PAD_C, action(42, 127, -128)),   # the left stick
        on(PAD_Z, action(40, 20, -40)),     # moves the mouse
        on(PAD_M1, action(1, 4, 2)),        # a key with Shift
        on(PAD_M2, action(0, PAD_A), 1),    # a button on a tap
        on(PAD_M3, action(30, 7)),          # the macro
        on(PAD_M4, action(10, PAD_Y, 1)),   # turbo, 10 ms
        on(PAD_M5, action(20, 1)),          # the other layer while held
    ]
    steps = [(0, 0, action(0, PAD_B)), (5, 0, action(1, 9)),
             (8, 1, action(0, PAD_B)), (10, 1, action(1, 9))]
    macro = struct.pack("<BBHBB", 7, 0, 0, len(steps), 0) + b"".join(
        bytes([event]) + act + struct.pack("<H", time) for time, event, act in steps)
    # A media key from 400 of 1023 on the left trigger.
    zones = bytes([1, 1, 100, 255]) + action(3, 2) + bytes(3)
    layers = (struct.pack("<BBHHxx", 0, 0, len(bindings), 1) + b"".join(bindings) + macro + zones +
              struct.pack("<BBHHxx", 1, 0, 1, 0) + on(PAD_A, action(0, PAD_B)) + bytes(4))
    # The left stick inverted, and a grip motor that starts at half its curve.
    curves = (bytes([1, 12, 0, 0, 255, 255, 0]) + bytes(6) + b"\3" +
              bytes([8, 12, 1, 0, 0, 255, 255, 1, 128, 64]) + bytes(4))
    header = b"XMUL" + struct.pack("<IB3xHH8xI", 10, 1, 300, 200, 2)
    return bytes(4) + header + layers + curves + b"\xff\0"


def check_profile(fw):
    companion, feedback = BUFFER, BUFFER + 0x80
    write, read = fw.cpu.mem_write, fw.cpu.mem_read
    record = profile_record()
    write(RECORD, record)
    write(CONTROLS, bytes(field("Controls")))
    fw.call(sym("mapping_init"), limit=200000)
    fw.call(sym("mapping_enqueue"), 0, RECORD, len(record))

    def step(*keys, ms=1, sticks=(0, 0, 0, 0), lt=0, rumble=0):
        """The report of the gamepad and that of the keyboard and mouse."""
        write(CONTROLS, struct.pack("<IB", sum(1 << BUTTON_ORDER[key] for key in keys), 1))
        write(CONTROLS + field("Controls.sticks"), struct.pack("<4h3B", *sticks, lt, 0, 1))
        write(feedback, bytes([rumble, rumble]))
        fw.call(sym("mapping_update"), ms, companion, feedback, CONTROLS, limit=400000)
        buttons, *axes = struct.unpack("<H4h7B", read(CONTROLS + field("Controls.mapped"), 17))
        assert axes.pop() == 1
        return buttons, axes, bytes(read(CONTROLS + field("Controls.keyboard"), 14))

    def desktop(flags=0, modifiers=0, key=0, dx=0, dy=0, consumer=0):
        return struct.pack("<6BhhbBH", flags, modifiers, key, 0, 0, 0, dx, dy, 0, consumer, 0)

    rest = (0, [0] * 10, desktop())
    assert step() == rest

    # The curves: an inverted stick, and a motor between two points.
    assert step(PAD_X, sticks=(1000, -2000, 3, -4), rumble=128) == (
        1 << PAD_X, [-1000, 2000, 3, -4, 0, 0, 64, 128, 128, 128], desktop())
    assert step() == rest

    # Actions held with their key, and the empty report that lets go of them.
    assert step(PAD_M1) == (0, [0] * 10, desktop(4, 2, 4))
    assert step() == (0, [0] * 10, desktop(4))
    assert step(PAD_C) == (0, [127 * 256, -128 * 256] + [0] * 8, desktop())
    assert step(PAD_Z) == (0, [0] * 10, desktop(2, dx=1, dy=-2))
    assert step() == rest
    # A zone is entered 20 of 1023 past its edge.
    assert step(lt=104) == (0, [0] * 4 + [104] + [0] * 5, desktop())
    assert step(lt=105) == (0, [0] * 4 + [105] + [0] * 5, desktop(8, consumer=4))
    assert step() == (0, [0] * 10, desktop(8))

    # A tap acts when it ends, for 20 ms counted from that sample.
    assert step(PAD_M2) == rest
    assert [step()[0] for _ in range(25)] == [1 << PAD_A] * 19 + [0] * 6

    # The macro starts at time zero in the sample of its key.
    assert step(PAD_M3, ms=8) == (1 << PAD_B, [0] * 10, desktop())
    assert step(PAD_M3, ms=5) == (1 << PAD_B, [0] * 10, desktop(4, 0, 9))
    assert step(PAD_M3, ms=3) == (0, [0] * 10, desktop(4, 0, 9))
    assert step(PAD_M3, ms=2) == (0, [0] * 10, desktop(4))
    assert step(ms=30) == rest

    pulses = [step(PAD_M4, ms=5)[0] for _ in range(8)]
    assert pulses == [1 << PAD_Y] + [0, 0] + [1 << PAD_Y] * 2 + [0, 0] + [1 << PAD_Y]
    step()

    # The other layer binds A to B while its key is held.
    assert step(PAD_A)[0] == 1 << PAD_A
    step()
    step(PAD_M5)
    assert step(PAD_M5, PAD_A)[0] == 1 << PAD_B
    step(PAD_M5)
    step()
    assert step(PAD_A)[0] == 1 << PAD_A
    assert step() == rest
    print("A profile with curves, bindings, a macro, turbo, a zone and two layers passed")


def check_buttons(fw):
    mask = 0x305a5a
    runtime = RUNTIME
    for value, active in [(464, 0), (559, 0), (560, 1), (465, 1), (464, 0), (1023, 1)]:
        fw.cpu.mem_write(BUFFER + 8, struct.pack("<IHH", mask, value, 0))
        assert fw.call(sym("button_mask"), runtime, BUFFER) == mask | active << 22
        for key in range(24):
            assert fw.call(sym("button_down"), runtime, BUFFER, key) == ((mask | active << 22) >> key) & 1
    # Each trigger keeps its own state, in the runtime it was read for.
    fw.cpu.mem_write(BUFFER + 12, struct.pack("<HH", 0, 561))
    assert fw.call(sym("button_down"), runtime, BUFFER, 23)
    fw.cpu.mem_write(BUFFER + 14, struct.pack("<H", 500))
    assert fw.call(sym("button_mask"), runtime, BUFFER) == mask | 1 << 23
    print("Digital keys and independent trigger thresholds passed")


def check_gesture_bindings(fw):
    actions = []
    fw.stub(sym("activate_action"), lambda *args: actions.append(("press", *args)), 6)
    fw.stub(sym("deactivate_action"), lambda *args: actions.append(("release", *args)), 4)
    key, state = BUFFER + 64, BUFFER + 96
    config, runtime = BUFFER, BUFFER + 256
    # An unrelated binding comes first. Duplicate gestures take the first match.
    codes = [5, 3, 1, 2, 3]
    bindings = b"".join(bytes([when, 1, i, 0, 0]) for i, when in enumerate(codes))
    for count in range(6):
        fw.cpu.mem_write(key, bytes([17, count]) + bindings)
        for gesture in range(12):
            actions.clear()
            fw.cpu.mem_write(state + 4, bytes([gesture]))
            fw.call(sym("handle_gesture"), runtime, config, key, state, 273)
            when = {3: 2, 6: 1, 7: 3, 9: 2, 10: 3}.get(gesture)
            if when not in codes[:count]:
                assert not actions
                continue
            action = key + 3 + codes.index(when) * 5
            args = (runtime, config, action, 17)
            if gesture in (9, 10):
                assert actions == [("release", *args)]
            else:
                assert actions == [("press", *args, int(gesture == 6), 273)]
    print("Tap, long press and double press bindings and releases passed")


def check_zone_sizes(fw):
    cursor, sections = BUFFER + 256, BUFFER + 320
    for version in (7, 8, 10):
        action = 3 if version < 8 else 4
        trigger = b"\x01\x04" + bytes(4 * (action + 2))
        stick = b"\x01" + bytes(2 + 8 * (action + 3))
        data = 2 * trigger + 2 * stick
        fw.cpu.mem_write(BUFFER, data)
        for length in range(len(data) + 1):
            fw.cpu.mem_write(cursor, struct.pack("<II", BUFFER, BUFFER + length))
            assert fw.call(sym("take_zones"), cursor, version, sections) == (length == len(data))
            at, end = struct.unpack("<II", fw.cpu.mem_read(cursor, 8))
            assert BUFFER <= at <= end == BUFFER + length
        assert at == BUFFER + len(data)
    print("Trigger and stick zone sizes and truncated lists passed")


def check_geometry(fw):
    for maximum, margin in [(255, 5), (1023, 20)]:
        previous = 0
        for value in [0, margin, margin + 1, maximum, maximum - 1, maximum - 2 * margin, 0]:
            expected = min(max(previous, value - margin), value + margin)
            previous = fw.call(sym("zone_threshold"), value, previous, margin, maximum)
            assert previous == expected

    # Each bit represents one direction, starting with up, down, left and right.
    # At the boundary both adjacent directions can be active.
    vectors = [
        (0, 0, 0, 0, 0),
        (0, 32767, 1, 1, 1),
        (-32768, 0, 4, 4, 4),
        (0, -32768, 2, 2, 2),
        (1000, 403, 8, 8, 8),
        (1000, 404, 8, 8 | 32, 8 | 1),
        (1000, 405, 8, 32, 8 | 1),
        (-1000, 1000, 4 | 1, 16, 4 | 1),
        (-1000, -1001, 2, 64, 4 | 2),
        (1000, -2355, 2, 128, 8 | 2),
        (1000, -2356, 2, 128 | 2, 8 | 2),
        (1000, -2357, 2, 2, 2),
    ]
    for x, y, *masks in vectors:
        small, large = sorted([abs(x), abs(y)])
        radius = min(32767, large + small // 2)
        axes = x & 0xffffffff, y & 0xffffffff
        assert fw.call(sym("axis_ratio"), *axes) == radius * 255 // 32767
        for mode, expected in enumerate(masks + [0]):
            actual = sum(fw.call(sym("in_sector"), *axes, mode, i) << i for i in range(9))
            assert actual == expected
    print("Stick magnitude, sector boundaries and analog hysteresis passed")


def check_binding_edits(fw):
    button, turbo, stick = sym("xmul_set_button"), sym("xmul_set_turbo"), sym("xmul_set_stick")
    size = BUFFER + 3072
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def edit(data, function, *args, expected=None, status=0, limit=2048):
        write(BUFFER, data)
        write(size, struct.pack("<I", len(data)))
        assert fw.call(function, BUFFER, size, limit, *args, limit=50000) == status & 0xffffffff
        result = data if expected is None else expected
        assert read(size, 4) == struct.pack("<I", len(result))
        assert read(BUFFER, len(result)) == result

    for version in (5, 7, 8, 10):
        header = b"XMUL" + bytes([version]) + bytes(19) + bytes([2, 0, 0, 0])
        width = 4 if version >= 8 else 3
        macro = bytes([2, 3, 4, 5, 2, 0]) + bytes(range(2 * (width + 3)))
        zones = bytes([1, 1]) + bytes(width + 2) + bytes(3) if version >= 7 else b""

        def entry(source, kind, code, flags=0):
            return bytes([source, 1, 0, 0, 0, kind, code, flags]) + bytes(version >= 8)

        def profile(*entries, with_macro=True):
            first = struct.pack("<BBHHH", 0, 3, len(entries), int(with_macro), 7)
            second = struct.pack("<BBHHH", 1, 4, 1, 0, 3) + entry(5, 0, 10) + zones
            extras = (macro if with_macro else b"") + zones
            return header + first + b"".join(entries) + extras + second + b"\xff\0"

        other = entry(3, 0, 2)
        key = entry(5, 0, 1, 4)
        base = profile(other)
        larger = profile(other, key)
        edit(profile(with_macro=False), button, 5, 1, 4, expected=profile(key, with_macro=False))
        edit(base, button, 5, 1, 4, expected=larger, limit=len(larger))
        edit(base, button, 5, 1, 4, limit=len(larger) - 1, status=-2)
        edit(profile(key, other, key), turbo, 5, 7, expected=profile(other, entry(5, 10, 7, 5)))
        for axis in range(8):
            x, y = ((0, 127), (0, 129), (129, 0), (127, 0))[axis % 4]
            edit(larger, stick, 5, axis, expected=profile(other, entry(5, 42 + axis // 4, x, y)))
        edit(base, stick, 5, 8, status=-5)
        edit(base, turbo, 24, 0, status=-5)
        edit(profile(*([other] * 32)), turbo, 5, 0, status=-2)
        for length in range(28, 36 + len(other) + len(macro) + len(zones)):
            edit(base[:length], button, 5, 1, 0, status=-4)

    edit(bytes(28), turbo, 5, 0, status=-1)
    edit(b"XMUL" + bytes([5]) + bytes(23), turbo, 5, 0, status=-3)
    print("XMUL binding insertion, replacement, layer preservation and limits passed")


def check_binding(fw):
    binding = BUFFER + 1024
    target = binding + 4
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def query(data, expected, button=5, status=0):
        write(BUFFER, data)
        for result in (target, 0):
            write(binding, b"?" * 5)
            assert fw.call(sym("xmul_binding"), BUFFER, len(data), button, binding, result) == status & 0xffffffff
            kind, code = expected
            assert read(binding, 5) == struct.pack("<IB", kind, code if result else ord("?"))

    for version in (5, 7, 8, 10):
        header = b"XMUL" + bytes([version]) + bytes(19) + bytes([1, 0, 0, 0])

        def record(*groups):
            packet = header + struct.pack("<BBHHxx", 0, 0, len(groups), 0)
            for source, actions in groups:
                packet += bytes([source, len(actions), 0, 0])
                for action in actions:
                    packet += bytes([0, *action]) + bytes(version >= 8)
            return packet

        none = (0, 255)
        query(record(), none)
        query(record((5, [])), none)
        query(record((4, [(0, 1, 0)])), none)
        query(record((5, [(0, 14, 0)])), (1, 255))
        for side in range(2):
            for index, (x, y) in enumerate(((0, 1), (0, 128), (255, 0), (127, 0))):
                query(record((5, [(42 + side, x, y)])), (4, 4 * side + index))
            for x, y in [(0, 0), (1, 2)]:
                query(record((5, [(42 + side, x, y)])), (3, 255))

        # A diagonal or a neutral axis must not erase a previous direction.
        axes = (5, [(42, 0, 1), (43, 128, 0)])
        query(record(axes, (5, [(42, 255, 1), (43, 0, 0)])), (4, 6))
        query(record(axes, (5, [(42, 127, 0)])), (4, 3))

        # The last valid ID wins within the highest-priority action class.
        keys = (5, [(1, 2, 0), (0, 7, 0), (42, 3, 0)])
        query(record(keys), (1, 7))
        turbo = (5, [(10, 1, 0), (10, 4, 0), (10, 15, 0)])
        packet = record(turbo, keys)
        query(packet, (2, 4))
        for n in range(1, len(packet)):
            query(packet[:n], none, status=-1 if n < 28 else -4)
    query(bytes(28), none, status=-1)
    query(b"XMUL" + bytes(24), none, status=-3)
    assert fw.call(sym("xmul_binding"), BUFFER, 28, 24, binding, target) == 0xfffffffb
    print("XMUL binding priority, stick directions and optional target passed")


def check_grip_curves(fw):
    size = BUFFER + 3072
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def edit(data, limit, want, expected=None):
        write(BUFFER, data)
        write(size, struct.pack("<I", len(data)))
        assert fw.call(sym("xmul_set_grip"), BUFFER, size, limit, 73, limit=50000) == want & 0xffffffff
        result = data if expected is None else expected
        assert read(size, 4) == struct.pack("<I", len(result))
        assert read(BUFFER, len(result)) == result

    pair = b"".join(bytes([key, 12, 1, 0, 0, 255, 73]) + bytes(7) for key in (8, 9)) + b"\xff\0"
    keep = bytes([1, 2, 3, 4])
    old = bytes([9, 1, 5]) + keep + bytes([8, 0, 9, 0, 255, 0, 2, 0])
    for version in range(6, 11):
        header = b"XMUL" + bytes([version]) + bytes(19)
        empty = header + bytes(4)
        edit(empty, 58, 0, empty + pair)
        width = 4 if version >= 8 else 3
        entries = bytes([2, 1, 0, 0]) + bytes(width + 1)
        macro = bytes([0, 0, 0, 0, 2, 0]) + bytes(2 * (width + 3))
        zones = bytes([1, 2]) + bytes(2 * (width + 2)) + bytes(3) if version >= 7 else b""
        layer = struct.pack("<BBHHxx", 0, 0, 1, 1) + entries + macro + zones
        prefix = header + bytes([2, 0, 0, 0]) + layer * 2
        for n in range(28, len(prefix)):
            edit(prefix[:n], 2048, -4)
        expected = prefix + keep + pair
        edit(prefix + old, len(expected), 0, expected)
        edit(prefix + old, len(expected) - 1, -2)
        edit(prefix + keep + b"\x03\x0a\0", 2048, 0, expected)

    edit(empty[:27], 2048, -1)
    edit(bytes(28), 2048, -1)
    edit(b"XMUL" + bytes([5]) + bytes(23), 2048, -3)
    edit(empty + (bytes([1, 254]) + bytes(254)) * 8, 3000, -2)
    print("XMUL grip insertion, replacement, capacity and truncated layers passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_requests(Firmware(elf))
    check_profile(Firmware(elf))
    check_buttons(Firmware(elf))
    check_gesture_bindings(Firmware(elf))
    check_zone_sizes(Firmware(elf))
    check_geometry(Firmware(elf))
    check_grip_curves(Firmware(elf))
    check_binding(Firmware(elf))
    check_binding_edits(Firmware(elf))
