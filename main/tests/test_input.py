"""Run the controller's input scan and SRAM filters with synthetic samples."""
import random
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

INPUTS = BUFFER + 256


def check_debounce(fw):
    assert fw.call(0x08017500, 0, 0) == 255
    for first in (0, 1):
        fw.call(0x080174f4, BUFFER)
        level = 255
        for pressed, count in ((first, 7), (1 - first, 2), (first, 12), (1 - first, 9)):
            for n in range(1, count + 1):
                if n == 8:
                    level = pressed
                assert fw.call(0x08017500, BUFFER, pressed) == level
    print("Eight-scan debounce, bounce cancellation and initial unknown state passed")


def check_scan(fw):
    axes = struct.pack("<6H", 1024, 2000, 1234, 4095, 1, 90)
    pins = [0, 0, 0, 1]
    fw.stub(0x08012248, lambda dest: fw.cpu.mem_write(dest, axes), 1)
    fw.stub(0x08012294, lambda dest: fw.cpu.mem_write(dest, struct.pack("<4I", *pins)), 1)
    fw.stub(0x080122bc, lambda: 3, 0)
    fw.call(0x080179f0)
    buttons = b"\x11\x42\x80\x00"
    fw.cpu.mem_write(INPUTS, buttons)
    fw.cpu.mem_write(INPUTS + 8, b"\x01")
    for missed in range(7):
        if missed:
            fw.cpu.mem_write(INPUTS, bytes(9))
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 76, 4) == (buttons if missed <= 5 else bytes(4))
        assert fw.cpu.mem_read(INPUTS + 80, 1) == b"\x01"
        assert fw.cpu.mem_read(INPUTS + 37, 1) == b"\x07"
        assert fw.cpu.mem_read(INPUTS + 40, 12) == axes

    pins[0] = 1
    for n in range(1, 10):
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 79, 1)[0] == (8 if n >= 8 else 0)

    values = bytes(range(1, 23))
    fw.cpu.mem_write(BUFFER, values)
    for flags in range(32):
        fw.cpu.mem_write(INPUTS, bytes(148))
        fw.call(0x080179f0)
        fw.call(0x08017964, flags, BUFFER, len(values))
        fw.call(0x08017a18, INPUTS)
        assert fw.cpu.mem_read(INPUTS + 76, 4) == (values[:4] if flags & 1 else bytes(4))
        assert fw.cpu.mem_read(INPUTS + 40, 12) == (values[6:18] if flags & 8 else axes)
        assert fw.cpu.mem_read(INPUTS + 37, 1)[0] == (11 if flags & 2 else 7)
        assert fw.cpu.mem_read(INPUTS + 4, 5) == (bytes((21, 20, 0, 22, 1)) if flags & 16 else bytes(5))
    print("Five missed scans, local Home key and 32 input override masks passed")


def check_input_defaults(fw):
    fw.call(0x08017550)
    assert fw.call(0x080177c8) == 255
    assert fw.call(0x080177d4) == 0
    assert fw.call(0x08017808, 3100) == 3100
    fw.call(0x080177f4, 3700, 2)
    assert fw.call(0x08017808, 3100) == 3700
    fw.call(0x080177f4, 0, 0)
    assert fw.call(0x08017808, 3100) == 3100
    print("Initial switch state and battery voltage override passed")


def check_battery(fw):
    for charging, table in enumerate((0x08030de0, 0x08030dc8)):
        curve = struct.unpack("<11H", fw.cpu.mem_read(table, 22))
        for old in range(11):
            for i, boundary in enumerate(curve):
                limit = boundary + 5 * (i >= old)
                for mv in (limit, limit + 1):
                    fw.call(0x080177e0, BUFFER)
                    fw.cpu.mem_write(BUFFER + 12, bytes([old]))
                    bars = fw.call(0x08017818, BUFFER, mv, charging)
                    step = min(i + (mv > limit), 10)
                    assert fw.cpu.mem_read(BUFFER + 12, 1)[0] == step
                    assert bars == (step + 1) // 2

        fw.call(0x080177e0, BUFFER)
        samples = [0] * 5
        step = 5
        for n, mv in enumerate((*curve, *reversed(curve))):
            samples[n % 5] = mv
            count = min(n + 1, 5)
            mean = sum(samples) // count
            step = next((i for i, value in enumerate(curve)
                         if mean <= value + 5 * (i >= step)), 10)
            assert fw.call(0x08017818, BUFFER, mv, charging) == (step + 1) // 2
            expected = struct.pack("<5H3B", *samples, (n + 1) % 5, count, step)
            assert fw.cpu.mem_read(BUFFER, 13) == expected
    print("Battery curves, five-sample window and 5 mV hysteresis passed")


