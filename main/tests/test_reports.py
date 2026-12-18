"""Exercise the report readers with sentinel bytes around each output."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware


def check_keyboard(fw):
    cpu = fw.cpu
    for x, y in ((-32768, 32767), (-129, 128), (-128, 127), (-1, 0), (1, 2)):
        state = struct.pack("<6BhhbBH", 0xff, 1, 2, 3, 4, 5, x, y, -8, 9, 0x4321)
        cpu.mem_write(BUFFER, state)
        fw.call(0x0801ffd0, BUFFER)
        fw.call(0x0801fff0, BUFFER)
        cpu.mem_write(PACKET, b"!" * 25)
        assert fw.call(0x08020064, PACKET, 23) == 0
        assert cpu.mem_read(PACKET, 25) == b"!" * 25
        assert fw.call(0x08020064, PACKET, 24) == 24
        prefix = b"\0\xff\x09\x21\x43\x05"
        movement = struct.pack("bb", max(-128, x), min(127, y))
        expected = prefix + movement + state[1:5] + bytes(11) + b"\x80!"
        assert cpu.mem_read(PACKET, 25) == expected
        assert fw.call(0x08020028, 0) == 0
        assert fw.call(0x08020028, PACKET) == 1
        assert cpu.mem_read(PACKET, 14) == b"\x1e" + state[1:]
        assert fw.call(0x08020028, PACKET) == 0
        assert fw.call(0x08020064, PACKET, 24) == 24
        assert cpu.mem_read(PACKET + 23, 1) == b"\0"
    print("Signed mouse saturation, keyboard state and single-use overrides passed")


def check_key_events(fw):
    down, up = 0x08034b74, 0x08034b80
    names = struct.unpack("<32I", fw.cpu.mem_read(0x08034cb0, 128))
    notices = []
    fw.stub(0x08020b40, lambda: None, 0)
    fw.stub(0x0801f5f0, lambda fmt, key: notices.append((fmt, names.index(key))), 2)
    fw.call(0x0801f76c)

    def command(text, status=0):
        fw.cpu.mem_write(BUFFER, text)
        assert fw.call(0x0801f6d4, 0x20, BUFFER, len(text), PACKET) == 32
        reply = fw.cpu.mem_read(PACKET, 32)
        assert reply[5] == status and reply[31] == sum(reply[2:31]) & 255

    def sample(buttons, lt=0, rt=0):
        notices.clear()
        fw.cpu.mem_write(BUFFER + 76, struct.pack("<I10xBB", buttons, lt, rt))
        fw.call(0x0801f7a8, BUFFER)
        return notices

    command(b"unknown", 3)
    command(b"ENABLE_KEY_EVENT")
    assert sample(0xffffffff) == []
    assert sample(0) == [(up, i) for i in range(32)]
    assert sample(0xffffffff) == [(down, i) for i in range(32)]
    assert sample(0xffffffff) == []
    command(b"DISABLE_KEY_EVENT")
    assert sample(0) == []
    command(b"ENABLE_KEY_EVENT")
    assert sample(0, 127, 128) == []
    assert sample(0, 128, 113) == [(down, 12)]
    assert sample(0, 113, 112) == [(up, 13)]
    assert sample(0, 112, 128) == [(up, 12), (down, 13)]
    print("Key event subscription, button ordering and trigger hysteresis passed")


def check_snapshots(fw):
    data = bytearray(range(148))
    data[128] = 0  # Do not update the legacy report.
    data[54:66] = struct.pack("<6h", -2, -1, 0, 1, 2, -32768)
    fw.cpu.mem_write(BUFFER, bytes(data))
    fw.call(0x08020be4, BUFFER)

    def read(group, length):
        fw.cpu.mem_write(PACKET, b"!" * 32)
        args = [0x08020730, group, 0, 0, PACKET]
        size = PACKET + 31
        assert fw.call(*args, length - 1, size) == 0xff
        assert fw.cpu.mem_read(PACKET, 32) == b"!" * 31 + b"\0"
        assert fw.call(*args, length, size) == 0
        assert fw.cpu.mem_read(size, 1) == bytes([length])
        assert fw.cpu.mem_read(PACKET + length, 31 - length) == b"!" * (31 - length)
        return fw.cpu.mem_read(PACKET, length)

    for i in range(257):
        assert read(0x13, 14) == struct.pack("<H", i) + data[54:66]
        assert read(0x11, 24) == data[82:92] + data[94:106] + bytes([3, i & 255])
    assert read(0x17, 8) == bytes(8)
    assert read(0x14, 8) == bytes(8)
    assert read(0x12, 24) == bytes(24)
    assert read(0x20, 24) == bytes(24)
    assert fw.call(0x08020730, 0x15, 0, 0, PACKET, 26, BUFFER) == 0xfe

    subscribe = 0x08020778
    assert fw.call(subscribe, 0, 1, 1) == 0xfe
    for group in (0x10, 0x11, 0x12, 0x13):
        assert fw.call(subscribe, group, 0, 1) == 0
    assert fw.call(subscribe, 0x14, 1, 1) == 0xff
    assert fw.call(subscribe, 0x14, 0, 0) == 0
    assert fw.call(subscribe, 0x10, 50, 1) == 0
    assert fw.call(subscribe, 0x12, 0, 0) == 0
    assert fw.call(subscribe, 0x14, 2, 1) == 0
    print("Snapshot sizes, 8/16-bit counters, four subscriptions and slot reuse passed")


def check_priority(fw):
    fw.call(0x0801d724)
    fw.stub(0x0801d868, lambda frame: 1, 1)
    sent = []

    def serial_write(port, ptr, n, flags):
        sent.append(bytes(fw.cpu.mem_read(ptr, n)))

    fw.stub(0x080126bc, serial_write, 4)

    def poll(frame):
        fw.cpu.mem_write(BUFFER, frame)
        assert fw.call(0x08030208, 0x20003304, BUFFER, 32) == 0
        assert fw.call(0x0801d394, PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 32) == frame
        fw.cpu.mem_write(PACKET, b"!" * 32)
        return fw.call(0x0801d398, PACKET)

    priority = b"\x5a\xa5\xee" + bytes(29)
    other = priority[:3] + b"x" + bytes(28)
    assert poll(priority) == poll(priority) == 0
    assert poll(b"\x5a\xa5\xef" + bytes(29)) == 0
    assert fw.cpu.mem_read(PACKET, 32) == b"!" * 32
    assert poll(other) == 0
    assert fw.call(0x0801d430, 1) == fw.call(0x0801d43c, 1) == 2
    ordinary = b"\x5a\xa5\xa4" + bytes(29)
    assert poll(ordinary) == 1
    assert fw.cpu.mem_read(PACKET, 32) == ordinary
    assert fw.call(0x0801d398, PACKET) == 0
    for _ in range(3):
        fw.call(0x0801d6bc)
    assert sent == [priority, other]
    print("Companion acknowledgments, repeated responses and ordinary delivery passed")


def check_reserved(fw):
    for entry in (0x08023e08, 0x08023e34):
        for op, capacity, result in ((0, 8, 0xfe), (16, 7, 0xff), (16, 8, 0)):
            fw.cpu.mem_write(PACKET, b"!" * 9)
            assert fw.call(entry, op, 0, 0, PACKET, capacity, BUFFER) == result
            size = 0 if result else 8
            assert fw.cpu.mem_read(BUFFER, 1) == bytes([size])
            assert fw.cpu.mem_read(PACKET, 9) == bytes(size) + b"!" * (9 - size)
    for enabled in (0, 1, 2, 255, 0):
        fw.call(0x08023e60, enabled)
        assert fw.call(0x08023e64) == bool(enabled)
    print("Optional diagnostic groups and dry-run mode flag passed")


def check_events(fw):
    for round_number in range(2):
        for i in range(18):
            fw.cpu.mem_write(BUFFER, bytes(range(32)))
            fw.call(0x080212bc, 1, i, 2, round_number, BUFFER if i != 3 else 0, i + 10)
        assert fw.call(0x08021358, 0, 32) == 0
        assert fw.call(0x08021358, PACKET, 31) == 0
        for i in range(2, 18):
            assert fw.call(0x08021358, PACKET, 32) == 32
            data = fw.cpu.mem_read(PACKET, 32)
            n = min(i + 10, 22) if i != 3 else 0
            assert data[:8] == bytes((90, 165, 0x36, n + 4, 1, i, 2, round_number))
            assert data[8:8+n] == bytes(range(n))
            assert data[8+n:31] == bytes(23-n)
            assert data[31] == sum(data[2:31]) & 255
        assert fw.call(0x08021358, PACKET, 32) == 0
    print("Event queue limit, 22-byte payload cap and wraparound passed")


def check_stream(fw):
    state = 0x2000687c
    now = 0xfffffff0
    fw.stub(0x08011594, lambda: now, 0)
    for length in (0, 13, 23, 27, 255):
        now = 0xfffffff0
        fw.cpu.mem_write(state, struct.pack("<BxHH2xII4HB", 1, 100, 10, 5,
                                            0, 0xffff, 4, 3, 2, length))
        assert fw.call(0x080212b0) == 1
        assert fw.call(0x080211b8, PACKET, 31) == 0
        assert fw.call(0x080211b8, PACKET, 32) == 32
        frame = fw.cpu.mem_read(PACKET, 32)
        n = max(13, min(27, length))
        assert frame[:4] == bytes([90, 165, 0x3c, n])
        assert frame[4:17] == struct.pack("<BHI3H", 0x80, 0xffff, now, 100, 2, 3)
        assert frame[17:n+4] == bytes(range(12, n-1))
        assert frame[31] == sum(frame[2:31]) & 255
        now += 9
        assert fw.call(0x080211b8, PACKET, 32) == 0
        now += 1
        assert fw.call(0x080211b8, PACKET, 32) == 32
        assert fw.cpu.mem_read(PACKET + 5, 2) == bytes(2)
        now = 5
        assert fw.call(0x080211b8, PACKET, 32) == 0
        assert fw.call(0x080212b0) == 0
    print("Test stream pacing, packet length, sequence and deadline wraparound passed")


def check_website_shortcut(fw):
    # Observe the report bytes only. No keyboard events leave the emulator.
    start, read = 0x0801d1a0, 0x0801d1c4
    now = 0xffffff00
    fw.stub(0x08011594, lambda: now, 0)
    assert not fw.call(read, PACKET)
    fw.call(start)
    keys = fw.cpu.mem_read(0x0803490c, 168)
    release = b"\x04" + bytes(13)
    previous = bytes(14)
    delays = {6: 100, 8: 80, 12: 200, 82: 150, 83: 20}
    for step in range(84):
        for _ in range(delays.get(step, 5)):
            now = (now + 1) & 0xffffffff
            assert fw.call(read, PACKET) == 1
            assert fw.cpu.mem_read(PACKET, 14) == previous
        previous = b"\x04" + keys[step*2:step*2+2] + bytes(11)
        assert fw.call(read, PACKET) == 1
        assert fw.cpu.mem_read(PACKET, 14) == previous
    for _ in range(6):
        assert fw.call(read, PACKET)
    assert not fw.call(read, PACKET)
    fw.call(start)
    now += 500
    assert fw.call(read, PACKET)
    now += 501
    assert fw.call(read, PACKET)
    assert fw.cpu.mem_read(PACKET, 14) == release and not fw.call(read, PACKET)
    print("Website shortcut key timing, tick wrap and timeout release passed")


def check_identity(fw):
    info = fw.call(0x08021ac8)
    link = fw.call(0x08021ab8)
    calls = []
    fw.stub(0x08020b40, lambda fmt, chip, found, minimum: calls.append((found, minimum)), 4)

    def read(handler, command, expected):
        assert fw.call(handler, command, 0, 0, PACKET) == 32
        frame = fw.cpu.mem_read(PACKET, 32)
        assert frame[:5] == bytes((90, 165, command, 1, 0))
        assert frame[5:31] == expected.ljust(26, b"\0")
        assert frame[31] == sum(frame[2:31]) & 255

    identity = bytearray(59)
    identity[0] = 0x82
    identity[13:19] = bytes.fromhex("287201020304")
    identity[22:26] = bytes.fromhex("05040127")
    identity[46:] = bytes(range(13))
    fw.cpu.mem_write(info, bytes(identity))
    read(0x0801def8, 15, b"\x82F5")
    read(0x0801df6c, 4, bytes(range(13)))
    identity[26:46] = b"x" * 20
    fw.cpu.mem_write(info, bytes(identity))
    read(0x0801def8, 15, b"\x82" + b"x" * 20)
    for mode in range(1, 7):
        minimum = 0x1038 if mode in (1, 3) else 0x0102
        for radio in (0, 1, minimum - 1, minimum, 0xffff):
            for transport in (0, 1, 2, 15):
                calls.clear()
                fw.cpu.mem_write(info + 19, struct.pack("<H", radio))
                fw.cpu.mem_write(link, bytes([mode, transport, 0, 0, 0, 2, 0, 99, 5]))
                result = bytearray(25)
                result[0:2] = bytes([0x82, transport if transport < 3 else 1])
                result[6:9] = b"\x45\x45\x01"
                result[10:12] = b"\x72\x28"
                result[14:16] = b"\x02\x01"
                result[18:20] = b"\x04\x03"
                result[22:25] = struct.pack(">HB", radio, 0x27)
                read(0x0801dff8, 1, result)
                assert calls == ([(radio, minimum)] if 0 < radio < minimum else [])
    print("Device ID, full-length name, version encoding and radio warnings passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    for test in (check_keyboard, check_key_events, check_snapshots, check_priority,
                 check_reserved, check_events, check_stream,
                 check_website_shortcut, check_identity):
        test(Firmware(elf))
