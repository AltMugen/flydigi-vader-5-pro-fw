"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass213';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
IDLE=0x1e1f058;MULT=0x1e221f2;PACK=0x1e221c8;WAIT=0x1e0ec78;TABLE=70548;HEAD=70440;TASK=10572;anchors={'native_link_table_idle':IDLE,'native_link_multiple':MULT,'native_link_pack_flags':PACK,'native_mark_waiters':WAIT,'link_table':TABLE,'link_head':HEAD,'task_head':TASK}
P=D/'link_records_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (IDLE,MULT,PACK,WAIT):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

rng=random.Random(2139);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;PTR=0x600100
def check(root,args,m,expect,delta,ret):
 global n
 n+=1
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,ret,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or o[0]!=expect:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=expect,expected_delta=delta))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for flag0,flag1,active0,active1,val0,val1 in itertools.product((0,8,255),repeat=6):
 m=dict(enumerate(rng.randbytes(288),TABLE));want=1
 for i,f,h,v in ((0,flag0,active0,val0),(1,flag1,active1,val1)):
  a=TABLE+i*144;m[a+80]=f;m.update(b.d.write(a+88,2,h));m[a+4]=v
  if f&8 or (h and v):want=0
 check(IDLE,(),m,(want,),{},1)
for root,nn,status in itertools.product((MULT,WAIT),range(9),(0,PTR)):
 for rep in range(32):
  head=HEAD if root==MULT else TASK;nodes=[0x600400+i*256 for i in range(nn)]
  m=b.d.write(head,4,nodes[0]if nn else head);count=0;delta={}
  for i,node in enumerate(nodes):
   present=bool(rng.randrange(2));f=rng.choice((0,1,2,4,255))
   m.update(b.d.write(node,4,nodes[i+1]if i+1<nn else head));m.update(b.d.write(node+228,4,0x601800 if present else 0));m[node+39]=f
   count+=present and not(f&4)
   if root==WAIT and f==0:delta[node+39]=1
  if root==WAIT and status:
   for j in range(2):m[status+j]=rng.randrange(256);delta.update({status+j:0}if m[status+j]else {})
  args=()if root==MULT else (0,0,0,status)
  check(root,args,m,(int(count>1),)if root==MULT else (2,),delta,1)
for enable,value in itertools.product((0,1,2,255,0xffffffff),(0,1,127,128,255,256,0xffffffff)):
 for rep in range(32):
  x,y=rng.getrandbits(16),rng.getrandbits(16);m=b.d.write(PTR+32,2,x)|b.d.write(PTR+34,2,y)
  field=((enable<<15)&0x8000)|((value&255)<<7);ex=b.d.write(PTR+32,2,(x&0x7f7f)|field)|b.d.write(PTR+34,2,(y&0x7f7f)|field)
  check(PACK,(PTR,enable,value),m,(),{k:v for k,v in ex.items()if v!=m[k]},0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob))for name,addr in anchors.items()if addr in programs and programs[addr].blob==stock[addr].blob},scope='four whole typed RAM link/table/list validators and packed fields, finite initialized rings, no hardware')
(D/'link-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
