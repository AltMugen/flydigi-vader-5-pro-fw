"""Whole native scheduler/list control flow, actual callback ABI intents.
Explicit synthetic start/stop and timer callbacks only; no radio or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass198';HEAD=0x2988;CURRENT=0x6ec0;TIMER=0x2961;BASE=0x600100;VT=0x600400;START=0x1dfff00;STOP=0x1dfff04;RESET=0x1e21be2;SET=0x1e21bca;SCHED=0x1e04c80;SWITCH=0x1e04c2c;UNLINK=0x1e04a9a;APPEND=0x1e04c6c
anchors={'stock_link_head':HEAD,'stock_link_current':CURRENT,'stock_link_timer':TIMER,'stock_timer_reset':RESET,'stock_timer_set':SET,'link_schedule_native':SCHED,'link_switch_native':SWITCH,'link_node_unlink_native':UNLINK,'link_node_append_native':APPEND,'choose_task':0x1e3cc00}
P=D/'link_schedule_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'))
 programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
orig=b.bodies
def provider(a,c):
 if a not in programs:raise b.Refusal('unqualified dependency '+hex(a))
 return programs[a]if c else orig(a,False)
b.bodies=provider
# Only the two actual vtable call sites in the switch root can use the
# explicit synthetic vtable targets. Native compiled callback expressions
# must resolve to the same provided pointers and same task record bound.
src=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e04c2c or t not in (0x1dfff00,0x1dfff04):raise Refusal('unproved scheduler callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert src.count(old)==1;exec(src.replace(old,new),b.__dict__);execute=b.execute;capture=[];delay_fixture=0
ptr=lambda i:BASE+32*(i-1)if i else 0
ident=lambda p:(p-BASE)//32+1 if p else 0
assert b.a.out[0x1e04c54]=={('direct',RESET)} and b.a.out[0x1e04d44]=={('jump',SET)}
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (START,STOP):
  assert R[0] in {ptr(i)for i in range(1,9)};capture.extend((1 if root==STOP else 2,ident(R[0])))
  if root==STOP:R[0]=delay_fixture
  return
 if root==RESET:
  assert R[0]==M.getbyte(TIMER);capture.extend((3,R[0],R[1]));return
 if root==SET:
  assert R[0]==M.getbyte(TIMER) and R[1]==SCHED and R[2]==0 and R[3]<=65535,(list(R[:4]),M.getbyte(TIMER));capture.extend((4,R[0],R[3]));return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
U8=ctypes.c_uint8;U=ctypes.c_uint;f=ctypes.CDLL(str(D/'link_schedule_model.so')).model;f.argtypes=[ctypes.POINTER(U8),ctypes.POINTER(U8),ctypes.POINTER(U),U,U,U,ctypes.POINTER(U)];f.restype=U
rng=random.Random(198);counts=collections.Counter();paths=collections.defaultdict(set);refs=collections.Counter();bad=[];n=0
def check(order,current,forced,op,delay):
 global n,delay_fixture
 n+=1;delay_fixture=delay;data=bytearray(rng.randbytes(96));timer=rng.randrange(256)
 for i in range(8):
  data[i*12+1]=rng.choice((0,0,2,255));data[i*12+2]=rng.randrange(6);data[i*12+3]=rng.randrange(1,6);data[i*12+4]=rng.randrange(1,6);data[i*12+5]=rng.randrange(6)
 m={ptr(i+1)+j:v for i in range(8)for j,v in enumerate(data[12*i:12*i+12])};m[TIMER]=timer;m.update(b.d.write(CURRENT,4,ptr(current)));m.update(b.d.write(VT,4,START));m.update(b.d.write(VT+4,4,STOP))
 for i in range(1,9):
  m.update(b.d.write(ptr(i)+24,4,VT));m.update(b.d.write(ptr(i)+16,4,ptr(i)+16));m.update(b.d.write(ptr(i)+20,4,ptr(i)+16))
 chain=[HEAD]+[ptr(i)+16 for i in order]
 for i,p in enumerate(chain):m.update(b.d.write(p,4,chain[(i+1)%len(chain)]));m.update(b.d.write(p+4,4,chain[(i-1)%len(chain)]))
 a=(U8*96).from_buffer_copy(data);s=(U8*11)(len(order),timer,current,*order,*([0]*(8-len(order))));t=(U*32)();ret=U();cnt=f(a,s,t,delay,forced,op,ctypes.byref(ret));want=list(t[:cnt]);exp=dict(m)
 for i in range(8):exp.update(dict(enumerate(bytes(a)[12*i:12*i+12],ptr(i+1))))
 exp.update(b.d.write(CURRENT,4,ptr(s[2])));chain=[HEAD]+[ptr(i)+16 for i in s[3:3+len(order)]]
 for i,p in enumerate(chain):exp.update(b.d.write(p,4,chain[(i+1)%len(chain)]));exp.update(b.d.write(p+4,4,chain[(i-1)%len(chain)]))
 delta={k:v for k,v in exp.items()if v!=m[k]};root=SWITCH if op else SCHED
 try:capture.clear();o,ot,orr,of=b.run(root,False,True,(ptr(forced),),5,n,op,m);oc=capture[:];capture.clear();c,ct,cr,cf=b.run(root,True,True,(ptr(forced),),5,n,op,m);cc=capture[:]
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or op and o[0]!=(ret.value,) or oc!=want or cc!=want:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<12:bad.append(dict(order=order,current=current,forced=forced,op=op,delay=delay,stock=o,compiled=c,expected=delta,stock_calls=oc,compiled_calls=cc,want_calls=want))
  return
 counts[(hex(root),'matched')]+=1
 for fr,ad in of:paths[fr].add(ad)
for i in range(2048):
 order=rng.sample(range(1,9),rng.randrange(9));current=rng.choice([0]+order);forced=rng.choice([0,0]+order);check(order,current,forced,i&1,rng.choice((0,0,0,1,255)))
r=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='native list/scheduler software with explicit synthetic start/stop and slot timer intents; no radio/timer execution')
(D/'link-schedule-report.json').write_text(json.dumps(r,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in r.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
