"""Pass controller TX frames to the receiver after both image checks.

Run the linked controller's main loop, including the real command queue and
frame producer. Transfer the body intact using synthetic B80 RX metadata.
There is no timing model, radio access or asynchronous DMA in this test.
"""

from itertools import product
from struct import pack, pack_into, unpack_from

from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC

from match import BUILD, TARGET, elf_rows, package, payload
from tc32 import Routine, symbol_addresses, u
from test_receiver import (
    ADDRESS, ELF_BYTES, IO, RAM, Receiver, endpoint_payload, initial, offset, stage_frame,
)

PAD_ELF = (BUILD.parent / "controller" / "F5-RF-1048.elf").read_bytes()
PAD = symbol_addresses(PAD_ELF)


class Controller(Routine):
    def __init__(self):
        super().__init__(package(payload(PAD_ELF)), PAD["run_cycle"])
        self.c.mem_map(IO, 0x2000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.skip = {PAD[name] for name in (
            "expire_output", "poll_usb", "service_vendor", "update_path",
            "rf_set_power_level_index", "uart_reply",
        )}

    def code(self, c, pc, n, arg):
        if pc in self.skip:
            c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))
            return
        super().code(c, pc, n, arg)

    def transmit(self, tx, rx):
        ram = bytearray(0x4000)
        for _, vma, _, data in elf_rows(PAD_ELF):
            if RAM <= vma < RAM + len(ram):
                ram[vma - RAM:vma - RAM + len(data)] = data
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
        for name in ("queue_command", "queue_push", "prepare_frame", "stage_command"):
            assert PAD[name] in self.visited, name
        assert state[PAD["rf_tx_staged"] - RAM] == 1
        source, = unpack_from("<I", state, PAD["rf_tx_source"] - RAM)
        assert source == PAD["tx"]
        pos = source - RAM
        assert unpack_from("<IBB", state, pos) == (36, 35, 2)
        body = bytes(state[pos + 6:pos + 40])
        queued = PAD["command_storage"] - RAM
        assert state[queued:queued + 34] == bytes([32, 2]) + body[:32]
        return body


def check():
    assert TARGET == "dongle"
    pad = Controller()
    receiver = Receiver(package(payload(ELF_BYTES)), "rx_done")
    count = 0
    for sent, received, busy in product((0, 255, 0xFFFF), (0, 0x12FF, 0xFFFF), (0, 3)):
        body = pad.transmit(sent, 0xABCD)
        header = bytes.fromhex("5aa5fb0100")
        assert body[:32] == header + pack("<3H", (sent + 1) & 0xFFFF, 0, 0xABCD) + bytes(21)
        ram = initial()
        ram[offset("receiver_config") + 5] = 1
        pack_into("<HH", ram, offset("packet_stats"), 0x2468, received)
        stage_frame(ram, body)
        state, writes, calls = receiver.invoke(ram, (), 0, busy)
        assert ADDRESS["route_input"] in receiver.visited and calls[0][0] == "rx"
        assert state[offset("receiver_config") + 5] == 2
        # Routing sets the state to REPORTED before the frame counters advance.
        assert unpack_from("<HH", state, offset("packet_stats")) == (0x2468, received)
        expected = header + pack("<4H", (sent + 1) & 0xFFFF, (received + 1) & 0xFFFF, 0xABCD, 0x2468)
        assert endpoint_payload(writes, 3) == (b"" if busy else expected + bytes(19))
        count += 1
    print(f"FB diagnostics: {count} controller queue, TX frame, receiver RX and EP3 cases passed")


if __name__ == "__main__":
    check()
