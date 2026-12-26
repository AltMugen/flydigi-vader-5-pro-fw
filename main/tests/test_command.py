"""Execute the rebuilt command parser and reply formatter without hardware."""
from binascii import crc_hqx
import random
import struct
import sys
from pathlib import Path

import unicorn as uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_SP

from elf import SRAM, field, sections, sym

END = 0x08000400
PACKET = SRAM + 0x10000
BUFFER = PACKET + 64
STACK = SRAM + 0x1f000


class Firmware:
    def __init__(self, elf):
        cpu = self.cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
        cpu.mem_map(0x08000000, 0x40000, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
        cpu.mem_map(SRAM, 0x20000)
        for _, address, data in sections(elf):
            cpu.mem_write(address, data)

    def stub(self, entry, function, nargs):
        def handler(cpu, address, size, data):
            args = [cpu.reg_read(UC_ARM_REG_R0 + i) for i in range(min(4, nargs))]
            if nargs > 4:
                sp = cpu.reg_read(UC_ARM_REG_SP)
                args.extend(struct.unpack(f"<{nargs - 4}I", cpu.mem_read(sp, 4 * (nargs - 4))))
            result = function(*args)
            if result is not None:
                cpu.reg_write(UC_ARM_REG_R0, result & 0xffffffff)
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        return self.cpu.hook_add(uc.UC_HOOK_CODE, handler, begin=entry, end=entry)

    def call(self, entry, *args, limit=3000):
        cpu = self.cpu
        for i, value in enumerate(args[:4]):
            cpu.reg_write(UC_ARM_REG_R0 + i, value)
        for i, value in enumerate(args[4:]):
            cpu.mem_write(STACK + 4 * i, struct.pack("<I", value))
        cpu.reg_write(UC_ARM_REG_SP, STACK)
        cpu.reg_write(UC_ARM_REG_LR, END | 1)
        cpu.emu_start(entry | 1, END, count=limit)
        assert cpu.reg_read(UC_ARM_REG_PC) == END
        assert cpu.reg_read(UC_ARM_REG_SP) == STACK
        return cpu.reg_read(UC_ARM_REG_R0)


def exchange(fw, command, data=b""):
    request = bytes([0x5a, 0xa5, command, len(data) + 2]) + data
    assert len(request) <= 31
    request = request.ljust(31, b"\0") + bytes([sum(request[2:]) & 255])
    fw.cpu.mem_write(BUFFER, request)
    fw.cpu.mem_write(PACKET, b"!" * 33)
    assert fw.call(sym("dispatch_command"), BUFFER, PACKET, limit=500000) == 32
    reply = fw.cpu.mem_read(PACKET, 33)
    assert reply[:3] == request[:3] and reply[32] == ord("!")
    assert reply[31] == sum(reply[2:31]) & 255
    return reply[3:31]


def check_requests(fw):
    rng = random.Random(7228)
    sentinel = b"\xcc" * 8
    for size in range(256):
        frame = bytearray([0x5a, 0xa5, rng.randrange(256), size]) + rng.randbytes(27)
        frame.append(sum(frame[2:]) & 255)
        for corrupt in (None, 0, 1, 31):
            packet = frame.copy()
            if corrupt is not None:
                packet[corrupt] ^= 1
            fw.cpu.mem_write(PACKET, bytes(packet))
            fw.cpu.mem_write(BUFFER, sentinel)
            result = fw.call(sym("parse_request"), PACKET, BUFFER, BUFFER + 4, BUFFER + 1)
            assert fw.cpu.mem_read(PACKET, 32) == packet
            outputs = fw.cpu.mem_read(BUFFER, 8)
            if corrupt is None and 2 <= size <= 29:
                assert result == 1
                assert outputs == struct.pack("<BBHI", packet[2], size - 2, 0xcccc, PACKET + 4)
            else:
                assert result == 0 and outputs == sentinel
    print("1,024 request cases passed")


def check_sdl_get_control(fw):
    # The radio pads the three-byte legacy status request and computes its
    # UART checksum. The output must match an ordinary empty GPA6 request.
    wire = bytes([0x5a, 0xa5, 0x10, 0]).ljust(31, b"\0") + b"\x10"
    architecture = bytes([0x5a, 0xa5, 0x07, 0]).ljust(31, b"\0") + b"\x07"
    # Steam's SDL c53ff74f2 first queries architecture, then info, then status.
    # It aborts native-device initialization if the first response is absent.
    expected_arch = exchange(fw, 0x07)
    fw.cpu.mem_write(BUFFER, architecture)
    assert fw.call(sym("dispatch_command"), BUFFER, PACKET) == 32
    reply = fw.cpu.mem_read(PACKET, 32)
    assert reply[3:31] == expected_arch and reply[3:5] == b"\1\0"
    assert reply[31] == sum(reply[2:31]) & 255
    # The boot task normally populates this version before USB starts.
    device = fw.call(sym("device_info"))
    fw.cpu.mem_write(device + field("DeviceInfo.main_version"), b"\x28\x72")
    info = exchange(fw, 0x01)
    assert info[12:14] == b"\x72\x28"
    config = fw.call(sym("settings"))

    def status(allowed, claimed):
        expected = exchange(fw, 0x10)
        assert expected[2:7] == bytes([claimed, 0, 0, 0, allowed])
        fw.cpu.mem_write(BUFFER, wire)
        fw.cpu.mem_write(PACKET, b"!" * 33)
        assert fw.call(sym("dispatch_command"), BUFFER, PACKET) == 32
        reply = fw.cpu.mem_read(PACKET, 33)
        assert reply[3:31] == expected and reply[32] == ord("!")
        assert reply[31] == sum(reply[2:31]) & 255

    for enabled in (0, 1):
        fw.cpu.mem_write(config + field("Settings.global.third_party"), bytes([enabled]))
        status(enabled, 0)
        # Exactly the 21-byte payload of SDL's acquire/release request.
        owner = b"SDL".ljust(20, b"\0")
        result = exchange(fw, 0x1c, b"\1" + owner)
        assert result[2] == enabled
        status(enabled, enabled)
        assert fw.call(sym("dinput_due")) == enabled
        result = exchange(fw, 0x1c, b"\0" + owner)
        assert result[2] == 1
        status(enabled, 0)

    # A nonempty hidden payload, invalid checksum, other command, and
    # length 1 remain invalid. Check every possible nonzero payload offset.
    invalid = []
    for packet_template in (wire, architecture):
        for i in range(4, 31):
            packet = bytearray(packet_template)
            packet[i] = 1
            packet[31] = sum(packet[2:31]) & 255
            invalid.append(packet)
    for opcode in range(256):
        if opcode not in (0x07, 0x10):
            packet = bytearray(wire)
            packet[2] = opcode
            packet[31] = sum(packet[2:31]) & 255
            invalid.append(packet)
    packet = bytearray(wire)
    packet[3] = 1
    packet[31] = 0x11
    invalid.append(packet)
    invalid.append(wire[:-1] + b"\x11")
    for packet in invalid:
        fw.cpu.mem_write(BUFFER, bytes(packet))
        fw.cpu.mem_write(PACKET, b"!" * 8)
        assert not fw.call(sym("parse_request"), BUFFER, PACKET, PACKET + 4, PACKET + 1)
        assert fw.cpu.mem_read(PACKET, 8) == b"!" * 8
    print(f"SDL empty architecture/status, acquire/release and {len(invalid)} refused malformed frames passed")


def check_replies(fw):
    payload = bytes(range(1, 256))
    fw.cpu.mem_write(BUFFER, payload)
    for size in range(256):
        for status in (0, 1, 255):
            reply = bytearray(32)
            reply[:3] = b"\x5a\xa5\xa1"
            if status:
                reply[5] = status
            else:
                reply[3] = 1
                n = min(size, 26)
                reply[5:5+n] = payload[:n]
            reply[31] = sum(reply[2:31]) & 255
            fw.cpu.mem_write(PACKET, b"\xff" * 33)
            fw.call(sym("build_reply"), 0xa1, status, BUFFER, size, PACKET)
            assert fw.cpu.mem_read(PACKET, 33) == reply + b"\xff"
    print("768 reply cases passed")


def check_diagnostics(fw):
    handler = sym("handle_legacy")
    state = sym("test_stream")
    now = 0xfffffff0
    cpu = fw.cpu
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("settings"), lambda: BUFFER + 64, 0)

    def send(command, data, expected):
        request = bytes([0x5a, 0xa5, command, len(data)]) + data
        cpu.mem_write(BUFFER, request.ljust(32, b"\xcc"))
        cpu.mem_write(PACKET, b"!" * 33)
        count = fw.call(handler, BUFFER, len(request), PACKET, 32)
        if expected is None:
            assert count == 0 and cpu.mem_read(PACKET, 33) == b"!" * 33
            return
        opcode = 0x35 if command == 0x34 else command
        frame = bytes([0x5a, 0xa5, opcode, len(expected)]) + expected
        frame = frame.ljust(31, b"\0") + bytes([sum(frame[2:]) & 255])
        assert count == 32 and cpu.mem_read(PACKET, 33) == frame + b"!"

    cpu.mem_write(BUFFER, b"\x5a\xa5\x30\0")
    assert not fw.call(handler, BUFFER, 3, PACKET, 32)
    assert not fw.call(handler, BUFFER, 4, PACKET, 31)
    for size in range(3):
        data = b"xy"[:size]
        send(0x30, b"\1" + data, b"\1\0" + data.ljust(2, b"\0"))
        send(0x37, data, data.ljust(2, b"\0") + b"\xfe")
    send(0x30, b"\2", b"\2\0\x28\x72\x0eV7228 17:29:39")
    cpu.mem_write(BUFFER + 64 + field("Settings.global.trace_flags"), b"\x34\x12")
    fw.call(sym("trace_init"))
    send(0x30, b"\6", b"\6\0\x34\x12")
    for flag in (0, 1, 255):
        cpu.mem_write(BUFFER + 64 + field("Settings.global.suppress_trace"), bytes([flag]))
        send(0x30, b"\7", bytes([7, 0, 2 if flag else 0]))
    send(0x33, b"", b"\xfe")
    send(0x34, b"", b"\0\0\xfe")
    for group in (8, 9):
        send(0x34, bytes([group, 16]), bytes([group, 16]) + bytes(9))
    for op, length in ((0x80, 1), (0x81, 2), (0x82, 3)):
        data = bytes([0, op])
        send(0x34, data + bytes(length - 1), data + b"\xfd")

    def inject(group, op, data, size, out, capacity, written):
        assert (group, op, size, capacity) == (2, 7, 2, 24)
        assert cpu.mem_read(data, size) == b"ab"
        cpu.mem_write(out, b"abc")
        cpu.mem_write(written, b"\3")
        return 6

    fw.stub(sym("inject"), inject, 7)
    send(0x34, b"\0\x81\2\7ab", b"\0\x81\6abc")

    send(0x3c, b"\1" + bytes(4), b"\1\xfd")
    send(0x3c, b"\x80", b"\x80\xfe")
    for hz, duration, size in ((0, 0, 0), (333, 32, 18), (1001, 100, 255)):
        rate = hz if 0 < hz <= 1000 else 1000
        data = struct.pack("<BHHB", 1, hz, duration, size)
        send(0x3c, data, struct.pack("<BBH", 1, 0, rate))
        deadline = (now + duration) & 0xffffffff if duration else 0
        params = struct.unpack("<BxHH2xII4HB", cpu.mem_read(state, 25))
        assert params == (1, rate, 1000 // rate, deadline, 0, 0, 0, 0, 0xffff,
                          min(27, max(13, size)))
        send(0x3c, b"\3" + bytes(5), b"\3\xfd")
        send(0x3c, b"\3\x54\x76" + bytes(4), None)
        assert cpu.mem_read(state + 20, 4) == b"\1\0\x54\x76"
        send(0x3c, b"\2", b"\2\0\0\0\1\0")
        assert cpu.mem_read(state, 1) == b"\0"
    print("Legacy system queries, diagnostic groups and stream controls passed")