def check_mode_switch(fw):
    events = []
    fw.stub(0x08011594, lambda: 0, 0)
    fw.stub(0x08021ab8, lambda: BUFFER, 0)
    fw.stub(0x08027634, lambda target, old, new: events.append((target, old, new)), 3)
    fw.call(0x08017550)

    def sample(mode, count):
        fw.cpu.mem_write(INPUTS + 37, bytes([mode << 1 | 1]))
        for _ in range(count):
            fw.call(0x080175a8, INPUTS)

    sample(1, 7)
    sample(3, 1)
    sample(1, 7)
    assert fw.call(0x080177c8) == 255
    sample(1, 1)
    assert fw.call(0x080177c8) == 1 and not events
    previous = 1
    for link_mode in (6, 0, 2, 5):
        fw.cpu.mem_write(BUFFER, bytes([link_mode]))
        for mode in (2, 3, 4, 5, 6, 7, 1):
            sample(mode, 7)
            sample(0, 2)  # A missing sample preserves the pending count.
            assert fw.call(0x080177c8) == previous
            total = len(events)
            sample(mode, 5)
            assert fw.call(0x080177c8) == mode
            target = {1: 1, 2: 6 if link_mode == 6 else 2, 3: 5}.get(mode, link_mode)
            assert events[total:] == [(target, previous, mode)]
            assert fw.call(0x080177d4) == len(events)
            previous = mode
    print("Mode switch debounce, gaps, initial selection and link notifications passed")


def check_motion(fw):
    def sample(accel, gyro):
        fw.cpu.mem_write(accel, struct.pack("<3h", 12, -24, 3000))
        fw.cpu.mem_write(gyro, struct.pack("<3h", 7, 42, 99))
        return 0

    fw.stub(0x080125a4, sample, 2)
    fw.call(0x080178fc, INPUTS)
    assert struct.unpack("<6hB", fw.cpu.mem_read(INPUTS + 54, 13)) == (-99, 7, 42, 12, -24, 3000, 1)
    print("Gyroscope orientation and accelerometer order passed")


def check_filter(fw):
    state = BUFFER + 64
    result = BUFFER + 128
    fw.call(0x080178e4, state)
    rng = random.Random(7228)
    expected = []
    for n in range(256):
        if n == 0:
            raw = [2048] * 6
        elif n == 1:
            raw = [2048 + d for d in (-801, -800, -41, 40, 41, 799)]
        else:
            raw = [rng.randint(-100, 4095) for _ in range(6)]
        fw.cpu.mem_write(BUFFER, struct.pack("<6i", *raw))
        fw.call(0x080301f0, BUFFER, state, result, limit=10000)
        if not expected:
            expected = raw.copy()
        else:
            for i, old in enumerate(expected):
                change = max(0, min(760, abs(raw[i] - old) - 40))
                weight = 3277 + (29491 * change) // 760
                expected[i] = old + ((weight * (raw[i] - old)) >> 15)
        assert struct.unpack("<6i", fw.cpu.mem_read(state, 24)) == tuple(expected)
        assert struct.unpack("<6I", fw.cpu.mem_read(result, 24)) == tuple(max(v, 0) for v in expected)
    print("256 six-axis filter samples including both weight boundaries passed")


