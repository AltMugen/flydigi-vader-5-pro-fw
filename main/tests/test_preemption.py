"""Interrupt the loop's side of every exchange with an interrupt after each
instruction. Nothing may be torn, lost or counted twice: the outcome has to be
one that the interrupt also has when it comes before or after the function.

PREEMPT_FULL=1 also spreads two interrupts over all pairs of places."""
import itertools
import struct
import time

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1

from elf import status, sym
from preempt import FULL, Flash, Interrupt, Loader, linked, load
from test_command import BUFFER, PACKET

TIM6, USART1, USART3 = 0x40001000, 0x40013800, 0x40004800
TIMER_COUNT, TIMER_STATUS = TIM6 + 0x24, TIM6 + 0x10
DOCK_RX_LEFT = 0x4002005c  # CNDTR of DMA1 channel 5
LINK_TX = 0x4002001c       # CCR, CNDTR, CPAR and CMAR of DMA1 channel 2
IDLE, TRANSMITTED = 0x10, 0x40
DOCK_RX_SIZE = 200

# The rx queue is QUEUE_SIZE deep, and its indices wrap at 256.
QUEUE_SIZE = 4
NEAR_WRAP = 254

# DockEventType in protocol/dock.h.
DOCK_LIGHTS, DOCK_CONNECTION = 1, 2

totals = dict(sweeps=0, instructions=0, runs=0, masked=0, skipped=0)


def report(name, sweeps):
    """Prints a line for a group of sweeps."""
    violations = []
    for sweep in sweeps:
        totals["sweeps"] += 1
        for key in ("instructions", "runs", "masked", "skipped"):
            totals[key] += getattr(sweep, key)
        violations += sweep.violations
    runs = sum(sweep.runs for sweep in sweeps)
    if violations:
        place, value = violations[0]
        raise AssertionError(f"{name}: {len(violations)} of {runs} runs fail, first before "
                             f"{place}: {str(value)[:300]}")
    print(f"{name}: {runs} runs passed")


def checked(frame):
    return frame + bytes([sum(frame[2:]) & 255])


def link_frame(command, *head):
    return checked(bytes([0x5a, 0xa5, command, *head]).ljust(31, bytes([head[-1]])))


def link_status(version):
    """A link status of the radio chip, with its version."""
    return checked((b"\x5a\xa5\xee\xf0\x00\x00" + version).ljust(31, b"\xff"))


def dock_frame(command, payload):
    return checked(b"\x5a\xa5" + bytes([command, len(payload) + 2]) + payload)


def link_interrupt(fw, frame):
    """The radio chip's frame arrives by DMA, and its line goes idle."""
    return Interrupt(sym("USART3_IRQHandler"), lambda: fw.cpu.mem_write(sym("link"), frame))


def dock_interrupt(fw, frame):
    def arrive():
        fw.cpu.mem_write(sym("dock_uart"), frame)
        fw.cpu.mem_write(DOCK_RX_LEFT, struct.pack("<I", DOCK_RX_SIZE - len(frame)))

    return Interrupt(sym("USART1_IRQHandler"), arrive)


def tick_interrupt(fw):
    """TIM6 reloads and raises its update flag."""
    def reload():
        fw.cpu.mem_write(TIMER_COUNT, b"\0\0")
        fw.cpu.mem_write(TIMER_STATUS, b"\1\0")

    return Interrupt(sym("TIM6_IRQHandler"), reload)


def start_serial(fw):
    """Both lines idle, set up by the code that sets them up at boot."""
    fw.cpu.mem_write(USART1, struct.pack("<I", IDLE | TRANSMITTED))
    fw.cpu.mem_write(USART3, struct.pack("<I", IDLE | TRANSMITTED))
    fw.call(sym("serial_init"))


def dma_source(fw):
    """What DMA1 channel 2 is sending to the radio chip."""
    control, left, _, source = struct.unpack("<4I", fw.cpu.mem_read(LINK_TX, 16))
    assert control & 1 and left == 32
    return bytes(fw.cpu.mem_read(source, 32))


