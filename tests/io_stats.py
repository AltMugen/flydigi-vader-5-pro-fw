"""Check the shared start of the one-second statistics reset in a TC32 trace."""
from match import ELF
from tc32 import symbol_addresses

symbols = symbol_addresses(ELF.read_bytes())
stats_tick = symbols.get("stats_tick")
counters = [symbols["usb_counter"], symbols["window_events"]]
counters.extend(symbols["input_stats"] + 2 * i for i in range(4))


def check_io_stats(writes, expired):
    # One halfword per counter. Even adjacent clear operations stay distinct.
    actual = [store for store in writes if store[0] in counters]
    expected = [(addr, 2, 0) for addr in counters] if expired else []
    assert actual == expected, (actual, expected)
