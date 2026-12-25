"""Readiness list scan and software state preparation with real verified
IRQ model. Original stops before callback, no actual scheduler operation."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass219';ROOT=0x1e21ff2;LINK=70440;TASK=10632;GAME=29456;ADDR=irq.ADDR
stops=[]
def boundary(pc):
 if pc!=0x1e22080:return False
 stops.append(True);return True
b.boundary=boundary
src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1
src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and root==0x1e21ff2 and boundary(program.base+pc):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle)
exec(src,irq.__dict__);programs=irq.install()
roots={'native_readiness_prepare':ROOT};bind=roots|{'link_head':LINK,'task_head':TASK,'game':GAME,'readiness_descriptor':31540400,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};P=D/'readiness_prepare_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line))};blob,rr=relocate(E,E.one('native_readiness_prepare'),ROOT,lambda z:(bind[z.name],'actual RAM/verified IRQ binding'));programs[ROOT]=b.Program(blob,ROOT,0,allowed,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock if not c and a==ROOT else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified readiness dependency '+hex(a)))
rng=random.Random(2193);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for depth,ln,tn,state,rep in itertools.product((0,1,2),range(4),range(4),(0,1,255),range(16)):
 n+=1;nodes1=[0x601000+i*512 for i in range(ln)];nodes2=[0x602010+i*64 for i in range(tn)];m=b.d.write(ADDR,4,depth)|dict(enumerate(rng.randbytes(64),GAME+1184));m[GAME+1184]=state;blocked=False;flags=0
 for head,nodes in ((LINK,nodes1),(TASK,nodes2)):
  m.update(b.d.write(head,4,nodes[0]if nodes else head))
  for i,node in enumerate(nodes):
   m.update(b.d.write(node,4,nodes[i+1]if i+1<len(nodes)else head))
   if head==LINK:
    active=rng.randrange(2);flag=rng.choice((0,1,2,255));m.update(b.d.write(node+228,4,0x603000 if active else 0));m[node+43]=flag;blocked|=bool(active and not(flag&2))
   else:
    f=rng.choice((0,1,2,4,8,16,32,255,0x8000));m.update(b.d.write(node-10,2,f));flags|=f
 route=not blocked and not(flags&0xff18) and not state
 want={};icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;cur=icfg;dep=depth;trace=[]
 def disable():
  global cur,dep
  before=cur;cur&=~0x200;trace.append(('cli',before,cur,dep));dep+=1
 def enable():
  global cur,dep
  dep-=1
  if dep==0:before=cur;cur|=0x200;trace.append(('sti',before,cur,dep))
 disable();enable()
 if not blocked and not(flags&0xff18):
  disable()
  if route:
   p=GAME+1184;want={p:1,p+7:1,p+8:0,p+4:1}|b.d.write(p+10,2,1)|b.d.write(p+12,2,336)|b.d.write(p+28,4,31540400)
  else:enable()
 want|=b.d.write(ADDR,4,dep);delta={k:v for k,v in want.items()if v!=m[k]};stops.clear()
 try:o,ot,orr,of=b.run(ROOT,False,True,(),5,n,0,m);s=stops[:];c,ct,cr,cf=b.run(ROOT,True,True,(),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o[1]!=delta or c[1]!=delta or bool(s)!=route or c[0]!=(int(route),)or o[3:]!=(cur,tuple(trace))or c[3:]!=(cur,tuple(trace)):
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(blocked=blocked,flags=flags,state=state,route=route,stock_delta=o[1],candidate_delta=c[1],expected=delta,stock_route=s,candidate=c[0],stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(cur,trace)))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),direct_exact={},scope='finite initialized readiness list scan and scoped software preparation, exact IRQ depth and ordered synthetic trace, no scheduler callback or actual hardware; callback route intentionally leaves original IRQ scope active in diagnostic')
(D/'readiness-prepare-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
