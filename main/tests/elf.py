"""Read the loadable sections of a 32-bit ARM ELF for the emulator."""
import struct

SRAM = 0x20000000


def sections(elf):
    if elf[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", elf, 18)[0] != 40:
        raise ValueError("expected a little-endian ARM ELF32 file")
    table, = struct.unpack_from("<I", elf, 32)
    stride, count, names = struct.unpack_from("<3H", elf, 46)
    rows = [struct.unpack_from("<10I", elf, table + i * stride) for i in range(count)]
    strings = rows[names][4]
    for name, kind, flags, addr, pos, size, *_ in rows:
        if kind != 8 and flags & 2 and size:  # Allocated, excluding SHT_NOBITS.
            label = elf[strings + name:elf.index(0, strings + name)].decode()
            yield label, addr, elf[pos:pos + size]
