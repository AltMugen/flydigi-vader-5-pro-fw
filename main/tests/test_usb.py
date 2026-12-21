"""Run the offline downloader with memory-backed USB registers and no physical device."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware
from elf import field, sym

USB = 0x40005c00
PMA = 0x40006000
UID = 0x1ffff7e8
SERIAL = sym("usb_serial")
# The tests drive single stages of a control transfer, so they set the request
# and read the outcome in the one static UsbControl of usb/control.c.
CONTROL = sym("control")
DEVICE = CONTROL + field("UsbControl.device")
REPORT = sym("hid_report_buffer")


def read(fw, address, size=4):
    return int.from_bytes(fw.cpu.mem_read(address, size), "little")


def write(fw, address, value, size=4):
    fw.cpu.mem_write(address, value.to_bytes(size, "little"))


def initialize(elf):
    fw = Firmware(elf)
    fw.cpu.mem_map(0x40005000, 0x2000)
    fw.cpu.mem_map(0x1ffff000, 0x1000)
    fw.call(sym("usb_init"))
    assert fw.call(sym("usb_device")) == DEVICE
    assert read(fw, USB + 0x40) == 0xbf00
    return fw


def check_packets(fw):
    # One word in packet memory is a 16-bit value in a 32-bit bus slot.
    source = bytes(range(128))
    for size in range(65):
        padded = size + (size & 1)
        fw.cpu.mem_write(BUFFER, source)
        fw.cpu.mem_write(PMA + 64, b"\xca" * 144)
        fw.call(sym("usb_pma_write"), BUFFER, 32, size)
        sent = source[:size].ljust(padded, b"\0")
        expected = b"".join(sent[i:i+2] + b"\xca\xca" for i in range(0, padded, 2))
        assert fw.cpu.mem_read(PMA + 64, 144) == expected.ljust(144, b"\xca")
        for i in range(0, 64, 2):
            fw.cpu.mem_write(PMA + 64 + 2 * i, source[i:i+2])
        fw.cpu.mem_write(BUFFER, b"\xed" * 66)
        fw.call(sym("usb_pma_read"), BUFFER, 32, size)
        assert fw.cpu.mem_read(BUFFER, 66) == source[:padded].ljust(66, b"\xed")
    for size in range(1025):
        fw.call(sym("usb_rx_count"), 1, size)
        if size <= 62:
            encoded = ((size + 1) // 2) << 10
        else:
            encoded = 0x8000 | (((size - 1) // 32) << 10)
        assert read(fw, PMA + 28) == encoded
    print("65 packet lengths and 1,025 USB receive buffer sizes passed")


def check_descriptors(fw):
    assert fw.cpu.mem_read(SERIAL, 26)[2:].decode("utf-16-le").rstrip("\0") == "MH   "
    fw.cpu.mem_write(UID, struct.pack("<III", 0xfedcba98, 0x98765432, 0x11223344))
    fw.call(sym("usb_read_serial"))
    assert fw.cpu.mem_read(SERIAL + 2, 24).decode("utf-16-le") == "0FFEEDDC9876"

    fw.call(sym("hid_reset"))
    assert read(fw, DEVICE + field("UsbDevice.features"), 1) == 0xc0
    assert read(fw, USB + 0x4c) == 0x80
    assert read(fw, PMA) == 32 and read(fw, PMA + 8) == 96
    assert read(fw, PMA + 12) == 0x8400
    for i, length in enumerate((4, 18, 44, 26, 9)):
        write(fw, DEVICE + field("UsbDevice.value.low"), i, 1)
        assert fw.call(sym("hid_get_string"), 0) == 0
        assert read(fw, DEVICE + field("UsbDevice.transfer.remaining"), 2) == length
        descriptor = fw.call(sym("hid_get_string"), length)
        kind = 3 if i < 4 else 0x21
        assert fw.cpu.mem_read(descriptor, 2) == bytes((length, kind))
        if i == 2:
            assert fw.cpu.mem_read(descriptor + 2, length - 2).decode("utf-16-le") == "MH Offline Downloader"
    write(fw, DEVICE + field("UsbDevice.value.low"), 5, 1)
    assert fw.call(sym("hid_get_string"), 1) == 0
    write(fw, DEVICE + field("UsbDevice.transfer.offset"), 64, 2)
    assert fw.call(sym("hid_get_report_descriptor"), 0) == 0
    assert read(fw, DEVICE + field("UsbDevice.transfer.remaining"), 2) == 39
    assert fw.call(sym("hid_get_report_descriptor"), 39) == sym("hid_report_descriptor") + 64
    print("USB serial, reset, string indices and split HID descriptor passed")


def check_status(fw):
    def status(recipient):
        write(fw, DEVICE, 0x80 | recipient, 1)
        return fw.call(sym("usb_get_status"), 2)

    assert fw.call(sym("usb_get_status"), 0) == 0
    assert read(fw, DEVICE + field("UsbDevice.transfer.remaining"), 2) == 2
    for flags in range(256):
        write(fw, DEVICE + field("UsbDevice.features"), flags, 1)
        expected = ((flags & 0x20) >> 4) | ((flags & 0x40) >> 6)
        assert read(fw, status(0), 2) == expected
    assert read(fw, status(1), 2) == 0
    assert not status(3)
    for ep in range(8):
        for rx in range(4):
            for tx in range(4):
                write(fw, USB + ep * 4, ep | rx << 12 | tx << 4)
                for direction, bits in ((0, rx), (0x80, tx)):
                    write(fw, DEVICE + field("UsbDevice.index.low"), direction | ep, 1)
                    assert read(fw, status(2), 2) == (bits == 1)
    print("USB GET_STATUS device flags, interfaces and both endpoint directions passed")


def check_setup(fw):
    state = DEVICE + field("UsbDevice.state")
    fw.call(sym("hid_reset"))

    def setup(kind, request, value=0, index=0, length=0):
        packet = struct.pack("<BBHHH", kind, request, value, index, length)
        fw.cpu.mem_write(BUFFER, packet)
        fw.call(sym("usb_pma_write"), BUFFER, 96, 8)
        assert not fw.call(sym("usb_control_setup"))
        return read(fw, state, 1)

    def response(kind, request, value=0, length=1):
        assert setup(kind, request, value, length=length) in (2, 4)
        data = bytearray()
        while read(fw, state, 1) in (2, 4):
            size = read(fw, PMA + 4)
            assert 0 < size <= 64 and len(data) + size <= length
            fw.call(sym("usb_pma_read"), BUFFER, 32, size)
            data.extend(fw.cpu.mem_read(BUFFER, size))
            assert not fw.call(sym("usb_control_in"))
        assert read(fw, state, 1) == 7
        assert not fw.call(sym("usb_control_out"))
        return data

    # After reset the host requests a prefix, then assigns an address.
    assert response(0x80, 6, 0x100, 8) == bytes((18, 1, 0, 2, 0, 0, 0, 64))
    for address, index in ((128, 0), (256, 0), (1, 1)):
        assert setup(0, 5, address, index) == 8
    assert setup(0, 5, 7) == 6
    assert read(fw, USB + 0x4c) == 0x80 and not read(fw, PMA + 4)
    assert not fw.call(sym("usb_control_in"))
    assert read(fw, USB + 0x4c) == 0x87
    assert response(0x80, 6, 0x100, 64)[8:12] == bytes.fromhex("83 04 20 57")
    assert len(response(0x80, 6, 0x200, 64)) == 27
    assert response(0x80, 6, 0x300, 255) == bytes((4, 3, 9, 4))

    assert response(0x80, 8) == b"\x00"
    assert setup(0, 9, 2) == 8
    assert setup(0, 9, 1) == 6
    assert not fw.call(sym("usb_control_in"))
    assert setup(0, 5, 9) == 8  # Already configured.
    assert response(0x80, 8) == b"\x01"
    assert response(0x81, 10) == b"\x00"
    assert response(0x81, 6, 0x2200, 103) == fw.cpu.mem_read(sym("hid_report_descriptor"), 103)
    assert setup(0x80, 0, index=1, length=2) == 8
    assert response(0x80, 0, length=2) == b"\x01\x00"
    for request, status in ((3, 3), (1, 1)):
        assert setup(0, request, 1) == 6
        assert not fw.call(sym("usb_control_in"))
        assert response(0x80, 0, length=2) == bytes((status, 0))
    print("USB enumeration, configuration, report descriptor and remote wakeup passed")


def check_control(fw):
    state, transfer = DEVICE + field("UsbDevice.state"), DEVICE + field("UsbDevice.transfer")
    ep0_tx, ep0_rx = CONTROL + field("UsbControl.ep0_tx"), CONTROL + field("UsbControl.ep0_rx")
    fw.call(sym("hid_reset"))
    for count in (0, 1, 8):
        write(fw, sym("usb_limits"), count, 1)
        for ep in range(8):
            write(fw, USB + ep * 4, 0xaf70)
        for address in (1, 7, 127):
            fw.cpu.mem_write(DEVICE, bytes([0, 5, 0, address]))
            write(fw, state, 6, 1)
            assert not fw.call(sym("usb_control_in"))
            assert read(fw, USB + 0x4c) == 0x80 | address
            for ep in range(8):
                expected = 0x8f80 | ep if ep < count else 0xaf70
                assert read(fw, USB + 4 * ep) == expected

    payload = bytes(range(64))
    fw.cpu.mem_write(BUFFER, payload)
    fw.call(sym("usb_pma_write"), BUFFER, 96, 64)
    # The report buffer has to begin with the ID of the request.
    write(fw, DEVICE + field("UsbDevice.value.low"), 0xcc, 1)
    for length in (0, 1, 2, 62, 63, 64, 65, 127, 128):
        fw.cpu.mem_write(REPORT, b"\xcc" * 72)
        write(fw, state, 3 if length >= 64 else 5, 1)
        fw.cpu.mem_write(transfer, struct.pack("<HHHxxI", length, 4, 64, sym("hid_report_data") | 1))
        assert not fw.call(sym("usb_control_out"))
        size = min(length, 64)
        assert read(fw, transfer, 2) == length - size
        assert read(fw, transfer + field("UsbTransfer.offset"), 2) == 4 + size
        assert read(fw, state, 1) == (6 if length <= 64 else 5 if length < 128 else 3)
        padded = (size + 1) & ~1
        assert fw.cpu.mem_read(REPORT, 72) == (b"\xcc" * 4 + payload[:padded]).ljust(72, b"\xcc")
        assert read(fw, ep0_tx, 2) == 0x30
        assert read(fw, PMA + 4) == 0
    for initial in (0, 1, 2, 4, 7, 8, 9):
        write(fw, state, initial, 1)
        assert not fw.call(sym("usb_control_out"))
        assert read(fw, state, 1) == (7 if initial == 7 else 8)
        assert read(fw, ep0_rx, 2) == (0x2000 if initial == 7 else 0x1000)
        assert read(fw, ep0_tx, 2) == 0x10
    print("USB address acknowledgement, OUT packet sizes and control stalls passed")


def check_control_in(fw):
    state, transfer = DEVICE + field("UsbDevice.state"), DEVICE + field("UsbDevice.transfer")
    need_zero, ep0_tx = CONTROL + field("UsbControl.need_zero"), CONTROL + field("UsbControl.ep0_tx")
    fw.call(sym("hid_reset"))
    for length in (1, 63, 64, 65, 103):
        write(fw, state, 2, 1)
        write(fw, need_zero, int(length == 64), 1)
        fw.cpu.mem_write(transfer, struct.pack("<HHHxxI", length, 0, 64, sym("hid_get_report_descriptor") | 1))
        offset = 0
        while offset < length:
            assert not fw.call(sym("usb_control_in"))
            size = min(64, length - offset)
            assert read(fw, PMA + 4) == size
            assert read(fw, ep0_tx, 2) == 0x30
            fw.call(sym("usb_pma_read"), BUFFER, 32, size)
            assert fw.cpu.mem_read(BUFFER, size) == fw.cpu.mem_read(sym("hid_report_descriptor") + offset, size)
            offset += size
            assert read(fw, transfer, 2) == length - offset
            assert read(fw, transfer + field("UsbTransfer.offset"), 2) == offset
            assert read(fw, state, 1) == (4 if offset == length else 2)
        if length == 64:
            assert not fw.call(sym("usb_control_in"))
            assert read(fw, state, 1) == 4 and not read(fw, need_zero, 1)
            assert read(fw, PMA + 4) == 0 and read(fw, ep0_tx, 2) == 0x30
        assert not fw.call(sym("usb_control_in"))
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
    fw.stub(sym("FLASH_Unlock"), lambda: events.append("unlock"), 0)
    fw.stub(sym("FLASH_Lock"), lambda: events.append("lock"), 0)
    fw.stub(sym("FLASH_ClearFlag"), lambda flags: events.append(flags), 1)

    def erase(address):
        events.append(address)
        return status.pop(0)

    def wait(timeout):
        assert timeout == 0x70000000
        events.append("program" if read(fw, control) & 1 else "ready")
        return status.pop(0)

    fw.stub(sym("FLASH_ErasePage"), erase, 1)
    fw.stub(sym("FLASH_WaitForLastOperation"), wait, 1)
    flags = [0x34, 0x80000034]
    payload = bytes(range(1, 65))
    fw.cpu.mem_write(BUFFER + 1, payload)
    for length in (0, 1, 2, 3, 60):
        words = (length + 1) // 2
        for fail in range(words + 2):
            events.clear()
            fw.cpu.mem_write(slot, b"\xff" * 64)
            status[:] = [4] * fail + ([5] if fail <= words else [])
            assert fw.call(sym("image_write"), 1, 2, BUFFER + 1, length) == (fail > words)
            count = min(fail, words)
            assert not status and not read(fw, control) & 1
            assert events == ["unlock", *flags, "ready"] + ["program"] * count + ["lock"]
            assert fw.cpu.mem_read(slot, 64) == (b"\xff\xff" + payload[:2*count]).ljust(64, b"\xff")

    for result in (4, 5):
        events.clear()
        status[:] = [result] + ([4] * 6 if result == 4 else [])
        assert fw.call(sym("image_metadata"), 1, BUFFER + 1, 12) == (result == 4)
        expected = ["unlock", *flags, metadata]
        if result == 4:
            expected += flags + ["program"] * 6
            assert fw.cpu.mem_read(metadata, 12) == payload[:12]
        assert events == expected + ["lock"] and not status
    events.clear()
    status[:] = [4, 4]
    assert fw.call(sym("image_erase"), 1, 0x800, 0x800)
    assert events == ["unlock", *flags, slot, slot + 0x1000, "lock"]

    # The host chooses the offset and the size. Nothing outside the slot is touched:
    # not the application below it (an offset that wraps), nor the page after it.
    size, wrap = 0x40000, 2**32 - (slot - 0x08005000)
    events.clear()
    for offset, length in ((wrap, 60), (size - 58, 60), (size + 1, 0)):
        assert not fw.call(sym("image_write"), 1, offset, BUFFER + 1, length)
    for offset, length in ((wrap, 0x1000), (size - 0x1000, 0x1001), (size + 1, 0), (0, size + 1)):
        assert not fw.call(sym("image_erase"), 1, offset, length)
    assert not events
    status[:] = [4]
    assert fw.call(sym("image_erase"), 1, size - 0x1000, 0x1000)
    assert events == ["unlock", *flags, slot + size - 0x1000, "lock"]
    events.clear()
    status[:] = [4] * 31
    assert fw.call(sym("image_write"), 1, size - 60, BUFFER + 1, 60)
    assert fw.cpu.mem_read(slot + size - 60, 60) == payload[:60]

    # Report 2 carries at most 60 bytes, and reads stay inside the slot too.
    events.clear()
    write_image, read_image, set_position = sym("write_image"), sym("read_image"), sym("set_position")
    fw.cpu.mem_write(BUFFER, struct.pack("<IB3x", 0, 0))
    fw.call(set_position, BUFFER)
    fw.cpu.mem_write(BUFFER, struct.pack("<H", 61) + payload[:62])
    assert not fw.call(write_image, BUFFER) and not events
    for offset, count in ((size - 60, 60), (size - 59, 0), (wrap, 0)):
        fw.cpu.mem_write(BUFFER, struct.pack("<IB3x", offset, 0))
        fw.call(set_position, BUFFER)
        fw.cpu.mem_write(BUFFER, bytes(62))
        fw.call(read_image, BUFFER)
        assert read(fw, BUFFER, 2) == count
        assert (fw.cpu.mem_read(BUFFER + 2, 60) == payload[:60]) == bool(count)
    print("Emulated flash halfwords, timeouts, metadata and erase boundary passed")


def check_update(fw, binary):
    # Send this very image through the loader the way the flasher does: rewind, erase
    # for the image's length, write 60-byte chunks, read them back, write the record.
    slot, size, metadata = 0x08040000, 0x40000, 0x08004000
    fw.cpu.mem_map(slot, size + 0x1000)
    fw.cpu.mem_protect(metadata, 0x1000)
    fw.cpu.mem_map(0x40022000, 0x1000)
    fw.cpu.mem_write(slot, b"\x5a" * (size + 0x1000))
    erased = []

    def erase(address):
        erased.append(address)
        fw.cpu.mem_write(address, b"\xff" * 0x1000)
        return 4

    for name in ("FLASH_Unlock", "FLASH_Lock"):
        fw.stub(sym(name), lambda: None, 0)
    fw.stub(sym("FLASH_ClearFlag"), lambda flags: None, 1)
    fw.stub(sym("FLASH_ErasePage"), erase, 1)
    fw.stub(sym("FLASH_WaitForLastOperation"), lambda timeout: 4, 1)
    buffer, pending = sym("hid_report_buffer"), sym("hid_pending_request")

    def setup(kind, request, report, length):
        write(fw, DEVICE + field("UsbDevice.request_type"), kind, 1)
        write(fw, DEVICE + field("UsbDevice.value.low"), report, 1)
        write(fw, DEVICE + field("UsbDevice.value.high"), 3, 1)
        write(fw, DEVICE + field("UsbDevice.length"), length, 2)
        return fw.call(sym("hid_data_setup"), request)

    def send(report):
        # The flasher pads every feature report to 63 bytes.
        assert setup(0x21, 9, report[0], 63) == 0
        fw.cpu.mem_write(buffer, report.ljust(63, b"\0"))
        fw.call(sym("hid_status_in"))
        assert not read(fw, pending, 1)

    def get(index):
        assert setup(0xa1, 1, (index + 1) // 2, 63) == 0
        return bytes(fw.cpu.mem_read(buffer + 1, 62))

    # A request is refused at SETUP when its length cannot be right: longer than the
    # buffer, which includes the 0xffff that would lock endpoint 0, or shorter than
    # the report, which would run the handler on the previous report's bytes.
    for report, body in enumerate((8, 62, 12, 4, 4), 1):
        for length in (1, body, body + 1, 63, 128, 129, 0xffff):
            write(fw, pending, 0, 1)
            accepted = body < length <= 128
            assert (setup(0x21, 9, report, length) == 0) == accepted
            assert read(fw, pending, 1) == (9 if accepted else 0)
    for report in (0, 6):
        assert setup(0x21, 9, report, 63)
    # Reports 4 and 5 are only sent by the host.
    for report in (0, 4, 5, 6):
        assert setup(0xa1, 1, report, 63)
    for length in (129, 0xffff):
        assert setup(0xa1, 1, 2, length)
    write(fw, pending, 0, 1)

    rewind = bytes([1]) + bytes(8)
    send(rewind)
    send(bytes([4]) + struct.pack("<I", len(binary)))
    pages = -(-len(binary) // 0x1000)
    # The erase includes the page that starts where the image ends, as the factory loader does.
    assert erased in ([slot + 0x1000 * i for i in range(pages + extra)] for extra in (0, 1))
    for at in range(0, len(binary), 60):
        chunk = binary[at:at + 60]
        send(bytes([2, len(chunk), 0]) + chunk.ljust(60, b"\0"))
    send(rewind)
    for at in range(0, len(binary), 60):
        reply = get(3)
        assert reply[:2] == bytes([60, 0]) and reply[2:].startswith(binary[at:at + 60]), hex(at)
    record = struct.pack("<3I", 0xa5a5a5a5, 0x12345678, len(binary))
    send(bytes([3]) + record)
    assert get(5)[:12] == record and erased[-1] == metadata
    assert fw.cpu.mem_read(slot, len(binary)) == binary
    # Nothing but the slot and its record was erased, and the page after the slot is intact.
    assert all(slot <= page < slot + size for page in erased[:-1])
    assert fw.cpu.mem_read(slot + size, 0x1000) == b"\x5a" * 0x1000
    print(f"Loader session with this {len(binary)}-byte image: erase, write, readback and record passed")


def check_resume(fw):
    # Simulate a reset flag during suspend. The bus is memory-backed,
    # so separate endpoint values also detect a wrong register stride.
    for ep in range(8):
        write(fw, USB + ep * 4, 0xa5a50080 + ep)
    write(fw, USB + 0x44, 0x400)
    fw.call(sym("usb_suspend"))
    assert [read(fw, USB + i * 4) for i in range(8)] == list(range(128, 136))
    assert read(fw, USB + 0x40) == 0xbf0c
    fw.call(sym("usb_resume"), 0)
    assert read(fw, USB + 0x40) == 0xbf00
    for event, start in ((1, 1), (2, 3)):
        fw.call(sym("usb_resume"), event)
        for tick in range(1, start + 12):
            write(fw, USB + 0x44, 0x100)
            fw.call(sym("usb_interrupt"))
            assert bool(read(fw, USB + 0x40) & 0x10) == (start <= tick < start + 10)
    print("USB suspend, endpoint restoration and both timed resume paths passed")


def check_priorities(elf):
    # The interrupt priorities while the firmware runs, as the factory image
    # leaves them: one byte per interrupt, read with two bits of pre-emption
    # priority. They do not depend on the order in which the drivers start.
    scs, aircr, priorities = 0xe000e000, 0xe000ed0c, 0xe000e400
    expected = {"USART3": (39, 0x00), "USART1": (37, 0xa0), "USB": (20, 0x80),
                "USB wake-up": (42, 0x00), "TIM6": (54, 0x00)}
    starts = [
        ("uart1_init", 115200), ("uart3_init", 1500000), ("usb_hardware_init",),
        ("tick_timer_init", 3),
    ]
    for order in (starts, starts[::-1]):
        fw = Firmware(elf)
        for base, size in ((scs, 0x1000), (0x40000000, 0x8000), (0x40010000, 0x4000),
                           (0x40020000, 0x2000), (0x42420000, 0x1000), (0x1ffff000, 0x1000)):
            fw.cpu.mem_map(base, size)
        fw.call(sym("irq_init"))
        for name, *args in order:
            fw.call(sym(name), *args, limit=200000)
        assert read(fw, aircr) & 0x700 == 0x500
        for irq, value in expected.values():
            assert read(fw, priorities + irq, 1) == value, hex(read(fw, priorities + irq, 1))
    print("Interrupt priorities under one grouping, whatever the order of the drivers, passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    check_priorities(image)
    check_packets(initialize(image))
    check_descriptors(initialize(image))
    check_status(initialize(image))
    check_setup(initialize(image))
    check_control(initialize(image))
    check_control_in(initialize(image))
    check_image(initialize(image))
    check_update(initialize(image), Path(sys.argv[1]).with_suffix(".bin").read_bytes())
    check_resume(initialize(image))
