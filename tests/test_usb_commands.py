"""Exercise E0 and F3 requests through handle_output and USB EP3 in both builds.

The TC32 model records radio stop and delay calls without driving peripherals.
"""

from itertools import product

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import ELF, TARGET
from tc32 import Routine, images, symbol_addresses, u

RAM = 0x840000
IO = 0x800000
REQUEST = RAM + 0x3E00
EP3_DATA, EP3_CTRL = IO + 0x11B, IO + 0x123
SYMBOL = symbol_addresses(ELF.read_bytes())
TONE = SYMBOL["emi"] - RAM
if TARGET == "controller":
    MODE, ENABLED = SYMBOL["app_config"] - RAM + 10, 2
else:
    MODE, ENABLED = SYMBOL["receiver_config"] - RAM + 6, 1


class Output(Routine):
    def __init__(self, rom):
        super().__init__(rom, SYMBOL["handle_output"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc == SYMBOL["rf_emi_stop"]:
            self.calls.append("stop")
        elif pc == SYMBOL["sleep_us"]:
            self.calls.append(c.reg_read(UC_ARM_REG_R0))
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run(self, ram, busy):
        self.calls = []
        self.c.mem_write(IO, bytes(0x2000))
        self.c.mem_write(IO + 0x10B, b"\x01")
        self.c.mem_write(EP3_CTRL, bytes([busy]))
        self.c.reg_write(UC_ARM_REG_R1, 32)
        writes, state = self.call(bytes(ram), REQUEST)
        return writes, state, self.calls


def assert_reply(writes, expected):
    data = bytes(v for addr, _, v in writes if addr == EP3_DATA)
    assert data == expected
    assert [v for addr, _, v in writes if addr == EP3_CTRL] == ([1] if expected else [])


def version(stock, linked):
    if TARGET == "dongle":
        from test_receiver import Trace, initial, offset
        trace = Trace()
        prefix = bytes.fromhex("5a a5 e0 01 00 02 00 85 04")
    else:
        prefix = bytes.fromhex("5a a5 e0 01 00 01 00 48 10")
    reply = prefix + bytes([sum(prefix[2:]) & 255]) + bytes(22)
    for busy in (0, 1):
        ram = initial() if TARGET == "dongle" else bytearray(0x4000)
        ram[REQUEST - RAM:REQUEST - RAM + 3] = bytes.fromhex("5a a5 e0")
        result = linked.run(ram, busy)
        assert stock.run(ram, busy) == result
        writes, state, calls = result
        assert not calls
        if TARGET == "controller":
            assert SYMBOL["report_version"] in linked.visited
        else:
            assert_reply(writes, b"")
            assert state[offset("version_pending")] == 1
            ram[:len(state)] = state
            writes, _ = trace.run("service_input", ram, busy_ep=3 if busy else 0)
            assert ram[offset("version_pending")] == 0
        assert_reply(writes, b"" if busy else reply)
    print(f"{TARGET} E0: device, version, checksum, padding and busy EP3 matched")


def tone(stock, linked):
    count = 0
    # Start in idle, waiting for start, running or waiting for restart.
    for phase, op, power, busy in product(range(4), (0, 1, 2, 3, 4, 255), (0, 63, 64, 255), (0, 1)):
        ram = bytearray(0x4000)
        active = ENABLED if phase else 0
        channel, level = 21, 12
        ram[MODE] = active
        ram[TONE:TONE + 3] = bytes([phase, channel, level])
        ram[REQUEST - RAM:REQUEST - RAM + 7] = bytes([0x5A, 0xA5, 0xF3, 4, op, power, 37])
        result = linked.run(ram, busy)
        assert stock.run(ram, busy) == result, (phase, op, power, busy)
        assert SYMBOL["report_mode"] in linked.visited
        writes, state, calls = result

        accepted = op <= 3 and power < 64
        stop = accepted and op in (0, 2)
        assert calls == (["stop", 50000] if stop else [])
        if stop:
            phase = 0
            if op == 0:  # EXIT clears settings. STOP retains them.
                active = channel = level = 0
        elif accepted and op == 1 and phase in (0, 2):
            phase += 1
            active, channel, level = ENABLED, 37, power
        assert state[MODE] == active
        assert state[TONE:TONE + 3] == bytes([phase, channel, level])

        prefix = bytes([0x5A, 0xA5, 0xF3, 6, accepted, active == ENABLED, level, channel])
        reply = prefix + bytes([sum(prefix[2:]) & 255]) + bytes(23)
        assert_reply(writes, b"" if busy else reply)
        count += 1
    print(f"{TARGET} F3: {count} matching requests, tone state, delays and EP3 replies")


if __name__ == "__main__":
    stock, linked = map(Output, images())
    version(stock, linked)
    tone(stock, linked)