def check_receive(fw):
    """The order in which a waiting frame is taken. Any frame that is taken
    restarts the idle timer first; a command waits for room for its reply and
    until then does not."""
    events = []
    cpu = fw.cpu
    for name in ("rumble_update", "control_tick", "send_model_result", "process_signals",
                 "transfer_tick", "transfer_active", "stream_active", "transfer_poll", "stream_poll",
                 "event_poll", "control_notice", "trace_read", "send_notice",
                 "send_mapping_notice", "report_key_events"):
        fw.stub(sym(name), lambda: 0, 0)
    for name in ("apply_rumble", "send_reply"):
        fw.stub(sym(name), lambda name=name: events.append(name) or 1, 0)
    fw.stub(sym("dispatch_command"),
            lambda: events.append("dispatch_command") or int(frame[2] != 0x12), 0)
    fw.stub(sym("reset_inactivity"), lambda: events.append("idle"), 0)
    fw.stub(sym("send_capacity"), lambda priority: room, 1)
    fw.stub(sym("send_depth"), lambda priority: 1, 1)
    fw.stub(sym("peek_frame"), lambda out: cpu.mem_write(out, frame) or 1 if frame else 0, 1)
    fw.stub(sym("poll_frame"), lambda out: events.append("take") or 1, 1)

    def build(command):
        data = bytes([0x5a, 0xa5, command, 2]).ljust(31, b"\0")
        return data + bytes([sum(data[2:]) & 255])

    command = ["idle", "take", "dispatch_command", "send_reply"]
    for frame, room, expected in (
            (None, 4, []), (build(1), 4, command), (build(1), 0, []),
            (build(0xba), 4, ["idle", "take", "apply_rumble"]),
            (build(0xba), 0, ["idle", "take", "apply_rumble"]),
            (build(0x12), 0, ["idle", "take", "dispatch_command"]),
            (build(0x12), 4, ["idle", "take", "dispatch_command"]),
            (build(0xd0), 4, ["idle", "take"]), (build(0xd0), 0, ["idle", "take"])):
        events.clear()
        fw.call(sym("protocol_update"), BUFFER)
        assert events == expected, (frame, room, events)
    print("Order of taking a frame passed")


