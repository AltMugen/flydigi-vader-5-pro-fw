"""Valid read-only SDP attribute and ACL-CID reply software, actual stock
and native compiled source with earlier independently recovered host model.
Send intent captured exactly, never transmitted."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass201';G=29456;FRAME=0x600100;BUF=0x600400;ROOT=0x1e10914;HEADER=0x1e1088e;ACL=0x1e10b7e;SEND=0x1e17e94;DATA=0x1e15ec5
anchors={'stock_game':G,'stock_sdp_descriptors':DATA,'stock_sdp_wire':31540592,'stock_memcpy':0x1127a8,'stock_bt_send':SEND,'sdp_header_native':HEADER,'sdp_attribute_native':ROOT,'acl_sdp_route_native':ACL,'write16':0x1e3cc00,'read16':0x1e3cc40,'descriptor_copy':0x1e3cc80,'emit':0x1e3cd00}
P=D/'sdp_attribute_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ABI/data / synthetic source helper'));programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
orig=b.bodies;stock={}
for root in (ROOT,HEADER,ACL):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
def provider(a,c):
 if c and a in programs:return programs[a]
 if not c and a in stock:return stock[a]
 raise b.Refusal('unqualified SDP dependency '+hex(a))
b.bodies=provider
execute=b.execute;capture=[]
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SEND:
  assert M.stack(R[0]) and 0<R[1]<=99;capture.append(bytes(M.getbyte(R[0]+i)for i in range(R[1])).hex());return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs
U8=ctypes.c_uint8;U=ctypes.c_uint;lib=ctypes.CDLL(str(D/'sdp_model.so'));attr=lib.si_diff_bt_sdp_attribute;attr.argtypes=[ctypes.POINTER(U8),U,U,ctypes.POINTER(U8)];attr.restype=U;bound=lib.si_diff_bt_sdp_bound;bound.argtypes=[ctypes.POINTER(U8),ctypes.POINTER(U8),U,ctypes.POINTER(U8)];bound.restype=U
rng=random.Random(201);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
plans=((18,5,385,140,1101,130),(9233,5,3,379,531,567),(1,7,0,525,528,703),(18,7,382,143,1098,133),(9233,7,0,382,528,570))
def state(mode,cont,offset,ptr,total):
 g=bytearray(rng.randbytes(7452));g[92]=mode;g[94]=cont;g[456:460]=(DATA+ptr).to_bytes(4,'little');g[202:204]=total.to_bytes(2,'little');g[198:200]=offset.to_bytes(2,'little');g[452:456]=(0xffffffff if rng.randrange(3)==0 else rng.getrandbits(32)).to_bytes(4,'little');return g
def run(root,compiled,mem,args,ret,seed):
 capture.clear();R=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,seed,mem);fp=set();b.execute(root,compiled,True,R,M,[12000],[],fp);return (tuple(R[:ret]),M.diff(),tuple(R[4:17])),capture[:],fp
def test(g,service,kind,frame=None):
 global n
 n+=1;root=ROOT if frame is None else ACL;before=bytes(g);a=(U8*len(g)).from_buffer_copy(g);t=(U8*100)();mem=dict(enumerate(g,G));args=(service,kind)
 if frame is None:r=attr(a,service,kind,t)
 else:
  f=(U8*len(frame)).from_buffer_copy(frame);r=bound(a,f,len(frame),t);mem.update(dict(enumerate(frame,FRAME)));args=(FRAME,len(frame))
 assert r==1,(r,service,kind,frame)
 delta={G+j:v for j,v in enumerate(bytes(a))if v!=before[j]};want=[bytes(t[2:2+t[1]]).hex()]if t[0]==1 else []
 if frame is not None:delta.update({FRAME+j:v for j,v in enumerate(bytes(f))if v!=frame[j]})
 try:o,oc,of=run(root,False,mem,args,0,n);c,cc,cf=run(root,True,mem,args,0,n)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or oc!=want or cc!=want:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),service=service,kind=kind,mode=g[92],continuation=g[94],offset=int.from_bytes(g[198:200],'little'),frame=frame.hex()if frame is not None else None,stock=o,compiled=c,expected=delta,stock_calls=oc,compiled_calls=cc,want_calls=want))
  return
 counts[(hex(root),'matched')]+=1
 for f,p in of:paths[f].add(p)
# All 10 original descriptor choices, both continuation modes and meaningful
# last-chunk boundaries including total+1 (total+2 is known nontermination).
for plan,mode in itertools.product(plans,(18,19)):
 service,kind,p1,t1,p2,t2=plan;ptr,total=(p1,t1)if mode==18 else (p2,t2)
 for cont,off in [(0,0)]+[(s,o)for s in (1,2,255)for o in sorted({0,1,63,64,max(0,total-62),max(0,total-61),total-1,total,total+1,*range(0,total+1,64)})]:
  for i in range(3):test(state(mode,cont,off,ptr,total),service,kind)
# Valid CID routes: search, attribute and search-attribute, unknown operation;
# actual full stock ACL return restricted to established matching SDP CID.
for mode,op,service,cont,variant in itertools.product((18,19),(2,4,6,0,255),(1,18,9233,0xffff),(0,1,2),(0,1,2,3)):
 kind=5 if op==4 else 7;match=next((x for x in plans if x[:2]==(service,kind)),plans[0]);ptr,total=(match[2],match[3])if mode==18 else (match[4],match[5]);off=rng.choice((0,64,total-1,total,total+1));g=state(mode,cont,off,ptr,total)
 # Ensure nonzero/non-one CID and exact handle; frame length fixed bounded.
 cid=rng.randrange(2,65536);g[178:180]=cid.to_bytes(2,'little');f=bytearray(rng.randbytes(64));f[0]=g[88];f[6:8]=cid.to_bytes(2,'little');f[8]=op;f[12]=10 if variant&1 else 0;f[20]=0;f[21]=1 if variant&2 else 0;f[-3]=2 if variant&1 else 0;f[-1]=1 if variant&2 else 0
 if op==2:f[(18 if f[12]==10 else 16):(20 if f[12]==10 else 18)]=service.to_bytes(2,'little')
 elif op==6:
  f[16:18]=(0 if variant&1 else service).to_bytes(2,'little');f[18:20]=service.to_bytes(2,'little')
 elif op==4:f[14]=1 if service in (18,9233) else 0;f[16]=1 if service==18 else 0
 test(g,service,kind,bytes(f))
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='SDP attribute renderer and matched ACL SDP CID route, read-only valid continuation; actual software, explicit captured send intent only')
(D/'sdp-attribute-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