def transport(fw):
    start_serial(fw)
    fw.stub(sym("set_radio_version"),
            lambda version: fw.log.append(bytes(fw.cpu.mem_read(version, 2))), 1)

    def receive(frame):
        fw.interrupt(link_interrupt(fw, frame))

    def stats():
        fw.call(sym("transport_stats"), PACKET)
        return struct.unpack("<11I3B", fw.cpu.mem_read(PACKET, 47))

    def drain():
        frames = []
        while fw.call(sym("peek_frame"), PACKET):
            peeked = bytes(fw.cpu.mem_read(PACKET, 32))
            if fw.call(sym("poll_frame"), PACKET):
                assert fw.cpu.mem_read(PACKET, 32) == peeked
            frames.append(peeked)
            assert len(frames) <= QUEUE_SIZE
        return frames

    waiting = [link_frame(0x30, 0x11 * i) for i in range(1, QUEUE_SIZE + 1)]
    arriving = [link_frame(0x30, 0xa1), link_status(b"\x56\x78"), link_frame(0x30, 0xa2)]
    outgoing = link_frame(0x31, 0x5c)
    sent = {*waiting, *arriving, link_status(b"\x12\x34")}

    def observe(function, result):
        out = bytes(fw.cpu.mem_read(BUFFER, 48))
        after = stats()
        received, accepted, bad_checksum, bad_size, full, consumed = after[:6]
        frames = drain()
        assert received == accepted + full and not bad_checksum and not bad_size
        assert accepted - consumed == after[11] == len(frames)
        assert sent.issuperset(frames)
        fw.call(sym("transport_update"))
        # transport_init() drops the frame that waits to go out.
        assert function == "transport_init" or dma_source(fw) == outgoing
        return result, out, after, frames, list(fw.log)

    def prepare(count, first=None):
        fw.call(sym("transport_init"))
        for _ in range(NEAR_WRAP):
            receive(waiting[0])
            fw.call(sym("poll_frame"), 0)
        # A status with a version is remembered until it is taken.
        fw.call(sym("transport_update"))
        fw.cpu.mem_write(PACKET, outgoing)
        fw.call(sym("send_reply"), PACKET)
        for frame in ([first] if first else []) + waiting[:count - bool(first)]:
            receive(frame)
        fw.log.clear()
        fw.cpu.mem_write(BUFFER, bytes(48))

    def sweep(function, args, frames):
        return fw.sweep(sym(function), args, [link_interrupt(fw, frame) for frame in frames],
                        lambda result: observe(function, result))

    bursts = [arriving[:1], arriving[1:2], arriving[:2], [arriving[0], arriving[2]]]
    for function, args in (("poll_frame", (BUFFER,)), ("peek_frame", (BUFFER,)),
                           ("transport_stats", (BUFFER,)), ("transport_update", ())):
        sweeps = []
        for count in range(QUEUE_SIZE + 1):
            for first in ([None, link_status(b"\x12\x34")] if count else [None]):
                prepare(count, first)
                sweeps += [sweep(function, args, frames) for frames in bursts]
        report(f"{function}() and the radio chip's frames", sweeps)

    # transport_init() empties the queues and clears the counters, so what
    # came before it is gone and what comes after it is there.
    sweeps = []
    for count in (0, QUEUE_SIZE):
        prepare(count)
        sweeps += [sweep("transport_init", (), frames) for frames in bursts]
    report("transport_init() and the radio chip's frames", sweeps)


def outgoing(fw):
    # The DMA channel reads a frame for the 213 us that 32 bytes take at
    # 1.5 Mbit/s, while the loop goes on. Here the "interrupt" is the channel
    # getting to the bytes, at any time while it is enabled.
    start_serial(fw)
    replies = [link_frame(0x31, i) for i in range(1, QUEUE_SIZE + 2)]

    def read():
        enabled = fw.cpu.mem_read(LINK_TX, 1)[0] & 1
        fw.log.append(dma_source(fw) if enabled else None)

    def sweep(function, queued, allowed):
        fw.call(sym("transport_init"))
        for frame in replies[:queued]:
            fw.cpu.mem_write(PACKET, frame)
            fw.call(sym("send_reply"), PACKET)
        fw.call(sym("transport_update"))
        assert dma_source(fw) == replies[0]
        fw.log.clear()
        fw.cpu.mem_write(PACKET, replies[-1])
        return fw.sweep(sym(function), (PACKET,), [Interrupt(raise_=read)],
                        lambda result: fw.log[0], allowed=allowed)

    # The queue may be full, and then the new reply takes the slot of the
    # frame that goes out.
    for function in ("send_reply", "send_report", "send_priority"):
        report(f"{function}() while a frame goes out",
               [sweep(function, queued, [replies[0]]) for queued in range(1, QUEUE_SIZE + 1)])
    # The next transfer stops the channel before it changes what that reads.
    report("transport_update() while a frame goes out",
           [sweep("transport_update", queued, [replies[0], None, replies[1]])
            for queued in range(2, QUEUE_SIZE + 1)])


