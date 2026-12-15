"""Offline checks of factory queue semantics. Run with both F5_TARGET values.

Use the same REFERENCE, OUT and Python environment as tests/check.py.
These assertions document stock behavior, including dropped bytes.
"""

from struct import pack, unpack_from

from match import ELF, TARGET
from tc32 import IO, RAM, Routine, images, initial_ram, symbol_addresses, u, watch_reserved

ELF_DATA = ELF.read_bytes()
SYM = symbol_addresses(ELF_DATA)
COMMANDS = "radio_command_queue" if TARGET == "controller" else "radio_tx_queue"


def indices(ram, queue):
    return unpack_from("BB", ram, SYM[queue] - RAM + 6)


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
            vm = Routine(self.rom, SYM[name])
            vm.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
            watch_reserved(vm.c)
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
        data = bytes(v for a, _, v in writes if a == IO + 0x11C)
        ack = [v for a, _, v in writes if a == IO + 0x124]
        assert ack == ([1] if data else [])
        return vm.result, data


def vendor(run):
    start = SYM["usb_ep0_rx_buffer"] - RAM
    info = SYM["device_info"] - RAM
    expected = bytes.fromhex("05 01 08 00 04 03 02 01 78 56 34 12") + bytes(52)

    def request(ram, busy):
        ram[info:info + 4] = pack("<I", 0x12345678)
        # Assemble a vendor info report in eight EP0 data callbacks.
        run.fifo[:] = bytes([5, 1]) + bytes(62)
        for consumed in range(8, 65, 8):
            _, data = run.call(ram, "usb_callback", 1, 5, 64, busy=busy)
            assert len(run.fifo) == 64 - consumed
            for name in ("usb_rx_length", "vendor_offset"):
                assert unpack_from("<H", ram, SYM[name] - RAM)[0] == consumed % 64
            if consumed < 64:
                assert not data
        assert ram[start:start + 64] == expected
        return data

    assert request(initial_ram(ELF_DATA), False) == expected
    ram = initial_ram(ELF_DATA)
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
    assert unpack_from("<I", ram, SYM["vendor_send_time"] - RAM)[0] == 0
    assert not run.call(ram, "service_vendor", tick=32001)[1]
    assert indices(ram, "usb_tx_queue") == (2, 1)


def commands(run):
    q = SYM[COMMANDS]
    ram = initial_ram(ELF_DATA)
    assert unpack_from("<IH", ram, q - RAM) == (39, 12)

    def push(data):
        ram[0x600:0x600 + len(data)] = data
        return run.call(ram, "queue_command", q, RAM + 0x600, len(data))[0]

    # Exactly 37 payload bytes fill the stride. The lower layer rejects
    # that size even though queue_command accepts it for comparison.
    for n, result in ((38, 0), (37, 1), (36, 1)):
        assert push(bytes(n)) == result
        assert indices(ram, COMMANDS) == (int(n == 36), 0)
    run.call(ram, "queue_reset", q)
    assert push(bytes(32)) == 1
    # The comparison includes two header bytes and omits the last two data bytes.
    for pos in (30, 31, 29):
        msg = bytearray(32)
        msg[pos] = 1
        assert push(msg) == int(pos == 29)
    assert indices(ram, COMMANDS) == (2, 0)
    run.call(ram, "queue_reset", q)
    for i in range(13):
        assert push(bytes([i]) * 32) == 1
    assert indices(ram, COMMANDS) == (12, 0)
    # The 13th push reported success without adding a record.
    for i in (4, 5, 6, 7, 4, 5, 6, 7, 8, 9, 10, 11):
        p = run.call(ram, "queue_front", q)[0] - RAM
        assert ram[p:p + 34] == bytes([32, 2]) + bytes([i]) * 32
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
    for label, raw in zip(("factory", "linked"), images()):
        runner = Runner(raw)
        vendor(runner)
        commands(runner)
        print(f"{TARGET} {label}: EP4 retry, pending reply, queue aliasing and duplicate rules passed")
