"""Whole passes of the scheduler through both images: what the drivers read
goes in, what the drivers send comes out.

scheduler_step() has no arguments and no result, and what it works on is RAM
that each image lays out in its own way. What it reads from the board and
what it writes has kept its format, so the case stands in for the drivers:

- In: the sums of the ADC through read_axes(), the frame of the motion sensor
  through imu_read(), the display board's report through board_exchange(),
  the Home pin, the host's frames through receive_frame(), and the
  milliseconds since the last pass.
- Out: the 32-byte frames for the radio chip through serial_write(), among
  them the input reports, the notices and the traced lines; the 24-byte report
  the display board gets in the modes where it is the radio; the levels of
  the grips' motors; the lines of trace_log(); and what goes to flash.

This is where the parts of the input are compared that no smaller function
gives in the same form in both images:

- The triggers' travel in a calibration session. The reference measures it on
  Inputs inside calibration_update(), this image in calibration_track(). Here
  the travel goes in through the ADC and comes out in the StickRecord, in the
  factory result and in the report's triggers.
- Local remapping. remap_update() edits the mapping itself in the reference
  and hands an event to its caller here. Here the buttons and the sticks go in
  and the mapping record comes out, with the trace, the notice and the pulse.
- The gyro from the sensor to the report: the bias, the mapping to a stick or
  the mouse, and the motion fields of both reports.

A pass costs a millisecond in the emulator. A centering window takes 2500 of
them, so the cases of a session start from RAM that boot() saved once the
sticks were centered.
"""
import struct

from unicorn.arm_const import UC_ARM_REG_SP

import test_diff_profiles as blobs
from harness import SRAM, Comparison, Fault, Pair, generator, request, runs
from test_diff_radio import specifiers
from test_diff_tilt import (BENT, LINEAR, TO_LEFT, TO_MOUSE, TO_RIGHT, blob as profile, gyro, mouse,
                            tilt)

FRAME = SRAM + 0x11000  # a frame from the host
LIMIT = 3000000  # instructions one pass may take: it may load a profile

# RunState, the same numbers in both images.
RUN, COMPANION, RAW = 6, 8, 9
# How the controller is connected: the connection mode, the transport and the
# state they ask for.
CABLE, BLUETOOTH, FLASHPLAY = (1, 0, RUN), (2, 1, COMPANION), (6, 1, RAW)

# Buttons.mask, by the numbers of base/buttons.h.
UP, RIGHT, DOWN, LEFT, A, B, SELECT, X, Y, START, LB, RB, LT, RT, THL, THR = range(16)
C, Z, M1, M2, M3, M4, M5, M6, MENU, MODE = range(16, 26)
STANDARD = (A, B, X, Y, LB, RB, SELECT, START, THL, THR, UP, DOWN, LEFT, RIGHT)
EXTRA = (C, Z, M1, M2, M3, M4, M5, M6)

# The sums of the ADC with everything let go: the sticks' default centers and
# the triggers' default low end.
CENTER = (11892, 11302, 11548, 11846)
TRIGGERS = (7018, 7090)
REST = CENTER + TRIGGERS
WINDOW = 2500  # samples in a centering window

GLOBAL_KEY, SLOT_KEY = "sys.gcfg", "fdg_cfg_index"
STICKS_KEY, GYRO_KEY = "fdg_stick_cal", "fdg_imu_cal"
DINPUT, PROFILE_READ, PROFILE_SAVE = 0x11, 0xa3, 0xa7
SAVE = request(PROFILE_SAVE, b"\1\0")  # writes every pending record now

# What ticks() answers when the init code runs and when a case begins. Rumble
# is ignored in the first 1.5 s.
BOOTED, STARTED = 5000, 100000


def bits(*buttons):
    return sum(1 << button for button in buttons)


def global_record(local_mapping=1, auto_center=1, quick_switch=0, trace=8):
    """GlobalConfig. Bit 3 of the trace flags asks for the lines of the
    remapping gesture."""
    config = bytearray(80)
    config[3] = 10  # minutes until sleep
    config[4] = quick_switch
    config[39], config[40] = auto_center, local_mapping
    config[43] = 10  # stick_bits
    struct.pack_into("<H", config, 45, trace)
    return bytes(config)


