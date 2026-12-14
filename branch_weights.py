"""Branch weights for TC32 GCC 4.5.1. These are layout hints, not measurements.

GCC 4.5 lacks per-branch numeric weights in C. Ask the compiler for its graph
(.gcno), verify the edges, and write ordinary arc counts (.gcda) for a second
compilation. There is no firmware input or processing of emitted instructions.
The relative frequencies affect block placement and the register allocator.
"""

import hashlib
import struct
import sys
from pathlib import Path

# Keep the compiler's profile reader enabled without turning on the extra
# unrolling, speculative inlining, cloning and vectorization passes.
PROFILE_FLAGS = [
    "-fprofile-use",
    "-fno-peel-loops",
    "-fno-unroll-loops",
    "-fno-tracer",
    "-fno-vpt",
    "-fno-ipa-cp-clone",
    "-fno-profile-values",
    "-fno-inline-functions",
    "-fno-unswitch-loops",
    "-fno-predictive-commoning",
    "-fno-gcse-after-reload",
    "-fno-tree-vectorize",
]


def update_weights():
    # GCC non-tree arcs for begin, finish, block processing and error exits.
    # Keep both size checks on their original paths through the shared exits.
    return [
        200,
        42,
        27,
        27,
        27,
        13,
        3,
        8,
        10,
        3,
        7,
        3,
        2,
        5,
        2,
        5,
        5,
        114,
        38,
        83,
        29,
        29,
        920,
        962,
        8,
        445,
        14,
        15,
        934,
        16,
        400,
        98,
        98,
        1854,
        1918,
        112,
    ]


# Fingerprints cover (source block, destination block, arc flags) in order.
# No source locations, machine code or firmware offsets are encoded here.
WEIGHTS = {
    "update_request": ("ceefad5003063fe8ee78", update_weights),
}

PROFILE_UNITS = {
    "update": {"update_request"},
}


def graphs(data):
    if data[:8] != b"oncg*504":
        raise ValueError("expected little-endian GCC 4.5 coverage notes")
    pos = 12
    current = None
    while pos + 8 <= len(data):
        tag, words = struct.unpack_from("<II", data, pos)
        pos += 8
        payload = struct.unpack_from(f"<{words}I", data, pos)
        if tag == 0x01000000:  # GCOV_TAG_FUNCTION
            if current is not None:
                yield current
            ident, checksum, length = payload[:3]
            name = data[pos + 12 : pos + 12 + 4 * length].rstrip(b"\0").decode("ascii")
            edges = []
            current = name, ident, checksum, edges
        elif tag == 0x01430000:  # GCOV_TAG_ARCS
            if current is None or words % 2 != 1:
                raise ValueError("invalid GCC arc record")
            edges.extend(
                (payload[0], dest, flags) for dest, flags in zip(payload[1::2], payload[2::2])
            )
        pos += 4 * words
    if current is not None:
        yield current


def record(tag, *words):
    return struct.pack(f"<{len(words) + 2}I", tag, len(words), *words)


def make_profile(notes, expected):
    data = bytearray(b"adcg*504" + bytes(4))
    all_counts = []
    seen = set()
    for name, ident, checksum, edges in graphs(notes):
        if name not in expected or name in seen:
            raise ValueError(("unexpected profile function", name))
        seen.add(name)
        signature, weights = WEIGHTS[name]
        counts = weights()
        # Arcs on the compiler's spanning tree have inferred counts.
        slots = sum(1 for _, _, flags in edges if not (flags & 1))
        if (
            hashlib.sha256(repr(edges).encode("ascii")).hexdigest()[:20] != signature
            or len(counts) != slots
        ):
            raise ValueError(("review branch weights after control-flow change", name))
        data.extend(record(0x01000000, ident, checksum))
        data.extend(record(0x01A10000, *(word for n in counts for word in (n, 0))))
        all_counts.extend(counts)
    if seen != expected:
        raise ValueError(("missing profile functions", expected - seen))
    peak = max(all_counts)
    data.extend(record(0xA3000000, 0, len(all_counts), 1, sum(all_counts), 0, peak, 0, peak, 0))
    return bytes(data)


if __name__ == "__main__":
    if sys.argv[1:] == ["--flags"]:
        print(*PROFILE_FLAGS)
    else:
        notes = Path(sys.argv[1])
        profile = make_profile(notes.read_bytes(), PROFILE_UNITS[notes.stem])
        notes.with_suffix(".gcda").write_bytes(profile)
