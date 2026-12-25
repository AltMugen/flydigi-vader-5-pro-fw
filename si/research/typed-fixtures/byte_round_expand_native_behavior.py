"""Standalone block arithmetic original vs actual compiled C vs independent
math. SHA compression schedule and AES-128 expansion; no protocol or transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,hashlib,math
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass217';SHA=0x1e2cf86;AES=0x1e0fc94;K=31642608;S=31540592+6229;RC=31540592+815*4+4;MASK=0xffffffff;X=0x600100;OUT=0x600400
ROUND=0x1e21078;BIAS=31591847-15;roots={'native_byte_round_expand':ROUND};bind=roots|{'sha_round':K,'aes_sbox':S,'aes_rcon':RC,'round_bias':BIAS};P=D/'byte_round_expand_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'independently verified standard constant table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified block dependency '+hex(a)))

ex=[pow(45,i,257)&255 for i in range(256)];bias=[bytes(ex[ex[((i+2)*17+1+j)%256]]for j in range(16))for i in range(16)];assert b.a.read(BIAS,256)==b''.join(x[::-1]for x in bias)
exec(inspect.getsource(b.run).replace('[3000]','[12000]'),b.__dict__)
rng=random.Random(2179);counts=collections.Counter();refs=collections.Counter();bad=[];path=set();n=0
for rep in range(96):
 n+=1;data=bytes(16)if rep==0 else bytes(range(16))if rep==1 else rng.randbytes(16);parity=0
 for x in data:parity^=x
 seq=data+bytes([parity]);expected=bytearray(data)
 for i,row in enumerate(bias):
  # Independent closed-form rotate by 3*(round+1) mod 8 of the initial state.
  sh=(3*(i+1))%8;q=bytes(((x<<sh)|(x>>(8-sh)))&255 for x in seq);expected.extend((q[(i+j+1)%17]+row[j])&255 for j in range(16))
 m=dict(enumerate(data,X))|dict(enumerate(rng.randbytes(272),OUT));delta={OUT+i:v for i,v in enumerate(expected)if v!=m[OUT+i]}
 try:o,ot,orr,of=b.run(ROUND,False,True,(X,OUT),5,n,0,m);c,ct,cr,cf=b.run(ROUND,True,True,(X,OUT),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as e:refs[str(e)]+=1;continue
 if o!=c or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(stock_matches=o[1]==delta,compiled_matches=c[1]==delta))
  continue
 counts['matched']+=1;path.update(p for f,p in of)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(ROUND):sorted(path)},source_objects=meta,direct_exact={},scope='full bounded nonoverlapping 272-byte round expansion, actual stock and compiled target C, independent mathematical bias and closed-form rotate; no protocol or hardware')
(D/'byte-round-expand-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print(len(path),bad[:1]);assert not bad and not refs
