"""Check EE/EF arbitration against a model for all 32 flag combinations."""

from itertools import product
from random import Random

from match import ELF
from tc32 import RAM, Routine, images, symbol_addresses

SYMBOL = symbol_addresses(ELF.read_bytes())
FLAGS = ("ef_in_flight", "rf_tx_staged", "ef_cache_pending", "ee_cache_pending", "last_ef")


def offset(name):
    addr = SYMBOL[name] - RAM
    assert 0 <= addr < 0x3FC0
    return addr


def expected(ram, flags):
    in_flight, staged, ef, ee, last_ef = flags
    result = ram.copy()
    # An in-flight EF can only be refreshed by another EF. Otherwise alternate
    # when possible, and allow a pending EE to refresh an already staged frame.
    send_ef = ef and (in_flight or (not staged and not last_ef))
    send_ee = not in_flight and not send_ef and (not staged or ee)
    body = offset("tx") + 6
    if send_ef:
        src = offset("last_ef_report")
        result[body:body + 32] = ram[src:src + 32]
        result[offset("ef_cache_pending")] = 0
        result[offset("ef_in_flight")] = 1
    if send_ee:
        src = offset("ee_cache")
        result[body:body + 32] = ram[src:src + 32]
        result[body + 4] = ram[offset("ee_group_mask")] | 1
        result[offset("ee_cache_pending")] = 0
    if not in_flight:
        result[offset("rf_tx_staged")] = 1
    return result


def check():
    stock, linked = (Routine(rom, SYMBOL["select_report"]) for rom in images())
    rng = Random(1048)
    visited = set()
    count = 0
    for flags in product((0, 1), repeat=len(FLAGS)):
        for groups in range(0, 32, 2):
            ram = bytearray(rng.randbytes(0x4000))
            for name, value in zip(FLAGS, flags):
                ram[offset(name)] = value
            ram[offset("ee_group_mask")] = groups
            want = expected(ram, flags)
            writes, state = stock.call(bytes(ram))
            assert state == want[:len(state)], ("selector model", flags, groups)
            assert linked.call(bytes(ram)) == (writes, state), ("selector trace", flags, groups)
            visited.update(linked.visited)
            count += 1
    print(f"selector: {count} EE/EF decisions, group masks, RAM and ordered writes matched, "
          f"{len(visited)}/{len(linked.ops)} translated instructions visited")


if __name__ == "__main__":
    check()
