"""Original prefix record modifier and actual previous format pack closure,
independent header and byte assembly; no packet transmission."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass219';ROOT=0x1e1cb86;PACK=0x1e0e71e;FMT=0x600100;ARGS=0x600200;DATA=0x600800;OUT=0x603000
roots={'native_format_record':ROOT,'native_format_pack':PACK};bind=roots|{'memcpy':0x1127a8};programs={};meta={};stock={}
for P in (D/'format_record_native.o',A/'typed-controller-pass217/format_pack_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified format closure'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
for addr,site,limit,guard in ((ROOT,0x1e1cbbc,10,0x1e1cbb8),(ROOT,0x1e1cbf0,7,0x1e1cbb0),(PACK,0x1e0e758,12,0x1e0e730)):
 p=stock[addr];off=site-addr;tab=p.blob[off+2:off+2+limit];assert all(off+2+2*v in p.allowed for v in tab);assert b.d.dec.decode(p.blob,guard-addr)[3].startswith('if (r');p.tables[off]={off+2+i:bytes([v])for i,v in enumerate(tab)}
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified format dependency '+hex(a)))
rng=random.Random(2191);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;prefix='eEvVM PDSGA'.replace(' ','');body=['1','2','3','4','A','LB','C001','C128','C000','C255','D','E','F','G','H','I','J','K','L','l','b01','b12','c00','c99','!','z']
for seq in [[],*[[x]for x in prefix],*[[x,y]for x in prefix for y in prefix],*[[rng.choice(prefix)for _ in range(rng.randrange(1,12))]for _ in range(512)]]:
 for rep in range(2):
  n+=1;bs=[]if rep==0 else ['1']+[rng.choice(body)for _ in range(rng.randrange(1,8))];fmt=''.join(seq+bs);args=[];header=bytearray(rng.randbytes(24));new=bytearray(header);expected=bytearray();di=0;m=dict(enumerate(fmt.encode()+bytes(1),FMT))
  for t in seq:
   if t in 'eEvVM':v=rng.getrandbits(32);args.append(v);new['eEvVM'.index(t)]=(v|(4 if t in 'eE'else 0))&255
   else:new[5]|=1<<'PDSGA'.index(t)
  for t in bs:
   if t in ('1','2','3','4','H','l'):
    v=rng.getrandbits(32);args.append(v);expected.extend(v.to_bytes(4,'little')[:(2 if t=='H' else 1 if t=='l'else int(t))]);continue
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
  m.update(dict(enumerate(header+rng.randbytes(len(expected)+32),OUT)));new[6]=new[7]=3;new[8:10]=len(expected).to_bytes(2,'little');delta={OUT+i:v for i,v in enumerate(new+expected)if v!=m[OUT+i]}
  try:o,ot,orr,of=b.run(ROOT,False,True,(OUT,FMT,ARGS),5,n,0,m);c,ct,cr,cf=b.run(ROOT,True,True,(OUT,FMT,ARGS),5,n,0,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=c or o[1]!=delta:
   counts['mismatch']+=1
   if len(bad)<4:bad.append(dict(fmt=fmt,stock_match=o[1]==delta,compiled_match=c[1]==delta))
   continue
  counts['matched']+=1
  for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='full bounded format record modifier prefix and actual previous format packing closure, exact RAM output and valid initialized argv; no packet transmission')
(D/'format-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
