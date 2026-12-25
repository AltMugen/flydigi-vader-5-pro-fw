"""Pure native clock selection/divider and ceil(log2) arithmetic. RAM
parameters and immutable tables only; no physical clock configuration."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass204';PRE=0x1e2ed4c;LIMIT=0x1e2ed88;CHOOSE=0x1e2edc8;DIV=0x1e2ee3e;SYS=0x1e2ee5a;BUS=0x1e2ee74;NK=0x1e0cbf6;TABLE=24900;IDX=72092;CONST=31540592
anchors={'stock_clock_limits':TABLE,'stock_clock_constants':CONST,'stock_voltage_gate':72088,'stock_voltage_index':IDX,'stock_pll_source':72080,'stock_pll_index':72084,'stock_pll_div':72064,'stock_aux_div':72068,'stock_peripheral_div':72076,'stock_bus_div':72072,'stock_pll_choice':72060,'stock_pll_actual':72096,'stock_bus_actual':72100,'stock_peripheral_actual':72104,'clock_voltage_pre_native':PRE,'clock_pll_limit_native':LIMIT,'clock_pll_choose_native':CHOOSE,'clock_divider_limit_native':DIV,'clock_sys_divider_native':SYS,'clock_bus_dividers_native':BUS,'lowpower_nk_native':NK}
P=D/'clock_math_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst[addr]))
stock={}
for root in programs:
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))
old=b.regop
def regop(s,R):
 m=re.fullmatch(r'r(\d+) = umax\(r(\d+), r(\d+)\)',s)
 if m:d,x,y=map(int,m.groups());return {d:max(R[x],R[y])},{}
 return old(s,R)
b.regop=regop
R=lambda m,a,n=4:sum(m[a+i]<<(8*i)for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(a,n,v&((1<<(8*n))-1)))
source_freq=[int.from_bytes(b.a.read(CONST+1296+4*i,4),'little')for i in range(4)];source_div=[b.a.read(CONST+68+i,1)[0]for i in range(4)];source_post=[b.a.read(CONST+72+i,1)[0]for i in range(4)];assert all(source_div)and all(source_post)
choices=[f//a//z for f in source_freq for a in source_div for z in source_post]
def divider(f,cap,maxv):
 for i in range(maxv+1):
  if f//(i+1)<=cap:return i
 assert maxv<255;return maxv+1
def model(m,root,args):
 f=args[0];idx=m[IDX];row=TABLE+idx*20;values=[R(m,row+4*i)for i in range(5)];maximum,syscap,periph,target,_=values
 if root==PRE:
  sel=3
  if m[72088]:
   for i in range(4):
    if R(m,TABLE+4+i*20)>=f:sel=i;break
  W(m,IDX,sel,1);return None
 if root==LIMIT:
  if maximum<f or syscap<f:return 0xffffffff
  v=min(max(target,f),maximum);return ((v//f)*f)&0xffffffff
 if root==CHOOSE:
  for i,s in enumerate(source_freq):
   for j,a in enumerate(source_div):
    for k,z in enumerate(source_post):
     if s//a//z==f:W(m,72080,i,1);W(m,72084,4*j+k,1);W(m,72060,f);return f
  W(m,72060,0xffffffff);return 0xffffffff
 if root==DIV:return divider(*args)
 if root==SYS:return divider(f,syscap,255)
 if root==NK:return min(15,(f-1).bit_length())if f>1 else 0
 sys=args[1];d=divider(f,maximum,7);W(m,72064,d,1);f//=d+1;W(m,72096,f);d=divider(f,target,255);W(m,72068,d,1);raw=f//sys;bus=(raw+255)&255 if raw&255 else 0;bus=max(bus,divider(f,syscap,255));W(m,72072,bus,2);f//=bus+1;W(m,72100,f);d=divider(f,periph,7);W(m,72076,d,1);W(m,72104,f//(d+1));return None
rng=random.Random(204);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for root in (PRE,LIMIT,CHOOSE,DIV,SYS,BUS,NK):
 for i in range(640):
  n+=1;m={}
  for j in range(4):
   for k in range(5):W(m,TABLE+20*j+4*k,rng.randrange(10000000,400000000))
  for a in range(72060,72116,4):W(m,a,rng.getrandbits(32))
  W(m,IDX,i%4,1);W(m,72088,i&1,1);v=rng.choice((1,100000000,192000000,0xffffffff,rng.randrange(1,400000000)))
  if root==CHOOSE:args=(choices[i%64] if i&1 else rng.getrandbits(32),)
  elif root==DIV:args=(rng.getrandbits(32),rng.getrandbits(32),rng.randrange(8))
  elif root==SYS:args=(rng.randrange(0,400000000),)
  elif root==BUS:args=(rng.choice(choices),rng.randrange(1000000,200000000))
  elif root==NK:args=((0,1,2,3,32767,32768,32769,65535,0xffffffff,1<<(i%32),rng.getrandbits(32))[i%11],)
  else:args=(v,)
  exp=dict(m);want=model(exp,root,args);delta={k:v for k,v in exp.items()if v!=m[k]}
  try:o,ot,orr,of=b.run(root,False,True,args,5,n,want is not None,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,want is not None,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;continue
  if o!=c or o[1]!=delta or want is not None and o[0]!=(want,):
   counts[(hex(root),'mismatch')]+=1
   if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=delta,expected_return=want))
   continue
  counts[(hex(root),'matched')]+=1
  for r,p in of:paths[r].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='pure clock selection/divider and lowpower ceil(log2) software math, initialized synthetic RAM only; no PLL/register or real clock configuration')
(D/'clock-math-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
