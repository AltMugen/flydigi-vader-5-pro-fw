"""Controller dispatch checks, using virtual RAM only.

Capture I/O at call boundaries. The only data written by flash callbacks is in
a bytearray. Reboot, analogue I/O, USB and serial sends never leave Unicorn.
"""

import random
import struct
from itertools import product

import pytest

from match import TARGET
from tc32 import RAM, Routine, firmware, offset, region, symbols, u

from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
)

if TARGET != "controller":
    pytest.skip("tests the controller's image", allow_module_level=True)

SCRATCH = RAM + 0x600
CONFIG = offset("app_config")


def U32(v):
    return struct.pack("<I", v)


# Arguments used by the emulated call sites.
ANALOG_WRITE = symbols["analog_write"]
UART_REPLY = symbols["uart_reply"]
RESTART = symbols["start_reboot"]
VERSION, MODE = symbols["report_version"], symbols["reply_test_mode"]
OTHER, REMEMBER = symbols["send_controller"], symbols["remember_output"]
FILL_RANDOM, SET_CAP = symbols["fill_random"], symbols["rf_update_internal_cap"]
FLASH_READ, FLASH_WRITE = symbols["flash_read_data"], symbols["flash_page_program"]


class Boundary(Routine):
    def __init__(self, start, intercept):
        super().__init__(firmware(), start)
        self.intercept = intercept
        self.cases = 0
        self.c.mem_map(0x800000, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.flash = bytearray(b"\xff" * 0x20000)
        self.covered = set()

    def code(self, c, pc, n, arg):
        if pc not in self.intercept:
            super().code(c, pc, n, arg)
            return
        self.covered.add(pc)
        a, b, p = [c.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
        if pc == RESTART:
            self.trace.append((pc,))
        elif pc == FILL_RANDOM:
            assert a == 4 and b == symbols["tx_settings"]
            c.mem_write(b, U32(0x12345678))
        elif pc == SET_CAP:
            self.trace.append((pc, a))
        elif pc == ANALOG_WRITE:
            self.trace.append((pc, a, b))
        elif pc == UART_REPLY:
            self.trace.append((pc, 32, bytes(c.mem_read(a, 32))))
        elif pc == VERSION:
            self.trace.append((pc,))
        elif pc == MODE:
            self.trace.append((pc, bytes(c.mem_read(a, 7))))
        elif pc in (OTHER, REMEMBER):
            self.trace.append((pc, b, bytes(c.mem_read(a, 32))))
        elif pc in (FLASH_READ, FLASH_WRITE):
            assert a + b <= len(self.flash) and RAM <= p <= RAM + 0x4000 - b
            assert b in (4, 16) or (pc, a, b) == (FLASH_READ, 0x1F000, 20)
            if pc == FLASH_READ:
                c.mem_write(p, bytes(self.flash[a:a + b]))
            else:
                self.flash[a : a + b] = c.mem_read(p, b)
            self.trace.append((pc, a, b, bytes(self.flash[a : a + b])))
        c.reg_write(UC_ARM_REG_R0, 0)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def check(self, ram, r0=0, r1=0, io=None):
        self.cases += 1
        self.trace = []
        self.c.mem_write(0x800000, bytes(4096))
        for offset, v in (io or {}).items():
            self.c.mem_write(0x800000 + offset, v)
        self.c.reg_write(UC_ARM_REG_R1, r1)
        _, out = self.call(bytes(ram), r0)
        return self.trace, out[:0x3E00], self.result

    def finish(self, name):
        assert self.covered == self.intercept, (name, self.intercept - self.covered)
        print(name, self.cases, "cases with emulated registers")


def test_paths():
    vm = Boundary(symbols["update_path"], {RESTART})
    for mode, active, old, bits in product(range(3), range(4), range(4), range(16)):
        ram = bytearray(0x4000)
        ram[CONFIG] = mode
        ram[offset("desktop_active")] = active
        ram[offset("previous_path")] = old
        trace, out, *_ = vm.check(
            ram,
            io={
                0x508: bytes([64 if bits & 1 else 0]),
                0x10B: bytes([128 if bits & 2 else 0]),
                0x648: U32(8 if bits & 4 else 0),
                0x10A: bytes([4 if bits & 8 else 0]),
            },
        )
        want = active if mode == 2 else (3 if bits & 1 else 2 if bits == 14 else active)
        assert out[offset("desktop_active")] == want
        assert bool(trace) == (mode != 2 and old == 1 and old != want)
    vm.finish("update_path")


def test_settings():
    """Vary the ID and five optional bytes. Check the entire visible RAM against a model."""
    vm = Boundary(symbols["load_settings"], {FLASH_READ, FLASH_WRITE, FILL_RANDOM, SET_CAP})
    rng = random.Random(0x38AC)
    for missing_id, *erased_fields in product((False, True), repeat=6):
        ram = bytearray(rng.randbytes(0x4000))
        ram[region("flash_read_page", 4)] = U32(FLASH_READ | 1)
        ram[region("flash_write_page", 4)] = U32(FLASH_WRITE | 1)
        record = bytearray(rng.randbytes(20))
        record[:4] = U32(0xFFFFFFFF if missing_id else 0xABCD1234)
        for erased, pos in zip(erased_fields, (9, 10, 11, 13, 15)):
            record[pos] = 0xFF if erased else pos
        vm.flash[0x1F000:0x1F014] = record
        trace, out, *_ = vm.check(ram)
        calls = [(FLASH_READ, 0x1F000, 20, bytes(record))]
        if missing_id:
            record[:4] = U32(0x12345678)
            calls.append((FLASH_WRITE, 0x1F000, 4, bytes(record[:4])))
        if record[13] != 0xFF:
            calls.append((SET_CAP, record[13]))
        assert trace == calls
        for pos, default in ((9, 43), (10, 191)):
            if record[pos] == 0xFF:
                record[pos] = default
        ram[region("tx_settings", 20)] = record
        assert out == ram[: len(out)]
    vm.finish("load_settings")


def test_init():
    vm = Boundary(symbols["init_link"], set())
    for ident, enabled, tick in product(
        (0, 1, 31, 32, 33, 0x01020304, 0xFFFFFFFE, 0xFFFFFFFF),
        range(2),
        (0, 0x12345678, 0xFFFFFFFF),
    ):
        ram = bytearray(0x4000)
        ram[region("tx_settings", 4)] = U32(0xAABBCCDD)
        ram[region("paired_receiver_id", 4)] = U32(ident)
        ram[offset("pairing_enabled")] = enabled
        trace, out, *_ = vm.check(ram, io={0x740: U32(tick)})
        assert out[region("pair_packet", 4, 10)] == U32(0xAABBCC01)
        unpaired = ident in (0, 32, 0xFFFFFFFF)
        assert not trace
        assert out[offset("pairing_enabled")] == int(enabled or unpaired)
        assert out[offset("radio_link_state")] == (2 if enabled or unpaired else 3)
    vm.finish("init_link")


def test_pairing_replies():
    """The receiver returns its ID and echoes the controller token."""
    vm = Boundary(symbols["accept_link"], set())
    granted, token = 0x12345678, 0xAABBCC01
    for kind, echo, saved in product((1, 2), (token, token ^ 0x100), (0, granted, 0x11223344)):
        ram = bytearray(0x4000)
        ram[offset("radio_link_state")] = 2  # pairing
        ram[region("pair_packet", 4, 10)] = U32(token)
        ram[region("paired_receiver_id", 4)] = U32(saved)
        struct.pack_into("<IBBII", ram, offset("receive_buffer"), 11, 10, kind, granted, echo)
        _, out, result = vm.check(ram, symbols["receive_buffer"])
        accepted = kind == 1 and echo == token
        assert result == out[offset("pair_flag")] == int(accepted)
        assert out[offset("pair_save_pending")] == int(accepted and saved != granted)
        assert out[region("paired_receiver_id", 4)] == U32(granted if accepted else saved)
    vm.finish("accept_link pairing replies")


def test_hid_reports():
    """Trace the EP0 data register and the RAM used by SET_REPORT and GET_REPORT."""
    data_reg = 0x800101
    command = bytes(range(0xA0, 0xA8))
    fields = (region("host_keyboard_status", 1), region("host_cmd", 8), region("edp_toggle", 8),
              region("hid_info", 4))

    def read_data(c, kind, addr, size, value, vm):
        i = len(vm.trace)
        vm.trace.append(command[i])
        c.mem_write(addr, command[i : i + 1])

    def write_data(c, kind, addr, size, value, vm):
        vm.trace.append(value)

    send = Boundary(symbols["set_hid"], set())
    get = Boundary(symbols["get_hid"], set())
    send.c.hook_add(u.UC_HOOK_MEM_READ, read_data, send, data_reg, data_reg)
    get.c.hook_add(u.UC_HOOK_MEM_WRITE, write_data, get, data_reg, data_reg)
    for kind, rid, size, data in product(range(4), (0, 1, 5), (0, 1, 8, 64), (0, 1)):
        ram = bytearray(0x4000)
        for field in fields:
            ram[field] = bytes(range(1, field.stop - field.start + 1))
        info = b"\xea\xb7\x33\x27" if data else bytes(4)
        ram[region("hid_info", 4)] = info
        value = kind << 8 | rid
        struct.pack_into("<BBHHH", ram, offset("setup"), 0x21, 9, value, 0, size)
        trace, out, *_ = send.check(ram, data)
        expected = b""
        if data and value == 0x200 and size == 1:
            expected = command[:1]
            ram[offset("host_keyboard_status")] = command[0]
        if data and kind == 3:
            expected = command
            ram[region("host_cmd", 8)] = command
        assert bytes(trace) == expected
        assert all(out[field] == ram[field] for field in fields)

        # GET_REPORT returns a separate four-byte field even after SET_REPORT.
        ram[: len(out)] = out
        struct.pack_into("<BBHHH", ram, offset("setup"), 0xA1, 1, value, 0, size)
        trace, out, *_ = get.check(ram)
        assert bytes(trace) == (b"\x04\x55\x91\x01" + info if value == 0x305 else b"")
        assert all(out[field] == ram[field] for field in fields)
    send.finish("set_hid")
    get.finish("get_hid")

    poll = Boundary(symbols["poll_usb"], set())
    for reset in (0, 1):
        ram = bytearray(0x4000)
        for field in fields:
            ram[field] = bytes(range(1, field.stop - field.start + 1))
        _, out, *_ = poll.check(ram, io={0x648: U32(reset << 17)})
        if reset:
            ram[region("edp_toggle", 8)] = bytes(8)
        assert all(out[field] == ram[field] for field in fields)
    poll.finish("poll_usb reset")


def test_radio_reports():
    """Check the cache boundary and which bytes affect duplicate suppression."""
    vm = Boundary(symbols["receive_payload"], {UART_REPLY})
    packet, cache = offset("receive_buffer"), offset("last_radio_report")
    next_buffer = cache + 32
    body = packet + 6
    report = bytes((0x5A, 0xA5, 0x21)) + bytes(range(3, 32))
    for size, case in product(range(2, 33), ("new", "same", "changed", "trailer")):
        ram = bytearray(0x4000)
        ram[cache:next_buffer] = b"\xb0" * (next_buffer - cache)
        ram[packet + 4] = size + 3  # kind, payload, sequence and status
        ram[body : body + size] = report[:size]
        ram[body + size : body + size + 2] = b"\x21\x00"
        if case != "new":
            ram[offset("last_report_length")] = size
            ram[cache : cache + size] = report[:size]
        if case == "changed":
            ram[cache + size - 1] ^= 1
        if case == "trailer":
            ram[body + size : body + size + 2] = b"\x22\x80"
        trace, out, *_ = vm.check(ram, RAM + packet)
        ram[cache : cache + size] = report[:size]
        assert out[cache:next_buffer] == ram[cache:next_buffer]
        assert out[offset("last_report_length")] == size and out[offset("link_rx_seq")] == ram[body + size]
        assert len(trace) == int(case in ("new", "changed"))
    # Three commands bypass the duplicate cache even with the same report.
    for cmd in (0x21, 0x12, 0xFA, 0xBA):
        ram = bytearray(0x4000)
        data = report[:2] + bytes([cmd]) + report[3:]
        ram[packet + 4] = 35
        ram[body : body + 34] = data + b"\x21\x00"
        ram[offset("last_report_length")] = 32
        ram[cache : cache + 32] = data
        trace, out, *_ = vm.check(ram, RAM + packet)
        reply = data[:31] + bytes([sum(data[2:31]) & 255])
        assert trace == ([] if cmd == 0x21 else [(UART_REPLY, 32, reply)])
        assert out[offset("link_rx_seq")] == 0x21
    vm.finish("receive_payload report cache")


def test_short_v2_rf_repeats_reach_main_uart():
    vm=Boundary(symbols["receive_payload"],{UART_REPLY})
    packet=offset("receive_buffer")
    body=packet+6
    ram=bytearray(0x4000)
    for levels in ((12,34,56,78),(0,0,0,0),(0,0,0,0)):
        command=bytes.fromhex("5aa51206")+bytes(levels)
        ram[packet+4]=len(command)+3
        ram[body:body+len(command)+2]=command+b"\x21\0"
        trace,out,*_=vm.check(ram,RAM+packet)
        assert len(trace)==1 and trace[0][0]==UART_REPLY
        message=trace[0][2]
        assert message[:8]==command and message[31]==sum(message[2:31])&255
        ram[:len(out)]=out
    vm.finish("Short V2 RF retries bypass duplicate suppression and reach Main UART")


def test_output():
    vm = Boundary(symbols["handle_output"], {UART_REPLY, REMEMBER, OTHER, MODE, VERSION})
    rng = random.Random(0x5A04)
    for prefix, n in product(
        ("0008", "0007", "5aa5f3", "5aa5e0", "5aa501", "5a0102", "aaab11", "aaab12", "ff"),
        (0, 1, 2, 3, 8, 20, 31, 32, 33, 64, 255),
    ):
        ram = bytearray(0x4000)
        start = bytes.fromhex(prefix)
        ram[0x600:0x620] = start + rng.randbytes(32 - len(start))
        trace, out, *_ = vm.check(ram, SCRATCH, n)
        assert out[region("host_frame", 32)] == bytes(32)
        if n > 32:
            assert not trace
    vm.finish("handle_output")


def test_v2_output_cancels_ba_repeat():
    vm = Boundary(symbols["handle_output"], {UART_REPLY})
    for n in (4,5,6,7,8,32):
        ram=bytearray(0x4000)
        ram[offset("app_config")+3]=255
        packet=bytes.fromhex("5aa5120601020304")+bytes(24)
        ram[0x600:0x620]=packet
        trace,out,*_=vm.check(ram,SCRATCH,n)
        if n<8:
            assert not trace and out[offset("app_config")+3]==255
        else:
            msg=bytearray(packet)
            msg[31]=sum(msg[2:31])&255
            assert trace==[(UART_REPLY,32,bytes(msg))]
            assert out[offset("app_config")+3]==0
    vm.finish("V2 direct USB cancellation and short-frame refusal")


def test_rumble():
    """Check the XInput output conversion, periodic sends and cancellation."""
    convert = Boundary(symbols["handle_output"], {UART_REPLY})
    repeat = Boundary(symbols["repeat_output"], {UART_REPLY})
    # The wired path treats both receiver one-shot pairs as continuous.
    levels = (0, 1, 0x88, 0xA9, 0xAA, 0xAB, 0xBA, 0xBB, 0xBC, 0xCC, 0xFF)
    for low, high in product(levels, repeat=2):
        ram = bytearray(0x4000)
        ram[0x600:0x608] = bytes((0, 8, 0, low, high, 0, 0, 0))
        msg = bytearray(32)
        msg[:5] = bytes((0x5A, 0xA5, 0xBA, low, high))
        msg[31] = sum(msg[2:31]) & 255
        expected = [(UART_REPLY, 32, bytes(msg))]
        trace, out, *_ = convert.check(ram, SCRATCH, 8)
        assert trace == expected and out[region("output_copy", 32)] == msg
        running = bool(low or high)
        assert out[offset("app_config") + 3] == (255 if running else 2)
        ram[: len(out)] = out
        for i in range(1, 17):
            if i == 16:
                ram[offset("output_flags")] = 1
            trace, out, *_ = repeat.check(ram, io={0x740: U32(160001 * i)})
            send = i % 5 == 0 and (running or i <= 10)
            assert trace == (expected if send else [])
            ram[: len(out)] = out
        assert ram[offset("app_config") + 3] == ram[offset("repeat_counter")] == 0
    convert.finish("XInput rumble")
    repeat.finish("repeat_output")



def test_rumble_busy():
    """The wired repeat counter keeps a pending stop until UART accepts it."""
    repeat = Boundary(symbols["repeat_output"], {UART_REPLY})
    ram = bytearray(0x4000)
    ram[offset("app_config") + 3] = 2  # STOP_REPEATS
    ram[offset("repeat_counter")] = 4
    ram[offset("output_copy")] = 0x5a
    ram[offset("output_copy") + 1] = 0xa5
    # Mark the UART transmit queue busy.
    q = offset("uart_tx_queue")
    ram[q + 6] = 1
    trace, out, *_ = repeat.check(ram, io={0x740: U32(160001)})
    assert trace == []
    assert out[offset("repeat_counter")] == 5
    assert out[offset("app_config") + 3] == 2

    # Once the queue drains, the same repeat is sent and counted once.
    ram = bytearray(out)
    ram[q + 6] = 0
    trace, out, *_ = repeat.check(ram, io={0x740: U32(320002)})
    assert len(trace) == 1 and trace[0][0] == UART_REPLY
    assert out[offset("repeat_counter")] == 0
    assert out[offset("app_config") + 3] == 1
    print("wired repeat_output preserves a pending stop while UART is busy")


def test_output_flags():
    track = Boundary(symbols["track_output"], set())
    expire = Boundary(symbols["expire_output"], set())
    flags = offset("output_flags")
    for target, state, previous in product(range(20), range(4), (0, 15)):
        ram = bytearray(0x4000)
        ram[flags] = previous
        ram[0x600:0x607] = bytes((0x5A, 0xA5, 0x53, 5, 1, target, state))
        _, out, *_ = track.check(ram, SCRATCH, 32)
        mask = {0: 1, 1: 2, 2: 3, 16: 4, 17: 8, 18: 12}.get(target, 0)
        active = state == (3 if target < 16 else 2)
        assert out[flags] == (previous | mask if active else previous & ~mask)

    # The length inside the report and the USB transfer length are independent.
    for length, operation, size in product((4, 5, 29, 30), (0, 1), (31, 32)):
        ram = bytearray(0x4000)
        ram[0x600:0x607] = bytes([0x5A, 0xA5, 0x53, length, operation, 2, 3])
        _, out, *_ = track.check(ram, SCRATCH, size)
        assert out[flags] == (3 if size == 32 and operation and 5 <= length < 30 else 0)
    for length in (26, 28):
        ram = bytearray(0x4000)
        ram[0x600:0x604] = bytes([0x5A, 0xA5, 0x57, length])
        _, out, *_ = track.check(ram, SCRATCH, 32)
        assert not out[flags]

    ram = bytearray(0x4000)
    ram[flags] = 15
    ram[0x600:0x604] = bytes.fromhex("5aa5571b")
    start = 0xFFFF0000
    _, out, *_ = track.check(ram, SCRATCH, 32, io={0x740: U32(start)})
    assert out[flags] == 31
    ram[: len(out)] = out
    for ticks, expected in ((800000, 31), (800001, 0)):
        _, out, *_ = expire.check(ram, io={0x740: U32((start + ticks) & 0xFFFFFFFF)})
        assert out[flags] == expected
    track.finish("track_output")
    expire.finish("expire_output across timer wrap")


def test_stock_stick_option_frames():
    """Ordinary full native 03/13 frames reach Main, directly and via RF."""
    direct = Boundary(symbols["handle_output"], {UART_REPLY})
    wireless = Boundary(symbols["receive_payload"], {UART_REPLY})
    packet = offset("receive_buffer")
    body = packet + 6
    ram = bytearray(0x4000)
    frames = (b"\x5a\xa5\x03\x02", b"\x5a\xa5\x13\x04\x05\0",
              b"\x5a\xa5\x03\x02", b"\x5a\xa5\x13\x04\x07\1",
              b"\x5a\xa5\x03\x02")
    for number, prefix in enumerate(frames):
        padded = prefix.ljust(31, b"\0")
        report = padded + bytes([sum(padded[2:]) & 255])
        ram[SCRATCH - RAM:SCRATCH - RAM + 32] = report
        trace, _, *_ = direct.check(ram, SCRATCH, 32)
        assert trace == [(UART_REPLY, 32, report)]
        ram[packet + 4] = 35
        ram[body:body + 34] = report + bytes((number, 0))
        trace, out, *_ = wireless.check(ram, RAM + packet)
        assert trace == [(UART_REPLY, 32, report)]
        ram[:len(out)] = out
    # Wireless generic duplicates are intentionally suppressed until timeout
    # or another frame changes the cache; never claim identical polls are sent.
    trace, _, *_ = wireless.check(ram, RAM + packet)
    assert trace == []
