"""Profiles through both images: XMUL blobs loaded by the engine, and mapping
records sent by the host.

load_mapping(), check_config() and convert_mapping() take other arguments in
this image than in the factory one, so they are compared through their
callers:

- engine_load(data, size) takes the blob and answers with the same status
  codes in both. What it loaded shows in what engine_step() makes of a fixed
  run of inputs afterwards. MappingInput and FrameResult (MappingResult in the
  reference) have the same fields in the same order in both images; only the
  two padding bytes of the result are left out.
- A mapping record comes from flash, where cache_load() finds it at boot,
  or from the host, which sends it with PROFILE_WRITE (0xa4) through
  dispatch_command(). The cache checks it and upgrades an old one, the
  engine loads it from the queue, and the cache writes it to flash. The
  replies, the trace, the digest PROFILE_READ (0xa3) gives, what goes to
  flash and the frames the loaded mapping makes are compared.

What differs from the factory image waits in PENDING for wave 3.
"""
import struct
import zlib
from binascii import crc_hqx

from harness import SRAM, Comparison, Fault, Pair, exchange, generator, request, runs

# Where a blob lies while the engine uses it: above both images' RAM and the
# request buffers, below the stack. The engine keeps pointers into it.
BLOB = SRAM + 0x12000
BLOB_ROOM = 0x1000
INPUT = SRAM + 0x11000
RESULT = INPUT + 0x40

# MappingInput: sticks[4], buttons, lt, rt, gyro[3], accel[3], left, right,
# local_left, local_right.
INPUT_FORMAT = "<4hIHH3h3h4B"
# FrameResult: sticks, buttons, lt, rt (14 bytes), then the held outputs:
# keyboard 12, mouse 11, media 1, analog 14 with a padding byte at 7,
# feedback 4, nine flags and a padding byte. 66 bytes in all.
RESULT_SIZE = 66
RESULT_PADDING = (14 + 24 + 7, 65)

KEY_COUNT = 24
DIGITAL_KEYS = 22
GAMEPAD_KEYS = 14
STEP_MS = 10

# The actions of format.h / action.h.
BUTTON, KEY, MOUSE, MEDIA, TURBO = 0, 1, 2, 3, 10
SHIFT, LAYER, MACRO = 20, 21, 30
MOVE, SCROLL, LEFT_STICK, RIGHT_STICK, LEFT_TRIGGER, RIGHT_TRIGGER, MOTION = range(40, 47)
ACTIONS = (BUTTON, KEY, MOUSE, MEDIA, TURBO, SHIFT, LAYER, MACRO, MOVE, SCROLL, LEFT_STICK,
           RIGHT_STICK, LEFT_TRIGGER, RIGHT_TRIGGER, MOTION)
ON_HOLD, ON_TAP, ON_LONG_PRESS, ON_DOUBLE_PRESS, ON_PRESS, ON_RELEASE, ON_TOGGLE = range(7)

# Records after the layers.
LEGACY_GYRO, TILT_TO_STICK, END_MAPPING = 5, 33, 255
CURVE_LEFT_STICK, CURVE_RT = 1, 4

MAPPING_KIND = 5  # CURRENT_MAPPING
MAPPING_KEY = "dev_map_0"  # the record of slot 0


# --- Blobs ------------------------------------------------------------------

def action(version, kind, a=0, b=0, c=0):
    """An action as wide as the version stores it: three bytes before
    version 8, four from it."""
    data = bytes([kind, a & 255, b & 255])
    return data + bytes([c & 255]) if version >= 8 else data


def activator(version, source, bindings):
    """A key and its bindings, each (event, action bytes)."""
    body = b"".join(bytes([when]) + act for when, act in bindings)
    return bytes([source, len(bindings), 0, 0]) + body


def macro(version, ident, steps, mode=0, interval=0):
    """A macro and its steps, each (event, action bytes, time)."""
    body = b"".join(bytes([event]) + act + struct.pack("<H", time) for event, act, time in steps)
    return struct.pack("<BBHBB", ident, mode, interval, len(steps), 0) + body


def trigger(version, zones=None, enabled=1, count=None):
    """A trigger section: off, or on with zones of (low, high, action)."""
    if not enabled:
        return b"\0"
    zones = zones or []
    body = b"".join(bytes([low, high]) + act for low, high, act in zones)
    return bytes([enabled, len(zones) if count is None else count]) + body


def stick(version, zones=None, enabled=1, mode=0, count=None):
    """A stick section: off, or on with room for eight zones of
    (low, high, sector, action); the first len(zones) are given."""
    if not enabled:
        return b"\0"
    zones = list(zones or [])
    filler = (0, 0, 0, action(version, BUTTON))
    body = b"".join(bytes([low, high, sector]) + act
                    for low, high, sector, act in zones + [filler] * (8 - len(zones)))
    return bytes([enabled, mode, len(zones) if count is None else count]) + body


def layer(version, ident, activators=(), macros=(), zones=None):
    """A layer header, then its records, and from version 7 its zones: none
    enabled unless given."""
    data = struct.pack("<BBHHBB", ident, 0, len(activators), len(macros), 0, 0)
    data += b"".join(activators) + b"".join(macros)
    if version >= 7:
        data += bytes(4) if zones is None else zones
    return data


def header(version, layers, high=0, slots=1):
    """The global header and the first slot. high goes in the three bytes
    above the version byte."""
    return (b"XMUL" + struct.pack("<I", version | high << 8) + bytes([slots, 0, 0, 0]) +
            struct.pack("<HH", 300, 400) + bytes(8) + bytes([layers, 0, 0, 0]))


def record(tag, payload):
    return bytes([tag, len(payload)]) + bytes(payload)


def tilt():
    """A TILT_TO_STICK record: X and Y to the left stick through a curve,
    held by the left trigger."""
    curve = [2, 0, 255, 255, 2, 80, 100, 200, 160]
    return record(TILT_TO_STICK, [0, 1, 0, 0] + curve + [1, 0, 22, 0, 255])


def legacy_gyro(size=24, target=1, invert=0, axes=(1, 2), keys=((0, 22),)):
    """The gyro record of the versions before 10, in one of its four sizes."""
    gates = list(keys) + [(0, 255)] * (4 - len(keys))
    data = [2, 0, 255, 255, 2, 80, 100, 200, 160, 71, 72, invert, target]
    data += [c for gate in gates for c in gate] + list(axes) + [32]
    return record(LEGACY_GYRO, data[:size])


def tail(version, gyro=None):
    """What follows the layers: some curves from version 6, the motion
    mappings from version 10, and the end."""
    data = b""
    if version >= 6:
        data += record(CURVE_LEFT_STICK, [0, 0, 255, 255, 1, 80, 90, 0, 0, 0, 0, 4])
        data += record(CURVE_RT, [0, 0, 255, 255, 1, 100, 40, 0, 0])
        data += record(77, [1, 2, 3])
    if gyro is not None:
        data += gyro
    if version >= 10:
        data += tilt()
    return data + record(END_MAPPING, [])


