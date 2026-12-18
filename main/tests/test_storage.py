"""Check mapping envelopes and delayed writes without a physical flash device."""
from binascii import crc_hqx
import random
import struct
import sys
from pathlib import Path

from test_command import BUFFER, Firmware

CHECK, SEAL = 0x08023140, 0x08023350
ACTIVE, DIRTY, SLOT, SIZE = 0x08023200, 0x08023210, 0x0802321c, 0x08023230
DATA, CAPACITY, INVALIDATE, RESIZE = 0x0802323c, 0x08023244, 0x0802324c, 0x0802325c
SCHEDULE, CANCEL, TICK = 0x08023288, 0x080232f8, 0x08023310
WRITE_BLOB = 0x08023b38


def check_envelope(fw):
    rng = random.Random(7228)
    assert fw.call(CHECK, 0, 16) == 2
    for length in (0, 1, 3, 4, 13, 178, 255, 256, 4092, 4093):
        payload = (b"XMUL" + rng.randbytes(length))[:length]
        record = struct.pack("<HH", length + 4, crc_hqx(payload, 0xffff)) + payload
        fw.cpu.mem_write(BUFFER, bytes(4) + payload + b"!")
        fw.call(SEAL, BUFFER, length, limit=400000)
        assert fw.cpu.mem_read(BUFFER, length + 5) == record + b"!"
        valid = 4 <= length <= 4092
        assert fw.call(CHECK, BUFFER, length + 4, limit=400000) == (0 if valid else 2)
        if valid:
            for index in (0, 2, 4, length + 3):
                bad = bytearray(record)
                bad[index] ^= 1
                fw.cpu.mem_write(BUFFER, bytes(bad))
                assert fw.call(CHECK, BUFFER, len(record), limit=400000) == (2 if index == 0 else 1)
    print("Mapping signature, length and CRC-16 checks passed")


def check_cache(fw):
    writes = []

    def write_blob(key, data, size):
        writes.append((key, bytes(fw.cpu.mem_read(data, size))))
        return 0

    hook = fw.stub(WRITE_BLOB, write_blob, 3)
    assert fw.call(ACTIVE) == 0 and fw.call(RESIZE, 0, 10) == 2
    assert fw.call(CAPACITY) == 4096
    data = fw.call(DATA)
    # Seed an active slot without going through EasyFlash.
    fw.cpu.mem_write(0x2000332c, struct.pack("<h", 2))
    fw.cpu.mem_write(data, b"example")
    assert fw.call(ACTIVE) == 1 and fw.call(SLOT) == 2
    for slot, size in ((1, 7), (2, 0), (2, 4097)):
        assert fw.call(RESIZE, slot, size) == 2
    assert fw.call(RESIZE, 2, 7) == 0 and fw.call(SIZE) == 7
    fw.call(SCHEDULE, 2, 100)
    fw.call(TICK, 99)
    assert fw.call(DIRTY) == 1 and not writes
    fw.call(CANCEL, 1)
    fw.call(TICK, 1)
    assert fw.call(DIRTY) == 0 and writes == [(5, b"example")]
    fw.call(SCHEDULE, 2, 10)
    fw.call(CANCEL, 2)
    fw.call(TICK, 20)
    assert len(writes) == 1
    fw.call(SCHEDULE, 2, 0)
    assert len(writes) == 2
    fw.call(INVALIDATE)
    assert fw.call(ACTIVE) == 0 and fw.call(SLOT) == 0
    fw.cpu.hook_del(hook)
    print("Mapping cache validity, deferred save and cancellation passed")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    firmware = Firmware(Path(sys.argv[1]).read_bytes())
    check_envelope(firmware)
    check_cache(firmware)
