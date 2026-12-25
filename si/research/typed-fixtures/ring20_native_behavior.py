"""Initialized finite 20-byte RAM ring read/write, actual verified local IRQ
helpers with explicit synthetic ICFG/depth, no real IRQ or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
from irq_arch_model import install,IRQ,ADDR
D=A/'typed-controller-pass218';WRITE=0x1e2a45e;READ=0x1e2a4c4;OBJ=0x600100;BUF=0x600200;DATA=0x600600;SCRATCH=28140
roots={'native_ring_write20':WRITE,'native_ring_read20':READ};bind=roots|{'memcpy':0x1127a8,'memset':0x1127b4,'ring_read_scratch':SCRATCH,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};P=D/'ring20_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs=install();meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified IRQ provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in IRQ else (_ for _ in ()).throw(b.Refusal('unqualified ring dependency '+hex(a)))
rng=random.Random(2183);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for root in (WRITE,READ):
 for cap,depth,rep in itertools.product((20,21,32,40,64,100),(0,1,2),range(96)):
  n+=1;read=rng.choice((0,1,cap-1,cap,cap-20,rng.randrange(cap+1)));write=rng.choice((0,1,cap-1,cap,cap-20,rng.randrange(cap+1)));count=rng.choice((0,1,19,20,cap-1,cap,rng.randrange(cap+1)));cache_count=count;addr=0 if rep==0 else OBJ
  # Valid initialized finite ring pointer relation and count domain: the
  # routine uses the two explicit count fields, not independent concurrency.
  buf=rng.randbytes(cap);src=rng.randbytes(20);scratch=rng.randbytes(20);m=dict(enumerate(buf,BUF))|dict(enumerate(src,DATA))|dict(enumerate(scratch,SCRATCH))|b.d.write(ADDR,4,depth)
  for i,v in enumerate((BUF,BUF+cap,BUF+read,BUF+write,BUF+write,cache_count,count,cap)):m.update(b.d.write(OBJ+4*i,4,v))
  want={};ret=0;irq=bool(addr and (root==WRITE or count>=20));icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;final=icfg;trace=()
  if irq:
   after=icfg&~0x200;final=after|0x200 if depth==0 else after;trace=(('cli',icfg,after,depth),)+((('sti',after,final,0),)if depth==0 else ())
  if addr and root==WRITE and cap-count>=20:
   ret=20;off=write
   for v in src:
    if off==cap:off=0
    want[BUF+off]=v;off+=1
   want|=b.d.write(OBJ+12,4,BUF+off)|b.d.write(OBJ+16,4,BUF+off)|b.d.write(OBJ+20,4,count+20)|b.d.write(OBJ+24,4,count+20)
  if addr and root==READ:
   off=read if read<cap else 0
   if read==cap:want|=b.d.write(OBJ+8,4,BUF)
   if count<20:want|=dict(enumerate(bytes(20),SCRATCH))
   else:
    ret=20
    for i in range(20):
     if off==cap:off=0
     want[SCRATCH+i]=buf[off];off+=1
    want|=b.d.write(OBJ+8,4,BUF+off)|b.d.write(OBJ+20,4,count-20)|b.d.write(OBJ+24,4,count-20)
  delta={k:v for k,v in want.items()if v!=m[k]};args=(addr,DATA)if root==WRITE else(addr,)
  try:o,ot,orr,of=b.run(root,False,True,args,5,n,1,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;continue
  if o!=c or o[0]!=(ret,)or o[1]!=delta or o[3:]!=(final,trace):
   counts[(hex(root),'mismatch')]+=1
   if len(bad)<4:bad.append(dict(root=hex(root),cap=cap,read=read,write=write,count=count,stock=o[:2],candidate=c[:2],expected=(ret,delta),irq=(o[3:],c[3:],(final,trace))))
   continue
  counts[(hex(root),'matched')]+=1
  for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in roots.items()if programs[addr].blob==stock[addr].blob},scope='two complete bounded 20-byte RAM ring roots, explicit count and pointer state, independently modeled synthetic actual original and compiled IRQ primitives; no real IRQ/hardware')
(D/'ring20-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
