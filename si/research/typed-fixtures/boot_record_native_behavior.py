"""Actual app-core startup live frame after bounded record read results.
Ordinary C normalization and exact branch decision, no NVM read/write."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass213';BASE=0x1e2bfa4;G=29456;CFG=10592;RECORD=0x600100
islands={
'name':(0x1e2c58c,(0x1e2c5be,)),
'pair_defaults':(0x1e2c5cc,(0x1e2c5da,)),
'setting601':(0x1e2c5e8,(0x1e2c600,)),
'two_values':(0x1e2c612,(0x1e2c63c,)),
'runtime_defaults':(0x1e2c64e,(0x1e2c684,)),
'address_check':(0x1e2c698,(0x1e2c6bc,0x1e2c6d2)),
'address_check_current':(0x1e2c6e0,(0x1e2c6ee,0x1e2c700)),
'address_copy':(0x1e2c700,(0x1e2c70e,)),
'calibration_copy':(0x1e2c71c,(0x1e2c740,)),
}
by_root={r:s for r,s in islands.values()}
P=D/'boot_record_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
inst=b.a.inst[BASE];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock={}
bind={'game':G,'config':CFG,'copy_to':0x1e3cc00}
def resolve(z):return bind[z.name],'decoded software data / local helper'
if 'copy_to'in allowed:
 a=bind['copy_to'];blob,rr=relocate(E,E.one('copy_to'),a,resolve);programs[a]=b.Program(blob,a,0,allowed['copy_to'],{})
for name,(root,stops)in islands.items():
 assert all(p in {a for a,n,t in inst}for p in (root,*stops))
 sym='native_boot_'+name;blob,rr=relocate(E,E.one(sym),root,resolve);programs[root]=b.Program(blob,root,0,allowed[sym],{});meta[name]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),start=hex(root),boundaries=[hex(i)for i in stops])
 stock[root]=b.Program(b.a.read(lo,hi-lo),lo,root-lo,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(programs if c else stock)[a]if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified boot dependency '+hex(a)))
boundary=[]
def stop_at(root,pc):
 if root in by_root and pc in by_root[root]:boundary.append(by_root[root].index(pc));return True
 return False
b.stop_at=stop_at
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1
exec(src.replace(point,'        if not compiled and (not todo or todo[0]) and stop_at(root,program.base+pc):return\n'+point),b.__dict__)
rng=random.Random(213);counts=collections.Counter();refs=collections.Counter();paths=collections.defaultdict(set);bad=[];n=0
domains={
'name':(-1,0,1,7,16,31,32,33,64,127),
'pair_defaults':(-1,0,1,2,255),
'setting601':(-1,0,1,255),
'two_values':(-1,0,2,3,36),
'runtime_defaults':(-1,0,1,255),
'address_check':(-1,0,1,5,6,7,255),
'address_check_current':(0,),
'address_copy':(0,),
'calibration_copy':(-1,0,9,10,255),
}
for name,(root,stops)in islands.items():
 for length,pattern in itertools.product(domains[name],range(4)):
  for rep in range(32):
   n+=1;g=bytearray(rng.randbytes(1450));cfg=bytearray(rng.randbytes(512));data=bytearray(rng.randbytes(128));value=rng.randrange(256)
   if pattern==1:data[:6]=bytes(6);g[614:620]=bytes(6)
   elif pattern==2:data[:6]=bytes([255])*6;g[614:620]=bytes([255])*6
   elif pattern==3:data[:6]=bytes(range(6));g[614:620]=bytes(range(6))
   a=bytearray(g);q=bytearray(cfg);cont=0
   if name=='name':
    if length>=0:
     q[164:196]=bytes(32);q[164:164+min(length,32)]=data[:min(length,32)]
     if length>=32:q[195]=0
   elif name=='pair_defaults':
    if length<0:q[205:207]=bytes([136])*2
   elif name=='setting601':a[1062]=10
   elif name=='two_values':a[1061],a[1060]=(6,22)if length<1 else data[:2]
   elif name=='runtime_defaults':
    a[1086]=7 if length<0 else value;a[1056]=a[1058]=30;a[1057]=a[1060];a[1059]=127;a[1084:1086]=(330).to_bytes(2,'little');a[1080:1084]=(22282420).to_bytes(4,'little')
   elif name=='address_check':cont=int(length==6 and data[:6]not in (bytes(6),bytes([255])*6))
   elif name=='address_check_current':cont=int(g[614:620]!=bytes([255])*6)
   elif name=='address_copy':q[196:202]=data[:6]
   elif name=='calibration_copy':
    if length>=1:q[48:57]=data[:9]
   m=dict(enumerate(g,G))|dict(enumerate(cfg,CFG))|dict(enumerate(data,RECORD));delta={G+i:v for i,v in enumerate(a)if v!=g[i]};delta.update({CFG+i:v for i,v in enumerate(q)if v!=cfg[i]})
   r=b.Registers([0]*16+[b.d.SP]);r[0]=r[4]=length&0xffffffff;r[6]=CFG;r[7]=G;r[9]=31540600
   if name=='address_check_current':r[4]=G+614
   M=b.Mem(5,n,m);sp=b.d.SP-320;M.stack_alloc(sp,b.d.SP);r[16]=sp;M.update(dict(enumerate(data,sp+192)));M.update(dict(enumerate(data[:36],sp+156)));M.update(dict(enumerate(data[:6],sp+149)));M.update(dict(enumerate(data[:9],sp+128)));M.update({sp+155:value});M.update(dict(enumerate(bytes(6),sp+140)))
   args=(length&0xffffffff,RECORD)if name in ('name','two_values','address_check','calibration_copy')else (length&0xffffffff,value)if name=='runtime_defaults' else (length&0xffffffff,)if name=='pair_defaults' else (RECORD,)if name=='address_copy'else ()
   of=set();boundary.clear()
   try:
    b.execute(root,False,True,r,M,[3000],[],of);o=M.diff();route=boundary[:]
    c,ct,cr,cf=b.run(root,True,True,args,5,n,1,m)
   except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(name,str(ex))]+=1;continue
   if o!=delta or c[1]!=delta or route!=[cont]or c[0]!=(cont,):
    counts[(name,'mismatch')]+=1
    if len(bad)<16:bad.append(dict(island=name,length=length,pattern=pattern,stock=o,candidate=c,expected=delta,stock_route=route,candidate_route=c[0],expected_route=cont))
    continue
   counts[(name,'matched')]+=1;paths[name].update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={k:sorted(v)for k,v in paths.items()},source_objects=meta,scope='nine actual startup post-read normalization/validation islands; stop before persistent write or generation, no real NVM or hardware')
(D/'boot-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:2]);assert not bad and not refs
