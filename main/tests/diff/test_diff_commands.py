"""Host commands through dispatch_command in both images.

Every command byte with payloads of every length, every length byte, broken
checksums and sync bytes; every group and operation of the diagnostic
command, its injections, snapshots and subscriptions; the transfers that
take more than one frame, completed, repeated and broken off; and runs of
commands one after another. A case runs from RAM as the ELF loads it, or
from the state the same init code leaves in both images (boot()), and
compares the replies, the frames the transfers send and what goes to flash.
"""
from binascii import crc32, crc_hqx
from pathlib import Path
from tempfile import TemporaryDirectory

from harness import (PACKET, Comparison, Fault, Pair, exchange, generator, parse_divergences,
                     payloads, record_cases, request, runs)

# The longest payload a request frame carries.
MAX_PAYLOAD = 27

# Instructions one call may take: device_update() loads a whole profile.
LIMIT = 2000000

DIAGNOSTIC, SYSTEM, STREAM = 0x34, 0x30, 0x3c
CORE, SETTINGS = 0, 1
SNAPSHOT, INJECT, SUBSCRIBE = 0x80, 0x81, 0x82
# The injection groups this image knows and the operations each has; the
# sweep covers the others as well.
INJECTIONS = {0x01: 5, 0x02: 3, 0x03: 2, 0x04: 3, 0x07: 2, 0x08: 17, 0x09: 13, 0x0b: 2,
              0x0e: 3, 0x10: 2}

# The settings group's transfer operations.
READ_STORED, COMMIT, ABORT, RETRY, READ_LIVE, READ_CURRENT = 0x41, 0x42, 0x43, 0x44, 0x46, 0x47

PROFILE_LIST, PROFILE_SELECT, PROFILE_READ, PROFILE_WRITE = 0xa1, 0xa2, 0xa3, 0xa4
PROFILE_SAVE = 0xa7
LIGHTING, MAPPING = 4, 5
# Device updates until a profile that waits for a quiet spell is written.
SAVE_DELAY = 10000

UID = bytes(range(0x30, 0x3c))
# What ticks() answers in both images; play() sets it back to 0 for each.
clock = [0]


def update(image, count=1):
    """Run the device task count times; a fault ends the run and is the
    answer, otherwise there is none (device_update returns nothing)."""
    for _ in range(count):
        result = image.call("device_update", 0, limit=LIMIT)
        if isinstance(result, Fault):
            return result
    return None


def observe_selection(image):
    """Consume the normal deferred A2 result after an explicit device update.

    Capture the real wire frame rather than normalize the immediate reply or
    suppress flash writes. Older images have no deferred selection source.
    """
    if not image.has("send_profile_select_result") or not image.call("profile_selection_pending"):
        return ()
    replies = []
    hook = image.firmware.stub(image.sym("send_reply"),
                               lambda address: replies.append(image.read(address, 32)), 1)
    try:
        outcome = image.call("send_profile_select_result")
    finally:
        image.cpu.hook_del(hook)
    if isinstance(outcome, Fault):
        return (outcome,)
    assert len(replies) <= 1
    return tuple(replies)


def poll(image, name, count):
    """Call a frame source such as transfer_poll count times and return
    each count and frame."""
    frames = []
    for _ in range(count):
        image.write(PACKET, b"!" * 33)
        sent = image.call(name, PACKET, 32)
        frames.append((sent, image.read(PACKET, 33)) if sent else sent)
    return tuple(frames)


