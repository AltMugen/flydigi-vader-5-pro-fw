#!/usr/bin/env python3
"""Independent animation arithmetic and bank state model to explicit DMA boundary; no peripheral execution."""
import pathlib,sys,os,json,random,collections,struct,itertools
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
ROOT=0x1e0a59c;SINK=0x1e0485c;G=0x7310;CFG=0x2960;rng=random.Random(ROOT)
def u16(g,a):return struct.unpack_from('<H',g,a)[0]
def u32(g,a):return struct.unpack_from('<I',g,a)[0]
def put16(g,a,v):struct.pack_into('<H',g,a,v&65535)
def put32(g,a,v):struct.pack_into('<I',g,a,v&0xffffffff)
def model(g,cfg):
 out=bytearray(g);phase=u32(out,1964)
 if phase==2:
  if not out[280]:return out,False
  bank=out[10];out[9]=bank;out[280]=0
  bnk=bank if bank<22 else 0;out[4677:4997]=cfg[1113+bnk*320:1433+bnk*320]
  out[1892]=out[4680];out[1893]=out[4681];put16(out,1894,out[4682]*10);out[1896]=out[4683];out[1897]=out[4679];put16(out,134,0);put32(out,1960,0);put32(out,1964,0)
 if cfg[104]==4:return out,False
 interval=u16(out,1894);tick=u16(out,134)
 for i in range(30):
  a=out[1026+i];z=out[996+i];out[1898+i]=max(0,min(255,a+b.trunc((z-a)*tick,max(1,interval))))
 tick=(tick+1)&65535;put16(out,134,tick)
 if tick>=interval:
  put16(out,134,0);k=out[1892];last=out[1893];bright=out[1896]
  for i in range(30):
   out[1026+i]=(out[4697+k*30+i]*bright//100)&255
   out[996+i]=(out[4697+((k+1)%(last+1))*30+i]*bright//100)&255
  out[1892]=(k+1)&255
  if k+1>last:
   out[1892]=out[4680]
   if u32(out,1964)==1:put32(out,1964,2)
 for i in range(0,30,3):out[1928+i:1931+i]=bytes((out[1899+i],out[1898+i],out[1900+i]))
 return out,True
# The submit routine is deliberately not executed. Observe its single call and
# exact contents of its input buffer at entry; no simulated peripheral response.
original=b.execute;capture=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SINK:
  assert depth>0;capture.append(bytes(M.getbyte(G+1928+i)for i in range(30)));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=boundary
# Candidate independent natural C object built by maintainable/compile.sh.
from pi32 import Elf,relocate,digest
import subprocess,re
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/lighting_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
symbols={ROOT:'animation_render_native',0x1e02a14:'animation_load_header_native'}
bind={'stock_game':G,'stock_config':CFG,'stock_memcpy':0x1127a8,'stock_submit':SINK,'animation_load_header_native':0x1e02a14}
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
 assert 0 in by[name]
 programs[a]=b.Program(blob,a,0,by[name],{})
 n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
 comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
fixtures=list(itertools.product((0,1,2),(0,1),(0,4),(0,1,10,30),(0,1,2))) # 144 structural routes
results=collections.Counter();paths=set();recpaths=set();mismatch=[];cases=[]
for i,(phase,pending,display,interval,variant)in enumerate(fixtures):
 cfg=bytearray(rng.randbytes(8153));g=bytearray(rng.randbytes(5100));cfg[104]=display
 for k in range(22):
  p=1113+k*320;cfg[p+3]=0;cfg[p+4]=k%10;cfg[p+5]=(k+1)%256;cfg[p+6]=k*4
 g[280]=pending;g[10]=(0,21,255)[variant];put32(g,1964,phase);put16(g,1894,interval);put16(g,134,(0,max(0,interval-1),interval+1)[variant]);g[1892]=(0,4,9)[variant];g[1893]=9;g[1896]=(0,50,100)[variant];g[4680]=1
 expected,submit=model(g,cfg);mem={**dict(enumerate(cfg,CFG)),**dict(enumerate(g,G))};case=dict(i=i,phase=phase,pending=pending,display=display,interval=interval,variant=variant);cases.append(case)
 try:
  capture.clear();w,wt,wr,wf=b.run(ROOT,False,False,(),5,i,0,mem);sink=tuple(capture)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['stock refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)))
 if gg!=bytes(expected) or sink!=((bytes(expected[1928:1958]),)if submit else ()):
  mismatch.append(dict(case=case,kind='stock/model',different=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],sink_count=len(sink),want_submit=submit));continue
 results['stock independent model pass']+=1;results['boundary submit' if submit else 'idle']+=1
 for closure in (False,True):
  try:capture.clear();q,qt,qr,qf=b.run(ROOT,True,closure,(),5,i,0,mem);qsink=tuple(capture)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[('recursive'if closure else 'isolated')+' refusal:'+str(ex)]+=1;continue
  if q!=w or qsink!=sink:mismatch.append(dict(case=case,kind='compiled closure='+str(closure),expected=w,actual=q,sink_count=len(qsink)));continue
  results['recursive matched'if closure else 'isolated matched']+=1;(recpaths if closure else paths).update(p for f,p in wf)
report=dict(candidate='source-only natural C module',compiler_comparisons=comparisons,root=hex(ROOT),tests=len(cases),results=results,stock_instruction_path_union=len(paths),compiled_closure_stock_path_union=len(recpaths),mismatches=mismatch,cases=cases,excluded_dma=hex(SINK),not_actual_lighting=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-renderer-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases')else len(v)for k,v in report.items()});print(mismatch[:3])
