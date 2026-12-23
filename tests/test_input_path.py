"""Check the controller UART to USB path with explicit MMIO input values."""

import random
import struct

from tc32 import RAM, Routine, firmware, initial_ram, offset, region, symbols, u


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


def initial():
    ram = initial_ram()
    ram[offset("desktop_active")] = 1  # direct USB path
    ram[offset("stick_resolution")] = 2  # stock axis mode
    return ram


def input_message(ram, buttons=0, flags=1, kind=16, corrupt=False):
    b = bytearray(32)
    b[:5] = bytes([0x5A, 0xA5, 0xEE, kind, flags])
    struct.pack_into("<H", b, 5, buttons)
    b[31] = (sum(b[2:31]) + corrupt) & 255
    ram[region("uart_rx_frame", 36)] = struct.pack("<I", 32) + b
    return b


def cached_release(raw):
    parser = UsbCall(raw, symbols["parse_input"])
    want_down = bytes([0, 20, 0, 16]) + bytes(16)
    want_up = bytes([0, 20]) + bytes(18)
    for busy in (False, True):
        ram = initial()
        input_message(ram, 0x1000, corrupt=True)
        assert not parser.invoke(ram, 1) and not parser.result
        input_message(ram, 0x1000)
        assert parser.invoke(ram, 1) == want_down and parser.result == 1
        assert ram[region("last_xinput_report", 20)] == want_down
        input_message(ram, 0)
        up = parser.invoke(ram, 1, busy=busy)
        assert up == (b"" if busy else want_up)
        assert ram[region("last_xinput_report", 20)] == (want_down if busy else want_up)
        service = UsbCall(raw, symbols["service_gamepad"])
        # The foreground retries without a new UART message.
        assert not service.invoke(ram, 1, busy=True)
        assert service.invoke(ram, 1, busy=False) == (want_up if busy else b"")
        assert ram[region("last_xinput_report", 20)] == want_up
        for _ in range(10):
            input_message(ram, 0)
            assert not parser.invoke(ram, 1, busy=False)
        input_message(ram, 0x1000)
        assert parser.invoke(ram, 1) == want_down
        # A busy press is also delivered by the foreground.
        input_message(ram, 0)
        assert parser.invoke(ram, 1) == want_up
        input_message(ram, 0x1000)
        assert not parser.invoke(ram, 1, busy=True)
        assert service.invoke(ram, 1) == want_down
        # Disconnect cannot count a report as delivered.
        parser.c.mem_write(0x80010B, b"\0")
        input_message(ram, 0)
        assert not parser.invoke(ram, 1)
        assert ram[region("last_xinput_report", 20)] == want_down
        assert service.invoke(ram, 1) == want_up
        parser.c.mem_write(0x80010B, b"\1")
        # A USB bus reset drops the endpoint even without physical disconnect.
        poll = UsbCall(raw, symbols["poll_usb"])
        poll.c.mem_write(0x800648, struct.pack("<I", 1 << 17))
        assert not poll.invoke(ram, 1)
        assert service.invoke(ram, 1) == want_up
        assert not service.invoke(ram, 1)
        # Multiple stale pending states coalesce to the latest state.
        input_message(ram, 0x1000)
        assert not parser.invoke(ram, 1, busy=True)
        input_message(ram, 0)
        assert not parser.invoke(ram, 1, busy=True)
        assert not service.invoke(ram, 1)
        # Suspend is also not a delivery (write_endpoint returns 1 there).
        parser.c.mem_write(0x800648, struct.pack("<I", 1 << 3))
        input_message(ram, 0x1000)
        assert not parser.invoke(ram, 1)
        assert ram[region("last_xinput_report", 20)] == want_up
        parser.c.mem_write(0x800648, bytes(4))
        assert service.invoke(ram, 1) == want_down
        input_message(ram, 0)
        assert parser.invoke(ram, 1) == want_up
        # A pending report from a departed direct path must not be sent.
        input_message(ram, 0x1000)
        assert not parser.invoke(ram, 1, busy=True)
        ram[offset("desktop_active")] = 2
        assert not service.invoke(ram, 1)
        ram[offset("desktop_active")] = 1
        assert not service.invoke(ram, 1)
        input_message(ram, 0)
        assert parser.invoke(ram, 1) == want_up
    print("EP1 busy press/release, foreground retry, disconnect and path reset passed")
    ram = initial()
    ram[offset("desktop_active")] = 0
    input_message(ram, 0x1000)
    assert not parser.invoke(ram, 1) and ram[offset("ee_cache") + 32] == 1
    assert ram[region("last_xinput_report", 20)] == bytes(20)
    print("non-direct path staged the report without using the EP1 cache")


