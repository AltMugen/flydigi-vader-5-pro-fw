#!/usr/bin/env python3
"""Actual natural C all-software closure vs stock and independent record model."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
ROOT=0x1e08232;G=0x7310;CFG=0x2960;OUT=0x600100;rng=random.Random(ROOT)
def model(g,report,mode,filter):
 out=bytearray(g);report=bytearray(report);report[16]=0
 for slot in range(6):
  lane=0xe34+36*slot;c=0xbf9+5*slot;d=0xc17+slot
  out[lane+1]=0;ident=4*slot
  included=(filter!=1 or g[lane+3] in (32,36))
  if included:out[0x23c+slot]=g[lane]
  active=included and g[lane]==1
  if included and g[lane+3]==30:out[d]=3
  if active:
   x,y=struct.unpack_from('<hh',g,lane+4);x,y=b.trunc(x,2),b.trunc(y,2)
   a,z={0:(4095-y,x),2:(y,4095-x),3:(4095-x,4095-y)}.get(mode,(x,y))
   data=bytes((ident+3,))+struct.pack('<HH',max(0,min(8191,a)),max(0,min(8191,z)))
  else:data=bytes((ident,))
  if out[c:c+len(data)]!=data:out[d]=3;out[c:c+len(data)]=data
 selected=[s for s in range(6)if out[0xc17+s]][:3]
 for i,slot in enumerate(selected):
  out[0xc17+slot]-=1;c=0xbf9+slot*5;report[i*5:i*5+5]=out[c:c+5]
 report[15]=len(selected)
 return out,report,len(selected)

# Candidate has two out-of-line internal helpers compiled from its own source,
# not stock functions. Use unused synthetic executable addresses only inside
# interpreter's program map. No actual code/image is linked or written there.
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/lane_report_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
symbols={ROOT:'lane_report_native',0x1e3f000:'axis_saturate',0x1e3f100:'update_record_byte'}
bind={'stock_game':G,'stock_config':CFG,**{v:k for k,v in symbols.items()}}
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
 if name not in by:continue # compiler may inline helper
 sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI; internal helper mapped in oracle'))
 assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
 r=dict(symbol=name,code_bytes=len(blob),relocated_sha256=digest(blob),relocations=rr)
 if a==ROOT:
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n);r.update(stock_bytes=n,direct_exact=blob==st)
 comparisons.append(r)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
results=collections.Counter();paths=set();mismatch=[];cases=[]
for i,(mode,filter,variant)in enumerate(itertools.product((0,1,2,3,255),(0,1,2),(0,1,2,3,4,5,6,7,8,9,10,11,12))):
 g=bytearray(rng.randbytes(4000));cfg=bytearray(rng.randbytes(300));cfg[0xe4]=mode;report=bytearray(rng.randbytes(20))
 for slot in range(6):
  lane=0xe34+36*slot;c=0xbf9+5*slot;d=0xc17+slot
  g[lane]=(0,1,2)[(variant+slot)%3] if variant>=4 else int(variant==3)
  g[lane+3]=(30,32,36,0,24,255)[(variant+slot)%6]
  x,y=[(-32768,32767),(-1,1),(0,8190),(8191,8192),(16383,-16384),(32767,-32768)][(slot+variant)%6]
  struct.pack_into('<hh',g,lane+4,x,y);g[d]=(slot+variant)%4 if variant not in (0,1) else 0
  if variant in (0,1,2):g[c]=slot*4
  if variant>=8:
   g[lane]=rng.randrange(3);g[lane+3]=rng.choice((30,32,36,0,24,255));struct.pack_into('<hh',g,lane+4,rng.randrange(-32768,32768),rng.randrange(-32768,32768))
  if variant==12:
   g[lane]=0;g[lane+3]=32;g[c]=slot*4;g[d]=int(slot in (2,5))
 expected,exp_report,count=model(g,report,mode,filter)
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(report,OUT))};args=(OUT,filter);case=dict(i=i,mode=mode,filter=filter,variant=variant,want_count=count);cases.append(case)
 try:w,wt,wr,wf=b.run(ROOT,False,False,args,5,i,1,mem)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['stock refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)));rr=bytes(vis[OUT+j]for j in range(len(report)))
 if gg!=bytes(expected) or rr!=bytes(exp_report)or w[0]!=(count,):
  mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],report=rr.hex(),expected_report=exp_report.hex(),ret=w[0]));continue
 results['stock independent model pass']+=1;results['count:'+str(count)]+=1
 try:q,qt,qr,qf=b.run(ROOT,True,True,args,5,i,1,mem)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['compiled refusal:'+str(ex)]+=1;continue
 if q!=w:mismatch.append(dict(case=case,kind='actual natural C',expected=w,actual=q));continue
 results['recursive compiled match']+=1;paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C module',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['code_bytes']for x in comparisons),root=hex(ROOT),tests=len(cases),results=results,stock_instruction_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_input=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-lane-report-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases')else len(v)for k,v in report.items()});print(mismatch[:3])
