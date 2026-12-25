"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass239'
T10=0x1e2a626;TH=0x1e2a634;E10=0x1e2a5e0;EH=0x1e2a6b0;SET=0x1e2abbe;MARK=0x1e2abec;JOIN=0x1e2a552;ID=0x1e2a538
ROOTS=dict(native_timer_10_scope=T10,native_timer_half_scope=TH,native_timer_10_tail=E10,native_timer_half_tail=EH,native_timer_set_data=SET,native_timer_mark_other=MARK,native_timer_append_link=JOIN,native_event_unique16=ID)
parents={E10:T10,EH:TH}
G=10592;S=28184;GAME=29456;ACT=0x600100;NODES=[0x601000+i*64 for i in range(8)]
programs={};stock={};meta={};direct={}
for obj in (D/'timer_slot_native.o',A/'typed-controller-pass228/event_scheduler_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'timer_slots':S,'timer_globals':G,'game':GAME,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
stop=[];entry={}
def boundary(root,pc,R):
 if pc==root and root in(E10,EH):
  for k,v in entry.items():R[k]=v
 if root==T10 and pc in(0x1e2a58a,0x1e2a5dc):stop.append(0 if pc==0x1e2a58a else R[4]);return True
 if root==TH and pc in(0x1e2a660,0x1e2a6ac):stop.append(0 if pc==0x1e2a660 else R[5]);return True
 if root==E10 and pc==0x1e2a61e:stop.append(R[7]);return True
 if root==EH and pc==0x1e2a6d4:stop.append(R[5]);return True
 return False
old_regop=b.regop
def timer_regop(s,R):
 if s=='r3 = rets':return {3:0x100004},{}  # synthetic caller; immediately overwritten by stock r3=1
 return old_regop(s,R)
b.regop=timer_regop
b.boundary=boundary;src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc,R):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified timer dependency '+hex(a)))
rng=random.Random(2392);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,ret=None,depth=None):
 global n
 n+=1;locked=depth is not None
 if locked:m.update(b.d.write(irq.ADDR,4,depth))
 want={k:v for k,v in e.items()if v!=m.get(k,0)};stop.clear();entry.clear();entry.update(regs)
 try:o,ot,orr,of=b.run(root,False,True,origargs,5,n,0,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after;trace=[('cli',icfg,after,depth)] if locked else []
 if locked and depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 if not locked:final=icfg
 if o[1]!=want or c[1]!=want or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]or(ret is not None and (stop!=[ret]or c[0]!=(ret,))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o[1]==want,candidate=c[1]==want,stock_route=stop[:],ret=ret,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace),wrong={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for root,used0,used1,interval,depth,rep in itertools.product((T10,TH),(0,1),(0,1),(0,1,3,4,100,0xffffffff),range(3),range(24)):
 data=rng.getrandbits(32);cb=rng.getrandbits(32);flag=rng.getrandbits(32);records=rng.randbytes(64);tick=rng.getrandbits(32);m=dict(enumerate(records,S))|{S+31:used0,S+63:used1}|b.d.write(G+(8 if root==T10 else 12),4,tick);p=S if not used0 else S+32 if not used1 else 0;e={}
 if p:
  value=max(interval,3)if root==T10 else interval;f=1 if root==T10 else flag;word=int.from_bytes(records[p-S+24:p-S+28],'little');e={p+31:1,p+30:0}|b.d.write(p+12,4,cb)|b.d.write(p+8,4,data)|b.d.write(p+24,4,(word&0xfc000000)|(value&0xffffff)|((f&1)<<25))|b.d.write(p+20,4,(tick+(value//10 if root==T10 else value>>1))&0xffffffff)
 args=(cb,data,interval)if root==T10 else(cb,data,interval,flag)
 check(root,args,args,{},m,e,p,depth)
def link(m,head,nodes):
 q=[head,*nodes]
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)])|b.d.write(p+4,4,q[(i-1)%len(q)]))
for root,old,prior,depth,count,rep in itertools.product((E10,EH),(0,1,65534,65535),(0,REC if False else ACT),range(3),(0,1,3),range(16)):
 p=S;data=rng.getrandbits(32);m=dict(enumerate(rng.randbytes(32),p))|b.d.write(GAME+172,2,old);new=(old+1)&65535;id=new or(data&65535);e=b.d.write(GAME+172,2,new)|b.d.write(p+16,4,prior or 31541391)
 if root==E10:
  nodes=NODES[:count];head=G+24;link(m,head,nodes)
  for i,node in enumerate(nodes):m.update(b.d.write(node+28,2,(id+i)&65535))
  id=(id+count)&65535;e.update(b.d.write(p+28,2,id));link(e,head,nodes+[p]);regs={0:prior,4:p,5:data,6:31541391,8:G};ret=id
 else:e.update(b.d.write(p+28,2,id));regs={0:prior,4:data,5:p,6:31541391};ret=p
 check(root,(p,prior,data),(),regs,m,e,ret,depth if root==E10 else None)
for root,count,depth,rep in itertools.product((SET,MARK),range(6),range(3),range(64)):
 nodes=NODES[:count];head=G+(24 if root==SET else 32);m={};link(m,head,nodes);target=rng.choice((0,1,2,65536));value=rng.getrandbits(32);e={};found=False
 for p in nodes:
  val=rng.randrange(3);flags=rng.getrandbits(32);m.update(b.d.write(p+28,2,val)|b.d.write(p+24,4,flags)|b.d.write(p+12,4,rng.getrandbits(32)))
  if val==target and (root==SET or not found):e.update(b.d.write(p+12,4,value)if root==SET else b.d.write(p+24,4,flags|0x1000000));found=True
 args=(target,value)if root==SET else(target,);check(root,args,args,{},m,e,None,depth)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)in (SET,MARK,JOIN)},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)not in (SET,MARK,JOIN)},scope='Two finite preallocated timer slot prefixes and supplied callback result tails; actual list/IRQ C closure; no real allocator or scheduling callbacks. Two complete RAM list operations.')
(D/'timer-slot-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
