"""The motion mappings of a profile through both images: the tilt that moves a
stick, the stick that moves the mouse, the axes a layer keeps from the host,
and the gyro's curve, which moves a stick or the mouse.

The boundary is that of test_diff_profiles.py: an XMUL blob through
engine_load() and a run of inputs through engine_step(). Its blobs hold one
tilt record and its inputs no accelerometer, so this suite builds the records
at the end of a blob, the motion records of version 10 and the gyro record
that every version from 6 on may carry, with every field at and past its
limits, and feeds them the accelerometer, the gyro, both sticks and the keys
that switch a mapping on.

mapping/tilt.c keeps its state in RAM that each image lays out in its own
way, so nothing of it is read: what it carries from frame to frame, a latched
key and the rest of a pixel, shows in the frames that follow.
"""
import struct

from harness import Comparison, Fault, Pair, generator, runs
from test_diff_profiles import (BLOB, BLOB_ROOM, BUTTON, CURVE_LEFT_STICK, END_MAPPING, INPUT,
                                INPUT_FORMAT, KEY_COUNT, LEGACY_GYRO, ON_HOLD, ON_PRESS, RESULT,
                                RESULT_PADDING, RESULT_SIZE, LAYER, SHIFT, TILT_TO_STICK, action,
                                activator, digest, header, layer, record, stick, trigger)

STICK_TO_MOUSE, LAYER_MASK = 34, 35
NO_GATE = 0xff
TO_NOTHING, TO_LEFT, TO_RIGHT, TO_MOUSE = range(4)  # what the gyro's curve drives

LINEAR = bytes([0, 0, 255, 255, 0, 0, 0, 0, 0])
BENT = bytes([2, 0, 255, 255, 2, 80, 100, 200, 160])
# Curves as these records store them: start, end, count, two points. The
# first are good, the rest are refused.
CURVES = [
    LINEAR, BENT,
    bytes([0, 255, 255, 0, 0, 0, 0, 0, 0]),  # falls
    bytes([0, 40, 255, 255, 1, 128, 0, 9, 9]),  # starts above zero
    bytes([100, 10, 101, 250, 0, 0, 0, 0, 0]),  # one step wide
    bytes([10, 0, 200, 200, 2, 10, 50, 200, 60]),  # points on both ends
    bytes([10, 0, 200, 200, 2, 90, 255, 90, 0]),  # two points on one x
    bytes([254, 0, 255, 255, 0, 0, 0, 0, 0]),
    bytes([0, 0, 0, 255, 0, 0, 0, 0, 0]), bytes([9, 0, 8, 255, 0, 0, 0, 0, 0]),
    bytes([0, 0, 255, 255, 3, 80, 100, 200, 160]), bytes([20, 0, 255, 255, 1, 19, 100, 0, 0]),
    bytes([0, 0, 200, 255, 1, 201, 100, 0, 0]), bytes([0, 0, 255, 255, 2, 90, 100, 89, 160]),
]


def tilt(axis_x=0, axis_y=1, to=0, invert=0, curve=LINEAR, count=NO_GATE, keys=((0, 0), (0, 0))):
    return record(TILT_TO_STICK, bytes([axis_x, axis_y, to, invert]) + curve
                  + bytes([count, *keys[0], *keys[1]]))


def mouse(from_stick=0, exclusive=0, curve=LINEAR):
    return record(STICK_TO_MOUSE, bytes([from_stick, exclusive]) + curve)


def mask(ident, known, suppressed):
    return record(LAYER_MASK, [ident, known, suppressed])


def gyro(target=TO_MOUSE, curve=BENT, invert=0, gates=((0, 0),), axes=(1, 2), margin=32, size=24):
    """The gyro record: the curve in eleven bytes, the inversion, the target,
    four gates of a mode and a key, the two axes and the mouse's margin."""
    gates = list(gates) + [(0, 255)] * (4 - len(gates))
    data = curve + b"\0\0" + bytes([invert, target]) + bytes(b for gate in gates for b in gate)
    return record(LEGACY_GYRO, (data + bytes([*axes, margin]))[:size])


def blob(records, version=10, layers=1, zones=False):
    """A profile with a button that is a button, a key that switches to the
    next layer and one that shifts to it, and with zones if asked."""
    v = version
    body = b""
    for i in range(layers):
        keys = [activator(v, 0, [(ON_HOLD, action(v, BUTTON, 1))])]
        if layers > 1:
            keys += [activator(v, 16, [(ON_HOLD, action(v, SHIFT, (i + 1) % layers))]),
                     activator(v, 17, [(ON_PRESS, action(v, LAYER, (i + 1) % layers))])]
        sections = None
        if zones:
            pulls = trigger(v, [(100, 255, action(v, BUTTON, 4 + i))])
            pushes = stick(v, [(10, 200, 0, action(v, BUTTON, 6 + i))])
            sections = pulls * 2 + pushes * 2
        body += layer(v, i, keys, zones=sections)
    return header(v, layers) + body + records + record(END_MAPPING, [])


