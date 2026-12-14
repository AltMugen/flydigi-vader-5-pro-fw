"""Compare selected TC32 routines with the ELF and a separate Python model.
No device access. The emulator covers the relevant Thumb-equivalent subset only.
"""

import random
from itertools import product

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import ELF, TARGET
from tc32 import Routine, images, symbol_addresses

stock, rebuilt = images()
rng = random.Random(1048)
symbols = symbol_addresses(ELF.read_bytes())
RAM = 0x840000
DEFAULT_SCAN = bytes([28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52])
DEFAULT_HOPS = bytes([5, 28, 56, 40, 8, 32, 75, 12, 36, 68])


def region(name, size):
    start = symbols[name] - RAM
    assert 0 <= start <= 0x4000 - size
    return slice(start, start + size)


scan_order = region("scan_order", len(DEFAULT_SCAN))
hop_channels = region("hop_channels", len(DEFAULT_HOPS))


def pair(addr):
    return Routine(stock, addr), Routine(rebuilt, addr)


def compare(routines, ram, want, arg=0, result=None):
    a, b = routines
    left = a.call(bytes(ram), arg)
    right = b.call(bytes(ram), arg)
    if left != right:
        raise AssertionError(("ordered writes or RAM", hex(a.start), arg))
    if left[1] != want[:0x3FC0]:
        raise AssertionError(("model RAM", hex(a.start), arg))
    if result is not None and (a.result != result or b.result != result):
        raise AssertionError(("return value", hex(a.start), a.result, b.result, result))
    return left[1]


def report_cache():
    routines = pair(symbols["report_changed"])
    length = symbols["last_report_length" if TARGET == "controller" else "last_radio_length"] - RAM
    cache = region("last_radio_report", 32)
    src = 0x1000
    packet = bytes(range(32))
    cases = 0
    for size in range(33):
        # Vary length independently of content. Leave a sentinel after the prefix.
        changes = [None]
        if size:
            changes.append(0)
        if size > 1:
            changes.append(size - 1)
        for previous, change in product((size, (size + 1) % 33), changes):
            ram = bytearray(0x4000)
            ram[src:src + 32] = packet
            ram[length] = previous
            ram[cache] = packet[:size] + bytes([0xCC]) * (32 - size)
            if change is not None:
                ram[cache.start + change] ^= 1
            want = ram[:]
            want[length] = size
            want[cache.start:cache.start + size] = packet[:size]
            for vm in routines:
                vm.c.reg_write(UC_ARM_REG_R1, size)
            compare(routines, ram, want, RAM + src, int(previous != size or change is not None))
            cases += 1
    print(f"{TARGET} report cache: {cases} length, duplicate and payload change cases passed")


def checksums():
    encode, check = pair(0x818), pair(0x858)
    p = 0x1000
    for n in range(256):
        ram = bytearray(rng.randbytes(0x4000))
        ram[p + 4] = n
        want = ram[:]
        want[p + 4 + n] = sum(ram[p + 5 : p + 4 + n]) & 255
        compare(encode, ram, want, 0x840000 + p)
        # The length-0 case writes the checksum on top of the length byte.
        # The verifier skips lengths 0, 1 and 2 entirely.
        for bad in (False, True):
            msg = want[:]
            if bad and n:
                msg[p + 4 + n] ^= 1
            msg[0x2FE8:0x2FEA] = b"\xff\xff" if n % 2 else b"\x14\x00"
            expected = msg[:]
            fail = int(bad and n > 2)
            if fail:
                v = int.from_bytes(msg[0x2FE8:0x2FEA], "little")
                expected[0x2FE8:0x2FEA] = ((v + 1) & 0xFFFF).to_bytes(2, "little")
            compare(check, msg, expected, 0x840000 + p, fail)
    print("frame_sum and verify_frame: 256 lengths and 512 verification cases passed")


def channels():
    ram = bytearray([0xCD]) * 0x4000
    want = ram[:]
    want[scan_order] = DEFAULT_SCAN
    want[hop_channels] = DEFAULT_HOPS
    if TARGET == "controller":
        for name in ("hop_state", "target_channel_index", "hop_holdoff", "rf_hop_phase"):
            want[symbols[name] - RAM] = 0
    else:
        want[symbols["link_code"] - RAM] = 0xAA
        want[symbols["last_request"] - RAM] = 0
    compare(pair(symbols["reset_channels"]), ram, want)

    rotate = pair(symbols["rotate_channel"])
    for scan, active in [
        (DEFAULT_SCAN, DEFAULT_HOPS),
        (bytes(range(15)), bytes(range(7, 17))),
        (bytes([7, 8, 7] + list(range(12))), bytes([7, 7] + list(range(8)))),
    ]:
        for old in range(256):
            ram = bytearray(rng.randbytes(0x4000))
            ram[scan_order] = scan
            ram[hop_channels] = active
            want = ram[:]
            if old in scan:
                new = list(scan)
                new.remove(old)
                new.append(old)
                want[scan_order] = bytes(new)
                if new[0] and old in active:
                    want[hop_channels.start + active.index(old)] = new[0]
            compare(rotate, ram, want, old)
    print(f"{TARGET} channels: reset and 768 rotations passed, including absent and repeated entries")


class Hop(Routine):
    """Run the hop code up to the hardware divider and receiver tuning calls."""

    def code(self, c, pc, n, arg):
        if pc == symbols["__modsi3"]:
            dividend = c.reg_read(UC_ARM_REG_R0)
            divisor = c.reg_read(UC_ARM_REG_R1)
            self.calls.append(("mod", dividend, divisor))
            assert 1 <= dividend <= 256 and divisor == len(DEFAULT_HOPS)
            c.reg_write(UC_ARM_REG_R0, dividend % divisor)
        elif TARGET == "dongle" and pc == symbols["listen"]:
            self.calls.append(("listen", c.mem_read(symbols["channel_index"], 1)[0]))
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))


