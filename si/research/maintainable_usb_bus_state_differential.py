"""Whole EP0 bus reset/resume/suspend transitions in synthetic register RAM."""
import pathlib,sys,os,json,random,collections,re,subprocess,struct,inspect
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;RESET=0x1e01fae;RESUME=0x1e02006;SUSPEND=0x1e0203e;SIE=0x1e1800;PORT=0x1e5100;CTX=0x600100;ADDR=0x1e01f90;READ=0x1e0018a;HID=0x1e00788;MASS=0x1e00e14
symbols={RESET:'usb_bus_reset_native',RESUME:'usb_bus_resume_native',SUSPEND:'usb_bus_suspend_native'}
bind={'stock_game':G,'stock_sie':SIE,'stock_usb_port':PORT,'stock_usb_address_write':ADDR,'stock_usb_register_read':READ,**{v:k for k,v in symbols.items()}}
path=A/'maintainable/usb_bus_state_native.o';obj=Elf(str(path),path.read_bytes());by={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):
  name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
  if active:by[active]=set()
  continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
programs={};comparisons=[]
for a,name in symbols.items():
 blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));programs[a]=b.Program(blob,a,0,by[name],{});n=sum(n for p,n,t in b.a.inst[a]);comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==b.a.read(a,n),compiled_sha256=digest(blob),relocations=rr))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e01fae or t not in (0x1e00788,0x1e00e14) or R[1]!=0xffffffff:
                    raise Refusal('unproved reset callback target/ABI')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1;exec(source.replace(old,new),b.__dict__)
orig=b.execute;origread=b.read;trace=[]
REGS=(SIE,PORT)
class FixtureMem(b.Mem):
 def ram(self,a):return any(r<=a<r+4 for r in REGS) or super().ram(a)
 def update(self,mm):
  if any(any(r<=a<r+4 for r in REGS)for a in mm):
   a=min(mm);assert a in REGS and set(mm)==set(range(a,a+4));trace.append(('write',a,sum(mm[a+j]<<(8*j)for j in range(4))))
  return super().update(mm)
b.Mem=FixtureMem
def fixture_read(M,a,n):
 if any(r<=a<r+4 for r in REGS):
  assert a in REGS and n==4;v=origread(M,a,n);trace.append(('read',a,v));return v
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==ADDR:trace.append(('address',R[0]));return
 if root==READ:trace.append(('indexed-read',R[0]));R[0]=read_value;return
 if root in(HID,MASS):
  trace.append(('callback',root,*R[:2],M.getbyte(CTX+532)));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def model(c,regs,root,ctrl,read_value):
 c=bytearray(c);regs=list(regs);events=[];ret=()
 def rmw(i,keep,mask):
  events.append(('read',REGS[i],regs[i]));regs[i]=(regs[i]&keep)|mask;events.append(('write',REGS[i],regs[i]))
 if root==RESET:
  c[532]=2;events.append(('address',0))
  for bit in (20,21,22,23):rmw(0,0xffffffff,1<<bit)
  for j in range(5):
   t=struct.unpack_from('<I',c,564+4*j)[0]
   if t:events.append(('callback',t,ctrl,0xffffffff,c[532]))
 elif root==RESUME:
  rmw(0,0xffffffff,1);rmw(1,0xfffff6ff,0);events.append(('address',c[512]));c[532]=3
 else:
  for i,keep,mask in ((1,0xffffffff,0x40),(1,0xffffffef,0),(1,0xffffffff,0x900),(0,0xfffffffe,0),(1,0xffffffff,4),(1,0xffffffff,0x900),(0,0xfffffffe,0)):rmw(i,keep,mask)
  events.append(('indexed-read',6));ret=(read_value,)
 return c,regs,ret,events
rng=random.Random(177);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((RESET,192),(RESUME,96),(SUSPEND,96)):
 for k in range(ncase):
  g=bytearray(rng.randbytes(600));c=bytearray(rng.randbytes(600));regs=[rng.getrandbits(32)for j in range(2)];ctrl=k%2;read_value=k%256
  struct.pack_into('<I',g,412,CTX)
  for j in range(5):struct.pack_into('<I',c,564+4*j,(0,HID,MASS)[(k//(3**j))%3])
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CTX))}
  for a,v in zip(REGS,regs):mem.update(b.d.write(a,4,v))
  ec,er,ret,events=model(c,regs,root,ctrl,read_value);case=dict(root=hex(root),k=k,controller=ctrl);cases.append(case)
  args=(ctrl,)if root==RESET else ()
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,args,5,k,len(ret),mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,args,5,k,len(ret),mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w[1];ac=bytes(actual[CTX+j]for j in range(len(c)));ar=[sum(actual[a+j]<<(8*j)for j in range(4))for a in REGS]
  if ac!=ec or ar!=er or w[0]!=ret or wa!=events or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_calls=wa,want_calls=events,compiled_calls=qa));continue
  results[hex(root)+' matched']+=1
  for t in wa:results[t[0]+' entries']+=1
  paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C EP0 bus transitions',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,valid_context_only=True,reset_callback_entry_allowlist=[hex(HID),hex(MASS)])
(A/'maintainable-usb-bus-state-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
