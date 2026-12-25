"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
import irq_arch_model as irq
D=A/'typed-controller-pass246';ROOTS=dict(native_slot_next=0x1e24236,native_calibration_apply=0x1e2217e,native_selection_lookup=0x1e2388e,native_slot_level=0x1e21834)
G=29456;L=10592;K=18748;ACT=0x600100;NODES=[0x601000+i*64 for i in range(8)]
programs={};stock={};meta={};direct={}
for obj in (D/'slot_selection_native.o',A/'typed-controller-pass238/slot_record_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'level_steps':31540389,'selection_0':31594436,'selection_1':31594516,'selection_2':31594476,'selection_3':31594500,'game':G,'list_state':L,'calibration_state':K,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
programs.update(irq.install());orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in irq.IRQ else (_ for _ in ()).throw(b.Refusal('unqualified dependency '+hex(a)))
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

for addr,table_size in ((31540389,6),(31594436,40),(31594516,12),(31594476,24),(31594500,16)):b.local_constants.update(dict(enumerate(b.a.read(addr,table_size),addr)))
for v,rep in itertools.product(range(256),range(8)):
 m={NODES[0]:v}|b.d.write(ACT+112,4,rng.getrandbits(32));i=(v+1)&255;i=i if i<=5 else 0;level=(8,8,21,21,27,27)[i];check(ROOTS['native_slot_next'],(ACT,NODES[0]),m,{NODES[0]:i}|b.d.write(ACT+112,4,min(15,level)))
for v in [0,1,2047,2048,2049,4095,4096,65535]+[rng.randrange(65536)for _ in range(512)]:
 scaled=(-v<<20)&0xffffffff;signed=(scaled^0x80000000)-0x80000000;val=(abs(signed)//24000)*(-1 if signed<0 else 1);m=b.d.write(K+16,2,v)|b.d.write(ACT+124,4,rng.getrandbits(32));check(ROOTS['native_calibration_apply'],(ACT,),m,b.d.write(ACT+124,4,val&0xffffffff))
for mode,key,rep in itertools.product((0,1,2,3,255),list(range(32))+[65535,65536,0xffffffff],range(8)):
 base,table_size={0:(31594436,10),2:(31594476,6),3:(31594500,4)}.get(mode,(31594516,3));table=b.a.read(base,4*table_size);i=next((i for i in range(table_size)if int.from_bytes(table[4*i+2:4*i+4],'little')==key),table_size-1);check(ROOTS['native_selection_lookup'],(key,mode),{}, {},ret=base+4*i)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if k!=hex(ROOTS["native_slot_level"])},scope='Three complete RAM state/calibration and immutable table lookup roots, actual prior slot-level source closure. No hardware.')
(D/'slot-selection-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
