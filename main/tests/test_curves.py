"""Exercise profile actions and analog response on the Cortex-M3."""
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_R0

from test_command import BUFFER, Firmware
from elf import field, sym

TILT = sym("tilt_mapping")
# Room for a profile, its index and a pass state that a test hands to the
# curve functions itself, and for a runtime and a layer for the mapping stages.
PROFILE, INDEX, STATE = BUFFER + 0x1000, BUFFER + 0x1400, BUFFER + 0x1800
RUNTIME, LAYER = BUFFER + 0x2000, BUFFER + 0x2400


def spy(fw, name, count):
    """List the first arguments of every call to a function, and let it run."""
    calls = []

    def record(cpu, address, size, data):
        calls.append(tuple(cpu.reg_read(UC_ARM_REG_R0 + i) for i in range(count)))

    fw.cpu.hook_add(uc.UC_HOOK_CODE, record, begin=sym(name), end=sym(name))
    return calls


def curve_state(fw):
    """Where curves.c keeps its profile and the state of its passes: what
    process_curves() hands to transform_axes(). An empty pass leaves both alone."""
    calls = spy(fw, "transform_axes", 2)
    fw.call(sym("process_curves"), BUFFER + 64, BUFFER, 0, 0)
    profile, state = calls[0]
    assert profile == fw.call(sym("curves_profile"))
    return profile, state


