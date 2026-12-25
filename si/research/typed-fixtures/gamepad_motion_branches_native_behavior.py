"""Actual mapped gamepad unobserved table dispatch and motion live frames,
ordinary C plus prior real curve provider, independent integer math."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass214';BASE=0x1e084b8;G=29456;CFG=10592;CURVE=0x1e07c70;OUT=0x600500;REC=0x600100
islands={
'route':(0x1e08e46,(0x1e08b04,0x1e091e2,0x1e09196,0x1e0919e,0x1e091b4,0x1e091c6,0x1e091ee),'native_gamepad_action_route'),
'gate14_a':(0x1e09660,(0x1e097c8,0x1e0980c),'native_gamepad_gate14'),
'gate14_b':(0x1e09740,(0x1e098d8,0x1e09924),'native_gamepad_gate14'),
'gate14_c':(0x1e0978e,(0x1e0993a,0x1e09986),'native_gamepad_gate14'),
'motion11':(0x1e0986e,(0x1e0998a,),'native_gamepad_motion11'),
'scale_a':(0x1e098d8,(0x1e09928,),'native_gamepad_motion_scale'),
'scale_b':(0x1e0993a,(0x1e0998a,),'native_gamepad_motion_scale'),
'scale_alt':(0x1e097c8,(0x1e09810,),'native_gamepad_motion_scale_alt'),
}
by_root={r:s for r,s,_ in islands.values()}
bind={'game':G,'config':CFG,'stock_game':G,'stock_config':CFG,'profile_curve_native':CURVE,'motion_raw':0x1e3cc00}
programs={};meta={}
for P in (D/'gamepad_motion_branches_native.o',A/'maintainable/profile_motion_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,(root,stops,sym)in islands.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),root,lambda z:(bind[z.name],'actual typed RAM/curve helper'));programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),boundaries=[hex(i)for i in stops])
 for sym in ('motion_raw','profile_curve_native'):
  if sym not in allowed:continue
  root=bind[sym];blob,rr=relocate(E,E.one(sym),root,lambda z:(bind[z.name],'actual native curve provider'));programs[root]=b.Program(blob,root,0,allowed[sym],{})
ins=b.a.inst[BASE];lo=min(p for p,n,t in ins);hi=max(p+n for p,n,t in ins);stock={}
for name,(root,stops,sym)in islands.items():
 assert all(p in {a for a,n,t in ins}for p in (root,*stops)),(name,stops)
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in ins},{})
p=stock[islands['route'][0]];pc=0x1e08e54-lo;start=pc+2
assert b.d.dec.decode(p.blob,0x1e08e48-lo)[3].startswith('if (r1 > 8)')
entries={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(9)}
assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in entries.values());p.tables[pc]=entries
ins=b.a.inst[CURVE];clo=min(p for p,n,t in ins);chi=max(p+n for p,n,t in ins);stock[CURVE]=b.Program(b.a.read(clo,chi-clo),clo,0,{p-clo for p,n,t in ins},{})
b.bodies=lambda a,c:(programs if c else stock)[a]if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified gamepad dependency '+hex(a)))
boundary=[]
def stop_at(root,pc):
 if root in by_root and pc in by_root[root]:boundary.append(by_root[root].index(pc));return True
 return False
b.stop_at=stop_at
source=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert source.count(point)==1
exec(source.replace(point,'        if not compiled and (not todo or todo[0]) and stop_at(root,program.base+pc):return\n'+point),b.__dict__)
rng=random.Random(2145);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0
def signed(v,bits=8):return v-(1<<bits)if v&(1<<(bits-1))else v
def trunc(x,y):return (-1 if x<0 else 1)*(abs(x)//y)
for name,(root,stops,sym)in islands.items():
 if name=='route':domain=list(itertools.product((0,1,2,3,4,5,6,7,8,9,127,255),range(16)))
 elif name.startswith('gate14'):domain=list(itertools.product((0,11,14,255),(0,1,127,255),range(32)))
 else:domain=list(itertools.product((1,2,31,63,64,99,100,127),(-128,-127,-80,-1,0,1,80,127),(-128,-80,0,80,127),range(2)))
 for values in domain:
  n+=1;g=bytearray(rng.randbytes(3200));cfg=bytearray(rng.randbytes(512));entry=bytearray(rng.randbytes(320));oldx=rng.getrandbits(16);oldy=rng.getrandbits(16)
  r=b.Registers([0]*16+[b.d.SP]);r[9]=G;r[12]=REC;r[7]=REC;r[1]=CFG;r[4]=CFG+250;args=();return_count=1;delta={};cont=0;x=oldx;y=oldy
  if name=='route':
   op=values[0];entry[11]=op;args=(op,);cont={0:0,1:1,2:2,4:4,6:5,8:6}.get(op,3)
   if op in (0,1):
    for off,v in ((109,0),)if op==0 else ((109,0),(108,1),(113,0)):
     if g[off]!=v:delta[G+off]=v
  elif name.startswith('gate14'):
   cfg[247],cfg[255]=values[:2];cont=int(cfg[247]==14 and cfg[255]==0);args=(OUT,)
   if cont:x=0
  else:
   mag,sx,sy,_=values;g[3009]=mag;g[3003]=rng.randrange(256);g[3006]=rng.randrange(256);cfg[250]=sx&255;cfg[251]=sy&255
   if name=='motion11':cfg[247]=11;scx,scy=sx,sy;ox,oy=signed(entry[262]),signed(entry[263]);args=(OUT,REC)
   elif name=='scale_alt':cfg[249]=sx&255;cfg[250]=sy&255;scx,scy=sx,sy;ox=oy=0;args=(OUT,CFG+250)
   else:entry[262]=sx&255;entry[263]=sy&255;scx,scy=sx,sy;ox=oy=0;args=(OUT,REC)
   factor=mag//2+6 if mag<=63 else mag-26 if mag<=99 else 2*mag-126
   vx=trunc(signed(g[3003])*factor,mag);vy=trunc(signed(g[3006])*factor,mag)
   x=(trunc(vx*scx,80)+ox)&65535;y=(trunc(vy*scy,80)+oy)&65535;r[2]=mag;return_count=0
  m=dict(enumerate(g,G))|dict(enumerate(cfg,CFG))|dict(enumerate(entry,REC))|b.d.write(OUT,2,oldx)|b.d.write(OUT+2,2,oldy)
  cdelta=delta|{k:v for k,v in (b.d.write(OUT,2,x)|b.d.write(OUT+2,2,y)).items()if v!=m[k]}
  M=b.Mem(5,n,m);sp=b.d.SP-52;M.stack_alloc(sp,b.d.SP);r[16]=sp;M.update(b.d.write(sp+46,2,oldx)|b.d.write(sp+44,2,oldy));of=set();boundary.clear()
  try:
   b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=boundary[:];actual=(b.read(M,sp+46,2),b.read(M,sp+44,2))
   c,ct,cr,cf=b.run(root,True,True,args,5,n,return_count,m)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
  expect=(cont,)if return_count else ()
  if o!=delta or c[1]!=cdelta or actual!=(x,y)or a!=[cont]or c[0]!=expect:
   counts[(name,'mismatch')]+=1
   if len(bad)<16:bad.append(dict(island=name,values=values,stock=o,candidate=c,expected=delta,expected_candidate=cdelta,stock_route=a,stock_pair=actual,expected_pair=(x,y),expected_route=cont))
   continue
  counts[(name,'matched')]+=1
  for owner,paddr in of:paths[name if owner==root else hex(owner)].add(paddr)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='actual live-frame mapped action dispatch, three config14 gates and four motion scale/add branches using actual curve closure, no actual device/effect')
(D/'gamepad-motion-branches-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
