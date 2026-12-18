"""Exercise the system state selector and the 1 kHz software timebase."""
import itertools
import struct
import sys
from pathlib import Path

from unicorn.arm_const import UC_ARM_REG_PC

from test_command import Firmware

BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_ALT, COMPANION, RAW = range(1, 10)
TIMEBASE = 0x20004478


def check_entry(fw):
    reset, = struct.unpack("<I", fw.cpu.mem_read(0x08005004, 4))
    assert reset == 0x08010001
    fw.cpu.emu_start(0x080051e1, reset & ~1, count=1)
    assert fw.cpu.reg_read(UC_ARM_REG_PC) == reset & ~1
    print("Alternate boot entry reached Reset_Handler")


def check_states(fw):
    # Each row gives the result of transport 0 and 1, respectively.
    running = [(RUN, RUN_ALT), (RUN, COMPANION), (RUN, RUN_ALT), (RUN, COMPANION),
               (COMPANION, COMPANION), (RAW, RAW)]
    cases = 0
    for stage, power, mode, transport in itertools.product(range(4), range(4), range(8), range(4)):
        if max(stage, power, transport) > 2 or mode not in range(1, 7):
            expected = BOOT
        elif power == 1:
            expected = [SLEEP, SEQUENCE, FACTORY][stage]
        elif transport == 2:
            expected = BOOT
        elif stage:
            expected = SEQUENCE if stage == 1 else FACTORY
        elif power == 2:
            expected = READY
        else:
            expected = running[mode - 1][transport]
        assert fw.call(0x08012070, stage, power, mode, transport) == expected
        cases += 1
    for old, new in itertools.product(range(11), repeat=2):
        valid = new >= RUN and new <= RAW and old != new
        assert fw.call(0x080120e0, old, new) == (valid and (old == SLEEP or RUN <= old <= RAW))
        cases += 1
    print(f"{cases:,} state and resume cases passed")


def check_timer(fw):
    fw.cpu.mem_write(TIMEBASE, struct.pack("<H", 65530))
    for tick in range(1, 2002):
        fw.cpu.mem_write(TIMEBASE + 2, bytes(4))
        fw.call(0x08012170)
        elapsed, *flags = struct.unpack("<H4B", fw.cpu.mem_read(TIMEBASE, 6))
        assert elapsed == min(65535, 65530 + tick)
        assert flags == [tick % period == 0 for period in (5, 10, 500, 1000)]
    print("Timer saturation and rollover passed")


def check_modes(fw):
    for raw in range(256):
        expected = {3: 1, 4: 2}.get(raw, raw) if 1 <= raw <= 6 else 1
        assert fw.call(0x08023db8, raw) == expected
        for old in range(7):
            change = fw.call(0x08023dd0, old, raw)
            result = (expected, 1 if old == expected else 2) if 1 <= raw <= 6 else (0, 0)
            assert (change & 255, change >> 8 & 255) == result
    print("Mode normalization and all 1,792 change decisions passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_entry(firmware)
    check_states(firmware)
    check_timer(firmware)
    check_modes(firmware)
