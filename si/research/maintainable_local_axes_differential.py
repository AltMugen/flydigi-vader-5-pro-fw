#!/usr/bin/env python3
"""Actual stock local-axis tick vs ordinary compiled C, synthetic RAM only."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;ROOT=0x1e04ed8;SAMPLE=0x1e04e7e;MEAN=0x1e04e62;rng=random.Random(ROOT)
symbols={ROOT:'local_axes_tick_native',SAMPLE:'axis_sample_native',MEAN:'axis_mean_native',0x1e04740:'companion_lx',0x1e04754:'companion_ly',0x1e0476c:'companion_rx',0x1e04780:'companion_ry'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/local_axes_native.o'))),A/'maintainable/refactor/companion_input_refactor.o']
bind={'stock_game':G,**{v:k for k,v in symbols.items()}}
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
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
  assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
def model(g):
 p=bytearray(g);startup=p[14]<32;locked=bool(p[15]);index=p[16]
 if startup:
  p[14]+=1
  if not locked:
   struct.pack_into('<4H',p,658,*([4096]*4))
   struct.pack_into('<4H',p,666,*([2912]*4))
   struct.pack_into('<4H',p,674,*([5280]*4))
 values=[]
 for a in range(4):
  struct.pack_into('<h',p,1152+a*8+2*index,1024)
  samples=struct.unpack_from('<4h',p,1152+a*8)
  mean=int(sum(samples)/4)&65535;values.append(mean)
 p[16]=(index+1)&3
 if startup:
  out=[32768]*4;p[17:21]=bytes([128]*4)
 else:
  for a,value in enumerate(values):
   middle,low,high=[struct.unpack_from('<H',p,off+2*a)[0]for off in (658,666,674)]
   if not locked:
    if value>middle+160 and value>=high+512:struct.pack_into('<H',p,674+2*a,value-512)
    elif value<middle-160 and value+512<=low:struct.pack_into('<H',p,666+2*a,value+512)
  out=[p[945]*257,(255-p[946])*257,p[947]*257,(255-p[948])*257];p[17:21]=bytes(v>>8 for v in out)
 struct.pack_into('<4H',p,650,*out)
 return p
results=collections.Counter();paths=set();mismatch=[];cases=[]
for i,(ticks,locked,index,scenario) in enumerate(itertools.product((0,31,32,255),(0,1),(0,1,2,3),range(8))):
 g=bytearray(rng.randbytes(1200));g[14]=ticks;g[15]=locked;g[16]=index
 for a in range(4):
  center,lo,hi,sample=((4096,2912,5280,1024),(1024,512,1536,1024),(10000,5000,20000,32000),(5000,4000,6000,5500),(5000,4000,6000,4500),(2000,100,4000,-32768),(0,0,65535,32767),(65535,60000,65535,-32768))[scenario]
  struct.pack_into('<H',g,658+2*a,center);struct.pack_into('<H',g,666+2*a,lo);struct.pack_into('<H',g,674+2*a,hi)
  struct.pack_into('<4h',g,1152+8*a,*(sample if a%2 else -sample if sample!=-32768 else 32767 for j in range(4)))
 # meaningful edge input bytes, final output is Main packet at stable ABI.
 for a in range(4):g[945+a]=(0,1,127,128,254,255)[(a+i)%6]
 expected=model(g);mem=dict(enumerate(g,G));case=dict(i=i,ticks=ticks,locked=locked,index=index,scenario=scenario);cases.append(case)
 try:
  w,wt,wr,wf=b.run(ROOT,False,False,(),5,i,0,mem);q,qt,qr,qf=b.run(ROOT,True,True,(),5,i,0,mem)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1]);gg=bytes(actual[G+j]for j in range(len(g)))
 if gg!=bytes(expected) or any(not G<=addr<G+len(g) for addr in w[1]):
  mismatch.append(dict(case=case,kind='stock/model',state_diff=[(k,v,expected[k])for k,v in enumerate(gg)if v!=expected[k]]));continue
 if q!=w:mismatch.append(dict(case=case,kind='compiled observable',stock=w,compiled=q));continue
 results['matched']+=1;results['startup' if ticks<32 else 'steady']+=1
 if ticks>=32 and g[666:682]!=expected[666:682]:results['min/max state changed']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C local-axis state tick',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_input=True,valid_sample_indices_only=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-local-axes-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
