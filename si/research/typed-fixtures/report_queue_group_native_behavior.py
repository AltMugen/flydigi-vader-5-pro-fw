"""Finite report ack/queue transformations and actual source list providers.
All real frees, callbacks and transport excluded at actual boundary."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass231';PRE=0x1e28d50;TAIL=0x1e28d9c;MOVE=0x1e29242;REM=0x1e1f7b6;ALT=0x1e0ebfa;JOIN=0x1e0ec60;APP=0x1e0ec66;EMPTY=0x1e28e66;G=29456;HEAD=G+3260;ACT=0x600100;OWN=0x601000;OUT=0x602000;REQ=0x603000;NODES=[0x604000+64*i for i in range(8)]
roots={'native_report_ack_prefix':PRE,'native_report_ack_tail':TAIL,'native_report_ack_move':MOVE,'native_report_remove_scope':REM,'native_list_join_alt':ALT,'native_list_join':JOIN,'native_list_append':APP,'native_app_empty_mark':EMPTY};programs={};stock={};meta={};direct={}
for obj in (D/'report_queue_group_native.o',A/'typed-controller-pass222/app_list_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((roots|{'game':G,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[PRE if addr==TAIL else addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob));
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
stop=[]
def boundary(root,pc,R):
 marker={(PRE,0x1e28d86):1,(TAIL,0x1e28de2):256,(MOVE,0x1e292c4):1,(REM,0x1e1f7e8):1,(REM,0x1e1f80c):1,(REM,0x1e1f830):2}.get((root,pc))
 if root==TAIL and pc==0x1e28e60:marker=R[0]
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc,R):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified queue dependency '+hex(a)))
def original(root,m,args,regs,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
 for k,v in regs.items():Rg[k]=v
 b.execute(root,False,True,Rg,M,[5000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2311);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,route,ret=1):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};exp=[route]if root==TAIL or root in(PRE,MOVE)and route else []
 try:r,o,s,of=original(root,m,origargs,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=want or c[1]!=want or s!=exp or (ret and c[0]!=(route,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==want,candidate=c[1]==want,stock_route=s,route=route,candidate_ret=c[0],stock_ret=r,stock_diff={hex(k):v for k,v in o.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def link(m,head,nodes):
 seq=[head,*nodes]
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)])|b.d.write(p+4,4,seq[(i-1)%len(seq)]))
for dest,rep in itertools.product((0,OUT),range(256)):
 out=rng.randbytes(80);w0=rng.getrandbits(32);w1=rng.getrandbits(32);h=rng.randrange(65536);m=dict(enumerate(out,OUT))|b.d.write(G+2032,4,w0)|b.d.write(G+2036,4,w1)|b.d.write(G+1974,2,h)|b.d.write(REQ,4,rng.getrandbits(32))|b.d.write(ACT+116,4,OWN);e={}if not dest else b.d.write(G+2036,4,0)|{OUT:0}|b.d.write(OUT+4,4,w0)|b.d.write(OUT+2,2,h);check(PRE,(ACT,REQ,1,dest),(ACT,REQ,1,dest),{},m,e,int(bool(dest)))
for count,mode,limit,cutoff,rep in itertools.product(range(6),(0,4,5,255),(0,1,255),(0,100,200),range(16)):
 nodes=NODES[:count];m=dict(enumerate(rng.randbytes(96),OUT))|{OUT:0,REQ+5:limit}|b.d.write(REQ+8,4,100)|b.d.write(G+3276,4,ACT)|b.d.write(ACT+14,2,123);link(m,HEAD,nodes);values=[]
 for p in nodes:
  flag=rng.randrange(8);t=rng.choice((0,50,100,101,200,201));id_=rng.choice((100,200));ident=rng.choice((123,124));length=rng.randrange(65536);values.append((flag,t,id_,ident,length));m.update({p+16:flag}|b.d.write(p+24,4,t)|b.d.write(p+20,4,id_)|b.d.write(p+34,2,ident)|b.d.write(p+8,2,length))
 e={};target=None
 if mode>=5:
  for i,(flag,t,id_,ident,length)in enumerate(values):
   if limit==255:
    if ident==123:target=i;break
   elif not flag&1:break
   elif id_==100:target=i;break
 if target is not None:
  next_=HEAD if target==count-1 else nodes[target+1];prev=HEAD if target==0 else nodes[target-1];e.update(b.d.write(next_+4,4,prev)|b.d.write(prev,4,next_));ret=256
 else:
  j=0
  for i,(flag,t,id_,ident,length)in enumerate(values):
   if cutoff and t<=cutoff:continue
   p=nodes[i];e[p+16]=flag|1;dst=OUT+8+12*j;e.update(b.d.write(dst,2,length)|b.d.write(dst+4,4,id_)|b.d.write(dst+8,4,t));j+=1
  e[OUT]=j;ret=8+12*j
 check(TAIL,(REQ,mode,OUT,cutoff),(),{5:mode,6:G,7:cutoff,8:REQ,11:OUT},m,e,ret)
for count,other,cutoff,mark,rep in itertools.product(range(6),range(3),(0,100),(0,1,2),range(16)):
 nodes=NODES[:count];owner=NODES[6:6+other];q=OWN+232;active=ACT if rep else 0;m=b.d.write(G+3276,4,active)|b.d.write(ACT+116,4,OWN)|b.d.write(REQ+20,4,cutoff)|{G+3163:mark,G+1970:rng.randrange(256)};link(m,HEAD,nodes);link(m,q,owner);values=[]
 for p in nodes:
  flag=rng.randrange(8);total=rng.randrange(16);offset=rng.randrange(16);t=rng.choice((0,100,101));values.append((flag,total,offset,t));m.update({p+16:flag}|b.d.write(p+8,2,total)|b.d.write(p+18,2,offset)|b.d.write(p+24,4,t))
 e=dict(m);ret=0
 if active:
  ret=1;newmark=mark or int(not owner);e[G+1970]=0;j=0
  for flag,total,offset,t in values:
   if not flag&1 or flag&2 and(not flag&4 or offset<total)or cutoff and t>cutoff:break
   j+=1
  if j and newmark==1:newmark=2
  e[G+3163]=newmark;link(e,HEAD,nodes[j:]);link(e,q,owner+nodes[:j])
 check(MOVE,(REQ,),(REQ,),{},m,e,ret)
for count1,count2,depth,rep in itertools.product(range(5),range(4),(0,1,2),range(24)):
 n+=1;nodes=NODES[:count1];others=NODES[5:5+count2];head=OWN+232;second=ACT+32;m=b.d.write(ACT+116,4,OWN)|b.d.write(ACT+14,2,123)|b.d.write(irq.ADDR,4,depth);link(m,head,nodes);link(m,second,others);match=None;ret=0
 for p in nodes:
  kind=rng.randrange(4);ident=rng.choice((123,124));m[p+10]=kind;m.update(b.d.write(p+34,2,ident));
  if match is None and kind==2 and ident==123:match=p;ret=1
 for p in others:
  f=rng.randrange(3);m[p+14]=f
  if match is None and f==1:match=p;ret=2
 e={};icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after;trace=[('cli',icfg,after,depth)]
 if match:
  def get(a):return sum(m[a+i]<<(8*i)for i in range(4))
  e.update(b.d.write(get(match)+4,4,get(match+4))|b.d.write(get(match+4),4,get(match))|b.d.write(irq.ADDR,4,depth+1))
 elif depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 want={k:v for k,v in e.items()if v!=m.get(k,0)};stop.clear()
 try:o,ot,orr,of=b.run(REM,False,True,(ACT,),5,n,0,m);s=stop[:];c,ct,cr,cf=b.run(REM,True,True,(ACT,),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(REM),str(ex))]+=1;continue
 if o[1]!=want or c[1]!=want or s!=([ret]if ret else [])or c[0]!=(ret,)or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]:
  counts[(hex(REM),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(REM),stock=o[1]==want,candidate=c[1]==want,route=ret,stock_route=s,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace)))
  continue
 counts[(hex(REM),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
# Independently exercise entire distinct alternate list-join body, no alias count.
for rep in range(256):
 m=b.d.write(ACT+4,4,rng.getrandbits(32))|b.d.write(OWN,4,rng.getrandbits(32));check(ALT,(ACT,OWN),(ACT,OWN),{},m,b.d.write(ACT+4,4,OWN)|b.d.write(OWN,4,ACT),0,0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if k==hex(ALT)},reused_direct_exact={k:v for k,v in direct.items()if k!=hex(ALT)},scope='finite preallocated report ack/queue groups and alternate complete list join; actual callbacks and frees excluded; synthetic IRQ state only')
(D/'report-queue-group-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
