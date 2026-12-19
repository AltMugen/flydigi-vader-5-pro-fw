"""Read-only ELF32 LE / ar comparison for the B80 TC32 SDKs. No disassembler needed."""

import os
import re
import struct
import zlib
from pathlib import Path
from struct import unpack_from as read

ROOT = Path(__file__).resolve().parents[1]
# The pinned versions and hashes, shared with the Makefile and setup scripts.
PINNED = dict(
    line.split("=", 1)
    for line in (ROOT / "tools/toolchain.env").read_text().splitlines()
    if line and not line.startswith("#")
)
# make exports the paths it builds with. The defaults are the Makefile's own.
TOOLS = ROOT / "work/toolchain"
SDK = Path(os.environ.get("F5_SDK", TOOLS / "sdk" / PINNED["F5_SDK_VERSION"])).resolve()
CHIP = SDK / "chip/B80"
LIBRARY = CHIP / "drivers/lib/libdriver_b80.a"
TOOL = Path(os.environ.get("F5_BIN", TOOLS / "tc32/bin")).resolve()
TARGET = os.environ.get("F5_TARGET", "controller")
BUILD = Path(os.environ.get("OUT", ROOT / "out")).resolve() / TARGET

NAMES = {"controller": "F5-RF-dev", "dongle": "F5-Dongle-dev"}
ELF = BUILD / (NAMES[TARGET] + ".elf")


def cstr(s, at):
    return s[at : s.index(b"\0", at)].decode("ascii", "replace")


def link_order(folder):
    """Capture every direct linker input, including objects discarded by --gc-sections."""
    path = folder / ELF.with_suffix(".map").name
    return [
        line[5:].strip().replace("\\", "/").rsplit("/", 1)[-1]
        for line in path.read_text().splitlines() if line.startswith("LOAD ")
    ]


def sections(s):
    if s[:6] != b"\x7fELF\x01\x01":
        raise ValueError("expected ELF32 LE")
    (off,) = read("<I", s, 32)
    stride, n, table = read("<HHH", s, 46)
    rows = [read("<10I", s, off + i * stride) for i in range(n)]

    def body(r):
        return s[r[4] : r[4] + r[5]] if r[1] != 8 else b""

    names = body(rows[table])
    return [(cstr(names, r[0]), r[3], body(r), r) for r in rows]


def read_object(data):
    rows = sections(data)
    names = {name: body for name, _, body, _ in rows}
    symbols = []
    for name, _, body, hdr in rows:
        if name == ".symtab":
            strings = rows[hdr[6]][2]
            for pos, addr, size, info, _, sec in struct.iter_unpack("<IIIBBH", body):
                label = cstr(strings, pos)
                if info & 15 == 3:  # STT_SECTION
                    label = rows[sec][0]
                symbols.append((label, addr, size, sec))
    relocs = {}
    for _, _, body, hdr in rows:
        if hdr[1] != 9:  # SHT_REL
            continue
        relocs[rows[hdr[7]][0]] = [
            (offset, info & 255, symbols[info >> 8][0])
            for offset, info in struct.iter_unpack("<II", body)
        ]
    return names, symbols, relocs


def archive(path):
    s = path.read_bytes()
    if s[:8] != b"!<arch>\n":
        raise ValueError(path)
    off = 8
    longnames = b""
    while off < len(s):
        h = s[off : off + 60]
        if h[58:] != b"\x60\n":
            raise ValueError((path, off))
        name = h[:16].strip()
        size = int(h[48:58])
        off += 60
        b = s[off : off + size]
        off += size + size % 2
        if name == b"//":
            longnames = b
        if name.startswith(b"/") and name[1:].isdigit():
            name = longnames[int(name[1:]) :].split(b"/\n", 1)[0]
        if b.startswith(b"\x7fELF"):
            yield name.rstrip(b"/").decode("ascii"), b


