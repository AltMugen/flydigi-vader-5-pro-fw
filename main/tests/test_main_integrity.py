"""Use PYTHONPATH=<fork>/main/tests, F5_MAIN_ELF=<dir>/main.elf with layout.txt."""
import struct
import pytest
from elf import field, sym, image_path
from test_command import Firmware, BUFFER, exchange
from test_sleep_host import setup_idle, protocol, frame, tick, ACQUIRE
import test_stock_app_compat as stock
from test_dynamic_lighting import read_block

@pytest.fixture
def fw():
    return Firmware(image_path().read_bytes())

@pytest.fixture
def store(fw):
    return stock.flash.__wrapped__(fw, image_path().read_bytes())

@pytest.mark.parametrize('which', ['neutral','button','stick','trigger','cycling_trigger','claimed_trigger','charging_trigger'])
def test_ss5_idle(fw, which):
    sleeps = setup_idle(fw)
    send, replies, _ = protocol(fw)
    if which == 'charging_trigger':
        fw.call(sym('companion_status'),1,1,0)  # powered, active, no USB host
        assert fw.call(sym('companion_powered'))
    if which == 'claimed_trigger':
        send(ACQUIRE)
    fw.cpu.mem_write(BUFFER, bytes(field('Inputs')))
    def set_input(name, data):
        fw.cpu.mem_write(BUFFER + field('Inputs.controls.'+name), data)
    set_input('buttons_valid', b'\1')
    set_input('axes_valid', b'\1')
    if which == 'button':
        set_input('buttons', struct.pack('<I', 16))
    if which == 'stick':
        set_input('sticks', struct.pack('<h', 16384))
    if 'trigger' in which:
        set_input('lt', b'\x80')
        set_input('lt_analog', b'\1')
    fw.call(sym('activity_init'))
    for second in range(1, 62):
        if second % 30 == 0:
            send(frame(0x10))
            assert replies[-1][5] == int(which == 'claimed_trigger')
        if which == 'cycling_trigger':
            set_input('lt', bytes([32 if second % 2 else 160]))
        changed = fw.call(sym('activity_detect'), BUFFER + field('Inputs.controls'))
        fw.cpu.mem_write(BUFFER + field('Inputs.changed'), bytes([changed]))
        fw.call(sym('activity_update'), BUFFER)
        tick(fw)
    assert sleeps == ([1] if which == 'neutral' else []), (which, sleeps)

@pytest.mark.parametrize('kind', [4,5,12,13])
def test_replay_after_reject(fw, store, kind):
    old = bytes(read_block(fw, kind)[1])
    target = {4:stock.UPDATED, 12:stock.config(3), 13:b'DBCF\1\0\0\0'}.get(kind)
    if kind == 5:
        target = stock.alter_mapping(old)
        stock.begin_delta(fw, old, target)
    else:
        stock.begin(fw, kind, target)
    stock.slot(fw, 1)
    denied = stock.commit(fw, target)
    assert denied[1] and denied[4:10] == bytes(6)
    stock.slot(fw, 0)
    again = stock.commit(fw, target)
    assert again[:3] == b'\0\0\2' and again[4:10] != stock.metadata(target)
    stock.save(fw)
    assert bytes(read_block(fw, kind)[1]) == old
    stock.begin(fw, kind, target)
    assert stock.commit(fw, target)[:2] == b'\2\0'
    stock.save(fw)
    assert bytes(read_block(fw, kind)[1]) == target

def test_no_wrong_slot_after_failed_flush(fw, store):
    # Three distinct valid mappings. Preserve the last durable slot 0 on one failed flush.
    original = bytes(read_block(fw, 5)[1])
    target = stock.alter_mapping(original)
    other = bytearray(original)
    struct.pack_into('<H', other, 16, 480)
    struct.pack_into('<H', other, 2, stock.crc_hqx(other[4:], 0xffff))
    other = bytes(other)
    store[b'dev_map_0'] = original
    store[b'dev_map_1'] = other
    stock.begin(fw, 5, target)
    assert stock.commit(fw, target)[:2] == b'\2\0'
    stock.tick(fw)
    failed = []
    def fail_write(key, data, size):
        failed.append((key, bytes(fw.cpu.mem_read(data, size))))
        return 0
    hook = fw.stub(sym('write_blob'), fail_write, 3)
    stock.post_slot(fw, 1)
    stock.tick(fw)
    assert stock.slot_result(fw)[:3] == b'\0\0\4'
    fw.cpu.hook_del(hook)
    assert failed == [(3, target)]
    assert store[b'dev_map_0'] == original
    slot = exchange(fw, 0xa1)[2]
    if slot == 1:
        assert bytes(read_block(fw, 5)[1]) == other
    else:
        assert slot == 0 and bytes(read_block(fw, 5)[1]) == target
    # Advance the entire settings task through the new full retry delay
    # (counted from the failed outgoing flush, not from the original edit).
    for _ in range(10000):
        stock.tick(fw)
    assert store[b'dev_map_1'] == other
    saved = store[b'dev_map_0']
    print('slot, durable hold_ms before/requested/other/final:', slot,
          [struct.unpack_from('<H', data, 16)[0] for data in (original,target,other,saved)])
    assert saved in (original, target), 'slot 1 bytes reached dev_map_0'
    if slot == 0:
        assert saved == target
        stock.slot(fw, 1)
        assert read_block(fw,5)[1] == other