def hop_step():
    # The controller calls a RAM helper. The receiver steps inside its timer callback.
    controller = TARGET == "controller"
    entry = symbols["next_channel" if controller else "tick_connected"]
    peers = [Hop(rom, entry) for rom in (stock, rebuilt)]
    cases = 0
    phases = (None,) if controller else (0, 1, 3)
    for option, index, phase in product((0, 0x80, 0xFF), (*range(11), 255), phases):
        ram = bytearray(0x4000)
        expected = (index + 1) % len(DEFAULT_HOPS)
        calls = [("mod", index + 1, len(DEFAULT_HOPS))]
        if controller:
            for vm in peers:
                vm.c.reg_write(UC_ARM_REG_R1, index)
            want = ram
        else:
            ram[symbols["phase"] - RAM] = phase
            ram[symbols["hop_option"] - RAM] = option
            ram[symbols["channel_index"] - RAM] = index
            want = ram[:]
            want[symbols["channel_index"] - RAM] = expected
            if phase != 1:
                calls.append(("listen", expected))
        for vm in peers:
            vm.calls = []
        compare(peers, ram, want, option, expected if controller else None)
        assert all(vm.calls == calls for vm in peers)
        cases += 1
    print(f"{TARGET} hop step: {cases} index, option and phase cases passed")


def repeat_clock():
    # Neither motor is scheduled. The controller clears a partial repeat
    # at the next tick, while the receiver leaves its divider untouched.
    controller = TARGET == "controller"
    routines = pair(symbols["repeat_output" if controller else "service_repeat"])
    stamp = region("repeat_time" if controller else "repeat_tick", 4)
    divider = region("repeat_counter" if controller else "rumble_counter", 1)
    for vm in routines:
        vm.c.mem_map(0x800000, 0x1000)
    for start, elapsed in product((0, 0xFFFF0000), (159999, 160000, 160001, 320002)):
        ram = bytearray(0x4000)
        ram[stamp] = start.to_bytes(4, "little")
        ram[divider] = bytes([3])
        tick = ((start + elapsed) & 0xFFFFFFFF).to_bytes(4, "little")
        for vm in routines:
            vm.c.mem_write(0x800740, tick)
        want = ram[:]
        if elapsed > 160000:
            want[stamp] = tick
            if controller:
                want[divider] = bytes(1)
        compare(routines, ram, want)
    print(f"{TARGET} idle feedback: 10 ms threshold, skipped tick and wraparound passed")


def handshake():
    # Test the stock caller chain in addition to rotate_channel in isolation.
    ack = pair(symbols["link_ack"])
    hop_state = symbols["hop_state"] - RAM
    target = symbols["target_channel_index"] - RAM
    count = 0
    for reply in (0, 0xAB):
        for state in (0, 2, 3, 17):
            for index in (*range(11), 255):
                ram = bytearray(rng.randbytes(0x4000))
                ram[scan_order] = DEFAULT_SCAN
                ram[hop_channels] = DEFAULT_HOPS
                ram[0x1000] = reply
                ram[hop_state] = state
                ram[target] = index
                want = ram[:]
                if reply == 0xAB:
                    if state == 17:
                        want[hop_state] = 1
                    if state == 2 and index in (1, 2, 4, 5, 7, 8, 9):
                        old = ram[hop_channels.start + index]
                        scan = list(ram[scan_order])
                        assert old in scan
                        scan.remove(old)
                        scan.append(old)
                        want[scan_order] = bytes(scan)
                        want[hop_channels.start + index] = scan[0]
                        want[hop_state] = 3
                compare(ack, ram, want, 0x841000)
                count += 1
    print(
        "link_ack -> advance_handshake -> rotate_channel:",
        count,
        "cases with initial tables passed",
    )


def input_defaults():
    routines = pair(symbols["init_input_state"])
    slot = region("controller_state", 84)
    assert slot.stop == symbols["host_frame"] - RAM
    for mode in range(256):
        ram = bytearray(rng.randbytes(0x4000))
        ram[symbols["default_input_mode"] - RAM] = mode
        want = ram[:]
        state = memoryview(want)[slot]
        state[:4] = bytes(4)
        state[8:16] = b"\x80\x00" * 4
        state[31:35] = bytes(4)
        state[36:38] = bytes(2)
        if mode < 2:
            state[44] = (0xA5, 3)[mode]
        state[45:57] = bytes(12)
        compare(routines, ram, want)
    print(f"{TARGET} init_input_state: all 256 modes, including unchanged fields and neighboring RAM")


def reports():
    base, extra = pair(0x13D0), pair(0x1434)
    for _ in range(256):
        ram = bytearray(rng.randbytes(0x4000))
        want = ram[:]
        v = ram[0x3A28:0x3A52]
        want[0x39F8:0x3A25] = bytes([0, 20]) + v[40:42] + v[36:38] + v[8:16] + bytes(31)
        compare(base, ram, want)
        ram = want[:]
        want[0x3A06:0x3A13] = v[28:31] + v[4:8] + v[16:20] + v[38:40]
        compare(extra, ram, want)
    print("make_xinput and extend_xinput: 256 input states passed for both stages")


if __name__ == "__main__":
    channels()
    hop_step()
    repeat_clock()
    report_cache()
    input_defaults()
    if TARGET == "controller":
        reports()
        handshake()
        checksums()
