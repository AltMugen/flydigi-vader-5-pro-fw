"""Exercise the dock UART callback and event queue without a physical dock."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware
from test_transport import interrupted
from elf import field, status, sym


def frame(command, payload):
    body = bytes([command, len(payload) + 2]) + payload
    return b"\x5a\xa5" + body + bytes([sum(body) & 255])


def check_dock(fw):
    callbacks = []
    sent = []
    cpu = fw.cpu

    def transmit(data, size, flags):
        assert flags == 0
        sent.append(cpu.mem_read(data, size))

    live = fw.call(sym("device_status"))

    fw.stub(sym("uart1_set_callback"), callbacks.append, 1)
    fw.stub(sym("serial_write_half_duplex"), transmit, 3)
    fw.call(sym("dock_init"))
    assert callbacks == [sym("receive_dock_frame") | 1]

    def receive(data):
        cpu.mem_write(BUFFER, data)
        fw.call(callbacks[0], BUFFER, len(data))

    def stats():
        fw.call(sym("dock_stats"), BUFFER)
        return struct.unpack("<10I4B", cpu.mem_read(BUFFER, 44))

    def event(capacity=36):
        cpu.mem_write(PACKET, b"!" * 38)
        if not fw.call(sym("next_dock_event"), PACKET, PACKET + 2, capacity, PACKET + 1):
            return None
        kind, length = cpu.mem_read(PACKET, 2)
        assert length <= capacity
        assert cpu.mem_read(PACKET + 2 + length, 36 - length) == b"!" * (36 - length)
        return kind, cpu.mem_read(PACKET + 2, length)

    cpu.mem_write(live, status(charging=1, percent=7, extra=4))
    packet = frame(1, b"\2\3\1")
    for malformed in (packet[:4], packet[:-1], bytes(65), packet[:-1] + b"\0"):
        receive(malformed)
    receive(packet)
    receive(packet)
    assert stats() == (0, 6, 1, 1, 3, 1, 0, 0, 0, 0, 1, 8, 1, 0)
    fw.call(sym("dock_update"), 0)
    assert sent == [frame(1, b"\7\1\4")]
    assert stats() == (1, 6, 1, 1, 3, 1, 1, 1, 0, 0, 0, 8, 1, 1)
    assert cpu.mem_read(live, len(status())) == status(charging=1, percent=7, extra=4, cable=1,
                                                       connected=1)
    assert event() == (2, b"\1\2\3\1")
    assert event() is None

    colors = bytes(range(36))
    receive(frame(2, b"\xff" + colors))
    fw.call(sym("dock_update"), 0)
    assert event() == (1, colors)
    receive(frame(2, b"\x04\x11\x22\x33\x44"))
    fw.call(sym("dock_update"), 0)
    assert event(6) == (1, b"\x11\x22\x33" + colors[3:6])
    assert stats()[6:10] == (3, 1, 2, 0)

    fw.call(sym("dock_update"), 1499)
    assert event() is None
    fw.call(sym("dock_update"), 1)
    assert event() == (2, bytes(4))
    assert cpu.mem_read(live, len(status())) == status(charging=1, percent=7, extra=4)

    for i in range(3):
        receive(frame(1, bytes([i, 0, 1])))
        fw.call(sym("dock_update"), 0)
    assert event() == (2, b"\1\0\0\1")
    assert event() == (2, b"\1\1\0\1")
    assert event() is None
    print("Dock frame validation, status, RGB updates, timeouts and queue overflow passed")


def check_interrupted(fw):
    # A frame that the interrupt delivers while the loop handles the previous
    # one is dropped as busy, or handled whole on the next pass if the loop is
    # done; the frame in hand stays as it was.
    cpu = fw.cpu
    callbacks, handled = [], []
    fw.stub(sym("uart1_set_callback"), callbacks.append, 1)
    fw.stub(sym("handle_dock_status"),
            lambda data, length: handled.append(bytes(cpu.mem_read(data, length))), 2)
    first, second = frame(1, b"\1\2\3"), frame(1, b"\4\5\6")
    process = sym("process_dock_frame")
    at, steps = 0, 1
    while at <= steps:
        callbacks.clear()
        fw.call(sym("dock_serial_init"))
        cpu.mem_write(BUFFER, first)
        fw.call(callbacks[0], BUFFER, len(first))
        cpu.mem_write(BUFFER + 64, second)
        handled.clear()
        steps = interrupted(fw, (process,), at, (callbacks[0], BUFFER + 64, len(second)))
        fw.call(process)
        assert handled in ([b"\1\2\3"], [b"\1\2\3", b"\4\5\6"]), (at, handled)
        fw.call(sym("dock_stats"), BUFFER)
        received, accepted, busy = struct.unpack("<3I", cpu.mem_read(BUFFER + 4, 12))
        assert (received, accepted + busy) == (2, 2) and busy == (len(handled) == 1)
        at += 1
    print(f"Dock frame from an interrupt at each of {steps} instructions of the loop's side passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    check_dock(Firmware(Path(sys.argv[1]).read_bytes()))
    check_interrupted(Firmware(Path(sys.argv[1]).read_bytes()))
