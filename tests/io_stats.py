"""Check the complete one-second statistics reset in a TC32 trace."""
from match import ELF, TARGET
from tc32 import symbol_addresses

symbols = symbol_addresses(ELF.read_bytes())
stats_tick = symbols.get("stats_tick")
counters = [symbols["usb_counter"], symbols["window_events"]]
counters.extend(symbols["input_stats"] + 2 * i for i in range(4))

if TARGET == "controller":
    tail = [f"event_count_{i:02}" for i in range(6, 10)]
    tail.append("rx_bad_checksums")
    tail.extend(f"unknown_interval_value_{i}" for i in range(11, 14))
else:
    tail = ["interval_io_slot_06", "links", "rx_frames", "tx_count", "rx_count",
            "rx_bad_checksums", "interval_io_slot_12", "fast_ticks", "slow_ticks"]
counters.extend(symbols[name] for name in tail)


def check_io_stats(writes, expired):
    # One halfword per counter. Even adjacent clear operations stay distinct.
    actual = [store for store in writes if store[0] in counters]
    expected = [(addr, 2, 0) for addr in counters] if expired else []
    assert actual == expected, (actual, expected)
