"""Calibration and input through both images: the stick pipeline, a
calibration session and what it writes to flash, the response curves of a
profile, the motion sensor and the trigger programs of the haptics.

A raw sample has no format of its own, so the boundaries here are functions
that take and give the same thing in both images:

- process_sticks(cal, raw, axes, ms) with the calibration as an opaque
  buffer: stick_init(), stick_load() with int32 arrays, stick_begin(),
  stick_finish(), stick_cancel(), stick_auto_center() and
  stick_center_mask() fill it, and only the int16 axes that come out are
  compared. StickCalibration has another layout in each image.
- A calibration session: the request functions, one pass of the session
  without a sample, the stick samples handed to process_sticks() on the
  calibration the session uses, and what leaves it: the records for flash
  (StickRecord, GyroRecord, both 60 and 16 bytes in both images), the notices
  for the host, the indication, the cue and the factory result.
- A curve of a profile, Curve8 as it is stored, through calc_slopes8() and
  eval_feedback(), or expanded by expand_*_curve() into an opaque buffer and
  read back through eval_curve().
- The motion sensor on its SPI bus: the register traffic of imu_init() and
  what imu_read() makes of the 13-byte frames the sensor sends.
- A trigger program, TriggerProgram as the host sends it, through
  player_load(), player_latch(), player_reset() and player_select().

Two calls differ only in how their arguments are packed, and are compared
through an adapter here rather than through their callers, whose state is
not comparable: one pass of the calibration session is
calibration_update(ms, NULL) in the reference and
calibration_handle_requests() then calibration_track(ms, NULL) here, and
one millisecond of the trigger players is render_effect(lt, rt, lt_out,
rt_out, left_out, right_out) in the reference and player_render(travel, out)
here. Both return 0 or 1 and fill the same samples.

Not compared, because no boundary with the same form exists in both images:
the tilt and mouse mappings of the gyro (mapping/tilt.c takes RAM structs,
they are reached through profiles in test_diff_profiles.py), the triggers'
travel in a calibration session (the reference reads it from Inputs inside
calibration_update()), and local remapping (remap_update() takes a sink here
and edits the mapping itself in the reference).
"""
import struct
import zlib

import symbols
from harness import SRAM, Comparison, Pair, generator, parse_divergences, runs

# test_diff_input.py: the same functions under the names of the reference.
symbols.RENAMED.update({
    "expand_gyro_curve": "expand_motion_curve",
    "set_gyro_curve": "setup_motion_curve",
    "spi_exchange": "spi_command",
    "player_init": "effects_init",
    "player_load": "load_effect",
    "player_latch": "trigger_engaged",
    "player_reset": "reset_effect",
    "player_select": "select_effect",
})

# Case found to differ, by case, in the format of divergences.md. None yet.
PENDING = {}

# Cases that differ on purpose since wave 3, in the format of divergences.md.
# The coordinator moves them there after the wave.
RECORDED = r"""
### DV-input-1: a new trigger program starts with the trigger let go

- Case: `latch:load(0,b'\x00d2\x00\x00@@@\x01\x06');latch(0,[200]);load(0,b'\x00\xc8\x96\x00\x00@@@\x01\x06');latch(0,[150,120,0,199,200,160,100])`
- Reference: `(ff ff000000ffff00)`
- Image: `(ff 00000000ffff00)`
- Commit: `pending`
- Why: The factory image keeps a trigger held across a new program, so a trigger pressed under the old one reads 255 under the new one until it goes below the new release point, even above it and below the new press point (Д3). This image lets go when a program is loaded: the trigger reads 0 until it reaches the new press point.

### DV-input-2: imu_init() is true when the motion sensor configures

- Cases: `imu_init:6a:(None|0):[0-9a-f=,]*`
- Reference: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `pending`
- Why: The factory image answers imu_configure() == 0, the opposite of whether the sensor configured (Д1); start-up ignores the answer. This image answers whether it configured, and with a sensor that did not, motion_update() is never true, so the motion data are not valid. The register traffic is the same. The rule takes the sensor that identifies and powers down, the only one that configures.

### DV-input-3: imu_init() is false when the motion sensor does not configure

- Cases: `imu_init:(?!6a:(None|0):)[0-9a-f]{2}:\w+:[0-9a-f=,]*`
- Reference: `\(1 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Image: `\(0 \((\((write|read|delay)( \d+)+\) ?)+\)\)`
- Commit: `pending`
- Why: As DV-input-2, for a sensor that is missing, has another identity or does not power down.
"""
RECORDED_CASES, RECORDED_FAMILIES = parse_divergences(RECORDED)

# Scratch space above both images' RAM and below the stack.
CAL = SRAM + 0x11000  # an opaque StickCalibration: 384 bytes in the reference
RAW = SRAM + 0x11400
AXES = RAW + 0x10
LIMITS = SRAM + 0x11500  # minimum[4], maximum[4], center[4]
CURVE8 = SRAM + 0x11600
CURVE = SRAM + 0x11640
PROGRAM = SRAM + 0x11700
TRAVEL = SRAM + 0x11720
SAMPLES = SRAM + 0x11730
MOTION = SRAM + 0x11800  # accel[3], gyro[3]
GUARD = b"!" * 8