class Board:
    """The drivers of both images: what they read, set by a case, and what
    they are given, logged in order. A value given again in a row counts up
    instead of making a new entry."""

    def __init__(self, pair):
        self.pair = pair
        self.clock = BOOTED
        self.log = {image: [] for image in pair.both}
        self.reset()
        pair.map_peripherals()
        pair.trace(self.trace)
        pair.image.stub("timebase_take_elapsed", lambda: self.elapsed, 0)
        for name, function, nargs in (
                ("read_axes", lambda im, out: im.write(out, struct.pack("<6H", *self.axes)), 1),
                ("read_buttons", lambda im, out: im.write(out, struct.pack("<4I", self.home, 0, 0, 1)),
                 1),
                ("read_mode_switch", lambda im: 0, 0),
                ("read_battery", lambda im: 3700, 0),
                ("board_imu_init", lambda im: 1, 0),
                ("imu_read", self.motion, 2),
                ("read_uid", lambda im, out: im.write(out, bytes(range(0x30, 0x3c))), 1),
                ("reset_reason", lambda im: 0, 0),
                ("delay_ms", lambda im, ms: None, 1),
                ("watchdog_feed", lambda im: None, 0),
                ("board_version", lambda im, version, out, model: im.write(out, b"\1\0") or 1, 3),
                ("board_exchange", self.exchange, 3),
                ("drive_grips", lambda im, left, right:
                 self.level(im, (left & 255, right & 255)), 2)):
            pair.stub(name, function, nargs)
        # The factory image takes a port first and flags last.
        pair.reference.stub("serial_write", lambda port, data, size, flags:
                            self.serial(pair.reference, data, size), 4)
        pair.image.stub("serial_write", lambda data, size: self.serial(pair.image, data, size), 2)
        for name, nargs in (("board_select", 4), ("board_pair", 1), ("board_display", 1),
                            ("upload_colors", 2), ("upload_animation", 2),
                            ("serial_write_half_duplex", 3)):
            pair.stub(name, lambda im, *args: 1, nargs)

    def reset(self):
        self.axes, self.buttons, self.home, self.elapsed = REST, 0, 0, 1
        self.accel, self.gyro = (0, 0, 4096), (0, 0, 0)
        self.rumble = (0, 0)
        self.pairing, self.cable = 0, (0, 1)
        self.grips = None

    def add(self, image, kind, *what):
        log = self.log[image]
        if log and log[-1][:-1] == (kind, *what):
            log[-1] = (kind, *what, log[-1][-1] + 1)
        else:
            log.append((kind, *what, 1))

    def serial(self, image, data, size):
        self.add(image, "serial", image.read(data, size))

    def level(self, image, levels):
        """The motors get their level in every pass; a change counts."""
        if levels != self.grips:
            self.grips = levels
            self.add(image, "grips", *levels)

    def trace(self, image, text, *args):
        values = list(args)
        kinds = [kind for kind in specifiers(text) if kind != "%"]
        if len(kinds) > len(values):
            sp = image.cpu.reg_read(UC_ARM_REG_SP)
            values += struct.unpack(f"<{len(kinds) - len(values)}I",
                                    image.read(sp, 4 * (len(kinds) - len(values))))
        self.add(image, "trace", text, *(image.string(value) if kind == "s" else value
                                         for kind, value in zip(kinds, values)))

    def motion(self, image, accel, gyro):
        image.write(accel, struct.pack("<3h", *self.accel))
        image.write(gyro, struct.pack("<3h", *self.gyro))

    def exchange(self, image, output, report, slow):
        """The display board takes the report, if there is one, and answers
        with its own: the pairing code, the buttons, the power and the host
        it sees on the cable, the status, and the rumble."""
        if output:
            self.add(image, "board", image.read(output, 24))
        image.write(report, struct.pack("<BI3B2B", self.pairing, self.buttons, *self.cable, 1,
                                        *self.rumble))
        return 1

    def step(self, image, ms):
        self.clock += ms
        self.elapsed = ms
        if image.reference:
            image.write(image.symbols["timebase"], struct.pack("<H", ms))
        return image.call("scheduler_step", limit=LIMIT)


