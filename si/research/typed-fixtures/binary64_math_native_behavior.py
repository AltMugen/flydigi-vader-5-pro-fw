"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass205';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
ADD=0x1e13c96;MUL=0x1e140b0;anchors={'native_adddf3':ADD,'native_muldf3':MUL,'unpack':0x1e3cc00,'pack':0x1e3ce00,'shift_sticky':0x1e3d000}
P=D/'binary64_math_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (CLZ,NORM,NORMM,ADD,MUL):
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
special=r'''            if re.fullmatch(r'r\d+ = psr',s):
                if carry is None:raise Refusal('unproved PSR carry read')
                rd=int(s.split()[0][1:]);_,_,_,following,_=decode(blob,nxt)
                if not re.search(r'\(\(r'+str(rd)+r' & (?:0x)?2\)',following):
                    # Some exact sites preserve PSR before extracting only bit1.
                    at=nxt;ok=False
                    for j in range(3):
                        _,_,length,t,_=decode(blob,at);at+=length
                        if re.search(r'\(\(r'+str(rd)+r' & (?:0x)?2\)',t) or f'sextra(r{rd}, p:1, l:1)' in t:ok=True;break
                        if re.search(r'\br'+str(rd)+r'\b',t):break
                    if not ok:raise Refusal('PSR non-carry consumer')
                R[rd]=carry<<1;pc=nxt;continue
            match=re.fullmatch(r'r(\d+) = r(\d+) ([+-]) r(\d+) ([+-]) (!?c)',s)
            if match:
                if carry is None:raise Refusal('unknown prior arithmetic carry')
                dst,a,sign,z,sign2,flag=match.groups();dst,a,z=map(int,(dst,a,z));x,y=R[a],R[z]
                if sign==sign2=='+' and flag=='c':value=x+y+carry;carry=int(value>0xffffffff)
                elif sign==sign2=='-' and flag=='!c':value=x-y-(1-carry);carry=int(value>=0)
                else:raise Refusal('unproved carry operation')
                R[dst]=value&0xffffffff;pc=nxt;continue
            match=re.fullmatch(r'r(\d+) = sextra\(r(\d+), p:1, l:1\)',s)
            if match:
                rd,rs=map(int,match.groups());R[rd]=0xffffffff if R[rs]&2 else 0;pc=nxt;carry=None;continue
            plus=re.fullmatch(r'r(\d+) ([+-])= (.+)',s)
            arith=f'r{plus[1]} = r{plus[1]} {plus[2]} {plus[3]}' if plus else s
            match=re.fullmatch(r'r(\d+) = r(\d+) ([+-]) (r\d+|-?0x[0-9a-fA-F]+|-?\d+)',arith)
            if match:
                dst,a,sign,z=match.groups();x=R[int(a)];y=R[int(z[1:])]if z.startswith('r')else int(z,0)&0xffffffff
                carry=int(x+y>0xffffffff)if sign=='+'else int(x>=y)
            else:
                # The tested carry uses are immediately following known
                # arithmetic or PSR read; do not assume other flag effects.
                if iid!='mov.rr':carry=None
'''
src=src.replace(point,special+point);exec(src,b.__dict__)

rng=random.Random(205);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set)
mask=0xffffffffffffffff
def floats(v):return struct.unpack('<d',struct.pack('<Q',v))[0]
def bits(v):return struct.unpack('<Q',struct.pack('<d',v))[0]
vals=[0,1,2,3,0xfffffffffffff,0x10000000000000,0x10000000000001,0x3ff0000000000000,0x3ff0000000000001,0x3ff8000000000000,0x4000000000000000,0x7fefffffffffffff]
vals += [v|(1<<63) for v in vals]
vals += [0x7ff0000000000000,0xfff0000000000000,0x7ff0000000000001,0x7ff8000000000003,0xfff8000000000010,0x7fffffffffffffff]
pairs=list(itertools.product(vals,repeat=2))
# Adversarial alignment/rounding around the normal/subnormal threshold,
# tie parity, near cancellation and overflow, with signed combinations.
for e in (1,2,52,53,1022,1023,1024,1999,2045,2046):
 for d in (0,1,2,51,52,53,54,55):
  if e<d+1:continue
  for m in (0,1,(1<<52)-1):
   x=(e<<52)|m;y=((e-d)<<52)
   pairs.extend(((x,y),(x,y|(1<<63))))
def oracle(root,x,y):
 sign=1<<63;inf=0x7ff0000000000000;quiet=1<<51;frac=(1<<52)-1
 ax=x&~sign;ay=y&~sign
 if ax>inf:return x|quiet
 if ay>inf:return y|quiet
 if ax==inf or ay==inf:
  if root==ADD:
   return inf|quiet if ax==ay==inf and (x^y)&sign else x if ax==inf else y
  return inf|quiet if ax==0 or ay==0 else inf|((x^y)&sign)
 def split(v):
  e=(v>>52)&2047;m=v&frac
  return ((m|(1<<52)) if e else m),(e-1023-52) if e else -1074
 m,e=split(x);n,f=split(y)
 if root==MUL:z=m*n;k=e+f;s=(x^y)&sign
 else:
  k=min(e,f);z=((-m if x&sign else m)<<(e-k))+((-n if y&sign else n)<<(f-k));s=sign if z<0 else 0
  if z==0:return x&y&sign
  z=abs(z)
 if not z:return s
 high=z.bit_length()-1+k
 unit=max(-1074,high-52)
 sh=unit-k
 if sh>0:
  q,rem=divmod(z,1<<sh);half=1<<(sh-1)
  z=q+(rem>half or (rem==half and q&1))
 else:z<<=-sh
 if z>=1<<53:z>>=1;unit+=1
 if unit+52>1023:return s|inf
 if z<1<<52:return s|z
 return s|((unit+52+1023)<<52)|(z&frac)
for n in range(512):
 x=rng.getrandbits(64);y=rng.getrandbits(64)
 if ((x>>52)&2047)==2047 or ((y>>52)&2047)==2047:continue
 pairs.append((x,y))
pairs=sorted(set(pairs))
for root in (ADD,MUL):
 for i,(x,y) in enumerate(pairs):
  args=(x&0xffffffff,x>>32,y&0xffffffff,y>>32);v=oracle(root,x,y);assert ((x&0x7ff0000000000000)==0x7ff0000000000000 or (y&0x7ff0000000000000)==0x7ff0000000000000) or v==bits(floats(x)+floats(y) if root==ADD else floats(x)*floats(y));expect=(v&0xffffffff,v>>32)
  outcomes=[];of=None
  for compiled in (False,True):
   try:o,ot,orr,p=b.run(root,compiled,True,args,5,i,2,{});outcomes.append(o);of=p if not compiled else of
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),compiled,str(ex))]+=1;outcomes.append(None)
  if None in outcomes:continue
  if outcomes[0]!=outcomes[1] or outcomes[0][0]!=expect:
   counts[(hex(root),'mismatch')]+=1
   if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=outcomes[0],compiled=outcomes[1],expected=expect))
   continue
  counts[(hex(root),'matched')]+=1
  for r,p in of:paths[r].add(p)
report=dict(tests=2*len(pairs),counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='IEEE754 binary64 add/mul, independent unbounded integer rounding oracle and host floating cross-check for finite; stock NaN/Inf precedence; no hardware')
(D/'binary64-math-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:2])

assert not bad and not refs
