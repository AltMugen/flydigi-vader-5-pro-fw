"""Offline regression tests for the stock controller-side UART -> USB path.

Use the factory code as well as the reconstruction. MMIO is ordinary emulator RAM
with explicit input values. No USB controller or radio simulation is implied.
"""

import struct

from test_selector import Routine, images, u


class UsbCall(Routine):
    def __init__(self, raw, addr):
        super().__init__(raw, addr)
        self.c.mem_map(0x800000, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.c.mem_write(0x80010B, b"\x01")

    def invoke(self, ram, ep, busy=False, tick=1):
        self.c.mem_write(0x800120 + ep, bytes([busy]))
        self.c.mem_write(0x800740, struct.pack("<I", tick))
        stores, out = self.call(bytes(ram))
        packet = bytes(v & 255 for a, n, v in stores if a == 0x800118 + ep)
        completed = any(a == 0x800120 + ep and v == 1 for a, n, v in stores)
        assert completed == bool(packet)
        ram[: len(out)] = out
        return packet


def initial(raw):
    ram = bytearray(0x4000)
    ram[0x2B00:0x2D9C] = raw[0x680C:0x6AA8]
    ram[0x2C26] = 1  # direct USB path
    ram[0x2C58] = 2  # stock axis mode
    return ram


def input_message(ram, buttons=0, flags=1, kind=16, corrupt=False):
    b = bytearray(32)
    b[:5] = bytes([0x5A, 0xA5, 0xEE, kind, flags])
    struct.pack_into("<H", b, 5, buttons)
    b[31] = (sum(b[2:31]) + corrupt) & 255
    ram[0x3300:0x3324] = struct.pack("<I", 32) + b
    return b


def cached_release(raw):
    parser = UsbCall(raw, 0xFC0)
    want_down = bytes([0, 20, 0, 16]) + bytes(16)
    want_up = bytes([0, 20]) + bytes(18)
    for busy in (False, True):
        ram = initial(raw)
        input_message(ram, 0x1000, corrupt=True)
        assert not parser.invoke(ram, 1) and not parser.result
        input_message(ram, 0x1000)
        assert parser.invoke(ram, 1) == want_down and parser.result == 1
        assert ram[0x340C:0x3420] == want_down
        input_message(ram, 0)
        up = parser.invoke(ram, 1, busy=busy)
        assert up == (b"" if busy else want_up)
        assert ram[0x340C:0x3420] == want_up
        for _ in range(10):
            input_message(ram, 0)
            assert not parser.invoke(ram, 1, busy=False)
        input_message(ram, 0x1000)
        assert parser.invoke(ram, 1) == want_down
        print(
            "EP1 busy at release:",
            busy,
            "bytes sent:",
            len(up),
            "cached neutral, no retry for 10 identical reports, next change sent",
        )
    ram = initial(raw)
    ram[0x2C26] = 0
    input_message(ram, 0x1000)
    assert not parser.invoke(ram, 1) and ram[0x3483] == 1
    assert ram[0x340C:0x3420] == bytes(20)
    print("non-direct path staged the report without using the EP1 cache")


def direct_paths(raw):
    parser = UsbCall(raw, 0xFC0)
    timer = UsbCall(raw, 0xE54)
    ram = initial(raw)

    def post(flags, extra=None, tick=100):
        b = input_message(ram, flags=flags)
        if extra:
            for offset, value in extra.items():
                b[offset] = value
        b[31] = sum(b[2:31]) & 255
        ram[0x3304:0x3324] = b
        parser.invoke(ram, 1, tick=tick)
        assert parser.result == 1

    # The keyboard report goes through EP2. A busy EP2 must not lose the event.
    pressed = bytes([1, 2, 0, 4, 5, 6, 0, 0, 0])
    neutral = bytes([1]) + bytes(8)
    post(4, {24: 2, 25: 4, 26: 5, 27: 6})
    assert ram[0x3258] == 4
    assert not timer.invoke(ram, 2, busy=True, tick=101)
    assert ram[0x3258] == 4
    assert timer.invoke(ram, 2, tick=102) == pressed
    assert not ram[0x3258]
    assert not timer.invoke(ram, 2, tick=3200100)
    assert timer.invoke(ram, 2, tick=3200101) == neutral
    assert not timer.invoke(ram, 2, tick=3200102)
    post(4, {24: 2, 25: 4, 26: 5, 27: 6})
    assert timer.invoke(ram, 2, tick=101) == pressed
    post(0, tick=102)
    assert timer.invoke(ram, 2, tick=103) == neutral
    post(2, {8: 0xFF, 19: 0x22, 20: 200, 21: 0, 22: 0x38, 23: 0xFF})
    assert timer.invoke(ram, 2, tick=101) == bytes([3, 2, 127, 129, 255])
    assert ram[0x3269] == 0
    print("desktop: EP2 busy retry, keyboard timeout boundary, explicit release and mouse passed")


def radio_queue(raw):
    """Force five UART messages to arrive before the first radio command is retired."""
    parser = UsbCall(raw, 0xFC0)
    stage, pop = Routine(raw, 0x47B4), Routine(raw, 0x36C0)
    queue = 0x2D7C
    ram = initial(raw)
    ram[0x2C26] = 2  # USB IRQ path
    ram[0x3866] = 1  # radio mode
    # Five ordinary gamepad reports update the EE cache independently of the queue.
    for buttons in range(1, 6):
        input_message(ram, buttons)
        sent = parser.invoke(ram, 1)
        assert not sent and parser.result
        assert ram[0x3465:0x3467] == struct.pack("<H", buttons)
    assert ram[queue + 6 : queue + 8] == b"\0\0"

    commands = []
    for mode in range(1, 6):
        commands.append(input_message(ram, kind=6, flags=mode))
        sent = parser.invoke(ram, 1)
        assert not sent and parser.result
        assert ram[queue + 6] == mode

    # The factory's index & 11 overwrites slot zero with the fifth command.
    # Pop once per completed command, bypassing the two sequence changes.
    for index in (4, 1, 2, 3, 4):
        _, out = stage.call(bytes(ram))
        assert stage.result and out[0x2C02:0x2C22] == commands[index]
        ram[: len(out)] = out
        _, out = pop.call(bytes(ram), 0x840000 + queue)
        ram[: len(out)] = out
    stage.call(bytes(ram))
    assert not stage.result
    print("radio queue: gamepad reports bypass it, five pending axis commands stage as 5 2 3 4 5")


def compare_parsers():
    import random

    rng = random.Random(0x1048)
    a, b = images()
    parsers = [UsbCall(raw, 0xFC0) for raw in (a, b)]
    timers = [UsbCall(raw, 0xE54) for raw in (a, b)]
    for direct in (1, 2, 3):
        # Give each implementation the same initialized RAM. Exercise supported UART messages.
        states = [initial(a), initial(a)]
        for i in range(192):
            flags = i & 31
            tick = (0xFFFF0000 + i * 61743) & 0xFFFFFFFF
            msg = bytearray(rng.randbytes(32))
            kind = [16, 16, 16, 16, 1, 4, 6, 16][i // 32]
            msg[:5] = bytes([0x5A, 0xA5, 0xEE, kind, flags])
            msg[31] = (sum(msg[2:31]) + (1 if i % 23 == 0 else 0)) & 255
            observations = []
            for parser, timer, ram in zip(parsers, timers, states):
                ram[0x2C26] = direct
                ram[0x3300:0x3324] = struct.pack("<I", 32) + msg
                sent = parser.invoke(ram, 1, i % 5 == 1, tick)
                ep2 = timer.invoke(ram, 2, i % 7 == 1, tick)
                observations.append((parser.result, sent, ep2, bytes(ram[:0x3F80])))
            if observations[0] != observations[1]:
                diff = [
                    hex(0x840000 + j)
                    for j, (x, y) in enumerate(zip(*[o[3] for o in observations]))
                    if x != y
                ]
                raise AssertionError((direct, i, [o[:3] for o in observations], diff[:12]))
    print(
        "UART to USB: 576 transitions with matching status, EP1/EP2 bytes and final non-stack RAM"
    )


def score_channels():
    scorers = [Routine(raw, 0x4310) for raw in images()]
    for index in range(10):
        for score in [0, 1, 159, 160, 161, 65535]:
            ram = bytearray(0x4000)
            ram[0x3060] = 1
            struct.pack_into("<H", ram, 0x2F70 + 2 * index, score // 2)
            for trial in range(2):
                if trial:
                    struct.pack_into("<H", ram, 0x2F70 + 2 * index, score - score // 2)
                results = [s.call(bytes(ram)) for s in scorers]
                assert results[0] == results[1]
                ram[:0x3FC0] = results[0][1]
                change = trial and index not in (0, 3, 6) and score >= 160
                assert ram[0x3060] == (2 if change else 1)
                assert ram[0x2BD8] == (index if change else 0)
                assert ram[0x307C] == int(bool(change))
                assert ram[0x2F92] == (0 if trial else 1)
                if trial:
                    assert ram[0x2F58:0x2F6C] == bytes(20)
    print("channel scores: 120 passes across all ten indices and six totals")


if __name__ == "__main__":
    for name, image in zip(("factory", "ELF"), images()):
        print(name)
        cached_release(image)
        direct_paths(image)
        radio_queue(image)
    compare_parsers()
    score_channels()
