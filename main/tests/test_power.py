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


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_policy, check_boot, check_requests):
        check(Firmware(image))
