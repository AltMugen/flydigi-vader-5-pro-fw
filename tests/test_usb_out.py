"""Bound USB OUT packets by the report buffers in both builds.

The endpoint pointer register is host controlled. A packet longer than the
receive buffer must be acknowledged without reaching the report handlers.
"""

from itertools import product

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import TARGET
from tc32 import IO, RAM, Routine, firmware, initial_ram, symbols, u

EP_IRQ, EP_PTR, EP_DATA, EP_CTRL = IO + 0x139, IO + 0x110, IO + 0x118, IO + 0x120
BUFFER = 32 if TARGET == "controller" else 64
# The receiver copies an accepted report into a 36-byte frame.
FRAME = 45 if TARGET == "controller" else 36


class Poll(Routine):
    def __init__(self):
        super().__init__(firmware(), symbols["poll_usb"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc != symbols["handle_output"]:
            return super().code(c, pc, n, arg)
        size = c.reg_read(UC_ARM_REG_R1)
        self.reports.append(bytes(c.mem_read(c.reg_read(UC_ARM_REG_R0), size)))
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run(self, endpoint, size):
        self.reports = []
        self.c.mem_write(IO, bytes(0x2000))
        self.c.mem_write(EP_IRQ, bytes([1 << endpoint]))
        self.c.mem_write(EP_PTR + endpoint, bytes([size]))
        self.c.mem_write(EP_DATA + endpoint, b"\x77")
        # A stack overrun fails the saved-register and return checks in call().
        writes, _ = self.call(bytes(initial_ram()), limit=20000)
        assert [v for a, _, v in writes if a == EP_CTRL + endpoint] == [1]
        return self.reports


def receive():
    poll = Poll()
    count = 0
    for endpoint, size in product((5, 6), (0, 8, 32, 33, 64, 65, 255)):
        want = [b"\x77" * size] if size <= BUFFER else []
        assert poll.run(endpoint, size) == want, (endpoint, size)
        count += 1
    print(f"{TARGET} USB OUT: {count} packet sizes around the {BUFFER}-byte buffer passed")


def handle():
    """Reports beyond the frame leave RAM untouched, whatever their prefix."""
    vm = Routine(firmware(), symbols["handle_output"])
    vm.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
    limit = 32 if TARGET == "controller" else FRAME
    src = 0x3E00
    count = 0
    for prefix, size in product(("5aa5ef", "5aa512", "5aa557", "5aa553", "0008", "aaab11"),
                                (limit + 1, 40, 64, 255)):
        ram = initial_ram()
        ram[src:src + 3] = bytes.fromhex(prefix).ljust(3, b"\0")
        ram[src + 3:src + 256] = b"\x77" * 253
        vm.c.mem_write(IO, bytes(0x2000))
        vm.c.mem_write(IO + 0x10B, b"\x01")
        writes, state = vm.call(bytes(ram), RAM + src, size)
        assert not [a for a, _, _ in writes if a >= IO], (prefix, size)
        assert state == ram[:len(state)], (prefix, size)
        count += 1
    print(f"{TARGET} USB OUT: {count} oversized reports left RAM unchanged")


if __name__ == "__main__":
    receive()
    handle()
