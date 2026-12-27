import pytest
from elf import sym
from test_command import exchange
from test_main_integrity import fw, store
import test_stock_app_compat as stock
from test_dynamic_lighting import read_block

@pytest.mark.parametrize('mask', [0x80, 1, 0])
def test_pending_xmul_reset_scope(fw, store, mask):
    original = bytes(read_block(fw,5)[1]); target = stock.alter_mapping(original)
    store[b'dev_map_0'] = original
    store[b'dev_map_1'] = original
    stock.begin(fw,5,target)
    assert stock.commit(fw,target)[:2] == b'\x02\x00'
    stock.tick(fw)
    assert read_block(fw,5)[1] == target and store[b'dev_map_0'] == original
    assert fw.call(sym('cache_dirty')) == 1
    assert exchange(fw,0xaf,bytes([mask]))[2] == 0
    stock.tick(fw)
    live = read_block(fw,5)[1]
    dirty = fw.call(sym('cache_dirty'))
    fw.call(sym('cache_tick'),10000,limit=500000)
    durable = store.get(b'dev_map_0')
    print(f'mask={mask:02x} live_target={live==target} dirty={dirty} durable_target={durable==target}')
    if mask == 0:
        assert live != target and durable != target
    else:
        assert live == target and durable == target

@pytest.mark.parametrize('write_changes', [False, True])
def test_scheduled_flush_failure_retry(fw,store,write_changes):
    original = bytes(read_block(fw,5)[1]); target = stock.alter_mapping(original)
    store[b'dev_map_0'] = original
    stock.begin(fw,5,target)
    assert stock.commit(fw,target)[:2] == b'\x02\x00'
    stock.tick(fw)
    failed=[]
    def fail_write(key,data,size):
        value = bytes(fw.cpu.mem_read(data,size)); failed.append((key,value))
        if write_changes:
            store[b'dev_map_0'] = value[:len(value)//2]
        return 0
    hook=fw.stub(sym('write_blob'),fail_write,3)
    fw.call(sym('cache_tick'),10000,limit=500000)
    fw.cpu.hook_del(hook)
    assert failed==[(3,target)] and fw.call(sym('cache_dirty'))==1
    assert read_block(fw,5)[1] == target
    # No extra request: simulate ample further timer passes.
    for _ in range(3):
        fw.call(sym('cache_tick'),10000,limit=500000)
    durable = store[b'dev_map_0']
    print(f'partial={write_changes} live_target={read_block(fw,5)[1]==target} durable_target={durable==target} dirty={fw.call(sym("cache_dirty"))}')
    assert durable == target and not fw.call(sym('cache_dirty'))

@pytest.mark.parametrize('mask', [0x80,1,0])
@pytest.mark.parametrize('kind', [4,6])
def test_pending_other_profile_reset_scope(fw,store,mask,kind):
    original=bytes(read_block(fw,kind)[1]); key={4:b'dev_lit_0',6:b'dev_aud_0'}[kind]
    stock.save(fw)
    store[key]=original
    if kind == 4:
        target=stock.UPDATED
        stock.begin(fw,4,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    else:
        assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[2]==0
        target=bytes(read_block(fw,kind)[1])
    stock.tick(fw)
    assert target!=original and read_block(fw,kind)[1]==target and store[key]==original
    assert exchange(fw,0xaf,bytes([mask]))[2]==0
    stock.tick(fw)
    live=read_block(fw,kind)[1]
    stock.save(fw)
    durable=store.get(key)
    saved = durable is not None and durable == target[:len(durable)]
    print(f'kind={kind} mask={mask:02x} live_target={live==target} durable_target={saved}')
    if mask==0:
        assert live!=target and not saved
    else:
        assert live==target and saved

@pytest.mark.parametrize('kind', [4,6])
def test_other_profile_failed_flush_switch(fw,store,kind):
    original=bytes(read_block(fw,kind)[1]); key={4:b'dev_lit_0',6:b'dev_aud_0'}[kind]
    stock.save(fw)
    store[key]=original
    if kind==4:
        target=stock.UPDATED
        stock.begin(fw,4,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    else:
        assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[2]==0
        target=bytes(read_block(fw,kind)[1])
    stock.tick(fw)
    assert target!=original and read_block(fw,kind)[1]==target and store[key]==original
    writes=[]
    def fail_write(key,data,size):
        writes.append((key,bytes(fw.cpu.mem_read(data,size))))
        return -5 if kind==4 else -2
    hook=fw.stub(sym('save_record'),fail_write,3)
    assert exchange(fw,0xa2,b'\1')[:3]==b'\1\0\1'
    stock.tick(fw)
    fw.cpu.hook_del(hook)
    assert len(writes)==1 and writes[0][1]==target[:len(writes[0][1])]
    current=exchange(fw,0xa1)[2]
    print(f'kind={kind} selected={current}, original_durable={store[key]==original}')
    # A refused outgoing write must not permit destructive reuse of the live buffer.
    assert current==0 and read_block(fw,kind)[1]==target
    stock.save(fw)
    assert store[key]==target[:len(store[key])]
    stock.slot(fw,1)

def test_mapping_retry_budget_and_explicit_recovery(fw,store):
    original=bytes(read_block(fw,5)[1]); target=stock.alter_mapping(original)
    store[b'dev_map_0']=original
    stock.begin(fw,5,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    stock.tick(fw)
    calls=[]
    def refuse(key,data,size):
        calls.append((key,bytes(fw.cpu.mem_read(data,size))))
        return 0
    hook=fw.stub(sym('write_blob'),refuse,3)
    fw.call(sym('cache_tick'),10000)
    for _ in range(2):
        n=len(calls)
        fw.call(sym('cache_tick'),9999); assert len(calls)==n
        fw.call(sym('cache_tick'),1); assert len(calls)==n+1
    for _ in range(4):
        fw.call(sym('cache_tick'),10000)
    assert calls==[(3,target)]*3 and fw.call(sym('cache_dirty'))==1
    assert exchange(fw,0xa2,b'\1')[:3]==b'\1\0\1'; stock.tick(fw)
    assert exchange(fw,0xa1)[2]==0 and len(calls)==4
    fw.cpu.hook_del(hook)
    stock.save(fw)
    assert store[b'dev_map_0']==target and not fw.call(sym('cache_dirty'))
    stock.slot(fw,1)

@pytest.mark.parametrize('kind',[4,6])
def test_profile_queue_retry_budget(fw,store,kind):
    from elf import field
    import struct
    original=bytes(read_block(fw,kind)[1]); key={4:b'dev_lit_0',6:b'dev_aud_0'}[kind]
    stock.save(fw); store[key]=original
    if kind==4:
        target=stock.UPDATED; stock.begin(fw,4,target); assert stock.commit(fw,target)[:2]==b'\x02\x00'
    else:
        assert exchange(fw,0x53,bytes([0,0,2,0,64,6]))[2]==0
        target=bytes(read_block(fw,kind)[1])
    stock.tick(fw)
    writes=[]
    def refuse(key,data,size):
        writes.append((key,bytes(fw.cpu.mem_read(data,size))))
        return -5 if kind==4 else -2
    hook=fw.stub(sym('save_record'),refuse,3)
    stock.save(fw)
    assert len(writes)==1 and writes[0][1]==target[:len(writes[0][1])]
    # Advance only the queue's countdown (one active entry), then exercise
    # the real device task. The layout is generated by the compiler.
    table=sym('pending_writes'); stride=field('PendingWrite')
    row=next(table+i*stride for i in range(8)
             if fw.cpu.mem_read(table+i*stride+field('PendingWrite.active'),1)[0])
    for attempt in range(2):
        for _ in range(10): stock.tick(fw)
        assert len(writes)==attempt+1
        fw.cpu.mem_write(row+field('PendingWrite.delay'),struct.pack('<H',1))
        stock.tick(fw); assert len(writes)==attempt+2
    for _ in range(10): stock.tick(fw)
    assert len(writes)==3
    assert fw.call(sym('write_queue_profile_pending'),0)==1
    assert exchange(fw,0xa2,b'\1')[:3]==b'\1\0\1'; stock.tick(fw)
    assert exchange(fw,0xa1)[2]==0 and len(writes)==4
    fw.cpu.hook_del(hook); stock.save(fw)
    assert store[key]==target[:len(store[key])]
    assert not fw.call(sym('write_queue_profile_pending'),0)
    stock.slot(fw,1)