def test_shortcut_and_local_edit_same_pass(fw, store):
    from test_command import PACKET
    original = bytes(read_block(fw, 5)[1])
    other = stock.alter_mapping(original)
    store[b'dev_map_0'] = original
    store[b'dev_map_1'] = other
    fw.cpu.mem_write(fw.call(sym('settings')) + field('Settings.global.quick_switch'), b'\1')
    fw.stub(sym('request_pulse'), lambda *a: None, 3)
    fw.call(sym('shortcuts_init'), limit=50000)
    for mask in ((1 << 24) | (1 << 5), 0):  # Menu+B, release
        fw.cpu.mem_write(BUFFER, struct.pack('<IB',mask,1) + bytes(field('Controls')-5))
        fw.call(sym('shortcuts_step'), 10, BUFFER, 1, limit=50000)
        if mask:
            stock.tick(fw)
    # Scheduler: shortcuts_step, diagnostic local grip edit, then device_update.
    args = bytes([0,0x81,1,5,3,50,0,0,0])
    fw.cpu.mem_write(BUFFER, frame(0x34, args, length=len(args)))
    assert fw.call(sym('dispatch_command'), BUFFER, PACKET, limit=50000) == 32
    assert bytes(fw.cpu.mem_read(PACKET+2,5)) == bytes([0x35,3,0,0x81,0])
    stock.tick(fw)
    slot, mapping, _ = read_block(fw, 5)
    print('A3 slot, cache slot:', slot, fw.call(sym('cache_slot')))
    assert slot == 1
    target = bytearray(other)
    struct.pack_into('<H', target, 16, 500)
    struct.pack_into('<H', target, 2, stock.crc_hqx(target[4:], 0xffff))
    stock.begin(fw, 5, bytes(target))
    ack = stock.commit(fw, bytes(target))
    stock.save(fw)
    print('A4 response:', ack[:10].hex(), 'written to slot 0:', store[b'dev_map_0']==target)
    assert store[b'dev_map_0'] != target
    assert mapping == other and fw.call(sym('cache_slot')) == 1
    assert ack[:2] == b'\2\0' and store[b'dev_map_1'] == target

@pytest.mark.parametrize("kind,magic,load", [(13, b"DBCF", "dbcf_load"), (14, b"RBCF", "rbcf_load")])
def test_easyflash_cold_start(kind, magic, load):
    # Keep EasyFlash itself running. Only the flash peripheral is emulated.
    from preempt import Flash, Preempted
    start, size, limit = 0x080e0000, 0x20000, 20000000
    def boot(area):
        m = Preempted(image_path().read_bytes())
        m.cpu.mem_map(start, size)
        m.cpu.mem_map(0x40003000, 0x1000)
        hw = Flash(m, ((start, size),))
        m.cpu.mem_write(start, area)
        m.call(sym('storage_init'), limit=limit)
        assert m.cpu.mem_read(sym('storage_is_ready'), 1)[0] == 1
        m.call(sym(load), limit=limit)
        m.call(sym('hcfg_load'), 0, limit=limit)
        assert not hw.trouble
        return m, hw
    f, model = boot(b'\xff'*size)
    off = magic + b'\1\0\0\0'
    before = bytes(f.cpu.mem_read(start, size))
    stock.begin(f, kind, off)
    assert stock.commit(f, off)[:2] == b'\2\0'
    assert read_block(f, kind)[1] == magic + b'\1\1\1\0'
    assert bytes(f.cpu.mem_read(start,size)) == before
    f.call(sym('device_update'),0,limit=limit)
    assert read_block(f, kind)[1] == off
    assert not model.trouble
    f, model = boot(bytes(f.cpu.mem_read(start,size)))
    assert not model.erased and read_block(f,kind)[1] == off
    assert read_block(f,12)[1] == stock.config(0)
    assert exchange(f, 0xaf, b'\x80')[2] == 0
    f.call(sym('device_update'),0,limit=limit)
    assert not model.trouble
    f, model = boot(bytes(f.cpu.mem_read(start,size)))
    assert not model.erased and read_block(f,kind)[1] == magic + b'\1\1\0\0'

def test_no_initialized_flash(fw):
    # No storage_init. The real EasyFlash entry point must reject the save.
    fw.stub(sym('trace_log'), lambda: None, 0)
    assert fw.cpu.mem_read(sym('storage_is_ready'), 1)[0] == 0
    fw.call(sym('dbcf_load'), limit=50000)
    failed = b'DBCF\1\1\2\0'
    assert read_block(fw,13)[1] == failed
    off = b'DBCF\1\0\0\0'
    stock.begin(fw, 13, off)
    assert stock.commit(fw, off)[:2] == b'\2\0'
    assert read_block(fw,13)[1] == b'DBCF\1\1\1\0'
    stock.tick(fw)
    assert read_block(fw,13)[1] == failed
    assert fw.call(sym('stick_debounce_enabled')) == 1

def test_a3_aba_recovery(fw, store):
    first = bytes(exchange(fw,0xa3,bytes([0,5,0,16])))
    stock.slot(fw,1)
    stock.slot(fw,0)
    stale = exchange(fw,0xa3,bytes([0,5,1,16]))
    assert stale[1] and stale[3] == 0 and stale[4:8] == bytes([0,0,1,0])
    assert bytes(exchange(fw,0xa3,bytes([0,5,0,16]))) == first
    page = exchange(fw,0xa3,bytes([0,5,1,16]))
    assert page[1] == 0 and page[7] == 16
