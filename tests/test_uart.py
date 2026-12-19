"""Check that reports to the main MCU leave one at a time with a pause between."""

from struct import pack

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

from match import TARGET
from tc32 import IO, RAM, Routine, firmware, initial_ram, offset, symbols, u

TICKS_PER_US = 16
# 32 bytes of ten bits at 1.5 Mbit/s, and the pause the main MCU frames on.
REPORT_US, IDLE_US, SLOTS = 214, 40, 4
SCRATCH = 0x1000


class Uart(Routine):
    def __init__(self, name):
        super().__init__(firmware(), symbols[name])
        self.c.mem_map(IO, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.sent = []

    def code(self, c, pc, n, arg):
        if pc != symbols["uart_send_dma"]:
            return super().code(c, pc, n, arg)
        frame = c.reg_read(UC_ARM_REG_R0)
        assert frame == symbols["uart_tx_frame"]
        assert bytes(c.mem_read(frame, 4)) == pack("<I", 32)
        self.sent.append(bytes(c.mem_read(frame + 4, 32)))
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def at(self, ram, us, *args):
        self.sent = []
        self.c.mem_write(IO + 0x740, pack("<I", (us * TICKS_PER_US) & 0xFFFFFFFF))
        _, state = self.call(bytes(ram), *args)
        ram[:len(state)] = state
        return self.sent


def report(i):
    return bytes([0x5A, 0xA5, i]) + bytes([i] * 29)


def check():
    reply, service = Uart("uart_reply"), Uart("service_uart")

    def send(ram, us, i):
        ram[SCRATCH:SCRATCH + 32] = report(i)
        return reply.at(ram, us, RAM + SCRATCH)

    for start in (1000, 0xFFFFFFFF // TICKS_PER_US - 100):
        ram = initial_ram()
        # An idle line takes a report at once, and nothing is left to service.
        assert send(ram, start, 1) == [report(1)]
        assert service.at(ram, start + 1000) == []

        # Reports that arrive while one is on the line wait their turn and
        # leave in order, one per slot. The fifth finds the queue full.
        slot = REPORT_US + IDLE_US
        t = start + 2000
        assert send(ram, t, 1) == [report(1)]
        for i in range(2, 2 + SLOTS + 1):
            assert send(ram, t + 5 * i, i) == []
        for i in range(2, 2 + SLOTS):
            due = t + slot * (i - 1)
            assert service.at(ram, due - 2) == [], i
            assert service.at(ram, due + 2) == [report(i)], i
            t = due + 2 - slot * (i - 1)
        assert service.at(ram, t + slot * (SLOTS + 2)) == []

        # A report behind a queued one keeps its place even on a free line.
        t += 10000
        assert send(ram, t, 1) == [report(1)]
        assert send(ram, t + 10, 2) == []
        assert send(ram, t + 1000, 3) == []
        assert service.at(ram, t + 1001) == [report(2)]
        assert service.at(ram, t + 1002) == []
        assert service.at(ram, t + 1002 + slot) == [report(3)]
    print(f"{TARGET} UART: reports leave in order, one per slot, across clock wraparound")


if __name__ == "__main__":
    check()
