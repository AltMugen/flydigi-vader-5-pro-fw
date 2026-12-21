"""Exercise the controller side of the mapping interface on the Cortex-M3."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

INPUTS = BUFFER + 512
CONTROLS = INPUTS + field("Inputs.controls")
# Room for a runtime, a configuration and a layer that a test hands to the
# mapping stages itself, apart from those of the engine.
RUNTIME, CONFIG, LAYER = BUFFER + 0x4000, BUFFER + 0x4400, BUFFER + 0x4800


def engine_parts(fw):
    """The runtime, configuration and layer of the engine, as engine_load()
    hands them to the loader. The engine must have been set up."""
    parts = []
    hook = fw.stub(sym("load_mapping"), lambda *args: parts.append(args[:3]) or 0, 5)
    assert fw.call(sym("engine_load"), BUFFER, 1) == 5
    fw.cpu.hook_del(hook)
    return parts[0]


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
            fw.call(sym("mapping_enqueue"), slot, BUFFER + slot * field("MacroPlayer"), 10 + slot)
        fw.call(sym("mapping_update"), 1, 0, 0, 0)
        assert calls == [(BUFFER + slot * field("MacroPlayer") + 4, 6 + slot) for slot in range(min(4, count))]
        calls.clear()
    fw.call(sym("mapping_enqueue"), 1, 0, 64)
    fw.call(sym("mapping_enqueue"), 2, BUFFER, 4)
    fw.call(sym("mapping_drain"))
    assert not calls
    print("Mapping request order, wraparound, overflow and four-byte header passed")


# The bit of Controls.buttons behind each digital key of the engine.
BUTTON_ORDER = (4, 5, 7, 8, 10, 11, 6, 9, 14, 15, 0, 2, 3, 1, *range(16, 24))


def check_frames(fw):
    pressed = sum(1 << key for key, bit in enumerate(BUTTON_ORDER) if 0x12345678 >> bit & 1)

    def step(sample, frame, elapsed):
        assert elapsed == 7
        assert struct.unpack("<4hI2H6h4B", fw.cpu.mem_read(sample, 32)) == (
            -32768, 32767, 50, -40, pressed,
            *(1023 if v == 255 else v * 4 for v in (travel, 255 - travel)),
            1, 2, 3, -4, -5, -6, 10, 11, 12, 13)
        assert fw.cpu.mem_read(frame, field("FrameResult")) == bytes(field("FrameResult"))
        fw.cpu.mem_write(frame, struct.pack("<4h3H", 5, 6, -7, -8, 0x55aa, output, 1023 - output))
        fw.cpu.mem_write(frame + field("FrameResult.extra.feedback"), bytes((17, 18, 19, 20)))
        return error

    def reports(out, held):
        assert fw.cpu.mem_read(out, 14) == bytes(14)
        assert fw.cpu.mem_read(held + field("FrameResult.extra.feedback") - field("FrameResult.extra"),
                               4) == bytes((17, 18, 19, 20))
        fw.cpu.mem_write(out, bytes(range(14)))

    fw.stub(sym("engine_step"), step, 3)
    fw.stub(sym("make_reports"), reports, 2)
    fw.cpu.mem_write(CONTROLS, struct.pack("<IBx4h", 0x12345678, 1, -32768, 32767, 50, -40))
    fw.cpu.mem_write(CONTROLS + field("Controls.gyro"), struct.pack("<6hB4B", 1, 2, 3, -4, -5, -6, 1, 10, 11, 12, 13))
    assert fw.call(sym("mapping_apply"), 0, 7) == 2
    cases = [(value, 0) for value in range(1024)] + [(1023, 5)]
    for output, error in cases:
        travel = output & 255
        fw.cpu.mem_write(CONTROLS + field("Controls.lt"), bytes((travel, 255 - travel, 1)))
        fw.cpu.mem_write(CONTROLS + field("Controls.mapped"), b"\xcc" * 32)
        assert fw.call(sym("mapping_apply"), CONTROLS, 7) == error
        result = fw.cpu.mem_read(CONTROLS + field("Controls.mapped"), 32)
        if error:
            assert result == b"\xcc" * 32
        else:
            assert struct.unpack_from("<H4h7B", result) == (
                0x55aa, 5, 6, -7, -8, output >> 2, (1023 - output) >> 2, 17, 18, 19, 20, 1)
            assert result[18:] == bytes(range(14))
    print("All 8-bit trigger inputs and 10-bit outputs, motion data and engine errors passed")


def check_feedback(fw):
    def step(sample, frame, elapsed):
        fw.cpu.mem_write(frame + field("FrameResult.extra.feedback"), b"\x23\x42")
        return 0

    fw.stub(sym("engine_load"), lambda data, size: 0, 2)
    fw.stub(sym("engine_step"), step, 3)
    fw.call(sym("mapping_enqueue"), 0, BUFFER, 16)
    for remote in (0, 1):
        for left, right in ((0, 0), (0, 7), (12, 0), (100, 200)):
            fw.cpu.mem_write(INPUTS + field("Inputs.feedback.left"), bytes((left, right)))
            fw.cpu.mem_write(INPUTS + field("Inputs.companion.feedback"), bytes((right, left, remote)))
            fw.call(sym("mapping_update"), 1, INPUTS + field("Inputs.companion"),
                    INPUTS + field("Inputs.feedback"), CONTROLS)
            a, b = (right, left) if remote else (left, right)
            assert fw.cpu.mem_read(INPUTS + field("Inputs.feedback.active"), 1)[0] == bool(a | b)
            assert fw.cpu.mem_read(CONTROLS + field("Controls.left"), 4) == (
                bytes((a, b, 0, 0)) if remote else bytes((a, b, a, b)))
            assert fw.cpu.mem_read(CONTROLS + field("Controls.mapped.left"), 2) == bytes((35 if a else 0, 66 if b else 0))
    print("Local and companion feedback selection, including independent mute, passed")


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
    assert fw.cpu.mem_read(runtime + field("MappingRuntime.trigger_down"), 2) == b"\0\1"

    fw.call(sym("reset_button"), BUFFER)
    for now, (down, edge, changed) in enumerate([
            (0, 0, 0), (1, 1, 1), (1, 2, 1), (1, 2, 0),
            (0, 3, 1), (1, 1, 1), (0, 3, 1), (0, 0, 1)]):
        fw.cpu.mem_write(BUFFER + 6, bytes([down]))
        assert fw.call(sym("update_edge"), BUFFER, now) == changed
        assert fw.call(sym("button_edge"), BUFFER, edge)
        if edge == 1:
            assert fw.cpu.mem_read(BUFFER, 4) == struct.pack("<I", now)
    print("Digital keys, independent trigger thresholds and press edges passed")


def check_gestures(fw):
    config, runtime, layer = BUFFER, BUFFER + 64, LAYER
    key = 17
    state = runtime + key * field("ButtonState")
    bit = 1 << key
    fw.cpu.mem_write(config + field("MappingConfig.double_ms"), struct.pack("<H", 150))
    fw.cpu.mem_write(layer + field("MappingLayer.mapped"), struct.pack("<I", bit))
    fw.cpu.mem_write(layer + field("MappingLayer.keys") + key, b"\x34")  # Gestures, long and double press

    def sample(time, down, gesture, changed=1, pending=True):
        fw.cpu.mem_write(runtime + field("MappingRuntime.buttons"), struct.pack("<I", bit if down else 0))
        fw.cpu.mem_write(state + field("ButtonState.down"), bytes([down]))
        assert fw.call(sym("update_buttons"), runtime, config, layer, time & 0xffffffff) == changed
        assert fw.cpu.mem_read(state + field("ButtonState.gesture"), 1)[0] == gesture
        assert fw.cpu.mem_read(runtime + field("MappingRuntime.pending"), 4) == struct.pack("<I", bit if pending else 0)

    # The tap timeout counts from the first press, including across timer wrap.
    start = 0xffffffc0
    sample(start, 1, 1)
    sample(start + 75, 0, 5)
    sample(start + 76, 0, 5)
    sample(start + 149, 0, 5, 0)
    sample(start + 150, 0, 6)
    sample(start + 151, 0, 0, pending=False)

    sample(200, 1, 1)
    sample(201, 1, 2)
    sample(220, 0, 5)
    sample(280, 1, 7)
    sample(281, 1, 8)
    sample(290, 0, 10)
    sample(291, 0, 0, pending=False)

    sample(320, 1, 1)
    sample(321, 1, 2)
    sample(619, 1, 2, 0)
    sample(620, 1, 3)
    sample(621, 1, 4)
    sample(750, 0, 9)
    sample(751, 0, 0, pending=False)
    print("Pending gestures, double-press timeout, timer wrap and fixed hold threshold passed")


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


def check_actions(fw):
    fw.call(sym("events_init"), BUFFER)
    for i in range(32):
        delay = 0xffff if i % 3 == 0 else 25
        assert fw.call(sym("schedule_action"), BUFFER, i, i + 1, 7, delay)
    assert not fw.call(sym("add_event"), BUFFER, 1, 2, 3)
    fw.call(sym("compact_events"), BUFFER)
    fw.call(sym("clear_layer_events"), BUFFER)
    assert fw.call(sym("add_event"), BUFFER, 42, 2, 3)
    expected = [i for i in range(32) if i % 3 and i not in (20, 21)] + [42]
    assert fw.cpu.mem_read(BUFFER + 256, 1)[0] == len(expected)
    assert list(fw.cpu.mem_read(BUFFER, len(expected) * 8)[::8]) == expected
    fw.call(sym("clear_events"), BUFFER)
    assert not fw.cpu.mem_read(BUFFER + 256, 1)[0]

    fw.call(sym("clear_buttons"), BUFFER)
    for _ in range(256):
        fw.call(sym("hold_button"), BUFFER, 23)
    assert fw.cpu.mem_read(BUFFER + 215, 1)[0] == 255
    fw.call(sym("hold_button"), BUFFER, 0)
    for _ in range(254):
        fw.call(sym("release_button"), BUFFER, 23)
    assert struct.unpack("<I", fw.cpu.mem_read(BUFFER + 216, 4))[0] == (1 << 23) | 1
    fw.call(sym("release_button"), BUFFER, 23)
    fw.call(sym("release_button"), BUFFER, 23)
    assert struct.unpack("<I", fw.cpu.mem_read(BUFFER + 216, 4))[0] == 1
    print("Event queue bounds, order, layer changes and shared button holds passed")


def check_mapped_actions(fw):
    press, release = sym("press_action"), sym("release_action")
    action = BUFFER + 1024
    held = BUFFER + field("MappingRuntime.outputs")
    read = fw.cpu.mem_read

    def apply(entry, kind, code, value=0):
        fw.cpu.mem_write(action, bytes((kind, code, value, 0)))
        return fw.call(entry, BUFFER, action)

    def keyboard(keys, modifiers):
        assert read(held + field("HeldOutputs.keyboard"), 12) == bytes(keys).ljust(10, b"\0") + bytes((len(keys), modifiers))
        assert read(held + field("HeldOutputs.has_keyboard"), 1)[0] == bool(keys or modifiers)

    assert not apply(press, 0, 24)
    assert not apply(press, 30, 0)
    for code in (4, 5, 6, 6):
        assert apply(press, 1, code, 3)
    keyboard([4, 5, 6], 3)
    for code in (5, 6):
        assert apply(release, 1, code, 3)
        keyboard([4, 6], 3)
    for code in (4, 6, 6):
        assert apply(release, 1, code, 3)
    keyboard([], 0)

    for code in (0, 255):
        assert apply(press, 1, code, 0x80)
        keyboard([], 0x80)
        assert apply(release, 1, code, 0x80)
    for code in range(1, 12):
        assert apply(press, 1, code)
    keyboard(range(1, 11), 0)

    for button in (0, 7):
        assert apply(press, 2, button)
    for button, active in ((0, 1), (7, 0)):
        assert apply(release, 2, button)
        assert read(held + field("HeldOutputs.has_mouse"), 1)[0] == active

    for value in range(256):
        assert apply(press, 44, value)
        assert struct.unpack("<H", read(held + field("HeldOutputs.analog.left_trigger"), 2))[0] == (1023 if value == 255 else 4 * value)
        assert read(held + field("HeldOutputs.force_lt"), 1)[0] == 1
    assert apply(release, 44, 0)
    assert read(held + field("HeldOutputs.analog.left_trigger"), 2) == bytes(2) and read(held + field("HeldOutputs.force_lt"), 1)[0] == 0

    # A media key holds its code; a release leaves 255 behind.
    media, has_media = held + field("HeldOutputs.media"), held + field("HeldOutputs.has_media")
    assert apply(press, 3, 0x42) and read(media, 1) == b"\x42" and read(has_media, 1) == b"\1"
    assert apply(release, 3, 0x42) and read(media, 1) == b"\xff" and read(has_media, 1) == b"\0"

    # Each analog action holds its values while pressed, and a stick or a
    # trigger takes over its axis. A release clears them, and that of a move
    # also drops the remainder of the mouse.
    analog, flags = held + field("HeldOutputs.analog"), held + field("HeldOutputs.has_analog")
    sums = BUFFER + field("MappingRuntime.mouse_x")
    layout = "<7bxHH2B"  # move x and y, scroll, both sticks, both triggers, motion
    x, y, trigger = -75, 76, 181 * 4
    for kind, values, force in [(40, {0: x, 1: y}, None), (41, {2: x}, None),
                                (42, {3: x, 4: y}, 0), (43, {5: x, 6: y}, 1),
                                (44, {7: trigger}, 2), (45, {8: trigger}, 3),
                                (46, {9: x & 255, 10: y}, None)]:
        assert apply(press, kind, x & 255, y)
        assert struct.unpack(layout, read(analog, 14)) == tuple(values.get(i, 0) for i in range(11))
        assert read(flags, 6) == bytes([1, 0] + [int(i == force) for i in range(4)])
        fw.cpu.mem_write(sums, struct.pack("<hh", 5, -6))
        assert apply(release, kind, x & 255, y)
        assert read(analog, 14) == bytes(14) and read(flags, 6) == bytes(6)
        assert read(sums, 4) == (bytes(4) if kind == 40 else struct.pack("<hh", 5, -6))
    assert not apply(release, 30, 0)
    print("Shared keys, modifier counts, keyboard capacity, mouse, media and analog actions passed")


def check_activation(fw):
    config, runtime, action = CONFIG, BUFFER, BUFFER + 1024
    queue = runtime + field("MappingRuntime.events")

    def activate(kind, code, value=0, pulse=True):
        fw.cpu.mem_write(action, bytes((kind, code, value, 0)))
        fw.cpu.mem_write(queue, bytes(258))
        fw.call(sym("activate_action"), runtime, config, action, 7, pulse, 1)
        count = fw.cpu.mem_read(queue + field("ActionQueue.count"), 1)[0]
        return list(struct.iter_unpack("<BBBxHBB", fw.cpu.mem_read(queue, count * 8)))

    assert activate(0, 4) == [(2, 4, 7, 20, 0, 0)]
    assert activate(1, 5, 3) == [(3, 5, 7, 20, 1, 3)]
    assert activate(2, 2) == [(3, 2, 7, 20, 2, 0)]
    assert activate(3, 104) == [(3, 104, 7, 20, 3, 0)]
    assert activate(40, 32, 16) == [(3, 0, 7, 20, 40, 0)]
    assert not activate(1, 6, pulse=False)
    assert activate(20, 3) == [(20, 3, 7, 0, 0, 0)]
    assert activate(21, 2) == [(21, 2, 7, 0, 0, 0)]
    start = (10, 2, 7, 0, 0, 0)
    assert activate(30, 2, pulse=False) == [start]
    assert activate(30, 2) == [start, (11, 2, 7, 20, 0, 0)]
    print("Pulse durations, key modifiers, layer events and macro start/stop passed")


def check_macros(fw):
    config, runtime, macro = BUFFER, BUFFER + 64, BUFFER + 1024
    player, out, layer = runtime + field("MappingRuntime.players"), runtime + field("MappingRuntime.outputs"), LAYER
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    write(config + field("MappingConfig.version"), struct.pack("<I", 10))
    write(layer + field("MappingLayer.macro_count"), struct.pack("<H", 1))
    write(layer + field("MappingLayer.macro_index"), struct.pack("<I", macro))

    def start(mode, steps, source=17):
        write(macro, struct.pack("<BBHBB", 7, mode, 20, len(steps), 0))
        for i, (time, event, kind, code) in enumerate(steps):
            write(macro + 6 + i * 8, struct.pack("<BBB3xH", event, kind, code, time))
        fw.call(sym("start_macro"), runtime, config, layer, 7, source)
        assert read(player, 2) == bytes([7, 1])

    def tick(elapsed, state, held, keys=0):
        fw.call(sym("run_macros"), runtime, config, layer, out, elapsed)
        assert read(player + field("MacroPlayer.active"), 1)[0] == state
        assert struct.unpack("<I", read(player + field("MacroPlayer.held"), 4))[0] == held
        assert read(out + field("HeldOutputs.keyboard.count"), 1)[0] == keys

    # A zero-duration button press remains visible for exactly one frame.
    start(0, [(0, 0, 0, 5)])
    tick(8, 2, 32)
    tick(1, 0, 0)

    # The first frame starts at zero. A second owner must not restart the sequence.
    steps = [(0, 0, 0, 2), (5, 0, 1, 4), (8, 1, 0, 2), (10, 1, 1, 4)]
    start(1, steps)
    tick(8, 2, 4)
    tick(5, 2, 4, 1)
    fw.call(sym("start_macro"), runtime, config, layer, 7, 42)
    assert struct.unpack("<Q", read(player + field("MacroPlayer.owners"), 8))[0] == (1 << 42) | (1 << 17)
    fw.call(sym("remove_macro_owner"), runtime, config, layer, 7, 17)
    tick(3, 2, 0, 1)
    tick(2, 3, 0)
    tick(19, 3, 0)
    tick(1, 2, 4)
    fw.call(sym("remove_macro_owner"), runtime, config, layer, 7, 42)
    tick(1, 0, 0)

    start(2, steps)
    tick(1, 2, 4)
    fw.call(sym("stop_macro"), runtime, config, layer, 7)
    tick(5, 2, 4, 1)
    tick(5, 0, 0)

    start(3, [(0, 0, 1, 9)])
    tick(1, 2, 0, 1)
    tick(100, 2, 0, 1)
    fw.call(sym("stop_macro"), runtime, config, layer, 7)
    tick(1, 0, 0)
    print("Macro ownership, timed steps, repeat delay, hold and cancellation passed")


def check_engine(fw):
    calls, parts = [], []
    fw.stub(sym("tilt_reset"), lambda: None, 0)
    fw.stub(sym("clear_layer"), lambda target: calls.append(("clear", target)), 1)
    fw.stub(sym("curves_init"), lambda: calls.append("curves"), 0)
    fw.stub(sym("load_mapping"), lambda *args: parts.append(args[:3]) or int(args[3:] == (BUFFER, 24)), 5)
    assert fw.call(sym("engine_load"), BUFFER, 24) == 1
    assert not parts
    for _ in range(2):
        fw.call(sym("engine_init"), limit=8000)
    assert fw.call(sym("engine_load"), BUFFER, 24) == 0
    runtime, config, layer = parts[0]
    assert calls == [("clear", layer), "curves"]
    # A reset starts over where a second initialization does nothing.
    fw.cpu.mem_write(runtime + field("MappingRuntime.time"), b"\xff" * 4)
    fw.call(sym("engine_reset"), limit=8000)
    assert calls == [("clear", layer), "curves"] * 2
    assert fw.cpu.mem_read(runtime + field("MappingRuntime.time"), 4) == bytes(4)
    def config_field(name, size):
        return int.from_bytes(fw.cpu.mem_read(config + field(f"MappingConfig.{name}"), size), "little")
    assert (config_field("version", 4), config_field("double_ms", 2), config_field("layer_count", 1)) == (5, 200, 1)
    for data, size, expected in [(0, 20, 2), (BUFFER, 0, 6), (BUFFER, 23, 5), (BUFFER, 24, 0)]:
        assert fw.call(sym("engine_load"), data, size) == expected
    assert set(parts) == {(runtime, config, layer)}
    for keys in [0x123, 0x45000, 0x45001, 0]:
        fw.cpu.mem_write(BUFFER + 8, struct.pack("<I", keys))
        fw.call(sym("sample_keys"), runtime, BUFFER)
        assert fw.cpu.mem_read(runtime + field("MappingRuntime.keys[0].down"), 24 * field("ButtonState"))[::field("ButtonState")] == bytes((keys >> i) & 1 for i in range(24))

    size = field("HeldOutputs")
    fw.cpu.mem_write(BUFFER, b"\xcc" * size)
    fw.call(sym("clear_outputs"), BUFFER)
    # The two bytes left alone are padding.
    assert fw.cpu.mem_read(BUFFER, size) == bytes(23) + b"\xff" + bytes(7) + b"\xcc" + bytes(19) + b"\xcc"
    print("Mapping initialization, load status, input sampling and output reset passed")


def check_engine_output(fw):
    apply = sym("mapping_apply")
    controls = bytearray(field("Controls"))
    mapped = field("Controls.mapped")
    result = bytearray(66)
    samples = []

    def step(inp, out, elapsed):
        assert fw.cpu.mem_read(out, 66) == bytes(66)
        samples.append((struct.unpack("<4hI2H6h4B", fw.cpu.mem_read(inp, 32)), elapsed))
        fw.cpu.mem_write(out, bytes(result))
        return status

    def report():
        fw.cpu.mem_write(BUFFER, bytes(controls))
        assert fw.call(apply, BUFFER, 0) == status
        return bytes(fw.cpu.mem_read(BUFFER + field("Controls.keyboard"), 14))

    fw.stub(sym("engine_step"), step, 3)
    assert fw.call(apply, 0, 1) == 2
    status = 5
    controls[mapped:] = b"\xcc" * 32
    for bit in range(32):
        struct.pack_into("<I", controls, 0, 1 << bit)
        report()
        data, elapsed = samples[-1]
        assert elapsed == 1
        assert data[4] == (1 << BUTTON_ORDER.index(bit) if bit in BUTTON_ORDER else 0)
        assert fw.cpu.mem_read(BUFFER + mapped, 32) == controls[mapped:]

    status = 0
    struct.pack_into("<I", controls, 0, 0)
    struct.pack_into("<4h3B", controls, field("Controls.sticks"), -1, 2, -3, 4, 127, 255, 1)
    struct.pack_into("<6hB4B", controls, field("Controls.gyro"), -5, 6, -7, 8, -9, 10, 1, 11, 12, 13, 14)
    struct.pack_into("<4h3H", result, 0, 1, -2, 3, -4, 0xabcd, 55, 66)
    result[14:18] = bytes((4, 5, 6, 7))
    result[24:27] = bytes((4, 2, 0x96))  # Four keys, Shift, packed mouse buttons.
    struct.pack_into("<3bB3b", result, 34, 90, -80, 70, 103, 60, -70, 80)
    result[52:60] = bytes((17, 18, 19, 20, 1, 1, 1, 1))
    assert report() == struct.pack("<6BhhbBH", 22, 2, 4, 5, 6, 0x16, 150, -150, 127, 0, 8)
    assert samples[-1][0] == (-1, 2, -3, 4, 0, 508, 1023, -5, 6, -7, 8, -9, 10, 11, 12, 13, 14)
    assert struct.unpack("<H4h7B", fw.cpu.mem_read(BUFFER + mapped, 17)) == (
        0xabcd, 1, -2, 3, -4, 55 >> 2, 66 >> 2, 17, 18, 19, 20, 1)

    # A release sends one empty report for each previously active class.
    result[:] = bytes(66)
    controls[field("Controls.axes_valid")] = controls[field("Controls.imu_valid")] = 0
    assert report() == bytes((22,)) + bytes(13)
    assert samples[-1][0] == (0,) * 13 + (11, 12, 13, 14)
    assert report() == bytes(14)
    # The radio sends the consumer and system groups as HID reports 4 and 5.
    for code in (*range(13), *range(100, 113)):
        group = 8 if code < 8 else 16
        consumer = 1 << code if code < 8 else 0
        system = 1 << (code % 100) if code >= 8 else 0
        result[37] = code
        result[58] = 1
        assert report() == bytes([group]) + bytes(10) + struct.pack("<BH", consumer, system)
        result[58] = 0
        assert report() == bytes([group]) + bytes(13)
        assert report() == bytes(14)
    print("Button order, engine input, keyboard, mouse and media releases passed")


def check_engine_step(fw):
    step = sym("engine_step")
    frame, result = BUFFER, BUFFER + 64
    assert fw.call(step, frame, result, 1) == 1
    fw.call(sym("engine_init"), limit=200000)
    runtime, config, layer = engine_parts(fw)
    assert fw.call(step, 0, result, 1) == fw.call(step, frame, 0, 1) == 2
    assert fw.call(step, frame, result, 0) == 3

    calls = []
    mapped = 0
    fw.stub(sym("tilt_mapped"), lambda: mapped, 0)
    for name, count in [("sample_keys", 2), ("process_curves", 3), ("process_actions", 6), ("tilt_apply", 4)]:
        fw.stub(sym(name), lambda *args, name=name: calls.append((name, *args)), count)

    def tick(address, active):
        calls.clear()
        fw.cpu.mem_write(address, b"\1")
        fw.cpu.mem_write(result, b"\xcc" * 66)
        assert fw.call(step, frame, result, 17) == 0
        fw.cpu.mem_write(address, b"\0")
        if active:
            assert calls == [("sample_keys", runtime, frame),
                             ("process_curves", runtime, frame, result),
                             ("process_actions", runtime, config, layer, frame, result, 17),
                             ("tilt_apply", runtime, frame, result, 17)]
        else:
            assert not calls and fw.cpu.mem_read(result, 66) == bytes(66)

    # Accelerometer samples alone do not wake the engine.
    fw.cpu.mem_write(runtime + field("MappingRuntime.time"), struct.pack("<I", 0xfffffff8))
    for byte in range(32):
        tick(frame + byte, byte not in range(22, 28))
    assert struct.unpack("<I", fw.cpu.mem_read(runtime + field("MappingRuntime.time"), 4))[0] == 32 * 17 - 8
    for key in range(24):
        for name in ("gesture", "edge", "down", "latched"):
            tick(runtime + key * field("ButtonState") + field(f"ButtonState.{name}"), True)
        tick(runtime + field("MappingRuntime.holds") + key, True)
    for slot in range(4):
        tick(runtime + field("MappingRuntime.players[0].active") + slot * field("MacroPlayer"), True)
        tick(runtime + field("MappingRuntime.players[0].stopping") + slot * field("MacroPlayer"), True)
    flags = field("MappingRuntime.outputs.has_keyboard")
    for offset in (field("MappingRuntime.turbo[0].phase"), field("MappingRuntime.turbo[1].phase"),
                   field("MappingRuntime.events.count"), *range(flags, flags + 9)):
        tick(runtime + offset, True)
    mapped = 1
    tick(frame + 22, True)
    print("Mapping idle frames, held keys, macros, pending output and clock wrap passed")


def check_action_stages(fw):
    runtime, layer, config = RUNTIME, LAYER, CONFIG
    events = runtime + field("MappingRuntime.events")
    calls = []

    def zones(*args):
        assert args == (runtime, config, layer, BUFFER, BUFFER + 64, 17)
        calls.append("zones")
        # A zone can both enqueue an event and start a macro on this tick.
        fw.cpu.mem_write(events + 256, b"\1")
        fw.cpu.mem_write(runtime + field("MappingRuntime.players[0].active"), b"\1")

    def switch():
        calls.append("switch")
        return changed

    def bindings():
        calls.append("bindings")
        if "clear" in calls:
            # Replaying a held button in the new layer can start turbo.
            fw.cpu.mem_write(runtime + field("MappingRuntime.turbo[1].phase"), b"\1")

    fw.stub(sym("update_zones"), zones, 6)
    fw.stub(sym("switch_layer"), switch, 0)
    fw.stub(sym("execute_mappings"), bindings, 0)
    fw.stub(sym("button_mask"), lambda: 4, 0)
    for address, name in [(sym("update_buttons"), "buttons"), (sym("run_events"), "events"), (sym("clear_events"), "clear"),
                          (sym("clear_layer_events"), "filter"), (sym("run_macros"), "macros"),
                          (sym("run_turbo"), "turbo"), (sym("mask_axes"), "mask"), (sym("merge_actions"), "merge")]:
        fw.stub(address, lambda name=name: calls.append(name), 0)

    def tick(expected, *, version=9, features=0, offset=None, modifier=False):
        fw.cpu.mem_write(config + field("MappingConfig.version"), struct.pack("<I", version))
        fw.cpu.mem_write(layer, bytes([1, int(modifier)]))
        fw.cpu.mem_write(layer + field("MappingLayer.features"), bytes([features]))
        fw.cpu.mem_write(runtime, bytes(field("MappingRuntime")))
        if offset is not None:
            fw.cpu.mem_write(runtime + offset, b"\1")
        calls.clear()
        fw.call(sym("process_actions"), runtime, config, layer, BUFFER, BUFFER + 64, 17)
        assert calls == (expected + " mask merge").split(), calls

    changed = 0
    tick("")
    tick("", features=1)
    tick("events switch", offset=664)
    for offset in (220, 224, 228):
        tick("buttons bindings", features=1, offset=offset)
    for feature in (64, 128):
        tick("zones", features=feature)
        tick("zones events macros turbo", version=10, features=feature)
        tick("buttons zones bindings", features=feature | 1, offset=220)
    for offset in (233, 236, 329, 332, 361, 385):
        tick("", offset=offset)
        tick("macros turbo", features=20, offset=offset)
    tick("buttons bindings switch", modifier=True, offset=220)
    changed = 1
    replay = "switch clear buttons bindings filter events"
    tick(replay, modifier=True)
    assert fw.cpu.mem_read(runtime + 2 * field("ButtonState") + field("ButtonState.down"), 1) == b"\1"
    tick(replay + " macros turbo", modifier=True, version=10)
    tick("buttons zones bindings " + replay, modifier=True, features=65, offset=220)
    tick("buttons zones bindings events " + replay + " macros turbo",
         modifier=True, features=65, offset=220, version=10)
    print("Mapping stage order, same-tick zone effects, timer gating and layer replay passed")


def check_merge(fw):
    runtime, layer = RUNTIME, LAYER
    # The held outputs, addressed like the frame they are merged into.
    actions = runtime + field("MappingRuntime.outputs") - field("FrameResult.extra")
    write, read = fw.cpu.mem_write, fw.cpu.mem_read
    write(runtime, bytes(field("MappingRuntime")))
    write(layer, bytes(44))
    write(BUFFER, bytes(66))

    def merge():
        fw.call(sym("merge_actions"), runtime, layer, BUFFER)
        return read(BUFFER, 66)

    # Plain buttons skip the extra reports. Mask consumed and non-gamepad bits.
    write(runtime + field("MappingRuntime.buttons"), struct.pack("<I", 0x10003))
    write(layer + field("MappingLayer.consumed"), struct.pack("<I", 1))
    assert merge()[8:10] == b"\2\0"

    # A binding and an active macro can hold additional buttons.
    write(runtime + field("MappingRuntime.held"), struct.pack("<I", 4))
    write(layer + field("MappingLayer.features"), b"\x10")
    write(runtime + field("MappingRuntime.players[0].active"), b"\1")
    write(runtime + field("MappingRuntime.players[0].held"), struct.pack("<I", 8))
    write(runtime + field("MappingRuntime.players[1].held"), struct.pack("<I", 16))
    assert merge()[8:10] == b"\x0e\0"

    # The curve stage has already contributed mouse movement and rumble.
    write(layer + field("MappingLayer.actions"), struct.pack("<I", 0x78e))
    write(BUFFER + 26, b"\1")
    write(BUFFER + 34, struct.pack("<bbb", 120, -120, 7))
    write(BUFFER + 52, bytes([15, 90, 3, 4]))
    write(BUFFER + 56, bytes([0, 1, 0, 0, 1]))
    write(actions + 27, b"\1")
    write(actions + 34, struct.pack("<bbbB", 20, -20, -9, 42))
    write(actions + 38, struct.pack("<5b", 19, -19, 0, -2, 3))
    write(actions + 48, struct.pack("<HBB", 999, 60, 30))
    write(actions + 56, bytes([0, 1, 1, 1, 0, 1, 0, 0, 1]))
    result = merge()
    assert result[26:28] == b"\1\1"
    assert struct.unpack_from("<bbbB", result, 34) == (127, -128, -2, 42)
    assert result[52:56] == bytes([60, 90, 3, 4])
    assert struct.unpack_from("<hh", result) == (-512, 768)
    assert struct.unpack_from("<H", result, 12)[0] == 999
    assert result[38:40] == b"\0\0"
    assert merge()[38:40] == b"\1\xff"
    print("Consumed buttons, macro holds, mouse accumulation and analog overrides passed")


def check_timers(fw):
    config, layer = CONFIG, LAYER
    queue = BUFFER + field("MappingRuntime.events")
    held = BUFFER + field("MappingRuntime.held")
    for kind, delay in [(1, 10), (2, 30), (20, 0), (21, 0)]:
        assert fw.call(sym("schedule_action"), queue, kind, 5, 1, delay)
    for delta, down, pending in [(9, 0, 4), (1, 1, 3), (0, 1, 3), (25, 0, 2)]:
        fw.call(sym("run_events"), BUFFER, config, layer, 0, delta)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", down << 5)
        assert fw.cpu.mem_read(queue + field("ActionQueue.count"), 1)[0] == pending
    assert fw.cpu.mem_read(queue, 16)[::8] == bytes([20, 21])

    fw.cpu.mem_write(config + field("MappingConfig.version"), struct.pack("<I", 10))
    for source in [0, 63, 31, 0]:
        fw.call(sym("add_turbo_owner"), BUFFER, config, 3, 0, source)
    owners, = struct.unpack("<Q", fw.cpu.mem_read(BUFFER + 368, 8))
    assert owners == (1 << 63) | (1 << 31) | 1
    fw.call(sym("add_turbo_owner"), BUFFER, config, 5, 2, 4)
    fw.call(sym("add_turbo_owner"), BUFFER, config, 7, 2, 2)
    for delta, mask in [(0, 40), (9, 40), (1, 32), (10, 8), (10, 0), (10, 40)]:
        fw.call(sym("run_turbo"), BUFFER, delta)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", mask)
    for source, remaining in [(31, (1 << 63) | 1), (63, 1), (63, 1), (0, 0)]:
        fw.call(sym("remove_turbo_owner"), BUFFER, config, 3, source)
        assert fw.cpu.mem_read(BUFFER + 368, 8) == struct.pack("<Q", remaining)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", 40 if remaining else 32)
    fw.call(sym("remove_turbo_owner"), BUFFER, config, 5, 64)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    fw.cpu.mem_write(CONFIG + field("MappingConfig.version"), struct.pack("<I", 9))
    fw.call(sym("add_turbo_owner"), BUFFER, config, 3, 1, 2)
    fw.call(sym("remove_turbo_owner"), BUFFER, config, 3, 5)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    fw.call(sym("add_turbo_owner"), BUFFER, config, 5, 1, 2)
    fw.call(sym("clear_turbo"), BUFFER)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    print("Timed releases, layer events, shared turbo owners and both auto-fire timers passed")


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


def check_trigger_zones(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    rt, out = BUFFER, BUFFER + 800
    bindings = LAYER + field("MappingLayer.triggers")
    version = CONFIG + field("MappingConfig.version")

    def scan(left, right=0):
        write(out + field("FrameResult.lt"), struct.pack("<HH", left, right))
        fw.call(sym("update_zones"), rt, CONFIG, LAYER, 0, out, 4, limit=8000)

    # Move from zone 0 to 1 and back. A held zone must not press the key twice.
    write(bindings, bytes([1, 2, 6, 80, 0, 7, 0, 0, 85, 255, 0, 9, 0, 0]))
    for value, active, buttons in [(23, 0, 0), (44, 1, 128), (340, 1, 128), (1023, 2, 512),
                                   (1023, 2, 512), (300, 1, 128), (0, 0, 0)]:
        scan(value)
        assert read(rt + field("MappingRuntime.zones.trigger_active"), 1)[0] == active
        assert read(rt + field("MappingRuntime.held"), 4) == struct.pack("<I", buttons)

    # Two trigger zones can share one turbo channel starting with XMUL 10.
    write(bindings, bytes([1, 1, 6, 255, 10, 7, 25, 0]).ljust(field("TriggerZones"), b"\0") * 2)
    for v in (9, 10):
        write(version, struct.pack("<I", v))
        for left, right, mask in [(900, 0, 1), (900, 800, 17), (0, 900, 16), (0, 0, 0)]:
            scan(left, right)
            owners = mask << 24 if v == 10 else 0
            assert read(rt + field("MappingRuntime.turbo[0].owners"), 8) == struct.pack("<Q", owners)
    print("Trigger transitions, hysteresis, shared turbo owners and releases passed")


def check_stick_zones(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    rt, out = BUFFER, BUFFER + 800
    left = LAYER + field("MappingLayer.sticks")
    right = left + field("StickZones")

    def scan(x, y, right=0):
        write(out, struct.pack("<4h", x, y, 0, right))
        fw.call(sym("update_zones"), rt, CONFIG, LAYER, 0, out, 4, limit=8000)

    # At 45 degrees, movement in the up and right sectors adds and saturates.
    write(left, bytes([1, 0, 2, 1, 255, 0, 40, 90, 166, 0, 1, 255, 3, 40, 70, 176, 0]))
    for x, y, mask, dx, dy in [(20000, 0, 2, 70, -80), (20000, 20000, 3, 127, -128),
                               (0, 20000, 1, 90, -90), (0, 0, 0, 0, 0)]:
        scan(x, y)
        assert read(rt + field("MappingRuntime.zones.stick_active"), 2) == struct.pack("<H", mask)
        assert read(rt + field("MappingRuntime.outputs.analog.move_x"), 2) == struct.pack("<bb", dx, dy)
        assert read(rt + field("MappingRuntime.outputs.has_analog"), 1)[0] == bool(mask)

    # Releasing movement clears fractional pixels but preserves other analog actions.
    held = field("MappingRuntime.outputs")
    scroll, motion, force = (held + field("HeldOutputs." + name)
                             for name in ("analog.scroll", "analog.motion", "force_left"))
    for flag in (scroll, motion, motion + 1, *range(force, force + 4)):
        scan(20000, 0)
        write(rt + field("MappingRuntime.mouse_x"), struct.pack("<hh", 10, -20))
        write(rt + flag, b"\x01")
        scan(0, 0)
        assert read(rt + field("MappingRuntime.mouse_x"), 4) == bytes(4)
        assert read(rt + field("MappingRuntime.outputs.analog.move_x"), 2) == bytes(2)
        assert read(rt + field("MappingRuntime.outputs.has_analog"), 1) == b"\x01"
        write(rt + flag, b"\x00")

    # Left and right sticks use separate slots even when sharing one turbo action.
    write(CONFIG + field("MappingConfig.version"), struct.pack("<I", 10))
    for stick in (left, right):
        write(stick, bytes([1, 0, 1, 1, 255, 0, 10, 7, 25, 0]))
    for left, right, mask in [(20000, 0, 1), (20000, 20000, 257), (0, 20000, 256), (0, 0, 0)]:
        scan(0, left, right)
        assert read(rt + field("MappingRuntime.turbo[0].owners"), 8) == struct.pack("<Q", mask << 32)
    print("Stick zone overlap, movement saturation, release and turbo ownership passed")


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


def check_layer_switch(fw):
    layer, runtime = LAYER, BUFFER + 64
    queue = runtime + field("MappingRuntime.events")
    state, out = runtime + 13 * field("ButtonState"), BUFFER + 1408
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    selected = []

    def select(config, target, index):
        assert (config, target) == (BUFFER, layer)
        selected.append(index)
        return index != 3

    def switch():
        return fw.call(sym("switch_layer"), runtime, BUFFER, layer, out, limit=10000)

    fw.stub(sym("select_layer"), select, 3)
    for event, leave_edge in ((20, 3), (21, 1)):
        selected.clear()
        # Ignore unrelated and invalid entries. Layer 3 fails to load, so try layer 2.
        entries = [(1, 2), (event, 4), (event, 0), (event, 3), (event, 2), (event, 1)]
        write(queue, b"".join(struct.pack("<BBB5x", kind, code, 13) for kind, code in entries))
        write(queue + field("ActionQueue.count"), bytes([len(entries)]))
        write(state + field("ButtonState.gesture"), bytes([1, 1, 1, 1]))
        write(out, b"\xff" * 66)
        assert switch() == 1
        assert selected == [3, 2]
        assert read(layer, 2) == bytes([2, event - 19])
        assert read(layer + field("MappingLayer.shift_key"), 1)[0] == 13
        assert read(queue + field("ActionQueue.count"), 1)[0] == 0
        assert read(out, 14) == b"\xff" * 14
        assert read(out + field("FrameResult.extra.keyboard"), 23) == bytes(23) and read(out + field("FrameResult.extra.media"), 1)[0] == 0xff
        assert read(out + field("FrameResult.extra.has_keyboard"), 9) == bytes(9)
        # The caller must sample the physical keys again after changing layers.
        assert read(state, 8) == bytes(8)
        for edge in (0, 2, 4 - leave_edge, leave_edge):
            write(state + field("ButtonState.edge"), bytes([edge]))
            assert switch() == (edge == leave_edge)
        assert selected == [3, 2, 0]
        assert read(layer, 1)[0] == 0 and read(layer + field("MappingLayer.shift_key"), 1)[0] == 24
    print("Held and toggled layers, failed selection, queue and button reset passed")


def check_modifiers(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    layer = LAYER
    keys = layer + field("MappingLayer.keys")

    # A pure shift, layer change or motion modifier must leave the source visible.
    inputs = [(1, [20]), (2, [21, 46]), (5, [20, 0]), (6, []), (23, [10]), (24, [1]), (5, [46])]
    write(keys, bytes([255]) * 24)
    for i, (source, actions) in enumerate(inputs):
        entry = layer + field("MappingLayer.activators") + i * field("Activator")
        write(entry, bytes([source, len(actions)]))
        for j, kind in enumerate(actions):
            write(entry + 3 + 5 * j, bytes([kind]))
    for count, used in [(len(inputs), {5, 23}), (3, {5}), (0, set())]:
        write(layer + field("MappingLayer.activator_count"), struct.pack("<H", count))
        fw.call(sym("index_modifiers"), layer)
        assert read(layer + field("MappingLayer.consumed"), 4) == struct.pack("<I", sum(1 << n for n in used))
        assert read(keys, 24) == bytes(255 if n in used else 191 for n in range(24))

    # Collect both action categories and the engine stages required for each type.
    groups = [([0], 1), ([1], 32), ([2], 32), ([3], 32), ([10], 4), ([20, 21], 8),
              ([30], 16), ([40, 41], 32), ([42, 43], 32), ([44, 45], 32), ([46], 32)]
    flags = {kind: (1 << i, feature)
             for i, (types, feature) in enumerate(groups) for kind in types}
    for kind in range(256):
        category, feature = flags.get(kind, (0, 0))
        write(layer + field("MappingLayer.actions"), struct.pack("<IB", 0x80000000, 2))
        write(BUFFER, bytes([kind]))
        fw.call(sym("index_layer"), layer, BUFFER)
        assert read(layer + field("MappingLayer.actions"), 5) == struct.pack("<IB", 0x80000000 | category, 2 | feature)
    print("Modifier passthrough, consumed buttons and action feature masks passed")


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


def check_load_mapping(fw):
    runtime, config, layer = RUNTIME, BUFFER + 1024, LAYER
    write, read = fw.cpu.mem_write, fw.cpu.mem_read
    curves, reset = [], []
    curves_ok = False
    fw.stub(sym("load_curves"), lambda *args: curves.append(args) or curves_ok, 3)
    fw.stub(sym("reset_actions"), lambda *args: reset.append(args), 4)
    fw.stub(sym("reset_curves"), lambda: None, 0)

    def load(payload):
        write(BUFFER, payload)
        write(config, b"?" * 48)
        return fw.call(sym("load_mapping"), runtime, config, layer, BUFFER, len(payload), limit=80000)

    for version in range(5, 10):
        width = 3 if version < 8 else 4
        header = b"XMUL" + struct.pack("<IB3sHH4s", version, 1, b"abc", 310, 420, b"defg")
        header += bytes(4)
        action = bytes([1, 42, 3, 12])[:width]
        activator = bytes([5, 2, 0, 0]) + (b"\x02" + action) * 2
        macro = bytes([3, 0, 4, 1, 3, 0]) + (b"\x01" + action + b"\x03\x02") * 3
        trigger = bytes([1, 3]) + (bytes([2, 10]) + action) * 3
        stick = bytes([1, 0, 2]) + (bytes([10, 90, 4]) + action) * 8
        zones = (trigger + bytes(1) + stick + bytes(1)) if version >= 7 else b""
        first = struct.pack("<BBHHxx", 0, 0, 1, 1) + activator + macro + zones
        second = bytes([1]) + bytes(11 if version >= 7 else 7)
        data = header + bytes([2, 0, 0, 0]) + first + second
        for n in range(len(data)):
            assert not load(data[:n])
        assert not load(header + bytes([5, 0, 0, 0]))
        # A count beyond what the expanded layer holds is refused, like in version 10.
        counts = lambda keys, macros: struct.pack("<BBHHxx", 0, 0, keys, macros)
        step = b"\x01" + action + b"\x03\x02"
        one = header + bytes([1, 0, 0, 0])
        tail = bytes(4 if version >= 7 else 0) + bytes(2)
        for layer_data in (
            counts(1, 0) + bytes([5, 6, 0, 0]) + (b"\x02" + action) * 6,
            counts(33, 0) + (bytes([5, 1, 0, 0]) + b"\x02" + action) * 33,
            counts(0, 17) + bytes([3, 0, 4, 1, 0, 0]) * 17,
            counts(0, 1) + bytes([3, 0, 4, 1, 33, 0]) + step * 33,
        ):
            assert not load(one + layer_data + tail)
        assert load(one + counts(1, 1) + bytes([23, 5, 0, 0]) + (b"\x02" + action) * 5
                    + bytes([3, 0, 4, 1, 32, 0]) + step * 32 + tail)
        # An activator for a source past the last key is stepped over, as the
        # factory loader does, and the others load in their order.
        for source in (24, 25, 31, 32, 0xff):
            skipped = bytes([source, 2, 0, 0]) + (b"\x02" + action) * 2
            kept = bytes([5, 1, 0, 0]) + b"\x02" + action
            assert load(one + counts(3, 0) + skipped + kept + skipped + tail)
            assert read(layer + field("MappingLayer.activator_count"), 2) == struct.pack("<H", 1)
            assert read(layer + field("MappingLayer.mapped"), 4) == struct.pack("<I", 1 << 5)
            assert read(layer + field("MappingLayer.activators"), 7) == bytes([5, 1, 2]) + action.ljust(4, b"\0")
        # A refused blob leaves the configuration it was given alone.
        assert not load(data[:-1]) and read(config, 48) == b"?" * 48
        curves.clear()
        reset.clear()
        assert not curves and not reset
        assert load(data + bytes(2))
        assert curves == ([(BUFFER, len(data), len(data) + 2)] if version >= 6 else [])
        assert reset == [(runtime, config, 0, 0)]
        # What the engine keeps of the header: slot_count, which must be 1,
        # options, hold_ms (310) and policy are not kept.
        kept = [("version", "<I", version), ("double_ms", "<H", 420),
                ("layer_count", "<B", 2), ("address", "<I", BUFFER), ("size", "<I", len(data)),
                ("layers", "<4I", (BUFFER + 28, BUFFER + 28 + len(first), 0, 0))]
        for name, layout, value in kept:
            got = struct.unpack(layout, read(config + field(f"MappingConfig.{name}"), struct.calcsize(layout)))
            assert got == (value if isinstance(value, tuple) else (value,))
        # Reloading a different layer must discard the expanded keys and macros.
        padded = action.ljust(4, b"\0")
        assert read(layer, 6) == struct.pack("<BBHH", 0, 0, 1, 1)
        assert read(layer + field("MappingLayer.mapped"), 8) == struct.pack("<II", 1 << 5, 1 << 5)
        assert read(layer + field("MappingLayer.activators"), 12) == bytes([5, 2]) + (b"\x02" + padded) * 2
        assert read(layer + field("MappingLayer.macros"), 14) == macro[:6] + b"\x01" + padded + b"\0\x03\x02"
        if version >= 7:
            assert read(layer + field("MappingLayer.triggers"), 20) == bytes([1, 3]) + (bytes([2, 10]) + padded) * 3
            assert read(layer + field("MappingLayer.sticks"), 17) == bytes([1, 0, 2]) + (bytes([10, 90, 4]) + padded) * 2
        assert fw.call(sym("select_layer"), config, layer, 1, limit=80000)
        assert read(layer, 6) == bytes([1]) + bytes(5)
        assert read(layer + field("MappingLayer.activators"), 27) == bytes(27)
        assert read(layer + field("MappingLayer.macros"), 262) == bytes(262)
        assert not fw.call(sym("select_layer"), config, layer, 2)
        assert fw.call(sym("select_layer"), config, layer, 0, limit=80000)
        assert read(layer + field("MappingLayer.activators"), 12) == bytes([5, 2]) + (b"\x02" + padded) * 2
        assert load(header + bytes(4))
        assert [read(config + field(f"MappingConfig.{name}"), size)
                for name, size in (("layer_count", 1), ("address", 4), ("size", 4), ("layers", 16))] == \
            [b"\1", struct.pack("<I", BUFFER), struct.pack("<I", 28), bytes(16)]
        curves.clear()
        reset.clear()

    # Version 10 requires a terminator and rejects a failed curve load.
    header = b"XMUL" + bytes([10, 0, 0, 0, 1]) + bytes(15)
    packet = header + bytes([1, 0, 0, 0]) + bytes(12)
    assert not load(packet)
    assert not curves
    assert not load(packet + b"\xff\0")
    assert curves == [(BUFFER, len(packet), len(packet) + 2)]
    assert not reset
    curves_ok = True
    assert load(packet + b"\xff\0")
    assert reset == [(runtime, config, 0, 0)]
    print("XMUL layer switching, action widths, macros, zones and truncated records passed")


def check_layer(fw):
    layer = LAYER
    size = field("MappingLayer")
    fw.cpu.mem_write(layer, b"\xff" * size)
    fw.call(sym("clear_layer"), layer, limit=80000)
    assert fw.cpu.mem_read(layer, size) == bytes(6) + b"\x18" + bytes(size - 7)

    fw.cpu.mem_write(BUFFER, b"XMUL" + bytes(12))
    for version in range(5, 10):
        fw.cpu.mem_write(BUFFER + 4, bytes([version]))
        assert fw.call(sym("check_config"), BUFFER, 16)
    fw.cpu.mem_write(BUFFER + 4, bytes([10, 0, 1]))
    assert not fw.call(sym("check_config"), BUFFER, 16)

    print("Layer defaults and XMUL header passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_requests(Firmware(elf))
    check_frames(Firmware(elf))
    check_feedback(Firmware(elf))
    check_buttons(Firmware(elf))
    check_gestures(Firmware(elf))
    check_gesture_bindings(Firmware(elf))
    check_actions(Firmware(elf))
    check_mapped_actions(Firmware(elf))
    check_activation(Firmware(elf))
    check_macros(Firmware(elf))
    check_engine(Firmware(elf))
    check_engine_output(Firmware(elf))
    check_engine_step(Firmware(elf))
    check_action_stages(Firmware(elf))
    check_merge(Firmware(elf))
    check_timers(Firmware(elf))
    check_zone_sizes(Firmware(elf))
    check_geometry(Firmware(elf))
    check_trigger_zones(Firmware(elf))
    check_stick_zones(Firmware(elf))
    check_modifiers(Firmware(elf))
    check_load_mapping(Firmware(elf))
    check_grip_curves(Firmware(elf))
    check_binding(Firmware(elf))
    check_binding_edits(Firmware(elf))
    check_layer(Firmware(elf))
    check_layer_switch(Firmware(elf))
