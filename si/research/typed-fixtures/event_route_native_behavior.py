"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass243'
SCAN=0x1e1fe4a
ROOTS=dict(native_event_route=SCAN);parents={};ACT=0x600100;OUT=0x601000
programs={};stock={};meta={};direct={}
for obj in (D/'event_route_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root!=SCAN:return False
 if pc==0x1e1fe92:stop.append((1,R[0],R[1],R[2]));return True
 if pc==0x1e1fe98:stop.append((2,));return True
 if pc==0x1e1feb6:stop.append((3,R[0],R[1],R[2],R[3]));return True
 if pc in (0x1e1feca,0x1e1fedc):
  v=bytes(M.getbyte(R[0]+i)for i in range(6));words=(int.from_bytes(v[:4],'little'),int.from_bytes(v[4:],'little'))
  stop.append((4,*words,R[1])if pc==0x1e1feca else (5,*words));return True
 if pc==0x1e1feea:stop.append((6,));return True
 if pc==0x1e1fe82:stop.append((7,R[0]));return True
 if pc==0x1e1feee:stop.append((0,));return True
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

for typ,rep in itertools.product((1025,1026,1029,1049,3326,3325,3098,0,1024,1027,0xffffffff),range(192)):
 data=rng.randbytes(24);m=dict(enumerate(data,ACT))|b.d.write(ACT,4,typ)|b.d.write(OUT+4,4,0);word=lambda i:int.from_bytes(data[i:i+4],'little');intent=();ret=0
 if typ==1025:ret=1;intent=(ACT+4,(word(8)*1280)&0xffffffff,data[12])
 elif typ==1026:ret=2
 elif typ==1029:ret=3;intent=(0,ACT+4,data[20],word(16))
 elif typ in (1049,3326):ret=4 if typ==1049 else 5;intent=(word(4),int.from_bytes(data[8:10],'little'))+((data[12],)if typ==1049 else ())
 elif typ==3325:ret=6
 elif typ==3098:ret=7;intent=(data[4],)
 check(SCAN,(ACT,OUT),(ACT,),{},m,{},ret,intent,(ret,*intent))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Seven guarded event routing cases and default; exact argument intents only before callbacks, no transport, timer or hardware.')
(D/'event-route-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
