"""Read-only USB virtual-SPI and pure RAM rumble scope: actual original and ordinary C, with
independent RAM model, physical transport always inhibited by stock gates."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes,ast
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass200';G=29456;BUF=0x600100;ROOT=0x1e06f48;REPLY=0x1e05e4e;STATUS=0x1e05c84;SEND=0x1e05068
anchors={'stock_game':G,'stock_reply_base':31540592+3497,'stock_reply_info':31540592+3546,'stock_reply_mcu':31540592+3595,'stock_status81':31540523,'stock_memcpy':0x1127a8,'memcpy':0x1127a8,'switch_reply_native':REPLY,'stock_bt_send':0x1e17e94,'usb_status81_native':STATUS,'xinput_submit_native':SEND,'handshake_reply':0x1e3c100,'usb_handshake_native':ROOT,'stock_transport':0x1e00e6a}
RA=0x1e05464;RB=0x1e0564a;APPLY=0x1e0574c;SINK=0x1e0c8d2;EXTRACT=0x1e05e04
anchors.update({'rumble_decode_a_native':RA,'rumble_decode_b_native':RB,'rumble_apply_native':APPLY,'rumble_extract_native':EXTRACT,'si_switch_rumble_decode_a':0x1e3c000,'si_switch_rumble_decode_b':0x1e3c400,'mask_has':0x1e3c800,'stock_history_a':29401,'stock_history_b':29400,'rumble_update_native':0x1e0535c,'rumble_map_native':0x1e051fc,'rumble_output_noop_native':SINK})
programs={};meta={}
for P in (D/'switch_reply_native.o',A/'maintainable/xinput_native.o',A/'typed-controller-pass194/rumble_decoder_native.o',A/'maintainable/refactor/rumble_abi.o',A/'maintainable/refactor/rumble_output_noop.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ROM/data/function / source helper'))
  tables={}
  programs[addr]=b.Program(blob,addr,0,allowed[name],tables);meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),object_sha256=digest(E.b))
orig=b.bodies
def provider(a,c):
 if c:
  if a not in programs:raise b.Refusal('unqualified compiled dependency '+hex(a))
  return programs[a]
 if a not in set(programs)|{0x1e05d24,0x1e05ce2}:raise b.Refusal('unqualified original dependency '+hex(a))
 p=orig(a,False)
 if a==ROOT:
  # Correct original table metadata only. Actual guard r0>4 immediately
  # before TBB, five original entries, all targets are decoded CFG starts;
  # sixth byte is padding, never an executed instruction or table entry.
  site=0x1e0712e-p.base;start=site+2
  _,_,n,guard=b.d.dec.decode(p.blob,site-4);assert n==4 and guard.startswith('if (r0 > 4) goto')
  _,_,n,actual=b.d.dec.decode(p.blob,site);assert n==2 and actual=='tbb [r0]'
  entries={start+i:p.blob[start+i:start+i+1]for i in range(5)}
  assert all(start+2*v[0] in p.allowed for v in entries.values());p.tables[site]=entries
 return p
b.bodies=provider
# Actual stock send target is an observed intent only: strict initialized
# local frame bytes, exact length58, no radio/transport execution.
execute=b.execute;capture=[]
def transmit_observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==0x1e17e94:
  assert M.stack(R[0]) and R[1]==58;capture.append(bytes(M.getbyte(R[0]+i)for i in range(58)).hex());return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=transmit_observer
assert b.a.read(SINK,2)==bytes.fromhex('8000') and programs[SINK].blob==b.a.read(SINK,2)
model_lib=ctypes.CDLL(str(A/'typed-controller-pass194/rumble_model.so')); fns={RA:model_lib.si_switch_rumble_decode_a,RB:model_lib.si_switch_rumble_decode_b}
for f in fns.values():f.argtypes=[ctypes.POINTER(ctypes.c_uint8),ctypes.POINTER(ctypes.c_uint8)];f.restype=ctypes.c_bool
def decode(root,p,h):
 a=(ctypes.c_uint8*4).from_buffer_copy(p);v=ctypes.c_uint8(h);r=fns[root](ctypes.byref(v),a);return int(r),v.value,bytes(a)
tree=ast.parse((A/'maintainable_rumble_differential.py').read_text());nodes=[x for x in tree.body if isinstance(x,ast.FunctionDef)and x.name in ('mapmodel','updatemodel')];exec(compile(ast.Module(body=nodes,type_ignores=[]),'prior-math-model','exec'),globals())
def apply(m):
 if R(m,312,1):return
 g=bytearray(get(m,0,840));variant=g[520]!=0;haddr=29401 if variant else 29400;hist=m[haddr];r=RA if variant else RB
 a,hist,pout=decode(r,g[806:810],hist);c,hist,qout=decode(r,g[810:814],hist);g[806:814]=pout+qout;g[130]=255 if a else 0
 for side,v in enumerate((a,c)):
  if v:
   if g[30+side]==0:g[30+side]=20
   elif g[30+side]<=4 and not g[28+side]:g[30+side]+=5
   g[32+side]=255
 g,_=updatemodel(g,255 if a else 0,255 if c else 0);put(m,0,g);m[haddr]=hist

# Independent semantic description based on the recovered source templates.
R=lambda m,a,n=4:sum(m[G+a+i]<<(8*i) for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(G+a,n,v&((1<<(8*n))-1)))
def get(m,a,n):return bytes(m[G+a+i]for i in range(n))
def put(m,a,d):m.update(dict(enumerate(d,G+a)))
def model(m,request):
 cmd=R(m,123,1);usb=bool(R(m,520,1));a=request[(11 if usb else 20):];want=[]
 if cmd==0x43:return want
 q=bytearray(b.a.read(anchors['stock_reply_info' if cmd==2 else 'stock_reply_mcu' if cmd==0x21 else 'stock_reply_base'],49));q[14]=cmd
 if cmd==2:q[19:25]=get(m,644,6)[::-1]
 elif cmd==3:
  if a[0] in (0x30,0x31):
   W(m,121,a[0],1)
   if not usb:W(m,332,R(m,332)|(8 if a[0]==0x31 else 2))
 elif cmd==4:q[13]=0x83
 elif cmd==6:
  if usb and a[0]==0:W(m,528,1,1)
 elif cmd==0x10:
  addr=a[0]|a[1]<<8;ln=a[4];W(m,220,addr,2);W(m,126,ln,1)
  base=1756 if addr&0x8000 and addr>>6<=512 else 3444;off=addr&255 if base==1756 else (addr-0x6000)&65535
  if base==1756 or off<=168:q[13]=0x90;q[15:17]=a[:2];q[19]=ln;q[20:20+ln]=get(m,base+off,ln)
  else:q[15]=3
 elif cmd==0x21:
  if not usb and a[0]==0x21:
   W(m,127,a[2],1)
   if a[2]==4:q[15:23]=get(m,4364,8)
 elif cmd==0x22:
  if not usb:
   if a[0]==0:W(m,532,0,1)
   elif a[0]==1 and R(m,121,1)==0x31:W(m,332,R(m,332)|1);W(m,532,1,1)
 elif cmd not in (8,0x38,0x48):q[15]=3
 q[1]=R(m,124,1);q[2]=R(m,125,1);q[3:12]=get(m,789,9)
 if R(m,516,1):q[4]|=128;q[2]|=16 if R(m,336)!=4 else 0
 W(m,122,49,1)
 if usb:put(m,1692,q);W(m,524,1,1)
 else:
  header=bytes((R(m,88,1),32,54,0,50,0,R(m,184,1),R(m,185,1),161));want.append((header+q).hex());W(m,452,(R(m,452)+1)&0xffffffff)
 if cmd in (0x10,3,0x21,0x22,0x48):put(m,804,request[(0 if usb else 9):(10 if usb else 19)]);apply(m)
 return want
rng=random.Random(200);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);closure=set();n=0
commands=(0,2,3,4,5,6,7,8,0x10,0x21,0x22,0x23,0x38,0x43,0x48,0x49,0x53,0xff)
for usb,cmd,variant,prior in itertools.product((0,1),commands,range(16),(0,1)):
 for repn in range(4):
  n+=1;g=bytearray(rng.randbytes(4500));request=bytearray(rng.randbytes(64));off=11 if usb else 20;request[off-1]=cmd
  request[(2 if usb else 11):(10 if usb else 19)]=rng.choice((bytes(8),bytes((128,100,0,0))*2,rng.randbytes(8)))
  if cmd==0x10:
   adr=rng.choice([0x6000,0x6001,0x6050,0x60a8,0x8000,0x8010,0x8030,0x803f,0x5000,0x60a9,0x8100]);request[off:off+2]=adr.to_bytes(2,'little');request[off+4]=rng.randint(1,min(29,0x8040-adr if 0x8000<=adr<0x8040 else 0x60c0-adr if 0x6000<=adr<=0x60a8 else 29))
  elif cmd==3:request[off]=rng.choice((0x30,0x31,0,255))
  elif cmd==6:request[off]=rng.choice((0,1,255)if usb else (1,255))
  elif cmd==0x21:request[off]=rng.choice((0,0x21));request[off+2]=rng.choice((0,4,255))
  elif cmd==0x22:request[off]=rng.choice((0,1,255))
  m=dict(enumerate(g,G));m.update(dict(enumerate(request,BUF)));m[29400]=rng.randrange(256);m[29401]=rng.randrange(256)
  for o,v in ((520,usb),(123,cmd),(516,variant&1),(312,prior),(34,rng.choice((0,0x60,0x90,0xb8,0xe0,7))),(121,rng.choice((0x30,0x31,0x21)))):W(m,o,v,1)
  W(m,336,4 if variant&2 else rng.getrandbits(32));W(m,304,rng.randrange(2));W(m,308,rng.randrange(2));W(m,452,0xffffffff if variant&4 else rng.getrandbits(32));exp=dict(m);want=model(exp,request);delta={k:v for k,v in exp.items()if v!=m[k]}
  try:capture.clear();o,ot,orr,of=b.run(REPLY,False,True,(BUF,),5,n,0,m);oc=capture[:];capture.clear();c,ct,cr,cf=b.run(REPLY,True,True,(BUF,),5,n,0,m);cc=capture[:]
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(usb,str(ex))]+=1;continue
  if o!=c or o[1]!=delta or oc!=want or cc!=want:
   counts[(usb,'mismatch')]+=1
   if len(bad)<16:bad.append(dict(usb=usb,cmd=cmd,args=request[off:off+8].hex(),stock=o,compiled=c,expected=delta,stock_calls=oc,compiled_calls=cc,want_calls=want))
   continue
  counts[(usb,'matched')]+=1;counts[('send intents',len(want))]+=1;paths[usb].update(p for f,p in of if f==REPLY);closure.update(p for f,p in of if f!=REPLY)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={str(k):sorted(v)for k,v in paths.items()},closure_paths=sorted(closure),source_objects=meta,scope='read-only USB and BT source layout replies and real pure RAM rumble closure; BT packet intent only, no physical transport/IRQ/persistent writes')
(D/'switch-reply-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','closure_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({k:len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