# The calibration a session works on: the first member of axis_state here
# and of calibration in the reference.
SESSION_STICKS = {False: "axis_state", True: "calibration"}

# What stick_init() starts from, in the order LX, LY, RX, RY.
DEFAULT_MIN = (6673, 5828, 6192, 7026)
DEFAULT_MAX = (16252, 17469, 16029, 18467)
DEFAULT_CENTER = (11892, 11302, 11548, 11846)
WINDOW = 2500  # samples in a centering window
TOLERANCE = 80  # the widest spread of a window at rest

STICK_SIGNATURE, GYRO_SIGNATURE = 0xca1c, 0x1ca1
STICK_RECORD, GYRO_RECORD = 1, 2

INT32_MIN, INT32_MAX = -0x80000000, 0x7fffffff


def int16(value):
    return max(-32768, min(32767, value))


# --- Sticks -------------------------------------------------------------------

def label(steps):
    """A sequence as a case string: r<lx>,<ly>,<rx>,<ry>x<count>@<ms> for
    samples, the other steps by name and arguments."""
    parts = []
    for step in steps:
        if step[0] == "raw":
            _, raw, count, ms = step
            parts.append(f"r{','.join(map(str, raw))}x{count}@{ms}")
        else:
            parts.append(step[0] + ("" if len(step) == 1 else repr(step[1:]).replace(" ", "")))
    return ";".join(parts)


def feed(image, cal, raw, count, ms):
    """count samples of raw through process_sticks(). Gives the axes of the
    last one and a CRC of all of them."""
    image.write(RAW, struct.pack("<4h", *raw))
    crc = 0
    for _ in range(count):
        result = image.call("process_sticks", cal, RAW, AXES, ms)
        if not isinstance(result, int):
            return result
        axes = image.read(AXES, 8)
        crc = zlib.crc32(axes, crc)
    return axes, crc


def run_steps(image, cal, steps, out):
    for step in steps:
        kind = step[0]
        if kind == "raw":
            out.append(feed(image, cal, *step[1:]))
        elif kind == "load":
            minimum, maximum, center, mask = step[1:]
            image.write(LIMITS, struct.pack("<12i", *minimum, *maximum, *center))
            image.call("stick_load", cal, LIMITS, LIMITS + 16, LIMITS + 32, mask)
        elif kind in ("begin", "finish", "cancel"):
            image.call("stick_" + kind, cal)
        elif kind == "auto":
            image.call("stick_auto_center", cal, step[1])
        elif kind == "mask":
            image.call("stick_center_mask", cal, step[1])
        else:
            raise ValueError(kind)


def sticks(steps):
    def case(image, storage):
        image.write(CAL, b"\xa5" * 0x400)
        image.call("stick_init", CAL)
        out = []
        run_steps(image, CAL, steps, out)
        return tuple(out)
    return case


def check_sticks(pair, comparison, steps):
    comparison.check(f"sticks:{label(steps)}", *pair.run(sticks(steps)))


def centered(offset):
    return tuple(int16(c + offset) for c in DEFAULT_CENTER)


def check_edges(pair, comparison):
    """One sample from the defaults: every axis at its center plus an offset
    that crosses the scale's edges, and the extremes of an int16."""
    deltas = set()
    for i in range(4):
        above = DEFAULT_MAX[i] - DEFAULT_CENTER[i]
        below = DEFAULT_CENTER[i] - DEFAULT_MIN[i]
        for edge in (0, 1, 23, 24, 25, 6000, above, below, 32767):
            for d in (edge - 1, edge, edge + 1):
                deltas.update((d, -d))
    for d in sorted(deltas):
        check_sticks(pair, comparison, [("raw", centered(d), 1, 1)])
    for value in (-32768, -32767, -1, 0, 1, 32766, 32767):
        check_sticks(pair, comparison, [("raw", (value,) * 4, 1, 1)])
        check_sticks(pair, comparison, [("raw", (value, -value - 1, value, 0), 1, 0)])


def check_jitter(pair, comparison):
    """The hysteresis band of 24 counts and the ends of the travel, one
    sample at a time from rest."""
    for step in (1, 7, 24, 25, 97, 1000):
        ramp = [("raw", centered(k * step), 1, 1) for k in range(12)]
        ramp += [("raw", centered(k * step), 1, 1) for k in range(11, -12, -1)]
        check_sticks(pair, comparison, ramp)
    for ms in (0, 1, 2, 8, 65535):
        jumps = [("raw", centered(d), 1, ms) for d in (0, 9000, -9000, 9000, 0, -32768, 32767, 0)]
        check_sticks(pair, comparison, jumps)
    rng = generator("stick jitter")
    for _ in range(runs(40)):
        seq = [("raw", tuple(rng.randrange(-32768, 32768) for _ in range(4)), rng.randrange(1, 4),
                rng.choice((0, 1, 1, 1, 4, 20))) for _ in range(rng.randrange(1, 12))]
        check_sticks(pair, comparison, seq)


