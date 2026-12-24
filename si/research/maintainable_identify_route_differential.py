#!/usr/bin/env python3
"""Actual natural C physical-status packet with explicit sampled input trace.
No MMIO or physical GPIO/P33 access. The only external input is fixture reads
at three exact GPIO addresses and two P33-call return boundaries."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;TX=0x6a2c;EXCHANGE=0x1e03f2a;ROOT=0x1e0436e;F=0x600100;P33=0x1e03e6a;FLAG=0x1e03e86;INIT=0x1e03eac;CHECK=0x1e03eca;STAGE=0x1e03ee6;FINISH=0x1e03f02
PA=0x1e5004;PB=0x1e5044;PC=0x1e5084;rng=random.Random(ROOT)
# Independent source-to-wire pin table from stock decoder and recovered board.c.
pins=[(PA,3,0),(PA,1,1),(PA,5,2),(PA,6,3),(PB,11,4),(PB,6,5),(PB,2,6),(PB,7,7),(PB,9,8),(PB,1,9),(PB,3,10),(PB,5,11),(PC,0,14),(PC,7,15),(PA,12,16),(PB,4,17),(PA,13,18),(PA,0,19),(PA,7,20),(PC,6,21),(PC,1,22),(PB,8,23),(PA,4,24),(PA,2,25)]
def fixture(variant):
 events=[];buttons=0
 stable={p:rng.getrandbits(32)for p in (PA,PB,PC)}
 for i,(p,pin,bit) in enumerate(pins):
  if i==12:
   for ch,bit2 in ((1,12),(0,13)):
    val=(variant>>ch)&1;events.append(('p33',ch,val));buttons|=(not val)<<bit2
  val=0xffffffff if variant==0 else 0 if variant==1 else (stable[p] if variant%2==0 else rng.getrandbits(32))
  if not val&(1<<pin):buttons|=1<<bit
  events.append(('gpio',p,val))
 val=0 if variant%3==0 else 1<<8;events.append(('gpio',PA,val));status=1
 if val&(1<<8):
  val=(1<<9)if variant%3==1 else 0;events.append(('gpio',PA,val));status=0 if val&(1<<9)else 2
 return events,buttons,status
def model(g,cfg,tx,buttons,status):
 c=bytearray(cfg);out=bytearray(tx);flags=struct.unpack_from('<I',g,328)[0]
 if flags&0x2000:c[92]=1
 elif c[92]==1:c[92]=0
 link=1 if g[348] and not g[224]&1 else(flags>>6)&2
 f=bytearray(32);f[:4]=bytes((0x5a,0xa5,0x24,32));f[4]=(0x10 if flags&128 else 0x30)|(c[92]&15);struct.pack_into('<I',f,5,buttons);f[9]=status;f[10]=link;f[12:14]=c[105:107]
 before=bytes(f);f[31]=sum(f[2:31])&255
 gate=bool(struct.unpack_from('<I',g,276)[0])
 if gate:out[:32]=f
 return c,out,before,bytes(f),0 if gate else 4
LOAD=0x1e026fa;MODEL=0x1e042dc;READ=0x1e29a7e;WRITE=0x1e29b48
symbols={LOAD:'board_load_model_native',MODEL:'board_model_native',ROOT:'identify_route_native',EXCHANGE:'board_exchange_native',FLAG:'board_flag_update_native',INIT:'board_frame_init_native',CHECK:'board_checksum_native',STAGE:'board_stage_reply_native',FINISH:'board_finish_reply_native',0x1e3f500:'active_low'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/identify_route_native.o'))),A/'maintainable/board_exchange_native.o']
bind={'stock_config_read':READ,'stock_config_write':WRITE,'stock_game':G,'stock_config':CFG,'stock_tx_buffer':TX,'stock_gpio_a':PA,'stock_gpio_b':PB,'stock_gpio_c':PC,'stock_p33_flag':P33,'stock_memcpy':0x1127a8,'stock_memset':0x1127b4,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in objs:
 obj=Elf(str(objpath),objpath.read_bytes())
 raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
 for line in raw.splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=set()
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
 for a,name in symbols.items():
  if name not in by:continue
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function/input fixture ABI'))
  assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
  r=dict(root=hex(a),symbol=name,compiler_size=len(blob),compiled_sha256=digest(blob),relocations=rr)
  if a!=0x1e3f500:
   n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n);r.update(stock_size=n,direct_exact=blob==st)
  comparisons.append(r)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;origread=b.read;origrom=b.rom_helper;events=[];captured=[];event_trace=[];rom=[]
def take(kind,address):
 if not events:raise b.Refusal('extra input read')
 k,a,v=events.pop(0)
 if (k,a)!=(kind,address):raise b.Refusal(f'input read order {kind} {address:x} != {k} {a:x}')
 event_trace.append((kind,address,v));return v
def fixture_read(M,addr,n):
 if addr in (PA,PB,PC):
  if n!=4:raise b.Refusal('input fixture width')
  return take('gpio',addr)
 return origread(M,addr,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (READ,WRITE):
  if tuple(R[:3])!=(21,G+1120,32):raise b.Refusal('model record ABI')
  if root==READ:
   captured.append((READ,21,G+1120,32))
   if fixture_length==32:
    M.update(dict(enumerate(fixture_record,G+1120)))
   R[0]=fixture_length&0xffffffff
  else:
   captured.append((WRITE,21,G+1120,32,bytes(M.getbyte(G+1120+i)for i in range(32)).hex()))
   R[0]=fixture_write_result&0xffffffff
  return
 if root==P33:
  # Boundary return is fixture data, not a P33 implementation.
  R[0]=take('p33',R[0]);return
 if root in (FINISH,STAGE):
  if not M.stack(R[0]):raise b.Refusal('reply frame local pointer ABI')
  if root==STAGE and R[1]!=32:raise b.Refusal('staging length ABI')
  captured.append((root,bytes(M.getbyte(R[0]+i)for i in range(32)).hex()))
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
def rom_abi(t,R,M,budget):
 if t==0x1127a8 and not (M.stack(R[0]) or M.stack(R[1])):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.rom_helper=rom_abi
results=collections.Counter();paths=set();mismatch=[];cases=[]
fixtures=list(itertools.product((0,1),(0,128,145,146),(0,128,145,146),(0,1),(0,1),(0,)))
fixtures += [(0,128,145,1,1,bad)for bad in range(1,7)]
for loaded,cached,model_id,read_ok,gate,bad in fixtures:
 g=bytearray(rng.randbytes(1200));cfg=bytearray(rng.randbytes(120));tx=bytearray(rng.randbytes(32))
 i=len(cases);g[284]=loaded;g[1136]=cached;struct.pack_into('<I',g,276,gate)
 fixture_record=bytearray(rng.randbytes(32));fixture_record[16]=cached
 fixture_length=32 if read_ok else -1;fixture_write_result=32 if i%2 else -1
 f=bytearray(rng.randbytes(32));f[:4]=bytes((0x5a,0xa5,0x23,32));struct.pack_into('<H',f,4,0 if i%2 else 0x7228);f[6]=model_id;f[31]=sum(f[2:31])&255
 length=31 if bad==1 else 32
 if bad==2:f[0]^=1
 if bad==3:f[1]^=1
 if bad==4:f[3]^=1
 if bad==5:f[31]^=1
 if bad==6:f[2]=0xee;f[31]=sum(f[2:31])&255
 eg=bytearray(g);ec=bytearray(cfg);et=bytearray(tx);want=[];expect_rom=[]
 if not bad:
  version=struct.unpack_from('<H',f,4)[0] or 0x7121;struct.pack_into('<H',ec,4,version)
  if model_id<146:
   if not loaded:
    want.append((READ,21,G+1120,32))
    eg[1120:1152]=fixture_record if read_ok else bytes(32)
    if not read_ok or eg[1136]>=146:eg[1136]=128
    eg[284]=1
   if eg[1136]!=model_id:
    eg[1136]=model_id;want.append((WRITE,21,G+1120,32,bytes(eg[1120:1152]).hex()))
  eg[682:695]=f[7:20];expect_rom.append((0x1127a8,G+682,F+7,13))
  reply=bytearray(32);reply[:7]=bytes((0x5a,0xa5,0x23,32,5,0x36,0))
  want.append((FINISH,reply.hex()));reply[31]=sum(reply[2:31])&255
  if gate:want.append((STAGE,reply.hex()));et[:]=reply
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(tx,TX)),**dict(enumerate(f,F))};case=dict(i=i,loaded=loaded,cached=cached,requested=model_id,read_ok=read_ok,gate=gate,bad=bad);cases.append(case)
 try:
  captured.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(F,length),5,i,0,mem);wa=tuple(captured);wx=tuple(rom)
  captured.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(F,length),5,i,0,mem);qa=tuple(captured);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(expected)))!=bytes(expected)for a,expected in ((G,eg),(CFG,ec),(TX,et))) or wa!=tuple(want) or wx!=tuple(expect_rom):
  mismatch.append(dict(case=case,kind='stock/model',stock_calls=wa,want_calls=want,stock_rom=wx,expected_rom=expect_rom));continue
 if q!=w or qa!=wa or qx!=wx:
  mismatch.append(dict(case=case,kind='compiled observable or ABI',stock_calls=wa,compiled_calls=qa,stock_rom=wx,compiled_rom=qx));continue
 results['matched']+=1;results['bad frame' if bad else 'actual staged packet'if gate else 'reply gate disabled']+=1
 if any(c[0]==READ for c in wa):results['config read boundary']+=1
 if any(c[0]==WRITE for c in wa):results['config write boundary']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C scoped identify route',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_storage=True,scoped_command=35)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-identify-route-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
