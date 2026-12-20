"""Run startup and the cooperative scheduler with simulated peripherals."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import Firmware, BUFFER
from test_system import BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_WIRELESS, COMPANION, RAW, TIMEBASE_DUE, TIMEBASE_ELAPSED
from elf import field, status, sym

# BootReason in system/boot.h.
BOOT_COLD, BOOT_WAKE, BOOT_RESUME, BOOT_QUICK = range(4)


def check_boot(fw):
    events = []
    for addr in (sym("watchdog_feed"), sym("status_refresh"), sym("status_resume"), sym("resume_boot")):
        fw.stub(addr, lambda: None, 0)
    fw.stub(sym("device_status"), lambda: BUFFER, 0)
    fw.stub(sym("power_state"), lambda: power, 0)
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
        for state, power, transport in [(RUN, 0, 1), (SLEEP, 1, 2), (READY, 2, 0)]:
            fw.cpu.mem_write(reason_at, bytes([reason]))
            fw.cpu.mem_write(BUFFER, status(transport=transport, active=active, resume=startup,
                                            charging=charging))
            events.clear()
            fw.call(sym("wait_for_startup"))
            expected = [100, 100] if (wake or resume) and not quick else []
            cancel = resume and pressed and not charging
            pending = resume and not cancel
            level = pending or (charging and (startup or not active))
            expected.append(("power", 2 if power == 2 else level))
            if state == SLEEP:
                expected.append("sleep")
            elif accepted:
                expected.append(("state", state))
            if state != READY:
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
    for addr in (sym("monitor_init"), sym("monitor_mode"), sym("load_settings"), sym("watchdog_feed"), sym("update_state"), sym("link_watch_update"),
                 sym("display_poll"), sym("imu_sample"), sym("controls_sample"), sym("device_update"), sym("power_update"), sym("sequence_update"),
                 sym("process_inputs"), sym("save_inputs"), sym("dock_update"), sym("indication_update"), sym("shortcuts_update"),
                 sym("haptics_update")):
        fw.stub(addr, lambda: None, 0)
    fw.stub(sym("current_state"), lambda: state, 0)
    fw.stub(sym("sequence_outputs"), lambda: outputs, 0)
    fw.stub(sym("monitor_update"), lambda ms: events.append(ms), 1)
    fw.stub(sym("sequence_begin"), lambda mode: events.append(("sequence", mode)), 1)
    fw.stub(sym("sequence_end"), lambda: events.append("end"), 0)
    fw.stub(sym("factory_enter"), lambda: events.append("test"), 0)
    fw.stub(sym("factory_exit"), lambda: events.append("exit"), 0)
    fw.stub(sym("power_normal"), lambda: events.append("normal"), 0)
    fw.stub(sym("mapping_update"), lambda ms: events.append(("map", ms)), 1)
    fw.stub(sym("factory_update"), lambda: events.append("factory"), 0)
    fw.stub(sym("process_power_requests"), lambda: events.append("idle"), 0)
    fw.stub(sym("protocol_update"), lambda: events.append("protocol"), 0)
    fw.stub(sym("transport_update"), lambda: events.append("send"), 0)
    fw.stub(sym("companion_reports_update"), lambda: events.append("companion"), 0)
    # The steps that turn the readings into controls, in the order they run.
    order = [("calibration_handle_requests", 0), ("axes_update", 1), ("motion_update", 1),
             ("activity_detect", 0), ("calibration_track", 2)]
    for name, count in order:
        fw.stub(sym(name), lambda *args, name=name: steps.append((name, *args)) or 0, count)
    # process_inputs() marks the axes as valid and is stubbed out here. The
    # scheduler marks the motion sample itself.
    # The scheduler's Inputs have no getter.
    inputs = sym("scheduler")
    fw.cpu.mem_write(inputs + field("Inputs.raw.axes_valid"), b"\x01")
    fw.call(sym("scheduler_bind"))
    for stage in (1, 1, 2, 0):
        fw.call(sym("start_power_sequence"), stage, 4)
        fw.call(sym("scheduler_step"))
    assert events == [("sequence", 4), "end", "test", "exit", "normal"]

    uptime = 0
    for state, elapsed, outputs in itertools.product(range(BOOT, RAW + 1), (0, 1, 200, 65535), range(16)):
        events.clear()
        steps.clear()
        fw.cpu.mem_write(TIMEBASE_ELAPSED, struct.pack("<H", elapsed))
        fw.cpu.mem_write(TIMEBASE_DUE, bytes([1] * 4))
        fw.call(sym("scheduler_step"))
        assert fw.cpu.mem_read(TIMEBASE_ELAPSED, 2) == bytes(2)
        assert fw.cpu.mem_read(TIMEBASE_DUE, 4) == bytes([0, 0, 1, 1])
        if not elapsed:
            assert not events and not steps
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
        samples = state in (FACTORY, RUN, RUN_WIRELESS, COMPANION, RAW)
        assert steps == ([("calibration_handle_requests",), ("axes_update", ms), ("motion_update", ms),
                          ("activity_detect",), ("calibration_track", ms, inputs + field("Inputs.raw.axes"))]
                         if samples else [])
    print("Scheduler stage changes and 576 dispatch cases passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_boot(Firmware(elf))
    check_dispatch(Firmware(elf))