def play(steps):
    """A case that runs steps one after another and answers with what each
    gave and with what went to flash. A step is
      bytes             a request through dispatch_command,
      ("update", n)     n passes of the device task,
      ("poll", name, n) n calls of a frame source,
      ("tick", n)       n ticks of the transfer timeout,
      ("time", ms)      the clock set to ms."""
    def case(image, storage):
        clock[0] = 0
        out = []
        for step in steps:
            if isinstance(step, bytes):
                out.append(exchange(image, step))
            elif step[0] == "update":
                outcome = update(image, step[1])
                out.append(outcome)
                if not isinstance(outcome, Fault):
                    replies = observe_selection(image)
                    if replies:
                        out.append(("A2 deferred", replies))
            elif step[0] == "poll":
                out.append(poll(image, step[1], step[2]))
            elif step[0] == "tick":
                for _ in range(step[1]):
                    image.call("transfer_tick")
            elif step[0] == "time":
                clock[0] = step[1]
        return tuple(out), tuple(storage.log)
    return case


def label(steps):
    return " ".join(step.hex() if isinstance(step, bytes) else ":".join(map(str, step))
                    for step in steps)


def check(pair, comparison, name, steps, start):
    case = f"{name}:{label(steps)}"
    if comparison.takes(case):
        comparison.check(case, *pair.run(play(steps), start=start))


# What flash holds when each booted state starts: nothing, so that every
# record is a default, or another slot, model and connection mode.
FLASH = {
    "empty": {},
    "stored": {"fdg_cfg_index": b"\2", "f5.device_id_for_ip": b"\x91", "sys.mode": b"\2"},
}


def boot(pair, comparison, name):
    """The state both images reach from the same init code: model and
    serial read, settings loaded from FLASH[name], a few device passes."""
    def setup(image, storage):
        image.call("device_init")
        loaded = image.call("load_settings", limit=LIMIT)
        return isinstance(loaded, Fault) and loaded, update(image, 3), tuple(storage.log)

    start, outcomes = pair.boot(setup, FLASH[name])
    assert not any(isinstance(part, Fault) for outcome in outcomes for part in outcome), outcomes
    if comparison.takes(f"boot:{name}"):
        comparison.check(f"boot:{name}", *outcomes)
    return start


