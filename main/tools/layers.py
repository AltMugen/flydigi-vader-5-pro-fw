"""Check that Main's directories include each other only downwards.

    base      base                    names every layer shares, no code
    board     startup driver          registers, pins, clocks
    core      input mapping haptics   arithmetic over plain data
              lighting
    services  storage usb             flash records by key, the update loader
    app       profile display system  what the records hold and their live
              protocol                copies, the display board and what it
                                      shows, state machines, commands, the
                                      scheduler

Anything may include base, and base includes none of the others. A board
file may include board files. A core directory includes nothing but
itself: it works on what it is given and returns what it found, so it builds
and runs without the controller. Services include the board. The app layer
includes everything and is the only place where modules meet.

The code does not follow this yet. layers.allow lists every include that
breaks the rule today; the check fails on a new one, and on a listed one that
is gone, so the list only gets shorter.
"""
import re
import sys
from pathlib import Path

LAYERS = {
    "base": ("base",),
    "board": ("startup", "driver"),
    "core": ("input", "mapping", "haptics", "lighting"),
    "services": ("storage", "usb"),
    "app": ("profile", "display", "system", "protocol"),
}
LAYER = {directory: layer for layer, directories in LAYERS.items() for directory in directories}
# The chip's and the libraries' headers, by the prefix of their names.
HARDWARE = ("stm32f10x", "mh2113.h", "core_cm3", "easyflash", "ef_")


def allowed(source, target):
    if source == target or target == "base":
        return True
    layer = LAYER[source]
    if layer == "app":
        return True
    if layer in ("core", "base"):
        return False
    return target == "hardware" or LAYER.get(target) == "board"


def includes(root):
    for directory in LAYER:
        for path in sorted((root / directory).glob("*.[ch]")):
            for name in re.findall(r'^#include\s+[<"]([^>"]+)[>"]', path.read_text("utf-8"), re.M):
                if name.startswith(HARDWARE):
                    yield path, name, "hardware"
                elif "/" in name and name.split("/")[0] in LAYER:
                    yield path, name, name.split("/")[0]


def main():
    root = Path(__file__).resolve().parent.parent
    listed = set((root / "tools" / "layers.allow").read_text("utf-8").split("\n")) - {""}
    found = {f"{path.relative_to(root).as_posix()} {name}"
             for path, name, target in includes(root) if not allowed(path.parent.name, target)}
    for line in sorted(found - listed):
        print(f"layers: {line.replace(' ', ' includes ')}, against the layering", file=sys.stderr)
    for line in sorted(listed - found):
        print(f"layers: '{line}' is fixed; remove it from tools/layers.allow", file=sys.stderr)
    print(f"layers: {len(found)} includes against the layering")
    return 1 if found != listed else 0


if __name__ == "__main__":
    sys.exit(main())
