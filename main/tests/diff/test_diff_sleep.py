"""Factory and rebuilt Main: seconds until the actual idle sleep request.

Inject the same UART packets that a host sends and invoke the real protocol
and idle ticks. Only board/flash effects and the serial reply sink are stubbed.
A periodic successful lease renewal is not evidence that the player is active.
"""
from harness import Comparison, Fault, Pair, request
from test_command import BUFFER, PACKET


OWNER = b"SDL".ljust(20, b"\0")
ACQUIRE = request(0x1c, b"\1" + OWNER)
RELEASE = request(0x1c, b"\0" + OWNER)
KEEPALIVE = (ACQUIRE, request(1), request(0x10))
SHORT_KEEPALIVE = (ACQUIRE, request(1), request(0x10, length=0))
POLL = (request(1), request(7), request(0x10))
RUMBLE = (request(0x12, b"\x80\0\0\0"),)


def run_case(mode, transport, linked, minutes, packets):
    def case(image, storage):
        def call(name, *args):
            result = image.call(name, *args)
            assert not isinstance(result, Fault), (image.path, name, result)
            return result

        image.set_mode(mode, transport)
        call("set_link" if image.reference else "status_link", linked)
        cfg = call("settings")
        # These are both the documented GlobalConfig on-wire record and
        # Settings's existing two-byte prefix, unchanged from the reference.
        image.write(cfg + 2 + 3, bytes([minutes]))
        image.write(cfg + 2 + 47, b"\1")
        if image.reference:
            call("set_power_level", 2)
        else:
            call("set_battery_state", 2)
            call("status_active", 1)
        call("init_sleep")
        sleeps = []
        replies = []
        image.stub("save_sleep_state", sleeps.append, 1)
        for name in ("stop_effects", "request_reboot"):
            image.stub(name, lambda: None, 0)
        if image.reference:
            image.stub("clear_output", lambda: None, 0)
            image.stub("play_pulse", lambda: None, 0)
        else:
            image.stub("silence_outputs", lambda: None, 0)
            image.stub("rumble_update", lambda inputs: None, 1)
        image.stub("delay_ms", lambda ms: None, 1)
        for name in ("send_model_result", "process_signals", "transfer_tick",
                     "transfer_poll", "stream_poll", "event_poll", "control_notice",
                     "trace_read", "send_notice", "send_mapping_notice", "report_key_events"):
            image.stub(name, lambda: 0, 0)
        image.stub("send_capacity", lambda priority: 4, 1)
        image.stub("send_depth", lambda priority: 1, 1)
        if image.reference:
            def post(priority, address, allow):
                replies.append(image.read(address, 32))
                return 1
            image.stub("post_frame", post, 3)
        else:
            image.stub("send_reply", lambda address: replies.append(image.read(address, 32)), 1)

        def send(frame):
            image.write(PACKET, frame)
            call("receive_frame", PACKET, len(frame))
            n = len(replies)
            call("protocol_update", BUFFER)
            if frame == ACQUIRE:
                assert len(replies) == n + 1 and replies[-1][3:7] == b"\1\0\1\0"

        # First acquisition is an actual state change; both images count it.
        send(ACQUIRE)
        for second in range(1, 151):
            for frame in packets(second):
                send(frame)
            call("inactivity_tick")
            if sleeps:
                assert sleeps == [1], (image.path, sleeps)
                return second
        return -1

    return case


if __name__ == "__main__":
    pair = Pair(now=100000)
    comparison = Comparison("Host inactivity")
    periodic = lambda sequence: lambda second: sequence if second % 30 == 0 else ()
    cases = (
        ("wireless-idle", 1, 1, 1, 1, lambda second: ()),
        ("wireless-keepalive", 1, 1, 1, 1, periodic(KEEPALIVE)),
        ("wireless-short-status", 1, 1, 1, 1, periodic(SHORT_KEEPALIVE)),
        ("wireless-read-polls", 1, 1, 1, 1, periodic(POLL)),
        ("wireless-active-rumble", 1, 1, 1, 1, periodic(RUMBLE)),
        ("wireless-release", 1, 1, 1, 1, lambda second: (RELEASE,) if second == 30 else ()),
        ("wireless-settings-never", 1, 1, 1, 255, periodic(KEEPALIVE)),
        ("wireless-unlinked-idle", 1, 1, 0, 1, lambda second: ()),
        ("bluetooth-keepalive", 2, 1, 1, 1, periodic(KEEPALIVE)),
        ("cable-keepalive", 1, 0, 1, 1, periodic(KEEPALIVE)),
    )
    for name, mode, transport, linked, minutes, packets in cases:
        results = pair.run(run_case(mode, transport, linked, minutes, packets))
        comparison.check("sleep:" + name, *results)
        print(name, "factory/new:", *results)
    comparison.finish()
