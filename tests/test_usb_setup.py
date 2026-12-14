"""Check endpoint setup on both B80 targets using synthetic RAM and registers."""

from itertools import product
from struct import pack_into, unpack_from

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import ELF, TARGET
from tc32 import Routine, images, symbol_addresses, u

RAM, IO = 0x840000, 0x800000
ADDRESS = symbol_addresses(ELF.read_bytes())


def offset(name):
    return ADDRESS[name] - RAM


class Setup(Routine):
    def __init__(self, rom):
        super().__init__(rom, ADDRESS["setup_usb"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc == ADDRESS["analog_read"]:
            assert c.reg_read(UC_ARM_REG_R0) == 0x0B
            c.reg_write(UC_ARM_REG_R0, self.pullup)
        elif pc == ADDRESS["analog_write"]:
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

    pair = [Routine(rom, ADDRESS["set_hid"]) for rom in images()]
    pending = []
    for vm in pair:
        vm.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        vm.c.hook_add(u.UC_HOOK_MEM_READ, supply, pending, data, data)

    for report, length, stage in product((0x0200, 0x0300), (1, 8), (0, 1)):
        ram = bytearray([0x59]) * 0x4000
        pack_into("<BBHHH", ram, offset("setup"), 0x21, 9, report, 0, length)
        results = []
        for vm in pair:
            pending[:] = fifo
            writes, state = vm.call(bytes(ram), stage)
            results.append((writes, state, bytes(pending)))
        assert results[0] == results[1]
        writes, state, left = results[0]
        expected = []
        if stage and report == 0x0200 and length == 1:
            expected.append((ADDRESS["host_keyboard_status"], 1, fifo[0]))
        if stage and report == 0x0300:
            # Both releases read all eight bytes even for a shorter request.
            expected.append((ptr, 1, 0))
            expected.extend((ADDRESS["host_cmd"] + i, 1, v) for i, v in enumerate(fifo))
        assert writes == expected, (writes, expected)
        assert left == fifo[sum(a >= RAM for a, _, _ in expected):]
        for name in ("custom_read_dat", "custom_reg_cmd"):
            start = offset(name)
            assert state[start:start + 4] == ram[start:start + 4]
    print(f"{TARGET} SET_REPORT: keyboard status, feature bytes and untouched SDK words matched")


def check():
    stock, linked = map(Setup, images())
    for initial, mode in product((0, 0x35, 0x80, 0xFF), (0, 1, 2)):
        ram = bytearray([0x59]) * 0x4000
        ram[offset("default_input_mode")] = mode
        result = linked.run(ram, initial)
        assert result == stock.run(ram, initial)
        writes, state, analog = result
        assert analog == [(0x0B, initial | 0x80)]
        assert [v for a, _, v in writes if a == IO + 0x10E] == [0xFF, 0x7E]
        fifo = [(a - IO - 0x128, v) for a, _, v in writes if IO + 0x128 <= a < IO + 0x130]
        assert fifo == list(enumerate((0x20, 0x40, 0x60, 0x80, 0xC0, 0xE0), 1))
        (callback,) = unpack_from("<I", state, offset("set_report_callback"))
        assert callback == (ADDRESS["usb_callback"] | 1)
        assert unpack_from("BB", state, offset("usb_tx_queue") + 6) == (0, 0)
        report = offset("controller_state")
        assert unpack_from("<4H", state, report + 8) == (128,) * 4
        assert state[report + 44] == (0xA5, 3, 0x59)[mode]
        if TARGET == "controller":
            flags = (
                "ef_cache_pending", "pending_xinput_report", "pending_short", "ee_group_mask", "ee_cache_pending"
            )
            assert all(state[offset(name)] == 0 for name in flags)
        else:
            assert state[offset("ef_pending")] == 0x59
    print(f"{TARGET} USB setup: FIFO order, endpoint mask, callback, pull-up and input state matched")


if __name__ == "__main__":
    check()
    check_set_report()
