"""Exchange pairing, channel and diagnostic frames after both image checks.

Run the linked controller's main loop, including the real command queue and
frame producer. Transfer the body intact using synthetic B80 RX metadata.
There is no timing model, radio access or asynchronous DMA in this test.
"""

from itertools import product
from struct import pack, pack_into, unpack_from

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1

from match import BUILD, NAMES, TARGET
from tc32 import IO, RAM, Routine, firmware, initial_ram, offset, symbol_addresses, symbols, u
from test_tx import DMA3_ADDR, EE, EF, packet, report
from test_receiver import (
    Receiver, endpoint_payload, initial, stage_frame,
)

PAD_IMAGE = BUILD.parent / "controller" / NAMES["controller"]
PAD_ELF = PAD_IMAGE.with_suffix(".elf").read_bytes()
PAD = symbol_addresses(PAD_ELF)


class Controller(Routine):
    def __init__(self, entry):
        super().__init__(PAD_IMAGE.with_suffix(".bin").read_bytes(), PAD[entry])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.skip = {PAD[name] for name in (
            "expire_output", "poll_usb", "service_vendor", "update_path",
            "rf_set_power_level_index", "uart_reply", "analog_write",
        )}

    def code(self, c, pc, n, arg):
        if pc == PAD["__modsi3"]:
            # TC32 division uses a status-register instruction outside Thumb-1.
            index, count = c.reg_read(UC_ARM_REG_R0), c.reg_read(UC_ARM_REG_R1)
            assert 1 <= index <= count == 10
            c.reg_write(UC_ARM_REG_R0, index % count)
        elif pc not in self.skip:
            return super().code(c, pc, n, arg)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def transmit(self, tx, rx):
        ram = initial_ram(PAD_ELF)
        ram[PAD["radio_link_state"] - RAM] = 3
        ram[PAD["peer_synced"] - RAM] = 1
        cfg = PAD["app_config"] - RAM
        ram[cfg + 10] = 1  # Radio mode
        ram[cfg + 15] = 1  # Sample packet counts
        pack_into("<HH", ram, PAD["packet_counter"] - RAM, tx, rx)
        self.c.mem_write(IO, bytes(0x2000))
        self.c.mem_write(IO + 0x508, bytes([1]))
        self.c.mem_write(IO + 0x740, pack("<I", 16000001))
        _, state = self.call(bytes(ram))
        for name in ("queue_command", "queue_push"):
            assert PAD[name] in self.visited, name
        source, = unpack_from("<I", state, PAD["rf_tx_source"] - RAM)
        assert source in (PAD["tx"], PAD["tx"] + 40)
        pos = source - RAM
        assert unpack_from("<IBB", state, pos) == (36, 35, 2)
        body = bytes(state[pos + 6:pos + 40])
        queued = PAD["command_storage"] - RAM
        assert state[queued:queued + 34] == bytes([32, 2]) + body[:32]
        return body


