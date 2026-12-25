"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass245'
GATE=0x1e1fb18;FLAGS=0x1e1fb64;INTENT=0x1e1fb98;SELECT=0x1e1fbea;RETRY=0x1e1fce8;STATE=0x1e1fd5c
ROOTS=dict(native_record_gate=GATE,native_record_owner_flags=FLAGS,native_record_intent=INTENT,native_record_select=SELECT,native_record_retry=RETRY,native_record_state10=STATE);parents={q:0x1e1f980 for q in ROOTS.values()};ACT=0x600100;OUT=0x601000;OWNER=0x602000;SRC=0x603000;DST=0x604000;CFG=19800;BASE=31540630;STATEPTR=ACT+40;ROUTE=ACT+96
programs={};stock={};meta={};direct={}
for obj in (D/'record_dispatch_native.o',):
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
 if root==GATE:
  if pc==0x1e1fcd6:stop.append((1,));return True
  if pc==0x1e1fb3e:stop.append((2,R[0]));return True
  if pc==0x1e1fd74:stop.append((0,));return True
 if root==FLAGS and pc in(0x1e1fb7e,0x1e1fd7a):stop.append((int(pc==0x1e1fb7e),));return True
 if root==INTENT:
  if pc==0x1e1fbcE:
   assert R[0]==44 and R[1]==BASE+808 and R[2]==0
   stop.append((1,R[3],*[b.read(M,R[16]+i,4)for i in range(0,28,4)]));return True
  if pc==0x1e1fc9e:stop.append((0,R[0]));return True
 if root==SELECT and pc in (0x1e1fd7a,0x1e1fd10,0x1e1fd12):
  if pc==0x1e1fd7a:stop.append((0,));return True
  if R[1]==BASE+98:stop.append((1 if R[2]==64 else 2,));return True
  if R[1]==BASE+178:stop.append((3+b.read(M,R[16],4),));return True
 if root==RETRY:
  if pc==0x1e1fcfa:stop.append((1,));return True
  if pc==0x1e1fd48:stop.append((2,));return True
  if pc==0x1e1fc7a:stop.append((0,));return True
 if root==STATE and pc==0x1e1fd70:stop.append((R[0],R[1],R[2]));return True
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

for cmd,kind,flag,a,rep in itertools.product((0,1,255),(0,61,62),(0,64),(0,1),range(32)):
 m={STATEPTR+2:cmd,STATEPTR+1:kind,OWNER+5:flag,OWNER+3:a}|b.d.write(OWNER+40,4,DST);ret=1 if not cmd else 2 if flag and kind==61 and a else 0;intent=(DST,)if ret==2 else ();check(GATE,(STATEPTR,OWNER,OUT),(),{6:STATEPTR,9:OWNER},m,{},ret,intent,(ret,*intent))
for busy,rep in itertools.product((0,DST),range(256)):
 x=rng.randrange(256);m={SRC+7:x,DST+11:rng.randrange(256)}|b.d.write(OWNER+48,4,SRC)|b.d.write(OWNER+40,4,DST)|b.d.write(DST+256,4,busy);ret=int(not busy);check(FLAGS,(OWNER,),(),{9:OWNER,4:ACT},m,{DST+11:x&15},ret,(),(ret,))
for valid,rep in itertools.product((0,1),range(512)):
 d=rng.randbytes(20);m=dict(enumerate(d,SRC))|{SRC+2:valid}|b.d.write(OWNER+48,4,SRC)|b.d.write(OWNER+40,4,DST);intent=(d[0],DST+187,2,d[10],d[11],int.from_bytes(d[16:18],'little'),int.from_bytes(d[18:20],'little'),d[14])if valid else (DST,);check(INTENT,(OWNER,OUT),(),{9:OWNER,8:BASE,16:b.d.SP-32},m,{},valid,intent,(valid,*intent))
for typ,a,c,rep in itertools.product((0,1,2,3,255),(0,4),(0,4),range(64)):
 m={STATEPTR+8:typ,ROUTE+1:a,CFG+128:c};ret=0 if typ not in(1,2) else typ+2 if a and c else typ;check(SELECT,(STATEPTR,ROUTE,CFG),(),{6:STATEPTR,11:ROUTE,12:CFG,8:BASE,4:ACT,16:b.d.SP-32},m,{},ret,(),(ret,))
for v,kind,flag,a in itertools.product((0,1,2,3,254,255),(0,61),(0,64),(0,1)):
 m={SRC+10:v,STATEPTR+3:255,STATEPTR+1:kind,OWNER+5:flag,OWNER+3:a}|b.d.write(OWNER+40,4,DST);q=(v+1)&255;ret=1 if q<=2 else 2 if flag and kind==61 and a else 0;e={SRC+10:q};
 if ret==1:e[STATEPTR+3]=0
 check(RETRY,(STATEPTR,OWNER,SRC),(),{1:SRC,6:STATEPTR,9:OWNER,4:ACT},m,e,ret,(),(ret,))
for rep in range(512):
 v=rng.getrandbits(32);cmd=rng.randrange(256);m={STATEPTR:rng.randrange(256),STATEPTR+1:rng.randrange(256),STATEPTR+2:cmd}|b.d.write(OWNER+40,4,DST)|b.d.write(ROUTE+44,4,rng.getrandbits(32));e={STATEPTR:10,STATEPTR+1:0}|b.d.write(ROUTE+44,4,v);check(STATE,(STATEPTR,ROUTE,v),(),{6:STATEPTR,11:ROUTE,13:v,9:OWNER},m,e,None,(),(cmd,DST,0))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Six guarded record state and callback intent continuations, physical operations excluded.')
(D/'record-dispatch-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
