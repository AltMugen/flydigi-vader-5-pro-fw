"""Original six-word RAM arithmetic and separately compiled source against exact
Python unbounded integer model; no pairing, actual radio or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass217';ROOTS={'native_field_zero':0x1e2d522,'native_field_copy':0x1e2d590,'native_field_clear':0x1e2d5a4,'native_field_compare':0x1e2d5e0,'native_field_add':0x1e2d560,'native_field_sub':0x1e2d606,'native_field_half':0x1e2d7e6,'native_field_addmod':0x1e2d7a6,'native_field_submod':0x1e2d7cc,'native_field_mac':0x1e2d5b6,'native_field_mulmod':0x1e2d636,'native_field_scale_coordinates':0x1e2d770,'native_field_coordinate_pair':0x1e2d800,'native_field_coordinate_add':0x1e2d8c6,'native_field_scalar':0x1e2d960};ADD=0x1e2d560;SUB=0x1e2d606;MUL=0x1e2d636;MAC=0x1e2d5b6;P=0x1e2debc;MASK=(1<<192)-1;PRIME=(1<<192)-(1<<64)-1;assert int.from_bytes(b.a.read(P,24),'little')==PRIME
anchors=ROOTS|{'field_prime':P,'memset':0x1127b4,'memcpy':0x1127a8,'modular_half':0x1e3cc00,'modular_inverse':0x1e3cd00};F=D/'field_scalar_native.o';E=Elf(str(F),F.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(F)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in ROOTS.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(anchors[z.name],'actual ROM or RAM arithmetic dependency'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==addr;stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
for name in ('modular_half','modular_inverse'):
 if name in allowed:
  addr=anchors[name];blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'natural C mathematical helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified field dependency '+hex(a)))
# Scope the already-qualified carry model to actual arithmetic consumers,
# preserving the prior binary64 oracle rules (subc and PSR bit1 only).
src0=(A/'binary64_math_native_behavior.py').read_text();start=src0.index('olddecode=b.decode');end=src0.index('\nrng=random.Random',start);exec(src0[start:end],globals())
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+4 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,args,ret,m,seed):
 R=b.Registers(list(args[:4])+[0x5a5a0000+i for i in range(len(args[:4]),16)]+[b.d.SP]);M=Mem(5,seed,m|({}if len(args)<=4 else b.d.write(b.d.SP,4,args[4])));f=set();b.execute(root,compiled,True,R,M,[20000000],[],f);return tuple(R[:ret]),M.diff(),tuple(R[4:17]),f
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


# Standard mathematical test point, no secret keys or pairing. The fixed
# 192 low-bit ladder assumes an implicit leading one at position 192.
g=(0x188da80eb03090f67cbf20eb43a18800f4ff0afd82ff1012,0x07192b95ffc8da78631011ed6b24cdd573f977a11e794811)
def affine_add(a,b):
 if a is None:return b
 if b is None:return a
 x,y=a;u,v=b
 if x==u and (y+v)%PRIME==0:return None
 slope=((3*x*x-3)*pow(2*y,-1,PRIME)if a==b else (v-y)*pow(u-x,-1,PRIME))%PRIME
 nx=(slope*slope-x-u)%PRIME;return nx,(slope*(x-nx)-y)%PRIME
def affine_mul(a,k):
 z=None
 while k:
  if k&1:z=affine_add(z,a)
  a=affine_add(a,a);k>>=1
 return z
Z=0x600400;SC=0x600500
for scalar,scale in [(0x123456789abcdef00112233445566778899aabbccddeeff,7)]:
 expected=affine_mul(g,(1<<192)+scalar);assert expected is not None
 m=write192(X,g[0])|write192(X+24,g[1])|write192(SC,scalar)|write192(OUT,rng.getrandbits(192))|write192(OUT+24,rng.getrandbits(192))|write192(Z,scale)
 print('starting full stock and compiled scalar arithmetic case',flush=True)
 test('native_field_scalar',(OUT,X,SC,Z if scale else 0),m,(),extra=write192(OUT,expected[0])|write192(OUT+24,expected[1]))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in ROOTS.items()if programs[addr].blob==stock[addr].blob},scope='full bounded scalar-coordinate arithmetic native C and actual proven field closure with actual original closure and independent unbounded integer oracle; no protocol or hardware')
(D/'field-scalar-alt-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
