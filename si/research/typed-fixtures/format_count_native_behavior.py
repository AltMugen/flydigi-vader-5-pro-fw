"""Bounded format-length parser, no console/I/O, actual original and ordinary
compiled source with independent constructed lengths and explicit stack ABI."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass221';PARSE=0x1e2c7b8;TEXT=0x1e2c7de;NUM=0x1e2c83a;ROOT=0x1e2c8cc;FMT=0x600100;ARGS=0x600400;DATA=0x600800;CUR=0x600200;NULL=31548404;MASK=0xffffffff
roots={'native_count_decimal':PARSE,'native_count_text':TEXT,'native_count_numeric':NUM,'native_format_count':ROOT};bind=roots|{'null_text':NULL};P=D/'format_count_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={};stock={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM immutable null text or verified source provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
site=0x1e2c99e-ROOT;tab=stock[ROOT].blob[site+2:site+11];assert len(tab)==9 and all(site+2+2*v in stock[ROOT].allowed for v in tab);assert b.d.dec.decode(stock[ROOT].blob,0x1e2c964-ROOT)[3].startswith('if (r2 <= 8)');stock[ROOT].tables[site]={site+2+i:bytes([v])for i,v in enumerate(tab)}
assert b.a.read(NULL,7)==b'(null)\0';b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified format count dependency '+hex(a)))
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+8 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,args,m,num):
 M=Mem(5,num,m|{b.d.SP+4*i+j:v for i,x in enumerate(args[4:])for j,v in enumerate((x&MASK).to_bytes(4,'little'))});R=b.Registers(list((x&MASK for x in args[:4]))+[0x5a5a0000+i for i in range(len(args[:4]),16)]+[b.d.SP]);f=set();b.execute(root,compiled,True,R,M,[10000],[],f);return R[0],M.diff(),tuple(R[4:17]),f
rng=random.Random(2210);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,ret,want={},label=None):
 global n
 n+=1;delta={k:v for k,v in want.items()if v!=m.get(k,0)}
 try:o=run(root,False,args,m,n);c=run(root,True,args,m,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o[:3]!=c[:3]or o[0]!=(ret&MASK)or o[1]!=delta:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),args=args,label=label,stock=o[:2],candidate=c[:2],expected=(ret,delta)))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in o[3]:paths[owner].add(p)
for v in [0,1,100,9999999999,*[rng.randrange(10**12)for _ in range(128)]]:
 text=str(v).encode()+b'x\0';m=dict(enumerate(text,DATA))|b.d.write(CUR,4,DATA);check(PARSE,(CUR,),m,v&MASK,b.d.write(CUR,4,DATA+len(text)-2))
for length,width,flags in itertools.product((0,1,2,7,32,63),(-2,-1,0,1,8,32,64),(0,1,2,3)):
 m=dict(enumerate(b'a'*length+bytes(1),DATA));check(TEXT,(DATA,width,flags),m,max(length,width))
vals=(0,1,9,10,15,16,99,100,0x7fffffff,0x80000000,0xffffffff,0xffffff9c)
for value,base,sign,width,flags in itertools.product(vals,(10,16),(0,1),(-1,0,1,6,12),(0,1,2,3)):
 v=value-2**32 if value&2**31 and sign and base==10 else value;expected=max(width,len(str(v)if base==10 else format(value,'x')));check(NUM,(value,base,sign,width,flags,97),{},expected)
# Construct valid independent expected lengths, including the stock quirks:
# precision consumed but ignored, zero char counts as empty, low word only
# for wide integer forms, unsupported letters consume no argument and no count.
specs=('d','u','x','X','p','ld','lu','lx','lld','llu','LX','s','c','q','r','t','v','w','F','%')
for spec,flag,width,prec,rep in itertools.product(specs,('', '-', '0','-0'),('', '3','12'),('', '.3','.*'),range(2)):
 if spec=='%'and(flag or width or prec):continue
 args=[];m={};fmt='a%'+flag+width+prec+spec+'z';expected=2;wd=int(width)if width else -1
 if prec=='.*':args.append(7)
 if spec=='%':expected+=1
 elif spec=='s':
  v=b''if rep==0 else rng.randbytes(5).replace(b'\0',b'a');p=0 if rep==0 else DATA;args.append(p);m.update(dict(enumerate(v+b'\0',DATA)));expected+=max(wd,6 if not p else len(v))
 elif spec=='c':v=0 if rep==0 else 65;args.append(v);expected+=max(wd,int(v!=0))
 elif spec in ('d','u','x','X','p','ld','lu','lx','lld','llu','LX'):
  v=0x80000000 if rep==0 else rng.getrandbits(32);args.append(v)
  if spec.startswith('ll'):args.append(rng.getrandbits(32))
  if spec.endswith('d'):x=v-2**32 if v&2**31 else v;length=len(str(x))
  elif spec.endswith('u'):length=len(str(v))
  else:length=len(format(v,'x'))
  expected+=max(wd,length)
 m.update(dict(enumerate(fmt.encode()+bytes(1),FMT)))
 for i,v in enumerate(args):m.update(b.d.write(ARGS+4*i,4,v))
 check(ROOT,(FMT,ARGS),m,expected,label=fmt)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='complete bounded format length parser and three pure helpers, actual original table and six-word numeric ABI, independent constructed expected counts; no console/I/O')
(D/'format-count-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:4]);assert not bad and not refs
