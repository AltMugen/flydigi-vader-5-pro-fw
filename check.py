"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from match import ROOT, image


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


def main():
    run("build.py")
    run("verify.py", "--strict", "--self-test")
    check_provenance()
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
