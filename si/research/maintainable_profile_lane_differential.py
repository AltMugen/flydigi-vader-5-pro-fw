#!/usr/bin/env python3
"""Actual original and ordinary compiled mapped-profile lane primitives.
Known registered adjustment callback observed with synthetic two-byte output.
No real profile configuration, physical operation or production image."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;LANES=G+3636;RESET=0x1e074a4;STEP=0x1e074c8;ALLOC=0x1e07558;CB=0x1e03dbc;rng=random.Random(ALLOC)
symbols={RESET:'profile_lane_reset_native',STEP:'profile_lane_step_native',ALLOC:'profile_lane_allocate_native'}
bind={'stock_game':G,'stock_config':CFG,**{v:k for k,v in symbols.items()}}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/profile_lane_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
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
source=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e07558 or t!=0x1e03dbc or not M.stack(R[0]) or R[1]!=2:
                    raise Refusal('unproved profile adjustment callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1;exec(source.replace(old,new),b.__dict__)
original=b.execute;capture=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==CB:
  if not M.stack(R[0]) or R[1]!=2:raise b.Refusal('adjustment ABI')
  capture.append((CB,R[1],bytes(M.getbyte(LANES+j)for j in range(216))))
  M.update({R[0]:ax&255,R[0]+1:ay&255});R[0]=1;return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=boundary
def reset(lanes,index):
 if index<6:lanes[36*index:36*index+4]=bytes((0,1,255,255))
results=collections.Counter();paths=set();mismatch=[];cases=[]
fixtures=[(RESET,i,0,0,0,0)for i in (0,1,2,3,4,5,6,255,0xffffffff)]
fixtures += [(STEP,i,s,ty,d,0)for i,s,ty,d in itertools.product(range(6),(0,59,60,255),range(4),(1,255))]
fixtures += [(ALLOC,i,flag,free,adj,0)for i,flag,free,adj in itertools.product((0,7,14),(0,1,255),range(7),range(4))]
for index_case,(root,index,value,kind,variant,unused) in enumerate(fixtures):
 lanes=bytearray(rng.randbytes(216));cfg=bytearray(rng.randbytes(1096));state=bytearray(rng.randbytes(3852));want=[];ret=0;ax=ay=0
 struct.pack_into('<I',state,272,CB)
 if root==STEP and value<60:
  s=616+8*value;cfg[s]=kind;cfg[s+5]=variant;cfg[s+3],cfg[s+4]=(0x80,0x7f) if index_case%2 else (0x7f,0x80)
 if root==ALLOC:
  for i in range(6):lanes[36*i+1]=1;lanes[36*i+3]=255 if i%2 else 4
  if kind<6:lanes[36*kind+1]=0;lanes[36*kind+3]=(128,255)[variant%2]
  ax,ay=((-128,127),(-7,7),(-8,8),(127,-128))[variant]
 state[3636:3852]=lanes;exp=bytearray(lanes)
 if root==RESET:reset(exp,index)
 elif root==STEP:
  if value>=60:reset(exp,index)
  else:
   off=36*index;s=cfg[616+8*value:624+8*value];ty,x,y,dx,dy,duration,a6,a7=s
   exp[off+15]=ty;struct.pack_into('<4H',exp,off+4,x*32,y*32,x*32,y*32)
   exp[off+12:off+14]=bytes((dx,dy));exp[off+33]=a6;exp[off+32]=duration;exp[off+30]=a7
   exp[off]=0;exp[off+20:off+24]=bytes(4)
   dx=dx if dx<128 else dx-256;dy=dy if dy<128 else dy-256
   struct.pack_into('<hh',exp,off+16,int(dx*32/duration) if ty==2 else 0,int(dy*32/duration) if ty==2 else 0)
 else:
  ret=kind
  if kind<6:
   off=36*kind;e=cfg[256+8*index:264+8*index];ident,ty,x,y,*args=e
   exp[off]=0;exp[off+2]=ident;exp[off+3]=ty;struct.pack_into('<HH',exp,off+4,x*32,y*32)
   want.append((CB,2,bytes(exp)))
   xx=(x*32+int(ax/8))&65535;yy=(y*32+int(ay/8))&65535
   struct.pack_into('<4H',exp,off+4,xx,yy,xx,yy);exp[off+12:off+16]=bytes(args)
   exp[off+16:off+22]=bytes(6);exp[off+22:off+25]=bytes((value,0,0))
 expected_state=bytearray(state);expected_state[3636:3852]=exp
 mem={**dict(enumerate(state,G)),**dict(enumerate(cfg,CFG))};case=dict(i=index_case,root=hex(root),index=index,value=value,kind=kind,variant=variant);cases.append(case)
 args=(index,)if root==RESET else (index,value)
 try:
  capture.clear();w,wt,wr,wf=b.run(root,False,False,args,5,index_case,int(root==ALLOC),mem);wa=tuple(capture)
  capture.clear();q,qt,qr,qf=b.run(root,True,True,args,5,index_case,int(root==ALLOC),mem);qa=tuple(capture)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(expected)))!=bytes(expected)for a,expected in ((G,expected_state),(CFG,cfg))) or wa!=tuple(want) or (root==ALLOC and w[0]!=(ret,)):
  mismatch.append(dict(case=case,kind='stock/model',stock_return=w[0],expected_return=ret,stock_callback=repr(wa),want_callback=repr(want)));continue
 if q!=w or qa!=wa:mismatch.append(dict(case=case,kind='compiled observable or callback ABI',stock_callback=repr(wa),compiled_callback=repr(qa)));continue
 results['matched']+=1;results[hex(root)]+=1
 if want:results['allocation callback']+=1
 if root==ALLOC and not want:results['no free lane']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C mapped-profile lane primitives',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_callback=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-profile-lane-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
