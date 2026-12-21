"""Run the controller's input scan and SRAM filters with synthetic samples."""
import random
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, status, sym

INPUTS = BUFFER + 256


def check_debounce(fw):
    for first in (0, 1):
        fw.call(sym("debounce_init"), BUFFER)
        level = 255
        for pressed, count in ((first, 7), (1 - first, 2), (first, 12), (1 - first, 9)):
            for n in range(1, count + 1):
                if n == 8:
                    level = pressed
                assert fw.call(sym("debounce"), BUFFER, pressed) == level
    print("Eight-scan debounce, bounce cancellation and initial unknown state passed")


def check_input_defaults(fw):
    fw.call(sym("input_filters_init"))
    assert fw.call(sym("stable_mode")) == 255
    assert fw.call(sym("mode_changes")) == 0
    assert fw.call(sym("battery_voltage"), 3100) == 3100
    fw.call(sym("battery_set_voltage"), 3700, 1)
    assert fw.call(sym("battery_voltage"), 3100) == 3700
    fw.call(sym("battery_set_voltage"), 0, 0)
    assert fw.call(sym("battery_voltage"), 3100) == 3100
    print("Initial switch state and battery voltage override passed")


def check_battery(fw):
    # test_scan.c takes every step up and down; here the window of samples runs
    # along both curves.
    for charging, table in enumerate((sym("discharging_mv"), sym("charging_mv"))):
        curve = struct.unpack("<11H", fw.cpu.mem_read(table, 22))
        fw.call(sym("battery_gauge_init"), BUFFER)
        samples = [0] * 5
        step = 5
        for n, mv in enumerate((*curve, *reversed(curve))):
            samples[n % 5] = mv
            count = min(n + 1, 5)
            mean = sum(samples) // count
            step = next((i for i, value in enumerate(curve)
                         if mean <= value + 5 * (i >= step)), 10)
            assert fw.call(sym("battery_bars"), BUFFER, mv, charging) == (step + 1) // 2
    print("Battery curves, five-sample window and 5 mV hysteresis passed")


def check_mode_switch(fw):
    events = []
    fw.stub(sym("ticks"), lambda: 0, 0)
    fw.stub(sym("device_status"), lambda: BUFFER, 0)
    fw.stub(sym("notify_mode_change"), lambda target: events.append(target), 1)
    fw.call(sym("input_filters_init"))

    def sample(mode, count):
        fw.cpu.mem_write(INPUTS + field("Inputs.switches"), bytes([mode << 1 | 1]))
        for _ in range(count):
            fw.call(sym("process_inputs"), INPUTS)

    sample(1, 7)
    sample(3, 1)
    sample(1, 7)
    assert fw.call(sym("stable_mode")) == 255
    sample(1, 1)
    assert fw.call(sym("stable_mode")) == 1 and not events
    previous = 1
    for link_mode in (6, 0, 2, 5):
        fw.cpu.mem_write(BUFFER, status(mode=link_mode))
        for mode in (2, 3, 4, 5, 6, 7, 1):
            sample(mode, 7)
            sample(0, 2)  # A missing sample preserves the pending count.
            assert fw.call(sym("stable_mode")) == previous
            total = len(events)
            sample(mode, 5)
            assert fw.call(sym("stable_mode")) == mode
            target = {1: 1, 2: 6 if link_mode == 6 else 2, 3: 5}.get(mode, link_mode)
            assert events[total:] == [target]
            assert fw.call(sym("mode_changes")) == len(events)
            previous = mode
    print("Mode switch debounce, gaps, initial selection and link notifications passed")


def check_motion(fw):
    def sample(accel, gyro):
        fw.cpu.mem_write(accel, struct.pack("<3h", 12, -24, 3000))
        fw.cpu.mem_write(gyro, struct.pack("<3h", 7, 42, 99))
        return 1

    fw.stub(sym("board_imu_sample"), sample, 2)
    gyro = INPUTS
    fw.call(sym("imu_sample"), gyro, gyro + 6)
    assert struct.unpack("<6h", fw.cpu.mem_read(gyro, 12)) == (-99, 7, 42, 12, -24, 3000)

    # imu_init() answers whether the sensor configured. Without the sensor
    # the motion data are not valid even with a bias, and nothing is
    # published; with it they are valid once there is a bias.
    published = []
    fw.stub(sym("publish_gyro"), lambda record: published.append(record), 1)
    fw.stub(sym("save_learned_bias"), lambda: None, 0)
    fw.cpu.mem_write(BUFFER, bytes(12))
    fw.call(sym("motion_load_bias"), BUFFER)
    controls = INPUTS + 64
    for configured in (0, 1):
        fw.stub(sym("imu_configure"), lambda configured=configured: configured, 0)
        assert fw.call(sym("board_imu_init")) == configured
        assert fw.call(sym("imu_init")) == configured
        published.clear()
        assert fw.call(sym("motion_update"), 1, gyro, gyro + 6, controls) == configured
        assert len(published) == configured
    print("Gyroscope orientation, accelerometer order and a missing sensor passed")


