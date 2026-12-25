"""Bounded SHA context consumption with actual prior verified compression,
exact accumulated byte count including carry, pure synthetic memory only."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass219';ROOT=0x1e2d0a4;SHA=0x1e2cf86;K=31642608;MASK=0xffffffff;CTX=0x600100;DATA=0x600400
roots={'native_sha_update':ROOT,'native_sha_compress':SHA};bind=roots|{'sha_round':K,'memcpy':0x1127a8};programs={};meta={};stock={}
for P in (D/'sha_update_native.o',A/'typed-controller-pass217/block_math_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified SHA source closure'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified hash dependency '+hex(a)))
# Reuse only independently validated arithmetic carry consumer semantics.
src0=(A/'binary64_math_native_behavior.py').read_text();start=src0.index('olddecode=b.decode');end=src0.index('\nrng=random.Random',start);exec(src0[start:end],globals());exec(inspect.getsource(b.run).replace('[3000]','[50000]'),b.__dict__)
def iroot(n,k):
 lo=0;hi=1<<(n.bit_length()//k+1)
 while lo+1<hi:
  m=(lo+hi)//2
  if m**k<=n:lo=m
  else:hi=m
 return lo
primes=[];v=2
while len(primes)<64:
 if all(v%q for q in primes if q*q<=v):primes.append(v)
 v+=1
kk=[iroot(q<<96,3)&MASK for q in primes];assert b.a.read(K,256)==b''.join(x.to_bytes(4,'little')for x in kk)
def rotate(x,n):return ((x>>n)|(x<<(32-n)))&MASK
def compress(initial,block):
 w=[int.from_bytes(block[j:j+4],'big')for j in range(0,64,4)]
 for j in range(16,64):x=w[j-15];y=w[j-2];w.append((w[j-16]+w[j-7]+(rotate(x,7)^rotate(x,18)^x>>3)+(rotate(y,17)^rotate(y,19)^y>>10))&MASK)
 a,bb,c,d,e,f,g,h=initial
 for k,x in zip(kk,w):t=(h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^((~e)&g))+k+x)&MASK;u=((rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&bb)^(a&c)^(bb&c)))&MASK;a,bb,c,d,e,f,g,h=(t+u)&MASK,a,bb,c,(d+t)&MASK,e,f,g
 return [(x+y)&MASK for x,y in zip(initial,(a,bb,c,d,e,f,g,h))],bytearray(b''.join(x.to_bytes(4,'little')for x in w))
rng=random.Random(2192);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for used,length,rep in itertools.product((0,1,7,32,63),(0,1,2,63,64,65,127,128,129),range(3)):
 n+=1;initial=[rng.getrandbits(32)for _ in range(8)];w=bytearray(rng.randbytes(256));total=(0,0xffffffff-used,0xffffffffffffffff-used)[rep];data=rng.randbytes(length)
 m=dict(enumerate(b''.join(x.to_bytes(4,'little')for x in initial)+w+used.to_bytes(4,'little')+total.to_bytes(8,'little'),CTX))|dict(enumerate(data,DATA));pos=0
 while pos<length:
  take=min(64-used,length-pos);w[used:used+take]=data[pos:pos+take];used+=take;pos+=take
  if used==64:initial,w=compress(initial,w[:64]);used=0
 total=(total+length)&0xffffffffffffffff;e=b''.join(x.to_bytes(4,'little')for x in initial)+w+used.to_bytes(4,'little')+total.to_bytes(8,'little');delta={CTX+i:v for i,v in enumerate(e)if v!=m[CTX+i]}
 try:o,ot,orr,of=b.run(ROOT,False,True,(CTX,DATA,length),5,n,0,m);c,ct,cr,cf=b.run(ROOT,True,True,(CTX,DATA,length),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(length=length,stock_match=o[1]==delta,compiled_match=c[1]==delta))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='full bounded SHA context update actual prior compression closure, exact 64-bit byte count including wrap, buffer scheduling; no hardware or protocol')
(D/'sha-update-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