# --- Inputs -----------------------------------------------------------------

def sample(buttons=0, sticks=(0, 0, 0, 0), lt=0, rt=0, gyro=(0, 0, 0), accel=(0, 0, 0), ms=10):
    """One input of the engine and the milliseconds it stands for."""
    return struct.pack(INPUT_FORMAT, *sticks, buttons, lt, rt, *gyro, *accel, 0, 0, 0, 0), ms


INT16 = (-32768, -32767, -1, 0, 1, 32766, 32767)
G = 4096  # what the accelerometer reads for one g


def accel_run():
    """Each axis of the accelerometer alone from end to end, all three with
    the sticks at their ends, then level."""
    values = sorted({s * v for v in (0, 1, 2, 7, 8, 9, 15, 16, 17, 32, 100, 1000, 2047, 2048,
                                     G - 1, G, G + 1, 20000, 32767) for s in (1, -1)} | {-32768})
    run = []
    for axis in range(3):
        run += [sample(accel=tuple(v if i == axis else 0 for i in range(3))) for v in values]
    for value in (32767, -32768, 20000, -5000):
        for tipped in (G, -G, 1500):
            run.append(sample(sticks=(value,) * 4, accel=(tipped, tipped, -tipped)))
    return run + [sample(accel=(0, 0, G)), sample()]


def gate_run(keys):
    """Every key given alone twice and all of them together, while the
    controller is tipped; the triggers count as keys 22 and 23."""
    tipped = dict(accel=(2000, -3000, 1000), gyro=(500, -700, 900))

    def press(down):
        return sample(sum(1 << k for k in down if k < 22), lt=1023 * (22 in down),
                      rt=1023 * (23 in down), **tipped)

    run = [press(())]
    for down in [(key,) for key in keys for _ in range(2)] + [tuple(keys)] * 2:
        run += [press(down)] * 2 + [press(())] * 2
    return run


def mouse_run():
    """Both sticks around their circles, still, and barely off the center,
    in frames of several lengths; the rest of a pixel goes from one frame to
    the next until the stick comes back to the dead zone."""
    run = []
    for ms in (1, 4, 10, 200):
        for at in ((32767, 0), (-32768, -32768), (0, 32767), (300, -100), (1, 0), (12000, 9000),
                   (12000, 9000), (12000, 9000), (0, 0), (-12000, -1)):
            run += [sample(sticks=(*at, -at[1] - 1, at[0]), ms=ms)] * 2
    for value in INT16:
        run.append(sample(sticks=(value,) * 4, ms=1))
    return run + [sample(sticks=(32767, 32767, 32767, 32767), ms=65535), sample(ms=65535)]


