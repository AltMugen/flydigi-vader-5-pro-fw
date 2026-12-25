"""Standalone block arithmetic original vs actual compiled C vs independent
math. SHA compression schedule and AES-128 expansion; no protocol or transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,hashlib,math
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass217';SHA=0x1e2cf86;AES=0x1e0fc94;K=31642608;S=31540592+6229;RC=31540592+815*4+4;MASK=0xffffffff;X=0x600100;OUT=0x600400
INIT=0x1e2d35e;PERM=0x1e21150;SLOT=0x1e21a86;TABLE=36180;roots={'native_sha_context_init':INIT,'native_permute16':PERM,'native_slot_lookup':SLOT};bind=roots|{'sha_round':K,'aes_sbox':S,'aes_rcon':RC,'slot_records':TABLE};P=D/'record_leaf_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'independently verified standard constant table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified block dependency '+hex(a)))
rng=random.Random(2178);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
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

iv=[0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19];assert iv==[math.isqrt(q<<64)&MASK for q in (2,3,5,7,11,13,17,19)]
for i in range(128):
 m=dict(enumerate(rng.randbytes(320),X));want=dict(enumerate(b''.join(v.to_bytes(4,'little')for v in iv),X))|dict(enumerate(bytes(12),X+288));check(INIT,(X,),m,want,())
 m=dict(enumerate(rng.randbytes(16),X));order=(8,11,12,15,2,1,6,5,10,9,14,13,0,7,4,3);want={X+i:m[X+j]for i,j in enumerate(order)};check(PERM,(X,),m,want,())
for idx,flags in itertools.product(range(8),itertools.product((0,1,2,4,8,128,255),repeat=3)):
 m={TABLE+5108+i:v for i,v in enumerate(flags)};ret=next((i for i,v in enumerate(flags)if v==1<<idx),255);check(SLOT,(TABLE+368+idx*180,),m,{},(ret,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='three full RAM-only record roots: standard initial constants, permutation and bounded slot search, no actual protocol or hardware')
(D/'record-leaf-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
