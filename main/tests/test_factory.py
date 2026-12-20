"""Run remote-control and factory requests without driving the motors or writing flash."""
from pathlib import Path
import struct
import sys

from test_command import BUFFER, PACKET, Firmware
from elf import field, sym


def request(fw, handler, cmd, payload):
    fw.cpu.mem_write(BUFFER, payload)
    fw.cpu.mem_write(PACKET, b"!" * 33)
    size = fw.call(handler, cmd, BUFFER, len(payload), PACKET)
    reply = fw.cpu.mem_read(PACKET, 33)
    if size == 0:
        assert reply == b"!" * 33
        return None
    assert size == 32 and reply[-1:] == b"!"
    assert reply[:3] == bytes([0x5a, 0xa5, cmd])
    assert sum(reply[2:31]) & 255 == reply[31]
    return reply[3:31]


def check_control(fw):
    def control(op, name):
        response = request(fw, sym("set_control"), 0x1c, bytes([op]) + name)
        assert response[:2] == b"\x01\x00"
        return response[2]

    config = fw.call(sym("settings"))
    assert request(fw, sym("set_control"), 0x1c, b"")[:3] == b"\0\0\2"
    assert control(1, b"A") == 0
    fw.cpu.mem_write(config + field("Settings.global.third_party"), b"\1")
    assert request(fw, sym("set_dinput"), 0x11, b"\1") is None
    assert not fw.call(sym("dinput_due"))
    request(fw, sym("set_dinput"), 0x11, b"\0\1")
    assert [fw.call(sym("dinput_due")) for _ in range(21)] == ([1] + [0] * 9) * 2 + [1]
    assert control(1, b"APP") == 1
    assert control(0, b"AP") == 0
    assert control(1, b"OTHER") == 0
    assert control(1, b"APP") == 1
    assert fw.call(sym("third_party_active")) == 1
    assert all(fw.call(sym("dinput_due")) for _ in range(20))
    assert fw.call(sym("control_notice"), PACKET) == 1
    assert fw.cpu.mem_read(PACKET + 5, 5) == bytes([1, 0, 0, 0, 1])
    assert fw.call(sym("control_notice"), PACKET) == 0
    assert control(0, b"APP") == 1
    assert control(1, b"") == 1
    assert control(0, b"UNKNOWN") == 1
    assert control(1, b"z" * 22 + b"A") == 1
    assert control(0, b"z" * 22 + b"B") == 1
    assert control(1, b"A") == 1
    # A claim lapses 60000 ticks after it was last made.
    tick = sym("control_tick")
    for _ in range(30000):
        fw.call(tick)
    assert control(1, b"A") == 1
    for _ in range(59999):
        fw.call(tick)
    assert fw.call(sym("third_party_active")) == 1
    assert fw.call(sym("control_notice"), PACKET) == 1
    fw.call(tick)
    assert fw.call(sym("third_party_active")) == 0
    assert fw.call(sym("control_notice"), PACKET) == 1
    assert fw.cpu.mem_read(PACKET + 5, 5) == bytes([0, 0, 0, 0, 1])
    assert control(1, b"OTHER") == 1
    print("Control owner matching, renewal, timeout and DirectInput cadence passed")


def check_factory(fw):
    calls = []

    def command(*data):
        return request(fw, sym("factory_command"), 0xfa, bytes(data))

    def mouse(held, x, y, valid=1):
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.buttons.bytes[3]"), bytes([held]))
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.gyro"), struct.pack("<hh", x, y))
        fw.cpu.mem_write(BUFFER + field("Inputs.controls.imu_valid"), bytes([valid]))
        fw.call(sym("factory_update"), 1, BUFFER)
        active = fw.call(sym("factory_mouse_read"), PACKET, PACKET + 2, PACKET + 4)
        assert fw.call(sym("factory_mouse_active")) == active
        return struct.unpack("<Bxhh", fw.cpu.mem_read(PACKET, 6))

    fw.stub(sym("motor_test_active"), lambda: 1, 0)
    fw.stub(sym("motor_test_update"), lambda: None, 0)
    fw.stub(sym("motor_test_drive"), lambda *args: calls.append(args), 4)
    fw.stub(sym("startup_stage"), lambda: 2, 0)
    assert command(3, 5)[2] == 1
    assert command(4)[2] == 2
    assert command(8)[2] == 3
    assert command(4, 7)[2:4] == bytes([4, 7])
    assert fw.call(sym("factory_raw_axes")) == 0
    assert command(7, 1, 2, 3, 4) is None
    assert mouse(1, 32767, -32768) == (1, 409, 409)
    assert calls == [(1, 2, 3, 4)]
    assert fw.call(sym("factory_raw_axes")) == 1
    assert mouse(1, -159, 79) == (1, -1, 0)
    assert mouse(0, 200, 200, 0) == (1, 0, 0)
    assert mouse(1, 320, -160) == (0, 0, 0)
    assert calls == [(1, 2, 3, 4)]
    print("Factory request validation, independent motor queue and gyro mouse passed")


