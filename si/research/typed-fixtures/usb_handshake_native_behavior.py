"""Read-only USB response scope: actual original and ordinary C, with
independent RAM model, physical transport always inhibited by stock gates."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass195';G=29456;BUF=0x600100;ROOT=0x1e06f48;REPLY=0x1e05e4e;STATUS=0x1e05c84;SEND=0x1e05068
anchors={'stock_game':G,'stock_reply_base':31540592+3497,'stock_reply_info':31540592+3546,'stock_status81':31540523,'stock_memcpy':0x1127a8,'memcpy':0x1127a8,'switch_read_only_reply_native':REPLY,'usb_status81_native':STATUS,'xinput_submit_native':SEND,'handshake_reply':0x1e3c100,'usb_handshake_native':ROOT,'stock_transport':0x1e00e6a}
programs={};meta={}
for P in (D/'usb_handshake.o',A/'maintainable/xinput_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for name,addr in anchors.items():
  if name not in allowed:continue
  blob,rr=relocate(E,E.one(name),addr,lambda z:(anchors[z.name],'native decoded ROM/data/function / source helper'))
  tables={}
  if name=='usb_handshake_native':
   candidates=[]
   for off in sorted(allowed[name]):
    try:_,_,n,t=b.d.dec.decode(blob,off)
    except Exception:continue
    if t=='tbb [r0]':candidates.append(off)
   assert len(candidates)==1
   site=candidates[0];_,_,n,guard=b.d.dec.decode(blob,site-4);assert n==4 and guard.startswith('if (r0 > 4) goto')
   start=site+2;allowed[name].difference_update(range(start,start+6));entries={start+i:blob[start+i:start+i+1]for i in range(5)}
   assert all(start+2*v[0] in allowed[name] for v in entries.values());tables[site]=entries
  programs[addr]=b.Program(blob,addr,0,allowed[name],tables);meta[name]=dict(bytes=len(blob),relocations=rr,compiled_sha256=digest(blob),object_sha256=digest(E.b))
orig=b.bodies
def provider(a,c):
 if c:
  if a not in programs:raise b.Refusal('unqualified compiled dependency '+hex(a))
  return programs[a]
 if a not in (ROOT,REPLY,STATUS,SEND,0x1e05d24,0x1e05ce2):raise b.Refusal('unqualified original dependency '+hex(a))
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
# Independent semantic description based on the recovered source templates.
R=lambda m,a,n=4:sum(m[G+a+i]<<(8*i) for i in range(n))
def W(m,a,v,n=4):m.update(b.d.write(G+a,n,v&((1<<(8*n))-1)))
def get(m,a,n):return bytes(m[G+a+i]for i in range(n))
def put(m,a,d):m.update(dict(enumerate(d,G+a)))
def rep(m):
 cmd=R(m,123,1)
 if cmd==0x43:return
 q=bytearray(b.a.read(anchors['stock_reply_info' if cmd==2 else 'stock_reply_base'],49));q[14]=cmd
 if cmd==2:q[19:25]=get(m,644,6)[::-1]
 elif cmd==4:q[13]=0x83
 elif cmd not in (8,0x38):q[15]=3
 q[1]=R(m,124,1);q[2]=R(m,125,1);q[3:12]=get(m,789,9)
 if R(m,516,1):q[4]|=128;q[2]|=16 if R(m,336)!=4 else 0
 put(m,1692,q);W(m,122,49,1);W(m,524,1,1)
def model(m,root):
 if root==REPLY:rep(m);return
 if root==ROOT:
  ready=R(m,0,1)
  if not ready:return
  if ready&1:put(m,1436,get(m,2732,64));ready&=~1
  elif ready&2:put(m,1436,get(m,2796,64));ready&=~2
  else:ready=0
  W(m,0,ready,1);p=get(m,1436,64)
  if R(m,328)&0x8000 and p[:2]==b'\x55\xaa':return
  if p[0]==1:
   W(m,520,1,1);W(m,340,0,1);W(m,328,R(m,328)&~(1<<27));W(m,123,p[10],1);rep(m)
   if R(m,524,1):W(m,524,0,1)
   return
  if p[0]!=0x80:return
  W(m,328,R(m,328)&~(1<<27));sub=p[1]
  if sub==2:W(m,120,3,1);W(m,520,1,1);put(m,1692,bytes((0x81,2))+bytes(62));return
  if sub==3:
   put(m,1692,bytes((0x81,3))+bytes(62));W(m,328,R(m,328)|(1<<27))
   if R(m,332)&(1<<17):W(m,332,(R(m,332)&~(1<<17))|(1<<18))
   return
  if sub==5:W(m,332,R(m,332)|(1<<17));return
  if sub!=1:return
 q=bytearray(b.a.read(anchors['stock_status81'],64));q[4:10]=get(m,644,6);put(m,1692,q);W(m,58,0,2);W(m,120,2,1);W(m,121,0x30,1)
rng=random.Random(1955);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);closure=set();n=0
readcmds=(0,2,4,5,7,8,9,0x0f,0x12,0x20,0x23,0x38,0x39,0x3f,0x43,0x44,0x49,0x53,0xff)
def check(root,mode,ready,cmd,sub,gate,status,flag,prior):
 global n
 n+=1;g=bytearray(rng.randbytes(3000));request=bytearray(rng.randbytes(64));request[0]=cmd;request[1]=sub;request[10]=sub
 m=dict(enumerate(g,G));m.update(dict(enumerate(request,BUF)))
 for pos in (1436,2732,2796):put(m,pos,request)
 for o,v in ((92,mode),(0,ready),(96,1 if gate==0 else 0),(224,0 if gate else 1),(516,flag),(520,1),(524,prior),(528,0),(123,sub)):W(m,o,v,1)
 W(m,336,status);W(m,328,R(m,328)|0x8000);expected=dict(m);model(expected,root);delta={k:v for k,v in expected.items()if v!=m[k]}
 try:o,ot,orr,of=b.run(root,False,True,(BUF,)if root==REPLY else (),5,n,0,m);c,ct,cr,cf=b.run(root,True,True,(BUF,)if root==REPLY else (),5,n,0,m)
 except (b.Refusal,ValueError,TypeError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[1]!=delta:
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<16:bad.append(dict(root=hex(root),mode=mode,ready=ready,cmd=cmd,sub=sub,gate=gate,status=status,flag=flag,prior=prior,stock=o,compiled=c,expected=delta))
  return
 counts[(hex(root),'matched')]+=1;paths[root].update(p for f,p in of if f==root);closure.update(p for f,p in of if f!=root)
for sub,gate,status,flag in itertools.product(readcmds,(0,1),(0,4,0xffffffff),(0,1)):check(REPLY,18,0,1,sub,gate,status,flag,0)
for root in (ROOT,STATUS):
 for mode,ready,(cmd,sub),gate,prior in itertools.product((12,18,19),(0,1,2,3,128),tuple((0x80,s)for s in (0,1,2,3,4,5,6,255))+tuple((1,s)for s in readcmds)+((0x55,0xaa),(0x81,0),(0,0)),(0,1),(0,1)):
  if root==STATUS and not(mode==18 and ready==1 and cmd==0x80 and sub==1):continue
  check(root,mode,ready,cmd,sub,gate,4 if prior else 0,prior,prior)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},closure_paths=sorted(closure),source_objects=meta,scope='USB non10/11, no delayed ACK, no actual transport, read-only replies only; no serial config or SPI operations')
(D/'usb-handshake-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','closure_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1])
