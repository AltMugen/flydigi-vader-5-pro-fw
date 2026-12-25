"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass237'
EXT=0x1e2cb98;TAKE=0x1e2cbb8;INIT=0x1e2cc06;TRIM=0x1e2cc32;READ=0x1e2cc4c;DEG=0x1e2cc8c;LEFT=0x1e2ccb2;XOR=0x1e2cdee;REL=0x1e2ce34
ROOTS=dict(native_integer_extend=EXT,native_integer_take=TAKE,native_integer_arena_init=INIT,native_integer_trim=TRIM,native_integer_read16=READ,native_integer_degree=DEG,native_integer_left=LEFT,native_integer_xor=XOR,native_integer_release=REL)
ARENA=0x600100;P=0x601000;Q=0x602000;PW=P+16;QW=Q+16;BUF=0x603000
programs={};stock={};meta={};direct={}
for obj in (D/'integer_pool_native.o',):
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
for used,target,rep in itertools.product((1,2,4,8),(1,2,4,8,14),range(32)):
 words=[rng.getrandbits(32)for _ in range(14)];m=record(P,used,words);e=b.d.write(P+4,2,target)|dict(enumerate(bytes(max(0,target-used)*4),PW+used*4));check(EXT,(P,target),m,e)
for used,shift,pattern,rep in itertools.product((1,2,4,6),(-1,0,1,7,31,32,33,63,64,65,127,128),range(3),range(20)):
 words=[rng.getrandbits(32)for _ in range(14)]
 if pattern==1:words[used-1]=0
 if pattern==2:words[used-1]=0xffffffff
 m=record(P,used,words);e={}
 if shift>0:
  whole=(shift-1)//32;bit=shift-32*whole;growth=int(bool(words[used-1]>>(32-bit)));newused=used+growth+whole
  val=sum(words[i]<<(32*i)for i in range(used))<<shift
  e=b.d.write(P+4,2,newused)|{k:v for i in range(newused)for k,v in b.d.write(PW+4*i,4,(val>>(32*i))&0xffffffff).items()}
 check(LEFT,(P,shift&0xffffffff),m,e)
for u,v,rep in itertools.product((1,2,4,8),(1,2,4,8),range(64)):
 a=[rng.getrandbits(32)for _ in range(14)];w=[rng.getrandbits(32)for _ in range(14)];m=record(P,u,a)|record(Q,v,w);size=max(u,v);e=b.d.write(P+4,2,size)|b.d.write(Q+4,2,size)
 for i in range(size):
  e.update(b.d.write(PW+4*i,4,(a[i]if i<u else 0)^(w[i]if i<v else 0)))
  if i>=v:e.update(b.d.write(QW+4*i,4,0))
 check(XOR,(P,Q),m,e,P)
for free,count,old,rep in itertools.product((0,1),(1,2,4,8,14),(1,4,8),range(32)):
 w=[rng.getrandbits(32)for _ in range(14)];m=arena(P if free else 0)|record(P,old,w)|record(Q,old,w);p,e=take_model(m,free,count);check(TAKE,(ARENA,count),m,e,p)
for rep in range(128):
 w=[rng.getrandbits(32)for _ in range(14)];m=arena(0)|record(Q,2,w)
 e=dict(enumerate(bytes(68),ARENA))|b.d.write(ARENA+8,4,Q)|b.d.write(ARENA+44,4,1)|b.d.write(ARENA+60,4,Q+72)|b.d.write(ARENA+64,4,72)|b.d.write(Q,4,0)|b.d.write(Q+4,2,2)|b.d.write(Q+6,2,14)|b.d.write(Q+8,4,2147440042)|b.d.write(Q+12,4,QW)|b.d.write(QW,4,0)|b.d.write(QW+4,4,1)
 check(INIT,(ARENA,Q),m,e,Q)
for free,old,pattern,rep in itertools.product((0,1),(1,4,8),range(3),range(32)):
 w=[rng.getrandbits(32)for _ in range(14)];data=bytearray(rng.randbytes(16))
 if pattern==1:data[:8]=bytes(8)
 if pattern==2:data=bytearray(16)
 m=arena(P if free else 0)|record(P,old,w)|record(Q,old,w)|dict(enumerate(data,BUF));p,e=take_model(m,free,4);value=int.from_bytes(data,'big');e.update({k:v for i in range(4)for k,v in b.d.write(p+16+i*4,4,(value>>(32*i))&0xffffffff).items()});e.update(b.d.write(p+4,2,max(1,(value.bit_length()+31)//32)));check(READ,(ARENA,BUF),m,e,p)
for used,pattern,rep in itertools.product((1,2,4,8),range(3),range(64)):
 w=[rng.getrandbits(32)for _ in range(14)]
 if pattern==1:w[used-1]=0
 if pattern==2:w[:used]=[0]*used
 m=record(P,used,w);top=w[used-1];degree=(used-1)*32+top.bit_length()-1 if top else -1;check(DEG,(used,PW),m,{},degree&0xffffffff)
for mode,ref,rep in itertools.product((0,1,2), (0,1,2,3,2147440042,0xffffffff),range(64)):
 m=arena(Q)|record(P,4,[rng.getrandbits(32)for _ in range(14)],ref);p=P if mode else 0
 if mode==1:m.update(b.d.write(P+12,4,0))
 e={}
 if mode==2 and ref!=2147440042:
  e.update(b.d.write(P+8,4,(ref-1)&0xffffffff))
  if ref<=1 or ref>=2**31:e.update(b.d.write(P,4,Q)|b.d.write(ARENA+4,4,P)|b.d.write(ARENA+44,4,6)|b.d.write(ARENA+48,4,2))
 check(REL,(ARENA,p),m,e)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)!=TRIM},reused_direct_exact={k:v for k,v in direct.items()if int(k,16)==TRIM},scope='Finite existing capacity integer buffer/group; no actual allocation, protocol, pairing, keys or persistent effects. Pool fatal overflow excluded.')
(D/'integer-pool-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