def play(board, image, steps):
    """Runs the steps of a case. Gives a fault, if a pass ended in one."""
    for step in steps:
        kind = step[0]
        if kind == "run":
            for _ in range(step[1]):
                result = board.step(image, step[2])
                if isinstance(result, Fault):
                    return result
        elif kind == "host":
            image.write(FRAME, step[1])
            image.call("receive_frame", FRAME, 32)
        elif kind == "call":
            image.call(*step[1:], limit=LIMIT)
        else:
            assert kind in ("axes", "buttons", "home", "accel", "gyro", "rumble", "pairing",
                            "cable"), kind
            setattr(board, kind, step[1])
    return None


def label(steps):
    return " ".join(step[0] + ":" + ",".join(
        part.hex() if isinstance(part, bytes) else str(part).replace(" ", "") for part in step[1:])
                    for step in steps)


def boot(board, link=CABLE, records=None, steps=()):
    """Runs the init code of both images, connects the controller and runs
    the steps. Gives the start for the cases, with the name of all that."""
    mode, transport, state = link
    records = {GLOBAL_KEY: global_record(), **(records or {})}
    before = (("run", 50, 1), *steps)

    def setup(image, storage):
        board.reset()
        board.clock = BOOTED
        for name in ("scheduler_bind", "devices_init", "services_init"):
            assert not isinstance(image.call(name, limit=LIMIT), Fault), (image.path, name)
        image.call("status_power", 0)
        image.set_mode(mode, transport)
        image.call("status_mode", mode)
        image.call("status_transport", transport)
        image.call("set_state", state)
        image.call("companion_status", 1, 0, 1)
        image.call("status_link", 1)
        fault = play(board, image, before)
        assert fault is None, (image.path, fault)
        assert image.call("current_state") == state, (image.path, link)
        return None

    start, _ = board.pair.boot(setup, records)
    for image in board.pair.both:
        board.log[image].clear()
    held = {name: value for name, value in vars(board).items()
            if name in ("axes", "buttons", "home", "accel", "gyro", "rumble", "pairing", "cable")}
    name = ",".join([str(mode), str(transport)]
                    + [f"{key}={value.hex()}" for key, value in sorted(records.items())])
    return start, held, f"{name}:{label(before)}"


def check(board, comparison, name, booted, steps):
    start, held, before = booted

    def case(image, storage):
        board.reset()
        board.clock = STARTED
        vars(board).update(held)
        board.log[image].clear()
        fault = play(board, image, steps)
        return fault, tuple(board.log[image]), tuple(storage.log)

    text = f"pass:{name}:{before}:{label(steps)}"
    if comparison.takes(text):
        comparison.check(text, *board.pair.run(case, start=start))


# --- Calibration ---------------------------------------------------------------

def stick_record(triggers, minimum=(6000,) * 4, maximum=(18000,) * 4, center=CENTER):
    return struct.pack("<HH12i4H", 0xca1c, 0, *minimum, *maximum, *center, *triggers)


def gyro_record(bias, revision=3):
    return struct.pack("<HH6h", 0x1ca1, revision, *bias, 0, 0, 0)


def hold(sticks, triggers, count=8):
    """The axes at these sums for a few passes, so that the filter of the
    raw axes follows."""
    return ("axes", (*sticks, *triggers)), ("run", count, 1)


def dinput(steps):
    """The steps with the report that carries the triggers switched on."""
    return (("host", request(DINPUT, b"\0\1")), ("run", 3, 1), *steps)


def travel(low, high):
    """Both triggers over their travel and past its ends, one up and the
    other down, then the stop at the end of each pressed and let go."""
    values = [0, low - 1, low, low + 1, low + 3400, low + 3401, (low + high) // 2, high - 801,
              high - 800, high, high + 1, 65535]
    values = [min(max(value, 0), 65535) for value in values]
    steps = ()
    for left, right in zip(values, reversed(values)):
        steps += hold(CENTER, (left, right))
    for pressed in (bits(LT), bits(LT, RT), bits(RT), 0):
        steps += (("buttons", pressed), ("run", 2, 1)) + hold(CENTER, (values[6], values[8]), 4)
    return dinput(steps + hold(CENTER, (low, low)) + hold(CENTER, (high, high)))


TRAVELS = [
    [],  # neither trigger moves
    [(7018, 17018), (17018, 7018)],
    [(17017, 17089), (17018, 17090), (17019, 17091)],  # around the 10000 that count as covered
    [(17017, 17090)], [(17018, 17089)],
    [(21463, 7090)], [(7018, 21812)],  # one of the two alone
    [(0, 65535), (65535, 0)],
    [(0, 0)], [(65535, 65535)],
    [(7100, 7200), (6900, 7000)],
]


