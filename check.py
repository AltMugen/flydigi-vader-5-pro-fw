"""Run both builds, the C behaviour tests and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from build import ASSEMBLY
from match import ROOT, image


def run(script, *args):
    print("\n>>>", script, *args, flush=True)
    subprocess.run([sys.executable, "-B", script, *args], cwd=ROOT, check=True)


def ranges(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def check_provenance():
    # Catch both regressions in a C match and newly unnecessary assembly.
    # Different code lengths can leave small gaps before the next fixed address.
    c = ranges(ROOT / "out/ranges.tsv")
    exact = ranges(ROOT / "out/exact/ranges.tsv")
    # All C routines now fit the same addresses, including those that still
    # require a TC32 variant for byte equality. Detect new gaps explicitly.
    if any(r["status"] == "MISSING" for r in c) or c[-1]["origin"] != "crc":
        raise AssertionError("comparison build no longer covers the full layout")
    covered = {r["start"]: r for r in exact if r["origin"] == "asm"}
    mismatches = {r["start"]: r for r in c if r["status"] == "DIFFERENT" and r["origin"] == "c"}
    if covered.keys() != mismatches.keys() or len(covered) != len(ASSEMBLY):
        raise AssertionError(("review assembly selection", sorted(covered), sorted(mismatches)))
    for start, row in covered.items():
        if row["end_exclusive"] != mismatches[start]["end_exclusive"]:
            raise AssertionError(("wrong C function size", row["section"]))
        if not any(
            row["section"] == name + "_" + name
            and mismatches[start]["section"].endswith("_" + name)
            for name in ASSEMBLY
        ):
            raise AssertionError(("wrong assembly variant", start, row["section"]))

    def matched(rows):
        return {
            (r["start"], r["end_exclusive"], r["origin"], r["section"])
            for r in rows
            if r["origin"] not in ("asm", "gap", "crc") and r["status"] == "EXACT"
        }

    if matched(c) != matched(exact):
        raise AssertionError("matching C, SDK and data sections changed between builds")
    print(f"{len(covered)} TC32 variants, all other matching sections preserved", flush=True)


def main():
    run("build.py")
    run("verify.py", "--self-test")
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
    run("build.py", "--exact")
    run("verify.py", "--exact", "--strict", "--self-test")
    check_provenance()
    run("test_profiles.py")
    run("test_clean.py")
    data = (ROOT / "out/exact/F5-RF-1048.rebuilt.bin").read_bytes()
    if data != image():
        raise AssertionError("byte comparison failed")
    print(f"PASS: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
