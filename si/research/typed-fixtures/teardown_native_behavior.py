"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass242'
SCAN=0x1e1f41a;HAND=0x1e1f48c;GATE=0x1e1f50c;EMPTY=0x1e1f56e;DET=0x1e1f586;RESET=0x1e1f592
ROOTS=dict(native_teardown_find=SCAN,native_teardown_handles=HAND,native_teardown_gate=GATE,native_teardown_empty=EMPTY,native_teardown_detach=DET,native_teardown_reset=RESET)
parents={k:SCAN for k in (HAND,GATE,EMPTY,DET,RESET)};G=70548;CFG=19800;ACT=0x600100;OUT=0x601000;OWNER=0x602000
programs={};stock={};meta={};direct={}
for obj in (D/'teardown_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'cleanup_records':70548,'board_config':19800})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==SCAN and pc==0x1e1f450:stop.append((1,R[0]));return True
 if root==SCAN and pc==0x1e1f5c4:stop.append((0,));return True
 if root==HAND:
  mark={0x1e1f490:1,0x1e1f49c:2,0x1e1f4a8:3,0x1e1f4bc:4,0x1e1f4c4:5}.get(pc)
  if mark is not None:stop.append((mark,R[0],R[1])if mark>=4 else(mark,R[0]));return True
 if root==GATE:
  if pc==0x1e1f53a:stop.append((1,R[0]));return True
  if pc==0x1e1f564:stop.append((3,R[0],R[1],R[2],R[3],b.read(M,R[16],4)));return True
  if pc==0x1e1f532:stop.append((4,R[0],R[1],R[2],R[3]));return True
  if pc==0x1e1f56e:stop.append((2 if R[12]==0 and b.read(M,R[5]+80,4)==0 and M.getbyte(R[5]+4)==1 else 5,));return True
 if root==EMPTY:
  if pc==0x1e1f582:stop.append((1,R[0]));return True
  if pc==0x1e1f5b8:stop.append((0,));return True
 if root==DET and pc==0x1e1f58e:stop.append((1,R[0]));return True
 if root==RESET and pc==0x1e1f5aa:stop.append((1,R[0]));return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2422);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,ret,intent=(),route=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|{k:v for i,w in enumerate(intent)for k,v in b.d.write(OUT+4*i,4,w).items()};cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  if 16 in regs:M.stack_alloc(R[16],b.d.SP)
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=[route]or q[0]!=(ret,):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for active0,active1,f0,f1,rep in itertools.product((0,1),(0,1),(0,8,255),(0,8,255),range(32)):
 m=b.d.write(G+88,2,active0)|b.d.write(G+144+88,2,active1)|{G+80:f0,G+144+80:f1};p=G if active0 and f0&8 else G+144 if active1 and f1&8 else 0;check(SCAN,(OUT,),(),{},m,{},int(bool(p)),(p,)if p else (), (1,p)if p else(0,))
for a,c,ptr,owner,nested,rep in itertools.product((0,12),(0,10),(0,REC if False else OWNER),(0,OWNER),(0,0x603000),range(32)):
 m=b.d.write(ACT+12,2,a)|b.d.write(ACT+10,2,c)|b.d.write(ACT+20,4,ptr)|b.d.write(ACT+116,4,owner)|b.d.write(OWNER+256,4,nested)|{ACT+1:rng.randrange(256)}
 if a:ret=1;intent=(a,)
 elif c:ret=2;intent=(c,)
 elif ptr:ret=3;intent=(ptr,)
 elif owner and nested:ret=4;intent=(owner,nested)
 else:ret=5;intent=(ACT,m[ACT+1])
 check(HAND,(ACT,OUT),(),{5:ACT,13:ACT+80,12:0},m,{},ret,intent,(ret,*intent))
for drained,flags,rep in itertools.product((0,1),(0,1,2,3,0x200000,0x200001,0x200002),range(128)):
 # Avoid preexisting flag4=1 ambiguous scope marker on zero flags; test real mutation cases explicitly.
 m=b.d.write(ACT+80,4,flags)|b.d.write(ACT+88,2,rng.randrange(65536))|b.d.write(ACT+116,4,OWNER)|{ACT+1:rng.randrange(256),ACT+4:0};e={}
 if not drained:ret=1;intent=(2,)
 elif flags&0x200000:ret=2;intent=();e={ACT+4:1}|b.d.write(ACT+80,4,0)
 elif flags&2:ret=3;intent=(5,31540748,0,int.from_bytes(bytes(m[ACT+88+i]for i in range(2)),'little'),m[ACT+1]);e={ACT+4:1}|b.d.write(ACT+80,4,flags&~2)
 elif flags&1:ret=4;intent=(OWNER,m[ACT+1],0,1);e={ACT+4:1}|b.d.write(ACT+80,4,flags&~1)
 else:ret=5;intent=()
 check(GATE,(ACT,drained,OUT),(),{4:drained,5:ACT,13:ACT+80,12:0,9:1,8:31540630,16:b.d.SP-4},m,e,ret,intent,(ret,*intent))
for owner,empty,rep in itertools.product((0,OWNER),(0,1),range(128)):
 m=b.d.write(ACT+116,4,owner)|b.d.write(OWNER+232,4,OWNER+232 if empty else ACT);ret=int(bool(owner and empty));intent=(40,)if ret else ();check(EMPTY,(ACT,OUT),(),{5:ACT,13:ACT+80},m,{},ret,intent,(ret,*intent))
for rep in range(256):
 data=rng.randbytes(128);m=dict(enumerate(data,ACT))|{CFG+146:rng.randrange(256)};ptr=int.from_bytes(data[116:120],'little');check(DET,(ACT,OUT),(),{5:ACT,13:ACT+80,12:0},m,b.d.write(ACT+116,4,0),1,(ptr,),(1,ptr))
 value=(m[CFG+146]>>3)&7;e=b.d.write(ACT+80,4,0)|b.d.write(ACT+88,2,0)|b.d.write(ACT+116,4,0)|{ACT+4:0};check(RESET,(ACT,OUT),(),{5:ACT,13:ACT+80,12:0,10:CFG},m,e,1,(value,),(1,value))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Six guarded teardown scan and state continuations; explicit callback intent only, no real timer/free/transport/hardware.')
(D/'teardown-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
