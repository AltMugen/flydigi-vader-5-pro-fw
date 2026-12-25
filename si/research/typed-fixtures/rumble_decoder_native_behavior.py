"""Whole native rumble decision functions and RAM caller state. Prior
independent recovered C model, actual stock PI32v2 and newly compiled
native ABI. No motor access: stock sink is genuine RTS and executed."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes,ast
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=29456;BUF=0x600100;RA=0x1e05464;RB=0x1e0564a;APPLY=0x1e0574c;SINK=0x1e0c8d2
anchors={'rumble_decode_a_native':RA,'rumble_decode_b_native':RB,'rumble_apply_native':APPLY,'si_switch_rumble_decode_a':0x1e3c000,'si_switch_rumble_decode_b':0x1e3c400,'mask_has':0x1e3c800,'stock_game':G,'stock_history_a':29401,'stock_history_b':29400,'rumble_update_native':0x1e0535c,'rumble_map_native':0x1e051fc,'rumble_output_noop_native':SINK}
programs={};meta={}
for P in (A/'typed-controller-pass194/rumble_decoder_native.o',A/'maintainable/refactor/rumble_abi.o',A/'maintainable/refactor/rumble_output_noop.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic typed helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),object_sha256=digest(E.b))
orig=b.bodies;assert b.a.read(SINK,2)==bytes.fromhex('8000') and programs[SINK].blob==b.a.read(SINK,2)
def provider(a,c):
 if a not in programs:raise b.Refusal('unqualified dependency '+hex(a))
 return programs[a]if c else orig(a,False)
b.bodies=provider
model=ctypes.CDLL(str(A/'typed-controller-pass194/rumble_model.so'));fns={RA:model.si_switch_rumble_decode_a,RB:model.si_switch_rumble_decode_b}
for f in fns.values():f.argtypes=[ctypes.POINTER(ctypes.c_uint8),ctypes.POINTER(ctypes.c_uint8)];f.restype=ctypes.c_bool
def decode(root,p,h):
 a=(ctypes.c_uint8*4).from_buffer_copy(p);v=ctypes.c_uint8(h);r=fns[root](ctypes.byref(v),a);return int(r),v.value,bytes(a)
# Existing independent amplitude math (not target code) used only for caller.
tree=ast.parse((A/'maintainable_rumble_differential.py').read_text());nodes=[x for x in tree.body if isinstance(x,ast.FunctionDef)and x.name in ('mapmodel','updatemodel')];exec(compile(ast.Module(body=nodes,type_ignores=[]),'prior-math-model','exec'),globals())
rng=random.Random(194);paths=collections.defaultdict(set);closure=set();counts=collections.Counter();ref=collections.Counter();bad=[];seed=0
# Stratified high field/frequency masks and low frequency/tail table cases,
# edge exceptions plus deterministic random. Unique packet set.
vectors=set()
for hf in range(0,512,4):
 for even in (0,2,4,30,32,34,56,88,140,200,202,254):vectors.add(bytes((hf&255,even|(hf>>8),0,0)))
for low in range(256):
 for tail in (0,64,65,66,67,74,75,78,79,82,87,90,91,96,109,110,114,115,255):vectors.add(bytes((0,0,low,tail)))
for p in ((3,24,0,0),(26,24,0,0),(194,3,0,0),(194,0,15,0),(194,0,14,0),(128,140,0,0),(128,56,0,0),(124,24,0,0),(124,56,0,0),(120,24,0,0)):vectors.add(bytes(p))
for _ in range(1024):vectors.add(rng.randbytes(4))
for root,haddr in ((RA,29401),(RB,29400)):
 for p in sorted(vectors):
  seed+=1;h=rng.randrange(256);want,history,out=decode(root,p,h);m={BUF+i:v for i,v in enumerate(p)};m[haddr]=h;exp={BUF+i:v for i,v in enumerate(out)if v!=p[i]}
  if h!=history:exp[haddr]=history
  try:o,ot,orr,of=b.run(root,False,True,(BUF,),5,seed,1,m);c,ct,cr,cf=b.run(root,True,True,(BUF,),5,seed,1,m)
  except (b.Refusal,ValueError)as ex:ref[(hex(root),str(ex))]+=1;continue
  if o!=c or o[0]!=(want,)or o[1]!=exp:
   if len(bad)<8:bad.append(dict(root=hex(root),packet=p.hex(),history=h,stock=str(o),candidate=str(c),expected=str((want,exp))))
   continue
  counts[hex(root)]+=1;paths[hex(root)].update(p for f,p in of if f==root)
# Caller with both histories, native timeout/hold branches, prior math
# and stock no-op sink. Never sends physical haptic payload.
for variant,override,profile,timeout,hold,activity in itertools.product((0,1),(0,1),(0,0x60,0x90,0xb8,0xe0,7),(0,1,4,5,20),(0,1),(0,1,2,3)):
 seed+=1;g=bytearray(rng.randbytes(840));g[520]=variant;g[312]=override;g[34]=profile;g[30]=g[31]=timeout;g[28]=g[29]=hold;g[304]=activity&1;g[308]=(activity>>1)&1
 p=bytes((128,100,0,0))if activity&1 else bytes(4);q=bytes((128,100,0,0))if activity&2 else bytes(4)
 # Mix model-accepted and rejected high fields plus shared history special.
 if seed%7==0:p=bytes((3,24,0,0))
 if seed%11==0:q=bytes((194,0,15,0))
 g[806:814]=p+q;m={G+j:v for j,v in enumerate(g)};m[29400]=rng.randrange(256);m[29401]=rng.randrange(256);exp=bytearray(g);hist=m[29401 if variant else 29400];a1=b1=0
 if not override:
  a1,hist,pout=decode(RA if variant else RB,p,hist);b1,hist,qout=decode(RA if variant else RB,q,hist);exp[806:814]=pout+qout;exp[130]=255 if a1 else 0
  for side,v in enumerate((a1,b1)):
   if v:
    if exp[30+side]==0:exp[30+side]=20
    elif exp[30+side]<=4 and not exp[28+side]:exp[30+side]+=5
    exp[32+side]=255
  exp,_=updatemodel(exp,255 if a1 else 0,255 if b1 else 0)
 delta={G+j:v for j,v in enumerate(exp)if g[j]!=v};haddr=29401 if variant else 29400
 if hist!=m[haddr]:delta[haddr]=hist
 try:o,ot,orr,of=b.run(APPLY,False,True,(),5,seed,0,m);c,ct,cr,cf=b.run(APPLY,True,True,(),5,seed,0,m)
 except (b.Refusal,ValueError)as ex:ref[(hex(APPLY),str(ex))]+=1;continue
 if o!=c or o[1]!=delta:
  if len(bad)<8:bad.append(dict(root=hex(APPLY),case=(variant,override,profile,timeout,hold,activity),stock=str(o),candidate=str(c),expected=str(delta)))
  continue
 counts[hex(APPLY)]+=1;paths[hex(APPLY)].update(p for f,p in of if f==APPLY);closure.update(p for f,p in of if f!=APPLY)
r=dict(scope='whole native decoder/rumble RAM update, prior recovered decision source and independent amplitude model, actual stock RTS sink, no motor or transport',matches=dict(counts),stock_paths={k:sorted(v)for k,v in paths.items()},closure_addresses=sorted(closure),refusals=[dict(root=k[0],reason=k[1],count=v)for k,v in ref.items()],mismatches=bad,providers=meta,unique_packets=len(vectors))
(A/'typed-controller-pass194/rumble-decoder-report.json').write_text(json.dumps(r,indent=2));print('matches',counts,'paths',[(k,len(v))for k,v in paths.items()],'refused',ref,'bad',bad[:2]);assert not bad and not ref
