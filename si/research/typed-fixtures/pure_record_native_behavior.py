"""Synthetic pure RAM arithmetic and record builders, actual original and
ordinary compiler code; mathematically independent checks, no radio/transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass219';GF=0x1e0fdc0;MIX=0x1e0fdd0;POLY=0x1e1c998;REC=0x1e23348;QUEUE=0x1e29306;SET=20192;INDEX=29436;RECORDS=28272;X=0x600100;OUT=0x600400
roots={'native_gf_double':GF,'native_mix_column':MIX,'native_polynomial34':POLY,'native_sync_record':REC,'native_queue_record_read':QUEUE};bind=roots|{'access_settings':SET,'queue_index':INDEX,'queue_records':RECORDS,'memcpy':0x1127a8};P=D/'pure_record_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or RAM source dependency'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified record dependency '+hex(a)))
exec(inspect.getsource(b.run).replace('[3000]','[12000]'),b.__dict__)
rng=random.Random(2190);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,expected,ret):
 global n
 n+=1;out={k:v for k,v in expected.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,len(ret),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,len(ret),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[0]!=ret or o[1]!=out:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,stock=o[:2],candidate=c[:2],expect=(ret,out),input=bytes(m.get(X+i,0)for i in range(6)).hex()))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
def gf(x,c):
 r=0
 while c:
  if c&1:r^=x
  c>>=1;x<<=1
  if x&256:x^=0x11b
 return r
for x in range(256):check(GF,(x,),{}, {},(gf(x,2),))
for rep in range(512):
 data=bytes((rep&255,0,0,0))if rep<256 else rng.randbytes(4);m=dict(enumerate(data,X))|dict(enumerate(rng.randbytes(4),OUT));v=[gf(data[i],2)^gf(data[(i+1)%4],3)^data[(i+2)%4]^data[(i+3)%4]for i in range(4)];check(MIX,(OUT,X),m,dict(enumerate(v,OUT)),())
def rem(data):
 lap=int.from_bytes(data[:3],'little');code=(lap|(0x13000000 if lap&0x800000 else 0x2c000000))<<34;code^=0x83848d94<<32;p=0x585713da9
 while code.bit_length()>34:code^=p<<(code.bit_length()-35)
 return (code^0x2bbcc54fc).to_bytes(5,'little')
for rep in range(256):
 data=(rep.to_bytes(3,'little')+rng.randbytes(3))if rep<32 else rng.randbytes(6);m=dict(enumerate(data,X))|dict(enumerate(rng.randbytes(18),OUT));v=rem(data);check(POLY,(OUT,X),m,dict(enumerate(v,OUT)),())
 value=rng.getrandbits(32);mode=rng.getrandbits(32);s0=rng.randrange(256);s1=rng.randrange(256);m|={SET+96:s0,SET+97:s1};v=bytearray(v)+bytearray(13);v[4]=(v[4]&3)|(data[0]<<2)&255;v[5]=((data[0]>>6)|(data[1]<<2))&255;v[6]=((data[1]>>6)|(data[2]<<2))&255;v[7]=((data[2]>>6)|(s1<<2)|(s0<<4)|128)&255;v[8:11]=data[3:];v[11:14]=value.to_bytes(4,'little')[:3];v[14]=mode&7;check(REC,(X,value,mode,OUT),m,dict(enumerate(v,OUT)),())
for idx,active,length,rep in itertools.product(range(4),(0,1),(0,1,7,31,32),range(16)):
 v=(rng.getrandbits(32)&~0x7f81)|active|(length<<7);v=(v&~0xff80)|(length<<7);r=RECORDS+36*idx;data=rng.randbytes(32);m=b.d.write(r,4,v)|dict(enumerate(data,r+4))|{INDEX:idx}|dict(enumerate(rng.randbytes(40),OUT));want={}if not active else dict(enumerate(bytes(((v>>3)&15,(v>>2)&1,0,0))+data[:length],OUT))|b.d.write(r,4,v|2);check(QUEUE,(0,OUT),m,want,(length+4 if active else 0,))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='full bounded GF column, polynomial remainder, pure record assembly and RAM queue read; no real radio or protocol session')
(D/'pure-record-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
