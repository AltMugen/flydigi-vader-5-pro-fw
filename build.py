"""Rebuild the byte-exact image with the TC32 compiler and SDK. Offline only."""

import hashlib
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from match import BASE, ROOT, archive, elf_rows, sections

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
    "-DMCU_STARTUP_FLASH",
    "-DBLC_PM_DEEP_RETENTION_MODE_EN=1",
]


def run(prog, *args):
    cmd = [str(TOOL / ("tc32-elf-" + prog + ".exe")), *map(str, args)]
    r = subprocess.run(cmd, cwd=O, capture_output=True, check=False)
    if r.stderr:
        print(r.stderr.decode(errors="replace").strip(), file=sys.stderr)
    r.check_returncode()
    return r.stdout


def compile_obj(target, src, *extra):
    if src == ROOT / "routes.c":
        # Preserve the local predicates through the branch prediction pass.
        extra = (*extra, "-fno-tree-forwprop")
    if src == ROOT / "input.c":
        # Keep both halves of the packed mouse delta live through the dx store.
        extra = (*extra, "-fno-tree-vrp", "-fno-gcse")
    if src == ROOT / "checksum.c":
        # Bound GCC's estimated trip count to keep r6/r7 allocation in the
        # page and tail loops. This does not change the runtime loop bounds.
        extra = (*extra, "--param", "max-predicted-iterations=64")
    run(
        "gcc",
        *FLAGS,
        "-I",
        CHIP,
        "-I",
        CHIP / "drivers",
        "-I",
        SDK / "common",
        *extra,
        "-c",
        src,
        "-o",
        target + ".o",
    )


def inputs():
    for row in (ROOT / "layout.txt").read_text().splitlines():
        if not row or row.startswith("#"):
            continue
        group, addr, obj, *names = row.split()
        yield group, int(addr, 16), obj, [x if x.startswith(".") else ".text." + x for x in names]


def vma(a):
    if 0x680C <= a < 0x6AA8:
        return 0x842B00 + a - 0x680C
    return a


