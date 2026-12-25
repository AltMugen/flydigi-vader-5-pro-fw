"""Actual bounded class/standard setup route and complete prior EP0 RAM stage
provider. Explicitly excludes hardware endpoint-init class request 254."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass214';ROOT=0x1e00d74;STAGE=0x1e00460;CTX=0x600100;BUF=0x600200;SETUP=0x600300
anchors={'native_usb_class_control':ROOT,'usb_ep0_stage_native':STAGE,'stock_memcpy':0x1127a8,'memcpy':0x1127a8}
programs={};meta={}
for P in (D/'usb_class_control_native.o',A/'maintainable/usb_ep0_descriptor_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'actual ROM or verified EP0 provider'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
stock={}
for root in (ROOT,STAGE):
 ins=b.a.inst[root];lo=min(p for p,n,t in ins);hi=max(p+n for p,n,t in ins);stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in ins},{})
b.bodies=lambda a,c:(programs if c else stock)[a]if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified USB control dependency '+hex(a)))
rng=random.Random(214);n=0;good=0;refs=collections.Counter();paths=collections.defaultdict(set);bad=[]
for group,code,wlen,flags in itertools.product((0,32,64,96),(0,1,6,9,10,11,127,254,255),(0,1,2,64,255,256,65535),(0,31,128,159)):
 if group==32 and code==254:continue
 for rep in range(2):
  n+=1;ctx=bytearray(rng.randbytes(32));ctx[4:8]=BUF.to_bytes(4,'little');buf=rng.randbytes(64);setup=bytearray(rng.randbytes(8));setup[0]=group|flags;setup[1]=code;setup[6:8]=wlen.to_bytes(2,'little')
  m=dict(enumerate(ctx,CTX))|dict(enumerate(buf,BUF))|dict(enumerate(setup,SETUP));expected=dict(m)
  if (group==0 and code in (0,11))or(group==32 and code==255):expected[CTX+1]=0
  elif group==0 and code==10:
   expected[CTX+1]=1;expected.update(b.d.write(CTX+2,2,min(wlen,1)));expected.update(b.d.write(CTX+8,4,BUF));expected[CTX+21]=int(wlen>1)
   if wlen:expected[BUF]=0
  delta={k:v for k,v in expected.items()if v!=m[k]}
  try:o,ot,orr,of=b.run(ROOT,False,True,(CTX,SETUP),5,n,1,m);c,ct,cr,cf=b.run(ROOT,True,True,(CTX,SETUP),5,n,1,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=c or o[0]!=(0,)or o[1]!=delta:
   if len(bad)<16:bad.append(dict(group=group,code=code,wlen=wlen,flags=flags,stock=o,candidate=c,expected=delta))
   continue
  good+=1
  for owner,p in of:paths[owner].add(p)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='complete bounded standard/class RAM-only setup dispatch excluding hardware class request254; actual verified EP0 stage closure')
(D/'usb-class-control-report.json').write_text(json.dumps(report,indent=2));print(n,good,{hex(k):len(v)for k,v in paths.items()},refs,bad[:1]);assert not bad and not refs
