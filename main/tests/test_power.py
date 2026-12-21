"""Check the power policy with a simulated clock and backup register."""
import itertools
import sys
from pathlib import Path

from test_command import BUFFER, PACKET, Firmware
from elf import field, status, sym


def check_policy(fw):
    for minutes in range(256):
        assert fw.call(sym("idle_seconds"), minutes, 0) == 60
        expected = {0: 900, 255: 0}.get(minutes, minutes * 60)
        assert fw.call(sym("idle_seconds"), minutes, 1) == expected

    for low_power, cable, low, home in itertools.product(range(2), repeat=4):
        action = 1 if home else 2 if not (cable or low) else 0
        assert fw.call(sym("wake_action"), low_power, cable, low, home) == (action if low_power else 0)
    for mode, transport, before, after in itertools.product(range(7), range(3), range(4), range(4)):
        fw.call(sym("disconnect_init"), BUFFER)
        fw.call(sym("disconnect_update"), BUFFER, mode, transport, before, after)
        enabled = mode == 5 or (mode == 2 and transport == 1)
        starts = enabled and before == 1 and after not in (1, 2)
        assert int.from_bytes(fw.cpu.mem_read(BUFFER, 2), "little") == (500 if starts else 0)
    fw.call(sym("disconnect_update"), BUFFER, 5, 0, 1, 0)
    for tick in range(1, 502):
        assert fw.call(sym("disconnect_tick"), BUFFER) == (tick == 500)

    for start in (0, 0xfffffff0):
        fw.call(sym("hold_init"), BUFFER)
        for held in (0, 1):
            assert fw.call(sym("hold_start"), BUFFER, start) == 1
            assert fw.call(sym("hold_start"), BUFFER, start + 1) == 0
            assert fw.call(sym("hold_poll"), BUFFER, held, start + 5999) == (0 if held else 2)
            assert fw.call(sym("hold_poll"), BUFFER, held, start + 6000) == (2 if held else 0)
            assert fw.call(sym("hold_poll"), BUFFER, 0, start + 6001) == 0
    print("Inactivity, link loss and sleep hold deadlines passed")


def check_boot(fw):
    events = []

    def load(out):
        fw.cpu.mem_write(out, bytes([state]))
        events.append("load")
        return 1

    def clear():
        nonlocal state
        events.append("clear")
        if events.count("clear") > failures:
            state = 0

    fw.stub(sym("load_sleep_state"), load, 1)
    fw.stub(sym("clear_sleep_state"), clear, 0)
    fw.stub(sym("delay_ms"), lambda ms: events.append(ms), 1)
    fw.stub(sym("save_sleep_state"), lambda value: events.append(("store", value)), 1)
    fw.stub(sym("enter_standby"), lambda: events.append("standby"), 0)
    for saved, failures, wake in itertools.product(range(6), range(4), range(2)):
        events.clear()
        state = saved
        fw.call(sym("check_boot_reason"), wake)
        expected = [] if wake else ["load"]
        if not wake and saved:
            expected += ["clear", 10, "load"] * min(failures + 1, 3)
        consumed = not wake and failures < 3
        if consumed and saved in (1, 3):
            expected += [("store", 4), "standby"]
        assert events == expected
        for entry, flag in ((sym("take_resume_flag"), 4), (sym("take_quick_flag"), 5)):
            assert fw.call(entry) == (consumed and saved == flag)
            assert fw.call(entry) == 0
    print("Boot flags, clear verification and standby requests passed")


def check_requests(fw):
    events = []
    now = 0xfffffff0
    busy, queued = 1, 1
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("settings_busy"), lambda: busy, 0)
    fw.stub(sym("resume_pending"), lambda: 1, 0)
    fw.stub(sym("send_depth"), lambda priority: queued, 1)
    fw.stub(sym("set_pin_mode"), lambda mode: events.append(("pin", mode)), 1)
    fw.stub(sym("save_sleep_state"), lambda state: events.append(("store", state)), 1)
    fw.stub(sym("begin_sleep"), lambda reason: events.append(("sleep", reason)), 1)
    for address, label in [(sym("clear_output"), "clear"), (sym("request_pulse"), "pulse"),
                           (sym("stop_effects"), "stop"), (sym("board_reset"), "reset")]:
        fw.stub(address, lambda name=label: events.append(name), 0)
    assert fw.call(sym("power_off"), 0x1e, 0, 0, PACKET) == 32
    assert fw.cpu.mem_read(PACKET, 4) == bytes.fromhex("5a a5 1e 01")
    fw.call(sym("process_power_requests"))
    assert not events
    queued = 0
    fw.call(sym("process_power_requests"))
    fw.call(sym("process_power_requests"))
    assert events == [("sleep", 1)]

    fw.call(sym("request_reboot_after"), 600)
    assert fw.call(sym("reboot_pending")) == 1
    now = (now + 599) & 0xffffffff
    fw.call(sym("process_power_requests"))
    assert len(events) == 1
    now += 1
    fw.call(sym("process_power_requests"))
    fw.call(sym("process_power_requests"))
    assert len(events) == 1
    busy = 0
    fw.call(sym("process_power_requests"))
    assert events[1:] == [("store", 2), "clear", "pulse", "stop", "reset"]

    # A new sleep setting restarts the idle timer once and ahead of the rest. A
    # restart that waits for its time holds the power-off back; one that waits
    # for the settings does not.
    fw.stub(sym("reset_inactivity"), lambda: events.append("idle"), 0)
    for delay, waits in ((600, True), (0, False)):
        events.clear()
        busy = 1
        fw.call(sym("request_sleep_update"))
        fw.call(sym("request_reboot_after"), delay)
        fw.call(sym("request_power_off"))
        fw.call(sym("process_power_requests"))
        assert events == ["idle"] + ([] if waits else [("sleep", 1)])
        events.clear()
        fw.call(sym("process_power_requests"))
        assert not events
    # A restart asked for without a delay replaces the one that waits.
    busy = 0
    fw.call(sym("request_reboot_after"), 600)
    fw.call(sym("process_power_requests"))
    assert not events
    fw.call(sym("request_reboot"))
    fw.call(sym("process_power_requests"))
    assert events == [("store", 2), "clear", "pulse", "stop", "reset"]
    # Pairing sets the pins before the restart is due.
    events.clear()
    fw.call(sym("restart_pairing"))
    assert events == [("pin", 2)] and fw.call(sym("reboot_pending")) == 1
    print("Response drain and deferred reset across clock rollover passed")


