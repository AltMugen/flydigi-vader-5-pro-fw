"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass206';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
ROOT=0x1e1c998;anchors={'address_checkword':ROOT}
P=D/'address_code_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (ROOT,):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

rng=random.Random(2067);bad=[];refs=collections.Counter();paths=set();good=0;n=0
for lap in sorted({0,1,2,0x7fffff,0x800000,0xffffff,*[1<<i for i in range(24)],*[rng.randrange(1<<24)for _ in range(768)]}):
 n+=1;addr=0x600100;out=0x600200
 a=lap.to_bytes(3,'little')+rng.getrandbits(24).to_bytes(3,'little')
 m={addr+i:v for i,v in enumerate(a)}|{out+i:rng.randrange(256)for i in range(5)}
 # Independent polynomial division as repeated leading-term cancellation.
 value=((lap|(0x13000000 if lap&(1<<23) else 0x2c000000))<<34)^0x83848d9400000000
 while value.bit_length()>34:value^=0x585713da9<<(value.bit_length()-35)
 result=(value^0x2bbcc54fc).to_bytes(5,'little')
 expected={out+i:v for i,v in enumerate(result)if m[out+i]!=v}
 try:o,ot,orr,of=b.run(ROOT,False,True,(out,addr),5,n,0,m);c,ct,cr,cf=b.run(ROOT,True,True,(out,addr),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[1]!=expected:
  if len(bad)<16:bad.append(dict(lap=lap,stock=o,compiled=c,expected=expected))
  continue
 good+=1;paths.update(p for r,p in of)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(ROOT):sorted(paths)},source_objects=meta,scope='pure address-derived polynomial checkword in RAM, no transmitter, pairing, encryption or hardware')
(D/'address-code-report.json').write_text(json.dumps(report,indent=2));print(n,good,len(paths),refs,bad[:2]);assert not bad and not refs
