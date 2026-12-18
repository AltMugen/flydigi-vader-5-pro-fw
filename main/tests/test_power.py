"""Check the power policy with a simulated clock and backup register."""
import itertools
import sys
from pathlib import Path

from test_command import BUFFER, PACKET, Firmware


def check_policy(fw):
    for minutes in range(256):
        assert fw.call(0x08028188, minutes, 0) == 60
        expected = {0: 900, 255: 0}.get(minutes, minutes * 60)
        assert fw.call(0x08028188, minutes, 1) == expected

    for low_power, cable, low, home in itertools.product(range(2), repeat=4):
        action = 1 if home else 2 if not (cable or low) else 0
        assert fw.call(0x080280b0, low_power, cable, low, home) == (action if low_power else 0)
    for mode, transport, before, after in itertools.product(range(7), range(3), range(4), range(4)):
        fw.call(0x08028134, BUFFER)
        fw.call(0x0802813c, BUFFER, mode, transport, before, after)
        enabled = mode == 5 or (mode == 2 and transport == 1)
        starts = enabled and before == 1 and after not in (1, 2)
        assert int.from_bytes(fw.cpu.mem_read(BUFFER, 2), "little") == (500 if starts else 0)
    fw.call(0x0802813c, BUFFER, 5, 0, 1, 0)
    for tick in range(1, 502):
        assert fw.call(0x08028170, BUFFER) == (tick == 500)

    for start in (0, 0xfffffff0):
        fw.call(0x080280f4, BUFFER)
        for held in (0, 1):
            assert fw.call(0x080280fc, BUFFER, start) == 1
            assert fw.call(0x080280fc, BUFFER, start + 1) == 0
            assert fw.call(0x08028118, BUFFER, held, start + 5999) == (0 if held else 2)
            assert fw.call(0x08028118, BUFFER, held, start + 6000) == (2 if held else 0)
            assert fw.call(0x08028118, BUFFER, 0, start + 6001) == 0
    print("Inactivity, link loss and sleep hold deadlines passed")


def check_boot(fw):
    events = []

    def load(out):
        fw.cpu.mem_write(out, bytes([state]))
        events.append("load")
        return 1

    def clear():
        nonlocal state
        events.append("clear")
        if events.count("clear") > failures:
            state = 0

    fw.stub(0x08022fac, load, 1)
    fw.stub(0x080230f0, clear, 0)
    fw.stub(0x080114f8, lambda ms: events.append(ms), 1)
    fw.stub(0x08023020, lambda value: events.append(("store", value)), 1)
    fw.stub(0x08012cfc, lambda: events.append("standby"), 0)
    for saved, failures, wake in itertools.product(range(6), range(4), range(2)):
        events.clear()
        state = saved
        fw.call(0x08027fd8, wake)
        expected = [] if wake else ["load"]
        if not wake and saved:
            expected += ["clear", 10, "load"] * min(failures + 1, 3)
        consumed = not wake and failures < 3
        if consumed and saved in (1, 3):
            expected += [("store", 4), "standby"]
        assert events == expected
        for entry, flag in ((0x08028064, 4), (0x08028074, 5)):
            assert fw.call(entry) == (consumed and saved == flag)
            assert fw.call(entry) == 0
    print("Boot flags, clear verification and standby requests passed")


