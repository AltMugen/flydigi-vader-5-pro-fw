"""Established L2CAP CID1 original scoped software and native compiled
source with independent prior model, captured external intent boundaries.
No transport, radio, USB, actual scheduling or persistent operations."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass202';G=29456;FRAME=0x600100;ACL=0x1e10b7e;CONNECT=0x1e0fb10;CONFIG=0x1e107e2;SEND=0x1e17e94;DELAY=0x1908;CANCEL=0x1e17c10;DISCONNECT=0x1e01d38;USB=0x1e01c16;POST=0x259e;CANCEL_DESC=31540592+524;EVENT=31540592+1068
anchors={'stock_game':G,'stock_memcpy':0x1127a8,'stock_memset':0x1127b4,'memcpy':0x1127a8,'memset':0x1127b4,'stock_cancel_descriptor':CANCEL_DESC,'stock_event_channel':EVENT,'stock_bt_send':SEND,'stock_delay_ticks':DELAY,'stock_cancel_pair_timer':CANCEL,'stock_disconnect':DISCONNECT,'stock_usb_clear':USB,'stock_post':POST,'link_connect_native':CONNECT,'link_config_native':CONFIG,'acl_l2cap_native':ACL,'read16':0x1e3cc00,'write16':0x1e3cc40,'allocate_cid':0x1e3cc80,'get32':0x1e3cd00,'put32':0x1e3cd40,'emit':0x1e3cd80}
P=D/'l2cap_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None;programs={};meta={}
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
def resolve(z):
 if z.name in anchors:return anchors[z.name],'native decoded ABI/data / synthetic helper'
 if z.binding=='LOCAL' and z.kind==1 and (z.name.startswith('.L') or z.name in ('info_request.type2','info_request.type3')) and z.section:
  sec=E.sec[z.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not E.relas.get(z.section) and 0<z.size<=256,(z.name,z.size,sec)
  key=(E.label,z.section,z.index)
  if key not in b.local_keys:
   addr=0xa00000+0x2000*len(b.local_keys);b.local_keys[key]=addr;b.local_constants.update(dict(enumerate(E.body(z),addr)))
  return b.local_keys[key],'compiler immutable C packet template only'
 raise ValueError(z.name)
for name,addr in anchors.items():
 if name not in allowed:continue
 blob,rr=relocate(E,E.one(name),addr,resolve);programs[addr]=b.Program(blob,addr,0,allowed[name],{});meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),stock_bytes=sum(n for p,n,t in b.a.inst.get(addr,[])))
stock={}
for root in (ACL,CONNECT,CONFIG):
 inst=b.a.inst[root];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);assert lo==root and hi-lo<65536;stock[root]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
for root,abs_site,reg,width,count,guard in ((ACL,0x1e10be0,2,2,9,0x1e10bd8),(CONFIG,0x1e10840,5,1,10,0x1e10836),(ACL,0x1e11b46,5,2,10,0x1e11b36)):
 p=stock[root];site=abs_site-p.base;_,_,n,t=b.d.dec.decode(p.blob,site);assert t==f'tb{"h" if width==2 else "b"} [r{reg}]';_,_,_,g=b.d.dec.decode(p.blob,guard-p.base);assert re.search(r'> '+str(count-1)+r'\)',g),g;start=site+n;entries={start+i*width:p.blob[start+i*width:start+(i+1)*width]for i in range(count)};assert all(start+2*int.from_bytes(v,'little')in p.allowed for v in entries.values());p.tables[site]=entries
def provider(a,c):
 if c and a in programs:return programs[a]
 if not c and a in stock:return stock[a]
 raise b.Refusal('unqualified L2CAP dependency '+hex(a))
b.bodies=provider
execute=b.execute;capture=[]
def obs(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SEND:
  assert M.stack(R[0]) and 0<R[1]<=32;capture.extend((1,R[1]));capture.extend(M.getbyte(R[0]+i)for i in range(R[1]));return
 if root==DELAY:assert R[0]==1;capture.extend((2,1));return
 if root==CANCEL:assert (R[0],R[1])==(CANCEL_DESC,0);capture.append(3);return
 if root==DISCONNECT:capture.append(4);return
 if root==USB:capture.append(5);return
 if root==POST:assert tuple(R[:4])==(EVENT,0x400002,0,0);capture.extend((6,2,0,0));return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=obs
U8=ctypes.c_uint8;U=ctypes.c_uint;lib=ctypes.CDLL(str(D/'l2cap_model.so'));fn=lib.si_diff_bt_l2cap;fn.argtypes=[ctypes.POINTER(U8)]*2+[U,ctypes.POINTER(U8)];fn.restype=U
rng=random.Random(202);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for op,mode,pending,stage,link,variant in itertools.product((2,3,4,5,6,7,8,9,10,0xff),(1,3,17,19,255),(0,1),(0,1,2),(0,1),range(4)):
 n+=1;g=bytearray(rng.randbytes(7452));f=bytearray(rng.randbytes(64));f[0]=g[88];f[6:8]=bytes((1,0));f[8]=op;g[100]=mode;g[101]=pending;g[103]=stage;g[224]=link;g[176:178]=(63,255,65535,rng.randrange(256))[variant].to_bytes(2,'little');g[324]=variant&1;g[328:332]=rng.choice((0,0x8080,0x80000,0xffffffff,rng.getrandbits(32))).to_bytes(4,'little')
 if op==2:f[12:14]=(1,17,19,0xffff)[variant].to_bytes(2,'little')
 if op==3:f[16]=variant%3
 if op in (4,5):f[12:14]=(g[186:188],g[188:190],b'\xff\xff',g[178:180])[variant]
 if op==6:f[14:16]=(g[182:184],g[180:182],b'\xff\xff',g[184:186])[variant]
 if op==10:f[10]=variant;f[12]=(2,3,1,0)[variant]
 a=(U8*len(g)).from_buffer_copy(g);ff=(U8*len(f)).from_buffer_copy(f);t=(U8*256)();assert fn(a,ff,len(f),t)==1;want=list(t[1:1+t[0]]);mem=dict(enumerate(g,G))|dict(enumerate(f,FRAME));delta={G+j:v for j,v in enumerate(bytes(a))if v!=g[j]};delta.update({FRAME+j:v for j,v in enumerate(bytes(ff))if v!=f[j]})
 try:
  capture.clear();o,ot,orr,of=b.run(ACL,False,True,(FRAME,len(f)),5,n,0,mem);oc=capture[:];capture.clear();c,ct,cr,cf=b.run(ACL,True,True,(FRAME,len(f)),5,n,0,mem);cc=capture[:]
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=c or o[1]!=delta or oc!=want or cc!=want:
  counts['mismatch']+=1
  if len(bad)<16:bad.append(dict(op=op,mode=mode,pending=pending,stage=stage,link=link,variant=variant,stock=o,compiled=c,expected=delta,stock_calls=oc,compiled_calls=cc,want_calls=want))
  continue
 counts['matched']+=1
 for root,p in of:paths[root].add(p)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='established ACL CID1 L2CAP signalling, actual software and real nested connect/config packet builders, explicit synthetic transport/RTOS/USB intents only')
(D/'l2cap-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
