"""Bounded format descriptor output, original vs natural source plus independent
byte builder; actual 12-case table and ROM memcpy. No packet submission."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass217';ROOT=0x1e0e71e;FMT=0x600100;ARGS=0x600200;DATA=0x600800;OUT=0x603000
P=D/'format_pack_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line))};blob,rr=relocate(E,E.one('native_format_pack'),ROOT,lambda z:({'memcpy':0x1127a8}[z.name],'actual ROM memcpy'));program=b.Program(blob,ROOT,0,allowed,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
site=0x1e0e758-lo;tab=stock.blob[site+2:site+14];assert b.d.dec.decode(stock.blob,0x1e0e730-lo)[3].startswith('if (r1 <= 11)') and len(tab)==12 and all(site+2+2*v in stock.allowed for v in tab);stock.tables[site]={site+2+i:bytes([v])for i,v in enumerate(tab)}
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified format dependency '+hex(a)))
rng=random.Random(2171);counts=collections.Counter();refs=collections.Counter();bad=[];path=set();n=0;tokens=['1','2','3','4','A','LB','C001','C128','C000','C255','D','E','F','G','H','I','J','K','L','l','b01','b12','c00','c99','!','z']
formats=[[],*[[x]for x in tokens],*[[x,y]for x in tokens for y in tokens]]+[[rng.choice(tokens)for _ in range(rng.randrange(1,10))]for _ in range(512)]
for seq in formats:
 n+=1;fmt=''.join(seq);m=dict(enumerate(fmt.encode()+bytes(1),FMT));args=[];expected=bytearray();di=0
 for t in seq:
  if t in ('1','2','3','4','H','l'):
   v=rng.getrandbits(32);args.append(v);expected.extend(v.to_bytes(4,'little')[:(2 if t=='H' else 1 if t=='l' else int(t))]);continue
  if t=='L':args.append(rng.randrange(128));continue
  if t.startswith('b'):
   for _ in range(int(t[1:])):v=rng.getrandbits(32);args.append(v);expected.append(v&255)
   continue
  if t in ('A','LB') or t.startswith(('C','c')):
   if t=='LB':size=rng.randrange(128);args.append(size)
   elif t=='A':size=6
   else:size=int(t[1:])
   data=rng.randbytes(size);addr=DATA+di*256;di+=1;args.append(addr);m.update(dict(enumerate(data,addr)));expected.extend(data)
 for i,v in enumerate(args):m.update(b.d.write(ARGS+4*i,4,v))
 m.update(dict(enumerate(rng.randbytes(len(expected)+32),OUT)));delta={OUT+i:v for i,v in enumerate(expected)if v!=m[OUT+i]}
 try:o,ot,orr,of=b.run(ROOT,False,True,(OUT,FMT,ARGS),5,n,1,m);c,ct,cr,cf=b.run(ROOT,True,True,(OUT,FMT,ARGS),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(len(expected),)or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<16:bad.append(dict(fmt=fmt,stock=o[0],stock_bytes=bytes(o[1].get(OUT+i,m[OUT+i])for i in range(len(expected)+min(16,32))).hex(),candidate=c[0],candidate_bytes=bytes(c[1].get(OUT+i,m[OUT+i])for i in range(len(expected)+min(16,32))).hex(),expected=bytes(expected).hex()))
  continue
 counts['matched']+=1;path.update(p for f,p in of)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(ROOT):sorted(path)},direct_exact={},source_objects=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),scope='bounded descriptor packing valid decimal lengths and initialized argv, actual ROM copy and table, no transmission')
(D/'format-pack-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print(len(path),bad[:2]);assert not bad and not refs
