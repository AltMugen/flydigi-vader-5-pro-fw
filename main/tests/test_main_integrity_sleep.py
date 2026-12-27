import struct
import pytest
from elf import field,sym
from test_command import BUFFER
from test_sleep_host import setup_idle,protocol,tick,ACQUIRE
from test_main_integrity import fw

@pytest.mark.parametrize('claim', [False, True])
@pytest.mark.parametrize('linked', [False, True])
@pytest.mark.parametrize('flag,where,data,meaningful', [
 (None,'buttons',struct.pack('<I',16),False),
 (None,'sticks',struct.pack('<h',-32768),False),
 (None,'gyro',struct.pack('<h',32767),False),
 (None,'rt',b'\xff',False),
 ('buttons_valid','buttons',struct.pack('<I',16),True),
 ('axes_valid','sticks',struct.pack('<h',4096),False),
 ('axes_valid','sticks',struct.pack('<h',-4097),True),
 ('axes_valid','rt',b'\x10',False),
 ('axes_valid','rt',b'\x11',True),
 ('imu_valid','gyro',struct.pack('<h',129),'gyro'),
])
def test_sleep_validity(fw,claim,linked,flag,where,data,meaningful):
    sleeps=setup_idle(fw,linked=int(linked))
    send,_,_=protocol(fw)
    if claim:
        send(ACQUIRE)
    assert bool(fw.call(sym('third_party_active')))==claim
    fw.cpu.mem_write(BUFFER,bytes(field('Inputs')))
    fw.cpu.mem_write(BUFFER+field('Inputs.controls.'+where),data)
    if flag:
        fw.cpu.mem_write(BUFFER+field('Inputs.controls.'+flag),b'\x01')
    tick(fw,60)
    fw.call(sym('activity_update'),BUFFER)
    tick(fw)
    active=(claim if meaningful=='gyro' else meaningful and (claim or linked))
    assert sleeps==([] if active else [1])