def check_filter(fw):
    state = BUFFER + 64
    result = BUFFER + 128
    fw.call(sym("axis_filter_init"), state)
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
        fw.call(sym("filter_axes"), BUFFER, state, result, limit=10000)
        if not expected:
            expected = raw.copy()
        else:
            for i, old in enumerate(expected):
                change = max(0, min(760, abs(raw[i] - old) - 40))
                weight = 3277 + (29491 * change) // 760
                expected[i] = old + ((weight * (raw[i] - old)) >> 15)
        assert struct.unpack("<6I", fw.cpu.mem_read(result, 24)) == tuple(max(v, 0) for v in expected)
    print("256 six-axis filter samples including both weight boundaries passed")


def check_stick_filter(fw):
    # The calibration behind it is test_sticks.c's; this is process_sticks()
    # as it runs from SRAM, with the window of a real controller.
    raw, axes = BUFFER + 512, BUFFER + 520

    def sample(values):
        fw.cpu.mem_write(raw, struct.pack("<4h", *values))
        fw.call(sym("process_sticks"), BUFFER, raw, axes, 1)
        return struct.unpack("<4h", fw.cpu.mem_read(axes, 8))

    fw.call(sym("stick_init"), BUFFER)
    original = (11892, 11302, 11548, 11846)

    # Motion inside the 24-count hysteresis band is ignored.
    assert sample([x + 1 for x in original]) == (0, 0, 0, 0)
    limits = (-32768, 32767, -32768, 32767)
    assert sample(limits) == limits

    # Sticks at rest beside their centers become the centers after 2,500 samples.
    near = [x + 10 for x in original]
    for _ in range(2499):
        before = sample(near)
    assert min(before) > 24
    assert max(sample(near)) <= 24

    # A calibration run takes them without the hysteresis.
    fw.call(sym("stick_begin"), BUFFER)
    assert sample(near) == (0, 0, 0, 0)
    assert sample(limits) == limits
    print("Automatic stick centering and signed axis limits passed")


def check_rebound(fw):
    axes = BUFFER + 512

    def sample(values, ms=1):
        fw.cpu.mem_write(axes, struct.pack("<4h", *values))
        fw.call(sym("rebound_apply"), BUFFER, axes, ms)
        return struct.unpack("<4h", fw.cpu.mem_read(axes, 8))

    fw.call(sym("rebound_init"), BUFFER)
    assert sample((16000, 0, 0, -16000)) == (16000, 0, 0, -16000)
    # Left skips across the center between samples. Right lands inside it.
    assert sample((-16000, 0, 0, -100)) == (-250, 0, 0, -2)
    # Eight milliseconds at rest close both gates, and the scale returns in
    # steps of 4 ms.
    sample((0, 0, 0, 0), 6)
    sample((0, 0, 0, 0), 2)
    for value in (128, 512, 2048, 8192):
        assert sample((8192, 0, 0, -8192), 8) == (value, 0, 0, -value)

    fw.call(sym("rebound_init"), BUFFER)
    sample((7200, 0, 0, -7200), 10)
    slow = (-7200, 0, 0, -80)
    assert sample(slow, 10) == slow
    print("Stick crossings, rebound suppression and release ramp passed")


