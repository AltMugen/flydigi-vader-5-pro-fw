"""Profile index initialization/validation/build, real stock vs compiled C."""
import pathlib,sys,os,json,random,collections,struct,re,subprocess,inspect
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;INIT=0x1e0317a;VALIDATE=0x1e031b2;BUILD=0x1e031c8;ZERO=b.a.rom['memset']
symbols={INIT:'profile_table_init_native',VALIDATE:'profile_table_validate_native',BUILD:'profile_index_build_native',0x1e44000:'append_index',0x1e44100:'clear_index',0x1e44200:'find_modifier'}
bind={'stock_game':G,'stock_config':CFG,'stock_memset':ZERO,**{v:k for k,v in symbols.items()}}
path=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/profile_index_native.o')));obj=Elf(str(path),path.read_bytes());by={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):
  name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
  if active:by[active]=set()
  continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
programs={};comparisons=[]
for a,name in symbols.items():
 if name not in by:continue
 blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));programs[a]=b.Program(blob,a,0,by[name],{})
 n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),compiled_sha256=digest(blob),relocations=rr))
assert all(a in programs for a in (INIT,VALIDATE,BUILD))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
orig=b.rom_helper;trace=[]
def rom(t,R,M,budget):
 if t==ZERO:
  addr,value,n=R[:3];trace.append((addr,value,n))
  if (addr,value,n)==(CFG+213,255,900):
   assert all(M.ram(addr+i)for i in range(n));M.update({addr+i:255 for i in range(n)});R[0]=addr;return True
 return orig(t,R,M,budget)
b.rom_helper=rom
source=inspect.getsource(b.run);assert source.count('[3000]')==1;exec(source.replace('[3000]','[12000]'),b.__dict__)
def model(g,c,root,magic):
 g=bytearray(g);c=bytearray(c);calls=[]
 if root==INIT or root==VALIDATE and (magic[0]!=253 or magic[1] not in(187,204)):
  c[213:1113]=bytes([255])*900;g[3027:3033]=bytes([255])*6;g[3034]=0;calls.append((CFG+213,255,900))
 if root!=BUILD:return g,c,calls
 g[3636:3852]=bytes(216);g[3033]=0;g[3058:3064]=bytes(6);calls.extend((G+3636+36*j,0,36)for j in range(6))
 if c[228]>=4:c[228]=0
 g[3027:3033]=bytes([255])*6
 long=[tuple(c[256+8*j:258+8*j])for j in range(15)];short=[tuple(c[376+4*j:380+4*j])for j in range(60)]
 groups=([j for j,(id,t) in enumerate(long)if t==34],[j for j,(id,t)in enumerate(long)if t==11])if c[214]==187 else ([j for j,(id,t)in enumerate(long)if t in(34,11) and 32<=id<=43],[j for j,(id,t)in enumerate(long)if t==34 and id<=31],[j for j,(id,t)in enumerate(long)if t==11 and id<=31 and id not in(10,12)],[j for j,(id,t)in enumerate(long)if t==11 and id in(10,12)],[j for j,(id,t)in enumerate(long)if t==15 and id<=31][:1])
 idx=sum(groups,[])[:6];g[3027:3027+len(idx)]=bytes(idx)
 g[3064]=next((id for id,t,a,b in short if t==6),255)
 if c[214]==187:return g,c,calls
 g[3124:3130:2]=bytes([255]*3)
 for j,(id,t,a,b) in enumerate([(id,t,a,b)for id,t,a,b in short if t==50 and (id<=31 or id>=128)][:3]):g[3124+2*j:3126+2*j]=bytes((id,a))
 g[1248:1284]=bytes([255])*36;g[1088:1120]=bytes(32);calls.extend(((G+1248,255,36),(G+1088,0,32)))
 for id,t,a,b in short:
  if t==8 and 32<=id<=43 and not((a|b)&0x60):g[1248+3*(id-32):1251+3*(id-32)]=bytes((a,b,0))
 if any(t==4 for id,t,a,b in short):g[3034]=1
 return g,c,calls
rng=random.Random(0x31c8);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((INIT,32),(VALIDATE,64),(BUILD,384)):
 for k in range(ncase):
  g=bytearray(rng.randbytes(4000));c=bytearray(rng.randbytes(1200));c[214]=[0,187,204,255][k%4];c[228]=[0,3,4,255][k//4%4]
  for j in range(15):
   c[256+8*j]=rng.choice((0,10,12,31,32,43,44,255));c[257+8*j]=rng.choice((0,11,15,34,255))
  for j in range(60):
   c[376+4*j]=rng.choice((0,10,31,32,43,44,127,128,255));c[377+4*j]=rng.choice((0,4,6,8,50,255))
  if root==BUILD and k%8==0:
   for j in range(15):c[257+8*j]=34
  if root==BUILD and k%8==1:
   for j in range(60):c[377+4*j]=255
  magic=bytes((253 if k%2 else k&255,[187,204,0,255][k//2%4]));c[213:215]=magic if root!=BUILD else c[213:215]
  pointer=CFG+213 if k%2 else 0x600100
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CFG)),**dict(enumerate(magic,0x600100))}
  args=(pointer,)if root==VALIDATE else ()
  eg,ec,expected_trace=model(g,c,root,magic);case=dict(root=hex(root),k=k,format=c[214],magic=magic.hex());cases.append(case)
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,args,5,k,0,mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,args,5,k,0,mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w[1];ag=bytes(actual[G+j]for j in range(len(g)));ac=bytes(actual[CFG+j]for j in range(len(c)))
  if ag!=eg or ac!=ec or wa!=expected_trace or w!=q or qa!=wa:
   mismatch.append(dict(case=case,stock_model_g=[(i,x,y)for i,(x,y)in enumerate(zip(ag,eg))if x!=y][:10],stock_model_c=[(i,x,y)for i,(x,y)in enumerate(zip(ac,ec))if x!=y][:10],stock_calls=wa,want_calls=expected_trace,compiled_calls=qa,compiled_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1])if w[1].get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1;paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C profile index startup',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-profile-index-differential.json'))).write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases) and not mismatch
