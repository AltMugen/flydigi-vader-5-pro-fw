"""Original six-word RAM arithmetic and separately compiled source against exact
Python unbounded integer model; no pairing, actual radio or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass216';ROOTS={'native_field_zero':0x1e2d522,'native_field_copy':0x1e2d590,'native_field_clear':0x1e2d5a4,'native_field_compare':0x1e2d5e0,'native_field_add':0x1e2d560,'native_field_sub':0x1e2d606,'native_field_half':0x1e2d7e6,'native_field_addmod':0x1e2d7a6,'native_field_submod':0x1e2d7cc,'native_field_mac':0x1e2d5b6,'native_field_mulmod':0x1e2d636};ADD=0x1e2d560;SUB=0x1e2d606;MUL=0x1e2d636;MAC=0x1e2d5b6;P=0x1e2debc;MASK=(1<<192)-1;PRIME=(1<<192)-(1<<64)-1;assert int.from_bytes(b.a.read(P,24),'little')==PRIME
anchors=ROOTS|{'field_prime':P,'memset':0x1127b4,'memcpy':0x1127a8};F=D/'field192_native.o';E=Elf(str(F),F.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(F)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in ROOTS.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(anchors[z.name],'actual ROM or RAM arithmetic dependency'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==addr;stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified field dependency '+hex(a)))
# Scope the already-qualified carry model to actual arithmetic consumers,
# preserving the prior binary64 oracle rules (subc and PSR bit1 only).
src0=(A/'binary64_math_native_behavior.py').read_text();start=src0.index('olddecode=b.decode');end=src0.index('\nrng=random.Random',start);exec(src0[start:end],globals())
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+4 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,args,ret,m,seed):
 R=b.Registers(list(args[:4])+[0x5a5a0000+i for i in range(len(args[:4]),16)]+[b.d.SP]);M=Mem(5,seed,m|({}if len(args)<=4 else b.d.write(b.d.SP,4,args[4])));f=set();b.execute(root,compiled,True,R,M,[30000],[],f);return tuple(R[:ret]),M.diff(),tuple(R[4:17]),f
rng=random.Random(2160);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;X=0x600100;Y=0x600200;OUT=0x600300
vals=[0,1,2,(1<<32)-1,1<<32,(1<<64)-1,1<<64,PRIME-2,PRIME-1,PRIME,MASK];pairs=list(itertools.product(vals,repeat=2))+[(rng.getrandbits(192),rng.getrandbits(192))for _ in range(120)]
def write192(p,v):return dict(enumerate((v&MASK).to_bytes(24,'little'),p))
def test(name,args,m,expected,ret=0,dest=None,value=None,extra=None):
 global n
 n+=1;root=ROOTS[name];e={}if dest is None else write192(dest,value);e|=extra or {};delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o=run(root,False,args,ret,m,n);c=run(root,True,args,ret,m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError)as ex:refs[(name,str(ex))]+=1;return
 if o[:3]!=c[:3]or o[0]!=expected or o[1]!=delta:
  counts[(name,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(name=name,args=args,stock=o[:2],candidate=c[:2],expected=(expected,delta)))
  return
 counts[(name,'matched')]+=1
 for owner,p in o[3]:paths[owner].add(p)
for v in vals+[rng.getrandbits(192)for _ in range(80)]:
 m=write192(X,v)|write192(OUT,rng.getrandbits(192));test('native_field_zero',(X,),m,(int(not v),),1);test('native_field_clear',(OUT,),m,(),dest=OUT,value=0);test('native_field_copy',(OUT,X),m,(),dest=OUT,value=v);test('native_field_half',(X,),m,(),dest=X,value=v>>1)
for x,y in pairs:
 m=write192(X,x)|write192(Y,y)|write192(OUT,rng.getrandbits(192));test('native_field_compare',(X,Y),m,((int(x>y)-int(x<y))&0xffffffff,),1)
 for dest in (OUT,X,Y):
  test('native_field_add',(dest,X,Y),m,(int(x+y>MASK),),1,dest,(x+y)&MASK);test('native_field_sub',(dest,X,Y),m,(int(x<y),),1,dest,(x-y)&MASK)
  if x<PRIME and y<PRIME:
   test('native_field_addmod',(dest,X,Y),m,(),dest=dest,value=(x+y)%PRIME);test('native_field_submod',(dest,X,Y),m,(),dest=dest,value=(x-y)%PRIME)
for i in range(128):
 x,y,low,high,top=[rng.getrandbits(32)for _ in range(5)];v=x*y+(high<<32)+low;m=b.d.write(X,4,low)|b.d.write(Y,4,high)|b.d.write(OUT,4,top);test('native_field_mac',(x,y,X,Y,OUT),m,(),extra=b.d.write(X,4,v&0xffffffff)|b.d.write(Y,4,(v>>32)&0xffffffff)|b.d.write(OUT,4,(top+(v>>64))&0xffffffff))
for i,(x,y)in enumerate(list(itertools.product((0,1,2,PRIME-1,PRIME-2),repeat=2))+[(rng.randrange(PRIME),rng.randrange(PRIME))for _ in range(64)]):
 dest=(OUT,X,Y)[i%3];m=write192(X,x)|write192(Y,y)|write192(OUT,rng.getrandbits(192));test('native_field_mulmod',(dest,X,Y),m,(),dest=dest,value=x*y%PRIME)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in ROOTS.items()if programs[addr].blob==stock[addr].blob},scope='complete RAM-only six-word arithmetic and P-192 prime reduction native source with actual original closure and independent unbounded integer oracle; no protocol or hardware')
(D/'field192-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
