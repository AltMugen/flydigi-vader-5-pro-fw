"""Rebuild the driver and application separately, without the reference or Python sources."""

import hashlib
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from match import BUILD, ELF, ROOT, SDK, TARGET_HASH, TARGET_SIZE, TOOL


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
    copy_sources(library, ["Makefile", "controller/target.mk", "driver/pm.c"])
    names = ["Makefile", "boot.link", "tools/image-crc.c", "controller/target.mk"]
    for directory in ("common", "controller"):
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
        "F5_SDK=" + SDK.as_posix(),
        "F5_BIN=" + TOOL.as_posix(),
        "FW_CHECK=",
        "PYTHON=disabled",
    ]
    subprocess.run([*cmd, "driver"], cwd=library, env=env, check=True)
    lib = library / "out/controller"
    cmd.append("DRIVER_DIR=" + lib.as_posix())
    subprocess.run([*cmd, "exact"], cwd=app, env=env, check=True)
    subprocess.run([*cmd, "-q", "all"], cwd=app, env=env, check=True)

    folder = app / "out/controller"
    files = [*folder.glob("*.o"), lib / "pm.o"]
    if (folder / "pm.o").exists() or len(files) != 37:
        raise AssertionError("unexpected set of compiled objects")
    for obj in files:
        expected = obj.read_bytes()
        for base in (BUILD, BUILD.parent / "controller-dev"):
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
