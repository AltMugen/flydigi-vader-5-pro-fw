"""Finite read-only response intents at first unknown external boundary.
No external callbacks, transmission, timers, hardware, allocation or storage."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass226';RA=0x1e20106;RB=0x1e203d6;F=0x1e1ff94;FB=0x1e2000e;FM=0x1e1fd88;RD=0x1e0e5f4;G=70548;SG=20192;FMT=31540596;DATA=0x600100;OUT=0x601000;L=[0x602000,0x603000];BR=[0x604000,0x604100]
roots={'native_read16':RD,'native_find_record':F,'native_find_byte_record':FB,'native_find_memory_record':FM,'native_response_a':RA,'native_response_b':RB};programs={};stock={};meta={};direct={};obj=D/'response_router_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:((roots|{'records':G,'response_globals':SG,'memcpy':0x1127a8,'memcmp':0x1127b0})[z.name],'actual ROM or RAM table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob));
 if len(blob)==hi-lo and lo==addr and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
for root,addr,n in [(RA,0x1e20120,47),(RB,0x1e203f8,15)]:
 p=stock[root];site=addr-p.base;start=site+2;t={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(n)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified response dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root not in(RA,RB):return False
 ack={0x1e201ae,0x1e201f8,0x1e20218,0x1e20268,0x1e2027e,0x1e202a0,0x1e202d0,0x1e2030e,0x1e2034a,0x1e203a8,0x1e20438,0x1e20488,0x1e204ac,0x1e205c4}
 if pc in ack:stop.append([1,R[0],R[1]-FMT,R[2],R[3],b.read(M,R[16],4)]);return True
 if pc==0x1e2061e:stop.append([]);return True
 if pc==0x1e20190:stop.append([3,b.read(M,R[1],4),0,0,R[0],0]);return True
 if pc in(0x1e201d4,0x1e20250,0x1e20386,0x1e205a0,0x1e20612):
  opcode,fmt,status=R[0],R[1]-FMT,R[2];q=[2,opcode,fmt,status,0 if fmt==0 else R[3],0]
  if root==RB and fmt==152:q[5]=b.read(M,R[16],4)
  if root==RA and fmt==28:
   sp=R[16]+16;q.append(b.read(M,sp,4))
   if opcode==1035:q.extend(b.read(M,sp+i,4)for i in range(4,20,4))
   if opcode==1037:q.extend(b.read(M,sp+i,4)for i in range(4,24,4))
   if opcode==1067:q.extend(b.read(M,sp+i,4)for i in range(4,16,4))
  stop.append(q);return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
def original(root,args,m,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(root,False,True,Rg,M,[3000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2261);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,ret,intent=None):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)};cd=delta.copy()
 if intent:cd.update({k:v for i,w in enumerate(intent)for k,v in b.d.write(OUT+4*i,4,w).items()if v!=m.get(k,0)})
 try:r,o,s,of=original(root,args,m,n);c,ct,cr,cf=b.run(root,True,True,args+(OUT,)if root in(RA,RB)else args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 exp=[intent]if intent is not None else ([[]]if ret==3 and root==RB else [])
 if o!=delta or c[1]!=cd or s!=exp or c[0]!=(ret,)or (not exp and r!=ret):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),args=args,stock=o==delta,candidate=c[1]==cd,stock_intent=s,expected=exp,candidate_ret=c[0],expected_ret=ret,stock_ret=r,stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def setup(active,match,rep):
 p=bytearray(rng.randbytes(32));p[:2]=(0x234 if rep&1 else 0x1234).to_bytes(2,'little');m=dict(enumerate(p,DATA))|dict(enumerate(rng.randbytes(64),OUT))|{SG+1:rng.randrange(256)};key=int.from_bytes(p[:2],'little')
 for i in range(2):
  addr=G+144*i;v=0 if not(active&(1<<i))else (key&4095 if i==match else 0x345+i);m.update(b.d.write(addr+88,2,v)|b.d.write(addr+116,4,L[i])|b.d.write(addr+124,4,BR[i]));m[addr+45]=rng.randrange(256);m[L[i]+39]=rng.randrange(256);m[BR[i]]=i+1;m.update(dict(enumerate(p[:6]if i==match else bytes((i+1,))*6,L[i]+187)))
 return p,m,key,G+144*match if match<2 and active&(1<<match)else 0
for active,match,rep in itertools.product(range(4),range(3),range(16)):
 p,m,key,r=setup(active,match,rep);check(F,(key&4095,),m,{},r);check(FB,(rep%4,),m,{},G+144*(rep%4-1)if rep%4 in(1,2)else 0);check(FM,(DATA,),m,{},r)
for code,active,match,rep in itertools.product(list(range(1025,1072))+[0,1024,1072,3168,65535],range(4),range(3),range(6)):
 p,m,key,r=setup(active,match,rep);e={};q=None;ret=0
 if code in(1025,1029,1033,1041,1043,1049,1055,1051,1052):q=[1,15,148,2 if code in(1051,1052)and not r else 0,1,code]
 elif code==1026:q=[2,code,0,0,0,0]
 elif code in(1035,1036,1037,1038,1067,1068):
  q=[2,code,28,0,DATA,0,code]
  if code==1035:q.extend(int.from_bytes(p[i:i+4],'little')for i in range(6,22,4))
  if code==1037:q.append(p[6]);q.extend(int.from_bytes(p[i:i+4],'little')for i in range(7,23,4))
  if code==1067:q.extend(p[6:9])
 elif code in(1069,1070,1071,3168):q=[3,code,0,0,DATA,0]
 if q:ret=2
 check(RA,(code,DATA),m,e,ret,q)
for code,active,match,rep in itertools.product(list(range(2051,2066))+[0,2050,2066,65535],range(4),range(3),range(12)):
 p,m,key,r=setup(active,match,rep);e={};q=None;ret=0
 if code in(2051,2052):
  if r and key<4096:q=[1,15,148,0,1,code]
  else:ret=1
 elif code==2055:q=[1,15,148,0,1,code]
 elif code==2059:
  if r:q=[1,15,148,0,1,code]
  else:ret=3
 elif code in(2057,2060):q=[2,code,152,0 if r else 12,key&4095,((m[L[match]+39]>>3)&1 if code==2057 else m[r+45])if r else 0]
 elif code==2061:
  q=[2,code,37,0 if r else 12,key&4095,0]
  if r:e[r+45]=p[2]
 elif code==2062:q=[2,code,31,0,m[SG+1],0]
 elif code==2063:e[SG+1]=p[0];q=[2,code,0,0,0,0]
 elif code in(2053,2054,2064,2065):ret=1
 if q:ret=2
 check(RB,(code,DATA),m,e,ret,q)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='two response routers before first unknown callback; actual bounded lookup closure, exact RAM and meaningful stack/ABI intent only; no actual transmission or hardware')
(D/'response-router-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
