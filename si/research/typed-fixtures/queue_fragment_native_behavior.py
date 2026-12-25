"""Offline batch for typed native lbuf allocator/list functions.
Actual stock/compiled instructions and independent RAM reference model.
No device, trap execution, diagnostic callbacks or physical timing."""
import pathlib,json,subprocess,re,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent
import irq_arch_idle as irq
from irq_arch_idle import b
from pi32 import Elf,relocate,digest
NOTIFY=0x1e23830;TRAN=0x1e1f1a2;CON=0x1e1f1f6;DOWN=0x1e1f4d4;FIRST=0x1e1f25c;NEXT=0x1e1f288
stop=[];entry={}
def boundary(root,pc,R,M):
 if pc==root and root in(DOWN,FIRST,NEXT):
  for k,v in entry.items():R[k]=v
 if root in(FIRST,NEXT) and pc==0x1e1f2fa:stop.append(2);return True
 if root in(FIRST,NEXT) and pc==0x1e1f32c:stop.append(int(bool(b.read(M,R[4]+28,4))));return True
 if root==NOTIFY and pc==0x1e2385a:stop.append((1,R[0]));return True
 if root==TRAN and pc==0x1e1f1e0:stop.append((1,R[0],R[1],R[2]));return True
 if root==CON and pc==0x1e1f232:stop.append(R[5]);return True
 if root==DOWN and pc==0x1e1f50c:stop.append(R[4]);return True
 return False
b.boundary=boundary
src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)"
assert src.count(needle)==1
patch="        if not compiled and boundary(root,program.base+pc,R,M):return\n        if pc not in program.allowed:raise Refusal"
src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal',"+repr(patch)+")\n"+needle)
exec(src,irq.__dict__)
programs=irq.install();path=A/'typed-rtos-pool/pool.o';obj=Elf(str(path),path.read_bytes())
anchors={'local_irq_disable':0xd5e,'local_irq_enable':0xd70,'list_unlink_pair':0x1e2ac12,'list_insert_before':0x1e2ad4a,'pool_init':0x1e2afd6,'pool_max':0x1e2af84,'pool_count':0x1e2ae5c,'pool_alloc':0x1e2ac18,'block_size':0x1e2ae58,'padding':0x1e3fa00,'header':0x1e3fa80,'parent':0x1e3fb00,'block_guard':0x1e3fb80,'pool_guard':0x1e3fc00,'pool_free':0x1e2ad56,'pool_shrink':0x1e2aeb6,'pool_push':0x1e2b038,'lbuf_diagnostic':0x1e2ad08}
allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
meta={}
for name,addr in anchors.items():
 if not name in allowed:continue
 blob,rr=relocate(obj,obj.one(name),addr,lambda z:(anchors[z.name],'typed source symbol / native decoded dependency'))
 programs[addr]=b.Program(blob,addr,0,allowed[name],{})
 if addr in b.a.inst:
  n=sum(s for p,s,t in b.a.inst[addr]);meta[name]=dict(root=hex(addr),stock_extent=n,generated_bytes=len(blob),direct_exact=len(blob)==n and blob==b.a.read(addr,n),compiled_sha256=digest(blob),relocations=rr)
# Actual pair syntax independently tested in differential_lbuf_runtime.py:
# register list is high,low and '+' without explicit increment is no writeback.
old_regop=b.regop
active_mem=None;active_ret=None
def regop(text,R):
 if text=='r0 = rets':
  assert active_ret is not None
  return {0:active_ret},{}
 m=re.fullmatch(r'\{r(\d+), r(\d+)\} = \[r(\d+)\+\]',text)
 if m:
  hi,lo,a=map(int,m.groups());assert hi>lo
  return {lo:b.read(active_mem,R[a],4),hi:b.read(active_mem,R[a]+4,4)},{}
 m=re.fullmatch(r'\[r(\d+)\+\] = \{r(\d+), r(\d+)\}',text)
 if m:
  a,hi,lo=map(int,m.groups());assert hi>lo
  return {},b.d.write(R[a],8,(R[hi]<<32)|R[lo])
 return old_regop(text,R)
