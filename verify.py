"""Count exact linked ranges. No credit for individual matching bytes within a mismatch."""

import collections
import hashlib
import sys
import zlib

from build import ELF, TARGET_HASH, TARGET_SIZE, O, packaged_rows
from match import image, read, read_object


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
        # The F5 wakeup routine now shares pm.o's RAM section with seven
        # SDK functions. Keep its own comparison and negative control.
        if kind == "pm" and title == "pm_ram_code":
            _, symbols, _ = read_object(data)
            (start,) = [value & ~1 for name, value, _, _ in symbols if name == "cpu_wakeup_init"]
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
    (O / "ranges.tsv").write_text("\n".join(table) + "\n")
    (O / "progress.txt").write_text("\n".join(summary) + "\n")
    print(*summary, sep="\n")
    if "--strict" in sys.argv:
        dest = O / "F5-RF-1048.rebuilt.bin"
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
