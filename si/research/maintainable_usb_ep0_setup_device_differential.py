"""Scoped real EP0 software entry, idle/non-setup routes including TX closure.
Original starts in established live IRQ frame; stops before other endpoints.
No physical USB, interrupt dispatch, DMA or actual MMIO."""
import pathlib,sys,os,json,re,subprocess,struct,inspect,random,collections
A=pathlib.Path(__file__).parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
ROOT=0x1e0210e;START=0x1e02346;STOP=0x1e022c0;TX=0x1e020b8;G=0x7310;ALLOC=0x600100;CTX=ALLOC+512;BUF=0x601000;DESC=0x600f00;DMA=0x602000;PORT=0x1e5100;COUNT=0x1e1808;CSR_R=0x1e0206c;CSR_W=0x1e0208a;ADDR=0x1e01f90;COPY=0x1127a8;GUARD=0x1df1000;SIE=0x1e1800;SETUP=0x1e009fa;RX=0x1e0026c;ETX=0x1e00b50;STAGE=0x1e00460
symbols={ROOT:'usb_ep0_setup_device_native',0x1e00460:'usb_ep0_stage_native',TX:'usb_ep0_tx_native'}
bind={'stock_game':G,'stock_usb_port':PORT,'stock_sie':SIE,'stock_setup_read':SETUP,'stock_ep_rx_csr':RX,'stock_ep_tx_csr':ETX,'stock_usb_address_write':ADDR,'stock_ep0_csr_write':CSR_W,'stock_ep0_csr_read':CSR_R,'stock_ep0_count':COUNT,'stock_memcpy':COPY,'scope_unqualified':GUARD,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for a,name in symbols.items():
 path=A/'maintainable'/('usb_ep0_descriptor_native.o' if a==STAGE else name+'.o');o=Elf(str(path),path.read_bytes());s=o.one(name);blob,rr=relocate(o,s,a,lambda t:(bind[t.name],'audited symbol or explicitly refused scope'))
 allowed=set();active=False
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.endswith('.text.'+name+':');continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());allowed.add(int(m[1],16))
 programs[a]=b.Program(blob,a,0,allowed,{})
 comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=sum(n for pc,n,t in b.a.inst[a]),direct_exact=False,compiled_sha256=digest(blob),relocations=rr,scoped=a==ROOT))
orig=b.bodies;stock=orig(ROOT,False)
stock=b.Program(stock.blob,stock.base,START-stock.base,stock.allowed,stock.tables)
def provider(a,c):
 if a==ROOT and not c:return stock
 return programs[a]if c and a in programs else orig(a,c)
b.bodies=provider
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal'
assert src.count(point)==1
src=src.replace(point,'        if root==0x1e0210e and not compiled and program.base+pc==0x1e022c0:return\n'+point)
exec(src,b.__dict__)
original=b.execute;origrom=b.rom_helper;trace=[]
class Mem(b.Mem):
 def ram(self,a):return PORT<=a<PORT+4 or SIE<=a<SIE+4 or COUNT<=a<COUNT+4 or super().ram(a)
 def update(self,mm):
  if any(COUNT<=a<COUNT+4 for a in mm):
   assert set(mm)==set(range(COUNT,COUNT+4));trace.append(('count',sum(mm[COUNT+j]<<(8*j)for j in range(4))))
  if any(PORT<=a<PORT+4 for a in mm):
   assert set(mm)==set(range(PORT,PORT+4));trace.append(('port',sum(mm[PORT+j]<<(8*j)for j in range(4))))
  if any(SIE<=a<SIE+4 for a in mm):
   assert set(mm)==set(range(SIE,SIE+4));trace.append(('sie',sum(mm[SIE+j]<<(8*j)for j in range(4))))
  return super().update(mm)
