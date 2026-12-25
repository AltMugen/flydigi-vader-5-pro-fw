"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass235'
FIELD=0x1e1a198;LIST=0x1e1a2a2;POOL=0x1e1a108;MARK=0x1e1a152;CLEAR=0x1e1a160
ROOTS=dict(native_record_init_fields=FIELD,native_record_init_lists=LIST,native_record_pool_take_scope=POOL,native_record_mark_scope=MARK,native_record_clear_scope=CLEAR,native_gain_low=0x1e168fa,native_gain_high=0x1e1690c)
parents={FIELD:0x1e1a170,LIST:0x1e1a170,MARK:0x1e1a148}
ACT=0x600100;OUT=0x601000;REC=0x602000;G=61920;K=18748;SLOTS=[61992,62588]
programs={};stock={};meta={};direct={}
for obj in (D/'preallocated_record_native.o',A/'typed-controller-pass220/link_shadow_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memset':0x1127b4,'pool_state':61920,'record_pool':61396,'calibration_state':18748,'gain_low':31549040,'gain_high':31549080})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
low=struct.unpack('<10I',b.a.read(31549040,40));high=struct.unpack('<10I',b.a.read(31549080,40));assert low==(0x7022d9,)*10 and high==tuple(0xf003c2|((1<<(i+1))-1)<<10 for i in range(10))
oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==0x1127b4 and R[2]==596 and R[0] in SLOTS and R[1]==0:
  if budget[0]<596:raise b.Refusal('ROM helper budget')
  budget[0]-=596;M.update({R[0]+i:0 for i in range(596)});R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
stop=[]
def boundary(root,pc,R,M):
 if root==FIELD and pc==0x1e1a292:stop.append(bytes(M.getbyte(R[1]+i)for i in range(5)));return True
 if root==LIST and pc==0x1e1a2de:stop.append(R[0]);return True
 if root==POOL and pc==0x1e1a142:stop.append(0);return True
 if root==MARK and pc==0x1e1a15e:stop.append(1);return True
 if root==CLEAR and pc==0x1e1a16c:stop.append(1);return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2351);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,extra={},ret=None,route=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  if 16 in regs:M.stack_alloc(R[16],b.d.SP)
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=([]if route is None else [route])or(ret is not None and (q[0]!=(ret,)or (route is None and R[0]!=ret))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],stock_ret=R[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for gain,offset,rep in itertools.product(range(16),(0,1,2048,4095,65535),range(12)):
 data=bytearray(rng.randbytes(596));cal=(gain<<12)|rng.randrange(4096);m=dict(enumerate(data,REC))|b.d.write(ACT,4,REC)|b.d.write(K,2,cal)|b.d.write(K+16,2,offset);v=data.copy()
 for o,val in [(0,0),(2,0),(4,54152),(72,0),(74,20967),(10,48854),(12,36489),(68,21845),(70,85),(8,552),(18,1),(20,1),(98,int.from_bytes(data[98:100],'little')|6),(96,282),(94,26),(14,0),(16,0),(22,0),(26,1),(24,0),(28,1),(54,255),(92,33429),(60,0),(76,0),(78,0),(80,0)]:v[o:o+2]=val.to_bytes(2,'little')
 v[102]&=254;v[103]&=254;v[464]=(int.from_bytes(data[316:318],'little')>>8)&63;idx=min(gain,9);v[463]=idx;v[288:292]=low[idx].to_bytes(4,'little');v[296:300]=high[idx].to_bytes(4,'little')
 scaled=(-offset<<20)&0xffffffff
 if scaled>=2**31:scaled-=2**32
 div=(-1 if scaled<0 else 1)*(abs(scaled)//24000);v[304:308]=(div&0xffffffff).to_bytes(4,'little')
 check(FIELD,(ACT,OUT),(),{10:ACT,16:b.d.SP-8},m,dict(enumerate(v,REC)),dict(enumerate(b'\xff'*5,OUT)),route=b'\xff'*5)
for prior,ctr,rep in itertools.product((0,OUT),(0,1,254,255),range(64)):
 data=rng.randbytes(596);m=dict(enumerate(data,REC))|b.d.write(ACT,4,REC)|{G+8512:ctr};e=b.d.write(REC+484,4,prior)|{G+8512:(ctr+1)&255}|dict(enumerate(bytes(16),REC+376))
 for o in (16,20,24,28,32,36):e.update(b.d.write(REC+376+o,4,REC+376+(o&~7)))
 check(LIST,(ACT,prior),(),{0:prior,10:ACT,8:G},m,e,route=ACT)
for first,second,rep in itertools.product((0,1,255),(0,1,255),range(32)):
 m=dict(enumerate(rng.randbytes(596),SLOTS[0]))|dict(enumerate(rng.randbytes(596),SLOTS[1]))|{SLOTS[0]+592:first,SLOTS[1]+592:second};p=SLOTS[0]if not first else SLOTS[1]if not second else 0;e=(dict(enumerate(bytes(596),p))|{p+592:1})if p else {};check(POOL,(),(),{},m,e,ret=p,route=None if p else 0)
for slot,rep in itertools.product((0,1),range(256)):
 v=rng.getrandbits(32);m=b.d.write(G+slot*2,2,rng.randrange(65536));check(MARK,(slot,v),(),{0:v,2:slot},m,b.d.write(G+slot*2,2,(v|32768)&65535),route=1)
for rep in range(256):
 m=b.d.write(ACT,4,REC)|{REC+338:rng.randrange(256)};check(CLEAR,(ACT,),(ACT,),{},m,{REC+338:0},route=1)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},reused_direct_exact=direct,scope='Preallocated synthetic RAM record init, existing pool slot claim (fatal callback excluded), list/data and mark scopes. Actual gain source closure, no allocation, hardware or callback.')
(D/'preallocated-record-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
