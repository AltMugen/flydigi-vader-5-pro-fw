"""The radio chip's commands and the companion's link frames through both
images.

output_command(command, data, size) has the same signature in both. What it
does is seen at its edges: the lines it traces, which the host reads, the
requests it hands to the other modules (the change queue, pairing, the status
flags), and the records that reach flash once the pending writes are flushed.
The companion's side is the frame the radio chip sends: it goes in through
receive_frame() and poll_frame(), and what comes out is the frame written to
the serial port, the pairing it requests and the radio version the host reads
back in the device information.
"""
import re
import struct

from unicorn.arm_const import UC_ARM_REG_SP

from harness import (BUFFER, Comparison, Fault, Pair, exchange, generator, parse_divergences,
                     payloads, request, runs)
import symbols

# test_diff_radio.py
symbols.RENAMED.update({
    # Takes the radio version that receive_frame() saw and sends one queued
    # frame. The reference's elapsed argument is not read.
    "transport_update": "reports_update",
    # Writes every pending record to flash now. The reference's also hands a
    # changed mapping cache to its writer, which no case here changes.
    "write_queue_flush": "flush_changes",
})

# Divergences this image makes on purpose, in the form of divergences.md, for
# the coordinator to move there.
RECORDED = r"""
### DV-radio-1: a short RADIO_CMD_VERSION is traced and turned down

- Cases: `command:dry=(True|False),slot=\d:00/(?P<size>[012])/[0-9a-f]*`
- Reference: `\(None \(\) None \(\) \(\)\)`
- Image: `\(None \(\(trace 0x00 ERR plen%u {size}\)\) None \(\) \(\)\)`
- Commit: `ff9b4f6`
- Why: The factory image reads the three bytes of the report whatever the size, so a short one takes its kind and version from the bytes after the payload (Д2). This image turns a report shorter than three bytes down and traces its size, as RADIO_CMD_TRIGGER_TYPE does. Nothing reads the version, so the trace line is all that differs.

### DV-radio-2: an empty RADIO_CMD_LINK_FLAGS is traced and turned down

- Cases: `command:dry=(True|False),slot=\d:04/0/[0-9a-f]*`
- Reference: `\(None \(\) None \(\) \(\)\)`
- Image: `\(None \(\(trace 0x04 ERR plen%u 0\)\) None \(\) \(\)\)`
- Commit: `ff9b4f6`
- Why: The factory image counts an empty payload and, on the 50th, takes the byte after it as the flags (Д2). This image traces it and neither counts nor reads it.

### DV-radio-3: runs of RADIO_CMD_LINK_FLAGS with empty payloads

- Cases: `flags:(?=.*/0).*`
- Reference: `\((\(\d+ None \(\(status_flags [01]\)\)\) ?)*\)`
- Image: `\((\(\d+ None \(\((trace 0x04 ERR plen%u 0|status_flags [01])\)\)\) ?)*\)`
- Commit: `ff9b4f6`
- Why: As DV-radio-2, over a run: in this image an empty payload is traced and does not count towards the 50th, so the flags are looked at later in the run and never taken from the byte after an empty payload. The rule takes runs with at least one empty payload, and answers made only of these traces and status flags.
"""
RECORDED_CASES, RECORDED_FAMILIES = parse_divergences(RECORDED)

VERSION, LINK_FLAGS, MODE, SLOT, SLEEP_MINUTES, GRIP_LEVEL, TRIGGER_TYPE, RESET = (
    0x00, 0x04, 0x31, 0x32, 0x33, 0x34, 0x35, 0x3f)
COMMANDS = (VERSION, LINK_FLAGS, MODE, SLOT, SLEEP_MINUTES, GRIP_LEVEL, TRIGGER_TYPE, RESET)
FLAG_COMMANDS = 50  # every 50th LINK_FLAGS is looked at

# Bytes after the payload: a command that reads past its size reads these.
STALE = bytes(range(0xa0, 0xc0))

SLOT_KEY = "fdg_cfg_index"
GLOBAL_KEY = "sys.gcfg"
CMD_INPUT, INPUT_FORGET_PEER, INPUT_STICK_BITS, INPUT_LINK_STATUS = 0xee, 4, 6, 0xf0

