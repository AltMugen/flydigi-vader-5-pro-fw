#!/usr/bin/env python3
"""Actual original and ordinary compiled mapped-profile lane primitives.
Known registered adjustment callback observed with synthetic two-byte output.
No real profile configuration, physical operation or production image."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;LANES=G+3636;ACTION=0x1e07608;SHORT=0x1e07412;RESET=0x1e074a4;STEP=0x1e074c8;ALLOC=0x1e07558;CB=0x1e03dbc;rng=random.Random(ALLOC)
symbols={ACTION:'profile_action_native',SHORT:'profile_short_allocate_native',0x1e3e100:'free_lane',0x1e3e200:'replaceable',RESET:'profile_lane_reset_native',STEP:'profile_lane_step_native',ALLOC:'profile_lane_allocate_native'}
bind={'stock_game':G,'stock_config':CFG,**{v:k for k,v in symbols.items()}}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/profile_action_native.o'))),A/'maintainable/profile_lane_native.o']
programs={};comparisons=[]
for objpath in objs:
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
  def resolve(t):
   if t.name in bind:return bind[t.name],'named RAM/function ABI'
   if t.name.startswith('.Lswitch.table') and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and 0<t.size<=4096
    addr=0xa00000;b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'compiler immutable table'
   raise AssertionError(t.name)
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,resolve)
  allowed,tables=by[name];assert 0 in allowed;assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
  n=sum(n for p,n,t in b.a.inst[a]) if a in b.a.inst else 0;st=b.a.read(a,n) if n else b''
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==st),compiled_sha256=digest(blob),relocations=rr))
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
                if root not in (0x1e07558,0x1e07412) or t!=0x1e03dbc or not M.stack(R[0]) or R[1]!=2:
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
def signed(v):return v if v<128 else v-256
def model(state,cfg,source,ax,ay):
 g=bytearray(state);l=bytearray(g[3636:3852]);want=[]
 def free():
  return next((i for i in range(6)if l[36*i+3]>=128 and l[36*i+1]==0),6)
 def reset(i):
  l[36*i:36*i+4]=bytes((0,1,255,255))
 def step(i,s):
  if s>=60:reset(i);return
  off=36*i;ty,x,y,dx,dy,duration,a6,a7=cfg[616+8*s:624+8*s]
  l[off+15]=ty;struct.pack_into('<4H',l,off+4,x*32,y*32,x*32,y*32)
  l[off+12:off+14]=bytes((dx,dy));l[off+33]=a6;l[off+32]=duration;l[off+30]=a7;l[off]=0;l[off+20:off+24]=bytes(4)
  struct.pack_into('<hh',l,off+16,int(signed(dx)*32/duration) if ty==2 else 0,int(signed(dy)*32/duration) if ty==2 else 0)
 def allocate(row,flag,long):
  i=free()
  if i==6:return i
  off=36*i;e=cfg[(256+8*row if long else 376+4*row):][:8 if long else 4];ident,ty,x,y,*args=e
  l[off]=0;l[off+2]=ident;l[off+3]=ty;struct.pack_into('<HH',l,off+4,x*32,y*32)
  want.append((CB,2,bytes(l)))
  xx=(x*32+int(ax/8))&65535;yy=(y*32+int(ay/8))&65535
  struct.pack_into('<4H',l,off+4,xx,yy,xx,yy);l[off+20:off+22]=bytes(2);l[off+22]=flag
  if long:l[off+12:off+16]=bytes(args);l[off+16:off+20]=bytes(4);l[off+23:off+25]=bytes(2)
  return i
 def replacement():
  return next((i for i in range(6)if l[36*i+3]in (13,20,21,22,24,27)),6)
 def special():
  struct.pack_into('<HH',g,3060,1024,1024);off=36*5;l[off]=0;l[off+2:off+4]=bytes((255,32));struct.pack_into('<4H',l,off+4,*([4096]*4));l[off+12:off+14]=bytes((32,32));l[off+14:off+23]=bytes(9)
 def finish():
  g[3636:3852]=l;return g,want
 for row in range(60):
  ident,ty,x,y=cfg[376+4*row:380+4*row]
  if signed(ident)!=source:continue
  if signed(ty)<1:return finish()
  if ty in (1,2,5,7):allocate(row,0,False)
  elif ty==3:
   found=replacement()!=6;allocate(row,8 if found else 0,False)
   if found:return finish()
  elif ty==4:
   i=replacement()
   if i!=6:
    off=36*i;l[off+2:off+4]=bytes((ident,ty));struct.pack_into('<4H',l,off+4,x*32,y*32,x*32,y*32);l[off+20:off+23]=bytes(3)
  elif ty==51:g[3130]=18
  elif ty in (40,41,42):
   if any(l[36*i+3]in (40,41,42)and l[36*i+34]==row for i in range(6)):continue
   i=free()
   if i!=6:
    off=36*i;l[off]=0;l[off+2:off+4]=bytes((ident,ty));l[off+30:off+32]=bytes((x,y));l[off+34]=row;step(i,x)
 for row in range(15):
  ident,ty,x,y,a,b,c,d=cfg[256+8*row:264+8*row]
  if signed(ident)!=source:continue
  if signed(ty)<1:return finish()
  flag=0
  if ty==15:g[3033]=int(not g[3033]);continue
  if ty in (20,21,22,23,30):pass
  elif ty==27:
   if not g[3058]:
    g[3058]=1
    if g[3122]==1:special()
  elif ty==31:
   for i in range(6):
    if l[i*36+3]in (11,31,34):reset(i);flag=2
  elif ty in (32,36):
   if g[3058]:g[3058]=0;continue
   g[3058]=1
   if g[3122]!=1:continue
   allocate(row,0,True);struct.pack_into('<HH',g,3060,x*8,y*8);continue
  elif ty==33:
   if any(l[i*36+3]==33 and l[i*36+2]==signed(ident)for i in range(6)):continue
   i=allocate(row,0,True)
   if i<6:
    off=36*i;l[off+14]=max(5,l[off+14]);duration=l[off+14]-3
    struct.pack_into('<hh',l,off+16,int(signed(l[off+12])*32/duration),int(signed(l[off+13])*32/duration))
   continue
  elif ty==35:
   for i in range(6):
    if l[i*36+3]==35:reset(i);flag=2
  else:continue
  allocate(row,flag,True)
 return finish()
results=collections.Counter();paths=set();mismatch=[];cases=[]
types_short=(0,1,2,3,4,5,7,40,41,42,51,255,6)
types_long=(0,15,20,21,22,23,27,30,31,32,33,35,36,255,18)
fixtures=[('short',ty,state,source)for ty,state,source in itertools.product(types_short,range(8),(-1,17))]
fixtures += [('long',ty,state,source)for ty,state,source in itertools.product(types_long,range(8),(-1,17))]
fixtures += [('multi',ty,state,source)for ty,state,source in itertools.product((1,3,40,51),range(8),(-1,17))]
for i,(kind,ty,variant,source) in enumerate(fixtures):
 state=bytearray(rng.randbytes(3852));cfg=bytearray(rng.randbytes(1096));struct.pack_into('<I',state,272,CB)
 state[3033]=variant%2;state[3122]=(variant>>1)&1;state[3058]=(variant>>2)&1
 for j in range(6):
  off=3636+36*j;state[off+1]=1;state[off+2]=source&255;state[off+3]=(4,13,31,33,35,40)[j];state[off+34]=0
 if variant!=7:
  off=3636+36*(variant%6);state[off+1]=0;state[off+3]=255
 for j in range(60):
  cfg[376+4*j]=(source+1)&255
  s=616+8*j;cfg[s]=j%4;cfg[s+5]=max(1,cfg[s+5])
 for j in range(15):cfg[256+8*j]=(source+1)&255
 if kind in ('short','multi'):
  row=0 if variant&1 else 59;cfg[376+4*row:380+4*row]=bytes((source&255,ty,59 if variant%2 else 255,variant))
 if kind in ('long','multi'):
  row=0 if variant&1 else 14;long_type=ty if kind=='long' else 20
  cfg[256+8*row:264+8*row]=bytes((source&255,long_type,127,255,128,127,variant,4))
 if kind=='multi':cfg[376+4*20:380+4*20]=bytes((source&255,5,126,255))
 ax,ay=((-128,127),(-7,7),(-8,8),(127,-128))[variant%4]
 expected,want=model(state,cfg,source,ax,ay)
 mem={**dict(enumerate(state,G)),**dict(enumerate(cfg,CFG))};case=dict(i=i,kind=kind,type=ty,variant=variant,source=source);cases.append(case)
 try:
  capture.clear();w,wt,wr,wf=b.run(ACTION,False,False,(source&0xffffffff,),5,i,0,mem);wa=tuple(capture)
  capture.clear();q,qt,qr,qf=b.run(ACTION,True,True,(source&0xffffffff,),5,i,0,mem);qa=tuple(capture)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(exp)))!=bytes(exp)for a,exp in ((G,expected),(CFG,cfg))) or wa!=tuple(want):
  mismatch.append(dict(case=case,kind='stock/model',state_diff=[(j,actual[G+j],expected[j])for j in range(len(state))if actual[G+j]!=expected[j]],stock_callback=repr(wa),want_callback=repr(want)));continue
 if q!=w or qa!=wa:mismatch.append(dict(case=case,kind='compiled observable or callback ABI',stock_callback=repr(wa),compiled_callback=repr(qa),state_diff=[(a,w[1].get(a),q[1].get(a))for a in w[1].keys()|q[1].keys() if w[1].get(a)!=q[1].get(a)]));continue
 results['matched']+=1;results[kind]+=1;results['callbacks']+=len(want);paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C mapped-profile action dispatch',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_callback=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-profile-action-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
