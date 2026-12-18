"""Exercise the companion board protocol and startup timing without an SPI device."""
import sys
from pathlib import Path

from test_command import BUFFER, PACKET, Firmware


def frame(command, payload):
    packet = bytearray([0x5a, 0xa5, command, 32]) + payload.ljust(27, b"\0")
    packet.append(sum(packet[2:]) & 255)
    return packet


def check_identity(fw):
    def transfer(tx, rx, size):
        assert size == 32
        assert fw.cpu.mem_read(tx, 32) == expected
        fw.cpu.mem_write(rx, bytes(reply))

    info = bytes(range(59))
    fw.cpu.mem_write(PACKET, info)
    fw.stub(0x08021ac8, lambda: PACKET, 0)
    fw.stub(0x08012600, transfer, 3)
    version = PACKET + 13
    serial = PACKET + 46
    for present in (False, True):
        expected = frame(0x23, info[13:15] + b"\x42" + info[46:] if present else b"")
        for ready in (0, 1, 2):
            reply = frame(0x23, bytes([4, 7, ready]))
            assert fw.call(0x08026cf4, version if present else 0, BUFFER, 66) == 1
            assert fw.cpu.mem_read(BUFFER, 3) == bytes([4, 7, ready == 1])
    assert not fw.call(0x08026cf4, version, 0, 66)
    fw.cpu.mem_write(BUFFER, b"\xcc" * 3)
    assert fw.call(0x08026dcc, version, BUFFER, 66) == 1
    assert fw.cpu.mem_read(BUFFER, 3) == b"\x04\x07\xcc"
    for offset in range(32):
        reply = frame(0x23, b"\x04\x07\x01")
        reply[offset] ^= 1
        assert fw.call(0x08026dcc, version, BUFFER, 66) == 0
    for command, entry, args, contents in (
        (0x20, 0x08026df0, (4, 2, serial, 13), b"\x04\x02"),
        (0x22, 0x08026ea8, (2,), b"\x02"),
    ):
        expected = frame(command, contents)
        for answer in (0, 1, 2):
            reply = frame(command, bytes([answer]))
            assert fw.call(entry, *args) == (answer == 1)
        reply = frame(0x23, b"\x01")
        assert not fw.call(entry, *args)
    assert not fw.call(0x08026df0, 4, 2, serial, 14)
    print("Board version, serial, checksum and pairing frames passed")


def check_display(fw):
    def transfer(tx, rx, size):
        assert size == 32 and fw.cpu.mem_read(tx, size) == expected
        fw.cpu.mem_write(rx, bytes(reply))

    def receive(rx, size, mode):
        assert size == 32 and mode == slow
        fw.cpu.mem_write(rx, bytes(reply))

    fw.stub(0x08012600, transfer, 3)
    fw.stub(0x0801260c, receive, 3)
    assert not fw.call(0x08026f54, 0)
    for enabled in (0, 1, 2, 255):
        display = bytes([3, 4, enabled, 76, 5])
        fw.cpu.mem_write(PACKET, display)
        expected = frame(0x32, display) if enabled < 2 else None
        for ack in (0, 1, 2):
            reply = frame(0x32, bytes([ack]))
            assert fw.call(0x08026f54, PACKET) == (enabled < 2 and ack == 1)

    output = bytes(range(24))
    report = bytes(range(10, 20))
    fw.cpu.mem_write(PACKET, output)
    assert not fw.call(0x08027014, PACKET, 0, 1)
    for send, slow in ((True, 0), (False, 0), (False, 1)):
        expected = frame(0x24, output) if send else None
        for fault in (None, "command", "checksum"):
            reply = frame(0x20 if fault == "command" else 0x24, report)
            if fault == "checksum":
                reply[31] ^= 1
            fw.cpu.mem_write(BUFFER, b"\xcc" * 11)
            assert fw.call(0x08027014, PACKET if send else 0, BUFFER, slow) == (fault is None)
            wanted = report if fault is None else b"\xcc" * 10
            assert fw.cpu.mem_read(BUFFER, 11) == wanted + b"\xcc"
    print("Display settings, output frames and polling passed")