def observer(a,c,closure,R,M,budget,tr,footprint,depth=0):
 if a==GUARD:raise b.Refusal('unqualified setup/out hook')
 if a==CSR_R:trace.append(('csr-read',));R[0]=csr;return
 if a==SETUP:
  assert (R[0],R[1])==(CTX+24,8);trace.append(('setup',packet.hex()));M.update(dict(enumerate(packet,CTX+24)));return
 if a in (RX,ETX):trace.append(('endpoint',a,R[0],R[1]));return
 if a in (CSR_W,0x1e020a8,0x1e020ac,0x1e020b0,0x1e020b4):
  trace.append(('csr-write',{0x1e020a8:72,0x1e020ac:64,0x1e020b0:96,0x1e020b4:10}.get(a,R[0])));return
 if a==ADDR:trace.append(('address',R[0]));return
 if a not in (ROOT,TX,STAGE):raise b.Refusal('unqualified scoped target '+hex(a))
 return original(a,c,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,n=R[:3];assert dst==DMA and BUF<=src<BUF+512 and n<=64
  trace.append(('copy',dst,src,n,bytes(M.getbyte(src+j)for j in range(n)).hex()))
 return origrom(t,R,M,budget)
b.rom_helper=rom
def model(c,buf,dma,count,port,sie,csr,present,packet):
 c=bytearray(c);buf=bytearray(buf);dma=bytearray(dma);events=[('setup',packet.hex())];c[24:32]=packet;c[1]=3
 recip=packet[0]&31;req=packet[1];val=packet[2];idx=int.from_bytes(packet[4:6],'little');length=int.from_bytes(packet[6:8],'little')
 def reply(n):
  c[1]=1;struct.pack_into('<H',c,2,min(length,n));struct.pack_into('<I',c,8,BUF);c[21]=int(length>n)
 def status():
  buf[:2]=bytes(2);reply(2)
 if recip==0:
  if req==0 and c[20]!=2:status()
  elif req in (1,3) and val==1 and c[20]in (3,4):c[1]=0
  elif req==5 and c[20]!=4 and val!=128:
   c[0]=val
   if idx or length:c[1]=4
   else:c[22]|=2;c[1]=0
  elif req==6:raise b.Refusal('descriptor scope')
  elif req==8 and c[20]!=2:buf[0]=int(c[20]==4);reply(1)
  elif req==9 and not idx and not length and c[20]!=2:
   if val==1:c[1]=0;c[20]=4
   elif val==0:
    c[1]=0;c[20]=3
    for bit in (0x100000,0x200000,0x400000,0x800000):sie|=bit;events.append(('sie',sie))
 elif recip==2:
  ep=idx&15
  if req==0 and c[20]!=2 and (c[20]!=3 or not ep):status()
  elif req==1:
   if c[20]==4:
    if val==0:events.append(('endpoint',ETX if idx&128 else RX,ep,64 if idx&128 else 128));c[1]=0
   elif c[20]==3 and not ep:c[1]=0
  elif req==3 and (c[20]==4 or (c[20]==3 and not ep)):c[1]=0
 if c[1]==0:events.append(('csr-write',72))
 elif c[1]in(1,2):events.append(('csr-write',64))
 elif c[1]==3:c[1]=0;events.append(('csr-write',96))
 elif c[1]==4:
  events.extend((('csr-write',96),('csr-read',)));port|=0x90c;events.extend((('port',port),('address',c[0])));c[0]=0
 if c[1]==1:
  events.append(('csr-read',))
  if not csr&2:
   remaining=struct.unpack_from('<H',c,2)[0];cursor=struct.unpack_from('<I',c,8)[0]
   if remaining:
    n=min(64,remaining)
    if present:
     data=bytes(buf[cursor-BUF:cursor-BUF+n]);dma[:n]=data;count=n;events.extend((('copy',DMA,cursor,n,data.hex()),('count',n)))
    remaining-=n;cursor+=n;struct.pack_into('<H',c,2,remaining);struct.pack_into('<I',c,8,cursor)
    if remaining or c[21]:events.append(('csr-write',2));return c,buf,dma,count,port,sie,events
   events.append(('csr-write',10));c[1]=0
 return c,buf,dma,count,port,sie,events
rng=random.Random(183);results=collections.Counter();paths=set();bad=[];cases=[]
# Factor targeted packet domains by request semantics, so both directions,
# valid/invalid endpoint feature and each state/value/length edge are covered.
import itertools
scenarios=set()
for req in (0,8):
 for state,length,present in itertools.product((0,1,2,3,4,5),(0,1,2,64),(0,1)):scenarios.add((0,req,0,0,length,state,present))
for req in (1,3):
 for state,val,idx in itertools.product((0,1,2,3,4,5),(0,1,2,128),(0,129)):scenarios.add((0,req,val,idx,0,state,0))
for state,val,idx,length in itertools.product((0,1,2,3,4,5),(0,1,127,128,255),(0,1,128),(0,1,64)):scenarios.add((0,5,val,idx,length,state,0))
for state,val,idx,length in itertools.product((0,1,2,3,4,5),(0,1,2,255),(0,1),(0,1)):scenarios.add((0,9,val,idx,length,state,0))
for state,idx,length,present in itertools.product((0,1,2,3,4,5),(0,1,128,129),(0,1,2,64),(0,1)):scenarios.add((2,0,0,idx,length,state,present))
for req,state,val,idx,length in itertools.product((1,3),(0,1,2,3,4,5),(0,1,2),(0,1,128,129),(0,64)):scenarios.add((2,req,val,idx,length,state,0))
for recipient,req,state in itertools.product((0,1,2,3),(2,4,7,10,255),(2,3,4)):scenarios.add((recipient,req,0,0,0,state,0))
for i,(recipient,req,val,idx,length,state,present) in enumerate(sorted(scenarios)):
 csr=4;stage=0;allocation=True
 packet=bytes((recipient|(0,0x80,0x60)[i%3],req,val,0,idx&255,idx>>8,length,0))
 g=bytearray(rng.randbytes(600));c=bytearray(rng.randbytes(52));buf=rng.randbytes(512);dma=rng.randbytes(64);cnt=rng.getrandbits(32);port=rng.getrandbits(32);sie=rng.getrandbits(32)&~0x30000
 struct.pack_into('<I',g,412,ALLOC if allocation else 0);struct.pack_into('<I',g,384,DESC if present else 0)
 c[1]=stage;c[20]=state;c[21]=(i//3)%2;struct.pack_into('<I',c,4,BUF);struct.pack_into('<I',c,12,0);c[32:52]=bytes(20);struct.pack_into('<H',c,2,(0,1,63,64,65,128,255,65535)[i//9%8]);struct.pack_into('<I',c,8,BUF+(i%400));struct.pack_into('<I',c,16,0)
 mem={**dict(enumerate(g,G)),**dict(enumerate(c,CTX)),**dict(enumerate(buf,BUF)),**dict(enumerate(dma,DMA)),**b.d.write(DESC,4,DMA),**b.d.write(COUNT,4,cnt),**b.d.write(PORT,4,port),**b.d.write(SIE,4,sie)}
 try:ec,eb,ed,ex,ep,es,events=model(c,buf,dma,cnt,port,sie,csr,present,packet)
 except b.Refusal:results['descriptor excluded']+=1;continue
 case=dict(i=i,csr=csr,stage=stage,present=present,allocation=allocation,packet=packet.hex(),state=c[20]);cases.append(case)
 try:
  R=b.Registers([0]*16+[b.d.SP]);R[6]=1;R[8]=G;R[12]=CTX;R[15]=ALLOC;R[14]=ALLOC+532;R[11]=CTX+1;R[5]=1
  M=Mem(5,i,mem);trace.clear();wf=set();b.execute(ROOT,False,True,R,M,[3000],[],wf);wa=trace.copy();w=M.diff()
  R=b.Registers([0]*16+[b.d.SP]);M=Mem(5,i,mem);trace.clear();qf=set();b.execute(ROOT,True,True,R,M,[3000],[],qf);qa=trace.copy();q=M.diff()
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as e:results['refusal:'+str(e)]+=1;continue
 actual=mem|w;want={**mem,**dict(enumerate(ec,CTX)),**dict(enumerate(eb,BUF)),**dict(enumerate(ed,DMA)),**b.d.write(COUNT,4,ex),**b.d.write(PORT,4,ep),**b.d.write(SIE,4,es)}
 if actual!=want or q!=w or wa!=events or qa!=wa:
  if len(bad)<8:bad.append(dict(case=case,stock_trace=wa,candidate_trace=qa,want=events,stock_diff={hex(k):(actual[k],want[k])for k in actual if k in want and actual[k]!=want[k]},compiled_diff={hex(k):(q.get(k),w.get(k))for k in q.keys()|w.keys()if q.get(k)!=w.get(k)}))
  results['mismatch']+=1;continue
 results['matched']+=1
 for t in wa:results[t[0]+' entries']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='scoped EP0 setup device/endpoint routing; descriptors and arbitrary callbacks refused',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),addresses=sorted(paths),mismatches=bad,cases=cases,not_actual_io=True)
(A/'maintainable-usb-ep0-setup-device-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),bad[:2]);assert not bad and results['matched']==len(cases)