b.regop=regop
old_execute=b.execute
def execute(root,compiled,closure,R,M,*args,**kwargs):
 global active_mem,active_ret
 prev=active_mem;pr=active_ret;active_mem=M;active_ret=0x100000+(kwargs.get('depth',args[3]if len(args)>3 else 0)+1)*4
 try:return old_execute(root,compiled,closure,R,M,*args,**kwargs)
 finally:active_mem=prev;active_ret=pr
b.execute=execute
orig=b.bodies
def provider(a,c):
 if a not in programs:raise b.Refusal('unqualified dependency '+hex(a))
 return programs[a]if c else orig(a,False)
b.bodies=provider
# Independent reference state over initialized RAM, same only permitted
# addresses. No fixture calls; actual lock/IRQ routines execute in both.
def R(m,a,n=4):return sum(m.get(a+i,0)<<(8*i)for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(a,n,v))
def insert(m,node,nxt):
 prev=R(m,nxt+4);W(m,nxt+4,node);W(m,node,nxt);W(m,node+4,prev);W(m,prev,node)
def unlink(m,nxt,prev):W(m,nxt+4,prev);W(m,prev,nxt)
def pad(n,a):return (-n)%a
def init(m,base,size):
 p=base+pad(base,4);node=p+44;W(m,node+8,base+size-node);W(m,p+24,4,1);W(m,p+26,0,2);W(m,p+32,0);W(m,p,0x87654321);W(m,p+40,0x98765432);W(m,p+28,size);W(m,p+20,0)
 for h in (p+4,p+12):W(m,h,h);W(m,h+4,h)
 insert(m,node,p+12);return p
def free_nodes(m,p):
 h=p+12;n=R(m,h);seen=[]
 while n!=h:
  assert n not in seen and len(seen)<32 and p<n<=p+R(m,p+28);seen.append(n);n=R(m,n)
 return seen
def header(m,h,p,n):
 W(m,h+12,n,2);W(m,h+14,h-p,2);W(m,h+17,0,1);W(m,h+16,1,1);W(m,h,0x12345678);W(m,h+20,0x23456789);W(m,h+4,h+4);W(m,h+8,h+4)
def allocate(m,p,req):
 a=R(m,p+24,1);over=R(m,p+26,2)+28;align=pad(over,a);size=req+over+align;size+=pad(size,a)
 eligible=[n for n in free_nodes(m,p)if R(m,n+8)>=size];picked=next((n for n in eligible if n>R(m,p+32)),None)
 if picked is None:
  if not eligible:return 0
  picked=min(eligible,key=lambda n:R(m,n+8))
 W(m,p+32,picked);actual=R(m,picked+8)
 if actual>size+12:
  node=picked+size;nxt,prev=R(m,picked),R(m,picked+4);W(m,node+8,actual-size);W(m,nxt+4,node);W(m,node,nxt);W(m,node+4,prev);W(m,prev,node);actual=size
 else:unlink(m,R(m,picked),R(m,picked+4))
 h=picked+align;header(m,h,p,actual);return h+28
def free(m,payload):
 if not payload:return
 h=payload-28;p=h-R(m,h+14,2);n=R(m,h+12,2);align=pad(28+R(m,p+26,2),R(m,p+24,1));r=(R(m,h+16,1)-1)&255;W(m,h+16,r,1)
 if r:return
 node=h-align;W(m,h,0x01234567);unlink(m,R(m,h+4),R(m,h+8));W(m,node+8,n)
 nxt=next((x for x in free_nodes(m,p)if x>node),p+12);insert(m,node,nxt);prev,nxt=R(m,node+4),R(m,node)
 if prev+R(m,prev+8)==node:W(m,prev+8,R(m,prev+8)+R(m,node+8));unlink(m,nxt,prev);node=prev
 if node+R(m,node+8)==nxt:W(m,node+8,R(m,node+8)+R(m,nxt+8));unlink(m,R(m,nxt),R(m,nxt+4))
