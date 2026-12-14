"""Rebuild from sources, using --exact for the TC32 assembly variants. Offline only."""

import hashlib
import os
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from branch_weights import PROFILE_FLAGS, PROFILE_UNITS, make_profile
from match import BASE, ROOT, archive, elf_rows, sections
from pm_prefix import pm_prefix

SDK = Path(os.environ.get("F5_SDK", BASE / "tc_platform_150")).resolve()
CHIP = SDK / "chip/B80"
TOOL = Path(os.environ.get("F5_BIN", BASE / "toolchain/tc32/bin")).resolve()
EXACT = "--exact" in sys.argv
O = ROOT / "out" / "exact" if EXACT else ROOT / "out"
STEM = "firmware" if EXACT else "partial"
ELF = O / (STEM + ".elf")
# Explicit allowlist. The comparison build always selects the C definitions.
ASSEMBLY = frozenset(
    [
        "update_request",
        "run_cycle",
    ]
)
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
    if src == ROOT / "input.c":
        # Keep both halves of the packed mouse delta live through the dx store.
        extra = (*extra, "-fno-tree-vrp")
    if src == ROOT / "checksum.c":
        # Preserve the register allocation in the page and tail loops.
        extra = (*extra, "-fno-tree-ccp")
    if src.stem in PROFILE_UNITS and src.suffix == ".c":
        # Derive branch metadata from the exact same translation unit.
        compile_pass(target, src, *extra, "-ftest-coverage")
        notes = (O / (target + ".gcno")).read_bytes()
        (O / (target + ".gcda")).write_bytes(make_profile(notes, PROFILE_UNITS[src.stem]))
        extra = (*extra, *PROFILE_FLAGS)
    compile_pass(target, src, *extra)


def compile_pass(target, src, *extra):
    # The original append_record calculates the candidate offset before the
    # sector-boundary branch. GCC 4.5 otherwise sinks it into the fallthrough.
    if src == ROOT / "storage.c":
        extra = (*extra, "-fno-tree-sink")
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
    # The SDK has an unused two-byte field in front of the marker at offset 8.
    # Preserve the stock header value as metadata. Its exact meaning is unknown.
    boot = (CHIP / "boot/cstartup_flash.S").read_text(encoding="utf-8")
    boot, n = re.subn(
        r"(?m)^\s*\.org\s+0x8\s*$", r"\n\t.org 0x6\n\t.short 0x025d\n\t.org 0x8", boot
    )
    if n != 1:
        raise ValueError("unexpected vectors")
    (O / "boot.S").write_text(boot, encoding="utf-8")
    path = CHIP / "drivers/lib/libdriver.a"
    if (
        hashlib.sha256(path.read_bytes()).hexdigest()
        != "0b38a40d776571b3928149a4900e1960ebfc5bed59ca3d6469f7a628417fef12"
    ):
        raise ValueError("expected 348c538 B80 SDK library")
    lib = dict(archive(path))
    lib["pm.o"] = pm_prefix(lib["pm.o"])
    targets = {}
    sym = (ROOT / "symbols.ld").read_text()
    ld = [sym, "SECTIONS", "{"]
    plan = sorted(inputs(), key=lambda row: row[1])
    overrides = {}
    if EXACT:
        for group, a, obj, names in plan:
            if group == "c" and len(names) == 1 and names[0][6:] in ASSEMBLY:
                overrides.setdefault(obj, []).append(names[0][6:])
        if sorted(name for group in overrides.values() for name in group) != sorted(ASSEMBLY):
            raise ValueError("assembly selection does not match layout")
    for i, (group, a, obj, names) in enumerate(plan):
        if EXACT and group == "c" and names[0][6:] in ASSEMBLY:
            group, obj = "asm", names[0][6:]
        if obj not in targets:
            targets[obj] = group
            if group == "lib":
                if obj == "pm":
                    (O / "pm-local.o").write_bytes(lib["pm.o"])
                    run(
                        "objcopy",
                        "--globalize-symbol=cpu_wakeup_no_deepretn_back_init",
                        "pm-local.o",
                        "pm.o",
                    )
                else:
                    (O / (obj + ".o")).write_bytes(lib[obj + ".o"])
            elif group == "asm":
                compile_obj(obj, ROOT / "tc32" / (obj + ".S"))
            elif group in ["c", "meta", "data"]:
                if obj in overrides:
                    # Other functions in this translation unit still come from C.
                    # The linker discards the weak bodies via the section allowlist.
                    compile_obj(obj + "-c", ROOT / (obj + ".c"))
                    run(
                        "objcopy",
                        *["--weaken-symbol=" + n for n in overrides[obj]],
                        obj + "-c.o",
                        obj + ".o",
                    )
                else:
                    compile_obj(obj, ROOT / (obj + ".c"))
            elif obj == "boot":
                compile_obj(obj, O / "boot.S")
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

    if not try_finalize(ELF.read_bytes()) and EXACT:
        raise SystemExit(1)


TARGET_SIZE = 27380
TARGET_HASH = "b8dae900e58b69fc6b0329bba89041042520d7aaf27860d44ca42e08a14d3eec"


def try_finalize(elf):
    """Coverage gate. No reference image or unchecked area can enter this output."""
    result = bytearray()
    for a, _, name, body in sorted(elf_rows(elf)):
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
