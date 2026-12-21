"""Exercise the transport queues, which run from SRAM, and the link monitor."""
import struct
import sys
from pathlib import Path

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_PRIMASK, UC_ARM_REG_R0, UC_ARM_REG_SP

from test_command import BUFFER, END, PACKET, STACK, Firmware
from elf import field, sym

RX_QUEUE = sym("rx_queue")
SERIAL_WRITE = sym("serial_write")


def check_queue(fw):
    fw.call(sym("transport_init"))
    put, pop, peek, count = sym("queue_push"), sym("queue_pop"), sym("queue_peek"), sym("queue_count")
    # Fill and drain over the 8-bit counter boundary twice.
    for cycle in range(130):
        for i in range(4):
            message = bytes([cycle, i]) + bytes(range(36))
            fw.cpu.mem_write(PACKET, message)
            assert fw.call(put, RX_QUEUE, PACKET, 38) == 0
            assert fw.call(count, RX_QUEUE) == i + 1
        assert fw.call(put, RX_QUEUE, PACKET, 32) == 1
        for i in range(4):
            ptr = fw.call(peek, RX_QUEUE)
            assert fw.cpu.mem_read(ptr, 40) == bytes([38, 2, cycle, i]) + bytes(range(36))
            fw.call(pop, RX_QUEUE)
        assert fw.call(peek, RX_QUEUE) == 0
        fw.call(pop, RX_QUEUE)
        assert fw.call(count, RX_QUEUE) == 0
    assert fw.call(put, RX_QUEUE, PACKET, 39) == 2
    assert fw.call(count, RX_QUEUE) == 0
    print("Queue capacity, length limit and counter wraparound passed")


def check_receive(fw):
    receive, peek = sym("receive_frame"), sym("peek_frame")
    versions = []

    # transport_update() stores the radio version of a link event it has not seen.
    hooks = [fw.stub(sym("set_radio_version"),
                     lambda version: versions.append(bytes(fw.cpu.mem_read(version, 2))), 1)]
    fw.call(sym("transport_init"))

    def report(prefix):
        frame = prefix.ljust(31, b"\xff")
        return frame + bytes([sum(frame[2:]) & 255])

    def send(frame):
        fw.cpu.mem_write(PACKET, frame)
        fw.call(receive, PACKET, len(frame))

    def link_event():
        versions.clear()
        fw.call(sym("transport_update"))
        return versions

    event = report(b"\x5a\xa5\xee\xf0\x00\x00\x12\x34")
    fw.call(receive, 0, 32)
    send(event[:-1])
    send(event[:-1] + bytes([event[-1] ^ 1]))
    assert not fw.call(peek, BUFFER)
    assert not link_event()

    frames = [report(bytes([0x5a, 0xa5, 0x30, i])) for i in range(4)]
    for frame in frames:
        send(frame)
    assert not link_event()
    # Link events are latched before the queue capacity check.
    send(event)
    assert link_event() == [b"\x12\x34"]
    assert not link_event()
    for frame in frames:
        assert fw.call(peek, BUFFER) == 1
        assert fw.cpu.mem_read(BUFFER, 32) == frame
        assert fw.call(sym("poll_frame"), PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 32) == frame
    assert not fw.call(peek, BUFFER)
    for hook in hooks:
        fw.cpu.hook_del(hook)
    fw.call(sym("transport_stats"), BUFFER)
    assert struct.unpack("<6I", fw.cpu.mem_read(BUFFER, 24)) == (8, 4, 1, 2, 1, 4)
    print("Receive errors, counters and link events with a full queue passed")


