"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from branch_weights import WEIGHTS
from build import inputs
from match import ROOT, image, sections


def run(script, *args):
    print("\n>>>", script, *args, flush=True)
    subprocess.run([sys.executable, "-B", script, *args], cwd=ROOT, check=True)


def ranges(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def check_provenance():
    exact = ranges(ROOT / "out/exact/ranges.tsv")
    if not exact or exact[-1]["origin"] != "crc":
        raise AssertionError("missing CRC")
    if any(r["status"] != "EXACT" or r["origin"] in ("asm", "gap") for r in exact):
        raise AssertionError("non-C application input or incomplete image")
    funcs = [r for r in exact if r["origin"] == "c"]
    if len(funcs) != 156 or len({r["section"] for r in funcs}) != 156:
        raise AssertionError("expected 156 distinct functions")
    print(f"{len(funcs)} direct from C, all sections byte-exact", flush=True)


def check_make():
    # Compare before relocation. SDK layout can move nearly every address in
    # the linked dev image even when most compiler output is unchanged.
    dev = ROOT / "out/make"
    exact = ROOT / "out/make-exact"
    if (exact / "F5-RF-1048.bin").read_bytes() != image():
        raise AssertionError("Makefile image differs from stock")

    def code(folder, unit):
        obj = (folder / (unit + ".o")).read_bytes()
        return {name: data for name, _, data, _ in sections(obj)}

    changed = set()
    total = 0
    for origin, _, unit, names in inputs():
        if origin != "c":
            continue
        a, b = code(dev, unit), code(exact, unit)
        for name in names:
            total += 1
            if a[name] != b[name]:
                changed.add(name.removeprefix(".text."))
    if changed - WEIGHTS.keys():
        raise AssertionError(("unexpected differences in unprofiled code", sorted(changed)))
    if WEIGHTS.keys() - changed:
        print("Review possibly redundant profiles:", sorted(WEIGHTS.keys() - changed))
    print(
        f"Without profiles: {total - len(changed)}/{total} identical C sections before relocation"
    )
    print("Different sections:", ", ".join(sorted(changed)), flush=True)


def main():
    run("build.py")
    run("verify.py", "--strict", "--self-test")
    check_provenance()
    if "--make" in sys.argv:
        check_make()
    run("test_profiles.py")
    for suite in (
        "selector",
        "routines",
        "input_path",
        "storage",
        "cycle",
        "dispatch",
        "image_crc",
    ):
        run(f"test_{suite}.py")
    run("test_clean.py")
    data = (ROOT / "out/exact/F5-RF-1048.rebuilt.bin").read_bytes()
    if data != image():
        raise AssertionError("byte comparison failed")
    print(f"PASS: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
