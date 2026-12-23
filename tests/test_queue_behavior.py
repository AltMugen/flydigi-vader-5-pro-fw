"""Offline checks of queue semantics. Run with both F5_TARGET values.

The EP4 retry and duplicate rules document stock behavior, including
dropped bytes. Command queues hold eight records and reject the ninth.
"""

from struct import pack, unpack_from
from ctypes import c_int32

from match import TARGET
from tc32 import IO, RAM, Routine, firmware, initial_ram, symbols, u

COMMANDS = "radio_command_queue" if TARGET == "controller" else "radio_tx_queue"


def indices(ram, queue):
    return unpack_from("BB", ram, symbols[queue] - RAM + 6)


class Runner:
    def __init__(self, rom):
        self.rom = rom
        self.routines = {}
        self.fifo = bytearray()

    def supply_ep0(self, cpu, mode, addr, size, value, arg):
        assert size == 1 and self.fifo
        cpu.mem_write(addr, bytes([self.fifo.pop(0)]))

    def call(self, ram, name, *args, busy=False, tick=1):
        if name not in self.routines:
            vm = Routine(self.rom, symbols[name])
            vm.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
            if name == "usb_callback":
                fifo = IO + 0x101
                vm.c.hook_add(u.UC_HOOK_MEM_READ, self.supply_ep0, begin=fifo, end=fifo)
            self.routines[name] = vm
        vm = self.routines[name]
        vm.c.mem_write(IO, bytes(0x2000))
        vm.c.mem_write(IO + 0x10B, b"\x01")
        vm.c.mem_write(IO + 0x124, bytes([busy]))
        vm.c.mem_write(IO + 0x740, pack("<I", tick))
        writes, state = vm.call(bytes(ram), *args)
        ram[:len(state)] = state
        if name == "queue_command" and TARGET == "controller":
            assert vm.c.mem_read(IO + 0x643, 1) == b"\0"  # Preserve masked IRQs in the UART handler.
        data = bytes(v for a, _, v in writes if a == IO + 0x11C)
        ack = [v for a, _, v in writes if a == IO + 0x124]
        assert ack == ([1] if data else [])
        return vm.result, data


def vendor(run):
    start = symbols["usb_ep0_rx_buffer"] - RAM
    info = symbols["device_info"] - RAM
    expected = bytes.fromhex("05 01 08 00 04 03 02 01 78 56 34 12") + bytes(52)

    def request(ram, busy):
        ram[info:info + 4] = pack("<I", 0x12345678)
        # Assemble a vendor info report in eight EP0 data callbacks.
        run.fifo[:] = bytes([5, 1]) + bytes(62)
        for consumed in range(8, 65, 8):
            _, data = run.call(ram, "usb_callback", 1, 5, 64, busy=busy)
            assert len(run.fifo) == 64 - consumed
            for name in ("usb_rx_length", "vendor_offset"):
                assert unpack_from("<H", ram, symbols[name] - RAM)[0] == consumed % 64
            if consumed < 64:
                assert not data
        assert ram[start:start + 64] == expected
        return data

    assert request(initial_ram(), False) == expected
    ram = initial_ram()
    for _ in range(2):
        assert not request(ram, True)
    assert indices(ram, "usb_tx_queue") == (2, 0)
    # Exactly 600 us is too early. A busy endpoint leaves the timer armed.
    assert not run.call(ram, "service_vendor", tick=9601)[1]
    assert not run.call(ram, "service_vendor", tick=9602, busy=True)[1]
    assert indices(ram, "usb_tx_queue") == (2, 0)
    # The raw report ID becomes the length. The first two bytes are skipped.
    assert run.call(ram, "service_vendor", tick=9603)[1] == expected[2:7]
    assert indices(ram, "usb_tx_queue") == (2, 1)
    assert unpack_from("<I", ram, symbols["vendor_send_time"] - RAM)[0] == 0
    assert not run.call(ram, "service_vendor", tick=32001)[1]
    assert indices(ram, "usb_tx_queue") == (2, 1)


def commands(run):
    q = symbols[COMMANDS]
    ram = initial_ram()
    assert unpack_from("<IH", ram, q - RAM) == (39, 8)

    def push(data):
        ram[0x600:0x600 + len(data)] = data
        return c_int32(run.call(ram, "queue_command", q, RAM + 0x600, len(data))[0]).value

    # Exactly 37 payload bytes fill the stride.
    for n, result, stored in ((38, -2, 0), (37, 1, 1), (36, 1, 2)):
        assert push(bytes(n)) == result
        assert indices(ram, COMMANDS) == (stored, 0)
    run.call(ram, "queue_reset", q)
    assert push(bytes(32)) == 1
    # All payload bytes count; transport retry count does not.
    assert push(bytes(32)) == 0
    first = run.call(ram, "queue_front", q)[0] - RAM
    ram[first + 1] = 1
    assert push(bytes(32)) == 0
    for pos in (30, 31, 29):
        msg = bytearray(32)
        msg[pos] = 1
        assert push(msg) == 1
    assert push(bytes(31)) == 1
    assert indices(ram, COMMANDS) == (5, 0)
    run.call(ram, "queue_reset", q)
    for i in range(8):
        assert push(bytes([i]) * 32) == 1
    assert push(bytes([8]) * 32) == -1
    assert push(bytes(32)) == 0  # exact front, no new slot
    assert indices(ram, COMMANDS) == (8, 0)
    # The ninth push explicitly reports full without changing any record.
    for i in range(8):
        p = run.call(ram, "queue_front", q)[0] - RAM
        assert ram[p:p + 34] == bytes([32, 2]) + bytes([i]) * 32
        run.call(ram, "queue_pop", q)
    assert run.call(ram, "queue_front", q)[0] == 0
    assert push(bytes([8]) * 32) == 1
    assert indices(ram, COMMANDS) == (9, 8)
    run.call(ram, "queue_reset", q)

    # Records stay in order while the eight-bit cursors wrap past 255.
    ram[q - RAM + 6:q - RAM + 8] = bytes([250, 250])
    for i in range(8):
        assert push(bytes([i + 1]) * 32) == 1
    assert indices(ram, COMMANDS) == (2, 250)
    for i in range(8):
        p = run.call(ram, "queue_front", q)[0] - RAM
        assert ram[p:p + 34] == bytes([32, 2]) + bytes([i + 1]) * 32
        run.call(ram, "queue_pop", q)
    assert run.call(ram, "queue_front", q)[0] == 0

    # Both cursors are eight-bit counters. A wrapped head can still be ahead.
    ram[q - RAM + 6:q - RAM + 8] = bytes([255, 255])
    assert push(bytes(32)) == 1
    assert indices(ram, COMMANDS) == (0, 255)
    assert run.call(ram, "queue_size", q)[0] == 1
    run.call(ram, "queue_pop", q)
    assert indices(ram, COMMANDS) == (0, 0)


if __name__ == "__main__":
    raw = firmware()
    runner = Runner(raw)
    vendor(runner)
    commands(runner)
    print(f"{TARGET}: EP4 retry, pending reply, queue capacity, wrap and duplicate rules passed")
