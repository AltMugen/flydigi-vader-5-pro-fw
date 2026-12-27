"""Deferred A2 must report actual profile selection without exposing wrong-slot edits."""
from binascii import crc_hqx
import struct
import pytest
from elf import sym
from test_command import exchange
from test_dynamic_lighting import read_block
import test_stock_app_compat as stock

@pytest.fixture
def flash(fw,elf):
    return stock.flash.__wrapped__(fw,elf)


def changed(source,threshold):
    data=bytearray(source)
    struct.pack_into('<H',data,16,threshold)
    struct.pack_into('<H',data,2,crc_hqx(data[4:],0xffff))
    return bytes(data)


def test_failed_a2_actual_result_and_retry(fw,flash):
    original=read_block(fw,5)[1]; pending=changed(original,320); other=changed(original,480)
    flash[b'dev_map_0']=original; flash[b'dev_map_1']=other
    stock.begin(fw,5,pending); assert stock.commit(fw,pending)[:2]==b'\2\0'
    failed=[]
    def fail(key,data,size):
        failed.append((key,bytes(fw.cpu.mem_read(data,size))))
        return 0
    hook=fw.stub(sym('write_blob'),fail,3)
    # SS5 retries exactly three times when a generic A2 error is returned.
    for _ in range(3):
        stock.post_slot(fw,1)
        assert exchange(fw,0xa1)[2]==0
        stock.tick(fw)
        result=stock.slot_result(fw)
        assert result[:3]==b'\0\0\4'
        assert exchange(fw,0xa1)[2]==0 and read_block(fw,5)[1]==pending
        assert flash[b'dev_map_0']==original and flash[b'dev_map_1']==other
    assert failed==[(3,pending)]*3
    fw.cpu.hook_del(hook)
    stock.save(fw)
    assert flash[b'dev_map_0']==pending
    stock.slot(fw,1)
    assert read_block(fw,5)[1]==other
    target=changed(other,550); stock.begin_delta(fw,other,target)
    assert stock.commit(fw,target)[:2]==b'\2\0'
    stock.save(fw)
    assert flash[b'dev_map_0']==pending and flash[b'dev_map_1']==target


def test_no_reuse_while_result_pending_and_capacity(fw,flash):
    old=read_block(fw,5)[1]; target=changed(old,550)
    stock.begin(fw,5,target)
    stock.post_slot(fw,1)
    assert fw.call(sym('profile_selection_pending'))==1
    # A1 still reports actual slot; profile records reject while selection pending.
    assert exchange(fw,0xa1)[2]==0
    for kind in (4,5,6,12):
        page=exchange(fw,0xa3,bytes([0,kind,0,16]))
        assert page[:4]==bytes([0,5,kind,0]) and page[4:8]==bytes(4)
    blocked=stock.commit(fw,target)
    assert blocked[:4]==bytes([2,5,5,0]) and blocked[4:10]==bytes(6)
    for kind,body in ((4,stock.UPDATED),(5,target),(12,stock.config(3))):
        blocked=exchange(fw,0xa4,bytes([0,kind])+stock.metadata(body))
        assert blocked[:4]==bytes([0,5,kind,0]) and blocked[4:10]==bytes(6)
    assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[:3]==b'\0\0\5'
    # Another A2 cannot overwrite the outstanding result.
    assert exchange(fw,0xa2,b'\2')[:3]==b'\0\0\5'
    replies=[]
    send=fw.stub(sym('send_reply'),lambda ptr: replies.append(bytes(fw.cpu.mem_read(ptr,32))),1)
    capacity=fw.stub(sym('send_capacity'),lambda priority:0,1)
    fw.call(sym('send_profile_select_result'))
    assert not replies
    stock.tick(fw)
    assert exchange(fw,0xa1)[2]==1
    for _ in range(5):
        fw.call(sym('send_profile_select_result'))
        assert fw.call(sym('profile_selection_pending'))==1
    assert not replies
    fw.cpu.hook_del(capacity)
    fw.call(sym('send_profile_select_result'),limit=500000)
    assert not fw.call(sym('profile_selection_pending'))
    for _ in range(3): fw.call(sym('send_profile_select_result'))
    assert len(replies)==1 and replies[0][3:6]==b'\1\0\1'
    fw.cpu.hook_del(send)
    assert fw.call(sym('cache_slot'))==1
    assert flash.get(b'dev_map_0')!=target
    stock.slot(fw,2)


def test_queue_full_no_completion(fw,flash):
    for _ in range(16): fw.call(sym('request_slot'),0,7)
    assert exchange(fw,0xa2,b'\1')[:3]==b'\0\0\5'
    assert not fw.call(sym('profile_selection_pending'))
    sent=[]
    hook=fw.stub(sym('send_reply'),lambda ptr: sent.append(ptr),1)
    stock.tick(fw)
    fw.call(sym('send_profile_select_result'))
    fw.cpu.hook_del(hook)
    assert not sent and exchange(fw,0xa1)[2]==0
    stock.slot(fw,1)


