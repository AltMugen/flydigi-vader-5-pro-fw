"""Pure binary64 conversion and mantissa normalization, actual original
and compiler source. Explicit ISA carry/borrow model only for the proven
conversion roots; no privileged/device instruction is executed physically."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass206';CLZ=0x1e13c56;NORM=0x1e13c74;NORMM=0x1e1407a;FIX=0x1e13f6a;UFIX=0x1e13fbe;FROM=0x1e13ffa;UFROM=0x1e14046;BUF=0x600100
GUARD=0x1e0d2e4;CEIL=0x1e0e068;anchors={'calibration_above_threshold':GUARD,'clock_ceil_units':CEIL,'calibration_base':29456,'clock_state':70944}
P=D/'calibration_compare_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (GUARD,CEIL):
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


rng=random.Random(2064);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,expect):
 global n
 n+=1
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,len(expect),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,len(expect),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1] or o[0]!=expect:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o,compiled=c,expected=expect))
  return
 counts[(hex(root),'matched')]+=1
 for r,p in of:paths[r].add(p)
for flag,percent in itertools.product(range(4),(0,1,25,50,100,255)):
 for k in range(32):
  thresholds=[rng.getrandbits(32)for _ in range(6)]
  i=(flag>>1)&1
  limit=(thresholds[i*3]+((thresholds[i*3+1]*percent)&0xffffffff)//100)&0xffffffff
  for value in (0,limit,max(0,limit-1),min(0xffffffff,limit+1),0xffffffff):
   m={29456+5364:percent,29456+5365:flag}|b.d.write(29456+5360,4,value)
   for j,w in enumerate(thresholds):m.update(b.d.write(29456+5000+4*j,4,w))
   check(GUARD,(),m,(int(value>limit),))
for x,y in list(itertools.product((0,1,2,1000,999999,1000000,1000001,0xffffffff),repeat=2))+[(rng.getrandbits(32),rng.getrandbits(32))for _ in range(256)]:
 v=(x*y+999999)//1000000;check(CEIL,(x,),b.d.write(70944+328,4,y),(v&0xffffffff,v>>32))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='pure software RAM calibration comparison and ceiling clock-unit conversion, no hardware')
(D/'calibration-compare-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
