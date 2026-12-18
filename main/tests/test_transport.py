"""Exercise SRAM queues through the Thumb bridges used by the main loop."""
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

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

    def serial_write(cpu, address, size, data):
        port, source, length, flags = (cpu.reg_read(UC_ARM_REG_R0 + i) for i in range(4))
        assert (port, length, flags) == (0, 32, 0)
        sent.append(bytes(cpu.mem_read(source, length)))
        cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

    hook = fw.cpu.hook_add(uc.UC_HOOK_CODE, serial_write, begin=SERIAL_WRITE, end=SERIAL_WRITE)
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


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_queue(firmware)
    check_transmit(firmware)
