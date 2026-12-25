"""Actual original scheduler live-frame islands, native ordinary C and
independent state/branch transition model. Stops before hardware or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass212';BASE=0x1e0b4c6;G=29456
islands={
'timeout_route':(0x1e0b734,(0x1e0bd68,0x1e0bdfc)),
'connect_flags':(0x1e0b9ee,(0x1e0ba18,0x1e0ba0a)),
'link_delay':(0x1e0ba8e,(0x1e0baac,)),
'disconnect_clear':(0x1e0bae4,(0x1e0bb1e,)),
'retry_request':(0x1e0bb58,(0x1e0bc5e,)),
'report_select':(0x1e0bcb8,(0x1e0bd1a,0x1e0be7e,0x1e0be36,0x1e0be40,0x1e0bcd0)),
'first_post':(0x1e0bd68,(0x1e0bdfc,)),
'loop_post':(0x1e0bdfc,(0x1e0bef2,)),
'disconnect_retry':(0x1e0be9e,(0x1e0bef2,0x1e0beac)),
'clear_countdown':(0x1e0c114,(0x1e0b602,0x1e0ba3e)),
'retry_tick':(0x1e0c134,(0x1e0c174,0x1e0c180,0x1e0b866,0x1e0c18e)),
'retry_after_callback':(0x1e0c178,(0x1e0c180,0x1e0b866,0x1e0c18e)),
'pre_store':(0x1e0bbbe,(0x1e0bc0c,0x1e0bc08)),
}
islands={k.strip():v for k,v in islands.items()};by_root={start:stops for start,stops in islands.values()}
P=D/'scheduler_lifecycle_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock={}
DESC=31540964;DELAY=0x1908;POST=0x259e;CMD=0x1e17c10
bind={'game':G,'descriptors':DESC,'capture_delay_intent':DELAY,'capture_post_intent':POST,'capture_command_intent':CMD,'post':0x1e3cc00,'disconnect':0x1e01d38,'config':10592}
def resolve(z):return bind[z.name],'actual stock RAM, verified external intent or compiled local helper'
for name in ('post','disconnect'):
 addr=bind[name];blob,rr=relocate(E,E.one(name),addr,resolve);programs[addr]=b.Program(blob,addr,0,allowed[name],{})
for name,(root,stops)in islands.items():
 assert all(p in {a for a,n,t in inst}for p in (root,*stops))
 sym='native_scheduler_'+name;blob,rr=relocate(E,E.one(sym),root,resolve);programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),start=hex(root),boundaries=[hex(i)for i in stops])
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in inst},{})
# Two actual previously qualified direct helper bodies, no fake no-op.
for root in (0x1e01d38,0x1e03db8):
 ins=b.a.inst[root];lo=min(p for p,n,t in ins);hi=max(p+n for p,n,t in ins)
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in ins},{})
assert stock[0x1e03db8].blob==bytes.fromhex('40218000')
b.bodies=lambda a,c:(programs if c else stock)[a]if a in (programs if c else stock) else (_ for _ in ()).throw(b.Refusal('unqualified scheduler dependency '+hex(a)))
boundary=[]
def stop_at(root,pc):
 if root in by_root and pc in by_root[root]:boundary.append(by_root[root].index(pc));return True
 return False
b.stop_at=stop_at
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1
exec(src.replace(point,'        if not compiled and (not todo or todo[0]) and stop_at(root,program.base+pc):return\n'+point),b.__dict__)


capture=[];oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==DELAY:
  if R[0]not in (1,2):raise b.Refusal('unqualified delay')
  capture.append(('delay',R[0]));R.invalid.update((0,1,2,3));return True
 if t==POST:
  if R[0]!=DESC+696 or R[1]not in (0x400001,0x400002,0x400004,0x40000a)or R[2]!=0 or R[3]!=0:raise b.Refusal('unqualified post')
  capture.append(('post',R[1]));R.invalid.update((0,1,2,3));return True
 if t==CMD:
  if R[0]==DESC:args=(R[1],R[2]);assert R[2]==0x13
  elif R[0]==DESC+80:args=(R[1],R[2],R[3],b.read(M,R[16],4),b.read(M,R[16]+4,4));assert args[1:]==(12,6,2,0)
  else:raise b.Refusal('unqualified command')
  capture.append(('command',R[0],args));R[0]=0;R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
rng=random.Random(212);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0;SCR=0x600100
def model(name,m,cfg,scratch):
 a=bytearray(m);q=bytearray(scratch);intent=[]
 def r(off,n=1):return int.from_bytes(a[off:off+n],'little')
 def w(off,v,n=1):a[off:off+n]=(v&((1<<(8*n))-1)).to_bytes(n,'little')
 mode=r(92)
 def disconnect():intent.append(('command',DESC,(r(88),0x13)))
 def post(code):intent.append(('post',0x400000+code))
 if name=='timeout_route':return (0 if r(61)==1 else 1),a,q,intent
 if name=='connect_flags':
  if r(61)!=1:return 0,a,q,intent
  w(97,1);w(107,8);w(512,1);return 1,a,q,intent
 if name=='link_delay':
  if r(488)and r(96)and mode in (15,19):intent.append(('delay',2))
  return 0,a,q,intent
 if name=='disconnect_clear':
  disconnect()
  for off in (488,444,440,496):w(off,0)
  w(138,0,2);w(332,r(332,4)&~0x40000,4);w(500,2,4);post(2);return 0,a,q,intent
 if name=='retry_request':
  intent.append(('command',DESC+80,(r(88),12,6,2,0)));return 0,a,q,intent
 if name=='report_select':
  return (0 if mode==19 else 1 if mode!=18 else 2 if r(121)==49 else 3 if r(121)!=63 else 4),a,q,intent
 if name=='first_post':
  w(97,1);w(107,8);w(512,1);w(500,1,4);post(4);return 0,a,q,intent
 if name=='loop_post':
  intent.append(('delay',1))
  if not r(500,4):post(1)
  return 0,a,q,intent
 if name=='disconnect_retry':
  disconnect()
  if r(348):return 1,a,q,intent
  w(152,0,2);w(500,7,4);post(10);return 0,a,q,intent
 if name=='clear_countdown':
  if not r(488):return 0,a,q,intent
  w(154,0,2);return 1,a,q,intent
 if name=='retry_tick':
  if r(440):
   for off in (440,444,488):w(off,0)
   disconnect()
  w(152,r(152,2)+1,2);intent.append(('delay',1));f=r(328,4)
  if f&0x1000000:w(328,f&~0x1000000,4);return 0,a,q,intent
  if f&0x10000000:return 1,a,q,intent
  return (2 if r(152,2)<81 else 3),a,q,intent
 if name=='retry_after_callback':
  return (0 if r(328,4)&0x10000000 else 1 if r(152,2)<81 else 2),a,q,intent
 if name=='pre_store':
  w(440,1);w(138,0,2);w(520,0)
  if r(46)!=198:return 0,a,q,intent
  w(46,255);w(328,(r(328,4)|0x1000000)&~0x400000,4)
  q[0]=85;q[1]=r(27);q[2]=cfg[0];q[3]=r(34);q[5]=255;return 1,a,q,intent
 raise AssertionError(name)
domains={
'timeout_route':[(61,1,(0,1,2,255))],
'connect_flags':[(61,1,(0,1,2,255))],
'link_delay':[(488,1,(0,1,255)),(96,1,(0,1,255)),(92,1,(0,15,18,19,20,255))],
'disconnect_clear':[(332,4,(0,0x40000,0xffffffff)),(88,1,(0,1,255))],
'retry_request':[(88,1,(0,1,127,255))],
'report_select':[(92,1,(0,15,18,19,20,255)),(121,1,(0,49,63,255))],
'first_post':[(500,4,(0,1,2,0xffffffff))],
'loop_post':[(500,4,(0,1,4,0xffffffff))],
'disconnect_retry':[(348,1,(0,1,255)),(88,1,(0,1,255))],
'clear_countdown':[(488,1,(0,1,255)),(154,2,(0,1,0xffff))],
'retry_tick':[(440,1,(0,1,255)),(152,2,(0,79,80,81,65535)),(328,4,(0,0x1000000,0x10000000,0x11000000,0xffffffff))],
'retry_after_callback':[(152,2,(0,79,80,81,65535)),(328,4,(0,0x10000000,0xffffffff))],
'pre_store':[(46,1,(0,198,255)),(328,4,(0,0x400000,0xffffffff))],
}
for name,(root,stops)in islands.items():
 domain=domains[name]
 for values in itertools.product(*(v for off,width,v in domain)):
  for rep in range(8):
   n+=1;g=bytearray(rng.randbytes(1450));cfg=bytearray(rng.randbytes(512));scratch=bytearray(rng.randbytes(6))
   for (off,width,_),v in zip(domain,values):g[off:off+width]=v.to_bytes(width,'little')
   cont,expect,escratch,want=model(name,g,cfg,scratch);m=dict(enumerate(g,G))|dict(enumerate(cfg,10592))|dict(enumerate(scratch,SCR));delta={G+i:v for i,v in enumerate(expect)if v!=g[i]};cdelta=delta|{SCR+i:v for i,v in enumerate(escratch)if v!=scratch[i]}
   r=b.Registers([0]*16+[b.d.SP]);r[8]=G;r[10]=0;r[15]=1;r[9]=3;r[12]=7;r[11]=488;r[13]=440;r[4]=DESC;r[7]=10592;r[6]=G+328
   args=(SCR,)if name=='pre_store'else ()
   M=b.Mem(5,n,m);sp=b.d.SP-80;M.stack_alloc(sp,b.d.SP);r[16]=sp;M.update(b.d.write(sp+12,4,sp+56));M.update(dict(enumerate(scratch,sp+56)))
   of=set();boundary.clear();capture.clear()
   try:
    b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=boundary[:];d=capture[:];raw=bytes(M.getbyte(sp+56+i)for i in range(6))
    capture.clear();c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
   if o!=delta or c[1]!=cdelta or a!=[cont]or c[0]!=(cont,)or d!=want or capture!=want or raw!=bytes(escratch):
    counts[(name,'mismatch')]+=1
    if len(bad)<16:bad.append(dict(island=name,values=values,stock=o,candidate=c,expected=delta,stock_route=a,candidate_route=c[0],expected_route=cont,stock_intent=d,candidate_intent=capture[:],expected_intent=want,stock_scratch=raw.hex(),expected_scratch=bytes(escratch).hex()))
    continue
   counts[(name,'matched')]+=1
   for owner,p in of:paths[name if owner==root else hex(owner)].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='thirteen scheduler live-frame software lifecycle islands, actual disconnect and known constant return closure, captured post/delay/command; pre-store stop before persistent callback')
(D/'scheduler-lifecycle-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
