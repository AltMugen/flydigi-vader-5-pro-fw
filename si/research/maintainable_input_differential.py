#!/usr/bin/env python3
"""Actual stock and compiled C against independent signed-axis state model, synthetic data only."""
import pathlib,sys,os,json,random,collections,struct,math
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent
sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
ROOT=0x1e079cc;G=0x7310;rng=random.Random(ROOT)
# Independently compiled natural C with named RAM ABI.
from pi32 import Elf,relocate,digest
import subprocess,re
objpath=A/'maintainable/input_native.o';obj=Elf(str(objpath),objpath.read_bytes())
symbols={ROOT:'analog_normalize_native',0x1e07964:'analog_magnitude_native',0x1e079b8:'analog_clamp_native'}
bind={'stock_game':G,'analog_magnitude_native':0x1e07964,'analog_clamp_native':0x1e079b8}
raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
for line in raw.splitlines():
 if line.startswith('Disassembly of section '):
  name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
  if active:by[active]=set()
  continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
programs={};comparisons=[]
for a,name in symbols.items():
 sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
 assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
 n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
 comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
def clamp(v):return max(-127,min(127,v))
def model(g,axis,x,y):
 out=bytearray(g);a=0xbb0+axis;m=math.isqrt(x*x+y*y);div=max(m,115);m=m*128//115 if m<=115 else 127
 nx=b.trunc(x*128,div);ny=b.trunc(y*128,div);dx=dy=dm=0
 if m>=31:
  scale=m*168-5040;den=m*128
  dx=b.trunc(nx*scale,den);dy=b.trunc(ny*scale,den);dm=math.isqrt(dx*dx+dy*dy)
 for o,v in zip([0,3,6,9,12,15],[nx,ny,m,dx,dy,dm]):out[a+o]=clamp(v)&255
 return out
results=collections.Counter();paths=set();recpaths=set();mismatch=[];cases=[]
values=[-128,-127,-115,-114,-31,-30,-28,-1,0,1,28,30,31,114,115,127]
for i,(x,y) in enumerate((x,y)for x in values for y in values):
 axis=i%3;g=bytearray(rng.randbytes(3200));g[0xbb0+axis]=x&255;g[0xbb3+axis]=y&255
 expected=model(g,axis,x,y);mem=dict(enumerate(g,G));args=(axis,);case=dict(i=i,axis=axis,x=x,y=y);cases.append(case)
 try:w,wt,wr,wf=b.run(ROOT,False,False,args,5,i,0,mem)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['stock refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)))
 if gg!=bytes(expected):
  mismatch.append(dict(case=case,kind='stock/model',different=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y]));continue
 results['stock independent model pass']+=1
 for closure in (False,True):
  try:q,qt,qr,qf=b.run(ROOT,True,closure,args,5,i,0,mem)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[('recursive'if closure else 'isolated')+' refusal:'+str(ex)]+=1;continue
  if q!=w:mismatch.append(dict(case=case,kind='canonical C closure='+str(closure),expected=w,actual=q));continue
  results['recursive matched'if closure else 'isolated matched']+=1;(recpaths if closure else paths).update(p for f,p in wf)
report=dict(candidate='source-only natural C module',compiler_comparisons=comparisons,root=hex(ROOT),tests=len(cases),results=results,stock_instruction_path_union=len(paths),compiled_closure_stock_path_union=len(recpaths),mismatches=mismatch,cases=cases,not_actual_input=True,return_value_not_observable=True)
(A/'maintainable-input-differential.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases')else len(v)for k,v in report.items()});print(mismatch[:3])