def check_requests(fw):
    events = []
    now = 0xfffffff0
    busy, queued = 1, 1
    fw.stub(0x08011594, lambda: now, 0)
    fw.stub(0x08022d5c, lambda: busy, 0)
    fw.stub(0x08027628, lambda: 1, 0)
    fw.stub(0x0801d430, lambda priority: queued, 1)
    fw.stub(0x08012d10, lambda mode: events.append(("pin", mode)), 1)
    fw.stub(0x08023020, lambda state: events.append(("store", state)), 1)
    fw.stub(0x08027ea8, lambda reason: events.append(("sleep", reason)), 1)
    for address, label in [(0x0801c9b0, "clear"), (0x0801a2d0, "pulse"),
                           (0x0801ba60, "stop"), (0x0801254c, "reset")]:
        fw.stub(address, lambda name=label: events.append(name), 0)
    assert fw.call(0x0801f0a4, 0x1e, 0, 0, PACKET) == 32
    assert fw.cpu.mem_read(PACKET, 4) == bytes.fromhex("5a a5 1e 01")
    fw.call(0x08027a88)
    assert not events
    queued = 0
    fw.call(0x08027a88)
    fw.call(0x08027a88)
    assert events == [("sleep", 1)]

    fw.call(0x08027b6c, 600)
    assert fw.call(0x08027a64) == 1
    now = (now + 599) & 0xffffffff
    fw.call(0x08027a88)
    assert len(events) == 1
    now += 1
    fw.call(0x08027a88)
    fw.call(0x08027a88)
    assert events[1:] == [("pin", 2)]
    busy = 0
    fw.call(0x08027a88)
    assert events[2:] == [("store", 2), "clear", "pulse", "stop", "reset"]
    print("Response drain and deferred reset across clock rollover passed")


def check_mode_switch(fw, ready):
    now = 0xfffffff0
    events = []
    fw.stub(0x08011594, lambda: now, 0)
    fw.stub(0x08026560, lambda mode: 123, 1)
    fw.stub(0x08026598, lambda mode, seq: ready and seq == 123 and mode == 0, 2)
    fw.stub(0x08022e08, lambda mode: events.append(("mode", mode)), 1)
    fw.stub(0x08024534, lambda flag: events.append(("mute", flag)), 1)
    fw.stub(0x08027b70, lambda: events.append("off"), 0)
    fw.stub(0x08023020, lambda state: events.append(("store", state)), 1)
    fw.stub(0x08022d5c, lambda: 0, 0)
    for address, label in [(0x0801c9b0, "clear"), (0x0801a2d0, "pulse"),
                           (0x0801ba60, "stop"), (0x0801254c, "reset")]:
        fw.stub(address, lambda name=label: events.append(name), 0)

    elapsed = 0 if ready else 50
    fw.call(0x0802768c)
    fw.call(0x08027634, 4, 1, 2)
    fw.call(0x08027634, 5, 2, 3)
    assert fw.call(0x08027628) == 1
    assert events == [("mode", 4), ("mute", 1)]
    if elapsed:
        now = (now + elapsed - 1) & 0xffffffff
        fw.call(0x08027704, BUFFER)
        assert len(events) == 2
        now += 1
    fw.call(0x08027704, BUFFER)
    assert events[2:] == ["off", ("store", 2)]
    now += 599
    fw.call(0x08027a88)
    assert len(events) == 4
    now += 1
    fw.call(0x08027a88)
    assert events[4:] == [("store", 2), "clear", "pulse", "stop", "reset"]


def check_companion_power(fw):
    link = fw.call(0x08021ab8)
    status = fw.call(0x08011c34)
    saved, requests = [], []

    def update(kind, data, size, delay):
        assert (kind, size, delay) == (0x80, 11, 0)
        saved.append(fw.cpu.mem_read(data, size))

    fw.stub(0x08021c48, update, 4)
    fw.stub(0x08022da8, lambda radio, state: requests.append((radio, state)), 2)
    for mode, transport, before, after in itertools.product(
            range(6), range(3), (255, 0, 1, 2, 3), range(4)):
        raw = bytes([mode, transport]) + bytes(range(2, 11))
        fw.cpu.mem_write(link, raw)
        fw.call(0x08027b78, 0, 0, before)
        requests.clear()
        saved.clear()

        power = 0xf0 | after
        fw.call(0x08027b78, mode, power, after)
        expected = bytearray(raw)
        expected[3], expected[5] = bool(mode), bool(after)
        assert saved == [expected]
        assert fw.cpu.mem_read(status + 5, 2) == bytes((bool(mode), bool(after)))
        assert fw.call(0x08027c90) == after
        assert fw.call(0x08027c9c) == (after in (1, 2))
        assert fw.call(0x08027cb0) == after

        pairing = []
        if mode in (2, 4):
            if transport == 1 and before in (0, 255) and after == 2:
                pairing.append((0, 1))
            if transport == 0 and before not in (0, 255) and after == 0:
                pairing.append((1, 0))
        if mode in (1, 3):
            if transport == 1 and after == 2:
                pairing.append((0, 1))
            if transport == 0 and before == 2 and after != 2:
                pairing.append((1, 0))
        assert requests == pairing
    print("Companion power flags and 360 pairing transitions passed")


