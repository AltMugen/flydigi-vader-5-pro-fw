"""Actual controller-start and one ready handshake; synthetic RTOS only."""
import pathlib,sys,os,json,random,collections,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
START=0x1e17e2a;READY=0x1e17e48;CB=0xe570;NAME=0x1e1645e;TASK=0x1e29986;ALLOC=0x1e2e53e;FREE=0x1e2e340;CREATE=0x2424;PEND=0x2442;POST=0x259e
symbols={START:'boot_controller_start_native',READY:'controller_ready_native'}
bind={'stock_controller_callback':CB,'stock_controller_task_name':NAME,'stock_task_create':TASK,'stock_alloc':ALLOC,'stock_free':FREE,'stock_sem_create':CREATE,'stock_sem_pend':PEND,'stock_post':POST,**{v:k for k,v in symbols.items()}}
path=A/'maintainable/controller_ready_native.o';obj=Elf(str(path),path.read_bytes());by={};active=None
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
orig=b.execute;trace=[]
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==TASK:trace.append(('task',*R[:2]));R[0]=ret_value;return
 if root==ALLOC:trace.append(('alloc',R[0]));R[0]=sem;return
 if root==FREE:trace.append(('free',R[0]));return
 if root==CREATE:trace.append(('create',*R[:2]));R[0]=sem_result;return
 if root==PEND:trace.append(('pend',*R[:2]));R[0]=sem_result;return
 if root==POST:trace.append(('post',*R[:4]));R[0]=ret_value;return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
rng=random.Random(175);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((START,32),(READY,192)):
 for k in range(ncase):
  sem=0x600100+((k%16)*80);ret_value=(0,1,0xffffffff,22)[k%4];sem_result=(0,1,0xffffffff,255)[k//4%4];mem=dict(enumerate(rng.randbytes(4),CB))
  if root==START:want=[('task',0x1e18032,NAME)];ret=();expected=dict(b.d.write(CB,4,0x1e17be8))
  else:
   want=[('alloc',80),('create',sem,0),('post',NAME,0x40000c,1,sem)]
   if not ret_value:want.append(('pend',sem,0))
   want.append(('free',sem));ret=(int(not ret_value),);expected=mem
  case=dict(root=hex(root),k=k,sem=sem,post_result=ret_value,sem_result=sem_result);cases.append(case)
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,(),5,k,len(ret),mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,(),5,k,len(ret),mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  if mem|w[1]!=expected or w[0]!=ret or wa!=want or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_calls=wa,want_calls=want,compiled_calls=qa));continue
  results[hex(root)+' matched']+=1;paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C controller task start and successful-allocation handshake',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,null_allocation_assert_loop_excluded=True)
(A/'maintainable-controller-ready-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:1]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
