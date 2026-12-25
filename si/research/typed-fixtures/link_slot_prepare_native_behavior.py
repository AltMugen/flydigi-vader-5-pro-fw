"""Original finite two-slot search and initialization, software-only prefix.
No external callbacks or real link operations; failure callback boundary is explicit."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass215';ROOT=0x1e1f980;EVENT=0x600100;PEER=0x600200;TABLE=70548;CFG=19800;norm={0x1e1fa2a:0,0x1e1fd82:2}
P=D/'link_slot_prepare_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line))};blob,rr=relocate(E,E.one('native_link_slot_prepare'),ROOT,lambda z:({'memset':0x1127b4,'link_table':TABLE,'link_config':CFG}[z.name],'actual ROM memset and RAM globals'));program=b.Program(blob,ROOT,0,allowed,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified link dependency '+hex(a)))
stop=[]
def boundary(pc,R):
 if pc not in norm:return False
 stop.append(2 if norm[pc]==2 else (R[4]-TABLE)//144);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e1f980 and boundary(program.base+pc,R):return\n'+pt),b.__dict__)
def original(m,seed):
 M=b.Mem(5,seed,m);R=b.Registers([EVENT]+[0]*15+[b.d.SP]);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[3000],[],f);return M.diff(),stop[:],f
rng=random.Random(2158);counts=collections.Counter();refs=collections.Counter();bad=[];path=set();n=0
for busy0,busy1,mode,rep in itertools.product((0,1,65535),(0,1,65535),(0,1,255,256,0xffffffff),range(32)):
 n+=1;t=bytearray(rng.randbytes(288));peer=bytearray(rng.randbytes(64));cfg=rng.randrange(256);t[88:90]=busy0.to_bytes(2,'little');t[232:234]=busy1.to_bytes(2,'little');t[116:120]=t[260:264]=bytes(4);m=dict(enumerate(t,TABLE))|dict(enumerate(peer,PEER))|{CFG+146:cfg}|b.d.write(EVENT,4,PEER)|b.d.write(EVENT+4,4,1)|b.d.write(EVENT+8,4,mode);e=bytearray(t);p=bytearray(peer);idx=0 if not busy0 else 1 if not busy1 else 2
 if idx<2:
  off=idx*144;v=bytearray(144);v[88:90]=(48+idx).to_bytes(2,'little');v[32:36]=v[36:40]=(TABLE+off+32).to_bytes(4,'little');v[116:120]=PEER.to_bytes(4,'little');v[42]=mode&255;v[45]=cfg&7;e[off:off+144]=v;p[17]=0
 expected={TABLE+i:v for i,v in enumerate(e)if v!=t[i]}|{PEER+i:v for i,v in enumerate(p)if v!=peer[i]}
 try:o,s,of=original(m,n);c,ct,cr,cf=b.run(ROOT,True,True,(PEER,mode),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=expected or c[1]!=expected or s!=[idx]or c[0]!=(idx,):
  counts['mismatch']+=1
  if len(bad)<16:bad.append(dict(idx=idx,stock_delta={hex(k):v for k,v in o.items()if expected.get(k)!=v},missing={hex(k):v for k,v in expected.items()if o.get(k)!=v},candidate_match=c[1]==expected,stock_route=s,candidate=c[0]))
  continue
 counts['matched']+=1;path.update(p for f,p in of)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(ROOT):sorted(path)},direct_exact={},source_objects=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),scope='bounded two-slot software selection and initialization before mode branch or failure callback, initialized empty external pointers; no real link or callback')
(D/'link-slot-prepare-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print(len(path),bad[:2]);assert not bad and not refs
