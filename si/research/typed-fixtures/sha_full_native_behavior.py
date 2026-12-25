"""Bounded SHA context consumption with actual prior verified compression,
exact accumulated byte count including carry, pure synthetic memory only."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,hashlib
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass219';ROOT=0x1e2d0a4;SHA=0x1e2cf86;K=31642608;MASK=0xffffffff;CTX=0x600100;DATA=0x600400
FINAL=0x1e2d104;DIGEST=0x1e2d2f0;INIT=0x1e2d35e;PAD=31642544;OUT=0x600800;roots={'native_sha_update':ROOT,'native_sha_compress':SHA,'native_sha_final':FINAL,'native_sha_digest':DIGEST,'native_sha_context_init':INIT};bind=roots|{'sha_round':K,'memcpy':0x1127a8,'sha_padding':PAD};programs={};meta={};stock={}
for P in (D/'sha_full_native.o',A/'typed-controller-pass217/block_math_native.o',A/'typed-controller-pass217/record_leaf_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified SHA source closure'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified hash dependency '+hex(a)))
# Reuse only independently validated arithmetic carry consumer semantics.
src0=(A/'binary64_math_native_behavior.py').read_text();start=src0.index('olddecode=b.decode');end=src0.index('\nrng=random.Random',start);exec(src0[start:end],globals());exec(inspect.getsource(b.run).replace('[3000]','[100000]'),b.__dict__)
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
assert b.a.read(PAD,64)==bytes([128])+bytes(63)
rng=random.Random(2194);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;iv=[iroot(q<<64,2)&MASK for q in primes[:8]]
def check(root,args,m,expected,ret):
 global n
 n+=1;delta={k:v for k,v in expected.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,len(ret),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,len(ret),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[0]!=ret or o[1]!=delta:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),args=args,stock_match=o[1]==delta,compiled_match=c[1]==delta,stock_ret=o[0],candidate_ret=c[0]))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for used,total_hi,rep in itertools.product((0,1,55,56,57,63),(0,0xffffffff),range(4)):
 plain=rng.randbytes(used);total=((total_hi<<32)+used)&0xffffffffffffffff;w=bytearray(plain+rng.randbytes(256-used));m=dict(enumerate(b''.join(v.to_bytes(4,'little')for v in iv)+w+used.to_bytes(4,'little')+total.to_bytes(8,'little'),CTX))|dict(enumerate(rng.randbytes(32),OUT));initial=iv[:];n_pad=(56 if used<56 else 120)-used;pad=bytes([128])+bytes(n_pad-1);pos=0
 while pos<len(pad):
  take=min(64-used,len(pad)-pos);w[used:used+take]=pad[pos:pos+take];used+=take;pos+=take
  if used==64:initial,w=compress(initial,w[:64]);used=0
 assert used==56;w[56:64]=((total*8)&0xffffffffffffffff).to_bytes(8,'big');initial,w=compress(initial,w[:64]);dig=b''.join(v.to_bytes(4,'big')for v in initial);assert total_hi or dig==hashlib.sha256(plain).digest();e=dig+w+used.to_bytes(4,'little')+((total+n_pad)&0xffffffffffffffff).to_bytes(8,'little');want=dict(enumerate(e,CTX));out=OUT if rep%2 else 0
 if out:want|=dict(enumerate(dig,out))
 check(FINAL,(CTX,out),m,want,())
for length,rep in itertools.product((0,1,2,55,56,57,63,64,65,127,128,129,191,192,253),range(5)):
 data=rng.randbytes(length);m=dict(enumerate(data,DATA))|dict(enumerate(rng.randbytes(32),OUT));dig=hashlib.sha256(data).digest();check(DIGEST,(DATA,length,OUT),m,dict(enumerate(dig,OUT)),(1,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='full bounded SHA finalization and one-shot digest, actual update/compression closure, independent hashlib and full context state; no hardware or protocol')
(D/'sha-final-digest-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