def check_travel(board, comparison):
    """The triggers' travel in a session started by the user and in the
    factory's, ended in each way. The sticks have been around and have found
    their centers, and the gyro has lain still, before a case begins."""
    around = (hold((2000,) * 4, TRIGGERS) + hold((22000,) * 4, TRIGGERS)
              + (("axes", tuple(c + 100 for c in CENTER) + TRIGGERS), ("run", WINDOW + 800, 1)))
    sessions = {"user": ("request_calibration", ["request_calibration", "request_calibration_end"]),
                "factory": ("request_factory_calibration", ["request_factory_end"])}
    for name, (begin, ends) in sessions.items():
        start = boot(board, steps=(("call", begin), ("run", 1, 1), *around))
        for pulls in TRAVELS:
            moved = sum((hold(CENTER, triggers) for triggers in pulls), ())
            for end in ends:
                steps = moved + (("call", end), ("run", 1, 1)) + hold(CENTER, TRIGGERS)
                check(board, comparison, name, start, steps + (("host", SAVE), ("run", 40, 1))
                      + travel(7018, 21463))
        for end in (*ends, "request_calibration_cancel", "request_factory_calibration"):
            steps = hold(CENTER, (21463, 21812)) + (("call", end), ("run", 2, 1))
            check(board, comparison, name, start, steps + travel(7018, 21463))
        # A session nobody ends is cancelled after a minute.
        steps = hold(CENTER, (21463, 21812)) + (("run", 300, 200), ("run", 1, 1))
        check(board, comparison, name, start, steps + travel(7018, 21463))
        # The stop at the end of the travel, and the sensor, during a session.
        steps = (("buttons", bits(LT, RT)), ("gyro", (300, -300, 5))) + hold(CENTER, (30000, 30000))
        check(board, comparison, name, start, dinput(steps + (("call", ends[-1]), ("run", 40, 1))))

    # A run that covers everything but the sticks, the gyro, or a center.
    start = boot(board)
    begin = (("call", "request_factory_calibration"), ("run", 1, 1))
    pulled = hold(CENTER, (21463, 21812))
    for middle in ((), hold((2000,) * 4, TRIGGERS) + hold((22000,) * 4, TRIGGERS)):
        steps = begin + pulled + middle + (("call", "request_factory_end"), ("run", 30, 1))
        check(board, comparison, "factory", start, steps + travel(7018, 21463))
    # The chords that start and end it.
    chord = (("buttons", bits(SELECT, START, UP)), ("run", 31, 100), ("buttons", 0), ("run", 5, 1))
    tap = (("buttons", bits(SELECT, START, UP)), ("run", 5, 10), ("buttons", 0), ("run", 60, 1))
    check(board, comparison, "chord", start, chord + pulled + tap + travel(7018, 21463))
    check(board, comparison, "chord", start, chord + pulled + chord + travel(7018, 21463))


def check_ranges(board, comparison):
    """The travel with a stored calibration: usual, reversed, too narrow for
    the margins, of no width and at both ends of a sum."""
    for triggers in ((7018, 21463, 7090, 21812), (21463, 7018, 21812, 7090), (0, 0, 65535, 65535),
                     (0, 65535, 65535, 0), (9000, 13200, 9000, 13201), (9000, 9001, 9001, 9000),
                     (0, 4200, 61335, 65535), (13200, 9000, 13201, 9000)):
        start = boot(board, records={STICKS_KEY: stick_record(triggers)})
        low, high = sorted(triggers[:2])
        check(board, comparison, "range", start, travel(low, high))
        low, high = sorted(triggers[2:])
        check(board, comparison, "range", start, travel(low, high))


# --- Local remapping -------------------------------------------------------------

def press(*buttons):
    return ("buttons", bits(*buttons))


def settle(steps):
    """Everything let go, then the pending records written, so that the
    mapping comes out as flash gets it."""
    return (*steps, press(), ("axes", REST), ("run", 12, 20), ("host", SAVE), ("run", 8, 1))


HELD = ("run", 16, 100)  # past the 1.5 s of the gesture


def pushed(x=0, y=0, rx=0, ry=0):
    """The sums with the sticks this many counts off the center."""
    return ("axes", tuple(c + d for c, d in zip(CENTER, (x, y, rx, ry))) + TRIGGERS)


