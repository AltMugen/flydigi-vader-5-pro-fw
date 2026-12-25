"""Actual scheduler report construction and source header closure; synthetic
heap intent and exact submission payload only, no real device or radio."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass211';BASE=0x1e0b4c6;G=29456;ROOT63=0x1e0bcd0;ROOT16=0x1e0bd1a;HDR=0x1e0518e;ALLOC=0x1e2e53e;FREE=0x1e2e340;BT=0x1e17e94;USB=0x1e05068;PACKET=0x600400
anchors={'native_scheduler_report63':ROOT63,'native_scheduler_report16':ROOT16,'native_scheduler_report_header':HDR,'game':G,'fixture_alloc':ALLOC,'fixture_free':FREE,'capture_bt_submit':BT,'capture_usb_submit':USB}
P=D/'scheduler_report_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'actual ROM/data or intent boundary'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst)
stock={r:b.Program(b.a.read(lo,hi-lo),lo,r-lo,{p-lo for p,n,t in inst},{})for r in (ROOT63,ROOT16)}
inst=b.a.inst[HDR];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[HDR]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a]if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified report dependency '+hex(a)))
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1
exec(src.replace(point,'        if not compiled and ((root==0x1e0bcd0 and program.base+pc==0x1e0be6c) or (root==0x1e0bd1a and program.base+pc==0x1e0be7e)):return\n'+point),b.__dict__)
capture=[];active=set();oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==ALLOC:
  if R[0]not in (50,100)or active:raise b.Refusal('unqualified allocation')
  capture.append(('alloc',R[0]));active.add(PACKET);R[0]=PACKET;R.invalid.update((1,2,3));return True
 if t==FREE:
  if R[0]!=PACKET or not active:raise b.Refusal('unqualified free')
  active.clear();capture.append(('free',));R.invalid.update((0,1,2,3));return True
 if t in (BT,USB):
  if not active or R[0]!=PACKET+1 or R[1]not in (21,25):raise b.Refusal('unqualified submit intent')
  capture.append(('bt' if t==BT else 'usb',bytes(M.getbyte(R[0]+i)for i in range(R[1])).hex()));R.invalid.update((0,1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(2115);n=0;good=0;paths=collections.defaultdict(set);refs=collections.Counter();bad=[]
# Actual header independent of any packet-send intent, complete root.
for length in (0,1,12,16,249,250,251,255,256,1024,65535,0xffffffff):
 for rep in range(32):
  n+=1;g=bytearray(rng.randbytes(1800));p=bytearray(rng.randbytes(100));m=dict(enumerate(g,G))|dict(enumerate(p,PACKET))
  body=bytes((2,g[88],32))+((length+5)&65535).to_bytes(2,'little')+((length+1)&65535).to_bytes(2,'little')+bytes((g[184],g[185],161))
  expected={PACKET+i:v for i,v in enumerate(body)if v!=p[i]}
  try:o,ot,orr,of=b.run(HDR,False,True,(length,PACKET),5,n,0,m);c,ct,cr,cf=b.run(HDR,True,True,(length,PACKET),5,n,0,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=c or o[1]!=expected:
   if len(bad)<16:bad.append(dict(root='header',length=length,stock=o,candidate=c,expected=expected))
   continue
  good+=1
  for owner,paddr in of:paths[owner].add(paddr)
for root,usb,sequence in itertools.product((ROOT63,ROOT16),(0,1,255),(0,1,0xffffffff)):
 for rep in range(64):
  n+=1;g=bytearray(rng.randbytes(1800));g[520]=usb;g[452:456]=sequence.to_bytes(4,'little');p=bytearray(rng.randbytes(100));m=dict(enumerate(g,G))|dict(enumerate(p,PACKET))
  length=12 if root==ROOT63 else 16
  body=bytes((2,g[88],32,length+5,0,length+1,0,g[184],g[185],161))+(bytes((63,))+bytes(g[1565:1576])if root==ROOT63 else bytes(g[1628:1644]))
  kind='usb' if root==ROOT63 and usb else 'bt'
  want=[('alloc',100 if root==ROOT63 else 50),(kind,body[1:].hex()),('free',)]
  expected={PACKET+i:v for i,v in enumerate(body)if v!=p[i]}
  if root==ROOT63 and g[122]!=12:expected[G+122]=12
  if kind=='bt':expected.update({k:v for k,v in b.d.write(G+452,4,(sequence+1)&0xffffffff).items()if v!=m[k]})
  expected.update({k:v for k,v in b.d.write(G+364,4,30).items()if v!=m[k]})
  r=b.Registers([0]*16+[b.d.SP]);r[8]=G;r[10]=0;r[15]=1;r[9]=3;r[12]=7;r[11]=488;r[13]=440;r[4]=31540964;r[7]=10592;M=b.Mem(5,n,m);of=set()
  try:
   active.clear();capture.clear();b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=capture[:];assert not active
   active.clear();capture.clear();c,ct,cr,cf=b.run(root,True,True,(),5,n,0,m);z=capture[:];assert not active
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=expected or c[1]!=expected or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(root=hex(root),usb=usb,sequence=sequence,stock=o,candidate=c,expected=expected,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1
  for owner,paddr in of:paths[owner].add(paddr)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_header_exact=programs[HDR].blob==stock[HDR].blob,scope='two real scheduler report live-frame paths, complete typed header provider, exact packet intent and successful synthetic allocation/free; no real submission')
(D/'scheduler-report-builders-report.json').write_text(json.dumps(report,indent=2));print(n,good,{hex(k):len(v)for k,v in paths.items()},refs,bad[:1]);assert not bad and not refs
