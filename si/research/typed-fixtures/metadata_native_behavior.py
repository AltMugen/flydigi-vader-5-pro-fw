"""Bounded volatile metadata and record math, actual original/compiled RAM.
Scope stops before external callback or further unknown dispatch; no I/O."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass227';MROOT=0x1e10b7e;TIM=0x1e1b640;TAIL=0x1e1b95a;RD=0x1e0e5f4;G=29456;CFG=10592;TAB=31565960;DATA=0x600100;REC=0x601000;FMT=31540596
roots={'native_metadata_prefix':MROOT,'native_timing_record_update':TIM,'native_timing_tail':TAIL};parents={MROOT:MROOT,TIM:0x1e1b55a,TAIL:0x1e1b55a};programs={};stock={};meta={};obj=D/'metadata_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'game':G,'metadata_config':CFG,'timing_factors':TAB,'memcpy':0x1127a8}[z.name],'actual ROM/RAM or immutable factor table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents[addr]];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
inst=b.a.inst[RD];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[RD]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified metadata dependency '+hex(a)))
stop=[]
def boundary(root,pc):
 marker={(MROOT,0x1e10be0):1,(MROOT,0x1e11264):2,(MROOT,0x1e112b6):2,(MROOT,0x1e10e22):2,(MROOT,0x1e10f0e):3,(MROOT,0x1e11c6c):4,(MROOT,0x1e10fc8):5,(MROOT,0x1e10ca4):6,(MROOT,0x1e10eaa):7,(MROOT,0x1e10f1c):8,(TIM,0x1e1b6d2):0,(TAIL,0x1e1b96c):0}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc):return\n'+pt),b.__dict__)
def original(root,m,args,regs,n):
 R=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
 for k,v in regs.items():R[k]=v
 b.execute(root,False,True,R,M,[5000],[],f);return M.diff(),stop[:],f
rng=random.Random(2271);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,regs,m,e,route,ret):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,s,of=original(root,m,origargs,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 exp=[route]if root!=MROOT or route else []
 if o!=delta or c[1]!=delta or s!=exp or (ret and c[0]!=(route,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==delta,candidate=c[1]==delta,stock_route=s,route=route,candidate_ret=c[0],stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for same,kind,code,rep in itertools.product((0,1),(0,1,5,6,9,10,11,255),(0,1,2,4,6,8,10,11,18,21,162,255),range(16)):
 p=bytearray(rng.randbytes(32));g=bytearray(rng.randbytes(512));cfg=bytearray(rng.randbytes(128));p[0]=g[88] if same else g[88]^1;p[6:8]=kind.to_bytes(2,'little');p[8]=code;p[9]=3 if rep&1 else 4;g[92]=19 if rep&2 else 18;g[312]=rep&4 and 1 or 0
 for o,v in ((178,9),(186,10),(188,11)):g[o:o+2]=v.to_bytes(2,'little')
 m=dict(enumerate(p,DATA))|dict(enumerate(g,G))|dict(enumerate(cfg,CFG));gg=bytearray(g);cc=bytearray(cfg)
 if same:
  gg[216:218]=p[6:8];gg[93]=p[9];gg[190:192]=p[12:14]
  if kind==1:route=int(2<=code<=10)
  elif kind==9:gg[196:198]=p[9:11];route=2 if code in(2,4,6)else 0
  elif kind==10:route=3
  elif kind!=11:route=0
  else:
   gg[488]=1;route=0
   if code==162:
    if g[92]!=19:route=4
    elif p[9]==3 and not g[312]&1:route=5;gg[58]=(p[13]*255//100)%256;gg[59]=(p[14]*255//100)%256;cc[105:107]=gg[58:60]
 else:
  gg[204:206]=p[6:8];gg[194:196]=bytes((p[0],p[1]&15));gg[210:216]=p[6:8]+p[9:13]
  route=(6 if 1<=code<=9 else 0)if kind==6 else (7 if code==18 else 0)if kind==5 else 8
 check(MROOT,(DATA,),(DATA,),{},m,dict(enumerate(gg,G))|dict(enumerate(cc,CFG)),route,1)
for idx,old,offset,prior,rep in itertools.product(range(8),(0,1,65535),(0,1,65535),(0,1,2000,65535),range(4)):
 rec=bytearray(rng.randbytes(160));q=bytearray(rng.randbytes(32));rec[28:30]=old.to_bytes(2,'little');rec[39]=(rec[39]&31)|(idx<<5);rec[40:42]=prior.to_bytes(2,'little');q[1:3]=offset.to_bytes(2,'little');m=dict(enumerate(rec,REC))|dict(enumerate(q,DATA));e=bytearray(rec);e[25]=q[0];e[26:34]=q[1:9];factor=500+int.from_bytes(b.a.read(TAB+2*idx,2),'little');total=old+offset;first=((int.from_bytes(q[3:5],'little')*factor*(int.from_bytes(q[5:7],'little')+1))&0xffffffff)//800*2+2;e[40:42]=(first%65536).to_bytes(2,'little');scaled=(((factor*total)&0xffffffff)//800)*2;cmp=(scaled+2)%65536;value=(prior+65534-scaled+2*cmp)%65536 if prior>cmp else 0;e[42:44]=value.to_bytes(2,'little');check(TIM,(REC,DATA),(),{4:REC,12:DATA-2,13:DATA,9:123},m,dict(enumerate(e,REC)),0,0)
for rep in range(256):
 rec=bytearray(rng.randbytes(160));q=bytearray(rng.randbytes(32));m=dict(enumerate(rec,REC))|dict(enumerate(q,DATA));check(TAIL,(REC,DATA),(),{4:REC,13:DATA,8:123},m,dict(enumerate(q[:5],REC+34)),0,0)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='volatile metadata classification and two actual pre-callback record arithmetic/copy continuations; explicit unknown dispatch boundary, no actual hardware or transmission')
(D/'metadata-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
