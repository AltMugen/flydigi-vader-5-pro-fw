"""Offline receiver behavior on synthetic radio frames and USB registers.

Compare the factory file and linked ELF, including the order of writes. The
DMA and radio start calls are recorded without modeling hardware or timing.
"""

import struct
from itertools import product

from match import ELF, TARGET, elf_rows, read_object
from test_selector import Routine, images, u, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0

IO = 0x800000
RAM = 0x840000
EP3_DATA = IO + 0x11B
EP3_CTRL = IO + 0x123
SLOT_BYTES = 80
ELF_BYTES = ELF.read_bytes()
# TC32 function symbols carry a low tag bit. Data addresses can be odd.
ADDRESS = {
    name: (addr & ~1 if addr < RAM else addr)
    for name, addr, size, _ in read_object(ELF_BYTES)[1] if name and size
}


def offset(name):
    address = ADDRESS[name]
    assert RAM <= address < RAM + 0x4000
    return address - RAM


def initial():
    state = bytearray(0x4000)
    for _, vma, _, data in elf_rows(ELF_BYTES):
        if RAM <= vma < RAM + len(state):
            state[vma - RAM : vma - RAM + len(data)] = data
    state[offset("usb_enabled")] = 1
    state[offset("reply_size")] = 3
    return state


class Receiver(Routine):
    def __init__(self, rom, entry):
        super().__init__(rom, ADDRESS[entry])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc == ADDRESS["rf_rx_buffer_set"]:
            self.calls.append(("rx", *(c.reg_read(UC_ARM_REG_R0 + i) for i in range(3))))
        elif pc == ADDRESS["start_response"]:
            self.calls.append(("tx", c.reg_read(UC_ARM_REG_R0)))
        elif pc == ADDRESS["__udivsi3"]:
            a, b = (c.reg_read(UC_ARM_REG_R0 + i) for i in range(2))
            c.reg_write(UC_ARM_REG_R0, a // b)
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def invoke(self, ram, args, tick, busy):
        self.calls = []
        self.c.mem_write(IO, bytes(0x2000))
        self.c.mem_write(IO + 0x10B, b"\x01")
        self.c.mem_write(EP3_CTRL, bytes([busy]))
        self.c.mem_write(IO + 0x740, struct.pack("<I", tick))
        for i, value in enumerate(args[1:], 1):
            self.c.reg_write(UC_ARM_REG_R0 + i, value)
        writes, state = self.call(bytes(ram), args[0] if args else 0)
        return state, writes, self.calls


class Trace:
    def __init__(self):
        self.roms = images()
        self.runners = {}
        self.count = 0

    def run(self, name, ram, *args, tick=0, busy=False):
        if name not in self.runners:
            self.runners[name] = [Receiver(rom, name) for rom in self.roms]
        stock, built = [r.invoke(ram, args, tick, busy) for r in self.runners[name]]
        assert stock == built, (name, self.count)
        self.count += 1
        state, writes, calls = built
        ram[:len(state)] = state
        return writes, calls


def receive(trace, ram, body, kind=2, *, bad_crc=False, bad_length=False):
    """Populate a DMA slot with synthetic B80 length, RSSI and CRC metadata."""
    index = struct.unpack_from("<I", ram, offset("slot"))[0]
    assert index in (0, 1)
    slot = offset("slots") + SLOT_BYTES * index
    length = 1 + len(body)
    size = length + 11 + int(bad_length)
    ram[slot : slot + SLOT_BYTES] = bytes(SLOT_BYTES)
    struct.pack_into("<IBB", ram, slot, size, length, kind)
    ram[slot + 6 : slot + 6 + len(body)] = body
    ram[slot + size + 2] = 90
    ram[slot + size + 3] = int(bad_crc)
    _, calls = trace.run("rx_done", ram)
    other = index ^ 1
    assert calls[0] == ("rx", ADDRESS["slots"] + SLOT_BYTES * other, SLOT_BYTES, 0)
    assert struct.unpack_from("<I", ram, offset("slot"))[0] == other
    assert struct.unpack_from("<I", ram, offset("frame"))[0] == RAM + slot
    assert ram[slot] == 1
    return calls[1:]


def usb(trace, ram, busy=False):
    writes, _ = trace.run("service_input", ram, busy=busy)
    payload = bytes(value for address, _, value in writes if address == EP3_DATA)
    ack = [value for address, _, value in writes if address == EP3_CTRL]
    assert ack == ([1] if payload else [])
    return payload


def forwarding(trace):
    report = b"\x5a\xa5\xef" + bytes(range(3, 31))
    for crc, length, checksum, busy, fast in product((False, True), repeat=5):
        ram = initial()
        packet = report + bytes([(sum(report[2:]) + checksum) & 255])
        calls = receive(trace, ram, packet + b"\0\0", 0x82 if fast else 2,
                        bad_crc=crc, bad_length=length)
        valid = not (crc or length)
        assert len(calls) == int(valid)
        assert ram[offset("rx_bad_checksums")] == int(not valid)
        assert ram[offset("ef_pending")] == int(valid)
        assert ram[offset("fast_frames" if fast else "normal_frames")] == int(valid)
        # EF has no application checksum gate. A busy EP3 consumes the flag.
        assert usb(trace, ram, busy) == (packet if valid and not busy else b"")
        assert ram[offset("ef_pending")] == 0
        assert not usb(trace, ram)

    ram = initial()
    packet = report + b"\x00"
    receive(trace, ram, packet + b"\0\0")
    assert usb(trace, ram) == packet
    prefix = b"\x5a\xa5\xef\x09\x00\x08"
    receive(trace, ram, prefix)
    assert usb(trace, ram) == prefix + packet[len(prefix):]


def pairing(trace):
    token, receiver = 0xAABBCC01, 0x12345678
    ram = initial()
    struct.pack_into("<I", ram, offset("access_id"), receiver)
    for state in (0, 1):
        ram[offset("pair_state")] = state
        # Pair frames have one additional radio byte beyond the two IDs.
        body = struct.pack("<IIB", 0, token, 0)
        for _ in range(3):
            calls = receive(trace, ram, body, kind=1)
        response = struct.unpack_from("<IBBII", ram, offset("response"))
        assert response == (11, 10, 1, receiver, token)
        assert calls == ([("tx", 10)] if state else [])


def pending_commands(trace):
    # Timed output expires strictly after 30 ms. Include clock wraparound.
    for start, elapsed in product((100, 0xFFFF0000), (0, 29999, 30000, 30001)):
        ram = initial()
        cmd = b"\x5a\xa5\x57" + bytes(range(3, 32))
        src = 0x3900
        ram[src : src + len(cmd)] = cmd
        trace.run("handle_output", ram, RAM + src, len(cmd), tick=start)
        entry = offset("pending")
        assert ram[entry : entry + 32] == cmd
        assert ram[entry + 39 : entry + 43] == bytes([34, 1, 0, 1])
        now = (start + elapsed * 16) & 0xFFFFFFFF
        trace.run("schedule_response", ram, tick=now)
        live = elapsed <= 30000
        assert ram[entry + 40] == int(live)
        assert ram[offset("reply_size")] == (34 if live else 3)
        if live:
            trace.run("stage_response", ram)
            trace.run("commit_response", ram)
            assert ram[entry + 41] == 1
            receive(trace, ram, b"\xaa\x00\x00")
            assert ram[entry + 40] == 0


if __name__ == "__main__":
    assert TARGET == "dongle"
    trace = Trace()
    forwarding(trace)
    pairing(trace)
    pending_commands(trace)
    print(f"Receiver: {trace.count} matching calls, DMA slots, RAM and ordered writes")