def check_calibration_session(fw):
    raw, options, out = INPUTS, INPUTS + 16, INPUTS + 64
    sticks, gyro, bias = BUFFER + 160, BUFFER + 224, BUFFER
    results = []
    writes = []

    def save_record(key, addr, size, delay):
        assert delay == 0
        writes.append((key, bytes(fw.cpu.mem_read(addr, size))))

    fw.stub(sym("stick_record"), lambda: sticks, 0)
    fw.stub(sym("gyro_record"), lambda: gyro, 0)
    fw.stub(sym("signal_factory_result"), lambda *args: results.append(args), 5)
    fw.stub(sym("write_queue_schedule"), save_record, 4)
    fw.stub(sym("board_imu_init"), lambda: 1, 0)
    for entry in (sym("trace_log"), sym("request_pulse"), sym("indicate_calibration"), sym("queue_notice"),
                  sym("publish_gyro")):
        fw.stub(entry, lambda: None, 0)
    fw.call(sym("calibration_init"), limit=10000)
    fw.call(sym("imu_init"))
    # Every option of axes_update() is set, the one for a session among them.
    fw.cpu.mem_write(options, b"\1" * 16)

    def tick(ms, sample=None):
        """One pass of the scheduler, with the sticks and triggers or without."""
        fw.call(sym("calibration_handle_requests"), limit=12000)
        if sample:
            fw.cpu.mem_write(raw, struct.pack("<6H", *sample))
            fw.call(sym("axes_update"), ms, raw, options, out, limit=12000)
        fw.call(sym("calibration_track"), ms, raw if sample else 0, limit=12000)

    def active():
        return fw.call(sym("calibration_active")) != 0

    def factory_run(*samples):
        fw.call(sym("request_factory_calibration"))
        tick(1)
        assert active()
        for sample in samples:
            tick(1, sample)

    def end_run():
        fw.call(sym("request_factory_end"))
        tick(1)
        assert not active()
        return results.pop()

    # A missing sample still advances the timeout. Zero elapsed time counts as one tick.
    fw.call(sym("request_calibration"))
    tick(0)
    tick(59998)
    assert active()
    tick(1)
    assert not active()
    assert not writes

    # Each stick axis and trigger has its own 10000-count travel requirement.
    assert end_run() == (5, 0, 0, 0, 0)
    factory_run()
    assert end_run() == (0, 3, 0, 0, 0)
    factory_run((0, 0, 50, 1, 1, 5), (10000, 9999, 50, 11001, 10001, 10004))
    assert end_run() == (0, 3, 0x19, 0, 0)
    assert not writes

    # A complete factory pass saves the stick record and both trigger ranges.
    # The gyro learns its bias in 3 s and the centers settle in 2.5 s.
    factory_run()
    fw.cpu.mem_write(bias, struct.pack("<6h", 300, -20, 7, 0, 0, 16384))
    for _ in range(750):
        fw.call(sym("motion_update"), 4, bias, bias + 6, out, limit=12000)
    for _ in range(2500):
        tick(1, (12000, 12100, 12200, 12300, 1500, 100))
    # The right trigger is the last to travel, on the last pass.
    tick(1, (5000, 5000, 5000, 5000, 15000, 100))
    tick(1, (19000, 19000, 19000, 19000, 15000, 14000))
    assert end_run() == (0, 0, 0x3f, 15, 1)
    assert writes == [
        (2, struct.pack("<HH6h", 0x1ca1, 1, 300, -20, 7, 0, 0, 0)),
        (1, struct.pack("<HH12i4H", 0xca1c, 0, *[7000] * 4, *[17000] * 4, 12000, 12100, 12200, 12300,
                        1500, 15000, 100, 14000)),
    ]

    # Sticks at rest are no activity, sticks at the end of their travel are.
    fw.cpu.mem_write(out, bytes(128))
    for sample, expected in (((12000, 12100, 12200, 12300, 1500, 100), 0),
                             ((19000, 12100, 12200, 12300, 1500, 100), 1)):
        fw.cpu.mem_write(raw, struct.pack("<6H", *sample))
        fw.call(sym("axes_update"), 1, raw, options, out, limit=12000)
        assert fw.call(sym("activity_detect"), out) == expected
    print("Calibration timeout, factory results, saved ranges and stick activity passed")


def check_calibration_records(fw):
    gyro, bias = BUFFER + 64, INPUTS
    writes = []

    def save_record(key, addr, size, delay):
        writes.append(bytes(fw.cpu.mem_read(addr, size)))

    fw.stub(sym("stick_record"), lambda: BUFFER, 0)
    fw.stub(sym("gyro_record"), lambda: gyro, 0)
    fw.stub(sym("write_queue_schedule"), save_record, 4)

    def saved():
        """The stick record made of the limits the pipeline works with."""
        writes.clear()
        fw.call(sym("save_stick_calibration"), limit=10000)
        return writes[0]

    fw.cpu.mem_write(gyro, struct.pack("<HH6h", 0x1ca1, 2, -5, 50, 22, 6, 7, 8))
    for center, margin, valid in ((4999, 1000, False), (5000, 1000, True),
                                  (25000, 999, False), (25000, 1000, True), (25001, 1001, False)):
        values = [center - margin] * 4 + [center + 1000] * 4 + [center] * 4
        record = struct.pack("<HH12i4H", 0xca1c, 0, *values, 31, 62, 44, 88)
        fw.cpu.mem_write(BUFFER, record)
        assert fw.call(sym("valid_stick_record"), BUFFER) == valid
        fw.call(sym("calibration_init"), limit=10000)
        if valid:
            assert saved() == record
        else:
            assert struct.unpack("<HH12i4H", saved())[10:14] == (11892, 11302, 11548, 11846)
        assert fw.call(sym("motion_bias"), bias) == 1
        assert struct.unpack("<3h", fw.cpu.mem_read(bias, 6)) == (-5, 50, 22)
    fw.cpu.mem_write(gyro, bytes(2))
    fw.cpu.mem_write(BUFFER, bytes(2))
    fw.call(sym("calibration_init"), limit=10000)
    assert fw.call(sym("motion_bias"), bias) == 0
    assert struct.unpack("<HH12i4H", saved())[10] == 11892
    print("Calibration record signatures, stick bounds and gyro bias loading passed")


