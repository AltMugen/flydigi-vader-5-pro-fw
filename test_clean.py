"""Repeat the exact build from a small source set, without the reference image."""

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from build import SDK, TARGET_HASH, TARGET_SIZE, TOOL
from match import ROOT


def clean_build():
    work = ROOT / "work"
    work.mkdir(exist_ok=True)
    # Everything needed by the project is copied explicitly. The SDK and
    # compiler are the only external build dependencies besides Python itself.
    scratch = Path(tempfile.mkdtemp(prefix="proof-", dir=work))
    project = scratch / "rebuild"
    project.mkdir(parents=True)
    files = [
        ROOT / name
        for name in (
            "build.py",
            "match.py",
            "layout.txt",
            "symbols.ld",
        )
    ]
    (project / "driver").mkdir()
    files.append(ROOT / "driver" / "pm.c")
    files.extend(ROOT.glob("*.c"))
    files.extend(ROOT.glob("*.h"))
    for src in files:
        shutil.copyfile(src, project / src.relative_to(ROOT))
    print(f"{len(files)} source files in {project}", flush=True)
    env = os.environ.copy()
    env["F5_SDK"] = str(SDK)
    env["F5_BIN"] = str(TOOL)
    # Abort if a build helper tries to open anything from the old project or
    # to read a .bin file before creating its own final output.
    boot = """
import sys,os,runpy
from pathlib import Path
project=Path.cwd()
sys.path.insert(0,str(project))
sys.argv=['build.py']
allowed=(project, Path(os.environ['F5_SDK']), Path(os.environ['F5_BIN']), Path(sys.base_prefix))
def audit(event,args):
    if event=='subprocess.Popen':
        argv=args[1] if isinstance(args[1],str) else ' '.join(map(str,args[1]))
        flags=('-fprofile-', '-fbranch-probabilities', '-ftest-coverage', '--coverage', ' -S ')
        if 'tc32-elf-gcc' in argv and any(flag in argv for flag in flags):
            raise RuntimeError(('unexpected compilation pass',argv))
    if event!='open' or not isinstance(args[0],(str,bytes)):return
    path=Path(os.fsdecode(args[0])).resolve()
    if not any(path.is_relative_to(base) for base in allowed):
        raise RuntimeError(('unexpected input',str(path)))
    if path.suffix.lower()=='.bin' and path!=project/'out/exact/F5-RF-1048.rebuilt.bin':
        raise RuntimeError(('unexpected binary',str(path)))
sys.addaudithook(audit)
runpy.run_path('build.py',run_name='__main__')
"""
    subprocess.run([sys.executable, "-I", "-B", "-c", boot], cwd=project, env=env, check=True)
    profiles = [p for p in project.rglob("*") if p.suffix in (".gcda", ".gcno", ".gcov")]
    if profiles:
        raise AssertionError(("unexpected GCC profiles", profiles))
    got = (project / "out/exact/F5-RF-1048.rebuilt.bin").read_bytes()
    digest = hashlib.sha256(got).hexdigest()
    if len(got) != TARGET_SIZE or digest != TARGET_HASH:
        raise RuntimeError("unexpected build")
    if got != (ROOT / "out/exact/F5-RF-1048.rebuilt.bin").read_bytes():
        raise RuntimeError("rebuild differs")
    print("Reproduced without a factory image in the build directory:", len(got), digest)


if __name__ == "__main__":
    clean_build()
