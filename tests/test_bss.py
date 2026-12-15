"""Check direct RAM references in the linked payload and input objects."""

from collections import Counter
from struct import unpack_from

from match import BUILD, ELF, TARGET, link_order, payload, read_object, sections


def check_alignment(symbols):
    # A word-aligned base does not imply an aligned stride. In particular
    # the pending entries have a packed 51-byte stride.
    sizes = dict(axis_table=6 * 4, desktop_input=28, hop_channels=10, update_first_block=16)
    if TARGET == "controller":
        sizes.update(
            uart_rx_frame=4 + 128, uart_tx_frame=4 + 128, current_misses=10 * 2, rolling_misses=10 * 2,
            receive_buffer=64, tx=40, pair_packet=14,
        )
    else:
        sizes.update(
            slots=2 * 80, response=64, tx_rx_counts=4, pending=4 * 51, input_buffer=36, last_gamepad=20,
            channel_stats_report=32, version_buffer=32, previous_axes=8, stick_positions=8,
        )
    objects = {name: (addr, size) for name, addr, size, _ in symbols if size}
    for name, expected in sizes.items():
        addr, size = objects[name]
        assert addr % 4 == 0, (name, hex(addr))
        assert size == expected, (name, size, expected)
    print(f"{TARGET} alignment: {len(sizes)} word-aligned bases and object sizes matched")


def check():
    elf = ELF.read_bytes()
    _, symbols, _ = read_object(elf)
    check_alignment(symbols)
    bss = next(i for i, row in enumerate(sections(elf)) if row[0] == ".bss")
    spans = {name: (addr, size) for name, addr, size, sec in symbols if sec == bss and size}

    # Include unaligned words and pointers into the middle of an object.
    # Absence of an absolute pointer cannot rule out indexed access.
    raw = payload(elf)
    words = Counter(unpack_from("<I", raw, i)[0] for i in range(len(raw) - 3))
    references = Counter()
    individual = 0
    # An incremental build may still contain objects from removed source files.
    for name in link_order(BUILD):
        if not name.endswith(".o"):
            continue
        obj = BUILD / name
        data = obj.read_bytes()
        _, local_symbols, relocations = read_object(data)
        # TC32 GCC emits one .bss.<name> per initialized zero object.
        # COMMON objects are allocated separately by the linker.
        for i, (section, _, _, header) in enumerate(sections(data)):
            if section.startswith(".bss.") and header[5]:
                owners = [n for n, _, size, sec in local_symbols if size and sec == i]
                assert len(owners) == 1 and section == ".bss." + owners[0], (obj, section, owners)
                individual += 1
        for entries in relocations.values():
            for _, _, name in entries:
                references[name.removeprefix(".bss.")] += 1

    def expect(name, count):
        start, size = spans[name]
        pointers = sum(words[start + i] for i in range(size))
        assert pointers == references[name] == count, (name, pointers, references[name], count)

    reserved = [name for name in spans if name.startswith("reserved_")]
    total = sum(spans[name][1] for name in reserved)
    assert (len(reserved), total) == ((7, 290) if TARGET == "controller" else (9, 242))
    for name in reserved + ["custom_read_dat", "custom_reg_cmd"]:
        expect(name, 0)

    # The five COMMON definitions in Telink USB_Demo also fit both F5 layouts.
    for name in ("host_keyboard_status", "host_cmd", "edp_toggle"):
        expect(name, 1)
    base = spans["host_keyboard_status"][0]
    assert spans["custom_reg_cmd"] == (base + 4, 4)
    assert spans["custom_read_dat"] == (base + 8, 4)
    assert spans["host_cmd"] == (base + 12, 8)
    assert spans["edp_toggle"] == (base + 20, 8)

    # The one-second window clears these counters. The checksum counter
    # also has direct references outside the reset routine.
    for name in ("usb_counter", "window_events", "input_stats"):
        expect(name, 1)
    if TARGET == "controller":
        for i in range(6, 10):
            expect(f"event_count_{i:02}", 1)
        for i in range(11, 14):
            expect(f"unknown_interval_value_{i}", 1)
        expect("rx_bad_checksums", 2)
    else:
        expect("interval_io_slot_06", 1)
        expect("io_counter_12", 1)
        expect("rx_bad_checksums", 3)
    assert individual
    print(f"{TARGET} BSS: {individual} individual sections, USB globals and counters matched, "
          f"{total} reserved bytes without direct references")


if __name__ == "__main__":
    check()
