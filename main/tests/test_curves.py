"""Exercise profile actions and analog response on the Cortex-M3. The states
behind them are taken apart in tests/native/test_axis_curves.c."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

# Room for what the curves are given and leave.
RUNTIME, INPUT, FRAME = BUFFER + 0x2000, BUFFER + 0x1000, BUFFER + 0x1080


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
    raw, room = BUFFER + 64, 32
    for count in range(256):
        data = bytes([4, 6, 240, 238, count, 15, 39, 101, 210])
        fw.cpu.mem_write(BUFFER, data)
        fw.cpu.mem_write(raw, b"?" * room)
        fw.call(sym("read_curve"), BUFFER, raw)
        n = min(2, count)
        expected = data[:4] + bytes([n]) + data[5:5 + 2 * n]
        assert fw.cpu.mem_read(raw, room) == expected.ljust(room, b"?")
        assert fw.call(sym("valid_curve"), raw)
        assert fw.call(sym("valid_curve"), BUFFER) == (count <= 2)

    for x in range(256):
        for end, first, second in ((200, x, 180), (200, 32, x), (x, 32, 180)):
            data = bytes([32, 12, end, 0, 2, first, 255, second, 0])
            fw.cpu.mem_write(BUFFER, data)
            valid = 32 < end and 32 <= first <= second <= end
            assert fw.call(sym("valid_curve"), BUFFER) == valid
    print("Control point bounds and ordering passed")


def stored(points):
    """A curve of up to four points in the bytes of a profile."""
    ends = bytes([*points[0], *points[-1], len(points) - 2])
    return ends + b"".join(bytes(point) for point in points[1:-1])


def check_interpolation(fw):
    curve = BUFFER + 32

    def evaluate(points, samples):
        # A stick curve is the stored one times 128.
        fw.cpu.mem_write(BUFFER, stored(points))
        fw.call(sym("expand_stick_curve"), BUFFER, curve)
        end, top = (128 * v for v in points[-1])
        for value, expected in samples:
            assert fw.call(sym("eval_curve"), value, curve, 0) == expected
            assert fw.call(sym("eval_curve"), value, curve, 1) == (top if value >= end else expected)

    evaluate([(1, 2), (10, 20)], [(0, 256), (128, 256), (129, 258), (1280, 2560), (65535, 65535)])
    evaluate([(0, 1), (1, 2), (2, 1)], [(127, 255), (128, 256), (129, 255), (400, 0)])
    evaluate([(0, 0), (1, 1), (1, 2), (1, 3)], [(127, 127), (128, 384), (129, 129)])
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


def check_feedback(fw):
    for points, slopes in (
        ([(4, 16), (244, 136)], [32768]),
        ([(0, 0), (128, 192), (224, 0)], [98304, -131072]),
        ([(0, 0), (80, 80), (80, 220), (255, 45)], [65536, 0, -65536]),
        ([(10, 10), (100, 200), (200, 30)], [138353, -111411]),
    ):
        fw.cpu.mem_write(BUFFER, stored(points))
        fw.call(sym("calc_slopes8"), BUFFER)
        for value in range(256):
            expected = points[0][1] if value < points[0][0] else points[-1][1]
            for i, (x, y) in enumerate(points[:-1]):
                if x <= value < points[i + 1][0]:
                    expected = y + (value - x) * slopes[i] // 65536
                    break
            assert fw.call(sym("eval_feedback"), value, BUFFER) == max(0, min(255, expected))
    print("All 8-bit feedback inputs, repeated knots and signed slopes passed")


def check_records(fw):
    """Stored records to a frame, through the state that load_curves() and
    load_gyro_mappings() leave in RAM and transform_axes(), which runs there."""
    line = bytes([0, 0, 255, 255, 0, 0, 0, 0, 0])
    half = bytes([0, 0, 255, 255, 1, 128, 64, 0, 0])
    curves = (bytes([1, 12]) + line + bytes([0, 0, 3]) +      # left stick, both axes inverted
              bytes([2, 12]) + line + bytes([0, 0, 4]) +      # right stick, clamped to a circle
              bytes([3, 11]) + half + bytes(2) +              # left trigger
              # The gyro moves the mouse without a margin while key 5 is held.
              bytes([5, 24]) + line + bytes([0, 0, 0, 3, 0, 5] + [0, 255] * 3 + [1, 2, 0]) +
              bytes([8, 12, 1]) + half + bytes(2) + b"\xff\0")  # left grip
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def sample(name, layout, *values):
        write(INPUT + field("MappingInput." + name), struct.pack(layout, *values))

    def result(name, layout):
        return struct.unpack(layout, read(FRAME + field("FrameResult." + name), struct.calcsize(layout)))

    write(BUFFER, curves)
    assert fw.call(sym("load_curves"), BUFFER, 0, len(curves), limit=90000)
    sample("sticks", "<4hI", -32768, 7, 24000, -32000, 1 << 5)
    sample("lt", "<2H", 512, 1023)
    sample("gyro", "<2h", 1024, 2048)
    sample("left", "<4B", 128, 20, 30, 40)
    fw.call(sym("process_curves"), RUNTIME, INPUT, FRAME, limit=20000)
    scale = (32767 << 12) // 40000
    assert result("sticks", "<4h") == (32767, -7, 24000 * scale >> 12, -32000 * scale >> 12)
    assert result("lt", "<2H") == (256, 1023)
    assert result("extra.mouse.dx", "<2b") == (31, -63)
    assert result("extra.feedback", "<4B") == (64, 20, 30, 40)

    # The tilt drives the left stick, half of one g to just under half of the
    # range, and the right one drives the mouse.
    motion = (bytes([33, 18, 0, 1, 0, 0]) + line + b"\xff" + bytes(4) +
              bytes([34, 11, 1, 1]) + line + b"\xff\0")
    write(BUFFER, motion)
    write(FRAME, bytes(field("FrameResult")))
    assert fw.call(sym("load_gyro_mappings"), BUFFER, 0, len(motion), 10, 1, limit=20000)
    sample("sticks", "<4h", 0, 0, 32767, 0)
    sample("accel", "<3h", -4096, -2048, 0)
    fw.call(sym("tilt_apply"), RUNTIME, INPUT, FRAME, 1, limit=20000)
    assert result("sticks", "<4h") == (32767, -16382, 0, 0)
    assert result("extra.mouse.dx", "<2b") == (6, 0)
    print("Curve and motion records of a profile to sticks, triggers, mouse and motors passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_action(Firmware(elf))
    check_validation(Firmware(elf))
    check_expansion(Firmware(elf))
    check_control_points(Firmware(elf))
    check_interpolation(Firmware(elf))
    check_mouse_filter(Firmware(elf))
    check_feedback(Firmware(elf))
    check_records(Firmware(elf))
