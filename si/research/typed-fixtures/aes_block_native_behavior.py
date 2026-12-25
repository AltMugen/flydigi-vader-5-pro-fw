"""Synthetic AES arithmetic block with actual RAM-only stock closure and
ordinary compiler code, independent finite-field matrix and public vector."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass219';ROOT=0x1e0fe40;COPY=0x1e0fd30;XOR=0x1e0fd36;GF=0x1e0fdc0;MIX=0x1e0fdd0;X=0x600100;OUT=0x600400;KEY=0x600800;S=31540592+6229
roots={'native_aes_block':ROOT,'native_copy16':COPY,'native_round_xor':XOR,'native_gf_double':GF,'native_mix_column':MIX};bind=roots|{'aes_sbox':S,'memcpy':0x1127a8};programs={};meta={};stock={}
for P in (D/'aes_block_native.o',D/'pure_record_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or independently verified arithmetic provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified AES dependency '+hex(a)))
exec(inspect.getsource(b.run).replace('[3000]','[30000]'),b.__dict__)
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
 v=gpow(x,254)if x else 0;u=v
 for i in range(1,5):u^=((v<<i)|(v>>(8-i)))&255
 return u^0x63
box=bytes(sb(x)for x in range(256));assert b.a.read(S,256)==box
rng=random.Random(2195);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for rep in range(96):
 n+=1;data=bytes.fromhex('00112233445566778899aabbccddeeff')if rep==0 else rng.randbytes(16);key=bytes(range(16))if rep==0 else rng.randbytes(16);w=[key[j:j+4]for j in range(0,16,4)]
 for j in range(4,44):
  t=w[-1]
  if j%4==0:t=bytes((box[t[1]]^gpow(2,j//4-1),box[t[2]],box[t[3]],box[t[0]]))
  w.append(bytes(a^b1 for a,b1 in zip(w[j-4],t)))
 keys=b''.join(w);schedule=b''.join(v[::-1]for v in w);state=[a^z for a,z in zip(data,keys[:16])]
 for r in range(1,11):
  s=[box[state[4*((c+j)%4)+j]]for c in range(4)for j in range(4)]
  if r!=10:s=[gf(s[4*c+j],2)^gf(s[4*c+(j+1)%4],3)^s[4*c+(j+2)%4]^s[4*c+(j+3)%4]for c in range(4)for j in range(4)]
  state=[a^z for a,z in zip(s,keys[16*r:16*(r+1)])]
 if rep==0:assert bytes(state).hex()=='69c4e0d86a7b0430d8cdb78070b4c55a'
 args=(OUT,X,KEY)if rep%2 else (X,X,KEY);dest=args[0];m=dict(enumerate(data,X))|dict(enumerate(rng.randbytes(16),OUT))|dict(enumerate(schedule,KEY));delta={dest+i:v for i,v in enumerate(state)if v!=m[dest+i]}
 try:o,ot,orr,of=b.run(ROOT,False,True,args,5,n,1,m);c,ct,cr,cf=b.run(ROOT,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(1,)or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(stock_matches=o[1]==delta,compiled_matches=c[1]==delta))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
for args in ((0,X,KEY),(OUT,0,KEY),(OUT,X,0)):
 n+=1
 try:o,ot,orr,of=b.run(ROOT,False,True,args,5,n,1,{});c,ct,cr,cf=b.run(ROOT,True,True,args,5,n,1,{})
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(0,)or o[1]:counts['mismatch-null']+=1;bad.append(dict(args=args));continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='full synthetic AES arithmetic block, public known answer and finite-field independent model, actual copy/xor/mix closure; no protocol or hardware')
(D/'aes-block-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