def check_battery(fw):
    events = []
    sleeps = []
    fw.stub(0x08011594, lambda: 0, 0)
    fw.stub(0x08023e04, lambda code, value, extra: events.append((code, value)), 3)
    fw.stub(0x08027ea8, sleeps.append, 1)

    def second(level):
        fw.cpu.mem_write(BUFFER + 70, bytes([level]))
        fw.cpu.mem_write(0x2000447d, b"\x01")
        fw.call(0x08027704, BUFFER)
        assert fw.cpu.mem_read(0x2000447d, 1) == b"\0"
        return fw.call(0x080281e4)

    fw.call(0x0802768c)
    assert second(3) == 2
    assert second(2) == 3
    assert second(0) == 4
    assert events == [(12, 1), (12, 1), (13, 5)]
    for count in range(4, -1, -1):
        assert not sleeps
        assert second(0) == 4
        assert events[-1] == (13, count)
    assert sleeps == [2]

    sleeps.clear()
    fw.stub(0x08021c48, lambda *args: None, 4)
    fw.call(0x08027b78, 1, 0xf2, 0)
    assert second(0) == 3
    assert second(3) == 2
    assert events[-2:] == [(12, 1), (12, 0)]
    assert not sleeps
    print("Critical battery countdown, external power and recovery passed")


def check_low_warning(fw):
    events = []
    fw.stub(0x08023e04, lambda code, value, extra: events.append((code, value, extra)), 3)
    link = fw.call(0x08021ab8)
    fw.cpu.mem_write(link + 5, bytes([1, 1]))
    for _ in range(201):
        fw.call(0x08027cdc, BUFFER)
    fw.cpu.mem_write(link + 6, bytes([0]))
    for _ in range(200):
        fw.call(0x08027cdc, BUFFER)
    assert not events
    for mask, count in [(4, 1), (4, 1), (0, 1), (4, 2), (6, 3), (2, 3)]:
        fw.cpu.mem_write(BUFFER + 76, mask.to_bytes(4, "little"))
        fw.call(0x08027cdc, BUFFER)
        assert events == [(7, 1, 0)] * count
    print("Cable suppression, startup delay and rising button edges passed")


def check_polling(fw):
    now = 0xfffffff0
    frames = []
    accepted = 0

    def peek(out):
        if not frames:
            return 0
        fw.cpu.mem_write(out, frames[0])
        return 1

    def pop(out):
        frames.pop(0)
        return 1

    def stats(out):
        fw.cpu.mem_write(out + 4, accepted.to_bytes(4, "little"))

    fw.stub(0x08011594, lambda: now, 0)
    fw.stub(0x0801d394, peek, 1)
    fw.stub(0x0801d398, pop, 1)
    fw.stub(0x0801d464, stats, 1)
    fw.call(0x08027580, 2)
    frame = bytes.fromhex("5a a5 ee f0 00 00 01 02") + bytes(24)
    frames.extend([frame] * 5)
    fw.call(0x08027374)
    assert len(frames) == 1
    accepted += 1
    for _ in range(499):
        assert fw.call(0x080273dc) == 0
    assert len(frames) == 1
    assert fw.call(0x080273dc) == 0
    assert not frames
    for delay in [999, 1000]:
        now = (now + delay) & 0xffffffff
        assert fw.call(0x080274d8) == 0
        accepted += 1
        frames.append(frame)
        assert fw.call(0x080274d8) == (delay == 1000)
    for elapsed in (119999, 120000):
        now = (0xfffffff0 + elapsed) & 0xffffffff
        assert fw.call(0x080273bc) == (elapsed == 120000)
    print("Wake frame draining, idle threshold and polling cadence passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_policy, check_boot, check_requests, check_companion_power,
                  check_battery, check_low_warning, check_polling):
        check(Firmware(image))
    for ack in (False, True):
        check_mode_switch(Firmware(image), ack)
    print("Mode change, display acknowledgement and reset deadlines passed")