def check_icons(fw):
    displays = []

    def display(state):
        displays.append(bytes(fw.cpu.mem_read(state, 5)))
        return accepted

    fw.stub(0x08021ab8, lambda: PACKET, 0)
    fw.stub(0x08011c34, lambda: BUFFER, 0)
    fw.stub(0x08027cb0, lambda: companion, 0)
    fw.stub(0x08027c90, lambda: remote_power, 0)
    fw.stub(0x08027600, lambda: interlock, 0)
    fw.stub(0x08026f54, display, 1)
    accepted = True
    remote_power = interlock = 0
    fw.cpu.mem_write(BUFFER + 10, b"\x01")
    for mode, icon in enumerate((1, 1, 1, 2, 2, 3, 4, 1)):
        for companion in (0, 2):
            for transport in (0, 1, 2):
                state = bytes([mode, transport, 3, 0, 0, 0, 0, 0x26])
                fw.cpu.mem_write(PACKET, state)
                fw.call(0x080261c4, 1)
                direct = mode in (1, 3)
                local = not transport or (direct and companion == 2)
                group = 0x10 if local else 0x20 if direct else 0x30
                link = 1 if direct and local else 3
                assert displays[-1] == bytes([group | icon, link, 1, 6, 2])

    # A failed transmission must be retried even when the display is unchanged.
    displays.clear()
    fw.call(0x080261c4, 0)
    assert not displays
    fw.cpu.mem_write(BUFFER + 10, b"\0")
    accepted = False
    fw.call(0x080261c4, 0)
    accepted = True
    fw.call(0x080261c4, 0)
    fw.call(0x080261c4, 0)
    assert len(displays) == 2 and displays[0] == displays[1]
    assert displays[0][3] == 2
    assert fw.cpu.mem_read(0x200077e4, 4) == (49).to_bytes(4, "little")

    fw.cpu.mem_write(0x2000433d, b"\x01")
    fw.cpu.mem_write(0x200077e8, b"\x01\x01")
    remote_power = 2
    for interlock, startup, charging, low, cable, transport, enabled, battery in (
            (0, 0, 0, 0, 0, 1, 1, 0x26),
            (1, 0, 1, 0, 0, 1, 0, 0x26),
            (0, 1, 1, 0, 0, 1, 0, 0x26),
            (0, 0, 0, 1, 0, 1, 0, 0x26),
            (0, 0, 0, 0, 1, 1, 0, 0x26),
            (0, 0, 1, 1, 1, 1, 1, 0x02),
            (0, 0, 1, 1, 1, 2, 1, 0x26)):
        fw.cpu.mem_write(PACKET, bytes([2, transport, 3, charging, startup, low, cable, 6]))
        fw.call(0x080261c4, 1)
        assert displays[-1][2:] == bytes([enabled, battery, 1])
    print("Transport, link and battery icons, power interlock and display retries passed")


def check_poll(fw):
    def transfer(out, report, wait):
        assert not out and wait == slow
        fw.cpu.mem_write(report, bytes(range(10)))
        return ok

    events = []
    fw.stub(0x08021ab8, lambda: PACKET, 0)
    fw.stub(0x08027cb0, lambda: companion, 0)
    fw.stub(0x08027600, lambda: 0, 0)
    fw.stub(0x08027014, transfer, 3)
    fw.stub(0x08013c88, lambda port: events.append(("tx", port)), 1)
    fw.stub(0x08013ca4, lambda port: events.append(("rx", port)), 1)
    fw.stub(0x08013cc0, lambda port, err: events.append((err, port)), 2)
    for mode, transport, companion, slow in ((1, 1, 2, 0), (1, 1, 1, 1), (2, 0, 1, 0),
                                             (2, 1, 2, 1), (3, 0, 2, 1)):
        fw.cpu.mem_write(PACKET, bytes([mode, transport, 1, 0, 0, 0, 0]))
        for ok in (0, 1):
            events.clear()
            fw.cpu.mem_write(0x200077da, b"\1")
            fw.cpu.mem_write(BUFFER, b"!" * 8)
            assert fw.call(0x08026378, BUFFER) == ok
            assert events == [("tx", 0), ("rx" if ok else 2, 0)]
            assert fw.cpu.mem_read(0x200077da, 1)[0] == ok
            wake = bytes([7, 1, 5, 6, 1, 2, 3, 4]) if ok else b"!" * 8
            assert fw.cpu.mem_read(BUFFER, 8) == wake
    print("Board polling speed, wake data, counters and failure invalidation passed")


