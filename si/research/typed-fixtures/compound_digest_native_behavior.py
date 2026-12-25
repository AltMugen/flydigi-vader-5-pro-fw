"""Synthetic HMAC-SHA256 math with actual stock descriptor-mediated calls,
strict callee and call-site bindings, independent hmac module, no protocol."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect,functools,hmac,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass220';ROOT=0x1e2d16a;FINAL=0x1e2d104;DIGEST=0x1e2d2f0;INIT=0x1e2d35e;UPDATE=0x1e2d0a4;SHA=0x1e2cf86;K=31642608;PAD=31642544;DESC=0x1e2d4f0;KEY=0x600100;DATA=0x601000;OUT=0x602000
roots={'native_compound_digest':ROOT,'native_sha_update':UPDATE,'native_sha_compress':SHA,'native_sha_final':FINAL,'native_sha_digest':DIGEST,'native_sha_context_init':INIT};bind=roots|{'sha_round':K,'sha_padding':PAD,'memcpy':0x1127a8,'memset':0x1127b4};programs={};meta={};stock={}
for P in (D/'compound_digest_native.o',A/'typed-controller-pass219/sha_full_native.o',A/'typed-controller-pass217/block_math_native.o',A/'typed-controller-pass217/record_leaf_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified SHA source provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified hash dependency '+hex(a)))
words=struct.unpack('<10I',b.a.read(DESC,40));assert words[3:]==(300,64,32,DIGEST,INIT,UPDATE,FINAL);site_targets={0x1e2d296:UPDATE,0x1e2d2a4:FINAL,0x1e2d2c0:INIT,0x1e2d2ca:UPDATE,0x1e2d2d4:UPDATE,0x1e2d2dc:FINAL};b.site_targets=site_targets
for addr in site_targets:assert b.d.dec.decode(stock[ROOT].blob,addr-ROOT)[3].startswith('call r')
# Install the existing carry-bit primitive model, then narrow dynamic calls
# to extract precisely the six descriptor call sites. No arbitrary targets.
src0=(A/'binary64_math_native_behavior.py').read_text();start=src0.index('olddecode=b.decode');end=src0.index('\nrng=random.Random',start);sub=src0[start:end];needle="src=src.replace(point,special+point);exec(src,b.__dict__)";assert needle in sub
sub=sub.replace(needle,'''src=src.replace(point,special+point)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if compiled or root!=0x1e2d16a or site_targets.get(program.base+pc)!=t:raise Refusal('unproved digest descriptor dispatch')
                if not M.stack(R[0]):raise Refusal('descriptor context not stack RAM')
                if t==0x1e2d0a4 and R[2]>512:raise Refusal('unbounded descriptor data length')
                trace.append(t);execute(t,False,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert src.count(old)==1;exec(src.replace(old,new),b.__dict__)''');exec(sub,globals())
class Mem(b.Mem):
 def getbyte(self,k):
  if b.d.SP<=k<b.d.SP+4 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(compiled,args,m,n):
 M=Mem(5,n,m|b.d.write(b.d.SP,4,args[4]));R=b.Registers(list(args[:4])+[0x5a5a0000+i for i in range(4,16)]+[b.d.SP]);f=set();b.execute(ROOT,compiled,True,R,M,[200000],[],f);return M.diff(),tuple(R[4:17]),f
rng=random.Random(2200);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
cases=[(0,0),(1,1),(16,32),(20,9),(63,55),(64,56),(65,63),(100,64),(128,65),(131,100),(32,127),(64,128),(65,129),(200,253)]
for kl,dl,rep in itertools.product((0,),(),()):pass
for kl,dl in cases:
 for rep in range(2):
  n+=1;k=rng.randbytes(kl);data=rng.randbytes(dl);out=OUT if rep or kl else 0;m=dict(enumerate(k,KEY))|dict(enumerate(data,DATA))|dict(enumerate(rng.randbytes(32),OUT));expected=hmac.digest(k,data,'sha256');delta={OUT+i:v for i,v in enumerate(expected)if out and v!=m[OUT+i]}
  try:o,or_,of=run(False,(KEY,kl,DATA,dl,out),m,n);c,cr,cf=run(True,(KEY,kl,DATA,dl,out),m,n)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o!=delta or c!=delta or or_!=cr:
   counts['mismatch']+=1
   if len(bad)<4:bad.append(dict(keylen=kl,length=dl,stock_match=o==delta,compiled_match=c==delta,abi_match=or_==cr))
   continue
  counts['matched']+=1
  for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},descriptor=dict(address=hex(DESC),words=[hex(w)for w in words],calls={hex(k):hex(v)for k,v in site_targets.items()}),scope='full bounded synthetic compound SHA digest, actual fixed descriptor dispatch with six proven indirect ABI sites, original/compiled closure and independent HMAC oracle; no protocol or hardware')
(D/'compound-digest-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