def check_stick_filter(fw):
    raw, axes = BUFFER + 384, BUFFER + 392

    def sample(values):
        fw.cpu.mem_write(raw, struct.pack("<4h", *values))
        fw.call(0x20000eac, BUFFER, raw, axes, 1)
        return struct.unpack("<4h", fw.cpu.mem_read(axes, 8))

    def centers():
        return struct.unpack("<4i", fw.cpu.mem_read(BUFFER + 72, 16))

    fw.call(0x080180dc, BUFFER)
    fw.cpu.mem_write(BUFFER, struct.pack("<H", 2))
    original = centers()
    near = tuple(x + 10 for x in original)
    moved = (*near[:3], original[3] + 3000)

    # Motion inside the 24-count hysteresis band is ignored.
    assert sample([x + 1 for x in original]) == (0, 0, 0, 0)
    limits = (-32768, 32767, -32768, 32767)
    assert sample(limits) == limits

    # One moving axis invalidates the entire automatic centering window.
    sample(near)
    sample(moved)
    sample(near)
    assert centers() == original
    sample(near)
    assert centers() == near

    # Manual calibration accepts each stationary axis independently.
    fw.call(0x08018210, BUFFER)
    sample(original)
    sample(moved)
    assert centers() == tuple(x + 5 for x in original[:3]) + (near[3],)
    assert fw.cpu.mem_read(BUFFER + 176, 4) == bytes((1, 1, 1, 0))
    assert sample(limits) == limits
    print("Automatic and manual stick centering and signed axis limits passed")


def check_rebound(fw):
    axes = BUFFER + 160

    def sample(values, ms=1):
        fw.cpu.mem_write(axes, struct.pack("<4h", *values))
        fw.call(0x20001f7c, BUFFER, axes, ms)
        return struct.unpack("<4h", fw.cpu.mem_read(axes, 8))

    def pair(offset):
        return struct.unpack("<2i", fw.cpu.mem_read(BUFFER + offset, 8))

    fw.call(0x080184c0, BUFFER)
    assert sample((16000, 0, 0, -16000)) == (16000, 0, 0, -16000)
    # Left skips across the center between samples. Right lands inside it.
    assert sample((-16000, 0, 0, -100)) == (-250, 0, 0, -2)
    assert pair(144) == (0, 100)
    assert pair(152) == (49053, 32587)
    sample((0, 0, 0, 0), 6)
    sample((0, 0, 0, 0), 2)
    # Both gates just closed. The exported flags describe the sample just processed.
    assert pair(128) == (1, 1)
    for offset in (0, 60):
        assert fw.cpu.mem_read(BUFFER + offset + 8, 2) == bytes(2)
        assert fw.cpu.mem_read(BUFFER + offset + 16, 2) == struct.pack("<H", 22)

    for value in (128, 512, 2048, 8192):
        assert sample((8192, 0, 0, -8192), 8) == (value, 0, 0, -value)
        assert pair(128) == (0, 0)

    fw.call(0x080184c0, BUFFER)
    sample((7200, 0, 0, -7200), 10)
    slow = (-7200, 0, 0, -80)
    assert sample(slow, 10) == slow
    assert pair(128) == (0, 0)
    fw.call(0x080184c0, BUFFER)
    sample((-32768, -32768, 0, 0), 0)
    assert pair(120) == (0x7fffffff, 0)
    print("Stick crossings, rebound suppression, release ramp and radius saturation passed")


def check_stick_calibration(fw):
    def axes(offset):
        return struct.unpack("<4i", fw.cpu.mem_read(BUFFER + offset, 16))

    fw.call(0x080180dc, BUFFER)
    original = axes(72)
    assert original == (11892, 11302, 11548, 11846)
    fw.call(0x08018210, BUFFER)
    assert axes(128) == (0x7fffffff,) * 4
    assert axes(144) == (-0x80000000,) * 4
    assert axes(160) == original
    assert fw.cpu.mem_read(BUFFER + 176, 4) == bytes(4)
    measured = (11500, 11600, 11700, 11800)
    fw.cpu.mem_write(BUFFER + 72, struct.pack("<4i", *measured))
    fw.call(0x080182f0, BUFFER)
    assert axes(72) == original
    fw.cpu.mem_write(BUFFER + 72, struct.pack("<4i", *measured))
    fw.call(0x080182f0, BUFFER)
    assert axes(72) == measured

    # An unqualified center falls back to the saved value. A reversed range
    # skips that axis altogether. Only a span above 4000 is trimmed.
    fw.call(0x08018210, BUFFER)
    fw.cpu.mem_write(BUFFER + 72, struct.pack("<4i", *original))
    fw.cpu.mem_write(BUFFER + 128, struct.pack("<4i", 5000, 9000, 8000, 15000))
    fw.cpu.mem_write(BUFFER + 144, struct.pack("<4i", 18000, 13000, 12001, 10000))
    fw.cpu.mem_write(BUFFER + 176, bytes((1, 0, 1, 0)))
    fw.call(0x08018284, BUFFER)
    assert axes(72) == (original[0], measured[1], original[2], original[3])
    assert axes(92) == (7000, 9000, 10000, 7026)
    assert axes(108) == (16000, 13000, 10001, 18467)
    assert fw.cpu.mem_read(BUFFER + 124, 4) == bytes(4)
    print("Stick centers, cancellation and travel trimming boundaries passed")


