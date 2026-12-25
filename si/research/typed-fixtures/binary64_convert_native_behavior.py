"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass204';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
anchors={'native_clz64':CLZ,'native_normalize_subnormal':NORM,'native_normalize_subnormal_mul':NORMM,'native_fixdfsi':FIX,'native_fixunsdfsi':UFIX,'native_floatsidf':FROM,'native_floatunsidf':UFROM,'from_u32':0x1e3cc00}
P=D/'binary64_convert_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (CLZ,NORM,NORMM,FIX,UFIX,FROM,UFROM):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified math dependency '+hex(a)))
# Archived decoder confirms subc carry=1 means no borrow, addc carry-in is
# previous carry. Only immediately adjacent, decoded add/sub instructions
# may establish carry; unknown instruction before reader refuses.
olddecode=b.decode
@functools.lru_cache(maxsize=131072)
def decode(blob,off):
 try:return olddecode(blob,off)
 except b.Refusal as ex:
  if not str(ex).startswith('special/control r')or ' = psr' not in str(ex):raise
  i,v,n,t=b.d.dec.decode(blob,off);assert i.id=='mov.r_sr' and v['s']==5 and n==4;return i.id,v,n,t,False
b.decode=decode
src=inspect.getsource(b.execute);point='    if depth>8:raise Refusal(\'call depth\')';assert src.count(point)==1;src=src.replace(point,point+'\n    carry=None')
point='            direct=regop(s,R)';assert src.count(point)==1
special='''            if re.fullmatch(r'r\\d+ = psr',s):
                if compiled or root not in (0x1e13c56,0x1e1407a) or carry is None:raise Refusal('unproved PSR carry read')
                rd=int(s.split()[0][1:]);_,_,_,following,_=decode(blob,nxt)
                if following!=f'if ((r{rd} & 0x2) == 0) {{':raise Refusal('PSR non-carry consumer')
                R[rd]=carry<<1;pc=nxt;continue
            match=re.fullmatch(r'r(\\d+) = r(\\d+) ([+-]) r(\\d+) ([+-]) (!?c)',s)
            if match:
                if carry is None:raise Refusal('unknown prior arithmetic carry')
                dst,a,sign,z,sign2,flag=match.groups();dst,a,z=map(int,(dst,a,z));x,y=R[a],R[z]
                if sign==sign2=='+' and flag=='c':value=x+y+carry;carry=int(value>0xffffffff)
                elif sign==sign2=='-' and flag=='!c':value=x-y-(1-carry);carry=int(value>=0)
                else:raise Refusal('unproved carry operation')
                R[dst]=value&0xffffffff;pc=nxt;continue
            match=re.fullmatch(r'r(\\d+) = r(\\d+) ([+-]) (r\\d+|-?0x[0-9a-fA-F]+|-?\\d+)',s)
            if match:
                dst,a,sign,z=match.groups();x=R[int(a)];y=R[int(z[1:])]if z.startswith('r')else int(z,0)&0xffffffff
                carry=int(x+y>0xffffffff)if sign=='+'else int(x>=y)
            else:
                # The tested carry uses are immediately following known
                # arithmetic or PSR read; do not assume other flag effects.
                carry=None
'''
src=src.replace(point,special+point);exec(src,b.__dict__)
rng=random.Random(2045);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
mask=0xffffffffffffffff
clz=lambda x:64-x.bit_length() if x else 32
def check(root,args,m,expect,delta,ret):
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
vals={0,1,2,3,0xffffffff,0x100000000,0x100000001,mask,*[1<<i for i in range(64)],*[rng.getrandbits(64)for i in range(256)]}
for x in sorted(vals):check(CLZ,(x&0xffffffff,x>>32),{},(clz(x),),{},1)
for root in (NORM,NORMM):
 for x in sorted({0,1,2,3,*[1<<i for i in range(52)],*[rng.randrange(1<<52)for _ in range(256)]}):
  m=b.d.write(BUF,4,x&0xffffffff)|b.d.write(BUF+4,4,x>>32);v=(x<<(clz(x)-11))&mask;exp=b.d.write(BUF,4,v&0xffffffff)|b.d.write(BUF+4,4,v>>32);check(root,(BUF,),m,((12-clz(x))&0xffffffff,),{k:v for k,v in exp.items()if v!=m[k]},1)
for root in (FIX,UFIX):
 for sign,e,mant in itertools.product((0,1),(0,1,1022,1023,1024,1030,1045,1053,1054,1055,2046,2047),(0,1,1<<51,(1<<52)-1)):
  x=(sign<<63)|(e<<52)|mant;exp=e-1023
  if root==FIX:
   v=0 if exp<0 else (0x80000000 if sign else 0x7fffffff)if exp>=32 else (((1<<52)|mant)>>(52-exp))*(-1 if sign else 1)&0xffffffff
  else:v=0 if sign or exp<0 else 0xffffffff if exp>31 else ((1<<52)|mant)>>(52-exp)
  check(root,(x&0xffffffff,x>>32),{},(v,),{},1)
for root in (FROM,UFROM):
 for x in sorted({0,1,2,3,0x7fffffff,0x80000000,0xffffffff,*[1<<i for i in range(32)],*[rng.getrandbits(32)for _ in range(256)]}):
  z=x-(1<<32)if root==FROM and x>>31 else x;v=int.from_bytes(struct.pack('<d',float(z)),'little');check(root,(x,),{},(v&0xffffffff,v>>32),{},2)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='pure binary64 integer conversions and subnormal normalization; archived carry/borrow instruction semantics only, no hardware or compiler runtime float helper')
(D/'binary64-convert-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
