"""Exercise SRAM queues through the Thumb bridges used by the main loop."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, PACKET, Firmware

RX_QUEUE = 0x20003304
SERIAL_WRITE = 0x080126bc


def check_queue(fw):
    fw.call(0x0801d724)
    put, pop, peek, count = 0x08030208, 0x08030218, 0x08030220, 0x080301e8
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


def check_transmit(fw):
    sent = []

    def serial_write(port, source, length, flags):
        assert (port, length, flags) == (0, 32, 0)
        sent.append(bytes(fw.cpu.mem_read(source, length)))

    hook = fw.stub(SERIAL_WRITE, serial_write, 4)
    fw.call(0x0801d724)
    for i in range(6):
        fw.cpu.mem_write(PACKET, bytes([i]) * 32)
        fw.call(0x0801d634, PACKET, i >= 2)
    fw.cpu.mem_write(PACKET, b"!" * 32)
    fw.call(0x0801d684, PACKET)
    assert fw.call(0x0801d674) == 4
    assert fw.call(0x0801d6ac) == 1
    for _ in range(6):
        fw.call(0x0801d6bc)
    fw.cpu.hook_del(hook)
    assert sent == [b"!" * 32] + [bytes([i]) * 32 for i in (0, 2, 3, 4)]
    fw.call(0x0801d73c, BUFFER)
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
    fw.call(0x08013494, callback | 1)
    fw.call(0x080136fc, callback | 1)

    cpu.mem_write(0x40013800, struct.pack("<4I", 16, 0, 0, 16))
    for length, available in ((6, 6), (6, 5), (100, 100), (101, 101), (6, 3)):
        frame = bytes([0x5a, 0xa5, 0x24, length - 3]) + bytes(range(length - 4))
        data = b"noise" + frame[:available]
        cpu.mem_write(0x200047cc, data)
        cpu.mem_write(0x4002005c, struct.pack("<I", 200 - len(data)))
        fw.call(0x080134a0)
        assert received == ([frame] if length <= 100 and available >= length else [])
        assert cpu.mem_read(0x4002005c, 4) == struct.pack("<I", 200)
        received.clear()

    cpu.mem_write(0x40004800, struct.pack("<I", 16))
    frame = b"\x5a\xa5" + bytes(range(30))
    for offset in (0, 1, 67, 68):
        cpu.mem_write(0x20004900, bytes(offset) + frame)
        fw.call(0x08013708)
        # The last possible start at 100 - 32 is skipped in this version.
        assert received == ([frame] if offset < 68 else [])
        assert cpu.mem_read(0x20004900, 100) == bytes(100)
        assert cpu.mem_read(0x40020034, 4) == struct.pack("<I", 100)
        received.clear()

    for size in (1, 32, 100):
        fw.call(0x080136c4, PACKET, size, 0)
        assert cpu.mem_read(0x40020020, 4) == struct.pack("<I", 32)
        assert cpu.mem_read(0x40020028, 4) == struct.pack("<I", PACKET)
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

    fw.stub(0x08010ecc, send, 2)
    fw.stub(0x08010ed0, lambda port: sent[-1] ^ 255, 1)
    tx = bytes(range(48))
    for size in (0, 1, 32, 48):
        sent.clear()
        cpu.mem_write(PACKET, tx)
        cpu.mem_write(BUFFER, bytes(48))
        fw.call(0x08012600, PACKET, BUFFER, size, limit=50000)
        n = min(size, 32)
        assert bytes(sent) == tx[:n] + bytes(n)
        assert cpu.mem_read(PACKET, 48) == bytes(x ^ 255 for x in tx[:n]) + tx[n:]
        assert cpu.mem_read(BUFFER, 48) == b"\xff" * n + bytes(48 - n)
    print("Companion SPI directions, in-place exchange and transfer limit passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_queue(firmware)
    check_transmit(firmware)
    check_uart(firmware)
    check_spi(firmware)
