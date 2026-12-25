"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass233'
ROOTS=dict(native_path_segment=0x1e2b70c,native_name_match=0x1e2b75c,native_record_key_copy=0x1e1c4b8,native_record_key_pair=0x1e1c4e6,native_header_record=0x1e2bc56,native_buffer_read=0x1e2b9bc,native_ascii_upper=0x1e2b6f2,native_strchr=0x1e13b28,native_router_lookup=0x1e1af84,native_command_le16=0x1e0e5f4)
MAIN=set(list(ROOTS.values())[:6]);ACT=0x600100;OUT=0x601000;DATA=0x602000;NODES=[0x603000+i*256 for i in range(5)];G=61356;H=27072
programs={};stock={};meta={};direct={}
for obj in (D/'record_name_native.o',A/'typed-controller-pass232/control_group_native.o',A/'typed-controller-pass206/memory_native.o',A/'typed-controller-pass225/record_router_native.o',A/'typed-controller-pass221/controller_command_scope_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'strlen':0x1127c0,'record_keys':19964,'header_record':27072,'router_globals':61356})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified name/record dependency '+hex(a)))
oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==0x1127c0:
  p=R[0];length=0
  if not ACT<=p<ACT+64:raise b.Refusal('unqualified strlen pointer')
  while length<64 and M.getbyte(p+length):length+=1
  if length==64:raise b.Refusal('unterminated name')
  R[0]=length;R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(2331);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,ret=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,int(ret is not None),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o[1]!=want or c[1]!=want or o[0]!=c[0]or (ret is not None and o[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(root=hex(root),args=args,ret=ret,stock_ret=o[0],candidate_ret=c[0],stock=o[1]==want,candidate=c[1]==want,stock_diff={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for size,lead,slash,rep in itertools.product((0,1,7,14,15,16,24,31),(b'',b'/'),(b'',b'/tail'),range(32)):
 data=lead+bytes(rng.choice(b'abX.09')for _ in range(size))+slash+b'\0';p=1 if data.startswith(b'/')else 0;part=data[p:].split(b'/',1)[0].split(b'\0',1)[0];end=p+len(part);e=dict(enumerate(part[:15].upper()+b'\0',OUT));ret=ACT+end+(data[end]==47);m=dict(enumerate(data,ACT))|dict(enumerate(rng.randbytes(32),OUT));check(ROOTS['native_path_segment'],(ACT,OUT),m,e,ret)
def compare(a,p):
 a=a.upper();p=p.upper();wild=False
 for x,y in zip(a,p):
  if wild:
   if x==46:wild=False
  elif x==y:
   if x==0:return 0
  elif y==42:wild=True
  elif y!=63:return 0xffffffff
 return 0
for rep in range(2048):
 a=bytes(rng.choice(b'aAbBC.123\0')for _ in range(16));p=bytearray(a)
 for i in range(rep%5):p[rng.randrange(16)]=rng.choice(b'*?D.\0')
 p=bytes(p);m=dict(enumerate(a,ACT))|dict(enumerate(p,DATA));check(ROOTS['native_name_match'],(ACT,DATA),m,{},compare(a,p))
for count,enabled,match,rep in itertools.product(range(4),(0,1),(-1,0,1,2),range(32)):
 nodes=NODES[:count];key=rng.randrange(4096);head=G+36;q=[head,*nodes];m={G+34:enabled};data=(key|(rng.randrange(16)<<12)).to_bytes(2,'little')+rng.randbytes(2);m.update(dict(enumerate(data,ACT))|dict(enumerate(rng.randbytes(16),OUT)));wanted=None
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)]))
 for i,p in enumerate(nodes):
  k=key if i==match else key^1;v=rng.randbytes(5);m.update(b.d.write(p+68,2,k)|dict(enumerate(v,p-44+34)))
  if enabled and i==match:wanted=v
 e=dict(enumerate(wanted,OUT))if wanted is not None else {};check(ROOTS['native_record_key_copy'],(OUT,ACT),m,e,0 if wanted is not None else 2)
for rep in range(512):
 data=rng.randbytes(4);m=dict(enumerate(data,ACT))|dict(enumerate(rng.randbytes(4),19964));check(ROOTS['native_record_key_pair'],(ACT,),m,dict(enumerate(data,19964)))
for rep in range(512):
 data=rng.randbytes(24);p=rng.randbytes(16);m=dict(enumerate(data,ACT))|b.d.write(ACT,4,DATA)|dict(enumerate(p,DATA))|dict(enumerate(rng.randbytes(40),H));e=dict(enumerate(data[4:12],H+16))|dict(enumerate(p[8:12],H+24))|{H:p[13]}|dict(enumerate(data[12:14],H+28))|dict(enumerate(data[14:16],H+30))|dict(enumerate(data[16:24],H+32));check(ROOTS['native_header_record'],(ACT,),m,e,H+32)
for kind,rep in itertools.product(range(3),range(512)):
 length=rng.randrange(33);offset=rng.randrange(33);limit=offset+rng.randrange(33);data=rng.randbytes(96);owner=ACT if kind else 0;buf=NODES[0]if kind==2 else 0;m=b.d.write(ACT+12,4,buf)|b.d.write(NODES[0],4,offset)|b.d.write(NODES[0]+8,4,DATA)|b.d.write(NODES[0]+12,4,limit)|dict(enumerate(data,DATA))|dict(enumerate(rng.randbytes(64),OUT));count=min(limit-offset,length) if buf else 0;e=(dict(enumerate(data[offset:offset+length],OUT))|b.d.write(buf,4,offset+count))if buf else {};check(ROOTS['native_buffer_read'],(owner,OUT,length),m,e,count)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)in MAIN},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)not in MAIN},scope='Six bounded complete file-name/record/buffer roots with no actual storage or hardware; reused actual source closures and bounded ROM contracts.')
(D/'record-name-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
