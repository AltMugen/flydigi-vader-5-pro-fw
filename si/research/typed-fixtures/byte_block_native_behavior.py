"""Original and separately compiled byte-round arithmetic vs independent
mathematical vector transform on synthetic data. No protocol or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass218';ROOT=0x1e211ca;EXP=31591304;LOG=31591560;MIX=0x1e21130;PERM=0x1e21150;X=0x600100;KEY=0x600400
roots={'native_byte_block':ROOT,'native_byte_mix16':MIX,'native_byte_permute16':PERM};bind=roots|{'byte_exp':EXP,'byte_log':LOG};P=D/'byte_block_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual arithmetic helper or independently qualified table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified byte dependency '+hex(a)))
exp=bytes(pow(45,i,257)&255 for i in range(256));log=bytes(exp.index(i)for i in range(256));assert b.a.read(EXP,256)==exp and b.a.read(LOG,256)==log
b.local_constants.update(dict(enumerate(exp,EXP))|dict(enumerate(log,LOG))) # two proven false-entry table spans, read-only verified math
# Independent diffusion as a single matrix constructed from the abstract
# pair transform and permutation, rather than replaying native operations.
perm=(8,11,12,15,2,1,6,5,10,9,14,13,0,7,4,3)
def diffusion(v):
 for r in range(4):
  v=[z&255 for i in range(0,16,2)for z in (2*v[i]+v[i+1],v[i]+v[i+1])]
  if r!=3:v=[v[i]for i in perm]
 return v
matrix=[diffusion([int(i==j)for i in range(16)])for j in range(16)]
mask=set((0,3,4,7,8,11,12,15));rng=random.Random(2180);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
exec(inspect.getsource(b.run).replace('[3000]','[30000]'),b.__dict__)
for mode,rep in itertools.product((0,1,2,0xffffffff),range(32)):
 n+=1;data=bytes(16)if rep==0 else bytes(range(16))if rep==1 else rng.randbytes(16);key=rng.randbytes(272);v=list(data)
 for i in range(8):
  if i==2 and mode:v=[(x^y if j in mask else x+y)&255 for j,(x,y)in enumerate(zip(v,data))]
  v=[(x^key[i*32+j] if j in mask else x+key[i*32+j])&255 for j,x in enumerate(v)]
  v=[(exp[x]+key[i*32+16+j] if j in mask else log[x]^key[i*32+16+j])&255 for j,x in enumerate(v)]
  v=[sum(v[j]*matrix[j][i]for j in range(16))&255 for i in range(16)]
 v=[(x^key[256+j]if j in mask else x+key[256+j])&255 for j,x in enumerate(v)];m=dict(enumerate(data,X))|dict(enumerate(key,KEY));delta={X+i:x for i,x in enumerate(v)if x!=m[X+i]}
 try:o,ot,orr,of=b.run(ROOT,False,True,(X,KEY,mode),5,n,0,m);c,ct,cr,cf=b.run(ROOT,True,True,(X,KEY,mode),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(mode=mode,stock_match=o[1]==delta,compiled_match=c[1]==delta))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in roots.items()if programs[addr].blob==stock[addr].blob},scope='full bounded byte arithmetic transform on synthetic block and expanded schedule, optional extra round, actual PHT/permutation closure, independent table math and diffusion matrix; no protocol or hardware')
(D/'byte-block-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
