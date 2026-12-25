"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass245'
COUNT=0x1e23ba0;FIELD=0x1e23c86;INIT=0x1e23672;TAIL=0x1e237c8
ROOTS=dict(native_session_count=COUNT,native_session_fields=FIELD,native_session_base=INIT,native_session_tail=TAIL);parents={COUNT:0x1e1f606,FIELD:0x1e1f606,INIT:0x1e1f08c,TAIL:0x1e1f0b4};ACT=0x600100;OUT=0x601000;OWNER=0x602000;PRIOR=0x603000;G=70440;CFG=20192;TABLE=31594216
b.local_constants.update(dict(enumerate(b.a.read(TABLE,8),TABLE)))
programs={};stock={};meta={};direct={}
for obj in (D/'session_plan_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'session_list':G,'session_config':CFG,'session_rates':TABLE})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root==COUNT and pc in(0x1e23bd8,0x1e23d1a):stop.append((int(pc==0x1e23d1a),R[12],R[11]));return True
 if root==FIELD and pc==0x1e23cc8:stop.append((R[0],R[1],R[2]));return True
 if root==INIT and pc==0x1e236b4:stop.append((R[0],));return True
 if root==TAIL and pc==0x1e23820:stop.append((R[0],));return True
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

for count,flags,rep in itertools.product(range(4),(0,1,32768,65535,0xffffffff),range(64)):
 nodes=[G]+[0x605000+512*i for i in range(count)];m={};number=0
 for i,p in enumerate(nodes):
  x=rng.choice((0,p));number+=bool(x) if i else 0;m.update(b.d.write(p,4,nodes[(i+1)%len(nodes)])|b.d.write(p+228,4,x))
 v=rng.randrange(65536);m.update(b.d.write(CFG+62,2,v));ret=int(number>1);intent=((flags<<1)&65535 if flags&32768 else 0,v);check(COUNT,(flags,OUT),(),{1:flags},m,{},ret,intent,(ret,*intent))
for code,rep in itertools.product(range(4),range(128)):
 prior=rng.randrange(256);interval=rng.randrange(65536);flags=rng.randrange(65536);value=rng.getrandbits(32);m=dict(enumerate(rng.randbytes(128),ACT))|b.d.write(CFG+76,4,value);e={ACT+1:prior,ACT+6:b.a.read(TABLE+code*2,1)[0],ACT+80:code,ACT+7:0}|b.d.write(ACT+40,2,value&65535)|b.d.write(ACT+100,4,flags)|b.d.write(ACT+108,4,OWNER)|b.d.write(ACT+112,4,31585844);intent=(interval*1000,625,interval*1000//625);m.update({k:v for i,w in enumerate((code,prior,interval,OWNER,flags))for k,v in b.d.write(OUT+64+4*i,4,w).items()});check(FIELD,(ACT,OUT+64,OUT),(),{4:code,0:prior,6:ACT,10:CFG,12:flags,14:OWNER,8:0,11:interval},m,e,None,intent,intent)
for rep in range(512):
 v=rng.randrange(256);m=dict(enumerate(rng.randbytes(128),ACT))|{G+99:v};e={ACT+1:0,ACT+6:0,ACT+7:1,ACT+8:0,ACT:1,ACT+67:1,ACT+68:1,ACT+64:1,G+99:v|4}|b.d.write(ACT+56,2,0)|b.d.write(ACT+120,4,OWNER)|b.d.write(ACT+70,2,4)|b.d.write(ACT+72,2,32)|b.d.write(ACT+88,4,31594200);check(INIT,(ACT,OWNER),(),{5:ACT,8:OWNER},m,e,None,(),(ACT+64,))
for mode,status,rep in itertools.product((0,1),(0,1,255),range(128)):
 v=rng.randrange(256);z=rng.randrange(256);m=dict(enumerate(rng.randbytes(304),ACT))|dict(enumerate(rng.randbytes(64),OWNER))|b.d.write(20328,4,ACT)|{CFG+97:v,G+99:z};e={ACT+1:status,ACT:mode,ACT+275:mode,ACT+276:mode,ACT+272:mode,G+99:z|8}|b.d.write(OWNER+32,2,(v<<8)|16386)|b.d.write(OWNER+34,2,(v<<8)|16402)|b.d.write(ACT+268,4,PRIOR)|b.d.write(ACT+300,4,OWNER)|b.d.write(ACT+278,2,2)|b.d.write(ACT+280,2,26)|b.d.write(ACT+296,4,31594192);m.update({k:v for i,w in enumerate((PRIOR,mode,status))for k,v in b.d.write(OUT+64+4*i,4,w).items()});check(TAIL,(ACT,OWNER+12,OUT+64),(),{8:CFG,11:OWNER+12,6:20328,9:status,4:PRIOR,5:OWNER,10:mode},m,e,None,(),(ACT+272,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Four guarded RAM session setup scopes, explicit pre-callback boundaries instead of physical allocation or hardware.')
(D/'session-plan-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
