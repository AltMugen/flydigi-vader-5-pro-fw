"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass242'
PLAN=0x1e1f398;GATE=0x1e1f3bc;FIRST=0x1e1f3cc;AFTER=0x1e1f3ee;LAST=0x1e1f3f2;DONE=0x1e1f416;ERR=0x1e1f634;ERR_A=0x1e1f652;ERR_B=0x1e1f668
ROOTS=dict(native_timer_plan_scope=PLAN,native_timer_plan_second_gate=GATE,native_timer_plan_first=FIRST,native_timer_plan_first_after=AFTER,native_timer_plan_last=LAST,native_timer_plan_last_after=DONE,native_error_route_scope=ERR,native_error_route_after=ERR_A)
parents={k:PLAN for k in(GATE,FIRST,AFTER,LAST,DONE)}|{ERR_A:ERR};ACT=0x600100;OUT=0x601000;CFG=19800;A_=70844;B_=70836;E_=20176
programs={};stock={};meta={};direct={}
for obj in (D/'timer_plan_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'board_config':19800,'timer_a':70844,'timer_b':70836,'error_state':20176})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
# The two after-error branches use the same C body but different stock entries.
programs[ERR_B]=programs[ERR_A];p=stock[ERR_A];stock[ERR_B]=b.Program(p.blob,p.base,ERR_B-p.base,p.allowed,{})
stop=[]
def boundary(root,pc,R,M):
 if root in(PLAN,GATE):
  mark={0x1e1f3ba:1,0x1e1f3c4:2,0x1e1f3cc:3,0x1e1f3f0:4}.get(pc)
  if mark is not None:stop.append((mark,));return True
 if root in(FIRST,LAST):
  if pc in(0x1e1f3d8,0x1e1f3fe):stop.append((1,R[0]));return True
  if pc in(0x1e1f3ea,0x1e1f412):stop.append((2,R[0],R[1],R[2]));return True
 if root==AFTER and pc in(0x1e1f3f2,0x1e1f418):stop.append((int(pc==0x1e1f3f2),));return True
 if root==DONE and pc==0x1e1f418:stop.append((0,));return True
 if root==ERR:
  if pc==0x1e1f64e:stop.append((1,R[0]));return True
  if pc==0x1e1f664:stop.append((2,R[0]));return True
  if pc==0x1e1f696:stop.append((0,));return True
 if root in(ERR,ERR_A,ERR_B) and pc==0x1e1f692:
  if root==ERR_A:stop.append((1,R[0],R[1],R[2],R[3]));return True
  stop.append((2 if root==ERR_B else 3,R[0],R[1],R[2],R[3],b.read(M,R[16],4),b.read(M,R[16]+4,4),b.read(M,R[16]+8,4)));return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and (not todo or todo[0]) and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2423);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,ret,intent=(),route=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|{k:v for i,w in enumerate(intent)for k,v in b.d.write(OUT+4*i,4,w).items()};cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  if 16 in regs:M.stack_alloc(R[16],b.d.SP)
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=[route]or(ret is not None and q[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for flag,rep in itertools.product(range(32),range(32)):
 prior=rng.randrange(256);m={CFG+146:prior};ret=1 if not flag&1 else 2 if not flag&2 else 3;check(PLAN,(flag,),(flag,),{},m,{CFG+146:(prior&~56)|((flag<<3)&56)},ret,(),(ret,))
 ret=2 if not flag&2 else 3 if flag&0xffffff01 else 4;check(GATE,(flag,),(),{4:flag},m,{},ret,(),(ret,))
for root,timer,rep in itertools.product((FIRST,LAST),(0,1,123,65535,65536),range(64)):
 addr=A_ if root==FIRST else B_;m=b.d.write(addr,4,rng.getrandbits(32))|b.d.write(addr+4,4,timer)
 if timer:ret=1;intent=(timer&65535,);e={}
 else:ret=2;intent=(addr,31584436 if root==FIRST else 31584396,10 if root==FIRST else 300);e=b.d.write(addr,4,0)
 check(root,(OUT,),(),{},m,e,ret,intent,(ret,*intent))
for root,gate,rep in itertools.product((AFTER,DONE),(0,1),range(256)):
 addr=A_ if root==AFTER else B_;value=rng.getrandbits(32);m=b.d.write(addr+4,4,rng.getrandbits(32));ret=gate if root==AFTER else None;check(root,(value,gate)if root==AFTER else(value,),(),{0:value,4:addr,5:gate},m,b.d.write(addr+4,4,value),ret,(),(gate if root==AFTER else 0,))
for active,status,rep in itertools.product((0,1,255),(-35,-22,0,-1,125),range(128)):
 code=rng.getrandbits(32);m={E_+6:active};e={}
 if status==-35:ret=1 if active else 2;intent=(code,)
 elif not active and status==-22:ret=3;intent=(3,31540894,253,0,code,1,0)
 else:ret=0;intent=()
 check(ERR,(code,status&0xffffffff,OUT),(code,status&0xffffffff),{},m,e,ret,intent,(ret,*intent))
for active,rep in itertools.product((0,1),range(256)):
 code=rng.getrandbits(32);m={E_+6:active};e={E_+6:0}if active else {};ret=1 if active else 2;intent=(7,31540624,4,code)if active else(3,31540894,4,0,code,1,0)
 check(ERR_A if active else ERR_B,(code,active,OUT),(),{4:code,5:31540624,6:E_,16:b.d.SP-12},m,e,ret,intent,(ret,*intent))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Guarded timer-plan and error route RAM-only continuations, no actual callbacks or timer actions.')
(D/'timer-plan-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
