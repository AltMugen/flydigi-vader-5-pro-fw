"""Read how long the main loop's passes take on a controller that runs an
image built with PASS_TIMING=1 (see system/pass_timing.h).

    python pass_timing.py            print the passes of every state and what
                                     their time goes on, step by step
    python pass_timing.py --clear    print them, then start counting afresh

Talks to the controller on its cable, or to the receiver, through the HID
interface that carries the 32-byte frames (usage page 0xFFA0). Needs the
hidapi package: pip install hidapi. Close Flydigi's software first.
"""
import argparse
import struct
import sys
import time

import hid

VID, PID, USAGE_PAGE = 0x37D7, 0x2401, 0xFFA0
LEGACY_DIAGNOSTIC, LEGACY_DIAGNOSTIC_REPLY = 0x34, 0x35
DIAG_CORE, CORE_SNAPSHOT, PASS_TIMING_GROUP = 0x00, 0x80, 0x21
CLEAR = 1
# RunState in control/state.h.
STATES = ["none", "boot", "factory", "sequence", "sleep", "ready",
          "run (cable)", "run wireless (dongle)", "companion (Bluetooth, NS)", "raw (Flashplay)"]
# PassStep in system/pass_timing.h, from STEP_BOARD on. STEP_WHOLE is the pass.
STEP_WHOLE = 0
STEPS = ["display board", "sensors", "input", "mapping", "haptics", "reports", "dock", "lights", "other"]
# PassTiming answers for a whole pass, StepTiming for a step. A reply counts
# the three bytes of group, operation and status in its length.
PASS_TIMING, STEP_TIMING = struct.Struct("<BBH4I"), struct.Struct("<BBH3I2B")
RESULT_HEADER = 3
UNITS = {0: "not started", 1: "core cycles", 2: "microseconds"}
STATUS = {0: "ok", 0xFD: "invalid", 0xFE: "unknown: not a PASS_TIMING image", 0xFF: "not ready"}


def open_device():
    for info in hid.enumerate(VID, PID):
        if info["usage_page"] == USAGE_PAGE:
            device = hid.device()
            device.open_path(info["path"])
            return device
    sys.exit("No controller or receiver with the frame interface was found.")


def frame(command, payload):
    data = bytes([0x5A, 0xA5, command, len(payload) + 2]) + payload
    data = data.ljust(31, b"\0")
    return data + bytes([sum(data[2:]) & 0xFF])


def read_timing(device, state, step=STEP_WHOLE, clear=False):
    """The fields of the PassTiming of a state, or of the StepTiming of a step.
    None for a step when the image keeps none: it ignores the argument and
    answers with the whole pass."""
    device.write(b"\0" + frame(LEGACY_DIAGNOSTIC,
                               bytes([DIAG_CORE, CORE_SNAPSHOT, PASS_TIMING_GROUP, state,
                                      CLEAR if clear else 0, step])))
    deadline = time.monotonic() + 1.0
    while time.monotonic() < deadline:
        reply = bytes(device.read(64, 100))
        if len(reply) < 32 or reply[:3] != bytes([0x5A, 0xA5, LEGACY_DIAGNOSTIC_REPLY]):
            continue
        group, op, status = reply[4:7]
        if (group, op) != (DIAG_CORE, CORE_SNAPSHOT):
            continue
        if status:
            sys.exit(f"The controller answered {STATUS.get(status, hex(status))}.")
        size, result = reply[3] - RESULT_HEADER, reply[7:]
        if size == PASS_TIMING.size and result[1] == state:
            return PASS_TIMING.unpack_from(result) if step == STEP_WHOLE else None
        if size == STEP_TIMING.size and result[1] == state:
            fields = STEP_TIMING.unpack_from(result)
            if fields[6] == step:
                return fields
    sys.exit("No answer from the controller.")


def read_steps(device, state):
    """The StepTiming of every step of a state, or nothing from an older image."""
    first = read_timing(device, state, STEP_WHOLE + 1)
    if first is None:
        return []
    count = first[7]
    return [first] + [read_timing(device, state, step) for step in range(STEP_WHOLE + 2, count)]


def print_steps(state, rows):
    """What the passes of a state spent their time on. The shares are of the
    steps' own sum, since passes went by between reading the state and them."""
    total = sum(row[4] for row in rows) or 1
    print(f"\n{STATES[state] + ', by step':28} {'mean us':>10} {'share':>9} {'worst us':>9}")
    for _, _, per_us, _, mean, worst, step, _ in rows:
        name = STEPS[step - 1] if step <= len(STEPS) else f"step {step}"
        print(f"  {name:26} {mean / per_us:10.1f} {100 * mean / total:8.1f}% {worst / per_us:9.1f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--clear", action="store_true", help="start counting afresh after reading")
    parser.add_argument("--all", action="store_true", help="also list states without passes")
    args = parser.parse_args()

    device = open_device()
    rows = [read_timing(device, state) for state in range(len(STATES))]
    steps = {row[1]: read_steps(device, row[1]) for row in rows if row[3] or args.all}
    if args.clear:
        read_timing(device, 0, clear=True)
    device.close()

    unit, per_us = rows[0][0], rows[0][2]
    print(f"Counting in {UNITS.get(unit, unit)}, {per_us} to a microsecond.")
    print(f"{'state':28} {'passes':>10} {'mean us':>9} {'worst us':>9} {'late':>6} {'headroom us':>12}")
    for unit, state, per_us, passes, mean, worst, late in rows:
        if not passes and not args.all:
            continue
        print(f"{STATES[state]:28} {passes:10} {mean / per_us:9.1f} {worst / per_us:9.1f} "
              f"{late:6} {1000 - worst / per_us:12.1f}")
    for state, step_rows in steps.items():
        if step_rows:
            print_steps(state, step_rows)
    if steps and not any(steps.values()):
        print("This image does not time the steps of a pass.")
    if args.clear:
        print("Cleared.")


if __name__ == "__main__":
    main()
