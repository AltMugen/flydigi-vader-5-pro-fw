"""Actual original scoped config read response after checksum validation,
against ordinary target C and independent response model. No real transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass212';ROOT=0x1e06f48;START=0x1e070de;STOP=0x1e07116;SEND=0x1e05068;G=29456
P=D/'usb_config_read_native.o';E=Elf(str(P),P.read_bytes());blob,rr=relocate(E,E.one('native_usb_config_read'),ROOT,lambda z:({'game':G,'capture_usb_submit':SEND}[z.name],'actual software RAM/intent'));allow={int(m[1],16)for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};program=b.Program(blob,ROOT,0,allow,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,START-lo,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified read dependency '+hex(a)))
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1;exec(src.replace(point,'        if root==0x1e06f48 and not compiled and program.base+pc==0x1e07116:return\n'+point),b.__dict__)
execute=b.execute;capture=[]
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SEND:
  assert R[0]==G+1692 and R[1]==64;capture.append(bytes(M.getbyte(R[0]+i)for i in range(64)).hex());return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs

rng=random.Random(2128);n=0;good=0;paths=set();bad=[];refs=collections.Counter()
for pattern in (0,1,2,3):
 for rep in range(256):
  n+=1;g=bytearray(rng.randbytes(1800))
  if pattern==1:g[695:708]=bytes(13)
  elif pattern==2:g[695:708]=bytes([255])*13
  elif pattern==3:g[695:708]=bytes(range(13))
  m=dict(enumerate(g,G));q=bytes((85,170,160,96,80))+g[695:708]+g[1710:1756];want=[q.hex()]
  expected={G+1692+i:v for i,v in enumerate(q)if v!=g[1692+i]}
  r=b.Registers([0]*16+[b.d.SP]);r[4]=G;M=b.Mem(5,n,m);of=set()
  try:
   capture.clear();b.execute(ROOT,False,True,r,M,[3000],[],of);o=M.diff();a=capture[:]
   capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,(),5,n,0,m);z=capture[:]
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=expected or c[1]!=expected or a!=want or z!=want:
   if len(bad)<16:bad.append(dict(pattern=pattern,stock=o,candidate=c,expected=expected,stock_intent=a,candidate_intent=z,intent=want))
   continue
  good+=1;paths.update(p for f,p in of)
report=dict(tests=n,matched=good,refusals=dict(refs),mismatches=bad,root_paths={hex(ROOT):sorted(paths)},source_object=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),scope='scoped original USB config read response after unknown hardware pre-call; exact RAM and submission intent incl preexisting 46-byte tail, no device or persistent write')
(D/'usb-config-read-report.json').write_text(json.dumps(report,indent=2));print(n,good,len(paths),refs,bad[:1]);assert not bad and not refs
