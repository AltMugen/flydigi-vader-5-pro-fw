"""Complete pure software EP0 class OUT callback and actual RAM-copy helper.
No transport or persistent write: payload already placed in synthetic RAM."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass197';G=29456;CTX=0x600100;SETUP=0x600200;SOURCE=0x600300;PAYLOAD=0x600400;ROOT=0x1e00a12;COPY=0x1e009fa
anchors={'stock_game':G,'stock_memcpy':0x1127a8,'memcpy':0x1127a8,'ep0_payload_copy_native':COPY,'ep0_out_native':ROOT}
P=D/'ep0_out_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ROM/data/function'))
 programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst[addr]))
orig=b.bodies
def provider(a,c):
 if a not in programs:raise b.Refusal('unqualified dependency '+hex(a))
 return programs[a]if c else orig(a,False)
b.bodies=provider
# Independent semantic description from earlier source model. Inspect all
# changed bytes, contexts, source pointer and native preserved registers.
R=lambda m,a,n=4:sum(m[G+a+i]<<(8*i) for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(G+a,n,v&((1<<(8*n))-1)))
def put(m,a,d):m.update(dict(enumerate(d,G+a)))
def expected(m,value,p,ctx):
 put(m,920,ctx)
 if value==0x0313:put(m,626,p[1:7][::-1]);put(m,772,p[7:23]);W(m,156,0x55,1)
 elif value==0x0201 and not p[0]:W(m,59,255 if p[2] else 0,1);W(m,58,p[4] if p[4]>=64 else 0,1)
 elif value==0x03f5:
  put(m,626,p[2:8]);
  if p[2:4]==b'\x55\xaa':W(m,328,R(m,328)|1);W(m,324,0,1)
 elif value==0x03f4:W(m,328,R(m,328)&~(1<<11) if p[1]==11 else R(m,328)|(1<<11))
rng=random.Random(197);paths=collections.defaultdict(set);counts=collections.Counter();refs=collections.Counter();bad=[];n=0
for value,p0,p1,p2,p3,p4,length in itertools.product((0x0313,0x0201,0x03f5,0x03f4,0xffff,0),(0,1),(0,11),(0,0x55),(0,0xaa),(0,63,64,255),(23,64)):
 n+=1;p=bytearray(rng.randbytes(64));p[:5]=bytes((p0,p1,p2,p3,p4));ctx=rng.randbytes(24);setup=bytes((0x21,9))+value.to_bytes(2,'little')+b'\0\0'+length.to_bytes(2,'little');m=dict(enumerate(rng.randbytes(944),G));m.update(dict(enumerate(ctx,CTX)));m.update(dict(enumerate(setup,SETUP)));m.update(dict(enumerate(p,PAYLOAD)));m.update(b.d.write(SOURCE,4,PAYLOAD));W(m,384,SOURCE);exp=dict(m);expected(exp,value,p,ctx);delta={k:v for k,v in exp.items()if v!=m[k]}
 try:o,ot,orr,of=b.run(ROOT,False,True,(CTX,SETUP),5,n,1,m);c,ct,cr,cf=b.run(ROOT,True,True,(CTX,SETUP),5,n,1,m)
 except (b.Refusal,ValueError,TypeError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(0,)or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<8:bad.append(dict(value=value,length=length,params=(p0,p1,p2,p3,p4),stock=o,compiled=c,expected=delta))
  continue
 counts['matched']+=1
 for f,a in of:paths[f].add(a)
# Actual helper null source is meaningful with no payload access; compare
# destination unchanged and exact returned pointer in a separate pure fixture.
for pointer,length in itertools.product((0,SOURCE),(0,1,7,23,63,64)):
 n+=1;p=rng.randbytes(64);dst=rng.randbytes(64);m=dict(enumerate(p,PAYLOAD));m.update(dict(enumerate(dst,CTX)));m.update(b.d.write(SOURCE,4,PAYLOAD));W(m,384,pointer);delta={CTX+i:v for i,v in enumerate(p[:length])if pointer and v!=dst[i]}
 try:o,ot,orr,of=b.run(COPY,False,True,(CTX,length),5,n,1,m);c,ct,cr,cf=b.run(COPY,True,True,(CTX,length),5,n,1,m)
 except (b.Refusal,ValueError,TypeError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[0]!=(CTX,) or o[1]!=delta:
  counts['mismatch']+=1
  if len(bad)<8:bad.append(dict(pointer=pointer,length=length,stock=o,compiled=c,expected=delta))
  continue
 counts['matched']+=1
 for f,a in of:paths[f].add(a)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='actual EP0 class OUT valid payload and complete RAM copy helper, no actual USB, no persistent writes')
(D/'ep0-out-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
