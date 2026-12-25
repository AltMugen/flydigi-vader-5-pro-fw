"""One-fragment preallocated packet software path, actual original RAM
and compiled source, explicit callback/fatal stops, no allocation/transport."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass222';ROOT=0x1e28ec6;GAME=29456;HEAD=GAME+3260;OUT=0x600100;NODE=0x601000
P=D/'app_packet_prepare_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line))};blob,rr=relocate(E,E.one('native_app_packet_prepare'),ROOT,lambda z:({'memcpy':0x1127a8,'game':GAME}[z.name],'actual ROM or RAM state'));program=b.Program(blob,ROOT,0,allowed,{})
inst=b.a.inst[ROOT];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{})
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified packet dependency '+hex(a)))
stop=[]
def boundary(pc):
 marker={0x1e29010:256,0x1e28f3e:257,0x1e29020:258}.get(pc)
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e28ec6 and boundary(program.base+pc):return\n'+pt),b.__dict__)
def original(m,n):
 R=b.Registers([OUT]+[0]*15+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[5000],[],f);return M.diff(),stop[:],f
rng=random.Random(2221);counts=collections.Counter();refs=collections.Counter();bad=[];path=set();n=0
for used,total,flags,enabled,rep,prefix in itertools.product((128,620),(1,16,400),(3,7),(0,1),range(3),(1,2)):
 n+=1;offset=total if rep==0 else total//2 if rep==1 else 0;node_present=rep!=0 or flags!=0;packet=bytearray(rng.randbytes(768));node=bytearray(rng.randbytes(560));packet[8:10]=used.to_bytes(2,'little');packet[27]=enabled;node[:4]=HEAD.to_bytes(4,'little');node[16]=flags;node[8:10]=total.to_bytes(2,'little');node[18:20]=offset.to_bytes(2,'little');g=rng.getrandbits(32);m=dict(enumerate(packet,OUT))|dict(enumerate(node,NODE))|b.d.write(HEAD,4,NODE if node_present else HEAD)|b.d.write(GAME+2036,4,g);e=bytearray(packet);nd=bytearray(node);length=used;partial=False;prior=0x5aabc000+n;prev=NODE+1024;second=NODE+2048;m.update(b.d.write(HEAD,4,prev)|b.d.write(prev,4,second if prefix==2 else NODE)|{prev+16:1}|b.d.write(prev+20,4,prior));node_present=True
 if prefix==2:m.update(b.d.write(second,4,NODE)|{second+16:5}|b.d.write(second+8,2,8)|b.d.write(second+18,2,8));prior=0
 if flags&4:prior=0
 if node_present and flags&1 and flags&2 and not(flags&4 and offset==total):
  aligned=(used+3)//4*4;remaining=total-offset;take=min(remaining,659-aligned);e[aligned+24]=0;e[aligned+25]=node[10];e[aligned+26:aligned+28]=remaining.to_bytes(2,'little');e[aligned+28:aligned+30]=offset.to_bytes(2,'little');e[aligned+32:aligned+36]=node[20:24];e[aligned+36:aligned+40]=node[24:28];e[aligned+40:aligned+44]=prior.to_bytes(4,'little');e[aligned+44:aligned+44+take]=node[32+offset:32+offset+take];nd[16]|=4;nd[18:20]=(offset+take).to_bytes(2,'little');e[20:24]=node[24:28];length=aligned+take+20;partial=offset+take<total
 if not partial:e[28]=1;e[32:36]=g.to_bytes(4,'little');e[3]=31
 e[8:10]=length.to_bytes(2,'little');e[24:26]=(length-4).to_bytes(2,'little');ret=258 if not enabled else 257 if partial else 256;delta={OUT+i:v for i,v in enumerate(e)if v!=packet[i]}|{NODE+i:v for i,v in enumerate(nd)if v!=node[i]}
 try:o,s,of=original(m,n);c,ct,cr,cf=b.run(ROOT,True,True,(OUT,),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
 if o!=delta or c[1]!=delta or s!=[ret]or c[0]!=(ret,):
  counts['mismatch']+=1
  if len(bad)<4:bad.append(dict(used=used,total=total,flags=flags,offset=offset,stock={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v},candidate_match=c[1]==delta,stock_route=s,route=ret,compiled_return=c[0]))
  continue
 counts['matched']+=1;path.update(p for f,p in of)
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths={hex(ROOT):sorted(path)},source_objects=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob)),direct_exact={},scope='bounded one-fragment synthetic preallocated packet assembly with preceding skipped node context, full and partial fragment arithmetic and exact pre-callback/fatal boundary; no allocation or hardware')
(D/'app-packet-context-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print(len(path),bad[:1]);assert not bad and not refs
