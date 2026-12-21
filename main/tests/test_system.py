"""Exercise reset, the system state selector and the 1 kHz software timebase."""
import itertools
import struct
import sys
from pathlib import Path

from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_SP

from elf import SRAM, field, status, sym
from test_command import BUFFER, PACKET, Firmware

BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_WIRELESS, COMPANION, RAW = range(1, 10)
TIMEBASE_ELAPSED = sym("timebase") + field("Timebase.elapsed")
TIMEBASE_DUE = sym("timebase") + field("Timebase.due")  # one byte per TimebaseFlag
SAVE_LATER = 1  # SavePolicy


def check_entry(fw, image):
    cpu = fw.cpu
    stack, reset = struct.unpack_from("<II", image)
    assert (stack, reset) == (sym("_estack"), sym("Reset_Handler") | 1)
    cpu.mem_write(0x08005000, image)
    # The boot code sets the stack pointer and then pops two words from it.
    cpu.reg_write(UC_ARM_REG_SP, stack + 8)
    cpu.emu_start(sym("Boot_Entry") | 1, reset & ~1, count=1)
    assert cpu.reg_read(UC_ARM_REG_PC) == reset & ~1

    # Compare reset's copy from the binary against the ELF's SRAM sections.
    copied, cleared = sym("_edata") - SRAM, sym("_ebss") - SRAM
    expected = cpu.mem_read(SRAM, copied)
    cpu.mem_write(SRAM, b"\xa5" * (cleared + 4))
    system_init = sym("SystemInit")
    cpu.emu_start(reset, system_init, count=100000)
    assert cpu.reg_read(UC_ARM_REG_PC) == system_init
    assert cpu.reg_read(UC_ARM_REG_SP) == stack
    assert cpu.mem_read(SRAM, copied) == expected
    # The linker may pad between the two sections; reset leaves the padding alone.
    start = sym("_sbss") - SRAM
    assert 0 <= start - copied < 8
    assert cpu.mem_read(SRAM + start, cleared - start) == bytes(cleared - start)
    assert cpu.mem_read(SRAM + cleared, 4) == b"\xa5" * 4
    print("Boot entry, SRAM code and data copy, and BSS bounds passed")


