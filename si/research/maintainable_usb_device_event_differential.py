"""Whole USB OTG/SD lifecycle event dispatcher plus actual typed MSC RAM
helpers. Physical media/task/USB effects are synthetic boundary observations."""
import pathlib,sys,os,json,random,collections,re,subprocess,struct
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;ROOT=0x1e01c54;CB=0x1e01b96;CLOSE=0x1e01bac;CLEAR=0x1e01c16;SIE=0x1e1800;PORT=0x1e5100;CTX=0x600100;EVENT=0x600200;DETAIL=0x600300
CLOCK=0x1e2f008;SETUP=0x1e0195c;CREATE=0x21c2;TASK=0x1e29986;OPEN=0x1e298e0;RELEASE=0x1e298ba;STOP=0x1e01bde;LOCK=0x2080;UNLOCK=0x2112;SD=0x1e145a7;SYS=0x1e145c8;MSD=0x1e146dc
symbols={ROOT:'usb_device_event_native',CB:'usb_msc_callback_native',CLOSE:'usb_media_close_native',CLEAR:'usb_clear_io_native'}
bind={'stock_game':G,'stock_sie':SIE,'stock_usb_port':PORT,'stock_sd_names':SD,'stock_sys_name':SYS,'stock_msd_name':MSD,'stock_clock_set':CLOCK,'stock_usb_setup':SETUP,'stock_mutex_create':CREATE,'stock_mutex_lock':LOCK,'stock_mutex_unlock':UNLOCK,'stock_task_create':TASK,'stock_media_open':OPEN,'stock_media_release':RELEASE,'stock_msc_stop':STOP,**{v:k for k,v in symbols.items()}}
path=A/'maintainable/usb_device_event_native.o';obj=Elf(str(path),path.read_bytes());by={};active=None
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
orig=b.execute;origread=b.read;trace=[]
REGS=(SIE,SIE+4,PORT,PORT+4)
class FixtureMem(b.Mem):
 def ram(self,a):return any(r<=a<r+4 for r in REGS) or super().ram(a)
 def update(self,mm):
  if any(any(r<=a<r+4 for r in REGS)for a in mm):
   a=min(mm);assert a in REGS and set(mm)==set(range(a,a+4));trace.append(('reg-write',a,sum(mm[a+j]<<(8*j)for j in range(4))))
  return super().update(mm)
b.Mem=FixtureMem
def fixture_read(M,a,n):
 if any(r<=a<r+4 for r in REGS):
  assert a in REGS and n==4;v=origread(M,a,n);trace.append(('reg-read',a,v));return v
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==CLOCK:trace.append(('clock',*R[:2]));return
 if root==SETUP:trace.append(('setup',*R[:2]));return
 if root in(CREATE,UNLOCK,RELEASE):trace.append(({CREATE:'mutex-create',UNLOCK:'unlock',RELEASE:'media-release'}[root],R[0]));return
 if root==LOCK:trace.append(('lock',*R[:2]));return
 if root==TASK:trace.append(('task',*R[:2]));R[0]=ret_value;return
 if root==OPEN:trace.append(('media-open',*R[:2]));R[0]=media_result;return
 if root==STOP:trace.append(('msc-stop',));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def model(g,c,regs,etype,source,action,detail,root,callback,media_result):
 g=bytearray(g);c=bytearray(c);regs=list(regs);events=[];present=struct.unpack_from('<I',g,228)[0]!=0;ret=()
 def cb(v):
  if present:struct.pack_into('<I',c,56,v)
  return int(present)
 def close():
  events.append(('lock',G+2044,0));h=struct.unpack_from('<I',c,52)[0]
  if present and h:events.append(('media-release',h));struct.pack_into('<I',c,52,0)
  events.append(('unlock',G+2044))
 def open_(name):
  if present and not struct.unpack_from('<I',c,52)[0]:
   events.append(('media-open',name,0));struct.pack_into('<I',c,52,media_result)
   if media_result:c[48]=0
 def clear():
  for i,a in enumerate(REGS):regs[i]=0;events.append(('reg-write',a,0))
 if root==CB:ret=(cb(callback),)
 elif root==CLOSE:close()
 elif root==CLEAR:clear()
 elif etype==4:
  if source in (0x53443000,0x53443100):
   if action==0:close();open_(SD+(4 if source==0x53443100 else 0))
   elif action==1:close()
  elif source==0x4f544700 and detail[0]==ord('s'):
   if action==2:
    g[2]=(detail[2]-48)&255;events.extend((('clock',SYS,192000000),('setup',g[2],8)));cb(0x1e00e36);g[232]=1
    events.extend((('mutex-create',G+2044),('task',0x1e00fbe,MSD)))
   else:
    events.append(('reg-read',SIE,regs[0]));regs[0]&=~2048;events.append(('reg-write',SIE,regs[0]))
    if cb(0):close();events.append(('msc-stop',))
    events.append(('setup',g[2],0))
    if g[232]:g[232]=0;events.append(('msc-stop',))
    clear()
 return g,c,regs,ret,events
rng=random.Random(177);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((ROOT,1024),(CB,64),(CLOSE,96),(CLEAR,32)):
 for k in range(ncase):
  g=bytearray(rng.randbytes(2100));c=bytearray(rng.randbytes(64));regs=[rng.getrandbits(32)for j in range(4)]
  present=k//4%2;struct.pack_into('<I',g,228,CTX if present else 0);struct.pack_into('<I',c,52,0x600600 if k//128%2 else 0)
  g[232]=k//512%2;media_result=0x600700 if k//256%2 else 0;ret_value=(0,1,0xffffffff,22)[k%4]
  etype=4 if k//64%2 else 7;source=(0x53443000,0x53443100,0x4f544700,0)[k//8%4];action=k%4;detail=bytes((ord('s')if k//32%2 else ord('h'),ord('d'),k&255))
  if root==CLOSE:struct.pack_into('<I',c,52,0x600600 if k%2 else 0)
  callback=0x1e00e36 if k%2 else 0;ev=bytearray(16);ev[0]=etype;struct.pack_into('<I',ev,4,source);ev[8]=action;struct.pack_into('<I',ev,12,DETAIL)
  args=(EVENT,)if root==ROOT else (callback,)if root==CB else ()
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CTX)),**dict(enumerate(ev,EVENT)),**dict(enumerate(detail,DETAIL))}
  for a,v in zip(REGS,regs):mem.update(b.d.write(a,4,v))
  eg,ec,er,ret,events=model(g,c,regs,etype,source,action,detail,root,callback,media_result);case=dict(root=hex(root),k=k,present=present,source=hex(source),action=action);cases.append(case)
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,args,5,k,len(ret),mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,args,5,k,len(ret),mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w[1];ag=bytes(actual[G+j]for j in range(len(g)));ac=bytes(actual[CTX+j]for j in range(len(c)));ar=[sum(actual[a+j]<<(8*j)for j in range(4))for a in REGS]
  if ag!=eg or ac!=ec or ar!=er or w[0]!=ret or wa!=events or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(ag,eg))if x!=y][:8],stock_model_ctx=[(j,x,y)for j,(x,y)in enumerate(zip(ac,ec))if x!=y][:8],stock_calls=wa,want_calls=events,compiled_calls=qa,compiled_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1])if w[1].get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1
  for t in wa:results[t[0]+' entries']+=1
  paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C USB device event and MSC RAM helpers',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,synthetic_register_words_only=[hex(a)for a in REGS],physical_media_rtos_setup_stop_observed_only=True)
(A/'maintainable-usb-device-event-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
