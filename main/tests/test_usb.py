"""Run the offline downloader with memory-backed USB registers and no physical device."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

USB = 0x40005c00
PMA = 0x40006000
UID = 0x1ffff7e8
SERIAL = 0x200031e8
DEVICE = 0x20004bc8
REPORT = 0x20004bfc


def read(fw, address, size=4):
    return int.from_bytes(fw.cpu.mem_read(address, size), "little")


def write(fw, address, value, size=4):
    fw.cpu.mem_write(address, value.to_bytes(size, "little"))


def initialize(elf):
    fw = Firmware(elf)
    fw.cpu.mem_map(0x40005000, 0x2000)
    fw.cpu.mem_map(0x1ffff000, 0x1000)
    fw.call(0x0801686c)
    assert read(fw, 0x20004bec) == DEVICE
    assert read(fw, USB + 0x40) == 0xbf00
    return fw


def check_packets(fw):
    # One word in packet memory is a 16-bit value in a 32-bit bus slot.
    source = bytes(range(128))
    for size in range(65):
        padded = size + (size & 1)
        fw.cpu.mem_write(BUFFER, source)
        fw.cpu.mem_write(PMA + 64, b"\xca" * 144)
        fw.call(0x08016a7c, BUFFER, 32, size)
        expected = b"".join(source[i:i+2] + b"\xca\xca" for i in range(0, padded, 2))
        assert fw.cpu.mem_read(PMA + 64, 144) == expected.ljust(144, b"\xca")
        fw.cpu.mem_write(BUFFER, b"\xed" * 66)
        fw.call(0x08016a9c, BUFFER, 32, size)
        assert fw.cpu.mem_read(BUFFER, 66) == source[:padded].ljust(66, b"\xed")
    for size in range(1025):
        fw.call(0x08016c68, 1, size)
        if size <= 62:
            encoded = ((size + 1) // 2) << 10
        else:
            encoded = 0x8000 | (((size - 1) // 32) << 10)
        assert read(fw, PMA + 28) == encoded
    print("65 packet lengths and 1,025 USB receive buffer sizes passed")


def check_descriptors(fw):
    assert fw.cpu.mem_read(SERIAL, 26)[2:].decode("utf-16-le").rstrip("\0") == "MH   "
    fw.cpu.mem_write(UID, struct.pack("<III", 0xfedcba98, 0x98765432, 0x11223344))
    fw.call(0x08016cd4)
    assert fw.cpu.mem_read(SERIAL + 2, 24).decode("utf-16-le") == "0FFEEDDC9876"

    fw.call(0x08016f7c)
    assert read(fw, DEVICE + 9, 1) == 0xc0
    assert read(fw, USB + 0x4c) == 0x80
    assert read(fw, PMA) == 32 and read(fw, PMA + 8) == 96
    assert read(fw, PMA + 12) == 0x8400
    for i, length in enumerate((4, 18, 44, 26, 9)):
        write(fw, DEVICE + 3, i, 1)
        assert fw.call(0x08017004, 0) == 0
        assert read(fw, DEVICE + 16, 2) == length
        descriptor = fw.call(0x08017004, length)
        kind = 3 if i < 4 else 0x21
        assert fw.cpu.mem_read(descriptor, 2) == bytes((length, kind))
        if i == 2:
            assert fw.cpu.mem_read(descriptor + 2, length - 2).decode("utf-16-le") == "MH Offline Downloader"
    write(fw, DEVICE + 3, 5, 1)
    assert fw.call(0x08017004, 1) == 0
    write(fw, DEVICE + 18, 64, 2)
    assert fw.call(0x08017024, 0) == 0
    assert read(fw, DEVICE + 16, 2) == 39
    assert fw.call(0x08017024, 39) == 0x08030d08 + 64
    print("USB serial, reset, string indices and split HID descriptor passed")


def check_status(fw):
    def status(recipient):
        write(fw, DEVICE, 0x80 | recipient, 1)
        return fw.call(0x08015f68, 2)

    assert fw.call(0x08015f68, 0) == 0
    assert read(fw, DEVICE + 16, 2) == 2
    for flags in range(256):
        write(fw, DEVICE + 9, flags, 1)
        expected = ((flags & 0x20) >> 4) | ((flags & 0x40) >> 6)
        assert read(fw, status(0), 2) == expected
    assert read(fw, status(1), 2) == 0
    assert not status(3)
    for ep in range(8):
        for rx in range(4):
            for tx in range(4):
                write(fw, USB + ep * 4, ep | rx << 12 | tx << 4)
                for direction, bits in ((0, rx), (0x80, tx)):
                    write(fw, DEVICE + 5, direction | ep, 1)
                    assert read(fw, status(2), 2) == (bits == 1)
    print("USB GET_STATUS device flags, interfaces and both endpoint directions passed")


def check_setup(fw):
    state = DEVICE + 8
    fw.call(0x08016f7c)

    def setup(kind, request, value=0, index=0, length=0):
        packet = struct.pack("<BBHHH", kind, request, value, index, length)
        fw.cpu.mem_write(BUFFER, packet)
        fw.call(0x08016a7c, BUFFER, 96, 8)
        assert not fw.call(0x080162a4)
        return read(fw, state, 1)

    def response(kind, request, value=0, length=1):
        assert setup(kind, request, value, length=length) in (2, 4)
        data = bytearray()
        while read(fw, state, 1) in (2, 4):
            size = read(fw, PMA + 4)
            assert 0 < size <= 64 and len(data) + size <= length
            fw.call(0x08016a9c, BUFFER, 32, size)
            data.extend(fw.cpu.mem_read(BUFFER, size))
            assert not fw.call(0x08016628)
        assert read(fw, state, 1) == 7
        assert not fw.call(0x08016704)
        return data

    # After reset the host requests a prefix, then assigns an address.
    assert response(0x80, 6, 0x100, 8) == bytes((18, 1, 0, 2, 0, 0, 0, 64))
    for address, index in ((128, 0), (256, 0), (1, 1)):
        assert setup(0, 5, address, index) == 8
    assert setup(0, 5, 7) == 6
    assert read(fw, USB + 0x4c) == 0x80 and not read(fw, PMA + 4)
    assert not fw.call(0x08016628)
    assert read(fw, USB + 0x4c) == 0x87
    assert response(0x80, 6, 0x100, 64)[8:12] == bytes.fromhex("83 04 20 57")
    assert len(response(0x80, 6, 0x200, 64)) == 27
    assert response(0x80, 6, 0x300, 255) == bytes((4, 3, 9, 4))

    assert response(0x80, 8) == b"\x00"
    assert setup(0, 9, 2) == 8
    assert setup(0, 9, 1) == 6
    assert not fw.call(0x08016628)
    assert setup(0, 5, 9) == 8  # Already configured.
    assert response(0x80, 8) == b"\x01"
    assert response(0x81, 10) == b"\x00"
    assert response(0x81, 6, 0x2200, 103) == fw.cpu.mem_read(0x08030d08, 103)
    assert setup(0x80, 0, index=1, length=2) == 8
    assert response(0x80, 0, length=2) == b"\x01\x00"
    for request, status in ((3, 3), (1, 1)):
        assert setup(0, request, 1) == 6
        assert not fw.call(0x08016628)
        assert response(0x80, 0, length=2) == bytes((status, 0))
    print("USB enumeration, configuration, report descriptor and remote wakeup passed")


def check_control(fw):
    state, transfer = DEVICE + 8, DEVICE + 16
    ep0_tx, ep0_rx = 0x20004bf2, 0x20004bf4
    fw.call(0x08016f7c)
    for count in (0, 1, 8):
        write(fw, 0x200032d0, count, 1)
        for ep in range(8):
            write(fw, USB + ep * 4, 0xaf70)
        for address in (1, 7, 127):
            fw.cpu.mem_write(DEVICE, bytes([0, 5, 0, address]))
            write(fw, state, 6, 1)
            assert not fw.call(0x08016628)
            assert read(fw, USB + 0x4c) == 0x80 | address
            assert read(fw, 0x20004ca4) == 4
            for ep in range(8):
                expected = 0x8f80 | ep if ep < count else 0xaf70
                assert read(fw, USB + 4 * ep) == expected

    payload = bytes(range(64))
    fw.cpu.mem_write(BUFFER, payload)
    fw.call(0x08016a7c, BUFFER, 96, 64)
    for length in (0, 1, 2, 62, 63, 64, 65, 127, 128):
        fw.cpu.mem_write(REPORT, b"\xcc" * 64)
        write(fw, state, 3 if length >= 64 else 5, 1)
        fw.cpu.mem_write(transfer, struct.pack("<HHHxxI", length, 4, 64, 0x08017075))
        assert not fw.call(0x08016704)
        size = min(length, 64)
        assert read(fw, transfer, 2) == length - size
        assert read(fw, transfer + 2, 2) == 4 + size
        assert read(fw, state, 1) == (6 if length <= 64 else 5 if length < 128 else 3)
        padded = (size + 1) & ~1
        assert fw.cpu.mem_read(REPORT, 64) == payload[:padded].ljust(64, b"\xcc")
        assert read(fw, ep0_tx, 2) == 0x30
        assert read(fw, PMA + 4) == 0
    for initial in (0, 1, 2, 4, 7, 8, 9):
        write(fw, state, initial, 1)
        assert not fw.call(0x08016704)
        assert read(fw, state, 1) == (7 if initial == 7 else 8)
        assert read(fw, ep0_rx, 2) == (0x2000 if initial == 7 else 0x1000)
        assert read(fw, ep0_tx, 2) == 0x10
    print("USB address acknowledgement, OUT packet sizes and control stalls passed")


def check_control_in(fw):
    state, transfer = DEVICE + 8, DEVICE + 16
    need_zero, ep0_tx = 0x20004bbc, 0x20004bf2
    fw.call(0x08016f7c)
    for length in (1, 63, 64, 65, 103):
        write(fw, state, 2, 1)
        write(fw, need_zero, int(length == 64), 1)
        fw.cpu.mem_write(transfer, struct.pack("<HHHxxI", length, 0, 64, 0x08017025))
        offset = 0
        while offset < length:
            assert not fw.call(0x08016628)
            size = min(64, length - offset)
            assert read(fw, PMA + 4) == size
            assert read(fw, ep0_tx, 2) == 0x30
            fw.call(0x08016a9c, BUFFER, 32, size)
            assert fw.cpu.mem_read(BUFFER, size) == fw.cpu.mem_read(0x08030d08 + offset, size)
            offset += size
            assert read(fw, transfer, 2) == length - offset
            assert read(fw, transfer + 2, 2) == offset
            assert read(fw, state, 1) == (4 if offset == length else 2)
        if length == 64:
            assert not fw.call(0x08016628)
            assert read(fw, state, 1) == 4 and not read(fw, need_zero, 1)
            assert read(fw, PMA + 4) == 0 and read(fw, ep0_tx, 2) == 0x30
        assert not fw.call(0x08016628)
        assert read(fw, state, 1) == 7 and read(fw, ep0_tx, 2) == 0x10
    print("USB IN packet boundaries, descriptor offsets and zero-length termination passed")


def check_image(fw):
    # Keep the inactive slot and flash controller entirely in emulated memory.
    slot, metadata, control = 0x08040000, 0x08004000, 0x40022010
    fw.cpu.mem_map(slot, 0x40000)
    fw.cpu.mem_protect(metadata, 0x1000)
    fw.cpu.mem_map(0x40022000, 0x1000)
    events = []
    status = []
    fw.stub(0x08010494, lambda: events.append("unlock"), 0)
    fw.stub(0x080104b0, lambda: events.append("lock"), 0)
    fw.stub(0x080109ac, lambda flags: events.append(flags), 1)

    def erase(address):
        events.append(address)
        return status.pop(0)

    def wait(timeout):
        assert timeout == 0x70000000
        events.append("program" if read(fw, control) & 1 else "ready")
        return status.pop(0)

    fw.stub(0x080104c8, erase, 1)
    fw.stub(0x080109bc, wait, 1)
    flags = [0x34, 0x80000034]
    payload = bytes(range(1, 65))
    fw.cpu.mem_write(BUFFER + 1, payload)
    for length in (0, 1, 2, 3, 60):
        words = (length + 1) // 2
        for fail in range(words + 2):
            events.clear()
            fw.cpu.mem_write(slot, b"\xff" * 64)
            status[:] = [4] * fail + ([5] if fail <= words else [])
            assert fw.call(0x080172c0, 1, 2, BUFFER + 1, length) == (fail <= words)
            count = min(fail, words)
            assert not status and not read(fw, control) & 1
            assert events == ["unlock", *flags, "ready"] + ["program"] * count + ["lock"]
            assert fw.cpu.mem_read(slot, 64) == (b"\xff\xff" + payload[:2*count]).ljust(64, b"\xff")

    for result in (4, 5):
        events.clear()
        status[:] = [result] + ([4] * 6 if result == 4 else [])
        assert fw.call(0x08017344, 1, BUFFER + 1, 12) == (result != 4)
        expected = ["unlock", *flags, metadata]
        if result == 4:
            expected += flags + ["program"] * 6
            assert fw.cpu.mem_read(metadata, 12) == payload[:12]
        assert events == expected + ["lock"] and not status
    events.clear()
    status[:] = [4, 4]
    assert not fw.call(0x0801725c, 1, 0x800, 0x800)
    assert events == ["unlock", *flags, slot, slot + 0x1000, "lock"]
    print("Emulated flash halfwords, timeouts, metadata and erase boundary passed")


def check_resume(fw):
    # Simulate a reset flag during suspend. The bus is memory-backed,
    # so separate endpoint values also detect a wrong register stride.
    for ep in range(8):
        write(fw, USB + ep * 4, 0xa5a50080 + ep)
    write(fw, USB + 0x44, 0x400)
    fw.call(0x080170d8)
    assert [read(fw, USB + i * 4) for i in range(8)] == list(range(128, 136))
    assert read(fw, USB + 0x40) == 0xbf0c
    fw.call(0x0801716c, 0)
    assert read(fw, USB + 0x40) == 0xbf00
    for event, start in ((1, 1), (2, 3)):
        fw.call(0x0801716c, event)
        for tick in range(1, start + 12):
            write(fw, USB + 0x44, 0x100)
            fw.call(0x08016db0)
            assert bool(read(fw, USB + 0x40) & 0x10) == (start <= tick < start + 10)
    print("USB suspend, endpoint restoration and both timed resume paths passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    check_packets(initialize(image))
    check_descriptors(initialize(image))
    check_status(initialize(image))
    check_setup(initialize(image))
    check_control(initialize(image))
    check_control_in(initialize(image))
    check_image(initialize(image))
    check_resume(initialize(image))