def pairing(receiver):
    init = Controller("init_link")
    tx = Controller("service_tx")
    rx = Controller("parse_response")
    callback = Receiver(firmware(), "check_id")
    access_id = 0x345678AB
    controller_id = 0x123456CD
    token = (controller_id & ~255) | 1
    paired = PAD["paired_receiver_id"] - RAM
    for previous in (0, access_id, 0x12345678):
        pad = initial_ram(PAD_ELF)
        # Exercise automatic pairing with no record and explicit re-pairing.
        pad[PAD["pairing_enabled"] - RAM] = int(previous != 0)
        pack_into("<I", pad, PAD["tx_settings"] - RAM, controller_id)
        pack_into("<I", pad, paired, previous)
        _, pad = init.call(bytes(pad))
        assert pad[PAD["radio_link_state"] - RAM] == 2
        _, pad = tx.call(bytes(pad))
        source, = unpack_from("<I", pad, PAD["rf_tx_source"] - RAM)
        assert source == PAD["pair_packet"]
        request = source - RAM
        assert unpack_from("<IBBII", pad, request) == (11, 10, 1, previous, token)

        # Pair packets contain eight ID bytes and one additional radio byte.
        # Supply a synthetic last byte in each direction.
        body = pad[request + 6:request + 14] + bytes(1)
        dongle = initial()
        pack_into("<I", dongle, offset("receiver_id"), access_id)
        for attempt in range(5):
            slot, _ = stage_frame(dongle, body, kind=1)
            dongle, _, calls = receiver.invoke(dongle, (), 0, 0)
            assert calls[1:] == ([("tx", 10)] if attempt == 4 else [])
            pending, = unpack_from("<I", dongle, offset("pair_callback"))
            if attempt < 2:
                assert not pending
                continue
            assert pending & ~1 == symbols["check_id"]
            dongle, _, _ = callback.invoke(dongle, (RAM + slot,), 0, 0)
            pack_into("<I", dongle, offset("pair_callback"), 0)
            assert dongle[offset("pair_state")] == int(attempt >= 3)
        pos = offset("response")
        assert unpack_from("<IBBII", dongle, pos) == (11, 10, 1, access_id, token)

        for valid in (False, True):
            state = pad.copy()
            buf = PAD["receive_buffer"] - RAM
            state[buf + 4:buf + 14] = dongle[pos + 4:pos + 14]
            state[buf] = state[buf + 4] + 11  # B80 receive length
            if not valid:
                state[buf + 10] ^= 1  # Different controller token
            _, result = rx.call(bytes(state))
            assert PAD["accept_link"] in rx.visited
            assert result[PAD["pair_flag"] - RAM] == valid
            assert result[PAD["pair_save_pending"] - RAM] == (valid and previous != access_id)
            assert unpack_from("<I", result, paired)[0] == (access_id if valid else previous)
    print("Pairing: 6 response cases checked for ID, token and pending save")


def channel_changes(receiver):
    """The receiver prepares its short reply before the next frame arrives."""
    tx = Controller("service_tx")
    rx = Controller("parse_response")
    schedule = Receiver(firmware(), "schedule_response")
    state = PAD["hop_state"] - RAM
    buf = PAD["receive_buffer"] - RAM
    response = offset("response")

    def tables(ram, symbols):
        return tuple(ram[symbols[name] - RAM:symbols[name] - RAM + size]
                     for name, size in (("hop_channels", 10), ("scan_order", 15)))

    for index, phase in product(range(10), (0, 1)):
        pad = initial_ram(PAD_ELF)
        pad[PAD["radio_link_state"] - RAM] = 3
        pad[PAD["peer_synced"] - RAM] = 1
        pad[state] = 2  # HOP_REQUEST
        pad[PAD["target_channel_index"] - RAM] = index
        pad[PAD["rf_hop_phase"] - RAM] = phase
        dongle = initial()
        dongle[offset("pairing")] = 0
        dongle[offset("link_established")] = 1
        original = tables(pad, PAD)
        assert original == tables(dongle, symbols)
        fixed = index in (0, 3, 6)
        request = 0 if fixed else original[0][index] | (phase << 7)
        for attempt in range(2):
            dongle, _, _ = schedule.invoke(dongle, (), 0, 0)
            _, pad = tx.call(bytes(pad))
            source, = unpack_from("<I", pad, PAD["rf_tx_source"] - RAM)
            assert source in (PAD["tx"], PAD["tx"] + 40)
            packet = source - RAM
            body = pad[packet + 6:packet + 40]
            assert body[-1] == request
            stage_frame(dongle, body)
            dongle, _, calls = receiver.invoke(dongle, (), 0, 0)
            assert calls[-1] == ("tx", 4)
            assert (symbols["rotate_channel"] in receiver.visited) == (not fixed and attempt == 0)
            ack = not fixed and attempt == 1
            assert dongle[response + 6] == (0xAB if ack else 0xAA)
            pad[buf + 4:buf + 9] = dongle[response + 4:response + 9]
            pad[buf] = pad[buf + 4] + 11
            _, pad = rx.call(bytes(pad))
            assert PAD["link_ack"] in rx.visited
            assert pad[state] == (3 if ack else 2)
            assert (tables(pad, PAD) != original) == ack
        assert tables(pad, PAD) == tables(dongle, symbols)
    print("Channel changes: all 10 slots and both phases passed over two frames each")


