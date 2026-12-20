"""Read the loadable sections of a 32-bit ARM ELF for the emulator."""
import struct
import sys
from pathlib import Path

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


def symbols(elf):
    """Map each function and object to its address. A static name shared by
    several files is listed as "file.c:name" only."""
    table = strings = None
    start, = struct.unpack_from("<I", elf, 32)
    stride, count, _ = struct.unpack_from("<3H", elf, 46)
    rows = [struct.unpack_from("<10I", elf, start + i * stride) for i in range(count)]
    for _, kind, _, _, pos, size, link, *_ in rows:
        if kind == 2:  # SHT_SYMTAB
            table, strings = elf[pos:pos + size], rows[link][4]
    found, exported, repeated, source = {}, {}, set(), None
    for i in range(0, len(table), 16):
        name, value, _, info, _, _ = struct.unpack_from("<IIIBBH", table, i)
        label = elf[strings + name:elf.index(0, strings + name)].decode()
        kind = info & 15
        if kind == 4:  # STT_FILE
            source = label
        linker = kind == 0 and info >> 4 and label  # A global the linker script defines.
        if kind not in (1, 2) and not linker:  # STT_OBJECT, STT_FUNC
            continue
        if kind == 2:
            value &= ~1
        if info >> 4:
            exported[label] = value
            continue
        for key in (label, f"{source}:{label}"):
            if key in found and found[key] != value:
                repeated.add(key)
            found[key] = value
    for key in repeated:
        del found[key]
    return found | exported


_symbols = None


def sym(name):
    """Address of a symbol in the ELF named on the command line."""
    global _symbols
    if _symbols is None:
        _symbols = symbols(Path(sys.argv[1]).read_bytes())
    return _symbols[name]


def literal(text):
    """Address of the only copy of a string constant in the image."""
    image = Path(sys.argv[1]).read_bytes()
    found = [address + at for _, address, data in sections(image)
             for at in range(len(data)) if data.startswith(text + b"\0", at)]
    assert len(found) == 1, text
    return found[0]


_layout = None


def field(name):
    """Offset of "Struct.field", or size of "Struct", from layout.c."""
    global _layout
    if _layout is None:
        rows = Path(sys.argv[1]).with_name("layout.txt").read_text().split("\n")
        _layout = {key: int(value) for key, value in (row.split() for row in rows if row)}
    return _layout[name]


def status(**values):
    """Bytes of a DeviceStatus with the named fields set and the rest zero."""
    record = bytearray(field("DeviceStatus"))
    for name, value in values.items():
        record[field("DeviceStatus." + name)] = value
    return bytes(record)
