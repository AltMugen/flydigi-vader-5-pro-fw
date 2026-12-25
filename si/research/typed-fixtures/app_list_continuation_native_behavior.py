"""Actual stock software continuations after selected guard/allocator boundary,
finite initialized RAM topology; no actual allocator or callback execution."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass222';FLUSH=0x1e28c5c;ALLOC=0x1e291b6;JOIN=0x1e0ec60;APPEND=0x1e0ec66;GAME=29456;GHEAD=GAME+3260;REC=0x600100;OWNER=0x600400;OUT=0x600800;REQ=0x600a00
roots={'native_app_flush_prepare':FLUSH,'native_app_allocated_prepare':ALLOC,'native_list_join':JOIN,'native_list_append':APPEND};bind=roots|{'game':GAME};programs={};meta={};stock={}
for P in (D/'app_list_continuation_native.o',D/'app_list_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual RAM or prior verified list provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[{FLUSH:0x1e28b46,ALLOC:0x1e2905c}.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified continuation dependency '+hex(a)))
stop=[]
def boundary(root,pc):
 marker={(FLUSH,0x1e28cb4):1,(ALLOC,0x1e2922e):1,(ALLOC,0x1e29236):0}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc):return\n'+pt),b.__dict__)
def original(root,m,regs,n):
 R=b.Registers([0]*16+[b.d.SP]);
 for k,v in regs.items():R[k]=v
 M=b.Mem(5,n,m);f=set();stop.clear();b.execute(root,False,True,R,M,[3000],[],f);return M.diff(),stop[:],f
rng=random.Random(2222);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def link(m,head,nodes):
 seq=[head,*nodes]
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)])|b.d.write(p+4,4,seq[(i-1)%len(seq)]))
def put(m,a,n,x):m.update(b.d.write(a,n,x&((1<<(8*n))-1)))
def check(root,args,regs,m,e,route):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,s,of=original(root,m,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,0 if root==FLUSH else 1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=delta or c[1]!=delta or s!=[route]or (root==ALLOC and c[0]!=(route,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),stock_match=o==delta,candidate_match=c[1]==delta,stock_route=s,route=route,candidate=c[0],stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for nn,owner_n,rep in itertools.product(range(6),range(3),range(32)):
 nodes=[0x601000+i*64 for i in range(nn)];owner_nodes=[0x602000+i*64 for i in range(owner_n)];m=b.d.write(REC+116,4,OWNER);link(m,GHEAD,nodes);link(m,OWNER+232,owner_nodes);identity=rng.randrange(65536);put(m,REC+14,2,identity);working=[];moved=list(owner_nodes)
 for p in nodes:
  kind=rng.choice((0,1,2,3,255));value=rng.choice((0,1,0xffffffff));i=rng.choice((identity,(identity+1)&65535));m[p+10]=kind;put(m,p+20,4,value);put(m,p+34,2,i)
  if (kind==3 and value==0)or(kind==2 and i==identity)or kind not in (2,3):moved.append(p)
  else:working.append(p)
 e=dict(m);link(e,GHEAD,working);link(e,OWNER+232,moved);check(FLUSH,(REC,),{6:GAME,8:REC},m,e,1)
for count,remaining,rep in itertools.product((0,1,10,11,12),range(9),range(16)):
 actual=OUT if rep else 0;m=dict(enumerate(rng.randbytes(64),GAME+1984))|{GAME+1970:count,REQ:remaining}|dict(enumerate(rng.randbytes(128),OUT));items=[rng.getrandbits(32)for _ in range(remaining)]
 for i,v in enumerate(items):put(m,REQ+8+12*i+4,4,v)
 e=dict(m)
 if actual:
  e[OUT+26]=6;e[OUT+27]=1;e[OUT+28]=0;put(e,OUT+32,4,0);take=min(max(0,12-count),max(0,remaining-2));new_count=count+take;e[GAME+1970]=new_count;e[REQ]=remaining-take
  for i,v in enumerate(items[:take]):put(e,GAME+1984+4*(count+i),4,v)
  if new_count==0:put(e,OUT+8,2,12)
  else:
   e[OUT+36]=1;e[OUT+37]=new_count;put(e,OUT+8,2,new_count*4+16)
   for i in range(new_count):e.update({OUT+40+4*i+j:e[GAME+1984+4*i+j]for j in range(4)})
 check(ALLOC,(actual,REQ,REQ+8),{0:actual,10:GAME,12:1970,14:REQ,13:REQ+8},m,e,int(bool(actual)))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='two actual stock interior list continuations: filtered finite linked-node transfer, preallocated buffer preparation (including null boundary); stop before external callback, no allocator or hardware')
(D/'app-list-continuation-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