def check_requests(fw):
    calls = []
    stage = 0

    def expect(payload, reply, *made):
        response = request(fw, sym("factory_command"), 0xfa, bytes(payload))
        if reply is None:
            assert response is None
        elif isinstance(reply, int):
            assert response[:3] == bytes([0, 0, reply])
        else:
            assert response[:4] == bytes([1, 0]) + bytes(reply)
        assert calls == list(made)
        calls.clear()

    for name, nargs in (("set_startup_stage", 1), ("factory_set_raw_axes", 1),
                        ("request_calibration_cancel", 0), ("factory_mouse_reset", 0),
                        ("factory_queue_command", 2), ("factory_queue_motors", 4)):
        fw.stub(sym(name), lambda *args, name=name: calls.append((name,) + args), nargs)
    fw.stub(sym("trace_log"), lambda: None, 0)
    fw.stub(sym("startup_stage"), lambda: stage, 0)

    expect([], 2)
    expect([0, 9], [0, 0], ("set_startup_stage", 2))
    expect([1], [1, 0], ("factory_set_raw_axes", 0), ("request_calibration_cancel",),
           ("factory_mouse_reset",), ("set_startup_stage", 0))
    expect([2], 2)
    for value in (0, 3):
        expect([2, value], 1)
    expect([2, 1], 5)
    stage = 2
    expect([2, 1], [2, 1], ("factory_queue_command", 2, 1))
    expect([2, 2], None, ("factory_queue_command", 2, 2))
    for op in (3, 4):
        expect([op], 2)
        expect([op, 4, 9], [op, 4], ("factory_queue_command", op, 4))
    expect([3, 5], 1)
    expect([4, 5], [4, 5], ("factory_queue_command", 4, 5))
    expect([5, 9], [5, 0], ("factory_queue_command", 5, 0))
    for payload in ([6], [6, 1, 2]):
        expect(payload, 2)
    stage = 0
    expect([6, 1], 5)
    expect([7, 1, 2, 3], 2)
    expect([7, 1, 2, 3, 4, 5], None, ("factory_queue_motors", 1, 2, 3, 4))
    for op in (8, 0xff):
        expect([op], 3)
    print("Factory operations, their lengths, values and the stage they need passed")


def check_model(fw):
    sent = []
    capacity = 0

    def post(frame):
        sent.append(bytes(fw.cpu.mem_read(frame, 32)))

    fw.stub(sym("startup_stage"), lambda: 2, 0)
    fw.stub(sym("send_capacity"), lambda priority: capacity, 1)
    fw.stub(sym("send_reply"), post, 1)
    change = fw.call(sym("model_change"))
    for cmd, handler, value in ((0xfe, sym("change_model"), b"\x90"), (0xfa, sym("factory_command"), b"\x06\x91")):
        assert request(fw, handler, cmd, value) is None
        assert fw.cpu.mem_read(change, 2) == b"\x01" + value[-1:]
        assert request(fw, handler, cmd, value)[2] == 5
        assert request(fw, sym("factory_command"), 0xfa, b"\x01")[2] == 5
        fw.call(sym("send_model_result"))
        assert not sent
        fw.cpu.mem_write(change, b"\x03" + value[-1:] * 2)
        fw.call(sym("send_model_result"))
        assert not sent
        capacity = 1
        fw.call(sym("send_model_result"))
        fw.call(sym("send_model_result"))
        assert len(sent) == 1
        assert sent.pop()[2:5+len(value)] == bytes([cmd, 1, 0]) + value
        capacity = 0
    print("Model update contention, reply routing and deferred acknowledgement passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    image = Path(sys.argv[1]).read_bytes()
    for check in (check_control, check_factory, check_requests, check_model):
        check(Firmware(image))
