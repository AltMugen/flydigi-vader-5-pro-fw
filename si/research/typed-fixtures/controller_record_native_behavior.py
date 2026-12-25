"""Pure record building and controller status buffer before transmission.
Original actual table, fifth-word stack ABI, exact RAM and scratch effects."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass218';REC=0x1e1a396;STATUS=0x1e10640;IN=0x600100;OUT=0x600400;DATA=0x600600;GAME=29456
roots={'native_link_record_build':REC,'native_controller_status_build':STATUS};bind=roots|{'game':GAME,'memcpy':0x1127a8};P=D/'controller_record_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM copy or RAM state'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
site=0x1e1a3a4-REC;tab=stock[REC].blob[site+2:site+9];assert b.d.dec.decode(stock[REC].blob,0x1e1a39c-REC)[3].startswith('if (r2 > 6)') and all(site+2+2*v in stock[REC].allowed for v in tab);stock[REC].tables[site]={site+2+i:bytes([v])for i,v in enumerate(tab)}
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
stop=[]
def boundary(pc,R,M):
 if pc!=0x1e106ca:return False
 assert R[1]==20 and M.stack(R[0]);stop.append(bytes(M.getbyte(R[0]+i)for i in range(20)));return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e10640 and boundary(program.base+pc,R,M):return\n'+pt),b.__dict__)
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+4 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,args,m,n):
 R=b.Registers(list(args[:4])+[0x5a5a0000+i for i in range(len(args[:4]),16)]+[b.d.SP]);M=Mem(5,n,m|({}if len(args)<=4 else b.d.write(b.d.SP,4,args[4])));f=set();stop.clear();b.execute(root,compiled,True,R,M,[3000],[],f);return M.diff(),stop[:],f
rng=random.Random(2182);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for typ,length,rep in itertools.product((0,1,2,3,4,5,6,7,255),(0,1,6,16,32,63),range(16)):
 n+=1;record=rng.randbytes(400);data=rng.randbytes(64);out=rng.randbytes(96);m=dict(enumerate(record,IN))|dict(enumerate(data,DATA))|dict(enumerate(out,OUT));e=bytearray(out);flags=int.from_bytes(e[12:14],'little')
 if typ in (0,2,6):flags=((flags&0xffc0)|typ)&0xff8f|(record[360]&1)<<6;e[12:14]=flags.to_bytes(2,'little');e[14]=length+6;e[16:22]=record[361:367];e[22:22+length]=data[:length]
 elif typ==1:flags=((flags&0xffc0)|1)&0xff81|(record[360]&1)<<6;flags=(flags&~0x80)|((record[367]&1)<<7);e[12:14]=flags.to_bytes(2,'little');e[14]=12;e[16:22]=record[361:367];e[22:28]=record[368:374]
 delta={OUT+i:v for i,v in enumerate(e)if v!=out[i]}
 try:o,os,of=run(REC,False,(IN,OUT,typ,length,DATA),m,n);c,cs,cf=run(REC,True,(IN,OUT,typ,length,DATA),m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(REC),str(ex))]+=1;continue
 if o!=delta or c!=delta:
  counts[(hex(REC),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(type=typ,length=length,stock=o,compiled=c,expected=delta))
  continue
 counts[(hex(REC),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for flag,rep in itertools.product((0,1,127,255),range(128)):
 n+=1;ident=rng.randbytes(4);a,b1,c1=[rng.getrandbits(32)for _ in range(3)];v=rng.randrange(256);want=bytes((172,192))+ident+bytes((255,255,a&255,0,int(flag!=0),1,v,130,105,0,b1&255,c1&255,253,16));m=dict(enumerate(ident,IN))|dict(enumerate(rng.randbytes(20),OUT))|{GAME+131:flag,GAME+3026:v};delta={OUT+i:x for i,x in enumerate(want)if x!=m[OUT+i]}
 try:o,os,of=run(STATUS,False,(IN,a,b1,c1),m,n);c,cs,cf=run(STATUS,True,(OUT,IN,a,b1,c1),m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(STATUS),str(ex))]+=1;continue
 if o or os!=[want]or c!=delta:
  counts[(hex(STATUS),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(flag=flag,stock=o,stock_bytes=[x.hex()for x in os],want=want.hex(),candidate_match=c==delta))
  continue
 counts[(hex(STATUS),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='whole bounded typed record builder, and pure controller status scratch formation before known software submission; no actual packet or hardware')
(D/'controller-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
