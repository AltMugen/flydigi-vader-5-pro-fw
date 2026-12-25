"""Actual stock, native compiler output and independent finite RAM/state model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass238'
SCAN=0x1e1a5ec;TAIL=0x1e1a694;ROOTS=dict(native_slot_scan_scope=SCAN,native_slot_scan_tail=TAIL);parents={TAIL:SCAN};ACT=0x600100;OUT=0x601000;REC=0x602000;G=61920;K=18748;SLOTS=[61992,62588]
programs={};stock={};meta={};direct={}
for obj in (D/'slot_scan_native.o',):
 E=Elf(str(obj),obj.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in ROOTS.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:((ROOTS|{'memset':0x1127b4,'pool_state':61920,'record_pool':61396,'calibration_state':18748,'gain_low':31549040,'gain_high':31549080})[z.name],'actual RAM or verified helper'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
  if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
low=struct.unpack('<10I',b.a.read(31549040,40));high=struct.unpack('<10I',b.a.read(31549080,40));assert low==(0x7022d9,)*10 and high==tuple(0xf003c2|((1<<(i+1))-1)<<10 for i in range(10))
stop=[]
def boundary(root,pc,R,M):
 if root==SCAN and pc==0x1e1a63e:stop.append((R[12],R[8]));return True
 if root==TAIL and pc==0x1e1a6b0:stop.append(1);return True
 if root==TAIL and pc==0x1e1a6d4:stop.append(R[8]);return True
 if root==TAIL and pc==0x1e1a6d8:stop.append(2);return True
 return False
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
rng=random.Random(2382);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,regs,m,e,ret,route=None,extra={}):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};cd=want|extra;cd={k:v for k,v in cd.items()if v!=m.get(k,0)}
 try:
  R=b.Registers([0x5a5a0000+i for i in range(16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
  for k,v in regs.items():R[k]=v
  b.execute(root,False,True,R,M,[5000],[],f);orig=M.diff();s=stop[:];q,qt,qr,qf=b.run(root,True,True,args,5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if orig!=want or q[1]!=cd or s!=([]if route is None else [route])or q[0]!=(ret,)or(route is None and R[0]!=ret):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),candidate=q[1]==cd,stock=orig==want,stock_route=repr(s),route=repr(route),ret=q[0],stock_ret=R[0]))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in f:paths[owner].add(p)
for active,valid0,valid1,v0,v1 in itertools.product((0,1),(0,1),(0,1),(0,1,30,31,32,62,63,64,255),(0,1,30,31,32,62,63,64,255)):
 m={G+8512:active}|b.d.write(G,2,valid0)|b.d.write(G+2,2,valid1)|b.d.write(G+16,4,ACT)|b.d.write(G+44,4,REC)|{ACT+591:v0,REC+591:v1}
 selected=[v for f,v in ((valid0,v0),(valid1,v1))if f]
 if not active:ret=0xffffffff;route=None;extra={}
 elif any(v>63 for v in selected):ret=0;route=None;extra={}
 else:ret=1;route=(max([v&31 for v in selected]+[0]),21930 if any(v&32 for v in selected)else 0);extra=b.d.write(OUT,4,route[0])|b.d.write(OUT+4,4,route[1])
 check(SCAN,(OUT,),{},m,{},ret,route,extra)
for distance,max_,flag,rep in itertools.product((0,1,2,3,7,13,14,255,0xffffffff),(0,29,30,31),(0,21930),range(32)):
 prior=rng.randrange(256);m={ACT+591:prior};ret=0xffffffff if distance==0xffffffff else (1 if max_==30 and 3<=distance<=13 else flag)if flag else (0 if max_==30 and distance<=13 else 2);e={ACT+591:(prior&63)|64}if not flag and max_==30 and distance<=13 else {};check(TAIL,(ACT,distance,max_,flag),{7:ACT,10:distance,12:max_,8:flag},m,e,ret,ret)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='Two guarded RAM scan scopes, stop before actual hardware-dependent paths.')
(D/'slot-scan-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
