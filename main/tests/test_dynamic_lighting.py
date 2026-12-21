"""Exercise the dynamic-lighting GPA6 records and their standard-lighting coexistence."""
from binascii import crc32
from pathlib import Path
import struct
import sys

from test_command import BUFFER, Firmware, exchange
from elf import field, symbols

LIGHTING = 8
REACTIONS = 9
SAVE_LATER = 1
BUFFER_LEN = 4096


def crc16_ccitt(data):
    crc = 0xffff
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = (crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1
            crc &= 0xffff
    return crc


def digest(fw, kind):
    return exchange(fw, 0xa3, bytes([1, kind]))


def read_block(fw, kind):
    reply = digest(fw, kind)
    op, status, got_kind, slot, total, crc = struct.unpack_from("<4BHI", reply)
    assert op == 1 and status == 0 and got_kind == kind and slot <= 3, reply
    data = bytearray()
    for index in range((total + 15) // 16):
        page = exchange(fw, 0xa3, bytes([0, kind, index, 16]))
        pop, pstatus, pkind, pslot, ptotal, pindex, count = struct.unpack_from("<4BHBB", page)
        assert (pop, pstatus, pkind, pslot, ptotal, pindex) == (0, 0, kind, slot, total, index)
        assert 1 <= count <= 16
        data.extend(page[8:8 + count])
    assert len(data) == total and crc32(data) == crc
    return slot, bytes(data), crc


def upload(fw, kind, blob):
    size = len(blob)
    crc = crc32(blob)
    begin = exchange(fw, 0xa4, bytes([0, kind]) + struct.pack("<HI", size, crc))
    assert begin[:2] == b"\0\0", begin
    for offset in range(0, size, 16):
        chunk = blob[offset:offset + 16]
        command = bytes([1]) + struct.pack("<HB", offset, len(chunk)) + chunk
        reply = exchange(fw, 0xa4, command)
        assert reply[:2] == b"\1\0", (offset, reply)
    return exchange(fw, 0xa4, bytes([2]) + struct.pack("<HI", size, crc))


def export_config(fw, name):
    out = BUFFER + 256
    length = BUFFER + 128
    assert fw.call(fw.symbols[name], out, BUFFER_LEN, length, limit=100000) == 1
    size = struct.unpack("<I", fw.cpu.mem_read(length, 4))[0]
    return bytes(fw.cpu.mem_read(out, size))


def check_dynamic(fw, table):
    fw.call(table["dynamic_lighting_init"], limit=100000)
    assert fw.call(table["dynamic_lighting_enabled"]) == 0
    assert fw.call(table["dynamic_lighting_dirty"]) == 0
    slot, default_blob, _ = read_block(fw, LIGHTING)
    assert slot <= 3 and len(default_blob) == 137
    assert default_blob[:5] == b"LTCF\x02"
    assert struct.unpack_from("<H", default_blob, 5)[0] == 128
    assert export_config(fw, "dynamic_lighting_export") == default_blob

    _, default_reactions, _ = read_block(fw, REACTIONS)
    assert len(default_reactions) == 97 and default_reactions[:5] == b"LTRX\x01"
    assert struct.unpack_from("<H", default_reactions, 5)[0] == 88
    assert export_config(fw, "dynamic_lighting_export_reactions") == default_reactions

    blob = bytearray(default_blob)
    blob[9 + 51] = 42
    blob[7:9] = struct.pack("<H", crc16_ccitt(blob[9:]))
    blob = bytes(blob)

    # A non-canonical size is refused at begin, and abort leaves no transfer.
    begin = exchange(fw, 0xa4, bytes([0, LIGHTING]) + struct.pack("<HI", 136, crc32(blob[:136])))
    assert begin[0] == 0 and begin[1] != 0, begin
    assert exchange(fw, 0xa4, bytes([3]))[:2] == b"\3\0"

    bad = bytearray(blob)
    bad[9 + 51] ^= 1
    commit = upload(fw, LIGHTING, bytes(bad))
    assert commit[0] == 2 and commit[1] != 0, commit
    assert fw.call(table["dynamic_lighting_enabled"]) == 0
    assert fw.call(table["dynamic_lighting_dirty"]) == 0

    commit = upload(fw, LIGHTING, blob)
    assert commit[:2] == b"\2\0", commit
    assert fw.call(table["dynamic_lighting_enabled"]) == 1
    assert fw.call(table["dynamic_lighting_dirty"]) == 1
    assert export_config(fw, "dynamic_lighting_export") == blob
    _, readback, _ = read_block(fw, LIGHTING)
    assert readback == blob

    # Standard lighting writes take over again and mark only the active
    # marker pending.
    fw.stub(table["set_lighting"], lambda *args: None, 3)
    fw.stub(table["post_link_ready"], lambda: None, 0)
    fw.stub(table["write_queue_schedule"], lambda *args: None, 4)
    fw.cpu.mem_write(BUFFER + 512, b"L" * 16)
    assert fw.call(table["set_snapshot"], 4, BUFFER + 512, 16, SAVE_LATER, limit=100000) == 1
    assert fw.call(table["dynamic_lighting_enabled"]) == 0
    assert fw.call(table["dynamic_lighting_dirty"]) == 1

    # A7 flushes pending dynamic state through the named EasyFlash helpers.
    stored = {}

    def read_blob(name_ptr, out, size):
        name = bytes(fw.cpu.mem_read(name_ptr, 24)).split(b"\0", 1)[0].decode()
        if name not in stored:
            return 1
        value = stored[name]
        if len(value) != size:
            return 2
        fw.cpu.mem_write(out, value)
        return 0

    def write_blob(name_ptr, data, size):
        name = bytes(fw.cpu.mem_read(name_ptr, 24)).split(b"\0", 1)[0].decode()
        stored[name] = bytes(fw.cpu.mem_read(data, size))
        return 1

    fw.stub(table["storage_ready"], lambda: 1, 0)
    fw.stub(table["read_named_blob"], read_blob, 3)
    fw.stub(table["write_named"], write_blob, 3)
    fw.stub(table["trace_log"], lambda *args: None, 0)
    fw.stub(table["write_queue_flush"], lambda: None, 0)
    fw.stub(table["cache_dirty"], lambda: 0, 0)
    fw.stub(table["cache_tick"], lambda *args: None, 1)
    fw.stub(table["write_queue_tick"], lambda *args: None, 0)
    fw.stub(table["change_queue_take"], lambda *args: 0, 1)
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    fw.call(table["settings_update"], 0, limit=200000)
    assert stored.get("f5.dyn_lit") == blob
    assert stored.get("f5.dyn_on") == b"\0"
    assert "f5.dyn_rx" not in stored

    fw.call(table["dynamic_lighting_init"], limit=100000)
    assert fw.call(table["dynamic_lighting_load"], limit=100000) == 1
    assert fw.call(table["dynamic_lighting_enabled"]) == 0
    assert fw.call(table["dynamic_lighting_dirty"]) == 0
    assert export_config(fw, "dynamic_lighting_export") == blob

    assert upload(fw, LIGHTING, blob)[:2] == b"\2\0"
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    fw.call(table["settings_update"], 0, limit=200000)
    assert stored.get("f5.dyn_on") == b"\1"
    fw.call(table["dynamic_lighting_init"], limit=100000)
    assert fw.call(table["dynamic_lighting_load"], limit=100000) == 1
    assert fw.call(table["dynamic_lighting_enabled"]) == 1

    # Button reactions use their own fixed 97-byte LTRX v1 record.
    reactions = bytearray(default_reactions)
    reactions[9] = 1  # SWITCH
    reactions[10:14] = struct.pack("<I", 1)
    reactions[14:17] = bytes((10, 20, 30))
    reactions[17] = 75
    reactions[18:20] = struct.pack("<H", 400)
    reactions[7:9] = struct.pack("<H", crc16_ccitt(reactions[9:]))
    reactions = bytes(reactions)
    begin = exchange(fw, 0xa4,
                     bytes([0, REACTIONS]) + struct.pack("<HI", 96, crc32(reactions[:96])))
    assert begin[0] == 0 and begin[1] != 0, begin
    bad = bytearray(reactions)
    bad[9] = 99
    commit = upload(fw, REACTIONS, bytes(bad))
    assert commit[0] == 2 and commit[1] != 0, commit
    commit = upload(fw, REACTIONS, reactions)
    assert commit[:2] == b"\2\0", commit
    assert fw.call(table["dynamic_lighting_enabled"]) == 1
    assert fw.call(table["dynamic_lighting_dirty"]) == 1
    assert export_config(fw, "dynamic_lighting_export_reactions") == reactions
    _, reaction_readback, _ = read_block(fw, REACTIONS)
    assert reaction_readback == reactions
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    fw.call(table["settings_update"], 0, limit=200000)
    assert stored.get("f5.dyn_rx") == reactions
    fw.call(table["dynamic_lighting_init"], limit=100000)
    assert fw.call(table["dynamic_lighting_load"], limit=100000) == 1
    assert export_config(fw, "dynamic_lighting_export_reactions") == reactions
    _, animation, _ = read_block(fw, 10)
    assert len(animation) == 329 and animation[:5] == b"LANT\x01"
    assert read_block(fw, 11)[1] == b"LSTA\x01\x01\0\x02"
    body = bytearray(animation[9:])
    body[4] = 9
    body[20:] = bytes(i % 256 for i in range(300))
    record = animation[:7] + struct.pack("<H", crc16_ccitt(body)) + body
    assert upload(fw, 10, record)[:2] == b"\2\0"
    assert read_block(fw, 11)[1][5:8] == bytes([2, 1, 2])
    assert read_block(fw, 10)[1] == record
    assert upload(fw, 10, record[:-1] + b"\0")[1] != 0
    assert read_block(fw, 10)[1] == record
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    fw.call(table["settings_update"], 0, limit=300000)
    assert stored["f5.dyn_anim"] == record and stored["f5.dyn_on"] == b"\2"
    fw.call(table["dynamic_lighting_init"], limit=100000)
    assert fw.call(table["dynamic_lighting_load"], limit=300000) == 1
    assert read_block(fw, 11)[1][5:8] == bytes([2, 0, 2])
    assert read_block(fw, 10)[1] == record
    assert upload(fw, LIGHTING, blob)[:2] == b"\2\0"
    assert read_block(fw, 11)[1][5] == 1
    print("LANT upload, CRC rejection, persistence and owner readback passed")
    print("Dynamic lighting A3/A4/A7 records, default-off state and standard write takeover passed")


def check_no_standard_animation(fw, table):
    animations = []
    fw.stub(table["send_animation"],
            lambda data, size: animations.append(bytes(fw.cpu.mem_read(data, size))), 2)
    fw.stub(table["send_indication"], lambda *args: None, 1)
    modes = []
    fw.stub(table["set_display"], lambda mode: modes.append(mode), 1)
    status = fw.call(table["device_status"])
    record = bytearray(field("DeviceStatus"))
    record[field("DeviceStatus.link")] = 1
    record[field("DeviceStatus.mode")] = 1
    record[field("DeviceStatus.transport")] = 0
    fw.cpu.mem_write(status, bytes(record))
    fw.call(table["indication_init"])
    fw.call(table["dynamic_lighting_init"], limit=100000)
    fw.call(table["dynamic_lighting_enable"], 1, limit=100000)
    fw.call(table["indication_update"], 0, limit=100000)
    fw.call(table["indication_update"], 0, limit=100000)
    assert not animations
    fw.call(table["post_link_ready"])
    fw.call(table["indication_update"], 0, limit=100000)
    assert not animations
    assert modes and modes[-1] == 4  # DISPLAY_DOCK selects the RGB plane.
    print("Dynamic lighting suppresses standard Animation uploads while enabled")


def check_stock(fw):
    for kind, size in ((LIGHTING, 137), (REACTIONS, 97)):
        reply = digest(fw, kind)
        op, status, got_kind, slot, total, crc = struct.unpack_from("<4BHI", reply)
        assert (op, got_kind, total, crc) == (1, kind, 0, 0)
        assert status == 4, reply
        begin = exchange(fw, 0xa4,
                         bytes([0, kind]) + struct.pack("<HI", size, crc32(bytes(size))))
        assert begin[0] == 0 and begin[1] != 0, begin
        fw.cpu.mem_write(BUFFER + 512, bytes(size))
        from elf import sym
        assert fw.call(sym("set_snapshot"), kind, BUFFER + 512, size, SAVE_LATER,
                       limit=100000) == 0
    print("Dynamic lighting records are rejected normally without DYNAMIC_LIGHTING")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    elf = Path(sys.argv[1]).read_bytes()
    fw = Firmware(elf)
    table = symbols(elf)
    fw.symbols = table
    fw.stub(table["trace_log"], lambda *args: None, 0)
    if "dynamic_lighting_export" in table:
        check_dynamic(fw, table)
        separate = Firmware(elf)
        separate.symbols = table
        check_no_standard_animation(separate, table)
    else:
        check_stock(fw)
