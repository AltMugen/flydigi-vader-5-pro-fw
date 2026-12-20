"""A few host commands and the factory defaults through both images.

These are known to agree. They show that the harness loads both images,
finds the same functions in each and compares what crosses the wire.
"""
from harness import BUFFER, PACKET, Comparison, Pair, exchange, generator, payloads, request

# Queries that change nothing. Their answers come from RAM as the ELF loads
# it, or as device_init() leaves it, so both images start from the same state.
QUERIES = {
    0x01: "device information",
    0x04: "serial number",
    0x07: "protocol versions",
    0x0f: "product",
    0x10: "who drives the outputs",
}

MODEL_KEY = "f5.device_id_for_ip"


def send(frame):
    return lambda image, storage: exchange(image, frame)


def answered(outcomes):
    """Both images replied: the harness has found the handlers in each."""
    return all(outcome[0] == 32 for outcome in outcomes)


def check_framing(pair, comparison):
    """Requests with every length byte, intact and with the sync, the
    command or the checksum broken, through dispatch_command."""
    for length in range(256):
        frame = request(0x07, bytes(range(27)), length=length)
        for broken in (None, 0, 1, 2, 31):
            packet = bytearray(frame)
            if broken is not None:
                packet[broken] ^= 1
            comparison.check(f"dispatch:{packet.hex()}", *pair.run(send(bytes(packet))))


def check_replies(pair, comparison):
    """build_reply with every size, statuses at the edges and a payload
    longer than a frame holds."""
    def build(status, size):
        def case(image, storage):
            image.write(BUFFER, bytes(range(1, 256)))
            image.write(PACKET, b"\xff" * 33)
            image.call("build_reply", 0xa1, status, BUFFER, size, PACKET)
            return image.read(PACKET, 33)
        return case

    for size in range(256):
        for status in (0, 1, 2, 0xfe, 0xff):
            comparison.check(f"build_reply:{status:02x}:{size}", *pair.run(build(status, size)))


def check_queries(pair, comparison):
    """dispatch_command with the read-only queries and any payload."""
    for command in QUERIES:
        for data in payloads(f"query {command:02x}", 27):
            frame = request(command, data)
            comparison.check(f"dispatch:{frame.hex()}", *pair.run(send(frame)))
        for length in (0, 1, 30, 31, 255):
            frame = request(command, b"", length=length)
            comparison.check(f"dispatch:{frame.hex()}", *pair.run(send(frame)))
        frame = request(command, checksum=0)
        comparison.check(f"dispatch:{frame.hex()}", *pair.run(send(frame)))
        assert answered(pair.run(send(request(command)))), f"no reply to {command:02x}"


def check_device(pair, comparison):
    """The identity queries after device_init() has read the model from
    flash and the chip's unique ID."""
    uid = bytearray(12)
    pair.stub("read_uid", lambda image, out: image.write(out, uid), 1)
    pair.stub("reset_reason", lambda image: 0, 0)

    def identify(frame):
        def case(image, storage):
            image.call("device_init")
            return exchange(image, frame), storage.log
        return case

    rng = generator("device")
    models = [None, b"", b"\0", b"\x82", b"\x90", b"\x91", b"\xff", b"\x82\x01"]
    models += [bytes([rng.randrange(256)]) for _ in range(8)]
    for model in models:
        records = {} if model is None else {MODEL_KEY: model}
        uid[:] = rng.randbytes(12)
        for command in QUERIES:
            frame = request(command)
            label = f"device:{'none' if model is None else model.hex()}:{uid.hex()}:{frame.hex()}"
            outcomes = pair.run(identify(frame), records)
            assert answered([exchanged for exchanged, _ in outcomes]), label
            comparison.check(label, *outcomes)


def check_defaults(pair, comparison):
    """The records a factory reset writes, as each image builds them."""
    def fetch(name, *args):
        def case(image, storage):
            image.write(BUFFER, b"\xff\xff")
            address = image.call(name, *args, BUFFER)
            size = int.from_bytes(image.read(BUFFER, 2), "little")
            return size, image.read(address, size) if isinstance(address, int) else address
        return case

    for name in ("default_mapping", "default_global", "default_mode", "default_slot",
                 "default_audio"):
        outcomes = pair.run(fetch(name))
        assert all(size for size, _ in outcomes), name
        comparison.check(name, *outcomes)
    for model in range(256):
        comparison.check(f"default_lighting:{model:02x}", *pair.run(fetch("default_lighting", model)))


if __name__ == "__main__":
    pair = Pair()
    comparison = Comparison("Smoke")
    check_framing(pair, comparison)
    check_replies(pair, comparison)
    check_queries(pair, comparison)
    check_device(pair, comparison)
    check_defaults(pair, comparison)
    comparison.finish()