def queue(fw):
    # The queue by itself, with a push from the interrupt at each place of the
    # consumer's calls and both indices about to wrap.
    rx, push = sym("rx_queue"), sym("queue_push")
    depth = PACKET + 512
    data = [bytes([i]) * 38 for i in range(1, QUEUE_SIZE + 3)]
    for i, packet in enumerate(data):
        fw.cpu.mem_write(PACKET + 40 * i, packet)

    def pushing(i):
        return Interrupt(push, args=(rx, PACKET + 40 * i, 38))

    def front():
        packet = fw.call(sym("queue_peek"), rx)
        return bytes(fw.cpu.mem_read(packet, 40)) if packet else None

    def observe(result):
        # queue_peek() returns the packet itself, which has to stay as it is.
        seen = bytes(fw.cpu.mem_read(result, 40)) if result > 0xff else result
        packets = []
        while (packet := front()) is not None:
            assert packet[:2] == b"\x26\2" and packet[2:] in data
            packets.append(packet[2])
            fw.call(sym("queue_pop"), rx)
            assert len(packets) <= QUEUE_SIZE
        assert packets == sorted(packets)
        return seen, packets

    for function in ("queue_count", "queue_peek", "queue_pop"):
        sweeps = []
        for start, count in itertools.product(range(NEAR_WRAP - QUEUE_SIZE, 257),
                                              range(QUEUE_SIZE + 1)):
            fw.call(sym("transport_init"))
            for _ in range(start):
                fw.call(push, rx, PACKET, 38)
                fw.call(sym("queue_pop"), rx)
            for i in range(count):
                fw.call(push, rx, PACKET + 40 * i, 38)
            for burst in (1, 2):
                sweeps.append(fw.sweep(sym(function), (rx,),
                                       [pushing(count + i) for i in range(burst)],
                                       observe if function != "queue_pop"
                                       else lambda result: observe(0)))
        report(f"{function}() and queue_push()", sweeps)