def elf_rows(data):
    # Read LMAs from ELF PT_LOAD, independently of section names or symbols.
    off = read("<I", data, 28)[0]
    step, num = read("<HH", data, 42)
    segments = [read("<8I", data, off + i * step) for i in range(num)]
    for nm, v, d, h in sections(data):
        if not d or not h[2] & 2:
            continue
        match = [
            pa + h[4] - f
            for typ, f, va, pa, n, _, _, _ in segments
            if typ == 1 and f <= h[4] and h[4] + len(d) <= f + n and v == va + h[4] - f
        ]
        if len(match) != 1:
            raise ValueError(("cannot locate section", nm, match))
        yield match[0], v, nm, d


def driver_sections(path):
    """Index the archive when Linux TC32 ld omits member names from its map."""
    index = {}
    for member, data in archive(path):
        _, symbols, _ = read_object(data)
        for idx, (name, _, body, _) in enumerate(sections(data)):
            if not body:
                continue
            labels = [(key, offset, size) for key, offset, size, sec in symbols
                      if sec == idx and key and size]
            index.setdefault((name, len(body)), {})[member] = labels
    return index


def driver_owner(index, linked, section, address, size):
    """Use the linked symbol table to distinguish equal-sized RAM sections."""
    members = index.get((section, size), {})
    matches = [
        member for member, labels in members.items()
        if any((name, address + offset, length) in linked for name, offset, length in labels)
    ]
    if len(matches) != 1:
        raise ValueError(("unresolved driver section", section, hex(address), size, matches))
    return f"{LIBRARY.name}({matches[0]})"


def linked_sections(elf, link_map):
    """Map input sections to file offsets, using ELF PT_LOAD for every output section."""
    loaded = {name: (at, vma, data) for at, vma, name, data in elf_rows(elf)}
    text = link_map.read_text().split("Linker script and memory map", 1)[1]
    # Linux ld inserts a diagnostic between the section size and object path.
    # Preserve the addresses and sizes for the same coverage checks on both hosts.
    text = text.replace("ok now generated...\n", "")
    drivers = None
    entry = re.compile(
        r"^ (\.\S+|\*fill\*)\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)[ \t]+(.+)$", re.MULTILINE
    )
    for block in re.split(r"(?=^\.)", text, flags=re.MULTILINE):
        name = block.split(maxsplit=1)[0] if block.strip() else ""
        if name not in loaded:
            continue
        at, vma, data = loaded.pop(name)
        used = 0
        for section, addr, size, obj in entry.findall(block):
            n = int(size, 16)
            if not n:
                continue
            if int(addr, 16) != vma + used or used + n > len(data):
                raise ValueError(("map and ELF disagree", section, addr, size))
            obj = obj.replace("\\", "/").rsplit("/", 1)[-1]
            if obj.endswith("ld generated"):
                if drivers is None:
                    drivers = driver_sections(LIBRARY)
                    linked = {(key, addr, size) for key, addr, size, _ in read_object(elf)[1]}
                obj = driver_owner(drivers, linked, section, vma + used, n)
            yield at + used, section, obj, data[used : used + n]
            used += n
        if used != len(data):
            raise ValueError(("incomplete link map", name, used, len(data)))
    if loaded:
        raise ValueError(("unmapped ELF sections", list(loaded)))


def payload(elf):
    """Read load addresses from ELF segments and account for the RAM copy alignment."""
    result = bytearray()
    for addr, _, section, data in sorted(elf_rows(elf)):
        if addr != len(result):
            raise ValueError(("non-contiguous load", section, addr, len(result)))
        result.extend(data)
        if section == ".ram_code":
            result.extend(bytes(-len(result) % 256))
    return result


def package(raw):
    # The 64 KiB slot must hold the padded payload and a four-byte CRC.
    if not 32 <= len(raw) <= 65520:
        raise ValueError("invalid raw B80 image size")
    data = bytearray(raw)
    if data[6:12] != b"\0\0KNLT" or int.from_bytes(data[24:28], "little") != len(data):
        raise ValueError("unexpected B80 flash header")
    data.extend(b"\xff" * (-len(data) % 16))
    data[6:8] = b"\x5d\x02"
    data[24:28] = (len(data) + 4).to_bytes(4, "little")
    data.extend(struct.pack("<I", zlib.crc32(data) ^ 0xFFFFFFFF))
    return bytes(data)
