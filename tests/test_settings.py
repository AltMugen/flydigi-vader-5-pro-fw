"""Load a synthetic 20-byte settings record using both B80 firmware builds.

The flash callbacks, random word and crystal trim are simulated. Everything
else runs in the linked and factory routines, including ID serialization.
"""

from itertools import product
from struct import pack, pack_into, unpack_from

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

from match import ELF, TARGET, elf_rows
from tc32 import Routine, images, symbol_addresses

RAM = 0x840000
PAGE = 0x1F000
RANDOM_WORD = 0x89ABCDEF
ERASED = 0xFFFFFFFF
CONTROLLER = TARGET == "controller"
ELF_BYTES = ELF.read_bytes()
SYMBOL = symbol_addresses(ELF_BYTES)
RECORD = SYMBOL["tx_settings" if CONTROLLER else "settings"]


def word(state, name):
    return unpack_from("<I", state, SYMBOL[name] - RAM)[0]


class Settings(Routine):
    def __init__(self, rom):
        super().__init__(rom, SYMBOL["load_settings" if CONTROLLER else "init_receiver"])

    def code(self, c, pc, n, arg):
        if pc == SYMBOL["rand"]:
            self.calls.append("random")
            c.reg_write(UC_ARM_REG_R0, RANDOM_WORD)
        elif pc == SYMBOL["rf_update_internal_cap"]:
            self.calls.append(("trim", c.reg_read(UC_ARM_REG_R0)))
        elif pc in (SYMBOL["flash_read_data"], SYMBOL["flash_page_program"]):
            addr, size, ptr = [c.reg_read(UC_ARM_REG_R0 + i) for i in range(3)]
            assert addr == PAGE and ptr == RECORD
            if pc == SYMBOL["flash_read_data"]:
                assert size == 20
                self.calls.append("read")
                c.mem_write(ptr, self.record)
            else:
                assert size == 4
                self.calls.append(("write", bytes(c.mem_read(ptr, size))))
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run(self, record):
        self.calls = []
        self.record = bytes(record)
        ram = bytearray(0x4000)
        for _, vma, _, data in elf_rows(ELF_BYTES):
            if RAM <= vma < RAM + len(ram):
                ram[vma - RAM:vma - RAM + len(data)] = data
        writes, state = self.call(bytes(ram))
        return self.calls, writes, state


def access_code(data):
    # Reflected CRC-16 with polynomial 0x1021. Each two-bit group is
    # followed by its complement, starting with the least significant pair.
    crc = 0xFFFF
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = (crc >> 1) ^ (0x8408 if crc & 1 else 0)
    pairs = [(crc >> shift) & 3 for shift in range(0, 16, 2)]
    return sum((pair * 4 + (3 - pair)) << (28 - 4 * i) for i, pair in enumerate(pairs))


def check():
    stock, linked = map(Settings, images())
    count = 0
    for device, option, pairing in product((ERASED, 0, 0x12345678), (0, 1, 2, 255), (0, 0x4281, 0xFFFF)):
        record = bytearray([option]) * 20
        pack_into("<I", record, 0, device)
        pack_into("<H", record, 6, pairing)
        result = linked.run(record)
        assert result == stock.run(record)
        calls, _, state = result
        expected = ["read"]
        if device == ERASED:
            record[:4] = pack("<I", RANDOM_WORD)
            expected.extend(["random", ("write", bytes(record[:4]))])
        if CONTROLLER:
            if option != 255:
                expected.append(("trim", option))
            else:
                record[9:12] = bytes([43, 191, 168])
            assert state[SYMBOL["radio_link_option"] - RAM] == (8 if option == 255 else option)
        else:
            if device == ERASED:
                record[17] = 0
            if option == 255:
                record[12] = 0
            if option in (0, 255):
                record[13], record[16] = 30, 0xA4
            code = device if record[17] == 1 else access_code(record[:4])
            assert word(state, "receiver_id") == code
            pair = 0x39517695
            if pairing != 0xFFFF:
                pair = sum((1 if pairing & (1 << i) else 2) << (30 - i * 2) for i in range(16))
            assert word(state, "pairing_access_code") == pair
        assert calls == expected
        assert state[RECORD - RAM:RECORD - RAM + 20] == record
        count += 1
    print(f"{TARGET} settings: {count} cases passed for stored IDs, first boot and defaults")


if __name__ == "__main__":
    check()