def dock(fw):
    start_serial(fw)
    fw.call(sym("dock_init"))
    fw.cpu.mem_write(fw.call(sym("device_status")), status(percent=7, extra=4))
    fw.stub(sym("delay_ms"), lambda ms: None, 1)
    fw.cpu.hook_add(uc.UC_HOOK_MEM_WRITE,
                    lambda cpu, access, address, size, value, data: fw.log.append(value & 0xff),
                    begin=USART1 + 4, end=USART1 + 4)

    def handling(cpu, address, size, data):
        payload, length = cpu.reg_read(UC_ARM_REG_R0), cpu.reg_read(UC_ARM_REG_R1)
        fw.log.append(bytes(cpu.mem_read(payload, length)))

    for handler in (sym("handle_dock_status"), sym("handle_dock_colors")):
        fw.cpu.hook_add(uc.UC_HOOK_CODE, handling, begin=handler, end=handler)

    def stats():
        fw.call(sym("dock_stats"), PACKET)
        return struct.unpack("<10I4B", fw.cpu.mem_read(PACKET, 44))

    def events():
        found = []
        while fw.call(sym("next_dock_event"), PACKET, PACKET + 2, 36, PACKET + 1):
            kind, size = fw.cpu.mem_read(PACKET, 2)
            found.append((kind, bytes(fw.cpu.mem_read(PACKET + 2, size))))
        return found

    colors = [bytes(range(start, start + 36)) for start in (0x40, 0x80)]
    frames = {
        "status": (dock_frame(1, b"\1\2\1"), (DOCK_CONNECTION, b"\1\1\2\1")),
        "other status": (dock_frame(1, b"\3\4\1"), (DOCK_CONNECTION, b"\1\3\4\1")),
        "colors": (dock_frame(2, b"\x0c" + colors[0]), (DOCK_LIGHTS, colors[0])),
        "other colors": (dock_frame(2, b"\x0c" + colors[1]), (DOCK_LIGHTS, colors[1])),
        "broken": (dock_frame(1, b"\5\6\1")[:-1] + b"\0", None),
    }
    whole = [event for _, event in frames.values() if event]
    payloads = [frame[4:-1] for frame, _ in frames.values()]
    answer = dock_frame(1, b"\7\0\4")

    def observe(result):
        out = bytes(fw.cpu.mem_read(BUFFER, 44))
        seen = events()
        for _ in range(2):
            fw.call(sym("dock_update"), 0)
            seen += events()
        after = stats()
        sent, received, accepted, busy, bad_length, bad_checksum, handled, asked = after[:8]
        assert all(event in whole for event in seen), seen
        assert received == accepted + busy + bad_length + bad_checksum
        handed = [entry for entry in fw.log if isinstance(entry, bytes)]
        assert handled == accepted == len(handed) and not after[10]
        assert all(payload in payloads for payload in handed), handed
        # Lights that nothing has shown yet are replaced by newer ones.
        assert bool(seen) == bool(accepted)
        written = [entry for entry in fw.log if isinstance(entry, int)]
        assert bytes(written) == answer * asked and sent == asked
        return out, seen, after, handed

    def sweep(function, args, first, second):
        fw.call(sym("dock_init"))
        if first:
            fw.interrupt(dock_interrupt(fw, frames[first][0]))
        fw.log.clear()
        fw.cpu.mem_write(BUFFER, bytes(44))
        return fw.sweep(sym(function), args,
                        [dock_interrupt(fw, frames[name][0]) for name in second], observe)

    pairs = [(None, ["status"]), (None, ["colors"]), ("status", ["other status"]),
             ("status", ["colors"]), ("colors", ["other colors"]), ("colors", ["status"]),
             ("status", ["broken"]), ("colors", ["broken"]), (None, ["broken", "status"]),
             (None, ["colors", "status"]), ("status", ["colors", "other status"]),
             ("colors", ["other colors", "status"])]
    # dock_update() is process_dock_frame() and the events that come of it.
    for function, args in (("process_dock_frame", ()), ("dock_update", (0,)),
                           ("dock_stats", (BUFFER,))):
        report(f"{function}() and the dock's frames",
               [sweep(function, args, first, second) for first, second in pairs])


def ticks(fw):
    start_serial(fw)
    fw.call(sym("timebase_init"))
    tick, fresh = tick_interrupt(fw), fw.save()

    def prepare(count):
        """The state after count ticks, with nothing taken yet."""
        fw.restore(fresh)
        for _ in range(count):
            fw.interrupt(tick)

    def take_elapsed():
        return fw.call(sym("timebase_take_elapsed"))

    sweeps = []
    for count, burst in itertools.product((0, 1, 2, 5), (1, 2)):
        prepare(count)
        sweeps.append(fw.sweep(sym("timebase_take_elapsed"), (), [tick] * burst,
                               lambda result: (count + burst, result, take_elapsed())))
    # Ticks are neither counted twice nor lost.
    report("timebase_take_elapsed() and the tick", sweeps)

    # The flags of 5 ms, 10 ms and a second: down or up before the tick, which
    # raises them or does not.
    sweeps = []
    for flag, period in enumerate((5, 10, 1000)):
        for count in (1, period - 1, period, 2 * period - 1, 2 * period):
            prepare(count)
            for burst in (1, 2):
                sweeps.append(fw.sweep(
                    sym("timebase_take"), (flag,), [tick] * burst,
                    lambda result: [result] + [fw.call(sym("timebase_take"), i) for i in range(3)]))
    report("timebase_take() and the tick", sweeps)

    prepare(3)
    report("ticks() and the tick", [fw.sweep(sym("ticks"), (), [tick], lambda result: result)])

    # Linked only into an image that times its passes.
    if linked("timebase_microseconds") is not None:
        prepare(3)
        fw.cpu.mem_write(TIMER_COUNT, struct.pack("<H", 999))
        report("timebase_microseconds() and the tick",
               [fw.sweep(sym("timebase_microseconds"), (), [tick], lambda result: result)])


