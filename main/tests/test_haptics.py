"""Exercise motor requests and feedback counters with the hardware calls intercepted."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym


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
    fw.stub(sym("haptics_reload"), lambda group: events.append(group), 1)
    fw.stub(sym("grips_set_levels"), lambda left, right: events.append((left, right)), 2)
    fw.stub(sym("grips_silence"), lambda: events.append("stop"), 0)

    def pulse(kind, left=0, right=0):
        words = struct.unpack("<III", struct.pack("<BBBxHHB3x", kind, left, right, 40, 60, 3))
        fw.call(sym("request_pulse"), *words)

    fw.call(sym("request_haptics_reload"), 1)
    fw.call(sym("request_haptics_reload"), 2)
    pulse(0, 44, 55)
    pulse(0, 77, 88)
    fw.call(sym("notify_take_requests"))
    fw.call(sym("notify_take_requests"))
    assert events == [2, (77, 88)]
    pulse(2)
    fw.call(sym("notify_take_requests"))
    assert fw.call(sym("notify_locked"))
    pulse(0, 5, 7)
    fw.call(sym("notify_take_requests"))
    assert events[-1] == (190, 200)
    pulse(3)
    fw.call(sym("notify_take_requests"))
    pulse(1)
    fw.call(sym("notify_take_requests"))
    assert not fw.call(sym("notify_locked"))
    assert events == [2, (77, 88), (190, 200), (165, 171), "stop"]
    print("Profile refresh, pulse order, replacement, lock and cancellation passed")


def play_trace(fw, positions):
    """What both trigger players give for a travel, the same on both sides:
    whether a waveform started, the samples and what the mapping sees."""
    travel, out = BUFFER + 64, BUFFER + 68
    trace = []
    for position in positions:
        fw.cpu.mem_write(travel, bytes((position, position)))
        started = fw.call(sym("player_render"), travel, out)
        samples = bytes(fw.cpu.mem_read(out, 4))
        latched = tuple(fw.call(sym("player_latch"), side, position) for side in (0, 1))
        trace.append((started, samples, latched))
    return trace


def check_effect_selection(fw):
    """player_select() builds a program from the range tables. Each selection
    has to play as the program it stands for does when it is loaded
    directly."""
    entry = sym("player_select")

    def positions(press, release):
        # Held long enough at full travel for the silent start of waveform 0.
        points = (0, 0, press - 1, press, press, press, press + 1, *[255] * 30,
                  release + 1, release, release, release - 1, 0, 0)
        return [min(max(p, 0), 255) for p in points]

    def selected(args, travel):
        fw.call(sym("player_init"))
        status = fw.call(entry, *args)
        return status, play_trace(fw, travel)

    def loaded(sides, program, travel):
        fw.call(sym("player_init"))
        fw.cpu.mem_write(BUFFER, program)
        for side in sides:
            fw.call(sym("player_load"), side, BUFFER)
        return play_trace(fw, travel)

    idle = loaded((), b"", positions(11, 1))
    for args, status in (((3, 0, 1, 1, 0), 0xffffffff), ((0, 2, 1, 1, 0), 0xfffffffe),
                         ((0, 0, 0, 1, 0), 0xfffffffd), ((0, 1, 0, 1, 0), 0xfffffffd)):
        assert selected(args, positions(11, 1)) == (status, idle)

    def expect(side, args, program):
        press, release = program[1], program[2]
        travel = positions(press, release)
        status, trace = selected((side, *args), travel)
        assert status == 0
        assert trace == loaded([side] if side < 2 else [0, 1], program, travel)
        # A program without a press point never crosses it and stays silent.
        assert any(samples != b"\x80" * 4 for _, samples, _ in trace) == (press != 0)

    for kind, address, count in ((0, sym("sustained_ranges"), 21), (1, sym("short_ranges"), 6)):
        ranges = struct.iter_unpack("6B", fw.cpu.mem_read(address, count * 6))
        for x0, x1, y0, y1, effect, gain in ranges:
            for x, y in ((x0, y0), (x1, y1)):
                for side in (0, 1, 2):
                    press = y if kind else 11
                    release = max(0, press - 10) if kind else 255
                    program = bytes((0, press, release, 1 - kind, 0, gain // 4, 64, 64, effect, 255))
                    expect(side, (kind, x, 0 if kind else y, press), program)
    expect(1, (1, 1, 255, 0), bytes((0, 0, 0, 0, 0, 47, 64, 64, 1, 255)))
    print("Both boundaries of 27 trigger ranges, per-side programs and zero press passed")


def check_triggers(fw):
    for press, release in ((0, 0), (1, 0), (10, 0), (11, 0), (99, 82), (150, 150), (220, 255)):
        fw.call(sym("player_init"))
        fw.cpu.mem_write(BUFFER, bytes((0, press, release, 0, 0, 64, 64, 64, 9, 9)))
        fw.call(sym("player_load"), 0, BUFFER)
        threshold = release if 0 < release < press else max(press - 10, 0)
        for position in range(256):
            expected = position if not press else 255 * (position >= press)
            assert fw.call(sym("player_latch"), 0, position) == expected
        for position in range(255, -1, -1):
            expected = position if not press else 255 * (position >= threshold)
            assert fw.call(sym("player_latch"), 0, position) == expected
        # With a zero release threshold the latch only clears on reset.
        fw.call(sym("player_reset"), 0)
        assert fw.call(sym("player_latch"), 0, 0) == 0
        assert fw.call(sym("player_latch"), 1, 127) == 127

    fw.cpu.mem_write(BUFFER, bytes((0, 220, 210, 0, 0, 64, 64, 64, 9, 9)))
    fw.call(sym("player_load"), 0, BUFFER)

    def render(position):
        fw.cpu.mem_write(BUFFER + 4, bytes((position, 0)))
        changed = fw.call(sym("player_render"), BUFFER + 4, BUFFER)
        assert fw.cpu.mem_read(BUFFER + 2, 2) == b"\x80" * 2
        return changed, list(fw.cpu.mem_read(BUFFER, 2))

    assert render(0) == (0, [128, 128])
    assert render(220) == (1, [128, 168])
    assert render(230) == (0, [218, 248])
    assert render(10) == (1, [128, 168])
    assert render(0) == (0, [128, 128])
    # Waveform 9 has 16 samples. A sustained program restarts after the gap,
    # using the current trigger travel to set the new gain.
    def sustain(low, high, start, end, gain=64, effect=9):
        fw.call(sym("player_init"))
        fw.cpu.mem_write(BUFFER, bytes((0, low, high, 1, 2, gain, start, end, effect, 255)))
        fw.call(sym("player_load"), 0, BUFFER)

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
    fw.stub(sym("triggers_write"), capture("triggers"), 3)
    fw.call(sym("motor_stream_set_thresholds"), 12, 25)
    fw.call(sym("motor_stream_set_gains"), *gains)
    for flags in range(256):
        sides = flags & 3
        positions = [row[flags % len(row)] for row in inputs]
        fw.call(sym("motor_stream_set_inputs"), *positions)
        fw.call(sym("motor_stream_enable"), 0, flags >> 5 & 1)
        fw.call(sym("motor_stream_enable"), 1, flags >> 6 & 1)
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
        fw.call(sym("motor_stream_play"), BUFFER)
        # The grip samples in a packet are not played: the grips take levels.
        assert writes == [("triggers", count if any(enabled[:2]) else 0, expected[:2])]
        writes.clear()
        now += 49
        fw.call(sym("motor_stream_tick"))
        assert fw.call(sym("motor_stream_active")) == 1
        if flags % 23 == 0:
            now += 1
            fw.call(sym("motor_stream_tick"))
            assert fw.call(sym("motor_stream_active")) == 0
            previous = [128] * 4
    print("All 256 motor stream flags, interpolation, end stops and 50 ms timeout passed")


def check_trigger_output(fw):
    writes = []
    fw.stub(sym("motor_stream_active"), lambda: streaming, 0)
    fw.stub(sym("trigger_mode"), lambda side: modes[side], 1)
    fw.stub(sym("trigger_threshold"), lambda side: 10 + side, 1)
    fw.stub(sym("stop_triggers"), lambda: writes.append("stop"), 0)
    fw.stub(sym("trigger_sample"), lambda l, r: writes.append((l, r)), 2)

    def render(travel, out):
        assert fw.cpu.mem_read(travel, 2) == bytes((255, 245))
        writes.append("render")
        fw.cpu.mem_write(out, bytes((28, 228, 228, 28)))
        return started

    def update(left_mode, right_mode):
        modes[:] = (left_mode, right_mode)
        writes.clear()
        fw.cpu.mem_write(BUFFER, b"!" * 6 + bytes((80, 160, 255, 245)))
        fw.call(sym("triggers_update"), BUFFER + 6, BUFFER + 8, BUFFER + 1)
        report = fw.cpu.mem_read(BUFFER, 6)
        assert report[0] == report[-1] == ord("!")
        return list(report[1:5])

    fw.stub(sym("player_render"), render, 2)
    fw.stub(sym("drive_trigger"), lambda side, level: writes.append(("drive", side, level)), 2)
    modes = []
    streaming = started = 0
    assert update(0, 0) == [128] * 4
    assert writes == [(128, 128)] * 2

    # Full travel keeps 70% of the amplitude, 245 counts keep 90%.
    pair = [(58, 218), (198, 38)]
    assert update(1, 4) == [58, 198, 218, 38]
    assert writes == ["render", *pair]
    started = 1
    assert update(4, 1) == [58, 198, 218, 38]
    assert writes == ["render", "stop", *pair] + ["render", *pair] * 3
    # A side in TRIGGER_WAVE follows the grips' rumble: 48 for 80 on the
    # left, 80 for 160 on the right, and 100 more for its first three steps.
    assert update(1, 2) == [58, 198, 180, 180]
    assert writes == ["render", "stop", (58, 128), (198, 128)] + [
        "render", (58, 128), (198, 128)
    ] * 3 + [("drive", 1, 180)]
    streaming = 1
    assert update(2, 1) == [148, 148, 218, 38]
    assert writes == ["render", ("drive", 0, 148)]
    assert update(2, 2) == [148, 148, 180, 180]
    assert writes == [("drive", 0, 148), ("drive", 1, 180)]
    assert update(2, 2) == [148, 148, 180, 180]
    assert update(2, 2) == [48, 48, 80, 80]
    assert writes == [("drive", 0, 48), ("drive", 1, 80)]
    print("Trigger attenuation, effect startup, streaming and duty output passed")


def check_grip_output(fw):
    writes = []
    fw.stub(sym("drive_grips"), lambda l, r: writes.append((l, r)), 2)

    def update(modes, feedback=1, locked=0):
        for side, mode in enumerate(modes):
            fw.call(sym("grips_enable_rumble"), side, int(mode == 1))
        writes.clear()
        fw.cpu.mem_write(BUFFER, b"!" * 6 + bytes((80, 160)))
        fw.call(sym("grips_update"), BUFFER + 6, feedback, locked, BUFFER + 1)
        report = fw.cpu.mem_read(BUFFER, 6)
        assert report[0] == report[-1] == ord("!")
        return list(report[1:5])

    # What the weak and the strong level table give for 80 and 160.
    # tests/native/test_haptics.c checks the tables themselves.
    levels = (114, 197)
    for feedback, locked in ((0, 0), (1, 1), (1, 0)):
        assert update((1, 1), feedback, locked) == [80, 80, 160, 160]
        assert writes == [levels if feedback and not locked else (0, 0)]
    fw.call(sym("grips_set_levels"), 30, 0)
    assert update((0, 1)) == [30, 30, 160, 160]
    assert writes == [(30, levels[1])]
    fw.call(sym("grips_set_levels"), 0, 60)
    assert update((1, 2), locked=1) == [80, 80, 60, 60]
    assert writes == [(0, 60)]
    fw.call(sym("grips_set_levels"), 0, 0)
    print("Grip levels, locked feedback and overrides passed")


def check_motor_test(fw):
    def command(op, level=255):
        return fw.call(sym("motor_test_command"), op, level)

    effects, gains, grips = [], [], []
    fw.stub(sym("set_channel_mode"), lambda c, m, p, n: effects.append((c, m, bytes(fw.cpu.mem_read(p, n)))), 4)
    fw.stub(sym("motor_stream_set_gains"), lambda *args: gains.append(args), 4)
    grip_stream = 0
    fw.stub(sym("has_grip_stream"), lambda: grip_stream, 0)
    fw.stub(sym("drive_grips"), lambda l, r: grips.append((l, r)), 2)
    fw.stub(sym("stop_motors"), lambda: None, 0)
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
    fw.call(sym("motor_test_drive"), 127, 255, 1, 128)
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


def record_channel_effects(fw, calls, selected=lambda: 0):
    """Records what the channels ask of the players, the stream and the grips.
    selected gives what player_select() answers."""
    def select(side, *values):
        calls.append(("select", side, *values))
        return selected()

    fw.stub(sym("player_select"), select, 5)
    fw.stub(sym("player_reset"), lambda side: calls.append(("reset", side)), 1)
    fw.stub(sym("player_load"), lambda side, p: calls.append(("load", side, bytes(fw.cpu.mem_read(p, 10)))), 2)
    fw.stub(sym("motor_stream_enable"), lambda side, on: calls.append(("stream", side, on)), 2)
    fw.stub(sym("motor_stream_set_thresholds"), lambda *args: calls.append("thresholds"), 2)
    fw.stub(sym("motor_stream_set_gains"), lambda *args: calls.append("refresh"), 4)
    fw.stub(sym("grips_enable_rumble"), lambda side, on: calls.append(("rumble", side, on)), 2)


def trigger_effect(side, mode, data):
    """What a trigger asks of the others when it takes a mode."""
    return {
        0: [("reset", side), ("stream", side, 0)],
        2: [("reset", side), ("stream", side, 0)],
        3: [("reset", side), "thresholds", "refresh", ("stream", side, 1)],
        4: [("select", side, *data[:4]), ("stream", side, 0)],
    }[mode]


def check_profiles(fw):
    load_grip, load_trigger = sym("load_grip"), sym("load_trigger")
    triggers, effect_size = field("HapticProfile.triggers"), field("TriggerEffect")
    grips, grip_size = field("HapticProfile.grips"), field("GripEffect")
    presets, preset_size = field("HapticProfile.presets"), field("TriggerPreset")
    calls = []
    record_channel_effects(fw, calls)
    fw.call(sym("channels_init"))

    # The profile's own effects: TRIGGER_EFFECT on the left, TRIGGER_WAVE on
    # the right.
    effects = {0: (4, bytes((1, 2, 3, 4))), 1: (2, bytes((9, 64, 33)))}
    profile = bytearray(32)
    profile[0] = 2
    for side, (mode, data) in effects.items():
        start = triggers + side * effect_size
        profile[start] = mode
        profile[start + 1:start + 1 + len(data)] = data
    fw.cpu.mem_write(BUFFER, bytes(profile))
    for entry in (load_grip, load_trigger):
        fw.call(entry, 0, 0)
        fw.call(entry, 2, BUFFER)
        assert not calls

    preset_effects = {
        1: (2, bytes([0, 64, 1])),
        2: (4, bytes([1, 180, 0, 50])),
        3: (2, bytes([0, 64, 1])),
        4: (4, bytes([0, 180, 20, 1])),
    }
    for side in (0, 1):
        # GRIP_STREAM is not in this build, and there is no mode 3.
        for mode in range(4):
            fw.cpu.mem_write(BUFFER + grips + side * grip_size, bytes((mode, 70)))
            fw.call(load_grip, side, BUFFER)
            assert calls == ([("rumble", side, int(mode == 1)), "refresh"] if mode < 2 else [])
            assert fw.call(sym("grip_mode"), side) == min(mode, 1)
            calls.clear()
        for preset in range(6):
            fw.cpu.mem_write(BUFFER + presets + side * preset_size, bytes([preset]))
            fw.call(load_trigger, side, BUFFER)
            mode, data = preset_effects.get(preset, effects[side])
            assert calls == trigger_effect(side, mode, data) + ["refresh"]
            assert fw.call(sym("trigger_mode"), side) == mode
            if mode == 2:
                assert fw.call(sym("trigger_threshold"), side) == data[2]
            calls.clear()
        # A host's override plays instead of the profile and its preset.
        fw.cpu.mem_write(BUFFER + 64, bytes((5, 6, 7, 8)))
        assert fw.call(sym("override_channel_mode"), side, 4, BUFFER + 64, 4) == 0
        calls.clear()
        for preset in range(6):
            fw.cpu.mem_write(BUFFER + presets + side * preset_size, bytes([preset]))
            fw.call(load_trigger, side, BUFFER)
            assert calls == trigger_effect(side, 4, bytes((5, 6, 7, 8))) + ["refresh"]
            calls.clear()
    print("Grip levels, trigger presets and per-side overrides passed")


def check_motor_commands(fw):
    entry = sym("motor_control")
    profile = bytes(range(32))
    payload = bytes(range(100, 112))
    calls = []
    fw.cpu.mem_write(BUFFER, profile)
    fw.cpu.mem_write(fw.call(sym("settings")) + field("Settings.slot"), b"\x03")
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    fw.stub(sym("override_channel_mode"), lambda *args: calls.append(args), 4)
    fw.stub(sym("request_haptics_reload"), lambda group: calls.append(group), 1)

    def save(key, address, size, delay):
        calls.append((key, bytes(fw.cpu.mem_read(address, size)), delay))

    fw.stub(sym("write_queue_schedule"), save, 4)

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
                        if group:
                            pos = field("HapticProfile.grips") + i * field("GripEffect")
                        else:
                            pos = field("HapticProfile.triggers") + i * field("TriggerEffect")
                        width = (field("GripEffect") if group else field("TriggerEffect")) - 1
                        expected[pos] = mode
                        params = payload[:min(length, width)]
                        expected[pos + 1:pos + 1 + width] = params.ljust(width, b"\0")
                    assert calls == [(25, expected, 30000), 2 if group else 1]
                    calls.clear()
    print("Motor command lengths, temporary overrides and persisted effects passed")


def check_overrides(fw):
    triggers, effect_size = field("HapticProfile.triggers"), field("TriggerEffect")
    grips, grip_size = field("HapticProfile.grips"), field("GripEffect")
    calls = []
    refusal = 0
    record_channel_effects(fw, calls, lambda: refusal)
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    # The profile plays TRIGGER_WAVE on the triggers and GRIP_WAVE on the grips.
    profile = bytearray(32)
    for side in (0, 1):
        profile[triggers + side * effect_size] = 2
        profile[grips + side * grip_size] = 1
    fw.cpu.mem_write(BUFFER, bytes(profile))
    data = bytes(range(1, 14))
    fw.cpu.mem_write(BUFFER + 32, data)

    def apply(channel, mode, size, address=BUFFER + 32):
        return fw.call(sym("override_channel_mode"), channel, mode, address, size)

    def kept():
        return bytes(fw.cpu.mem_read(fw.call(sym("haptic_overrides")), 32))

    def reloaded(side):
        """What the side plays when the profile is loaded again."""
        calls.clear()
        fw.call(sym("load_trigger"), side, BUFFER)
        played = calls[:]
        calls.clear()
        return played

    fw.call(sym("channels_init"))
    unset = kept()
    assert unset == bytes([2]) + bytes(31)
    for channel in range(256):
        if channel not in (0, 1, 2, 16, 17, 18):
            assert apply(channel, 0, 0) == 0xffffffff
    for group, mode, minimum in ((0, 3, 2), (0, 4, 4), (16, 2, 2)):
        for which, sides in enumerate(((0,), (1,), (0, 1))):
            channel = group | which
            fw.call(sym("channels_init"))
            calls.clear()
            assert apply(channel, 1, minimum) == 0xfffffffe
            assert apply(channel, mode, minimum - 1) == 0xfffffffd
            assert apply(channel, mode, minimum, 0) == 0xfffffffd
            assert not calls
            if group:
                # GRIP_STREAM is not in this build, so a grip override is
                # never taken. Mode 0 loads the profile's grips again.
                assert apply(channel, mode, minimum) == 0xfffffffc
                assert not calls and kept() == unset
                assert apply(channel, 0, 0) == 0
                assert calls == [x for side in sides for x in (("rumble", side, 1), "refresh")]
                assert kept() == unset
                continue
            if mode == 4:
                # A refusal of player_select() goes back to the host, and the
                # first side to refuse ends the command.
                refusal = -3
                assert apply(channel, mode, minimum) == 0xfffffffd
                assert calls == [("select", sides[0], *data[:4])]
                assert kept() == unset
                assert reloaded(0) == trigger_effect(0, 2, b"") + ["refresh"]
                refusal = 0
            calls.clear()

            expected = bytearray(unset)
            for size in (minimum, 13, 0):
                assert apply(channel, mode if size else 0, size) == 0
                record = bytes([mode]) + data[:size] if size else b""
                for side in sides:
                    start = triggers + side * effect_size
                    expected[start:start + effect_size] = record[:effect_size].ljust(effect_size, b"\0")
                assert kept() == expected
                if size:
                    # The command is carried out as one, for every side it names.
                    effects = [x for side in sides for x in trigger_effect(side, mode, data)]
                    assert calls == effects + ["refresh"]
                else:
                    # Each side goes back to the profile on its own.
                    assert calls == [x for side in sides for x in trigger_effect(side, 2, b"") + ["refresh"]]
                for side in (0, 1):
                    expect = mode if size and side in sides else 2
                    assert fw.call(sym("trigger_mode"), side) == expect
                    assert reloaded(side) == trigger_effect(side, expect, data) + ["refresh"]
                calls.clear()
    print("Override validation, truncation and restoring selected motor channels passed")


def check_reload(fw):
    calls = []
    profile = bytes(range(32))
    fw.cpu.mem_write(BUFFER, profile)
    fw.stub(sym("haptic_profile"), lambda: BUFFER, 0)
    fw.stub(sym("load_trigger"), lambda *args: calls.append(("trigger", *args)), 2)
    fw.stub(sym("load_grip"), lambda *args: calls.append(("grip", *args)), 2)
    fw.stub(sym("grips_set_levels"), lambda *args: calls.append(("preview", *args)), 2)
    triggers = [("trigger", side, BUFFER) for side in (0, 1)]
    grips = [("grip", side, BUFFER) for side in (0, 1)]
    expected = {1: triggers, 2: grips + [("preview", 24, 26)], 255: triggers + grips}
    for group in range(256):
        fw.cpu.mem_write(sym("notify") + field("NotifyState.shot"), bytes(4))
        fw.call(sym("haptics_reload"), group)
        assert calls == expected.get(group, [])
        calls.clear()
        preview = fw.cpu.mem_read(sym("notify") + field("NotifyState.shot"), 4)
        assert preview == (struct.pack("<BBH", 24, 26, 50) if group == 2 else bytes(4))
    print("All haptic reload groups and the 50 ms grip preview passed")


def check_update(fw):
    frames, levels, reports = [], [], []
    engine, channels = sym("engine"), sym("channels")
    trigger, grip = channels + field("ChannelState.trigger"), channels + field("ChannelState.grip")
    link = fw.call(sym("device_status"))
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("motor_stream_active"), lambda: streaming, 0)
    fw.stub(sym("triggers_update"), lambda: None, 0)
    fw.stub(sym("grips_update"), lambda: None, 0)
    fw.stub(sym("record_haptics"), lambda *modes: frames.append(modes), 4)
    fw.stub(sym("player_latch"), lambda side, raw: raw + side + 1, 2)
    fw.stub(sym("grips_set_levels"), lambda *pair: levels.append(pair), 2)
    fw.stub(sym("grips_silence"), lambda: levels.append("stop"), 0)
    fw.stub(sym("motor_stats"), lambda out: reports.append(out), 1)

    def update(ms):
        frames.clear()
        active = fw.cpu.mem_read(link + field("DeviceStatus.active"), 1)[0]
        fw.call(sym("haptics_update"), BUFFER + field("Inputs.controls"),
                BUFFER + field("Inputs.feedback"), ms, active, limit=20000)

    now = 0
    fw.cpu.mem_write(link + field("DeviceStatus.active"), b"\x01")
    fw.cpu.mem_write(BUFFER + field("Inputs.controls.lt"), bytes([31, 63]))
    fw.cpu.mem_write(grip, b"\x01")
    fw.cpu.mem_write(grip + field("GripChannel"), b"\x02")
    for streaming in (0, 1):
        for left in range(6):
            right = 5 - left
            fw.cpu.mem_write(trigger, bytes([left]))
            fw.cpu.mem_write(trigger + field("TriggerChannel"), bytes([right]))
            enabled = {1, 2, 4}
            if streaming:
                enabled.add(3)
            for dt in (0, 1, 7, 8, 9):
                fw.cpu.mem_write(BUFFER + field("Inputs.controls.mapped.lt"), b"\xff\xff")
                update(dt)
                modes = (left if left in enabled else 0, right if right in enabled else 0, 1, 2)
                assert frames == [modes] * min(dt, 8)
                assert fw.cpu.mem_read(BUFFER + field("Inputs.controls.mapped.lt"), 2) == bytes([
                    32 if left in (1, 4) else 255, 65 if right in (1, 4) else 255,
                ])
    # 300 ms have elapsed. Sampling is capped, the statistics timer uses real time.
    update(699)
    assert not reports
    update(1)
    assert len(reports) == 1
    fw.cpu.mem_write(engine + field("HapticEngine.paused"), b"\x01")
    fw.cpu.mem_write(engine + field("HapticEngine.pause_start"), struct.pack("<I", 0xffffff80))
    now = 122
    update(1)
    assert not frames
    now += 1
    update(1)
    assert len(frames) == 1
    fw.call(sym("request_pulse"), *struct.unpack("<III", struct.pack("<BBBxHHB3x", 0, 40, 50, 2, 3, 2)))
    update(7)
    # On a repeat the duration counter already ticks down on the rising edge.
    assert levels == [(40, 50), (0, 0), (0, 0), (40, 50), (0, 0), (0, 0), (0, 0)]
    fw.cpu.mem_write(link + field("DeviceStatus.active"), b"\0")
    update(1)
    assert not frames and levels[-1] == "stop"
    print("Motor frame limit, trigger mapping, pulse playback and pause wraparound passed")


if __name__ == "__main__":
    elf = Path(sys.argv[1]).read_bytes()
    check_counters(Firmware(elf))
    check_pulses(Firmware(elf))
    check_effect_selection(Firmware(elf))
    check_triggers(Firmware(elf))
    check_stream_packets(Firmware(elf))
    check_trigger_output(Firmware(elf))
    check_grip_output(Firmware(elf))
    check_motor_test(Firmware(elf))
    check_profiles(Firmware(elf))
    check_motor_commands(Firmware(elf))
    check_overrides(Firmware(elf))
    check_reload(Firmware(elf))
    check_update(Firmware(elf))
