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


def report_weights():
    # 10,000 selector iterations. Of 2,300 EF continuations, 1,500 send data.
    # 2,000 start a report, the remaining 5,700 consider a pending EE update.
    # The first report uses EF in 600 of 1,000 cases with an EF available.
    sending, resend, first, pending = 2300, 1500, 2000, 1100
    available, ef = 1000, 600
    return [
        sending,
        first,
        10000 - sending - first,
        first,
        available,
        ef,
        first - ef,
        first,
        pending,
        pending,
        sending,
        resend,
        resend,
    ]


def link_weights():
    # Unit ID test, continuation of ID test, known unit, paired, pairing.
    return [10000, 9000, 3000, 2400, 7600]


def output_weights():
    # Command family weights. Multiple edges on a straight path share a count.
    zero, sync, other = 300, 3400, 200
    mode, version, passthrough = 5, 16, 99
    return [
        10000,
        zero,
        zero,
        zero,
        zero,
        sync,
        other,
        mode,
        mode,
        version,
        passthrough,
        version,
        passthrough,
        passthrough,
        other,
        other,
        other,
        other,
        zero + sync + other,
    ]


def crc_weights():
    # 100 calls, 800 complete pages. 80 calls also unpack 40 tail bytes.
    pages, tail_calls = 800, 80
    return [
        98,
        2,
        pages * 256,
        pages,
        pages,
        pages,
        100,
        tail_calls,
        tail_calls * 40,
        tail_calls,
        tail_calls,
        100,
    ]


def cycle_weights():
    # GCC non-tree arcs in .gcno order. Includes the ten-iteration channel
    # loop. These counts control layout only, they are not device statistics.
    return [
        500,
        500,
        500,
        500,
        500,
        378,
        102,
        102,
        27,
        27,
        27,
        132,
        36,
        36,
        2,
        2,
        1,
        1,
        61,
        14,
        56,
        13,
        13,
        1,
        22,
        22,
        17,
        132,
        93,
        3,
        3,
        34,
        3,
        3,
        93,
        114,
        254,
        78,
        78,
        57,
        28,
        28,
        28,
        48,
        77,
        60,
        53,
        34,
        65,
        65,
        65,
        88,
        315,
        12,
        8,
        12,
        4,
        3,
        2,
        1,
        1,
        41,
        64,
        30,
        186,
        321,
        321,
        196,
        304,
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
    "run_cycle": ("3dd8238d7351580e7e62", cycle_weights),
    "check_image_crc": ("10df0e08f699513b2057", crc_weights),
    "select_report": ("bb4a053adc90fd22d706", report_weights),
    "init_link": ("ebb4a6571bc18d2ecc54", link_weights),
    "handle_output": ("447486342c3af4b2cfbf", output_weights),
}

PROFILE_UNITS = {
    "update": {"update_request"},
    "cycle": {"run_cycle"},
    "checksum": {"check_image_crc"},
    "routes": {"select_report", "init_link", "handle_output"},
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
