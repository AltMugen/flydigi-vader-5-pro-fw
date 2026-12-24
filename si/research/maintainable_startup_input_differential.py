#!/usr/bin/env python3
"""Actual stock local-axis tick vs ordinary compiled C, synthetic RAM only."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;ROOT=0x1e02e74;RAW=0x1e02e58;GATE=0x1e03db8;DEBOUNCE=0x1e03dc6;COUNTER=0x6a09;PA=0x1e5004;EVENT=0x259e;CHANNEL=0x1e1499c;rng=random.Random(ROOT)
symbols={ROOT:'startup_input_native',RAW:'main_buttons_native',GATE:'startup_gate_native',DEBOUNCE:'strap_debounce_native',0x1e04804:'companion_lt',0x1e04814:'companion_rt'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/startup_input_native.o'))),A/'maintainable/refactor/companion_input_refactor.o']
bind={'stock_game':G,'stock_config':CFG,'stock_strap_counter':COUNTER,'stock_gpio_a':PA,'stock_event_channel':CHANNEL,'stock_event_post':EVENT,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in objs:
 obj=Elf(str(objpath),objpath.read_bytes());raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
 for line in raw.splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=set()
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
 for a,name in symbols.items():
  if name not in by:continue
  def resolve(t):
   if t.name in bind:return bind[t.name],'named RAM/function ABI'
   if t.name=='startup_input_native.map' and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and t.size==16
    addr=0xa00000;b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'immutable compiler-generated map'
   raise AssertionError(t.name)
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,resolve)
  assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;origread=b.read;captured=[];reads=[]
def fixture_read(M,addr,n):
 if addr==PA:
  if n!=4 or reads:raise b.Refusal('unexpected GPIO read')
  reads.append((addr,n,gpio_value));return gpio_value
 return origread(M,addr,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==EVENT:
  captured.append(tuple(R[:4]));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
mapping=(15,14,13,12,2,1,8,3,0,9,4,5,6,7,10,11)
results=collections.Counter();paths=set();mismatch=[];cases=[]
raws=[0,0xffffffff,0x55555555,0xaaaaaaaa]+[1<<i for i in range(32)]+[rng.getrandbits(32)for _ in range(12)]
for i,(raw,count,high) in enumerate(itertools.product(raws,(0,1,16,17,18,255),(0,1))):
 g=bytearray(rng.randbytes(1024));cfg=bytearray(rng.randbytes(120));struct.pack_into('<I',g,949,raw)
 g[966]=(0,127,255)[i%3];g[967]=(255,128,0)[i%3]
 gpio_value=(rng.getrandbits(32)&~(1<<15))|(high<<15)
 expected=bytearray(g);ec=bytearray(cfg)
 mapped=sum(((raw>>j)&1)<<v for j,v in enumerate(mapping))|((raw>>24)&1)<<17|((raw>>27)&1)<<16
 struct.pack_into('<I',expected,288,mapped);expected[12:14]=g[966:968]
 pulse=not high and count>16;new_count=0 if high or pulse else count+1
 if pulse:
  struct.pack_into('<I',ec,96,1);struct.pack_into('<H',expected,152,80);struct.pack_into('<I',expected,500,7)
 want=((CHANNEL,0x40000a,0,0),)if pulse else ()
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),COUNTER:count};case=dict(i=i,raw=raw,count=count,high=high,pulse=pulse);cases.append(case)
 try:
  readings=None;reads.clear();captured.clear();w,wt,wr,wf=b.run(ROOT,False,False,(),5,i,0,mem);wa=tuple(captured);we=tuple(reads)
  reads.clear();captured.clear();q,qt,qr,qf=b.run(ROOT,True,True,(),5,i,0,mem);qa=tuple(captured);qe=tuple(reads)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(exp)))!=bytes(exp)for a,exp in ((G,expected),(CFG,ec))) or actual[COUNTER]!=new_count or wa!=want or we!=((PA,4,gpio_value),):
  mismatch.append(dict(case=case,kind='stock/model',stock_calls=wa,want_calls=want,stock_count=actual[COUNTER],want_count=new_count,ram_diff=[(j,actual[G+j],expected[j])for j in range(len(g))if actual[G+j]!=expected[j]]));continue
 if q!=w or qa!=wa or qe!=we:
  mismatch.append(dict(case=case,kind='compiled observable or ABI',stock=w,compiled=q,stock_calls=wa,compiled_calls=qa));continue
 results['matched']+=1
 if pulse:results['event pulse']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C startup Main input and strap debounce',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_gpio=True,not_actual_event=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-startup-input-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
