"""Check endpoint setup on both B80 targets using synthetic RAM and registers."""

from itertools import product
from struct import pack_into, unpack_from

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import TARGET
from tc32 import IO, RAM, Routine, firmware, offset, symbols, u


class Setup(Routine):
    def __init__(self, rom):
        super().__init__(rom, symbols["setup_usb"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc == symbols["analog_read"]:
            assert c.reg_read(UC_ARM_REG_R0) == 0x0B
            c.reg_write(UC_ARM_REG_R0, self.pullup)
        elif pc == symbols["analog_write"]:
            self.analog.append((c.reg_read(UC_ARM_REG_R0), c.reg_read(UC_ARM_REG_R1)))
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run(self, ram, initial):
        self.analog = []
        self.pullup = initial
        self.c.mem_write(IO, bytes([initial]) * 0x2000)
        writes, state = self.call(bytes(ram))
        return writes, state, self.analog


def check_set_report():
    # SET_REPORT on EP0. Data is read one byte at a time from the same register.
    fifo = bytes(range(0x31, 0x39))
    ptr, data = IO + 0x100, IO + 0x101

    def supply(c, mode, addr, size, value, pending):
        assert size == 1
        c.mem_write(data, bytes([pending.pop(0)]))

    vm = Routine(firmware(), symbols["set_hid"])
    pending = []
    vm.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
    vm.c.hook_add(u.UC_HOOK_MEM_READ, supply, pending, data, data)

    for report, length, stage in product((0x0200, 0x0300), (1, 8), (0, 1)):
        ram = bytearray([0x59]) * 0x4000
        pack_into("<BBHHH", ram, offset("setup"), 0x21, 9, report, 0, length)
        pending[:] = fifo
        writes, state = vm.call(bytes(ram), stage)
        left = bytes(pending)
        expected = []
        if stage and report == 0x0200 and length == 1:
            expected.append((symbols["host_keyboard_status"], 1, fifo[0]))
        if stage and report == 0x0300:
            # Both releases read all eight bytes even for a shorter request.
            expected.append((ptr, 1, 0))
            expected.extend((symbols["host_cmd"] + i, 1, v) for i, v in enumerate(fifo))
        assert writes == expected, (writes, expected)
        assert left == fifo[sum(a >= RAM for a, _, _ in expected):]
        for address, _, value in expected:
            if address >= RAM:
                ram[address - RAM] = value
        assert state == ram[:len(state)]
    print(f"{TARGET} SET_REPORT: keyboard status, feature bytes and untouched RAM checked")


def check():
    linked = Setup(firmware())
    for initial, mode in product((0, 0x35, 0x80, 0xFF), (0, 1, 2)):
        ram = bytearray([0x59]) * 0x4000
        ram[offset("default_input_mode")] = mode
        result = linked.run(ram, initial)
        writes, state, analog = result
        assert analog == [(0x0B, initial | 0x80)]
        assert [v for a, _, v in writes if a == IO + 0x10E] == [0xFF, 0x7E]
        fifo = [(a - IO - 0x128, v) for a, _, v in writes if IO + 0x128 <= a < IO + 0x130]
        assert fifo == list(enumerate((0x20, 0x40, 0x60, 0x80, 0xC0, 0xE0), 1))
        (callback,) = unpack_from("<I", state, offset("set_report_callback"))
        assert callback == (symbols["usb_callback"] | 1)
        assert unpack_from("BB", state, offset("usb_tx_queue") + 6) == (0, 0)
        report = offset("controller_state")
        assert unpack_from("<4H", state, report + 8) == (128,) * 4
        assert state[report + 44] == (0xA5, 3, 0x59)[mode]
        if TARGET == "controller":
            assert not state[offset("pending_xinput_report")]
            assert not state[offset("pending_short")]
            assert not state[offset("ef_cache") + 32]
            assert not state[offset("ee_cache") + 32]
            assert state[offset("ee_cache") + 4] == 1  # gamepad only
        else:
            assert state[offset("ef_ready")] == 0x59
    print(f"{TARGET} USB setup: FIFO order, endpoint mask, callback, pull-up and input state matched")


if __name__ == "__main__":
    check()
    check_set_report()