def rich_layer(version, ident, layers):
    """A layer that uses every kind of action the engine knows."""
    v = version
    keys = [
        activator(v, 0, [(ON_HOLD, action(v, BUTTON, 1))]),
        activator(v, 1, [(ON_TAP, action(v, KEY, 4, 2)), (ON_LONG_PRESS, action(v, MOUSE, 1))]),
        activator(v, 2, [(ON_DOUBLE_PRESS, action(v, MEDIA, 5))]),
        activator(v, 3, [(ON_HOLD, action(v, TURBO, 3, 50))]),
        activator(v, 4, [(ON_PRESS, action(v, MACRO, 1))]),
        activator(v, 5, [(ON_TOGGLE, action(v, LEFT_STICK, 127, 0))]),
        activator(v, 6, [(ON_RELEASE, action(v, RIGHT_STICK, 0, 0x81))]),
        activator(v, 7, [(ON_HOLD, action(v, MOVE, 10, 246)), (ON_HOLD, action(v, SCROLL, 1))]),
        activator(v, 10, [(ON_HOLD, action(v, LEFT_TRIGGER, 255)),
                          (ON_HOLD, action(v, RIGHT_TRIGGER, 128))]),
        activator(v, 11, [(ON_HOLD, action(v, MOTION, 1))]),
        activator(v, 22, [(ON_HOLD, action(v, BUTTON, 13))]),
    ]
    if layers > 1:
        keys.append(activator(v, 16, [(ON_HOLD, action(v, SHIFT, (ident + 1) % layers))]))
        keys.append(activator(v, 17, [(ON_PRESS, action(v, LAYER, (ident + 1) % layers))]))
    macros = [macro(v, 1, [(1, action(v, BUTTON, 2), 0), (0, action(v, BUTTON, 2), 30),
                           (1, action(v, KEY, 5), 40), (0, action(v, KEY, 5), 60)], interval=10)]
    zones = (trigger(v, [(0, 100, action(v, BUTTON, 4)), (100, 255, action(v, KEY, 6))]) +
             trigger(v, enabled=0) +
             stick(v, [(10, 200, i, action(v, BUTTON, i)) for i in range(4)], mode=1) +
             stick(v, enabled=0))
    return layer(v, ident, keys, macros, zones)


def rich_blob(version, layers=2, high=0, gyro=None):
    body = b"".join(rich_layer(version, i, layers) for i in range(layers))
    return header(version, layers, high) + body + tail(version, gyro)


def simple_blob(version, layers=1, high=0):
    """One button swapped in each layer, nothing else."""
    body = b"".join(layer(version, i, [activator(version, i, [(ON_HOLD, action(version, BUTTON, i + 1))])])
                    for i in range(layers))
    return header(version, layers, high) + body + tail(version)


VERSIONS = range(5, 11)


# --- Divergences waiting for wave 3 -----------------------------------------
#
# What this file finds that differs from the factory image, by kind. Each
# case passes only while both images give exactly the answers below. Wave 3
# fixes the code, which removes the cases, or moves them to divergences.md.

PENDING_KINDS = {
    "A": ("A key past the last one refuses an old blob",
          "Pending a decision in wave 3. A version 5 to 9 layer has an activator for a key at or "
          "past KEY_COUNT (24). The factory loader steps over that activator, which it cannot index, "
          "and loads the rest. This image refuses the whole blob (layer_fits() in validate.c, since "
          "72b9150) and the engine keeps the mapping it had. The host sees the upload committed and "
          "written to flash either way; then this image traces mbx Mp RlFail load. The factory "
          "answer reads no byte outside the blob and looks right."),
    "AB": ("A key past the last one and six bindings refuse an old blob",
           "Pending a decision in wave 3. Both A and B in one blob."),
    "B": ("More than five bindings refuse an old blob",
          "Pending a decision in wave 3. A version 5 to 9 activator has more than five bindings. "
          "The factory loader keeps five, then marks the events of all of them, reading the bindings "
          "past the five it holds from the activators after it. This image refuses the blob "
          "(layer_fits(), since 72b9150). The refusal looks right: the factory answer depends on "
          "memory the blob did not fill."),
    "C": ("More than 32 activators refuse an old blob",
          "Pending a decision in wave 3. A version 5 to 9 layer has more than 32 activators. The "
          "factory loader measures all of them, expands 32, and then reads the macros and the zones "
          "from where the 33rd activator starts. This image refuses the blob (since eb934dc). The "
          "refusal looks right: the factory reads activators as macros."),
    "D": ("More than 16 macros refuse an old blob",
          "Pending a decision in wave 3. A version 5 to 9 layer has more than 16 macros. The factory "
          "loader expands 16 and reads the zones from inside the 17th. This image refuses the blob "
          "(since eb934dc). The refusal looks right."),
    "E": ("A refused blob leaves the factory engine half loaded",
          "Pending a decision in wave 3. A version 5 to 9 macro has more than 32 steps. Both images "
          "refuse the blob, but the factory loader has already replaced the configuration and "
          "expanded the activators of the layer when it finds the macro, and runs with that "
          "afterwards. This image refuses it before anything changes and keeps the mapping it had, "
          "which looks right."),
    "F": ("High version bytes make the factory drop the zones",
          "Pending a decision in wave 3. A blob whose version byte is 5 or 6 with a byte above it "
          "set, laid out as version 10. check_config() reads the low byte and accepts it, and both "
          "loaders measure the layers by all four bytes, as version 10. The factory then expands the "
          "layer with has_zones(uint8_t), which sees 5 or 6, and leaves the zones out; this image "
          "reads them. Only engine_load() sees such a blob: convert_mapping() refuses a record with "
          "these bytes set in both images, so neither flash nor the host can load one."),
}

