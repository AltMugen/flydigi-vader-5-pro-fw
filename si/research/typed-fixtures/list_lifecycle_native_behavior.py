"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass243';ROOTS=dict(native_remove_a=0x1e0e5c8,native_remove_b=0x1e0e8b0,native_remove_c=0x1e0ebe6,native_append_a=0x1e0e274,native_append_b=0x1e0e632,native_append_c=0x1e0ebda,native_append_d=0x1e0ec14,native_set_record_flag=0x1e0eb86,native_set_task_pointer=0x1e0eb6e,native_finite_pool_walk=0x1e2ace6,native_offset_convert=0x1e2b5d4)
G=29456;L=10592;K=18748;ACT=0x600100;NODES=[0x601000+i*64 for i in range(8)]
programs={};stock={};meta={};direct={}
obj=D/'list_lifecycle_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in ROOTS.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'task_state':29456,'offset_bases':28160,'game':G,'list_state':L,'calibration_state':K,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
 if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified dependency '+hex(a)))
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
rng=random.Random(2321);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,locked=False,depth=0,ret=None):
 global n
 n+=1
 if locked:m.update(b.d.write(irq.ADDR,4,depth))
 want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,int(ret is not None),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after;trace=[('cli',icfg,after,depth)] if locked else []
 if locked and depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 if not locked:final=icfg
 if (ret is not None and (o[0]!= (ret,) or c[0]!=(ret,))) or o[1]!=want or c[1]!=want or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(root=hex(root),args=args,stock=o[1]==want,candidate=c[1]==want,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace),stock_diff={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)

def link(m,head,nodes):
 q=[head,*nodes]
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)])|b.d.write(p+4,4,q[(i-1)%len(q)]))
for sym,count,rep in itertools.product(tuple(ROOTS)[:7],range(1,7),range(32)):
 nodes=NODES[:count];m={};link(m,ACT,nodes);e=dict(m)
 if sym.startswith('native_remove'):
  node=rng.choice(nodes);link(e,ACT,[q for q in nodes if q!=node]);link(e,node,[]);args=(node,)
 else:
  node=NODES[7];link(e,ACT,nodes+[node]);args=(node,ACT)
 check(ROOTS[sym],args,m,e)
for v,clear,depth in itertools.product(range(256),(0,1,0xffffffff),range(3)):
 check(ROOTS['native_set_record_flag'],(ACT,clear),{ACT+1:v},{ACT+1:(v&~2)|(0 if clear else 2)},True,depth)
for rep,depth in itertools.product(range(128),range(3)):
 ptr=rng.getrandbits(32);check(ROOTS['native_set_task_pointer'],(ptr,),b.d.write(29456+416,4,rng.getrandbits(32)),b.d.write(29456+416,4,ptr),True,depth)
for a,c,depth in itertools.product(range(4),range(4),range(3)):
 m={}
 for h,nds in ((ACT+4,NODES[:a]),(ACT+12,NODES[4:4+c])):
  q=[h,*nds]
  for i,node in enumerate(q):m.update(b.d.write(node,4,q[(i+1)%len(q)]))
 check(ROOTS['native_finite_pool_walk'],(ACT,),m,{},True,depth)
for rep in range(512):
 x,y,z=(rng.getrandbits(32)for _ in range(3));check(ROOTS['native_offset_convert'],(x,),b.d.write(28160,4,y)|b.d.write(28164,4,z),{},ret=(x-z+y)&0xffffffff)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='Eleven bounded finite RAM list/record/offset roots; synthetic IRQ only.')
(D/'list-lifecycle-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