def limits_cases():
    """Calibrations stick_load() takes, as (minimum, maximum, center).
    Several leave one side of an axis one count wide, so that a deflection
    of 32767 is divided by 1, and several put the limits so far apart that
    their differences overflow an int32."""
    usual = (DEFAULT_MIN, DEFAULT_MAX, DEFAULT_CENTER)
    yield usual
    yield (2000, 2000, 2000, 2000), (30000,) * 4, (16000,) * 4
    yield (16000,) * 4, (16002,) * 4, (16001,) * 4
    yield (15999,) * 4, (16000,) * 4, (15999,) * 4  # center at the minimum
    yield (16000,) * 4, (16001,) * 4, (16001,) * 4  # center at the maximum
    yield (17000,) * 4, (15000,) * 4, (16000,) * 4  # reversed
    yield (0,) * 4, (0,) * 4, (0,) * 4
    yield (INT32_MIN,) * 4, (INT32_MAX,) * 4, (0,) * 4
    yield (INT32_MIN,) * 4, (INT32_MAX,) * 4, (16000,) * 4
    yield (-1,) * 4, (INT32_MAX,) * 4, (INT32_MAX - 1,) * 4
    yield (INT32_MIN,) * 4, (1,) * 4, (INT32_MIN + 1,) * 4
    yield (INT32_MIN + 1,) * 4, (INT32_MAX,) * 4, (-2,) * 4
    yield (-40000,) * 4, (40000,) * 4, (0,) * 4
    yield (16000 - 32768,) * 4, (16000 + 32768,) * 4, (16000,) * 4
    yield (15000, 0, 15000, 0), (17000, 0, 17000, 0), (16000, 0, 16000, 0)
    rng = generator("stick limits")
    for _ in range(runs(30)):
        center = [rng.randrange(-40000, 40000) for _ in range(4)]
        yield (tuple(c - rng.choice((1, 2, rng.randrange(1, 60000))) for c in center),
               tuple(c + rng.choice((1, 2, rng.randrange(1, 60000))) for c in center),
               tuple(center))


def check_limits(pair, comparison):
    """Samples across the whole travel after stick_load() with each mask.
    process_sticks() divides the deflection by the travel on its side; the
    quotient stays at or below 32767 * 32767, which input/stick_pipeline.c:45
    compares with INT16_MAX after an implicit conversion."""
    probes = (-32768, -32767, -16384, -1, 0, 1, 2, 16000, 16001, 16384, 32766, 32767)
    for minimum, maximum, center in limits_cases():
        for mask in (15, 0, 5, 0xf0, 0xff):
            seq = [("load", minimum, maximum, center, mask)]
            seq += [("raw", (p, p, -p - 1, p), 1, 1) for p in probes]
            seq += [("raw", tuple(int16(c) for c in center), 1, 1)]
            check_sticks(pair, comparison, seq)


