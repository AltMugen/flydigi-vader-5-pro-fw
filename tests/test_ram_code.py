"""Check which code runs from RAM.

Flash code runs slower than RAM code and cannot run at all while the flash
is being written. Making a RAM function static lets the compiler inline it
into a flash caller, which silently drops its section. So every function
marked for RAM in the sources must exist in .ram_code, and interrupt
handlers may leave RAM only through the calls listed here.
"""

import re
import subprocess
from collections import defaultdict

from match import ELF, TARGET, TOOL
from match import ROOT as ROOT_DIR

ROOT = "irq_handler"

# Calls from interrupt code into flash, as (caller, callee). Both factory
# images already made them. Do not add to this list without a reason.
CROSSINGS = {
    "controller": """
        desktop_timer: clear_desktop desktop_empty record_desktop send_consumer
                       send_keyboard send_mouse send_system stage_desktop
        parse_input: clear_desktop desktop_empty forward_dinput memcmp memcpy memset
                     merge_desktop queue_command stage_desktop
        send_frame: rf_set_channel
        stage_ee: clear_extra memcpy
        stage_dinput: memcpy
        uart_irq: memset uart_clear_parity_error uart_is_parity_error
    """,
    "dongle": """
        acknowledge_response: queue_front queue_pop queue_size
        listen: tune
        parse_frame: expire_pairing memcpy timer0_set_mode timer_start timer_stop
                     update_channel
        route_input: channel_info clear_desktop count_report desktop_empty get_rssi
                     memcmp memcpy memset merge_desktop queue_command report_changed
                     stage_input
        rx_done: accept_pair rf_rx_buffer_set
        start_response: rf_start_stx
        timer_tick: tick_connected tick_input tick_link
    """,
}[TARGET]
ALLOWED = {(caller, callee)
           for caller, callees in re.findall(r"(\w+):((?:\s+\w+(?!:)\b)+)", CROSSINGS)
           for callee in callees.split()}


# Static RAM functions that the compiler folds into a caller, and that caller.
INLINED = {
    "controller": {"start_rx": "radio_irq", "dispatch": "tx_timer"},
    "dongle": {},
}[TARGET]


def marked_for_ram():
    """Functions the sources place in RAM code, and whether each is static."""
    marked = {}
    for folder in ("common", TARGET):
        for path in (ROOT_DIR / folder).glob("*.c"):
            source = path.read_text(encoding="utf-8")
            for line, name in re.findall(
                    r"^([^\n;{}#]*_attribute_ram_code_sec_[^\n;(]*?(\w+)\()", source, re.M):
                marked[name] = "static" in line.split()
    return marked


def disassemble():
    """Return each function's section and the functions it calls or addresses."""
    text = subprocess.run([TOOL / "tc32-elf-objdump", "-d", ELF], capture_output=True,
                          check=True, text=True, encoding="latin-1").stdout
    section, name, where, start, rows = None, None, {}, {}, []
    for line in text.splitlines():
        if m := re.match(r"Disassembly of section (\S+):", line):
            section = m[1]
        elif m := re.match(r"([0-9a-f]+) <(.+)>:", line):
            name = m[2]
            where[name] = section
            start[int(m[1], 16)] = name
        elif name:
            rows.append((name, line))
    calls = defaultdict(set)
    for name, line in rows:
        if m := re.match(r"\s*[0-9a-f]+:\s+([0-9a-f]{8})\s+\.word", line):
            # A literal that holds a function address, with or without the TC32 tag.
            target = start.get(int(m[1], 16) & ~1)
        elif m := re.search(r"\s[0-9a-f]+ <([^>+]+)>\s*$", line):
            target = m[1]
        else:
            continue
        if target and target != name:
            calls[name].add(target)
    return where, calls


def check():
    where, calls = disassemble()
    assert where[ROOT] == ".ram_code", where[ROOT]
    marked = marked_for_ram()
    for name, static in sorted(marked.items()):
        if name in where:
            assert where[name] == ".ram_code", (name, where[name])
            assert name not in INLINED, ("no longer inlined", name)
        elif static:
            # Without a symbol the code lives in its caller, which must be in RAM.
            assert where.get(INLINED.get(name)) == ".ram_code", ("inlined out of RAM code", name)
        # A missing global function belongs to the other target.
    seen, todo, crossings = set(), [ROOT], set()
    while todo:
        caller = todo.pop()
        if caller in seen:
            continue
        seen.add(caller)
        for callee in calls[caller]:
            if where.get(callee) == ".ram_code":
                todo.append(callee)
            elif callee in where:
                crossings.add((caller, callee))
    new = sorted(crossings - ALLOWED)
    stale = sorted(ALLOWED - crossings)
    assert not new, ("interrupt code calls into flash", new)
    assert not stale, ("listed crossings no longer exist", stale)
    print(f"{TARGET} RAM code: {len(marked.keys() & where.keys())} marked functions in place, "
          f"{len(seen)} reachable from {ROOT}, {len(crossings)} listed calls into flash")


if __name__ == "__main__":
    check()
