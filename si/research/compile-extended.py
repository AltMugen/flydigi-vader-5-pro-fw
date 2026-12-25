#!/usr/bin/env python3
"""Compile each submitted typed and selected direct-C research unit in isolation.
No device access, stock image, generated assembly or firmware link. This is a
source compile smoke test, not the external compiler-exact/semantic oracle.
"""
import json
import os
import pathlib
import shlex
import subprocess
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
COMPILER = os.environ.get("PI32_CLANG")
if not COMPILER:
    raise SystemExit("Set PI32_CLANG to a pinned PI32v2 compiler executable")
HOST_COMPILER = shlex.split(os.environ.get("CC", "cc"))
HOST_MODELS = {"link_intervals_model.c", "link_schedule_model.c", "link_lifecycle_model.c", "hid_model_shim.c"}
FLAGS = "-target pi32v2 -mcpu=r3 -Oz -std=c11 -ffreestanding -fno-builtin -fno-lto -ffunction-sections -fdata-sections -fno-strict-aliasing".split()
DIRECT = json.loads((HERE / "direct/compile-flags.json").read_text())

def main():
    typed = sorted((HERE / "typed").rglob("*.c"))
    direct = sorted((HERE / name, flags) for name, flags in DIRECT.items())
    counts = {"typed": 0, "host_model": 0, "direct": 0}
    errors = []
    with tempfile.TemporaryDirectory(prefix="si-source-compile-") as temp:
        for group, sources in (("typed", [(source, []) for source in typed]), ("direct", direct)):
            for i, (source, extra) in enumerate(sources):
                out = pathlib.Path(temp) / f"{group}-{i}.o"
                host = group == "typed" and source.name in HOST_MODELS
                cmd = ([*HOST_COMPILER, "-std=c11"] if host else [COMPILER, *FLAGS, *extra])
                cmd += ["-I", str(HERE / "typed/include"), "-c", str(source), "-o", str(out)]
                result = subprocess.run(cmd, text=True, capture_output=True)
                if result.returncode:
                    errors.append(str(source.relative_to(HERE)))
                    print(result.stderr, end="")
                else:
                    counts["host_model" if host else group] += 1
    print(json.dumps({"compiled": counts, "failed": errors}, indent=2))
    return int(bool(errors))

if __name__ == "__main__":
    raise SystemExit(main())
