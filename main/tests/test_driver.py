"""Exercise clock division, ADC channel selection and the physical mode switch."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

RCC = 0x40021000
CFGR = RCC + 4
ADC_DIV = (2, 4, 6, 8, 16, 32, 36, 48, 64, 72, 96, 120, 144, 168, 192, 216)


def check_clocks(fw):
    fw.cpu.mem_map(RCC, 4096)
    count = 0
    # HSI, HSE, PLL x9 from HSE, PLL x18 from HSE, HSE/2 and HSI/2.
    sources = ((0, 8), (4, 8), (0x1d0008, 72), (0x10050008, 144),
               (0x10070008, 72), (0x10040008, 72))
    for (cfg, mhz), div, bus, adc in itertools.product(sources, (0, 8, 12, 15), range(8), range(16)):
        cfg |= div << 4 | bus << 8 | (7 - bus) << 11
        cfg |= (adc & 3) << 14 | (adc >> 2) << 29
        fw.cpu.mem_write(CFGR, struct.pack("<I", cfg))
        fw.call(0x08010d10, BUFFER)
        clock = mhz * 1_000_000
        hclk = clock // {0: 1, 8: 2, 12: 64, 15: 512}[div]
        pclk1 = hclk >> max(0, bus - 3)
        pclk2 = hclk >> max(0, 4 - bus)
        expected = (clock, hclk, pclk1, pclk2, pclk2 // ADC_DIV[adc])
        assert struct.unpack("<5I", fw.cpu.mem_read(BUFFER, 20)) == expected
        assert struct.unpack("<I", fw.cpu.mem_read(CFGR, 4)) == (cfg,)
        count += 1
    print(f"{count:,} clock tree cases passed")


def check_inputs(fw):
    # Each scan reads PA4 three times. Give these slots distinct readings.
    samples = [scan * 10 + slot * 100 for scan in range(8) for slot in range(8)]
    for raw in (samples, [0] * 64, [4095] * 64):
        fw.cpu.mem_write(0x200044a0, struct.pack("<64H", *raw))
        fw.cpu.mem_write(BUFFER, b"\xff" * 16)
        fw.call(0x08012248, BUFFER)
        axes = [sum(raw[i::8]) for i in (1, 3, 2, 0, 5, 7)]
        assert fw.cpu.mem_read(BUFFER, 16) == struct.pack("<6H", *axes) + b"\xff" * 4

    # Active-low inputs, tested in priority order PB14, PB13 and PA10.
    fw.cpu.mem_map(0x40010000, 4096)
    for values in range(8):
        pa = ((values >> 2) & 1) << 10
        pb = ((values >> 1) & 1) << 13 | (values & 1) << 14
        fw.cpu.mem_write(0x40010808, struct.pack("<I", pa))
        fw.cpu.mem_write(0x40010c08, struct.pack("<I", pb))
        expected = next((i + 1 for i in range(3) if not values & (1 << i)), 0)
        assert fw.call(0x080122bc) == expected
    print("ADC scan order, full-scale sums and switch priority passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    fw = Firmware(Path(sys.argv[1]).read_bytes())
    check_clocks(fw)
    check_inputs(fw)