def shrink(m,payload,req):
 h=payload-28;p=h-R(m,h+14,2);a=R(m,p+24,1);req+=pad(req,a);old=R(m,h+12,2);assert req<=old
 over=28+R(m,p+26,2);align=pad(over,a)
 if old-req>=12 and old-req>=2*(over+align):
  length=over+align+req;W(m,h+12,length,2);nh=payload+R(m,p+26,2)+req+align;header(m,nh,p,old-length);free(m,nh+28);return True
 return False
def push(m,payload):
 h=payload-28;p=h-R(m,h+14,2);W(m,h+16,1,1);W(m,h+17,1,1)
 if R(m,h+4)==h+4:insert(m,h+4,p+4)
def maxfn(m,p):
 a=R(m,p+24,1);over=28+R(m,p+26,2);over+=pad(over,a);big=max([R(m,n+8)for n in free_nodes(m,p)]+[0]);return (max(0,big-over))&-a
def count(m,p,req):
 a=R(m,p+24,1);n=28+R(m,p+26,2);n+=pad(n,a)+req;n+=pad(n,a);return sum(R(m,x+8)//n for x in free_nodes(m,p))
D=A/'typed-controller-pass239';GUARD=0x1e2ad0c;ALLOC=0x1e1de40;FREE=0x1e1de0a;ROOTS=dict(native_block_guard_scope=GUARD,native_quota_allocate=ALLOC,native_quota_free=FREE)
path=D/'quota_pool_native.o';obj=Elf(str(path),path.read_bytes());allowed={};active=None;newstock={};newmeta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in ROOTS.items():
 blob,rr=relocate(obj,obj.one(name),addr,lambda z:((ROOTS|anchors|{'pool_base':46428,'quota_table':70852,'memset':0x1127b4})[z.name],'actual source, RAM or ROM'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});inst=b.a.inst[0x1e1f41a if addr==DOWN else 0x1e1f1f6 if addr in(FIRST,NEXT)else addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);newstock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});newmeta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
prior=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else newstock[a]if not c and a in newstock else prior(a,c)
D=A/'typed-controller-pass240';CLEAN=0x1e1f734;REM=0x1e1f7b6;JOIN=0x1e0ebfa
ROOTS.update(native_queue_cleanup=CLEAN,native_queue_remove=REM,native_list_join_alt=JOIN,native_queue_free_notify_scope=NOTIFY,native_queue_transmit_scope=TRAN,native_queue_consume_scope=CON,native_queue_teardown_scope=DOWN,native_queue_fragment_first=FIRST,native_queue_fragment_next=NEXT)
for path in (D/'queue_cleanup_native.o',A/'typed-controller-pass231/report_queue_group_native.o'):
 obj=Elf(str(path),path.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in ROOTS.items():
  if name not in allowed:continue
  blob,rr=relocate(obj,obj.one(name),addr,lambda z:((ROOTS|anchors|{'cleanup_records':70548,'dispatch_records':70440,'memcpy':0x1127a8})[z.name],'actual source, RAM or ROM'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});inst=b.a.inst[0x1e1f41a if addr==DOWN else 0x1e1f1f6 if addr in(FIRST,NEXT)else addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);newstock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});newmeta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
rng=random.Random(2401);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;P=46428;Q=70852;G=70548;ACT=0x600100;OWN=[0x601000,0x601400];LIST=[0x602000,0x602400]
def quota_free_model(m,p):
 kind=R(m,p+15,1);q=Q+kind*4+2;used=R(m,q,2);sub=(used-R(m,p-16,2))&65535;W(m,q,sub if 0<sub<32768 else 0,2);free(m,p)
