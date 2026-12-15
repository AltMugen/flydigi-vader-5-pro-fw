"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import csv
import hashlib
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock

from match import (
    BUILD, CHIP, ELF, ROOT, TARGET, archive, elf_rows, image, linked_sections, package, payload, read_object,
)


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
    expected = {"controller": 155, "dongle": 145}[TARGET]
    if len(funcs) != expected or len({r["section"] for r in funcs}) != expected:
        raise AssertionError(f"expected {expected} distinct application functions")
    print(f"{len(funcs)} direct from C, all sections byte-exact", flush=True)


def check_link_map():
    """Both TC32 host toolchains must attribute the same linked sections."""
    elf = ELF.read_bytes()
    path = ELF.with_suffix(".map")
    rows = list(linked_sections(elf, path))
    # Two different 32-byte driver sections must resolve to different owners.
    small_ram = {obj for _, section, obj, body in rows
                 if section == ".ram_code" and len(body) == 32 and obj.endswith(")")}
    if small_ram != {"libdriver.a(otp_read.o)", "libdriver.a(rf_drv.o)"}:
        raise AssertionError(("ambiguous driver attribution", small_ram))

    # Recreate both object-name formats independently of the local host.
    for linux in (False, True):
        lines = ["Linker script and memory map"]
        sections = iter(rows)
        for _, vma, name, data in elf_rows(elf):
            lines.append(name)
            offset = 0
            while offset < len(data):
                _, section, obj, body = next(sections)
                if linux and obj.endswith(")"):
                    obj = "tc32-elf-ld generated"
                if linux:
                    obj = "ok now generated...\n" + obj
                lines.append(f" {section} {vma + offset:#x} {len(body):#x} {obj}")
                offset += len(body)
        fixture = Mock(wraps=path)
        fixture.read_text.return_value = "\n".join(lines)
        if list(linked_sections(elf, fixture)) != rows:
            raise AssertionError(("different linker map attribution", linux))
    print("Windows and Linux TC32 map formats agree on", len(rows), "sections")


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
    maps = list(folder.glob(ELF.with_suffix(".map").name))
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


def check_packer(packer):
    # Hold the boot header valid on both sides of each size limit.
    with TemporaryDirectory() as tmp:
        src = Path(tmp) / "input.raw"
        for size in (31, 32, 33, 65519, 65520, 65521):
            raw = bytearray(size)
            raw[8:12] = b"KNLT"
            raw[24:28] = size.to_bytes(4, "little")
            src.write_bytes(raw)
            dst = src.with_name(f"{size}.bin")
            result = subprocess.run([packer, src, dst], capture_output=True)
            if size in (31, 65521):
                assert result.returncode == 1 and not dst.exists(), size
                try:
                    package(raw)
                except ValueError:
                    continue
                raise AssertionError(("accepted invalid raw size", size))
            result.check_returncode()
            assert dst.read_bytes() == package(raw), size
    print("C and Python packers agree at both B80 image size limits")


def check_make():
    # Compare the complete objects, including symbols and relocations.
    dev = BUILD.with_name(TARGET + "-dev")
    exact = BUILD
    if (exact / ELF.with_suffix(".bin").name).read_bytes() != image():
        raise AssertionError("Makefile image differs from stock")

    if (dev / ELF.with_suffix(".bin").name).read_bytes() != image():
        raise AssertionError("portable C packer differs from stock")
    raw = (exact / ELF.with_suffix(".raw").name).read_bytes()
    if raw != (dev / ELF.with_suffix(".raw").name).read_bytes():
        raise AssertionError("different ELF payloads before packaging")
    if raw != payload(ELF.read_bytes()):
        raise AssertionError("ELF load segments disagree with objcopy")
    if package(raw) != image():
        raise AssertionError("unexpected packaging changes")
    print(f"SDK packaging: {len(raw)} bytes, {-len(raw) % 16} padding, 4 CRC")

    check_packer(dev / "image-crc.exe")

    # Two functions in the F5 tone driver are also present in the SDK.
    # Compare them separately, including all calls to other SDK routines.
    verify_tone(exact)
    check_driver(dev)
    check_driver(exact)


def main():
    run("verify.py", "--strict", "--self-test")
    check_provenance()
    check_link_map()
    run("test_bss.py")
    check_make()
    run("test_pm.py")
    run("test_routines.py")
    run("test_settings.py")
    run("test_radio_setup.py")
    run("test_usb_setup.py")
    run("test_usb_commands.py")
    run("test_queue_behavior.py")
    run("test_image_crc.py")
    controller_tests = (
        "selector",
        "input_path",
        "storage",
        "cycle",
        "dispatch",
    )
    for suite in controller_tests if TARGET == "controller" else ("receiver",):
        run(f"test_{suite}.py")
    run("test_clean.py")
    data = ELF.with_suffix(".bin").read_bytes()
    if data != image():
        raise AssertionError("byte comparison failed")
    print(f"PASS {TARGET}: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
