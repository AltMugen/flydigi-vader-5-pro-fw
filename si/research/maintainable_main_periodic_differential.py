"""Scoped user_main periodic tail, original live-frame entry/stop and actual
compiled C. A second original instruction interpreter independently checks
individual block outputs; external radio/GPIO are synthetic only."""
import pathlib,sys,os,json,random,collections,re,subprocess,inspect,struct
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
sys.path.insert(0,str(D/'recovered/si-readable/tests'));import differential_service as legacy
G=0x7310;ROOT=0x1e0a76e;START=0x1e0a938;STOP=0x1e0ac2a;GPIO=0x1e5004
PROBE=0x1e04a1a;RESTART=0x1e04a2e;DISCONNECT=0x1e01d38;CONNECT=0x1e21c3e
symbols={ROOT:'main_periodic_tail_native',0x1e44000:'main_indicator_native',0x1e44200:'main_reconnect_native',0x1e44400:'main_charge_native',0x1e44600:'main_slow_native',0x1e44800:'indicator_toggle'}
bind={'stock_game':G,'stock_charge_gpio':GPIO,'stock_indicator_probe':PROBE,'stock_discovery_restart':RESTART,'stock_disconnect':DISCONNECT,'stock_connect_peer':CONNECT,**{v:k for k,v in symbols.items()}}
path=A/'maintainable/main_periodic_native.o';obj=Elf(str(path),path.read_bytes());by={};active=None;table=None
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
programs={};comparisons=[]
for a,name in symbols.items():
 if name not in by:continue
 blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));allowed,tables=by[name];assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
 n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),compiled_sha256=digest(blob),relocations=rr))
assert ROOT in programs
base=b.bodies;stock=base(ROOT,False)
stock_interior=b.Program(stock.blob,stock.base,START-stock.base,stock.allowed,stock.tables)
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 if root==ROOT and not compiled:return stock_interior
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute);needle='    while budget[0]>0:\n';assert source.count(needle)==1
source=source.replace(needle,needle+'        if root==0x1e0a76e and not compiled and program.base+pc==0x1e0ac2a:\n            stops.append(program.base+pc);return\n')
b.stops=[];exec(source,b.__dict__)
orig=b.execute;origread=b.read;trace=[];gpio_reads=[]
def fixture_read(M,a,n):
 if isinstance(M,dict):return sum(M.get(a+i,legacy.raw[a+i-legacy.BASE] if legacy.BASE<=a+i<legacy.BASE+len(legacy.raw) else 0)<<(8*i) for i in range(n))
 if a==GPIO:
  assert n==4;gpio_reads.append((a,n,gpio<<8));return gpio<<8
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==PROBE:trace.append(1);return
 if root==DISCONNECT:trace.append(2);return
 if root==RESTART:
  trace.append(3);M.update(b.d.write(G+328,4,b.read(M,G+328,4)&~(1<<20)));return
 if root==CONNECT:
  assert M.stack(R[0]) and R[1]==1000
  trace.extend([4]+[M.getbyte(R[0]+j)for j in range(6)]+[R[1]&255,(R[1]>>8)&255]);return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
rng=random.Random(172);results=collections.Counter();paths=set();mismatch=[];cases=[]
for k in range(768):
 g,gpio=legacy.sample(rng,0)
 # Explicitly exercise reconnect state transitions and every slow threshold.
 if k<192:
  g[92]=18;g[97]=0;g[102]=k%4;g[105]=(0,1,39,255)[k//4%4];struct.pack_into('<H',g,218,(0,1,2)[k//16%3]);g[104]=k//48%3
 if 192<=k<384:
  struct.pack_into('<I',g,500,(2,4)[k%2]);g[56]=9;struct.pack_into('<H',g,158,(0,99,199,599,600,65535)[k//2%6]);g[512]=k//12%2;g[440]=k//24%2;g[99]=k//48%2
 mem=dict(enumerate(g,G));case=dict(i=k,mode=g[92],pending=struct.unpack_from('<I',g,500)[0],reconnect=g[102],gpio=gpio);cases.append(case)
 # Two independent stock interpreters; old interpreter uses each verified
 # block boundary and independent call-trace format.
 expected=bytes(g);want=bytearray()
 for block in range(4):
  expected,tr=legacy.run(block,expected,gpio);want.extend(tr)
 try:
  M=b.Mem(5,k,mem);sp=b.d.SP-44;M.stack_alloc(sp,b.d.SP);M.update(b.d.write(sp,4,sp+36));R=b.Registers([0]*16+[sp]);R[13]=G
  footprint=set();trace.clear();gpio_reads.clear();b.stops.clear();b.execute(ROOT,False,True,R,M,[12000],[],footprint);assert b.stops==[STOP]
  w=M.diff();wa=bytes(trace);wr=tuple(gpio_reads)
  trace.clear();gpio_reads.clear();q,qt,qr,qf=b.run(ROOT,True,True,(),5,k,0,mem);qa=bytes(trace);qe=tuple(gpio_reads)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=mem|w;wg=bytes(actual[G+j]for j in range(len(g)))
 if wg!=expected or wa!=want or q[1]!=w or qa!=wa or qe!=wr:
  mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(wg,expected))if x!=y][:10],stock_calls=wa.hex(),want_calls=want.hex(),compiled_calls=qa.hex(),compiled_diff=[(hex(a),w.get(a),q[1].get(a))for a in set(w)|set(q[1])if w.get(a)!=q[1].get(a)][:10]));continue
 results['matched']+=1;results['GPIO read fixture']+=len(wr);cursor=0
 while cursor<len(wa):
  tag=wa[cursor];assert tag in (1,2,3,4)
  results[{1:'indicator entry',2:'disconnect entry',3:'restart entry',4:'connect peer entry'}[tag]]+=1
  cursor+=9 if tag==4 else 1
 paths.update(p for f,p in footprint)
report=dict(candidate='source-only natural C main periodic software tail',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_live_frame_start=hex(START),stock_stop=hex(STOP),not_whole_task=True,not_actual_io=True)
(A/'maintainable-main-periodic-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert results['matched']==len(cases)and not mismatch
