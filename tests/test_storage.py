"""Linked TC32 record routines. Only a 4096-byte in-memory model.
Capture the ordered SDK calls. No device handles, flash driver or filesystem writes.
"""

import struct

from tc32 import END, Routine, firmware, symbols

from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_R3,
    UC_ARM_REG_R4,
    UC_ARM_REG_R11,
    UC_ARM_REG_SP,
)

BASE = 0x1A000
BUF = 0x840200
INDEX = 0x840100
LOAD = symbols["load_record"]
APPEND = symbols["append_record"]
EMPTY = b"\xff" * 4096


class Sector(Routine):
    def code(self, c, pc, n, arg):
        if pc not in (symbols["flash_read_data"], symbols["flash_page_program"], symbols["flash_erase_sector"], symbols["sleep_us"]):
            super().code(c, pc, n, arg)
            return
        addr, size, ptr = [c.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
        if pc == symbols["sleep_us"]:
            self.calls.append(("wait", addr))
        elif pc == symbols["flash_erase_sector"]:
            assert addr == BASE
            self.page[:] = EMPTY
            self.calls.append(("erase",))
        else:
            offset = addr - BASE
            assert 0 <= offset and offset + size <= 4096 and 0 < size <= 64
            assert 0x840000 <= ptr and ptr + size <= 0x844000
            if pc == symbols["flash_read_data"]:
                c.mem_write(ptr, bytes(self.page[offset : offset + size]))
                self.calls.append(("read", offset, size))
            else:
                payload = bytes(c.mem_read(ptr, size))
                self.calls.append(("write", offset, payload))
                if self.errors:
                    self.errors -= 1
                else:
                    for j, v in enumerate(payload):
                        self.page[offset + j] &= v
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run(self, page, size, payload=b"", last=0, errors=0):
        self.page = bytearray(page)
        self.calls = []
        self.errors = errors
        self.visited = set()
        self.stores = []
        c = self.c
        c.mem_write(0x840000, bytes(0x4000))
        c.mem_write(symbols["flash_read_page"], struct.pack("<I", symbols["flash_read_data"] | 1))
        c.mem_write(symbols["flash_write_page"], struct.pack("<I", symbols["flash_page_program"] | 1))
        c.mem_write(INDEX, struct.pack("<I", last & 0xFFFFFFFF))
        if payload:
            c.mem_write(BUF, payload)
        c.reg_write(UC_ARM_REG_SP, 0x844000)
        c.reg_write(UC_ARM_REG_LR, END | 1)
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            c.reg_write(i, 0x11110000 + i)
        args = (BASE, BUF, size, 0) if self.start == LOAD else (BASE, size, BUF, INDEX)
        for r, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), args):
            c.reg_write(r, v)
        c.emu_start(self.start | 1, END, count=50000)
        assert c.reg_read(UC_ARM_REG_SP) == 0x844000 and c.reg_read(UC_ARM_REG_PC) == END
        for i in range(UC_ARM_REG_R4, UC_ARM_REG_R11 + 1):
            assert c.reg_read(i) == 0x11110000 + i
        return (
            c.reg_read(UC_ARM_REG_R0),
            self.calls,
            bytes(self.page),
            bytes(c.mem_read(BUF, size)),
            struct.unpack("<I", c.mem_read(INDEX, 4))[0],
        )


def test_load():
    routine = Sector(firmware(), LOAD)
    total = 0
    for size in (4, 8, 16, 32, 64):
        for count in sorted(
            {0, 1, 2, 3000 // size + 1, 3000 // size + 2, 4096 // size - 1, 4096 // size}
        ):
            page = b"".join(struct.pack("<I", i) * (size // 4) for i in range(count))
            page = page + EMPTY[len(page) :]
            result, events, after, data, _ = routine.run(page, size)
            last = (min(count, 4096 // size - 1) - 1) * size
            assert result == (0 if last > 3000 else last & 0xFFFFFFFF)
            if count:
                assert data == page[last : last + size]
            if last > 3000:
                assert events[-3:] == [("erase",), ("wait", 10), ("write", 0, data)]
                assert after == data + EMPTY[size:]
            else:
                assert after == page
            total += 1
    print("load_record:", total, "cases, including threshold and full sector")


def test_append():
    routine = Sector(firmware(), APPEND)
    total = 0
    for size in (4, 8, 16, 32, 64, 65):
        payload = bytes(range(size))
        for last in (-size, 0, 4096 - 2 * size, 4096 - size):
            for errors in (0, 1, 2):
                page = b"\x44" * (last + size) + EMPTY[last + size :]
                result, events, after, _, pos = routine.run(page, size, payload, last, errors)
                if size > 64:
                    assert result == 0xFFFFFFFF and not events and after == page
                elif errors == 2:
                    assert result == 0xFFFFFFFF and pos == last & 0xFFFFFFFF and after == EMPTY
                else:
                    offset = 0 if errors or last < 0 or last > 4096 - 2 * size else last + size
                    assert result == 0 and pos == offset and after[pos : pos + size] == payload
                    assert sum(ev[0] == "write" for ev in events) == errors + 1
                total += 1
    print("append_record:", total, "cases, including wrap, retry and refusal above 64 bytes")


if __name__ == "__main__":
    test_load()
    test_append()
