"""Actual original scheduler live-frame islands, native ordinary C and
independent state/branch transition model. Stops before hardware or timer."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass210';BASE=0x1e0b4c6;G=29456
islands={
' timeout':(0x1e0b526,(0x1e0b716,0x1e0b7cc,0x1e0bdee)),
' watchdog':(0x1e0b654,(0x1e0b778,0x1e0b740,0x1e0b688)),
' mode_gate':(0x1e0b68e,(0x1e0ba18,0x1e0b832,0x1e0b9b0,0x1e0ba0a)),
' start_state':(0x1e0b8c2,(0x1e0b938,)),
' report_watch':(0x1e0bb1e,(0x1e0be7e,0x1e0bbbe,0x1e0bc5e,0x1e0bb58)),
' report_account':(0x1e0bc62,(0x1e0be7e,0x1e0bca2)),
' clear_pending':(0x1e0bffa,(0x1e0ba18,0x1e0c034)),
' mode_start':(0x1e0bf6e,(0x1e0bd68,0x1e0bd72)),
' disconnect_gate':(0x1e0b57c,(0x1e0bef2,0x1e0b7fe,0x1e0b854,0x1e0be18,0x1e0be2a,0x1e0b5c2)),
' link_flags':(0x1e0baac,(0x1e0bb1e,0x1e0bae4)),
}
islands={k.strip():v for k,v in islands.items()};by_root={start:stops for start,stops in islands.values()}
P=D/'scheduler_islands_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock={}
for name,(root,stops)in islands.items():
 assert all(p in {a for a,n,t in inst}for p in (root,*stops))
 sym='native_scheduler_'+name;blob,rr=relocate(E,E.one(sym),root,lambda z:(G,'actual stock software RAM base'));programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),start=hex(root),boundaries=[hex(i)for i in stops])
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in inst},{})
# Original mode start table six cases, exact unsigned >= bound.
p=stock[islands['mode_start'][0]];pc=0x1e0bf7c-lo;start=pc+2
assert b.d.dec.decode(p.blob,0x1e0bf76-lo)[3].startswith('if (r1 > 5)')
entries={start+i:p.blob[start+i:start+i+1]for i in range(6)}
assert all(start+2*v[0]in p.allowed for v in entries.values());p.tables[pc]=entries
b.bodies=lambda a,c:(programs if c else stock)[a]if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified scheduler dependency '+hex(a)))
boundary=[]
def stop_at(root,pc):
 if pc in by_root[root]:boundary.append(by_root[root].index(pc));return True
 return False
b.stop_at=stop_at
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1
exec(src.replace(point,'        if not compiled and stop_at(root,program.base+pc):return\n'+point),b.__dict__)
rng=random.Random(210);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0
def model(name,m):
 a=bytearray(m)
 def r(off,n=1):return int.from_bytes(a[off:off+n],'little')
 def w(off,v,n=1):a[off:off+n]=(v&((1<<(8*n))-1)).to_bytes(n,'little')
 mode=r(92)
 if name=='timeout':
  if r(290)&1:return 0,a
  if r(150,2)<3:return 1,a
  w(150,0,2);w(360,r(360,4)|65536,4);w(97,17);w(107,25);w(512,1);w(500,3,4);w(1327,3 if mode==20 else 0);return 2,a
 if name=='watchdog':
  w(328,r(328,4)&~8192,4)
  if r(44):w(44,r(44)-1)
  # Original only raises when a nonzero countdown becomes zero.
  if m[44]==1:w(99,1)
  return (0 if not r(496)else 2 if r(348)else 1),a
 if name=='mode_gate':
  if mode not in (15,18,19,20):return 0,a
  f=r(288,4);w(360,f,4)
  if f&65536:return 1,a
  if r(150,2)<2:return 2,a
  w(150,0,2);w(360,f|65536,4);w(97,17);w(107,25);w(512,1);return 3,a
 if name=='start_state':
  for off in (101,488,444,440,1327):w(off,0)
  w(47,1)
  on=mode in (18,19)or(mode==15 and r(41)!=0)
  w(62,int(on));w(154,0 if on else 200,2);w(61,int(not on));w(101,int(not on));w(97,17 if on else 1);w(328,r(328,4)&~8192,4);return 0,a
 if name=='report_watch':
  if not r(488):return 0,a
  flag=r(440)&1
  if not r(444):
   if flag:
    for off in (58,59):w(off,0)
    w(97,17)
   w(440,0)
   return 2,a
  if not flag:return 1,a
  if not r(49):return 2,a
  w(49,r(49)-1)
  return (2 if r(49)or r(344)else 3),a
 if name=='report_account':
  if not r(444):return 0,a
  if r(452,4)<=((r(448,4)+2)&0xffffffff):return 1,a
  w(106,min((r(106)+1)&255,6))
  if r(364,4)==0 or r(364,4)&0x80000000:w(448,0,4);w(452,0,4)
  return 0,a
 if name=='clear_pending':
  w(496,0);w(536,0)
  return int(mode==18 and r(120)>=3 and bool(r(332,4)&(1<<18))and bool(r(290)&1)),a
 if name=='mode_start':
  if mode==20:
   for off,val in ((92,20),(43,15),(1326,1),(1327,1),(97,1),(107,8)):w(off,val)
   return 1,a
  if mode==15:
   if r(41):w(42,10);w(43,2)
   else:w(43,1)
  elif mode==18:w(43,15)
  elif mode==19:w(43,3)
  w(61,1);return 0,a
 if name=='disconnect_gate':
  return (0 if not r(224)else 1 if mode!=18 else 2 if r(332,4)&0xc0000 else 3 if r(328,4)&0x8000000 or not r(48)else 4 if r(120)<3 else 5),a
 if name=='link_flags':
  f=r(328,4);f=(f|0x10000000)if r(516)else f&~128;w(328,f,4)
  return int(bool(f&128)and bool(f&8192)and(mode!=18 or r(120)>=3)),a
 raise AssertionError(name)
# Deterministic path-targeted edge matrix with random unrelated bytes.
domains={
 'timeout':[(290,1,(0,1,2,255)),(150,2,(0,1,2,3,4,65535)),(92,1,(15,18,20,255))],
 'watchdog':[(44,1,(0,1,2,255)),(496,1,(0,1)),(348,1,(0,1))],
 'mode_gate':[(92,1,(0,15,16,17,18,19,20,21,255)),(288,4,(0,65536,0xffffffff)),(150,2,(0,1,2,65535))],
 'start_state':[(92,1,(0,15,16,17,18,19,20,255)),(41,1,(0,1,255))],
 'report_watch':[(488,1,(0,1)),(444,1,(0,1)),(440,1,(0,1,2,255)),(49,1,(0,1,2,255)),(344,1,(0,1))],
 'report_account':[(444,1,(0,1)),(448,4,(0,1,0xfffffffe,0xffffffff)),(452,4,(0,1,2,3,4,0xffffffff)),(106,1,(0,5,6,254,255)),(364,4,(0,1,0x7fffffff,0x80000000))],
 'clear_pending':[(92,1,(0,18,19)),(120,1,(0,2,3,255)),(332,4,(0,0x40000,0xffffffff)),(290,1,(0,1,2,255))],
 'mode_start':[(92,1,(0,14,15,16,17,18,19,20,21,255)),(41,1,(0,1,255))],
 'disconnect_gate':[(224,1,(0,1)),(92,1,(0,18,19)),(332,4,(0,0x40000,0x80000,0xc0000)),(328,4,(0,0x8000000)),(48,1,(0,1)),(120,1,(0,2,3,255))],
 'link_flags':[(516,1,(0,1)),(328,4,(0,128,8192,8320,0xffffffff)),(92,1,(0,18,19)),(120,1,(0,2,3,255))],
}
for name,(root,stops)in islands.items():
 domain=domains[name]
 for values in itertools.product(*(v for off,width,v in domain)):
  for rep in range(2):
   n+=1;g=bytearray(rng.randbytes(1450))
   for (off,width,_),v in zip(domain,values):g[off:off+width]=v.to_bytes(width,'little')
   cont,expect=model(name,g);m=dict(enumerate(g,G));delta={G+i:v for i,v in enumerate(expect)if v!=g[i]}
   r=b.Registers([0]*16+[b.d.SP]);r[8]=G;r[10]=0;r[15]=1;r[9]=3;r[12]=7;r[11]=488;r[13]=440;r[4]=31540964;r[7]=10592;r[2]=g[92];r[1]=int.from_bytes(g[328:332],'little')
   M=b.Mem(5,n,m);of=set();boundary.clear()
   try:
    b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();a=boundary[:]
    c,ct,cr,cf=b.run(root,True,True,(),5,n,1,m)
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
   if o!=delta or c[1]!=delta or a!=[cont]or c[0]!=(cont,):
    counts[(name,'mismatch')]+=1
    if len(bad)<16:bad.append(dict(island=name,values=values,stock=o,candidate=c,expected=delta,stock_route=a,candidate_route=c[0],expected_route=cont))
    continue
   counts[(name,'matched')]+=1
   paths[name].update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='ten actual live-frame scheduler state islands with exact continuation selectors, no actual scheduler iteration or hardware calls')
(D/'scheduler-islands-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