def check_calibration_update(fw):
    context = 0x20004d80
    results = []
    writes = []

    def save_record(key, addr, size, flags):
        writes.append((key, bytes(fw.cpu.mem_read(addr, size))))

    fw.stub(0x08021c1c, lambda: BUFFER + 160, 0)
    fw.stub(0x08021c24, lambda: BUFFER + 224, 0)
    fw.stub(0x0801cdbc, lambda *args: results.append(args), 5)
    fw.stub(0x08021c48, save_record, 4)
    for entry in (0x08020b40, 0x08023e04, 0x0801a2d0, 0x08024520, 0x0801f5f0):
        fw.stub(entry, lambda: None, 0)
    fw.call(0x08017ce8, limit=10000)

    def tick(ms, inputs=0):
        fw.call(0x08030200, ms, inputs, limit=12000)

    def remaining():
        return struct.unpack("<I", fw.cpu.mem_read(context + 652, 4))[0]

    # A missing sample still advances the timeout. Zero elapsed time counts as one tick.
    fw.call(0x08017cac)
    tick(0)
    assert remaining() == 59999
    tick(59998)
    assert remaining() == 1
    tick(1)
    assert remaining() == 0
    assert not writes

    # Each stick axis and trigger has its own 10000-count travel requirement.
    fw.call(0x08017cc4)
    tick(1)
    fw.cpu.mem_write(context + 128, struct.pack("<8i", 0, 0, 50, 1, 10000, 9999, 0, 11000))
    fw.cpu.mem_write(context + 640, struct.pack("<4H", 1, 10001, 5, 10004))
    tick(1)
    assert fw.cpu.mem_read(context + 668, 1) == b"\x19"
    fw.call(0x08017cd0)
    tick(1)
    assert results == [(0, 3, 0x19, 0, 0)]
    assert not writes

    # A complete factory pass saves the stick record and both trigger ranges.
    fw.call(0x08017cc4)
    tick(1)
    fw.cpu.mem_write(context + 128, struct.pack("<8i", *([5000] * 4 + [19000] * 4)))
    fw.cpu.mem_write(context + 176, bytes([1] * 4))
    fw.cpu.mem_write(context + 384 + 66, b"\x01")
    ranges = struct.pack("<4H", 1500, 15000, 100, 14000)
    fw.cpu.mem_write(context + 640, ranges)
    tick(1)
    fw.call(0x08017cd0)
    tick(1)
    assert results[-1] == (0, 0, 0x3f, 15, 1)
    assert len(writes) == 1
    key, record = writes[0]
    assert key == 1 and len(record) == 60
    assert record[:2] == b"\x1c\xca" and record[-8:] == ranges

    # Activity uses a strict threshold and must handle the most negative int16_t.
    fw.cpu.mem_write(BUFFER + 92, b"\x01")
    for value, active in ((24576, 0), (-24576, 0), (24577, 1), (-32768, 1)):
        fw.cpu.mem_write(BUFFER + 82, struct.pack("<h", value))
        tick(1, BUFFER)
        assert fw.cpu.mem_read(BUFFER + 144, 1)[0] == active
    print("Calibration timeout, factory results, saved ranges and stick activity passed")


def check_calibration_records(fw):
    context = 0x20004d80
    gyro = BUFFER + 64
    fw.stub(0x08021c1c, lambda: BUFFER, 0)
    fw.stub(0x08021c24, lambda: gyro, 0)
    fw.cpu.mem_write(gyro, struct.pack("<HH6h", 0x1ca1, 2, -5, 50, 22, 6, 7, 8))
    for center, margin, valid in ((4999, 1000, False), (5000, 1000, True),
                                  (25000, 999, False), (25000, 1000, True), (25001, 1001, False)):
        values = [center - margin] * 4 + [center + 1000] * 4 + [center] * 4
        fw.cpu.mem_write(BUFFER, struct.pack("<HH12i4H", 0xca1c, 0, *values, 31, 62, 44, 88))
        assert fw.call(0x08017b2c, BUFFER) == valid
        fw.call(0x08017ce8, limit=10000)
        centers = struct.unpack("<4i", fw.cpu.mem_read(context + 72, 16))
        assert centers == ((center,) * 4 if valid else (11892, 11302, 11548, 11846))
        assert struct.unpack("<3i", fw.cpu.mem_read(context + 384, 12)) == (-1280, 12800, 5632)
    fw.cpu.mem_write(gyro, bytes(2))
    fw.cpu.mem_write(BUFFER, bytes(2))
    fw.call(0x08017ce8, limit=10000)
    assert fw.call(0x08017fbc, context + 384) == 0
    assert struct.unpack("<i", fw.cpu.mem_read(context + 72, 4)) == (11892,)
    print("Calibration record signatures, stick bounds and gyro bias loading passed")


