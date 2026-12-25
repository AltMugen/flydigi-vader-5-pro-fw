"""Read-only USB virtual-SPI and pure RAM rumble scope: actual original and ordinary C, with
independent RAM model, physical transport always inhibited by stock gates."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,ctypes,ast
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass197';G=29456;BUF=0x600100;ROOT=0x1e06f48;REPLY=0x1e05e4e;STATUS=0x1e05c84;SEND=0x1e05068
anchors={'stock_game':G,'stock_reply_base':31540592+3497,'stock_reply_info':31540592+3546,'stock_reply_mcu':31540592+3595,'stock_status81':31540523,'stock_memcpy':0x1127a8,'memcpy':0x1127a8,'switch_read_only_reply_native':REPLY,'usb_status81_native':STATUS,'xinput_submit_native':SEND,'handshake_reply':0x1e3c100,'usb_handshake_native':ROOT,'stock_transport':0x1e00e6a,'stock_delay_ticks':0x1908,'delayed_ack':0x1e3cc00}
RA=0x1e05464;RB=0x1e0564a;APPLY=0x1e0574c;SINK=0x1e0c8d2;EXTRACT=0x1e05e04
anchors.update({'rumble_decode_a_native':RA,'rumble_decode_b_native':RB,'rumble_apply_native':APPLY,'rumble_extract_native':EXTRACT,'si_switch_rumble_decode_a':0x1e3c000,'si_switch_rumble_decode_b':0x1e3c400,'mask_has':0x1e3c800,'stock_history_a':29401,'stock_history_b':29400,'rumble_update_native':0x1e0535c,'rumble_map_native':0x1e051fc,'rumble_output_noop_native':SINK})
programs={};meta={}
for P in (D/'usb_delayed_ack.o',A/'maintainable/xinput_native.o',A/'typed-controller-pass194/rumble_decoder_native.o',A/'maintainable/refactor/rumble_abi.o',A/'maintainable/refactor/rumble_output_noop.o'):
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
# The actual stock target is RAM0x1908 (a scheduler delay). Observe the
# requested tick count, return from a synthetic timer boundary only. No
# scheduler state, sleep, real USB or timing effects are exercised.
assert b.a.out[0x1e0720a]=={('direct',0x1908)}
execute=b.execute;timers=[]
def timer_observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==0x1908:
  assert R[0]==1;timers.append(R[0]);return
 return execute(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=timer_observer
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
def rep(m,request):
 cmd=R(m,123,1)
 if cmd==0x43:return
 q=bytearray(b.a.read(anchors['stock_reply_info' if cmd==2 else 'stock_reply_base'],49));q[14]=cmd
 if cmd==0x10:
  addr=request[11]|request[12]<<8;ln=request[15];W(m,220,addr,2);W(m,126,ln,1)
  base=1756 if addr&0x8000 and addr>>6<=512 else 3444;off=addr&255 if base==1756 else (addr-0x6000)&65535
  if base==1756 or off<=168:q[13]=0x90;q[15:17]=request[11:13];q[19]=ln;q[20:20+ln]=get(m,base+off,ln)
  else:q[15]=3
 elif cmd==3:
  if request[11] in (0x30,0x31):W(m,121,request[11],1)
 elif cmd==0x21:q[:]=b.a.read(anchors['stock_reply_mcu'],49)
 elif cmd in (0x22,0x48,6):pass
 elif cmd==2:q[19:25]=get(m,644,6)[::-1]
 elif cmd==4:q[13]=0x83
 elif cmd not in (8,0x38):q[15]=3
 q[1]=R(m,124,1);q[2]=R(m,125,1);q[3:12]=get(m,789,9)
 if R(m,516,1):q[4]|=128;q[2]|=16 if R(m,336)!=4 else 0
 put(m,1692,q);W(m,122,49,1);W(m,524,1,1)
 if cmd==6 and request[11]==0:W(m,528,1,1)
 if cmd in (0x10,3,0x21,0x22,0x48):put(m,804,request[:10]);apply(m)
def model(m,root):
 want=[]
 def delayed():
  if not R(m,528,1):return
  want.append(1);W(m,528,0,1);put(m,1692,bytes((0x81,3))+bytes(62));W(m,328,R(m,328)|(1<<27));W(m,332,R(m,332)|(1<<19))
 if root==REPLY:rep(m,bytes(m[BUF+i]for i in range(64)));return want
 ready=R(m,0,1)
 if not ready:return want
 if ready&1:put(m,1436,get(m,2732,64));ready&=~1
 elif ready&2:put(m,1436,get(m,2796,64));ready&=~2
 else:ready=0
 W(m,0,ready,1);p=get(m,1436,64)
 if R(m,328)&0x8000 and p[:2]==b'\x55\xaa':
  assert p[2] not in (0xa0,0xa1) or p[3:5]!=bytes((0x60,0x50));delayed();return want
 if p[0]==1:
  W(m,520,1,1);W(m,340,0,1);W(m,328,R(m,328)&~(1<<27));W(m,123,p[10],1);rep(m,p)
  if R(m,524,1):W(m,524,0,1)
 elif p[0]==0x10:put(m,804,p[:10]);apply(m);return want
 elif p[0]==0x80:
  W(m,328,R(m,328)&~(1<<27));sub=p[1]
  if sub==1:
   q=bytearray(b.a.read(anchors['stock_status81'],64));q[4:10]=get(m,644,6);put(m,1692,q);W(m,58,0,2);W(m,120,2,1);W(m,121,0x30,1)
  elif sub==2:W(m,120,3,1);W(m,520,1,1);put(m,1692,bytes((0x81,2))+bytes(62))
  elif sub==3:
   put(m,1692,bytes((0x81,3))+bytes(62));W(m,328,R(m,328)|(1<<27))
   if R(m,332)&(1<<17):W(m,332,(R(m,332)&~(1<<17))|(1<<18))
  elif sub==5:W(m,332,R(m,332)|(1<<17))
 delayed();return want
rng=random.Random(1975);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);closure=set();n=0
readcmds=(0x10,3,0x21,0x22,0x48)
def check(root,mode,ready,cmd,sub,gate,status,flag,prior):
 global n
 n+=1;g=bytearray(rng.randbytes(4500));request=bytearray(rng.randbytes(64));request[0]=cmd;request[1]=sub;request[10]=sub
 if sub==0x10:
  adr=rng.choice([0x6000,0x6001,0x6050,0x60a8,0x8000,0x8010,0x8030,0x803f,0x5000,0x60a9,0x8100]);request[11:13]=adr.to_bytes(2,'little');request[15]=rng.randint(1,min(29,0x8040-adr if 0x8000<=adr<0x8040 else 0x60c0-adr if 0x6000<=adr<=0x60a8 else 29))
 if sub in (3,6):request[11]=rng.choice((0x30,0x31,0,255))
 request[2:10]=rng.choice((bytes(8),bytes((128,100,0,0))*2,rng.randbytes(8)))
 if cmd==0x55:request[2]=0x99
 m=dict(enumerate(g,G));m.update(dict(enumerate(request,BUF)));m[29400]=rng.randrange(256);m[29401]=rng.randrange(256)
 for pos in (1436,2732,2796):put(m,pos,request)
 for o,v in ((92,mode),(0,ready),(96,1 if gate==0 else 0),(224,0 if gate else 1),(516,flag),(520,mode&1 if root==EXTRACT else 1),(524,prior),(528,prior),(123,sub)):W(m,o,v,1)
 W(m,336,status);W(m,312,prior,1);W(m,34,rng.choice((0,0x60,0x90,0xb8,0xe0,7)),1);W(m,304,rng.randrange(2));W(m,308,rng.randrange(2));W(m,328,R(m,328)|0x8000);expected=dict(m);want=model(expected,root);delta={k:v for k,v in expected.items()if v!=m[k]}
 try:timers.clear();o,ot,orr,of=b.run(root,False,True,(BUF,)if root in (REPLY,EXTRACT) else (),5,n,0,m);stock_timers=timers[:];timers.clear();c,ct,cr,cf=b.run(root,True,True,(BUF,)if root in (REPLY,EXTRACT) else (),5,n,0,m)
 except (b.Refusal,ValueError,TypeError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta or stock_timers!=want or timers!=want:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),mode=mode,ready=ready,cmd=cmd,sub=sub,gate=gate,status=status,flag=flag,prior=prior,stock=o,compiled=c,expected=delta))
  return
 counts[(hex(root),'matched')]+=1;counts[('timer requests',str(len(want)))]+=1;paths[root].update(p for f,p in of if f==root);closure.update(p for f,p in of if f!=root)
for prior in (0,1):
 for i in range(128):check(REPLY,18,0,1,6,0,0,i&1,prior)
for mode,ready,(cmd,sub),gate,prior in itertools.product((12,18,19),(0,1,2,3,128),tuple((0x80,s)for s in (0,1,2,3,4,5,6,255))+tuple((1,s)for s in (6,2,0x10,0x43))+((0x10,0),(0x55,0xaa),(0,0)),(0,1),(0,1)):
 check(ROOT,mode,ready,cmd,sub,gate,4 if prior else 0,prior,prior)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},closure_paths=sorted(closure),source_objects=meta,scope='USB non10/11 delayed ACK software state with explicit RAM0x1908 timer request boundary; no actual scheduler, transport or persistent writes')
(D/'usb-delayed-ack-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','closure_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1])
