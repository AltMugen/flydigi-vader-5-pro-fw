"""Select just the leading SDK functions of pm.o's shared .ram_code section.

The B80 library has no per-function section boundary at cpu_wakeup_init.
Shorten the section and the ordered REL table at that symbol in a private
object copy. No SDK instruction, addend or relocation is rewritten. Resolve
cpu_wakeup_init from wakeup.c instead. Only used with the pinned SDK hash.
"""

import struct

from match import cstr, read, sections


def pm_prefix(raw):
    names = sections(raw)
    byname = {name: i for i, (name, *_) in enumerate(names)}
    code = byname[".ram_code"]
    rel = byname[".rel.ram_code"]
    _, _, sym, sh = names[byname[".symtab"]]
    strings = names[sh[6]][2]
    symbols = [
        (cstr(strings, s), v, z, info, idx)
        for s, v, z, info, _, idx in struct.iter_unpack("<IIIBBH", sym)
    ]
    (start,) = [v & ~1 for name, v, _, _, k in symbols if k == code and name == "cpu_wakeup_init"]
    if start != 0x318 or names[rel][3][7] != code:
        raise ValueError("unexpected PM object")
    out = bytearray(raw)
    off = read("<I", raw, 32)[0]
    step = read("<H", raw, 46)[0]

    def size(i, n):
        struct.pack_into("<I", out, off + i * step + 20, n)

    # The SDK groups the first seven functions together. Trim only the final one.
    size(code, start)
    positions = [p for p, _ in struct.iter_unpack("<II", names[rel][2])]
    if positions != sorted(positions):
        raise ValueError("unordered PM relocations")
    size(rel, 8 * sum(p < start for p in positions))
    for j, (name, value, length, info, k) in enumerate(symbols):
        if k != code:
            continue
        if value < start:
            if (value & ~1) + length > start:
                raise ValueError("split PM function")
            continue
        at = sh[4] + 16 * j
        if name == "cpu_wakeup_init":
            struct.pack_into("<II", out, at + 4, 0, 0)
            struct.pack_into("<H", out, at + 14, 0)  # external definition
        elif name in ("$t", "$d"):
            # Keep the symbol index as an anonymous local section symbol.
            struct.pack_into("<IIIBBH", out, at, 0, 0, 0, 3, 0, code)
        else:
            raise ValueError(("unexpected PM symbol", name))
    return bytes(out)
