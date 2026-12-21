"""Read how long the main loop's passes take on a controller that runs an
image built with PASS_TIMING=1 (see system/pass_timing.h).

    python pass_timing.py            print the passes of every state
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


def read_state(device, state, clear):
    device.write(b"\0" + frame(LEGACY_DIAGNOSTIC,
                               bytes([DIAG_CORE, CORE_SNAPSHOT, PASS_TIMING_GROUP, state,
                                      CLEAR if clear else 0])))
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
        fields = struct.unpack("<BBH4I", reply[7:27])
        if fields[1] == state:
            return fields
    sys.exit("No answer from the controller.")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--clear", action="store_true", help="start counting afresh after reading")
    parser.add_argument("--all", action="store_true", help="also list states without passes")
    args = parser.parse_args()

    device = open_device()
    rows = [read_state(device, state, False) for state in range(len(STATES))]
    if args.clear:
        read_state(device, 0, True)
    device.close()

    unit, per_us = rows[0][0], rows[0][2]
    print(f"Counting in {UNITS.get(unit, unit)}, {per_us} to a microsecond.")
    print(f"{'state':28} {'passes':>10} {'mean us':>9} {'worst us':>9} {'late':>6} {'headroom us':>12}")
    for unit, state, per_us, passes, mean, worst, late in rows:
        if not passes and not args.all:
            continue
        print(f"{STATES[state]:28} {passes:10} {mean / per_us:9.1f} {worst / per_us:9.1f} "
              f"{late:6} {1000 - worst / per_us:12.1f}")
    if args.clear:
        print("Cleared.")


if __name__ == "__main__":
    main()
