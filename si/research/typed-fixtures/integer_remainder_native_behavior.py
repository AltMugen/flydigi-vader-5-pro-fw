"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass237'
EXT=0x1e2cb98;TAKE=0x1e2cbb8;INIT=0x1e2cc06;TRIM=0x1e2cc32;READ=0x1e2cc4c;DEG=0x1e2cc8c;LEFT=0x1e2ccb2;XOR=0x1e2cdee;REL=0x1e2ce34;REM=0x1e2ce60;RIGHT=0x1e2cd5a
ROOTS=dict(native_integer_extend=EXT,native_integer_take=TAKE,native_integer_arena_init=INIT,native_integer_trim=TRIM,native_integer_read16=READ,native_integer_degree=DEG,native_integer_left=LEFT,native_integer_xor=XOR,native_integer_release=REL,native_integer_remainder=REM,native_record_right_shift=RIGHT)
ARENA=0x600100;P=0x601000;Q=0x602000;PW=P+16;QW=Q+16;BUF=0x603000
programs={};stock={};meta={};direct={}
for obj in (D/'integer_pool_native.o',A/'typed-controller-pass213/integer_record_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memset':0x1127b4})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified integer dependency '+hex(a)))
# Archived hardware vectors fm1-2026-10-24-v2 rmw.xor.r explicitly
# verify word RMW and unchanged registers/flags. Admit exact observed form.
source=inspect.getsource(b.execute);pt='            k=d.parse(s)';assert source.count(pt)==1
source=source.replace(pt,"            if iid=='rmw.xor.r' and s=='[r2+0] ^= r1':\n                M.update(d.write(R[2],4,read(M,R[2],4)^R[1]));pc=nxt;continue\n"+pt)
exec(source,b.__dict__)
run_source=inspect.getsource(b.run);assert run_source.count('[3000]')==1;exec(run_source.replace('[3000]','[30000]'),b.__dict__)
rng=random.Random(2377);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,ret=None):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,int(ret is not None),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o[1]!=want or c[1]!=want or (ret is not None and (o[0]!=(ret,)or c[0]!=(ret,))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o[1]==want,candidate=c[1]==want,stock_ret=o[0],candidate_ret=c[0],ret=ret,wrong={hex(k):v for k,v in o[1].items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o[1].get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def record(p,used,words,refs=1,next_=0):
 return b.d.write(p,4,next_)|b.d.write(p+4,2,used)|b.d.write(p+6,2,14)|b.d.write(p+8,4,refs)|b.d.write(p+12,4,p+16)|{k:v for i,w in enumerate(words)for k,v in b.d.write(p+16+4*i,4,w).items()}
def arena(free,consumed=0):
 return dict(enumerate(rng.randbytes(68),ARENA))|b.d.write(ARENA+4,4,free)|b.d.write(ARENA+44,4,7)|b.d.write(ARENA+48,4,int(bool(free)))|b.d.write(ARENA+60,4,Q)|b.d.write(ARENA+64,4,consumed)
def take_model(m,free,count):
 old=int.from_bytes(bytes(m[P+4+i]for i in range(2)),'little');p=P if free else Q;e=b.d.write(p,4,0)|b.d.write(p+4,2,count)|b.d.write(p+8,4,1)|b.d.write(ARENA+44,4,8)
 if free:e.update(b.d.write(ARENA+4,4,0)|b.d.write(ARENA+48,4,0)|dict(enumerate(bytes(4*max(0,count-old)),PW+4*old)))
 else:e.update(b.d.write(p+12,4,p+16)|b.d.write(p+6,2,14)|b.d.write(ARENA+60,4,p+72)|b.d.write(ARENA+64,4,72))
 return p,e
def trim(a,n):return max(1,(sum(a[i]<<(32*i)for i in range(n)).bit_length()+31)//32)
def degree(a,n):return sum(a[i]<<(32*i)for i in range(n)).bit_length()-1 if a[n-1] else -1
def transform(a,n,shift):
 if not shift:return n
 if shift>0:
  whole=(shift-1)//32;bit=shift-32*whole;new=n+int(bool(a[n-1]>>(32-bit)))+whole;v=sum(a[i]<<(32*i)for i in range(n))<<shift
 else:
  whole=(-shift-1)//32;new=max(1,n-whole);v=sum(a[i]<<(32*i)for i in range(n))>>-shift
 for i in range(new):a[i]=(v>>(32*i))&0xffffffff
 return new if shift>0 else trim(a,new)
# Independent polynomial long division checks public bounded integer values.
for a_bits,b_bits,rep in itertools.product((8,16,24,32,40,48,64),(1,4,8,16,24,32),range(8)):
 aa=rng.getrandbits(a_bits)|(1<<(a_bits-1));bb=rng.getrandbits(b_bits)|(1<<(b_bits-1));u=(a_bits+31)//32;v=(b_bits+31)//32
 a=[(aa>>(32*i))&0xffffffff for i in range(u)]+[rng.getrandbits(32)for _ in range(14-u)];w=[(bb>>(32*i))&0xffffffff for i in range(v)]+[rng.getrandbits(32)for _ in range(14-v)]
 m=arena(0)|record(P,u,a)|record(Q,v,w)
 x=aa
 while x and x.bit_length()>=bb.bit_length():x^=bb<<(x.bit_length()-bb.bit_length())
 olddeg=bb.bit_length()-1;iterations=0
 while degree(a,u)>=olddeg:
  iterations+=1;assert iterations<70;u=trim(a,u);v=trim(w,v);shift=degree(a,u)-degree(w,v);v=transform(w,v,shift);size=max(u,v)
  for i in range(size):
   a[i]=(a[i]if i<u else 0)^(w[i]if i<v else 0)
   if i>=v:w[i]=0
  u=trim(a,size);v=size
 assert sum(a[i]<<(32*i)for i in range(u))==x
 e=b.d.write(P+4,2,u)|b.d.write(Q+4,2,v)|b.d.write(Q+8,4,0)|b.d.write(Q,4,0)|b.d.write(ARENA+4,4,Q)|b.d.write(ARENA+44,4,6)|b.d.write(ARENA+48,4,1)
 for i in range(14):e.update(b.d.write(PW+4*i,4,a[i])|b.d.write(QW+4*i,4,w[i]))
 check(REM,(ARENA,P,Q),m,e,P)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)==REM},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)!=REM},scope='Ordinary binary polynomial long division over finite synthetic public integers; actual source dependency closure, no protocol/pairing/keys/hardware.')
(D/'integer-remainder-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
