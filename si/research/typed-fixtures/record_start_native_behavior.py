"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass241'
RESET=0x1e1befc;START=0x1e1bf1a;TAIL=0x1e1bfac;APP=0x1e0e4f2;INIT=0x1e0ed9e;PREP=0x1e0ecee;SCAN=0x1e0eca4
ROOTS=dict(native_router_reset=RESET,native_router_start_scope=START,native_router_start_tail=TAIL,native_start_list_append=APP,native_start_list_init=INIT,native_dispatch_prepare=PREP,native_dispatch_scan_scope=SCAN)
parents={TAIL:START,PREP:SCAN};ACT=0x600100;OUT=0x601000;REC=0x602000;G=61356;C=19972;K=19964;CFG=19800;RSET=61916;DEF=31540656;L=10572;NODES=[0x603000+i*128 for i in range(8)]
programs={};stock={};meta={};direct={}
for obj in (D/'record_start_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'router_globals':61356,'base_config':19972,'record_keys':19964,'router_reset':61916,'board_config':19800,'record_defaults':31540656})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
defaults=b.a.read(DEF,4);b.local_constants.update(dict(enumerate(defaults,DEF)))
stop=[]
def boundary(root,pc,R,M):
 if root==START and pc==0x1e1bf84:stop.append((R[0],R[1]));return True
 if root==TAIL and pc==0x1e1bfd2:stop.append(0);return True
 if root==PREP and pc==0x1e0ed3a:stop.append((R[0],R[1]));return True
 if root==SCAN and pc==0x1e0ecd4:stop.append((1,R[7],R[10]));return True
 if root==SCAN and pc==0x1e0ed5c:stop.append((2,R[0]));return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2411);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,extra={},ret=None,route=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=([]if route is None else [route])or(ret is not None and (q[0]!=(ret,)or (route is None and R[0]!=ret))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],stock_ret=R[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v},candidate_wrong={hex(k):v for k,v in q[1].items()if cd.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for a,b_,rep in itertools.product((0,1,250,251,252,65535),(0,1,2119,2120,2121,65535),range(32)):
 m=dict(enumerate(rng.randbytes(176),C))|dict(enumerate(rng.randbytes(48),G))|b.d.write(K,2,a)|b.d.write(K+2,2,b_)|b.d.write(K+4,4,rng.getrandbits(32))|{RSET:rng.randrange(256)}
 e=b.d.write(G,4,G+44)|b.d.write(G+36,4,G+36)|b.d.write(G+40,4,G+36)|{RSET:0}|b.d.write(C+148,4,C+148)|b.d.write(C+152,4,C+148)|b.d.write(C+160,4,C+160)|b.d.write(C+164,4,C+160)|b.d.write(K+4,2,min(a or 251,251))|b.d.write(K+6,2,min(b_ or 2120,2120));check(START,(),(),{},m,e,ret=512,route=(G+44,512))
for rep in range(256):
 data=rng.randbytes(20);m=dict(enumerate(data,CFG))|dict(enumerate(rng.randbytes(176),C));e=dict(enumerate(defaults,C+34))|{C+50:data[8],C+64:8}|dict(enumerate(data[16:18],C+52))|b.d.write(C+66,2,27);check(TAIL,(),(),{5:C,4:DEF},m,e,route=0)
for misalign,size,rep in itertools.product(range(4),(36,64,256,1024,65535),range(32)):
 base=ACT+misalign;pad=(-base)%4;p=base+pad;m=dict(enumerate(rng.randbytes(64),ACT));e=b.d.write(p+28,2,(65500+size-pad)&65535)|b.d.write(p+16,4,0x5a5a5a5a)|b.d.write(p+32,4,0x5a5a5a5a)|b.d.write(p,4,p)|b.d.write(p+4,4,p)|b.d.write(p+8,4,p+20)|b.d.write(p+12,4,p+20)|b.d.write(p+20,4,p+8)|b.d.write(p+24,4,p+8);check(INIT,(base,size),(base,size),{},m,e,ret=p)
for rep in range(256):
 m=dict(enumerate(rng.randbytes(176),C))|{RSET:rng.randrange(256)};e={RSET:0}|b.d.write(C+148,4,C+148)|b.d.write(C+152,4,C+148);check(RESET,(),(),{},m,e)
for last,nbytes,rep in itertools.product((0,1),(0,1,7,16,32,63),range(32)):
 data=bytearray(rng.randbytes(104));data[32:34]=nbytes.to_bytes(2,'little');packet=rng.randbytes(104);m=dict(enumerate(data,ACT))|dict(enumerate(packet,REC));e={ACT+38:1,REC+26:12,REC+28:data[36],REC+3:52 if last else 51,REC+29:last}|dict(enumerate(data[40:40+nbytes],REC+32))|b.d.write(REC+8,2,nbytes+8)|b.d.write(REC+24,2,nbytes+4);regs={0:REC,4:ACT+32,5:L if last else NODES[0],6:L,7:ACT,8:12,11:REC,13:ACT+38};check(PREP,(ACT,REC,last),(),regs,m,e,ret=1,route=(0,REC))
for count,flag,rep in itertools.product(range(7),(0,1,255),range(128)):
 nodes=NODES[:count];m={ACT:flag};q=[L,*nodes]
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)]))
 waiting=0;selected=None
 for p in nodes:
  f0=rng.randrange(2);f1=rng.randrange(2);m[p+39]=f0;m[p+38]=f1
  if selected is None and not f0:
   if f1:waiting+=1
   elif waiting<=2:selected=p
 ret=1 if selected is not None else 2 if flag else 0;route=(1,selected,waiting)if selected is not None else(2,2)if flag else None;extra=b.d.write(OUT,4,selected)|b.d.write(OUT+4,4,waiting)if selected is not None else b.d.write(OUT,4,2)if flag else {}
 check(SCAN,(L,ACT,OUT),(0,ACT),{},m,{},extra,ret,route)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)in (RESET,APP,INIT)},scope='Three RAM list/start roots and three guarded pre-callback initialization/dispatch scopes; actual prior scratch inputs, no hardware or real allocation.')
(D/'record-start-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
