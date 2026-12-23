"""Run startup and the cooperative scheduler with simulated peripherals."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import Firmware, BUFFER, PACKET
from test_system import BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_WIRELESS, COMPANION, RAW, TIMEBASE_DUE, TIMEBASE_ELAPSED
from elf import field, status, sym

# Snapshot group and units of an image built with PASS_TIMING=1, see
# system/pass_timing.h. CORE_MHZ cycles make a microsecond.
PASS_TIMING_GROUP, COUNT_CYCLES, CORE_MHZ = 0x21, 1, 144
# PassStep, and the step that each call of a pass belongs to.
(STEP_WHOLE, STEP_BOARD, STEP_SENSORS, STEP_INPUT, STEP_MAPPING, STEP_HAPTICS, STEP_REPORTS,
 STEP_DOCK, STEP_LIGHTS, STEP_OTHER, STEP_COUNT) = range(11)
STEP_OF = {
    "display_poll": STEP_BOARD,
    "imu_sample": STEP_SENSORS, "controls_sample": STEP_SENSORS,
    "process_inputs": STEP_INPUT, "calibration_handle_requests": STEP_INPUT, "axes_update": STEP_INPUT,
    "motion_update": STEP_INPUT, "activity_detect": STEP_INPUT, "calibration_track": STEP_INPUT,
    "shortcuts_update": STEP_INPUT,
    "mapping_update": STEP_MAPPING, "haptics_update": STEP_HAPTICS,
    "save_inputs": STEP_REPORTS, "protocol_update": STEP_REPORTS, "transport_update": STEP_REPORTS,
    "companion_reports_update": STEP_REPORTS,
    "dock_update": STEP_DOCK, "indication_update": STEP_LIGHTS,
}


def timing_build():
    try:
        sym("pass_timing_record")
    except KeyError:
        return False
    return True


# BootReason in control/boot.h.
BOOT_COLD, BOOT_WAKE, BOOT_RESUME, BOOT_QUICK = range(4)


def check_boot(fw):
    events = []
    for addr in (sym("watchdog_feed"), sym("status_refresh"), sym("status_resume"), sym("resume_boot")):
        fw.stub(addr, lambda: None, 0)
    fw.stub(sym("device_status"), lambda: BUFFER, 0)
    fw.stub(sym("requested_state"), lambda: state, 0)
    fw.stub(sym("transition"), lambda old, new: accepted, 2)
    fw.stub(sym("check_wake_input"), lambda: pressed, 0)
    fw.stub(sym("startup_indicator"), lambda: 0, 0)
    fw.stub(sym("delay_ms"), lambda ms: events.append(ms), 1)
    fw.stub(sym("status_power"), lambda v: events.append(("power", v)), 1)
    fw.stub(sym("set_state"), lambda v: events.append(("state", v)), 1)
    fw.stub(sym("pins_power_down"), lambda: events.append("sleep"), 0)
    fw.stub(sym("display_poll"), lambda: events.append("lights"), 0)
    fw.stub(sym("indicate_now"), lambda: events.append("now"), 0)
    fw.stub(sym("indicate_after"), lambda ms: events.append(ms), 1)
    fw.stub(sym("watchdog_init"), lambda: events.append("watchdog"), 0)

    # Nothing but boot sets the reason, so the test writes it in memory.
    reason_at = sym("boot") + field("BootState.reason")
    for reason, *flags in itertools.product(range(4), *[range(2)] * 5):
        wake, resume, quick = reason == BOOT_WAKE, reason == BOOT_RESUME, reason == BOOT_QUICK
        pressed, charging, active, startup, accepted = flags
        for state, transport in [(RUN, 1), (SLEEP, 2), (RUN, 0)]:
            fw.cpu.mem_write(reason_at, bytes([reason]))
            fw.cpu.mem_write(BUFFER, status(transport=transport, active=active, resume=startup,
                                            charging=charging))
            events.clear()
            fw.call(sym("wait_for_startup"))
            expected = [100, 100] if (wake or resume) and not quick else []
            cancel = resume and pressed and not charging
            pending = resume and not cancel
            level = pending or (charging and (startup or not active))
            expected.append(("power", level))
            if state == SLEEP:
                expected.append("sleep")
            elif accepted:
                expected.append(("state", state))
            expected.append("lights")
            if transport != 2:
                if quick or cancel:
                    expected.append("now")
                elif active:
                    expected.append(500)
            assert events == expected + ["watchdog"], (reason, flags, state, events)
    print("384 boot and wake paths passed")


def check_dispatch(fw):
    events = []
    steps = []
    sample_order = []
    # What the calls of a pass cost on the counter below, by step. Every call
    # has a cost of its own, so one that is counted in the wrong step shows.
    clock, scale = 0, 1
    spent = [0] * STEP_COUNT
    costs = {}

    def stub(name, function, count):
        cost = costs.setdefault(name, len(costs) + 1)

        def run(*args):
            nonlocal clock
            clock = (clock + cost * scale) & 0xffffffff
            spent[STEP_OF.get(name, STEP_OTHER)] += cost * scale
            return function(*args)

        fw.stub(sym(name), run, count)

    for name in ("monitor_init", "monitor_mode", "load_settings", "watchdog_feed", "update_state",
                 "link_watch_update", "display_poll", "imu_sample", "controls_sample", "device_update",
                 "power_update", "sequence_update", "process_inputs", "save_inputs", "dock_update",
                 "indication_update", "shortcuts_update", "haptics_update"):
        if name in ("imu_sample", "display_poll", "controls_sample"):
            stub(name, lambda name=name: sample_order.append(name), 0)
        else:
            stub(name, lambda: None, 0)
    fw.stub(sym("current_state"), lambda: state, 0)
    fw.stub(sym("sequence_outputs"), lambda: outputs, 0)
    stub("monitor_update", lambda ms: events.append(ms), 1)
    stub("sequence_begin", lambda mode: events.append(("sequence", mode)), 1)
    stub("sequence_end", lambda: events.append("end"), 0)
    stub("factory_enter", lambda: events.append("test"), 0)
    stub("factory_exit", lambda: events.append("exit"), 0)
    stub("power_normal", lambda: events.append("normal"), 0)
    stub("mapping_update", lambda ms: events.append(("map", ms)), 1)
    stub("factory_update", lambda: events.append("factory"), 0)
    stub("process_power_requests", lambda: events.append("idle"), 0)
    stub("protocol_update", lambda: events.append("protocol"), 0)
    stub("transport_update", lambda: events.append("send"), 0)
    stub("companion_reports_update", lambda: events.append("companion"), 0)
    # The steps that turn the readings into controls, in the order they run.
    order = [("calibration_handle_requests", 0), ("axes_update", 1), ("motion_update", 1),
             ("activity_detect", 0), ("calibration_track", 2)]
    for name, count in order:
        stub(name, lambda *args, name=name: steps.append((name, *args)) or 0, count)
    # process_inputs() marks the axes as valid and is stubbed out here. The
    # scheduler marks the motion sample itself.
    # The scheduler's Inputs have no getter.
    inputs = sym("scheduler")
    fw.cpu.mem_write(inputs + field("Inputs.raw.axes_valid"), b"\x01")
    timed = timing_build()
    if timed:
        fw.stub(sym("cycle_counter_init"), lambda: COUNT_CYCLES, 0)
        fw.stub(sym("cycle_counter_read"), lambda: clock, 0)
        passes = {}
    fw.call(sym("scheduler_bind"), limit=20000)
    # The power-off twice, the factory test, normal operation.
    for request, value in (("request_service", 2), ("request_service", 2),
                           ("set_startup_stage", 2), ("set_startup_stage", 0)):
        fw.call(sym(request), value)
        fw.call(sym("scheduler_step"))
    assert events == [("sequence", 4), "end", "test", "exit", "normal"]
    if timed:
        read_timing(fw, BOOT, clear=True)
        # The pass that clears is left out, which is the next one here.
        fw.call(sym("pass_timing_record"), BOOT, BUFFER)

    uptime = 0
    for state, elapsed, outputs in itertools.product(range(BOOT, RAW + 1), (0, 1, 200, 65535), range(16)):
        events.clear()
        steps.clear()
        sample_order.clear()
        fw.cpu.mem_write(TIMEBASE_ELAPSED, struct.pack("<H", elapsed))
        fw.cpu.mem_write(TIMEBASE_DUE, bytes([1] * 3))
        # Passes shorter and longer than a millisecond. The counter wraps
        # around at a different place in each of them.
        scale = 1 + outputs * 200
        clock = 0xffffffff - (1 + outputs * 8) * scale
        spent[:] = [0] * STEP_COUNT
        fw.call(sym("scheduler_step"))
        if timed and elapsed:
            spent[STEP_WHOLE] = sum(spent)
            passes.setdefault(state, []).append(tuple(spent))
        assert fw.cpu.mem_read(TIMEBASE_ELAPSED, 2) == bytes(2)
        assert fw.cpu.mem_read(TIMEBASE_DUE, 3) == bytes([0, 0, 1])
        if not elapsed:
            assert not events and not steps and not sample_order
            continue
        ms = min(elapsed, 200)
        uptime += ms
        expected = [uptime]
        send = "send"
        if state == SEQUENCE:
            if outputs & 2:
                expected.extend(["protocol", send])
            if outputs & 8:
                expected.append(send)
            if outputs & 4:
                expected.append("companion")
        elif state == FACTORY:
            expected.extend(["factory", "protocol", send])
        elif state == READY:
            expected.append("idle")
        elif state in (RUN, RUN_WIRELESS):
            expected.extend([("map", ms), "protocol", send])
        elif state == COMPANION:
            expected.extend([("map", ms), "companion"])
        elif state == RAW:
            expected.append("companion")
        assert events == expected, (state, elapsed, outputs, events)
        assert sample_order == (["imu_sample", "display_poll", "controls_sample"]
                                if state not in (BOOT, READY) else []), (state, sample_order)
        samples = state in (FACTORY, RUN, RUN_WIRELESS, COMPANION, RAW)
        assert steps == ([("calibration_handle_requests",), ("axes_update", ms), ("motion_update", ms),
                          ("activity_detect",), ("calibration_track", ms, inputs + field("Inputs.raw.axes"))]
                         if samples else [])
    if timed:
        assert any(whole > 1000 * CORE_MHZ for whole, *_ in passes[RUN])
        for state in range(RAW + 1):
            kept = passes.get(state, [])
            for step in range(STEP_COUNT):
                taken = [spent[step] for spent in kept]
                mean = sum(taken) // len(taken) if taken else 0
                late = sum(count >= CORE_MHZ * 1000 for count in taken)
                last = (late,) if step == STEP_WHOLE else (step, STEP_COUNT)
                assert read_timing(fw, state, step=step) == (
                    COUNT_CYCLES, state, CORE_MHZ, len(taken), mean, max(taken, default=0), *last), (state, step)
        read_timing(fw, RUN, step=STEP_BOARD, clear=True)
        for state, step in itertools.product(range(RAW + 1), range(STEP_COUNT)):
            assert read_timing(fw, state, step=step)[3:6] == (0, 0, 0)
        print("Pass timing by state and step through the snapshot passed")
    print("Scheduler stage changes and 576 dispatch cases passed")


def read_timing(fw, state, step=STEP_WHOLE, clear=False):
    """The PassTiming of a state, or the StepTiming of a step, read as the host does."""
    fw.cpu.mem_write(PACKET, bytes([state, int(clear), step]))
    status = fw.call(sym("snapshot"), PASS_TIMING_GROUP, PACKET, 3, PACKET + 4, 24, PACKET + 30,
                     limit=20000)
    layout = "<BBH4I" if step == STEP_WHOLE else "<BBH3I2B"
    size = struct.calcsize(layout)
    assert status == 0 and fw.cpu.mem_read(PACKET + 30, 1) == bytes([size])
    return struct.unpack(layout, fw.cpu.mem_read(PACKET + 4, size))


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_boot(Firmware(elf))
    check_dispatch(Firmware(elf))
