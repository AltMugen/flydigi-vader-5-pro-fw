"""Exercise the dock UART callback and event queue without a physical dock."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware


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

    link = fw.call(0x08021ab8)
    status = fw.call(0x08011c34)

    def update(kind, data, size, delay):
        assert (kind, size, delay) == (0x80, 11, 0)
        cpu.mem_write(link, bytes(cpu.mem_read(data, size)))

    fw.stub(0x08013494, callbacks.append, 1)
    fw.stub(0x080126c8, transmit, 3)
    fw.stub(0x08021c48, update, 4)
    fw.call(0x08024e14)
    assert callbacks == [0x08024f99]

    def receive(data):
        cpu.mem_write(BUFFER, data)
        fw.call(callbacks[0], BUFFER, len(data))

    def stats():
        fw.call(0x08024f50, BUFFER)
        return struct.unpack("<10I4B", cpu.mem_read(BUFFER, 44))

    def event(capacity=36):
        cpu.mem_write(PACKET, b"!" * 38)
        if not fw.call(0x08024edc, PACKET, PACKET + 2, capacity, PACKET + 1):
            return None
        kind, length = cpu.mem_read(PACKET, 2)
        assert length <= capacity
        assert cpu.mem_read(PACKET + 2 + length, 36 - length) == b"!" * (36 - length)
        return kind, cpu.mem_read(PACKET + 2, length)

    cpu.mem_write(link + 5, b"\1\0\7")
    cpu.mem_write(link + 10, b"\4")
    packet = frame(1, b"\2\3\1")
    for malformed in (packet[:4], packet[:-1], bytes(65), packet[:-1] + b"\0"):
        receive(malformed)
    receive(packet)
    receive(packet)
    assert stats() == (0, 6, 1, 1, 3, 1, 0, 0, 0, 0, 1, 8, 1, 0)
    fw.call(0x08024e3c, 0)
    assert sent == [frame(1, b"\7\1\4")]
    assert stats() == (1, 6, 1, 1, 3, 1, 1, 1, 0, 0, 0, 8, 1, 1)
    assert cpu.mem_read(status + 7, 2) == b"\1\1"
    assert event() == (2, b"\1\2\3\1")
    assert event() is None

    colors = bytes(range(36))
    receive(frame(2, b"\xff" + colors))
    fw.call(0x08024e3c, 0)
    assert event() == (1, colors)
    receive(frame(2, b"\x04\x11\x22\x33\x44"))
    fw.call(0x08024e3c, 0)
    assert event(6) == (1, b"\x11\x22\x33" + colors[3:6])
    assert stats()[6:10] == (3, 1, 2, 0)

    fw.call(0x08024e3c, 1499)
    assert event() is None
    fw.call(0x08024e3c, 1)
    assert event() == (2, bytes(4))
    assert cpu.mem_read(status + 7, 2) == bytes(2)
    assert cpu.mem_read(link + 6, 1) == b"\0"

    for i in range(3):
        fw.call(0x08024db4, 1, i, 0, 1)
    assert event() == (2, b"\1\0\0\1")
    assert event() == (2, b"\1\1\0\1")
    assert event() is None
    print("Dock frame validation, status, RGB updates, timeouts and queue overflow passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    check_dock(Firmware(Path(sys.argv[1]).read_bytes()))
