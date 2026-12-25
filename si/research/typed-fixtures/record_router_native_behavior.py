"""Volatile software record lookup and routing, bounded local packet buffers.
All real scheduler, callback, allocator and hardware actions excluded."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass225';ROOT=0x1e1c02c;LOOK=0x1e1af84;ST=0x1e1c23e;SL1=0x1e1c266;SL2=0x1e1c2a6;G=61356;S=20060;B=19960;DATA=0x600100;BUF=0x601000;OWNER=0x602000;NODES=[0x603000,0x603200,0x603400];HEAD=G+36
roots={'native_router_lookup':LOOK,'native_router_scope':ROOT,'native_router_store15':ST,'native_router_clear_slot':SL1};programs={};stock={};meta={};direct={};obj=D/'record_router_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'router_globals':G,'router_scratch':S,'router_buffer':B,'native_router_lookup':LOOK,'memcpy':0x1127a8}[z.name],'actual ROM or RAM table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob));
 if len(blob)==hi-lo and lo==addr and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
inst=b.a.inst[SL2];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[SL2]=b.Program(b.a.read(lo,hi-lo),lo,SL2-lo,{p-lo for p,n,t in inst},{});programs[SL2]=programs[SL1]
p=stock[ROOT];site=0x1e1c0ac-p.base;start=site+2;t={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(10)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc):
 marker={(ROOT,0x1e1c21a):3,(ROOT,0x1e1c20e):4,(ROOT,0x1e1c0e8):5,(ROOT,0x1e1c196):5,(ROOT,0x1e1c1f8):5,(ROOT,0x1e1c1c2):6,(ROOT,0x1e1c1d6):7,(SL1,0x1e1c2a0):1,(SL2,0x1e1c2e2):1}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc):return\n'+pt),b.__dict__)
def original(root,args,m,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(root,False,True,Rg,M,[3000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2251);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,route=0,ret=None,cargs=None):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)};want=route if ret is None else ret
 try:r,o,s,of=original(root,args,m,n);c,ct,cr,cf=b.run(root,True,True,cargs or args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=delta or c[1]!=delta or s!=([route]if route else [])or c[0]!=(want,)or (ret is not None and root not in(SL1,SL2)and not route and r!=ret):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),args=args,stock=o==delta,candidate=c[1]==delta,stock_route=s,route=route,candidate_ret=c[0],expected=want,stock_ret=r,stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def setup(count,enabled,match,flags,mode):
 m={G+34:enabled};seq=[HEAD]+[p+44 for p in NODES[:count]];key=0x1234
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)]))
 for i,p in enumerate(NODES[:count]):m.update(b.d.write(p+112,2,key if i==match else key+i+1));m[p+53]=mode;m[p+52]=flags;m[p+59]=i%2;m.update(b.d.write(p,4,0))
 return m,key,(NODES[match]if enabled and match<count else 0)
for count,enabled,match,rep in itertools.product(range(4),range(2),range(4),range(12)):
 m,key,p=setup(count,enabled,match,6,0);check(LOOK,(key,),m,{},ret=p)
for code,flag,mode,state,rep in itertools.product((0,22,25,26,27,28,29,30,31,32,33,34,131,132,1030,1053,65535),(0,6,7,8),(0,1),(0,1,2),range(6)):
 m,key,p=setup(2,state!=0,0 if state==2 else 3,flag,mode);d=bytearray(rng.randbytes(32));d[:2]=key.to_bytes(2,'little');m.update(dict(enumerate(d,DATA))|dict(enumerate(rng.randbytes(64),S)));e={};route=0;ret=1
 # alternate recognized command flag encodings; preserve unrelated high bits.
 raw=code if rep%3==0 or code>1023 else code|(0x2000 if rep%3==1 else 0xf800)
 if code in(22,25,26,27,34,131,132,1030,1053):
  if not p:ret=2
  else:
   ret=None
   if code==22:e=dict(enumerate(d[:2],S));route=3 if mode==1 else 4
   elif code==25:route=3 if mode==1 else 5;e={}if mode==1 else dict(enumerate(d[:28],S+2))
   elif code==26:route=3 if mode!=1 else 4;e={}if mode!=1 else dict(enumerate(d[:18],S+30))
   elif code==27:route=3 if mode!=1 else 6
   elif code==34:route=3 if flag&~1!=6 else 4;e={}if route==3 else dict(enumerate(d[:6],S+53))
   elif code==1053:route=5
   elif code==131:route=6
   elif code==132:route=7
   elif code==1030:route=3 if flag&~1!=6 else 5
 check(ROOT,(raw,DATA),m,e,route,ret)
for mode,rep in itertools.product((0,1,255),range(128)):
 buf=bytearray(rng.randbytes(116));buf[0]=mode;d=rng.randbytes(32);m=b.d.write(B,4,BUF)|dict(enumerate(buf,BUF))|dict(enumerate(d,DATA));check(ST,(DATA,),m,{}if mode else dict(enumerate(d[:15],BUF+8)),ret=12 if mode else 0)
for root,offset,owner,owner_value,length,rep in itertools.product((SL1,SL2),(23,55),(0,OWNER),(0,1),(0,1,15,31),range(16)):
 if offset!=(23 if root==SL1 else 55):continue
 buf=bytearray(rng.randbytes(116));buf[4:8]=owner.to_bytes(4,'little');d=bytearray(rng.randbytes(32));d[0]=length;m=b.d.write(B,4,BUF)|b.d.write(OWNER,4,owner_value)|dict(enumerate(buf,BUF))|dict(enumerate(d,DATA));e=dict(enumerate(bytes(32),BUF+offset));e.update(dict(enumerate(d[:length+1],BUF+offset)));route=int(bool(owner and owner_value));check(root,(DATA,),m,e,route,ret=None if route else 0,cargs=(DATA,offset))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='finite lookup plus guarded record router and preallocated local copy/state helpers; stop before unknown callbacks, no real protocol or hardware')
(D/'record-router-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