def short_gamepad(raw):
    parser = UsbCall(raw, symbols["parse_input"])
    service = UsbCall(raw, symbols["service_gamepad"])
    ram = initial()
    report = bytes([0, 20, 0, 16]) + bytes(16)
    msg = bytearray(32)
    msg[:4] = bytes([0x5A, 0xA5, 0xEE, 1])
    msg[4:24] = report
    msg[31] = sum(msg[2:31]) & 255

    def post(busy=False):
        ram[region("uart_rx_frame", 36)] = struct.pack("<I", 32) + msg
        return parser.invoke(ram, 1, busy=busy)

    # Short reports historically send every sample; retain this behavior,
    # but also deliver the most recent report if the endpoint was busy.
    assert not post(busy=True)
    assert service.invoke(ram, 1) == report
    assert not service.invoke(ram, 1)
    assert post() == report
    assert post() == report
    print("short XInput reports: busy retry and immediate repeated reports passed")


def direct_paths(raw):
    parser = UsbCall(raw, symbols["parse_input"])
    timer = UsbCall(raw, symbols["desktop_timer"])
    ram = initial()

    def post(flags, extra=None, tick=100):
        b = input_message(ram, flags=flags)
        if extra:
            for pos, value in extra.items():
                b[pos] = value
        b[31] = sum(b[2:31]) & 255
        ram[region("uart_rx_frame", 32, 4)] = b
        parser.invoke(ram, 1, tick=tick)
        assert parser.result == 1

    # The keyboard report goes through EP2. A busy EP2 must not lose the event.
    pressed = bytes([1, 2, 0, 4, 5, 6, 0, 0, 0])
    neutral = bytes([1]) + bytes(8)
    post(4, {24: 2, 25: 4, 26: 5, 27: 6})
    assert ram[offset("desktop_dirty_mask")] == 4
    assert not timer.invoke(ram, 2, busy=True, tick=101)
    assert ram[offset("desktop_dirty_mask")] == 4
    assert timer.invoke(ram, 2, tick=102) == pressed
    assert not ram[offset("desktop_dirty_mask")]
    assert not timer.invoke(ram, 2, tick=3200100)
    assert timer.invoke(ram, 2, tick=3200101) == neutral
    assert not timer.invoke(ram, 2, tick=3200102)
    post(4, {24: 2, 25: 4, 26: 5, 27: 6})
    assert timer.invoke(ram, 2, tick=101) == pressed
    post(0, tick=102)
    assert timer.invoke(ram, 2, tick=103) == neutral
    post(2, {8: 0xFF, 19: 0x22, 20: 200, 21: 0, 22: 0x38, 23: 0xFF})
    assert timer.invoke(ram, 2, tick=101) == bytes([3, 2, 127, 129, 255])
    assert ram[offset("wheel")] == 0
    print("desktop: EP2 busy retry, keyboard timeout boundary, explicit release and mouse passed")