def motors(fw):
    # The triggers' counters have the loop on both sides. No interrupt touches
    # them, which is what lets motor_stats() read and clear them unmasked.
    start_serial(fw)
    fw.call(sym("transport_init"))
    fw.call(sym("dock_init"))
    fw.call(sym("timebase_init"))
    touched = []

    def access(cpu, kind, address, size, value, data):
        if fw.in_interrupt:
            touched.append(address)

    fw.cpu.hook_add(uc.UC_HOOK_MEM_READ | uc.UC_HOOK_MEM_WRITE, access,
                    begin=sym("counters"), end=sym("counters") + 7)
    interrupts = [tick_interrupt(fw), link_interrupt(fw, link_frame(0x30, 1)),
                  dock_interrupt(fw, dock_frame(1, b"\1\2\1"))]

    def observe(result):
        first = struct.unpack("<6I", fw.cpu.mem_read(BUFFER, 24))
        fw.call(sym("motor_stats"), BUFFER)
        second = struct.unpack("<6I", fw.cpu.mem_read(BUFFER, 24))
        assert first[0] == first[1] and second[0] == second[1]
        assert not any(first[2:] + second[2:])
        return first, second

    sweeps = []
    for function, args in (("trigger_sample", (10, 200)), ("motor_stats", (BUFFER,))):
        for _ in range(3):
            fw.call(sym("trigger_sample"), 1, 2)
        fw.cpu.mem_write(BUFFER, bytes(24))
        for interrupt in interrupts:
            sweeps.append(fw.sweep(sym(function), args, [interrupt], observe))
    assert not touched, f"an interrupt uses the motors' counters at {touched[0]:#x}"
    report("The motors' counters and every interrupt", sweeps)


def lines(fw):
    # The two UARTs share a DMA controller, and the radio chip's interrupt and
    # the tick come before the dock's. The loop also starts transfers on the
    # radio chip's line while that receives.
    start_serial(fw)
    fw.call(sym("transport_init"))
    fw.call(sym("dock_init"))
    fw.call(sym("timebase_init"))
    message = dock_frame(2, b"\x0c" + bytes(range(36)))
    link = link_interrupt(fw, link_frame(0x30, 7))

    def observe(result):
        fw.call(sym("transport_stats"), PACKET)
        fw.call(sym("dock_stats"), PACKET + 64)
        got = fw.call(sym("peek_frame"), PACKET + 128)
        return (got, fw.call(sym("ticks")), bytes(fw.cpu.mem_read(PACKET, 160)),
                bytes(fw.cpu.mem_read(LINK_TX, 0x48)))

    fw.cpu.mem_write(PACKET, bytes(160))
    dock_interrupt(fw, message).raise_()
    sweeps = [fw.sweep(sym("USART1_IRQHandler"), (), [other], observe)
              for other in (link, tick_interrupt(fw))]
    fw.cpu.mem_write(BUFFER, link_frame(0x31, 9))
    sweeps.append(fw.sweep(sym("uart3_write"), (BUFFER, 32, 0), [link], observe))
    report("The dock's interrupt and uart3_write() and the other interrupts", sweeps)


SETTINGS, SETTINGS_SIZE = 0x080e0000, 0x20000
SPARE, SPARE_RECORD, PAGE = 0x08040000, 0x08004000, 0x1000


def update(fw):
    """The settings and an update share the flash controller. Returns the
    flash, and the reports of an update that write to it, as interrupts,
    with what the spare slot and its record hold after each."""
    cpu = fw.cpu
    cpu.mem_map(0x40003000, 0x1000)  # the watchdog
    cpu.mem_map(SETTINGS, SETTINGS_SIZE)
    cpu.mem_map(SPARE, 2 * PAGE)
    cpu.mem_protect(SPARE_RECORD, PAGE)
    flash = Flash(fw, ((SETTINGS, SETTINGS_SIZE), (SPARE, 2 * PAGE), (SPARE_RECORD, PAGE)))
    loader = Loader(fw)
    cpu.mem_write(SETTINGS, b"\xff" * SETTINGS_SIZE)
    old = bytes(PAGE)
    blank, chunk, record = b"\xff" * PAGE, bytes(range(1, 61)), bytes(range(0x81, 0x8d))
    cpu.mem_write(SPARE, blank + old)
    cpu.mem_write(SPARE_RECORD, old)
    reports = {
        "write": (loader.report(b"\2\x3c\0" + chunk), (chunk.ljust(PAGE, b"\xff") + old, old)),
        "erase": (loader.report(b"\4" + struct.pack("<I", PAGE)), (2 * blank, old)),
        "record": (loader.report(b"\3" + record),
                   (blank + old, record.ljust(PAGE, b"\xff"))),
    }

    def updated():
        return bytes(cpu.mem_read(SPARE, 2 * PAGE)), bytes(cpu.mem_read(SPARE_RECORD, PAGE))

    return flash, reports, updated


