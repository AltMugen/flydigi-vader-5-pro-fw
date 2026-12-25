"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass246'
GATE=0x1e2a9fe;INTENT=0x1e2aa18;AFTER=0x1e2aa36;RETRY=0x1e2aa7a;MIN=0x1e2aaa0;SCHED=0x1e2aab6
ROOTS=dict(native_timer_gate=GATE,native_timer_intent=INTENT,native_timer_after=AFTER,native_timer_retry_intent=RETRY,native_timer_minimum=MIN,native_timer_schedule_intent=SCHED);parents={q:0x1e2a9d4 for q in ROOTS.values()};ACT=0x600100;OUT=0x601000;G=10592;HEAD=G+24
programs={};stock={};meta={};direct={}
for obj in (D/'timer_dispatch_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'timer_base':G})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==GATE and pc in(0x1e2aa5e,0x1e2aa98,0x1e2aa14):stop.append(({0x1e2aa5e:1,0x1e2aa98:2,0x1e2aa14:0}[pc],));return True
 if root==INTENT and pc==0x1e2aa32:stop.append((R[0],R[1],R[2],*[b.read(M,R[16]+i,4)for i in(0,4,8)]));return True
 if root==AFTER and pc in(0x1e2aa94,0x1e2aa7a,0x1e2aa90,0x1e2aa5c):
  if pc==0x1e2aa94:stop.append((1 if expected_result==21 else 4 if not expected_result else 3,));return True
  stop.append(({0x1e2aa7a:2,0x1e2aa90:3 if expected_result else 4,0x1e2aa5c:5}[pc],));return True
 if root==RETRY and pc==0x1e2aa8a:stop.append((R[0],R[1],R[2]));return True
 if root==MIN and pc==0x1e2aab2:stop.append((R[2],));return True
 if root==SCHED and pc in (0x1e2aac6,0x1e2aaca):stop.append((0,)if pc==0x1e2aac6 else(R[0],R[1]));return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and (not todo or todo[0]) and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2422);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,ret,intent=(),route=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|{k:v for i,w in enumerate(intent)for k,v in b.d.write(OUT+4*i,4,w).items()};cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  if 16 in regs:M.stack_alloc(R[16],b.d.SP)
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=[route]or (ret is not None and q[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)

for flagged,due,rep in itertools.product((0,1),(0,1),range(256)):
 v=rng.randrange(0x7ffffffe);deadline=v if due else v+1;m={ACT+27:flagged,ACT+30:rng.randrange(256)}|b.d.write(ACT,4,HEAD)|b.d.write(ACT+20,4,deadline)|b.d.write(G+8,4,v);ret=1 if flagged else 0 if due else 2;check(GATE,(ACT,),(),{7:ACT,5:G,11:1},m,{ACT+30:1}if not ret else {},ret,(),(ret,))
for rep in range(512):
 data=rng.randbytes(32);m=dict(enumerate(data,ACT));w=lambda k:int.from_bytes(data[k:k+4],'little');intent=(w(16),int.from_bytes(data[28:30],'little')|0x300000,3,w(8),1,w(12));check(INTENT,(ACT,OUT),(),{7:ACT,11:1,13:b.d.SP-16,16:b.d.SP-16},m,{},None,intent,intent)
for result,flag,rep in itertools.product((0,4,14,21,255),(0,0x2000000),range(128)):
 v=rng.getrandbits(32);val=rng.randrange(1<<24)|flag;m=b.d.write(ACT+24,4,val)|b.d.write(G+8,4,v)|b.d.write(ACT+20,4,rng.getrandbits(32))|{ACT+30:1};expected_result=result;ret=1 if result==21 else 2 if result in(4,14) else 3 if result else 4 if flag else 5;e={ACT+30:0}
 if ret==5:e.update(b.d.write(ACT+20,4,(v+(val&0xffffff)//10)&0xffffffff))
 check(AFTER,(ACT,result),(),{0:result,4:ACT+24,7:ACT,10:0,5:G,12:10},m,e,ret,(),(ret,))
for rep in range(256):
 v=rng.randrange(65536);m=b.d.write(ACT+16,4,rng.getrandbits(32))|b.d.write(ACT+28,2,v);intent=(31541391,v|0x300000,3);check(RETRY,(ACT,OUT),(),{7:ACT,9:31541391},m,b.d.write(ACT+16,4,31541391),None,intent,intent)
for count,rep in itertools.product(range(6),range(128)):
 nodes=[HEAD]+[0x602000+64*i for i in range(count)];m={};vals=[]
 for i,node in enumerate(nodes):
  m.update(b.d.write(node,4,nodes[(i+1)%len(nodes)]));v=rng.getrandbits(32)
  if i:vals.append(v);m.update(b.d.write(node+20,4,v))
 ret=min(vals,default=0xffffffff);check(MIN,(HEAD,),(),{0:HEAD},m,{},ret,(),(ret,))
for special,rep in itertools.product((0,1),range(512)):
 v=rng.getrandbits(32);x=0xffffffff if special else rng.getrandbits(32);d=(x-v)&0xffffffff;intent=(0,)if x==0xffffffff else (31820,2 if d==0 or d&0x80000000 else d);check(SCHED,(x,OUT),(),{2:x,5:G,8:31820},b.d.write(G+8,4,v),{},None,intent,intent)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Six finite timer-worker software continuations before real scheduler or callbacks; no hardware.')
(D/'timer-dispatch-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
