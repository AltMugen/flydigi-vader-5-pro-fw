"""SS5 GPA6 transaction shapes and real Main record storage, without hardware."""
from binascii import crc_hqx, crc32
from hashlib import sha256
import struct

import pytest
from elf import sym, symbols
from test_command import BUFFER, PACKET, exchange
from test_dynamic_lighting import read_block, upload, crc16_ccitt
from test_lighting import preset, stored

LIGHTING, MAPPING, HCFG = 4, 5, 12
ORIGINAL = stored(preset(bytes([4, 25, 51, 0])))
OTHER = stored(preset(bytes([1, 10, 20, 30, 80, 0])))
UPDATED = stored(preset(bytes([4, 30, 42, 1])))


def tick(fw):
    fw.call(sym("device_update"), 0, limit=1000000)


def post_slot(fw, n):
    request = bytes([0x5a, 0xa5, 0xa2, 3, n]).ljust(31, b"\0")
    request += bytes([sum(request[2:]) & 255])
    fw.cpu.mem_write(BUFFER, request)
    fw.cpu.mem_write(PACKET, b"!" * 33)
    assert fw.call(sym("dispatch_command"), BUFFER, PACKET, limit=500000) == 0
    assert fw.cpu.mem_read(PACKET, 33) == b"!" * 33


def slot_result(fw):
    replies = []
    hook = fw.stub(sym("send_reply"), lambda out: replies.append(bytes(fw.cpu.mem_read(out, 32))), 1)
    try:
        fw.call(sym("send_profile_select_result"), limit=500000)
    finally:
        fw.cpu.hook_del(hook)
    assert len(replies) == 1 and replies[0][:3] == b"\x5a\xa5\xa2"
    assert replies[0][31] == sum(replies[0][2:31]) & 255
    return replies[0][3:31]


def slot(fw, n):
    post_slot(fw,n)
    tick(fw)
    assert slot_result(fw)[:3] == bytes([1, 0, n])
    assert exchange(fw, 0xa1)[:3] == bytes([1, 0, n])


def save(fw):
    assert exchange(fw, 0xa7, b"\1\0")[:3] == b"\1\0\0"
    tick(fw)


def config(policy):
    return b"HCFG\x01" + bytes([policy, 0, 0])


def metadata(data):
    return struct.pack("<HI", len(data), crc32(data))


def begin(fw, kind, data):
    assert exchange(fw, 0xa4, bytes([0, kind]) + metadata(data))[:2] == b"\0\0"
    for offset in range(0, len(data), 16):
        part = data[offset:offset+16]
        assert exchange(fw, 0xa4, struct.pack("<BHB", 1, offset, len(part)) + part)[:2] == b"\1\0"


def commit(fw, data):
    return exchange(fw, 0xa4, b"\2" + metadata(data))


@pytest.fixture
def flash(fw, elf):
    records = {b"dev_lit_0": ORIGINAL, b"dev_lit_1": OTHER}
    cpu = fw.cpu

    def name(ptr):
        return bytes(cpu.mem_read(ptr, 48)).split(b"\0", 1)[0]

    def get(key, out, capacity, actual):
        data = records.get(name(key), b"")
        if actual:
            cpu.mem_write(actual, struct.pack("<I", len(data)))
        if out and data:
            cpu.mem_write(out, data[:capacity])
        return min(capacity, len(data))

    def put(key, data, size):
        records[name(key)] = bytes(cpu.mem_read(data, size))
        return 0

    def delete(key):
        records.pop(name(key), None)
        return 0

    fw.stub(sym("easyflash_init"), lambda: 0, 0)
    fw.stub(sym("ef_get_env_blob"), get, 4)
    fw.stub(sym("ef_set_env_blob"), put, 3)
    fw.stub(sym("ef_del_env"), delete, 1)
    fw.stub(sym("triggers_silence"), lambda: None, 0)
    fw.stub(sym("read_mode_switch"), lambda: 0, 0)
    fw.stub(sym("reset_reason"), lambda: 0, 0)
    fw.stub(sym("read_uid"), lambda uid: cpu.mem_write(uid, bytes(12)), 1)
    fw.call(sym("storage_init"), limit=500000)
    fw.call(sym("device_init"))
    fw.call(sym("load_settings"), limit=500000)
    if "dynamic_lighting_init" in symbols(elf):
        fw.call(sym("dynamic_lighting_init"), limit=600000)
    tick(fw)
    return records


def alter_mapping(data):
    # SS5 XMUL hold threshold (16-bit), with actual storage envelope CRC.
    edited = bytearray(data)
    assert edited[4:8] == b"XMUL"
    struct.pack_into("<H", edited, 16, 320)
    struct.pack_into("<H", edited, 2, crc_hqx(edited[4:], 0xffff))
    return bytes(edited)


def begin_delta(fw, source, target):
    request = bytes([16, MAPPING]) + metadata(source) + metadata(target) + struct.pack("<H", 2)
    assert exchange(fw, 0xa4, request)[:2] == b"\x10\0"
    for offset in (2, 16):
        assert exchange(fw, 0xa4, struct.pack("<BHHB", 17, offset, 2, 2) + target[offset:offset+2])[:2] == b"\x11\0"