def settings_flash(fw):
    # An update report that comes while the loop erases or writes the settings
    # is carried out, and the settings are as if it had come at another time.
    flash, reports, updated = update(fw)
    cpu, data = fw.cpu, bytes(range(0x11, 0x1d))
    cpu.mem_write(SETTINGS + PAGE, bytes(PAGE))
    cpu.mem_write(BUFFER, data)
    blank = b"\xff" * PAGE
    calls = {"ef_port_erase": ((SETTINGS, 2 * PAGE), 2 * blank),
             "ef_port_write": ((SETTINGS, BUFFER, len(data)),
                               data.ljust(PAGE, b"\xff") + bytes(PAGE))}

    for function, (args, expected) in calls.items():
        for name, (interrupt, slot) in reports.items():
            def observe(result):
                stored = bytes(cpu.mem_read(SETTINGS, 2 * PAGE))
                assert result == 0, f"returned {result}"
                assert stored == expected, "the settings are not what was written"
                assert updated() == slot, "the report was not carried out"
                assert not flash.trouble, flash.trouble
                assert flash.idle(), flash.banks
                return result

            report(f"{function}() and an update report to {name}",
                   [fw.sweep(sym(function), args, [interrupt], observe)])


def settings_records(fw):
    # The same through EasyFlash, with a write that has it collect garbage: the
    # record and its neighbour can be read back. The reports take turns at the
    # erase and at every 29th word.
    flash, reports, updated = update(fw)
    cpu, limit = fw.cpu, 20_000_000
    neighbour, record, size, other = 21, 3, 1000, bytes([5])

    def save(index, data):
        cpu.mem_write(BUFFER, data)
        return fw.call(sym("write_blob"), index, BUFFER, len(data), limit=limit)

    def read(index, size):
        assert fw.call(sym("read_blob"), index, BUFFER, size, limit=limit) == size
        return bytes(cpu.mem_read(BUFFER, size))

    # Every sector of the blank flash gets formatted. EasyFlash then writes the
    # default settings again and stops for good when there are none, as here.
    fw.stub(sym("ef_env_set_default"), lambda: 0, 0)
    fw.call(sym("storage_init"), limit=limit)
    assert save(neighbour, other)
    for i in itertools.count():
        before, erased = fw.save(), flash.erased
        data = bytes([i & 255]) * size
        assert save(record, data)
        if flash.erased > erased:
            break
    fw.restore(before)
    cpu.mem_write(BUFFER, data)
    begin, runs = fw.save(), 0

    def run(name, inner, count):
        interrupt, slot = reports[name]
        result, place = fw.interrupted(sym("write_blob"), (record, BUFFER, size), sym(inner),
                                       count, interrupt, limit)
        if place:
            where = name, inner, count, place
            assert not flash.trouble, (where, flash.trouble)
            assert result == 1, where
            assert flash.idle() and updated() == slot, where
            assert read(record, size) == data and read(neighbour, 1) == other, where
        fw.restore(begin)
        return place is not None

    for name in reports:
        assert run(name, "FLASH_ErasePage", 0)
        runs += 1
    for count, name in zip(itertools.count(0, 29), itertools.cycle(reports)):
        if not run(name, "FLASH_ProgramWord", count):
            break
        runs += 1
    assert runs > 4 * len(reports)
    print(f"write_blob() with a garbage collection and an update report: {runs} runs passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    begin = time.monotonic()
    for check in (transport, outgoing, queue, dock, ticks, motors, lines,
                  settings_flash, settings_records):
        check(load())
    print("Preemption: {instructions} instructions in {sweeps} sweeps, {runs} runs, {masked} "
          "places masked".format(**totals)
          + ("" if FULL else f", about {totals['skipped']} runs left to PREEMPT_FULL=1")
          + f", {time.monotonic() - begin:.0f} s")
