"""Interrupt the linked controller at each instruction of frame preparation.

Check the DMA address and every subsequent store. No assumption about when
the B80 fetches individual bytes, or how often an interrupt lands here.
"""

from itertools import product
from struct import pack, unpack_from

from tc32 import IO, RAM, Routine, firmware, initial_ram, offset, region, symbols, u

IRQ_ENABLE = IO + 0x643
DMA3_ADDR = IO + 0xC0C
EE, EF = 0xEE, 0xEF
HEADER = pack("<IBB", 36, 35, 2)


def report(kind, sample):
    raw = bytearray(32)
    raw[:3] = bytes([0x5A, 0xA5, kind])
    if kind == EE:
        raw[3:7] = bytes.fromhex("10 01 00 10")  # Gamepad, A held
        raw[10] = 64  # RT
        raw[11:19] = bytes([sample]) * 8
    else:
        raw[3:6] = bytes.fromhex("f7 ff f9")
        raw[11], raw[16] = 0x10, 64
        raw[17:31] = bytes([sample]) * 14
    raw[31] = sum(raw[2:31]) & 255
    return bytes(raw)


def packet(kind, sample):
    data = report(kind, sample)
    # The EE cache merges input groups and omits the UART checksum.
    return HEADER + (data if kind == EF else data[:31] + b"\0") + bytes(2)


def staged(ram):
    addr, = unpack_from("<I", ram, offset("rf_tx_source"))
    if not addr:
        return None
    assert addr in (symbols["tx"], symbols["tx"] + 40)
    return bytes(ram[addr - RAM:addr - RAM + 40])


class Radio(Routine):
    def __init__(self, entry):
        super().__init__(firmware(), symbols[entry])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def run(self, ram):
        writes, state = self.call(bytes(ram))
        ram[:len(state)] = state
        return writes


class Foreground(Radio):
    def __init__(self):
        super().__init__("service_tx")
        self.timer = Radio("tx_timer")
        self.uart = Radio("parse_input")

    def input(self, ram, kind, sample):
        ram[region("uart_rx_frame", 36)] = pack("<I", 32) + report(kind, sample)
        self.uart.run(ram)
        assert self.uart.result == 1

    def run(self, ram, at=None, interrupt=None):
        self.at, self.interrupt = at, interrupt
        self.steps = 0
        self.c.mem_write(IRQ_ENABLE, b"\x01")
        super().run(ram)
        assert self.c.mem_read(IRQ_ENABLE, 1) == b"\x01"
        assert self.at is None, "interrupt never serviced"
        return self.steps

    def code(self, c, pc, size, arg):
        super().code(c, pc, size, arg)
        self.steps += 1
        if self.at is None or self.steps < self.at or not c.mem_read(IRQ_ENABLE, 1)[0]:
            return
        # A masked IRQ waits for irq_restore. Keep the two stacks separate.
        ram = c.mem_read(RAM, 0x4000)
        self.interrupt(ram)
        c.mem_write(RAM, bytes(ram[:0x3E00]))
        self.at = None
        self.resume = len(self.stores)


def setup(vm, kind, slot):
    ram = initial_ram()
    ram[offset("radio_link_state")] = 3
    ram[offset("peer_synced")] = 1
    ram[offset("app_config") + 10] = 1
    ram[offset("last_ef")] = int(kind == EE)
    vm.input(ram, EE, 1)
    vm.input(ram, EF, 1)
    if slot is None:
        return ram
    if slot:
        vm.run(ram)
        vm.input(ram, kind, 1)
    vm.run(ram)
    assert staged(ram) == packet(kind, 1)
    return ram


def timer_sweep(vm, kind, slot, refresh):
    ram = setup(vm, kind, slot)
    if refresh:
        vm.input(ram, kind, 2)
    expected = {}
    if slot is not None:
        expected[offset("tx") + slot * 40] = packet(kind, 1)
    if refresh:
        expected[offset("tx") + (1 - slot) * 40] = packet(kind, 2)
    if slot is None:
        expected[offset("tx")] = packet(kind, 1)
    seen = set()

    def fire(mem):
        writes = vm.timer.run(mem)
        addresses = [v for a, n, v in writes if a == DMA3_ADDR and n == 2]
        if not addresses:
            assert slot is None
            vm.dma = None
            return
        dma, = addresses
        sent = bytes(mem[dma:dma + 40])
        assert sent == expected[dma], ("torn frame", sent.hex())
        seen.add(dma)
        vm.dma = RAM + dma

    steps = vm.run(ram.copy())
    for at in range(1, steps + 1):
        state = ram.copy()
        vm.run(state, at, fire)
        if vm.dma is None:  # First publication missed this tick.
            assert staged(state) == packet(kind, 1)
            continue
        for addr, size, _ in vm.stores[vm.resume:]:
            assert addr + size <= vm.dma or addr >= vm.dma + 40, (
                "write to active DMA slot", hex(kind), slot, at, hex(addr))
        assert state[offset("transmit_state")] == 1
        assert all(a != DMA3_ADDR for a, _, _ in vm.timer.run(state))
    assert seen == set(expected)
    return steps


def uart_sweep(vm, kind, slot):
    ram = setup(vm, kind, slot)
    vm.input(ram, kind, 2)
    # Include the revision counter rollover.
    ram[offset("uart_revision")] = 255
    steps = vm.run(ram.copy())
    complete = {packet(kind, 1) if slot is not None else None, packet(kind, 2), packet(kind, 3)}
    for at in range(1, steps + 1):
        state = ram.copy()
        vm.run(state, at, lambda mem: vm.input(mem, kind, 3))
        assert staged(state) in complete, ("partial UART snapshot", hex(kind), at)
        vm.run(state)
        assert staged(state) == packet(kind, 3), ("lost UART update", hex(kind), at)
    return steps


if __name__ == "__main__":
    vm = Foreground()
    timers = sum(timer_sweep(vm, *args) for args in product((EE, EF), range(2), range(2)))
    timers += sum(timer_sweep(vm, kind, None, False) for kind in (EE, EF))
    updates = sum(uart_sweep(vm, *args) for args in product((EE, EF), (None, 0, 1)))
    print(f"TX: {timers} timer and {updates} UART positions passed across both DMA slots")
