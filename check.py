"""Run both builds, the C behaviour tests and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from match import ROOT, image
from tc32_schedule import SCHEDULES


def run(script, *args):
    print("\n>>>", script, *args, flush=True)
    subprocess.run([sys.executable, "-B", script, *args], cwd=ROOT, check=True)


def ranges(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def check_provenance():
    c = ranges(ROOT / "out/ranges.tsv")
    exact = ranges(ROOT / "out/exact/ranges.tsv")

    def manifest(rows):
        return [(r["start"], r["end_exclusive"], r["origin"], r["section"]) for r in rows]

    if manifest(c) != manifest(exact) or not exact or exact[-1]["origin"] != "crc":
        raise AssertionError("build layouts disagree")
    if any(r["status"] != "EXACT" or r["origin"] in ("asm", "gap") for r in exact):
        raise AssertionError("non-C application input or incomplete image")
    funcs = [r for r in c if r["origin"] == "c"]
    if len(funcs) != 156 or len({r["section"] for r in funcs}) != 156:
        raise AssertionError("expected 156 distinct functions")
    diff = {r["section"] for r in c if r["status"] != "EXACT" and r["origin"] != "crc"}
    if len(diff) != len(SCHEDULES) or not all(
        any(s.endswith("_" + name) for s in diff) for name in SCHEDULES
    ):
        raise AssertionError(("review final schedules", sorted(diff)))
    print(
        f"{len(funcs) - len(diff)} direct, {len(diff)} scheduled, no assembly overrides", flush=True
    )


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
    run("test_schedule.py")
    run("test_clean.py")
    data = (ROOT / "out/exact/F5-RF-1048.rebuilt.bin").read_bytes()
    if data != image():
        raise AssertionError("byte comparison failed")
    print(f"PASS: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
