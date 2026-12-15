"""Rebuild the driver and application separately, without the reference or Python sources."""

import hashlib
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from match import BUILD, ELF, ROOT, SDK, TARGET, TARGET_HASH, TARGET_SIZE, TOOL, link_order


def copy_sources(folder, names):
    for name in names:
        dst = folder / name
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(ROOT / name, dst)


def clean_build():
    work = ROOT / "work"
    work.mkdir(exist_ok=True)
    scratch = Path(tempfile.mkdtemp(prefix="make-proof-", dir=work))
    app = scratch / "app"
    library = scratch / "library"
    copy_sources(library, ["Makefile", f"{TARGET}/target.mk", "driver/pm.c"])
    names = ["Makefile", "boot.link", "tools/image-crc.c", f"{TARGET}/target.mk"]
    for directory in ("common", TARGET):
        sources = (ROOT / directory).iterdir()
        names.extend(p.relative_to(ROOT) for p in sources if p.suffix in {".c", ".h"})
    copy_sources(app, names)
    print(f"Clean GNU Make build in {scratch}", flush=True)

    env = os.environ.copy()
    for var in (
        "MAKEFLAGS", "MAKELEVEL", "MFLAGS", "MAKEOVERRIDES", "DRIVER_DIR", "OUT", "TARGET", "SUFFIX"
    ):
        env.pop(var, None)
    env.update(TEMP=str(scratch), TMP=str(scratch), TMPDIR=str(scratch))
    make = shutil.which("mingw32-make") or "make"
    cmd = [
        make,
        "-s",
        "-j6",
        "TARGET=" + TARGET,
        "F5_SDK=" + SDK.as_posix(),
        "F5_BIN=" + TOOL.as_posix(),
        "FW_CHECK=",
        "PYTHON=disabled",
    ]
    subprocess.run([*cmd, "driver"], cwd=library, env=env, check=True)
    lib = library / "out" / TARGET
    cmd.append("DRIVER_DIR=" + lib.as_posix())
    subprocess.run([*cmd, "exact"], cwd=app, env=env, check=True)
    subprocess.run([*cmd, "-q", "all"], cwd=app, env=env, check=True)

    folder = app / "out" / TARGET
    files = [*folder.glob("*.o"), lib / "pm.o"]
    order = link_order(folder)
    names = {obj.name for obj in folder.glob("*.o")}
    if "pm.o" in names or set(order) != names | {"libdriver.a"} or len(order) != len(names) + 1:
        raise AssertionError(("unexpected linker inputs", order))
    # A grouped build can hide a missing include in one of its sources.
    separate = [
        f"separate/{TARGET}/{source.stem}.o"
        for source in sorted((app / TARGET).glob("*.c"))
        if source.with_suffix(".o").name not in names
    ]
    if separate:
        subprocess.run([*cmd, "OUT=separate", *separate], cwd=app, env=env, check=True)

    for base in (BUILD, BUILD.with_name(TARGET + "-dev")):
        if link_order(base) != order:
            raise AssertionError(("different link order", base))
    for obj in files:
        expected = obj.read_bytes()
        for base in (BUILD, BUILD.with_name(TARGET + "-dev")):
            if (base / obj.name).read_bytes() != expected:
                raise AssertionError(("different object", base, obj.name))
    print(f"{len(files)} identical objects including relocations across three builds")

    if (folder / ELF.with_suffix(".raw").name).read_bytes() != ELF.with_suffix(".raw").read_bytes():
        raise AssertionError("clean objcopy output differs")
    got = (folder / ELF.with_suffix(".bin").name).read_bytes()
    digest = hashlib.sha256(got).hexdigest()
    if (
        len(got) != TARGET_SIZE
        or digest != TARGET_HASH
        or got != ELF.with_suffix(".bin").read_bytes()
    ):
        raise AssertionError("clean firmware differs")
    print(
        "Reproduced without a factory image or test scripts in the build directory:",
        len(got),
        digest,
    )


if __name__ == "__main__":
    clean_build()
