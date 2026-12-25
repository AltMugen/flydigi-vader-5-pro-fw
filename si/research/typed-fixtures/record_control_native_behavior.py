"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass234'
ROOT=0x1e1c6f4;ROOTS=dict(native_record_control_scope=ROOT,native_record_key_copy=0x1e1c4b8,native_record_key_pair=0x1e1c4e6,native_router_lookup=0x1e1af84,native_command_le16=0x1e0e5f4)
ACT=0x600100;OUT=0x601000;G=61356;C=19972;K=19964;FMT=31540596;NODE=0x602000
programs={};stock={};meta={};direct={}
for obj in (D/'record_control_native.o',A/'typed-controller-pass233/record_name_native.o',A/'typed-controller-pass225/record_router_native.o',A/'typed-controller-pass221/controller_command_scope_native.o'):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'strlen':0x1127c0,'record_config':19972,'record_keys':19964,'header_record':27072,'router_globals':61356})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
p=stock[ROOT];site=0x1e1c718-p.base;start=site+2;t={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(52)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if root!=ROOT:return False
 if pc==0x1e1c900:stop.append(None);return True
 if pc not in (0x1e1c820,0x1e1c8e0,0x1e1c8fc):return False
 op,fmt,status=R[0],R[1]-FMT,R[2]
 a=R[3]if fmt else 0;z=0;c=0
 if fmt in (124,148,156,256):z=b.read(M,R[16],4)
 if fmt==250:
  payload=b.read(M,R[16],4);z=bytes(M.getbyte(payload+i)for i in range(5))
 if fmt==256:
  c=b.read(M,R[16]+4,4)
  assert b.read(M,R[16]+8,4)==2120
 stop.append((op,fmt,status,a,z,c));return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2341);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
safe=[0,1,2,3,4,5,7,11,12,13,15,19,20,21,28,29,30,31,32,33,35,36,37,38,*range(39,53),53,255,65535]
for selector,flags,rep in itertools.product(safe,(0,0x400,0x2000,0xfc00),range(32)):
 opcode=selector|flags;key=rng.randrange(4096);data=(key|(rng.randrange(16)<<12)).to_bytes(2,'little')+rng.randbytes(30);cfg=rng.randbytes(160);keys=rng.randbytes(4);payload=rng.randbytes(5);m=dict(enumerate(data,ACT))|dict(enumerate(cfg,C))|dict(enumerate(keys,K))|{G+34:1}|b.d.write(G+36,4,NODE)|b.d.write(NODE,4,G+36)|b.d.write(NODE+68,2,key)|dict(enumerate(payload,NODE-10));e={};fmt=0;status=0;a=0;z=0;c=0;o=opcode
 s=opcode&0xffff03ff
 if s==1:e=dict(enumerate(data[:8],C))
 elif s==2:fmt=124;a=int.from_bytes(cfg[66:68],'little');z=cfg[64]
 elif s==3:fmt=227;a=C+34
 elif s==5:e=dict(enumerate(data[:6],C+14))
 elif s==7:fmt=34;a=cfg[68]
 elif s in(11,12):status=12
 elif s in(13,37,38):o=15;fmt=148;status=12 if s==13 else 0;a=1;z=opcode
 elif s==15:fmt=34;a=cfg[147]
 elif s==21:fmt=250;a=key;z=payload
 elif s==28:fmt=227;a=C+56
 elif s==30:pass
 elif s==35:fmt=156;a=int.from_bytes(keys[:2],'little');z=int.from_bytes(keys[2:],'little')
 elif s==36:e=dict(enumerate(data[:4],K))
 elif s==47:fmt=256;a=251;z=2120;c=251
 else:o=None
 expected=None if o is None else (o,fmt,status,a,z,c);want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want.copy()
 if expected:
  cd.update({k:v for i,w in enumerate((o,fmt,status,a))for k,v in b.d.write(OUT+4*i,4,w).items()if v!=m.get(k,0)})
  cd.update(dict(enumerate(z,OUT+16))if isinstance(z,bytes)else b.d.write(OUT+16,4,z)|b.d.write(OUT+20,4,c))
  if fmt==256:cd.update(b.d.write(OUT+24,4,2120))
  cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 n+=1
 try:
  R=b.Registers([opcode,ACT]+[0x5a5a0000+i for i in range(2,16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[5000],[],f);orig=M.diff();st=stop[:];q,qt,qr,qf=b.run(ROOT,True,True,(opcode,ACT,OUT),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(s,str(ex))]+=1;continue
 if orig!=want or q[1]!=cd or st!=[expected]or q[0]!=(int(expected is not None),):
  counts[(s,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(selector=s,candidate=q[1]==cd,stock=orig==want,stock_intent=repr(st),intent=repr(expected),ret=q[0],stock_diff={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  continue
 counts[(s,'matched')]+=1
 for owner,p in f:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},reused_direct_exact=direct,scope='Guarded record/control dispatcher, exact response intents before unknown callbacks, no transport, real prior C key lookup/update closure.')
(D/'record-control-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
