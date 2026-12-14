"""Check both B80 radio setup routines, including the linked SDK calls.

The registers are plain memory. No clock progression or peripheral side effects.
"""

from struct import pack, pack_into, unpack_from

from match import ELF, TARGET
from tc32 import Routine, images, symbol_addresses, u

RAM, IO = 0x840000, 0x800000
SYMBOL = symbol_addresses(ELF.read_bytes())
CONTROLLER = TARGET == "controller"


class Setup(Routine):
    def __init__(self, rom):
        super().__init__(rom, SYMBOL["radio_init" if CONTROLLER else "setup_radio"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def run(self, initial, tick):
        self.c.mem_write(IO, bytes([initial]) * 0x2000)
        self.c.mem_write(IO + 0x740, pack("<I", tick))
        ram = bytearray([0x59]) * 0x4000
        if not CONTROLLER:
            pack_into("<I", ram, SYMBOL["pairing_access_code"] - RAM, 0x12345678)
        writes, state = self.call(bytes(ram))
        return writes, state, self.c.mem_read(IO, 0x2000)


def check():
    stock, linked = map(Setup, images())
    for initial, tick in ((0, 0), (0x55, 1), (0xAA, 0xFFFFFFFE), (0xFF, 0xFFFFFFFF)):
        result = linked.run(initial, tick)
        assert result == stock.run(initial, tick)
        writes, state, io = result
        assert unpack_from("<I", state, SYMBOL["power_ctrl_state"] - RAM) == (0,)
        assert unpack_from("<I", state, SYMBOL["tx_power_timer"] - RAM) == (tick | 1,)

        # Only the low bytes at F0C and F04 change, even with nonzero high bytes.
        settle = [(a - IO, n, v) for a, n, v in writes if IO + 0xF04 <= a <= IO + 0xF10]
        assert settle == [
            (0xF06, 2, 0), (0xF0C, 1, 84), (0xF0E, 2, 0), (0xF04, 1, 112), (0xF10, 1, 0)
        ]
        assert io[0xF05] == io[0xF0D] == initial
        assert [v for a, _, v in writes if a == IO + 0x1229] == [initial & ~1, initial & ~3]
        assert io[0x405] & 7 == 5
        buffer = SYMBOL["receive_buffer" if CONTROLLER else "slots"]
        assert unpack_from("<H", io, 0xC08) == (buffer & 0xFFFF,)
        assert io[0xC42] == buffer >> 16
        assert io[0xC0A] * 16 == (64 if CONTROLLER else 80)
        if not CONTROLLER:
            assert io[0x408:0x40D] == bytes.fromhex("71 56 34 12 78")
            assert io[0x407] & 0x3F == 1 and io[0xF15] & 7 == 0
    print(f"{TARGET} radio setup: register widths, timing, power state and RX DMA matched")


if __name__ == "__main__":
    check()
