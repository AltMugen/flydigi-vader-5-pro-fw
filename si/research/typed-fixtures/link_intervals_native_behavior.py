"""Whole pure-RAM original link interval policy vs native C and previously
independently recovered index-based model; no timer, radio or hardware."""
import pathlib,sys,os,json,re,subprocess,random,collections,ctypes
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass195';ROOT=0x1e04aa8;HEAD=0x2988;BASE=0x600100
P=D/'link_intervals.o';E=Elf(str(P),P.read_bytes());blob,rr=relocate(E,E.one('native_link_intervals'),ROOT,lambda z:(HEAD,'verified native circular list head') if z.name=='stock_link_head' else (_ for _ in ()).throw(ValueError(z.name)))
allowed={int(m[1],16) for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines() if (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};program=b.Program(blob,ROOT,0,allowed,{})
old=b.bodies;b.bodies=lambda a,c:program if c and a==ROOT else old(a,c)
U8=ctypes.c_uint8;f=ctypes.CDLL(str(D/'link_intervals_model.so')).link_model;f.argtypes=[ctypes.POINTER(U8),ctypes.POINTER(U8),ctypes.c_uint,ctypes.c_uint];f.restype=ctypes.c_uint
rng=random.Random(195);counts=collections.Counter();paths=set();bad=[];ref=collections.Counter();n=0
ptr=lambda i:BASE+32*(i-1)
while n<4096:
 order=rng.sample(range(1,9),rng.randrange(9));id=rng.randrange(1,9);data=bytearray(rng.randbytes(96));modes=[rng.choice([0,1,2,16,32,64,128,255]) for i in range(8)]
 if sum(modes[j-1] in (32,128) for j in order)>2:continue
 for i in range(8):
  data[i*12]=rng.choice([1,2,3]);data[i*12+6:i*12+8]=modes[i].to_bytes(2,'little')
  if rng.randrange(3)==0:data[i*12+10:i*12+12]=bytes(2)
 m={ptr(i+1)+j:v for i in range(8)for j,v in enumerate(data[12*i:12*i+12])};chain=[HEAD]+[ptr(i)+16 for i in order]
 for i,p in enumerate(chain):m.update(b.d.write(p,4,chain[(i+1)%len(chain)]));m.update(b.d.write(p+4,4,chain[(i-1)%len(chain)]))
 expected=(U8*96).from_buffer_copy(data);assert f(expected,(U8*8)(*order),len(order),id);delta={ptr(i+1)+j:v for i in range(8)for j,v in enumerate(bytes(expected)[12*i:12*i+12]) if v!=data[i*12+j]};n+=1
 try:o,ot,orr,of=b.run(ROOT,False,True,(ptr(id),),5,n,0,m);c,ct,cr,cf=b.run(ROOT,True,True,(ptr(id),),5,n,0,m)
 except (b.Refusal,ValueError,TypeError)as ex:ref[str(ex)]+=1;continue
 if o!=c or o[1]!=delta:
  if len(bad)<16:bad.append(dict(case=n,order=order,id=id,modes=modes,stock=o,compiled=c,expected=delta))
  counts['mismatch']+=1;continue
 counts['matched']+=1;paths.update(p for f,p in of)
report=dict(root=hex(ROOT),stock_bytes=sum(n for p,n,t in b.a.inst[ROOT]),compiled_bytes=len(blob),direct_exact=blob==b.a.read(ROOT,len(blob)),relocations=rr,tests=n,counts=counts,refusals=ref,mismatches=bad,sampled_addresses=sorted(paths));(D/'link-intervals-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('sampled_addresses','mismatches','relocations')else len(v) for k,v in report.items()});print(bad[:1])
