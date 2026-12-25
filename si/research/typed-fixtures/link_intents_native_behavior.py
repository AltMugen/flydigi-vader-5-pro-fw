"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass236'
ADDRESS=0x1e18d0c;N3=0x1e1a9f0;N4=0x1e1ac94;N8=0x1e1acca;N7=0x1e1b530;PACK=0x1e1b43a
ROOTS=dict(native_record_address=ADDRESS,native_link_notice3=N3,native_link_notice4=N4,native_link_notice8=N8,native_link_notice7=N7,native_link_packet_scope=PACK)
ACT=0x600100;OUT=0x601000;REC=0x602000;CFG=19800;DIS=58736;HAND=0x603000
programs={};stock={};meta={};direct={}
for obj in (D/'link_intents_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memcpy':0x1127a8,'link_config':19800,'link_dispatch':58736})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
for root,addr,n in ((N3,0x1e1a9fc,4),(N8,0x1e1ace2,5)):
 p=stock[root];site=addr-p.base;start=site+2;t={start+i:p.blob[start+i:start+i+1]for i in range(n)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified link dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 if (root,pc) in ((N3,0x1e1aa34),(N4,0x1e1acc4),(N8,0x1e1ad20)):stop.append(None);return True
 if root==PACK and pc==0x1e1b47c:stop.append((R[0],R[1],R[2],R[4]));return True
 n={(N3,0x1e1aa2e):3,(N4,0x1e1acbc):1,(N8,0x1e1ad18):1,(N7,0x1e1b552):3}.get((root,pc))
 if n is None:return False
 stop.append(tuple(R[i]for i in range(4))+tuple(b.read(M,R[16]+i*4,4)for i in range(n)));return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2361);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,origargs,m,e,intent=None,ret=None,failed=False):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want.copy()
 if intent is not None:cd.update({k:v for i,w in enumerate(intent)for k,v in b.d.write(OUT+4*i,4,w).items()if v!=m.get(k,0)})
 exp=[intent]if intent is not None else [None]if failed else []
 try:
  R=b.Registers(list(origargs)+[0x5a5a0000+i for i in range(len(origargs),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,int(ret is not None),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=exp or(ret is not None and q[0]!=(ret,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),stock=orig==want,candidate=q[1]==cd,stock_intent=repr(s),expected=repr(exp),ret=q[0],wrong={hex(k):v for k,v in orig.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if orig.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for on,rep in itertools.product((0,1,2,255,0xffffffff),range(256)):
 data=rng.randbytes(6);m=dict(enumerate(rng.randbytes(384),ACT))|dict(enumerate(data,REC));e={ACT+367:int(bool(on))}|dict(enumerate(data,ACT+368))|dict(enumerate(data,ACT+76));check(ADDRESS,(ACT,on,REC),(ACT,on,REC),m,e)
for root,kind,reason,disabled,rep in itertools.product((N3,N4,N8),range(8),(0,REC),(0,1),range(32)):
 state=rng.randbytes(320);data=rng.randbytes(32);m=dict(enumerate(state,ACT))|dict(enumerate(data,REC))|{CFG+145:disabled}
 h=lambda i:int.from_bytes(state[i:i+2],'little')
 if root==N3:
  valid=kind<=3 and (kind not in(1,2)or reason);intent=(3,31548427,0 if not kind else data[25+kind]if kind in(1,2)else 26,h(112),h(28),h(30),h(32))if valid else None
 elif root==N4:
  valid=kind in(0,3);intent=(4,31540888,kind and 26,h(112),reason+26 if reason else 0)if valid else None
 else:
  valid=not disabled and kind<=4 and(kind not in(1,2)or reason);intent=(8,31540748,0 if not kind else data[25+kind]if kind in(1,2)else 26 if kind==3 else 34,h(112),int(state[59]!=0))if valid else None
 check(root,(ACT,reason,kind,OUT),(ACT,reason,kind),m,{},intent,int(bool(valid)),not valid and not(root==N8 and disabled))
for rep in range(512):
 state=rng.randbytes(320);h=lambda i:int.from_bytes(state[i:i+2],'little');m=dict(enumerate(state,ACT));check(N7,(ACT,OUT),(ACT,),m,{},(7,31548443,h(112),h(284),h(296),h(286),h(298)))
for mode,size,rep in itertools.product(range(4),(0,1,2,127,255),range(64)):
 state=rng.randbytes(128);data=bytearray(rng.randbytes(32));data[10]=size;data[8]=(data[8]&~48)|(mode<<4);handler=rng.randrange(0x600100,0x606000);m=dict(enumerate(state,ACT))|dict(enumerate(data,REC))|b.d.write(DIS,4,HAND)|b.d.write(HAND+24,4,handler);e={}if not size else {REC+21:state[112],REC+23:size,REC+24:0}
 if size and mode in(1,2):e[REC+22]=state[113]|(mode<<4)
 check(PACK,(ACT,REC,OUT),(ACT,REC),m,e,(2,REC+21,size+4,handler)if size else None,int(bool(size)))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:v for k,v in direct.items()if int(k,16)==ADDRESS},scope='One full bounded RAM address record and five actual pre-callback intent scopes, no transport, real callbacks, hardware or pairing.')
(D/'link-intents-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
