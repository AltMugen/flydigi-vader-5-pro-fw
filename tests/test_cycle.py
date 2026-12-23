"""Check one controller application cycle, with calls at its boundaries
intercepted in Unicorn. No clock, device or radio access. byte_sum executes normally.
"""

import random
import struct

from tc32 import Routine, firmware, offset, region, symbols, u

from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_R3,
)

# Boundary addresses with their argument counts. All other code must be decodable.
STUB = {
    symbols["expire_output"]: 0,
    symbols["poll_usb"]: 0,
    symbols["service_vendor"]: 0,
    symbols["update_path"]: 0,
    symbols["sleep_us"]: 1,
    symbols["analog_read"]: 1,
    symbols["analog_write"]: 2,
    symbols["cpu_sleep_wakeup_32k_rc"]: 4,
    symbols["queue_size"]: 1,
    symbols["queue_front"]: 1,
    symbols["queue_pop"]: 1,
    symbols["queue_command"]: 3,
    symbols["service_tx"]: 0,
    symbols["score_channels"]: 0,
    symbols["repeat_output"]: 0,
    symbols["rf_emi_stop"]: 0,
    symbols["single_tone"]: 2,
    symbols["clear_receiver_id"]: 0,
    symbols["drop_link"]: 0,
    symbols["uart_reply"]: 1,
    symbols["service_uart"]: 0,
    symbols["service_gamepad"]: 0,
    symbols["service_vibration"]: 0,
}


class Cycle(Routine):
    def __init__(self, raw):
        super().__init__(raw, symbols["run_cycle"])
        self.c.mem_map(0x800000, 0x1000, u.UC_PROT_READ | u.UC_PROT_WRITE)
        self.seen = set()

    def code(self, c, pc, n, arg):
        if pc not in STUB:
            super().code(c, pc, n, arg)
            return
        self.seen.add(pc)
        args = [
            c.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)
        ][: STUB[pc]]
        if pc == symbols["uart_reply"]:
            args = [32, args[0]]
        if pc in (symbols["uart_reply"], symbols["queue_command"]):
            assert (args[0] if pc == symbols["uart_reply"] else args[2]) == 32
            args[1] = bytes(c.mem_read(args[1], 32))
            if pc == symbols["uart_reply"]:
                assert args[1][:4] == bytes.fromhex("5aa5eef0")
                assert args[1][31] == sum(args[1][2:31]) & 255
                mode = c.mem_read(symbols["app_config"], 1)[0]
                if mode == 0:
                    assert args[1][4:6] == bytes((1, 2))
                else:
                    paired = c.mem_read(symbols["radio_link_state"], 1)[0] >= 3
                    synced = c.mem_read(symbols["peer_synced"], 1)[0] != 0
                    peer = int(synced) if paired else 2
                    assert args[1][4:6] == bytes((2, peer))
                    assert c.mem_read(symbols["last_connection_status"], 1)[0] == (1, 3, 2)[peer]
                assert args[1][6:8] == bytes.fromhex("4810")
            elif args[1][:4] == bytes.fromhex("5aa5fb01"):
                sent, received = struct.unpack("<HH", c.mem_read(symbols["packet_counter"], 4))
                assert args[1][5:11] == struct.pack("<H2xH", (sent + 1) & 0xFFFF, received)
            elif args[1][:4] == bytes.fromhex("5aa5f801"):
                assert args[1][5:7] == c.mem_read(symbols["rx_window_timeouts"], 2)
                assert args[1][7:17] == c.mem_read(symbols["current_misses"], 20)[::2]
                assert args[1][17] == 2
        self.events.append((pc, *args))
        if pc == symbols["queue_pop"]:
            self.queued = 0
        result = {
            symbols["analog_read"]: 0xD2,
            symbols["queue_size"]: self.queued,
            symbols["queue_front"]: 0x840400,
            symbols["queue_command"]: self.accept,
        }.get(pc, 0)
        c.reg_write(UC_ARM_REG_R0, result)
        c.reg_write(UC_ARM_REG_PC, c.reg_read(UC_ARM_REG_LR))

    def run_one(self, ram, tick, gpio, queued, accept):
        self.events = []
        self.queued = queued
        self.accept = accept
        self.c.mem_write(0x800508, bytes([gpio]))
        self.c.mem_write(0x800740, struct.pack("<I", tick))
        _, out = self.call(bytes(ram))
        first = ("service_uart", "expire_output", "poll_usb", "service_vendor", "update_path", "service_gamepad", "service_vibration")
        count = len(first)
        assert [e[0] for e in self.events[:count]] == [symbols[name] for name in first]
        return self.events[1:], out


def check():
    rng = random.Random(0x4A74)
    cycle = Cycle(firmware())
    for i in range(1536):
        ram = bytearray(rng.randbytes(0x4000))
        struct.pack_into("<I", ram, offset("cpu_sleep_wakeup_and_longsleep"), symbols["cpu_sleep_wakeup_32k_rc"] | 1)
        tick = rng.getrandbits(32)
        for name in ("system_notify_time", "sample_start", "channel_stats_tick"):
            off = offset(name)
            delay = rng.choice([0, 8000000, 8000001, 16000000, 16000001, 0xFFFFFFFF])
            struct.pack_into("<I", ram, off, (tick - delay) & 0xFFFFFFFF)
        for off, m in (
            (offset("previous_mode"), 3),
            (offset("radio_link_state"), 5),
            (offset("peer_synced"), 3),
            (offset("last_connection_status"), 4),
            (offset("remote_seq_advanced"), 2),
            (0x401, 3),
            (offset("startup_pending"), 2),
            (offset("link_status_reports"), 7),
            (offset("tone_test"), 4),
        ):
            ram[off] = rng.randrange(m)
        ram[offset("app_config")] = i % 4
        ram[region("app_config", 5, 1)] = bytes(rng.randrange(m) for m in (2, 2, 2, 2, 4))
        accept = rng.choice((0, 1, 0xFFFFFFFF, 0xFFFFFFFE))
        args = (ram, tick, rng.randrange(2), rng.randrange(2), accept)
        events, state = cycle.run_one(*args)
        calls = [event[0] for event in events]
        mode = i % 4
        assert (symbols["service_tx"] in calls) == (mode == 1)
        assert (symbols["repeat_output"] in calls) == (mode == 0)
        if mode == 1:
            assert not state[offset("remote_seq_advanced")]
            if accept != 1 and symbols["queue_command"] in calls:
                # Duplicate, full and invalid never advance diagnostics.
                assert state[offset("app_config") + 5] == ram[offset("app_config") + 5]
                assert state[offset("sample_start"):offset("sample_start") + 4] == ram[offset("sample_start"):offset("sample_start") + 4]
        if mode == 2:
            assert symbols["uart_reply"] not in calls
    assert cycle.seen == set(STUB), set(STUB) - cycle.seen
    print(f"run_cycle: 1536 states, messages and {len(STUB)} boundary calls covered")


if __name__ == "__main__":
    check()
