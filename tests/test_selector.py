"""Compare the controller report selector across all 32 flag combinations."""

import itertools
import random

from tc32 import Routine, images

SELECT_REPORT = 0x6B8


def check():
    orig, new = (Routine(rom, SELECT_REPORT) for rom in images())
    rng = random.Random(1048)
    visits = [set(), set()]
    count = 0
    for flags in itertools.product((0, 1), repeat=5):
        for trial in range(8):
            ram = bytearray(rng.randbytes(16384))
            for addr, value in zip((0x31EB, 0x31EC, 0x3482, 0x3483, 0x2C24), flags):
                ram[addr] = value
            ram[0x3481] = 2 * trial
            before = orig.call(bytes(ram))
            after = new.call(bytes(ram))
            if before != after:
                raise ValueError(("different stores or RAM", flags, trial))
            for v, c in zip(visits, (orig, new)):
                v.update(c.visited)
            count += 1
    print(
        "selector:",
        count,
        "calls, 32 flag combinations x 8 payloads, identical ordered non-stack writes and final RAM",
    )
    for vk, m in zip(visits, (orig, new)):
        print("visited", len(vk), "of", len(m.ops), "translated instructions")
        if set(m.ops) != vk:
            print("unvisited", len(set(m.ops) - vk), "instructions")


if __name__ == "__main__":
    check()
