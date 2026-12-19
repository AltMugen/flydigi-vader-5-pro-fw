"""Check a standalone clean build without factory images or test tooling."""

import os
import shutil
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from match import BUILD, ELF, ROOT, SDK, TARGET, TOOL, link_order


def copy_sources(folder, names):
    for name in names:
        dst = folder / name
        dst.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(ROOT / name, dst)


def clean_build(app):
    names = ["Makefile", "boot.link", "tools/image-crc.c", "tools/toolchain.env",
             f"{TARGET}/target.mk"]
    for directory in ("common", TARGET):
        sources = (ROOT / directory).iterdir()
        names.extend(p.relative_to(ROOT) for p in sources if p.suffix in {".c", ".h"})
    copy_sources(app, names)
    print(f"Clean GNU Make build in {app}", flush=True)

    env = os.environ.copy()
    for var in (
        "MAKEFLAGS", "MAKELEVEL", "MFLAGS", "MAKEOVERRIDES", "OUT", "TARGET"
    ):
        env.pop(var, None)
    env.update(TEMP=str(app), TMP=str(app), TMPDIR=str(app))
    make = shutil.which("mingw32-make") or "make"
    cmd = [
        make,
        "-s",
        "-j6",
        "TARGET=" + TARGET,
        "F5_SDK=" + SDK.as_posix(),
        "F5_BIN=" + TOOL.as_posix(),
        "PYTHON=disabled",
    ]
    subprocess.run([*cmd, "all"], cwd=app, env=env, check=True)
    subprocess.run([*cmd, "-q", "all"], cwd=app, env=env, check=True)

    folder = app / "out" / TARGET
    order = link_order(folder)
    if order != link_order(BUILD):
        raise AssertionError("different link inputs")
    for obj in folder.glob("*.o"):
        if obj.read_bytes() != (BUILD / obj.name).read_bytes():
            raise AssertionError(("different object", obj.name))
    for suffix in (".raw", ".bin"):
        expected = ELF.with_suffix(suffix)
        if (folder / expected.name).read_bytes() != expected.read_bytes():
            raise AssertionError(("clean build differs", expected.name))
    print(f"{TARGET} clean build reproduced {len(order)} link inputs and the firmware image")


if __name__ == "__main__":
    scratch = ROOT / "work"
    scratch.mkdir(exist_ok=True)
    with TemporaryDirectory(prefix="f5-", dir=scratch) as work:
        clean_build(Path(work))
