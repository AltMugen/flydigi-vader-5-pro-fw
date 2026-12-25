"""Finite pure record helper roots; explicit pre-callback/fatal stops."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass224';X=0x1e1dd34;C=0x1e1dd84;F=0x1e1dde6;S=0x1e1e03a;P=0x1e1e072;Q=0x1e1e0ec;G=70548;R=0x600100;V=0x601000;O=0x602000
roots={'native_xor16':X,'native_record_classify':C,'native_record_find':F,'native_record_set':S,'native_record_peer_first':P,'native_record_clear_pending':Q};programs={};stock={};meta={};direct={};obj=D/'record_helpers_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'records':G}[z.name],'actual two-record table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob));
 if len(blob)==hi-lo and lo==addr and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc):
 marker={(C,0x1e1dde0):1,(P,0x1e1e0a2):1,(Q,0x1e1e106):1}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc):return\n'+pt),b.__dict__)
def original(root,args,m,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(root,False,True,Rg,M,[3000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2242);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,e,route=0,ret=None,marker=False):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:r,o,s,of=original(root,args,m,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,int(marker or ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=delta or c[1]!=delta or s!=([route]if route else [])or (marker and c[0]!=(route,))or(ret is not None and (r!=ret or c[0]!=(ret,))):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==delta,candidate=c[1]==delta,stock_route=s,route=route,candidate_ret=c[0],stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1;paths[root].update(p for f,p in of)
for i in range(256):
 a=rng.randbytes(16);v=rng.randbytes(16);o=rng.randbytes(16);m=dict(enumerate(a,R))|dict(enumerate(v,V))|dict(enumerate(o,O));dest=(R,V,O)[i%3];check(X,(R,V,dest),m,dict(enumerate(bytes(x^y for x,y in zip(a,v)),dest)))
for a,b_,flags,avail,rep in itertools.product((0,1,2,3,4,255),(0,1,2,3,4,255),range(4),range(4),range(4)):
 p=bytearray(rng.randbytes(208));p[0]=a;p[108]=b_;p[2]=flags&1;p[110]=flags>>1;p[1]=avail&1;p[109]=avail>>1;m=dict(enumerate(p,R));e=bytearray(p);route=0
 if not flags or (a<2 and b_<2)or a==3 or b_==3:e[196:198]=bytes(2)
 elif a==2 or b_==2:e[196]=2
 elif avail==3:e[196]=1
 else:e[196]=255;route=1
 check(C,(R,),m,dict(enumerate(e,R)),route,marker=True)
for i in range(128):
 m=b.d.write(G+116,4,R)|b.d.write(G+144+116,4,V);key=(R,V,O,0)[i%4];check(F,(key,),m,{},ret=G if key==R else G+144 if key==V else 0)
 v=rng.getrandbits(32);p=rng.randbytes(144);m=dict(enumerate(p,R));check(S,(R,v),m,b.d.write(R+140,4,v))
for own,active,rep in itertools.product((G,G+144,R),range(4),range(64)):
 m=b.d.write(G+116,4,R)|b.d.write(G+144+116,4,V)|b.d.write(G+88,2,active&1)|b.d.write(G+144+88,2,active>>1)|{R+185:rng.randrange(256),V+185:rng.randrange(256)};dest=next((x for a,x in [(G,R),(G+144,V)]if a!=own and active&(1 if a==G else 2)),None);flag=rep*4;check(P,(own,flag),m,{dest+185:flag}if dest else {},int(dest is not None),marker=True)
for i in range(256):
 v=rng.randrange(65536);m=b.d.write(R+78,2,v);check(Q,(R,),m,b.d.write(R+78,2,v&~4096),int(bool(v&4096)),marker=True)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='whole pure XOR/lookup/store, bounded classifier and two guarded pre-callback helper roots; no hardware')
(D/'record-helpers-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