def check_profiles(fw):
    def fetch(entry, *args):
        fw.cpu.mem_write(BUFFER, b"\xff\xff")
        addr = fw.call(entry, *args, BUFFER)
        size, = struct.unpack("<H", fw.cpu.mem_read(BUFFER, 2))
        assert addr and size < 256
        assert fw.call(entry, *args, 0) == addr
        return fw.cpu.mem_read(addr, size)

    def unwrap(block):
        size, crc = struct.unpack_from("<HH", block)
        assert size == len(block) and crc == crc_hqx(block[4:], 0xffff)
        return block[4:]

    mapping = unwrap(fetch(sym("default_mapping")))
    assert struct.unpack_from("<4sIIHH", mapping) == (b"XMUL", 8, 1, 300, 400)
    assert mapping[-2:] == b"\xff\x00"
    for model in (0, 0x90, 0x91, 0xff):
        block = fetch(sym("default_lighting"), model)
        if model not in (0x90, 0x91):
            block = unwrap(block)
        magic, version, size, checksum = struct.unpack_from("<4sHIH", block)
        assert (magic, version, size) == (b"LGHT", 2, len(block) - 14)
        assert sum(block[:10]) == checksum
        assert sum(block[12:-2]) == int.from_bytes(block[-2:], "little")
    cfg = fetch(sym("default_global"))
    assert len(cfg) == 80 and cfg[3] == 15 and cfg[39] == 1
    assert struct.unpack_from("<HB", cfg, 41) == (1000, 10)
    assert fetch(sym("default_mode")) == b"\x01"
    assert fetch(sym("default_slot")) == b"\x00"
    assert len(fetch(sym("default_audio"))) == 32
    print("Factory profile and lighting checks passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    firmware = Firmware(elf)
    check_requests(firmware)
    check_sdl_get_control(Firmware(elf))
    check_replies(firmware)
    check_profiles(firmware)
    check_diagnostics(Firmware(elf))
    check_receive(Firmware(elf))
