"""Actual original scoped config read response after checksum validation,
against ordinary target C and independent response model. No real transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass209';ROOT=0x1e10b7e;START=0x1e12412;STOP=0x1e12474;INVALID=0x1e1310e;SEND=0x1e0733a;CFG=10592
P=D/'config_read_reply_native.o';E=Elf(str(P),P.read_bytes());blob,rr=relocate(E,E.one('native_config_read_reply'),ROOT,lambda z:(SEND,'actual software reply intent / no transport'));allow={int(m[1],16)for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};program=b.Program(blob,ROOT,0,allow,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,START-lo,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified read dependency '+hex(a)))
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1;exec(src.replace(point,'        if root==0x1e10b7e and not compiled and program.base+pc in (0x1e12474,0x1e1310e):return\n'+point),b.__dict__)
execute=b.execute;capture=[]
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SEND:
  assert M.stack(R[0]) and R[1]==20;capture.append(bytes(M.getbyte(R[0]+i)for i in range(20)).hex());return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs
rng=random.Random(2095);n=0;good=0;paths=set();bad=[];refs=collections.Counter()
for bank,lane in itertools.product(range(8),range(8)):
 for rep in range(16):
  n+=1;config=rng.randbytes(1280);m=dict(enumerate(config,CFG))
  data=config[213+128*bank+16*lane:213+128*bank+16*lane+16];q=bytes((187,bank+48,lane))+data;want=[(q+bytes((sum(q)&255,))).hex()]
  r=b.Registers([0]*16+[b.d.SP]);r[10]=CFG;M=b.Mem(5,n,m);sp=b.d.SP-872;M.stack_alloc(sp,b.d.SP);r[16]=sp;M.update({sp+561:bank,sp+562:lane});of=set()
  try:
   capture.clear();b.execute(ROOT,False,True,r,M,[3000],[],of);o=M.diff();a=capture[:]
   capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,(CFG,bank,lane),5,n,0,m);z=capture[:]
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o or c[1] or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(bank=bank,lane=lane,stock=o,candidate=c,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1;paths.update(p for f,p in of)
# Independently verify invalid selectors never access profile or emit.
for bank,lane in ((8,0),(0,8),(255,255),(255,7),(7,255),(16,16)):
 n+=1;m={};r=b.Registers([0]*16+[b.d.SP]);r[10]=CFG;M=b.Mem(5,n,m);sp=b.d.SP-872;M.stack_alloc(sp,b.d.SP);r[16]=sp;M.update({sp+561:bank,sp+562:lane});of=set()
 try:
  capture.clear();b.execute(ROOT,False,True,r,M,[3000],[],of);o=M.diff();a=capture[:]
  capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,(CFG,bank,lane),5,n,0,m);z=capture[:]
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o or c[1] or a or z:
  bad.append(dict(bank=bank,lane=lane,stock=o,candidate=c,stock_intent=a,candidate_intent=z));continue
 good+=1;paths.update(p for f,p in of)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(ROOT):sorted(paths)},source_object=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),scope='original established live-frame read-only bank/lane config response, after packet checksum; exact packet intent, no real transmission or config write')
(D/'config-read-report.json').write_text(json.dumps(report,indent=2));print(n,good,len(paths),refs,bad[:1]);assert not bad and not refs
