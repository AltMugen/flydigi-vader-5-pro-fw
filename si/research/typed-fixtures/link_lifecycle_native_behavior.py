"""Whole native scheduler/list control flow, actual callback ABI intents.
Explicit synthetic start/stop and timer callbacks only; no radio or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass199';HEAD=0x2988;CURRENT=0x6ec0;TIMER=0x2961;BASE=0x600100;VT=0x600400;START=0x1dfff00;STOP=0x1dfff04;RESET=0x1e21be2;SET=0x1e21bca;SCHED=0x1e04c80;SWITCH=0x1e04c2c;UNLINK=0x1e04a9a;APPEND=0x1e04c6c;ADD=0x1e04dec;REMOVE=0x1e04d4a;LOCKED=0x1e04e50;INTERVAL=0x1e04aa8;ALLOC=0x1e21c0a;RELEASE=0x1e21b6a;IRQ_DISABLE=0xd5e;IRQ_ENABLE=0xd70;IRQ_DEPTH=72036
anchors={'stock_link_head':HEAD,'stock_link_current':CURRENT,'stock_link_timer':TIMER,'stock_timer_reset':RESET,'stock_timer_set':SET,'link_schedule_native':SCHED,'link_switch_native':SWITCH,'link_node_unlink_native':UNLINK,'link_node_append_native':APPEND,'choose_task':0x1e3cc00,'local_irq_disable_native':IRQ_DISABLE,'local_irq_enable_native':IRQ_ENABLE,'stock_timer_alloc':ALLOC,'stock_timer_release':RELEASE,'native_link_intervals':INTERVAL,'link_remove_native':REMOVE,'link_add_native':ADD,'link_add_locked_native':LOCKED}
programs={};meta={}
for P in (D/'link_lifecycle_native.o',A/'typed-controller-pass195/link_intervals.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'))
  programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
# Install the previously independently validated architectural IRQ model,
# preserving the original interpreter source to combine guarded callreg.
src=inspect.getsource(b.execute)
import irq_arch_model as irq
programs.update(irq.install())
orig=b.bodies
def provider(a,c):
 if a not in programs:raise b.Refusal('unqualified dependency '+hex(a))
 return programs[a]if c else orig(a,False)
b.bodies=provider
# Only the two actual vtable call sites in the switch root can use the
# explicit synthetic vtable targets. Native compiled callback expressions
# must resolve to the same provided pointers and same task record bound.
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root not in (0x1e04c2c,0x1e04d4a) or t not in (0x1dfff00,0x1dfff04):raise Refusal('unproved scheduler callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert src.count(old)==1;src=src.replace(old,new)
point='            direct=regop(s,R)';assert src.count(point)==1
src=src.replace(point,"            if s in ('cli','sti'):\n                if root not in (0xd5e,0xd70) or (root==0xd5e)!=(s=='cli'):raise Refusal('unapproved IRQ architecture instruction')\n                previous=M.icfg\n                M.icfg=(previous & ~0x200) if s=='cli' else (previous | 0x200)\n                M.irq_trace.append((s,previous,M.icfg,read(M,72036,4)))\n                pc=nxt;continue\n"+point)
exec(src,b.__dict__);execute=b.execute;capture=[];delay_fixture=0
ptr=lambda i:BASE+32*(i-1)if i else 0
ident=lambda p:(p-BASE)//32+1 if p else 0
assert b.a.out[0x1e04c54]=={('direct',RESET)} and b.a.out[0x1e04d44]=={('jump',SET)}
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (START,STOP):
  assert R[0] in {ptr(i)for i in range(1,9)};capture.extend((1 if root==STOP else 2,ident(R[0])))
  if root==STOP:R[0]=delay_fixture
  return
 if root in (IRQ_DISABLE,IRQ_ENABLE):capture.append(5 if root==IRQ_DISABLE else 6)
 if root==ALLOC:capture.append(7);R[0]=37;return
 if root==RELEASE:assert R[0]==M.getbyte(TIMER);capture.extend((8,R[0]));return
 if root==RESET:
  assert R[0]==M.getbyte(TIMER);capture.extend((3,R[0],R[1]));return
 if root==SET:
  assert R[0]==M.getbyte(TIMER) and R[1]==SCHED and R[2]==0 and R[3]<=65535,(list(R[:4]),M.getbyte(TIMER));capture.extend((4,R[0],R[3]));return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
U8=ctypes.c_uint8;U=ctypes.c_uint;f=ctypes.CDLL(str(D/'link_lifecycle_model.so')).lifecycle_model;f.argtypes=[ctypes.POINTER(U8),ctypes.POINTER(U8),ctypes.POINTER(U),U,U,U,ctypes.POINTER(U)];f.restype=U
rng=random.Random(198);counts=collections.Counter();paths=collections.defaultdict(set);refs=collections.Counter();bad=[];n=0
def check(order,current,task,op,delay):
 global n,delay_fixture
 n+=1;delay_fixture=delay;data=bytearray(rng.randbytes(96));timer=255 if not order and current==0 and rng.randrange(2) else rng.randrange(255)
 for i in range(8):
  data[i*12+6:i*12+8]=rng.choice((0,1,2,16,32,64,128)).to_bytes(2,"little");data[i*12]=rng.choice((1,2,3));data[i*12+1]=rng.choice((0,0,2,255));data[i*12+2]=rng.randrange(6);data[i*12+3]=rng.randrange(1,6);data[i*12+4]=rng.randrange(1,6);data[i*12+5]=rng.randrange(6)
  # Valid ring never contains >2 candidates, including inserted task.
 modes=[int.from_bytes(data[i*12+6:i*12+8],'little')for i in range(8)]
 if sum(modes[j-1] in (32,128)for j in set(order)|({task}if op else set()))>2:return
 depth=rng.choice((0,1,2,0x80000000,0xffffffff));m={ptr(i+1)+j:v for i in range(8)for j,v in enumerate(data[12*i:12*i+12])};m[TIMER]=timer;m.update(b.d.write(IRQ_DEPTH,4,depth));m.update(b.d.write(CURRENT,4,ptr(current)));m.update(b.d.write(VT,4,START));m.update(b.d.write(VT+4,4,STOP))
 for i in range(1,9):
  m.update(b.d.write(ptr(i)+24,4,VT));m.update(b.d.write(ptr(i)+16,4,ptr(i)+16));m.update(b.d.write(ptr(i)+20,4,ptr(i)+16))
 chain=[HEAD]+[ptr(i)+16 for i in order]
 for i,p in enumerate(chain):m.update(b.d.write(p,4,chain[(i+1)%len(chain)]));m.update(b.d.write(p+4,4,chain[(i-1)%len(chain)]))
 a=(U8*96).from_buffer_copy(data);s=(U8*11)(len(order),timer,current,*order,*([0]*(8-len(order))));t=(U*32)();ret=U();cnt=f(a,s,t,delay,task,op,ctypes.byref(ret));want=list(t[:cnt]);exp=dict(m)
 for i in range(8):exp.update(dict(enumerate(bytes(a)[12*i:12*i+12],ptr(i+1))))
 exp.update(b.d.write(CURRENT,4,ptr(s[2])));exp[TIMER]=s[1]
 if not op:exp.update(b.d.write(ptr(task)+16,4,ptr(task)+16));exp.update(b.d.write(ptr(task)+20,4,ptr(task)+16))
 chain=[HEAD]+[ptr(i)+16 for i in s[3:3+s[0]]]
 for i,p in enumerate(chain):exp.update(b.d.write(p,4,chain[(i+1)%len(chain)]));exp.update(b.d.write(p+4,4,chain[(i-1)%len(chain)]))
 delta={k:v for k,v in exp.items()if v!=m[k]};root=(REMOVE,ADD,LOCKED)[op]
 try:capture.clear();o,ot,orr,of=b.run(root,False,True,(ptr(task),),5,n,0,m);oc=capture[:];capture.clear();c,ct,cr,cf=b.run(root,True,True,(ptr(task),),5,n,0,m);cc=capture[:]
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 flag=(0x81203400 ^ (n*2654435761))&0xffffffff;irq_trace=[];dep=depth
 for x in want:
  # The host trace is parsed below using per-event arities, avoiding
  # mistaking slot/timer numeric values for IRQ event tags.
  pass
 i=0
 while i<len(want):
  kind=want[i]
  if kind==5:
   newflag=flag&~0x200;irq_trace.append(('cli',flag,newflag,dep));flag=newflag;dep=(dep+1)&0xffffffff
  elif kind==6:
   dep=(dep-1)&0xffffffff
   if dep==0:newflag=flag|0x200;irq_trace.append(('sti',flag,newflag,dep));flag=newflag
  i+={1:2,2:2,3:3,4:3,5:1,6:1,7:1,8:2}[kind]
 if o!=c or o[1]!=delta or o[3:]!=(flag,tuple(irq_trace)) or oc!=want or cc!=want:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(order=order,current=current,task=task,op=op,delay=delay,stock=o,compiled=c,expected=delta,stock_calls=oc,compiled_calls=cc,want_calls=want))
  return
 counts[(hex(root),'matched')]+=1
 for fr,ad in of:paths[fr].add(ad)
for i in range(4096):
 order=rng.sample(range(1,9),rng.randrange(9));current=rng.choice([0]+order);task=rng.randrange(1,9);check(order,current,task,i%3,rng.choice((0,0,0,1,255)))
r=dict(tests=sum(counts.values())+sum(refs.values()),attempted=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='native list/add/remove/locked lifecycle incl actual previously verified IRQ architecture state; explicit synthetic start/stop and timer intents only; no physical IRQ/radio/timer')
(D/'link-lifecycle-report.json').write_text(json.dumps(r,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in r.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
