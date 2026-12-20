"""Exercise motor requests and feedback counters with the hardware calls intercepted."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import sym


def check_counters(fw):
    fw.stub(sym("trigger_mode"), lambda side: (0xa3, 0xf4)[side], 1)
    fw.stub(sym("grip_mode"), lambda side: (0x31, 0x82)[side], 1)
    assert fw.call(sym("haptics_report"), 0) == 0
    fw.cpu.mem_write(BUFFER, b"\x00\xff\x80\x81\x7f\x70")
    for i in range(260):
        fw.call(sym("record_haptics"), 3, 4, 1, 2, BUFFER, BUFFER + 1, BUFFER + 2, BUFFER + 4, 2)
        fw.call(sym("count_motor_packet"), 1)
    # Unknown modes and absent sample arrays leave all peaks and bins untouched.
    fw.call(sym("record_haptics"), 5, 255, 3, 4, 0, 0, 0, 0, 2)
    fw.call(sym("record_haptics"), 0, 0, 0, 0, BUFFER, BUFFER, BUFFER, BUFFER, 0)
    fw.call(sym("count_motor_packet"), 0)
    fw.cpu.mem_write(BUFFER, b"\xcc" * 25)
    assert fw.call(sym("haptics_report"), BUFFER) == 24
    assert fw.cpu.mem_read(BUFFER, 25) == bytes((
        1, 0, 0, 255, 0, 1, 0, 0, 0, 255,
        1, 255, 0, 1, 0, 255, 255, 1, 128, 127, 1, 16, 0x34, 0x12, 0xcc,
    ))
    print("Four motor histograms, saturation, signed peaks and report packing passed")


def check_pulses(fw):
    events = []
    fw.stub(sym("reload_effects"), lambda group: events.append(group), 1)
    fw.stub(sym("set_grip_levels"), lambda left, right: events.append((left, right)), 2)
    fw.stub(sym("silence_grips"), lambda: events.append("stop"), 0)

    def pulse(kind, left=0, right=0):
        words = struct.unpack("<III", struct.pack("<BBBxHHB3x", kind, left, right, 40, 60, 3))
        fw.call(sym("play_pulse"), *words)

    fw.call(sym("refresh_haptics"), 1)
    fw.call(sym("refresh_haptics"), 2)
    pulse(0, 44, 55)
    pulse(0, 77, 88)
    fw.call(sym("process_pulses"))
    fw.call(sym("process_pulses"))
    assert events == [2, (77, 88)]
    pulse(2)
    fw.call(sym("process_pulses"))
    assert fw.call(sym("pulse_locked"))
    pulse(0, 5, 7)
    fw.call(sym("process_pulses"))
    assert events[-1] == (190, 200)
    pulse(3)
    fw.call(sym("process_pulses"))
    pulse(1)
    fw.call(sym("process_pulses"))
    assert not fw.call(sym("pulse_locked"))
    assert events == [2, (77, 88), (190, 200), (165, 171), "stop"]
    print("Profile refresh, pulse order, replacement, lock and cancellation passed")


def check_rumble(fw):
    outputs = [BUFFER + 4 * i for i in range(4)]
    phases = [sym("lt_phase"), sym("rt_phase"), sym("rumble.c:left_phase"), sym("rumble.c:right_phase")]
    calls = []

    def sample(channel, level, rate, phase):
        assert phase == phases[channel] and rate == 2000
        calls.append((channel, level))
        return (-32768, -1, 0, 32767)[channel]

    fw.stub(sym("render_band"), sample, 4)
    fw.call(sym("rumble_init"))
    for side in (0, 1):
        fw.call(sym("configure_trigger_wave"), side, 2, 0, 50)
        fw.call(sym("configure_grip_wave"), side, 1, 0)

    for mask in range(4):
        for lt, rt in ((49, 50), (50, 49), (100, 100)):
            for left, right in ((80, 50), (0, 10), (25, 0)):
                fw.cpu.mem_write(BUFFER, b"!" * 16)
                fw.cpu.mem_write(phases[-1], b"*" * 16)
                fw.call(sym("render_rumble"), mask, left, right, lt, rt, *outputs)
                active = (mask & 1 and lt >= 50, mask & 1 and rt >= 50, mask & 2, mask & 2)
                expected = []
                for i, level in enumerate((left, right, left, right)):
                    if active[i] and level:
                        expected.append((i, level))
                    value = (0, 127, 128, 255)[i] if active[i] and level else 128
                    assert fw.cpu.mem_read(outputs[i], 4) == bytes([value, value]) + b"!!"
                    reset = active[i] and not level
                    assert fw.cpu.mem_read(phases[i], 4) == (bytes(4) if reset else b"****")
                assert calls == expected * 2
                calls.clear()
    print("Trigger and grip masks, phase resets and signed sample conversion passed")


def check_bands(fw):
    lookup = sym("lookup_band")
    assert fw.call(lookup, 0, 0, BUFFER) == 0xffffffff
    assert fw.call(sym("bands_init"), limit=20000) == 0
    assert fw.call(lookup, 0, 0, 0) == 0xffffffff
    assert fw.call(lookup, 4, 0, BUFFER) == 0xfffffffe
    for channel, address in enumerate((sym("lt_bands"), sym("rt_bands"), sym("left_bands"), sym("right_bands"))):
        count = sym("lt_count") - channel
        assert fw.cpu.mem_read(count, 1) == b"\x0a"
        bands = struct.iter_unpack("<BB2x4fBB2x", fw.cpu.mem_read(address, 240))
        level = 0
        for start, end, f0, f1, g0, g1, flags, shape in bands:
            assert start == level and end >= start
            while level <= end:
                assert fw.call(lookup, channel, level, BUFFER) == 0
                hz, gain, a, b = struct.unpack("<ffBB", fw.cpu.mem_read(BUFFER, 10))
                t = (level - start) / max(1, end - start)
                assert abs(hz - max(5, f0 + t * (f1 - f0))) < 1e-5
                assert abs(gain - (g0 + t * (g1 - g0))) < 1e-6
                assert (a, b) == (flags, shape)
                level += 1
        assert level == 256
        fw.cpu.mem_write(count, b"\0")
        assert fw.call(lookup, channel, 1, BUFFER) == 0xfffffffd
        fw.cpu.mem_write(count, b"\1")
        fw.cpu.mem_write(address, struct.pack("<BB2x4fBB", 7, 7, 2500, 0, -1, 0, 0, 6))
        assert fw.call(lookup, channel, 8, BUFFER) == 0xfffffffc
        assert fw.call(lookup, channel, 7, BUFFER) == 0
        assert struct.unpack("<ff", fw.cpu.mem_read(BUFFER, 8)) == (2000, 0)
    print("1,024 rumble levels, single-level bands and missing ranges passed")


def check_waveforms(fw):
    def samples(address, count):
        return struct.unpack(f"<{count}h", fw.cpu.mem_read(address, 2 * count))

    quarter = samples(sym("quarter_sine"), 257)
    carriers = (samples(sym("carrier_66"), 66), samples(sym("carrier_120"), 120), samples(sym("carrier_192"), 191))
    steps = (samples(sym("square_wave"), 32), samples(sym("stepped_ramp"), 32), samples(sym("four_phase"), 32))
    for phase in list(range(0, 65536, 257)) + [1, 63, 64, 16384, 32767, 32768, 49152, 65534]:
        i, fraction = divmod(phase & 16383, 64)
        a, b = (quarter[256 - i], quarter[255 - i]) if phase & 16384 else (quarter[i], quarter[i + 1])
        if phase & 32768:
            a, b = -a, -b
        expected = [
            a + ((b - a) * fraction >> 6),
            32767 if phase < 32768 else -32767,
            phase - 32768,
            2 * min(phase, 65535 - phase) - 32768,
        ]
        for table in carriers:
            i, fraction = divmod(phase * len(table), 65536)
            a, b = table[i], table[(i + 1) % len(table)]
            expected.append(a + ((b - a) * fraction >> 16))
        expected.extend(table[phase >> 11] for table in steps)
        expected.append(0)
        for shape, sample in enumerate(expected):
            assert fw.call(sym("wave_sample"), shape, phase + 65536) == sample & 0xffffffff
    print("Ten waveforms, quadrant boundaries and carrier wraparound passed")


def check_effect_selection(fw):
    calls = []
    entry = sym("select_effect")
    fw.stub(sym("load_effect"), lambda side, p: calls.append((side, bytes(fw.cpu.mem_read(p, 10)))), 2)
    assert fw.call(entry, 3, 0, 1, 1, 0) == 0xffffffff
    assert fw.call(entry, 0, 2, 1, 1, 0) == 0xfffffffe
    assert fw.call(entry, 0, 0, 0, 1, 0) == 0xfffffffd
    assert fw.call(entry, 0, 1, 0, 1, 0) == 0xfffffffd
    assert not calls
    for kind, address, count in ((0, sym("sustained_effects"), 21), (1, sym("short_effects"), 6)):
        ranges = struct.iter_unpack("6B", fw.cpu.mem_read(address, count * 6))
        for x0, x1, y0, y1, effect, gain in ranges:
            for x, y in ((x0, y0), (x1, y1)):
                for side in (0, 1, 2):
                    press = y if kind else 11
                    release = max(0, press - 10) if kind else 255
                    expected = bytes((0, press, release, 1 - kind, 0, gain // 4, 64, 64, effect, 255))
                    assert fw.call(entry, side, kind, x, 0 if kind else y, press) == 0
                    assert calls == [(i, expected) for i in ([side] if side < 2 else [0, 1])]
                    calls.clear()
    assert fw.call(entry, 1, 1, 1, 255, 0) == 0
    assert calls == [(1, bytes((0, 0, 0, 0, 0, 47, 64, 64, 1, 255)))]
    print("Both boundaries of 27 trigger ranges, per-side programs and zero press passed")


def check_triggers(fw):
    for press, release in ((0, 0), (1, 0), (10, 0), (11, 0), (99, 82), (150, 150), (220, 255)):
        fw.call(sym("effects_init"))
        fw.cpu.mem_write(BUFFER, bytes((0, press, release, 0, 0, 64, 64, 64, 9, 9)))
        fw.call(sym("load_effect"), 0, BUFFER)
        threshold = release if 0 < release < press else max(press - 10, 0)
        for position in range(256):
            expected = position if not press else 255 * (position >= press)
            assert fw.call(sym("trigger_engaged"), 0, position) == expected
        for position in range(255, -1, -1):
            expected = position if not press else 255 * (position >= threshold)
            assert fw.call(sym("trigger_engaged"), 0, position) == expected
        # With a zero release threshold the latch only clears on reset.
        fw.call(sym("reset_effect"), 0)
        assert fw.call(sym("trigger_engaged"), 0, 0) == 0
        assert fw.call(sym("trigger_engaged"), 1, 127) == 127

    fw.cpu.mem_write(BUFFER, bytes((0, 220, 210, 0, 0, 64, 64, 64, 9, 9)))
    fw.call(sym("load_effect"), 0, BUFFER)

    def render(position):
        changed = fw.call(sym("render_effect"), position, 0, BUFFER, BUFFER + 2, BUFFER + 4, BUFFER + 6)
        assert fw.cpu.mem_read(BUFFER + 2, 6) == b"\x80" * 6
        return changed, list(fw.cpu.mem_read(BUFFER, 2))

    assert render(0) == (0, [128, 128])
    assert render(220) == (1, [128, 168])
    assert render(230) == (0, [218, 248])
    assert render(10) == (1, [128, 168])
    assert render(0) == (0, [128, 128])
    # Effect 9 has 16 samples. A sustained effect restarts after the gap,
    # using the current trigger travel to set the new gain.
    def sustain(low, high, start, end, gain=64, effect=9):
        fw.call(sym("effects_init"))
        fw.cpu.mem_write(BUFFER, bytes((0, low, high, 1, 2, gain, start, end, effect, 255)))
        fw.call(sym("load_effect"), 0, BUFFER)

    silent = (0, [128, 128])
    sustain(50, 150, 32, 96)
    assert render(49) == silent
    assert render(50) == (1, [128, 148])
    for _ in range(7):
        assert render(100)[0] == 0
    assert render(100) == silent
    assert render(100) == silent
    assert render(150) == (1, [128, 188])
    assert render(151) == silent
    assert render(100) == (1, [128, 168])
    sustain(75, 75, 64, 0)
    assert render(75) == (1, [128, 168])
    sustain(50, 150, 128, 64, gain=192)
    assert render(100) == (1, [128, 255])
    sustain(50, 150, 32, 96, effect=255)
    assert render(100) == silent
    print("Trigger hysteresis, one-shot effects, sustained gain and restart timing passed")


def check_duty(fw):
    for side in (0, 1):
        for level in range(256):
            expected = 0 if level < 5 else (20 + level * 110 // 255) * 90 // 100
            assert fw.call(sym("trigger_duty"), side, level, 0, 6, 6) == expected
            assert fw.call(sym("trigger_duty"), side, 0, level, 5, 6) == 0
        sequence = [fw.call(sym("filter_duty"), side, x) for x in (160, 90, 90, 90, 0, 50)]
        assert sequence == [255, 190, 190, 90, 0, 150]
    print("Duty curves, trigger gating and three-step startup boost passed")


def check_stream_packets(fw):
    writes = []
    now = 0xfffffff0
    gains = (96, 240, 80, 32)
    payload = bytes((i * 73 + 5) & 255 for i in range(24))
    previous = [128] * 4
    inputs = (11, 12, 240, 241, 254, 255), (25, 24, 255, 254, 241, 240)

    def capture(pair):
        def write(left, right, count):
            assert count in (0, 8, 16)
            samples = [bytes(fw.cpu.mem_read(p, count)) if p else None for p in (left, right)]
            writes.append((pair, count, samples))
        return write

    def scale(sample, gain, divisor):
        return max(0, min(255, 128 + int((sample - 128) * gain / divisor)))

    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("write_trigger_samples"), capture("triggers"), 3)
    fw.stub(sym("write_grip_samples"), capture("grips"), 3)
    fw.call(sym("set_stream_thresholds"), 12, 25)
    fw.call(sym("set_stream_gains"), *gains)
    for flags in range(256):
        sides = flags & 3
        positions = [row[flags % len(row)] for row in inputs]
        fw.call(sym("set_stream_inputs"), *positions)
        fw.call(sym("enable_trigger_stream"), 0, flags & 32)
        fw.call(sym("enable_trigger_stream"), 1, flags & 64)
        enabled = (flags & 4 and flags & 32 and sides in (0, 2),
                   flags & 4 and flags & 64 and sides in (1, 2), flags & 8, flags & 16)
        count = 16 if flags & 128 else 8
        expected = []
        for i, gain in enumerate(gains):
            samples = []
            for value in payload[max(i - 1, 0)::3]:
                level = scale(value, gain, 64)
                if i < 2:
                    if not enabled[i] or positions[i] < (12, 25)[i]:
                        level = 128
                    level = scale(level, 100 - 2 * max(0, positions[i] - 240), 100)
                if count == 16:
                    samples.append((previous[i] + level) // 2)
                samples.append(level)
                previous[i] = level
            expected.append(bytes(samples) if enabled[i] else None)
        fw.cpu.mem_write(BUFFER, bytes([flags]) + payload)
        fw.call(sym("stream_motor_packet"), BUFFER)
        assert writes == [("triggers", count if any(enabled[:2]) else 0, expected[:2]),
                          ("grips", count if any(enabled[2:]) else 0, expected[2:])]
        writes.clear()
        now += 49
        fw.call(sym("stream_tick"))
        assert fw.call(sym("motor_stream_active")) == 1
        if flags % 23 == 0:
            now += 1
            fw.call(sym("stream_tick"))
            assert fw.call(sym("motor_stream_active")) == 0
            previous = [128] * 4
    print("All 256 motor stream flags, interpolation, end stops and 50 ms timeout passed")


def check_trigger_output(fw):
    writes = []
    fw.stub(sym("pin_status"), lambda: pwm, 0)
    fw.stub(sym("motor_stream_active"), lambda: streaming, 0)
    fw.stub(sym("trigger_mode"), lambda side: modes[side], 1)
    fw.stub(sym("trigger_threshold"), lambda side: 10 + side, 1)
    fw.stub(sym("stop_triggers"), lambda: writes.append("stop"), 0)
    fw.stub(sym("trigger_sample"), lambda l, r: writes.append((l, r)), 2)

    def render(lt, rt, l_out, r_out, grip_l, grip_r):
        assert (lt, rt) == (255, 245)
        writes.append("render")
        fw.cpu.mem_write(l_out, bytes((28, 228)))
        fw.cpu.mem_write(r_out, bytes((228, 28)))
        return started

    def duty(side, left, right, travel, threshold):
        assert (left, right) == (80, 160)
        assert (travel, threshold) == ((255, 10), (245, 11))[side]
        return 40 + side

    def update(left_mode, right_mode):
        modes[:] = (left_mode, right_mode)
        writes.clear()
        fw.cpu.mem_write(BUFFER, b"!" * 6)
        fw.call(sym("update_triggers"), 80, 160, 255, 245, BUFFER + 1, BUFFER + 3)
        report = fw.cpu.mem_read(BUFFER, 6)
        assert report[0] == report[-1] == ord("!")
        return list(report[1:5])

    fw.stub(sym("render_effect"), render, 6)
    fw.stub(sym("trigger_duty"), duty, 5)
    fw.stub(sym("filter_duty"), lambda side, level: level + 2, 2)
    fw.stub(sym("drive_trigger"), lambda side, level: writes.append(("drive", side, level)), 2)
    modes = []
    pwm = streaming = started = 0
    assert update(0, 0) == [128] * 4
    assert writes == [(128, 128)] * 2
    pwm = 1
    assert update(0, 0) == [128] * 4
    assert not writes

    # Full travel keeps 70% of the amplitude, 245 counts keep 90%.
    pair = [(58, 218), (198, 38)]
    assert update(1, 4) == [58, 198, 218, 38]
    assert writes == ["render", *pair]
    started = 1
    assert update(4, 1) == [58, 198, 218, 38]
    assert writes == ["render", "stop", *pair] + ["render", *pair] * 3
    assert update(1, 2) == [58, 198, 43, 43]
    assert writes == ["render", "stop", (58, 128), (198, 128)] + [
        "render", (58, 128), (198, 128)
    ] * 3 + [("drive", 1, 43)]
    streaming = 1
    assert update(2, 1) == [42, 42, 218, 38]
    assert writes == ["render", ("drive", 0, 42)]
    assert update(2, 2) == [42, 42, 43, 43]
    assert writes == [("drive", 0, 42), ("drive", 1, 43)]
    print("Trigger attenuation, effect startup, streaming and duty output passed")


def check_grip_output(fw):
    writes = []
    fw.stub(sym("pin_status"), lambda: pwm, 0)
    fw.stub(sym("motor_stream_active"), lambda: streaming, 0)
    fw.stub(sym("drive_grips"), lambda l, r: writes.append((l, r)), 2)
    fw.stub(sym("grip_sample"), lambda l, r: writes.append((l, r)), 2)
    fw.stub(sym("clear_grips"), lambda: writes.append("clear"), 0)

    def render(mask, left, right, lt, rt, lt_out, rt_out, l_out, r_out):
        assert (mask, left, right, lt, rt) == (2, 80, 160, 20, 40)
        fw.cpu.mem_write(l_out, b"\x01\x02")
        fw.cpu.mem_write(r_out, b"\x03\x04")

    def update(modes, feedback=1, locked=0):
        for side, mode in enumerate(modes):
            fw.call(sym("set_grip_mode"), side, mode)
        writes.clear()
        fw.cpu.mem_write(BUFFER, b"!" * 6)
        fw.call(sym("update_grips"), 80, 160, 20, 40, feedback, locked, BUFFER + 1, BUFFER + 3)
        report = fw.cpu.mem_read(BUFFER, 6)
        assert report[0] == report[-1] == ord("!")
        return list(report[1:5])

    fw.stub(sym("render_rumble"), render, 9)
    pwm = streaming = 0
    levels = tuple(fw.call(sym("grip_level"), side, raw) for side, raw in enumerate((80, 160)))
    for feedback, locked in ((0, 0), (1, 1), (1, 0)):
        assert update((1, 1), feedback, locked) == [80, 80, 160, 160]
        assert writes == [levels if feedback and not locked else (0, 0)]
    fw.call(sym("set_grip_levels"), 30, 0)
    assert update((0, 1)) == [30, 30, 160, 160]
    assert writes == [(30, levels[1])]
    fw.call(sym("set_grip_levels"), 0, 60)
    assert update((1, 2), locked=1) == [80, 80, 60, 60]
    assert writes == [(0, 60)]
    fw.call(sym("set_grip_levels"), 0, 0)

    pwm = 1
    assert update((1, 1)) == [1, 2, 3, 4]
    assert writes == [(1, 3), (2, 4)]
    assert update((0, 1)) == [128, 128, 3, 4]
    assert writes == [(128, 3), (128, 4)]
    for streaming in (0, 1):
        assert update((2, 2)) == [128] * 4
        assert writes == ([] if streaming else ["clear"])
    print("Grip levels, locked feedback, overrides and paired PWM samples passed")


def check_grip_stream(fw):
    events = []
    fw.stub(sym("pin_status"), lambda: pwm, 0)
    fw.stub(sym("grip_sample"), lambda l, r: events.append((l, r)), 2)
    fw.stub(sym("stop_grips"), lambda: events.append("stop"), 0)
    fw.stub(sym("clear_grips"), lambda: events.append("clear"), 0)
    left = bytes([0, 127, 128, 255])
    right = left[::-1]
    fw.cpu.mem_write(BUFFER, left + right)
    for pwm in (0, 1):
        for modes in range(4):
            for side in range(2):
                fw.call(sym("set_grip_mode"), side, 2 if modes & (1 << side) else 1)
            for mask in range(4):
                for count in (0, 4):
                    events.clear()
                    fw.call(sym("write_grip_samples"), BUFFER if mask & 1 else 0,
                            BUFFER + 4 if mask & 2 else 0, count)
                    if not pwm or not modes:
                        assert not events
                    elif not count or not (mask & modes):
                        assert events == ["stop", "clear"]
                    else:
                        assert events == [(left[i] if mask & modes & 1 else 128,
                                           right[i] if mask & modes & 2 else 128)
                                          for i in range(count)]
    print("Grip streams, neutral fill and empty-buffer handling passed")


def check_motor_test(fw):
    def command(op, level=255):
        fw.cpu.mem_write(BUFFER, b"\xcc")
        fw.call(sym("motor_test_command"), op, level, BUFFER)
        return fw.cpu.mem_read(BUFFER, 1)[0]

    effects, gains, grips = [], [], []
    fw.stub(sym("set_effect"), lambda c, m, p, n: effects.append((c, m, bytes(fw.cpu.mem_read(p, n)))), 4)
    fw.stub(sym("reset_stream_inputs"), lambda: None, 0)
    fw.stub(sym("test_stream_gains"), lambda *args: gains.append(args), 4)
    grip_stream = 0
    fw.stub(sym("has_grip_stream"), lambda: grip_stream, 0)
    fw.stub(sym("test_grips"), lambda l, r: grips.append((l, r)), 2)
    fw.stub(sym("stop_test_motors"), lambda: None, 0)
    fw.call(sym("motor_test_init"))
    assert not fw.call(sym("motor_test_active"))
    assert command(1) == 1 and command(16) == 1 and command(20) == 255
    assert command(0) == 0 and fw.call(sym("motor_test_active"))
    assert effects == [(2, 3, bytes([0, 5, 64, 0])), (18, 2, bytes([64, 0]))]
    for channel in range(16, 20):
        assert command(channel, 170) == 0
        assert gains[-1] == (64, 64, 64, 64)
        assert command(2) == 0
        assert fw.call(sym("motor_test_active")) and grips[-1] == (0, 0)
    fw.call(sym("set_test_motors"), 127, 255, 1, 128)
    assert gains[-1] == (0, 32, 31, 64) and grips[-1] == (127, 255)

    frames = []
    fw.stub(sym("timed_motor"), lambda p: frames.append(bytes(fw.cpu.mem_read(p, 25))), 1)

    def tick(ms):
        fw.call(sym("motor_test_update"), ms, limit=30000)

    wave = struct.unpack("<64b", fw.cpu.mem_read(sym("pulse_samples"), 64))
    phase_step = (1 << 32) // 2000
    phase = 0
    tick(3)
    assert not frames
    tick(5)
    grip_stream = 1
    tick(4)
    assert len(frames) == 3
    for index, frame in enumerate(frames):
        assert frame[0] == (6 if index < 2 else 30)
        for offset in range(1, 25, 3):
            sample = 128 + int(wave[phase >> 26] * 38 / 127)
            grip = 128 if index < 2 else sample
            assert frame[offset:offset + 3] == bytes([sample, grip, grip])
            phase = (phase + 150 * phase_step) & 0xffffffff
    grip_stream = 0
    tick(137)
    assert len(frames) == 37
    tick(1)
    tick(4)
    assert len(frames) == 37 and grips[-1] == (0, 0)

    for channel in (16, 17):
        frames.clear()
        assert command(channel, 170) == 0
        for _ in range(25):
            tick(200)
        tick(4)
        assert len(frames) == 1250
        phase = 0
        for i, frame in enumerate(frames):
            assert frame[0] == channel - 12
            for j in range(8):
                sample = 128 + int(wave[phase >> 26] * (170 * 38 // 255) / 127)
                assert frame[1 + 3*j:4 + 3*j] == bytes([sample, 128, 128])
                freq = 60 + 90 * (8*i + j) // 10000
                phase = (phase + freq * phase_step) & 0xffffffff

    for channel in (18, 19):
        assert command(channel, 200) == 0
        grips.clear()
        for ms in range(200, 5001, 200):
            tick(200)
            level = min(ms, 5000 - ms, 2000) // 10
            expected = (level, 0) if channel == 18 else (0, level)
            assert grips[-1] == expected
        assert len(grips) == 1251

    assert command(1) == 0 and not fw.call(sym("motor_test_active"))
    print("Motor test gain, stream timeout, trigger sweep and grip ramps passed")


def check_profiles(fw):
    load_grip, load_trigger = sym("load_grip"), sym("load_trigger")
    custom_grip, custom_trigger, overrides = sym("custom_grip"), sym("custom_trigger"), sym("overrides")
    calls = []

    def grip(side, is_grip, mode, data):
        assert is_grip == 1
        calls.append((side, mode, fw.cpu.mem_read(data, 1)[0]))
        return status

    def trigger(side, mode, data, size):
        calls.append((side, mode, bytes(fw.cpu.mem_read(data, size))))
        return 0

    fw.stub(sym("set_channel"), grip, 4)
    fw.stub(sym("refresh_stream_gains"), lambda: calls.append("refresh"), 0)
    fw.stub(sym("set_effect"), trigger, 4)
    profile = bytes(range(32))
    custom = bytes(range(32, 64))
    fw.cpu.mem_write(BUFFER, profile)
    fw.cpu.mem_write(overrides, custom)
    for entry in (load_grip, load_trigger):
        fw.call(entry, 0, 0)
        fw.call(entry, 2, BUFFER)
        assert not calls
    presets = {
        1: (2, bytes([0, 64, 1])),
        2: (4, bytes([1, 180, 0, 50])),
        3: (2, bytes([0, 64, 1])),
        4: (4, bytes([0, 180, 20, 1])),
    }
    for side in (0, 1):
        for enabled, record in enumerate((profile, custom)):
            fw.cpu.mem_write(custom_grip + side, bytes([enabled]))
            fw.cpu.mem_write(custom_trigger + side, bytes([enabled]))
            index = 23 + 2 * side
            for status in (0, -1):
                fw.call(load_grip, side, BUFFER)
                assert calls.pop(0) == (side, record[index], record[index + 1])
                assert calls == (["refresh"] if status == 0 else [])
                calls.clear()
            index = 1 + 11 * side
            effect = record[index], record[index + 1:index + 11]
            for preset in range(6):
                fw.cpu.mem_write(BUFFER + 27 + side * 2, bytes([preset]))
                fw.call(load_trigger, side, BUFFER)
                expected = effect if enabled else presets.get(preset, effect)
                assert calls == [(side, *expected)]
                calls.clear()
    print("Grip levels, trigger presets and per-side overrides passed")


def check_motor_commands(fw):
    entry = sym("motor_control")
    profile = bytes(range(32))
    payload = bytes(range(100, 112))
    calls = []
    fw.cpu.mem_write(BUFFER, profile)
    fw.cpu.mem_write(BUFFER + 65, b"\x03")
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    fw.stub(sym("settings"), lambda: BUFFER + 64, 0)
    fw.stub(sym("override_effect"), lambda *args: calls.append(args), 4)
    fw.stub(sym("refresh_haptics"), lambda group: calls.append(group), 1)

    def save(key, address, size, delay):
        calls.append((key, bytes(fw.cpu.mem_read(address, size)), delay))

    fw.stub(sym("update_record"), save, 4)

    def send(area, channel, mode, size):
        fw.cpu.mem_write(BUFFER + 128, bytes((area, channel, mode)) + payload)
        return fw.call(entry, BUFFER + 128, 3 + size)

    assert fw.call(entry, 0, 3) == fw.call(entry, BUFFER, 2) == 0xffffffff
    for group, sizes in ((0, (0, 10, 3, 2, 4)), (16, (0, 1, 2))):
        assert send(0, group, len(sizes), 12) == 0xfffffffe
        for mode, size in enumerate(sizes):
            if size:
                assert send(0, group, mode, size - 1) == 0xfffffffd
            assert send(2, group, mode, size) == 0xfffffffc
            assert not calls
            send(1, group, mode, size)
            assert calls.pop() == (group, mode, BUFFER + 131 if size else 0, size)
            if mode >= (2 if group else 3):
                assert send(0, group, mode, size) == 0xfffffffb and not calls
                continue
            for side in (0, 1, 2, 15):
                for length in (size, len(payload)):
                    assert send(0, group + side, mode, length) == 0
                    expected = bytearray(profile)
                    expected[0], expected[-1] = 2, 0
                    for i in ([side] if side < 2 else [0, 1]):
                        pos = 23 + i * 2 if group else 1 + i * 11
                        width = 1 if group else 10
                        expected[pos] = mode
                        params = payload[:min(length, width)]
                        expected[pos + 1:pos + 1 + width] = params.ljust(width, b"\0")
                    assert calls == [(25, expected, 30000), 2 if group else 1]
                    calls.clear()
    print("Motor command lengths, temporary overrides and persisted effects passed")


def check_overrides(fw):
    flags, overrides = sym("custom_grip"), sym("overrides")
    calls = []
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    fw.stub(sym("load_grip"), lambda side, profile: calls.append(("grip", side, profile)), 2)
    fw.stub(sym("load_trigger"), lambda side, profile: calls.append(("trigger", side, profile)), 2)
    fw.stub(sym("set_effect"), lambda: result, 0)
    data = bytes(range(1, 14))
    fw.cpu.mem_write(BUFFER + 32, data)

    def apply(channel, mode, size, address=BUFFER + 32):
        return fw.call(sym("override_effect"), channel, mode, address, size)

    for channel in range(256):
        if channel not in (0, 1, 2, 16, 17, 18):
            assert apply(channel, 0, 0) == 0xffffffff
    for group, mode, minimum in ((0, 3, 2), (0, 4, 4), (16, 2, 2)):
        for which, sides in enumerate(((0,), (1,), (0, 1))):
            channel = group | which
            original = b"\xcc" * 32
            fw.cpu.mem_write(overrides, original)
            fw.cpu.mem_write(flags, bytes(8))
            result = -4
            assert apply(channel, 1, minimum) == 0xfffffffe
            assert apply(channel, mode, minimum - 1) == 0xfffffffd
            assert apply(channel, mode, minimum, 0) == 0xfffffffd
            assert apply(channel, mode, minimum) == 0xfffffffc
            assert fw.cpu.mem_read(overrides, 32) == original
            assert fw.cpu.mem_read(flags, 8) == bytes(8)

            result = 0
            expected = bytearray(original)
            for size in (minimum, 13, 0):
                assert apply(channel, mode if size else 0, size) == 0
                enabled = bytearray(8)
                for side in sides:
                    enabled[side + (0 if group else 4)] = int(size != 0)
                    start = 23 + 2 * side if group else 1 + 11 * side
                    length = 2 if group else 11
                    record = bytes([mode]) + data[:size] if size else b""
                    expected[start:start + length] = record[:length].ljust(length, b"\0")
                assert fw.cpu.mem_read(overrides, 32) == expected
                assert fw.cpu.mem_read(flags, 8) == enabled
                restored = [("grip" if group else "trigger", side, BUFFER) for side in sides]
                assert calls == ([] if size else restored)
                calls.clear()
    print("Override validation, truncation and restoring selected motor channels passed")


def check_reload(fw):
    calls = []
    profile = bytes(range(32))
    fw.cpu.mem_write(BUFFER, profile)
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    fw.stub(sym("load_trigger"), lambda *args: calls.append(("trigger", *args)), 2)
    fw.stub(sym("load_grip"), lambda *args: calls.append(("grip", *args)), 2)
    fw.stub(sym("set_grip_levels"), lambda *args: calls.append(("preview", *args)), 2)
    triggers = [("trigger", side, BUFFER) for side in (0, 1)]
    grips = [("grip", side, BUFFER) for side in (0, 1)]
    expected = {1: triggers, 2: grips + [("preview", 24, 26)], 255: triggers + grips}
    for group in range(256):
        fw.cpu.mem_write((sym("engine") + 1634), bytes(4))
        fw.call(sym("reload_effects"), group)
        assert calls == expected.get(group, [])
        calls.clear()
        preview = fw.cpu.mem_read((sym("engine") + 1634), 4)
        assert preview == (struct.pack("<BBH", 24, 26, 50) if group == 2 else bytes(4))
    print("All haptic reload groups and the 50 ms grip preview passed")


def check_update(fw):
    frames, levels, reports = [], [], []
    engine = sym("engine")
    link = fw.call(sym("link_state"))
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("motor_stream_active"), lambda: streaming, 0)
    fw.stub(sym("update_triggers"), lambda: None, 0)
    fw.stub(sym("update_grips"), lambda: None, 0)
    fw.stub(sym("record_haptics"), lambda *modes: frames.append(modes), 4)
    fw.stub(sym("trigger_engaged"), lambda side, raw: raw + side + 1, 2)
    fw.stub(sym("set_grip_levels"), lambda *pair: levels.append(pair), 2)
    fw.stub(sym("silence_grips"), lambda: levels.append("stop"), 0)
    fw.stub(sym("motor_stats"), lambda out: reports.append(out), 1)

    def update(ms):
        frames.clear()
        fw.call(sym("haptics_update"), BUFFER, ms, limit=20000)

    now = 0
    fw.cpu.mem_write(link + 3, b"\x01")
    fw.cpu.mem_write(BUFFER + 90, bytes([31, 63]))
    fw.cpu.mem_write(engine + 1628, bytes([1, 0, 0, 2]))
    for streaming in (0, 1):
        for left in range(6):
            right = 5 - left
            fw.cpu.mem_write(engine, bytes([left]))
            fw.cpu.mem_write(engine + 814, bytes([right]))
            enabled = {1, 2, 4}
            if streaming:
                enabled.add(3)
            for dt in (0, 1, 7, 8, 9):
                fw.cpu.mem_write(BUFFER + 122, b"\xff\xff")
                update(dt)
                modes = (left if left in enabled else 0, right if right in enabled else 0, 1, 2)
                assert frames == [modes] * min(dt, 8)
                assert fw.cpu.mem_read(BUFFER + 122, 2) == bytes([
                    32 if left in (1, 4) else 255, 65 if right in (1, 4) else 255,
                ])
    # 300 ms have elapsed. Sampling is capped, the statistics timer uses real time.
    update(699)
    assert not reports
    update(1)
    assert len(reports) == 1
    fw.cpu.mem_write(engine + 1662, b"\x01")
    fw.cpu.mem_write(engine + 1664, struct.pack("<I", 0xffffff80))
    now = 122
    update(1)
    assert not frames
    now += 1
    update(1)
    assert len(frames) == 1
    fw.call(sym("start_pulse"), 2, 3, 40, 50, 2)
    update(7)
    # On a repeat the duration counter already ticks down on the rising edge.
    assert levels == [(40, 50), (0, 0), (0, 0), (40, 50), (0, 0), (0, 0), (0, 0)]
    fw.cpu.mem_write(link + 3, b"\0")
    update(1)
    assert not frames and levels[-1] == "stop"
    print("Motor frame limit, trigger mapping, pulse playback and pause wraparound passed")


def check_tone(fw):
    def configure(rate, count):
        fw.cpu.mem_write(BUFFER, struct.pack("<IHxx", rate, count))
        return fw.call(sym("tone_init"), BUFFER, limit=100000)

    assert fw.call(sym("tone_status")) == 0xffffffff
    assert fw.call(sym("tone_init"), 0) == 0xffffffff
    assert configure(0, 160) == 0xfffffffe
    assert configure(1000, 0) == 0xfffffffe
    assert configure(1000, 161) == 0xfffffffd
    assert fw.call(sym("tone_status")) == 0xffffffff
    fw.cpu.mem_map(0x40013000, 0x1000)
    reload = 8000
    fw.cpu.mem_write(0x4001342c, struct.pack("<H", reload))
    for rate, count in ((2000, 1), (1000, 159), (1000, 160)):
        for address in (sym("pwm_buffers"), (sym("pwm_buffers") + 320)):
            fw.cpu.mem_write(address, b"\xcc" * 320)
        assert configure(rate, count) == 0
        assert fw.call(sym("tone_status")) == 0
        values = []
        phase = 0
        step = (440 << 32) // rate
        for _ in range(count):
            sample = fw.call(sym("wave_sample"), 0, phase >> 16)
            if sample & (1 << 31):
                sample -= 1 << 32
            values.append(((sample >> 1) + 32768) * reload >> 16)
            phase = (phase + step) & 0xffffffff
        expected = struct.pack(f"<{count}H", *values) + b"\xcc" * (320 - 2 * count)
        for address in (sym("pwm_buffers"), (sym("pwm_buffers") + 320)):
            assert fw.cpu.mem_read(address, 320) == expected
    print("Tone configuration, 440 Hz PWM samples and both buffer bounds passed")


if __name__ == "__main__":
    elf = Path(sys.argv[1]).read_bytes()
    check_counters(Firmware(elf))
    check_pulses(Firmware(elf))
    check_rumble(Firmware(elf))
    check_bands(Firmware(elf))
    check_waveforms(Firmware(elf))
    check_effect_selection(Firmware(elf))
    check_triggers(Firmware(elf))
    check_duty(Firmware(elf))
    check_stream_packets(Firmware(elf))
    check_trigger_output(Firmware(elf))
    check_grip_output(Firmware(elf))
    check_grip_stream(Firmware(elf))
    check_motor_test(Firmware(elf))
    check_tone(Firmware(elf))
    check_profiles(Firmware(elf))
    check_motor_commands(Firmware(elf))
    check_overrides(Firmware(elf))
    check_reload(Firmware(elf))
    check_update(Firmware(elf))
