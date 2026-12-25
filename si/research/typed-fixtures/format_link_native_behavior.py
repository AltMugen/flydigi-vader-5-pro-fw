"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass207';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
FMT=0x1e0e63e;RING=0x1e21ddc;SET=0x1e21e32;anchors={'native_format_size':FMT,'native_all_ready':RING,'native_set_signed27':SET,'busy_a':20316,'busy_b':20324,'links':70440,'digits2':0x1e3cc00}
programs={};meta={}
for filename in ('format_size_native.o','link_predicate_native.o'):
 P=D/filename;E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (FMT,RING,SET):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
# Twelve stock TBB entries independently bounded by preceding unsigned
# r4 <= 11 guard after subtract 'A'; every target is an actual CFG instruction.
pc=0x1e0e666-FMT;tab=stock[FMT].blob[pc+2:pc+14]
assert len(tab)==12 and all(pc+2+2*v in stock[FMT].allowed for v in tab)
stock[FMT].tables[pc]={pc+2+i:bytes([v]) for i,v in enumerate(tab)}
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

rng=random.Random(207);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,expect,delta={},ret=1):
 global n
 n+=1
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,ret,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or o[0]!=expect:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=expect,expected_delta=delta))
  return
 counts[(hex(root),'matched')]+=1
 for r,p in of:paths[r].add(p)
check(FMT,(0,0),{},(0,))
tokens=['1','2','3','4','A','B','C001','C255','C999','D','E','F','G','H','I','J','K','L','l','b01','b12','c00','c99','!','z']
formats=[[], *[[t]for t in tokens],*[[a,b]for a in tokens for b in tokens]]
formats += [[rng.choice(tokens)for _ in range(rng.randrange(1,12))]for _ in range(512)]
for seq in formats:
 addr=0x600100;argv=0x600200;args=[rng.getrandbits(32)for _ in range(256)]
 m={addr+i:v for i,v in enumerate(''.join(seq).encode()+b'\0')}
 for i,v in enumerate(args):m.update(b.d.write(argv+4*i,4,v))
 total=0;j=0
 for t in seq:
  if t in '1234':total+=int(t);j+=1
  elif t=='A':total+=6;j+=1
  elif t=='B':j+=1
  elif t=='H':total+=2;j+=1
  elif t[0]=='C' or t[0]=='c':total+=int(t[1:]);j+=1
  elif t=='L':total+=args[j];j+=1
  elif t=='l':total+=args[j]+1;j+=1
  elif t[0]=='b':total=int(t[1:]);j+=total
 check(FMT,(addr,argv),m,(total&0xffffffff,))
for busy,nn in itertools.product(range(4),range(9)):
 for k in range(24):
  head=70440;nodes=[0x600400+i*256 for i in range(nn)]
  m=b.d.write(20316,4,busy&1)|b.d.write(20324,4,busy&2)|b.d.write(head,4,nodes[0]if nn else head)
  count=ready=0
  for i,node in enumerate(nodes):
   present=bool(rng.randrange(2));f=rng.randrange(256)
   m.update(b.d.write(node,4,nodes[i+1]if i+1<nn else head));m.update(b.d.write(node+228,4,0x601800 if present else 0));m[node+43]=f
   count+=present;ready+=present and bool(f&2)
  check(RING,(),m,(int(not busy and count>0 and count==ready),))
for x in [0,1,0x07ffffff,0x08000000,0x7fffffff,0x80000000,0xf8000000,0xffffffff,*[rng.getrandbits(32)for _ in range(512)]]:
 addr=0x600100;m=b.d.write(addr+48,4,rng.getrandbits(32));v=(x&0x07ffffff)|(0xf8000000 if x&0x80000000 else 0)
 check(SET,(addr,x),m,(),{k:v for k,v in b.d.write(addr+48,4,v).items()if v!=m[k]},0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob)) for name,addr in anchors.items()if addr in stock and addr in programs and programs[addr].blob==stock[addr].blob},scope='valid format descriptors, initialized finite link ring, packed RAM field only; no hardware or real radio/transmission')
(D/'format-link-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
