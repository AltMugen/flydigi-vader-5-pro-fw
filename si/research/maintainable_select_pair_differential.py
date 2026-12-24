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
SELECT=0x1e04202;SAVE=0x1e0495a;REPLY=0x1e041e0;WRITE=0x1e29b48;RESET=0x1e041fe;DISCONNECT=0x1e01d38;DELAY=0x1908;EVENT=0x259e;CHANNEL=0x1e1499c;RECORD=27960
symbols={SELECT:'select_mode_native',SAVE:'save_mode_native',ROOT:'select_pair_native',EXCHANGE:'board_exchange_native',FLAG:'board_flag_update_native',INIT:'board_frame_init_native',CHECK:'board_checksum_native',STAGE:'board_stage_reply_native',FINISH:'board_finish_reply_native',0x1e3f500:'active_low'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/select_pair_native.o'))),A/'maintainable/board_exchange_native.o']
bind={'stock_mode_record':RECORD,'stock_event_channel':CHANNEL,'stock_reply_status':REPLY,'stock_disconnect':DISCONNECT,'stock_delay':DELAY,'stock_reset':RESET,'stock_config_write':WRITE,'stock_event_post':EVENT,'stock_game':G,'stock_config':CFG,'stock_tx_buffer':TX,'stock_gpio_a':PA,'stock_gpio_b':PB,'stock_gpio_c':PC,'stock_p33_flag':P33,'stock_memcpy':0x1127a8,'stock_memset':0x1127b4,**{v:k for k,v in symbols.items()}}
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
 if root==WRITE:
  if tuple(R[:3])!=(121,RECORD,4):raise b.Refusal('mode record ABI')
  captured.append((WRITE,121,RECORD,4,bytes(M.getbyte(RECORD+i)for i in range(4)).hex()))
  R[0]=0;return
 if root in (RESET,DISCONNECT,DELAY,EVENT):
  count={RESET:0,DISCONNECT:0,DELAY:1,EVENT:4}[root]
  captured.append((root,*R[:count]));return
 if root==REPLY:captured.append((REPLY,*R[:2]))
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
fixtures=list(itertools.product((0x20,),range(7),(0,1,2,3),(0,1),(0,1),(0,1),(0,1),(0,)))
fixtures += list(itertools.product((0x22,),range(4),(0,),(0,),(0,1),(0,),(0,1),(0,)))
fixtures += [(0x20,1,2,0,1,0,1,bad)for bad in range(1,7)]
for cmd,group,action,pending,connected,link,gate,bad in fixtures:
 g=bytearray(rng.randbytes(1500));cfg=bytearray(rng.randbytes(120));tx=bytearray(rng.randbytes(32));record=bytearray(rng.randbytes(4))
 i=len(cases);struct.pack_into('<I',g,276,gate);struct.pack_into('<I',g,500,pending)
 struct.pack_into('<I',g,328,0);g[348]=connected;g[224]=link;g[440]=connected
 f=bytearray(rng.randbytes(32));f[:6]=bytes((0x5a,0xa5,cmd,32,group,action));f[31]=sum(f[2:31])&255
 length=31 if bad==1 else 32
 if bad==2:f[0]^=1
 if bad==3:f[1]^=1
 if bad==4:f[3]^=1
 if bad==5:f[31]^=1
 if bad==6:f[2]=0xee;f[31]=sum(f[2:31])&255
 eg=bytearray(g);et=bytearray(tx);er=bytearray(record);want=[]
 if not bad:
  want.append((REPLY,cmd,1));reply=bytearray(32);reply[:5]=bytes((0x5a,0xa5,cmd,32,1));want.append((FINISH,reply.hex()));reply[31]=sum(reply[2:31])&255
  if gate:want.append((STAGE,reply.hex()));et[:]=reply
  reset=False
  if cmd==0x22:reset=group==2
  elif group in (1,2,4) and action in (1,2):
   eg[61]=0
   if not pending or connected and not link:
    if group==4:
     eg[92]=20;eg[1326:1328]=bytes((1,1));eg[97]=eg[512]=1;struct.pack_into('<I',eg,500,1)
     want.append((EVENT,CHANNEL,0x400004,0,0))
    else:
     eg[92]=18 if group==1 else 19;eg[61]=1
     if action==2:reset=True
     else:
      struct.pack_into('<I',eg,360,struct.unpack_from('<I',eg,360)[0]|0x10000);eg[97]=17;eg[512]=1;struct.pack_into('<I',eg,500,3)
      want.append((EVENT,CHANNEL,0x400007,0,0))
  elif group==5 and connected:eg[496]=1
  if reset:
   if connected:want.extend(((DISCONNECT,),(DELAY,1)))
   er[0]=0x53;er[1]=eg[92];er[3]=1
   want.extend(((WRITE,121,RECORD,4,er.hex()),(RESET,)))
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(tx,TX)),**dict(enumerate(record,RECORD)),**dict(enumerate(f,F))};case=dict(i=i,cmd=cmd,group=group,action=action,pending=pending,connected=connected,link=link,gate=gate,bad=bad);cases.append(case)
 try:
  captured.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(F,length),5,i,0,mem);wa=tuple(captured);wx=tuple(rom)
  captured.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(F,length),5,i,0,mem);qa=tuple(captured);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(expected)))!=bytes(expected)for a,expected in ((G,eg),(CFG,cfg),(TX,et),(RECORD,er))) or wa!=tuple(want) or wx:
  mismatch.append(dict(case=case,kind='stock/model',stock_calls=wa,want_calls=want,stock_rom=wx));continue
 if q!=w or qa!=wa or qx!=wx:
  mismatch.append(dict(case=case,kind='compiled observable or ABI',stock_calls=wa,compiled_calls=qa,stock_rom=wx,compiled_rom=qx));continue
 results['matched']+=1;results['bad frame' if bad else 'actual staged packet'if gate else 'reply gate disabled']+=1
 if not bad:results['select' if cmd==0x20 else 'pair']+=1
 if any(c[0]==RESET for c in wa):results['reset boundary']+=1
 if any(c[0]==EVENT for c in wa):results['event boundary']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C scoped select/pair',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_storage=True,not_actual_reset=True,excluded='active select group3 boot/update path',scoped_commands=[32,34])
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-select-pair-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
