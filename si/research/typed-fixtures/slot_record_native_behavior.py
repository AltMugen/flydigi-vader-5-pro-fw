"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass238'
LEVEL=0x1e21834;GAIN=0x1e21868;TAKE=0x1e21888;LOW=0x1e168fa;HIGH=0x1e1690c
ROOTS=dict(native_slot_level=LEVEL,native_slot_gain=GAIN,native_slot_take=TAKE,native_gain_low=LOW,native_gain_high=HIGH)
G=36180;K=18748;ACT=0x600100
programs={};stock={};meta={};direct={}
for obj in (D/'slot_record_native.o',A/'typed-controller-pass220/link_shadow_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'slot_state':G,'calibration_state':K,'memset':0x1127b4,'gain_low':31549040,'gain_high':31549080,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified slot dependency '+hex(a)))
import struct
low=struct.unpack('<10I',b.a.read(31549040,40));high=struct.unpack('<10I',b.a.read(31549080,40));assert low==(0x7022d9,)*10 and high==tuple(0xf003c2|((1<<(i+1))-1)<<10 for i in range(10))
rng=random.Random(2381);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,ret=None,depth=None):
 global n
 n+=1;locked=depth is not None
 if locked:m.update(b.d.write(irq.ADDR,4,depth))
 want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,int(ret is not None),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;after=icfg&~0x200;final=after;trace=[('cli',icfg,after,depth)] if locked else []
 if locked and depth==0:final=after|0x200;trace.append(('sti',after,final,0))
 if not locked:final=icfg
 if o[1]!=want or c[1]!=want or o[3:]!=(final,tuple(trace))or c[3:]!=o[3:]or(ret is not None and (o[0]!=(ret,)or c[0]!=(ret,))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(root=hex(root),args=args,stock=o[1]==want,candidate=c[1]==want,stock_irq=o[3:],candidate_irq=c[3:],expected_irq=(final,trace),wrong={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for adjust,signal,rep in itertools.product((0,1,255),(0,799,800,1100,1101,65535),range(256)):
 v=rng.getrandbits(32);p=rng.getrandbits(32);m=b.d.write(ACT+112,4,p)|b.d.write(ACT+134,2,signal);x=v if not adjust else p+(1 if signal<=799 else -1 if signal>=1101 else 0);x&=255;x=x-256 if x>=128 else x;e=b.d.write(ACT+112,4,min(15,max(0,x)));check(LEVEL,(ACT,adjust,v),m,e)
for v in list(range(32))+[0xffffffff,0x10000000]:
 m=dict(enumerate(rng.randbytes(180),ACT));idx=min(v,9);check(GAIN,(ACT,v),m,b.d.write(ACT+108,4,low[idx])|b.d.write(ACT+116,4,high[idx]))
for flags,depth,offset,rep in itertools.product(range(16),(0,1,2),(0,1,2048,4095,65535),range(8)):
 m={G+5126:flags}|b.d.write(K+16,2,offset)
 for i in range(3):m.update(dict(enumerate(rng.randbytes(180),G+368+180*i))|b.d.write(G+5112+4*i,4,rng.getrandbits(32)))
 id=next((i for i in range(3)if not flags&(1<<i)),None);p=0;e={}
 if id is not None:
  p=G+368+180*id;e=dict(enumerate(bytes(180),p))|{G+5126:flags|(1<<id)}|b.d.write(G+5112+4*id,4,0)
  for off,val in ((32,16400),(34,16400),(76,131),(78,131),(18,1021),(36,24583),(38,24583),(84,5140),(86,7453),(88,8300)):e.update(b.d.write(p+off,2,val))
  value=(-offset<<20)&0xffffffff;value=value-(2**32)if value>=2**31 else value;q=(-1 if value<0 else 1)*(abs(value)//24000)
  e.update(b.d.write(p+124,4,q&0xffffffff)|b.d.write(p+112,4,15)|b.d.write(p+108,4,low[9])|b.d.write(p+116,4,high[9]))
 check(TAKE,(),m,e,p,depth)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)in (LEVEL,GAIN,TAKE)},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)not in (LEVEL,GAIN,TAKE)},scope='Three complete bounded RAM slot functions, actual synthetic IRQ and static gain source closure, no hardware or real allocation.')
(D/'slot-record-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
