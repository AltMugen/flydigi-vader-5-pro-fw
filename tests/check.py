"""Check the linked image, emulator behaviour and an independent clean rebuild."""

import hashlib
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock

from match import (
    BUILD, CHIP, ELF, ROOT, TARGET, archive, elf_rows, linked_sections, package,
)


def run(script, *args):
    print("\n>>>", script, *args, flush=True)
    subprocess.run([sys.executable, "-B", ROOT / "tests" / script, *args], cwd=ROOT, check=True)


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
        "c84232ce5f7f4aaff08565327955ff74deee0c6838dfe0e9132a599a8c527002"
    ):
        raise AssertionError("expected B80 SDK 1.6.0 library")
    original = list(archive(stock))
    sdk = dict(original)
    if len(original) != len(sdk) + 1 or sum(n == "random.o" for n, _ in original) != 2:
        raise AssertionError("unexpected B80 SDK archive inventory")
    if any(data != sdk[name] for name, data in original):
        raise AssertionError("the two SDK copies of random.o differ")
    rebuilt = list(archive(folder / "libdriver.a"))
    if [n for n, _ in rebuilt] != [n for n, _ in original]:
        raise AssertionError("unexpected driver archive contents")
    changed = [n for n, data in rebuilt if data != sdk[n]]
    if changed != ["pm.o"]:
        raise AssertionError(("unexpected driver replacements", changed))
    if dict(rebuilt)["pm.o"] != (folder / "pm.o").read_bytes():
        raise AssertionError("library PM object differs from its C build")
    maps = list(folder.glob(ELF.with_suffix(".map").name))
    if len(maps) != 1 or "libdriver.a(pm.o)" not in maps[0].read_text():
        raise AssertionError("linker did not select pm.o from libdriver.a")
    print(f"{folder.name}: verified {len(rebuilt)} archive members, only pm.o replaced")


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


def main():
    run("test_image.py")
    check_link_map()
    check_packer(BUILD / "image-crc.exe")
    check_driver(BUILD)
    run("test_ram_code.py")
    run("test_pm.py")
    run("test_routines.py")
    run("test_settings.py")
    run("test_radio_setup.py")
    run("test_usb_setup.py")
    run("test_usb_commands.py")
    run("test_usb_out.py")
    run("test_queue_behavior.py")
    run("test_image_crc.py")
    run("test_update.py")
    controller_tests = (
        "selector",
        "tx",
        "input_path",
        "storage",
        "cycle",
        "dispatch",
        "uart",
    )
    for suite in controller_tests if TARGET == "controller" else ("receiver",):
        run(f"test_{suite}.py")
    run("test_clean.py")
    data = ELF.with_suffix(".bin").read_bytes()
    print(f"PASS {TARGET}: {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