def radio_queue(raw):
    """Force five UART messages to arrive before the first radio command is retired."""
    parser = UsbCall(raw, symbols["parse_input"])
    tx = UsbCall(raw, symbols["service_tx"])
    pop = Routine(raw, symbols["queue_pop"])
    queue = offset("radio_command_queue")
    ram = initial()
    ram[offset("desktop_active")] = 2  # USB IRQ path
    ram[offset("app_config")] = 1  # radio mode
    # Five ordinary gamepad reports update the EE cache independently of the queue.
    for buttons in range(1, 6):
        input_message(ram, buttons)
        sent = parser.invoke(ram, 1)
        assert not sent and parser.result
        assert ram[region("ee_cache", 2, 5)] == struct.pack("<H", buttons)
    assert ram[queue + 6 : queue + 8] == b"\0\0"

    commands = []
    for mode in range(1, 6):
        commands.append(input_message(ram, kind=6, flags=mode))
        sent = parser.invoke(ram, 1)
        assert not sent and parser.result
        assert ram[queue + 6] == mode

    # The fifth command no longer overwrites the first, as the factory mask did.
    # Pop once per completed command, bypassing the two sequence changes.
    ram[offset("radio_link_state")] = 3
    ram[offset("peer_synced")] = 1
    for index in range(5):
        tx.invoke(ram, 1)
        source, = struct.unpack_from("<I", ram, offset("rf_tx_source"))
        assert source in (symbols["tx"], symbols["tx"] + 40)
        start = source - RAM + 6
        assert ram[start:start + 32] == commands[index]
        _, out = pop.call(bytes(ram), RAM + queue)
        ram[: len(out)] = out
    assert ram[queue + 6] == ram[queue + 7]
    print("radio queue: gamepad reports bypass it, five pending axis commands stage in order")


def input_transitions(raw):
    rng = random.Random(0x1048)
    parser = UsbCall(raw, symbols["parse_input"])
    timer = UsbCall(raw, symbols["desktop_timer"])
    for direct in (1, 2, 3):
        ram = initial()
        for i in range(192):
            flags = i & 31
            tick = (0xFFFF0000 + i * 61743) & 0xFFFFFFFF
            msg = bytearray(rng.randbytes(32))
            kind = [16, 16, 16, 16, 1, 4, 6, 16][i // 32]
            msg[:5] = bytes([0x5A, 0xA5, 0xEE, kind, flags])
            msg[31] = (sum(msg[2:31]) + (1 if i % 23 == 0 else 0)) & 255
            ram[offset("desktop_active")] = direct
            ram[region("uart_rx_frame", 36)] = struct.pack("<I", 32) + msg
            sent = parser.invoke(ram, 1, i % 5 == 1, tick)
            ep2 = timer.invoke(ram, 2, i % 7 == 1, tick)
            valid = i % 23 != 0
            assert parser.result == valid
            if sent:
                assert direct == 1 and valid and i % 5 != 1 and len(sent) == 20
            if ep2:
                assert direct == 1 and i % 7 != 1 and ep2[0] in (1, 3, 4, 5)
    print("UART to USB: 576 transitions, checksum handling and endpoint routing passed")


def score_channels():
    scorer = Routine(firmware(), symbols["score_channels"])
    for index in range(10):
        for score in [0, 1, 159, 160, 161, 65535]:
            ram = bytearray(0x4000)
            ram[offset("hop_state")] = 1
            struct.pack_into("<H", ram, offset("current_misses") + 2 * index, score // 2)
            for trial in range(2):
                if trial:
                    struct.pack_into("<H", ram, offset("current_misses") + 2 * index, score - score // 2)
                _, state = scorer.call(bytes(ram))
                ram[:len(state)] = state
                change = trial and index not in (0, 3, 6) and score >= 160
                assert ram[offset("hop_state")] == (2 if change else 1)
                assert ram[offset("target_channel_index")] == (index if change else 0)
                assert ram[offset("rf_hop_phase")] == int(bool(change))
                assert ram[offset("scan_round_count")] == (0 if trial else 1)
                if trial:
                    assert ram[region("rolling_misses", 20)] == bytes(20)
    print("channel scores: 120 passes across all ten indices and six totals")


if __name__ == "__main__":
    image = firmware()
    cached_release(image)
    short_gamepad(image)
    direct_paths(image)
    radio_queue(image)
    input_transitions(image)
    score_channels()
