#!/usr/bin/env python3
"""Actual original vs complete compiled scoped dispatcher on mixed sequences.
Only synthetic RAM, read-only GPIO fixture values, and observed DMA/event/
storage boundaries. No real device, reset or update boot; no saved image."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect,ast
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
ROOT=0x1e0436e;G=0x7310;CFG=0x2960;TX=0x6a2c;BUF=0x6a4c;RGBBUF=0x6bdc;F=0x600100
CHECK=0x1e03eca;CHUNK=0x1e042fc;UPLOAD=0x1e04824;RGB=0x1e04910;SINK=0x1e0485c
SELECT=0x1e02a42;DEFAULT=0x1e02ac0;HEADER=0x1e02a14;COPY=0x1127a8;CMP=0x1127b0
EXCHANGE=0x1e03f2a;P33=0x1e03e6a;FLAG=0x1e03e86;INIT=0x1e03eac;STAGE=0x1e03ee6;FINISH=0x1e03f02
REPLY=0x1e041e0;MODEL=0x1e042dc;GUARD=0x1e042cc;LOAD=0x1e026fa;READ=0x1e29a7e;WRITE=0x1e29b48
MODE=0x1e04202;SAVE=0x1e0495a;RESET=0x1e041fe;DISCONNECT=0x1e01d38;DELAY=0x1908;EVENT=0x259e;CHANNEL=0x1e1499c;RECORD=27960
PA=0x1e5004;PB=0x1e5044;PC=0x1e5084;rng=random.Random(0x5152)
# Reuse the previously independent pure source models, not their execution
# results. AST extracts only declarations, not fixture runner side effects.
def extract(path,names):
 tree=ast.parse((A/path).read_text());nodes=[x for x in tree.body if isinstance(x,ast.FunctionDef)and x.name in names]
 assert len(nodes)==len(names);exec(compile(ast.Module(body=nodes,type_ignores=[]),path,'exec'),globals())
extract('maintainable_chunk_differential.py',('model_select','model'));chunk_model=model
extract('maintainable_display_differential.py',('expected_bank','model_state'))
tree=ast.parse((A/'maintainable_board_exchange_differential.py').read_text())
pin_node=next(x for x in tree.body if isinstance(x,ast.Assign)and any(isinstance(t,ast.Name)and t.id=='pins' for t in x.targets))
exec(compile(ast.Module(body=[pin_node],type_ignores=[]),'pin-model','exec'),globals())
extract('maintainable_board_exchange_differential.py',('fixture','model'));board_model=model
routes={0x1e3f200:'select_pair_native',0x1e3f600:'identify_route_native',0x1e3f800:'exchange_route_native',0x1e3fa00:'chunk_route_native',0x1e3fc00:'display_frame_native'}
symbols={**routes,ROOT:'board_dispatch_native',MODE:'select_mode_native',SAVE:'save_mode_native',LOAD:'board_load_model_native',MODEL:'board_model_native',CHUNK:'chunk_native',CHECK:'board_checksum_native',0x1e3f100:'display_checksum_native',SELECT:'animation_select_native',DEFAULT:'animation_select_default_native',UPLOAD:'animation_upload_native',RGB:'animation_rgb_upload_native',HEADER:'animation_load_header_native',EXCHANGE:'board_exchange_native',FLAG:'board_flag_update_native',INIT:'board_frame_init_native',STAGE:'board_stage_reply_native',FINISH:'board_finish_reply_native'}
bind={**{v:k for k,v in symbols.items()},'stock_game':G,'stock_config':CFG,'stock_first_bank':CFG+1113,'stock_output_grb':G+1928,'stock_memcpy':COPY,'stock_memcmp':CMP,'stock_memset':0x1127b4,'stock_submit':SINK,'stock_reply_status':REPLY,'stock_model_id':MODEL,'stock_select_guarded':GUARD,'stock_tx_buffer':TX,'stock_gpio_a':PA,'stock_gpio_b':PB,'stock_gpio_c':PC,'stock_p33_flag':P33,'stock_config_read':READ,'stock_config_write':WRITE,'stock_mode_record':RECORD,'stock_event_channel':CHANNEL,'stock_disconnect':DISCONNECT,'stock_delay':DELAY,'stock_reset':RESET,'stock_event_post':EVENT}
objects=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/board_dispatch_select_native.o')))]+[A/'maintainable'/x for x in ('select_pair_native.o','identify_route_native.o','exchange_route_native.o','chunk_route_native.o','chunk_native.o','display_routing_native.o','refactor/lighting_config_abi.o','lighting_native.o','board_exchange_native.o')]
programs={};comparisons=[]
for objpath in objects:
 obj=Elf(str(objpath),objpath.read_bytes());raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None;table=None
 for line in raw.splitlines():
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
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
  allowed,tables=by[name];assert 0 in allowed;assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),sha256=digest(blob)))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e042fc or (t,R[0]) not in ((0x1e04824,0x6a4c),(0x1e04910,0x6bdc)) or R[1]>400:
                    raise Refusal('unproved chunk callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1;exec(source.replace(old,new),b.__dict__)
original=b.execute;origread=b.read;origrom=b.rom_helper;events=[];captured=[];event_trace=[];rom=[]
def take(kind,address):
 if not events:raise b.Refusal('extra input read')
 k,a,v=events.pop(0)
 if (k,a)!=(kind,address):raise b.Refusal('input read order')
 event_trace.append((kind,address,v));return v
def fixture_read(M,addr,n):
 if addr in (PA,PB,PC):
  if n!=4:raise b.Refusal('input fixture width')
  return take('gpio',addr)
 return origread(M,addr,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==P33:R[0]=take('p33',R[0]);return
 if root in (READ,WRITE,RESET,DISCONNECT,DELAY):raise b.Refusal('storage/reset excluded in sequences')
 if root==EVENT:
  if tuple(R[:4]) not in ((CHANNEL,0x400004,0,0),(CHANNEL,0x400007,0,0)):raise b.Refusal('event ABI')
  captured.append((EVENT,*R[:4]));return
 if root in (UPLOAD,RGB):captured.append((root,R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1]))))
 if root==SINK:captured.append((SINK,bytes(M.getbyte(G+1928+i)for i in range(30))));return
 if root in (FINISH,STAGE):
  if not M.stack(R[0]) or (root==STAGE and R[1]!=32):raise b.Refusal('reply ABI')
  captured.append((root,bytes(M.getbyte(R[0]+i)for i in range(32))))
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
def rom_abi(t,R,M,budget):
 if t in (CMP,COPY) and not any(M.stack(v) for v in R[:2]):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.rom_helper=rom_abi
def frame(cmd,payload):
 f=bytearray(32);f[:4]=bytes((0x5a,0xa5,cmd,32));f[4:4+len(payload)]=payload;f[31]=sum(f[2:31])&255
 return f
def reply(cmd,data,tx,g,expected):
 f=frame(cmd,data);pre=bytearray(f);pre[31]=0;expected.append((FINISH,bytes(pre)))
 if struct.unpack_from('<I',g,276)[0]:
  expected.append((STAGE,bytes(f)));tx[:]=f
def next_model(g,c,buf,tx,f,variant):
 g=bytearray(g);c=bytearray(c);buf=bytearray(buf);tx=bytearray(tx);expected=[];ev=[]
 if f[:2]!=bytes((0x5a,0xa5)) or f[3]!=32 or f[31]!=sum(f[2:31])&255:return g,c,buf,tx,expected,ev
 cmd=f[2]
 if cmd==0x23:
  assert g[284] and g[1136]==f[6]
  struct.pack_into('<H',c,4,struct.unpack_from('<H',f,4)[0] or 0x7121);g[682:695]=f[7:20];reply(cmd,bytes((5,0x36)),tx,g,expected)
 elif cmd==0x24:
  if g[92]==18:c[105:107]=g[58:60]
  g[944:968]=f[4:28];ev,buttons,status=fixture(variant);c,tx,pre,complete,_=board_model(g,c,tx,buttons,status);expected.append((FINISH,pre))
  if struct.unpack_from('<I',g,276)[0]:expected.append((STAGE,complete))
 elif cmd==0x32:
  g,c,ok,_=model_state(g,c,f,32)
  if ok:reply(cmd,bytes((1,)),tx,g,expected)
 elif cmd in (0x31,0x33):
  off,ptr,cap,cb=(60,BUF,400,UPLOAD)if cmd==0x31 else (76,RGBBUF,100,RGB)
  used=struct.unpack_from('<H',c,off+8)[0];n=f[6];seq=f[4];total=f[5];want=255
  if total and 1<=n<=24 and seq==c[off+6] and used+n<=cap:
   start=ptr-BUF;buf[start+used:start+used+n]=f[7:7+n];used+=n;c[off+6]=(seq+1)&255;struct.pack_into('<H',c,off+8,used);want=seq
   if c[off+6]>=total:
    data=bytes(buf[start:start+used]);expected.append((cb,ptr,used,data));g,c,sink=chunk_model(g,c,data,cb,(ptr,used))
    expected.extend((SINK,x)for x in sink);c[off+6]=0;struct.pack_into('<H',c,off+8,0)
  else:c[off+6]=0;struct.pack_into('<H',c,off+8,0)
  reply(cmd,bytes((want,)),tx,g,expected)
 elif cmd==0x20:
  assert f[4] in (1,2,4) and f[5]==1
  reply(cmd,bytes((1,)),tx,g,expected);g[61]=0
  if not struct.unpack_from('<I',g,500)[0] or g[348] and not g[224]&1:
   if f[4]==4:
    g[92]=20;g[1326:1328]=bytes((1,1));g[97]=g[512]=1;struct.pack_into('<I',g,500,1);expected.append((EVENT,CHANNEL,0x400004,0,0))
   else:
    g[92]=18 if f[4]==1 else 19;g[61]=1;g[97]=17;g[512]=1;struct.pack_into('<I',g,500,3);struct.pack_into('<I',g,360,struct.unpack_from('<I',g,360)[0]|0x10000);expected.append((EVENT,CHANNEL,0x400007,0,0))
 elif cmd==0x22:
  assert f[4]!=2;reply(cmd,bytes((1,)),tx,g,expected)
 return g,c,buf,tx,expected,ev
results=collections.Counter();paths=set();cases=[];mismatches=[]
for variant in range(12):
 g=bytearray(rng.randbytes(7452));c=bytearray(rng.randbytes(8153));buf=bytearray(rng.randbytes(568));tx=bytearray(rng.randbytes(32))
 g[284]=1;g[1136]=(128,144,145)[variant%3];g[9]=variant%2*5;g[92]=10;g[348]=variant%2;g[224]=variant%3;g[280]=0
 struct.pack_into('<I',g,276,variant%2);struct.pack_into('<I',g,328,0);struct.pack_into('<I',g,500,0);struct.pack_into('<I',g,1964,variant%2);struct.pack_into('<I',c,96,0)
 for off,ptr,cap,cb in ((60,BUF,400,UPLOAD),(76,RGBBUF,100,RGB)):
  struct.pack_into('<IHB',c,off,ptr,cap,0);struct.pack_into('<H',c,off+8,0);struct.pack_into('<I',c,off+12,cb)
 # Synthetic data only, same-length 320B bank and 30B color fixture.
 bank=rng.randbytes(320);colors=rng.randbytes(30)
 seq=[frame(0x23,bytes((0,0,g[1136]))+rng.randbytes(13)),frame(0x20,bytes((variant%2+1,1))),frame(0x24,rng.randbytes(24)),frame(0x22,bytes((1,)))]
 seq.append(frame(0x31,bytes((7,14,24))+bank[:24])) # out-of-order reset
 seq.append(frame(0x33,bytes((0,2,24))+colors[:24]))
 for k in range(14):
  data=bank[k*24:(k+1)*24];seq.append(frame(0x31,bytes((k,14,len(data)))+data))
  if k==3:seq.append(frame(0x32,bytes((1,0,1,0,2))))
  if k==6:
   broken=frame(0x31,bytes((7,14,24))+bank[168:192]);broken[31]^=1;seq.append(broken)
  if k==9:seq.append(frame(0x24,rng.randbytes(24)))
  if k==11:seq.append(frame(0x33,bytes((1,2,6))+colors[24:]))
 seq+= [frame(0x32,bytes((1,1,1,0,2))),frame(0x24,rng.randbytes(24))]
 for k,f in enumerate(seq):
  case=dict(sequence=variant,step=k,command=hex(f[2]));cases.append(case)
  eg,ec,eb,et,want,ev=next_model(g,c,buf,tx,f,variant)
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CFG)),**dict(enumerate(buf,BUF)),**dict(enumerate(tx,TX)),**dict(enumerate(f,F))}
  try:
   events[:]=ev;captured.clear();event_trace.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(F,32),5,k,0,mem);assert not events;wa=tuple(captured);we=tuple(event_trace);wx=tuple(rom)
   events[:]=ev;captured.clear();event_trace.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(F,32),5,k,0,mem);assert not events;qa=tuple(captured);qe=tuple(event_trace);qx=tuple(rom)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;break
  actual=dict(mem);actual.update(w[1])
  if any(bytes(actual[a+j]for j in range(len(expected)))!=bytes(expected)for a,expected in ((G,eg),(CFG,ec),(BUF,eb),(TX,et))) or wa!=tuple(want):
   mismatches.append(dict(case=case,kind='stock/model',stock_calls=repr(wa),want_calls=repr(want)));break
  if q!=w or qa!=wa or qe!=we or qx!=wx:
   mismatches.append(dict(case=case,kind='compiled observable or ABI',stock_calls=repr(wa),compiled_calls=repr(qa),stock_rom=repr(wx),compiled_rom=repr(qx)));break
  results['matched frames']+=1;results['cmd '+hex(f[2])]+=1;paths.update(p for f,p in wf)
  # Carry actual proved post-state (not independent reset). Reject any
  # observable writes outside the four explicitly retained RAM regions.
  ranges=((G,len(g)),(CFG,len(c)),(BUF,len(buf)),(TX,len(tx)))
  if any(not any(a<=addr<a+n for a,n in ranges) for addr in w[1]):
   mismatches.append(dict(case=case,kind='unmodelled visible state delta'));break
  g,c,buf,tx=(bytearray(actual[a+j]for j in range(n))for a,n in ranges)
 else:results['matched sequences']+=1
report=dict(candidate='source-only natural C common dispatcher, actual interleaved pure-memory sequences',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatches,cases=cases,not_actual_io=True,storage_and_reset_excluded=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-interleaved-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatches[:2])
if results['matched sequences']!=12:raise SystemExit(1)
