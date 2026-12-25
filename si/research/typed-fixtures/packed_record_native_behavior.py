"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass234'
ROOT=0x1e1c536;TAB=0x1e1bc3a;ROOTS=dict(native_packed_record_scope=ROOT,native_key_table_record=TAB)
ACT=0x600100;OUT=0x601000;KEY=19980
programs={};stock={};meta={};direct={}
for obj in (D/'record_control_native.o',A/'typed-controller-pass233/record_name_native.o',A/'typed-controller-pass225/record_router_native.o',A/'typed-controller-pass221/controller_command_scope_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'strlen':0x1127c0,'key_table':19980,'record_config':19972,'record_keys':19964,'header_record':27072,'router_globals':61356})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
for root,addr,n in ((ROOT,0x1e1c584,22),(TAB,0x1e1bc4a,4)):
 p=stock[root];site=addr-p.base;start=site+2;t={start+i:p.blob[start+i:start+i+1]for i in range(n)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified packed dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root!=ROOT:return False
 # exact first external call; observe only meaningful argument contract
 marker={0x1e1c55c:1,0x1e1c5ae:2,0x1e1c5ec:3,0x1e1c600:4,0x1e1c60a:5,0x1e1c6ca:6,0x1e1c67c:8,0x1e1c694:9,0x1e1c570:10}.get(pc)
 if pc==0x1e1c6c2:
  selector=R[0]&0xffff03ff;marker={25:7,131:11,132:12}[selector]
 if pc==0x1e1c574:stop.append((0,b''));return True
 if marker is None:return False
 if marker in(5,7):data=R[0 if marker==5 else 1].to_bytes(4,'little')
 elif marker==6:data=b''
 elif marker==10:
  assert (R[0],R[1],R[2],R[3])==(15,31540596+148,0,1)
  data=b.read(M,R[16],4).to_bytes(4,'little')
 else:
  count={1:3,2:15,3:32,4:32,8:18,9:2,11:3,12:4}[marker];p=R[0 if marker in(2,3,4)else 1]
  data=bytes(M.getbyte(p+i)for i in range(count))
 stop.append((marker,data));return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2342);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for selector,flags,rep in itertools.product((0,6,7,8,9,10,*range(11,23),25,26,27,28,37,38,131,132,1030,65535),(0,0x400,0x2000,0xfc00),range(32)):
 raw=selector|flags
 if raw&0xffff03ff in(23,24):continue
 data=bytearray(rng.randbytes(64));data[:2]=raw.to_bytes(2,'little')
 if rep==0:data[4:8]=bytes(4)
 data=bytes(data);s=raw&0xffff03ff
 if raw==1030:marker,payload=1,data[4:6]+data[8:9]
 elif s==6:marker,payload=2,data[4:19]
 elif s==8:marker,payload=3,data[4:36]
 elif s==9:marker,payload=4,data[4:36]
 elif s==10:marker,payload=(5,data[4:8])if any(data[4:8])else(6,b'')
 elif s==25:marker,payload=7,data[4:8]
 elif s==26:marker,payload=8,data[4:6]+data[8:24]
 elif s==27:marker,payload=9,data[4:6]
 elif s in(37,38):marker,payload=10,raw.to_bytes(4,'little')
 elif s==131:marker,payload=11,data[4:6]+data[8:9]
 elif s==132:marker,payload=12,data[4:6]+data[8:10]
 else:marker,payload=0,b''
 n+=1;m=dict(enumerate(data,ACT));want={k:v for k,v in enumerate(payload,OUT)if v!=m.get(k,0)}
 try:
  R=b.Registers([ACT]+[0x5a5a0000+i for i in range(1,16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[5000],[],f);orig=M.diff();st=stop[:];q,qt,qr,qf=b.run(ROOT,True,True,(ACT,OUT),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(s,str(ex))]+=1;continue
 if orig or q[1]!=want or st!=[(marker,payload)]or q[0]!=(marker,):
  counts[(s,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(selector=s,candidate=q[1]==want,stock=orig,stock_intent=repr(st),intent=repr((marker,payload)),ret=q[0]))
  continue
 counts[(s,'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for index,rep in itertools.product((0,1,2,3,4,255,256,65535),range(128)):
 n+=1;data=rng.randbytes(12);m=dict(enumerate(data,KEY))|dict(enumerate(rng.randbytes(8),OUT));e={OUT:index&255}
 if index<4:e.update(dict(enumerate(data[(index&1)*6:(index&1)*6+6],OUT+1)))
 want={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(TAB,False,True,(OUT,index),5,n,0,m);c,ct,cr,cf=b.run(TAB,True,True,(OUT,index),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(TAB),str(ex))]+=1;continue
 if o[1]!=want or c[1]!=want:
  counts[(hex(TAB),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(index=index,stock=o[1]==want,candidate=c[1]==want))
  continue
 counts[(hex(TAB),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)==TAB},scope='Safe packed-record dispatch before unknown callback, excludes crypto and clock; complete key-table copy.')
(D/'packed-record-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
