"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass241'
SEL=0x1e1f232;HDR=0x1e1f2fa;APP=0x1e1f316
ROOTS=dict(native_queue_select_scope=SEL,native_queue_header_scope=HDR,native_queue_ready_append=APP);parents={SEL:0x1e1f1f6,HDR:0x1e1f1f6,APP:0x1e1f1f6}
ACT=0x600100;OUT=0x601000;REC=0x602000;OWNER=0x603000;NODES=[0x604000+i*64 for i in range(6)]
programs={};stock={};meta={};direct={}
for obj in (D/'queue_route_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'unused':0,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
stop=[];entry={}
def boundary(root,pc,R):
 if pc==root:
  for k,v in entry.items():R[k]=v
 if root==SEL:
  if pc==0x1e1f23a:stop.append((1,R[0],R[1]));return True
  if pc==0x1e1f248:stop.append((2,R[0],R[1]));return True
  if pc==0x1e1f256:stop.append((3,R[0]));return True
  if pc==0x1e1f25c:stop.append((4,R[0]));return True
 if root==HDR:
  if pc==0x1e1f312:stop.append((1,R[0]));return True
  if pc==0x1e1f316:stop.append((0,));return True
 if root==APP and pc==0x1e1f326:stop.append((0,));return True
 return False
b.boundary=boundary;src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc,R):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified timer dependency '+hex(a)))
rng=random.Random(2413);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,regs,m,e,extra,ret,route,depth=0,events=()):
 global n
 n+=1;m.update(b.d.write(irq.ADDR,4,depth));want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)};stop.clear();entry.clear();entry.update(regs)
 try:o,ot,orr,of=b.run(root,False,True,(),5,n,0,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;d=depth;trace=[]
 for ev in events:
  if ev=='enter':after=icfg&~0x200;trace.append(('cli',icfg,after,d));icfg=after;d+=1
  else:
   d-=1
   if d==0:after=icfg|0x200;trace.append(('sti',icfg,after,0));icfg=after
 if d!=depth:
  ed=b.d.write(irq.ADDR,4,d);want.update({k:v for k,v in ed.items()if v!=m.get(k,0)});cd.update({k:v for k,v in ed.items()if v!=m.get(k,0)})
 if o[1]!=want or c[1]!=cd or o[3:]!=(icfg,tuple(trace))or c[3:]!=o[3:]or stop!=[route]or(ret is not None and c[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),stock=o[1]==want,candidate=c[1]==cd,stock_route=stop[:],route=route,candidate_ret=c[0],ret=ret,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(icfg,trace)))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for timer,kind,ownerflag,rep in itertools.product((0,1,123,65535),(0,1,2,3,255),(0,1,255),range(32)):
 m=b.d.write(ACT+10,2,timer)|b.d.write(ACT+116,4,OWNER)|{REC+10:kind,OWNER+17:ownerflag}
 if timer:ret=1;route=(1,timer,10000);extra=b.d.write(OUT,4,timer)|b.d.write(OUT+4,4,10000)
 elif kind==3:ret=2;route=(2,ACT,REC);extra=b.d.write(OUT,4,ACT)|b.d.write(OUT+4,4,REC)
 elif ownerflag:ret=3;route=(3,REC);extra=b.d.write(OUT,4,REC)
 else:ret=4;route=(4,kind);extra=b.d.write(OUT,4,kind)
 check(SEL,(ACT,REC,OUT),{4:ACT,5:REC,7:ACT+88},m,{},extra,ret,route)
for matched,enabled,depth,rep in itertools.product((0,1),(0,1,255),range(3),range(64)):
 id_=rng.randrange(65536);timer=rng.getrandbits(32);m=b.d.write(ACT+14,2,id_ if matched else id_^1)|{ACT+6:enabled,REC+14:rng.randrange(256)}|b.d.write(ACT+24,4,timer)|b.d.write(REC+12,2,rng.randrange(65536))
 yes=bool(matched and enabled);e={REC+14:1}|b.d.write(REC+12,2,257)if yes else {};extra=b.d.write(OUT,4,timer)if yes else {};check(HDR,(ACT,REC,id_,OUT),{4:ACT,6:REC,2:id_,8:1,11:257},m,e,extra,int(yes),(1,timer)if yes else(0,),depth,('enter',))
def link(m,head,nodes):
 q=[head,*nodes]
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)])|b.d.write(p+4,4,q[(i-1)%len(q)]))
for count,depth,rep in itertools.product(range(6),(1,2,3),range(64)):
 h=ACT+32;nodes=NODES[:count];m={};link(m,h,nodes);e=dict(m);link(e,h,nodes+[REC]);check(APP,(ACT,REC),{4:ACT,6:REC,9:h},m,e,{},None,(0,),depth,('exit',))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Three guarded queue routing/ready-list scopes, explicit prior IRQ and call arguments, no actual scheduler or transport.')
(D/'queue-route-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
