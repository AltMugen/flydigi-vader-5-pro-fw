"""Volatile report header, sampled clock arithmetic, preallocated queue scope.
Never execute an actual clock/timer/allocator/transport call or hardware."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass229';DEL=0x1e1f6b6;NEW=0x1e1c97c;HDR=0x1e28774;AFTER=0x1e287b2;GET=0x1e2895e;SET=0x1e289e0;CLEAN=0x1e28ada;JOIN=0x1e0ec60;G=29456;HEAD=G+3260;R=0x600100;OUT=0x601000;OWN=0x602000;INNER=0x603000;NODES=[0x604000+64*i for i in range(5)]
roots={'native_report_delta':DEL,'native_report_newer':NEW,'native_report_header':HDR,'native_report_after_clock':AFTER,'native_report_get_scope':GET,'native_report_set_scope':SET,'native_queue_cleanup_scope':CLEAN,'native_list_join':JOIN};parents={AFTER:HDR};programs={};stock={};meta={};direct={}
for obj in (D/'report_queue_native.o',A/'typed-controller-pass222/app_list_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((roots|{'game':G,'memcpy':0x1127a8})[z.name],'actual ROM/RAM or prior pure source'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob));
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified report dependency '+hex(a)))
stop=[]
def boundary(root,pc):
 marker={(HDR,0x1e287ae):0,(AFTER,0x1e287e4):0,(GET,0x1e289ac):1,(SET,0x1e28a0e):1,(CLEAN,0x1e28b1a):1}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc):return\n'+pt),b.__dict__)
def original(root,m,args,regs,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
 for k,v in regs.items():Rg[k]=v
 b.execute(root,False,True,Rg,M,[5000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2291);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
sn=lambda x:x-0x100000000 if x&0x80000000 else x;u=lambda x:x&0xffffffff
def delta(from_,to):return (to-from_)&0xffffffe if sn(to)>=sn(from_)else u(0x8000000-from_+to)
def check(root,args,origargs,regs,m,e,route,ret):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};exp=([route]if root in(HDR,AFTER)or route==1 and root in(GET,SET,CLEAN)else [])
 try:r,o,s,of=original(root,m,origargs,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=want or c[1]!=want or s!=exp or (ret and (c[0]!=(route,)or not exp and r!=route)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==want,candidate=c[1]==want,stock_route=s,route=route,candidate_ret=c[0],stock_ret=r,stock_diff={hex(k):v for k,v in o.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
vals=(0,1,2,0xffff,0x7ffffff,0x8000000,69120000,0x7fffffff,0x80000000,0xffffffff)
for a,b_,rep in itertools.product(vals,vals,range(4)):
 if rep==3:a,b_=rng.getrandbits(32),rng.getrandbits(32)
 check(DEL,(a,b_),(a,b_),{}, {},{},delta(a,b_),1);x=a if sn(a)>sn(b_)else u(a+0x8000000);check(NEW,(a,b_),(a,b_),{}, {},{},int(sn(u(x-b_))<69120000),1)
for now,rep in itertools.product(vals,range(48)):
 state=bytearray(rng.randbytes(160));owner=bytearray(rng.randbytes(256));inner=bytearray(rng.randbytes(100));out=bytearray(rng.randbytes(64));state[116:120]=OWN.to_bytes(4,'little');owner[228:232]=INNER.to_bytes(4,'little');m=dict(enumerate(state,R))|dict(enumerate(owner,OWN))|dict(enumerate(inner,INNER))|dict(enumerate(out,OUT));e=bytearray(out);e[0]=(inner[12]>>3)&1;e[1]=(inner[13]>>6)&1;e[2]=inner[33]>>7;e[3]=inner[32]>>7;e[36:40]=owner[100:104];check(HDR,(R,OUT),(R,OUT,0),{},m,dict(enumerate(e,OUT)),0,0)
 before=int.from_bytes(owner[60:64],'little');d=sn(delta(before,now));v=(abs(d)//800)*(-1 if d<0 else 1);e=bytearray(out);e[4:6]=(v%65536).to_bytes(2,'little');e[8:18]=owner[29:39];e[20:36]=inner[60:76];e[40:44]=bytes(4);e[18:20]=e[6:8]=bytes(2);check(AFTER,(OWN,OUT,now),(),{0:now,3:before,5:OUT,6:R,7:OWN},m,dict(enumerate(e,OUT)),0,0)
for flag,cached,enabled,rep in itertools.product((0,1,255),(0,1,0xffffffff),(0,1),range(64)):
 state=bytearray(rng.randbytes(160));out=bytearray(rng.randbytes(64));val=rng.randrange(256);m=dict(enumerate(state,R))|dict(enumerate(out,OUT))|{G+3138:flag,G+3155:enabled,G+3156:val}|b.d.write(G+3244,4,cached);e={}
 if not flag&1:
  ret=48 if enabled else 0
  if enabled:e=dict(enumerate(state[40:88],OUT))
 elif not cached:ret=1;e=b.d.write(G+3244,4,val*3+(val>>1))
 else:ret=4;e=b.d.write(OUT,4,cached)
 check(GET,(R,OUT),(R,OUT),{},m,e,ret,1)
 for size in(4,48):
  e={};ret=0
  if size==4 and not cached:e=dict(enumerate(out[:4],G+3244));ret=1
  elif size!=4:
   ee=bytearray(state);ee[40:88]=out[:48]
   if state[77]:ee[77]=state[77]
   e=dict(enumerate(ee,R))
  check(SET,(R,OUT,size),(R,OUT,size),{},m,e,ret,1)
def link(m,head,nodes):
 seq=[head,*nodes]
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)])|b.d.write(p+4,4,seq[(i-1)%len(seq)]))
# At most one eligible unmatched node, or match before complete exhaustion;
# avoid nonqualified repeated underflow after count has already reached zero.
for count,remaining,rep in itertools.product(range(6),range(1,6),range(64)):
 nodes=NODES[:count];m={G+1971:remaining};first=rng.randrange(3);later=rng.randrange(3);m.update(b.d.write(G+1976,4,first)|b.d.write(G+1980,4,later));link(m,HEAD,nodes);eligible=rep%count if count else -1;value=rng.randrange(3)
 for i,p in enumerate(nodes):m[p+16]=0 if i==eligible else 1;m.update(b.d.write(p+20,4,value))
 e={};ret=0
 if eligible>=0:
  used=remaining;current=first
  while True:
   if value==current:
    p=nodes[eligible];next_=HEAD if eligible+1==count else nodes[eligible+1];prev=HEAD if eligible==0 else nodes[eligible-1];e.update(b.d.write(next_+4,4,prev)|b.d.write(prev,4,next_));ret=1;break
   used-=1;e[G+1971]=used
   if not used:break
   current=later;e.update(b.d.write(G+1976,4,later))
 check(CLEAN,(),(),{},m,e,ret,1 if ret else 0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if k!=hex(JOIN)},reused_direct_exact={hex(JOIN):direct.get(hex(JOIN))},scope='two complete scalar arithmetic roots, report header and sampled clock continuation, RAM get/set and finite pre-free queue cleanup; no external clock/timer/allocator or hardware')
(D/'report-queue-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