def test_same_slot_no_save_and_local_reselect_order(fw,flash):
    original=read_block(fw,5)[1]; pending=changed(original,320)
    flash[b'dev_map_0']=original
    stock.begin(fw,5,pending); assert stock.commit(fw,pending)[:2]==b'\2\0'
    writes=[]
    hook=fw.stub(sym('write_blob'),lambda *a:(writes.append(a) or 0),3)
    stock.slot(fw,0)
    assert not writes and read_block(fw,5)[1]==pending and fw.call(sym('cache_dirty'))
    fw.cpu.hook_del(hook)
    stock.save(fw)
    # Same-slot request must be ordered after a local switch already queued.
    fw.call(sym('request_slot'),0,1)
    stock.post_slot(fw,0); stock.tick(fw)
    assert stock.slot_result(fw)[:3]==b'\1\0\0'
    assert read_block(fw,5)[1]==pending
    # Local switch after successful A2 means its previously queued result is stale.
    stock.post_slot(fw,1)
    fw.call(sym('request_slot'),0,2)
    stock.tick(fw)
    assert stock.slot_result(fw)[:3]==b'\0\0\4'
    assert exchange(fw,0xa1)[2]==2
    stock.slot(fw,1)


def test_reset_before_a2_result_never_claims_outdated_generation(fw,flash):
    stock.post_slot(fw,1)
    stock.tick(fw)
    assert exchange(fw,0xa1)[2]==1
    assert exchange(fw,0xaf,b'\x80')[2]==0
    stock.tick(fw)
    assert stock.slot_result(fw)[:3]==b'\0\0\4'
    stock.slot(fw,1)
    # A normal explicit reset and subsequent HCFG/DBCF operations remain valid.
    assert exchange(fw,0xaf,b'\1')[2]==0; stock.tick(fw)
    stock.begin(fw,12,stock.config(3)); assert stock.commit(fw,stock.config(3))[:2]==b'\2\0'
    assert read_block(fw,12)[1]==stock.config(3)
    dbcf=b'DBCF\1\0\0\0'; stock.begin(fw,13,dbcf); assert stock.commit(fw,dbcf)[:2]==b'\2\0'
    stock.tick(fw); assert read_block(fw,13)[1]==dbcf


def test_real_transport_keeps_a2_responses_in_request_order(fw, flash):
    """Two received requests, one settings pass each, real bounded TX queue."""
    from test_command import PACKET, BUFFER

    for name in ('rumble_update', 'control_tick', 'send_model_result', 'process_signals',
                 'transfer_tick', 'transfer_active', 'stream_active', 'transfer_poll',
                 'stream_poll', 'event_poll', 'control_notice', 'trace_read', 'send_notice',
                 'send_mapping_notice', 'report_key_events', 'reset_inactivity'):
        fw.stub(sym(name), lambda: 0, 0)

    def received(slot):
        frame = bytes([0x5a, 0xa5, 0xa2, 3, slot]).ljust(31, b'\0')
        frame += bytes([sum(frame[2:]) & 255])
        fw.cpu.mem_write(PACKET, frame)
        fw.call(sym('receive_frame'), PACKET, 32)

    def protocol():
        fw.call(sym('protocol_update'), BUFFER, limit=500000)

    tx = sym('tx_queue')
    rx = sym('rx_queue')

    def pop():
        pointer = fw.call(sym('queue_peek'), tx)
        assert pointer
        frame = bytes(fw.cpu.mem_read(pointer + 2, 32))
        fw.call(sym('queue_pop'), tx)
        return frame

    fw.call(sym('transport_init'))
    received(1)
    received(2)
    protocol()
    assert fw.call(sym('queue_count'), rx) == 1
    assert fw.call(sym('send_depth'), 0) == 0
    stock.tick(fw)
    assert fw.call(sym('cache_slot')) == 1
    # Fill the actual queue with prior replies before the A2 result is serviced.
    older = [bytes([v]) * 32 for v in range(4)]
    for frame in older:
        fw.cpu.mem_write(PACKET, frame)
        fw.call(sym('send_reply'), PACKET)
    assert fw.call(sym('send_capacity'), 0) == 0
    for _ in range(5):
        protocol()
        assert fw.call(sym('queue_count'), rx) == 1
        assert fw.call(sym('profile_selection_pending')) == 1
    assert pop() == older[0]
    protocol()  # First result uses the only free capacity; second request waits.
    assert fw.call(sym('send_capacity'), 0) == 0
    assert fw.call(sym('queue_count'), rx) == 1
    assert not fw.call(sym('profile_selection_pending'))
    assert [pop() for _ in range(3)] == older[1:]
    first = pop()
    assert first[:6] == b'\x5a\xa5\xa2\1\0\1'
    assert first[31] == sum(first[2:31]) & 255
    protocol()
    assert fw.call(sym('queue_count'), rx) == 0
    assert fw.call(sym('send_depth'), 0) == 0
    stock.tick(fw)
    protocol()
    second = pop()
    assert second[:6] == b'\x5a\xa5\xa2\1\0\2'
    assert second[31] == sum(second[2:31]) & 255
    protocol()
    assert fw.call(sym('send_depth'), 0) == 0
    assert fw.call(sym('cache_slot')) == 2
