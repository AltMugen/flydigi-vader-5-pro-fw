"""Independent TC32 build using the stock B80 linker script. Offline only."""

import hashlib
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from match import BASE, ROOT, archive, elf_rows

SDK = Path(os.environ.get("F5_SDK", BASE / "tc_platform_150")).resolve()
CHIP = SDK / "chip/B80"
TOOL = Path(os.environ.get("F5_BIN", BASE / "toolchain/tc32/bin")).resolve()
O = ROOT / "out" / "exact"
STEM = "firmware"
ELF = O / (STEM + ".elf")
FLAGS = [
    "-O2",
    "-fshort-enums",
    "-fshort-wchar",
    "-fpack-struct",
    "-ffunction-sections",
    "-fdata-sections",
    "-finline-small-functions",
    "-fms-extensions",
    "-std=gnu99",
    "-DMCU_CORE_B80=1",
]


def run(prog, *args):
    cmd = [str(TOOL / ("tc32-elf-" + prog + ".exe")), *map(str, args)]
    r = subprocess.run(cmd, cwd=O, capture_output=True, check=False)
    if r.stderr:
        print(r.stderr.decode(errors="replace").strip(), file=sys.stderr)
    r.check_returncode()
    return r.stdout


def compile_obj(target, src):
    run(
        "gcc",
        *(["-DMCU_STARTUP_FLASH"] if src.suffix == ".S" else FLAGS),
        "-I",
        CHIP / "drivers",
        "-I",
        SDK / "common",
        "-c",
        src,
        "-o",
        target + ".o",
    )


TARGET_SIZE = 27380
TARGET_HASH = "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec"


def inputs():
    """Source order for the independent build. No link addresses are inputs."""
    yield "boot", CHIP / "boot/cstartup_flash.S"
    yield "div_mod", SDK / "common/div_mod.S"
    yield "string", SDK / "common/string.c"
    for name in [
        "adc",
        "analog",
        "tone",
        "bsp",
        "clock",
        "emi",
        "flash",
        "gpio",
        "timer",
        "uart",
        "usbhw",
        "watchdog",
    ]:
        folder = ROOT if name == "tone" else CHIP / "drivers"
        yield name, folder / (name + ".c")
    for name in [
        "irq",
        "control",
        "queue",
        "reports",
        "settings",
        "entry",
        "update",
        "state",
        "radio",
        "link",
        "cycle",
        "storage",
        "host",
        "desktop",
        "usb",
        "endpoints",
        "input",
        "cache",
        "calibration",
        "checksum",
        "metadata",
    ]:
        yield name, ROOT / (name + ".c")


def build_driver():
    path = CHIP / "drivers/lib/libdriver.a"
    if hashlib.sha256(path.read_bytes()).hexdigest() != (
        "0b38a40d776571b3928149a4900e1960ebfc5bed59ca3d6469f7a628417fef12"
    ):
        raise ValueError("expected B80 SDK 1.5.0 library")
    members = dict(archive(path))
    compile_obj("pm", ROOT / "driver/pm.c")
    for name, data in members.items():
        if name != "pm.o":
            (O / name).write_bytes(data)
    # Always start with an empty archive, even after an interrupted build.
    lib = O / "libdriver.a"
    lib.unlink(missing_ok=True)
    run("ar", "rcs", lib.name, *sorted(members))


def payload(elf):
    """Read load addresses from ELF segments and account for the RAM copy alignment."""
    result = bytearray()
    for addr, _, section, data in sorted(elf_rows(elf)):
        if addr != len(result):
            raise ValueError(("non-contiguous load", section, addr, len(result)))
        result.extend(data)
        if section == ".ram_code":
            result.extend(bytes(-len(result) % 256))
    return result


def package(raw):
    data = bytearray(raw)
    if data[6:12] != b"\0\0KNLT" or int.from_bytes(data[24:28], "little") != len(data):
        raise ValueError("unexpected B80 flash header")
    data.extend(b"\xff" * (-len(data) % 16))
    data[6:8] = b"\x5d\x02"
    data[24:28] = (len(data) + 4).to_bytes(4, "little")
    data.extend(struct.pack("<I", zlib.crc32(data) ^ 0xFFFFFFFF))
    return bytes(data)


def build():
    O.mkdir(parents=True, exist_ok=True)
    os.environ["PATH"] = str(TOOL) + os.pathsep + os.environ["PATH"]
    os.environ["TMP"] = os.environ["TEMP"] = str(O)
    print(run("gcc", "--version").decode().splitlines()[0], flush=True)
    sources = dict(inputs())
    for name, src in sources.items():
        compile_obj(name, src)
    build_driver()
    run(
        "ld",
        "--gc-sections",
        "-T",
        ROOT / "boot.link",
        "-Map=" + STEM + ".map",
        "-o",
        ELF.name,
        *[name + ".o" for name in sources],
        "-L.",
        "-ldriver",
    )
    (O / (STEM + ".lst")).write_bytes(run("objdump", "-d", ELF.name).replace(b"\r\r\n", b"\n"))
    (O / "symbols.txt").write_bytes(run("nm", "-n", "-S", ELF.name).replace(b"\r\r\n", b"\n"))
    raw = payload(ELF.read_bytes())
    run("objcopy", "-O", "binary", ELF.name, STEM + ".raw")
    if raw != (O / (STEM + ".raw")).read_bytes():
        raise ValueError("ELF load segments disagree with objcopy")
    result = package(raw)
    if len(result) != TARGET_SIZE or hashlib.sha256(result).hexdigest() != TARGET_HASH:
        raise ValueError("different firmware, output suppressed")
    dest = O / "F5-RF-1048.rebuilt.bin"
    if not dest.exists():
        dest.write_bytes(result)
    if dest.read_bytes() != result:
        raise FileExistsError(dest)
    print("BYTE-EXACT", dest)


if __name__ == "__main__":
    build()
