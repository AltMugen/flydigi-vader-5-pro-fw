"""Finite RAM event selection, null-callback timer scan, identifier and report cache.
No external callbacks, allocator, real IRQ or hardware actions."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass228';EV=0x1e2a33a;T=0x1e2a780;ID=0x1e2a538;CACHE=0x1e287e4;G=10592;ER=28140;GAME=29456;COUNT=29448;EXTRA=29452;R=0x600100;BUF=0x601000;NODES=[0x602000+i*64 for i in range(8)];STR=[0x603000+i*32 for i in range(8)];FILTER=0x604000
roots={'native_event_choose':EV,'native_timer_scan_null':T,'native_event_unique16':ID,'native_report_cache_tail':CACHE};parents={EV:0x1e2a274,T:T,ID:ID,CACHE:0x1e28774};programs={};stock={};meta={};direct={};obj=D/'event_scheduler_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'event_globals':G,'event_record':ER,'game':GAME,'report_count':COUNT,'report_extra':EXTRA,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70,'strcmp':0x1127b8}[z.name],'actual ROM/RAM or verified IRQ source'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents[addr]];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob));
 if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
stop=[]
def boundary(root,pc,R):
 marker={(EV,0x1e2a3a4):1,(EV,0x1e2a420):0}.get((root,pc))
 if root==CACHE and pc in(0x1e287ec,0x1e28834,0x1e2885a,0x1e2887a):marker=R[0]
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;src=inspect.getsource(irq.install);needle="    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)";assert src.count(needle)==1;src=src.replace(needle,"    source=source.replace('        if pc not in program.allowed:raise Refusal','        if not compiled and boundary(root,program.base+pc,R):return\\n        if pc not in program.allowed:raise Refusal')\n"+needle);exec(src,irq.__dict__);programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified event dependency '+hex(a)))
oldrom=b.rom_helper
def rom_eq(t,R,M,budget):
 if t!=0x1127b8:return oldrom(t,R,M,budget)
 x,y=R[0],R[1]
 for i in range(16):
  a,c=b.read(M,x+i,1),b.read(M,y+i,1)
  if a!=c or not a:break
 else:raise b.Refusal('nonterminated synthetic strcmp')
 R[0]=0 if a==c else 1;R.invalid.update((1,2,3));return True
b.rom_helper=rom_eq
# b.run uses closure-local IRQ Mem. Scoped entries execute no actual IRQ op,
# hence simple Mem is sufficient. The complete timer scan uses b.run on both.
def original(root,m,regs,n):
 Rg=b.Registers([0]*16+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
 for k,v in regs.items():Rg[k]=v
 b.execute(root,False,True,Rg,M,[3000],[],f);return M.diff(),stop[:],f
rng=random.Random(2281);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,regs,m,e,route,ret):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,s,of=original(root,m,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=delta or c[1]!=delta or s!=[route]or (ret and c[0]!=(route,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==delta,candidate=c[1]==delta,stock_route=s,route=route,candidate_ret=c[0],stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1;paths[root].update(p for f,p in of)
def link(m,head,nodes):
 seq=[head,*nodes]
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)]))
for count,event,mask,force,rep in itertools.product(range(6),(0,1,2,4,255),(0,1,2,255),(0,1),range(16)):
 nodes=NODES[:count];m={ER:event,G+129:mask,G+130:force};link(m,G+156,nodes);filter=FILTER if rep&1 else 0;m.update(dict(enumerate(b'a\0',FILTER)));selected=None
 for i,p in enumerate(nodes):
  disabled=rng.randrange(2);handler=rng.randrange(2);eventmask=rng.choice((0,1,2,4,255));name=rng.choice((b'a\0',b'b\0'));m.update({p+20:disabled,p+21:0,p+23:eventmask}|b.d.write(p+12,4,handler)|b.d.write(p+16,4,STR[i])|dict(enumerate(name,STR[i])))
  if selected is None and not disabled and handler and eventmask&event and(not filter or not(mask&event)or force or name==b'a\0'):selected=p
 check(EV,(G+156,nodes[0]if nodes else G+156,filter),{4:ER,7:G,14:nodes[0]if nodes else G+156,15:filter},m,{selected+21:1}if selected else {},int(selected is not None),1)
for count1,count2,now,depth,rep in itertools.product(range(4),range(4),(0,1,0x7fffffff,0x80000000,0xffffffff),(0,1,2),range(8)):
 n+=1;m=b.d.write(G+12,4,now)|b.d.write(irq.ADDR,4,depth);lists=(NODES[:count1],NODES[4:4+count2]);e={};due_count=0;sn=lambda x:x-0x100000000 if x&0x80000000 else x
 for off,nodes in zip((16,32),lists):
  link(m,G+off,nodes)
  for p in nodes:
   due=rng.choice((now,(now-1)&0xffffffff,(now+1)&0xffffffff,0,0x80000000,0xffffffff));f=rng.getrandbits(24);m.update(b.d.write(p+8,4,0)|b.d.write(p+20,4,due)|b.d.write(p+24,4,f));
   if sn(now)>=sn(due):due_count+=1;e.update(b.d.write(p+20,4,(now+((f>>1)&0x7fffff))&0xffffffff))
 delta={k:v for k,v in e.items()if v!=m.get(k,0)};icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;trace=[];cur=icfg
 for i in range(due_count+1):
  after=cur&~0x200;trace.append(('cli',cur,after,depth));cur=after
  if depth==0:after=cur|0x200;trace.append(('sti',cur,after,0));cur=after
 try:o,ot,orr,of=b.run(T,False,True,(),5,n,0,m);c,ct,cr,cf=b.run(T,True,True,(),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(T),str(ex))]+=1;continue
 if o!=c or o[1]!=delta or o[3:]!=(cur,tuple(trace)):
  counts[(hex(T),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(T),stock=o[1]==delta,candidate=c[1]==delta,stock_irq=o[3:],expected_irq=(cur,trace),candidate_irq=c[3:]))
  continue
 counts[(hex(T),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for count,start,rep in itertools.product(range(6),(0,65532,65535),range(32)):
 n+=1;head=BUF;nodes=NODES[:count];m=b.d.write(R+28,2,start);link(m,head,nodes);used=[]
 for p in nodes:
  v=(start+rng.randrange(6))%65536;used.append(v);m.update(b.d.write(p+28,2,v))
 want=start
 while want in used:want=(want+1)%65536
 delta={k:v for k,v in b.d.write(R+28,2,want).items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(ID,False,True,(R,head),5,n,0,m);c,ct,cr,cf=b.run(ID,True,True,(R,head),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(ID),str(ex))]+=1;continue
 if o!=c or o[1]!=delta:counts[(hex(ID),'mismatch')]+=1;bad.append(dict(root=hex(ID),stock=o[1]==delta,candidate=c[1]==delta));continue
 counts[(hex(ID),'matched')]+=1;paths[ID].update(p for f,p in of)
for linked,flag,existing,count,extra,rep in itertools.product((0,1),(0,1),(0,1),(0,1,29,30,255),(0,1,5,6,255),range(8)):
 report=rng.randbytes(44);h=5381
 for v in report:h=(h*33+v)&0xffffffff
 m=dict(enumerate(report,BUF))|b.d.write(R+124,4,linked)|b.d.write(GAME+568,4,h if existing else h^1)|{GAME+564:rep&1,COUNT:count,EXTRA:extra};e={};ret=0
 if linked:
  if not flag and extra:e[EXTRA]=extra-1;ret=44 if (extra-1)%5==0 else 0
 elif not existing or count>=30:e.update(b.d.write(GAME+568,4,h)|{GAME+564:1,COUNT:0});ret=44
 else:
  e[COUNT]=count+1
  if rep&1:
   if flag:ret=44
   else:e[GAME+564]=0
 check(CACHE,(R,BUF,flag),{0:0,4:flag,5:BUF,6:R},m,e,ret,1)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='event list selection and cache tail software scope; complete finite ID root and null-callback timer scan with synthetic IRQ trace, no external callback or allocator')
(D/'event-scheduler-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