DIRECTIONS = [pushed(**{axis: way}) for axis in ("x", "y", "rx", "ry") for way in (9000, -9000)]


def check_remap(board, comparison):
    """Mode with an extra button and a standard one, a stick, or alone."""
    start = boot(board)
    for extra in EXTRA:
        for target in STANDARD if extra in (C, M6) else (STANDARD[extra - C], UP, RIGHT):
            check(board, comparison, "remap", start, settle((press(MODE, extra, target), HELD)))
        for push in DIRECTIONS:
            check(board, comparison, "remap", start,
                  settle((push, ("run", 8, 1), press(MODE, extra), HELD)))
        # Bound and put back.
        check(board, comparison, "remap", start,
              settle((press(MODE, extra, A), HELD, press(), ("run", 2, 20), press(MODE, extra), HELD)))
    for button in (*STANDARD, LT, RT, MENU, *EXTRA):  # a tap toggles the turbo
        tap = (press(MODE, button), ("run", 5, 20), press(), ("run", 2, 20))
        check(board, comparison, "turbo", start, settle(tap))
        check(board, comparison, "turbo", start, settle(tap * 2))
        bound = (press(MODE, M1, button), HELD, press(), ("run", 2, 20))
        again = (press(MODE, M1), ("run", 5, 20), press(), ("run", 2, 20))
        check(board, comparison, "turbo", start, settle(bound + again + again))
        check(board, comparison, "turbo", start,
              settle(bound + again + (press(MODE, M1), pushed(x=9000), HELD) + again))

    pair = press(MODE, M1, A)
    for steps in (
            # The limit of the hold, and of a stick, which counts from 90%.
            (pair, ("run", 1, 149), ("run", 9, 149), ("run", 1, 9)),
            (pair, ("run", 10, 150)), (pair, ("run", 9, 150), ("run", 1, 149)),
            (pair, ("run", 9, 150), ("run", 1, 149), ("run", 1, 1)),
            (press(MODE, M1), ("run", 9, 150), ("run", 1, 149)),
            (press(MODE, M1), ("run", 9, 150), ("run", 1, 149), pair, ("run", 1, 1)),
            # The source first, then the target while Mode stays held.
            (press(MODE, M1), ("run", 2, 20), press(MODE, A), HELD),
            (press(MODE, M1), ("run", 2, 20), press(MODE), ("run", 2, 20), press(MODE, A), HELD),
            (press(MODE, M1), ("run", 2, 20), press(MODE, A), ("run", 5, 100), press(MODE, B), HELD),
            (press(MODE, M1), ("run", 2, 20), press(MODE, M2), HELD),
            (pair, ("run", 7, 100), press(MODE, M1), ("run", 1, 50), pair, ("run", 8, 100)),
            (pair, ("run", 7, 100), press(MODE, M1, B), ("run", 9, 100)),
            (pair, HELD, HELD), (pair, HELD, press(MODE, M1, B), HELD),
            # Not a gesture.
            (press(MODE, M1, M2), HELD), (press(MODE, A, B), HELD), (press(MODE, M1, A, B), HELD),
            (press(M1, A), HELD), (press(MODE), HELD), (press(MODE, M1, LT), HELD),
            (press(MODE, M1, MENU), HELD),
            # Both sticks, a diagonal, a push that changes, one that comes late.
            (pushed(x=9000, rx=9000), ("run", 8, 1), press(MODE, M1), HELD),
            (pushed(x=9000, y=9000), ("run", 8, 1), press(MODE, M1), HELD),
            (pushed(x=9000), ("run", 8, 1), press(MODE, M1), ("run", 10, 100), pushed(y=-9000), HELD),
            (press(MODE, M1), ("run", 10, 100), pushed(x=9000), HELD),
            (press(MODE, M1), HELD, pushed(x=9000), HELD),
            (pushed(ry=9000), ("run", 8, 1), pair, HELD)):
        check(board, comparison, "remap", start, settle(steps))
    for count in range(3300, 4100, 80):  # where a push begins to count
        for cross in (0, 1000, 1300):
            check(board, comparison, "remap", start,
                  settle((pushed(x=count, y=cross), ("run", 8, 1), press(MODE, M1), HELD)))

    # Switched off, with and without the trace that says so, and other slots.
    for flags in (0, 8, 0xffff):
        off = boot(board, records={GLOBAL_KEY: global_record(local_mapping=0, trace=flags)})
        for steps in ((pair, HELD), (press(MODE, M1), HELD, press(MODE, M2), HELD),
                      (press(MODE, M1), ("run", 5, 20)), (pair, ("run", 2, 20), press(), ("run", 2, 20),
                                                          pair, ("run", 2, 20))):
            check(board, comparison, "off", off, settle(steps))
    for slot in (1, 3, 8, 9):
        other = boot(board, records={SLOT_KEY: bytes([slot])})
        check(board, comparison, "slot", other, settle((pair, HELD)))
        check(board, comparison, "slot", other, settle((press(MODE, X), ("run", 5, 20))))

    # On profiles from flash, of each version: every kind of binding, then a
    # layer with no room for another.
    for v in blobs.VERSIONS:
        for blob in (blobs.rich_blob(v, 2), blobs.one_layer(
                v, [blobs.activator(v, i % 22, [(0, blobs.action(v, 0, i % 14))]) for i in range(32)])):
            stored = boot(board, records={blobs.MAPPING_KEY: blobs.mapping_record(blob)})
            for steps in ((pair, HELD), (press(MODE, M1), HELD), (press(MODE, Y), ("run", 5, 20)),
                          (press(MODE, M1), ("run", 5, 20)),
                          (pushed(rx=-9000), ("run", 8, 1), press(MODE, M6), HELD)):
                check(board, comparison, "profile", stored, settle(steps))


