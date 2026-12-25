"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass208';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
R39=0x1e0f594;R23=0x1e0f62e;ALLOC=0x1e2e53e;FREE=0x1e2e340;SEND=0x1e184dc;G=29456;anchors={'native_packet39':R39,'native_packet23':R23,'build':0x1e3cc00,'app_state':G,'fixture_alloc':ALLOC,'fixture_free':FREE,'capture_packet_intent':SEND}
P=D/'packet_builder_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (R39,R23):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

# Explicit fixture allocation order and exact packet intent. No allocator
# behavior or transmission is asserted here. No callback executes for real.
COPY=0x600400;PACKET=0x600800;PAYLOAD=0x600100
capture=[];active=set();oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==ALLOC:
  if R[0]!=512 or len(active)>=2:raise b.Refusal('unqualified allocator argument')
  addr=COPY if not active else PACKET
  active.add(addr);capture.append(('alloc',R[0],addr));R[0]=addr;R.invalid.update((1,2,3));return True
 if t==FREE:
  addr=R[0]
  if addr not in active:raise b.Refusal('unqualified free')
  active.remove(addr);capture.append(('free',addr));R.invalid.update((0,1,2,3));return True
 if t==SEND:
  if R[0]!=PACKET+1 or not 10<=R[1]<=258 or PACKET not in active:raise b.Refusal('unqualified packet intent')
  capture.append(('packet',bytes(M.getbyte(R[0]+i)for i in range(R[1])).hex()));R.invalid.update((0,1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(208);n=0;good=0;bad=[];refs=collections.Counter();paths=collections.defaultdict(set)
for root,enabled,length in itertools.product((R39,R23),(0,1,255),(0,1,2,3,7,8,15,16,31,32,63,64,127,128,247,248)):
 for rep in range(8):
  n+=1;g=bytearray(rng.randbytes(640));g[468]=enabled;payload=rng.randbytes(length);copy=rng.randbytes(512);packet=rng.randbytes(512)
  m=dict(enumerate(g,G))|dict(enumerate(payload,PAYLOAD))|dict(enumerate(copy,COPY))|dict(enumerate(packet,PACKET))
  expected={COPY+i:v for i,v in enumerate(payload)if v!=copy[i]};want=[('alloc',512,COPY),('alloc',512,PACKET)]
  if root==R23 or enabled:
   body=bytes((2,g[194],g[195]|32,length+7,0,length+3,0,g[204],g[205],27,39 if root==R39 else 23,0))+payload
   expected.update({PACKET+i:v for i,v in enumerate(body)if v!=packet[i]});want.append(('packet',body[1:-1].hex()))
  if root==R23 or enabled:want.append(('free',PACKET))
  want.append(('free',COPY));remaining={PACKET}if root==R39 and not enabled else set()
  try:
   active.clear();capture.clear();o,ot,orr,of=b.run(root,False,True,(PAYLOAD,length),5,n,1,m);a=capture[:];assert active==remaining
   active.clear();capture.clear();c,ct,cr,cf=b.run(root,True,True,(PAYLOAD,length),5,n,1,m);z=capture[:];assert active==remaining
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;continue
  if o!=c or o[0]!=(0,)or o[1]!=expected or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(root=hex(root),enabled=enabled,length=length,original=o,candidate=c,expected=expected,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1
  for owner,p in of:paths[owner].add(p)
report=dict(tests=n,matched=good,refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='complete bounded valid non-null allocation success path; exact independent transmitted slice and RAM buffer, observed disabled branch leaves second allocation without free intent (preserved); synthetic alloc/free intents, no actual transport')
(D/'packet-builder-report.json').write_text(json.dumps(report,indent=2));print(n,good,{hex(k):len(v)for k,v in paths.items()},refs,bad[:1]);assert not bad and not refs
