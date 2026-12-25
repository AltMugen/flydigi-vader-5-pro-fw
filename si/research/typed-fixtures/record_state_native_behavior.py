"""Finite already-allocated volatile software records; no radio/transport/allocator."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass223';ROOT=0x1e1d04e;STATE=0x1e1e152;S=0x600100;F=0x601000;OUT=0x602000;LINK=0x603000;REC=0x604000;TAB=31540592+278
P=D/'record_state_native.o';E=Elf(str(P),P.read_bytes());programs={};stock={};meta={};allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in [('natural_record_decode',ROOT),('natural_idle_state',STATE)]:
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'memcpy':0x1127a8,'record_config':19800,'record_intervals':TAB}[z.name],'actual ROM or constant address'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
for root,sites in [(ROOT,[(0x1e1d088,7),(0x1e1d0ac,7),(0x1e1d166,65),(0x1e1d212,32)]),(STATE,[(0x1e1e1fa,16),(0x1e1e31a,8),(0x1e1e3dc,9)])]:
 p=stock[root]
 for addr,n in sites:
  site=addr-p.base;start=site+2;t={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(n)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in t.values());p.tables[site]=t
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stops=[]
def boundary(root,pc):
 if root==STATE and pc==0x1e1e304:stops.append(2);return True
 return False
b.boundary=boundary;pt="        if pc not in program.allowed:raise Refusal";src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,"        if not compiled and boundary(root,program.base+pc):return\n"+pt),b.__dict__)
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+4 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,args,m,n):
 R=b.Registers(list(args[:4])+[0x5a5a0000+i for i in range(len(args[:4]),16)]+[b.d.SP]);M=Mem(5,n,m|({}if len(args)<=4 else b.d.write(b.d.SP,4,args[4])));f=set();b.execute(root,compiled,True,R,M,[5000],[],f);return R[0],M.diff(),f
rng=random.Random(2231);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
cases=[(0,k)for k in(1,2,5,255)]+[(248,0)]+[(252,k)for k in(0,4,5,6,66,102,255)]+[(254,k)for k in(1,2,4,13,16,21,26,30,31,32)]+[(6,k)for k in(0,1,2,3,7,255)]+[(8,k)for k in(0,1,2,3,7,255)]+[(k,0)for k in(66,68,70,72,80,86,96,120,122,126,128,130)]
for (kind,sub),rep in itertools.product(cases,range(64)):
 n+=1;s=bytearray(rng.randbytes(256));frame=bytearray(rng.randbytes(96));link=bytearray(rng.randbytes(256));rec=bytearray(rng.randbytes(256));out=bytearray(rng.randbytes(8));frame[32]=kind|(rep&1);frame[33]=sub;frame[34]=1+rep%4;frame[35]=0 if sub==25 else 1+rep%9;frame[36]=0 if sub==25 else frame[36];frame[37]=rep%4;s[80]|=1
 for off,val in ((116,LINK),(124,REC),(136,REC)):s[off:off+4]=val.to_bytes(4,'little')
 m=dict(enumerate(s,S))|dict(enumerate(frame,F))|dict(enumerate(out,OUT))|dict(enumerate(link,LINK))|dict(enumerate(rec,REC));ss=bytearray(s);oo=bytearray(out);ll=bytearray(link);rr=bytearray(rec);p=frame[32:];ss[0]=rep&1;oo[0]=kind
 if kind==252:oo[1]=sub
 elif kind==254:
  oo[1]=sub
  if sub in(1,2):oo[2]=p[3]
  if sub==4:ss[90+8*p[2]:98+8*p[2]]=p[4:12]
 elif kind in(6,8):oo[1]=(sub*2)&255
 elif kind in(66,68):ll[44]|=2 if kind==66 else 1
 elif kind==80:ss[90:98]=p[1:9]
 elif kind==86:
  ss[40]=10;ss[77]=0
  for a,v in ((6,p[1]),(8,p[2]),(9,p[3]),(10,p[4]),(12,p[5]),(13,p[5]),(14,p[6])):rr[a]=v
  rr[16:18]=rr[18:20]=b.a.read(TAB+2*p[5],2)
 elif kind in(126,128):
  off=176 if kind==126 else 160;rr[off:off+16]=p[1:17]
  if kind==126:rr[195]|=16
 delta={base+i:v for base,buf,old in ((S,ss,s),(OUT,oo,out),(LINK,ll,link),(REC,rr,rec))for i,v in enumerate(buf)if v!=old[i]}
 try:o,od,of=run(ROOT,False,(S,F,OUT,OUT+1,OUT+2),m,n);c,cd,cf=run(ROOT,True,(S,F,OUT,OUT+1,OUT+2),m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(kind,sub,str(ex))]+=1;continue
 if od!=delta or cd!=delta:
  counts[(kind,sub,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(kind=kind,sub=sub,stock={hex(k):v for k,v in od.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if od.get(k)!=v},candidate_match=cd==delta))
  continue
 counts[(kind,sub,'matched')]+=1;paths[ROOT].update(p for f,p in of)
# No input frame: safe default states and subtypes only. A nonzero event
# pointer is initialized but its command chosen so no external call is taken.
for (state,sub),rep in itertools.product([(0,k)for k in(0,1,25,26,27,62,63,64,65,255)]+[(4,k)for k in(0,1,30,31,32,34,36,65,255)]+[(9,k)for k in(0,1,48,52,60,61,255)]+[(10,k)for k in(0,1,255)]+[(13,k)for k in(0,1,11,82,83,255)]+[(14,k)for k in(0,1,79,80,81,82,83,84,85,86,255)if k not in(84,86)]+[(15,0)],range(24)):
 n+=1;s=bytearray(rng.randbytes(256));s[40]=state;s[41]=sub;s[43]=0;ev=bytearray(rng.randbytes(64));ev[:4]=(0).to_bytes(4,'little');m=dict(enumerate(s,S))|dict(enumerate(ev,F));
 try:o,od,of=run(STATE,False,(S,0,F),m,n);c,cd,cf=run(STATE,True,(S,F),m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(state,sub,str(ex))]+=1;continue
 if od or cd or o!=0 or c!=0:
  counts[(state,sub,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(state=state,sub=sub,stock=od,candidate=cd,returns=[o,c]))
  continue
 counts[(state,sub,'matched')]+=1;paths[STATE].update(p for f,p in of)
# State transition 0/26 on software event 1035, pre-callback boundary.
for rep in range(256):
 n+=1;s=bytearray(rng.randbytes(256));s[40]=0;s[41]=26;ev=bytearray(rng.randbytes(64));ev[:4]=(1035).to_bytes(4,'little');m=dict(enumerate(s,S))|dict(enumerate(ev,F));ss=bytearray(s);ss[40]=1;ss[41]=34;ss[58:74]=ev[4:20];delta={S+i:v for i,v in enumerate(ss)if v!=s[i]};stops.clear()
 try:o,od,of=run(STATE,False,(S,0,F),m,n);c,cd,cf=run(STATE,True,(S,F),m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if od!=delta or cd!=delta or stops!=[2]or c!=2:
  counts['transition_mismatch']+=1
  if len(bad)<16:bad.append(dict(stock=od,candidate=cd,expected=delta,stops=stops[:],return_value=c))
  continue
 counts[(0,26,'matched')]+=1;paths[STATE].update(p for f,p in of)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='guarded volatile preallocated record decode and no-input idle state; no actual packet submission or external callback')
(D/'record-state-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
