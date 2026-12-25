"""Offline batch for typed native lbuf allocator/list functions.
Actual stock/compiled instructions and independent RAM reference model.
No device, trap execution, diagnostic callbacks or physical timing."""
import pathlib,json,subprocess,re,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent
from irq_arch_idle import install,b
from pi32 import Elf,relocate,digest
programs=install();path=A/'typed-rtos-pool/pool.o';obj=Elf(str(path),path.read_bytes())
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
 blob,rr=relocate(obj,obj.one(name),addr,lambda z:((ROOTS|anchors|{'pool_base':46428,'quota_table':70852,'memset':0x1127b4})[z.name],'actual source, RAM or ROM'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);newstock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});newmeta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
prior=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else newstock[a]if not c and a in newstock else prior(a,c)
rng=random.Random(2391);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0;P=46428;Q=70852
def check(root,args,m,e,ret=None,depth=0,locked=False):
 global n
 n+=1;W(m,72036,depth);delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,int(ret is not None),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 flags=(0x81203400 ^ (n*2654435761))&0xffffffff;after=flags&~0x200;final=after;trace=[('cli',flags,after,depth)]if locked else []
 if locked and depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 if not locked:final=flags
 if o[1]!=delta or c[1]!=delta or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]or(ret is not None and (o[0]!=(ret,)or c[0]!=(ret,))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,ret=ret,stock_ret=o[0],candidate_ret=c[0],stock=o[1]==delta,candidate=c[1]==delta,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace),wrong={hex(k):v for k,v in o[1].items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for size,kind,quota,used,req,depth in itertools.product((128,256,512),(0,1,3),(0,1,5,100),(0,125,512,65535),(0,16,128),range(3)):
 m=dict(enumerate(rng.randbytes(size),P));init(m,P,size);p=Q+kind*4;W(m,p,quota,1);W(m,p+2,used,2);signed=used if used<32768 else used-65536;allowed=bool(not quota or signed<quota*12288//100);e=dict(m);ret=allocate(e,P,req+32)if allowed else 0
 if ret:
  e.update(dict(enumerate(bytes(32),ret)));W(e,ret+15,kind,1);W(e,p+2,(used+R(e,ret-16,2))&65535,2)
 check(ALLOC,(kind,req),m,e,ret,depth,allowed)
for kind,used,refs_,depth,rep in itertools.product((0,1,3),(0,1,64,128,65535),(1,2),range(3),range(16)):
 m=dict(enumerate(rng.randbytes(256),P));init(m,P,256);p=allocate(m,P,32);W(m,p+15,kind,1);W(m,p-12,refs_,1);q=Q+kind*4;W(m,q+2,used,2);e=dict(m);sub=(used-R(m,p-16,2))&65535;W(e,q+2,sub if 0<sub<32768 else 0,2);free(e,p);check(FREE,(p,),m,e,None,depth,True)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=newmeta,direct_exact={},scope='Two bounded quota wrappers and valid RAM guard, actual prior finite pool and IRQ C source closure, no physical allocation, trap or diagnostic callback.')
(D/'quota-pool-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
