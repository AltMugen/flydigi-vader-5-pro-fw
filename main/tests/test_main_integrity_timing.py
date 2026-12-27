import pytest
from elf import sym
from test_command import exchange
from test_main_integrity import fw,store
import test_stock_app_compat as stock
from test_dynamic_lighting import read_block

@pytest.mark.parametrize('kind,delay',[(5,10000),(4,10000),(6,30000)])
def test_successful_profile_save_timing(fw,store,kind,delay):
    old=bytes(read_block(fw,kind)[1]); key={5:b'dev_map_0',4:b'dev_lit_0',6:b'dev_aud_0'}[kind]
    stock.save(fw)
    store[key]=old
    if kind in (4,5):
        target=stock.UPDATED if kind==4 else stock.alter_mapping(old)
        stock.begin(fw,kind,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    else:
        assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[2]==0
        target=bytes(read_block(fw,kind)[1])
    assert target!=old and store[key]==old
    if kind==5:
        fw.call(sym('cache_tick'),delay-1)
    else:
        for _ in range(delay-1): fw.call(sym('write_queue_tick'))
    assert store[key]==old
    if kind==5: fw.call(sym('cache_tick'),1)
    else: fw.call(sym('write_queue_tick'))
    assert store[key]==target[:len(store[key])]

@pytest.mark.parametrize('kind',[4,6])
def test_partial_profile_save_recovery(fw,store,kind):
    old=bytes(read_block(fw,kind)[1]); key={4:b'dev_lit_0',6:b'dev_aud_0'}[kind]
    stock.save(fw); store[key]=old
    if kind==4:
        target=stock.UPDATED; stock.begin(fw,4,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    else:
        assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[2]==0
        target=bytes(read_block(fw,kind)[1])
    stock.tick(fw)
    writes=[]
    def refuse(idx,ptr,size):
        value=bytes(fw.cpu.mem_read(ptr,size)); writes.append(value)
        store[key]=value[:len(value)//2]
        return -5 if kind==4 else -2
    hook=fw.stub(sym('save_record'),refuse,3)
    stock.post_slot(fw,1); stock.tick(fw)
    assert stock.slot_result(fw)[:3] == b'\0\0\4'
    assert exchange(fw,0xa1)[2]==0 and len(writes)==1 and store[key]!=writes[0]
    assert bytes(read_block(fw,kind)[1])==target
    fw.cpu.hook_del(hook)
    stock.save(fw)
    assert store[key]==writes[0]
    stock.slot(fw,1)
