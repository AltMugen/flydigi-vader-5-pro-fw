"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass242'
INIT=0x1e2a442;POST=0x1e2a0cc;DIS=0x1e2a1f8;WRITE=0x1e2a45e
ROOTS=dict(native_event_ring_init=INIT,native_event_ring_init_scope=POST,native_event_ring_dispatch=DIS,native_ring_write20=WRITE);parents={POST:0x1e2a0c2}
G=10592;ACT=0x600100;OUT=0x601000;REC=0x602000;BUF=REC+36
programs={};stock={};meta={};direct={}
for obj in (D/'event_ring_native.o',A/'typed-controller-pass218/ring20_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'event_globals':G,'memcpy':0x1127a8,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
stop=[];entry={}
def boundary(root,pc,R):
 if pc==root:
  for k,v in entry.items():R[k]=v
 if root==POST and pc in(0x1e2a0e2,0x1e2a0e6):stop.append(R[0]);return True
 if root==DIS and pc==0x1e2a234:stop.append((2,));return True
 if root==DIS and pc==0x1e2a26e:stop.append((1,R[0]));return True
 if root==DIS and pc in(0x1e2a246,0x1e2a272):stop.append((0,));return False
 return False
old_regop=b.regop
def ring_regop(s,R):
 if s=='r0 = rets':return {0:0x100004},{} # known synthetic caller location overwritten before use
 return old_regop(s,R)
b.regop=ring_regop
b.boundary=boundary;src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc,R):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified timer dependency '+hex(a)))
rng=random.Random(2421);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,extra={},ret=None,route=None,depth=0,events=()):
 global n
 n+=1;m.update(b.d.write(irq.ADDR,4,depth));want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)};stop.clear();entry.clear();entry.update(regs)
 try:o,ot,orr,of=b.run(root,False,True,origargs,5,n,0,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;d=depth;trace=[]
 for ev in events:
  if ev=='enter':after=icfg&~0x200;trace.append(('cli',icfg,after,d));icfg=after;d+=1
  else:
   d-=1
   if d==0:after=icfg|0x200;trace.append(('sti',icfg,after,0));icfg=after
 assert d==depth
 if o[1]!=want or c[1]!=cd or o[3:]!=(icfg,tuple(trace))or c[3:]!=o[3:]or stop!=([]if route is None else [route])or(ret is not None and c[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),stock=o[1]==want,candidate=c[1]==cd,stock_route=stop[:],route=route,candidate_ret=c[0],ret=ret,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(icfg,trace),wrong={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def init(r,buf):
 return {k:v for i,w in enumerate((buf,buf+256,buf,buf,buf,0,0,256,0))for k,v in b.d.write(r+4*i,4,w).items()}
for rep in range(256):
 m=dict(enumerate(rng.randbytes(36),REC));check(INIT,(REC,BUF),(REC,BUF),{},m,init(REC,BUF))
for prior,rep in itertools.product((0,REC),range(256)):
 m=dict(enumerate(rng.randbytes(36),REC))|b.d.write(G+144,4,rng.getrandbits(32));e=b.d.write(G+144,4,prior);ret=0 if prior else 0xfffffff4
 if prior:e.update(init(REC,BUF))
 check(POST,(prior,),(),{0:prior},m,e,ret=ret,route=ret)
for active,kind,command,flag,same,full,depth,rep in itertools.product((0,1),(0,1,7),(0,1,3,7),(0,1),(0,1),(0,1),range(3),range(4)):
 packet=bytearray(rng.randbytes(20));packet[0]=kind;packet[9]=command;prior=rng.randrange(256);packet[10]=prior if same else prior^1
 count=rng.choice((0,20,236))if not full else rng.choice((237,240,256));pos=rng.choice((0,1,236,237,255,256));write=BUF+pos
 cb=0 if rep&1 else 0x605000
 m=dict(enumerate(packet,ACT))|dict(enumerate(rng.randbytes(256),BUF))|init(REC,BUF)|b.d.write(REC+12,4,write)|b.d.write(REC+16,4,write)|b.d.write(REC+20,4,count)|b.d.write(REC+24,4,count)|b.d.write(G+144,4,REC if active else 0)|b.d.write(G+148,4,cb)|{G+131:flag,G+132:0,G+133:prior}
 e={};events=[];ignored=False;ret=0;route=None;extra={}
 if not active:ret=2;route=(2,)
 else:
  if kind==1:
   events.extend(('enter','exit'))
   if flag and command!=3 and command==1:e[G+133]=packet[10];ignored=True
   elif flag and command!=3 and same:ignored=True
   elif flag:e[G+133]=255
  if ignored:route=(0,)
  else:
   events.extend(('enter','exit'))
   if 256-count>=20:
    tail=256-pos;first=min(tail,20);e.update(dict(enumerate(packet[:first],write))|dict(enumerate(packet[first:],BUF)));new=write+20 if tail>=20 else BUF+20-tail;e.update(b.d.write(REC+12,4,new)|b.d.write(REC+16,4,new)|b.d.write(REC+20,4,count+20)|b.d.write(REC+24,4,count+20))
   if cb:ret=1;route=(1,cb);extra=b.d.write(OUT,4,cb)
   else:route=(0,)
 check(DIS,(ACT,OUT),(ACT,),{},m,e,extra,ret,route,depth,events)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)==INIT},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)!=INIT},scope='Existing 20-byte ring initialization, post-allocation result and gated dispatch; actual ring source and synthetic IRQ; no actual allocation or scheduler callbacks.')
(D/'event-ring-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