def interrupted(fw, call, at, isr, limit=20000):
    """Calls call = (function, *arguments), and has an interrupt call isr, of
    the same form, once: before the instruction numbered at, or after it as
    soon as interrupts are unmasked, or else after the function returns.
    Returns the number of instructions the function ran. The interrupt gets
    its own stack below the function's, as the processor would give it."""
    cpu = fw.cpu
    cpu.reg_write(UC_ARM_REG_SP, STACK)
    cpu.reg_write(UC_ARM_REG_LR, END | 1)
    for i, value in enumerate(call[1:]):
        cpu.reg_write(UC_ARM_REG_R0 + i, value)
    pc, steps, pending = call[0], 0, True

    def take():
        state = cpu.context_save()
        cpu.reg_write(UC_ARM_REG_SP, (cpu.reg_read(UC_ARM_REG_SP) - 0x100) & ~7)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        for i, value in enumerate(isr[1:]):
            cpu.reg_write(UC_ARM_REG_R0 + i, value)
        cpu.emu_start(isr[0] | 1, END, count=limit)
        assert cpu.reg_read(UC_ARM_REG_PC) == END
        cpu.context_restore(state)

    while pc != END:
        if pending and steps >= at and not cpu.reg_read(UC_ARM_REG_PRIMASK) & 1:
            take()
            pending = False
        cpu.emu_start(pc | 1, END, count=1)
        pc = cpu.reg_read(UC_ARM_REG_PC)
        steps += 1
        assert steps < limit
    assert cpu.reg_read(UC_ARM_REG_SP) == STACK
    if pending:
        take()
    return steps


def check_link_event_race(fw):
    # A link status that the interrupt delivers while transport_update() takes
    # the previous one is stored after it, whole, wherever it lands.
    receive, update = sym("receive_frame"), sym("transport_update")
    versions = []
    fw.stub(sym("set_radio_version"), lambda version: versions.append(bytes(fw.cpu.mem_read(version, 2))), 1)

    def event(version):
        frame = (b"\x5a\xa5\xee\xf0\x00\x00" + version).ljust(31, b"\xff")
        return frame + bytes([sum(frame[2:]) & 255])

    first, second = event(b"\x12\x34"), event(b"\x56\x78")
    at, steps = 0, 1
    while at <= steps:
        fw.call(sym("transport_init"))
        fw.cpu.mem_write(PACKET, first)
        fw.call(receive, PACKET, 32)
        fw.cpu.mem_write(PACKET, second)
        versions.clear()
        steps = interrupted(fw, (update,), at, (receive, PACKET, 32))
        fw.call(update)
        assert versions in ([b"\x12\x34", b"\x56\x78"], [b"\x56\x78"]), (at, versions)
        at += 1

    # A frame that arrives while the loop takes the previous one off the
    # queue leaves both whole.
    frames = [bytes([0x5a, 0xa5, 0x30, i]).ljust(31, bytes([i])) for i in (1, 2)]
    frames = [frame + bytes([sum(frame[2:]) & 255]) for frame in frames]
    at, polled = 0, 1
    while at <= polled:
        fw.call(sym("transport_init"))
        fw.cpu.mem_write(PACKET, frames[0])
        fw.call(receive, PACKET, 32)
        fw.cpu.mem_write(PACKET, frames[1])
        fw.cpu.mem_write(BUFFER, bytes(32))
        polled = interrupted(fw, (sym("poll_frame"), BUFFER), at, (receive, PACKET, 32))
        assert fw.cpu.mem_read(BUFFER, 32) == frames[0], at
        assert fw.call(sym("poll_frame"), BUFFER) == 1
        assert fw.cpu.mem_read(BUFFER, 32) == frames[1], at
        at += 1
    print("Link status and frames from an interrupt at each instruction of the loop's side passed")


def check_transmit(fw):
    sent = []

    def serial_write(port, source, length, flags):
        assert (port, length, flags) == (0, 32, 0)
        sent.append(bytes(fw.cpu.mem_read(source, length)))

    hook = fw.stub(SERIAL_WRITE, serial_write, 4)
    fw.call(sym("transport_init"))
    for i in range(6):
        fw.cpu.mem_write(PACKET, bytes([i]) * 32)
        fw.call(sym("send_reply" if i >= 2 else "send_report"), PACKET)
    fw.cpu.mem_write(PACKET, b"!" * 32)
    fw.call(sym("send_priority"), PACKET)
    assert fw.call(sym("send_depth"), 0) == 4
    assert fw.call(sym("send_depth"), 1) == 1
    for _ in range(6):
        fw.call(sym("transport_update"))
    fw.cpu.hook_del(hook)
    assert sent == [b"!" * 32] + [bytes([i]) * 32 for i in (0, 2, 3, 4)]
    fw.call(sym("transport_stats"), BUFFER)
    counters = struct.unpack("<11I3B", fw.cpu.mem_read(BUFFER, 47))
    assert counters == (0, 0, 0, 0, 0, 0, 4, 2, 1, 0, 5, 0, 0, 0)
    print("Transmission priority, backpressure and statistics passed")


