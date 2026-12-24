"""Whole board USB standard request hook on bounded synthetic bus state.
Endpoint setup, reset, delay and power calls only observed; one exact SIE
word is an allocated synthetic fixture, no real device or peripheral."""
import pathlib,sys,os,json,random,collections,re,subprocess,struct,itertools
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;ROOT=0x1e01d6a;STAGE=0x1e00460;SIE=0x1e1800;CTX=0x600100;BUF=0x600200;SETUP=0x600400;POWER_R=0x1e01d52;POWER_W=0x1e0192c;CONFIG=0x1e00c7e;DISCONNECT=0x1e01d38;DELAY=0x1908;RESET=0x1e01d4e;COPY=0x1127a8;NAME=0x1e143b4
symbols={ROOT:'usb_standard_native',STAGE:'usb_ep0_stage_native',0x1e44000:'le16',0x1e44100:'restart'}
bind={'stock_game':G,'stock_sie_control':SIE,'stock_wireless_name':NAME,'stock_usb_power_read':POWER_R,'stock_usb_power_write':POWER_W,'stock_usb_endpoint_config':CONFIG,'stock_disconnect':DISCONNECT,'stock_delay':DELAY,'stock_reset':RESET,'stock_memcpy':COPY,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for path in (A/'maintainable/usb_standard_native.o',A/'maintainable/usb_ep0_descriptor_native.o'):
 obj=Elf(str(path),path.read_bytes());by={};active=None;table=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=(set(),{});table=None
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   off=int(m[1],16);encoded=bytes.fromhex(m[2]);op=m[3].strip();allowed,tables=by[active]
   if re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',op):
    assert table is not None;tables[table][off]=encoded;continue
   table=None;allowed.add(off)
   if re.match(r'tb([bh]) \[r\d+\]',op):table=off;tables[table]={}
 for a,name in symbols.items():
  if name not in by:continue
  blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));allowed,tables=by[name];assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables);n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
orig=b.execute;origrom=b.rom_helper;trace=[];origread=b.read
# Admit only one four-byte synthetic register, strictly exact whole-word transfers.
class FixtureMem(b.Mem):
 def ram(self,a):return SIE<=a<SIE+4 or super().ram(a)
 def update(self,mm):
  if any(SIE<=a<SIE+4 for a in mm):
   assert set(mm)==set(range(SIE,SIE+4));trace.append(('sie-write',sum(mm[SIE+j]<<(8*j)for j in range(4))))
  return super().update(mm)
b.Mem=FixtureMem
def fixture_read(M,a,n):
 if SIE<=a<SIE+4:
  assert (a,n)==(SIE,4);value=origread(M,a,n);trace.append(('sie-read',value));return value
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
power=0
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 global power
 if root==POWER_R:trace.append(('power-read',));R[0]=power;return
 if root==POWER_W:power=R[0]&255;trace.append(('power-write',power));return
 if root==CONFIG:trace.append(('endpoint',*R[:4]));return
 if root==DISCONNECT:trace.append(('disconnect',));return
 if root==DELAY:trace.append(('delay',R[0]));return
 if root==RESET:trace.append(('reset',));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,n=R[:3];trace.append(('copy',dst,'stack'if M.stack(src)else src,n,bytes(M.getbyte(src+j)for j in range(n)).hex()))
 return origrom(t,R,M,budget)
b.rom_helper=rom
name=b.a.read(NAME,40)
def model(g,c,buf,p,sie,power):
 g=bytearray(g);c=bytearray(c);buf=bytearray(buf);events=[];recipient=p[0]&31;req=p[1];value,index,want=struct.unpack_from('<3H',p,2)
 def reply(data,src):
  n=min(want,len(data));c[1]=1;struct.pack_into('<H',c,2,n);struct.pack_into('<I',c,8,BUF);c[21]=want>len(data)
  if n and src!=BUF:buf[:n]=data[:n];events.append(('copy',BUF,src,n,bytes(data[:n]).hex()))
 def restart():
  if g[440]:events.append(('disconnect',))
  events.extend((('delay',1),('reset',)))
 ret=0
 if recipient==2:
  ep=index&15
  if ep:
   ret=1
   if req==0:
    if c[20]==4:
     if (ep==1 and index&128) or ep==2:buf[:2]=bytes(2);reply(buf[:2],BUF)
     else:c[1]=3
    elif c[20]in (2,3):c[1]=3
   elif req in (1,3)and 2<=c[20]<=4:c[1]=3
 elif recipient==0:
  if req==0:reply(bytes(2),'stack');ret=1
  elif req==9:
   events.extend((('power-read',),('power-write',power|1)));power|=1
   g[224]=1;struct.pack_into('<I',g,328,struct.unpack_from('<I',g,328)[0]|0x200181);g[120]=0
   events.append(('endpoint',129,3,0,0x119f8))
   if g[92]==12:events.append(('endpoint',130,3,0,0x11b4c))
   struct.pack_into('<I',g,868,0x1e0033e);events.append(('endpoint',2,3,1,0x11b08))
   for bit in (21,20):events.append(('sie-read',sie));sie&=~(1<<bit);events.append(('sie-write',sie))
   if g[92]==10:struct.pack_into('<I',g,328,struct.unpack_from('<I',g,328)[0]|0x2000)
  elif req==6:
   if value==256:
    if want==8:
     g[48]=1
     if g[92]!=18:restart()
    elif want==64:
     if g[340]:restart()
     g[48]=0;g[92]=18
   else:
    if value==772:struct.pack_into('<I',g,332,struct.unpack_from('<I',g,332)[0]|0x4000)
    if value&65534==776 and c[20]!=2:reply(name,NAME);ret=1
 return g,c,buf,sie,power,ret,events