def check_codes(pair, comparison, starts):
    """Every command byte: payloads of every length and value at the edges
    and at random, every length byte, a wrong checksum and broken sync.
    From a booted state the device task runs once after each request, so
    what a command queues for later is compared as well."""
    whole = bytes(range(1, MAX_PAYLOAD + 1))
    for command in range(256):
        frames = [request(command, data)
                  for data in payloads(f"command {command:02x}", MAX_PAYLOAD, runs() // 8)]
        frames += [request(command, whole, length=length) for length in range(32)]
        for data in (b"", b"\1", whole):
            right = request(command, data)[31]
            frames += [request(command, data, checksum=(right + 1) & 255),
                       request(command, data, checksum=right ^ 0x80)]
            for broken in (b"\x5b\xa5", b"\x5a\xa4", b"\xa5\x5a", b"\0\0"):
                frames.append(broken + request(command, data)[2:])
        for frame in frames:
            check(pair, comparison, "dispatch", [frame], None)
            for name, start in starts.items():
                check(pair, comparison, name, [frame, ("update", 1)], start)


def diagnostic(group, op, args=b""):
    return request(DIAGNOSTIC, bytes([group, op]) + args)


def check_diagnostics(pair, comparison, start):
    """Every group and operation of the diagnostic command, of its system
    command and of its test stream."""
    for group in range(256):
        for op in range(256):
            if group != CORE:
                check(pair, comparison, "empty", [diagnostic(group, op)], start)
    for op in range(256):
        check(pair, comparison, "empty", [diagnostic(CORE, op)], start)
        for data in (b"", b"\1\2", b"\xff" * 26):
            check(pair, comparison, "empty", [request(SYSTEM, bytes([op]) + data)], start)
            check(pair, comparison, "empty", [request(STREAM, bytes([op]) + data)], start)


def check_injections(pair, comparison, start):
    """Every injection group and operation with no arguments; the known
    ones with arguments of every length at the edges and at random. The
    device task runs after each, as an injection may queue a change. The
    arguments are what follows the operation up to the end of the frame,
    whatever the length byte says."""
    def inject(group, op, args=b""):
        return diagnostic(CORE, INJECT, bytes([group, op]) + args)

    for group in range(256):
        for op in range(256):
            check(pair, comparison, "empty", [inject(group, op), ("update", 1)], start)
    for group, last in INJECTIONS.items():
        for op in [*range(last + 2), 0x7f, 0x80, 0x81, 0x82, 0xff]:
            for args in payloads(f"inject {group:02x} {op:02x}", MAX_PAYLOAD - 4, runs() // 20):
                check(pair, comparison, "empty", [inject(group, op, args), ("update", 1)], start)


def check_snapshots(pair, comparison, start):
    """Every snapshot group with arguments at the edges, and subscriptions
    to every group with the snapshot frames they send afterwards."""
    for group in range(256):
        for args in (b"", b"\0", b"\1", b"\xff", b"\0\0\0\0", b"\xff" * 20):
            check(pair, comparison, "empty",
                  [diagnostic(CORE, SNAPSHOT, bytes([group]) + args)], start)
        for period in (0, 1, 0x80, 0xff):
            for enabled in (0, 1):
                subscribe = diagnostic(CORE, SUBSCRIBE, bytes([group, period, enabled]))
                check(pair, comparison, "empty",
                      [subscribe, ("poll", "poll_snapshots", 3), ("update", 1),
                       ("poll", "poll_snapshots", 3)], start)
        check(pair, comparison, "empty", [diagnostic(CORE, SUBSCRIBE, bytes([group, 1]))], start)


def settings_request(op, key, extra=b"", length=None):
    """A request to the settings group: an operation, the record or the
    transfer it names, and for a retry the chunk."""
    return request(DIAGNOSTIC, bytes([SETTINGS, op, key]) + extra, length=length)


def chunk_request(transfer, chunk):
    return settings_request(RETRY, transfer, chunk.to_bytes(2, "little"))


def drain(count=100):
    return ("poll", "transfer_poll", count)


def check_record_transfers(pair, comparison, start):
    """Reads of records that the controller sends in chunks: every record,
    then one read completed, repeated, aborted, retried, timed out and
    overlapped, with the transfer id of each image's own count."""
    reads = [(op, key) for op in (READ_STORED, READ_LIVE) for key in range(256)]
    reads += [(READ_CURRENT, kind) for kind in range(256)]
    for op, key in reads:
        read = settings_request(op, key)
        check(pair, comparison, "empty", [read, drain(), settings_request(COMMIT, 1),
                                             read], start)

    # The transfer id starts at 1 in both images after boot.
    for op, key in ((READ_CURRENT, 1), (READ_CURRENT, MAPPING), (READ_STORED, 2),
                    (READ_LIVE, 4)):
        read = settings_request(op, key)
        scripts = [
            [read, drain(), settings_request(COMMIT, 1), settings_request(COMMIT, 1), read,
             drain(3)],
            [read, drain(3), settings_request(ABORT, 1), drain(5), settings_request(ABORT, 1),
             read, drain()],
            [read, settings_request(COMMIT, 0), settings_request(COMMIT, 2),
             settings_request(ABORT, 2), chunk_request(2, 0), drain()],
            [read, read, settings_request(READ_CURRENT, 0), drain(), settings_request(COMMIT, 1),
             read, drain(2)],
            [read, drain(), ("tick", 199), drain(2), ("tick", 1), drain(2),
             settings_request(COMMIT, 1), read],
            [read, drain(), ("tick", 200), settings_request(COMMIT, 1), read, drain(2)],
            [read, ("tick", 1000), drain(4), ("tick", 1000), drain()],
            [settings_request(COMMIT, 1), settings_request(ABORT, 1), chunk_request(1, 0),
             drain(2)],
        ]
        for chunk in (0, 1, 2, 42, 43, 0x7fff, 0x8000, 0xffff):
            scripts.append([read, drain(), chunk_request(1, chunk), drain(8), ("tick", 499),
                            drain(2), ("tick", 1), drain(2), settings_request(COMMIT, 1)])
            scripts.append([read, drain(1), chunk_request(1, chunk), drain(12),
                            chunk_request(1, chunk), ("tick", 10), drain(4)])
        for length in range(8):
            for op_short in (READ_STORED, COMMIT, ABORT, RETRY, READ_LIVE, READ_CURRENT):
                scripts.append([read, settings_request(op_short, 1, b"\0\0", length=length),
                                drain(2)])
        for steps in scripts:
            check(pair, comparison, "empty", steps, start)

    # The id runs from 1 to 255 and skips 0; an abort ends each read.
    read = settings_request(READ_CURRENT, 1)
    steps = []
    for count in range(260):
        steps += [read, settings_request(ABORT, count % 255 + 1)]
    check(pair, comparison, "empty", steps + [drain(2)], start)


def check_stream(pair, comparison, start):
    """The test stream: started at rates and lengths at the edges, its data
    frames as the clock moves on, acknowledged, and stopped."""
    def start_request(hz, duration, length):
        return request(STREAM, bytes([1]) + u16(hz) + u16(duration) + bytes([length]))

    stop = request(STREAM, b"\2")
    for hz in (0, 1, 3, 333, 1000, 1001, 0xffff):
        for duration in (0, 1, 10, 0xffff):
            for length in (0, 13, 14, 27, 28, 255):
                steps = [start_request(hz, duration, length)]
                for now in (0, 0, 1, 2, 3, 4, 9, 10, 11, 1000, 1001, 70000):
                    steps += [("time", now), ("poll", "stream_poll", 2)]
                    if now == 3:
                        steps.append(request(STREAM, b"\3" + u16(0x1234) + bytes(4)))
                steps += [stop, ("poll", "stream_poll", 2), stop]
                check(pair, comparison, "empty", steps, start)


def profile_read(*fields):
    return request(PROFILE_READ, bytes(fields))


def profile_write(op, *fields):
    return request(PROFILE_WRITE, bytes([op]) + b"".join(fields))


def u16(value):
    return (value & 0xffff).to_bytes(2, "little")


def u32(value):
    return (value & 0xffffffff).to_bytes(4, "little")


def block(pair, comparison, start, kind):
    """The block of a kind both images hold after boot, read through the
    pages of PROFILE_READ in each, with a page that fails ending it."""
    def read(image, storage):
        data, index = b"", 0
        while True:
            reply = exchange(image, profile_read(0, kind, index, 20))[1]
            if reply[4] or not reply[10]:
                return data
            data += reply[11:11 + reply[10]]
            index += 1
    outcomes = pair.run(read, start=start)
    if comparison.takes(f"block:{kind}"):
        comparison.check(f"block:{kind}", *outcomes)
    return outcomes[0]


def edited(held):
    """The block with its middle byte changed and the CRC16 in its header,
    over what follows the header, made right again, so that the change can
    pass the check of a whole block."""
    changed = bytearray(held)
    changed[len(held) // 2] ^= 1
    changed[2:4] = crc_hqx(bytes(changed[4:]), 0xffff).to_bytes(2, "little")
    return bytes(changed)


def chunks(data, size=20, base=0):
    return [profile_write(1, u16(base + offset), bytes([len(data[offset:offset + size])]),
                          data[offset:offset + size]) for offset in range(0, len(data), size)]


def check_legacy_stick_options(pair, comparison, start):
    """Qualified Main-side requests: the two restored settings and the
    existing auto-center alias. Malformed/unrelated writes do not activate."""
    info = request(0x03)
    jitter_off = request(0x13, b"\x05\0")
    rebound_off = request(0x13, b"\x07\0")
    center_off = request(0x13, b"\x06\0")
    center_on = request(0xa0, b"\x19\1")
    check(pair, comparison, "empty",
          [info, jitter_off, info, ("update", 1), info, rebound_off,
           info, ("update", 1), info], start)
    check(pair, comparison, "empty",
          [info, center_off, info, center_on, info], start)
    check(pair, comparison, "empty",
          [request(0x13, b"\x03\1"), request(0x13, b"\x07\2"),
           request(0x13, b"\x05"), info], start)


def check_profile_reads(pair, comparison, start, name):
    """Pages and digests of every kind, with every count at the edges."""
    for kind in range(10):
        check(pair, comparison, name, [profile_read(1, kind)], start)
        for count in (0, 1, 19, 20, 21, 255):
            check(pair, comparison, name,
                  [profile_read(0, kind, index, count) for index in (0, 1, 2, 7, 255)]
                  + [profile_read(0, kind, 0, count), profile_read(1, kind)], start)
    for data in payloads("profile read", 6, runs() // 4):
        check(pair, comparison, name, [request(PROFILE_READ, data)], start)


def check_profile_writes(pair, comparison, start):
    """Uploads of a whole block and of splices into it: completed, with
    chunks repeated, out of order or missing, broken off by an abort or a
    new start, and committed with the wrong size or CRC. Each ends with a
    digest and the list of checksums, and one that may save runs the device
    task until a waiting save is written."""
    for kind in (LIGHTING, MAPPING):
        held = block(pair, comparison, start, kind)
        if not held:
            continue
        changed = edited(held)
        size = u16(len(changed))
        begin = profile_write(0, bytes([kind]), size, u32(crc32(changed)))
        commit = profile_write(2, size, u32(crc32(changed)))
        parts = chunks(changed)
        base = profile_write(0x10, bytes([kind]), u16(len(held)), u32(crc32(held)), size,
                             u32(crc32(changed)), b"\0\0")
        middle = len(held) // 2
        splice = profile_write(0x11, u16(middle), u16(1), b"\1", changed[middle:middle + 1])
        header = profile_write(0x11, u16(2), u16(2), b"\2", changed[2:4])
        # Uploads that may end in a save wait for it; the others do not.
        saving = [
            [begin, *parts, commit],
            [begin, *reversed(parts), commit],
            [begin, *parts, *parts[:2], commit],
            [base, splice, header, commit],
            [base, header, splice, splice, commit],
        ]
        scripts = [
            [begin, *parts[:-2], parts[-1], commit],
            [begin, *parts[:2], profile_write(3), *parts[2:], commit],
            [begin, *parts[:2], begin, *parts, commit],
            [begin, *parts, profile_write(2, size, u32(crc32(changed) ^ 1)), commit],
            [begin, *parts, profile_write(2, u16(len(changed) - 1), u32(crc32(changed)))],
            [begin, *chunks(changed, 23), commit],
            [begin, *parts, profile_write(1, size, b"\1", b"x"), commit],
            [begin, *parts, profile_write(1, u16(0), b"\x17", b"x"), commit],
            [*parts, commit, begin, commit],
            [begin, *parts, commit, request(PROFILE_SAVE, b"\1\0"), ("update", 2)],
            [begin, *parts, commit, request(PROFILE_SELECT, b"\1"), ("update", 2),
             request(PROFILE_SELECT, b"\0"), ("update", 2)],
            [profile_write(0, bytes([kind]), u16(0), u32(0)),
             profile_write(0, bytes([kind]), u16(0xffff), u32(0)), *parts, commit],
        ]
        scripts += [
            [base, splice, commit],
            [base, profile_write(0x11, u16(len(held)), u16(1), b"\0"), splice, commit],
            [base, profile_write(0x11, u16(len(held)), u16(0), b"\1", b"z"), commit],
            [base, profile_write(0x11, u16(0), u16(0xffff), b"\0"), commit],
            [base, profile_write(3), splice, commit],
            [profile_write(0x10, bytes([kind]), u16(len(held) + 1), u32(crc32(held)), size,
                           u32(crc32(changed)), b"\0\0"), splice, commit],
            [splice, base, *parts, commit],
        ]
        settle = [profile_read(1, kind), request(PROFILE_LIST), ("update", 2)]
        for steps in saving:
            check(pair, comparison, "empty",
                  steps + settle + [("update", SAVE_DELAY), request(PROFILE_LIST)], start)
        for steps in scripts:
            check(pair, comparison, "empty", steps + settle, start)
    for data in payloads("profile write", 20, runs() // 4):
        check(pair, comparison, "empty", [request(PROFILE_WRITE, data), ("update", 1)], start)


# Commands that change state, for the runs below, each with a payload
# length that reaches its interesting forms.
SEQUENCE_COMMANDS = {0x10: 4, 0x11: 2, 0x12: 4, 0x1c: 4, 0x20: 6, 0x53: 4, 0x57: 8, 0xa0: 6,
                     0xa2: 1, 0xa3: 4, 0xa4: 8, 0xa7: 2, 0xfe: 1, 0x01: 0, 0x07: 0}


def check_sequences(pair, comparison, start, name):
    """Runs of commands with random payloads, the device task in between,
    so that one command sees what the ones before it left."""
    rng = generator("sequences")
    commands = sorted(SEQUENCE_COMMANDS)
    for _ in range(runs()):
        steps = []
        for _ in range(rng.randrange(2, 10)):
            command = rng.choice(commands)
            size = rng.randrange(SEQUENCE_COMMANDS[command] + 1)
            data = bytes(rng.choice((0, 1, 2, 3, 4, 5, 0x10, 0x80, 0xff, rng.randrange(256)))
                         for _ in range(size))
            steps.append(request(command, data))
            if rng.randrange(3) == 0:
                steps.append(("update", rng.randrange(1, 4)))
        check(pair, comparison, name, steps + [request(PROFILE_LIST), ("update", 2)],
              start)


# Entries as divergences.toml holds them, for check_families(): one for the
# case that RECORDED_CASE has, one for a family whose rule ties both answers
# to the command in the case, one whose rule uses a group that matches any
# character, and one that has no case yet.
REASON = 'title = "what differs"\ncommit = "The subject of a commit"\nwhy = "Why it is right."\n'
FAMILIES = rf"""
[DV-1]
{REASON}
[DV-2]
{REASON}cases = 'radio:(?P<command>0[04]):(?P<data>(..){{0,3}})'
reference = '\(1 {{command}}[0-9a-f]*\)'
image = '\(0 {{command}}\)'

[DV-3]
{REASON}cases = 'literal:(?P<any>.)'
reference = '\({{any}}\)'
image = '\(\)'

[DV-4]
{REASON}"""
RECORDED_CASE = '{"entry": "DV-1", "case": "radio:00:", "reference": "(1 )", "image": "(2 )"}\n'


def check_families():
    """A family entry accepts the cases its rule describes and nothing
    else: a case outside its pattern, an answer that does not follow the
    rule, an answer for another input, or a case that has a recorded answer
    of its own. What is refused is accepted once it is recorded."""
    comparison = Comparison("Families")
    comparison.divergences, comparison.families = parse_divergences(FAMILIES, RECORDED_CASE, "DV-4")
    assert [family.ident for family in comparison.families] == ["DV-2", "DV-3"]

    def frame(command, data=b""):
        return 1, bytes([command]) + data

    def dropped(command):
        return 0, bytes([command])

    accepted = [
        ("radio:00:ab", frame(0, b"\xab"), dropped(0)),
        ("radio:04:", frame(4), dropped(4)),
        ("radio:04:abcdef", frame(4, b"\xff"), dropped(4)),
        ("radio:00:", (1, b""), (2, b"")),
        ("literal:.", (".",), ()),
    ]
    refused = [
        ("radio:01:ab", frame(1), dropped(1)),
        ("radio:00:abcdefab", frame(0), dropped(0)),
        ("xradio:00:", frame(0), dropped(0)),
        ("radio:00: ", frame(0), dropped(0)),
        ("radio:00:ab", frame(4), dropped(0)),
        ("radio:00:", frame(0), dropped(0)),
        ("literal:.", ("x",), ()),
        ("literal:..", ("..",), ()),
    ]
    again = [
        ("radio:00:ab", frame(0), dropped(4)),
        ("radio:00:ab", (2, b"\0"), dropped(0)),
        ("radio:00:ab", frame(0), (0, b"\0\0")),
        ("radio:00:ab", frame(0), ((0, b"\0"),)),
    ]
    for case in accepted:
        assert not comparison.check(*case) and not comparison.failures, case
    for case in refused + again:
        comparison.check(*case)
    assert comparison.accepted == len(accepted)
    assert [failure[0] for failure in comparison.failures] == [case for case, *_ in refused + again]

    # Recorded under DV-4, the refused cases pass with the answers they gave
    # and with no others. The case that DV-1 had moves to DV-4.
    with TemporaryDirectory() as folder:
        path = Path(folder) / "divergences.jsonl"
        path.write_text(RECORDED_CASE, encoding="utf-8")
        record_cases("DV-4", comparison.failures[:len(refused)], path)
        recorded = path.read_text(encoding="utf-8")
    assert recorded.count("\n") == len(refused) and '"DV-1"' not in recorded
    comparison = Comparison("Families")
    comparison.divergences, comparison.families = parse_divergences(
        FAMILIES.replace(f"[DV-1]\n{REASON}", ""), recorded)
    for case in refused:
        assert not comparison.check(*case) and not comparison.failures, case
    comparison.check("radio:00:", (1, b""), (2, b""))
    assert [failure[0] for failure in comparison.failures] == ["radio:00:"]

    broken = [
        (FAMILIES, RECORDED_CASE, None),                         # DV-4 has neither a rule nor a case
        (FAMILIES, RECORDED_CASE, "DV-2"),                       # cases are recorded for a family
        (FAMILIES, RECORDED_CASE, "DV-5"),                       # and for no entry
        (FAMILIES, RECORDED_CASE.replace("DV-1", "DV-2"), "DV-4"),
        (FAMILIES.replace('commit = "The subject of a commit"\n', "", 1), RECORDED_CASE, "DV-4"),
        (FAMILIES.replace("{command}", "{other}", 1), RECORDED_CASE, "DV-4"),
        (FAMILIES.replace("image = '\\(\\)'", ""), RECORDED_CASE, "DV-4"),
        (FAMILIES.replace("literal:(?P<any>.)", "literal:("), RECORDED_CASE, "DV-4"),
        (FAMILIES.replace("[DV-3]", "[other]"), RECORDED_CASE, "DV-4"),
    ]
    for entries, cases, accepting in broken:
        try:
            parse_divergences(entries, cases, accepting)
        except ValueError:
            continue
        raise AssertionError((entries, cases, accepting))
    print(f"Families: {len(accepted)} cases accepted, {len(refused) + len(again)} refused, "
          f"{len(refused)} recorded, {len(broken)} broken files turned down")


if __name__ == "__main__":
    check_families()
    pair = Pair(now=lambda: clock[0])
    pair.stub("read_mode_switch", lambda image: 0, 0)
    pair.stub("reset_reason", lambda image: 0, 0)
    pair.stub("read_uid", lambda image, out: image.write(out, UID), 1)
    comparison = Comparison("Commands")
    starts = {name: boot(pair, comparison, name) for name in FLASH}
    start = starts["empty"]
    check_codes(pair, comparison, starts)
    check_legacy_stick_options(pair, comparison, start)
    check_diagnostics(pair, comparison, start)
    check_injections(pair, comparison, start)
    check_snapshots(pair, comparison, start)
    check_record_transfers(pair, comparison, start)
    check_stream(pair, comparison, start)
    for name, other in starts.items():
        check_profile_reads(pair, comparison, other, name)
        check_sequences(pair, comparison, other, name)
    check_profile_writes(pair, comparison, start)
    comparison.finish()
