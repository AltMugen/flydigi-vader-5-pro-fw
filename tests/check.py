"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys

from match import BUILD, CHIP, ELF, ROOT, archive, image, package, payload, read_object


def run(script, *args):
    print("\n>>>", script, *args, flush=True)
    subprocess.run([sys.executable, "-B", ROOT / "tests" / script, *args], cwd=ROOT, check=True)


def ranges(path):
    with path.open(encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def check_provenance():
    exact = ranges(BUILD / "ranges.tsv")
    if not exact or exact[-1]["origin"] != "crc":
        raise AssertionError("missing CRC")
    if any(r["status"] != "EXACT" or r["origin"] in ("asm", "gap") for r in exact):
        raise AssertionError("non-C application input or incomplete image")
    funcs = [r for r in exact if r["origin"] == "c"]
    calibration = {
        r["section"]
        for r in exact
        if r["origin"] == "sdk" and r["section"].startswith("calibration_")
    }
    if calibration != {
        "calibration_user_calib_freq_offset",
        "calibration_user_calib_adc_vref",
        "calibration_user_read_flash_value_calib",
    }:
        raise AssertionError("expected the B80 flash calibration routines")
    if len(funcs) != 155 or len({r["section"] for r in funcs}) != 155:
        raise AssertionError("expected 155 distinct application functions")
    print(f"{len(funcs)} direct from C, all sections byte-exact", flush=True)


def check_driver(folder):
    stock = CHIP / "drivers/lib/libdriver.a"
    if hashlib.sha256(stock.read_bytes()).hexdigest() != (
        "0b38a40d776571b3928149a4900e1960ebfc5bed59ca3d6469f7a628417fef12"
    ):
        raise AssertionError("expected B80 SDK 1.5.0 library")
    original = list(archive(stock))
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
    if dict(rebuilt)["pm.o"] != (folder / "pm.o").read_bytes():
        raise AssertionError("library PM object differs from its C build")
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
    exact = BUILD
    if (exact / "F5-RF-1048.bin").read_bytes() != image():
        raise AssertionError("Makefile image differs from stock")

    if (dev / "F5-RF-dev.bin").read_bytes() != image():
        raise AssertionError("portable C packer differs from stock")
    raw = (exact / "F5-RF-1048.raw").read_bytes()
    if raw != (dev / "F5-RF-dev.raw").read_bytes():
        raise AssertionError("different ELF payloads before packaging")
    if raw != payload(ELF.read_bytes()):
        raise AssertionError("ELF load segments disagree with objcopy")
    if package(raw) != image():
        raise AssertionError("unexpected packaging changes")
    print(f"SDK packaging: {len(raw)} bytes, {-len(raw) % 16} padding, 4 CRC")

    # Two functions in the F5 tone driver are also present in the SDK.
    # Compare them separately, including all calls to other SDK routines.
    verify_tone(exact)
    check_driver(dev)
    check_driver(exact)


def main():
    run("verify.py", "--strict", "--self-test")
    check_provenance()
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
    data = ELF.with_suffix(".bin").read_bytes()
    if data != image():
        raise AssertionError("byte comparison failed")
    print(f"PASS: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
