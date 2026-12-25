"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass212';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
ROOT=0x1e03a96;POST=0x1e2a1f8;G=29456;NAME=31548312;anchors={'native_charging_event':ROOT,'game':G,'otg_event_name':NAME,'capture_otg_event':POST,'emit_otg':0x1e3cc00,'put32':0x1e3cd00}
P=D/'charging_event_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (ROOT,):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
pc=0x1e03abe-ROOT;start=pc+2
entries={start+i:stock[ROOT].blob[start+i:start+i+1]for i in range(6)}
assert all(start+2*v[0]in stock[ROOT].allowed for v in entries.values())
stock[ROOT].tables[pc]=entries
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

capture=[];execute=b.execute
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==POST:
  if not M.stack(R[0]):raise b.Refusal('unqualified OTG event frame')
  capture.append(bytes(M.getbyte(R[0]+i)for i in range(20)).hex());return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs
rng=random.Random(2123);n=0;good=0;paths=set();bad=[];refs=collections.Counter()
for kind,tag,code in itertools.product((0,4,255),(0,0x43484700,0x4f544700),(0,1,2,3,4,5,6,127,255)):
 for rep in range(16):
  n+=1;event=0x600100;payload=bytearray(rng.randbytes(20));payload[0]=kind;payload[4:8]=tag.to_bytes(4,'little');payload[8]=code
  init=rng.getrandbits(32);m=dict(enumerate(payload,event))|b.d.write(G+336,4,init);expected={};want=[]
  if kind==4 and tag==0x43484700:
   state=(1,2,4,3,5,6)[code]if code<6 else 7
   expected={k:v for k,v in b.d.write(G+336,4,state).items()if v!=m[k]}
   if code in (3,4):
    q=bytearray(20);q[0]=4;q[4:8]=(0x4f544700).to_bytes(4,'little');q[8]=3 if code==3 else 2;q[12:16]=NAME.to_bytes(4,'little');want=[q.hex()]
  args=(rng.getrandbits(32),event)
  try:
   capture.clear();o,ot,orr,of=b.run(ROOT,False,True,args,5,n,1,m);a=capture[:]
   capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,args,5,n,1,m);z=capture[:]
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=c or o[0]!=(0,)or o[1]!=expected or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(kind=kind,tag=tag,code=code,stock=o,candidate=c,expected=expected,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1;paths.update(p for f,p in of)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(ROOT):sorted(paths)},source_objects=meta,scope='complete charge event translation, exact OTG event intent and RAM state; no power/lighting effect, real event delivery or hardware')
(D/'charging-event-report.json').write_text(json.dumps(report,indent=2));print(n,good,len(paths),refs,bad[:1]);assert not bad and not refs