def check_uart(fw):
    cpu = fw.cpu
    cpu.mem_map(0x40013000, 4096)  # USART1
    cpu.mem_map(0x40004000, 4096)  # USART3
    cpu.mem_map(0x40020000, 4096)  # DMA1
    received = []

    def receive(ptr, length):
        received.append(bytes(cpu.mem_read(ptr, length)))

    callback = 0x08000600
    fw.stub(callback, receive, 2)
    fw.call(sym("uart1_set_callback"), callback | 1)
    fw.call(sym("uart3_set_callback"), callback | 1)

    # Each driver's receive buffer is the first field of its state, which has no
    # getter: the test plays the DMA channel and writes into it.
    cpu.mem_write(0x40013800, struct.pack("<4I", 16, 0, 0, 16))
    for length, available in ((6, 6), (6, 5), (100, 100), (101, 101), (6, 3)):
        frame = bytes([0x5a, 0xa5, 0x24, length - 3]) + bytes(range(length - 4))
        data = b"noise" + frame[:available]
        cpu.mem_write(sym("dock_uart"), data)
        cpu.mem_write(0x4002005c, struct.pack("<I", 200 - len(data)))
        fw.call(sym("USART1_IRQHandler"))
        assert received == ([frame] if length <= 100 and available >= length else [])
        assert cpu.mem_read(0x4002005c, 4) == struct.pack("<I", 200)
        received.clear()

    cpu.mem_write(0x40004800, struct.pack("<I", 16))
    frame = b"\x5a\xa5" + bytes(range(30))
    for offset in (0, 1, 67, 68):
        cpu.mem_write(sym("link"), bytes(offset) + frame)
        fw.call(sym("USART3_IRQHandler"))
        # The last possible start at 100 - 32 is skipped in this version.
        assert received == ([frame] if offset < 68 else [])
        assert cpu.mem_read(sym("link"), 100) == bytes(100)
        assert cpu.mem_read(0x40020034, 4) == struct.pack("<I", 100)
        received.clear()

    # The DMA channel sends a copy, which the caller's next frame leaves alone.
    for size in (1, 32, 100):
        frame = bytes([size]) + bytes(range(31))
        cpu.mem_write(PACKET, frame)
        fw.call(sym("uart3_write"), PACKET, size, 0)
        cpu.mem_write(PACKET, bytes(32))
        assert cpu.mem_read(0x40020020, 4) == struct.pack("<I", 32)
        source, = struct.unpack("<I", cpu.mem_read(0x40020028, 4))
        assert cpu.mem_read(source, 32) == frame
    print("USART1 length checks and USART3 fixed-size DMA transfers passed")


def check_spi(fw):
    cpu = fw.cpu
    cpu.mem_map(0x40010000, 4096)
    cpu.mem_map(0x40003000, 4096)
    cpu.mem_write(0x40003c08, b"\x03\x00")
    sent = []

    def send(port, byte):
        assert port == 0x40003c00
        sent.append(byte)

    fw.stub(sym("SPI_I2S_SendData"), send, 2)
    fw.stub(sym("SPI_I2S_ReceiveData"), lambda port: sent[-1] ^ 255, 1)
    tx = bytes(range(48))
    for size in (0, 1, 32, 48):
        sent.clear()
        cpu.mem_write(PACKET, tx)
        cpu.mem_write(BUFFER, bytes(48))
        fw.call(sym("display_bus_transfer"), PACKET, size, BUFFER, size, limit=50000)
        n = min(size, 32)
        assert bytes(sent) == tx[:n] + bytes(n)
        assert cpu.mem_read(PACKET, 48) == bytes(x ^ 255 for x in tx[:n]) + tx[n:]
        assert cpu.mem_read(BUFFER, 48) == b"\xff" * n + bytes(48 - n)
    print("Companion SPI directions, in-place exchange and transfer limit passed")