def check_centering(pair, comparison):
    """The centers follow a stick at rest: a window of 2500 samples near the
    center whose spread is at most 80 moves every center to the window's
    mean. Probes after the window show where the center went."""
    probe = [("raw", centered(d), 1, 1) for d in (600, 0, -600)]
    rest = centered(300)
    spread = (lambda k: centered(300 + (k & 1) * TOLERANCE),
              lambda k: centered(300 + (k & 1) * (TOLERANCE + 1)))
    cases = [
        [("raw", rest, WINDOW, 1)] + probe,
        [("raw", rest, WINDOW - 1, 1)] + probe,
        [("raw", rest, 2 * WINDOW + 7, 1)] + probe,
        [("auto", 0), ("raw", rest, WINDOW, 1)] + probe,
        [("auto", 0), ("auto", 1), ("raw", rest, WINDOW, 1)] + probe,
        [("mask", 1), ("raw", rest, WINDOW, 1)] + probe,
        [("mask", 2), ("raw", rest, WINDOW, 1), ("mask", 0), ("raw", rest, WINDOW, 1)] + probe,
        [("mask", 4), ("raw", rest, WINDOW, 1)] + probe,
        # One axis leaves the center area halfway and the window starts over.
        [("raw", rest, WINDOW // 2, 1), ("raw", (rest[0] + 3000, *rest[1:]), 1, 1),
         ("raw", rest, WINDOW, 1)] + probe,
        [("raw", rest, WINDOW // 2, 1), ("auto", 0), ("auto", 1), ("raw", rest, WINDOW // 2, 1)]
        + probe,
        [("raw", centered(-1400), WINDOW, 1)] + probe,
        [("raw", centered(1600), WINDOW, 1)] + probe,
    ]
    for case in cases:
        check_sticks(pair, comparison, case)
    for make in spread:
        seq = [("raw", make(k), 1, 1) for k in range(8)]
        seq += [("raw", make(0), WINDOW // 2 - 4, 1), ("raw", make(1), WINDOW // 2 - 4, 1)]
        check_sticks(pair, comparison, seq + probe)


def sweep(low, high, center, rest=WINDOW):
    """A calibration's samples: the axes from low to high, then rest at
    center for a window."""
    def at(values):
        return tuple(int16(v) for v in values)

    steps = [("raw", at(low), 1, 1), ("raw", at(high), 1, 1)]
    if rest:
        steps.append(("raw", at(center), rest, 1))
    return steps


def probes():
    return [("raw", centered(d), 1, 1) for d in (0, 3000, -3000, 9000, -9000, 32767, -32768)]


def check_calibration(pair, comparison):
    """stick_begin(), samples, then stick_finish() or stick_cancel(), and
    what the axes give afterwards. A travel wider than 4000 loses 2000 at
    each end; an axis that found no center keeps the one from before."""
    lows = (5000, 5000, 5000, 5000)
    for span in (0, 1, 3999, 4000, 4001, 4002, 10000, 20000, 65535):
        highs = tuple(int16(5000 + span) for _ in range(4))
        for rest in (0, WINDOW - 1, WINDOW):
            seq = [("begin",)] + sweep(lows, highs, centered(150), rest)
            check_sticks(pair, comparison, seq + [("finish",)] + probes())
    noisy = [("raw", centered(150 + (k & 1) * (TOLERANCE + 1)), 1, 1) for k in range(WINDOW)]
    seq = [("begin",)] + sweep(centered(-9000), centered(9000), centered(0), 0) + noisy
    check_sticks(pair, comparison, seq + [("finish",)] + probes())
    seq = [("begin",)] + sweep(centered(-9000), centered(9000), centered(200))
    check_sticks(pair, comparison, seq + [("cancel",)] + probes())
    check_sticks(pair, comparison, seq + [("cancel",), ("cancel",)] + probes())
    check_sticks(pair, comparison, [("finish",)] + probes())
    check_sticks(pair, comparison, [("cancel",)] + probes())
    check_sticks(pair, comparison, [("begin",), ("finish",)] + probes())
    twice = sweep(centered(-500), centered(500), centered(0))
    check_sticks(pair, comparison,
                 [("begin",), ("begin",)] + twice + [("finish",), ("finish",)] + probes())
    # Both ends of the int16 range, on one axis each.
    seq = [("begin",), ("raw", (-32768, 32767, 0, 0), 1, 1), ("raw", (32767, -32768, 0, 0), 1, 1),
           ("finish",)]
    check_sticks(pair, comparison, seq + probes())
    # The axes while calibrating: scaled, without the filters.
    seq = [("begin",)] + [("raw", centered(d), 1, 1) for d in (0, 24, -24, 9000, -32768, 32767)]
    check_sticks(pair, comparison, seq)
    rng = generator("stick calibration")
    for _ in range(runs(20)):
        low = tuple(rng.randrange(-32768, 16000) for _ in range(4))
        high = tuple(rng.randrange(low[i], 32768) for i in range(4))
        center = tuple(rng.randrange(low[i], high[i] + 1) for i in range(4))
        seq = [("begin",)] + sweep(low, high, center, rng.choice((0, 10, WINDOW)))
        check_sticks(pair, comparison, seq + [rng.choice((("finish",), ("cancel",)))] + probes())


# --- Calibration session -----------------------------------------------------------

REQUESTS = {
    "toggle": "request_calibration",
    "end": "request_calibration_end",
    "factory": "request_factory_calibration",
    "factory_end": "request_factory_end",
    "cancel": "request_calibration_cancel",
}


class Session:
    """What a session hands to the rest of the firmware, logged per image in
    the order it happens."""

    def __init__(self, pair):
        self.log = {image: [] for image in pair.both}
        ref, image = pair.reference, pair.image
        ref.stub("update_record", lambda key, data, size, delay:
                 self.record(ref, key, data, size), 4)
        image.stub("calibration_save_sticks",
                   lambda data: self.record(image, STICK_RECORD, data, 60), 1)
        image.stub("calibration_save_gyro",
                   lambda data: self.record(image, GYRO_RECORD, data, 16), 1)
        ref.stub("play_pulse", lambda *args: self.log[ref].append(("cue",)), 4)
        image.stub("request_pulse", lambda *args: self.log[image].append(("cue",)), 4)
        for each in pair.both:
            each.stub("queue_notice", lambda fmt, arg, each=each: self.notice(each, fmt, arg), 2)
            each.stub("indicate_calibration",
                      lambda on, each=each: self.log[each].append(("indicate", on & 255)), 1)
            each.stub("signal_factory_result", lambda *args, each=each: self.log[each].append(
                ("factory", *(a & 255 for a in args))), 5)

    def record(self, image, key, data, size):
        self.log[image].append(("record", key, image.read(data, size)))

    def notice(self, image, fmt, arg):
        text = image.string(fmt)
        self.log[image].append(("notice", text, arg) if "%" in text else ("notice", text))


def session_pass(image, ms):
    """One pass of the session without a sample."""
    if image.reference:
        return image.call("calibration_update", ms, 0)
    image.call("calibration_handle_requests")
    return image.call("calibration_track", ms, 0)


def stick_record(minimum, maximum, center, triggers=(7018, 21463, 7090, 21812),
                 signature=STICK_SIGNATURE, revision=0):
    return struct.pack("<HH12i4H", signature, revision, *minimum, *maximum, *center, *triggers)


def session(state, steps, record):
    def case(image, storage):
        log = state.log[image]
        log.clear()
        if record is not None:
            image.write(image.call("stick_record"), record)
        image.call("calibration_init")
        cal = image.symbols[SESSION_STICKS[image.reference]]
        for step in steps:
            kind = step[0]
            if kind == "pass":
                session_pass(image, step[1])
            elif kind in REQUESTS:
                image.call(REQUESTS[kind])
            elif kind == "raw":
                log.append(("axes", *feed(image, cal, *step[1:])))
            else:
                raise ValueError(kind)
        return tuple(log)
    return case


def check_session(pair, comparison, state, steps, record=None):
    name = "none" if record is None else record.hex()
    comparison.check(f"session:{name}:{label(steps)}", *pair.run(session(state, steps, record)))


def check_sessions(pair, comparison):
    state = Session(pair)
    swing = sweep(centered(-9000), centered(9000), centered(100))
    short = sweep(centered(-300), centered(300), centered(0), 0)
    after = probes()
    begin = [("toggle",), ("pass", 1)]

    check_session(pair, comparison, state, after)
    check_session(pair, comparison, state, begin + swing + [("toggle",), ("pass", 1)] + after)
    check_session(pair, comparison, state, begin + swing + [("end",), ("pass", 1)] + after)
    # Travel too short for a valid record: nothing for the sticks is written.
    check_session(pair, comparison, state, begin + short + [("end",), ("pass", 1)] + after)
    check_session(pair, comparison, state, begin + swing + [("cancel",), ("pass", 1)] + after)
    stray = [("end",), ("pass", 1), ("cancel",), ("pass", 1)]
    check_session(pair, comparison, state, stray + after)
    check_session(pair, comparison, state, [("toggle",), ("end",), ("pass", 1)] + after)
    check_session(pair, comparison, state, [("toggle",), ("toggle",), ("pass", 1)] + after)
    check_session(pair, comparison, state, [("toggle",), ("cancel",), ("pass", 1)] + after)
    # A session nobody ends is cancelled after 60 s.
    for passes in ([60000], [59999], [59999, 1], [30000, 30000], [0] * 3, [65535],
                   [1] * 5 + [59995], [1] * 5 + [59994], [0, 59999]):
        steps = begin + swing + [("pass", ms) for ms in passes] + [("pass", 1)] + after
        check_session(pair, comparison, state, steps)
    # The factory run needs the triggers' travel, which no pass here gives:
    # it ends with an error, and so does an end without a run.
    for steps in (
            [("factory_end",), ("pass", 1)],
            [("factory",), ("pass", 1)] + swing + [("factory_end",), ("pass", 1)] + after,
            [("factory",), ("pass", 1), ("toggle",), ("pass", 1), ("end",), ("pass", 1)] + after,
            begin + swing + [("factory",), ("pass", 1), ("factory_end",), ("pass", 1)] + after,
            [("factory",), ("pass", 1), ("cancel",), ("pass", 1)] + after,
            [("factory",), ("pass", 60000), ("pass", 1)] + after,
            [("cancel",), ("factory",), ("factory_end",), ("toggle",), ("end",), ("pass", 1)]):
        check_session(pair, comparison, state, steps)
    # A stored calibration, valid or not, then a session that finds nothing new.
    records = [
        stick_record((6000,) * 4, (18000,) * 4, (12000,) * 4),
        stick_record((4000,) * 4, (6000,) * 4, (5000,) * 4),
        stick_record((4000,) * 4, (5999,) * 4, (5000,) * 4),
        stick_record((3999,) * 4, (6000,) * 4, (4999,) * 4),
        stick_record((24000,) * 4, (26000,) * 4, (25000,) * 4),
        stick_record((24000,) * 4, (26001,) * 4, (25001,) * 4),
        stick_record((10000,) * 4, (INT32_MAX,) * 4, (11000,) * 4),
        stick_record((6000,) * 4, (18000,) * 4, (12000,) * 4, signature=0),
        stick_record((6000,) * 4, (18000,) * 4, (12000,) * 4, triggers=(0, 0, 65535, 65535),
                     revision=7),
        stick_record(DEFAULT_MIN, DEFAULT_MAX, DEFAULT_CENTER, triggers=(100, 50, 9, 9)),
    ]
    for record in records:
        check_session(pair, comparison, state, after, record)
        check_session(pair, comparison, state, begin + [("end",), ("pass", 1)] + after, record)
        steps = begin + swing + [("end",), ("pass", 1)] + after
        check_session(pair, comparison, state, steps, record)


# --- Curves -------------------------------------------------------------------

def curve8(start, end, points=()):
    """A curve as a profile stores it: start, end, the count and two points,
    then three Q16 slopes that calc_slopes8() fills."""
    pts = list(points) + [(0, 0)] * (2 - len(points))
    return struct.pack("<5B4B3x3i", *start, *end, len(points), *pts[0], *pts[1], 0x11111111,
                       0x22222222, 0x33333333)


def curves():
    """Curves a profile can hold: at most two interior points. Includes ones
    that the loaders turn down, since the curve functions see them too when
    a profile comes from the defaults or from the converter."""
    yield curve8((0, 0), (255, 255))
    yield curve8((2, 0), (255, 255))
    yield curve8((0, 0), (0, 0))
    yield curve8((255, 255), (255, 255))
    yield curve8((0, 255), (255, 0))
    yield curve8((10, 20), (200, 250), [(100, 30)])
    yield curve8((0, 0), (255, 255), [(128, 0), (128, 255)])
    yield curve8((0, 0), (255, 255), [(0, 255), (255, 0)])
    yield curve8((50, 50), (50, 200), [(50, 100)])
    yield curve8((200, 0), (100, 255), [(150, 100), (120, 50)])
    yield curve8((0, 255), (255, 255), [(1, 0), (254, 0)])
    yield curve8((1, 1), (254, 254), [(127, 255), (128, 0)])
    rng = generator("curves")
    for _ in range(runs(40)):
        count = rng.randrange(3)
        xs = sorted(rng.randrange(256) for _ in range(count + 2))
        if rng.randrange(4) == 0:
            rng.shuffle(xs)
        ys = [rng.randrange(256) for _ in xs]
        nodes = list(zip(xs, ys))
        yield curve8(nodes[0], nodes[-1], nodes[1:-1])


def curve_values(raw):
    """Inputs of eval_curve(): each node at every scale and its neighbours,
    the ends of each range and a stride across them."""
    xs = {raw[0], raw[2], raw[5], raw[7]}
    values = {0, 1, 2, 1022, 1023, 1024, 4079, 4080, 4081, 32766, 32767, 32768, 65534, 65535}
    for x in xs:
        for shift in (2, 4, 7):
            for d in (-1, 0, 1):
                values.add((x << shift) + d)
    values.update(range(0, 65536, 4099))
    return sorted(v for v in values if 0 <= v <= 65535)


def check_curves(pair, comparison):
    def slopes(raw):
        def case(image, storage):
            image.write(CURVE8, raw + GUARD)
            image.call("calc_slopes8", CURVE8)
            data = image.read(CURVE8, len(raw) + len(GUARD))
            feedback = bytes(image.call("eval_feedback", v, CURVE8) & 255 for v in range(256))
            return data, feedback
        return case

    def expanded(raw, expand, target=None):
        values = curve_values(raw)

        def case(image, storage):
            image.write(CURVE8, raw)
            image.write(CURVE, b"\xaa" * 32 + GUARD)
            if target is None:
                image.call(expand, CURVE8, CURVE)
            else:
                image.call(expand, CURVE8, CURVE, target)
            out = []
            for clamp in (0, 1):
                out.extend(image.call("eval_curve", v, CURVE, clamp) for v in values)
            return struct.pack(f"<{len(out)}H", *out), image.read(CURVE + 32, len(GUARD))
        return case

    for raw in curves():
        comparison.check(f"calc_slopes8:{raw.hex()}", *pair.run(slopes(raw)))
        for expand in ("expand_stick_curve", "expand_trigger_curve", "expand_gyro_curve"):
            comparison.check(f"{expand}:{raw.hex()}", *pair.run(expanded(raw, expand)))
        for target in (0, 1, 3, 4, 255):
            comparison.check(f"set_gyro_curve:{target}:{raw.hex()}",
                             *pair.run(expanded(raw, "set_gyro_curve", target)))


# --- Motion sensor ------------------------------------------------------------------

PERIPHERALS = 0x40000000  # GPIOC selects the sensor
REG_STATUS, REG_ID, REG_POWER, REG_BANK, READ = 0x0b, 0x01, 0x7d, 0x7f, 0x80


class Sensor:
    """The motion sensor on SPI: registers by bank and address, written in
    pairs of single-byte exchanges and read by spi_read_register(). Every
    access and every delay is logged."""

    def __init__(self, pair):
        self.state = {}
        for image in pair.both:
            image.cpu.mem_map(PERIPHERALS, 0x30000)
            image.stub("spi_exchange",
                       lambda data, size, image=image: self.exchange(image, data, size), 2)
            image.stub("spi_read_register", lambda tx, n, rx, size, image=image:
                       self.read(image, tx, n, rx, size), 4)
            image.stub("delay_ms", lambda ms, image=image: self.delay(image, ms), 1)

    def reset(self, image, ident, power, registers, frames):
        self.state[image] = {"log": [], "bank": 0, "address": None, "ident": ident, "power": power,
                             "registers": dict(registers), "frames": list(frames)}

    def delay(self, image, ms):
        if image in self.state:
            self.state[image]["log"].append(("delay", ms))

    def exchange(self, image, data, size):
        state = self.state[image]
        for byte in image.read(data, size):
            if state["address"] is None:
                state["address"] = byte
                continue
            address, state["address"] = state["address"], None
            state["registers"][state["bank"], address] = byte
            if address == REG_BANK:
                state["bank"] = byte
            state["log"].append(("write", address, byte))
        image.write(data, bytes(size))

    def read(self, image, tx, n, rx, size):
        state = self.state[image]
        command = image.read(tx, 1)[0]
        address = command & ~READ & 255
        state["log"].append(("read", command, size))
        if address == REG_STATUS and size == 13:
            frame = state["frames"].pop(0) if state["frames"] else bytes(13)
            image.write(rx, frame[:size])
            return
        if address == REG_ID:
            value = state["ident"]
        elif address == REG_POWER and state["power"] is not None:
            value = state["power"]
        else:
            value = state["registers"].get((state["bank"], address), 0)
        image.write(rx, bytes([value]) * size)


def motion_frame(status, accel, gyro):
    return bytes([status]) + struct.pack(">6h", *accel, *gyro)


def check_motion(pair, comparison):
    """imu_init() with a sensor that answers, one that is missing and one that
    will not power down, and imu_read() over runs of frames with spikes and
    frames that are not ready. imu_init() in the reference is true when the
    sensor did not configure, and in this image when it did (D1, DV-input-2
    and DV-input-3)."""
    sensor = Sensor(pair)

    def init(ident, power, registers):
        def case(image, storage):
            sensor.reset(image, ident, power, registers, ())
            result = image.call("imu_init")
            return result, tuple(sensor.state[image]["log"])
        return case

    for ident in (0x6a, 0x00, 0x6b, 0xea, 0xff):
        for power in (None, 0, 6, 0xff):
            for registers in ({}, {(0, 0x06): 0xff, (0, 0x05): 0xff, (0x8c, 0x30): 0xff},
                              {(0, 0x06): 0x20, (0, 0x05): 0x10, (0x8c, 0x30): 0x03}):
                name = ",".join(f"{bank:02x}{address:02x}={value:02x}"
                                for (bank, address), value in sorted(registers.items()))
                comparison.check(f"imu_init:{ident:02x}:{power}:{name}",
                                 *pair.run(init(ident, power, registers)))

    def read(frames):
        def case(image, storage):
            sensor.reset(image, 0x6a, None, {}, frames)
            out = []
            for _ in frames:
                image.write(MOTION, b"\xa5" * 12)
                result = image.call("imu_read", MOTION, MOTION + 6)
                out.append(result if not isinstance(result, int) else image.read(MOTION, 12))
            return tuple(out), tuple(sensor.state[image]["log"])
        return case

    steady = motion_frame(3, (100, -200, 4096), (10, -10, 0))
    runs_ = [
        [steady] * 3,
        [motion_frame(s, (100, 100, 100), (50, 50, 50)) for s in (0, 1, 2, 3, 0xff, 7)],
        [motion_frame(3, (0, 0, 0), (0, 0, 0)), motion_frame(3, (6000, -6000, 0), (1200, -1200, 0)),
         motion_frame(3, (12001, 0, 0), (0, 0, 0)), motion_frame(3, (0, 0, 0), (2401, 0, 0))],
        [motion_frame(3, (0, 0, 0), (2000, -2000, 299))]
        + [motion_frame(0, (0, 0, 0), (0, 0, 0))] * 16,
        [motion_frame(3, (-32768, 32767, 0), (-32768, 32767, -1))] * 2,
        [motion_frame(3, (0, 0, 0), (0, 0, 0))] + [motion_frame(3, (0, 0, 0), (5000, 0, 0))] * 10
        + [motion_frame(3, (0, 0, 0), (0, 0, 0))],
    ]
    rng = generator("motion frames")
    for _ in range(runs(30)):
        frames, accel, gyro = [], [0, 0, 0], [0, 0, 0]
        for _ in range(rng.randrange(1, 20)):
            accel = [int16(a + rng.choice((0, 50, -50, 6001, -12000))) for a in accel]
            gyro = [int16(g + rng.choice((0, 30, -30, 1201, -2500))) for g in gyro]
            frames.append(motion_frame(rng.choice((3, 3, 3, 1, 0)), accel, gyro))
        runs_.append(frames)
    for frames in runs_:
        comparison.check(f"imu_read:{':'.join(f.hex() for f in frames)}", *pair.run(read(frames)))


# --- Trigger programs ------------------------------------------------------------------

def program(press, release, sustained=0, gap=0, gain=64, start=64, end=64, waveform=1,
            release_waveform=6, kind=0):
    return bytes([kind, press, release, sustained, gap, gain, start, end, waveform,
                  release_waveform])


def travel_ramp(press, release):
    """Trigger values up from rest to the top and back, and every value
    around the press and release points."""
    values = list(range(0, 256, 5)) + list(range(255, -1, -5))
    for point in (press, release, press - 10):
        values += [v for v in range(point - 2, point + 3) if 0 <= v <= 255]
        values += [v for v in range(point + 2, point - 3, -1) if 0 <= v <= 255]
    return values + [0]


def latch_steps(image, steps):
    """Steps of a trigger program: ("load", side, program bytes),
    ("select", side, type, x, y, press), ("reset", side) and ("latch", side,
    values). Gives the results of select and every latch value."""
    out = []
    for step in steps:
        if step[0] == "load":
            image.write(PROGRAM, step[2])
            image.call("player_load", step[1], PROGRAM)
        elif step[0] == "select":
            out.append(image.call("player_select", *step[1:]))
        elif step[0] == "reset":
            image.call("player_reset", step[1])
        elif step[0] == "latch":
            out.append(bytes(image.call("player_latch", step[1], v) & 255 for v in step[2]))
        else:
            raise ValueError(step[0])
    return tuple(out)


def latch(steps):
    def case(image, storage):
        image.call("player_init")
        return latch_steps(image, steps)
    return case


def render_step(image, lt, rt):
    """One millisecond of both players: whether a waveform started, then two
    samples of the left trigger and two of the right."""
    image.write(SAMPLES, b"\xa5" * 8)
    if image.reference:
        started = image.call("render_effect", lt, rt, SAMPLES, SAMPLES + 2, SAMPLES + 4,
                             SAMPLES + 6)
    else:
        image.write(TRAVEL, bytes([lt, rt]))
        started = image.call("player_render", TRAVEL, SAMPLES)
    if not isinstance(started, int):
        return started
    return bytes([started & 255]) + image.read(SAMPLES, 4)


def render(setup, travel):
    def case(image, storage):
        image.call("player_init")
        out = [latch_steps(image, setup)]
        out.append(b"".join(render_step(image, lt, rt) for lt, rt in travel))
        return tuple(out)
    return case


def check_triggers(pair, comparison):
    """The latch of a trigger program: 255 from the press point until the
    trigger is let go past the release point. With press at or below 10 and
    release 0 or at least press it never lets go; both images agree on that.
    A program loaded while the trigger is held lets it go in this image and
    not in the reference (D3, DV-input-1)."""
    points = (0, 1, 5, 9, 10, 11, 12, 20, 128, 245, 254, 255)
    for press in points:
        for release in sorted({0, 1, press - 11, press - 10, press - 1, press, press + 1, 255}):
            if not 0 <= release <= 255:
                continue
            raw = program(press, release)
            for side in (0, 1, 2):
                steps = [("load", side, raw), ("latch", side, travel_ramp(press, release)),
                         ("latch", 1 - side if side < 2 else 0, [0, 255, 0])]
                comparison.check(f"latch:{label(steps)}", *pair.run(latch(steps)))
    held = [("load", 0, program(100, 50)), ("latch", 0, [200]), ("load", 0, program(200, 150)),
            ("latch", 0, [150, 120, 0, 199, 200, 160, 100])]
    comparison.check(f"latch:{label(held)}", *pair.run(latch(held)))
    reset = held[:2] + [("reset", 0), ("latch", 0, [99, 100, 60, 49])]
    comparison.check(f"latch:{label(reset)}", *pair.run(latch(reset)))
    for side in (0, 1, 2, 3, 255):
        for kind in (0, 1, 2):
            for x, y, press in ((0, 0, 0), (1, 1, 0), (50, 7, 10), (51, 161, 11), (100, 255, 200),
                                (255, 255, 255), (91, 100, 1), (150, 101, 0), (1, 0, 255)):
                steps = [("select", side, kind, x, y, press),
                         ("latch", 0, travel_ramp(press, press - 10)), ("latch", 1, [0, press, 0])]
                comparison.check(f"latch:{label(steps)}", *pair.run(latch(steps)))

    up = [(v, 255 - v) for v in range(0, 256, 17)]
    hold = [(255, 0)] * 40 + [(0, 255)] * 40
    down = [(v, 255 - v) for v in range(255, -1, -17)]
    rest = [(0, 0)] * 30
    travel = up + hold + down + rest + up + rest
    setups = [
        [("load", 0, program(100, 50)), ("load", 1, program(100, 50))],
        [("load", 0, program(0, 0)), ("load", 1, program(0, 255))],
        [("load", 0, program(0, 0, waveform=0)), ("load", 1, program(5, 0, waveform=9))],
        [("load", 0, program(10, 0)), ("load", 1, program(10, 10))],
        [("load", 2, program(20, 200, sustained=1, gap=3))],
        [("load", 0, program(20, 200, sustained=2, gap=0, start=0, end=255)),
         ("load", 1, program(200, 20, sustained=1, gap=255, gain=255))],
        [("load", 0, program(6, 5, waveform=10, release_waveform=255)),
         ("load", 1, program(6, 5, waveform=255, release_waveform=9))],
        [("select", 2, 1, 120, 0, 0)],
        [("select", 2, 1, 120, 0, 60)],
        [("select", 2, 0, 75, 30, 0)],
        [("select", 0, 0, 255, 255, 255), ("select", 1, 1, 255, 255, 255)],
    ]
    rng = generator("trigger programs")
    for _ in range(runs(10)):
        setups.append([("load", side, rng.randbytes(10)) for side in (0, 1)])
    for setup in setups:
        for path in (travel, [(rt, lt) for lt, rt in travel]):
            name = ";".join(f"{lt},{rt}" for lt, rt in path)
            comparison.check(f"render:{label(setup)}:{name}", *pair.run(render(setup, path)))


if __name__ == "__main__":
    pair = Pair()
    comparison = Comparison("Input")
    comparison.divergences.update(PENDING)
    comparison.divergences.update(RECORDED_CASES)
    comparison.families.extend(RECORDED_FAMILIES)
    check_edges(pair, comparison)
    check_jitter(pair, comparison)
    check_limits(pair, comparison)
    check_centering(pair, comparison)
    check_calibration(pair, comparison)
    check_sessions(pair, comparison)
    check_curves(pair, comparison)
    check_motion(pair, comparison)
    check_triggers(pair, comparison)
    comparison.finish()