# --- Motion ------------------------------------------------------------------------

def motion_steps():
    """The sensor still, tipped, and turned at rates up to its ends."""
    steps = (press(M2), ("run", 3, 1))
    for gyro in ((40, 0, 0), (0, -300, 0), (0, 0, 2000), (32767, -32768, 32767), (-32768,) * 3,
                 (700, 800, -900)):
        steps += (("gyro", gyro), ("run", 5, 1), ("run", 2, 10))
    for accel in ((4096, 0, 0), (0, -4096, 0), (2000, 2000, 3000), (-32768, 32767, -32768)):
        steps += (("accel", accel), ("run", 3, 1))
    return steps + (press(), ("run", 3, 1), press(M2), pushed(x=5000, ry=-4000), ("run", 12, 1))


def check_motion(board, comparison):
    """The sensor through the bias and the mapping into the reports, over the
    cable, Bluetooth and the raw state, with profiles that send it to a stick
    and to the mouse."""
    held = ((0, 17),)  # M2 as a profile numbers it
    profiles = [None, tilt(0, 1, 0, 0, BENT), tilt(1, 2, 1, 3, LINEAR, 1, ((1, 17), (0, 0))),
                mouse(0, 1, BENT) + tilt(to=1), mouse(1), gyro(TO_MOUSE, gates=held),
                gyro(TO_LEFT, gates=held), gyro(TO_RIGHT, LINEAR, 3, held, (3, 1))]
    for link in (CABLE, BLUETOOTH, FLASHPLAY):
        # The raw state sends the motion past the mapping.
        for records in profiles if link != FLASHPLAY else [None]:
            for bias in (None, (0, 0, 0), (250, -120, 30)) if records is None else ((250, -120, 30),):
                stored = {} if bias is None else {GYRO_KEY: gyro_record(bias)}
                if records is not None:
                    stored[blobs.MAPPING_KEY] = blobs.mapping_record(profile(records))
                start = boot(board, link, stored)
                check(board, comparison, "motion", start, motion_steps())
                if link == CABLE:
                    check(board, comparison, "motion", start, dinput(motion_steps()))
    # The bias learned after power-on, and while the controller lies still.
    for bias in (None, (250, -120, 30)):
        start = boot(board, records={} if bias is None else {GYRO_KEY: gyro_record(bias)})
        for rates in ((0, 0, 0), (90, -45, 3), (-700, 20, 20)):
            check(board, comparison, "bias", start,
                  (("gyro", rates), ("run", 450, 10), ("gyro", (1000, 1000, 1000)), ("run", 9, 1),
                   ("host", SAVE), ("run", 5, 1)))


# --- A lost link -----------------------------------------------------------------------

