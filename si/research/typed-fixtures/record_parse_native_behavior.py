"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass246'
COPY=0x1e1b71c;HALF=0x1e1b844;HALF2=0x1e1b89e;EIGHT=0x1e1b7bc;EIGHT2=0x1e1b7d2;PROP=0x1e1b7fc;LE16=0x1e0e5f4
ROOTS=dict(native_record_copy_fields=COPY,native_record_four_halves=HALF,native_record_four_halves_alt=HALF2,native_record_copy_eight=EIGHT,native_record_copy_eight_alt=EIGHT2,native_record_set_properties=PROP,native_command_le16=LE16);parents={q:0x1e1b55a for q in ROOTS.values() if q!=LE16};ACT=0x600100;OUT=0x601000;SRC=0x602000;OWNER=0x603000;BASE=31540596
programs={};stock={};meta={};direct={}
for obj in (D/'record_parse_native.o',A/'typed-controller-pass221/controller_command_scope_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==COPY and pc in(0x1e1b9a2,0x1e1b748):stop.append((int(pc==0x1e1b748),));return True
 if root in (HALF,HALF2) and pc in (0x1e1b876,0x1e1b8d0):stop.append((R[0],));return True
 if root==EIGHT and pc==0x1e1b83c:stop.append((9,));return True
 if root==EIGHT and pc==0x1e1b7c6:stop.append((9,));return True
 if root==EIGHT2 and pc==0x1e1b7dc:stop.append((0,));return True
 if root==PROP and pc in(0x1e1b82a,0x1e1b980):stop.append((int(pc==0x1e1b980),));return True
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

for enabled,rep in itertools.product((0,1,2),range(256)):
 d=rng.randbytes(64);m=dict(enumerate(d,SRC))|dict(enumerate(rng.randbytes(304),ACT))|{ACT+53:enabled};e=dict(enumerate(d[36:44],ACT+148))|dict(enumerate(d[44:48],ACT+164))if enabled==1 else {};ret=int(enabled==1);check(COPY,(ACT,SRC),(),{4:ACT,5:SRC,6:ACT+52},m,e,ret,(),(ret,))
for root,rep in itertools.product((HALF,HALF2),range(512)):
 d=rng.randbytes(8);m=dict(enumerate(d,SRC))|dict(enumerate(rng.randbytes(24),ACT));e={k:v for i,off in enumerate((6,18,4,16))for k,v in b.d.write(ACT+off,2,int.from_bytes(d[i*2:i*2+2],'little')).items()};check(root,(ACT,SRC),(),{9:ACT,13:SRC,4:OWNER},m,e,None,(),(OWNER,))
for root,rep in itertools.product((EIGHT,EIGHT2),range(512)):
 d=rng.randbytes(8);m=dict(enumerate(d,SRC))|dict(enumerate(rng.randbytes(48),ACT));e=dict(enumerate(d,ACT+21));check(root,(ACT,SRC),(),{7:ACT,13:SRC,8:BASE},m,e,None,(),(9,)if root==EIGHT else(0,))
for slot,active,rep in itertools.product(range(4),(0,1),range(128)):
 d=rng.randbytes(8);m=dict(enumerate(d,SRC))|dict(enumerate(rng.randbytes(64),ACT))|{OWNER+104:slot}|b.d.write(OWNER+64+slot*8,4,active);e={ACT+29:d[2]}|b.d.write(ACT+30,2,int.from_bytes(d[3:5],'little'))|b.d.write(ACT+32,2,int.from_bytes(d[5:7],'little'));check(PROP,(ACT,SRC,OWNER),(),{7:ACT,12:SRC,13:SRC+2,14:OWNER+104,4:OWNER},m,e,active,(),(active,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Six RAM record copy and halfword decoding continuations, actual previous LE16 source closure, callback and hardware excluded.')
(D/'record-parse-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