def test_single_client_stock_and_private(fw, flash, elf):
    if "dynamic_lighting_init" not in symbols(elf):
        pytest.skip("private RGB records are enabled only in the user flavor")
    assert upload(fw, HCFG, config(3))[:2] == b"\2\0"
    slot(fw, 1)
    assert upload(fw, HCFG, config(1))[:2] == b"\2\0"
    slot(fw, 0)
    raw = bytearray(read_block(fw, 8)[1])
    raw[60] = 42
    raw[7:9] = struct.pack("<H", crc16_ccitt(raw[9:]))
    assert upload(fw, 8, bytes(raw))[:2] == b"\2\0"
    reactions = read_block(fw, 9)[1]
    anim = read_block(fw, 10)[1]
    save(fw)
    assert fw.call(sym("dynamic_lighting_enabled")) == 1
    private = {k:v for k,v in flash.items() if k.startswith(b"f5.hcfg.")}
    # Stock A0 options, 0x53 HAPT and A4 full/delta mapping.
    assert exchange(fw, 0xa0, b"\x20\x0a")[2] == 0
    assert read_block(fw, 1)[1][5] == 10
    assert exchange(fw, 0xa0, b"\x21\xf4\x01")[2] == 0
    assert read_block(fw, 1)[1][43:45] == b"\xf4\x01"
    prior_haptics = read_block(fw, 6)[1][:32]
    assert exchange(fw, 0x53, bytes([0, 0, 2, 0, 64, 6]))[2] == 0
    current_haptics = read_block(fw, 6)[1][:32]
    assert current_haptics != prior_haptics
    assert current_haptics[1:5] == bytes([2, 0, 64, 6])
    source = read_block(fw, MAPPING)[1]
    target = alter_mapping(source)
    assert target != source
    begin_delta(fw, source, target)
    assert commit(fw, target)[:2] == b"\2\0"
    assert read_block(fw, MAPPING)[1] == target
    assert upload(fw, MAPPING, source)[:2] == b"\2\0"
    assert read_block(fw, MAPPING)[1] == source
    save(fw)
    assert fw.call(sym("dynamic_lighting_enabled")) == 1
    assert upload(fw, LIGHTING, UPDATED)[:2] == b"\2\0"
    save(fw)
    assert flash[b"dev_aud_0"] == current_haptics
    assert flash[b"dev_lit_0"] == UPDATED
    assert fw.call(sym("dynamic_lighting_enabled")) == 0
    # Standard lighting owns output, not private records; slot policy stays independent.
    for n, policy in [(1, 1), (0, 3)]:
        slot(fw, n)
        assert read_block(fw, HCFG)[1] == config(policy)
        assert read_block(fw, 8)[1] == raw
        assert read_block(fw, 9)[1] == reactions
        assert read_block(fw, 10)[1] == anim
    assert {k:v for k,v in flash.items() if k.startswith(b"f5.hcfg.")} == private
    bank = max((v for k,v in flash.items() if k in (b"f5.rgb_a", b"f5.rgb_b")), key=lambda b: int.from_bytes(b[4:8], "little"))
    assert len(bank) == 576 and bank[:4] == b"RGB1" and bank[8] == 0
    assert bank[9:146] == raw and bank[146:243] == reactions and bank[243:572] == anim
    print("RGB1 persisted bank SHA256:", sha256(bank).hexdigest())
    fw.call(sym("dynamic_lighting_init"), limit=600000)
    assert fw.call(sym("dynamic_lighting_load"), limit=600000) == 1
    assert read_block(fw, 8)[1] == raw
    assert exchange(fw, 0xaf, b"\x80")[2] == 0
    tick(fw)
    assert {k:v for k,v in flash.items() if k.startswith(b"f5.hcfg.")} == private
    assert read_block(fw, 8)[1] == raw
    # Explicit reset of slot 1 clears only its policy, not slot 0 or private colors.
    assert exchange(fw, 0xaf, b"\1")[2] == 0
    tick(fw)
    assert flash[b"f5.hcfg.0"] == private[b"f5.hcfg.0"]
    slot(fw, 1)
    assert read_block(fw, HCFG)[1] == config(0)
    assert read_block(fw, 8)[1] == raw


def test_stale_a3(fw, flash):
    assert exchange(fw, 0xa3, bytes([0, LIGHTING, 0, 16]))[1] == 0
    slot(fw, 1)
    stale = exchange(fw, 0xa3, bytes([0, LIGHTING, 1, 16]))
    assert stale[1] != 0 and stale[7] == 0, stale.hex()
    assert exchange(fw, 0xa3, bytes([0, LIGHTING, 1, 16]))[1] != 0
    assert read_block(fw, LIGHTING)[1] == OTHER


@pytest.mark.parametrize("kind,return_to_original", [(LIGHTING, False), (LIGHTING, True), (MAPPING, False)])
def test_stale_a4(fw, flash, kind, return_to_original):
    if kind == LIGHTING:
        target = UPDATED
        begin(fw, kind, target)
    else:
        source = read_block(fw, MAPPING)[1]
        target = alter_mapping(source)
        begin_delta(fw, source, target)
    slot(fw, 1)
    if return_to_original:
        slot(fw, 0)
    result = commit(fw, target)
    save(fw)
    assert result[1] != 0 and result[4:10] != metadata(target), (result.hex(), flash.get(b"dev_lit_1"))
    assert flash[b"dev_lit_0"] == ORIGINAL and flash[b"dev_lit_1"] == OTHER
    if kind == MAPPING:
        assert read_block(fw, kind)[1] != target
    assert upload(fw, kind, target)[:2] == b"\2\0"
