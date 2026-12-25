"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass208';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
AUX=0x1e20b36;ROOT=0x1e0fba0;BASE=31541060;CALL=0x1e17c10;G=29456;anchors={'native_link_event':ROOT,'app_state':G,'descriptors':BASE,'capture_command_intent':CALL,'link_aux':19800,'secondary_state':10592}
P=D/'link_event_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (ROOT,):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
pc=0x1e0fc06-ROOT;start=pc+2
entries={start+i:stock[ROOT].blob[start+i:start+i+1]for i in range(4)}
assert all(start+2*int.from_bytes(v,'little') in stock[ROOT].allowed for v in entries.values())
stock[ROOT].tables[pc]=entries
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

# Only actual descriptor formats for qualified stages, exact arity.
spec={0:(16,()),4:(144,()),6:(136,()),8:(32,()),10:(8,(0xffffffff,1073741823)),12:(120,(1,)),14:(168,()),16:(160,(511,0)),20:(184,(22,22,BASE+1695))}
format_arity={'':0,'44':2,'1':1,'1LV':3,'N':1,'3':1,'1E':2,'22111B11':8}
arities={}
for offset,args in spec.values():
 ptr=int.from_bytes(b.a.read(BASE+offset+4,4),'little')
 fmt=b.a.read(ptr,8).split(b'\0')[0].decode()
 assert format_arity[fmt]==len(args)
 arities[BASE+offset]=len(args)
for offset in (192,200,24,80,112,152,176):
 ptr=int.from_bytes(b.a.read(BASE+offset+4,4),'little');fmt=b.a.read(ptr,8).split(b'\0')[0].decode();arities[BASE+offset]=format_arity[fmt]
capture=[];oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==CALL:
  desc=R[0]
  if desc not in arities:raise b.Refusal('unqualified stage descriptor')
  argc=arities[desc];args=tuple(R[i]for i in range(1,min(4,1+argc)))
  if argc>3:args+=tuple(b.read(M,R[16]+i*4,4)for i in range(argc-3))
  if desc==BASE+176:
   ptr=args[5]
   if not M.stack(ptr):raise b.Refusal('unqualified stack address')
   args=args[:5]+(bytes(M.getbyte(ptr+i)for i in range(6)).hex(),)+args[6:]
  capture.append((desc,args))
  R[0]=0;R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom

rng=random.Random(2082);n=0;good=0;paths=set();bad=[];refs=collections.Counter()
for stage,app,secondary,status,matching,length in itertools.product((0,1,2,3,4,5,255),(0,1),(0,3),(0,8),(0,1),(0,13)):
 for rep in range(4):
  n+=1;event=0x600100;g=bytearray(rng.randbytes(1450));g[87]=stage;g[101]=app;g[64]=length;handle=rng.randrange(65536);g[194:196]=handle.to_bytes(2,'little')
  p=bytearray(rng.randbytes(8));p[3:5]=(handle if matching else handle^0xffff).to_bytes(2,'little');p[5]=status
  m=dict(enumerate(g,G))|dict(enumerate(p,event))|{10592+92:secondary};expected={};want=[]
  if ((app==1 or secondary==3)and status==8)or matching:
   if g[496]:expected[G+496]=0
  if matching and stage<=4:
   expected[G+87]=5
   for st in range(stage,5):
    if st==0:want.append((BASE+176,(160,160,0,0,0,'000000000000',7,0)))
    if st==1:want.append((BASE+184,(22,22,BASE+1695)))
    if st==2:
     q=length or 13;want.append((BASE+192,(q,q,G+1376)))
     if not length:
      expected[G+64]=13;expected.update({G+1376+i:v for i,v in enumerate(b.a.read(BASE+625,13))if v!=g[1376+i]})
    if st==3:
     want.append((BASE+200,(1,)))
     if g[436]:expected[G+436]=0
  try:
   capture.clear();o,ot,orr,of=b.run(ROOT,False,True,(event,),5,n,0,m);a=capture[:]
   capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,(event,),5,n,0,m);z=capture[:]
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=c or o[1]!=expected or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(stage=stage,original=o,candidate=c,expected=expected,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1;paths.update(p for r,p in of)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(ROOT):sorted(paths)},source_objects=meta,scope='complete bounded initialized software event and command sequence, exact descriptor/arity/arguments and RAM, no actual HCI transmission')
(D/'link-event-report.json').write_text(json.dumps(report,indent=2));print(n,good,len(paths),refs,bad[:1]);assert not bad and not refs
