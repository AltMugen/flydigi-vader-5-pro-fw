"""Check the B80 power-management reconstruction against the untouched SDK archive."""

import struct

from build import CHIP, O, inputs
from match import archive, cstr, sections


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


def verify_pm():
    sdk = dict(archive(CHIP / "drivers/lib/libdriver.a"))
    ref, syms, ref_rel = read_object(sdk["pm.o"])
    actual, _, actual_rel = read_object((O / "pm.o").read_bytes())
    # Compare up to the first SDK function replaced by the F5 wakeup path.
    (boundary,) = [addr & ~1 for label, addr, _, _ in syms if label == "cpu_wakeup_init"]
    if boundary != 792:
        raise AssertionError("unexpected B80 PM RAM layout")
    used = [k for origin, _, _, names in inputs() if origin == "pm" for k in names]
    extra = [
        ".text.pm_set_wakeup_time_param",
        ".text.pm_set_xtal_stable_timer_param",
        ".text.bls_pm_registerFuncBeforeSuspend",
    ]
    for sec in used + extra:
        n = boundary if sec == ".ram_code" else len(ref[sec])
        if actual[sec] != ref[sec][:n]:
            raise AssertionError(("different PM section", sec))
        expected = [r for r in ref_rel.get(sec, []) if r[0] < n]
        if actual_rel.get(sec, []) != expected:
            raise AssertionError(("different PM relocations", sec))
    print(
        "B80 PM:",
        sum(len(actual[k]) for k in used),
        "linked bytes and",
        sum(len(actual_rel.get(k, ())) for k in used),
        "relocations match SDK 1.5.0",
    )


if __name__ == "__main__":
    verify_pm()