def check_upload(fw):
    def transfer(tx, rx, size):
        nonlocal index
        assert size == 32
        chunk = data[24 * index:24 * (index + 1)]
        header = bytes([index, count, len(chunk)])
        assert fw.cpu.mem_read(tx, size) == frame(command, header + chunk)
        # Acknowledgements are matched by index alone after validating the frame.
        reply = frame(0x00, bytes([index + (index == 1 and fault == "index")]))
        if index == 1 and fault == "checksum":
            reply[31] ^= 1
        fw.cpu.mem_write(rx, bytes(reply))
        index += 1

    fw.stub(0x08012610, transfer, 3)
    for entry, command in ((0x080270dc, 0x31), (0x080270e4, 0x33)):
        assert not fw.call(entry, 0, 4)
        for length in (0, 1, 23, 24, 25, 73, 24 * 255, 24 * 256, 24 * 256 + 1):
            data = bytes(i & 255 for i in range(length))
            fw.cpu.mem_write(PACKET, data)
            count = ((length + 23) // 24) & 255
            for fault in ([None, "checksum", "index"] if length == 73 else [None]):
                index = 0
                ok = fw.call(entry, PACKET, length, limit=160000)
                assert ok == (0 < length <= 24 * 255 and fault is None)
                assert index == (2 if fault else (count if length <= 24 * 256 else 256))
    print("Animation and color uploads, partial chunks and index overflow passed")


def check_startup(fw):
    waits, updates, versions = [], [], []

    def probe(main, out, model):
        assert main == PACKET + 13 and model == 42
        versions.append(1)
        fw.cpu.mem_write(out, b"\x03\x19")
        return int(len(versions) > failures)

    def read(out):
        item = next(reports)
        if item is None:
            return 0
        fw.cpu.mem_write(out, bytes([0, *item, 0, 0, 0, 0]))
        return 1

    fw.stub(0x080114f8, waits.append, 1)
    fw.stub(0x08021ac8, lambda: PACKET, 0)
    fw.cpu.mem_write(PACKET, b"\x2a")
    fw.stub(0x08026dcc, probe, 3)
    fw.stub(0x080260a0, lambda p: updates.append(bytes(fw.cpu.mem_read(p, 2))), 1)
    fw.stub(0x080261c4, lambda force: updates.append(force), 1)
    fw.stub(0x08026378, read, 1)
    fw.stub(0x08027b78, lambda *args: updates.append(args), 3)
    awake, idle = (1, 2, 1), (1, 0, 0)
    for failures, samples, result in (
        (0, [awake] * 6, 1),
        (2, [idle] * 5 + [awake] * 3 + [None] + [awake] * 3, 1),
        (30, [idle, awake] * 15, 0),
        (1, [None] * 30, 0),
    ):
        waits.clear()
        versions.clear()
        updates.clear()
        reports = iter(samples)
        assert fw.call(0x080265c8, limit=8000) == result
        assert len(versions) == min(30, failures + 1)
        assert waits == [10] * failures + [20] * (len(samples) - result)
        assert updates == ([b"\x03\x19"] if failures < 30 else []) + [1] + [awake] * result
    for samples, result in (([idle] * 10, 1), ([idle, awake], 0), ([None], 0)):
        waits.clear()
        updates.clear()
        reports = iter(samples)
        assert fw.call(0x080264d0) == result
        assert waits == [20] * samples.count(idle)
        assert updates == ([awake] if awake in samples else [])
    print("Display startup retry limits, stable readings and wake polling passed")


def check_pairing(fw):
    actions = []
    fw.stub(0x080253f0, lambda: actions.append("mark"), 0)
    fw.stub(0x080254a0, lambda: actions.append("reset"), 0)
    fw.stub(0x08022da8, lambda radio, state: actions.append((radio, state)), 2)

    fw.cpu.mem_write(0x200077d9, b"\x01")
    assert fw.call(0x080264ac) == 1
    changes = 0
    for code in range(256):
        actions.clear()
        kind, state = divmod(code, 16)
        fw.call(0x08026010, code)
        if kind in (1, 3) and state < 4:
            changes += 1
            assert fw.call(0x080264a0) == code
            expected = ["reset"] if state == 2 else ["mark"] if kind == 3 and state == 1 else []
            assert actions == expected + [(int(kind == 3), state)]
            actions.clear()
            fw.call(0x08026010, code)
        assert not actions
        assert fw.call(0x080264b8) == changes
        assert fw.call(0x080264c4) == changes

    # Muting pairing actions leaves both diagnostic counters active.
    fw.cpu.mem_write(0x200077d9, b"\x00")
    for i in range(300):
        fw.call(0x08026010, 0x10 + i % 2)
        fw.call(0x08026010, 0x10 + i % 2)
    assert not actions
    assert fw.call(0x080264b8) == fw.call(0x080264c4) == 255
    print("All pairing codes, repeat suppression and saturating counters passed")


if __name__ == "__main__":
    elf = Path(sys.argv[1]).read_bytes()
    check_identity(Firmware(elf))
    check_display(Firmware(elf))
    check_icons(Firmware(elf))
    check_poll(Firmware(elf))
    check_upload(Firmware(elf))
    check_startup(Firmware(elf))
    check_pairing(Firmware(elf))
