"""Run startup and the cooperative scheduler with simulated peripherals."""
import itertools
import struct
import sys
from pathlib import Path

from test_command import Firmware, BUFFER
from test_system import BOOT, FACTORY, SEQUENCE, SLEEP, READY, RUN, RUN_ALT, COMPANION, RAW, TIMEBASE
from elf import sym


def check_boot(fw):
    events = []
    for addr in (sym("watchdog_feed"), sym("status_refresh"), sym("set_resume_flag"), sym("resume_boot")):
        fw.stub(addr, lambda: None, 0)
    fw.stub(sym("link_state"), lambda: BUFFER, 0)
    fw.stub(sym("power_state"), lambda: power, 0)
    fw.stub(sym("requested_state"), lambda: state, 0)
    fw.stub(sym("transition"), lambda old, new: accepted, 2)
    fw.stub(sym("check_wake_input"), lambda: pressed, 0)
    fw.stub(sym("startup_indicator"), lambda: 0, 0)
    fw.stub(sym("delay_ms"), lambda ms: events.append(ms), 1)
    fw.stub(sym("status_power"), lambda v: events.append(("power", v)), 1)
    fw.stub(sym("set_state"), lambda v: events.append(("state", v)), 1)
    fw.stub(sym("pins_power_down"), lambda: events.append("sleep"), 0)
    fw.stub(sym("lights_update"), lambda: events.append("lights"), 0)
    fw.stub(sym("indicate_now"), lambda: events.append("now"), 0)
    fw.stub(sym("indicate_after"), lambda ms: events.append(ms), 1)
    fw.stub(sym("record_event"), lambda code: events.append(("event", code)), 1)
    fw.stub(sym("watchdog_init"), lambda: events.append("watchdog"), 0)

    for flags in itertools.product(range(2), repeat=8):
        wake, resume, quick, pressed, low, charging, startup, accepted = flags
        for state, power, transport in [(RUN, 0, 1), (SLEEP, 1, 2), (READY, 2, 0)]:
            fw.cpu.mem_write(sym("boot.c:quick"), bytes([quick, resume, wake]))
            fw.cpu.mem_write(BUFFER, bytes([0, transport, 0, charging, startup, low]))
            events.clear()
            fw.call(sym("wait_for_startup"))
            expected = [100, 100] if (wake or resume) and not quick else []
            cancel = resume and pressed and not low
            pending = resume and not cancel
            level = pending or (low and (startup or not charging))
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
                    elif charging:
                        expected.append(500)
                expected.extend([("event", 6), ("event", 8)])
            assert events == expected + ["watchdog"], (flags, state, events)
    print("768 boot and wake paths passed")


def check_dispatch(fw):
    events = []
    for addr in (sym("monitor_init"), sym("monitor_mode"), sym("load_settings"), sym("watchdog_feed"), sym("update_state"), sym("check_link"),
                 sym("lights_update"), sym("imu_sample"), sym("controls_sample"), sym("device_update"), sym("power_update"), sym("sequence_update"),
                 sym("process_inputs"), sym("save_inputs"), sym("feedback_update"), sym("indication_update"), sym("calibration_update"), sym("shortcuts_update"),
                 sym("haptics_update"), sym("boot_poll"), sym("motor_update")):
        fw.stub(addr, lambda: None, 0)
    fw.stub(sym("current_state"), lambda: state, 0)
    fw.stub(sym("sequence_outputs"), lambda: outputs, 0)
    fw.stub(sym("monitor_update"), lambda ms: events.append(ms), 1)
    fw.stub(sym("sequence_begin"), lambda mode: events.append(("sequence", mode)), 1)
    fw.stub(sym("sequence_end"), lambda: events.append("end"), 0)
    fw.stub(sym("test_begin"), lambda: events.append("test"), 0)
    fw.stub(sym("test_end"), lambda: events.append("exit"), 0)
    fw.stub(sym("power_normal"), lambda: events.append("normal"), 0)
    fw.stub(sym("mapping_update"), lambda ms: events.append(("map", ms)), 1)
    fw.stub(sym("test_update"), lambda: events.append("factory"), 0)
    fw.stub(sym("power_idle"), lambda: events.append("idle"), 0)
    fw.stub(sym("protocol_update"), lambda: events.append("protocol"), 0)
    fw.stub(sym("reports_update"), lambda ms: events.append(("send", ms)), 1)
    fw.stub(sym("companion_reports_update"), lambda: events.append("companion"), 0)
    fw.call(sym("scheduler_bind"))
    for stage in (1, 1, 2, 0):
        fw.call(sym("start_power_sequence"), stage, 4)
        fw.call(sym("scheduler_step"))
    assert events == [("sequence", 4), "end", "test", "exit", "normal"]

    uptime = 0
    for state, elapsed, outputs in itertools.product(range(BOOT, RAW + 1), (0, 1, 200, 65535), range(16)):
        events.clear()
        fw.cpu.mem_write(TIMEBASE, struct.pack("<H4B", elapsed, 1, 1, 1, 1))
        fw.call(sym("scheduler_step"))
        assert fw.cpu.mem_read(TIMEBASE, 6) == bytes([0, 0, 0, 0, 1, 1])
        if not elapsed:
            assert not events
            continue
        ms = min(elapsed, 200)
        uptime += ms
        expected = [uptime]
        send = ("send", ms)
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
        elif state in (RUN, RUN_ALT):
            expected.extend([("map", ms), "protocol", send])
        elif state == COMPANION:
            expected.extend([("map", ms), "companion"])
        elif state == RAW:
            expected.append("companion")
        assert events == expected, (state, elapsed, outputs, events)
    print("Scheduler stage changes and 576 dispatch cases passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    check_boot(Firmware(elf))
    check_dispatch(Firmware(elf))
