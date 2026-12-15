"""EE/EF arbitration, refresh decisions and desktop group masks."""

from itertools import product
from random import Random

from tc32 import RAM, Routine, firmware, initial_ram, offset, region, symbols


def check():
    selector = Routine(firmware(), symbols["select_report"])
    stage = Routine(firmware(), symbols["stage_ee"])
    rng = Random(1048)
    count = 0
    for staged, ef, ee, last_ef in product((None, "ee", "ef"), (0, 1), (0, 1), (0, 1)):
        pending = {"ee": ee, "ef": ef}
        if staged:
            choice = staged if pending[staged] else None
        else:
            choice = "ef" if ef and not last_ef else "ee"
        for groups in range(0, 32, 2):
            ram = initial_ram()
            ram[0x600:0x620] = rng.randbytes(32)
            ram[0x604] = groups
            _, state = stage.call(bytes(ram), RAM + 0x600)
            assert state[offset("ee_cache") + 4] == groups | 1
            ram[:len(state)] = state
            for stream, ready in pending.items():
                ram[offset(stream + "_cache") + 32] = ready
            ram[region("tx", 40)] = rng.randbytes(40)
            ram[offset("tx") + 8] = 0xEF if staged == "ef" else 0xEE
            _, state = selector.call(bytes(ram), symbols["tx"] if staged else 0, last_ef)
            assert selector.result == (symbols[choice + "_cache"] if choice else 0)
            assert state == ram[:len(state)]
            count += 1
    print(f"selector: {count} EE/EF choices, refresh decisions and desktop masks passed")


if __name__ == "__main__":
    check()