def check_power_value(fw):
    """power_state() is what the last power_update() decided. DeviceStatus.power
    also takes what the boot code writes there, until the next refresh."""
    link = fw.call(sym("device_status"))
    shown = link + field("DeviceStatus.power")
    fw.stub(sym("ticks"), lambda: 0, 0)
    fw.stub(sym("delay_ms"), lambda ms: None, 1)
    for name in ("clear_output", "request_pulse", "grips_silence", "pwm_stop_grips",
                 "pins_power_down"):
        fw.stub(sym(name), lambda: None, 0)

    def values():
        return fw.call(sym("power_state")), fw.cpu.mem_read(shown, 1)[0]

    fw.call(sym("power_init"))
    assert values() == (0, 0)
    fw.call(sym("status_power"), 1)
    assert values() == (0, 1)
    fw.call(sym("status_refresh"))
    assert values() == (0, 0)
    # Off and charging is standby, on is not.
    for active, power in ((0, 1), (1, 0), (0, 1)):
        fw.call(sym("status_active"), active)
        fw.call(sym("status_charging"), 1)
        fw.call(sym("power_update"), BUFFER)
        assert values() == (power, power)
    # Starting over tells the state machine that the controller is on and
    # leaves the value of the last update.
    fw.call(sym("power_init"))
    assert values() == (1, 0)
    fw.call(sym("status_refresh"))
    assert values() == (1, 1)
    print("Power state and its copy in the device status passed")


def check_mode_switch(fw, ready):
    now = 0xfffffff0
    events = []
    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("start_display"), lambda mode: 123, 1)
    fw.stub(sym("display_ready"), lambda mode, seq: ready and seq == 123 and mode == 0, 2)
    fw.stub(sym("request_mode_switch"), lambda mode: events.append(("mode", mode)), 1)
    fw.stub(sym("mute_output"), lambda flag: events.append(("mute", flag)), 1)
    fw.stub(sym("set_board_power"), lambda on: events.append("on" if on else "off"), 1)
    fw.stub(sym("save_sleep_state"), lambda state: events.append(("store", state)), 1)
    fw.stub(sym("settings_busy"), lambda: 0, 0)
    for address, label in [(sym("clear_output"), "clear"), (sym("request_pulse"), "pulse"),
                           (sym("stop_effects"), "stop"), (sym("board_reset"), "reset")]:
        fw.stub(address, lambda name=label: events.append(name), 0)

    elapsed = 0 if ready else 50
    fw.call(sym("power_init"))
    fw.call(sym("notify_mode_change"), 4)
    fw.call(sym("notify_mode_change"), 5)
    assert fw.call(sym("resume_pending")) == 1
    assert events == [("mode", 4), ("mute", 1)]
    if elapsed:
        now = (now + elapsed - 1) & 0xffffffff
        fw.call(sym("power_update"), BUFFER)
        assert len(events) == 2
        now += 1
    fw.call(sym("power_update"), BUFFER)
    assert events[2:] == ["off", ("store", 2)]
    now += 599
    fw.call(sym("process_power_requests"))
    assert len(events) == 4
    now += 1
    fw.call(sym("process_power_requests"))
    assert events[4:] == [("store", 2), "clear", "pulse", "stop", "reset"]