# The functions on the other side of output_command() and handle_companion():
# what they are asked is the outcome. The number is how many arguments each
# takes; a pointer is read as the LocalEdit it points to.
REQUESTS = {
    "request_mode": 1,
    "request_reset": 1,
    "request_slot": 2,
    "request_edit": 1,
    "signal_pairing": 0,
    "reset_current_pairing": 0,
    "restart_pairing": 0,
    "status_flags": 1,
    "request_pairing": 2,
}


def specifiers(text):
    return re.findall(r"%[-+ #0]*\d*(?:\.\d+)?[hlLqjzt]*([diouxXcsp%])", text)


class Watch:
    """What one case made the image do, in order: the trace lines, the
    requests and the frames written to the serial port."""

    def __init__(self, pair):
        self.events = {image: [] for image in pair.both}
        pair.stub("trace_log", self.trace, 4)
        for name, nargs in REQUESTS.items():
            pair.stub(name, lambda image, *args, name=name: self.request(image, name, args), nargs)
        pair.stub("serial_write", self.serial, 4)
        # The mode switch, which load_settings() reads; settle() sets the mode.
        pair.stub("read_mode_switch", lambda image: 0, 0)

    def trace(self, image, format, *args):
        text = image.string(format, 128)
        values = list(args)
        kinds = [kind for kind in specifiers(text) if kind != "%"]
        if len(kinds) > len(values):
            sp = image.cpu.reg_read(UC_ARM_REG_SP)
            values += struct.unpack(f"<{len(kinds) - len(values)}I",
                                    image.read(sp, 4 * (len(kinds) - len(values))))
        shown = [image.string(value) if kind == "s" else value
                 for kind, value in zip(kinds, values)]
        self.events[image].append(("trace", text, *shown))

    def request(self, image, name, args):
        if name == "request_edit":
            args = (image.read(args[0], 3),)  # operation, slot, source
        else:
            args = tuple(arg & 0xff for arg in args)
        self.events[image].append((name, *args))

    def serial(self, image, port, data, size, flags):
        self.events[image].append(("serial", port, image.read(data, size), flags))

    def take(self, image):
        events, self.events[image] = self.events[image], []
        return events


def settle(image, mode=1, transport=1, dry=False, board_link=0):
    """Loads the settings from flash, puts the device in mode over transport,
    tells it what the display board sees on the cable, sets the dry run and
    writes what all that left pending. The mode and transport are set by each
    image's own setter: the reference keeps them in its link state as well as
    in the status, this image only in the status."""
    calls = [("load_settings",)]
    if image.reference:
        calls += [("set_link_mode", mode), ("set_transport", transport)]
    else:
        calls += [("status_mode", mode), ("status_transport", transport)]
    calls += [("companion_status", 0, 0, board_link), ("set_dry_run", int(dry)),
              ("write_queue_flush",)]
    for name, *args in calls:
        assert not isinstance(image.call(name, *args), Fault), (image.path, name)


def records_for(slot=0, sleep=10):
    config = bytearray(80)
    config[3] = sleep
    config[43] = 10  # stick_bits, as load_settings() leaves it
    return {SLOT_KEY: bytes([slot]), GLOBAL_KEY: bytes(config)}


def fault(result):
    """A call's fault, or None: the functions called here return nothing."""
    return result if isinstance(result, Fault) else None


def command_case(watch, commands, **state):
    """Runs output_command() for each (command, payload, size) in turn and
    flushes the pending writes."""
    def case(image, storage):
        settle(image, **state)
        watch.take(image)
        storage.log = []
        outcome = []
        for command, payload, size in commands:
            image.write(BUFFER, payload + STALE)
            outcome.append(fault(image.call("output_command", command, BUFFER, size)))
            outcome.append(watch.take(image))
        outcome.append(fault(image.call("write_queue_flush")))
        outcome.append(watch.take(image))
        outcome.append(storage.log)
        return outcome
    return case


