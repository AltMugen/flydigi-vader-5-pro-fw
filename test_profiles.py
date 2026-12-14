"""Check the compiler input metadata, independently of the final byte comparison."""

import struct
from pathlib import Path

from branch_weights import PROFILE_UNITS, graphs, make_profile
from match import ROOT


def rejected(notes, names):
    try:
        make_profile(notes, names)
    except ValueError:
        return
    raise AssertionError("unexpectedly accepted modified graph")


def exercise(folder: Path, unit: str, names: set[str]):
    notes = (folder / (unit + ".gcno")).read_bytes()
    profile = (folder / (unit + ".gcda")).read_bytes()
    if make_profile(notes, names) != profile:
        raise AssertionError(("profile differs from generated weights", folder, unit))
    rejected(b"BAD!" + notes[4:], names)
    rejected(notes, names | {"missing_function"})
    # Modify one edge for every function, keeping the arc count unchanged.
    offset = 12
    changed = 0
    pending = False
    while offset + 8 <= len(notes):
        tag, words = struct.unpack_from("<II", notes, offset)
        offset += 8
        if tag == 0x01000000:
            pending = True
        elif tag == 0x01430000 and pending and words >= 3:
            altered = bytearray(notes)
            altered[offset + 4] ^= 1
            rejected(bytes(altered), names)
            pending = False
            changed += 1
        offset += 4 * words
    if changed != len(names) or {row[0] for row in graphs(notes)} != names:
        raise AssertionError(("missing coverage graph", unit))
    return changed


def main():
    for folder in (ROOT / "out", ROOT / "out/exact"):
        count = sum(exercise(folder, unit, names) for unit, names in PROFILE_UNITS.items())
        print(folder.name, count, "profiled functions, rejected changed graphs and invalid headers")


if __name__ == "__main__":
    main()
