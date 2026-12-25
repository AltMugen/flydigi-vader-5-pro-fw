"""Pure software clock measurement history, original live IRQ frame after
sample read to before re-enable. No actual sample source/timer/IRQ; only
explicit recalibration policy request intent."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass204';G=29456;ROOT=0x1e0cd5c;START=0x1e0cd6a;STOP=0x1e0ce06;RECAL=0x1e0ccda
P=D/'clock_measure_native.o';E=Elf(str(P),P.read_bytes());bind={'stock_game':G,'stock_recalibrate':RECAL};blob,rr=relocate(E,E.one('clock_measure_sample_native'),ROOT,lambda z:(bind[z.name],'decoded software ABI / explicit policy boundary'));allow={int(m[1],16)for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};program=b.Program(blob,ROOT,0,allow,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,START-lo,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified measurement dependency '+hex(a)))
src=inspect.getsource(b.execute);point='        if pc not in program.allowed:raise Refusal';assert src.count(point)==1;exec(src.replace(point,'        if root==0x1e0cd5c and not compiled and program.base+pc==0x1e0ce06:return\n'+point),b.__dict__)
execute=b.execute;capture=[];assert b.a.out[0x1e0cdfc]=={('direct',RECAL)}
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==RECAL:capture.append('recalibrate');return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs
rng=random.Random(2046);counts=collections.Counter();refs=collections.Counter();bad=[];paths=set();n=0
R=lambda m,a,n=4:sum(m[G+a+i]<<(8*i)for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(G+a,n,v&((1<<(8*n))-1)))
for sample,past,phase,pending,pattern in itertools.product((0,1,100,0x7fffffff,0xffffffff),(False,True),(0,1,18,19,20,255),(0,1,0xffffffff),range(4)):
 n+=1;m=dict(enumerate(rng.randbytes(3364),G));W(m,548,rng.randrange(1,256),1);W(m,79,phase,1);W(m,560,pending)
 history=[rng.getrandbits(32)for _ in range(20)]if pattern&1 else [0xffffffff]*20
 if not past:history[0]=0
 for i,v in enumerate(history):W(m,3284+4*i,v)
 exp=dict(m);want=[]
 if sample:
  history=history[1:]+[sample]if history[0]else [sample]*20
  for i,v in enumerate(history):W(exp,3284+4*i,v)
  W(exp,552,(sum(history)&0xffffffff)//20)
  if phase<=19 and pending:
   W(exp,79,phase+1,1)
   if phase==19:W(exp,79,255,1);want.append('recalibrate');W(exp,560,0)
 delta={k:v for k,v in exp.items()if v!=m[k]}
 try:
  r=b.Registers([0]*16+[b.d.SP]);r[1]=sample;M=b.Mem(5,n,m);of=set();capture.clear();b.execute(ROOT,False,True,r,M,[3000],[],of);o=M.diff();oc=capture[:]
  capture.clear();c,ct,cr,cf=b.run(ROOT,True,True,(sample,),5,n,0,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c[1]or o!=delta or oc!=want or capture!=want:
  counts['mismatch']+=1
  if len(bad)<16:bad.append(dict(sample=sample,past=past,phase=phase,pending=pending,pattern=pattern,stock=o,compiled=c[1],expected=delta,stock_calls=oc,compiled_calls=capture[:],want_calls=want))
  continue
 counts['matched']+=1;counts['recalibrate intents']+=len(want);paths.update(p for f,p in of)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths=sorted(paths),source_object=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob)),scope='original live-frame software sample rolling history after acquisition, before re-enable/physical calibration. Explicit calibration intent only.')
(D/'clock-measure-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_object')else len(v)for k,v in report.items()});print(bad[:1]);assert not bad and not refs
