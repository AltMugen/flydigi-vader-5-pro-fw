"""Exercise the controller side of the mapping interface on the Cortex-M3."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

INPUTS = BUFFER + 512
CONTROLS = INPUTS + 76


def check_requests(fw):
    calls = []

    def load(data, size):
        calls.append((data, size))
        return 0

    fw.stub(0x08028208, lambda: 0, 0)
    fw.stub(0x080283b8, load, 2)
    fw.stub(0x08020b40, lambda: None, 0)
    fw.call(0x08018614)
    for count in (2, 5, 3, 4):
        for slot in range(count):
            fw.call(0x08018708, slot, BUFFER + slot * 32, 10 + slot)
        fw.call(0x08018690, 1, 0)
        assert calls == [(BUFFER + slot * 32 + 4, 6 + slot) for slot in range(min(4, count))]
        calls.clear()
    fw.call(0x08018708, 1, 0, 64)
    fw.call(0x08018708, 2, BUFFER, 4)
    fw.call(0x08018748)
    assert not calls
    print("Mapping request order, wraparound, overflow and four-byte header passed")


def check_frames(fw):
    def process(frame, elapsed):
        assert elapsed == 7
        raw = fw.cpu.mem_read(frame, 72)
        assert raw[:5] == struct.pack("<IB", 0x12345678, 1)
        assert struct.unpack_from("<4h", raw, 6) == (-32768, 32767, 50, -40)
        assert struct.unpack_from("<HHB", raw, 14) == tuple(
            1023 if v == 255 else v * 4 for v in (travel, 255 - travel)) + (1,)
        assert struct.unpack_from("<6hB4B", raw, 20) == (1, 2, 3, -4, -5, -6, 1, 10, 11, 12, 13)
        assert raw[38:] == bytes(34)
        fw.cpu.mem_write(frame + 38, struct.pack("<H4hHH5B", 0x55aa, 5, 6, -7, -8,
                                               output, 1023 - output, 17, 18, 19, 20, 1))
        fw.cpu.mem_write(frame + 58, bytes(range(14)))
        return error

    fw.stub(0x080283ec, process, 2)
    fw.cpu.mem_write(CONTROLS, struct.pack("<IBx4h", 0x12345678, 1, -32768, 32767, 50, -40))
    fw.cpu.mem_write(CONTROLS + 18, struct.pack("<6hB4B", 1, 2, 3, -4, -5, -6, 1, 10, 11, 12, 13))
    assert fw.call(0x080187f0, 0, 7) == 2
    cases = [(value, 0) for value in range(1024)] + [(1023, 5)]
    for output, error in cases:
        travel = output & 255
        fw.cpu.mem_write(CONTROLS + 14, bytes((travel, 255 - travel, 1)))
        fw.cpu.mem_write(CONTROLS + 36, b"\xcc" * 32)
        assert fw.call(0x080187f0, CONTROLS, 7) == error
        result = fw.cpu.mem_read(CONTROLS + 36, 32)
        if error:
            assert result == b"\xcc" * 32
        else:
            assert struct.unpack_from("<H4h7B", result) == (
                0x55aa, 5, 6, -7, -8, output >> 2, (1023 - output) >> 2, 17, 18, 19, 20, 1)
            assert result[18:] == bytes(range(14))
    print("All 8-bit trigger inputs and 10-bit outputs, motion data and engine errors passed")


def check_feedback(fw):
    def process(frame, elapsed):
        fw.cpu.mem_write(frame + 52, b"\x23\x42")
        return 0

    fw.stub(0x080283b8, lambda data, size: 0, 2)
    fw.stub(0x080283ec, process, 2)
    fw.call(0x08018708, 0, BUFFER, 16)
    for remote in (0, 1):
        for left, right in ((0, 0), (0, 7), (12, 0), (100, 200)):
            fw.cpu.mem_write(INPUTS + 67, bytes((left, right)))
            fw.cpu.mem_write(INPUTS + 9, bytes((right, left, remote)))
            fw.call(0x08018690, 1, INPUTS)
            a, b = (right, left) if remote else (left, right)
            assert fw.cpu.mem_read(INPUTS + 69, 1)[0] == bool(a | b)
            assert fw.cpu.mem_read(INPUTS + 107, 4) == (
                bytes((a, b, 0, 0)) if remote else bytes((a, b, a, b)))
            assert fw.cpu.mem_read(INPUTS + 124, 2) == bytes((35 if a else 0, 66 if b else 0))
    print("Local and companion feedback selection, including independent mute, passed")


def check_buttons(fw):
    mask = 0x305a5a
    for value, active in [(464, 0), (559, 0), (560, 1), (465, 1), (464, 0), (1023, 1)]:
        fw.cpu.mem_write(BUFFER + 8, struct.pack("<IHH", mask, value, 0))
        assert fw.call(0x0802a6f4, BUFFER) == mask | active << 22
        for key in range(24):
            assert fw.call(0x0802a680, BUFFER, key) == ((mask | active << 22) >> key) & 1
    fw.cpu.mem_write(BUFFER + 12, struct.pack("<HH", 0, 561))
    assert fw.call(0x0802a680, BUFFER, 23)
    fw.cpu.mem_write(BUFFER + 14, struct.pack("<H", 500))
    assert fw.call(0x0802a6f4, BUFFER) == mask | 1 << 23

    fw.call(0x0802a7f8, BUFFER)
    for now, (down, edge, changed) in enumerate([
            (0, 0, 0), (1, 1, 1), (1, 2, 1), (1, 2, 0),
            (0, 3, 1), (1, 1, 1), (0, 3, 1), (0, 0, 1)]):
        fw.cpu.mem_write(BUFFER + 6, bytes([down]))
        assert fw.call(0x0802a82c, BUFFER, now) == changed
        assert fw.call(0x0802a804, BUFFER, edge)
        if edge == 1:
            assert fw.cpu.mem_read(BUFFER, 4) == struct.pack("<I", now)
    print("Digital keys, independent trigger thresholds and press edges passed")


def check_gestures(fw):
    config, runtime, layer = BUFFER, BUFFER + 64, 0x2000859c
    key = 17
    state = runtime + 8 * key
    bit = 1 << key
    fw.cpu.mem_write(config + 12, struct.pack("<HH", 600, 150))
    fw.cpu.mem_write(layer + 8, struct.pack("<I", bit))
    fw.cpu.mem_write(layer + 0x142c + key, b"\x34")  # Gestures, long and double press

    def sample(time, down, gesture, changed=1, pending=True):
        fw.cpu.mem_write(runtime + 220, struct.pack("<I", bit if down else 0))
        fw.cpu.mem_write(state + 6, bytes([down]))
        assert fw.call(0x0802a928, config, runtime, time & 0xffffffff) == changed
        assert fw.cpu.mem_read(state + 4, 1)[0] == gesture
        assert fw.cpu.mem_read(runtime + 228, 4) == struct.pack("<I", bit if pending else 0)

    # The tap timeout counts from the first press, including across timer wrap.
    start = 0xffffffc0
    sample(start, 1, 1)
    sample(start + 75, 0, 5)
    sample(start + 76, 0, 5)
    sample(start + 149, 0, 5, 0)
    sample(start + 150, 0, 6)
    sample(start + 151, 0, 0, pending=False)

    sample(200, 1, 1)
    sample(201, 1, 2)
    sample(220, 0, 5)
    sample(280, 1, 7)
    sample(281, 1, 8)
    sample(290, 0, 10)
    sample(291, 0, 0, pending=False)

    sample(320, 1, 1)
    sample(321, 1, 2)
    sample(619, 1, 2, 0)
    sample(620, 1, 3)
    sample(621, 1, 4)
    sample(750, 0, 9)
    sample(751, 0, 0, pending=False)
    print("Pending gestures, double-press timeout, timer wrap and fixed hold threshold passed")


def check_gesture_bindings(fw):
    actions = []
    fw.stub(0x0802b110, lambda *args: actions.append(("press", *args)), 7)
    fw.stub(0x0802b288, lambda *args: actions.append(("release", *args)), 5)
    key, state, queue = BUFFER + 64, BUFFER + 96, BUFFER + 128
    config, runtime = BUFFER, BUFFER + 256
    # An unrelated binding comes first. Duplicate gestures take the first match.
    codes = [5, 3, 1, 2, 3]
    bindings = b"".join(bytes([when, 1, i, 0, 0]) for i, when in enumerate(codes))
    for count in range(6):
        fw.cpu.mem_write(key, bytes([17, count]) + bindings)
        for gesture in range(12):
            actions.clear()
            fw.cpu.mem_write(state + 4, bytes([gesture]))
            fw.call(0x0802b3b8, config, runtime, key, state, queue, 273)
            when = {3: 2, 6: 1, 7: 3, 9: 2, 10: 3}.get(gesture)
            if when not in codes[:count]:
                assert not actions
                continue
            action = key + 3 + codes.index(when) * 5
            args = (config, runtime, action, queue, 17)
            if gesture in (9, 10):
                assert actions == [("release", *args)]
            else:
                assert actions == [("press", *args, int(gesture == 6), 273)]
    print("Tap, long press and double press bindings and releases passed")


def check_actions(fw):
    fw.call(0x0802aa88, BUFFER)
    for i in range(32):
        delay = 0xffff if i % 3 == 0 else 25
        assert fw.call(0x0802ab04, BUFFER, i, i + 1, 7, delay)
    assert not fw.call(0x0802aa98, BUFFER, 1, 2, 3)
    fw.call(0x0802aa38, BUFFER)
    fw.call(0x0802ab40, BUFFER)
    assert fw.call(0x0802aa98, BUFFER, 42, 2, 3)
    expected = [i for i in range(32) if i % 3 and i not in (20, 21)] + [42]
    assert fw.cpu.mem_read(BUFFER + 256, 1)[0] == len(expected)
    assert list(fw.cpu.mem_read(BUFFER, len(expected) * 8)[::8]) == expected
    fw.call(0x0802aaf8, BUFFER)
    assert not fw.cpu.mem_read(BUFFER + 256, 1)[0]

    fw.call(0x0802ad6c, BUFFER)
    for _ in range(256):
        fw.call(0x0802ad14, BUFFER, 23)
    assert fw.cpu.mem_read(BUFFER + 215, 1)[0] == 255
    fw.call(0x0802ad14, BUFFER, 0)
    for _ in range(254):
        fw.call(0x0802ad40, BUFFER, 23)
    assert struct.unpack("<I", fw.cpu.mem_read(BUFFER + 216, 4))[0] == (1 << 23) | 1
    fw.call(0x0802ad40, BUFFER, 23)
    fw.call(0x0802ad40, BUFFER, 23)
    assert struct.unpack("<I", fw.cpu.mem_read(BUFFER + 216, 4))[0] == 1
    print("Event queue bounds, order, layer changes and shared button holds passed")


def check_mapped_actions(fw):
    press, release = 0x0802ad90, 0x0802af30
    action = BUFFER + 800
    result = BUFFER + 666
    read = fw.cpu.mem_read

    def apply(entry, kind, code, value=0):
        fw.cpu.mem_write(action, bytes((kind, code, value, 0)))
        return fw.call(entry, BUFFER, action)

    def keyboard(keys, modifiers):
        assert read(result + 14, 12) == bytes(keys).ljust(10, b"\0") + bytes((len(keys), modifiers))
        assert read(result + 56, 1)[0] == bool(keys or modifiers)

    assert not apply(press, 0, 24)
    assert not apply(press, 30, 0)
    for code in (4, 5, 6, 6):
        assert apply(press, 1, code, 3)
    keyboard([4, 5, 6], 3)
    for code in (5, 6):
        assert apply(release, 1, code, 3)
        keyboard([4, 6], 3)
    for code in (4, 6, 6):
        assert apply(release, 1, code, 3)
    keyboard([], 0)

    for code in (0, 255):
        assert apply(press, 1, code, 0x80)
        keyboard([], 0x80)
        assert apply(release, 1, code, 0x80)
    for code in range(1, 12):
        assert apply(press, 1, code)
    keyboard(range(1, 11), 0)

    for button in (0, 7):
        assert apply(press, 2, button)
    for button, active in ((0, 1), (7, 0)):
        assert apply(release, 2, button)
        assert read(result + 57, 1)[0] == active

    for value in range(256):
        assert apply(press, 44, value)
        assert struct.unpack("<H", read(result + 46, 2))[0] == (1023 if value == 255 else 4 * value)
        assert read(result + 63, 1)[0] == 1
    assert apply(release, 44, 0)
    assert read(result + 46, 2) == bytes(2) and read(result + 63, 1)[0] == 0
    print("Shared keys, modifier counts, keyboard capacity, mouse and mapped triggers passed")


def check_activation(fw):
    runtime, action, queue = BUFFER + 16, BUFFER + 800, BUFFER + 832

    def activate(kind, code, value=0, pulse=True):
        fw.cpu.mem_write(action, bytes((kind, code, value, 0)))
        fw.cpu.mem_write(queue, bytes(258))
        fw.call(0x0802b110, BUFFER, runtime, action, queue, 7, pulse, 1)
        count = fw.cpu.mem_read(queue + 256, 1)[0]
        return list(struct.iter_unpack("<BBBxHBB", fw.cpu.mem_read(queue, count * 8)))

    assert activate(0, 4) == [(2, 4, 7, 20, 0, 0)]
    assert activate(1, 5, 3) == [(3, 5, 7, 20, 1, 3)]
    assert activate(2, 2) == [(3, 2, 7, 20, 2, 0)]
    assert activate(3, 104) == [(3, 104, 7, 20, 3, 0)]
    assert activate(40, 32, 16) == [(3, 0, 7, 20, 40, 0)]
    assert not activate(1, 6, pulse=False)
    assert activate(20, 3) == [(20, 3, 7, 0, 0, 0)]
    assert activate(21, 2) == [(21, 2, 7, 0, 0, 0)]
    start = (10, 2, 7, 0, 0, 0)
    assert activate(30, 2, pulse=False) == [start]
    assert activate(30, 2) == [start, (11, 2, 7, 20, 0, 0)]
    print("Pulse durations, key modifiers, layer events and macro start/stop passed")


def check_macros(fw):
    config, runtime, macro = BUFFER, BUFFER + 64, BUFFER + 1024
    player, out, layer = runtime + 232, runtime + 666, 0x2000859c
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    write(config + 4, struct.pack("<I", 10))
    write(layer + 4, struct.pack("<H", 1))
    write(layer + 0x13ec, struct.pack("<I", macro))

    def start(mode, steps, source=17):
        write(macro, struct.pack("<BBHBB", 7, mode, 20, len(steps), 0))
        for i, (time, event, kind, code) in enumerate(steps):
            write(macro + 6 + i * 8, struct.pack("<BBB3xH", event, kind, code, time))
        fw.call(0x0802b8dc, config, runtime, 7, source)
        assert read(player, 2) == bytes([7, 1])

    def tick(elapsed, state, held, keys=0):
        fw.call(0x0802ba44, config, runtime, out, elapsed)
        assert read(player + 1, 1)[0] == state
        assert struct.unpack("<I", read(player + 8, 4))[0] == held
        assert read(out + 24, 1)[0] == keys

    # A zero-duration button press remains visible for exactly one frame.
    start(0, [(0, 0, 0, 5)])
    tick(8, 2, 32)
    tick(1, 0, 0)

    # The first frame starts at zero. A second owner must not restart the sequence.
    steps = [(0, 0, 0, 2), (5, 0, 1, 4), (8, 1, 0, 2), (10, 1, 1, 4)]
    start(1, steps)
    tick(8, 2, 4)
    tick(5, 2, 4, 1)
    fw.call(0x0802b8dc, config, runtime, 7, 42)
    assert struct.unpack("<Q", read(player + 16, 8))[0] == (1 << 42) | (1 << 17)
    fw.call(0x0802bb5c, config, runtime, 7, 17)
    tick(3, 2, 0, 1)
    tick(2, 3, 0)
    tick(19, 3, 0)
    tick(1, 2, 4)
    fw.call(0x0802bb5c, config, runtime, 7, 42)
    tick(1, 0, 0)

    start(2, steps)
    tick(1, 2, 4)
    fw.call(0x0802b9b8, config, runtime, 7)
    tick(5, 2, 4, 1)
    tick(5, 0, 0)

    start(3, [(0, 0, 1, 9)])
    tick(1, 2, 0, 1)
    tick(100, 2, 0, 1)
    fw.call(0x0802b9b8, config, runtime, 7)
    tick(1, 0, 0)
    print("Macro ownership, timed steps, repeat delay, hold and cancellation passed")


def check_engine(fw):
    runtime, config = 0x20007840, 0x20009a00
    calls = []
    fw.stub(0x0802c740, lambda: None, 0)
    fw.stub(0x08028eec, lambda: calls.append("clear"), 0)
    fw.stub(0x0802d2d8, lambda: calls.append("curves"), 0)
    fw.stub(0x08029860, lambda cfg, data, size: int(size == 24 and cfg == config), 3)
    assert fw.call(0x080283b8, BUFFER, 24) == 1
    for _ in range(2):
        assert fw.call(0x08028208, limit=8000) == 0
    assert calls == ["clear", "curves"]
    assert struct.unpack_from("<IB3xHH4xB", fw.cpu.mem_read(config, 48), 4) == (5, 1, 300, 200, 1)
    for data, size, expected in [(0, 20, 2), (BUFFER, 0, 6), (BUFFER, 23, 5), (BUFFER, 24, 0)]:
        assert fw.call(0x080283b8, data, size) == expected
    for keys in [0x123, 0x45000, 0x45001, 0]:
        fw.cpu.mem_write(BUFFER + 8, struct.pack("<I", keys))
        fw.call(0x080288a4, BUFFER)
        assert fw.cpu.mem_read(runtime + 6, 24 * 8)[::8] == bytes((keys >> i) & 1 for i in range(24))

    fw.cpu.mem_write(BUFFER, b"\xcc" * 66)
    fw.call(0x0802b2d4, BUFFER)
    result = bytes(fw.cpu.mem_read(BUFFER, 66))
    assert result[:14] == b"\xcc" * 14
    assert result[14:] == bytes(23) + b"\xff" + bytes(7) + b"\xcc" + bytes(19) + b"\xcc"
    print("Mapping initialization, load status, input sampling and output reset passed")


def check_engine_output(fw):
    process = 0x080283ec
    frame = bytearray(72)
    result = bytearray(66)
    samples = []

    def step(inp, out, elapsed):
        assert fw.cpu.mem_read(out, 66) == bytes(66)
        samples.append((struct.unpack("<4hI2H6h4B", fw.cpu.mem_read(inp, 32)), elapsed))
        fw.cpu.mem_write(out, bytes(result))
        return status

    def report():
        fw.cpu.mem_write(BUFFER, bytes(frame))
        assert fw.call(process, BUFFER, 0) == status
        return bytes(fw.cpu.mem_read(BUFFER + 58, 14))

    fw.stub(0x08028264, step, 3)
    assert fw.call(process, 0, 1) == 2
    status = 5
    frame[38:] = b"\xcc" * 34
    order = (4, 5, 7, 8, 10, 11, 6, 9, 14, 15, 0, 2, 3, 1, *range(16, 24))
    for bit in range(32):
        struct.pack_into("<I", frame, 0, 1 << bit)
        report()
        data, elapsed = samples[-1]
        assert elapsed == 1
        assert data[4] == (1 << order.index(bit) if bit in order else 0)
        assert fw.cpu.mem_read(BUFFER + 38, 34) == frame[38:]

    status = 0
    frame[:] = bytes(72)
    struct.pack_into("<4h2HB", frame, 6, -1, 2, -3, 4, 511, 1023, 1)
    struct.pack_into("<6hB4B", frame, 20, -5, 6, -7, 8, -9, 10, 1, 11, 12, 13, 14)
    struct.pack_into("<4h3H", result, 0, 1, -2, 3, -4, 0xabcd, 55, 66)
    result[14:18] = bytes((4, 5, 6, 7))
    result[24:27] = bytes((4, 2, 0x96))  # Four keys, Shift, packed mouse buttons.
    struct.pack_into("<3bB3b", result, 34, 90, -80, 70, 103, 60, -70, 80)
    result[52:60] = bytes((17, 18, 19, 20, 1, 1, 1, 1))
    assert report() == struct.pack("<6BhhbBH", 22, 2, 4, 5, 6, 0x16, 150, -150, 127, 0, 8)
    assert samples[-1][0] == (-1, 2, -3, 4, 0, 511, 1023, -5, 6, -7, 8, -9, 10, 11, 12, 13, 14)
    assert struct.unpack("<H4h2H5B", fw.cpu.mem_read(BUFFER + 38, 19)) == (
        0xabcd, 1, -2, 3, -4, 55, 66, 17, 18, 19, 20, 1)

    # A release sends one empty report for each previously active class.
    result[:] = bytes(66)
    frame[18] = frame[32] = 0
    assert report() == bytes((22,)) + bytes(13)
    assert samples[-1][0] == (0,) * 13 + (11, 12, 13, 14)
    assert report() == bytes(14)
    # The radio sends the consumer and system groups as HID reports 4 and 5.
    for code in (*range(13), *range(100, 113)):
        group = 8 if code < 8 else 16
        consumer = 1 << code if code < 8 else 0
        system = 1 << (code % 100) if code >= 8 else 0
        result[37] = code
        result[58] = 1
        assert report() == bytes([group]) + bytes(10) + struct.pack("<BH", consumer, system)
        result[58] = 0
        assert report() == bytes([group]) + bytes(13)
        assert report() == bytes(14)
    print("Button order, engine input, keyboard, mouse and media releases passed")


def check_engine_step(fw):
    step, ready, runtime = 0x08028264, 0x2000783d, 0x20007840
    frame, result = BUFFER, BUFFER + 64
    assert fw.call(step, frame, result, 1) == 1
    fw.cpu.mem_write(ready, b"\1")
    assert fw.call(step, 0, result, 1) == fw.call(step, frame, 0, 1) == 2
    assert fw.call(step, frame, result, 0) == 3

    calls = []
    mapped = 0
    fw.stub(0x0802c72c, lambda: mapped, 0)
    fw.stub(0x080288a4, lambda data: calls.append(("keys", data)), 1)
    for address, stage in [(0x080288e4, "curves"), (0x080288e8, "actions"), (0x0802c860, "gyro")]:
        fw.stub(address, lambda *args, stage=stage: calls.append((stage, *args)), 3)

    def tick(address, active):
        calls.clear()
        fw.cpu.mem_write(address, b"\1")
        fw.cpu.mem_write(result, b"\xcc" * 66)
        assert fw.call(step, frame, result, 17) == 0
        fw.cpu.mem_write(address, b"\0")
        if active:
            assert calls == [("keys", frame)] + [
                (stage, frame, result, 17) for stage in ("curves", "actions", "gyro")
            ]
        else:
            assert not calls and fw.cpu.mem_read(result, 66) == bytes(66)

    # Accelerometer samples alone do not wake the engine.
    fw.cpu.mem_write(runtime + 768, struct.pack("<I", 0xfffffff8))
    for byte in range(32):
        tick(frame + byte, byte not in range(22, 28))
    assert struct.unpack("<I", fw.cpu.mem_read(runtime + 768, 4))[0] == 32 * 17 - 8
    for key in range(24):
        for field in range(4, 8):
            tick(runtime + key * 8 + field, True)
        tick(runtime + 192 + key, True)
    for slot in range(4):
        tick(runtime + 233 + slot * 32, True)
        tick(runtime + 236 + slot * 32, True)
    for offset in (361, 385, 664, *range(722, 731)):
        tick(runtime + offset, True)
    mapped = 1
    tick(frame + 22, True)
    print("Mapping idle frames, held keys, macros, pending output and clock wrap passed")


def check_action_stages(fw):
    runtime, layer, config = 0x20007840, 0x2000859c, 0x20009a00
    events = runtime + 408
    calls = []

    def zones(cfg, rt, frame, result, elapsed):
        assert (cfg, rt, frame, result, elapsed) == (config, runtime, BUFFER, BUFFER + 64, 17)
        calls.append("zones")
        # A zone can both enqueue an event and start a macro on this tick.
        fw.cpu.mem_write(events + 256, b"\1")
        fw.cpu.mem_write(runtime + 233, b"\1")

    def switch():
        calls.append("switch")
        return changed

    def bindings():
        calls.append("bindings")
        if "clear" in calls:
            # Replaying a held button in the new layer can start turbo.
            fw.cpu.mem_write(runtime + 385, b"\1")

    fw.stub(0x0802d008, zones, 5)
    fw.stub(0x0802bf84, switch, 0)
    fw.stub(0x0802b620, bindings, 0)
    fw.stub(0x0802a6f4, lambda: 4, 0)
    for address, name in [(0x0802a928, "buttons"), (0x0802ab94, "events"), (0x0802aaf8, "clear"),
                          (0x0802ab40, "filter"), (0x0802ba44, "macros"),
                          (0x0802bc10, "turbo"), (0x0802c770, "mask"), (0x08030230, "merge")]:
        fw.stub(address, lambda name=name: calls.append(name), 0)

    def tick(expected, *, version=9, features=0, offset=None, modifier=False):
        fw.cpu.mem_write(config + 4, struct.pack("<I", version))
        fw.cpu.mem_write(layer, bytes([1, int(modifier)]))
        fw.cpu.mem_write(layer + 40, bytes([features]))
        fw.cpu.mem_write(runtime, bytes(776))
        if offset is not None:
            fw.cpu.mem_write(runtime + offset, b"\1")
        calls.clear()
        fw.call(0x080288e8, BUFFER, BUFFER + 64, 17)
        assert calls == (expected + " mask merge").split(), calls

    changed = 0
    tick("")
    tick("", features=1)
    tick("events switch", offset=664)
    for offset in (220, 224, 228):
        tick("buttons bindings", features=1, offset=offset)
    for feature in (64, 128):
        tick("zones", features=feature)
        tick("zones events macros turbo", version=10, features=feature)
        tick("buttons zones bindings", features=feature | 1, offset=220)
    for offset in (233, 236, 329, 332, 361, 385):
        tick("", offset=offset)
        tick("macros turbo", features=20, offset=offset)
    tick("buttons bindings switch", modifier=True, offset=220)
    changed = 1
    replay = "switch clear buttons bindings filter events"
    tick(replay, modifier=True)
    assert fw.cpu.mem_read(runtime + 2 * 8 + 6, 1) == b"\1"
    tick(replay + " macros turbo", modifier=True, version=10)
    tick("buttons zones bindings " + replay, modifier=True, features=65, offset=220)
    tick("buttons zones bindings events " + replay + " macros turbo",
         modifier=True, features=65, offset=220, version=10)
    print("Mapping stage order, same-tick zone effects, timer gating and layer replay passed")


def check_merge(fw):
    runtime, layer = 0x20007840, 0x2000859c
    actions = runtime + 666
    write, read = fw.cpu.mem_write, fw.cpu.mem_read
    write(runtime, bytes(776))
    write(layer, bytes(44))
    write(BUFFER, bytes(66))

    def merge():
        fw.call(0x20002260, runtime, BUFFER)
        return read(BUFFER, 66)

    # Plain buttons skip the extra reports. Mask consumed and non-gamepad bits.
    write(runtime + 220, struct.pack("<I", 0x10003))
    write(layer + 12, struct.pack("<I", 1))
    assert merge()[8:10] == b"\2\0"

    # A binding and an active macro can hold additional buttons.
    write(runtime + 216, struct.pack("<I", 4))
    write(layer + 40, b"\x10")
    write(runtime + 233, b"\1")
    write(runtime + 240, struct.pack("<I", 8))
    write(runtime + 272, struct.pack("<I", 16))
    assert merge()[8:10] == b"\x0e\0"

    # The curve stage has already contributed mouse movement and rumble.
    write(layer + 36, struct.pack("<I", 0x78e))
    write(BUFFER + 26, b"\1")
    write(BUFFER + 34, struct.pack("<bbb", 120, -120, 7))
    write(BUFFER + 52, bytes([15, 90, 3, 4]))
    write(BUFFER + 56, bytes([0, 1, 0, 0, 1]))
    write(actions + 27, b"\1")
    write(actions + 34, struct.pack("<bbbB", 20, -20, -9, 42))
    write(actions + 38, struct.pack("<5b", 19, -19, 0, -2, 3))
    write(actions + 48, struct.pack("<HBB", 999, 60, 30))
    write(actions + 56, bytes([0, 1, 1, 1, 0, 1, 0, 0, 1]))
    result = merge()
    assert result[26:28] == b"\1\1"
    assert struct.unpack_from("<bbbB", result, 34) == (127, -128, -2, 42)
    assert result[52:56] == bytes([60, 90, 3, 4])
    assert struct.unpack_from("<hh", result) == (-512, 768)
    assert struct.unpack_from("<H", result, 12)[0] == 999
    assert result[38:40] == b"\0\0"
    assert merge()[38:40] == b"\1\xff"
    print("Consumed buttons, macro holds, mouse accumulation and analog overrides passed")


def check_timers(fw):
    queue = BUFFER + 408
    held = BUFFER + 216
    for kind, delay in [(1, 10), (2, 30), (20, 0), (21, 0)]:
        assert fw.call(0x0802ab04, queue, kind, 5, 1, delay)
    for delta, down, pending in [(9, 0, 4), (1, 1, 3), (0, 1, 3), (25, 0, 2)]:
        fw.call(0x0802ab94, queue, BUFFER, 0, delta)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", down << 5)
        assert fw.cpu.mem_read(queue + 256, 1)[0] == pending
    assert fw.cpu.mem_read(queue, 16)[::8] == bytes([20, 21])

    fw.cpu.mem_write(0x20009a04, struct.pack("<I", 10))
    for source in [0, 63, 31, 0]:
        fw.call(0x0802bcd4, 3, 0, BUFFER, source)
    owners, = struct.unpack("<Q", fw.cpu.mem_read(BUFFER + 368, 8))
    assert owners == (1 << 63) | (1 << 31) | 1
    fw.call(0x0802bcd4, 5, 2, BUFFER, 4)
    fw.call(0x0802bcd4, 7, 2, BUFFER, 2)
    for delta, mask in [(0, 40), (9, 40), (1, 32), (10, 8), (10, 0), (10, 40)]:
        fw.call(0x0802bc10, BUFFER, delta)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", mask)
    for source, remaining in [(31, (1 << 63) | 1), (63, 1), (63, 1), (0, 0)]:
        fw.call(0x0802bda4, 3, BUFFER, source)
        assert fw.cpu.mem_read(BUFFER + 368, 8) == struct.pack("<Q", remaining)
        assert fw.cpu.mem_read(held, 4) == struct.pack("<I", 40 if remaining else 32)
    fw.call(0x0802bda4, 5, BUFFER, 64)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    fw.cpu.mem_write(0x20009a04, struct.pack("<I", 9))
    fw.call(0x0802bcd4, 3, 1, BUFFER, 2)
    fw.call(0x0802bda4, 3, BUFFER, 5)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    fw.call(0x0802bcd4, 5, 1, BUFFER, 2)
    fw.call(0x0802bc8c, BUFFER)
    assert fw.cpu.mem_read(held, 4) == bytes(4)
    print("Timed releases, layer events, shared turbo owners and both auto-fire timers passed")


def check_zone_sizes(fw):
    cursor = BUFFER + 256
    for version in (7, 8, 10):
        action = 3 if version < 8 else 4
        trigger = b"\x01\x04" + bytes(4 * (action + 2))
        stick = b"\x01" + bytes(2 + 8 * (action + 3))
        data = 2 * trigger + 2 * stick
        fw.cpu.mem_write(BUFFER, data)
        for length in range(len(data) + 1):
            fw.cpu.mem_write(cursor, bytes(4))
            status = fw.call(0x08029cac, BUFFER, length, cursor, version)
            assert status == (0 if length == len(data) else 0xfffffffc)
            offset, = struct.unpack("<I", fw.cpu.mem_read(cursor, 4))
            assert offset <= length
        assert offset == len(data)
    print("Trigger and stick zone sizes and truncated lists passed")


def check_trigger_zones(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    rt, out, triggers = BUFFER, BUFFER + 800, BUFFER + 960
    bindings = 0x2000859c + 5188
    version = 0x20009a04

    def scan(left, right=0):
        write(out + 10, struct.pack("<HH", left, right))
        fw.call(0x0802d008, 0, rt, 0, out, 4, limit=8000)

    # Move from zone 0 to 1 and back. A held zone must not press the key twice.
    write(triggers, bytes([6, 80, 0, 7, 0, 0, 85, 255, 0, 9, 0, 0]))
    write(bindings, struct.pack("<B3xIB", 1, triggers, 2))
    for value, active, buttons in [(23, 0, 0), (44, 1, 128), (340, 1, 128), (1023, 2, 512),
                                   (1023, 2, 512), (300, 1, 128), (0, 0, 0)]:
        scan(value)
        assert read(rt + 762, 1)[0] == active
        assert read(rt + 216, 4) == struct.pack("<I", buttons)

    # Two trigger zones can share one turbo channel starting with XMUL 10.
    write(triggers, bytes([6, 255, 10, 7, 25, 0]))
    write(bindings, struct.pack("<B3xIBB2xIB", 1, triggers, 1, 1, triggers, 1))
    for v in (9, 10):
        write(version, struct.pack("<I", v))
        for left, right, mask in [(900, 0, 1), (900, 800, 17), (0, 900, 16), (0, 0, 0)]:
            scan(left, right)
            owners = mask << 24 if v == 10 else 0
            assert read(rt + 368, 8) == struct.pack("<Q", owners)
    print("Trigger transitions, hysteresis, shared turbo owners and releases passed")


def check_stick_zones(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    rt, out, sticks = BUFFER, BUFFER + 800, BUFFER + 960
    bindings = 0x2000859c + 5188

    def scan(x, y, right=0):
        write(out, struct.pack("<4h", x, y, 0, right))
        fw.call(0x0802d008, 0, rt, 0, out, 4, limit=8000)

    # At 45 degrees, movement in the up and right sectors adds and saturates.
    write(sticks, bytes([0, 2, 1, 255, 0, 40, 90, 166, 0, 1, 255, 3, 40, 70, 176, 0]))
    write(bindings + 17, struct.pack("<B2xI", 1, sticks))
    for x, y, mask, dx, dy in [(20000, 0, 2, 70, -80), (20000, 20000, 3, 127, -128),
                               (0, 20000, 1, 90, -90), (0, 0, 0, 0, 0)]:
        scan(x, y)
        assert read(rt + 764, 2) == struct.pack("<H", mask)
        assert read(rt + 704, 2) == struct.pack("<bb", dx, dy)
        assert read(rt + 725, 1)[0] == bool(mask)

    # Releasing movement clears fractional pixels but preserves other analog actions.
    for flag in (706, 716, 717, 727, 728, 729, 730):
        scan(20000, 0)
        write(rt + 750, struct.pack("<hh", 10, -20))
        write(rt + flag, b"\x01")
        scan(0, 0)
        assert read(rt + 750, 4) == bytes(4)
        assert read(rt + 704, 2) == bytes(2)
        assert read(rt + 725, 1) == b"\x01"
        write(rt + flag, b"\x00")

    # Left and right sticks use separate slots even when sharing one turbo action.
    write(0x20009a04, struct.pack("<I", 10))
    write(sticks, bytes([0, 1, 1, 255, 0, 10, 7, 25, 0]))
    write(bindings + 24, struct.pack("<B3xI", 1, sticks))
    for left, right, mask in [(20000, 0, 1), (20000, 20000, 257), (0, 20000, 256), (0, 0, 0)]:
        scan(0, left, right)
        assert read(rt + 368, 8) == struct.pack("<Q", mask << 32)
    print("Stick zone overlap, movement saturation, release and turbo ownership passed")


def check_geometry(fw):
    for maximum, margin in [(255, 5), (1023, 20)]:
        previous = 0
        for value in [0, margin, margin + 1, maximum, maximum - 1, maximum - 2 * margin, 0]:
            expected = min(max(previous, value - margin), value + margin)
            previous = fw.call(0x0802d104, value, previous, margin, maximum)
            assert previous == expected

    # Each bit represents one direction, starting with up, down, left and right.
    # At the boundary both adjacent directions can be active.
    vectors = [
        (0, 0, 0, 0, 0),
        (0, 32767, 1, 1, 1),
        (-32768, 0, 4, 4, 4),
        (0, -32768, 2, 2, 2),
        (1000, 403, 8, 8, 8),
        (1000, 404, 8, 8 | 32, 8 | 1),
        (1000, 405, 8, 32, 8 | 1),
        (-1000, 1000, 4 | 1, 16, 4 | 1),
        (-1000, -1001, 2, 64, 4 | 2),
        (1000, -2355, 2, 128, 8 | 2),
        (1000, -2356, 2, 128 | 2, 8 | 2),
        (1000, -2357, 2, 2, 2),
    ]
    for x, y, *masks in vectors:
        small, large = sorted([abs(x), abs(y)])
        radius = min(32767, large + small // 2)
        axes = x & 0xffffffff, y & 0xffffffff
        assert fw.call(0x0802d138, *axes) == radius * 255 // 32767
        for mode, expected in enumerate(masks + [0]):
            actual = sum(fw.call(0x0802d174, *axes, mode, i) << i for i in range(9))
            assert actual == expected
    print("Stick magnitude, sector boundaries and analog hysteresis passed")


def check_layer_switch(fw):
    layer, runtime, queue = 0x2000859c, BUFFER + 64, BUFFER + 1024
    state, out = runtime + 8 * 13, BUFFER + 1408
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    selected = []

    def select(index):
        selected.append(index)
        return index != 3

    def switch():
        return fw.call(0x0802bf84, BUFFER, runtime, queue, BUFFER + 1344, out, limit=10000)

    fw.stub(0x08029c74, select, 1)
    for event, leave_edge in ((20, 3), (21, 1)):
        selected.clear()
        # Ignore unrelated and invalid entries. Layer 3 fails to load, so try layer 2.
        entries = [(1, 2), (event, 4), (event, 0), (event, 3), (event, 2), (event, 1)]
        write(queue, b"".join(struct.pack("<BBB5x", kind, code, 13) for kind, code in entries))
        write(queue + 256, bytes([len(entries)]))
        write(state + 4, bytes([1, 1, 1, 1]))
        write(out, b"\xff" * 66)
        assert switch() == 1
        assert selected == [3, 2]
        assert read(layer, 2) == bytes([2, event - 19])
        assert read(layer + 6, 1)[0] == 13
        assert read(queue + 256, 1)[0] == 0
        assert read(out, 14) == b"\xff" * 14
        assert read(out + 14, 23) == bytes(23) and read(out + 37, 1)[0] == 0xff
        assert read(out + 56, 9) == bytes(9)
        # The caller must sample the physical keys again after changing layers.
        assert read(state, 8) == bytes(8)
        for edge in (0, 2, 4 - leave_edge, leave_edge):
            write(state + 5, bytes([edge]))
            assert switch() == (edge == leave_edge)
        assert selected == [3, 2, 0]
        assert read(layer, 1)[0] == 0 and read(layer + 6, 1)[0] == 24
    print("Held and toggled layers, failed selection, queue and button reset passed")


def check_modifiers(fw):
    read, write = fw.cpu.mem_read, fw.cpu.mem_write
    layer = 0x2000859c
    keys = layer + 5164

    # A pure shift, layer change or motion modifier must leave the source visible.
    inputs = [(1, [20]), (2, [21, 46]), (5, [20, 0]), (6, []), (23, [10]), (24, [1]), (5, [46])]
    write(keys, bytes([255]) * 24)
    for i, (source, actions) in enumerate(inputs):
        entry = layer + 44 + 27 * i
        write(entry, bytes([source, len(actions)]))
        for j, kind in enumerate(actions):
            write(entry + 3 + 5 * j, bytes([kind]))
    for count, used in [(len(inputs), {5, 23}), (3, {5}), (0, set())]:
        write(layer + 2, struct.pack("<H", count))
        fw.call(0x08028c08)
        assert read(layer + 12, 4) == struct.pack("<I", sum(1 << n for n in used))
        assert read(keys, 24) == bytes(255 if n in used else 191 for n in range(24))

    # Collect both action categories and the engine stages required for each type.
    groups = [([0], 1), ([1], 32), ([2], 32), ([3], 32), ([10], 4), ([20, 21], 8),
              ([30], 16), ([40, 41], 32), ([42, 43], 32), ([44, 45], 32), ([46], 32)]
    flags = {kind: (1 << i, feature)
             for i, (types, feature) in enumerate(groups) for kind in types}
    for kind in range(256):
        category, feature = flags.get(kind, (0, 0))
        write(layer + 36, struct.pack("<IB", 0x80000000, 2))
        write(BUFFER, bytes([kind]))
        fw.call(0x08028db0, BUFFER)
        assert read(layer + 36, 5) == struct.pack("<IB", 0x80000000 | category, 2 | feature)
    print("Modifier passthrough, consumed buttons and action feature masks passed")


def check_binding_edits(fw):
    button, turbo, stick = 0x0802a62c, 0x0802a648, 0x0802a664
    size = BUFFER + 3072
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def edit(data, function, *args, expected=None, status=0, limit=2048):
        write(BUFFER, data)
        write(size, struct.pack("<I", len(data)))
        assert fw.call(function, BUFFER, size, limit, *args, limit=50000) == status & 0xffffffff
        result = data if expected is None else expected
        assert read(size, 4) == struct.pack("<I", len(result))
        assert read(BUFFER, len(result)) == result

    for version in (5, 7, 8, 10):
        header = b"XMUL" + bytes([version]) + bytes(19) + bytes([2, 0, 0, 0])
        width = 4 if version >= 8 else 3
        macro = bytes([2, 3, 4, 5, 2, 0]) + bytes(range(2 * (width + 3)))
        zones = bytes([1, 1]) + bytes(width + 2) + bytes(3) if version >= 7 else b""

        def entry(source, kind, code, flags=0):
            return bytes([source, 1, 0, 0, 0, kind, code, flags]) + bytes(version >= 8)

        def profile(*entries, with_macro=True):
            first = struct.pack("<BBHHH", 0, 3, len(entries), int(with_macro), 7)
            second = struct.pack("<BBHHH", 1, 4, 1, 0, 3) + entry(5, 0, 10) + zones
            extras = (macro if with_macro else b"") + zones
            return header + first + b"".join(entries) + extras + second + b"\xff\0"

        other = entry(3, 0, 2)
        key = entry(5, 0, 1, 4)
        base = profile(other)
        larger = profile(other, key)
        edit(profile(with_macro=False), button, 5, 1, 4, expected=profile(key, with_macro=False))
        edit(base, button, 5, 1, 4, expected=larger, limit=len(larger))
        edit(base, button, 5, 1, 4, limit=len(larger) - 1, status=-2)
        edit(profile(key, other, key), turbo, 5, 7, expected=profile(other, entry(5, 10, 7, 5)))
        for axis in range(8):
            x, y = ((0, 127), (0, 129), (129, 0), (127, 0))[axis % 4]
            edit(larger, stick, 5, axis, expected=profile(other, entry(5, 42 + axis // 4, x, y)))
        edit(base, stick, 5, 8, status=-5)
        edit(base, turbo, 24, 0, status=-5)
        edit(profile(*([other] * 32)), turbo, 5, 0, status=-2)
        for length in range(28, 36 + len(other) + len(macro) + len(zones)):
            edit(base[:length], button, 5, 1, 0, status=-4)

    edit(bytes(28), turbo, 5, 0, status=-1)
    edit(b"XMUL" + bytes([5]) + bytes(23), turbo, 5, 0, status=-3)
    print("XMUL binding insertion, replacement, layer preservation and limits passed")


def check_binding(fw):
    binding = BUFFER + 1024
    target = binding + 4
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def query(data, expected, button=5, status=0):
        write(BUFFER, data)
        for result in (target, 0):
            write(binding, b"?" * 5)
            assert fw.call(0x0802a398, BUFFER, len(data), button, binding, result) == status & 0xffffffff
            kind, code = expected
            assert read(binding, 5) == struct.pack("<IB", kind, code if result else ord("?"))

    for version in (5, 7, 8, 10):
        header = b"XMUL" + bytes([version]) + bytes(19) + bytes([1, 0, 0, 0])

        def record(*groups):
            packet = header + struct.pack("<BBHHxx", 0, 0, len(groups), 0)
            for source, actions in groups:
                packet += bytes([source, len(actions), 0, 0])
                for action in actions:
                    packet += bytes([0, *action]) + bytes(version >= 8)
            return packet

        none = (0, 255)
        query(record(), none)
        query(record((5, [])), none)
        query(record((4, [(0, 1, 0)])), none)
        query(record((5, [(0, 14, 0)])), (1, 255))
        for side in range(2):
            for index, (x, y) in enumerate(((0, 1), (0, 128), (255, 0), (127, 0))):
                query(record((5, [(42 + side, x, y)])), (4, 4 * side + index))
            for x, y in [(0, 0), (1, 2)]:
                query(record((5, [(42 + side, x, y)])), (3, 255))

        # A diagonal or a neutral axis must not erase a previous direction.
        axes = (5, [(42, 0, 1), (43, 128, 0)])
        query(record(axes, (5, [(42, 255, 1), (43, 0, 0)])), (4, 6))
        query(record(axes, (5, [(42, 127, 0)])), (4, 3))

        # The last valid ID wins within the highest-priority action class.
        keys = (5, [(1, 2, 0), (0, 7, 0), (42, 3, 0)])
        query(record(keys), (1, 7))
        turbo = (5, [(10, 1, 0), (10, 4, 0), (10, 15, 0)])
        packet = record(turbo, keys)
        query(packet, (2, 4))
        for n in range(1, len(packet)):
            query(packet[:n], none, status=-1 if n < 28 else -4)
    query(bytes(28), none, status=-1)
    query(b"XMUL" + bytes(24), none, status=-3)
    assert fw.call(0x0802a398, BUFFER, 28, 24, binding, target) == 0xfffffffb
    print("XMUL binding priority, stick directions and optional target passed")


def check_grip_curves(fw):
    size = BUFFER + 3072
    read, write = fw.cpu.mem_read, fw.cpu.mem_write

    def edit(data, limit, want, expected=None):
        write(BUFFER, data)
        write(size, struct.pack("<I", len(data)))
        assert fw.call(0x0802a610, BUFFER, size, limit, 73, limit=50000) == want & 0xffffffff
        result = data if expected is None else expected
        assert read(size, 4) == struct.pack("<I", len(result))
        assert read(BUFFER, len(result)) == result

    pair = b"".join(bytes([key, 12, 1, 0, 0, 255, 73]) + bytes(7) for key in (8, 9)) + b"\xff\0"
    keep = bytes([1, 2, 3, 4])
    old = bytes([9, 1, 5]) + keep + bytes([8, 0, 9, 0, 255, 0, 2, 0])
    for version in range(6, 11):
        header = b"XMUL" + bytes([version]) + bytes(19)
        empty = header + bytes(4)
        edit(empty, 58, 0, empty + pair)
        width = 4 if version >= 8 else 3
        entries = bytes([2, 1, 0, 0]) + bytes(width + 1)
        macro = bytes([0, 0, 0, 0, 2, 0]) + bytes(2 * (width + 3))
        zones = bytes([1, 2]) + bytes(2 * (width + 2)) + bytes(3) if version >= 7 else b""
        layer = struct.pack("<BBHHxx", 0, 0, 1, 1) + entries + macro + zones
        prefix = header + bytes([2, 0, 0, 0]) + layer * 2
        for n in range(28, len(prefix)):
            edit(prefix[:n], 2048, -4)
        expected = prefix + keep + pair
        edit(prefix + old, len(expected), 0, expected)
        edit(prefix + old, len(expected) - 1, -2)
        edit(prefix + keep + b"\x03\x0a\0", 2048, 0, expected)

    edit(empty[:27], 2048, -1)
    edit(bytes(28), 2048, -1)
    edit(b"XMUL" + bytes([5]) + bytes(23), 2048, -3)
    edit(empty + (bytes([1, 254]) + bytes(254)) * 8, 3000, -2)
    print("XMUL grip insertion, replacement, capacity and truncated layers passed")


def check_load_mapping(fw):
    config, layer = BUFFER + 1024, 0x2000859c
    write, read = fw.cpu.mem_write, fw.cpu.mem_read
    curves, reset = [], []
    fw.stub(0x0802eee4, lambda: 0, 0)
    fw.stub(0x0802ee14, lambda: 0, 0)
    curves_ok = False
    fw.stub(0x0802dbf0, lambda *args: curves.append(args) or curves_ok, 3)
    fw.stub(0x0802bed0, lambda *args: reset.append(args), 5)
    fw.stub(0x0802d308, lambda: None, 0)

    def load(payload):
        write(BUFFER, payload)
        write(config, b"?" * 48)
        return fw.call(0x08029860, config, BUFFER, len(payload), limit=80000)

    for version in range(5, 10):
        width = 3 if version < 8 else 4
        header = b"XMUL" + struct.pack("<IB3sHH4s", version, 1, b"abc", 310, 420, b"defg")
        header += bytes(4)
        action = bytes([1, 42, 3, 12])[:width]
        activator = bytes([5, 2, 0, 0]) + (b"\x02" + action) * 2
        macro = bytes([3, 0, 4, 1, 3, 0]) + (b"\x01" + action + b"\x03\x02") * 3
        trigger = bytes([1, 3]) + (bytes([2, 10]) + action) * 3
        stick = bytes([1, 0, 2]) + (bytes([10, 90, 4]) + action) * 8
        zones = (trigger + bytes(1) + stick + bytes(1)) if version >= 7 else b""
        first = struct.pack("<BBHHxx", 0, 0, 1, 1) + activator + macro + zones
        second = bytes([1]) + bytes(11 if version >= 7 else 7)
        data = header + bytes([2, 0, 0, 0]) + first + second
        for n in range(len(data)):
            assert not load(data[:n])
        assert not load(header + bytes([5, 0, 0, 0]))
        assert not curves and not reset
        assert load(data + bytes(2))
        assert curves == ([(BUFFER, len(data), len(data) + 2)] if version >= 6 else [])
        assert reset == [(config, 0x20007840, 0, 0, 0)]
        expected = header[:20] + struct.pack("<B3x6I", 2, BUFFER, len(data),
                                             BUFFER + 28, BUFFER + 28 + len(first), 0, 0)
        assert read(config, 48) == expected == read(0x20009a00, 48)
        # Reloading a different layer must discard the expanded keys and macros.
        padded = action.ljust(4, b"\0")
        assert read(layer, 6) == struct.pack("<BBHH", 0, 0, 1, 1)
        assert read(layer + 8, 8) == struct.pack("<II", 1 << 5, 1 << 5)
        assert read(layer + 44, 12) == bytes([5, 2]) + (b"\x02" + padded) * 2
        assert read(layer + 908, 14) == macro[:6] + b"\x01" + padded + b"\0\x03\x02"
        if version >= 7:
            lt, left = struct.unpack("<I12xI", read(layer + 5192, 20))
            assert read(lt, 18) == (bytes([2, 10]) + padded) * 3
            assert read(left, 16) == bytes([0, 2]) + (bytes([10, 90, 4]) + padded) * 2
        assert fw.call(0x08029c74, 1, limit=80000)
        assert read(layer, 6) == bytes([1]) + bytes(5)
        assert read(layer + 44, 27) == bytes(27)
        assert read(layer + 908, 262) == bytes(262)
        assert not fw.call(0x08029c74, 2)
        assert fw.call(0x08029c74, 0, limit=80000)
        assert read(layer + 44, 12) == bytes([5, 2]) + (b"\x02" + padded) * 2
        assert load(header + bytes(4))
        assert read(config + 20, 28) == struct.pack("<B3xII16x", 1, BUFFER, 28)
        curves.clear()
        reset.clear()

    # Version 10 requires a terminator and rejects a failed curve load.
    header = b"XMUL" + bytes([10, 0, 0, 0, 1]) + bytes(15)
    packet = header + bytes([1, 0, 0, 0]) + bytes(12)
    assert not load(packet)
    assert not curves
    assert not load(packet + b"\xff\0")
    assert curves == [(BUFFER, len(packet), len(packet) + 2)]
    assert not reset
    curves_ok = True
    assert load(packet + b"\xff\0")
    assert reset == [(config, 0x20007840, 0, 0, 0)]
    print("XMUL layer switching, action widths, macros, zones and truncated records passed")


def check_layer(fw):
    layer = 0x2000859c
    fw.cpu.mem_write(layer, b"\xff" * 5220)
    fw.call(0x08028eec, limit=80000)
    assert fw.cpu.mem_read(layer, 5220) == bytes(6) + b"\x18" + bytes(5213)
    assert fw.call(0x0802bec0, BUFFER, BUFFER + 64) == layer
    assert not fw.call(0x0802bec0, 0, BUFFER + 64)

    fw.cpu.mem_write(BUFFER, b"XMUL" + bytes(12))
    for version in range(5, 10):
        fw.cpu.mem_write(BUFFER + 4, bytes([version]))
        assert fw.call(0x08028ca8, BUFFER, 16)
    fw.cpu.mem_write(BUFFER + 4, bytes([10, 0, 1]))
    assert not fw.call(0x08028ca8, BUFFER, 16)

    for count in (0, 5):
        assert not fw.call(0x08028d28, BUFFER, count, 4)
    base = 0x20007b50
    for i in range(34):
        width = 3 if i < 32 else 4
        raw = bytes(range(1, 3 + width))
        fw.cpu.mem_write(BUFFER, raw * 3)
        entry = fw.call(0x08028d28, BUFFER, 3, width)
        assert entry == base + (i % 32) * 24
        assert fw.cpu.mem_read(entry, 24) == raw.ljust(6, b"\0") * 3 + bytes(6)
    print("Layer defaults, XMUL header and three- and four-byte trigger actions passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_requests(Firmware(elf))
    check_frames(Firmware(elf))
    check_feedback(Firmware(elf))
    check_buttons(Firmware(elf))
    check_gestures(Firmware(elf))
    check_gesture_bindings(Firmware(elf))
    check_actions(Firmware(elf))
    check_mapped_actions(Firmware(elf))
    check_activation(Firmware(elf))
    check_macros(Firmware(elf))
    check_engine(Firmware(elf))
    check_engine_output(Firmware(elf))
    check_engine_step(Firmware(elf))
    check_action_stages(Firmware(elf))
    check_merge(Firmware(elf))
    check_timers(Firmware(elf))
    check_zone_sizes(Firmware(elf))
    check_geometry(Firmware(elf))
    check_trigger_zones(Firmware(elf))
    check_stick_zones(Firmware(elf))
    check_modifiers(Firmware(elf))
    check_load_mapping(Firmware(elf))
    check_grip_curves(Firmware(elf))
    check_binding(Firmware(elf))
    check_binding_edits(Firmware(elf))
    check_layer(Firmware(elf))
    check_layer_switch(Firmware(elf))
