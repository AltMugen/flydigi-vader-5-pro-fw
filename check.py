"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from build import CHIP, O, inputs
from match import ROOT, archive, image, read_object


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
    if len(funcs) != 158 or len({r["section"] for r in funcs}) != 158:
        raise AssertionError("expected 158 distinct functions")
    print(f"{len(funcs)} direct from C, all sections byte-exact", flush=True)


def check_driver(folder):
    original = list(archive(CHIP / "drivers/lib/libdriver.a"))
    sdk = dict(original)
    if len(original) != len(sdk) + 1 or sum(n == "random.o" for n, _ in original) != 2:
        raise AssertionError("unexpected B80 SDK archive inventory")
    if any(data != sdk[name] for name, data in original):
        raise AssertionError("the two SDK copies of random.o differ")
    rebuilt = list(archive(folder / "libdriver.a"))
    if [n for n, _ in rebuilt] != sorted(sdk):
        raise AssertionError("expected one driver object per name in filename order")
    changed = [n for n, data in rebuilt if data != sdk[n]]
    if changed != ["pm.o"]:
        raise AssertionError(("unexpected driver replacements", changed))
    if dict(rebuilt)["pm.o"] != (O / "pm.o").read_bytes():
        raise AssertionError("library PM object differs from independent C build")
    maps = list(folder.glob("F5-RF-*.map"))
    if len(maps) != 1 or "libdriver.a(pm.o)" not in maps[0].read_text():
        raise AssertionError("linker did not select pm.o from libdriver.a")
    print(f"{folder.name}: verified {len(rebuilt)} archive members, only pm.o replaced")


def verify_tone(folder):
    sdk, _, sdk_reloc = read_object((folder / "emi.o").read_bytes())
    local, _, local_reloc = read_object((folder / "tone.o").read_bytes())
    for name, original in (
        ("tone_set_power", "rf_set_power_level_index_singletone"),
        ("tone_set_channel", "rf_set_channel_singletone"),
    ):
        a, b = ".text." + name, ".text." + original
        if local[a] != sdk[b] or local_reloc.get(a, []) != sdk_reloc.get(b, []):
            raise AssertionError(("different B80 radio code", name))
    print("B80 single tone: power and channel code and relocations match the SDK")


def check_make():
    # Compare the complete objects, including symbols and relocations.
    dev = ROOT / "out/make"
    exact = ROOT / "out/make-exact"
    if (exact / "F5-RF-1048.bin").read_bytes() != image():
        raise AssertionError("Makefile image differs from stock")

    if (dev / "F5-RF-dev.bin").read_bytes() != image():
        raise AssertionError("portable C packer differs from stock")
    raw = (exact / "F5-RF-1048.raw").read_bytes()
    if raw != (dev / "F5-RF-dev.raw").read_bytes():
        raise AssertionError("different ELF payloads before packaging")
    # Reconstruct only the SDK packaging step from the linked payload.
    if raw[6:8] != bytes(2) or int.from_bytes(raw[24:28], "little") != len(raw):
        raise AssertionError("unexpected boot header from objcopy")
    packaged = bytearray(raw)
    packaged.extend(b"\xff" * (-len(raw) % 16))
    packaged[6:8] = b"\x5d\x02"
    packaged[24:28] = (len(packaged) + 4).to_bytes(4, "little")
    if packaged != image()[:-4]:
        raise AssertionError("unexpected packaging changes")
    print(f"SDK packaging: {len(raw)} bytes, {len(packaged) - len(raw)} padding, 4 CRC")

    # Two functions in the F5 tone driver are also present in the SDK.
    # Compare them separately, including all calls to other SDK routines.
    verify_tone(exact)
    check_driver(dev)
    check_driver(exact)
    objects = {name + ".o" for name, _ in inputs()} | {"pm.o"}
    for name in sorted(objects):
        reference = (O / name).read_bytes()
        if any((folder / name).read_bytes() != reference for folder in (dev, exact)):
            raise AssertionError(("object differs from independent build", name))
    if raw != (O / "firmware.raw").read_bytes():
        raise AssertionError("objcopy results differ from independent build")
    print(f"{len(objects)} identical objects including relocations across three builds", flush=True)


def main():
    run("build.py")
    run("verify.py", "--strict", "--self-test")
    check_provenance()
    if "--make" in sys.argv:
        check_make()
    for suite in (
        "pm",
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
