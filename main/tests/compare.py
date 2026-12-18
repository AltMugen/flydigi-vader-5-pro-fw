"""Compare the reconstructed sections against the unmodified Flydigi release."""
import hashlib
import struct
import sys
from pathlib import Path

SHA256 = "16f5c6e953fa14758bc337e9f61c5ecad75dd7a01918b7a72a66763d82a542db"
FLASH = 0x08005000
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


def compare(elf, reference):
    if hashlib.sha256(reference).hexdigest() != SHA256:
        raise ValueError("expected the official Vader 5 Pro main image 7.2.2.8")
    covered = bytearray(len(reference))
    # The reset routine copies the last part of flash into SRAM.
    source, = struct.unpack_from("<I", reference, 0x08010030 - FLASH)
    for name, addr, body in sections(elf):
        load = source + addr - SRAM if addr >= SRAM else addr
        start = load - FLASH
        stop = start + len(body)
        if start < 0 or stop > len(reference) or any(covered[start:stop]):
            raise ValueError(f"invalid or overlapping section {name}")
        expected = reference[start:stop]
        if body != expected:
            i = next(j for j, pair in enumerate(zip(body, expected)) if pair[0] != pair[1])
            raise ValueError(f"{name} at {addr + i:#010x} got {body[i]:02x}, expected {expected[i]:02x}")
        print(f"{addr:08x} {name:20} {len(body):6} bytes match")
        covered[start:stop] = b"\1" * len(body)
    print(f"Compared {sum(covered)} of {len(reference)} bytes, excluding gaps.")


if __name__ == "__main__":
    compare(Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes())