def check_gyro_filter(fw):
    accel = (10, -400, 16700)
    bias = (25, 10, -25)
    output = INPUTS + 12

    def sample(raw, ms=4):
        fw.cpu.mem_write(INPUTS, struct.pack("<6h", *raw, *accel))
        fw.call(sym("gyro_process"), BUFFER, INPUTS, INPUTS + 6, output, output + 6, ms)
        return struct.unpack("<6h", fw.cpu.mem_read(output, 12))

    fw.call(sym("gyro_reset"), BUFFER)
    for n in range(400):
        raw = (120, 90, -30) if n < 200 else bias
        assert sample(raw, 1) == (0,) * 6
        assert fw.call(sym("gyro_ready"), BUFFER) == (n == 399)

    assert sample((-32768, 10, 32767)) == (-32768, 0, 32767) + accel
    for n in range(750):
        expected = (0, 0, 0) if n == 749 else (3, -2, -1)
        assert sample((28, 8, -26)) == expected + accel
    assert fw.call(sym("gyro_adjustments"), BUFFER) == 1
    assert fw.call(sym("gyro_take_change"), BUFFER) == 1
    assert fw.call(sym("gyro_take_change"), BUFFER) == 0

    # Only manual calibration accepts this large a bias.
    for _ in range(750):
        sample((96, 1, -100))
    assert fw.call(sym("gyro_adjustments"), BUFFER) == 1
    fw.call(sym("gyro_begin"), BUFFER)
    for _ in range(750):
        sample((96, 1, -100))
    assert fw.call(sym("gyro_complete"), BUFFER) == 1
    assert fw.call(sym("gyro_adjustments"), BUFFER) == 2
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
    for axes, expected in cases:
        fw.cpu.mem_write(BUFFER, struct.pack("<4h", *axes))
        fw.call(sym("correct_sticks"), BUFFER)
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

    for left in range(256):
        right = 255 - left
        offsets = (correction(left, 128, -2), correction(left, -294, 16),
                   correction(right, -28, 1), correction(right, -27, -1))
        for axes in ((0, 0, 0, 0), (32767,) * 4, (-32768,) * 4, (2301, -905, -15700, 612)):
            expected = tuple(clamp(v - d) for v, d in zip(axes, offsets))
            data = struct.pack("<4h", *axes)
            fw.cpu.mem_write(BUFFER, data)
            fw.call(sym("compensate_left"), left, BUFFER, BUFFER + 2)
            fw.call(sym("compensate_right"), right, BUFFER + 4, BUFFER + 6)
            assert struct.unpack("<4h", fw.cpu.mem_read(BUFFER, 8)) == expected
            fw.cpu.mem_write(BUFFER, data)
            fw.call(sym("compensate_sticks"), left, right, BUFFER)
            assert struct.unpack("<4h", fw.cpu.mem_read(BUFFER, 8)) == expected
    print("Both sticks compensated at every trigger position")


def check_trigger_stops(fw):
    fw.call(sym("trigger_stops_init"), BUFFER)
    steps = [
        (0, 50, 0, 80, (1, 50, 1, 80)),
        (1, 50, 0, 81, (0, 255, 1, 81)),
        (0, 100, 1, 82, (0, 0, 0, 255)),
        (0, 101, 0, 132, (1, 101, 0, 0)),
        (0, 10, 0, 133, (1, 10, 1, 133)),
    ]
    for left, lt, right, rt, expected in steps:
        values = fw.call(sym("trigger_stops"), BUFFER, left, lt, right, rt)
        assert struct.unpack("<4B", struct.pack("<I", values)) == expected
    print("Independent trigger stops and 50-unit release threshold passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_debounce(Firmware(elf))
    check_input_defaults(Firmware(elf))
    check_battery(Firmware(elf))
    check_mode_switch(Firmware(elf))
    check_motion(Firmware(elf))
    check_filter(Firmware(elf))
    check_stick_filter(Firmware(elf))
    check_rebound(Firmware(elf))
    check_calibration_records(Firmware(elf))
    check_calibration_session(Firmware(elf))
    check_gyro_filter(Firmware(elf))
    check_stick_radius(Firmware(elf))
    check_trigger_compensation(Firmware(elf))
    check_trigger_stops(Firmware(elf))