def build():
    O.mkdir(parents=True, exist_ok=True)
    os.environ["PATH"] = str(TOOL) + os.pathsep + os.environ["PATH"]
    os.environ["TMP"] = os.environ["TEMP"] = str(O)
    print(run("gcc", "--version").decode().splitlines()[0], flush=True)
    path = CHIP / "drivers/lib/libdriver.a"
    if hashlib.sha256(path.read_bytes()).hexdigest() != (
        "0b38a40d776571b3928149a4900e1960ebfc5bed59ca3d6469f7a628417fef12"
    ):
        raise ValueError("expected B80 SDK 1.5.0 library")
    lib = dict(archive(path))
    targets = {}
    sym = (ROOT / "symbols.ld").read_text()
    ld = [sym, "SECTIONS", "{"]
    plan = sorted(inputs(), key=lambda row: row[1])
    for i, (group, a, obj, names) in enumerate(plan):
        if group == "asm":
            raise ValueError("application assembly not supported")
        if obj not in targets:
            targets[obj] = group
            if group == "lib":
                (O / (obj + ".o")).write_bytes(lib[obj + ".o"])
            elif group == "pm":
                compile_obj(obj, ROOT / "pm.c", "-fno-inline")
            elif group in ["c", "meta", "data"]:
                compile_obj(obj, ROOT / (obj + ".c"))
            elif obj == "boot":
                compile_obj(obj, CHIP / "boot/cstartup_flash.S")
            elif obj == "div_mod":
                compile_obj(obj, SDK / "common/div_mod.S")
            elif obj == "string":
                compile_obj(obj, SDK / "common/string.c")
            else:
                compile_obj(obj, CHIP / ("drivers/" + obj + ".c"))
        sections_in = sections((O / (obj + ".o")).read_bytes())
        for nm in names:
            hits = [
                d
                for k, _, d, h in sections_in
                if k == nm or nm.endswith("*") and k.startswith(nm[:-1])
            ]
            if len(hits) != 1:
                raise ValueError((obj, nm, len(hits)))
            ld.append(
                f" .{group}_{a:04x}_{obj}_{nm.split('.')[-1].replace('*', 'blob')} 0x{vma(a):x} : AT(0x{a:x}) {{ {obj}.o({nm}) }}"
            )
            a += len(hits[0])
        # Only bridge adjacent data groups when the alignment alone reaches
        # the next object. Keep alignments out of the code and library totals.
        # RAM code has a 256-byte copy boundary. The version footer ends on
        # a 16-byte boundary before the trailing CRC. Neither rule fills code.
        align, fill = 1, 0
        if (obj, names[-1]) == ("otp", ".ram_code"):
            align = 256
        elif group == "meta":
            align, fill = 16, 255
        elif group == "data" or names[-1].startswith((".retention_data", ".data.")):
            align = 4
        stop = (a + align - 1) & -align
        following = plan[i + 1][1] if i + 1 < len(plan) else TARGET_SIZE - 4
        if a < stop and stop == following:
            ld.append(
                f" .pad_{a:04x}_align_{align} 0x{vma(a):x} : AT(0x{a:x}) "
                f"{{ FILL(0x{fill * 0x1010101:08x}); BYTE({fill}); . = ALIGN({align}); }}"
            )
    ld += [
        " .irq_stack 0x842da0 (NOLOAD) : { boot.o(.bss) }",
        " .bwpc 0x842f20 (NOLOAD) : { uart.o(.bss.g_bwpc) }",
        " .uart_div 0x842f24 (NOLOAD) : { uart.o(.bss.g_uart_div) }",
        " .ep_src 0x842f48 (NOLOAD) : { control.o(.bss.ep_src) }",
        " .otp_program 0x843831 (NOLOAD) : { pm.o(.bss.otp_program_flag) }",
        " .revision 0x843832 (NOLOAD) : { pm.o(.bss.g_chip_version) }",
        " .rng 0x843834 (NOLOAD) : { random.o(.bss.rng) }",
        " .irq_en 0x843838 (NOLOAD) : { otp.o(.bss.g_irq_en) }",
        " /DISCARD/ : { *(*) }",
        "}",
    ]
    (O / "layout.ld").write_text("\n".join(ld) + "\n")
    run(
        "ld",
        "-Map=" + STEM + ".map",
        "-T",
        "layout.ld",
        "-o",
        ELF.name,
        *[k + ".o" for k in targets],
    )
    (O / (STEM + ".lst")).write_bytes(run("objdump", "-d", ELF.name).replace(b"\r\r\n", b"\n"))
    (O / "symbols.txt").write_bytes(run("nm", "-n", "-S", ELF.name).replace(b"\r\r\n", b"\n"))

    if not try_finalize(ELF.read_bytes()):
        raise SystemExit(1)


TARGET_SIZE = 27380
TARGET_HASH = "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec"


def packaged_rows(elf):
    """Account for the two check-type bytes added after linking by tl_check_fw2."""
    for addr, origin, name, data in elf_rows(elf):
        if addr:
            yield addr, origin, name, data
            continue
        if data[6:12] != b"\0\0KNLT":
            raise ValueError("unexpected SDK boot header")
        yield 0, origin, name, data[:6]
        yield 6, "meta", "check_type", bytes([0x5D, 2])
        yield 8, origin, name + "_body", data[8:]


def try_finalize(elf):
    """Coverage gate. No reference image or unchecked area can enter this output."""
    result = bytearray()
    for a, _, name, body in sorted(packaged_rows(elf)):
        if a < len(result):
            raise ValueError(("overlap", name))
        if a != len(result):
            print("INCOMPLETE, no binary. First unmapped offset", hex(len(result)))
            return False
        result.extend(body)
    if len(result) != TARGET_SIZE - 4:
        print("INCOMPLETE, missing data before CRC")
        return False
    result.extend(struct.pack("<I", zlib.crc32(result) ^ 0xFFFFFFFF))
    if hashlib.sha256(result).hexdigest() != TARGET_HASH:
        print("INCOMPLETE, different SHA-256, output suppressed")
        return False
    dest = O / "F5-RF-1048.rebuilt.bin"
    if not dest.exists():
        with dest.open("xb") as stream:
            stream.write(result)
    if dest.read_bytes() != result:
        raise FileExistsError(dest)
    print("BYTE-EXACT", dest)
    return True


if __name__ == "__main__":
    build()