def check(root,args,origargs,m,e,events,depth,ret=None,route=None,extra={},regs={}):
 global n
 n+=1;W(m,72036,depth);delta={k:v for k,v in e.items()if v!=m.get(k,0)};cd=delta|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)};stop.clear();entry.clear();entry.update(regs)
 try:o,ot,orr,of=b.run(root,False,True,origargs,5,n,0,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 flags=(0x81203400 ^ (n*2654435761))&0xffffffff;icfg=flags;d=depth;trace=[]
 for ev in events:
  if ev=='enter':after=icfg&~0x200;trace.append(('cli',icfg,after,d));icfg=after;d+=1
  else:
   d-=1
   if d==0:after=icfg|0x200;trace.append(('sti',icfg,after,0));icfg=after
 if d!=depth:W(delta,72036,d);delta={k:v for k,v in delta.items()if v!=m.get(k,0)};W(cd,72036,d);cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 if o[1]!=delta or c[1]!=cd or o[3:]!=(icfg,tuple(trace))or c[3:]!=o[3:]or stop!=([]if route is None else [route])or(ret is not None and c[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o[1]==delta,candidate=c[1]==cd,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(icfg,trace),stock_route=stop[:],route=route,candidate_ret=c[0],ret=ret,wrong={hex(k):v for k,v in o[1].items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def make_pool(count):
 m=dict(enumerate(rng.randbytes(1024),P));init(m,P,1024);nodes=[]
 for i in range(count):
  p=allocate(m,P,48);assert p;W(m,p+15,i%3,1);W(m,p-12,rng.choice((1,1,2)),1);nodes.append(p)
 for i in range(3):W(m,Q+4*i+2,rng.choice((0,100,300,65535)),2)
 return m,nodes
def link(m,head,nodes):
 q=[head,*nodes]
 for i,p in enumerate(q):W(m,p,q[(i+1)%len(q)]);W(m,p+4,q[(i-1)%len(q)])
DIS=70440
for root,has_prior,old,added,limit,depth,rep in itertools.product((FIRST,NEXT),(0,1),(0,1,7,16),(0,1,7,16),(0,7,14),range(3),range(8)):
 m=dict(enumerate(rng.randbytes(1024),P));init(m,P,1024);existing=allocate(m,P,96)if has_prior else 0;fragment=allocate(m,P,96);assert fragment;link(m,DIS,[])
 W(m,ACT+28,existing);W(m,ACT+88,rng.randrange(256),1);W(m,ACT+89,rng.randrange(256),1)
 for p,length in ((existing,old),(fragment,added)):
  if not p:continue
  W(m,p+8,length,2);W(m,p+10,rng.randrange(4),1);W(m,p+15,rng.randrange(3),1);W(m,p+32,limit,2);W(m,p-12,1,1)
 for i in range(3):W(m,Q+4*i+2,rng.choice((0,100,300,65535)),2)
 e=dict(m);events=[];ret=0;p=None
 def free_it(v):
  quota_free_model(e,v);events.extend(('enter','exit','enter','exit'))
 if root==FIRST:
  if existing:free_it(existing);W(e,ACT+28,0)
  if added<limit+4:W(e,ACT+28,fragment);ret=1
  else:p=fragment
 elif not existing:free_it(fragment)
 elif old+added>limit+4:free_it(existing);W(e,ACT+28,0);free_it(fragment)
 else:
  for i in range(added):W(e,existing+32+old+i,R(m,fragment+32+i,1),1)
  W(e,existing+8,old+added,2);free_it(fragment)
  if old+added<limit+4:ret=1
  else:p=existing
 if p:
  length=R(e,p+8,2);W(e,ACT+28,0);W(e,p+28,R(m,ACT+88,1),1);W(e,p+29,(16 if R(m,p+10,1)==1 else 32)|R(m,ACT+89,1),1);W(e,p+30,length,2);ret=2
 regs={4:ACT,5:fragment,6:existing,7:ACT+88,10:0,0:2}
 check(root,(ACT,fragment),(),m,e,events,depth,ret,ret,regs=regs)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=newmeta,direct_exact={},scope='Two preallocated finite fragment-assembly RAM scopes, actual free/guard and notification empty-list C closure, stop before dispatch lock. No transport.')
(D/'queue-fragment-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
