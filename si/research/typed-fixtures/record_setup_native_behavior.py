"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass244'
SCAN=0x1e1bde0;LIST=0x1e1be54;SLOT=0x1e1ba86;AFTER=0x1e1baf0
ROOTS=dict(native_setup_record=SCAN,native_setup_lists=LIST,native_setup_slot=SLOT,native_setup_slot_after=AFTER);parents={SCAN:0x1e1bdaa,LIST:0x1e1bdaa,SLOT:0x1e1ba66,AFTER:0x1e1ba66};ACT=0x600100;OUT=0x601000;CTX=0x602000;REC=0x603000;OWNER=0x604000;GAINS=31565960;SLOTS=61388;LIMITS=19968
b.local_constants.update(dict(enumerate(b.a.read(GAINS,16),GAINS)))
programs={};stock={};meta={};direct={}
for obj in (D/'record_setup_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'setup_gain':GAINS,'setup_slots':SLOTS,'setup_limits':LIMITS,'memcpy':0x1127a8})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==SCAN and pc==0x1e1be50:stop.append((R[0],R[1],R[2]));return True
 if root==LIST and pc==0x1e1be88:stop.append((R[0],R[1],R[2]));return True
 if root==SLOT and pc==0x1e1baec:stop.append((1,R[0]));return True
 if root==SLOT and pc==0x1e1bb30:stop.append((0,));return True
 if root==AFTER and pc==0x1e1bafc:stop.append((R[0],R[1]));return True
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

from struct import unpack
values=unpack('<8H',b.a.read(GAINS,16))
for rep in range(512):
 data=rng.randbytes(64);context=rng.randbytes(16);flags=rng.randrange(65536);initial=rng.randbytes(304);m=dict(enumerate(data,REC))|dict(enumerate(context,CTX))|dict(enumerate(initial,ACT));ptr=int.from_bytes(context[:4],'little');e=dict(enumerate(context[:11],ACT));e[ACT+11]=(flags>>7)&1;e.update(dict(enumerate(data[25:31],ACT+12)));e.update(dict(enumerate(data[37:59],ACT+18)));e[ACT+53]=1;gain=values[data[58]>>5];count=((gain+500)*int.from_bytes(data[47:49],'little')*(int.from_bytes(data[49:51],'little')+1))&0xffffffff;e.update(b.d.write(ACT+40,2,(2*(count//800)+2)&65535));check(SCAN,(ACT,CTX,REC,flags),(),{0:ACT,5:ptr,10:CTX,4:REC,7:flags},m,e,None,(),(ptr,6,ACT+18))
for rep in range(512):
 m=dict(enumerate(rng.randbytes(304),ACT))|b.d.write(ACT,4,OWNER)|b.d.write(OWNER,4,CTX);e=b.d.write(ACT+220,4,ACT+220)|b.d.write(ACT+224,4,ACT+220)|b.d.write(ACT+228,4,ACT+228)|b.d.write(ACT+232,4,ACT+228)|b.d.write(ACT+124,4,ACT+124)|b.d.write(ACT+128,4,ACT+124)|b.d.write(ACT+236,4,ACT+236)|b.d.write(ACT+240,4,ACT+236)|{ACT+52:6};check(LIST,(ACT,),(),{6:ACT,9:6,1:6},m,e,None,(),(CTX,ACT,31565976))
for mask in [0,65535]+[(1<<i)-1 for i in range(16)]+[rng.randrange(65536)for _ in range(512)]:
 a,c=rng.randrange(65536),rng.randrange(65536);m=dict(enumerate(rng.randbytes(304),ACT))|b.d.write(SLOTS,2,mask)|b.d.write(LIMITS,2,a)|b.d.write(LIMITS+2,2,c);i=next((i for i in range(16)if not mask&(1<<i)),16);e={}
 if i<16:
  e=b.d.write(SLOTS,2,mask|(1<<i));e.update({k:v for off,val in ((112,0x50|i),(276,a),(278,251),(288,c),(290,2120),(280,64),(282,27),(292,328),(294,328))for k,v in b.d.write(ACT+off,2,val).items()})
 check(SLOT,(ACT,),(),{4:ACT,7:0},m,e,int(i<16),(),(1,ACT)if i<16 else(0,))
for v in range(256):
 m={SLOTS+2:v};check(AFTER,(),(),{6:SLOTS,4:ACT},m,{SLOTS+2:(v-1)&255},None,(),(ACT+44,SLOTS+4))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Four actual post-allocation or pre-callback RAM initialization scopes, immutable gain table; no actual allocator, callback, hardware.')
(D/'record-setup-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
