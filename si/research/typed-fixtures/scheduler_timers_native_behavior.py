"""Actual original scheduler live-frame islands, native ordinary C and
independent state/branch transition model. Stops before hardware or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass210';BASE=0x1e0b4c6;G=29456
islands={
'countdown':(0x1e0b602,(0x1e0ba3e,0x1e0b622)),
'counter_a':(0x1e0b716,(0x1e0b734,0x1e0bfb4)),
'counter_b':(0x1e0b832,(0x1e0b9ee,0x1e0b9f6)),
'after_setup':(0x1e0b93c,(0x1e0bed2,)),
'mode_report':(0x1e0bc0c,(0x1e0bc5e,)),
'reset':(0x1e0c06a,(0x1e0c0b0,0x1e0b8ac)),
'after_reset':(0x1e0c0b4,(0x1e0b95a,)),
'pending_mode':(0x1e0b7cc,(0x1e0bdfc,0x1e0bdf8)),
}
islands={k.strip():v for k,v in islands.items()};by_root={start:stops for start,stops in islands.values()}
P=D/'scheduler_timers_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock={}
for name,(root,stops)in islands.items():
 assert all(p in {a for a,n,t in inst}for p in (root,*stops))
 sym='native_scheduler_'+name;blob,rr=relocate(E,E.one(sym),root,lambda z:({'game':G,'config':10592,'capture_delay_intent':0x1908}[z.name],'actual stock software RAM or delay request'));programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),start=hex(root),boundaries=[hex(i)for i in stops])
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a]if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified scheduler dependency '+hex(a)))
boundary=[]
def stop_at(root,pc):
 if pc in by_root[root]:boundary.append(by_root[root].index(pc));return True
 return False
b.stop_at=stop_at
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1
exec(src.replace(point,'        if not compiled and stop_at(root,program.base+pc):return\n'+point),b.__dict__)

capture=[];oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==0x1908:
  if R[0]!=3:raise b.Refusal('unqualified delay')
  capture.append(3);R.invalid.update((0,1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(2101);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0
def model(name,m,cfg):
 a=bytearray(m);q=bytearray(cfg);delay=[]
 def r(off,n=1):return int.from_bytes(a[off:off+n],'little')
 def w(off,v,n=1):a[off:off+n]=(v&((1<<(8*n))-1)).to_bytes(n,'little')
 mode=r(92)
 if name=='countdown':
  if not r(154,2):return 0,a,q,delay
  w(154,r(154,2)-1,2)
  if r(154,2):return 0,a,q,delay
  w(61,0);w(101,0);return 1,a,q,delay
 if name in ('counter_a','counter_b'):
  n=(r(150,2)+1)&65535;w(150,n,2)
  if n==1:delay.append(3)
  if n>=250 and name=='counter_b':w(61,1)
  return int(n>=250),a,q,delay
 if name=='after_setup':
  w(340,1);w(158,0,2);w(107,25);w(512,1);w(500,4,4);w(47,1);return 0,a,q,delay
 if name=='mode_report':
  if mode in (15,19):w(328,r(328,4)|8192,4);w(43,1 if mode==15 else 3)
  elif mode==18:w(121,63);w(128,100)
  if r(97)!=17:w(49,0)
  elif not r(344):w(49,100)
  return 0,a,q,delay
 if name=='reset':
  w(99,0);w(103,0);q[92]=2
  if mode==20:return 1,a,q,delay
  for off in (1327,488):w(off,0)
  w(101,1);w(47,1);w(440,0);w(444,0);w(328,r(328,4)&~8192,4);return 0,a,q,delay
 if name=='after_reset':
  w(61,1);w(340,1);w(158,0,2);w(97,1);w(107,8);w(512,1);w(500,4,4);return 0,a,q,delay
 if name=='pending_mode':
  if not r(348)or r(500,4):return 0,a,q,delay
  w(92,18);w(500,2,4);return 1,a,q,delay
 raise AssertionError(name)
domains={
 'countdown':[(154,2,(0,1,2,255,65535))],
 'counter_a':[(150,2,(0,1,2,248,249,250,255,65534,65535))],
 'counter_b':[(150,2,(0,1,2,248,249,250,255,65534,65535))],
 'after_setup':[(107,1,(0,25,255)),(512,1,(0,1,255))],
 'mode_report':[(92,1,(0,15,18,19,20,255)),(97,1,(0,1,17,255)),(344,1,(0,1,255))],
 'reset':[(92,1,(0,15,18,19,20,255)),(488,1,(0,1,255))],
 'after_reset':[(107,1,(0,8,255)),(512,1,(0,1,255))],
 'pending_mode':[(348,1,(0,1,255)),(500,4,(0,1,2,0xffffffff))]
}
for name,(root,stops)in islands.items():
 domain=domains[name]
 for values in itertools.product(*(v for off,width,v in domain)):
  for rep in range(8):
   n+=1;g=bytearray(rng.randbytes(1450));cfg=bytearray(rng.randbytes(512))
   for (off,width,_),v in zip(domain,values):g[off:off+width]=v.to_bytes(width,'little')
   cont,expect,ecfg,want=model(name,g,cfg);m=dict(enumerate(g,G))|dict(enumerate(cfg,10592));delta={G+i:v for i,v in enumerate(expect)if v!=g[i]};delta.update({10592+i:v for i,v in enumerate(ecfg)if v!=cfg[i]})
   r=b.Registers([0]*16+[b.d.SP]);r[8]=G;r[10]=0;r[15]=1;r[9]=3;r[12]=7;r[11]=488;r[13]=440;r[4]=31540964;r[7]=10592;r[6]=G+96
   if name=='after_reset':r[7]=G+440
   r[0]=r[1]=int.from_bytes(g[150:152],'little')
   M=b.Mem(5,n,m);of=set();boundary.clear();capture.clear()
   try:
    b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=boundary[:];d=capture[:]
    capture.clear();c,ct,cr,cf=b.run(root,True,True,(),5,n,1,m)
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
   if o!=delta or c[1]!=delta or a!=[cont]or c[0]!=(cont,) or d!=want or capture!=want:
    counts[(name,'mismatch')]+=1
    if len(bad)<16:bad.append(dict(island=name,values=values,stock=o,candidate=c,expected=delta,stock_route=a,candidate_route=c[0],expected_route=cont,stock_delay=d,candidate_delay=capture[:],expected_delay=want))
    continue
   counts[(name,'matched')]+=1;paths[name].update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='eight additional actual scheduler live-frame RAM/timeout islands and delay intent, no real scheduler or hardware')
(D/'scheduler-timers-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