def check_gyro_bias(fw):
    for raw, expected in (((127, 128, 129), (0, 1, 1)), ((-127, -128, -384), (0, -1, -2))):
        fw.cpu.mem_write(BUFFER, struct.pack("<3i", *raw))
        fw.cpu.mem_write(INPUTS, b"\xff" * 12)
        fw.call(0x08017fc4, BUFFER, INPUTS, INPUTS + 6)
        assert struct.unpack("<6h", fw.cpu.mem_read(INPUTS, 12)) == expected + (0, 0, 0)
        fw.call(0x08017fc4, BUFFER, 0, 0)
    print("Signed Q8 rounding and zero accelerometer offsets passed")


def check_gyro_filter(fw):
    accel = (10, -400, 16700)
    bias = (25, 10, -25)
    output = INPUTS + 12

    def sample(raw, ms=4):
        fw.cpu.mem_write(INPUTS, struct.pack("<6h", *raw, *accel))
        fw.call(0x20000a8c, BUFFER, INPUTS, INPUTS + 6, output, output + 6, ms)
        return struct.unpack("<6h", fw.cpu.mem_read(output, 12))

    fw.call(0x08017fb0, BUFFER)
    for n in range(400):
        raw = (120, 90, -30) if n < 200 else bias
        assert sample(raw, 1) == (0,) * 6
        assert fw.call(0x08017fbc, BUFFER) == (n == 399)

    assert sample((-32768, 10, 32767)) == (-32768, 0, 32767) + accel
    for n in range(750):
        expected = (0, 0, 0) if n == 749 else (3, -2, -1)
        assert sample((28, 8, -26)) == expected + accel
    assert fw.call(0x0801806c, BUFFER) == 1
    assert fw.call(0x08018058, BUFFER) == 1
    assert fw.call(0x08018058, BUFFER) == 0

    # Only manual calibration accepts this large a bias.
    for _ in range(750):
        sample((96, 1, -100))
    assert fw.call(0x0801806c, BUFFER) == 1
    fw.call(0x08018074, BUFFER)
    for _ in range(750):
        sample((96, 1, -100))
    assert fw.call(0x08018094, BUFFER) == 1
    assert fw.call(0x0801806c, BUFFER) == 2
    assert sample((97, 3, -103)) == (1, 2, -3) + accel
    print("Gyro startup, saturating correction and automatic and manual calibration passed")


def check_stick_radius(fw):
    # Reference pairs cover the center threshold, quadrant changes, the
    # last-to-first sector interpolation and both signs at full deflection.
    cases = (
        ((0, 0, 256, 0), (0, 0, 256, 0)),
        ((0, 257, 0, -257), (0, 522, 0, -510)),
        ((-256, -1, -257, -1), (-256, -1, -226, 0)),
        ((1000, 0, 1000, 0), (1645, 0, 1692, 0)),
        ((3000, 1500, 3000, 1500), (5745, 2872, 5510, 2755)),
        ((-12678, 8356, -12678, 8356), (-15700, 10348, -15380, 10137)),
        ((-910, -6000, -910, -6000), (-1647, -10865, -1553, -10242)),
        ((15000, -125, 15000, -125), (18214, -151, 18531, -154)),
        ((26878, -1, 26878, -1), (28500, -1, 28143, -1)),
        ((32767, 32767, -32768, -32768), (23170, 23170, -23170, -23170)),
        ((-32768, 32767, 32767, -32768), (-23170, 23169, 23169, -23170)),
    )
    fw.call(0x20001540, 0)
    fw.call(0x200012c0, 0, 0, BUFFER)
    fw.call(0x200012c0, 1, BUFFER, 0)
    for axes, expected in cases:
        fw.cpu.mem_write(BUFFER, struct.pack("<4h", *axes))
        fw.call(0x20001540, BUFFER)
        assert struct.unpack("<4h", fw.cpu.mem_read(BUFFER, 8)) == expected
    print("Stick center, sector interpolation and full-scale correction passed")


