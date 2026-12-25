"""Software channel map preparation only, original stops before first MMIO
write or fatal callback. No simulated or actual hardware register write."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass218';ROOT=0x1e2279c;LOOKUP=0x1e21a86;TABLE=36180;DATA=0x600100;COUNT=0x600200
roots={'native_channel_map_prepare':ROOT,'native_slot_lookup':LOOKUP};bind=roots|{'slot_records':TABLE,'memset':0x1127b4};programs={};meta={};stock={}
for P in (D/'channel_map_prepare_native.o',A/'typed-controller-pass217/record_leaf_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual RAM slot lookup or ROM memset'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified channel dependency '+hex(a)))
stop=[]
def boundary(pc,R):
 if pc==0x1e22906:stop.append((R[10],R[7]));return True
 if pc==0x1e22942:stop.append((255,None));return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e2279c and boundary(program.base+pc,R):return\n'+pt),b.__dict__)
def original(m,args,n):
 R=b.Registers(list(args)+[0]*14+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[15000],[],f);return M.diff(),stop[:],f
exec(inspect.getsource(b.run).replace('[3000]','[15000]'),b.__dict__)
rng=random.Random(2181);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for idx,flags,rep in itertools.product(range(4),itertools.product((0,1,2,4,8),repeat=3),range(4)):
 n+=1;data=bytes(10)if rep==0 else bytes([255])*10 if rep==1 else rng.randbytes(10);m=dict(enumerate(data,DATA))|dict(enumerate(rng.randbytes(320),TABLE+32))|{TABLE+5108+i:v for i,v in enumerate(flags)}|{COUNT:123};mask=1<<idx;slot=next((i for i,v in enumerate(flags)if v==mask),255);allocated=False
 if slot==255:slot=next((i for i,v in enumerate(flags)if v==0),255);allocated=slot!=255
 expected={};num=None
 if slot!=255:
  # Independent ordered channel list: even channel numbers first, then odd.
  seq=[i for i in list(range(0,80,2))+list(range(1,80,2))if data[i//8]&(1<<(i%8))];num=len(seq);out=TABLE+32+80*(slot+1);expected=dict(enumerate(bytes(seq).ljust(80,b'\0'),out));
  if allocated:expected[TABLE+5108+slot]=mask
 delta={k:v for k,v in expected.items()if v!=m[k]};candidate_delta=delta|({COUNT:num}if num is not None and m[COUNT]!=num else {})
 try:o,s,of=original(m,(TABLE+368+idx*180,DATA),n);c,ct,cr,cf=b.run(ROOT,True,True,(TABLE+368+idx*180,DATA,COUNT),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=delta or c[1]!=candidate_delta or s!=[(slot,num)] or c[0]!=(slot,):
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(idx=idx,flags=flags,data=data.hex(),stock_match=o==delta,candidate_match=c[1]==candidate_delta,stock_route=s,expected_route=(slot,num),candidate=c[0],stock_delta_count=len(o),expected_delta_count=len(delta)))
  continue
 counts['matched']+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='slot selection and software channel map preparation, exact original live RAM effects and computed count, stop before first MMIO write or fatal callback; no actual or simulated hardware write')
(D/'channel-map-prepare-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