def gyro_run():
    """The gyro's rates from a crawl to the ends of an int16, back and
    forth, with the first key held, then let go."""
    run = []
    for value in (1, 5, 40, 41, 300, 2000, 9000, 32767, -32768):
        run += [sample(1, gyro=(value, -value - 1, value // 2))] * 4
        run += [sample(1, gyro=(-value - 1, value // 3, value))] * 4
    run += [sample(1)] * 60  # the window of the mouse filter creeps back
    run += [sample(0, gyro=(5000, 5000, 5000)), sample(1, gyro=(100, 100, 100))]
    return run + [sample(1, sticks=(32767, -32768, 20000, -20000), gyro=(9000, 9000, 9000)), sample()]


def layer_run():
    """The sticks, the triggers and the gyro all off rest, in each layer:
    shifted to while key 16 is held, switched to by key 17."""
    push = dict(sticks=(20000, -15000, -10000, 32767), lt=900, rt=400, gyro=(900, -400, 200),
                accel=(1000, 2000, 3000))
    run = []
    for keys in (0, 1, 1 << 16, 1 << 16 | 1, 0, 1 << 17, 0, 1 << 17, 1, 1 << 17, 0):
        run += [sample(keys, **push)] * 3
    return run + [sample(), sample(1)]


def random_run(rng):
    run = []
    keys, sticks, rates, accel, pulls = 0, [0] * 4, [0] * 3, [0] * 3, [0, 0]

    def move(values, limit):
        at = rng.randrange(len(values))
        values[at] = rng.choice((0, limit, rng.randrange(limit + 1)))
        if limit > 1023 and rng.randrange(2):
            values[at] = -values[at] - rng.randrange(2)

    for _ in range(rng.randrange(4, 24)):
        what = rng.randrange(6)
        if what == 0:
            keys ^= 1 << rng.choice((0, 1, 16, 17, 18))
        elif what == 5:
            move(pulls, 1023)
        else:
            move((sticks, rates, accel, sticks)[what - 1], 32767)
        run.append(sample(keys, sticks, *pulls, rates, accel, rng.choice((1, 1, 4, 10, 33, 200))))
    return run


# --- Cases ------------------------------------------------------------------

def load(data, run):
    """engine_init(), engine_load() on the blob, then the run."""
    def case(image, storage):
        image.call("engine_init")
        image.write(BLOB, bytes(BLOB_ROOM))
        image.write(BLOB, data)
        status = image.call("engine_load", BLOB, len(data))
        frames = bytearray()
        for given, ms in run:
            image.write(INPUT, given)
            image.write(RESULT, bytes(RESULT_SIZE))
            result = image.call("engine_step", INPUT, RESULT, ms)
            if isinstance(result, Fault):
                return status, result
            frame = bytearray(image.read(RESULT, RESULT_SIZE))
            for at in RESULT_PADDING:
                frame[at] = 0
            frames += bytes([result]) + frame
        return status, digest(frames)
    return case


def check(pair, comparison, data, name, run):
    """name says which of the runs above it is; a random one is given whole."""
    comparison.check(f"tilt:{data.hex()}:{name}", *pair.run(load(data, run)))


def check_tilt(pair, comparison):
    """Each pair of axes, stick and inversion, then each curve, then each
    field past its limit."""
    run = accel_run()
    for axis_x in range(3):
        for axis_y in range(3):
            for to in range(2):
                for invert in range(4):
                    check(pair, comparison, blob(tilt(axis_x, axis_y, to, invert, BENT)), "accel", run)
    for curve in CURVES:
        check(pair, comparison, blob(tilt(curve=curve)), "accel", run)
    for wrong in (dict(axis_x=3), dict(axis_y=3), dict(to=2), dict(invert=4), dict(axis_x=255),
                  dict(to=255)):
        check(pair, comparison, blob(tilt(**wrong)), "accel", run)
    # A stick's own curve comes before the tilt is added.
    curved = record(CURVE_LEFT_STICK, [0, 0, 255, 255, 1, 80, 90, 0, 0, 0, 0, 7])
    check(pair, comparison, blob(curved + tilt()), "accel", run)


def check_gates(pair, comparison):
    """No gate, a gate without keys, which never opens, and one or two keys
    that hold it open or toggle it."""
    for count in (0, 1, 2, 3, 254, NO_GATE):
        for modes in ((0, 0), (0, 1), (1, 0), (1, 1), (2, 0), (0, 2)):
            for keys in ((0, 1), (18, 18), (22, 23), (21, 24), (24, 0), (255, 255)):
                data = blob(tilt(count=count, keys=tuple(zip(modes, keys))))
                name = "gate " + " ".join(map(str, keys))
                check(pair, comparison, data, name, gate_run([k for k in keys if k < KEY_COUNT]))


def check_mouse(pair, comparison):
    run = mouse_run()
    for from_stick in range(3):
        for exclusive in range(3):
            for curve in (LINEAR, BENT):
                check(pair, comparison, blob(mouse(from_stick, exclusive, curve)), "mouse", run)
    for curve in CURVES:
        check(pair, comparison, blob(mouse(curve=curve)), "mouse", run)
        check(pair, comparison, blob(mouse(1, 1, curve) + tilt(to=1)), "mouse", run)


def check_gyro(pair, comparison):
    """The gyro's curve in each version that has it: every target, axis,
    inversion and size, margins, curves and gates."""
    run = gyro_run()
    for v in range(5, 11):
        for target in (TO_NOTHING, TO_LEFT, TO_RIGHT, TO_MOUSE, 4, 255):
            for invert in range(4):
                check(pair, comparison, blob(gyro(target, invert=invert), v), "gyro", run)
        for size in (15, 21, 23, 24, 14, 22):
            check(pair, comparison, blob(gyro(size=size), v), "gyro", run)
    for axes in [(x, y) for x in range(5) for y in range(5)] + [(255, 1)]:
        for target in (TO_LEFT, TO_MOUSE):
            check(pair, comparison, blob(gyro(target, axes=axes)), "gyro", run)
    for margin in (0, 1, 2, 3, 4, 47, 48, 128, 255):
        for curve in (LINEAR, BENT):
            check(pair, comparison, blob(gyro(margin=margin, curve=curve)), "gyro", run)
    for curve in CURVES:
        for target in (TO_RIGHT, TO_MOUSE):
            check(pair, comparison, blob(gyro(target, curve)), "gyro", run)
            check(pair, comparison, blob(gyro(target, curve), 9), "gyro", run)
    for gates in ((), ((1, 0),), ((0, 1), (1, 18)), ((1, 22), (1, 23), (0, 0), (0, 1)), ((2, 0),),
                  ((0, 24),), ((1, 24),), ((1, 0), (1, 0), (1, 0), (1, 0))):
        keys = sorted({key for _, key in gates if key < KEY_COUNT})
        name = "gate " + " ".join(map(str, keys))
        for target in (TO_LEFT, TO_MOUSE):
            check(pair, comparison, blob(gyro(target, gates=gates)), name, gate_run(keys))


def check_masks(pair, comparison):
    """The axes each layer keeps from the host: only where the layer has
    zones on them, and a stick kept back still gets the gyro."""
    run = layer_run()
    for zones in (False, True):
        for suppressed in range(16):
            for extra in (b"", gyro(TO_LEFT, gates=((0, 0),)), gyro(TO_RIGHT), tilt(),
                          mouse(0, 1), mouse(1, 1)):
                data = blob(mask(0, 15, suppressed) + mask(1, suppressed, suppressed) + extra,
                            layers=3, zones=zones)
                check(pair, comparison, data, "layer", run)
    for records in (mask(0, 0, 0), mask(0, 16, 0), mask(0, 15, 16), mask(0, 1, 2), mask(0, 0, 1),
                    mask(1, 15, 15), mask(2, 15, 15), mask(4, 15, 15), mask(255, 15, 15),
                    mask(0, 15, 1) * 2, mask(0, 15, 1) + mask(1, 15, 2)):
        for layers in (1, 2, 4):
            check(pair, comparison, blob(records, layers=layers, zones=True), "layer", run)


def check_records(pair, comparison):
    """Records of the wrong length, given twice, in another order, unknown,
    cut short, or without the end, which refuse the whole blob or not."""
    run = accel_run()[::5] + mouse_run()[::3] + gyro_run()[::6]
    good = {"tilt": tilt(), "mouse": mouse(), "mask": mask(0, 1, 1), "gyro": gyro(TO_LEFT)}
    for name, one in good.items():
        for size in range(len(one) + 3):
            data = (one[2:] + b"\0\0\0")[:size]
            check(pair, comparison, blob(record(one[0], data)), "mixed", run)
        check(pair, comparison, blob(one * 2), "mixed", run)
        for other in good.values():
            check(pair, comparison, blob(one + record(77, [1, 2, 3]) + other), "mixed", run)
        whole = blob(one)
        for cut in range(1, len(one) + 4):
            check(pair, comparison, whole[:-cut], "mixed", run)
        check(pair, comparison, whole + b"\0", "mixed", run)
        check(pair, comparison, whole[:-2] + record(END_MAPPING, [0]), "mixed", run)
        check(pair, comparison, whole + one, "mixed", run)
        for v in range(5, 10):  # the motion records are not read before version 10
            check(pair, comparison, blob(one, v), "mixed", run)


def check_random(pair, comparison):
    rng = generator("tilt")

    def curve():
        xs = sorted(rng.sample(range(256), 4))
        return bytes([xs[0], rng.randrange(256), xs[3], rng.randrange(256), rng.randrange(3),
                      xs[1], rng.randrange(256), xs[2], rng.randrange(256)])

    def key():
        return rng.randrange(2), rng.choice((0, 1, 18, 22, 23))

    for _ in range(runs(400)):
        records = b""
        if rng.randrange(4):
            records += tilt(rng.randrange(3), rng.randrange(3), rng.randrange(2), rng.randrange(4),
                            curve(), rng.choice((NO_GATE, 1, 2)), (key(), key()))
        if rng.randrange(2):
            records += mouse(rng.randrange(2), rng.randrange(2), curve())
        if rng.randrange(2):
            records += gyro(rng.randrange(4), curve(), rng.randrange(4), (key(), key()),
                            (rng.randrange(4), rng.randrange(4)), rng.randrange(256))
        if rng.randrange(2):
            known = rng.randrange(16)
            records += mask(rng.randrange(2), known, known & rng.randrange(16))
        run = random_run(rng)
        name = "random " + ",".join(f"{ms}/{given.hex()}" for given, ms in run)
        check(pair, comparison, blob(records, layers=2, zones=rng.randrange(2)), name, run)


if __name__ == "__main__":
    pair = Pair()
    comparison = Comparison("Tilt")
    for part in (check_tilt, check_gates, check_mouse, check_gyro, check_masks, check_records,
                 check_random):
        part(pair, comparison)
    comparison.finish()