def run(pair, comparison, watch, prefix, commands, slot=0, **state):
    """One case of commands, from slot and the state settle() sets. The case
    string has the state and each command/size/payload."""
    outcomes = pair.run(command_case(watch, commands, **state), records_for(slot))
    settings = ",".join(f"{key}={value}" for key, value in sorted(dict(state, slot=slot).items()))
    shown = " ".join(f"{command:02x}/{size}/{payload.hex()}" for command, payload, size in commands)
    comparison.check(f"{prefix}:{settings}:{shown}", *outcomes)


def check_each_command(pair, comparison, watch):
    """Every command with payloads of every length up to four, the size
    given right, short by one and zero, with the dry run off and on, from
    two slots."""
    for command in COMMANDS:
        for data in payloads(f"radio {command:02x}", 4, count=runs() // 5):
            sizes = sorted({len(data), max(len(data) - 1, 0), 0})
            for size in sizes:
                for dry in (False, True):
                    for slot in (0, 2):
                        run(pair, comparison, watch, "command", [(command, data, size)],
                            slot=slot, dry=dry)


def check_unknown(pair, comparison, watch):
    """Every command byte that is not a RadioCommand does nothing."""
    for command in range(256):
        if command in COMMANDS:
            continue
        for data, size in ((b"", 0), (b"\x01\x02", 2), (b"\xff" * 8, 8)):
            run(pair, comparison, watch, "unknown", [(command, data, size)])


def check_pairing(pair, comparison, watch):
    """RADIO_CMD_MODE 0 in every mode and transport: the dongle modes and
    the cable signal the pairing, the rest start it over."""
    for mode in range(8):
        for transport in range(3):
            for dry in (False, True):
                run(pair, comparison, watch, "pair", [(MODE, b"\0", 1)],
                    mode=mode, transport=transport, dry=dry)


def check_mode_ids(pair, comparison, watch):
    """Every mode ID, outside a dry run and in one."""
    for raw in range(256):
        for dry in (False, True):
            run(pair, comparison, watch, "mode", [(MODE, bytes([raw]), 1)], dry=dry)


def check_dry_sequences(pair, comparison, watch):
    """Runs of mode, reset and other commands in a dry run, where a repeated
    mode or reset is traced once, with the dry run switched off and on in
    between."""
    rng = generator("dry run")
    choices = [MODE, RESET, SLOT, SLEEP_MINUTES, GRIP_LEVEL, TRIGGER_TYPE]
    fixed = [
        [(MODE, b"\1", 1), (MODE, b"\1", 1), (MODE, b"\2", 1), (MODE, b"\1", 1)],
        [(MODE, b"\0", 1), (MODE, b"\0", 1), (MODE, b"\x31", 1), (MODE, b"\0", 1)],
        [(RESET, b"\1", 1), (RESET, b"\1", 1), (RESET, b"\2", 1), (RESET, b"\2", 1)],
        [(MODE, b"\1", 1), (RESET, b"\1", 1), (MODE, b"\1", 1), (RESET, b"\1", 1)],
        [(MODE, b"\x07", 1), (MODE, b"\x07", 1), (MODE, b"", 0), (RESET, b"", 0)],
    ]
    for commands in fixed:
        run(pair, comparison, watch, "dry", commands, dry=True)
    for _ in range(runs() // 3):
        commands = []
        for _ in range(rng.randrange(2, 10)):
            command = rng.choice(choices)
            data = bytes([rng.choice((0, 1, 2, 3, 4, 5, 6, 0x31, 0x65, 0xff))
                          for _ in range(2)])
            commands.append((command, data, rng.randrange(3)))
        run(pair, comparison, watch, "dry", commands, dry=rng.random() < 0.8)

    # The dry run set again, off and on in the middle: set_dry_run() forgets
    # the last mode, so a repeat is traced again.
    steps = [("mode", 1), ("mode", 1), ("dry", 1), ("mode", 1), ("mode", 1),
             ("dry", 0), ("mode", 1), ("dry", 1), ("mode", 1)]

    def toggled(image, storage):
        settle(image, dry=True)
        watch.take(image)
        outcome = []
        for step, value in steps:
            if step == "dry":
                outcome.append(fault(image.call("set_dry_run", value)))
            else:
                image.write(BUFFER, bytes([value]))
                outcome.append(fault(image.call("output_command", MODE, BUFFER, 1)))
            outcome.append(watch.take(image))
        return outcome
    shown = " ".join(f"{step}{value}" for step, value in steps)
    comparison.check(f"dry:toggled:{shown}", *pair.run(toggled, records_for()))


def check_link_flags(pair, comparison, watch):
    """Runs of RADIO_CMD_LINK_FLAGS across the 50th: only every 50th is
    looked at, and only a change is passed on. The reference reads an empty
    payload all the same (Д2), so the byte after it decides; this image turns
    it down, see RECORDED."""
    rng = generator("link flags")
    cases = []
    for flags in (0, 1, 2, 0x80, 0xff):
        for size in (0, 1, 2):
            cases.append([(flags, size)] * (FLAG_COMMANDS * 2 + 1))
    for _ in range(runs() // 10):
        cases.append([(rng.choice((0, 0, 1, 0xff, rng.randrange(256))), rng.randrange(3))
                      for _ in range(rng.randrange(FLAG_COMMANDS - 2, FLAG_COMMANDS * 3 + 2))])
    for steps in cases:
        def case(image, storage, steps=steps):
            settle(image)
            watch.take(image)
            outcome = []
            for index, (flags, size) in enumerate(steps):
                image.write(BUFFER, bytes([flags, 0x5a]))
                result = fault(image.call("output_command", LINK_FLAGS, BUFFER, size))
                events = watch.take(image)
                if events or result:
                    outcome.append((index, result, events))
            return outcome
        shown = " ".join(f"{flags:02x}/{size}" for flags, size in steps)
        comparison.check(f"flags:{shown}", *pair.run(case, records_for()))


def link_frame(kind, value=0, peer=0, version=b"\0\0", rest=b""):
    body = bytes([0x5a, 0xa5, CMD_INPUT, kind, value, peer]) + version + rest
    body = body.ljust(31, b"\0")[:31]
    return body + bytes([sum(body[2:]) & 255])


def with_stick_bits(stick_bits):
    records = records_for()
    config = bytearray(records[GLOBAL_KEY])
    config[43] = stick_bits
    return dict(records, **{GLOBAL_KEY: bytes(config)})


def companion_case(watch, frames, mode, transport, board_link, stick_bits=10, drains=3):
    """Hands each frame to receive_frame() and poll_frame(), sends what was
    queued, and asks for the device information, which carries the radio
    version."""
    records = with_stick_bits(stick_bits)

    def case(image, storage):
        settle(image, mode=mode, transport=transport, board_link=board_link)
        assert not isinstance(image.call("transport_init"), Fault)
        watch.take(image)
        storage.log = []
        outcome = []
        for frame in frames:
            image.write(BUFFER, frame)
            received = fault(image.call("receive_frame", BUFFER, len(frame)))
            polled = image.call("poll_frame", BUFFER + 64)
            outcome.append((received, polled, image.read(BUFFER + 64, 32) if polled == 1 else b""))
            outcome.append(watch.take(image))
        outcome.append([fault(image.call("transport_update", 0)) for _ in range(drains)])
        outcome.append(watch.take(image))
        outcome.append(exchange(image, request(0x01)))
        outcome.append(storage.log)
        return outcome
    return case, records


def companion(pair, comparison, watch, name, frames, mode=1, transport=1, board_link=0, **extra):
    case, records = companion_case(watch, frames, mode, transport, board_link, **extra)
    shown = " ".join(frame.hex() for frame in frames)
    settings = f"m{mode}t{transport}b{board_link}" + "".join(f"{k}{v}" for k, v in extra.items())
    comparison.check(f"{name}:{settings}:{shown}", *pair.run(case, records))


def check_link_status(pair, comparison, watch):
    """INPUT_LINK_STATUS with every transport and peer byte at the edges, in
    every mode and with and without a host on the display board's cable:
    which pairing is requested, and the states 0 and 2 the peer reports
    (Д4)."""
    for mode in range(7):
        for board_link in (0, 2):
            for transport in (0, 1, 2):
                for link_transport in (0, 1, 2, 3, 0xff):
                    for peer in (0, 1, 2, 3, 0xff):
                        frame = link_frame(INPUT_LINK_STATUS, link_transport, peer, b"\x34\x12")
                        companion(pair, comparison, watch, "status", [frame], mode=mode,
                                  transport=transport, board_link=board_link)


def check_companion_frames(pair, comparison, watch):
    """The other CMD_INPUT frames: the requests that ask for an answer and
    those that do not, unknown types, a repeated frame, which is answered
    once, frames that are not CMD_INPUT, and more than the queue holds."""
    for kind in list(range(0x20)) + [0x7f, 0x80, 0xef, 0xf0, 0xf1, 0xff]:
        for value in (0, 1, 2, 0xff):
            frame = link_frame(kind, value, 7, b"\x09\x08", b"\x55" * 4)
            companion(pair, comparison, watch, "input", [frame])
    for stick_bits in list(range(16)) + [0x7f, 0xff]:
        frame = link_frame(INPUT_STICK_BITS, 1)
        companion(pair, comparison, watch, "bits", [frame], stick_bits=stick_bits)

    ask = link_frame(INPUT_FORGET_PEER, 1, 3, b"\1\2", b"\3" * 20)
    status = link_frame(INPUT_LINK_STATUS, 2, 1, b"\x10\x20")
    other = link_frame(INPUT_LINK_STATUS, 2, 2, b"\x11\x21")
    dinput = bytes([0x5a, 0xa5, 0xef]) + bytes(28) + bytes([0xef])
    command = request(0x07)
    unframed = bytes(range(31)) + bytes([sum(range(2, 31)) & 255])
    for frames in ([ask, ask], [ask, status, ask], [status, status, other, status],
                   [dinput, command, unframed], [status] * 12 + [other] * 12,
                   [link_frame(INPUT_LINK_STATUS, 2, peer % 3, bytes([peer, peer])) for peer in range(24)]):
        companion(pair, comparison, watch, "frames", frames, mode=1, drains=30)

    broken = bytearray(status)
    broken[31] ^= 1
    companion(pair, comparison, watch, "checksum", [bytes(broken)])
    rng = generator("companion")
    for _ in range(runs() // 3):
        frame = link_frame(rng.choice((INPUT_LINK_STATUS, INPUT_FORGET_PEER, INPUT_STICK_BITS,
                                       rng.randrange(256))),
                           rng.randrange(4), rng.randrange(4), rng.randbytes(2), rng.randbytes(25))
        companion(pair, comparison, watch, "random", [frame], mode=rng.randrange(7),
                  transport=rng.randrange(3), board_link=rng.choice((0, 2)))


def check_requests(pair, comparison, watch):
    """The two frames the companion sends on its own: forget the peer, and
    the stick resolution for every setting."""
    def case(image, storage):
        settle(image)
        watch.take(image)
        calls = ["transport_init", "send_resolution", "send_pairing_request"] + ["transport_update"] * 3
        results = [fault(image.call(name, 0)) for name in calls]
        return results, watch.take(image)

    for stick_bits in list(range(16)) + [0x7f, 0xff]:
        comparison.check(f"requests:bits{stick_bits}", *pair.run(case, with_stick_bits(stick_bits)))


if __name__ == "__main__":
    pair = Pair()
    watch = Watch(pair)
    comparison = Comparison("Radio")
    comparison.divergences.update(RECORDED_CASES)
    comparison.families.extend(RECORDED_FAMILIES)
    check_each_command(pair, comparison, watch)
    check_unknown(pair, comparison, watch)
    check_pairing(pair, comparison, watch)
    check_mode_ids(pair, comparison, watch)
    check_dry_sequences(pair, comparison, watch)
    check_link_flags(pair, comparison, watch)
    check_link_status(pair, comparison, watch)
    check_companion_frames(pair, comparison, watch)
    check_requests(pair, comparison, watch)
    comparison.finish()
