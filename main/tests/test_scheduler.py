"""Run startup and the cooperative scheduler with simulated peripherals."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import Firmware, BUFFER
from test_system import BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_ALT, COMPANION, RAW, TIMEBASE


def check_boot(fw):
    events = []
    for addr in (0x08012590, 0x08011ce4, 0x08021ad0, 0x08028084):
        fw.stub(addr, lambda: None, 0)
    fw.stub(0x08021ab8, lambda: BUFFER, 0)
    fw.stub(0x080275f4, lambda: power, 0)
    fw.stub(0x08011b10, lambda: state, 0)
    fw.stub(0x0801200c, lambda old, new: accepted, 2)
    fw.stub(0x080264d0, lambda: pressed, 0)
    fw.stub(0x080265c8, lambda: 0, 0)
    fw.stub(0x080114f8, lambda ms: events.append(ms), 1)
    fw.stub(0x08011c6c, lambda v: events.append(("power", v)), 1)
    fw.stub(0x08011bd4, lambda v: events.append(("state", v)), 1)
    fw.stub(0x0801239c, lambda: events.append("sleep"), 0)
    fw.stub(0x080268e8, lambda: events.append("lights"), 0)
    fw.stub(0x080244d0, lambda: events.append("now"), 0)
    fw.stub(0x080244a0, lambda ms: events.append(ms), 1)
    fw.stub(0x08023e04, lambda code: events.append(("event", code)), 1)
    fw.stub(0x0801256c, lambda: events.append("watchdog"), 0)

    for flags in itertools.product(range(2), repeat=8):
        wake, resume, quick, pressed, low, charging, startup, accepted = flags
        for state, power, transport in [(RUN, 0, 1), (SLEEP, 1, 2), (READY, 2, 0)]:
            fw.cpu.mem_write(0x200043bb, bytes([quick, resume, wake]))
            fw.cpu.mem_write(BUFFER, bytes([0, transport, 0, charging, startup, low]))
            events.clear()
            fw.call(0x080117d8)
            expected = [100, 100] if (wake or resume) and not quick else []
            cancel = resume and pressed and not low
            pending = resume and not cancel
            level = pending or (low and (startup or not charging))
            expected.append(("power", 2 if power == 2 else level))
            if state == SLEEP:
                expected.append("sleep")
            elif accepted:
                expected.append(("state", state))
            if state != READY:
                expected.append("lights")
                if transport != 2:
                    if quick or cancel:
                        expected.append("now")
                    elif charging:
                        expected.append(500)
                expected.extend([("event", 6), ("event", 8)])
            assert events == expected + ["watchdog"], (flags, state, events)
    print("768 boot and wake paths passed")


def check_dispatch(fw):
    events = []
    for addr in (0x08013b38, 0x08013b48, 0x08021854, 0x08012590, 0x08011be0, 0x08011b28,
                 0x080268e8, 0x080178fc, 0x08017a18, 0x08022108, 0x08027704, 0x08027160,
                 0x080175a8, 0x08020be4, 0x08024e3c, 0x080245dc, 0x08030200, 0x08018da8,
                 0x08019ee4, 0x080280ac, 0x0801ba5c):
        fw.stub(addr, lambda: None, 0)
    fw.stub(0x08011bc8, lambda: state, 0)
    fw.stub(0x080272b4, lambda: outputs, 0)
    fw.stub(0x08013bac, lambda ms: events.append(ms), 1)
    fw.stub(0x08027110, lambda mode: events.append(("sequence", mode)), 1)
    fw.stub(0x0802713c, lambda: events.append("end"), 0)
    fw.stub(0x080255d4, lambda: events.append("test"), 0)
    fw.stub(0x0802562c, lambda: events.append("exit"), 0)
    fw.stub(0x08027680, lambda: events.append("normal"), 0)
    fw.stub(0x08018690, lambda ms: events.append(("map", ms)), 1)
    fw.stub(0x08025694, lambda: events.append("factory"), 0)
    fw.stub(0x0802760c, lambda: events.append("idle"), 0)
    fw.stub(0x0801c9e0, lambda: events.append("protocol"), 0)
    fw.stub(0x0801d2ec, lambda ms: events.append(("send", ms)), 1)
    fw.stub(0x08025d10, lambda: events.append("companion"), 0)
    fw.call(0x080118e8)
    for stage in (1, 1, 2, 0):
        fw.call(0x080118c4, stage, 4)
        fw.call(0x08011920)
    assert events == [("sequence", 4), "end", "test", "exit", "normal"]

    uptime = 0
    for state, elapsed, outputs in itertools.product(range(BOOT, RAW + 1), (0, 1, 200, 65535), range(16)):
        events.clear()
        fw.cpu.mem_write(TIMEBASE, struct.pack("<H4B", elapsed, 1, 1, 1, 1))
        fw.call(0x08011920)
        assert fw.cpu.mem_read(TIMEBASE, 6) == bytes([0, 0, 0, 0, 1, 1])
        if not elapsed:
            assert not events
            continue
        ms = min(elapsed, 200)
        uptime += ms
        expected = [uptime]
        send = ("send", ms)
        if state == SEQUENCE:
            if outputs & 2:
                expected.extend(["protocol", send])
            if outputs & 8:
                expected.append(send)
            if outputs & 4:
                expected.append("companion")
        elif state == FACTORY:
            expected.extend(["factory", "protocol", send])
        elif state == READY:
            expected.append("idle")
        elif state in (RUN, RUN_ALT):
            expected.extend([("map", ms), "protocol", send])
        elif state == COMPANION:
            expected.extend([("map", ms), "companion"])
        elif state == RAW:
            expected.append("companion")
        assert events == expected, (state, elapsed, outputs, events)
    print("Scheduler stage changes and 576 dispatch cases passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_boot(Firmware(elf))
    check_dispatch(Firmware(elf))