def check_states(fw):
    # Each row gives the result of transport 0 and 1, respectively.
    running = [(RUN, RUN_WIRELESS), (RUN, COMPANION), (RUN, RUN_WIRELESS), (RUN, COMPANION),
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
        assert fw.call(sym("select_state"), stage, power, mode, transport) == expected
        cases += 1
    for old, new in itertools.product(range(11), repeat=2):
        valid = new >= RUN and new <= RAW and old != new
        assert fw.call(sym("can_resume"), old, new) == (valid and (old == SLEEP or RUN <= old <= RAW))
        cases += 1
    print(f"{cases:,} state and resume cases passed")


def check_timer(fw):
    fw.cpu.mem_write(TIMEBASE_ELAPSED, struct.pack("<H", 65530))
    for tick in range(1, 2002):
        fw.cpu.mem_write(TIMEBASE_DUE, bytes(3))
        fw.call(sym("timebase_tick"))
        elapsed, = struct.unpack("<H", fw.cpu.mem_read(TIMEBASE_ELAPSED, 2))
        flags = list(fw.cpu.mem_read(TIMEBASE_DUE, 3))
        assert elapsed == min(65535, 65530 + tick)
        assert flags == [tick % period == 0 for period in (5, 10, 1000)]

    # Taking empties what was taken and nothing else.
    assert fw.call(sym("timebase_take_elapsed")) == 65535
    assert fw.call(sym("timebase_take_elapsed")) == 0
    for flag in range(3):
        fw.cpu.mem_write(TIMEBASE_DUE, bytes([1] * 3))
        assert fw.call(sym("timebase_take"), flag) == 1
        assert fw.call(sym("timebase_take"), flag) == 0
        assert list(fw.cpu.mem_read(TIMEBASE_DUE, 3)) == [other != flag for other in range(3)]
    print("Timer saturation, rollover and taking passed")


def check_sleep_timers(fw):
    # A dropped link starts a 500-tick countdown in two operating modes.
    timer = BUFFER
    fw.cpu.mem_write(timer, b"\xff" * 4)
    for mode, transport, old, new in itertools.product(range(7), range(3), range(3), range(4)):
        fw.call(sym("disconnect_init"), timer)
        fw.call(sym("disconnect_update"), timer, mode, transport, old, new)
        monitored = mode == 5 or (mode == 2 and transport == 1)
        lost = old == 1 and new not in (1, 2)
        ticks = 500 if monitored and lost else 0
        assert fw.cpu.mem_read(timer, 4) == struct.pack("<H", ticks) + b"\xff\xff"

    fw.call(sym("disconnect_update"), timer, 5, 0, 1, 0)
    fw.call(sym("disconnect_cancel"), timer)
    assert fw.call(sym("disconnect_tick"), timer) == 0
    fw.call(sym("disconnect_update"), timer, 2, 1, 1, 0)
    for n in range(1, 502):
        assert fw.call(sym("disconnect_tick"), timer) == (n == 500)

    # Holding the sleep button spans a wrap of the 32-bit tick count.
    button = timer + 4
    start = 0xfffffff0
    deadline = (start + 6000) & 0xffffffff
    fw.call(sym("hold_init"), button)
    assert fw.call(sym("hold_start"), button, start) == 1
    assert fw.call(sym("hold_start"), button, 7) == 0
    assert fw.call(sym("hold_poll"), button, 1, deadline - 1) == 0
    assert fw.call(sym("hold_poll"), button, 1, deadline) == 2
    assert fw.call(sym("hold_poll"), button, 1, deadline + 1) == 0
    assert fw.call(sym("hold_start"), button, 6400) == 1
    assert fw.call(sym("hold_poll"), button, 0, 6401) == 2
    print("Disconnect countdown, button release and sleep timer rollover passed")


def check_modes(fw):
    for raw in range(256):
        expected = {3: 1, 4: 2}.get(raw, raw) if 1 <= raw <= 6 else 1
        assert fw.call(sym("normalize_mode"), raw) == expected
        for old in range(7):
            change = fw.call(sym("resolve_mode"), old, raw)
            result = (expected, 1 if old == expected else 2) if 1 <= raw <= 6 else (0, 0)
            assert (change & 255, change >> 8 & 255) == result
    print("Mode normalization and all 1,792 change decisions passed")


def check_commands(fw):
    actions = []
    hooks = (sym("request_slot"), sym("request_reset"), sym("request_mode"), sym("set_trigger_type"), sym("signal_pairing"), sym("reset_current_pairing"),
             sym("restart_pairing"))
    for pc, n in zip(hooks, (2, 1, 1, 2, 0, 0, 0)):
        fw.stub(pc, lambda *a, pc=pc: actions.append((pc, a)), n)
    traces = []
    fw.stub(sym("trace_log"), lambda: traces.append(1), 0)
    fw.stub(sym("settings"), lambda: BUFFER + 128, 0)
    fw.stub(sym("device_status"), lambda: BUFFER + 256, 0)
    fw.stub(sym("request_edit"), lambda addr: actions.append(('edit', bytes(fw.cpu.mem_read(addr, 3)))), 1)
    fw.stub(sym("update_global"), lambda config, save: actions.append(
        ("global", bytes(fw.cpu.mem_read(config, 80)), save)), 2)
    fw.stub(sym("status_flags"), lambda flags: actions.append((sym("status_flags"), (flags,))), 1)

    def run(cmd, *data):
        actions.clear()
        traces.clear()
        fw.cpu.mem_write(PACKET, bytes(data))
        fw.call(sym("output_command"), cmd, PACKET, len(data))
        return actions[:]

    run(0, 1, 0x12, 0x34)
    run(0, 2, 0xff, 0xff)
    # radio_commands.c has no getter for the version it keeps.
    assert fw.cpu.mem_read(sym("radio") + field("RadioCommands.version"), 2) == b"\x12\x34"
    modes = {raw: raw for raw in range(1, 7)}
    modes.update({17: 1, 19: 5, 33: 1, 34: 3, 49: 2, 50: 4, 51: 5, 52: 6})
    for cmd in (0x31, 0x32, 0x33, 0x34, 0x35, 0x3f):
        assert not run(cmd)
    for raw in range(1, 256):
        expected = [(hooks[2], (modes[raw],))] if raw in modes else []
        assert run(0x31, raw) == expected
    for mode, transport in itertools.product(range(7), range(3)):
        fw.cpu.mem_write(BUFFER + 256, status(mode=mode, transport=transport))
        if mode in (1, 3) or not transport:
            assert run(0x31, 0) == [(hooks[4], ())]
        else:
            assert run(0x31, 0) == [(hooks[5], ()), (hooks[6], ())]
    fw.cpu.mem_write(BUFFER + 256, status())
    for left, right in itertools.product(range(7), repeat=2):
        events = [(hooks[3], (0, left)), (hooks[3], (1, right))]
        assert run(0x35, left, right) == (events if left < 6 and right < 6 else [])
    for value in range(256):
        assert run(0x34, value) == [('edit', bytes((3, 0, min(100, value))))]
    assert run(0x3f, 1) == [(hooks[1], (254,))]
    assert run(0x3f, 2) == [(hooks[1], (255,))]
    for i in range(49):
        assert not run(4, 5)
    assert run(4, 5) == [(sym("status_flags"), (1,))]
    for i in range(50):
        assert not run(4, 5)
    fw.call(sym("set_dry_run"), 1)
    assert fw.call(sym("dry_run")) == 1
    for cmd in (0x31, 0x3f):
        # A dry run only traces the request, and traces a repeated one once.
        assert not run(cmd, 1) and traces
        assert not run(cmd, 1) and not traces
        assert not run(cmd, 2) and traces
    assert not run(0x35, 2, 3)
    # Dry-run applies to mode, reset and trigger commands only.
    assert run(0x32, 2) == [(hooks[0], (0, 2))]
    assert run(0x33, 10) == [("global", bytes(3) + b"\x0a" + bytes(76), SAVE_LATER)]
    assert run(0x34, 29) == [("edit", bytes((3, 0, 29)))]
    print("Trigger types, vibration clamping, link changes and dry-run suppression passed")


def check_services(fw):
    """A request selects its sequence at once. The next pass leaves the old
    stage, then begins the new one with the sequence asked for last."""
    events = []
    for name, nargs in (("sequence_begin", 1), ("sequence_end", 0), ("factory_enter", 0),
                        ("factory_exit", 0), ("power_normal", 0)):
        fw.stub(sym(name), lambda *args, name=name: events.append((name, *args)), nargs)
    request, stage, update = sym("request_service"), sym("startup_stage"), sym("stage_update")
    shown = fw.call(sym("device_status")) + field("DeviceStatus.stage")

    def step():
        events.clear()
        fw.call(update)
        return events[:]

    for value in range(4, 256):
        assert not fw.call(request, value) & 255 and fw.call(stage) == 0
    assert not step()
    # The updates of Main and of the radio chip, the power-off and the wait.
    for value, sequence in enumerate((3, 2, 5, 1)):
        assert fw.call(request, 0) & 255 == 1 and fw.call(request, value) & 255 == 1
        assert fw.call(stage) == 1 and fw.cpu.mem_read(shown, 1) == b"\1"
        assert step() == [("sequence_begin", sequence)]
        # While a sequence runs, another request changes nothing.
        assert fw.call(request, 0) & 255 == 1
        assert not step()
        fw.call(sym("set_startup_stage"), 2)
        assert fw.cpu.mem_read(shown, 1) == b"\2"
        assert step() == [("sequence_end",), ("factory_enter",)]
        fw.call(sym("set_startup_stage"), 0)
        assert step() == [("factory_exit",), ("power_normal",)]
    # Out of the stage and back in before the next pass: nothing happened.
    fw.call(sym("set_startup_stage"), 2)
    fw.call(sym("set_startup_stage"), 0)
    assert not step()
    print("Service requests and the order of a stage change passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    path = Path(sys.argv[1])
    elf = path.read_bytes()
    firmware = Firmware(elf)
    check_entry(firmware, path.with_suffix(".bin").read_bytes())
    check_states(firmware)
    check_timer(firmware)
    check_sleep_timers(firmware)
    check_modes(firmware)
    check_commands(Firmware(elf))
    check_services(Firmware(elf))
