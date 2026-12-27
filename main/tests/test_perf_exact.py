"""Exact output guard for the per-sample integer radius and button projection."""
import math
import random
import struct

from elf import field, sym
from test_command import BUFFER
from test_mapping import BUTTON_ORDER, CONTROLS


def reference_radius(table, x, y):
    radius = math.isqrt(x*x + y*y)
    if radius <= 256:
        return x, y
    measured = min(radius, 32767)
    ax, ay = abs(x), abs(y)
    quadrant = 18 * 256
    angle = min(quadrant, (ay*quadrant + (ax+ay)//2)//(ax+ay))
    if x < 0:
        angle = quadrant*2-angle if y >= 0 else quadrant*2+angle
    elif y < 0:
        angle = quadrant*4-angle
    angle %= 72*256
    index, fraction = angle >> 8, angle & 255
    samples = [(row[index]*(256-fraction)+row[(index+1)%72]*fraction+128)>>8 for row in table]
    if measured <= samples[1]:
        target = measured*((2*32767+5)//10)//samples[1]
    else:
        target=32767
        for i in range(2,10):
            if measured <= samples[i]:
                low,high=(i*32767+5)//10,((i+1)*32767+5)//10
                width=samples[i]-samples[i-1]
                if width:
                    low+=(measured-samples[i-1])*(high-low)//width
                target=min(low,32767)
                break
    def scale(value):
        v=abs(value)*target//radius
        return max(-32768,min(32767,-v if value<0 else v))
    return scale(x),scale(y)


def test_exact_radius_projection(fw):
    rng=random.Random(7228)
    values=struct.unpack('<1440H',fw.cpu.mem_read(sym('radius_tables'),2880))
    table=[[values[side*720+row*72:side*720+(row+1)*72] for row in range(10)] for side in range(2)]
    edges=(-32768,-32767,-30000,-16384,-10000,-1024,-257,-256,-255,-1,0,1,255,256,257,1024,10000,16384,30000,32767)
    pairs=[(x,y) for x in edges for y in edges]
    pairs += [(rng.randint(-32768,32767),rng.randint(-32768,32767)) for _ in range(1000)]
    pairs += [(rng.randint(-4096,4096),rng.randint(-4096,4096)) for _ in range(200)]
    for side in range(2):
        for x,y in pairs:
            fw.cpu.mem_write(BUFFER,struct.pack('<2h',x,y))
            fw.call(sym('correct_radius'),side,BUFFER,BUFFER+2)
            actual=struct.unpack('<2h',fw.cpu.mem_read(BUFFER,4))
            assert actual==reference_radius(table[side],x,y),(side,x,y,actual)


def test_exact_button_projection(fw):
    # The engine boundary identifies the first 22 XMUL source bits. A system
    # chord may share a physical report with a mapped key; it must not become
    # another mapping source. Every input bit and pair is checked independently.
    count=[]
    def engine_step(data,result,elapsed):
        count.append(int.from_bytes(fw.cpu.mem_read(data+field('MappingInput.lt')-4,4),'little'))
        return 1
    fw.stub(sym('engine_step'),engine_step,3)
    fw.cpu.mem_write(CONTROLS,bytes(field('Controls')))
    rng=random.Random(7228)
    masks=[0,0xffffffff]+[1<<i for i in range(32)]
    masks += [(1<<i)|(1<<j) for i in range(32) for j in range(i+1,32)]
    masks += [rng.getrandbits(32) for _ in range(600)]
    for mask in masks:
        fw.cpu.mem_write(CONTROLS,struct.pack('<I',mask))
        assert fw.call(sym('mapping_apply'),CONTROLS,1)==1
        expected=sum(((mask>>bit)&1)<<i for i,bit in enumerate(BUTTON_ORDER))
        assert count.pop()==expected


def test_exact_expanded_clear(fw):
    import unicorn as uc

    # Actual sizes of the large activator and macro arrays in this ARM image.
    # Exercise every destination alignment, including the production +1/+2
    # member offsets, and observe individual writes (not just final bytes).
    base=BUFFER+0x1000
    for length in (864,4192):
        for offset in range(4):
            before=16+offset
            size=before+length+16
            fw.cpu.mem_write(base,bytes([0xa5])*size)
            writes=[]
            def write(cpu,access,address,width,value,data):
                writes.append((address,width))
            hook=fw.cpu.hook_add(uc.UC_HOOK_MEM_WRITE,write,begin=base,end=base+size-1)
            fw.call(sym('clear_expanded_storage'),base+before,length,limit=20000)
            fw.cpu.hook_del(hook)
            assert bytes(fw.cpu.mem_read(base,size))==bytes([0xa5])*before + bytes(length) + bytes([0xa5])*16
            assert sum(width for _,width in writes)==length
            assert all(base+before<=address and address+width<=base+before+length for address,width in writes)
            assert all(width==1 or (width==4 and address%4==0) for address,width in writes)