PENDING_CASES = {
    "A": (
        ('flash:v5 source 24',
         '(0 (32 5aa5a3010005003a00dc098855000000000000000000000000000000000000a521) () 2fbbdafa ())',
         '(0 (32 5aa5a3010005003a00dc098855000000000000000000000000000000000000a521) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v6 source 24',
         '(0 (32 5aa5a3010005005800701649c10000000000000000000000000000000000009121) () 41839869 ())',
         '(0 (32 5aa5a3010005005800701649c10000000000000000000000000000000000009121) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v7 source 24',
         '(0 (32 5aa5a3010005005c003f58ccfc0000000000000000000000000000000000006421) () 41839869 ())',
         '(0 (32 5aa5a3010005005c003f58ccfc0000000000000000000000000000000000006421) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v8 source 24',
         '(0 (32 5aa5a3010005005e008bd8a8740000000000000000000000000000000000008621) () 41839869 ())',
         '(0 (32 5aa5a3010005005e008bd8a8740000000000000000000000000000000000008621) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v9 source 24',
         '(0 (32 5aa5a3010005005e0023236de40000000000000000000000000000000000009e21) () 41839869 ())',
         '(0 (32 5aa5a3010005005e0023236de40000000000000000000000000000000000009e21) (mbx Mp RlFail load) 2954067c ())'),
        ('load:v5 rich 1, 56=b6',
         '(0 9114e706)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 136=ff',
         '(0 d4a05267)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 155=9f, 210=4f, 213=7f',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 190=ff',
         '(0 dd9c4599)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 226=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 250=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 262=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 274=77',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 274=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 298=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 64=ff',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v5 rich 2, 88=ff',
         '(0 ac2e0b96)',
         '(5 2954067c)'),
        ('load:v5 rich 4, 22=02, 78=57, 352=f9',
         '(0 acaa28ba)',
         '(5 2954067c)'),
        ('load:v5 source 24',
         '(0 0c175c60)',
         '(5 49827b0d)'),
        ('load:v5 source 25',
         '(0 0c175c60)',
         '(5 49827b0d)'),
        ('load:v5 source 255',
         '(0 0c175c60)',
         '(5 49827b0d)'),
        ('load:v5 source 31',
         '(0 0c175c60)',
         '(5 49827b0d)'),
        ('load:v5 source 32',
         '(0 0c175c60)',
         '(5 49827b0d)'),
        ('load:v6 rich 2, 39=83, 128=d7',
         '(0 e8e6a218)',
         '(5 2954067c)'),
        ('load:v6 rich 3, 120=df',
         '(0 1e711c4c)',
         '(5 2954067c)'),
        ('load:v6 rich 4, 120=b8, 568=f0',
         '(0 1e711c4c)',
         '(5 2954067c)'),
        ('load:v6 source 24',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v6 source 25',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v6 source 255',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v6 source 31',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v6 source 32',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v7 rich 2, 136=ff',
         '(0 2ec8619e)',
         '(5 2954067c)'),
        ('load:v7 rich 2, 283=ff',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 rich 2, 307=ff',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 rich 2, 355=ff',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 rich 2, 64=ff',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 rich 2, 88=ff',
         '(0 5646386f)',
         '(5 2954067c)'),
        ('load:v7 rich 3, 574=75',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 rich 4, 526=5f, 841=84',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v7 source 24',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v7 source 25',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v7 source 255',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v7 source 31',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v7 source 32',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v8 rich 2, 118=ff',
         '(0 02154403)',
         '(5 2954067c)'),
        ('load:v8 rich 2, 367=ff',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v8 rich 3, 344=ca, 440=7d',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v8 source 24',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v8 source 25',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v8 source 255',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v8 source 31',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v8 source 32',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v9 rich 1, 118=43, 151=67',
         '(0 44bd0267)',
         '(5 2954067c)'),
        ('load:v9 rich 2, 104=77',
         '(0 b58ad4ca)',
         '(5 2954067c)'),
        ('load:v9 rich 2, 381=a5',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v9 rich 3, 249=68, 648=3a, 797=20',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v9 rich 3, 344=ae, 493=40',
         '(0 7cb6d372)',
         '(5 2954067c)'),
        ('load:v9 source 24',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v9 source 25',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v9 source 255',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v9 source 31',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('load:v9 source 32',
         '(0 c8ae44ef)',
         '(5 49827b0d)'),
        ('upload:v5 source 24',
         '(((32 5aa5a4000005003a00dc098855000000000000000000000000000000000000a521) 598cd3d5 (32 5aa5a4020005003a00dc098855000000000000000000000000000000000000a721)) (32 5aa5a3010005003a00dc098855000000000000000000000000000000000000a521) (mbx U A4full r%u len=%u) 2fbbdafa (set dev_map_0 58 558809dc))',
         '(((32 5aa5a4000005003a00dc098855000000000000000000000000000000000000a521) 598cd3d5 (32 5aa5a4020005003a00dc098855000000000000000000000000000000000000a721)) (32 5aa5a3010005003a00dc098855000000000000000000000000000000000000a521) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 58 558809dc))'),
        ('upload:v6 source 24',
         '(((32 5aa5a4000005005800701649c10000000000000000000000000000000000009121) 00d7d222 (32 5aa5a4020005005800701649c10000000000000000000000000000000000009321)) (32 5aa5a3010005005800701649c10000000000000000000000000000000000009121) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 88 c1491670))',
         '(((32 5aa5a4000005005800701649c10000000000000000000000000000000000009121) 00d7d222 (32 5aa5a4020005005800701649c10000000000000000000000000000000000009321)) (32 5aa5a3010005005800701649c10000000000000000000000000000000000009121) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 88 c1491670))'),
        ('upload:v7 source 24',
         '(((32 5aa5a4000005005c003f58ccfc0000000000000000000000000000000000006421) 4e2f81f8 (32 5aa5a4020005005c003f58ccfc0000000000000000000000000000000000006621)) (32 5aa5a3010005005c003f58ccfc0000000000000000000000000000000000006421) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 92 fccc583f))',
         '(((32 5aa5a4000005005c003f58ccfc0000000000000000000000000000000000006421) 4e2f81f8 (32 5aa5a4020005005c003f58ccfc0000000000000000000000000000000000006621)) (32 5aa5a3010005005c003f58ccfc0000000000000000000000000000000000006421) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 92 fccc583f))'),
        ('upload:v8 source 24',
         '(((32 5aa5a4000005005e008bd8a8740000000000000000000000000000000000008621) 24b4cf05 (32 5aa5a4020005005e008bd8a8740000000000000000000000000000000000008821)) (32 5aa5a3010005005e008bd8a8740000000000000000000000000000000000008621) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 94 74a8d88b))',
         '(((32 5aa5a4000005005e008bd8a8740000000000000000000000000000000000008621) 24b4cf05 (32 5aa5a4020005005e008bd8a8740000000000000000000000000000000000008821)) (32 5aa5a3010005005e008bd8a8740000000000000000000000000000000000008621) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 94 74a8d88b))'),
        ('upload:v9 source 24',
         '(((32 5aa5a4000005005e0023236de40000000000000000000000000000000000009e21) 24b4cf05 (32 5aa5a4020005005e0023236de4000000000000000000000000000000000000a021)) (32 5aa5a3010005005e0023236de40000000000000000000000000000000000009e21) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 94 e46d2323))',
         '(((32 5aa5a4000005005e0023236de40000000000000000000000000000000000009e21) 24b4cf05 (32 5aa5a4020005005e0023236de4000000000000000000000000000000000000a021)) (32 5aa5a3010005005e0023236de40000000000000000000000000000000000009e21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 94 e46d2323))'),
    ),
    "AB": (
        ('load:v8 rich 2, 327=00',
         '(0 9af379f8)',
         '(5 2954067c)'),
        ('load:v8 rich 2, 368=03',
         '(0 3c0e2907)',
         '(5 2954067c)'),
    ),
    "B": (
        ('flash:v5 6 bindings',
         '(0 (32 5aa5a30100050046002a29b4bb000000000000000000000000000000000000b121) () 569ec3de ())',
         '(0 (32 5aa5a30100050046002a29b4bb000000000000000000000000000000000000b121) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v6 6 bindings',
         '(0 (32 5aa5a30100050064004d81db23000000000000000000000000000000000000d921) () 38a6814d ())',
         '(0 (32 5aa5a30100050064004d81db23000000000000000000000000000000000000d921) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v7 6 bindings',
         '(0 (32 5aa5a3010005006800109d67260000000000000000000000000000000000004b21) () 38a6814d ())',
         '(0 (32 5aa5a3010005006800109d67260000000000000000000000000000000000004b21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v8 6 bindings',
         '(0 (32 5aa5a3010005006e008bc22ed30000000000000000000000000000000000006521) () 38a6814d ())',
         '(0 (32 5aa5a3010005006e008bc22ed30000000000000000000000000000000000006521) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v9 6 bindings',
         '(0 (32 5aa5a3010005006e00c5324e44000000000000000000000000000000000000a021) () 38a6814d ())',
         '(0 (32 5aa5a3010005006e00c5324e44000000000000000000000000000000000000a021) (mbx Mp RlFail load) 2954067c ())'),
        ('load:v5 6 bindings',
         '(0 30b434be)',
         '(5 49827b0d)'),
        ('load:v5 7 bindings',
         '(0 30b434be)',
         '(5 49827b0d)'),
        ('load:v6 6 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v6 7 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v6 rich 3, 445=09',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v7 6 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v7 7 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v7 rich 2, 356=02',
         '(0 86dee08b)',
         '(5 2954067c)'),
        ('load:v8 6 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v8 7 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v8 rich 2, 318=00',
         '(0 3c0e2907)',
         '(5 2954067c)'),
        ('load:v9 6 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('load:v9 7 bindings',
         '(0 f40d2c31)',
         '(5 49827b0d)'),
        ('upload:v5 6 bindings',
         '(((32 5aa5a40000050046002a29b4bb000000000000000000000000000000000000b121) e6f8fa68 (32 5aa5a40200050046002a29b4bb000000000000000000000000000000000000b321)) (32 5aa5a30100050046002a29b4bb000000000000000000000000000000000000b121) (mbx U A4full r%u len=%u) 569ec3de (set dev_map_0 70 bbb4292a))',
         '(((32 5aa5a40000050046002a29b4bb000000000000000000000000000000000000b121) e6f8fa68 (32 5aa5a40200050046002a29b4bb000000000000000000000000000000000000b321)) (32 5aa5a30100050046002a29b4bb000000000000000000000000000000000000b121) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 70 bbb4292a))'),
        ('upload:v6 6 bindings',
         '(((32 5aa5a40000050064004d81db23000000000000000000000000000000000000d921) 170ae599 (32 5aa5a40200050064004d81db23000000000000000000000000000000000000db21)) (32 5aa5a30100050064004d81db23000000000000000000000000000000000000d921) (mbx U A4full r%u len=%u) 38a6814d (set dev_map_0 100 23db814d))',
         '(((32 5aa5a40000050064004d81db23000000000000000000000000000000000000d921) 170ae599 (32 5aa5a40200050064004d81db23000000000000000000000000000000000000db21)) (32 5aa5a30100050064004d81db23000000000000000000000000000000000000d921) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 100 23db814d))'),
        ('upload:v7 6 bindings',
         '(((32 5aa5a4000005006800109d67260000000000000000000000000000000000004b21) 8ec003a6 (32 5aa5a4020005006800109d67260000000000000000000000000000000000004d21)) (32 5aa5a3010005006800109d67260000000000000000000000000000000000004b21) (mbx U A4full r%u len=%u) 38a6814d (set dev_map_0 104 26679d10))',
         '(((32 5aa5a4000005006800109d67260000000000000000000000000000000000004b21) 8ec003a6 (32 5aa5a4020005006800109d67260000000000000000000000000000000000004d21)) (32 5aa5a3010005006800109d67260000000000000000000000000000000000004b21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 104 26679d10))'),
        ('upload:v8 6 bindings',
         '(((32 5aa5a4000005006e008bc22ed30000000000000000000000000000000000006521) 4bf1369d (32 5aa5a4020005006e008bc22ed30000000000000000000000000000000000006721)) (32 5aa5a3010005006e008bc22ed30000000000000000000000000000000000006521) (mbx U A4full r%u len=%u) 38a6814d (set dev_map_0 110 d32ec28b))',
         '(((32 5aa5a4000005006e008bc22ed30000000000000000000000000000000000006521) 4bf1369d (32 5aa5a4020005006e008bc22ed30000000000000000000000000000000000006721)) (32 5aa5a3010005006e008bc22ed30000000000000000000000000000000000006521) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 110 d32ec28b))'),
        ('upload:v9 6 bindings',
         '(((32 5aa5a4000005006e00c5324e44000000000000000000000000000000000000a021) 4bf1369d (32 5aa5a4020005006e00c5324e44000000000000000000000000000000000000a221)) (32 5aa5a3010005006e00c5324e44000000000000000000000000000000000000a021) (mbx U A4full r%u len=%u) 38a6814d (set dev_map_0 110 444e32c5))',
         '(((32 5aa5a4000005006e00c5324e44000000000000000000000000000000000000a021) 4bf1369d (32 5aa5a4020005006e00c5324e44000000000000000000000000000000000000a221)) (32 5aa5a3010005006e00c5324e44000000000000000000000000000000000000a021) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 110 444e32c5))'),
    ),
    "C": (
        ('flash:v5 33 activators',
         '(0 (32 5aa5a3010005003201f5dbd6830000000000000000000000000000000000000521) () 2fbbdafa ())',
         '(0 (32 5aa5a3010005003201f5dbd6830000000000000000000000000000000000000521) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v6 33 activators',
         '(0 (32 5aa5a30100050050018fce0bac0000000000000000000000000000000000000e21) () 41839869 ())',
         '(0 (32 5aa5a30100050050018fce0bac0000000000000000000000000000000000000e21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v7 33 activators',
         '(0 (32 5aa5a3010005005401ebe823410000000000000000000000000000000000003521) () 41839869 ())',
         '(0 (32 5aa5a3010005005401ebe823410000000000000000000000000000000000003521) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v8 33 activators',
         '(0 (32 5aa5a3010005007501097f5f560000000000000000000000000000000000005c21) () 41839869 ())',
         '(0 (32 5aa5a3010005007501097f5f560000000000000000000000000000000000005c21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v9 33 activators',
         '(0 (32 5aa5a301000500750181548dcf0000000000000000000000000000000000005021) () 41839869 ())',
         '(0 (32 5aa5a301000500750181548dcf0000000000000000000000000000000000005021) (mbx Mp RlFail load) 2954067c ())'),
        ('load:v5 33 activators',
         '(0 b72085be)',
         '(5 49827b0d)'),
        ('load:v5 40 activators',
         '(0 b72085be)',
         '(5 49827b0d)'),
        ('load:v6 33 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v6 40 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v7 33 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v7 40 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v8 33 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v8 40 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v9 33 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('load:v9 40 activators',
         '(0 73999d31)',
         '(5 49827b0d)'),
        ('upload:v5 33 activators',
         '(((32 5aa5a4000005003201f5dbd6830000000000000000000000000000000000000521) d9ffaf9f (32 5aa5a4020005003201f5dbd6830000000000000000000000000000000000000721)) (32 5aa5a3010005003201f5dbd6830000000000000000000000000000000000000521) (mbx U A4full r%u len=%u) 2fbbdafa (set dev_map_0 306 83d6dbf5))',
         '(((32 5aa5a4000005003201f5dbd6830000000000000000000000000000000000000521) d9ffaf9f (32 5aa5a4020005003201f5dbd6830000000000000000000000000000000000000721)) (32 5aa5a3010005003201f5dbd6830000000000000000000000000000000000000521) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 306 83d6dbf5))'),
        ('upload:v6 33 activators',
         '(((32 5aa5a40000050050018fce0bac0000000000000000000000000000000000000e21) 491ba2ff (32 5aa5a40200050050018fce0bac0000000000000000000000000000000000001021)) (32 5aa5a30100050050018fce0bac0000000000000000000000000000000000000e21) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 336 ac0bce8f))',
         '(((32 5aa5a40000050050018fce0bac0000000000000000000000000000000000000e21) 491ba2ff (32 5aa5a40200050050018fce0bac0000000000000000000000000000000000001021)) (32 5aa5a30100050050018fce0bac0000000000000000000000000000000000000e21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 336 ac0bce8f))'),
        ('upload:v7 33 activators',
         '(((32 5aa5a4000005005401ebe823410000000000000000000000000000000000003521) 07e3f125 (32 5aa5a4020005005401ebe823410000000000000000000000000000000000003721)) (32 5aa5a3010005005401ebe823410000000000000000000000000000000000003521) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 340 4123e8eb))',
         '(((32 5aa5a4000005005401ebe823410000000000000000000000000000000000003521) 07e3f125 (32 5aa5a4020005005401ebe823410000000000000000000000000000000000003721)) (32 5aa5a3010005005401ebe823410000000000000000000000000000000000003521) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 340 4123e8eb))'),
        ('upload:v8 33 activators',
         '(((32 5aa5a4000005007501097f5f560000000000000000000000000000000000005c21) 80c04599 (32 5aa5a4020005007501097f5f560000000000000000000000000000000000005e21)) (32 5aa5a3010005007501097f5f560000000000000000000000000000000000005c21) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 373 565f7f09))',
         '(((32 5aa5a4000005007501097f5f560000000000000000000000000000000000005c21) 80c04599 (32 5aa5a4020005007501097f5f560000000000000000000000000000000000005e21)) (32 5aa5a3010005007501097f5f560000000000000000000000000000000000005c21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 373 565f7f09))'),
        ('upload:v9 33 activators',
         '(((32 5aa5a400000500750181548dcf0000000000000000000000000000000000005021) 80c04599 (32 5aa5a402000500750181548dcf0000000000000000000000000000000000005221)) (32 5aa5a301000500750181548dcf0000000000000000000000000000000000005021) (mbx U A4full r%u len=%u) 41839869 (set dev_map_0 373 cf8d5481))',
         '(((32 5aa5a400000500750181548dcf0000000000000000000000000000000000005021) 80c04599 (32 5aa5a402000500750181548dcf0000000000000000000000000000000000005221)) (32 5aa5a301000500750181548dcf0000000000000000000000000000000000005021) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 373 cf8d5481))'),
    ),
    "D": (
        ('flash:v5 17 macros',
         '(0 (32 5aa5a301000500fe00eea06c3d000000000000000000000000000000000000de21) () 50711f58 ())',
         '(0 (32 5aa5a301000500fe00eea06c3d000000000000000000000000000000000000de21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v6 17 macros',
         '(0 (32 5aa5a3010005001c0129efe7b40000000000000000000000000000000000007921) () 3e495dcb ())',
         '(0 (32 5aa5a3010005001c0129efe7b40000000000000000000000000000000000007921) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v7 17 macros',
         '(0 (32 5aa5a301000500200134801824000000000000000000000000000000000000ba21) () 3e495dcb ())',
         '(0 (32 5aa5a301000500200134801824000000000000000000000000000000000000ba21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v8 17 macros',
         '(0 (32 5aa5a3010005003201a507d0d70000000000000000000000000000000000002f21) () 3e495dcb ())',
         '(0 (32 5aa5a3010005003201a507d0d70000000000000000000000000000000000002f21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v9 17 macros',
         '(0 (32 5aa5a30100050032018b42ad53000000000000000000000000000000000000a921) () 3e495dcb ())',
         '(0 (32 5aa5a30100050032018b42ad53000000000000000000000000000000000000a921) (mbx Mp RlFail load) 2954067c ())'),
        ('load:v5 17 macros',
         '(0 895b95b1)',
         '(5 49827b0d)'),
        ('load:v5 20 macros',
         '(0 895b95b1)',
         '(5 49827b0d)'),
        ('load:v6 17 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v6 20 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v7 17 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v7 20 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v8 17 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v8 20 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v9 17 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('load:v9 20 macros',
         '(0 4de28d3e)',
         '(5 49827b0d)'),
        ('upload:v5 17 macros',
         '(((32 5aa5a400000500fe00eea06c3d000000000000000000000000000000000000de21) 0e6b98bb (32 5aa5a402000500fe00eea06c3d000000000000000000000000000000000000e021)) (32 5aa5a301000500fe00eea06c3d000000000000000000000000000000000000de21) (mbx U A4full r%u len=%u) 50711f58 (set dev_map_0 254 3d6ca0ee))',
         '(((32 5aa5a400000500fe00eea06c3d000000000000000000000000000000000000de21) 0e6b98bb (32 5aa5a402000500fe00eea06c3d000000000000000000000000000000000000e021)) (32 5aa5a301000500fe00eea06c3d000000000000000000000000000000000000de21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 254 3d6ca0ee))'),
        ('upload:v6 17 macros',
         '(((32 5aa5a4000005001c0129efe7b40000000000000000000000000000000000007921) 984fb2dd (32 5aa5a4020005001c0129efe7b40000000000000000000000000000000000007b21)) (32 5aa5a3010005001c0129efe7b40000000000000000000000000000000000007921) (mbx U A4full r%u len=%u) 3e495dcb (set dev_map_0 284 b4e7ef29))',
         '(((32 5aa5a4000005001c0129efe7b40000000000000000000000000000000000007921) 984fb2dd (32 5aa5a4020005001c0129efe7b40000000000000000000000000000000000007b21)) (32 5aa5a3010005001c0129efe7b40000000000000000000000000000000000007921) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 284 b4e7ef29))'),
        ('upload:v7 17 macros',
         '(((32 5aa5a400000500200134801824000000000000000000000000000000000000ba21) 6ec0ad7a (32 5aa5a402000500200134801824000000000000000000000000000000000000bc21)) (32 5aa5a301000500200134801824000000000000000000000000000000000000ba21) (mbx U A4full r%u len=%u) 3e495dcb (set dev_map_0 288 24188034))',
         '(((32 5aa5a400000500200134801824000000000000000000000000000000000000ba21) 6ec0ad7a (32 5aa5a402000500200134801824000000000000000000000000000000000000bc21)) (32 5aa5a301000500200134801824000000000000000000000000000000000000ba21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 288 24188034))'),
        ('upload:v8 17 macros',
         '(((32 5aa5a4000005003201a507d0d70000000000000000000000000000000000002f21) d9ffaf9f (32 5aa5a4020005003201a507d0d70000000000000000000000000000000000003121)) (32 5aa5a3010005003201a507d0d70000000000000000000000000000000000002f21) (mbx U A4full r%u len=%u) 3e495dcb (set dev_map_0 306 d7d007a5))',
         '(((32 5aa5a4000005003201a507d0d70000000000000000000000000000000000002f21) d9ffaf9f (32 5aa5a4020005003201a507d0d70000000000000000000000000000000000003121)) (32 5aa5a3010005003201a507d0d70000000000000000000000000000000000002f21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 306 d7d007a5))'),
        ('upload:v9 17 macros',
         '(((32 5aa5a40000050032018b42ad53000000000000000000000000000000000000a921) d9ffaf9f (32 5aa5a40200050032018b42ad53000000000000000000000000000000000000ab21)) (32 5aa5a30100050032018b42ad53000000000000000000000000000000000000a921) (mbx U A4full r%u len=%u) 3e495dcb (set dev_map_0 306 53ad428b))',
         '(((32 5aa5a40000050032018b42ad53000000000000000000000000000000000000a921) d9ffaf9f (32 5aa5a40200050032018b42ad53000000000000000000000000000000000000ab21)) (32 5aa5a30100050032018b42ad53000000000000000000000000000000000000a921) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 306 53ad428b))'),
    ),
    "E": (
        ('flash:v6 33 steps',
         '(0 (32 5aa5a3010005001c019710060a0000000000000000000000000000000000007d21) (mbx Mp RlFail load) 476c44ef ())',
         '(0 (32 5aa5a3010005001c019710060a0000000000000000000000000000000000007d21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v7 33 steps',
         '(0 (32 5aa5a3010005002001be5f15d0000000000000000000000000000000000000cc21) (mbx Mp RlFail load) 476c44ef ())',
         '(0 (32 5aa5a3010005002001be5f15d0000000000000000000000000000000000000cc21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v8 33 steps',
         '(0 (32 5aa5a30100050042013148099c0000000000000000000000000000000000000a21) (mbx Mp RlFail load) 476c44ef ())',
         '(0 (32 5aa5a30100050042013148099c0000000000000000000000000000000000000a21) (mbx Mp RlFail load) 2954067c ())'),
        ('flash:v9 33 steps',
         '(0 (32 5aa5a3010005004201b018620d0000000000000000000000000000000000002321) (mbx Mp RlFail load) 476c44ef ())',
         '(0 (32 5aa5a3010005004201b018620d0000000000000000000000000000000000002321) (mbx Mp RlFail load) 2954067c ())'),
        ('load:v5 33 steps',
         '(5 d26dd756)',
         '(5 49827b0d)'),
        ('load:v5 40 steps',
         '(5 d26dd756)',
         '(5 49827b0d)'),
        ('load:v6 33 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v6 40 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v7 33 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v7 40 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v8 33 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v8 40 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v9 33 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('load:v9 40 steps',
         '(5 16d4cfd9)',
         '(5 49827b0d)'),
        ('upload:v6 33 steps',
         '(((32 5aa5a4000005001c019710060a0000000000000000000000000000000000007d21) 984fb2dd (32 5aa5a4020005001c019710060a0000000000000000000000000000000000007f21)) (32 5aa5a3010005001c019710060a0000000000000000000000000000000000007d21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 476c44ef (set dev_map_0 284 0a061097))',
         '(((32 5aa5a4000005001c019710060a0000000000000000000000000000000000007d21) 984fb2dd (32 5aa5a4020005001c019710060a0000000000000000000000000000000000007f21)) (32 5aa5a3010005001c019710060a0000000000000000000000000000000000007d21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 284 0a061097))'),
        ('upload:v7 33 steps',
         '(((32 5aa5a4000005002001be5f15d0000000000000000000000000000000000000cc21) 6ec0ad7a (32 5aa5a4020005002001be5f15d0000000000000000000000000000000000000ce21)) (32 5aa5a3010005002001be5f15d0000000000000000000000000000000000000cc21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 476c44ef (set dev_map_0 288 d0155fbe))',
         '(((32 5aa5a4000005002001be5f15d0000000000000000000000000000000000000cc21) 6ec0ad7a (32 5aa5a4020005002001be5f15d0000000000000000000000000000000000000ce21)) (32 5aa5a3010005002001be5f15d0000000000000000000000000000000000000cc21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 288 d0155fbe))'),
        ('upload:v8 33 steps',
         '(((32 5aa5a40000050042013148099c0000000000000000000000000000000000000a21) e7e41586 (32 5aa5a40200050042013148099c0000000000000000000000000000000000000c21)) (32 5aa5a30100050042013148099c0000000000000000000000000000000000000a21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 476c44ef (set dev_map_0 322 9c094831))',
         '(((32 5aa5a40000050042013148099c0000000000000000000000000000000000000a21) e7e41586 (32 5aa5a40200050042013148099c0000000000000000000000000000000000000c21)) (32 5aa5a30100050042013148099c0000000000000000000000000000000000000a21) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 322 9c094831))'),
        ('upload:v9 33 steps',
         '(((32 5aa5a4000005004201b018620d0000000000000000000000000000000000002321) e7e41586 (32 5aa5a4020005004201b018620d0000000000000000000000000000000000002521)) (32 5aa5a3010005004201b018620d0000000000000000000000000000000000002321) (mbx U A4full r%u len=%u mbx Mp RlFail load) 476c44ef (set dev_map_0 322 0d6218b0))',
         '(((32 5aa5a4000005004201b018620d0000000000000000000000000000000000002321) e7e41586 (32 5aa5a4020005004201b018620d0000000000000000000000000000000000002521)) (32 5aa5a3010005004201b018620d0000000000000000000000000000000000002321) (mbx U A4full r%u len=%u mbx Mp RlFail load) 2954067c (set dev_map_0 322 0d6218b0))'),
    ),
    "F": (
        ('load:v0x1000005 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x1000005 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0x1000006 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x1000006 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0x10005 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x10005 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0x10006 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x10006 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0x105 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x105 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0x106 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0x106 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0xffffff05 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0xffffff05 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
        ('load:v0xffffff06 rich 1 as v10',
         '(0 2c8f74da)',
         '(0 318753d4)'),
        ('load:v0xffffff06 rich 2 as v10',
         '(0 0e5be79c)',
         '(0 1353c092)'),
    ),
}

PENDING = {
    case: {"title": f"DIF-3 {kind}: {PENDING_KINDS[kind][0]}", "Case": case, "Reference": reference,
           "Image": image, "Why": PENDING_KINDS[kind][1]}
    for kind, cases in PENDING_CASES.items() for case, reference, image in cases
}


# --- Inputs -----------------------------------------------------------------

def frame_input(buttons=0, sticks=(0, 0, 0, 0), lt=0, rt=0, gyro=(0, 0, 0)):
    return struct.pack(INPUT_FORMAT, *sticks, buttons, lt, rt, *gyro, 0, 0, 0, 0, 0, 0, 0)


def axes_run():
    """The triggers and the sticks at their ends and between, then the
    gyro."""
    run = [frame_input(lt=1023), frame_input(rt=1023), frame_input(lt=400, rt=600)]
    for value in (32767, -32767, 12000):
        run += [frame_input(sticks=(value, -value, value // 2, 0))]
    run += [frame_input(sticks=(0, 32767, -32767, 0)), frame_input(sticks=(-20000, 0, 0, 20000))]
    return run + [frame_input(gyro=(3000, -3000, 1000))] * 2 + [frame_input(1, lt=1023)]


def input_run():
    """Every key alone for a short press, a long press of the first, double
    presses, a toggle twice, the shift and layer keys with another, then the
    axes and the gyro."""
    idle = frame_input()
    run = [idle]
    for key in range(DIGITAL_KEYS):
        run += [frame_input(1 << key)] * 3 + [idle]
    run += [frame_input(1 << 0)] * 40 + [idle] * 2
    run += [frame_input(1 << 2), idle, frame_input(1 << 2), idle] + [idle] * 5
    run += [frame_input(1 << 5)] * 2 + [idle] * 2 + [frame_input(1 << 5)] * 2 + [idle]
    run += [frame_input(1 << 16)] * 2 + [frame_input(1 << 16 | 1)] * 2 + [idle]
    run += [frame_input(1 << 17), idle, frame_input(1 << 0), idle]
    return run + axes_run() + [idle] * 3


def short_run():
    """For the many cut, damaged and out-of-range blobs: each key that the
    blobs bind, once, then the axes."""
    idle = frame_input()
    run = [idle]
    for key in (0, 1, 2, 3, 4, 5, 6, 7, 10, 11, 16, 17):
        run += [frame_input(1 << key)] * 2 + [idle]
    return run + axes_run() + [idle]


INPUTS = input_run()
SHORT_INPUTS = short_run()


def step_all(image, inputs):
    """engine_step() over the inputs: its status and the result of each, or
    a fault."""
    frames = bytearray()
    for data in inputs:
        image.write(INPUT, data)
        image.write(RESULT, bytes(RESULT_SIZE))
        status = image.call("engine_step", INPUT, RESULT, STEP_MS)
        if isinstance(status, Fault):
            return status
        frame = bytearray(image.read(RESULT, RESULT_SIZE))
        for at in RESULT_PADDING:
            frame[at] = 0
        frames += bytes([status]) + frame
    return frames


def digest(frames):
    """The frames as one CRC, to keep a divergence on one line. To read
    them, print step_all() for the case."""
    return frames if isinstance(frames, Fault) else f"{zlib.crc32(frames):08x}"


# --- The engine -------------------------------------------------------------
#
# A case is named by how this file builds its blob, which gives the whole
# input: the builders and the edits take no other input. "v7 rich 2" is
# rich_blob(7, 2).

def load(blob, inputs):
    """engine_init(), engine_load() on the blob, then the run of inputs."""
    def case(image, storage):
        image.call("engine_init")
        image.write(BLOB, bytes(BLOB_ROOM))
        image.write(BLOB, blob)
        status = image.call("engine_load", BLOB, len(blob))
        return status, digest(step_all(image, inputs))
    return case


def check_load(pair, comparison, name, blob, inputs=INPUTS):
    comparison.check(f"load:{name}", *pair.run(load(blob, inputs)))


def with_byte(blob, at, value):
    return blob[:at] + bytes([value]) + blob[at + 1:]


def check_versions(pair, comparison):
    """Each version with one to four layers, with none, without even the end
    record, and with other version bytes."""
    for v in VERSIONS:
        check_load(pair, comparison, f"v{v} simple", simple_blob(v))
        for layers in range(1, 5):
            check_load(pair, comparison, f"v{v} rich {layers}", rich_blob(v, layers))
        check_load(pair, comparison, f"v{v} no layers", header(v, 0) + tail(v))
        check_load(pair, comparison, f"v{v} header only", header(v, 0))
        for byte in (0, 1, 4, 11, 0xff):
            check_load(pair, comparison, f"v{v} simple, version byte {byte}",
                       with_byte(simple_blob(v), 4, byte))


def one_layer(version, activators=(), macros=(), zones=None):
    return header(version, 1) + layer(version, 0, activators, macros, zones) + tail(version)


def check_keys(pair, comparison):
    """Activators, bindings, sources, events and actions at and past their
    limits."""
    for v in VERSIONS:
        def hold(key):
            return ON_HOLD, action(v, BUTTON, key)

        for count in (31, 32, 33, 40):
            keys = [activator(v, i % KEY_COUNT, [hold(i % GAMEPAD_KEYS)]) for i in range(count)]
            check_load(pair, comparison, f"v{v} {count} activators", one_layer(v, keys))
        for count in range(8):
            keys = [activator(v, 0, [hold(i) for i in range(count)]), activator(v, 1, [hold(3)])]
            check_load(pair, comparison, f"v{v} {count} bindings", one_layer(v, keys))
        for source in (21, 22, 23, 24, 25, 31, 32, 0xff):
            keys = [activator(v, source, [hold(2)]), activator(v, 0, [hold(3)])]
            check_load(pair, comparison, f"v{v} source {source}", one_layer(v, keys))
        for when in range(9):
            keys = [activator(v, 0, [(when, action(v, BUTTON, 1))])]
            check_load(pair, comparison, f"v{v} event {when}", one_layer(v, keys))
        for kind in ACTIONS + (4, 9, 11, 47, 0xff):
            for a in (0, 1, 13, 14, 15, 0xff):
                keys = [activator(v, 0, [(ON_HOLD, action(v, kind, a, 1, 1))])]
                check_load(pair, comparison, f"v{v} action {kind} {a} 1 1", one_layer(v, keys),
                           SHORT_INPUTS)


def check_macros(pair, comparison):
    """Macros, steps and macro ids at and past their limits."""
    for v in VERSIONS:
        def press(key, time):
            return 1, action(v, BUTTON, key), time

        start = [activator(v, 0, [(ON_PRESS, action(v, MACRO, 1))])]
        for count in (15, 16, 17, 20):
            macros = [macro(v, i, [press(1, 0)]) for i in range(count)]
            check_load(pair, comparison, f"v{v} {count} macros", one_layer(v, start, macros))
        for count in (0, 1, 31, 32, 33, 40):
            macros = [macro(v, 1, [press(i % GAMEPAD_KEYS, 5 * i) for i in range(count)])]
            check_load(pair, comparison, f"v{v} {count} steps", one_layer(v, start, macros))
        for ident in (0, 15, 16, 0xff):
            keys = [activator(v, 0, [(ON_PRESS, action(v, MACRO, ident))])]
            macros = [macro(v, ident, [press(1, 0), press(2, 20)], mode=1)]
            check_load(pair, comparison, f"v{v} macro id {ident}", one_layer(v, keys, macros))


def check_zones(pair, comparison):
    """Trigger and stick zones, from version 7, with every count and flag at
    and past its limits."""
    for v in VERSIONS:
        if v < 7:
            continue
        off = trigger(v, enabled=0)
        for count in range(7):
            for enabled in (0, 1, 2):
                zones = [(40 * i, 40 * i + 30, action(v, BUTTON, i)) for i in range(min(count, 4))]
                sections = trigger(v, zones, enabled, count) + off * 3
                check_load(pair, comparison, f"v{v} trigger {enabled} {count} zones",
                           one_layer(v, zones=sections), SHORT_INPUTS)
        for count in range(11):
            for enabled in (0, 1, 2):
                for mode in range(4):
                    zones = [(10, 200, i, action(v, BUTTON, i)) for i in range(min(count, 8))]
                    sections = off * 3 + stick(v, zones, enabled, mode, count)
                    check_load(pair, comparison, f"v{v} stick {enabled} mode {mode} {count} zones",
                               one_layer(v, zones=sections), SHORT_INPUTS)


def check_layers(pair, comparison):
    """Layer counts in the header against the layers present, layers out of
    order, and slot counts."""
    for v in VERSIONS:
        for declared in range(7):
            for present in range(5):
                body = b"".join(rich_layer(v, i, max(declared, 1)) for i in range(present))
                check_load(pair, comparison, f"v{v} {declared} layers, {present} rich",
                           header(v, declared) + body + tail(v))
        body = rich_layer(v, 1, 2) + rich_layer(v, 0, 2)
        check_load(pair, comparison, f"v{v} rich 2 in reverse", header(v, 2) + body + tail(v))
        for slots in (0, 2, 0xff):
            check_load(pair, comparison, f"v{v} rich 1, {slots} slots",
                       header(v, 1, slots=slots) + rich_layer(v, 0, 1) + tail(v))


def check_high_version(pair, comparison):
    """Versions 5 to 9 with something in the three bytes above the version
    byte. The check reads the low byte and the loader all four as a number,
    so the loader reads such a blob as the last version. Built both in the
    layout of the low byte and in that of the last version ("as v10")."""
    for v in VERSIONS:
        for high in (1, 0x100, 0x10000, 0xffffff):
            version = v | high << 8
            for layers in (1, 2):
                check_load(pair, comparison, f"v{version:#x} rich {layers}", rich_blob(v, layers, high))
                blob = rich_blob(10, layers)
                check_load(pair, comparison, f"v{version:#x} rich {layers} as v10",
                           blob[:4] + struct.pack("<I", version) + blob[8:])
            check_load(pair, comparison, f"v{version:#x} simple", simple_blob(v, 1, high))


# Version 9 has the layout of version 8. The cut and damaged blobs leave it out.
LAYOUTS = (5, 6, 7, 8, 10)


def check_truncated(pair, comparison):
    """Every prefix of a blob of each layout, and the blob with bytes after
    its end."""
    for v in LAYOUTS:
        blob = rich_blob(v, 2)
        for size in range(len(blob)):
            check_load(pair, comparison, f"v{v} rich 2 cut to {size}", blob[:size], SHORT_INPUTS)
        for extra in (b"\0", b"\xff", b"\xff\0", bytes(range(1, 40))):
            check_load(pair, comparison, f"v{v} rich 2 + {extra.hex()}", blob + extra, SHORT_INPUTS)


def check_damaged(pair, comparison):
    """A blob of each layout but that of version 6, which only adds the
    curves to version 5, with one byte replaced: each byte by 0, 0xff or its
    value plus one in turn. DIFF_RUNS more, of any version, replace random
    bytes with random values."""
    for v in LAYOUTS:
        if v == 6:
            continue
        blob = rich_blob(v, 2)
        for at in range(len(blob)):
            value = (0, 0xff, blob[at] + 1)[at % 3] & 255
            if value != blob[at]:
                check_load(pair, comparison, f"v{v} rich 2, {at}={value:02x}",
                           with_byte(blob, at, value), SHORT_INPUTS)
    rng = generator("damaged blobs")
    for _ in range(runs()):
        v, layers = rng.choice(VERSIONS), rng.randrange(1, 5)
        blob = rich_blob(v, layers)
        edits = sorted({rng.randrange(len(blob)): rng.randrange(256) for _ in range(rng.randrange(1, 4))}.items())
        for at, value in edits:
            blob = with_byte(blob, at, value)
        name = ", ".join(f"{at}={value:02x}" for at, value in edits)
        check_load(pair, comparison, f"v{v} rich {layers}, {name}", blob, SHORT_INPUTS)


# --- Flash and the host -----------------------------------------------------

def mapping_record(payload, crc=None):
    """A mapping record as flash and the host keep it: its size, the CRC-16
    of the payload, the payload."""
    return struct.pack("<HH", len(payload) + 4, crc_hqx(payload, 0xffff) if crc is None else crc) + payload


CHUNK = 23  # bytes a PROFILE_WRITE chunk carries after its four


def read_back(image, traces):
    """What the host and the inputs see of the mapping in use: the digest
    PROFILE_READ gives of it, the trace so far, and the frames."""
    image.call("mapping_drain")
    return (exchange(image, request(0xa3, bytes([1, MAPPING_KIND]))), tuple(traces[image.reference]),
            digest(step_all(image, SHORT_INPUTS)))


def written(storage):
    """What went to flash, a record by its size and CRC."""
    return tuple(f"{op} {name}" + (f" {len(data[0])} {zlib.crc32(data[0]):08x}" if data else "")
                 for op, name, *data in storage.log)


def from_flash(traces):
    """Boot with flash holding the records: the cache loads slot 0, which
    upgrades an old mapping, and the engine loads it from the queue."""
    def case(image, storage):
        traces[image.reference] = []
        image.call("mapping_init")
        loaded = image.call("cache_load", 0)
        image.call("mapping_enqueue", 0, image.call("cache_data"), image.call("cache_size"))
        return (loaded, *read_back(image, traces), written(storage))
    return case


def upload(record, traces):
    """Load slot 0 from an empty flash, send the record with PROFILE_WRITE
    and read it back, then run the flush the cache was asked for."""
    def case(image, storage):
        traces[image.reference] = []
        image.call("mapping_init")
        image.call("cache_load", 0)
        size, crc = len(record), zlib.crc32(record)
        replies = [exchange(image, request(0xa4, struct.pack("<BBHI", 0, MAPPING_KIND, size, crc)))]
        chunks = []
        for offset in range(0, len(record), CHUNK):
            chunk = record[offset:offset + CHUNK]
            chunks.append(exchange(image, request(0xa4, struct.pack("<BHB", 1, offset, len(chunk)) + chunk)))
        replies.append(f"{zlib.crc32(b''.join(reply for _, reply in chunks)):08x}")
        replies.append(exchange(image, request(0xa4, struct.pack("<BHI", 2, size, crc))))
        seen = read_back(image, traces)
        image.call("cache_tick", 0xffffffff)
        return (tuple(replies), *seen, written(storage))
    return case


def record_checker(pair, comparison):
    """A function that takes a record by name and sends it both from flash
    and from the host."""
    traces = {}
    pair.stub("trace_log", lambda image, text, *args: traces[image.reference].append(image.string(text)), 4)

    def check(name, record):
        comparison.check(f"flash:{name}", *pair.run(from_flash(traces), {MAPPING_KEY: record}))
        comparison.check(f"upload:{name}", *pair.run(upload(record, traces)))
    return check


def legacy_profiles(check, v):
    """The gyro record that the cache upgrades to a tilt record, in each
    size and with each target, axes, inversion and gate; and records that
    stop the upgrade."""
    for size in (15, 21, 23, 24, 14, 22):
        for target in range(4):
            check(f"v{v} rich 2 + gyro {size} target {target}",
                  mapping_record(rich_blob(v, 2, gyro=legacy_gyro(size, target))))
    for axes in ((1, 2), (2, 1), (3, 3), (0, 1), (1, 4)):
        for invert in (0, 1, 3):
            check(f"v{v} rich 1 + gyro 24 axes {axes[0]} {axes[1]} invert {invert}",
                  mapping_record(rich_blob(v, 1, gyro=legacy_gyro(24, 1, invert, axes))))
    for keys in ((), ((0, 22), (1, 23)), ((0, 1), (0, 2), (0, 3)), ((2, 1),), ((0, 24),)):
        name = " ".join(f"{mode}/{key}" for mode, key in keys) or "none"
        check(f"v{v} rich 1 + gyro 21 gates {name}",
              mapping_record(rich_blob(v, 1, gyro=legacy_gyro(21, 1, keys=keys))))
    blob = rich_blob(v, 1, gyro=legacy_gyro(24, 1))
    check(f"v{v} rich 1 + gyro 24 without end", mapping_record(blob[:-2]))
    check(f"v{v} rich 1 + gyro 24 + 00", mapping_record(blob + b"\0"))
    check(f"v{v} rich 1 + gyro 24 twice", mapping_record(blob[:-2] + legacy_gyro(24, 1) + blob[-2:]))
    check(f"v{v} rich 1 + gyro 24 + tilt", mapping_record(blob[:-2] + tilt() + blob[-2:]))


def check_records(pair, comparison):
    """Mapping records of each version from flash and from the host: the
    upgrade of old ones, the high version bytes, the limits the engine
    enforces, and records the cache refuses."""
    check = record_checker(pair, comparison)
    for v in VERSIONS:
        check(f"v{v} rich 2", mapping_record(rich_blob(v, 2)))
        check(f"v{v} simple", mapping_record(simple_blob(v)))
        for high in (1, 0x100, 0xffffff):
            check(f"v{v | high << 8:#x} rich 2", mapping_record(rich_blob(v, 2, high)))
        hold = (ON_HOLD, action(v, BUTTON, 3))
        press = (1, action(v, BUTTON, 1), 0)
        start = activator(v, 0, [(ON_PRESS, action(v, MACRO, 1))])
        check(f"v{v} 33 activators", mapping_record(one_layer(v, [activator(v, 0, [hold])] * 33)))
        check(f"v{v} 6 bindings", mapping_record(one_layer(v, [activator(v, 0, [hold] * 6)])))
        check(f"v{v} source 24", mapping_record(one_layer(v, [activator(v, 24, [hold]), activator(v, 0, [hold])])))
        check(f"v{v} 17 macros", mapping_record(one_layer(v, [start], [macro(v, i, [press]) for i in range(17)])))
        check(f"v{v} 33 steps", mapping_record(one_layer(v, [start], [macro(v, 1, [press] * 33)])))
        if v < 10:
            legacy_profiles(check, v)
    blob = rich_blob(10, 2)
    check("v10 rich 2, CRC 0", mapping_record(blob, crc=0))
    check("v10 rich 2, size 0", struct.pack("<HH", 0, crc_hqx(blob, 0xffff)) + blob)
    check("XMUL alone", mapping_record(b"XMUL"))
    check("v10 rich 2 named XMUM", mapping_record(b"XMUM" + blob[4:]))
    big = rich_blob(9, 4, gyro=legacy_gyro(24, 1))
    big = big[:-2] + record(77, bytes(250)) * ((4092 - len(big)) // 252) + big[-2:]
    check("v9 rich 4 + gyro 24, grown to the capacity", mapping_record(big))


if __name__ == "__main__":
    pair = Pair()
    comparison = Comparison("Profiles")
    comparison.divergences.update(PENDING)
    for check in (check_versions, check_keys, check_macros, check_zones, check_layers,
                  check_high_version, check_truncated, check_damaged, check_records):
        check(pair, comparison)
    comparison.finish()