def check_action(fw):
    used = BUFFER + 8

    def valid(kind, code, value=0, zone=False):
        fw.cpu.mem_write(BUFFER, struct.pack("<BBH", kind, code, value))
        return fw.call(sym("validate_action"), BUFFER, used, 3, int(zone))

    for code in range(256):
        assert valid(0, code) == (code < 14)
        assert valid(1, code) == (code != 255)
        assert valid(1, code, 1)
        assert valid(2, code) == (code < 8)
        assert valid(3, code)
        for action in (20, 21):
            assert valid(action, code) == (code < 3)
            assert not valid(action, code, zone=True)
        assert valid(30, code)
        assert fw.cpu.mem_read(used + code // 8, 1)[0] == (2 << (code % 8)) - 1
    assert fw.cpu.mem_read(used, 32) == b"\xff" * 32
    for interval in (0, 1, 6553, 6554, 65535):
        assert valid(10, 13, interval) == (0 < interval <= 6553)
        assert not valid(10, 14, interval)
    for action in range(31, 256):
        assert valid(action, 0) == (40 <= action <= 46)
    print("Action types, timer range, layer limits and macro references passed")


def check_validation(fw):
    button = bytes([0, 13, 0, 0])
    reference = bytes([30, 241, 0, 0])

    def binding(action, key=23, event=6):
        return bytes([key, 1, 0, 0, event]) + action

    def macro(action=button, start=41, end=41, mode=3):
        return (bytes([241, mode, 0, 0, 2, 0]) +
                struct.pack("<B4sH", 1, action, start) + struct.pack("<B4sH", 0, action, end))

    def layer(index, bindings=(), macros=(), zones=bytes(4)):
        return (struct.pack("<BBHHxx", index, 0, len(bindings), len(macros)) +
                b"".join(bindings) + b"".join(macros) + zones)

    def profile(*layers):
        return (b"XMUL" + bytes([10, 0, 0, 0, 1]) + bytes(15) +
                bytes([len(layers), 0, 0, 0]) + b"".join(layers) + bytes(1))

    def valid(*layers):
        payload = profile(*layers)
        fw.cpu.mem_write(BUFFER, payload)
        return fw.call(sym("validate_actions"), BUFFER, len(payload))

    first = layer(0, [binding(reference)], [macro()])
    assert valid(first, layer(1))
    assert not valid(first, layer(0))
    assert not valid(first, layer(1, [binding(reference)]))
    assert valid(first, layer(1, [binding(reference)], [macro()]))
    assert not valid(layer(0, macros=[macro(), macro()]))
    assert not valid(layer(0, macros=[macro(start=42)]))
    assert not valid(layer(0, macros=[macro(mode=4)]))
    for kind in (10, 20, 21, 30):
        assert not valid(layer(0, macros=[macro(bytes([kind, 0, 1, 0]))]))
    for key, event in ((24, 0), (0, 7)):
        assert not valid(layer(0, [binding(button, key, event)]))

    def zones(low=0, mode=2, sector=7, action=reference):
        trigger = bytes([1, 1, low, 100]) + action
        stick = bytes([1, mode, 1, 0, 100, sector]) + button + bytes(7 * 7)
        return trigger + bytes(1) + stick + bytes(1)

    assert not valid(layer(0, zones=zones()))
    for invalid in (zones(low=100), zones(mode=3), zones(sector=8), zones(action=bytes([20, 0, 0, 0]))):
        assert not valid(layer(0, macros=[macro()], zones=invalid))
    for count in (0, 6):
        assert not valid(layer(0, [bytes([23, count, 0, 0]) + (b"\x06" + button) * count]))
    assert valid(layer(0, [bytes([23, 5, 0, 0]) + (b"\x06" + button) * 5]))
    for invalid in (bytes([2, 0, 0, 0]), bytes([0, 0, 0, 2]), bytes([1, 0, 0, 0, 0]),
                    bytes([1, 5]) + (bytes([0, 100]) + button) * 5 + bytes(3),
                    bytes([0, 0, 1, 2, 0]) + bytes(56) + bytes(1),
                    bytes([0, 0, 1, 2, 9]) + (bytes([0, 100, 0]) + button) * 8 + bytes(1)):
        assert not valid(layer(0, zones=invalid))
    second = layer(1, macros=[macro()], zones=zones())
    assert valid(first, second)
    # The decoder expects at least one byte after the final axis.
    for size in range(len(profile(first, second))):
        assert not fw.call(sym("validate_actions"), BUFFER, size)
    print("Layer boundaries, macro references, step order, trigger and stick zones passed")


def check_slopes(fw):
    for entry, fmt, curve, point, maximum in ((sym("calc_slopes8"), "B", "Curve8", "Point8", 255),
                                              (sym("calc_slopes"), "H", "Curve", "Point", 65535)):
        offset = field(curve + ".slope")
        fw.call(entry, 0)
        middle = maximum // 2
        # A count above two still means two points, and nothing past the slopes moves.
        for count in (0, 1, 2, 3, 255):
            for low, high in ((0, maximum), (200, 50), (9, 9), (1, middle)):
                for first in (0, 1, 8, middle, maximum):
                    for second in (low, first, maximum):
                        controls = [(first, maximum), (second, 0)][:min(count, 2)]
                        points = [(low, 0), *controls, (high, maximum)]
                        expected = [0, 0, 0]
                        for i, ((x, y), (x2, y2)) in enumerate(zip(points, points[1:])):
                            dx, dy = x2 - x, y2 - y
                            if dx:
                                slope = (abs(dy) << 16) // abs(dx)
                                expected[i] = (-slope if dx * dy < 0 else slope) & 0xffffffff
                        data = bytearray(b"?" * (offset + 13))
                        struct.pack_into("<4" + fmt + "B", data, 0, low, 0, high, maximum, count)
                        for i, control in enumerate(controls):
                            pos = field(curve + ".points") + i * field(point)
                            struct.pack_into("<2" + fmt, data, pos, *control)
                        fw.cpu.mem_write(BUFFER, bytes(data))
                        fw.call(entry, BUFFER)
                        struct.pack_into("<3I", data, offset, *expected)
                        assert fw.cpu.mem_read(BUFFER, len(data)) == data
    print("Signed Q16 slopes, repeated points, unused segments and point limit passed")


def check_expansion(fw):
    calls = []
    fw.stub(sym("calc_slopes"), lambda curve: calls.append(curve), 1)
    out = BUFFER + 32
    raw = bytes([0, 8, 255, 255, 2, 16, 128, 255, 255])
    fw.cpu.mem_write(BUFFER, raw)
    for address, expected in [
            (sym("expand_stick_curve"), (0, 1024, 32767, 32767, 2, 2048, 16384, 32767, 32640)),
            (sym("expand_trigger_curve"), (0, 32, 1023, 1023, 2, 64, 512, 1023, 1023)),
            (sym("setup_gyro_curve"), (0, 2048, 32767, 65280, 2, 2048, 32768, 32767, 65280))]:
        fw.call(address, BUFFER, out)
        assert struct.unpack("<4HBx4H", fw.cpu.mem_read(out, 18)) == expected
    assert calls == [out] * 4
    for index, value in [(2, 0), (4, 3), (7, 15)]:
        fw.cpu.mem_write(BUFFER, raw[:index] + bytes([value]) + raw[index + 1:])
        assert not fw.call(sym("setup_gyro_curve"), BUFFER, out)
    assert calls == [out] * 4
    print("Stick, trigger and tilt curve expansion and rejection of invalid points passed")


def check_control_points(fw):
    raw, out = BUFFER + 32, BUFFER + 64
    for count in range(256):
        data = bytes([4, 6, 240, 238, count, 15, 39, 101, 210])
        fw.cpu.mem_write(BUFFER, data)
        fw.cpu.mem_write(raw, b"?" * field("Curve8"))
        fw.call(sym("read_curve"), BUFFER, raw)
        n = min(2, count)
        expected = data[:4] + bytes([n]) + data[5:5 + 2 * n]
        assert fw.cpu.mem_read(raw, field("Curve8")) == expected.ljust(field("Curve8"), b"?")
        assert fw.call(sym("valid_curve"), raw)
        assert fw.call(sym("valid_curve"), BUFFER) == (count <= 2)

    for x in range(256):
        for end, first, second in ((200, x, 180), (200, 32, x), (x, 32, 180)):
            data = bytes([32, 12, end, 0, 2, first, 255, second, 0])
            fw.cpu.mem_write(BUFFER, data)
            valid = 32 < end and 32 <= first <= second <= end
            assert fw.call(sym("valid_curve"), BUFFER) == valid

    calls = []
    fw.stub(sym("calc_slopes"), lambda curve: calls.append(curve), 1)
    for count in (0, 1, 2):
        fw.cpu.mem_write(raw, bytes([4, 6, 240, 238, count, 15, 39, 101, 210]))
        for target in (0, 1, 2, 3, 4, 255):
            fw.cpu.mem_write(out, b"?" * field("Curve"))
            calls.clear()
            fw.call(sym("set_gyro_curve"), raw, out, target)
            enabled = 1 <= target <= 3
            assert calls == ([out] if enabled else [])
            expected = bytearray(b"?" * field("Curve"))
            if enabled:
                struct.pack_into("<4HB", expected, 0, 64, 768, 3840, 30464, count)
                for i, point in enumerate([(240, 4992), (1616, 26880)][:count]):
                    struct.pack_into("<HH", expected, field("Curve.points") + i * field("Point"), *point)
            assert fw.cpu.mem_read(out, field("Curve")) == expected
    fw.stub(sym("calc_slopes8"), lambda curve: None, 1)
    calls.clear()
    fw.cpu.mem_write(out, bytes(field("GyroCurve")))
    fw.call(sym("init_gyro_curve"), out)
    assert calls == [out]
    assert struct.unpack("<4HB", fw.cpu.mem_read(out, 9)) == (32, 0, 4080, 32640, 0)
    options = bytes([0, 0, 2, 1, 2, 32])
    keys = bytes([0, 18]) + bytes([0, 255]) * 3
    assert fw.cpu.mem_read(out + field("GyroCurve.invert"), 15) == options + keys + b"\1"
    print("Control point bounds, ordering, gyro scaling and defaults passed")


def check_curve_records(fw):
    def record(tag, payload):
        return bytes([tag, len(payload)]) + payload

    indexed = spy(fw, "index_curves", 2)

    def load(data):
        fw.cpu.mem_write(BUFFER, b"hdr" + data)
        assert fw.call(sym("load_curves"), BUFFER, 3, len(data) + 3, limit=90000)
        profile, _ = indexed[-1]
        assert profile == fw.call(sym("curves_profile"))
        return bytes(fw.cpu.mem_read(profile, field("CurveProfile")))

    assert not fw.call(sym("load_curves"), 0, 0, 4)
    assert not fw.call(sym("load_curves"), BUFFER, 3, 3)
    end = b"\xff\0"
    defaults = load(end)
    raw = bytes([4, 6, 240, 238, 2, 15, 39, 101, 210, 0, 0])
    stick = record(1, raw + b"\x07")
    gates = bytes([0, 5, 1, 6, 0, 7, 1, 8])
    motion = raw + bytes([3, 1]) + gates + bytes([3, 2, 17])
    for length in range(25):
        profile = load(record(5, motion[:length]))
        if length not in (15, 21, 23, 24):
            assert profile == defaults
            continue
        selectors = [3, 2] if length >= 23 else [1, 2]
        keys = gates if length >= 21 else gates[:2] + b"\0\xff" * 3
        options, gates_at = field("CurveProfile.gyro.invert"), field("CurveProfile.gyro.keys")
        assert profile[options:options + 6] == bytes([1, 1, 1, *selectors, 17 if length == 24 else 32])
        assert profile[gates_at:gates_at + 9] == keys + b"\1"
        assert struct.unpack("<IB", fw.cpu.mem_read(indexed[-1][1] + field("CurveIndex.keys"), 5)) == (
            (0x1e0, 15) if length >= 21 else (32, 1))

    motors = b"".join(record(tag, b"\1" + raw) for tag in range(6, 10))
    profile = load(stick + record(2, raw + b"\x02") + record(3, raw) + record(4, raw)
                   + record(5, motion) + motors + end)
    left, right = field("CurveProfile.left.options"), field("CurveProfile.right.options")
    assert profile[left:left + 4] == b"\1\1\1\1" and profile[right:right + 4] == b"\0\1\0\1"
    for name in ("lt.raw", "rt.raw", "feedback.local_left", "feedback.local_right",
                 "feedback.left.curve", "feedback.right.curve"):
        offset = field("CurveProfile." + name)
        assert profile[offset:offset + 9] == raw[:9]
    assert fw.cpu.mem_read(indexed[-1][1] + field("CurveIndex.axes"), 4) == bytes([15] * 4)

    # Empty records preserve the previous value. A truncated record ends
    # the scan, but the preceding records still take effect.
    saved = load(stick)
    assert saved != defaults
    assert load(record(34, raw) + stick + record(1, bytes(12))) == saved
    assert load(end + stick) == defaults
    for stop in range(len(stick)):
        assert load(stick + record(2, raw + b"\x07")[:stop]) == saved
    assert load(stick + record(1, raw + b"\x02"))[left:left + 4] == b"\0\1\0\1"
    print("Curve records, four motion formats, empty, duplicate and truncated data passed")


def check_curve_index(fw):
    # Enable bits select curves. Only a non-default endpoint or extra knot
    # sets a custom bit. The two motors on the controller are always present.
    for mask in range(16):
        for enabled, target in ((0, 2), (1, 0), (1, 2)):
            profile = bytearray(field("CurveProfile"))
            for bit, (curve, flag, limit) in enumerate((
                    ("left.curve", "left.options.enabled", 32767),
                    ("right.curve", "right.options.enabled", 32767),
                    ("lt.curve", "lt.enabled", 1023), ("rt.curve", "rt.enabled", 1023))):
                profile[field("CurveProfile." + flag)] = (mask >> bit) & 1
                struct.pack_into("<4HB", profile, field("CurveProfile." + curve),
                                 bit == 1, 0, limit, limit - (bit == 2), bit == 3)

            active = enabled and target != 0
            struct.pack_into("<4H", profile, field("CurveProfile.gyro.curve"), 0, 0, 4080, 32640)
            profile[field("CurveProfile.gyro.curve.count")] = mask & 1
            options = bytes([target, 2, 1, 32])
            struct.pack_into("4s", profile, field("CurveProfile.gyro.options"), options)
            struct.pack_into("9B", profile, field("CurveProfile.gyro.keys"), 0, 31, 1, 32, 0, 0, 1, 31, enabled)

            motors = 3 | (mask & 12)
            for bit, name in enumerate(("feedback.local_left", "feedback.local_right",
                                        "feedback.left.curve", "feedback.right.curve")):
                offset = field("CurveProfile." + name)
                struct.pack_into("<2B", profile, offset + field("Curve8.end"), 255, 255)
                if mask & (1 << bit):
                    profile[offset + field("Curve8.start.y") + bit] ^= 1
            profile[field("CurveProfile.feedback.left.enabled")] = (mask >> 2) & 1
            profile[field("CurveProfile.feedback.right.enabled")] = mask >> 3

            fw.cpu.mem_write(PROFILE, bytes(profile))
            fw.cpu.mem_write(INDEX, b"?" * field("CurveIndex"))
            fw.call(sym("index_curves"), PROFILE, INDEX)
            flags = 16 | bool(mask) | (2 if mask & 14 else 0) | (32 if mask else 0)
            if active:
                flags |= 4 | ((mask & 1) << 3)
            expected = struct.pack("<5B4s3xIBBBx", mask, mask & 14, motors, mask, enabled, options,
                                   0x80000001 if active else 0, 13 if active else 0,
                                   mask & 1 if active else 0, flags)
            assert fw.cpu.mem_read(INDEX, field("CurveIndex")) == expected
            assert fw.cpu.mem_read(PROFILE, field("CurveProfile")) == profile
    print("Axis and motor masks, default endpoints, gyro gates and key indices passed")


def check_gyro_keys(fw):
    profile, state = curve_state(fw)
    gyro = profile + field("CurveProfile.gyro")
    state += field("CurveState.gyro.active")
    keys = [(0, 23), (1, 4), (1, 8), (0, 3)]
    pressed = set()
    calls = []
    previous = [0] * 4
    latched = [0] * 4

    def key_down(runtime, address, code):
        assert (runtime, address) == (BUFFER + 64, BUFFER)
        calls.append(code)
        return int(code in pressed)

    fw.stub(0x08000440, key_down, 3)
    fw.cpu.mem_write(state, bytes(9))

    def step(enable=1, target=2, reader=0x08000441, samples=BUFFER):
        calls.clear()
        fw.cpu.mem_write(gyro + field("GyroCurve.options.target"), bytes([target]))
        fw.cpu.mem_write(gyro + field("GyroCurve.keys"), b"".join(bytes(key) for key in keys) + bytes([enable]))
        expected, active = [], False
        if enable and target:
            for i, (mode, code) in enumerate(keys):
                valid = reader and samples and code < 24
                if valid:
                    expected.append(code)
                down = int(bool(valid and code in pressed))
                if mode == 1:
                    if down and not previous[i]:
                        latched[i] ^= 1
                    active |= latched[i]
                else:
                    active |= down
                previous[i] = down
        fw.call(sym("select_curve_input"), reader, BUFFER + 64, samples)
        assert calls == expected
        assert fw.cpu.mem_read(state, 9) == bytes([active, *latched, *previous])

    for mask in range(16):
        pressed.clear()
        pressed.update(k for i, (_, k) in enumerate(keys) if mask & (1 << i))
        step()
        step()
        step(enable=0)
        step(target=0)
        step(reader=0)
        step(samples=0)
    for code in range(256):
        keys[0] = (0, code)
        step()
    print("Gyro holds, toggles, missing input and key bounds passed")


def check_interpolation(fw):
    def evaluate(points, samples):
        x0, y0 = points[0]
        xn, yn = points[-1]
        raw = bytearray(field("Curve"))
        struct.pack_into("<4HB", raw, 0, x0, y0, xn, yn, len(points) - 2)
        for i, point in enumerate(points[1:-1]):
            struct.pack_into("<HH", raw, field("Curve.points") + i * field("Point"), *point)
        for i, ((x, y), (end, target)) in enumerate(zip(points, points[1:])):
            slope = (target - y) * 65536 // (end - x) if x != end else 0
            struct.pack_into("<i", raw, field("Curve.slope") + 4 * i, slope)
        fw.cpu.mem_write(BUFFER, bytes(raw))
        for value, expected in samples:
            assert fw.call(sym("eval_curve"), value, BUFFER, 0) == expected
            assert fw.call(sym("eval_curve"), value, BUFFER, 1) == (yn if value >= xn else expected)

    evaluate([(10, 20), (100, 200)], [(0, 20), (10, 20), (11, 22), (100, 200), (65535, 65535)])
    evaluate([(0, 100), (100, 200), (200, 100)], [(99, 199), (100, 200), (101, 199), (400, 0)])
    evaluate([(0, 0), (100, 100), (100, 200), (100, 300)], [(99, 99), (100, 300), (101, 101)])
    print("Fixed-point interpolation, repeated knots, clipping and extrapolation passed")


def check_mouse_filter(fw):
    # Fractional pixels use eight bits and truncate toward zero in both directions.
    def move(delta, margin=0, carry=0, position=0, center=0):
        fw.cpu.mem_write(BUFFER, struct.pack("<iii", carry, position, center))
        pixels = fw.call(sym("filter_mouse"), delta, BUFFER, BUFFER + 4, BUFFER + 8, margin)
        return (pixels & 255, *struct.unpack("<iii", fw.cpu.mem_read(BUFFER, 12)))

    for sign in (-1, 1):
        assert move(sign * 75, carry=sign * 200) == (sign & 255, sign * 19, sign * 75, sign * 75)
        for margin in (1, 47, 48, 96, 192):
            step = max(1, margin // 48)
            assert move(sign * margin, margin) == (0, 0, sign * (margin - step), 0)
            assert move(sign * step, margin, position=90, center=90) == (0, 0, 90, 90)
            assert move(sign * (margin + 17), margin) == (0, sign * 17, sign * (margin + 17), sign * 17)

    for delta, pixels, carry in [(32767, 127, 255), (32769, 127, 0),
                                 (-33023, -128, -255), (-33025, -128, 0)]:
        assert move(delta) == (pixels & 255, carry, delta, delta)
    print("Mouse window, recentering, signed fractional pixels and saturation passed")


def check_axis_transform(fw):
    out = BUFFER
    transform = sym("transform_axes")
    fw.call(sym("default_curves"), PROFILE)
    fw.call(transform, PROFILE, STATE, 0)

    # Inverting the most negative sample must saturate. Clamp the other
    # stick by radius, keeping its direction with a Q12 multiplier.
    fw.cpu.mem_write(PROFILE + field("CurveProfile.left.options.invert_x"), bytes([1, 1]))
    fw.cpu.mem_write(PROFILE + field("CurveProfile.right.options.clamp"), bytes([1]))
    fw.cpu.mem_write(STATE + field("CurveState.left_stick"),
                     struct.pack("<8h4H", -32768, 7, 0, 0, 24000, -32000, 0, 0, 1023, 0, 0, 800))
    fw.cpu.mem_write(STATE + field("CurveState.left"), bytes([70, 80, 90, 100]))
    fw.call(transform, PROFILE, STATE, out)
    scale = (32767 << 12) // 40000
    sticks, triggers = out + field("FrameResult.sticks"), out + field("FrameResult.lt")
    mouse = out + field("FrameResult.extra.mouse.dx")
    assert struct.unpack("<4h", fw.cpu.mem_read(sticks, 8)) == (
        32767, -7, 24000 * scale >> 12, -32000 * scale >> 12)
    assert struct.unpack("<2H", fw.cpu.mem_read(triggers, 4)) == (1023, 0)
    assert fw.cpu.mem_read(out + field("FrameResult.extra.feedback"), 4) == bytes([70, 80, 90, 100])
    assert fw.cpu.mem_read(out + field("FrameResult.extra.has_feedback"), 1) == b"\x01"

    # Disabled channels leave the caller's values alone. A disabled
    # trigger also clears the last result in the curve state.
    fw.cpu.mem_write(PROFILE + field("CurveProfile.left.options.enabled"), b"\0")
    fw.cpu.mem_write(PROFILE + field("CurveProfile.lt.enabled"), b"\0")
    fw.cpu.mem_write(out, bytes([0x55]) * 14)
    fw.call(transform, PROFILE, STATE, out)
    assert fw.cpu.mem_read(sticks, 4) == b"\x55" * 4
    assert fw.cpu.mem_read(triggers, 2) == b"\x55" * 2
    assert fw.cpu.mem_read(STATE + field("CurveState.lt.output"), 2) == bytes(2)

    # Give the gyro a linear curve and select the mouse with no margin.
    # The filter retains one unit of movement and reverses screen Y.
    linear = fw.cpu.mem_read(PROFILE + field("CurveProfile.left.curve"), field("Curve"))
    fw.cpu.mem_write(PROFILE + field("CurveProfile.gyro.curve"), bytes(linear))
    fw.cpu.mem_write(PROFILE + field("CurveProfile.gyro.invert"), bytes([0, 0, 3, 1, 2, 0]))
    fw.cpu.mem_write(STATE + field("CurveState.gyro.sample"), struct.pack("<2h", 1024, 2048))
    fw.cpu.mem_write(STATE + field("CurveState.gyro.active"), b"\x01")
    fw.call(transform, PROFILE, STATE, out)
    assert struct.unpack("<bb", fw.cpu.mem_read(mouse, 2)) == (3, -7)
    assert fw.cpu.mem_read(out + field("FrameResult.extra.has_mouse"), 1) == b"\x01"
    assert struct.unpack("<2i", fw.cpu.mem_read(STATE + field("CurveState.gyro.fraction"), 8)) == (255, -255)

    fw.cpu.mem_write(STATE + field("CurveState.gyro.active"), b"\0")
    fw.call(transform, PROFILE, STATE, out)
    assert fw.cpu.mem_read(mouse, 2) == bytes(2)
    assert fw.cpu.mem_read(STATE + field("CurveState.gyro.fraction"), 24) == bytes(24)
    print("Radial clamp, trigger gating, feedback and gyro mouse output passed")


def check_feedback(fw):
    for points, slopes in (
        ([(4, 16), (244, 136)], [32768]),
        ([(0, 0), (128, 192), (224, 0)], [98304, -131072]),
        ([(0, 0), (80, 80), (80, 220), (255, 45)], [65536, 0, -65536]),
        ([(10, 10), (100, 200), (200, 30)], [262144, -262144]),
    ):
        curve = bytearray(field("Curve8"))
        struct.pack_into("<5B", curve, 0, *points[0], *points[-1], len(points) - 2)
        for i, point in enumerate(points[1:-1]):
            struct.pack_into("<BB", curve, field("Curve8.points") + i * field("Point8"), *point)
        for i, slope in enumerate(slopes):
            struct.pack_into("<i", curve, field("Curve8.slope") + 4 * i, slope)
        fw.cpu.mem_write(BUFFER, bytes(curve))
        for value in range(256):
            expected = points[0][1] if value < points[0][0] else points[-1][1]
            for i, (x, y) in enumerate(points[:-1]):
                if x <= value < points[i + 1][0]:
                    expected = y + (value - x) * slopes[i] // 65536
                    break
            assert fw.call(sym("eval_feedback"), value, BUFFER) == max(0, min(255, expected))
    print("All 8-bit feedback inputs, repeated knots, signed slopes and saturation passed")


def check_motion_output(fw):
    frame, out, runtime = BUFFER, BUFFER + 64, RUNTIME
    sticks = out + field("FrameResult.sticks")
    samples = []

    def evaluate(level, curve, clamp):
        assert clamp == 1
        samples.append((level, curve))
        return speed << 8

    fw.stub(sym("eval_curve"), evaluate, 3)
    fw.call(sym("tilt_reset"))
    fw.cpu.mem_write(frame + field("MappingInput.accel"), struct.pack("<3h", 4096, -4096, 0))
    speed = 255
    # Key 1 toggles tilt on a rising edge, key 2 enables it while held.
    for stick in (0, 1):
        fw.cpu.mem_write(TILT, bytes([1, 0, 1, stick, 1, 0, 0, 0, 1, 2, 1, 0, 1, 2]))
        for buttons, active in [(0, 0), (2, 1), (2, 1), (0, 1), (2, 0), (4, 1), (0, 0)]:
            samples.clear()
            fw.cpu.mem_write(frame + field("MappingInput.buttons"), struct.pack("<I", buttons))
            axes = [10, -10, 20, -20]
            fw.cpu.mem_write(sticks, struct.pack("<4h", *axes))
            fw.call(sym("tilt_apply"), runtime, frame, out, 1)
            if active:
                axes[2 * stick:2 * stick + 2] = [32767, -32768]
            assert list(struct.unpack("<4h", fw.cpu.mem_read(sticks, 8))) == axes
            assert samples == [(32767, TILT + field("TiltMapping.tilt"))] * (active * 2)

    def move(x, y, elapsed, expected):
        fw.cpu.mem_write(frame + field("MappingInput.sticks"), struct.pack("<4h", 0, 0, x, y))
        fw.cpu.mem_write(out, bytes(field("FrameResult")))
        fw.call(sym("tilt_apply"), runtime, frame, out, elapsed)
        assert struct.unpack("<bb", fw.cpu.mem_read(out + field("FrameResult.extra.mouse.dx"), 2)) == expected
        assert fw.cpu.mem_read(out + field("FrameResult.extra.has_mouse"), 1)[0] == any(expected)

    fw.cpu.mem_write(TILT, bytes([0, 0, 0, 0, 0, 1, 1]))
    fw.cpu.mem_write(TILT + field("TiltMapping.mouse"), struct.pack("<H", 100))
    speed = 1
    move(100, 0, 20, (0, 0))
    move(100, 0, 20, (1, 0))
    move(0, 100, 20, (0, 0))
    move(0, 99, 1, (0, 0))  # Inside the dead zone, discard the half pixel.
    move(0, 100, 20, (0, 0))
    move(0, 100, 20, (0, -1))
    speed = 255
    move(-32768, -32768, 100, (-128, 127))
    assert samples[-1] == (32767, TILT + field("TiltMapping.mouse"))
    print("Tilt gates, stick saturation, signed mouse fractions and dead zone reset passed")


def check_motion(fw):
    fw.stub(sym("calc_slopes"), lambda curve: None, 1)
    curve = bytes([0, 0, 255, 255, 0, 0, 0, 0, 0])
    tilt = bytes([33, 18, 0, 1, 1, 3]) + curve + bytes([2, 0, 2, 1, 23])
    mouse = bytes([34, 11, 1, 1]) + curve
    mask = bytes([35, 3, 0, 15, 7])
    end = b"\xff\x00"

    def load(data, version=10):
        fw.cpu.mem_write(BUFFER, data)
        return fw.call(sym("load_gyro_mappings"), BUFFER, 0, len(data), version, 2)

    assert load(tilt + mouse + mask + end)
    assert fw.call(sym("tilt_mapped"))
    config = fw.cpu.mem_read(TILT, field("TiltMapping"))
    assert config[:18] == bytes([1, 0, 1, 1, 3, 1, 1, 1, 1, 2, 0, 1, 2, 23, 7, 0, 0, 0])
    for item in (tilt, mouse, mask):
        assert not load(item + item + end)
        for size in range(len(item) + 1):
            assert not load(item[:size])
    for data in [end + end, tilt + end + b"\0", bytes([35, 3, 2, 7, 7]) + end,
                 bytes([35, 3, 0, 4, 7]) + end, tilt[:-1] + b"\x18" + end]:
        assert not load(data)
        assert fw.cpu.mem_read(TILT, field("TiltMapping")) == config

    # Indicate two trigger zones, a left stick zone and exclusive right-stick mouse.
    fw.cpu.mem_write(LAYER + field("MappingLayer.triggers"),
                     b"\1\1".ljust(field("TriggerZones"), b"\0") * 2)
    fw.cpu.mem_write(LAYER + field("MappingLayer.sticks"), b"\1\0\1")
    profile, state = curve_state(fw)
    output = BUFFER + 32
    fw.cpu.mem_write(output, struct.pack("<4hHHH", 1, 2, 3, 4, 5, 6, 7))
    fw.cpu.mem_write(profile + field("CurveProfile.gyro.enabled"), b"\1")
    fw.cpu.mem_write(profile + field("CurveProfile.gyro.options.target"), b"\1")
    fw.cpu.mem_write(state + field("CurveState.gyro.stick_x"), struct.pack("<hh", -11, 12))
    fw.call(sym("mask_axes"), LAYER, output)
    assert struct.unpack("<4hHHH", fw.cpu.mem_read(output, 14)) == (-11, 12, 0, 0, 5, 0, 0)
    assert load(end, version=9)
    assert not fw.call(sym("tilt_mapped"))
    assert fw.cpu.mem_read(TILT, field("TiltMapping")) == bytes(field("TiltMapping"))
    print("Motion records, duplicate and truncated tags, layer masks and legacy reset passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_action(Firmware(elf))
    check_validation(Firmware(elf))
    check_slopes(Firmware(elf))
    check_expansion(Firmware(elf))
    check_control_points(Firmware(elf))
    check_curve_index(Firmware(elf))
    check_curve_records(Firmware(elf))
    check_gyro_keys(Firmware(elf))
    check_interpolation(Firmware(elf))
    check_mouse_filter(Firmware(elf))
    check_feedback(Firmware(elf))
    check_axis_transform(Firmware(elf))
    check_motion(Firmware(elf))
    check_motion_output(Firmware(elf))
