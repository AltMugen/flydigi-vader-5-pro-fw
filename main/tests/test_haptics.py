"""Exercise motor requests and feedback counters with the hardware calls intercepted."""
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware


def check_counters(fw):
    fw.stub(0x08019d70, lambda side: (0xa3, 0xf4)[side], 1)
    fw.stub(0x08019d8c, lambda side: (0x31, 0x82)[side], 1)
    assert fw.call(0x0801a73c, 0) == 0
    fw.cpu.mem_write(BUFFER, b"\x00\xff\x80\x81\x7f\x70")
    for i in range(260):
        fw.call(0x0801a5b8, 3, 4, 1, 2, BUFFER, BUFFER + 1, BUFFER + 2, BUFFER + 4, 2)
        fw.call(0x0801a718, 1)
    # Unknown modes and absent sample arrays leave all peaks and bins untouched.
    fw.call(0x0801a5b8, 5, 255, 3, 4, 0, 0, 0, 0, 2)
    fw.call(0x0801a5b8, 0, 0, 0, 0, BUFFER, BUFFER, BUFFER, BUFFER, 0)
    fw.call(0x0801a718, 0)
    fw.cpu.mem_write(BUFFER, b"\xcc" * 25)
    assert fw.call(0x0801a73c, BUFFER) == 24
    assert fw.cpu.mem_read(BUFFER, 25) == bytes((
        1, 0, 0, 255, 0, 1, 0, 0, 0, 255,
        1, 255, 0, 1, 0, 255, 255, 1, 128, 127, 1, 16, 0x34, 0x12, 0xcc,
    ))
    print("Four motor histograms, saturation, signed peaks and report packing passed")


def check_pulses(fw):
    events = []
    fw.stub(0x0801a23c, lambda group: events.append(group), 1)
    fw.stub(0x0801c190, lambda left, right: events.append((left, right)), 2)
    fw.stub(0x0801c688, lambda: events.append("stop"), 0)

    def pulse(kind, left=0, right=0):
        words = struct.unpack("<III", struct.pack("<BBBxHHB3x", kind, left, right, 40, 60, 3))
        fw.call(0x0801a2d0, *words)

    fw.call(0x0801a2bc, 1)
    fw.call(0x0801a2bc, 2)
    pulse(0, 44, 55)
    pulse(0, 77, 88)
    fw.call(0x0801a2fc)
    fw.call(0x0801a2fc)
    assert events == [2, (77, 88)]
    pulse(2)
    fw.call(0x0801a2fc)
    assert fw.call(0x0801a228)
    pulse(0, 5, 7)
    fw.call(0x0801a2fc)
    assert events[-1] == (190, 200)
    pulse(3)
    fw.call(0x0801a2fc)
    pulse(1)
    fw.call(0x0801a2fc)
    assert not fw.call(0x0801a228)
    assert events == [2, (77, 88), (190, 200), (165, 171), "stop"]
    print("Profile refresh, pulse order, replacement, lock and cancellation passed")


if __name__ == "__main__":
    elf = Path(sys.argv[1]).read_bytes()
    check_counters(Firmware(elf))
    check_pulses(Firmware(elf))