def check_notices(fw):
    frames = []
    fw.stub(sym("send_reply"), lambda frame: frames.append(bytes(fw.cpu.mem_read(frame, 32))), 1)
    fw.cpu.mem_write(BUFFER, b"slot %u\0")
    for cycle in range(2):
        for i in range(10):
            fw.call(sym("queue_notice"), BUFFER, cycle * 10 + i, limit=20000)
        for _ in range(10):
            fw.call(sym("send_notice"))
    assert len(frames) == 16
    for i, frame in enumerate(frames):
        assert frame[:5] == b"\x5a\xa5\x21\x01\x00"
        assert frame[5:31].rstrip(b"\0") == f"slot {i + (i // 8) * 2}".encode()
        assert frame[31] == sum(frame[2:31]) & 255
    print("Eight-slot notice FIFO, overflow, wraparound and checksum passed")


def check_trace(fw):
    fw.stub(sym("settings"), lambda: BUFFER + 128, 0)
    fw.cpu.mem_write(BUFFER, b"test %u\0")
    read = sym("trace_read")
    fw.call(sym("trace_log"), BUFFER, 99)
    assert fw.call(read, 0, PACKET, 32) == 0
    fw.cpu.mem_write(BUFFER + 128 + field("Settings.global.trace_flags"), b"\x01\x00")
    fw.call(sym("trace_init"))
    for i in range(35):
        fw.call(sym("trace_log"), BUFFER, i, limit=20000)
    assert fw.call(read, 0, PACKET, 31) == 0
    assert fw.call(read, 1, PACKET, 32) == 0
    for i in range(4, 35):
        assert fw.call(read, 0, PACKET, 32) == 1
        frame = fw.cpu.mem_read(PACKET, 32)
        text = f"test {i}".encode()
        assert frame[:4] == b"\x5a\xa5\x31" + bytes((len(text),))
        assert frame[4:31].rstrip(b"\0") == text
        assert frame[31] == sum(frame[2:31]) & 255
    assert fw.call(read, 0, PACKET, 32) == 0
    for length in (0, 1, 26, 27, 28, 50):
        fw.cpu.mem_write(BUFFER, b"x" * length + b"\0")
        fw.call(sym("trace_output"), BUFFER, limit=20000)
        assert fw.call(read, 0, PACKET, 32) == 1
        frame = fw.cpu.mem_read(PACKET, 32)
        assert frame[3] == (min(length, 27) if length else 27)
        if length:
            assert frame[4:31].rstrip(b"\0") == b"x" * min(length, 27)
        else:
            # The release counts an empty line as 27 bytes. The terminator
            # replaces only the first byte of the previous text in this slot.
            assert frame[4:10] == b"\0est 3"
    print("Trace mask, oldest-entry eviction, discard and line length boundaries passed")