def check_trigger_compensation(fw):
    def clamp(x):
        return min(32767, max(-32768, x))

    def correction(travel, slope, offset):
        if travel <= 2:
            return 0
        distance = (abs(slope) * travel + 127) // 255
        return offset + (distance if slope > 0 else -distance)

    fw.call(0x200020ec, 255, 255, 0)
    for left in range(256):
        right = 255 - left
        offsets = (correction(left, 128, -2), correction(left, -294, 16),
                   correction(right, -28, 1), correction(right, -27, -1))
        for axes in ((0, 0, 0, 0), (32767,) * 4, (-32768,) * 4, (2301, -905, -15700, 612)):
            expected = tuple(clamp(v - d) for v, d in zip(axes, offsets))
            data = struct.pack("<4h", *axes)
            fw.cpu.mem_write(BUFFER, data)
            fw.call(0x20001fe8, left, BUFFER, BUFFER + 2)
            fw.call(0x20002064, right, BUFFER + 4, BUFFER + 6)
            assert struct.unpack("<4h", fw.cpu.mem_read(BUFFER, 8)) == expected
            fw.cpu.mem_write(BUFFER, data)
            fw.call(0x200020ec, left, right, BUFFER)
            assert struct.unpack("<4h", fw.cpu.mem_read(BUFFER, 8)) == expected
    print("Both sticks compensated at every trigger position")


def check_trigger_guard(fw):
    idle = BUFFER + 8
    fw.call(0x080184cc, BUFFER)

    def sample(lt, rt, elapsed, analog=(1, 1)):
        fw.call(0x080184d8, BUFFER, 0, lt, rt, *analog, elapsed, idle)
        left, right, delay_l, delay_r = struct.unpack("<BBHH", fw.cpu.mem_read(BUFFER, 6))
        assert fw.cpu.mem_read(idle, 2) == bytes((not left, not right))
        return delay_l, delay_r

    assert sample(25, 26, 10) == (0, 1000)
    assert sample(26, 0, 0) == (1000, 999)
    assert sample(1, 0, 998) == (1000, 1)
    assert sample(0, 0, 1) == (999, 0)
    assert sample(25, 255, 1) == (1000, 1000)
    assert sample(255, 0, 1, (0, 1)) == (0, 999)
    assert sample(0, 0, 65535) == (0, 0)
    print("Trigger centering threshold, idle timeouts and digital override passed")


def check_trigger_stops(fw):
    fw.call(0x08018578, BUFFER)
    steps = [
        (0, 50, 0, 80, (1, 50, 1, 80)),
        (1, 50, 0, 81, (0, 255, 1, 81)),
        (0, 100, 1, 82, (0, 0, 0, 255)),
        (0, 101, 0, 132, (1, 101, 0, 0)),
        (0, 10, 0, 133, (1, 10, 1, 133)),
    ]
    for left, lt, right, rt, expected in steps:
        values = fw.call(0x08018580, BUFFER, left, lt, right, rt)
        assert struct.unpack("<4B", struct.pack("<I", values)) == expected
    print("Independent trigger stops and 50-unit release threshold passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_debounce(Firmware(elf))
    check_scan(Firmware(elf))
    check_input_defaults(Firmware(elf))
    check_battery(Firmware(elf))
    check_mode_switch(Firmware(elf))
    check_motion(Firmware(elf))
    check_filter(Firmware(elf))
    check_stick_calibration(Firmware(elf))
    check_stick_filter(Firmware(elf))
    check_rebound(Firmware(elf))
    check_calibration_records(Firmware(elf))
    check_calibration_update(Firmware(elf))
    check_gyro_bias(Firmware(elf))
    check_gyro_filter(Firmware(elf))
    check_stick_radius(Firmware(elf))
    check_trigger_compensation(Firmware(elf))
    check_trigger_guard(Firmware(elf))
    check_trigger_stops(Firmware(elf))