rng=random.Random(176);results=collections.Counter();paths=set();mismatch=[];cases=[]
for k in range(1344):
 g=bytearray(rng.randbytes(1024));c=bytearray(rng.randbytes(24));buf=rng.randbytes(256);sie=rng.getrandbits(32);power0=rng.randrange(256)
 g[92]=(10,11,12,15,18,19,20,255)[k%8];g[340]=(0,1,255)[k//8%3];g[440]=(0,1,255)[k//24%3];c[20]=k//8%7
 struct.pack_into('<I',c,4,BUF);struct.pack_into('<I',c,8,BUF if k%2 else 0)
 kind,req=((0x80,0),(0,9),(0x80,6),(0x82,0),(0x02,0),(0x02,1),(0x02,3),(0x02,4),(0x81,6))[k//7%9]
 value=(0x100,0x304,0x308,0x309,0x200,0x303,0xffff)[k%7];index=(0,1,2,3,4,5,0x81,0x82,0x83,0x84,0x85)[k//63%11]
 want=(0,1,2,8,40,64,255,65535)[k//9%8];p=bytes((kind,req))+struct.pack('<3H',value,index,want)
 # Explicitly drive config and mode-selection edge matrix.
 if k<192:
  kind,req=0,9;p=bytes((kind,req))+struct.pack('<3H',value,index,want)
 elif k<384:
  kind,req=0x80,6;value=256;want=(8,64,0,255)[k//8%4];p=bytes((kind,req))+struct.pack('<3H',value,index,want)
 elif k<576:
  kind,req=0x82,0;index=(0,1,2,3,4,5,0x81,0x82)[k%8];c[20]=k//8%7;p=bytes((kind,req))+struct.pack('<3H',value,index,want)
 mem={**dict(enumerate(g,G)),**dict(enumerate(c,CTX)),**dict(enumerate(buf,BUF)),**dict(enumerate(p,SETUP)),**b.d.write(SIE,4,sie)}
 eg,ec,eb,es,ep,er,events=model(g,c,buf,p,sie,power0);case=dict(i=k,mode=g[92],state=c[20],request=p.hex());cases.append(case)
 try:
  trace.clear();power=power0;w,wt,wr,wf=b.run(ROOT,False,True,(CTX,SETUP),5,k,1,mem);wa=trace.copy();wp=power
  trace.clear();power=power0;q,qt,qr,qf=b.run(ROOT,True,True,(CTX,SETUP),5,k,1,mem);qa=trace.copy();qp=power
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=mem|w[1];ag=bytes(actual[G+j]for j in range(len(g)));ac=bytes(actual[CTX+j]for j in range(len(c)));ab=bytes(actual[BUF+j]for j in range(len(buf)));a_sie=sum(actual[SIE+j]<<(8*j)for j in range(4))
 if ag!=eg or ac!=ec or ab!=eb or a_sie!=es or wp!=ep or w[0]!=(er,) or wa!=events or q!=w or qa!=wa or qp!=wp:
  mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(ag,eg))if x!=y][:8],stock_model_ctx=[(j,x,y)for j,(x,y)in enumerate(zip(ac,ec))if x!=y][:8],stock_model_buf=[(j,x,y)for j,(x,y)in enumerate(zip(ab,eb))if x!=y][:8],stock_calls=wa,want_calls=events,compiled_calls=qa,compiled_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1])if w[1].get(a)!=q[1].get(a)][:10]));continue
 results['matched']+=1
 for t in wa:results[t[0]+' entries']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C board USB standard hook',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,synthetic_sie_word_only=hex(SIE),endpoint_and_reset_observed_only=True)
(A/'maintainable-usb-standard-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert results['matched']==len(cases)and not mismatch
