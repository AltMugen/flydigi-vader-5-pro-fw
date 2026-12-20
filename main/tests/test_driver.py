"""Exercise clocks, inputs, PWM, timers and exception handling on Cortex-M3."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

RCC = 0x40021000
CFGR = RCC + 4
ADC_DIV = (2, 4, 6, 8, 16, 32, 36, 48, 64, 72, 96, 120, 144, 168, 192, 216)


def check_pll(fw):
    fw.cpu.mem_map(0x40016000, 0x1000)
    fw.cpu.mem_map(RCC, 0x2000)
    fw.cpu.mem_map(0x42420000, 0x1000)
    fw.cpu.mem_map(0x1fffd000, 0x3000)

    def word(address):
        return struct.unpack("<I", fw.cpu.mem_read(address, 4))[0]

    def write(address, value):
        fw.cpu.mem_write(address, struct.pack("<I", value))

    calls, polls = [], []

    def pll(first, second, third, fourth):
        assert word(RCC + 0xf0) == 1
        assert word(0x40016c18) == 0x200183ff
        assert word(0x4002228c) == 0xa5a5a5a5
        args = (first, second, third, fourth)
        calls.append(args[:3] if revision == 0x1c else args)
        if revision != 0x1c:
            write(CFGR, word(CFGR) | first)

    def ready(flag):
        polls.append(flag)
        return len(polls) % 2 == 0

    # The ROM routine sets the multiplier on the earlier revisions.
    write(0x1fffd00c, 0x1fffe001)
    fw.stub(0x1fffe000, pll, 4)
    fw.stub(sym("RCC_GetFlagStatus"), ready, 1)
    for revision in (0x1a, 0x1b, 0x1c):
        fw.cpu.mem_write(0x1ffff7eb, bytes([revision]))
        write(CFGR, 0)
        write(0x40016c18, 0x11223344)
        fw.call(sym("ram_configure_clocks"))
        assert calls == [(1, 0, 1) if revision == 0x1c else (0x10040000, 1, 0, 1)]
        assert polls == [49, 49, 57, 57, 97, 97, 33, 33]
        assert word(CFGR) == 0x10050402
        assert word(0x40022000) & 0x17 == 0x12
        assert word(0x40016c18) == 0x11223344
        assert word(0x4002228c) == 0x5a5a5a5a
        assert word(RCC + 0xf0) == 0
        calls.clear()
        polls.clear()
    print("Clock startup from SRAM, three chip revisions and oscillator waits passed")


def check_clock_registers(fw):
    fw.cpu.mem_map(RCC, 4096)
    fw.cpu.mem_map(0x42420000, 4096)

    def read(address):
        return int.from_bytes(fw.cpu.mem_read(address, 4), "little")

    def write(address, value):
        fw.cpu.mem_write(address, struct.pack("<I", value))

    # HSI, PLL and LSI use bit-band aliases. Unicorn records the writes
    # at those addresses without reflecting them back into CR and CSR.
    for entry, offset in ((sym("RCC_HSICmd"), 0), (sym("RCC_PLLCmd"), 0x60), (sym("RCC_LSICmd"), 0x480)):
        for state in (1, 0):
            fw.call(entry, state)
            assert read(0x42420000 + offset) == state

    for entry, offset in ((sym("RCC_AHBPeriphClockCmd"), 20), (sym("RCC_APB2PeriphClockCmd"), 24),
                          (sym("RCC_APB1PeriphClockCmd"), 28), (sym("RCC_APB2PeriphResetCmd"), 12)):
        address = RCC + offset
        write(address, 0xaa55)
        fw.call(entry, 0x0f0f, 1)
        assert read(address) == 0xaf5f
        fw.call(entry, 0x0f0f, 0)
        assert read(address) == 0xa050

    for entry, mask in ((sym("RCC_USBCLKConfig"), 0x80c00000), (sym("RCC_ADCCLKConfig"), 0x6000c000)):
        for before in (0, 0xffffffff):
            for divider in (0, mask, mask & 0xa0408000):
                write(CFGR, before)
                fw.call(entry, divider)
                assert read(CFGR) == (before & ~mask) | divider
    print("Clock enables, peripheral resets and extended USB/ADC dividers passed")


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
        fw.call(sym("RCC_GetClocksFreq"), BUFFER)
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
        fw.cpu.mem_write(sym("samples"), struct.pack("<64H", *raw))
        fw.cpu.mem_write(BUFFER, b"\xff" * 16)
        fw.call(sym("read_axes"), BUFFER)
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
        assert fw.call(sym("read_mode_switch")) == expected
    print("ADC scan order, full-scale sums and switch priority passed")


def check_pwm(fw):
    tim1, tim4 = 0x40012c00, 0x40000800
    fw.cpu.mem_map(0x40012000, 4096)
    fw.cpu.mem_map(0x40000000, 8192)
    for ch, timer, offset in ((0, tim4, 60), (1, tim4, 52), (2, tim1, 52), (3, tim1, 60)):
        for period in (1, 40000, 65535):
            fw.cpu.mem_write(timer + 44, struct.pack("<H", period))
            for duty in (0, 1, 127, 254, 255, 256, 65535):
                fw.call(sym("pwm_start"), ch, duty)
                level = min(255, duty)
                if ch == 2:
                    level = 255 - level
                assert fw.cpu.mem_read(timer + offset, 2) == struct.pack("<H", level * period // 255)
            fw.call(sym("pwm_stop"), ch)
            off = (period + 1) & 65535 if ch == 2 else 0
            assert fw.cpu.mem_read(timer + offset, 2) == struct.pack("<H", off)
    print("PWM polarity, clipping and disabled outputs passed")


def check_timers(fw):
    called = []
    for offset, number in ((0, 2), (4, 3), (12, 5), (16, 6), (20, 7)):
        timer = 0x40000000 + (offset << 8)
        entry = sym(f"TIM{number}_IRQHandler")
        callback = 0x08000500 + offset
        fw.stub(callback, lambda timer=timer: called.append(timer), 0)
        for period in (0, 1, 2, 1000, 65535, 65536):
            result = fw.call(sym("timer_enable"), timer, period, callback | 1)
            assert result == (0 if 2 <= period <= 65535 else 0xffffffff)
        assert fw.call(sym("timer_enable"), timer, 1000, 0) == 0xffffffff
        assert fw.cpu.mem_read(timer + 44, 2) == b"\xfe\xff"
        fw.cpu.mem_write(timer + 16, b"\x00\x00")
        fw.call(entry)
        assert not called
        fw.cpu.mem_write(timer + 16, b"\x01\x00")
        fw.call(entry)
        assert called.pop() == timer and not called
        assert not fw.cpu.mem_read(timer + 16, 1)[0] & 1
    print("Timer periods, callback selection and pending flags passed")


def check_fault(fw):
    from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_MSP, UC_ARM_REG_PSP, UC_ARM_REG_PC

    for use_psp in (0, 1):
        cpu = fw.cpu
        frames = [bytes(range(32)), bytes(range(32, 64))]
        for i, sp in enumerate((UC_ARM_REG_MSP, UC_ARM_REG_PSP)):
            base = 0x20010000 + i * 256
            cpu.mem_write(base, frames[i])
            cpu.reg_write(sp, base)
        cpu.reg_write(UC_ARM_REG_LR, 0xfffffff9 | (use_psp << 2))
        cpu.emu_start(sym("HardFault_Handler") | 1, 0, count=100)
        # The handler ends in a branch to itself.
        assert cpu.mem_read(cpu.reg_read(UC_ARM_REG_PC), 2) == b"\xfe\xe7"
        for i, name in enumerate(("r0", "r1", "r2", "r3", "r12", "lr", "pc", "psr")):
            assert cpu.mem_read(sym(name), 4) == frames[use_psp][4*i:4*i+4]
    print("Both HardFault stack selections and all saved registers passed")


def check_imu(fw):
    cpu = fw.cpu
    cpu.mem_map(0x40011000, 4096)
    cs = 0x4001100c
    cpu.mem_write(cs, struct.pack("<I", 1 << 13))
    writes, reads, delays = [], [], []

    def selected():
        return not (cpu.mem_read(cs + 1, 1)[0] & 0x20)

    def command(ptr, length):
        assert selected() and length == 1
        writes.append(cpu.mem_read(ptr, 1)[0])
        cpu.mem_write(ptr, b"\xff")

    def read(ptr, size, dest, n):
        assert selected() and size == 1
        reg = cpu.mem_read(ptr, 1)[0]
        if reg == 0x8b:
            assert n == len(frame) == 13
            cpu.mem_write(dest, frame)
            return
        assert n == 1
        reads.append(reg)
        value = {0x81: sensor_id, 0xfd: power, 0x86: 0xff, 0x85: 0x40, 0xb0: 7}[reg]
        cpu.mem_write(dest, bytes([value]))

    fw.stub(sym("delay_ms"), delays.append, 1)
    fw.stub(sym("spi_command"), command, 2)
    fw.stub(sym("spi_read_register"), read, 4)
    for sensor_id, power in ((0, 0), (0x6a, 1), (0x6a, 0)):
        writes.clear()
        reads.clear()
        delays.clear()
        assert fw.call(sym("imu_configure")) == (sensor_id == 0x6a and not power)
        assert not selected()
        if sensor_id != 0x6a:
            assert reads == [0x81]
        elif power:
            assert reads == [0x81, 0xfd]
        else:
            assert reads == [0x81, 0xfd, 0x86, 0x85, 0xb0]
            assert bytes(writes) == bytes.fromhex(
                "7f00 4a66 7f83 6f04 7f00 4a00 7f00 7f00 7d00 7f00 7d06 "
                "408a 4101 42ca 4302 0550 0805 06df 0550 7f8c 3004 7f00"
            )
            assert delays == [1] * 6 + [10, 20, 200, 1, 10, 1, 1]
    print("IMU identity, power check, register sequence and delays passed")

    def sample(status, axes):
        nonlocal frame
        frame = struct.pack(">B6h", status, *axes)
        fw.call(sym("imu_read"), BUFFER, BUFFER + 6)
        assert not selected()
        return struct.unpack("<6h", cpu.mem_read(BUFFER, 12))

    frame = b""
    axes = (-12001, 12001, 13, 4803, -4803, -101)
    held = (-6000, 6000, 6, 1200, -1200, -25)
    assert sample(0, axes) == (0,) * 6
    assert sample(3, axes) == held
    assert sample(3, (1, -2, 0, -4, 0, 0)) == held
    assert sample(3, (2, -2, 0, 0, 0, 0)) == held
    for status in (0, 1, 2, 0):
        assert sample(status, axes) == held
    for speed in (900, 600, 300, 0, 0):
        assert sample(0, axes) == held[:3] + (speed, -speed, 0)
    assert sample(0x83, axes) == held
    assert sample(0, axes) == held
    print("IMU scaling, spike rejection, hold, gyro decay and recovery passed")


def check_motors(fw):
    calls = []
    fw.stub(sym("pwm_start"), lambda ch, duty: calls.append((ch, duty)), 2)
    fw.stub(sym("pwm_stop"), lambda ch: calls.append((ch, None)), 1)

    fw.call(sym("drive_grips"), 0, 100)
    assert calls == [(2, 0), (3, 100)]
    calls.clear()
    for channel, duty in ((0, 0), (1, 100), (2, 0), (255, 255)):
        fw.call(sym("drive_trigger"), channel, duty)
        assert calls == ([(channel, duty or None)] if channel < 2 else [])
        calls.clear()

    def amplitude(sample):
        return min(255, 2 * abs(sample - 128))

    for left in range(256):
        right = 255 - left
        for sample in (0, 128, right):
            fw.call(sym("trigger_sample"), left, sample)
            assert calls == [(0, amplitude(left) or None), (1, amplitude(sample) or None)]
            calls.clear()
    fw.call(sym("motor_stats"), BUFFER)
    assert struct.unpack("<6I", fw.cpu.mem_read(BUFFER, 24)) == (768, 768, 0, 0, 0, 0)
    fw.call(sym("motor_stats"), BUFFER)
    assert fw.cpu.mem_read(BUFFER, 24) == bytes(24)
    print("Trigger amplitudes, neutral stops and reset-on-read counters passed")


def check_monitor(fw):
    for mode in range(4):
        fw.call(sym("monitor_mode"), mode)
        for channel in range(4):
            fw.call(sym("monitor_sent"), channel)
            fw.call(sym("monitor_received"), channel)
            for error in range(7):
                fw.call(sym("monitor_error"), channel, error)
        addr = fw.call(sym("monitor_report"))
        expected = (1, 1, 4) if mode else (0, 0, 0)
        for i in range(3):
            assert struct.unpack("<3I", fw.cpu.mem_read(addr + i * field("ChannelReport"), 12)) == expected
        assert fw.cpu.mem_read(addr + field("MonitorReport.flags"), 1)[0] == (0, 1, 3, 3)[mode]

    start = 0xffffff00
    fw.call(sym("monitor_mode"), 1)
    fw.call(sym("monitor_update"), start)
    totals = [
        (10, 4, 1, 10, 4, 1, 7500, 10, 10),
        (12, 8, 2, 2, 4, 1, 7500, 10, 6),
        (12, 8, 2, 0, 0, 0, 7500, 10, 4),
    ]
    for second, expected in enumerate(totals, 1):
        for _ in range(expected[3]):
            fw.call(sym("monitor_sent"), 1)
        for _ in range(expected[4]):
            fw.call(sym("monitor_received"), 1)
        for _ in range(expected[5]):
            fw.call(sym("monitor_error"), 1, 1)
        now = (start + second * 1000) & 0xffffffff
        fw.call(sym("monitor_update"), now - 1)
        addr = fw.call(sym("monitor_report"))
        assert struct.unpack("<I", fw.cpu.mem_read(addr + field("MonitorReport.seconds"), 4))[0] == second - 1
        fw.call(sym("monitor_update"), now)
        addr = fw.call(sym("monitor_report"))
        assert struct.unpack("<3I6H", fw.cpu.mem_read(addr + field("MonitorReport.channels[1]"), field("ChannelReport"))) == expected
        assert struct.unpack("<I", fw.cpu.mem_read(addr + field("MonitorReport.seconds"), 4))[0] == second
        assert fw.cpu.mem_read(addr + field("MonitorReport.channels[2]"), field("ChannelReport")) == bytes(field("ChannelReport"))
    print("Link monitor modes, errors, rates, peaks and timer wrap passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    fw = Firmware(elf)
    check_pll(Firmware(elf))
    check_clock_registers(Firmware(elf))
    check_clocks(fw)
    check_inputs(fw)
    check_pwm(fw)
    check_timers(fw)
    check_fault(fw)
    check_imu(fw)
    check_motors(Firmware(elf))
    check_monitor(fw)
