"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass232';ROOTS=dict(native_split_clock=0x1e19822,native_calibration_offset=0x1e1a09c,native_clock_mhz=0x1e168e2,native_ascii_upper=0x1e2b6f2,native_list_global_append=0x1e2a0a8,native_list_locked_append=0x1e1dea6,native_advance_report_bank=0x1e2966c,native_mark_timer_node=0x1e2a716)
G=29456;L=10592;K=18748;ACT=0x600100;NODES=[0x601000+i*64 for i in range(8)]
programs={};stock={};meta={};direct={}
obj=D/'control_group_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in ROOTS.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'game':G,'list_state':L,'calibration_state':K,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
 if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified dependency '+hex(a)))
rng=random.Random(2321);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,locked=False,depth=0):
 global n
 n+=1
 if locked:m.update(b.d.write(irq.ADDR,4,depth))
 want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,0,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after;trace=[('cli',icfg,after,depth)] if locked else []
 if locked and depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 if not locked:final=icfg
 if o[1]!=want or c[1]!=want or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(root=hex(root),args=args,stock=o[1]==want,candidate=c[1]==want,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace),stock_diff={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def s32(x):return (x^0x80000000)-0x80000000
def div(x,d):return (-1 if x<0 else 1)*(abs(x)//d)
for x in [0,1,-1,624,625,626,-624,-625,-626,2**31-1,-2**31]+[s32(rng.getrandbits(32))for _ in range(512)]:
 t=div(x,625);m=dict(enumerate(rng.randbytes(336),ACT));e=b.d.write(ACT+72,2,t&65535)|b.d.write(ACT+74,2,((x-t*625)|0x5000)&65535)|b.d.write(ACT+328,4,x&0xffffffff);check(ROOTS['native_split_clock'],(ACT,x&0xffffffff),m,e)
for x in list(range(0,65536,127))+[0,1,2047,2048,2049,4095,4096,65535]:
 m=b.d.write(ACT,4,NODES[0])|b.d.write(K+16,2,x);e=b.d.write(NODES[0]+304,4,div(s32((-x<<20)&0xffffffff),24000)&0xffffffff);check(ROOTS['native_calibration_offset'],(ACT,),m,e)
for x in [0,999999,1000000,1000001,255999999,256000000,2**32-1]+[rng.getrandbits(32)for _ in range(512)]:
 m={K+11:rng.randrange(256),K+12:rng.randrange(256)};check(ROOTS['native_clock_mhz'],(x,),m,{K+11:(x//1000000)&255,K+12:10})
for size in range(33):
 for i in range(16):
  data=rng.randbytes(size);m=dict(enumerate(data,ACT));check(ROOTS['native_ascii_upper'],(ACT,size),m,dict(enumerate(bytes(v-32 if 97<=v<=122 else v for v in data),ACT)))
def link(m,head,nodes):
 q=[head,*nodes]
 for i,p in enumerate(q):m.update(b.d.write(p,4,q[(i+1)%len(q)])|b.d.write(p+4,4,q[(i-1)%len(q)]))
for locked,count,depth,rep in itertools.product((False,True),range(6),(0,1,2),range(32)):
 head=ACT if locked else L+156;nodes=NODES[:count];m={};link(m,head,nodes);e=dict(m);link(e,head,nodes+[NODES[7]]);check(ROOTS['native_list_locked_append' if locked else 'native_list_global_append'],(head,NODES[7])if locked else(NODES[7],),m,e,locked,depth)
for f,depth,rep in itertools.product(range(256),(0,1,2),range(4)):
 x=rng.randrange(256);m={G+83:x,G+84:f,G+174:rng.randrange(256),G+175:rng.randrange(256)};e={}if not f&2 else {G+174+(f&1):0,G+84:(f&1)^1,G+83:(x+1)&255};check(ROOTS['native_advance_report_bank'],(),m,e,True,depth)
for count,depth,rep in itertools.product(range(6),(0,1,2),range(64)):
 nodes=NODES[:count];head=L+16;m={};link(m,head,nodes);target=rng.choice((0,1,2,65536));e={};found=False
 for p in nodes:
  val=rng.randrange(3);flags=rng.getrandbits(32);m.update(b.d.write(p+28,2,val)|b.d.write(p+24,4,flags))
  if not found and val==target:e.update(b.d.write(p+24,4,flags|0x1000000));found=True
 check(ROOTS['native_mark_timer_node'],(target,),m,e,True,depth)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='Eight complete bounded finite RAM control/clock/list roots; synthetic IRQ state only.')
(D/'control-group-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
