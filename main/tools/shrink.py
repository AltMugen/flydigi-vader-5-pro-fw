"""Rewrite tools/layers.allow after includes were fixed. It refuses to add an entry."""
import sys
from pathlib import Path

import layers

root = Path(__file__).resolve().parent.parent
path = root / "tools" / "layers.allow"
listed = set(path.read_text("utf-8").split("\n")) - {""}
found = {f"{p.relative_to(root).as_posix()} {name}"
         for p, name, target in layers.includes(root) if not layers.allowed(p.parent.name, target)}
if found - listed:
    sys.exit("new includes against the layering:\n" + "\n".join(sorted(found - listed)))
path.write_bytes(("\n".join(sorted(found)) + "\n").encode())
print(f"{len(listed)} -> {len(found)}")
