"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass206';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
ABS=0x1e139fc;CMP=0x1e13a02;MOVE=0x1e13a3a;STRCMP=0x1e13b3c;COPY=0x1e13bdc;CHR=0x1e13b28;anchors={'native_abs32':ABS,'native_memcmp':CMP,'native_memmove':MOVE,'native_strcmp':STRCMP,'native_strcpy':COPY,'native_strchr':CHR}
P=D/'memory_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (ABS,CMP,MOVE,STRCMP,COPY,CHR):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))

# Actual decoder supports predicated decrement-and-branch; apply its exact
# register decrement before testing, no assumptions about other flag bits.
import inspect
s=inspect.getsource(b.execute)
point='            k=d.parse(s)'
assert s.count(point)==1
s=s.replace(point,"            dec=re.fullmatch(r'if \\(--r(\\d+) != 0\\) goto (-?\\d+)',s)\n            if dec:\n                r=int(dec[1]);R[r]=(R[r]-1)&0xffffffff\n                pc=nxt+(int(dec[2]) if R[r] else 0);continue\n"+point)
exec(s,b.__dict__)
oldreg=b.regop
def regop(t,R):
 m=re.fullmatch(r"r(\d+) = abs\(r(\d+)\)",t)
 if m:return {int(m[1]):abs(b.signed(R[int(m[2])],32))&0xffffffff},{}
 return oldreg(t,R)
b.regop=regop
rng=random.Random(206);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,expect,delta):
 global n
 n+=1
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,1,m);c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or o[0]!=(expect&0xffffffff,):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=expect,expected_delta=delta))
  return
 counts[(hex(root),'matched')]+=1
 for r,p in of:paths[r].add(p)
for x in [0,1,2,0xffffffff,0x80000000,0x7fffffff,*[rng.getrandbits(32)for _ in range(256)]]:check(ABS,(x,),{},abs(b.signed(x,32))&0xffffffff,{})
for oa,ob,L,mode in itertools.product(range(4),range(4),(0,1,2,3,4,5,7,8,9,16,31,64),(0,1,2)):
 a=0x600100+oa;c=0x600200+ob
 x=bytearray(rng.randrange(1,256)for i in range(L));y=x.copy()
 if L and mode:y[0 if mode==1 else L-1]^=255
 m={a+i:v for i,v in enumerate(x+b'\0'*8)}|{c+i:v for i,v in enumerate(y+b'\0'*8)}
 diff=next((m[a+i]-m[c+i]for i in range(L)if m[a+i]!=m[c+i]),0)
 check(CMP,(a,c,L),m,diff,{})
 diff=0
 for i in range(L+1):
  diff=m[a+i]-m[c+i]
  if diff or not m[a+i]:break
 check(STRCMP,(a,c),m,diff,{})
 check(COPY,(c,a),m,c,{c+i:m[a+i]for i in range(L+1)if m[a+i]!=m[c+i]})
 if mode==0:
  for target in (0,0x1ff, x[-1] if L else 7):
   loc=next((a+i for i in range(L+1) if m[a+i]==(target&255)),0);check(CHR,(a,target),m,loc,{})
for off,diff,L in itertools.product(range(4),(-16,-4,-1,0,1,4,16),(0,1,2,3,4,7,8,12,16,32,64,96)):
 a=0x600300+off;c=a+diff;m={0x600200+i:rng.randrange(256)for i in range(512)}
 check(MOVE,(c,a,L),m,c,{c+i:m[a+i]for i in range(L)if m[c+i]!=m[a+i]})
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={name:dict(address=hex(addr),bytes=len(programs[addr].blob),sha256=digest(programs[addr].blob)) for name,addr in anchors.items() if programs[addr].blob==stock[addr].blob},scope='bounded valid RAM buffers; compares output and return, not original optimized read-ahead; no peripheral or actual device; REP count-register overwrite remains refused')
(D/'memory-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:2]);assert not bad