SEARCHING, LINKED = ("pairing", 0x30), ("pairing", 0x31)  # what the board says of Bluetooth
UNPLUGGED, POWERED, PLUGGED = ("cable", (0, 0)), ("cable", (1, 0)), ("cable", (1, 2))


def check_lost_link(board, comparison):
    """Bluetooth lost, and then the cable plugged in or the link back, or
    neither. The outcome is the pass in which the controller goes to sleep and
    the SavedSleep it leaves for the next start, or the state it is in at the
    end, and what is written to flash."""
    slept = []
    board.pair.stub("save_sleep_state", lambda image, state: slept.append(state) or 1, 1)
    # The board is set up for Bluetooth, given the time to pair, and paired.
    start, held, _ = boot(board, BLUETOOTH, steps=(
        UNPLUGGED, ("call", "select_output", 1), ("run", 5, 1000), LINKED, ("run", 50, 1)))

    def case(steps):
        def run(image, storage):
            board.reset()
            board.clock = STARTED
            vars(board).update(held)
            slept.clear()
            passes = 0
            for step in steps:
                count, one = (step[1], (("run", 1, step[2]),)) if step[0] == "run" else (1, (step,))
                for _ in range(count):
                    fault = play(board, image, one)
                    if fault is not None:
                        return fault
                    passes += step[0] == "run"
                    if slept:
                        return "sleep", passes, slept[0], tuple(storage.log)
            return "state", image.call("current_state"), tuple(storage.log)

        text = f"lost-link:{label(steps)}"
        if comparison.takes(text):
            comparison.check(text, *board.pair.run(run, start=start))

    rest = ("run", 700, 1)
    for passes in (1, 100, 400, 490, 510):
        lost = (SEARCHING, ("run", passes, 1))
        case((*lost, PLUGGED, rest))
        case((*lost, POWERED, ("run", 5, 1), PLUGGED, rest))
        case((*lost, LINKED, rest))
        # Lost again: the countdown is a new one.
        case((*lost, LINKED, ("run", 50, 1), SEARCHING, rest))
        case((*lost, PLUGGED, ("run", 50, 1), UNPLUGGED, rest))
    case((SEARCHING, rest))
    case((PLUGGED, rest))
    case((PLUGGED, SEARCHING, rest))
    case((PLUGGED, ("run", 50, 1), SEARCHING, rest))
    case((PLUGGED, ("run", 50, 1), UNPLUGGED, rest))


# --- Everything at once ---------------------------------------------------------------

def check_random(board, comparison):
    """Runs of everything a pass reads, in each way to be connected. Home and
    Menu are left out: their chords put the controller to sleep or restart
    it, and Pair stubs what is on the other side of that."""
    rng = generator("passes")
    buttons = (*STANDARD, *EXTRA, LT, RT, MODE, MODE, MODE)
    starts = [boot(board, link, {blobs.MAPPING_KEY: blobs.mapping_record(blobs.rich_blob(v, 2))})
              for link in (CABLE, BLUETOOTH, FLASHPLAY) for v in (7, 10)]
    for _ in range(runs(100)):
        steps, down, axes = (), set(), list(REST)
        for _ in range(rng.randrange(3, 14)):
            what = rng.randrange(8)
            if what < 4:
                down ^= {rng.choice(buttons)}
                steps += (press(*down),)
            elif what < 6:
                axes[rng.randrange(6)] = rng.randrange(3000, 24000)
                steps += (("axes", tuple(axes)),)
            elif what == 6:
                steps += ((rng.choice(("gyro", "accel")),
                           tuple(rng.randrange(-9000, 9000) for _ in range(3))),)
            else:
                steps += rng.choice(((("rumble", (rng.randrange(256), rng.randrange(256))),),
                                     (("host", request(PROFILE_READ, b"\1\5")),),
                                     (("host", request(DINPUT, bytes([0, rng.randrange(2)]))),),
                                     (("call", "request_calibration"),)))
            steps += (("run", rng.choice((1, 2, 5, 20)), rng.choice((1, 1, 4, 20, 100))),)
        check(board, comparison, "random", rng.choice(starts), settle(steps))


if __name__ == "__main__":
    pair = Pair(now=lambda: board.clock)  # called in a pass, when there is a board
    board = Board(pair)
    comparison = Comparison("Pass")
    for part in (check_travel, check_ranges, check_remap, check_motion, check_lost_link, check_random):
        part(board, comparison)
    comparison.finish()
