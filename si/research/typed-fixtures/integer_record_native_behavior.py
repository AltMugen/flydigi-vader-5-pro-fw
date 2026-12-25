"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass213';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
SHIFT=0x1e2cd5a;TRIM=0x1e2cc32;EXPORT=0x1e2cf54;UNPACK=0x1e2d538;anchors={'native_record_right_shift':SHIFT,'native_record_export_destructive':EXPORT,'native_record_unpack6':UNPACK}
P=D/'integer_record_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (SHIFT,TRIM,EXPORT,UNPACK):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

# Archived ISA hardware vectors explicitly confirm rmw.lsl.i reads one
# word, shifts by constant and writes back, without changing registers/flags.
source=inspect.getsource(b.execute);point='            k=d.parse(s)';assert source.count(point)==1
source=source.replace(point,"            if not compiled and root==0x1e2cf54 and iid=='rmw.lsl.i' and s=='[r1+0] <<= 8':\n                M.update(d.write(R[1],4,(read(M,R[1],4)<<8)&0xffffffff));pc=nxt;continue\n"+point)
exec(source,b.__dict__)
rng=random.Random(2138);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;OBJ=0x600100;WORDS=0x600200;OUT=0x600400
def check(root,args,m,expect,delta,ret):
 global n
 n+=1
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,ret,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or o[0]!=expect:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=expect,expected_delta=delta))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for count,shift,pattern in itertools.product((1,2,3,4,8,16),(-1,0,1,7,31,32,33,63,64,65,127,128,255,512,513),range(4)):
 for rep in range(8):
  limbs=[rng.getrandbits(32)for _ in range(16)]
  if pattern==1:limbs[:count]=[0]*count
  elif pattern==2:limbs[count-1]=0
  elif pattern==3:limbs[:count]=[0xffffffff]*count
  m=b.d.write(OBJ+4,2,count)|b.d.write(OBJ+12,4,WORDS)
  for i,v in enumerate(limbs):m.update(b.d.write(WORDS+4*i,4,v))
  ex=dict(m);ret=(0,)if shift<1 else (OBJ,)
  if shift>0:
   whole=(shift-1)//32;copied=max(1,count-whole);v=sum(limbs[i]<<(32*i)for i in range(count))>>shift
   for i in range(copied):ex.update(b.d.write(WORDS+4*i,4,(v>>(32*i))&0xffffffff))
   ex.update(b.d.write(OBJ+4,2,max(1,(v.bit_length()+31)//32)))
  check(SHIFT,(OBJ,shift&0xffffffff),m,ret,{k:v for k,v in ex.items()if v!=m[k]},1)
for count in (-2,-1,0,1,2,4,8,16):
 for rep in range(128):
  limbs=[rng.getrandbits(32)for _ in range(16)];m={OUT+i:v for i,v in enumerate(rng.randbytes(64))}
  for i,v in enumerate(limbs):m.update(b.d.write(WORDS+4*i,4,v))
  ex=dict(m)
  if count>0:
   data=b''.join(v.to_bytes(4,'big')for v in reversed(limbs[:count]));ex.update(dict(enumerate(data,OUT)))
   for i in range(count):ex.update(b.d.write(WORDS+4*i,4,0))
  check(EXPORT,(count&0xffffffff,WORDS,OUT),m,(),{k:v for k,v in ex.items()if v!=m[k]},0)
for rep in range(1024):
 data=rng.randbytes(24);m=dict(enumerate(data,WORDS))|dict(enumerate(rng.randbytes(24),OUT));ex=dict(m)
 for i in range(6):ex.update(b.d.write(OUT+4*i,4,int.from_bytes(data[20-4*i:24-4*i],'big')))
 check(UNPACK,(OUT,WORDS),m,(),{k:v for k,v in ex.items()if v!=m[k]},0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='generic finite bounded multiword RAM right-shift and destructive BE serialization, independent arbitrary precision integer model, no crypto protocol or hardware')
(D/'integer-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
