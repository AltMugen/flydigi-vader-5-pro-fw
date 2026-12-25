"""Independent RAM models of four already-allocated software continuations.
No unknown external call, actual allocation or I/O is executed."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass224';PAY=0x1e1d406;DEF=0x1e1e6a2;ALT=0x1e1e704;SEG=0x1e1d59c;S=0x600100;F=0x601000;REC=0x602000;C=19800;FMT=31540592
roots={'native_record_payload':PAY,'native_record_defaults':DEF,'native_record_alternate':ALT,'native_record_copy_segment':SEG};parents={PAY:0x1e1d04e,DEF:0x1e1e152,ALT:0x1e1e152,SEG:0x1e1d04e};programs={};stock={};meta={};P=D/'record_continuation_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'memcpy':0x1127a8}[z.name],'actual ROM copy'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents[addr]];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified continuation dependency '+hex(a)))
stop=[]
def boundary(root,pc,R,M):
 marker={(PAY,0x1e1d4f6):1,(PAY,0x1e1d4f8):2,(PAY,0x1e1d9fa):0,(DEF,0x1e1e7aa):0,(ALT,0x1e1e7aa):0,(SEG,0x1e1d5b4):1,(SEG,0x1e1da48):2}.get((root,pc))
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R,M):return\n'+pt),b.__dict__)
def original(root,m,regs,n):
 R=b.Registers([0]*16+[b.d.SP-64]);M=b.Mem(5,n,m);M.stack_alloc(b.d.SP-64,b.d.SP)
 for k,v in regs.items():R[k]=v
 f=set();stop.clear();b.execute(root,False,True,R,M,[5000],[],f);return M.diff(),stop[:],f
rng=random.Random(2241);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,regs,m,e,route,ret):
 global n
 n+=1;delta={k:v for k,v in e.items()if v!=m.get(k,0)}
 try:o,s,of=original(root,m,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=delta or c[1]!=delta or s!=[route]or (ret and c[0]!=(route,)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==delta,candidate=c[1]==delta,stock_route=s,route=route,candidate_ret=c[0],stock_diff={hex(k):v for k,v in o.items()if delta.get(k)!=v},missing={hex(k):v for k,v in delta.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1;paths[root].update(p for f,p in of)
for kind,config,rep in itertools.product((0,6,7,38,44,55,61,255),(0,32,64,96),range(32)):
 s=bytearray(rng.randbytes(160));p=bytearray(rng.randbytes(32));r=bytearray(rng.randbytes(32));p[9]=kind;p[6]=6 if rep&1 else 11;m=dict(enumerate(s,S))|dict(enumerate(p,F))|dict(enumerate(r,REC))|{C+126:config};ss=bytearray(s);rr=bytearray(r);ss[40]=10;ss[77]=0;rr[6]=p[2];rr[7]=(p[3]%16)+(r[7]//16*16);rr[8:14]=p[4:10];rr[16:20]=p[10:14];rr[14:16]=p[14:16];route=1 if (kind in(38,44)and not(config&32))or(kind in(55,61)and not(config&64)) else 2 if kind==7 and p[6]!=6 else 0;e=dict(enumerate(ss,S))|dict(enumerate(rr,REC));check(PAY,(S,REC,F,config),{0:REC,4:S,5:S+40,6:F,9:FMT,10:S+76,11:C},m,e,route,1)
for root,config,flag,reason,rep in itertools.product((DEF,ALT),(0,32,255),(0,32,255),(0,1,2,3,255),range(8)):
 s=bytearray(rng.randbytes(160));s[95]=flag;r=bytearray(rng.randbytes(32));m=dict(enumerate(s,S))|dict(enumerate(r,REC))|{C+126:config};rr=bytearray(r);rr[6]=rr[8]=rr[9]=rr[15]=0;rr[7]&=0xf0
 if root==DEF:rr[10:15]=bytes((6,2,2,2,2));v=30;args=(REC,)
 else:
  ext=bool(config&32 and flag&32);rr[10:15]=bytes((12,4,38,38,reason))if ext else bytes((6,2,7,7,reason));v=60 if ext else 30;args=(S,REC,reason,config)
 rr[16:20]=bytes((v,0,v,0));check(root,args,{0:REC,3:FMT,5:S,6:reason,12:0},m,dict(enumerate(rr,REC)),0,0)
for offset,limit,rep in itertools.product((0,1,13,14,100,200),(0,1,13,14,15,100,200,255),range(24)):
 s=bytearray(rng.randbytes(160));s[20:24]=REC.to_bytes(4,'little');p=bytearray(rng.randbytes(32));p[1]=offset;p[2]=limit;r=bytearray(rng.randbytes(248));m=dict(enumerate(s,S))|dict(enumerate(p,F))|dict(enumerate(r,REC));rr=bytearray(r);rr[offset:offset+14]=p[3:17];check(SEG,(S,F),{0:REC,4:S,6:F,9:FMT,10:S+76},m,dict(enumerate(rr,REC)),2 if limit<=offset+14 else 1,1)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='four interior live-frame RAM continuations, preallocated record only, no callback or device execution')
(D/'record-continuation-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad,'paths',{hex(k):len(v)for k,v in paths.items()});assert not bad and not refs
