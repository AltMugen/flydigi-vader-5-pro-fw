"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass241'
FIRST=0x1e2b81e;SECOND=0x1e2b898;TRANS=0x1e2b7d8;MATCH=0x1e2b75c;UP=0x1e2b6f2
ROOTS=dict(native_directory_step=FIRST,native_directory_step_second=SECOND,native_directory_translate=TRANS,native_name_match=MATCH,native_ascii_upper=UP)
parents={FIRST:0x1e2b7e8,SECOND:0x1e2b870};ACT=0x600100;OUT=0x601000;REC=0x602000;CTX=0x604000;BASE=28160
programs={};stock={};meta={};direct={}
for obj in (D/'directory_step_native.o',A/'typed-controller-pass233/record_name_native.o',A/'typed-controller-pass232/control_group_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'directory_base':28160,'directory_context':0x604000})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==FIRST and pc==0x1e2b806:stop.append(2);return True
 if root==FIRST and pc==0x1e2b808:stop.append(3);return True
 if root==SECOND and pc==0x1e2b886:stop.append(3);return True
 if (root,pc) in ((FIRST,0x1e2b86c),(SECOND,0x1e2b8ce)):stop.append(R[0]);return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2412);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,ret,row=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  if row is not None:
   M.stack_alloc(R[16],b.d.SP);M.update(dict(enumerate(row,R[16])))
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=want or s!=([ret]if row is not None else [])or q[0]!=(ret,)or(row is None and R[0]!=ret):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==want,stock=orig==want,stock_route=repr(s),ret=ret,candidate_ret=q[0],stock_ret=R[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for root,matchcrc,matchname,last,flag,rep in itertools.product((FIRST,SECOND),(0,1),(0,1),(0,1),(0,1),range(64)):
 row=bytearray(rng.randbytes(32));row[14:16]=(1 if last else 0).to_bytes(2,'little');row[12]=(row[12]&~16)|(16 if flag else 0);name=bytes(rng.choice(b'abX.09')for _ in range(16));row[16:32]=name;pattern=name.upper()if matchname else b'Z'+name[1:];row=bytes(row)
 crc=int.from_bytes(row[:2],'little');checksum=crc if matchcrc else crc^1;v=rng.getrandbits(32);base0=rng.getrandbits(32);base1=rng.getrandbits(32);m=dict(enumerate(row,REC))|dict(enumerate(pattern,ACT))|dict(enumerate(rng.randbytes(40),OUT))|b.d.write(CTX,4,v)|b.d.write(BASE,4,base0)|b.d.write(BASE+4,4,base1);e={}
 if root==FIRST:
  if not matchcrc:ret=2
  elif not matchname:ret=1 if last else 3
  else:
   ret=0;e=dict(enumerate(row,OUT+4));val=int.from_bytes(row[4:8],'little');e.update(b.d.write(OUT+8,4,((val-base0+base1)if flag else(val+v))&0xffffffff))
  regs={0:checksum,4:32,6:b.d.SP-32,7:0x603000,8:OUT+4,9:OUT,10:CTX,11:ACT,12:b.d.SP-16,16:b.d.SP-32}
 else:
  if not matchcrc:ret=-251
  elif not matchname:ret=-255 if last else 3
  else:ret=0;e=dict(enumerate(row,OUT))|b.d.write(OUT+4,4,v)
  regs={0:checksum,4:b.d.SP-30,5:v,6:b.d.SP-32,7:b.d.SP-16,8:OUT,9:ACT,16:b.d.SP-32}
 check(root,(OUT,REC,ACT,checksum),(),regs,m,e,ret&0xffffffff,row)
for rep in range(512):
 x=rng.getrandbits(32);a=rng.getrandbits(32);c=rng.getrandbits(32);m=b.d.write(BASE,4,a)|b.d.write(BASE+4,4,c);check(TRANS,(x,),(x,),{},m,{},(x-a+c)&0xffffffff)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)==TRANS},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)!=TRANS},scope='Two read-only bounded RAM directory record decision scopes after supplied checksum, actual previously verified name-match closure; no checksum peripheral or physical storage.')
(D/'directory-step-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
