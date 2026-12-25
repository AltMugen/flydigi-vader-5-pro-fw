"""Bounded variadic dispatcher record cases, actual original entry and verified
jump table, actual ABI-independent typed C, independent byte-array model."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass215';ROOT=0x1e19962;OBJ=0x600100;REC=0x600200;DATA=0x601000
P=D/'link_record_dispatch_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line))};blob,rr=relocate(E,E.one('native_link_record_dispatch'),ROOT,lambda z:({'memcpy':0x1127a8}[z.name],'actual ROM memcpy'));program=b.Program(blob,ROOT,0,allowed,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
site=0x1e1998e-lo;start=site+2;assert b.d.dec.decode(stock.blob,0x1e1996c-lo)[3].startswith('if (r1 > 23)');entries={start+i*2:stock.blob[start+i*2:start+i*2+2]for i in range(24)};assert all(start+2*int.from_bytes(v,'little')in stock.allowed for v in entries.values());stock.tables[site]=entries
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified link dependency '+hex(a)))
# At the original epilogue, all selected branches have completed their RAM
# effects. The extra caller argument-home adjustment is not an output ABI.
pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e19962 and program.base+pc==0x1e19e2c:return\n'+pt),b.__dict__)
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+8 and k in self.override:return self.override[k]
  return super().getbyte(k)
def original(m,cmd,arg,extra,seed):
 m=m|b.d.write(b.d.SP,4,arg)|b.d.write(b.d.SP+4,4,extra);M=Mem(5,seed,m);R=b.Registers([OBJ,cmd,arg,extra]+[0]*12+[b.d.SP]);f=set();b.execute(ROOT,False,True,R,M,[3000],[],f);return M.diff(),f
rng=random.Random(2157);counts=collections.Counter();refs=collections.Counter();bad=[];path=set();n=0
for cmd,rep in itertools.product((0,1,2,9,10,11,12,14,15,16,17,18,21,22,23,24,255),range(192)):
 n+=1;a=bytearray(rng.randbytes(700));data=bytearray(rng.randbytes(40));data[0]=rep%32;v=(0,1,255,256,65535,0xffffffff,rng.getrandbits(32))[rep%7];arg=DATA if cmd in (0,1,21,22)else v;extra=DATA;m=dict(enumerate(a,REC))|dict(enumerate(data,DATA))|b.d.write(OBJ,4,REC);e=bytearray(a)
 def set16(off,val):e[off:off+2]=(val&65535).to_bytes(2,'little')
 def get16(off):return int.from_bytes(e[off:off+2],'little')
 if cmd in (0,1):off=428 if cmd==0 else 436;length=8 if cmd==0 else 16;e[off:off+length]=data[:length]
 elif cmd==2:set16(6,get16(6)|8);e[360]=bool(v&255);e[361:367]=data[:6];e[82:88]=data[:6]
 elif cmd==9:set16(60,(get16(60)&0x7e)|0x11|(0x100 if v&255 else 0));e[62:68]=data[:6];set16(8,get16(8)&0xfff7)
 elif cmd in (10,11):e[417 if cmd==10 else 416]=v&255
 if cmd in (10,11) and not(v&255):off=420 if cmd==10 else 424;e[off:off+4]=bytes(4);e[418 if cmd==10 else 419]=0
 elif cmd==15:set16(490,v)
 elif cmd==17:e[500]=v&255
 elif cmd==18:e[501]=v&255
 elif cmd in (21,22):off=526 if cmd==21 else 558;e[off:off+1+data[0]]=data[:1+data[0]];e[590]=1
 elif cmd==23:set16(346,v)
 delta={REC+i:x for i,x in enumerate(e)if x!=a[i]}
 try:o,of=original(m,cmd,arg,extra,n);c,ct,cr,cf=b.run(ROOT,True,True,(REC,cmd,arg,extra),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(cmd,str(ex))]+=1;continue
 if o!=delta or c[1]!=delta:
  counts[(cmd,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(cmd=cmd,arg=arg,stock={hex(k-REC):v for k,v in o.items()},compiled={hex(k-REC):v for k,v in c[1].items()},expected={hex(k-REC):v for k,v in delta.items()}))
  continue
 counts[(cmd,'matched')]+=1;path.update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(ROOT):sorted(path)},direct_exact={},source_objects=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),scope='bounded link record dispatch software-only cases, actual original table, explicit typed inputs, stop before original variadic epilogue; no radio or hardware')
(D/'link-record-dispatch-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print(len(path),bad[:2]);assert not bad and not refs
