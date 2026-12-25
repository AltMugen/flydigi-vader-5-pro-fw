"""Finite initialized RAM lookup, link record state and resource budget.
Two diagnostic boundaries stop before real callback/failure; IRQ synthetic only."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass220';FIND=0x1e1dde6;PEND=0x1e1ce4e;STATE=0x1e1e8ee;PHASE=0x1e27aa2;CAP=0x1e2ae5c;BUDGET=0x1e1f6d0;RESET=0x1e04dbe;TABLE=70548;BUD=70852;POOL=46428;GAME=29456;ADDR=irq.ADDR;P1=0x600100;P2=0x600200;P3=0x600300;TARGET=0x600400;DATA=0x600500
stops=[]
def boundary(root,pc):
 if (root,pc) not in ((STATE,0x1e1e930),(RESET,0x1e04de4)):return False
 stops.append(root);return True
b.boundary=boundary
src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs=irq.install()
roots={'native_link_find':FIND,'native_link_has_pending':PEND,'native_link_state_update':STATE,'native_link_phase':PHASE,'native_lbuf_capacity':CAP,'native_link_budget':BUDGET,'native_readiness_reset_prepare':RESET};bind=roots|{'link_table':TABLE,'budget_config':BUD,'lbuf_state':POOL,'game':GAME,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};P=D/'link_record_budget_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual RAM or verified IRQ provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified link budget dependency '+hex(a)))
rng=random.Random(2202);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,want,ret,depth=None,active=False,scope=False):
 global n
 n+=1;icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;final=icfg;trace=();want=dict(want);m=dict(m)
 if depth is not None:
  m|=b.d.write(ADDR,4,depth);after=icfg&~0x200;final=after|0x200 if depth==0 and not active else after;trace=(('cli',icfg,after,depth),)+((('sti',after,final,0),)if depth==0 and not active else ());
  if active:want|=b.d.write(ADDR,4,depth+1)
 delta={k:v for k,v in want.items()if v!=m.get(k,0)};stops.clear()
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,0 if root in (STATE,RESET)else len(ret),m);s=stops[:];c,ct,cr,cf=b.run(root,True,True,args,5,n,len(ret),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o[1]!=delta or c[1]!=delta or c[0]!=ret or (root not in (STATE,RESET) and o[0]!=ret)or bool(s)!=scope or o[3:]!=(final,trace)or c[3:]!=(final,trace):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),args=args,stock=o[:2],candidate=c[:2],expected=(ret,delta),irq=(o[3:],c[3:],(final,trace)),stop=s))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for selected,pending,mode,data_present,rep in itertools.product((0,1,2),(0,1),(0,2,255),(0,1),range(32)):
 m=dict(enumerate(rng.randbytes(288),TABLE))|dict(enumerate(rng.randbytes(32),TARGET))|dict(enumerate(rng.randbytes(32),DATA));m|=b.d.write(TABLE+116,4,P1)|b.d.write(TABLE+260,4,P2)|b.d.write(TABLE+124,4,1 if pending else 0)|b.d.write(TABLE+268,4,0);peer=(P1,P2,P3)[selected];p=TABLE+144*selected if selected<2 else 0
 if p:m[p+75]=mode;m.update(b.d.write(p+120,4,DATA if data_present else 0)|b.d.write(p+132,4,TARGET))
 period=rng.randrange(1,65536);a=rng.randrange(65536);t=rng.randrange(65536);bit=rng.choice((0,2,255));m[DATA+4]=bit;m|=b.d.write(DATA+6,2,a)|b.d.write(DATA+8,2,period)|b.d.write(DATA+10,2,t);value=rng.getrandbits(32);want=((period-(value^(0x4000000 if bit&2 else 0))%period+a+2*t)%period)if p and not pending and mode==2 and data_present else 0
 check(PHASE,(peer,value),m,{},(want,))
 enabled=rep&1;delta={}
 if p:
  flags=int.from_bytes(bytes(m[p+80+i]for i in range(4)),'little')&~32
  if enabled:delta={TARGET+11:3,p+43:1,TARGET+15:1}|b.d.write(p+80,4,flags)
  else:state=int(m[p+42]==0);delta={p:state,p+42:state,TARGET+11:2,TARGET+15:1}|b.d.write(p+80,4,flags|8192)
 check(STATE,(peer,enabled),m,delta,(int(bool(p)),),scope=not p)
for align,percent,depth,rep in itertools.product((1,2,4,8,16),(0,1,20,100,255),(0,1,2),range(24)):
 overhead=rng.randrange(0,128);payload=rng.randrange(1,512);offset=rng.randrange(-300,301);n_nodes=rep%5;nodes=[0x601000+i*32 for i in range(n_nodes)];head=POOL+12;m={POOL+24:align,BUD:percent}|b.d.write(POOL+26,2,overhead)|b.d.write(BUD+2,2,offset&65535)|b.d.write(head,4,nodes[0]if nodes else head);sizes=[]
 for i,node in enumerate(nodes):size=rng.randrange(0,8000);sizes.append(size);m|=b.d.write(node,4,nodes[i+1]if i+1<len(nodes)else head)|b.d.write(node+8,4,size)
 unit=((payload+32+((overhead+28+align-1)//align)*align+align-1)//align)*align;limit=12288*percent//100-offset;count=sum(x//unit for x in sizes);ret=count*payload;use_helper=not percent or limit>(payload+32)+(payload+32)//2
 if not use_helper:ret=0
 elif percent and ret>=limit:ret=(limit//(payload+32))*(payload+32)
 check(BUDGET,(0,payload),m,{},(ret,),depth if use_helper else None)
for flag,depth,rep in itertools.product((0,1,2,3,255),(0,1,2),range(64)):
 m={GAME+1184:flag}|b.d.write(GAME+416,4,rng.getrandbits(32));active=bool(flag&1);want={GAME+1184:0}|b.d.write(GAME+416,4,0)if active else {};check(RESET,(),m,want,(int(active),),depth,active,active)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='bounded link record lookup/state, phase arithmetic, finite RAM allocator budget and reset preparation, original failure/callback boundaries excluded, actual synthetic IRQ model; no physical operation or settings changed')
(D/'link-record-budget-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
