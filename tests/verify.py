"""Count exact linked ranges. No credit for individual matching bytes within a mismatch."""

import collections
import hashlib
import sys
import zlib
from functools import lru_cache

from match import (
    BUILD,
    ELF,
    ROOT,
    TARGET,
    TARGET_HASH,
    TARGET_SIZE,
    elf_rows,
    image,
    linked_sections,
    package,
    payload,
    read,
    read_object,
)


@lru_cache(maxsize=1)
def code_symbols(data):
    _, symbols, _ = read_object(data)
    return sorted((value & ~1, name) for name, value, size, _ in symbols if name and size)


def origin(obj, section):
    if section == "*fill*":
        return "pad", "align_4"
    if obj.endswith(")"):
        unit = obj.rsplit("(", 1)[1].removesuffix(".o)")
        kind = "pm" if unit == "pm" else "lib"
    else:
        unit = obj.removesuffix(".o")
        if not any((ROOT / d / (unit + ".c")).is_file() for d in ("common", TARGET)):
            kind = "sdk"
        elif section == ".sdk_version":
            kind = "meta"
        elif section.startswith((".text.", ".ram_code")):
            kind = "c"
        else:
            kind = "data"
    label = section.split(".", 2)[-1]
    return kind, unit + "_" + label


def data_symbols(elf):
    """Map initialized globals from their exact RAM addresses to file offsets."""
    _, symbols, _ = read_object(elf)
    for at, vma, section, body in elf_rows(elf):
        if section == ".data":
            return sorted(
                (at + value - vma, size, name)
                for name, value, size, _ in symbols
                if name and size and vma <= value < vma + len(body)
            )
    raise ValueError("missing .data")


def initialized_globals(at, data, obj, symbols):
    """Check each initializer and the gaps between them independently."""
    cursor = 0
    for address, size, name in symbols:
        offset = address - at
        if not 0 <= offset < len(data):
            continue
        if offset < cursor or offset + size > len(data):
            raise ValueError(("invalid data symbol", obj, name))
        if cursor < offset:
            yield at + cursor, "pad", "data_align", data[cursor:offset]
        cursor = offset + size
        yield address, "data", obj.removesuffix(".o") + "_" + name, data[offset:cursor]
    if not cursor:
        raise ValueError(("missing data symbols", obj))
    if cursor < len(data):
        yield at + cursor, "pad", "data_align", data[cursor:]


@lru_cache(maxsize=1)
def packaged_rows(elf):
    """Identify every byte after linking. No addresses from an earlier build are used."""
    raw = payload(elf)
    result = package(raw)
    rows = []
    globals_in_flash = data_symbols(elf)
    pos = 0
    for at, section, obj, data in linked_sections(elf, ELF.with_suffix(".map")):
        if at != pos:
            if at != ((pos + 255) & ~255) or any(raw[pos:at]):
                raise ValueError(("unexpected alignment", pos, at))
            rows.append((pos, "pad", "align_256", raw[pos:at]))
        kind, label = origin(obj, section)
        pos = at + len(data)
        if kind == "data" and section.startswith(".data."):
            rows.extend(initialized_globals(at, data, obj, globals_in_flash))
        elif at:
            rows.append((at, kind, label, data))
        else:
            rows.extend(
                [
                    (0, kind, label, result[:6]),
                    (6, "meta", "check_type", result[6:8]),
                    (8, kind, label + "_body", result[8:pos]),
                ]
            )
    if pos != len(raw):
        raise ValueError("incomplete coverage of linked bytes")
    if len(result) > pos + 4:
        rows.append((pos, "pad", "align_16", result[pos:-4]))
    return rows


def blocks(data, stock):
    pos = 0
    contiguous = True
    crc = 0
    for a, kind, title, b in sorted(packaged_rows(data)):
        if a < pos or a + len(b) > len(stock):
            raise ValueError(("section bounds", title))
        if a > pos:
            contiguous = False
            yield pos, a, "gap", "missing", None
        crc = zlib.crc32(b, crc)
        if kind == "c" and title.endswith("_ram_code"):
            # RAM routines in the same object share a section. Literal pools
            # and any inter-function alignment belong to the preceding routine.
            end = a + len(b)
            starts = [(addr, name) for addr, name in code_symbols(data) if a <= addr < end]
            if not starts or starts[0][0] != a:
                raise ValueError(("missing RAM entry", title))
            owner = title.removesuffix("_ram_code")
            for (addr, name), (stop, _) in zip(starts, starts[1:] + [(end, "")]):
                if addr >= stop:
                    raise ValueError(("ambiguous RAM entry", name))
                yield addr, stop, kind, owner + "_" + name, b[addr - a : stop - a]
        elif kind == "pm" and title == "pm_ram_code":
            # Check the F5 wakeup routine separately from the seven SDK routines.
            (start,) = [addr for addr, name in code_symbols(data) if name == "cpu_wakeup_init"]
            if not a < start < a + len(b):
                raise ValueError("cpu_wakeup_init outside PM RAM section")
            yield a, start, kind, title, b[: start - a]
            yield start, a + len(b), "c", "pm_cpu_wakeup_init", b[start - a :]
        else:
            yield a, a + len(b), kind, title, b
        pos = a + len(b)
    if contiguous and pos == len(stock) - 4:
        yield pos, len(stock), "crc", "crc32", (crc ^ 0xFFFFFFFF).to_bytes(4, "little")
        return
    if pos < len(stock):
        yield pos, len(stock), "gap", "missing", None


