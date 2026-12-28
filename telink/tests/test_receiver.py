"""Offline receiver behavior on synthetic radio frames and USB registers.

DMA and radio start calls are recorded without modeling hardware or timing.
"""

import struct
from itertools import product

import pytest

from match import TARGET
from tc32 import IO, RAM, Routine, firmware, initial_ram, offset, symbols, u

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

if TARGET != "dongle":
    pytest.skip("tests the receiver's image", allow_module_level=True)

EP_DATA = IO + 0x118
EP_CTRL = IO + 0x120
IRQ_ENABLE = IO + 0x643
SLOT_BYTES = 80
SCRATCH = 0x1000
PENDING = struct.Struct("<40s4BI")  # data, length, active, attempts, token, start
KIND, SLOT, TOKEN, SEQUENCE = range(4)


def initial():
    state = initial_ram()
    state[offset("usb_enabled")] = 1
    state[offset("reply_size")] = 3
    return state


class Receiver(Routine):
    def __init__(self, rom, entry):
        super().__init__(rom, symbols[entry])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)

    def code(self, c, pc, n, arg):
        if pc == symbols["rf_rx_buffer_set"]:
            self.calls.append(("rx", *(c.reg_read(UC_ARM_REG_R0 + i) for i in range(3))))
        elif pc == symbols["start_response"]:
            self.calls.append(("tx", c.reg_read(UC_ARM_REG_R0)))
        elif pc == symbols["analog_read"]:
            assert c.reg_read(UC_ARM_REG_R0) == 0x0B
            c.reg_write(UC_ARM_REG_R0, self.pullup)
        elif pc == symbols["analog_write"]:
            assert c.reg_read(UC_ARM_REG_R0) == 0x0B
            self.pullup = c.reg_read(UC_ARM_REG_R1)
            self.calls.append(("pullup", self.pullup))
        elif pc == symbols["sleep_us"]:
            self.calls.append(("delay", c.reg_read(UC_ARM_REG_R0)))
        elif pc == symbols["__udivsi3"]:
            a, b = (c.reg_read(UC_ARM_REG_R0 + i) for i in range(2))
            c.reg_write(UC_ARM_REG_R0, a // b)
        else:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def invoke(self, ram, args, tick, busy_ep):
        self.calls = []
        self.pullup = 0xB5
        self.c.mem_write(IO, bytes(0x2000))
        self.c.mem_write(IO + 0x10B, b"\x01")
        self.c.mem_write(IRQ_ENABLE, b"\x01")
        if busy_ep:
            self.c.mem_write(EP_CTRL + busy_ep, b"\x01")
        self.c.mem_write(IO + 0x740, struct.pack("<I", tick))
        writes, state = self.call(bytes(ram), *args)
        return state, writes, self.calls


class Trace:
    def __init__(self):
        self.rom = firmware()
        self.runners = {}
        self.count = 0

    def run(self, name, ram, *args, tick=0, busy_ep=0, result=None):
        if name not in self.runners:
            self.runners[name] = Receiver(self.rom, name)
        runner = self.runners[name]
        state, writes, calls = runner.invoke(ram, args, tick, busy_ep)
        if result is not None:
            assert runner.result == result, (name, self.count, result)
        self.count += 1
        ram[:len(state)] = state
        return writes, calls


def stage_frame(ram, body, kind=2, *, bad_crc=False, bad_length=False, rssi=90):
    """Populate a DMA slot with synthetic B80 length, RSSI and CRC metadata."""
    index = struct.unpack_from("<I", ram, offset("rx_slot_index"))[0]
    assert index in (0, 1)
    slot = offset("slots") + SLOT_BYTES * index
    length = 1 + len(body)
    size = length + 11 + int(bad_length)
    ram[slot : slot + SLOT_BYTES] = bytes(SLOT_BYTES)
    struct.pack_into("<IBB", ram, slot, size, length, kind)
    ram[slot + 6 : slot + 6 + len(body)] = body
    ram[slot + size + 2] = rssi
    ram[slot + size + 3] = int(bad_crc)
    return slot, index


def receive(trace, ram, body, kind=2, *, bad_crc=False, bad_length=False):
    slot, index = stage_frame(ram, body, kind, bad_crc=bad_crc, bad_length=bad_length)
    _, calls = trace.run("rx_done", ram)
    other = index ^ 1
    assert calls[0] == ("rx", symbols["slots"] + SLOT_BYTES * other, SLOT_BYTES, 0)
    assert struct.unpack_from("<I", ram, offset("rx_slot_index"))[0] == other
    assert struct.unpack_from("<I", ram, offset("frame"))[0] == RAM + slot
    assert ram[slot] == 1
    return calls[1:]


def endpoint_payload(writes, endpoint):
    payload = bytes(value for address, _, value in writes if address == EP_DATA + endpoint)
    ack = [value for address, _, value in writes if address == EP_CTRL + endpoint]
    assert ack == ([1] if payload else [])
    return payload


def usb(trace, ram, busy=False, *, endpoint=3, tick=0):
    writes, _ = trace.run("service_input", ram, busy_ep=endpoint if busy else 0, tick=tick)
    return endpoint_payload(writes, endpoint)


@pytest.fixture
def trace():
    return Trace()


def test_input_timers(trace):
    # Expiry forgets the last report length. Check all surrounding RAM.
    for delay in (0, 1, 2, 0xFFFF):
        ram = bytearray([0xA5]) * 0x4000
        struct.pack_into("<H", ram, offset("input_expiry_ticks"), delay)
        want = ram[:]
        if delay:
            struct.pack_into("<H", want, offset("input_expiry_ticks"), delay - 1)
        if delay == 1:
            want[offset("last_radio_length")] = 0
        trace.run("tick_input", ram)
        assert ram == want, delay


def test_link_timers(trace):
    startup, disconnect = offset("startup_delay"), offset("disconnect_delay")
    active, phase = offset("link_active"), offset("link_phase")
    queue = offset("radio_tx_queue")
    assert struct.unpack_from("<H", initial(), startup)[0] == 60000

    # A nonzero frame count keeps refreshing the disconnect timer until
    # service_link clears it once per second, even across clock wrap.
    for start in (0, 0xFFFF0000):
        ram = initial()
        struct.pack_into("<H", ram, offset("rx_valid_total"), 256)
        struct.pack_into("<I", ram, offset("window_start_tick"), start)
        for elapsed in (16000000, 16000001):
            tick = (start + elapsed) & 0xFFFFFFFF
            trace.run("service_link", ram, tick=tick)
            present = elapsed == 16000000
            assert struct.unpack_from("<H", ram, offset("rx_valid_total"))[0] == (256 if present else 0)
            _, calls = trace.run("tick_link", ram)
            assert calls == ([("pullup", 0xB5)] if present else [])
            assert ram[phase] == 1 and ram[active] == present
            assert struct.unpack_from("<H", ram, disconnect)[0] == 1999 + present

    # Both countdowns act on the tick after reaching zero. Only a lost
    # established link resets the queues and feedback repeats. A running
    # update keeps the receiver on the bus.
    for monitoring, test, update in product((0, 1), repeat=3):
        ram = initial()
        ram[offset("usb_ota_running")] = update
        ram[phase] = monitoring
        ram[offset("receiver_config") + 3] = test
        ram[queue + 6] = 2
        ram[offset("remaining_repeats")] = 17
        timer = disconnect if monitoring else startup
        struct.pack_into("<H", ram, timer, 1)
        _, calls = trace.run("tick_link", ram)
        assert not calls and ram[phase] == monitoring and ram[timer:timer + 2] == bytes(2)
        _, calls = trace.run("tick_link", ram)
        assert calls == ([] if test or update else [("pullup", 0x35)])
        assert ram[phase] == 1 and not ram[active]
        cleared = monitoring and not test
        assert ram[queue + 6] == (0 if cleared else 2)
        assert ram[offset("remaining_repeats")] == (0 if cleared else 17)


def test_channel_report(trace):
    # Each channel contributes its first RSSI value, regardless of arrival order.
    channels = bytes(range(7, 77, 7))
    samples = bytes(x for i, ch in enumerate(channels) for x in (ch, 60 + i))
    expected = bytes.fromhex("5aa5f90100") + samples + bytes(7)
    src = SCRATCH
    for start, elapsed, busy in product((0, 0xFFFF0000), (1600000, 1600001), (0, 3)):
        ram = initial()
        ram[offset("hop_channels"):offset("hop_channels") + 10] = channels
        ram[src:src + 5] = bytes.fromhex("5aa5f90601")
        trace.run("handle_output", ram, RAM + src, 5, tick=start)
        assert ram[offset("receiver_config")] == 1
        now = (start + elapsed) & 0xFFFFFFFF
        for seq, index in enumerate((1, 0, 1, 3, 2, 4, 5, 6, 7, 8, 9)):
            ram[offset("channel_index")] = index
            body = bytes.fromhex("5aa5ee0602") + bytes([seq, 0])
            stage_frame(ram, body, rssi=99 if seq == 2 else 60 + index)
            writes, _ = trace.run("rx_done", ram, tick=now, busy_ep=busy)
            send = index == 9 and elapsed > 1600000 and not busy
            assert endpoint_payload(writes, 3) == (expected if send else b"")
        # A completed sample set is discarded even before the deadline or on busy EP3.
        assert ram[offset("channel_samples")] == 0
        buf = offset("channel_stats_report")
        assert ram[buf:buf + 32] == bytes(32)
        ram[src + 4] = 2
        trace.run("handle_output", ram, RAM + src, 5, tick=now)
        assert ram[offset("receiver_config")] == 0


def test_forwarding(trace):
    report = b"\x5a\xa5\xef" + bytes(range(3, 31))
    for crc, length, checksum, busy, fast in product((False, True), repeat=5):
        ram = initial()
        packet = report + bytes([(sum(report[2:]) + checksum) & 255])
        calls = receive(trace, ram, packet + b"\0\0", 0x82 if fast else 2,
                        bad_crc=crc, bad_length=length)
        valid = not (crc or length)
        assert len(calls) == int(valid)
        assert ram[offset("dinput_ready")] == int(valid)
        # EF has no application checksum gate. A busy EP3 keeps the report
        # for the next pass.
        assert usb(trace, ram, busy) == (packet if valid and not busy else b"")
        assert ram[offset("dinput_ready")] == int(valid and busy)
        assert usb(trace, ram) == (packet if valid and busy else b"")
        assert ram[offset("dinput_ready")] == 0
        assert not usb(trace, ram)

    ram = initial()
    packet = report + b"\x00"
    receive(trace, ram, packet + b"\0\0")
    assert usb(trace, ram) == packet
    prefix = b"\x5a\xa5\xef\x09\x00\x08"
    receive(trace, ram, prefix)
    # A truncated EF cannot replay the previous sample's axes and IMU.
    assert not usb(trace, ram)


@pytest.mark.parametrize("kind", ["ee", "ef", "raw"])
def test_truncated_input(trace, kind):
    # The sequence byte at offset 6 in EE or 3 in raw XInput would assert
    # Guide. Exercise every shorter payload, including a busy USB endpoint.
    ee = bytes.fromhex("5aa5ee1001") + bytes(27)
    ef = bytes.fromhex("5aa5ef") + bytes(range(3, 32))
    raw = bytes.fromhex("0014") + bytes(18)
    good, endpoint = {"ee": (ee, 1), "ef": (ef, 3), "raw": (raw, 1)}[kind]
    expected = ef if kind == "ef" else raw
    for length in range(3, len(good)):
        ram = initial()
        receive(trace, ram, good + bytes(2))
        assert not usb(trace, ram, busy=True, endpoint=endpoint)
        short = good[:length] + b"\x04\x00"
        assert receive(trace, ram, short) == [("tx", 4)]
        assert usb(trace, ram, endpoint=endpoint) == expected, length
        # A malformed sample on an idle endpoint must not create input either.
        receive(trace, ram, short)
        writes, _ = trace.run("service_input", ram, tick=16001)
        for ep in (1, 2, 3):
            assert not endpoint_payload(writes, ep), (length, ep)


def test_frame_lengths(trace):
    """The on-air length must fit the body before any handler copies it."""
    heads = (b"\x5a\xa5\xef", b"\x00\x14", b"\x5a\xa5\x53\x01", b"\x5a\xa5\xee\x10\x1f")
    volatile = [slice(offset("slots"), offset("slots") + 2 * SLOT_BYTES)]
    for name, size in (("rx_slot_index", 4), ("frame", 4), ("phase", 1)):
        volatile.append(slice(offset(name), offset(name) + size))
    for head, n in product(heads, (0, 1, 2, 35, 36, 40, 41, 62)):
        ram = initial()
        struct.pack_into("<I", ram, offset("idle_time_ms"), 19)
        before = ram[:]
        body = (head + bytes(range(0x80, 0xC0)))[:n]
        assert not receive(trace, ram, body), (head, n)
        for part in volatile:
            before[part] = ram[part]
        assert ram == before, (head, n)
    # Both ends of the accepted range still produce a reply.
    for n in (3, 34):
        ram = initial()
        assert receive(trace, ram, (b"\xaa" + bytes(40))[:n]) == [("tx", 4)]


def test_frame_status(trace):
    # Only an accepted frame resets the idle timer.
    ram = initial()
    for bad in (True, False):
        struct.pack_into("<I", ram, offset("idle_time_ms"), 19)
        receive(trace, ram, bytes([0xAA, 0, 0]), bad_crc=bad)
        assert struct.unpack_from("<I", ram, offset("idle_time_ms"))[0] == (19 if bad else 0)


def test_queued_replies(trace):
    # Command 01 carries the high byte first. Other forwarded commands keep
    # their original payload and checksum.
    for command, subtype in ((1, 0), (0xEE, 0xF0), (0x53, 1)):
        ram = initial()
        report = bytes([0x5A, 0xA5, command, subtype]) + bytes(range(4, 32))
        receive(trace, ram, report + b"\0\0")
        assert not usb(trace, ram, busy=True)
        expected = bytearray(report)
        if command == 1:
            expected[17:19] = bytes([0x04, 0x85])
            expected[-1] = sum(expected[2:-1]) & 255
        # A busy EP3 retains queued replies. The new sequence number does
        # not bypass duplicate suppression on the report itself.
        receive(trace, ram, report + b"\x01\0")
        assert usb(trace, ram) == expected
        assert not usb(trace, ram)
        assert struct.unpack_from("<H", ram, offset("input_expiry_ticks"))[0] == 900


def test_queued_retry_after_selection(trace):
    # Scheduling must not make an identical USB retry look like a new
    # command. A distinct last byte must still get the next FIFO slot.
    for seq, size in product((0, 1, 255), (8, 32)):
        ram = initial()
        ram[offset("sequence")] = seq
        first = bytes.fromhex("5aa55306") + bytes(size - 4)
        second = first[:-1] + b"\x01"
        ram[SCRATCH:SCRATCH + size] = first
        trace.run("handle_output", ram, RAM + SCRATCH, size)
        trace.run("schedule_response", ram)
        for _ in range(7):
            trace.run("handle_output", ram, RAM + SCRATCH, size)
        ram[SCRATCH:SCRATCH + size] = second
        trace.run("handle_output", ram, RAM + SCRATCH, size)
        q = offset("radio_tx_queue")
        assert ram[q + 6:q + 8] == bytes([2, 0]), (seq, size)
        pos = offset("radio_tx_pool")
        for cmd in (first, second):
            assert ram[pos + 2:pos + 4 + size] == cmd + bytes(2)
            pos += 39
        assert receive(trace, ram, bytes([0xAA, seq, 0])) == [("tx", size + 3)]
        start = offset("response") + 6
        assert ram[start:start + size + 2] == first + bytes([(seq + 1) & 255, 0])


def test_vibration_output(trace):
    # Command 12 has a separate single slot. A newer packet replaces it
    # while queued commands continue to take precedence.
    src, saved = SCRATCH, offset("vibration_packet")
    flag, out = offset("vibration_ready"), offset("reply_bytes")
    for n, queued in product((4, 8, 32, 36), (False, True)):
        ram = initial()
        ram[offset("sequence")] = 0x72
        for value in (3, 5):
            packet = b"\x5a\xa5\x12" + bytes([value]) * (n - 3)
            ram[src:src + n] = packet
            trace.run("handle_output", ram, RAM + src, n)
            assert ram[flag] == 1 and ram[offset("vibration_length")] == n + 2
            assert ram[saved:saved + n] == packet
        q = offset("radio_tx_queue")
        assert ram[q + 6] == 0
        if queued:
            first = offset("radio_tx_pool")
            ram[first:first + 7] = bytes([5, 2, 0x5A, 0xA5, 0x53, 0, 0])
            ram[q + 6] = 1
            trace.run("schedule_response", ram)
            assert ram[flag] == 1 and ram[out + 2] == 0x53
            ram[q + 7] = 1
        trace.run("schedule_response", ram)
        assert not ram[flag] and ram[offset("sent_reply") + KIND] == 3
        assert ram[out:out + n + 2] == packet + bytes([0x72, 0])
        trace.run("schedule_response", ram)
        assert ram[offset("reply_size")] == 3


def test_v2_radio_stop_repeats(trace):
    ram = initial()
    ready, out = offset("vibration_ready"), offset("reply_bytes")
    reply_size = offset("reply_size")
    start = 1000

    def host(levels, tick, n=8):
        packet = b"\x5a\xa5\x12\x06" + bytes(levels) + bytes(n - 8)
        ram[SCRATCH:SCRATCH+n] = packet
        trace.run("handle_output", ram, RAM + SCRATCH, n, tick=tick)
        return packet

    def send(tick):
        trace.run("schedule_response", ram, tick=tick)
        data = bytes(ram[out:out+ram[reply_size]])
        trace.run("stage_response", ram)
        trace.run("commit_response", ram)
        return data

    # A selected frame does not consume a repeat until it is actually sent.
    running = host((11, 22, 33, 44), start)
    for _ in range(5):
        trace.run("schedule_response", ram, tick=start)
        assert ram[ready] == 3
    assert send(start)[:8] == running and ram[ready] == 2
    trace.run("schedule_response", ram, tick=start+1)
    trace.run("stage_response", ram)  # old running state is in flight
    stop = host((0, 0, 0, 0), start+2)
    assert ram[reply_size] == 3  # old prepared bytes were discarded immediately
    trace.run("commit_response", ram)
    assert ram[ready] == 3  # an old transaction cannot consume the new stop
    # Lose the first two copies: no acknowledgement is required to send again.
    for remaining in (2, 1, 0):
        assert send(start+3)[:8] == stop and ram[ready] == remaining
    assert ram[reply_size] == 3  # no fourth repeat even before next scheduling
    assert len(send(start+4)) == 3

    # Latest V2 wins even when a stop is pending, including padded USB reports.
    host((0, 0, 0, 0), start+5)
    current = host((90, 91, 0, 93), start+6, 32)
    assert send(start+7)[:32] == current
    # Window expiry wraps safely, and old prepared payload cannot escape it.
    now = 0xffff0000
    host((99, 0, 20, 0), now)
    trace.run("schedule_response", ram, tick=now)
    trace.run("schedule_response", ram, tick=(now + 30001*16)&0xffffffff)
    assert not ram[ready] and ram[reply_size] == 3
    host((99, 0, 20, 0), 2000)
    trace.run("usb_changed", ram, 2, tick=2001)
    assert ram[ready] == 3
    assert send(2002)[:8] == stop


def test_v2_stop_over_actual_radio_reply_path(trace):
    ram = initial()
    packet = bytes.fromhex("5aa5120600000000")
    ram[SCRATCH:SCRATCH+8] = packet
    trace.run("handle_output", ram, RAM+SCRATCH, 8, tick=1000)
    trace.run("schedule_response", ram, tick=1001)
    response = offset("response")
    ready = offset("vibration_ready")
    # The controller's ACK never advances: model the first three outbound
    # frames being lost. The real RX parser stages and retires each RF reply.
    for i in range(3):
        calls = receive(trace, ram, bytes([0xaa, 0, 0]))
        assert calls == [("tx", 11)]
        assert ram[response+6:response+14] == packet
        assert ram[ready] == 3-i
    calls = receive(trace, ram, bytes([0xaa, 0, 0]))
    assert calls == [("tx",4)] and ram[ready] == 0
    assert ram[response+4]==4


def test_v2_supersedes_ba_and_vice_versa(trace):
    ram = initial()
    ready, out = offset("vibration_ready"), offset("reply_bytes")
    q = offset("radio_tx_queue")
    ba = bytes([0,8,0,50,60,0,0,0])
    v2 = bytes.fromhex("5aa5120601020304")
    ordinary = bytes.fromhex("5aa55303000000")

    def host(packet):
        ram[SCRATCH:SCRATCH+len(packet)] = packet
        trace.run("handle_output", ram, RAM + SCRATCH, len(packet), tick=1000)

    host(ba)
    host(ordinary)
    trace.run("schedule_response", ram, tick=1000)
    assert ram[out+2] == 0xba and ram[offset("remaining_repeats")]
    host(v2)
    assert ram[offset("reply_size")] == 3 and not ram[offset("remaining_repeats")]
    assert ram[q+6] == 1  # only unrelated command remains
    # V2 and ordinary commands alternate despite newer V2 states continuously arriving.
    for expected in (0x12, 0x53)*8:
        host(v2)
        trace.run("schedule_response", ram, tick=1001)
        assert ram[out+2] == expected
        trace.run("stage_response", ram)
        trace.run("commit_response", ram)
    host(v2)
    trace.run("schedule_response", ram, tick=1002)
    host(ba)
    assert not ram[ready] and not ram[offset("vibration_v2")]
    assert not (ram[offset("reply_size")] > 3 and ram[out+2] == 0x12)
    trace.run("schedule_response", ram, tick=1003)
    assert ram[out+2] in (0x53,0xba)


def test_v2_ack_does_not_credit_unsent_ordinary_command(trace):
    ram=initial()
    v2=bytes.fromhex("5aa5120601020304")
    ordinary=bytes.fromhex("5aa55303000000")
    for packet in (ordinary,v2):
        ram[SCRATCH:SCRATCH+len(packet)]=packet
        trace.run("handle_output",ram,RAM+SCRATCH,len(packet),tick=1000)
    front=offset("radio_tx_pool")
    assert ram[front+1]==2
    trace.run("schedule_response",ram,tick=1000)
    assert receive(trace,ram,bytes([0xaa,0,0]))==[("tx",11)]
    # The timer commits the V2 send before the acknowledgement arrives.
    trace.run("commit_response",ram)
    trace.run("schedule_response",ram,tick=1001)
    # This ACK is for V2, not the queued 0x53 which is sent now.
    receive(trace,ram,bytes([0xaa,1,0]))
    assert ram[front+1]==2
    assert ram[offset("response")+8]==0x53
    trace.run("commit_response",ram)
    receive(trace,ram,bytes([0xaa,2,0]))
    assert ram[front+1]==1


def test_v2_budget_counts_after_unacked_timed_reply(trace):
    ram=initial()
    packet=bytes.fromhex("5aa5120600000000")
    ram[SCRATCH:SCRATCH+8]=packet
    trace.run("handle_output",ram,RAM+SCRATCH,8,tick=1000)
    # The timed item is no longer eligible, but its previous send may still
    # await an ACK. A V2 response must not be sent without charging its budget.
    sent=offset("sent_reply")
    ram[sent:sent+4]=bytes((2,0,9,0))  # REPLY_TIMED
    trace.run("schedule_response",ram,tick=1001)
    trace.run("stage_response",ram)
    trace.run("commit_response",ram)
    assert ram[offset("vibration_ready")]==2
    assert ram[sent]==3  # actual newer transmission, not credit to timed slot


def test_v2_truncated_claim_is_not_a_stop(trace):
    ram=initial()
    packet = bytes.fromhex("5aa5120601020304")
    ram[SCRATCH:SCRATCH+8] = packet
    trace.run("handle_output", ram, RAM+SCRATCH, 8, tick=1500)
    saved = offset("vibration_packet")
    for n in range(4,8):
        ram[SCRATCH:SCRATCH+8] = bytes.fromhex("5aa5120600000000")
        trace.run("handle_output", ram, RAM+SCRATCH, n, tick=1501)
        assert ram[offset("vibration_ready")] == 3
        assert ram[saved:saved+8] == packet
    # Other header lengths continue on the upstream one-shot path.
    packet=bytes.fromhex("5aa5120500000000")
    ram[SCRATCH:SCRATCH+8] = packet
    trace.run("handle_output", ram, RAM+SCRATCH, 8, tick=1502)
    assert ram[offset("vibration_ready")] == 1 and not ram[offset("vibration_v2")]


def test_raw_input(trace):
    ram = initial()
    data = bytes([0, 20]) + bytes(range(2, 20))
    for length in (22, 24):
        receive(trace, ram, data + bytes(length - 20))
        assert ram[offset("input_ready")] == int(length == 22)
        assert ram[offset("raw_cache"):offset("raw_cache") + 20] == data
        ram[offset("input_ready")] = 0


def test_xinput(trace):
    # Mode zero and unknown values fall back to the mode 2 axis mask.
    for mode, magnitude in ((0, 448), (1, 256), (2, 448), (3, 496),
                            (4, 384), (5, 480), (255, 448)):
        ram = initial()
        ram[offset("stick_resolution")] = mode
        report = bytearray(32)
        report[:5] = b"\x5a\xa5\xee\x10\x01"
        # Buttons, extra flags, triggers, then signed axes in LX/LY/RX/RY order.
        struct.pack_into("<HHBB4h", report, 5, 0x1204, 0x55AA, 13, 245,
                         32767, -32767, 511, -511)
        report[-1] = sum(report[2:-1]) & 255
        receive(trace, ram, report + bytes(2))
        assert ram[offset("input_ready")] == 1
        expected = struct.pack("<BBHBB4h6x", 0, 20, 0x1204, 13, 245,
                               32767, -32768, magnitude, -magnitude)
        assert usb(trace, ram, endpoint=1) == expected
        assert ram[offset("input_ready")] == 0
        # The cache compares the unfiltered input and suppresses a duplicate.
        receive(trace, ram, report + b"\x01\x00")
        assert not usb(trace, ram, endpoint=1)


def test_gamepad_waits_for_endpoint(trace):
    # A report that finds EP1 busy stays pending and goes out on a later pass.
    # The flag is taken together with the report, with interrupts off, so a
    # report arriving from the radio in between is not lost.
    ram = initial()
    report = bytearray(32)
    report[:5] = b"\x5a\xa5\xee\x10\x01"
    struct.pack_into("<HHBB4h", report, 5, 0x0001, 0, 0, 0, 0, 0, 0, 0)
    report[-1] = sum(report[2:-1]) & 255
    receive(trace, ram, report + bytes(2))
    expected = struct.pack("<BBHBB4h6x", 0, 20, 0x0001, 0, 0, 0, 0, 0, 0)
    for _ in range(3):
        assert not usb(trace, ram, True, endpoint=1)
        assert ram[offset("input_ready")] == 1
    ready = symbols["input_ready"]
    writes, _ = trace.run("service_input", ram)
    enabled, cleared = 1, 0
    for address, _, value in writes:
        if address == IRQ_ENABLE:
            enabled = value & 1
        elif address == ready and not value:
            assert not enabled
            cleared += 1
        elif address == EP_DATA + 1:
            assert cleared == 1
    assert cleared == 1 and enabled == 1
    assert endpoint_payload(writes, 1) == expected
    assert ram[offset("input_ready")] == 0
    assert not usb(trace, ram, endpoint=1)


def test_motion(trace):
    # The cache holds Y before X. The EP1 payload holds X before Y.
    ram = initial()
    ram[offset("stick_resolution")] = 1
    ram[offset("input_ready")] = 1
    axes = (1024, -512, -1024, 2048)
    struct.pack_into("<BB4x4h", ram, offset("input_buffer"), 0, 20, *axes)
    assert usb(trace, ram, endpoint=1) == struct.pack("<BB4x4h6x", 0, 20, *axes)
    cache = struct.unpack_from("<4h", ram, offset("stick_positions"))
    assert cache == (axes[1], axes[0], axes[3], axes[2])
    for now, delta in ((16000, 0), (16001, -1), (32002, 1), (48003, -1)):
        writes, _ = trace.run("service_motion", ram, tick=now)
        report = struct.pack("<BB4x4h6x", 0, 20, *(v + delta for v in axes))
        assert endpoint_payload(writes, 1) == (report if delta else b"")


def test_motion_limits(trace):
    # The trigger compares cached unsigned words, even across a sign change.
    for previous, current, triggered in ((924, 1024, False), (923, 1024, True),
                                         (1124, 1024, False), (1125, 1024, True),
                                         (0xFFC0, 0, True)):
        ram = initial()
        ram[offset("input_ready")] = 1
        ram[offset("stick_resolution")] = 2
        struct.pack_into("<BB4x4h", ram, offset("input_buffer"), 0, 20, current, 0, 0, 0)
        struct.pack_into("<4H", ram, offset("previous_axes"), 0, previous, 0, 0)
        start = 0xFFFFF000
        usb(trace, ram, endpoint=1, tick=start)
        assert ram[offset("motion_state")] == int(triggered)
        assert struct.unpack_from("<H", ram, offset("previous_axes") + 2)[0] == (
            current if triggered else previous)
        for elapsed in (16000, 16001):
            tick = (start + elapsed) & 0xFFFFFFFF
            writes, _ = trace.run("service_motion", ram, tick=tick)
            sent = triggered and elapsed > 16000
            assert bool(endpoint_payload(writes, 1)) == sent
            assert ram[offset("motion_state")] == int(triggered) + int(sent)
            if sent:
                assert struct.unpack_from("<I", ram, offset("motion_step_tick"))[0] == tick

    # Step 199 still sends a report. Busy EP1 also ends the repeat sequence.
    for busy in (0, 1):
        ram = initial()
        ram[offset("motion_state")] = 2
        ram[offset("motion_step_count")] = 198
        for i, (phase, step) in enumerate(((2, 199), (0, 0), (0, 0)), 1):
            writes, _ = trace.run("service_motion", ram, tick=16001 * i, busy_ep=busy)
            assert bool(endpoint_payload(writes, 1)) == (i < 3 and not busy)
            assert ram[offset("motion_state")] == phase and ram[offset("motion_step_count")] == step


def test_desktop(trace):
    ram = initial()
    report = bytearray(32)
    report[:5] = b"\x5a\xa5\xee\x10\x1e"
    report[8] = 0xFF  # wheel
    struct.pack_into("<Bhh", report, 19, 0xE5, 300, -300)
    report[24:31] = bytes([2, 4, 5, 6, 0x17, 0xBA, 0xCC])
    report[-1] = sum(report[2:-1]) & 255
    receive(trace, ram, report + bytes(2))
    # A busy EP2 retains the change for the next tick.
    assert not usb(trace, ram, busy=True, endpoint=2, tick=16001)
    assert ram[offset("desktop_dirty_mask")] == 0x1E
    # The scheduler rotates through the four groups, one report per tick.
    reports = (
        bytes([3, 5, 127, 129, 255]),
        bytes([1, 2, 0, 4, 5, 6, 0, 0, 0]),
        bytes([4, 0x17, 0]),
        bytes([5, 0xBA, 0x0C]),
        b"",
    )
    for i, expected in enumerate(reports, 2):
        assert usb(trace, ram, endpoint=2, tick=i * 16001) == expected


def test_desktop_send_is_atomic(trace):
    # The radio interrupt stages key and mouse state in the variables the
    # main loop sends from. Sending, recording and clearing the pending bit
    # must happen with interrupts off, and the endpoint write with them.
    shared = [
        (symbols[name], size)
        for name, size in (("desktop_reported", 8), ("desktop_dirty_mask", 1), ("next_desktop", 1),
                           ("desktop_held", 8), ("desktop_input", 28))
    ]
    ram = initial()
    report = bytearray(32)
    report[:5] = b"\x5a\xa5\xee\x10\x1e"
    report[24:31] = bytes([2, 4, 5, 6, 0x17, 0xBA, 0xCC])
    report[-1] = sum(report[2:-1]) & 255
    receive(trace, ram, report + bytes(2))
    groups = bin(ram[offset("desktop_dirty_mask")]).count("1")
    assert groups == 3
    for i in range(2, 7):
        writes, _ = trace.run("service_input", ram, tick=i * 16001)
        enabled, masked, guarded = 1, 0, 0
        for address, _, value in writes:
            if address == IRQ_ENABLE:
                enabled = value & 1
                masked += not enabled
            elif address in (EP_DATA + 2, EP_CTRL + 2) or any(
                    start <= address < start + size for start, size in shared):
                assert not enabled, (i, hex(address))
                guarded += 1
        assert masked == 1 and enabled == 1, (i, masked, enabled)
        assert bool(guarded) == (i < 2 + groups), (i, guarded)
    assert not ram[offset("desktop_dirty_mask")]


def test_feedback(trace):
    # The two one-shot pairs enqueue a new command and leave prior repeats intact.
    src = SCRATCH
    levels = (0, 1, 0xA9, 0xAA, 0xAB, 0xBA, 0xBB, 0xBC, 0xFF)
    for previous, left, right in product(((0, 0), (7, 8)), levels, levels):
        if (left, right) == (0xAB, 0xBA):
            continue  # The reconnect sequence is tested separately.
        ram = initial()
        for motors in (previous, (left, right)):
            ram[src:src + 8] = bytes([0, 8, 0, *motors, 0, 0, 0])
            trace.run("handle_output", ram, RAM + src, 8)
        first = offset("radio_tx_pool")
        once = left == right and left in (0xAA, 0xBB)
        assert ram[offset("radio_tx_queue") + 6] == 1 + once
        if once:
            assert ram[first + 5:first + 7] == bytes(previous)
            first += 39
        assert ram[first:first + 7] == bytes([10, 2, 0x5A, 0xA5, 0xBA, left, right])
        cached = previous if once else (left, right)
        repeats = 255 if any(cached) else 2
        assert struct.unpack_from("<H", ram, offset("remaining_repeats"))[0] == repeats
        cache = offset("repeat_data")
        assert ram[cache + 3:cache + 5] == bytes(cached)


def test_short_host_reports(trace):
    # A report shorter than the prefix and command is ignored. A longer one is
    # padded with zeros and never completed by the report before it.
    src = SCRATCH
    frame = offset("host_frame")
    ram = initial()
    full = bytes.fromhex("5a a5 12 06") + bytes(range(0x40, 0x5C))
    ram[src:src + 32] = full
    trace.run("handle_output", ram, RAM + src, 32)
    assert ram[frame:frame + 36] == full + bytes(4)
    for length in (0, 1, 2):
        before = ram[:]
        trace.run("handle_output", ram, RAM + src, length)
        assert ram == before, length
    for length in (3, 5, 31):
        trace.run("handle_output", ram, RAM + src, length)
        assert ram[frame:frame + 36] == full[:length] + bytes(36 - length), length
    # Two bytes of an XInput report cannot borrow the earlier motor values.
    ram = initial()
    ram[src:src + 8] = bytes([0, 8, 0, 0x55, 0x66, 0, 0, 0])
    trace.run("handle_output", ram, RAM + src, 8)
    ram[src:src + 8] = bytes([0, 8, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF])
    trace.run("handle_output", ram, RAM + src, 3)
    assert ram[frame:frame + 8] == bytes([0, 8, 0xFF, 0, 0, 0, 0, 0])


def test_usb_feedback(trace):
    for status in (2, 3, 4):
        ram = initial()
        ram[SCRATCH:SCRATCH + 8] = bytes([0, 8, 0, 99, 50, 0, 0, 0])
        trace.run("handle_output", ram, RAM + SCRATCH, 8)
        trace.run("usb_changed", ram, status)
        first = offset("radio_tx_pool")
        assert ram[first + 5:first + 7] == bytes(2)
        assert ram[offset("remaining_repeats")] == 2
        trace.run("usb_changed", ram, 1)
        assert ram[offset("remaining_repeats")] == 2

    # Only a BA command at the front can be replaced during initial attachment.
    for command in (None, 0x53, 0xBA):
        ram = initial()
        first = offset("radio_tx_pool")
        cache = offset("repeat_data")
        if command is not None:
            ram[offset("radio_tx_queue") + 6] = 1
            ram[first:first + 12] = bytes([10, 2, 0x5A, 0xA5, command, 7, 8]) + bytes(5)
        previous = ram[first:first + 12]
        trace.run("usb_changed", ram, 1)
        greeting = bytes.fromhex("5a a5 ba 30 30") + bytes(5)
        replaced = command == 0xBA
        assert ram[first:first + 12] == (bytes([10, 2]) + greeting if replaced else previous)
        assert ram[cache:cache + 10] == (greeting[:3] + bytes(7) if replaced else greeting)
        assert ram[offset("last_host_status")] == (0 if replaced else 1)
        assert struct.unpack_from("<H", ram, offset("remaining_repeats"))[0] == 254


def test_repeat_feedback(trace):
    # The 10 ms tick is strict. A stop repeat is consumed only when it was
    # actually queued; a busy queue leaves it pending for the next tick.
    src = SCRATCH
    for busy, moving in product((False, True), repeat=2):
        ram = initial()
        motors = bytes([7, 8]) if moving else bytes(2)
        ram[src:src + 8] = bytes([0, 8, 0]) + motors + bytes(3)
        trace.run("handle_output", ram, RAM + src, 8)
        queue = symbols["radio_tx_queue"]
        first = offset("radio_tx_pool")
        if not busy:
            trace.run("queue_reset", ram, queue)
            ram[first:first + 12] = bytes(12)
        expected = bytes([0x5A, 0xA5, 0xBA]) + motors + bytes(5)
        start = offset("repeat_data")
        assert ram[start:start + 10] == expected
        count = 255 if moving else 2
        for step in range(1, 6):
            for delta in (160000, 160001):
                tick = (step - 1) * 160001 + delta
                trace.run("service_repeat", ram, tick=tick)
                elapsed = step - (delta == 160000)
                if busy and elapsed >= 5:
                    assert ram[offset("rumble_counter")] == 5
                else:
                    assert ram[offset("rumble_counter")] == elapsed % 5
                assert struct.unpack_from("<H", ram, offset("remaining_repeats"))[0] == (
                    count - int(not moving and not busy and elapsed == 5)
                )
                assert ram[queue - RAM + 6] == int(busy or (not busy and elapsed == 5))
        if busy:
            # Freeing the queue lets the pending stop repeat go out without
            # having lost one of its two copies.
            trace.run("queue_reset", ram, queue)
            ram[first:first + 12] = bytes(12)
            trace.run("service_repeat", ram, tick=6 * 160001)
            assert struct.unpack_from("<H", ram, offset("remaining_repeats"))[0] == (
                255 if moving else 1
            )
            assert ram[queue - RAM + 6] == 1
        assert ram[first:first + 12] == bytes([10, 2]) + expected


@pytest.mark.parametrize("old,new", [(73, 0), (0, 73)])
def test_superseded_rumble_before_next_schedule(trace, old, new):
    # USB can replace a BA after the main loop selected it but before
    # the radio interrupt copies the prepared reply into the TX buffer.
    for sent in (0, 1, 2):
        ram = initial()

        def host(level):
            ram[SCRATCH:SCRATCH + 8] = bytes([0, 8, 0, level, level, 0, 0, 0])
            trace.run("handle_output", ram, RAM + SCRATCH, 8)

        def frame():
            receive(trace, ram, bytes([0xAA, ram[offset("sequence")], 0]))
            pos = offset("response")
            return ram[pos + 6:pos + 5 + ram[pos + 4]]

        host(old)
        trace.run("schedule_response", ram)
        for _ in range(sent):
            assert frame()[:5] == bytes([0x5A, 0xA5, 0xBA, old, old])
        host(new)
        assert len(frame()) == 3, sent
        trace.run("schedule_response", ram)
        assert frame()[:5] == bytes([0x5A, 0xA5, 0xBA, new, new])


def test_rumble_preserves_current_reply(trace):
    for ordinary in (False, True):
        ram = initial()
        ba = bytes([0, 8, 0, 73, 73, 0, 0, 0])
        first = bytes.fromhex("5aa55303000000") if ordinary else ba
        ram[SCRATCH:SCRATCH + len(first)] = first
        trace.run("handle_output", ram, RAM + SCRATCH, len(first))
        trace.run("schedule_response", ram)
        ram[SCRATCH:SCRATCH + 8] = ba
        trace.run("handle_output", ram, RAM + SCRATCH, 8)
        receive(trace, ram, bytes([0xAA, 0, 0]))
        pos = offset("response") + 6
        expected = first if ordinary else bytes.fromhex("5aa5ba4949000000")
        assert ram[pos:pos + len(expected)] == expected


def test_stop_cancellation(trace):
    # A new motor effect replaces the oldest queued motor command and removes
    # later stale motor commands, including a stop and a one-shot queued
    # behind another host command.
    src = SCRATCH
    other = (b"\x5a\xa5\x53" + bytes(range(1, 29))).ljust(32, b"\0")
    for queued in (False, True):
        ram = initial()
        if queued:
            ram[src:src + 32] = other
            trace.run("handle_output", ram, RAM + src, 32)
        # Queue a stop, a one-shot pair, then a new effect.
        for motors in ((0, 0), (0xAA, 0xAA), (0x33, 0x44)):
            ram[src:src + 8] = bytes([0, 8, 0, *motors, 0, 0, 0])
            trace.run("handle_output", ram, RAM + src, 8)
        q = offset("radio_tx_queue")
        pool = offset("radio_tx_pool")
        stride = 39
        assert ram[q + 6] == (2 if queued else 1)
        slot = pool + (stride if queued else 0)
        assert ram[slot:slot + 7] == bytes([10, 2, 0x5A, 0xA5, 0xBA, 0x33, 0x44])
        if queued:
            assert ram[pool:pool + 3] == bytes([34, 2, 0x5A])


def test_link_reset_feedback(trace):
    # Losing the radio link drops pending vibration and queued replies, so a
    # stale stop or effect is not delivered to the next controller.
    ram = initial()
    q = offset("radio_tx_queue")
    first = offset("radio_tx_pool")
    ram[q + 6] = 1
    ram[first:first + 7] = bytes([10, 2, 0x5A, 0xA5, 0xBA, 0x11, 0x22])
    ram[offset("pending") + 41] = 1
    ram[offset("vibration_ready")] = 1
    ram[offset("vibration_length")] = 10
    ram[offset("remaining_repeats")] = 2
    ram[offset("link_phase")] = 1  # LINK_MONITOR
    ram[offset("disconnect_delay")] = 0
    ram[offset("usb_enabled")] = 2
    trace.run("tick_link", ram)
    assert ram[q + 6] == 0
    assert ram[offset("pending") + 41] == 0
    assert ram[offset("vibration_ready")] == 0
    assert ram[offset("remaining_repeats")] == 0
    assert ram[offset("sequence")] == 0


def test_reconnect(trace):
    # Three recognized motor pairs arm a pull-up cycle on the following output.
    src = SCRATCH
    first, second, ordinary = (0xAB, 0xBA), (0xBA, 0xAB), (7, 8)
    for sequence in ((first, second, first), (first,), (first, second)):
        ram = initial()
        for step, motors in enumerate(sequence, 1):
            ram[src:src + 8] = bytes([0, 8, 0, *motors, 0, 0, 0])
            _, calls = trace.run("handle_output", ram, RAM + src, 8)
            assert not calls and ram[offset("reconnect_state")] == step
        ram[src + 3:src + 5] = bytes(ordinary)
        _, calls = trace.run("handle_output", ram, RAM + src, 8)
        assert ram[offset("reconnect_state")] == 0
        if len(sequence) == 3:
            assert calls == [("pullup", 0x35), ("delay", 100000), ("pullup", 0xB5)]
            assert ram[offset("radio_tx_queue") + 6] == 0
        else:
            assert not calls and ram[offset("radio_tx_queue") + 6] == 1


def test_pairing_levels(trace):
    # A jump of 17 skips the filter but still changes the comparison
    # level for the next observation. Exactly 16 is accepted.
    for delta in (-17, -16, 0, 16, 17):
        ram = initial()
        start = 90
        average = start
        last = 0
        for level in (start, start + delta, start + delta):
            stage_frame(ram, struct.pack("<IIB", 0, 1, 0), kind=1, rssi=level)
            trace.run("rx_done", ram)
            if abs(last - level) <= 16:
                average = (average * 2 + level) // 3
            assert ram[offset("recent_pair_rssi")] == level
            assert struct.unpack_from("<I", ram, offset("smoothed_rssi"))[0] == average
            last = level


def test_pairing(trace):
    token, receiver = 0xAABBCC01, 0x12345678
    ram = initial()
    struct.pack_into("<I", ram, offset("receiver_id"), receiver)
    for state in (0, 1):
        ram[offset("pair_state")] = state
        # Pair frames have one additional radio byte beyond the two IDs.
        body = struct.pack("<IIB", 0, token, 0)
        for _ in range(3):
            calls = receive(trace, ram, body, kind=1)
        response = struct.unpack_from("<IBBII", ram, offset("response"))
        assert response == (11, 10, 1, receiver, token)
        assert calls == ([("tx", 10)] if state else [])


def test_commit_timed_reply(trace):
    # The queue owner can cancel or reuse a slot between selection and commit.
    for slot, active, same_token in product(range(4), (0, 1), (0, 1)):
        ram = initial()
        ram[offset("next_reply") + KIND] = 2
        ram[offset("next_reply") + SLOT] = slot
        ram[offset("next_reply") + TOKEN] = 255
        ram[offset("sequence")] = 37
        trace.run("stage_response", ram)
        assert ram[offset("staged_reply") + KIND] == 2 and ram[offset("staged_reply") + TOKEN] == 255
        status = offset("pending") + PENDING.size * slot + 41
        ram[status:status + 3] = bytes([active, 4, 255 if same_token else 0])
        trace.run("commit_response", ram)
        accepted = active and same_token
        assert ram[status + 1] == 4 + accepted
        assert ram[offset("sent_reply") + KIND] == (2 if accepted else 0)
        assert ram[offset("sent_reply") + SLOT] == (slot if accepted else 255)
        assert ram[offset("sent_reply") + SEQUENCE] == 37 and ram[offset("sent_reply") + TOKEN] == 255
        assert not ram[offset("staged_reply") + KIND] and ram[offset("staged_reply") + SLOT] == 255
        before = bytes(ram)
        writes, _ = trace.run("commit_response", ram)
        assert not writes and ram == before


def test_acknowledge(trace):
    # A sync frame is long enough to carry an ACK but has no report to route.
    def sync(ram, seq):
        ram[SCRATCH:SCRATCH + 3] = bytes([0xAA, seq, 0])
        trace.run("route_input", ram, RAM + SCRATCH, 3)

    # A late ACK for the previous effect cannot consume the stop.
    ram = initial()
    for level in (70, 0):
        ram[SCRATCH:SCRATCH + 8] = bytes([0, 8, 0, level, level, 0, 0, 0])
        trace.run("handle_output", ram, RAM + SCRATCH, 8)
        if level:
            ram[offset("radio_tx_pool") + 1] = 1
            ram[offset("sent_reply") + KIND] = 1
    sync(ram, 0)
    assert ram[offset("radio_tx_queue") + 7] == 0
    assert ram[offset("radio_tx_pool") + 1] == 2

    errors = offset("seq_error_streak")
    queue = offset("radio_tx_queue")
    repeats = offset("radio_tx_pool") + 1
    for seq, remaining in product((37, 255), (0, 1, 2)):
        ram = initial()
        ram[offset("sequence")] = seq
        ram[offset("sent_reply") + KIND] = 1
        ram[queue + 6] = 1
        ram[repeats] = remaining
        struct.pack_into("<H", ram, errors, 4999)
        sync(ram, seq)
        assert ram[errors:errors + 2] == b"\0\0"
        assert ram[offset("sequence")] == (seq + 1) % 256
        assert ram[repeats] == max(0, remaining - 1)
        assert ram[queue + 7] == int(remaining == 1)
        assert ram[offset("sent_reply") + KIND] == int(remaining == 2)
        if remaining == 2:
            assert ram[offset("sent_reply") + SEQUENCE] == (seq + 1) % 256

    # At the threshold the receiver adopts the peer sequence. Only a
    # queued reply consumes a queue entry, even if more repeats were due.
    for kind, occupied in product((1, 2, 3, 4), (0, 1)):
        ram = initial()
        ram[offset("sequence")] = 19
        ram[offset("sent_reply") + KIND] = kind
        ram[offset("sent_reply") + SLOT] = 2
        ram[queue + 6] = occupied
        ram[repeats] = 2
        struct.pack_into("<H", ram, errors, 4998)
        sync(ram, 82)
        assert struct.unpack_from("<H", ram, errors)[0] == 4999
        assert ram[offset("sent_reply") + KIND] == kind and ram[offset("sequence")] == 19
        assert not ram[queue + 7]
        sync(ram, 82)
        assert ram[errors:errors + 2] == b"\0\0" and ram[offset("sequence")] == 82
        assert ram[offset("sent_reply") + KIND] == 0 and ram[offset("sent_reply") + SLOT] == 255
        assert ram[queue + 7] == int(kind == 1 and occupied)
        assert ram[repeats] == 2

    # The pending slot and the next scheduled reply can go stale independently.
    for slot, current, next_matches in product(range(4), (0, 1), (0, 1)):
        ram = initial()
        for prefix in ("sent", "next"):
            ram[offset(prefix + "_reply") + KIND] = 2
            ram[offset(prefix + "_reply") + SLOT] = slot
        ram[offset("sent_reply") + TOKEN] = 17
        ram[offset("next_reply") + TOKEN] = 17 if next_matches else 18
        status = offset("pending") + PENDING.size * slot + 41
        ram[status:status + 3] = bytes([1, 2, 17 if current else 18])
        sync(ram, 0)
        assert ram[status] == 1 - current
        assert ram[offset("sent_reply") + KIND] == 0 and ram[offset("sent_reply") + SLOT] == 255
        assert ram[offset("next_reply") + KIND] == (4 if next_matches else 2)
        assert ram[offset("next_reply") + SLOT] == (255 if next_matches else slot)
        assert ram[offset("next_reply") + TOKEN] == (0 if next_matches else 18)
        if next_matches:
            start = offset("reply_bytes")
            assert ram[start:start + 3] == bytes([ram[offset("link_code")], 1, 0])


def pending_priority(trace):
    """Seed ages and retry counts after filling slots through the USB handler."""
    table = offset("pending")
    src = SCRATCH

    now = 16

    def submit(ram, tag):
        cmd = bytes([0x5A, 0xA5, 0x57, 27, tag]) + bytes(27)
        ram[src:src + len(cmd)] = cmd
        trace.run("handle_output", ram, RAM + src, len(cmd), tick=now)

    def set_age(ram, slot, age):
        start = (now - age) & 0xFFFFFFFF
        struct.pack_into("<I", ram, table + PENDING.size * slot + 44, start)

    # A per-occupancy limit skips the request. Only 30 attempts retire it.
    # Retiring one slot changes the limit for all remaining slots.
    for attempts, ages, selected in (
        ((29,), (1,), 0),
        ((30,), (1,), None),
        ((14, 15), (1, 2), 0),
        ((15, 15), (1, 2), None),
        ((6, 7, 7), (1, 2, 3), 0),
        ((7, 7, 7), (1, 2, 3), None),
        ((3, 4, 4, 4), (1, 2, 3, 4), 0),
        ((4, 4, 4, 4), (1, 2, 3, 4), None),
        ((4, 5, 30, 6), (1, 2, 3, 4), 0),
        ((1, 0, 1), (3, 1, 2), 1),
        ((1, 1, 1), (1, 3, 2), 1),
        ((1, 1, 1), (3, 3, 2), 0),
    ):
        ram = initial()
        for slot in range(len(attempts)):
            submit(ram, slot)
        for slot, (tries, age) in enumerate(zip(attempts, ages, strict=True)):
            set_age(ram, slot, age * 12)
            ram[table + PENDING.size * slot + 42] = tries
        trace.run("schedule_response", ram, tick=now)
        for slot, tries in enumerate(attempts):
            assert ram[table + PENDING.size * slot + 41] == int(tries < 30), (attempts, slot)
        if selected is None:
            assert ram[offset("sent_reply") + KIND] == 4 and ram[offset("reply_size")] == 3
        else:
            assert ram[offset("next_reply") + KIND] == 2
            assert ram[offset("next_reply") + SLOT] == selected
            assert ram[offset("reply_bytes") + 4] == selected

    # Replacing the oldest slot wraps its token without disturbing its neighbors.
    ram = initial()
    for slot in range(4):
        submit(ram, slot)
    for slot, age in enumerate((16, 17, 48, 8)):
        set_age(ram, slot, age)
    ram[table + PENDING.size * 2 + 43] = 255
    before = ram[table:table + 4 * PENDING.size]
    submit(ram, 9)
    for slot in range(4):
        pos = slot * PENDING.size
        entry = ram[table + pos:table + pos + PENDING.size]
        if slot == 2:
            assert entry[4] == 9 and entry[40:44] == bytes([34, 1, 0, 0])
            assert PENDING.unpack(entry)[-1] == now
        else:
            assert entry == before[pos:pos + PENDING.size]


def reply_selection_is_atomic(trace):
    # The radio interrupt reads the reply bytes and the record of which reply
    # they are. The main loop must change them only with interrupts off.
    shared = [
        (RAM + offset(name), size)
        for name, size in (("reply_bytes", 39), ("reply_size", 1), ("next_reply", 4), ("sent_reply", 4))
    ]

    def check(ram, label):
        writes, _ = trace.run("schedule_response", ram, tick=1600)
        enabled, masked, guarded = 1, 0, 0
        for address, _, value in writes:
            if address == IRQ_ENABLE:
                enabled = value & 1
                masked += not enabled
            elif any(start <= address < start + size for start, size in shared):
                assert not enabled, (label, hex(address))
                guarded += 1
        assert masked == 1 and enabled == 1 and guarded, (label, masked, enabled, guarded)

    check(initial(), "short")

    ram = initial()
    cmd = bytes([0x5A, 0xA5, 0x57, 27, 1]) + bytes(27)
    ram[SCRATCH:SCRATCH + len(cmd)] = cmd
    trace.run("handle_output", ram, RAM + SCRATCH, len(cmd), tick=1600)
    check(ram, "timed")

    ram = initial()
    cmd = bytes([0x5A, 0xA5, 0x20]) + bytes(29)
    ram[SCRATCH:SCRATCH + len(cmd)] = cmd
    trace.run("handle_output", ram, RAM + SCRATCH, len(cmd), tick=1600)
    assert ram[offset("radio_tx_queue") + 6] == 1
    check(ram, "queued")

    ram = initial()
    cmd = bytes([0x5A, 0xA5, 0x12]) + bytes(29)
    ram[SCRATCH:SCRATCH + len(cmd)] = cmd
    trace.run("handle_output", ram, RAM + SCRATCH, len(cmd), tick=1600)
    assert ram[offset("vibration_ready")] == 1
    check(ram, "special")


def test_pending_commands(trace):
    # Timed output expires strictly after 30 ms. Include clock wraparound.
    for start, elapsed in product((100, 0xFFFF0000), (0, 29999, 30000, 30001)):
        ram = initial()
        cmd = b"\x5a\xa5\x57" + bytes(range(3, 32))
        src = SCRATCH
        ram[src : src + len(cmd)] = cmd
        trace.run("handle_output", ram, RAM + src, len(cmd), tick=start)
        entry = offset("pending")
        assert ram[entry : entry + 32] == cmd
        assert ram[entry + 40 : entry + 44] == bytes([34, 1, 0, 1])
        now = (start + elapsed * 16) & 0xFFFFFFFF
        trace.run("schedule_response", ram, tick=now)
        live = elapsed <= 30000
        assert ram[entry + 41] == int(live)
        assert ram[offset("reply_size")] == (34 if live else 3)
        if live:
            trace.run("stage_response", ram)
            trace.run("commit_response", ram)
            assert ram[entry + 42] == 1
            receive(trace, ram, b"\xaa\x00\x00")
            assert ram[entry + 41] == 0


def test_complete_stick_config_and_truncation_ack(trace):
    # Main/RF always sends a complete 32-byte report including subtype 06.
    # A short one may carry a valid link ACK, but may not configure sticks.
    for seq in (0, 254, 255):
        ram = initial()
        ram[offset("stick_resolution")] = 2
        ram[offset("sequence")] = seq
        cmd = bytes.fromhex("5aa55303000000")
        ram[SCRATCH:SCRATCH + len(cmd)] = cmd
        trace.run("handle_output", ram, RAM + SCRATCH, len(cmd))
        trace.run("schedule_response", ram)
        for i in range(2):
            current = (seq + i) & 255
            short = bytes.fromhex("5aa5ee0605") + bytes((current, 0))
            receive(trace, ram, short)
            assert ram[offset("sequence")] == (current + 1) & 255
            assert ram[offset("stick_resolution")] == 2
        q = offset("radio_tx_queue")
        assert ram[q + 6:q + 8] == bytes((1, 1))
        full = bytes.fromhex("5aa5ee0605") + bytes(27)
        receive(trace, ram, full + bytes((ram[offset("sequence")], 0)))
        assert ram[offset("stick_resolution")] == 5


def test_identical_request_after_retirement_is_not_lost(trace):
    for seq, n in product((0, 1, 254, 255), (8, 32)):
        ram = initial()
        ram[offset("sequence")] = seq
        cmd = bytes.fromhex("5aa55306") + bytes(n - 4)
        ram[SCRATCH:SCRATCH + n] = cmd
        trace.run("handle_output", ram, RAM + SCRATCH, n)
        q = offset("radio_tx_queue")
        for _ in range(2):
            trace.run("schedule_response", ram)
            trace.run("handle_output", ram, RAM + SCRATCH, n)
            assert ram[q + 6:q + 8] == bytes((1, 0))
            receive(trace, ram, bytes((0xAA, ram[offset("sequence")], 0)))
        assert ram[q + 6:q + 8] == bytes((1, 1))
        trace.run("handle_output", ram, RAM + SCRATCH, n)
        assert ram[q + 6:q + 8] == bytes((2, 1))
        trace.run("schedule_response", ram)
        assert receive(trace, ram, bytes((0xAA, ram[offset("sequence")], 0))) == [("tx", n + 3)]
        pos = offset("response") + 6
        assert ram[pos:pos+n] == cmd


def test_ba_replacement_does_not_consume_timed_reply(trace):
    for old, new in ((73, 0), (0, 73)):
        ram = initial()

        def host(packet):
            ram[SCRATCH:SCRATCH + len(packet)] = packet
            trace.run("handle_output", ram, RAM + SCRATCH, len(packet), tick=16)

        host(bytes((0,8,0,old,old,0,0,0)))
        # A timed feedback stream gets priority over the BA.
        timed = b"\x5a\xa5\x57\x1b" + bytes(range(4,32))
        host(timed)
        trace.run("schedule_response", ram, tick=16)
        nxt = offset("next_reply")
        held = ram[nxt:nxt+4]
        assert held[KIND] == 2
        host(bytes((0,8,0,new,new,0,0,0)))
        assert ram[nxt:nxt+4] == held
        assert receive(trace, ram, b"\xaa\x00\x00") == [("tx",35)]
        pos = offset("response") + 6
        assert ram[pos:pos+len(timed)] == timed
        assert ram[offset("pending") + 41] == 1
        receive(trace, ram, bytes((0xAA, ram[offset("sequence")], 0)))
        assert ram[offset("pending") + 41] == 0
        # The timed ACK must not consume the newer BA; it gets scheduled next.
        trace.run("schedule_response", ram, tick=16)
        assert receive(trace, ram, bytes((0xAA, ram[offset("sequence")], 0))) == [("tx", 11)]
        assert ram[pos:pos+5] == bytes((0x5A,0xA5,0xBA,new,new))


def test_motor_compaction_preserves_wrapped_fifo(trace):
    # Populate every slot through the actual USB handler with distinct BA
    # vendor commands and ordinary commands, including queue cursor wrap.
    # Superseding a motor state must retain the exact order, payload and
    # remaining retry counts of all unrelated commands.
    # The unoptimized eight-slot BA path exceeds the usual 5000-instruction
    # fixture cap. Use a larger bounded cap so this also tests its semantics.
    class LongReceiver(Receiver):
        def call(self, ram, *args, **kwargs):
            return super().call(ram, *args, limit=20000, **kwargs)

    trace.runners["handle_output"] = LongReceiver(trace.rom, "handle_output")
    q, pool = offset("radio_tx_queue"), offset("radio_tx_pool")

    def contents(ram):
        head, tail = ram[q+6:q+8]
        result = []
        for i in range((head-tail) & 255):
            pos = pool + ((tail+i) & 7)*39
            result.append(bytes(ram[pos:pos+2+ram[pos]]))
        return result

    for tail, mask, action in product((7, 253), (0, 0xAD, 0xAA, 0xFF),
                                      ("v2", "same", "stop")):
        ram = initial()
        ram[q+6:q+8] = bytes((tail,tail))

        def host(packet):
            ram[SCRATCH:SCRATCH+len(packet)] = packet
            writes, _ = trace.run("handle_output",ram,RAM+SCRATCH,len(packet),tick=1000)
            irq_enabled = True
            for addr, _, value in writes:
                if addr == IRQ_ENABLE:
                    irq_enabled = bool(value & 1)
                elif (RAM+q+6 <= addr < RAM+q+8 or RAM+pool <= addr < RAM+pool+8*39):
                    assert not irq_enabled, (tail,mask,action,hex(addr))
            assert irq_enabled

        oldest = None
        for i in range(8):
            if mask & (1 << i):
                packet = bytes((0x5A,0xA5,0xBA,30+i,40+i,0,0,0))
                if oldest is None:
                    oldest = packet
            else:
                packet = bytes((0x5A,0xA5,0x53,i,1,2,3,4))
            host(packet)
        ram[pool+(tail & 7)*39+1] = 1  # head has already used one retry
        original = contents(ram)
        assert len(original) == 8
        trace.run("schedule_response",ram,tick=1000)
        if action == "v2":
            host(bytes.fromhex("5aa5120600000000"))
            expected = [entry for entry in original if entry[4] != 0xBA]
        else:
            levels = oldest[3:5] if oldest and action == "same" else b"\0\0"
            host(bytes((0,8,0))+levels+bytes(3))
            expected = []
            retained_ba = False
            for entry in original:
                if entry[4] != 0xBA:
                    expected.append(entry)
                elif not retained_ba:
                    payload = bytes((0x5A,0xA5,0xBA))+levels+bytes(5)
                    repeats = entry[1] if entry[2:] == payload else 2
                    expected.append(bytes((10,repeats))+payload)
                    retained_ba = True
        assert contents(ram) == expected, (tail,mask,action)
        assert ram[q+7] == tail
        assert ram[q+6] == (tail+len(expected)) & 255


def test_stock_stick_option_frames(trace):
    """Normal 03/13 full host reports enter the receiver FIFO unchanged."""
    ram = initial()
    frames = (b"\x5a\xa5\x03\x02", b"\x5a\xa5\x13\x04\x05\0",
              b"\x5a\xa5\x13\x04\x07\1")
    reports = []
    for prefix in frames:
        padded = prefix.ljust(31, b"\0")
        report = padded + bytes([sum(padded[2:]) & 255])
        reports.append(report)
        ram[SCRATCH:SCRATCH + 32] = report
        trace.run("handle_output", ram, RAM + SCRATCH, 32)
    q = offset("radio_tx_queue")
    assert ram[q + 6:q + 8] == bytes([len(frames), 0])
    pos = offset("radio_tx_pool")
    for report in reports:
        assert ram[pos + 2:pos + 36] == report + bytes(2)
        pos += 39