def held_input(receiver):
    """Keep A and RT held through UART, alternating radio TX, and both USB endpoints."""
    uart, tx, timer = (Controller(name) for name in ("parse_input", "service_tx", "tx_timer"))
    usb = Receiver(firmware(), "service_input")
    pad = initial_ram(PAD_ELF)
    pad[PAD["radio_link_state"] - RAM] = 3
    pad[PAD["peer_synced"] - RAM] = 1
    pad[PAD["app_config"] - RAM + 10] = 1
    dongle = initial()
    sequence = 0
    for sample in range(1, 33):
        for kind in (EE, EF):
            pack_into("<I32s", pad, PAD["uart_rx_frame"] - RAM, 32, report(kind, sample))
            _, pad = uart.call(bytes(pad))
            assert uart.result == 1
        _, pad = tx.call(bytes(pad))
        writes, pad = timer.call(bytes(pad))
        addr, = [v for a, n, v in writes if a == DMA3_ADDR and n == 2]
        kind = EE if sample % 2 else EF
        frame = pad[addr:addr + 40]
        assert frame[:-2] == packet(kind, sample)[:-2]
        assert frame[-2:] == bytes([sequence, 0])
        stage_frame(dongle, frame[6:])
        dongle, _, _ = receiver.invoke(dongle, (), 0, 0)
        dongle, writes, _ = usb.invoke(dongle, (), 0, 0)
        xinput, motion = (endpoint_payload(writes, ep) for ep in (1, 3))
        if kind == EE:
            assert not motion and xinput[:6] == bytes.fromhex("00 14 00 10 00 40")
        else:
            assert not xinput and motion == report(EF, sample)
        # Return the dongle's actual ACK with synthetic B80 length and CRC status.
        response = offset("response")
        size = dongle[response + 4]
        assert size == 4
        sequence = dongle[response + 7]
        buf = PAD["receive_buffer"] - RAM
        pad[buf:buf + 64] = bytes(64)
        pad[buf] = size + 11
        pad[buf + 4:buf + 5 + size] = dongle[response + 4:response + 5 + size]
        pad[PAD["transmit_state"] - RAM] = 4  # TX_RECEIVED
        _, pad = tx.call(bytes(pad))
        assert not pad[PAD["transmit_state"] - RAM]
    print("Held A + RT: 32 alternating EE and EF frames reached EP1 and EP3 intact")


def packet_counts(receiver):
    pad = Controller("run_cycle")
    count = 0
    for sent, received, busy in product((0, 255, 0xFFFF), (0, 0x12FF, 0xFFFF), (0, 3)):
        body = pad.transmit(sent, 0xABCD)
        header = bytes.fromhex("5aa5fb0100")
        assert body[:32] == header + pack("<3H", (sent + 1) & 0xFFFF, 0, 0xABCD) + bytes(21)
        ram = initial()
        ram[offset("receiver_config") + 5] = 1
        pack_into("<HH", ram, offset("tx_rx_counts"), 0x2468, received)
        stage_frame(ram, body)
        state, writes, calls = receiver.invoke(ram, (), 0, busy)
        assert symbols["route_input"] in receiver.visited and calls[0][0] == "rx"
        assert state[offset("receiver_config") + 5] == 2
        # Routing sets the state to REPORTED before the frame counters advance.
        assert unpack_from("<HH", state, offset("tx_rx_counts")) == (0x2468, received)
        expected = header + pack("<4H", (sent + 1) & 0xFFFF, (received + 1) & 0xFFFF, 0xABCD, 0x2468)
        assert endpoint_payload(writes, 3) == (b"" if busy else expected + bytes(19))
        count += 1
    print(f"FB diagnostics: {count} controller queue, TX frame, receiver RX and EP3 cases passed")


if __name__ == "__main__":
    assert TARGET == "dongle"
    receiver = Receiver(firmware(), "rx_done")
    pairing(receiver)
    channel_changes(receiver)
    packet_counts(receiver)
    held_input(receiver)