def analyze(elf, stock):
    totals = collections.Counter()
    entries = []
    for a, end, kind, title, b in blocks(elf, stock):
        if b is None:
            state = "MISSING"
            diffs = []
        elif b == stock[a:end]:
            state = "EXACT"
            totals[kind] += end - a
            diffs = []
        else:
            state = "DIFFERENT"
            diffs = [a + i for i, x in enumerate(b) if x != stock[a + i]]
        entries.append((a, end, state, kind, title, diffs))
    return totals, entries


def verify():
    s = image()
    if len(s) != TARGET_SIZE or hashlib.sha256(s).hexdigest() != TARGET_HASH:
        raise ValueError("wrong input")
    if read("<I", s, 24)[0] != len(s) or read("<I", s, len(s) - 4)[0] != (
        zlib.crc32(s[:-4]) ^ 0xFFFFFFFF
    ):
        raise ValueError("original size/CRC")
    elf = ELF.read_bytes()
    totals, rows = analyze(elf, s)
    exact = sum(totals.values())
    diff = sum(end - a for a, end, st, *_ in rows if st == "DIFFERENT")
    missing = sum(end - a for a, end, st, *_ in rows if st == "MISSING")
    if missing + diff + exact != len(s):
        raise ValueError("accounting")
    summary = [
        f"{exact} / {len(s)} B ({exact / len(s):.2%}) exact",
        f"{missing} missing, {diff} in mismatched sections, {len(s) - exact} left",
        " ".join(
            f"{k}={totals[k]}"
            for k in ["c", "asm", "sdk", "pm", "lib", "data", "meta", "pad", "crc"]
        ),
    ]
    nwrong = sum(len(r[-1]) for r in rows)
    summary.append(
        f"{nwrong} individual bytes differ, {missing} missing, "
        f"{sum(r[2] == 'DIFFERENT' for r in rows)} mismatching ranges"
    )
    items = [r for r in rows if r[3] == "c"]
    matched = [r for r in items if r[2] == "EXACT"]
    summary.append(f"C: {len(matched)}/{len(items)} linked functions exact, {totals['c']} B")
    # A single register or branch change can disqualify a long function.
    # Report literal equality separately, without changing section accounting.
    same = len(s) - nwrong - missing
    summary.append(f"Equal byte positions: {same}/{len(s)} ({same / len(s):.2%})")
    table = ["start\tend_exclusive\tlength\tstatus\torigin\tsection\tdiff_count\tfirst_diff"]
    for a, end, st, g, n, ix in rows:
        table.append(
            f"{a:04x}\t{end:04x}\t{end - a}\t{st}\t{g}\t{n}\t"
            + (f"{len(ix)}\t{ix[0]:04x}" if ix else "-\t-")
        )
        if ix:
            summary.append(f"{a:04x} {n}: {len(ix)} differences in {end - a} B, first {ix[0]:04x}")
    (BUILD / "ranges.tsv").write_text("\n".join(table) + "\n")
    (BUILD / "progress.txt").write_text("\n".join(summary) + "\n")
    print(*summary, sep="\n")
    if "--strict" in sys.argv:
        dest = ELF.with_suffix(".bin")
        if diff or missing or rows[-1][3] != "crc":
            raise SystemExit(1)
        if not dest.is_file() or dest.read_bytes() != s:
            raise SystemExit(1)
    if "--self-test" in sys.argv:
        # One byte changed in the reference must exclude the entire section.
        controls = [r for r in rows if r[2] == "EXACT"]
        for row in controls:
            start = row[0]
            bad = bytearray(s)
            bad[start] ^= 1
            t, _ = analyze(elf, bad)
            if sum(t.values()) != exact - (row[1] - row[0]):
                raise AssertionError("false positive")
        print(f"{len(controls)} single-byte negative controls passed")


if __name__ == "__main__":
    verify()
