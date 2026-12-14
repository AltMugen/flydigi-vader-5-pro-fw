"""Compare selected TC32 routines with the ELF and a separate Python model.
No device access. The emulator covers the relevant Thumb-equivalent subset only.
"""

import random

from test_selector import Routine, images

stock, rebuilt = images()
rng = random.Random(1048)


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
    rotate = pair(0x4204)
    for scan, active in [
        (stock[0x68C4:0x68D3], stock[0x68EC:0x68F6]),
        (bytes(range(15)), bytes(range(7, 17))),
        (bytes([7, 8, 7] + list(range(12))), bytes([7, 7] + list(range(8)))),
    ]:
        for old in range(256):
            ram = bytearray(rng.randbytes(0x4000))
            ram[0x2BB8:0x2BC7] = scan
            ram[0x2BE0:0x2BEA] = active
            want = ram[:]
            if old in scan:
                new = list(scan)
                new.remove(old)
                new.append(old)
                want[0x2BB8:0x2BC7] = bytes(new)
                if new[0] and old in active:
                    want[0x2BE0 + active.index(old)] = new[0]
            compare(rotate, ram, want, old)
    print("rotate_channel: 768 cases passed, including absent and repeated entries")


def handshake():
    # Test the stock caller chain in addition to rotate_channel in isolation.
    ack = pair(0x42E8)
    count = 0
    for reply in (0, 0xAB):
        for state in (0, 2, 3, 17):
            for index in (*range(11), 255):
                ram = bytearray(rng.randbytes(0x4000))
                ram[0x2BB8:0x2BC7] = stock[0x68C4:0x68D3]
                ram[0x2BE0:0x2BEA] = stock[0x68EC:0x68F6]
                ram[0x1000] = reply
                ram[0x3060] = state
                ram[0x2BD8] = index
                want = ram[:]
                if reply == 0xAB:
                    if state == 17:
                        want[0x3060] = 1
                    if state == 2 and index in (1, 2, 4, 5, 7, 8, 9):
                        old = ram[0x2BE0 + index]
                        scan = list(ram[0x2BB8:0x2BC7])
                        assert old in scan
                        scan.remove(old)
                        scan.append(old)
                        want[0x2BB8:0x2BC7] = bytes(scan)
                        want[0x2BE0 + index] = scan[0]
                        want[0x3060] = 3
                compare(ack, ram, want, 0x841000)
                count += 1
    print(
        "link_ack -> advance_handshake -> rotate_channel:",
        count,
        "cases with initial tables passed",
    )


def input_defaults():
    routines = pair(0x5ADC)
    for mode in range(256):
        ram = bytearray(rng.randbytes(0x4000))
        ram[0x2D6C] = mode
        want = ram[:]
        state = memoryview(want)[0x3A28:0x3A61]
        state[:4] = bytes(4)
        state[8:16] = b"\x80\x00" * 4
        state[31:35] = bytes(4)
        state[36:38] = bytes(2)
        if mode < 2:
            state[44] = (0xA5, 3)[mode]
        state[45:] = bytes(12)
        compare(routines, ram, want)
    print("init_input_state: all 256 modes, including unchanged fields and neighboring RAM")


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
    input_defaults()
    reports()
    channels()
    handshake()
    checksums()