def check_companion_power(fw):
    link = fw.call(sym("device_status"))
    requests = []
    fw.stub(sym("request_pairing"), lambda radio, state: requests.append((radio, state)), 2)
    for mode, transport, before, after in itertools.product(
            range(6), range(3), (255, 0, 1, 2, 3), range(4)):
        # Every other field holds a value of its own, to show it is left alone.
        raw = bytearray(range(100, 100 + field("DeviceStatus")))
        raw[field("DeviceStatus.mode")] = mode
        raw[field("DeviceStatus.transport")] = transport
        fw.cpu.mem_write(link, bytes(raw))
        fw.call(sym("companion_status"), 0, 0, before)
        requests.clear()

        power = 0xf0 | after
        fw.call(sym("companion_status"), bool(mode), power, after)
        expected = bytearray(raw)
        expected[field("DeviceStatus.active")] = bool(mode)
        expected[field("DeviceStatus.charging")] = bool(after)
        assert fw.cpu.mem_read(link, len(raw)) == expected
        assert fw.call(sym("companion_power")) == after
        assert fw.call(sym("companion_powered")) == (after in (1, 2))
        assert fw.call(sym("companion_mode")) == after

        pairing = []
        if mode in (2, 4):
            if transport == 1 and before in (0, 255) and after == 2:
                pairing.append((0, 1))
            if transport == 0 and before not in (0, 255) and after == 0:
                pairing.append((1, 0))
        if mode in (1, 3):
            if transport == 1 and after == 2:
                pairing.append((0, 1))
            if transport == 0 and before == 2 and after != 2:
                pairing.append((1, 0))
        assert requests == pairing
    print("Companion power flags and 360 pairing transitions passed")


def check_battery(fw):
    sleeps = []
    fw.stub(sym("ticks"), lambda: 0, 0)
    fw.stub(sym("begin_sleep"), sleeps.append, 1)

    def second(level):
        fw.cpu.mem_write(BUFFER + field("Inputs.battery.level"), bytes([level]))
        fw.cpu.mem_write(sym("timebase") + field("Timebase.due[TIMEBASE_SECOND]"), b"\x01")
        fw.call(sym("power_update"), BUFFER)
        assert fw.cpu.mem_read(sym("timebase") + field("Timebase.due[TIMEBASE_SECOND]"), 1) == b"\0"
        return fw.call(sym("battery_state"))

    fw.call(sym("power_init"))
    assert second(3) == 2
    assert second(2) == 3
    assert second(0) == 4
    for count in range(4, -1, -1):
        assert not sleeps
        assert second(0) == 4
    assert sleeps == [2]

    sleeps.clear()
    fw.stub(sym("update_global"), lambda *args: None, 2)
    fw.call(sym("companion_status"), 1, 0xf2, 0)
    assert second(0) == 3
    assert second(3) == 2
    assert not sleeps
    print("Critical battery countdown, external power and recovery passed")


def check_polling(fw):
    now = 0xfffffff0
    frames = []
    events = []
    accepted = 0

    def peek(out):
        if not frames:
            return 0
        fw.cpu.mem_write(out, frames[0])
        return 1

    def pop(out):
        frames.pop(0)
        return 1

    def stats(out):
        fw.cpu.mem_write(out + field("TransportStats.accepted"), accepted.to_bytes(4, "little"))

    fw.stub(sym("ticks"), lambda: now, 0)
    fw.stub(sym("peek_frame"), peek, 1)
    fw.stub(sym("poll_frame"), pop, 1)
    fw.stub(sym("transport_stats"), stats, 1)
    for name, nargs in (("set_pin_mode", 1), ("route_wired", 0), ("set_board_power", 1),
                        ("set_power_mode", 1), ("stop_effects", 0)):
        fw.stub(sym(name), lambda *args: None, nargs)
    fw.stub(sym("set_startup_stage"), lambda stage: events.append(("stage", stage)), 1)
    for address, label in [(sym("clear_output"), "clear"), (sym("request_pulse"), "pulse"),
                           (sym("board_reset"), "reset")]:
        fw.stub(address, lambda name=label: events.append(name), 0)
    frame = bytes.fromhex("5a a5 ee f0 00 00 01 02") + bytes(24)
    frames.extend([frame] * 5)
    fw.call(sym("sequence_begin"), 2)
    assert len(frames) == 1
    accepted += 1
    fw.call(sym("sequence_update"))  # The first pass enters the sequence and polls nothing.
    for _ in range(499):
        fw.call(sym("sequence_update"))
    assert len(frames) == 1
    fw.call(sym("sequence_update"))
    assert not frames and not events
    for delay in [999, 1000]:
        now = (now + delay) & 0xffffffff
        assert fw.call(sym("radio_update_poll")) == 0
        accepted += 1
        frames.append(frame)
        assert fw.call(sym("radio_update_poll")) == (delay == 1000)
    for elapsed in (119999, 120000):
        now = (0xfffffff0 + elapsed) & 0xffffffff
        fw.call(sym("sequence_update"))
        restart = [("stage", 0), "clear", "pulse", "reset"]
        assert events == (restart if elapsed == 120000 else [])
    print("Wake frame draining, idle threshold and polling cadence passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_policy, check_boot, check_requests, check_power_value, check_companion_power,
                  check_battery, check_polling):
        check(Firmware(image))
    for ack in (False, True):
        check_mode_switch(Firmware(image), ack)
    print("Mode change, display acknowledgement and reset deadlines passed")
