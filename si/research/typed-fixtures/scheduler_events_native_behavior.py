"""Actual original scheduler live-frame islands, native ordinary C and
independent state/branch transition model. Stops before hardware or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass211';BASE=0x1e0b4c6;G=29456
islands={
'timeout_command':(0x1e0b622,(0x1e0b960,0x1e0ba3a)),
'clear_mode_flags':(0x1e0b854,(0x1e0bef2,)),
'delay_policy':(0x1e0ba3e,(0x1e0bb8a,0x1e0ba8e)),
'report_tick':(0x1e0bb8a,(0x1e0ba8e,)),
'quiet_delay':(0x1e0bca2,(0x1e0bcb8,)),
'transition_a':(0x1e0b784,(0x1e0bdfc,)),
'transition_b':(0x1e0b7a8,(0x1e0bdfc,)),
'disconnect_watch':(0x1e0be6c,(0x1e0be3a,0x1e0beca,0x1e0bea2,0x1e0be9e)),
'post_link_reset':(0x1e0b80a,(0x1e0bef2,)),
'post_pending_reset':(0x1e0c040,(0x1e0ba18,)),
'post_link_gate':(0x1e0b5ce,(0x1e0b81e,0x1e0b5fc)),
}
islands={k.strip():v for k,v in islands.items()};by_root={start:stops for start,stops in islands.values()}
P=D/'scheduler_events_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock={}
DESC=31540964;DELAY=0x1908;POST=0x259e;CMD=0x1e17c10
bind={'game':G,'descriptors':DESC,'capture_delay_intent':DELAY,'capture_post_intent':POST,'capture_command_intent':CMD,'post':0x1e3cc00,'transition':0x1e3cd00}
def resolve(z):return bind[z.name],'actual stock RAM, verified external intent or compiled local helper'
for name in ('post','transition'):
 addr=bind[name];blob,rr=relocate(E,E.one(name),addr,resolve);programs[addr]=b.Program(blob,addr,0,allowed[name],{})
for name,(root,stops)in islands.items():
 assert all(p in {a for a,n,t in inst}for p in (root,*stops))
 sym='native_scheduler_'+name;blob,rr=relocate(E,E.one(sym),root,resolve);programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),start=hex(root),boundaries=[hex(i)for i in stops])
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in inst},{})
for name,site,guard in (('transition_a',0x1e0b794,0x1e0b78c),('transition_b',0x1e0b7b8,0x1e0b7b0)):
 p=stock[islands[name][0]];pc=site-lo;start=pc+2
 assert b.d.dec.decode(p.blob,guard-lo)[3].startswith('if (r0 > 5)')
 entries={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(6)}
 assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in entries.values());p.tables[pc]=entries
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
 if t==DELAY:
  if R[0]not in (1,2,3,4,5,10):raise b.Refusal('unqualified delay')
  capture.append(('delay',R[0]));R.invalid.update((0,1,2,3));return True
 if t==POST:
  if R[0]!=DESC+696 or R[1]not in (0x400007,0x40000a)or R[2]!=0 or R[3]!=0:raise b.Refusal('unqualified post')
  capture.append(('post',R[1]));R.invalid.update((0,1,2,3));return True
 if t==CMD:
  if R[0]!=DESC+152 or R[1]!=0:raise b.Refusal('unqualified command')
  capture.append(('command',DESC+152,0));R.invalid.update((0,1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(211);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0
def model(name,m):
 a=bytearray(m);intent=[]
 def r(off,n=1):return int.from_bytes(a[off:off+n],'little')
 def w(off,v,n=1):a[off:off+n]=(v&((1<<(8*n))-1)).to_bytes(n,'little')
 mode=r(92)
 if name=='timeout_command':
  intent.append(('command',DESC+152,0));w(97,17)
  if r(360,4)&65536:return 0,a,intent
  w(328,r(328,4)&~0x80000,4);return 1,a,intent
 if name=='clear_mode_flags':
  w(332,r(332,4)&~0xc0000,4);intent.append(('delay',2));w(500,7,4);intent.append(('post',0x40000a));return 0,a,intent
 if name=='delay_policy':
  x=r(47)
  if x<2:return 0,a,intent
  d=5 if x>=4 else 4 if x==3 else 3;intent.append(('delay',d));q=b.signed(r(364,4),32);w(364,max(0,q-d),4);return 1,a,intent
 if name=='report_tick':
  intent.append(('delay',1));w(364,(r(364,4)-1)&0xffffffff if r(364,4)else 0,4)
  if mode==18:
   w(63,r(63)+1)
   if not r(63)&1:intent.append(('delay',1))
  return 0,a,intent
 if name=='quiet_delay':
  x,y=r(452,4),r(448,4)
  if y==0 and 1<=x<=3:intent.append(('delay',5 if x==1 else 10))
  return 0,a,intent
 if name in ('transition_a','transition_b'):
  if mode in (15,18,19,20):w(43,{15:1,18:15,19:3,20:15}[mode])
  if mode==20:w(1327,3)
  w(150,0,2)
  if name=='transition_a':w(360,r(360,4)|65536,4)
  w(97,17);w(107,25);w(512,1);w(500,3,4);intent.append(('post',0x400007));return 0,a,intent
 if name=='disconnect_watch':
  if r(128):
   w(128,r(128)-1)
   if not r(128):w(43,1);w(328,r(328,4)|8192,4);return 0,a,intent
  if not r(496):return 1,a,intent
  if not r(440):return 2,a,intent
  for off in (440,444,488):w(off,0)
  return 3,a,intent
 if name in ('post_link_reset','post_pending_reset','post_link_gate'):
  if name=='post_pending_reset':w(332,r(332,4)&~0x40000,4)
  f=(r(328,4)&~(128|8192))|0x10000000;w(328,f,4)
  if name!='post_pending_reset':w(536,1)
  if name=='post_link_gate':
   if f&0x8000:intent.append(('delay',10));return 1,a,intent
   return 0,a,intent
  w(500,3,4);intent.append(('post',0x400007));return 0,a,intent
 raise AssertionError(name)
domains={
'timeout_command':[(360,4,(0,65536,0xffffffff))],
'clear_mode_flags':[(332,4,(0,0x40000,0x80000,0xffffffff))],
'delay_policy':[(47,1,(0,1,2,3,4,5,255)),(364,4,(0,1,2,3,4,5,6,0x80000000,0xffffffff))],
'report_tick':[(364,4,(0,1,2,0xffffffff)),(92,1,(0,18,19)),(63,1,(0,1,254,255))],
'quiet_delay':[(452,4,(0,1,2,3,4,0xffffffff)),(448,4,(0,1,0xffffffff))],
'transition_a':[(92,1,(0,14,15,16,17,18,19,20,21,255)),(360,4,(0,65536,0xffffffff))],
'transition_b':[(92,1,(0,14,15,16,17,18,19,20,21,255)),(360,4,(0,65536,0xffffffff))],
'disconnect_watch':[(128,1,(0,1,2,255)),(496,1,(0,1)),(440,1,(0,1,255))],
'post_link_reset':[(328,4,(0,128,8192,0xffffffff))],
'post_pending_reset':[(328,4,(0,128,8192,0xffffffff)),(332,4,(0,0x40000,0xffffffff))],
'post_link_gate':[(328,4,(0,128,8192,0x8000,0xffffffff))]
}
for name,(root,stops)in islands.items():
 domain=domains[name]
 for values in itertools.product(*(v for off,width,v in domain)):
  for rep in range(8):
   n+=1;g=bytearray(rng.randbytes(1450))
   for (off,width,_),v in zip(domain,values):g[off:off+width]=v.to_bytes(width,'little')
   cont,expect,want=model(name,g);m=dict(enumerate(g,G));delta={G+i:v for i,v in enumerate(expect)if v!=g[i]}
   r=b.Registers([0]*16+[b.d.SP]);r[8]=G;r[10]=0;r[15]=1;r[9]=3;r[12]=7;r[11]=488;r[13]=440;r[4]=DESC;r[7]=10592;r[2]=G+224
   args=()
   if name=='quiet_delay':
    args=(int.from_bytes(g[452:456],'little'),int.from_bytes(g[448:452],'little'));r[0],r[1]=args
   M=b.Mem(5,n,m);of=set();boundary.clear();capture.clear()
   try:
    b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=boundary[:];d=capture[:]
    capture.clear();c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
   if o!=delta or c[1]!=delta or a!=[cont]or c[0]!=(cont,)or d!=want or capture!=want:
    counts[(name,'mismatch')]+=1
    if len(bad)<16:bad.append(dict(island=name,values=values,stock=o,candidate=c,expected=delta,stock_route=a,candidate_route=c[0],expected_route=cont,stock_intent=d,candidate_intent=capture[:],expected_intent=want))
    continue
   counts[(name,'matched')]+=1;paths[name].update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='eleven actual scheduler live-frame RAM transition islands, exact branch continuation and observed command/post/delay intents; no actual timer, radio, scheduler or hardware')
(D/'scheduler-events-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
