"""Finite software list/report preparation, actual original and ordinary C.
All real cleanup/check/flush/allocation calls are excluded by exact boundary.
Previous qualified queued-byte and synthetic IRQ helpers execute in closure."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass222';REPORT=0x1e28b46;LIST=0x1e2905c;EMPTY=0x1e28e66;JOIN=0x1e0ec60;APPEND=0x1e0ec66;QUEUED=0x1e1f840;GAME=29456;GHEAD=GAME+3260;REC=0x600100;OWNER=0x600400;OUT=0x600800;REQ=0x600a00;ADDR=irq.ADDR
stops=[]
def boundary(root,pc):
 marker={(REPORT,0x1e28b6e):256,(REPORT,0x1e28bac):257,(REPORT,0x1e28c5c):258,(LIST,0x1e291ae):256}.get((root,pc))
 if marker is None:return False
 stops.append(marker);return True
b.boundary=boundary
src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs=irq.install()
roots={'native_app_report_prepare':REPORT,'native_app_list_prepare':LIST,'native_app_empty_mark':EMPTY,'native_list_join':JOIN,'native_list_append':APPEND,'native_link_queued_bytes':QUEUED};bind=roots|{'game':GAME,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};meta={};stock={}
for P in (D/'app_list_native.o',A/'typed-controller-pass218/ring20_extended_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual RAM or verified IRQ/queued-size provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified app list dependency '+hex(a)))
rng=random.Random(2220);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def link(m,head,nodes):
 seq=[head,*nodes]
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)])|b.d.write(p+4,4,seq[(i-1)%len(seq)]))
def get(m,a,n):return int.from_bytes(bytes(m.get(a+i,0)for i in range(n)),'little')
def put(m,a,n,x):m.update(b.d.write(a,n,x&((1<<(8*n))-1)))
def check(root,args,m,want,ret,depth,irq_calls):
 global n
 n+=1;icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;cur=icfg;trace=[]
 for _ in range(irq_calls):
  f=cur;cur&=~0x200;trace.append(('cli',f,cur,depth))
  if depth==0:f=cur;cur|=0x200;trace.append(('sti',f,cur,0))
 delta={k:v for k,v in want.items()if v!=m.get(k,0)};stops.clear()
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,1,m);s=stops[:];c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 route=[ret]if ret>=256 else []
 if o[1]!=delta or c[1]!=delta or c[0]!=(ret,)or s!=route or (not route and o[0]!=(ret,)) or o[3:]!=(cur,tuple(trace)) or c[3:]!=(cur,tuple(trace)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),expected_return=ret,stock_route=s,stock_return=o[0],candidate_return=c[0],stock_match=o[1]==delta,compiled_match=c[1]==delta,stock_diff={hex(k):v for k,v in o[1].items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o[1].get(k)!=v},irq=(o[3:],c[3:],(cur,trace))))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
# Actual report preparation: independently build finite lists and exact data
# changes. Readiness/flush callbacks remain explicit boundaries.
for master,ready,pending,state,retry,mode,depth,rep in itertools.product((0,1),(0,1),(0,1),(0,1,2,3),(0,7,8,255),(0,2),(0,1),range(2)):
 m=dict(enumerate(rng.randbytes(3300),GAME))|dict(enumerate(rng.randbytes(160),REC))|dict(enumerate(rng.randbytes(64),OUT))|b.d.write(ADDR,4,depth);m.update({GAME+1968:master,GAME+1971:pending,GAME+1972:retry,GAME+1973:state,GAME+3147:mode,REC+6:ready,REC+80:0});m.update(b.d.write(REC+116,4,OWNER));ident=rng.randrange(65536);m.update(b.d.write(REC+14,2,ident));count=rng.choice((0,1,11,12,255));m[GAME+1970]=count;nodes=[0x601000+i*64 for i in range(rep+1)];gnodes=[0x602000+i*64 for i in range(rep+1)];link(m,OWNER+232,nodes);link(m,REC+32,[]);link(m,GHEAD,gnodes);queue_sum=0;map_sum=0
 for q,group in ((0,nodes),(1,gnodes)):
  for i,node in enumerate(group):kind=2 if i==0 else rng.choice((2,3,255));id_=ident if i==0 else rng.choice((ident,(ident+1)&65535));length=rng.choice((0,2047,2048,4095,4096,65535));m[node+10]=kind;m.update(b.d.write(node+32,2,length)|b.d.write(node+34,2,id_));val=length if kind==2 and id_==ident else 0
  # first and second lists have one or two nodes
  total=sum(get(m,node+32,2)for node in group if m[node+10]==2 and get(m,node+34,2)==ident)
  if q==0:queue_sum=total
  else:map_sum=total
 e=dict(m);put(e,GAME+2032,4,0);put(e,GAME+1974,2,0);irq_calls=0
 if pending:ret=256
 elif not master:put(e,GAME+1972,2,0);ret=0
 else:
  if not ready:put(e,GAME+1972,2,0)
  ret=None
  if ready and e[GAME+1973]==0:
   irq_calls+=1
   if queue_sum>2047:e[GAME+1972]=0
   elif e[GAME+1972]<=7:ret=257
  if ret is None and e[GAME+1973]==2:
   irq_calls+=1
   if mode==2 and map_sum>=4096:put(e,GAME+1972,2,264)
   else:e[GAME+1972]=(e[GAME+1972]-1)&255;e[GAME+1973]=e[GAME+1973] if e[GAME+1972]else 0
  if ret is None and e[GAME+1973]==1:e[GAME+1970]=255;put(e,GAME+2036,4,0);ret=258
  if ret is None:
   put(e,OUT,4,get(e,GAME+2036,4));num=e[GAME+1970];ret=4 if num==0 else 8 if num>11 else 8+4*num
   if num:e[OUT+4]=1;e[OUT+5]=num
   if 0<num<=11:
    for i in range(num):put(e,OUT+8+4*i,4,get(e,GAME+1984+4*i,4))
 check(REPORT,(REC,OUT),m,e,ret,depth,irq_calls)
# Actual list preparation: model list topology through independent Python
# lists, then emit expected links; no real allocator or scheduler.
for count,nodes_n,cutoff,policy,mark,rep in itertools.product(range(5),range(5),(0,100,200),(0,1),(0,1,2),range(4)):
 depth=0;m=dict(enumerate(rng.randbytes(3300),GAME))|dict(enumerate(rng.randbytes(160),REC))|dict(enumerate(rng.randbytes(72),REQ))|b.d.write(ADDR,4,depth);nodes=[0x601000+i*64 for i in range(nodes_n)];old_owner=[0x602000]if rep&1 else [];link(m,GHEAD,nodes);link(m,OWNER+232,old_owner);m.update(b.d.write(REC+116,4,OWNER)|b.d.write(GAME+3276,4,REC));m[GAME+3163]=mark;m[REQ]=count;m[REQ+1]=policy;put(m,REQ+2,2,rep*10);put(m,REQ+4,4,cutoff);items=[(rng.choice((1,2,3,4)),rng.getrandbits(32))for _ in range(count)];
 for i,(ident,v)in enumerate(items):put(m,REQ+8+12*i+4,4,ident);put(m,REQ+8+12*i+8,4,v)
 for i,node in enumerate(nodes):m[node+16]=rng.randrange(8);put(m,node+20,4,rng.choice((1,2,3,4)));put(m,node+24,4,rng.choice((50,100,150,200,250)));put(m,node+8,2,rng.choice((0,8,20,40)));put(m,node+18,2,rng.randrange(40))
 e=dict(m);e[GAME+1970]=0;if_mark=mark==0 and not old_owner
 if if_mark:e[GAME+3163]=1
 remaining=list(items);working=list(nodes);moved=list(old_owner);backlog=[]
 for node in nodes:
  f=e[node+16];ident=get(e,node+20,4)
  if not(f&1):
   e[node+16]=f|1
   if not remaining:
    if policy:e[node+16]|=3
    else:e[node+16]&=~1;break
   elif ident==remaining[0][0]:put(e,GAME+2036,4,remaining.pop(0)[1]);e[node+16]&=~2
   else:
    found=next((i for i,(key,v)in enumerate(remaining)if key==ident),None)
    if found is None:e[node+16]|=3
    else:
     put(e,GAME+2036,4,remaining[found][1]);backlog.extend(key for key,v in remaining[:found]);remaining=remaining[found+1:]
  else:
   timestamp=get(e,node+24,4)
   if cutoff and timestamp<=cutoff:
    partial=get(e,REQ+2,2)
    if timestamp==cutoff and partial<get(e,node+8,2):put(e,node+18,2,partial)
    else:
     e[node+16]&=~2;working.remove(node);moved.append(node)
     if e[GAME+3163]==1:e[GAME+3163]=2
   elif remaining and ident==remaining[0][0]:e[node+16]&=~2;put(e,GAME+2036,4,remaining.pop(0)[1])
 e[REQ]=len(remaining);e[GAME+1970]=len(backlog)
 for i,v in enumerate(backlog):put(e,GAME+1984+4*i,4,v)
 link(e,GHEAD,working);link(e,OWNER+232,moved);check(LIST,(REC,REQ),m,e,256,depth,0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='two guarded software application list/report scopes, finite initialized linked nodes, previous queued-byte and IRQ closures, no physical operations or allocation/callback')
(D/'app-list-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
