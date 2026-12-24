#!/usr/bin/env python3
"""Actual natural C amplitude state, update and override against independent
model. Stock local output is genuine RTS; compare its call ABI and no writes."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;MAP=0x1e051fc;UPDATE=0x1e0535c;OVERRIDE=0x1e0540e;SINK=0x1e0c8d2;rng=random.Random(MAP)
def mapmodel(g,side,v):
 out=bytearray(g);profile=g[34];latch=28+side;active=304+4*side;lo=35+2*side
 if profile==0:
  out[latch]=out[lo]=out[lo+1]=0;return 0,out
 profiles={0x60:(25,128,103,178,153),0x90:(25,191,166,204,153),0xb8:(51,254,203,204,204),0xe0:(76,255,179,255,204)}
 if profile not in profiles:return side,out
 mn,mx,scale,left,right=profiles[profile];out[lo]=mn;out[lo+1]=mx
 if not g[latch]:
  if g[active]:return mn+(v*scale)//255,out
  out[latch]=5 if side else 10
 return (right if side else left),out
def updatemodel(g,left,right):
 out=bytearray(g);out[58:60]=bytes(2)
 if not out[34]:
  out[32:34]=out[28:30]=bytes(2);return out,(0,0)
 for side,v in enumerate((left,right)):
  active=304+4*side
  amp=0
  if v:
   amp,out=mapmodel(out,side,v);out[32+side]=v;out[active]=1
  else:
   if out[active]:amp,out=mapmodel(out,side,out[32+side])
   out[32+side]=0
  out[58+side]=amp
 return out,tuple(out[58:60])
def overridemodel(g,v):
 out=bytearray(g);out[312]=int(bool(v))
 if v:
  out[30:32]=bytes([100,100]);out[32:34]=bytes([v,v]);return updatemodel(out,v,v)
 for off in (30,31,58,59,32,33,304,308):out[off]=0
 return out,(0,0)
symbols={MAP:'rumble_map_native',UPDATE:'rumble_update_native',OVERRIDE:'rumble_override_native',SINK:'rumble_output_noop_native'}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/rumble_native.o')))
paths=[objpath]
if os.environ.get('MAINTAINABLE_SINK_OBJECT'):paths.append(pathlib.Path(os.environ['MAINTAINABLE_SINK_OBJECT']))
bind={'stock_game':G,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in paths:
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
original=b.execute;capture=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SINK:capture.append(tuple(R[:2]))
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=boundary
results=collections.Counter();paths=collections.defaultdict(set);mismatch=[];cases=[]
def check(root,args,g,expected,value,sink,case):
 i=len(cases);cases.append(case);mem=dict(enumerate(g,G))
 try:
  capture.clear();w,wt,wr,wf=b.run(root,False,False,args,5,i,1,mem);ws=tuple(capture)
  capture.clear();q,qt,qr,qf=b.run(root,True,True,args,5,i,1,mem);qs=tuple(capture)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;return
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)))
 if gg!=bytes(expected) or w[0]!=(value,) or ws!=sink:mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],ret=w[0],expected_ret=value,sink=ws,expected_sink=sink));return
 results[hex(root)+' stock model matched']+=1
 if q!=w:mismatch.append(dict(case=case,kind='compiled observable',stock=w,compiled=q));return
 results[hex(root)+' compiled observable matched']+=1
 if ws!=qs:mismatch.append(dict(case=case,kind='local RTS call argument mismatch',stock=ws,compiled=qs));return
 results[hex(root)+' compiled full ABI matched']+=1;paths[root].update(p for f,p in wf)
for side,profile,latch,state,v in itertools.product((0,1),(0,0x60,0x90,0xb8,0xe0,1,255),(0,1),(0,1),(0,1,63,127,128,191,254,255)):
 g=bytearray(rng.randbytes(400));g[34]=profile;g[28+side]=latch;g[304+side*4]=state
 ret,expect=mapmodel(g,side,v);check(MAP,(side,v),g,expect,ret,(),dict(root=hex(MAP),side=side,profile=profile,latch=latch,state=state,v=v))
for profile,variant in itertools.product((0,0x60,0x90,0xb8,0xe0,1,255),range(16)):
 g=bytearray(rng.randbytes(400));g[34]=profile;g[28]=int(bool(variant&1));g[29]=int(bool(variant&2));g[304]=int(bool(variant&4));g[308]=int(bool(variant&8))
 left=(0,1,127,255)[variant%4];right=(0,1,127,255)[variant//4]
 expect,sink=updatemodel(g,left,right);check(UPDATE,(left,right),g,expect,sink[0],(sink,),dict(root=hex(UPDATE),profile=profile,variant=variant,left=left,right=right))
 for v in (0,128):
  expect,sink=overridemodel(g,v);check(OVERRIDE,(v,),g,expect,sink[0],(sink,),dict(root=hex(OVERRIDE),profile=profile,variant=variant,v=v))
report=dict(candidate='source-only natural C module',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),stock_total_bytes=sum(x['stock_size']for x in comparisons),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths.items()},distinct_stock_path_union=len(set.union(set(),*paths.values())),mismatches=mismatch,cases=cases,not_actual_rumble=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-rumble-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
