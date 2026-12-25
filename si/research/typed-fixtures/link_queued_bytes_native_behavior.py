"""Initialized finite 20-byte RAM ring read/write, actual verified local IRQ
helpers with explicit synthetic ICFG/depth, no real IRQ or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
from irq_arch_model import install,IRQ,ADDR
D=A/'typed-controller-pass218';WRITE=0x1e2a45e;READ=0x1e2a4c4;OBJ=0x600100;BUF=0x600200;DATA=0x600600;SCRATCH=28140
LIST=0x1e1f840;roots={'native_link_queued_bytes':LIST};bind=roots|{'memcpy':0x1127a8,'memset':0x1127b4,'ring_read_scratch':SCRATCH,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};P=D/'ring20_extended_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs=install();meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified IRQ provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in IRQ else (_ for _ in ()).throw(b.Refusal('unqualified ring dependency '+hex(a)))

rng=random.Random(2184);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;OWNER=0x600500
for disabled,active,depth,a,bn,rep in itertools.product((0,8),(0,1),(0,1,2),range(4),range(4),range(8)):
 n+=1;nodes1=[0x601000+i*64 for i in range(a)];nodes2=[0x602000+i*64 for i in range(bn)];head1=OWNER+232;head2=OBJ+32;identifier=rng.randrange(65536);m=b.d.write(OBJ+116,4,OWNER)|b.d.write(OBJ+14,2,identifier)|{OBJ+80:disabled,OBJ+6:active}|b.d.write(ADDR,4,depth);total=0
 for head,nodes in ((head1,nodes1),(head2,nodes2)):
  m.update(b.d.write(head,4,nodes[0]if nodes else head))
  for i,node in enumerate(nodes):
   m.update(b.d.write(node,4,nodes[i+1]if i+1<len(nodes)else head))
   if head==head1:
    kind=rng.choice((0,1,2,255));match=identifier if rng.randrange(2)else (identifier+1)&65535;length=rng.randrange(65536);m[node+10]=kind;m.update(b.d.write(node+34,2,match)|b.d.write(node+32,2,length));total+=length if kind==2 and match==identifier else 0
   else:
    kind=rng.choice((0,1,2,255));length=rng.randrange(65536);m[node+14]=kind;m.update(b.d.write(node+8,2,length));total+=length-4 if kind==1 else 0
 if disabled or not active:total=0
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after|0x200 if depth==0 else after;trace=(('cli',icfg,after,depth),)+((('sti',after,final,0),)if depth==0 else ())
 try:o,ot,orr,of=b.run(LIST,False,True,(OBJ,),5,n,1,m);c,ct,cr,cf=b.run(LIST,True,True,(OBJ,),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(total&0xffffffff,)or o[1]or o[3:]!=(final,trace):
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(stock=o,candidate=c,expected=(total&0xffffffff,final,trace)))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in roots.items()if programs[addr].blob==stock[addr].blob},scope='complete bounded two-list queued-byte sum, finite initialized rings, independently modeled synthetic actual original and compiled IRQ primitives; no real IRQ/hardware')
(D/'link-queued-bytes-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
