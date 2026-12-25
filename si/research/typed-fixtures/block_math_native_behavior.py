"""Standalone block arithmetic original vs actual compiled C vs independent
math. SHA compression schedule and AES-128 expansion; no protocol or transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,hashlib,math
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass217';SHA=0x1e2cf86;AES=0x1e0fc94;K=31642608;S=31540592+6229;RC=31540592+815*4+4;MASK=0xffffffff;X=0x600100;OUT=0x600400
roots={'native_sha_compress':SHA,'native_aes_word_expand':AES};bind=roots|{'sha_round':K,'aes_sbox':S,'aes_rcon':RC};P=D/'block_math_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'independently verified standard constant table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified block dependency '+hex(a)))
# Standard mathematical derivation of immutable constants; no table copied
# from the stock into the implementation (stock table independently checked).
primes=[];v=2
while len(primes)<64:
 if all(v%q for q in primes if q*q<=v):primes.append(v)
 v+=1
def iroot(n,k):
 lo=0;hi=1<<(n.bit_length()//k+1)
 while lo+1<hi:
  m=(lo+hi)//2
  if m**k<=n:lo=m
  else:hi=m
 return lo
kk=[iroot(q<<96,3)&MASK for q in primes];iv=[iroot(q<<64,2)&MASK for q in primes[:8]];assert b.a.read(K,256)==b''.join(x.to_bytes(4,'little')for x in kk)
def gf(a,c):
 r=0
 while c:
  if c&1:r^=a
  c>>=1;a=(a<<1)^((0x11b)if a&128 else 0)
 return r
def gpow(a,n):
 r=1
 while n:
  if n&1:r=gf(r,a)
  a=gf(a,a);n>>=1
 return r
def sb(x):
 v=gpow(x,254)if x else 0;return v^sum(0 for _ in ())^((v<<1)|(v>>7))&255^((v<<2)|(v>>6))&255^((v<<3)|(v>>5))&255^((v<<4)|(v>>4))&255^0x63
sbox=bytes(sb(x)for x in range(256));rcon=[gpow(2,i)<<24 for i in range(10)];assert b.a.read(S,256)==sbox;assert b.a.read(RC,40)==b''.join(x.to_bytes(4,'little')for x in rcon)
def rotate(x,n):return ((x>>n)|(x<<(32-n)))&MASK
exec(inspect.getsource(b.run).replace("[3000]","[15000]"),b.__dict__)
rng=random.Random(2170);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,expected,ret):
 global n
 n+=1;out={k:v for k,v in expected.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,len(ret),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,len(ret),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[0]!=ret or o[1]!=out:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),stock_delta={k:v for k,v in o[1].items()if out.get(k)!=v},missing={k:v for k,v in out.items()if o[1].get(k)!=v},candidate_match=c[1]==out,stock_return=o[0],candidate_return=c[0]))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for i in range(96):
 initial=iv if i<48 else [rng.getrandbits(32)for _ in range(8)];plain=rng.randbytes(i if i<48 else 64);block=plain+b'\x80'+bytes(55-len(plain))+(len(plain)*8).to_bytes(8,'big') if i<48 else plain
 w=[int.from_bytes(block[j:j+4],'big')for j in range(0,64,4)]
 for j in range(16,64):x=w[j-15];y=w[j-2];w.append((w[j-16]+w[j-7]+(rotate(x,7)^rotate(x,18)^x>>3)+(rotate(y,17)^rotate(y,19)^y>>10))&MASK)
 a,bb,c,d,e,f,g,h=initial
 for k,x in zip(kk,w):t=(h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^((~e)&g))+k+x)&MASK;u=((rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&bb)^(a&c)^(bb&c)))&MASK;a,bb,c,d,e,f,g,h=(t+u)&MASK,a,bb,c,(d+t)&MASK,e,f,g
 result=[(x+y)&MASK for x,y in zip(initial,(a,bb,c,d,e,f,g,h))];assert i>=48 or b''.join(x.to_bytes(4,'big')for x in result)==hashlib.sha256(plain).digest()
 m=dict(enumerate(b''.join(x.to_bytes(4,'little')for x in initial)+block+rng.randbytes(192),X));want=dict(enumerate(b''.join(x.to_bytes(4,'little')for x in result+w),X));check(SHA,(X,),m,want,())
for i in range(192):
 key=bytes(16)if i==0 else bytes(range(16))if i==1 else rng.randbytes(16);w=[key[j:j+4]for j in range(0,16,4)]
 for j in range(4,44):
  x=w[-1]
  if j%4==0:x=bytes([sbox[x[1]]^(rcon[j//4-1]>>24),sbox[x[2]],sbox[x[3]],sbox[x[0]]])
  w.append(bytes(a^b1 for a,b1 in zip(w[j-4],x)))
 if i==1:assert w[-4:]==[bytes.fromhex(t)for t in ('13111d7f','e3944a17','f307a78b','4d2b30c5')]
 m=dict(enumerate(key,X))|dict(enumerate(rng.randbytes(176),OUT));want=dict(enumerate(b''.join(x[::-1]for x in w),OUT));check(AES,(OUT,X),m,want,(1,))
check(AES,(0,X),{}, {},(0,));check(AES,(OUT,0),{}, {},(0,));check(AES,(0,0),{}, {},(0,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='two complete software-only standard arithmetic block operations, mathematically independently verified constant tables and SHA hashlib known-answer comparison, no actual protocol or hardware')
(D/'block-math-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