def check_transfer(fw):
    buffer, start, retry, abort, commit = (sym("transfer_" + name) for name in ("buffer", "start", "retry", "abort", "commit"))
    active, poll, tick = sym("transfer_active"), sym("transfer_poll"), sym("transfer_tick")
    payload = bytes(range(256)) * 4
    data = fw.call(buffer, BUFFER)
    assert fw.cpu.mem_read(BUFFER, 2) == struct.pack("<H", len(payload))
    fw.cpu.mem_write(data, payload)
    assert fw.call(start, 0, BUFFER, BUFFER + 2) == fw.call(start, 1025, BUFFER, BUFFER + 2) == 2
    assert fw.call(retry, 1, 0) == 1
    assert fw.call(start, 1024, BUFFER, BUFFER + 2) == 0
    assert struct.unpack("<BxH", fw.cpu.mem_read(BUFFER, 4)) == (1, 43)
    assert not fw.call(buffer, BUFFER) and fw.call(start, 1, BUFFER, BUFFER + 2) == 1
    assert fw.call(poll, PACKET, 31) == 0
    assert fw.call(retry, 2, 0) == 2 and fw.call(retry, 1, 43) == 3

    def read_chunk(index):
        block = payload[24 * index:24 * (index + 1)]
        header = struct.pack("<BBBBBH", 0x5a, 0xa5, 0x39, len(block) + 3, 1, index)
        frame = (header + block).ljust(31, b"\0")
        assert fw.call(poll, PACKET, 32) == 32
        assert fw.cpu.mem_read(PACKET, 32) == frame + bytes([sum(frame[2:]) & 255])

    for index in range(43):
        read_chunk(index)
        assert fw.call(poll, PACKET, 32) == 0
    assert fw.call(retry, 1, 42) == 0
    for _ in range(5):
        read_chunk(42)
    assert fw.call(poll, PACKET, 32) == 0
    for _ in range(499):
        fw.call(tick)
    assert fw.call(active)
    fw.call(tick)
    assert not fw.call(active)

    # The identifier skips zero on wrap. A stale commit leaves the transfer active.
    for seq in range(2, 258):
        ident = (seq - 1) % 255 + 1
        assert fw.call(start, 1, BUFFER, BUFFER + 2) == 0
        assert fw.cpu.mem_read(BUFFER, 1)[0] == ident
        assert fw.call(commit, 0) == 2
        assert fw.call(abort if seq % 2 else commit, ident) == 0
        assert not fw.call(active)
    assert fw.call(start, 24, BUFFER, BUFFER + 2) == 0
    assert fw.call(poll, PACKET, 32) == 32
    for _ in range(199):
        fw.call(tick)
    assert fw.call(active)
    fw.call(tick)
    assert not fw.call(active)
    print("43 data chunks, partial tail, retries, timeout, abort and ID wrap passed")


def check_monitor(fw):
    for mode in range(4):
        fw.call(sym("monitor_mode"), mode)
        for channel in range(4):
            fw.call(sym("monitor_sent"), channel)
            fw.call(sym("monitor_received"), channel)
            for error in range(7):
                fw.call(sym("monitor_error"), channel, error)
        addr = fw.call(sym("monitor_report"))
        expected = (1, 1, 4) if mode else (0, 0, 0)
        for i in range(3):
            assert struct.unpack("<3I", fw.cpu.mem_read(addr + i * field("ChannelReport"), 12)) == expected
        assert fw.cpu.mem_read(addr + field("MonitorReport.flags"), 1)[0] == (0, 1, 3, 3)[mode]

    start = 0xffffff00
    fw.call(sym("monitor_mode"), 1)
    fw.call(sym("monitor_update"), start)
    totals = [
        (10, 4, 1, 10, 4, 1, 7500, 10, 10),
        (12, 8, 2, 2, 4, 1, 7500, 10, 6),
        (12, 8, 2, 0, 0, 0, 7500, 10, 4),
    ]
    for second, expected in enumerate(totals, 1):
        for _ in range(expected[3]):
            fw.call(sym("monitor_sent"), 1)
        for _ in range(expected[4]):
            fw.call(sym("monitor_received"), 1)
        for _ in range(expected[5]):
            fw.call(sym("monitor_error"), 1, 1)
        now = (start + second * 1000) & 0xffffffff
        fw.call(sym("monitor_update"), now - 1)
        addr = fw.call(sym("monitor_report"))
        assert struct.unpack("<I", fw.cpu.mem_read(addr + field("MonitorReport.seconds"), 4))[0] == second - 1
        fw.call(sym("monitor_update"), now)
        addr = fw.call(sym("monitor_report"))
        assert struct.unpack("<3I6H", fw.cpu.mem_read(addr + field("MonitorReport.channels[1]"), field("ChannelReport"))) == expected
        assert struct.unpack("<I", fw.cpu.mem_read(addr + field("MonitorReport.seconds"), 4))[0] == second
        assert fw.cpu.mem_read(addr + field("MonitorReport.channels[2]"), field("ChannelReport")) == bytes(field("ChannelReport"))
    print("Link monitor modes, errors, rates, peaks and timer wrap passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    firmware = Firmware(elf)
    check_queue(firmware)
    check_receive(Firmware(elf))
    check_link_event_race(Firmware(elf))
    check_transmit(firmware)
    check_uart(firmware)
    check_spi(firmware)
    check_notices(Firmware(elf))
    check_trace(Firmware(elf))
    check_transfer(Firmware(elf))
    check_monitor(Firmware(elf))
