"""Finite pure RAM shadow table updates, gain lookup and cached report read.
Actual verified synthetic IRQ helpers, never actual radio/hardware access."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,struct
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
from irq_arch_model import install,IRQ,ADDR
D=A/'typed-controller-pass220';EVEN=0x1e21960;ODD=0x1e21986;CLEAR=0x1e219ac;BIT=0x1e219c8;FLAG=0x1e21a08;LOW=0x1e168fa;HIGH=0x1e1690c;GAIN=0x1e22226;CACHE=0x1e29624;TABLE=36180;STATE=20312;LIMIT=18748;L=31549040;H=31549080;GAME=29456;REC=0x600100;TARGET=0x600400;OUT=0x600800
roots={'native_slot_even_set':EVEN,'native_slot_odd_set':ODD,'native_slot_all_clear':CLEAR,'native_slot_bit_set':BIT,'native_link_flag_update':FLAG,'native_gain_low':LOW,'native_gain_high':HIGH,'native_gain_shadow':GAIN,'native_queue_cache_read':CACHE};bind=roots|{'radio_slots':TABLE,'link_state_flag':STATE,'gain_limit':LIMIT,'gain_low':L,'gain_high':H,'game':GAME,'memcpy':0x1127a8,'local_irq_disable_native':0xd5e,'local_irq_enable_native':0xd70};programs=install();meta={};stock={}
for P in (D/'link_shadow_native.o',D/'queue_cache_native.o'):
 E=Elf(str(P),P.read_bytes());allowed={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
  if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
  if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
 for sym,addr in roots.items():
  if sym not in allowed:continue
  blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM/static tables/RAM shadow or qualified IRQ provider'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
orig=b.bodies;b.bodies=lambda a,c:programs[a]if c and a in programs else stock[a]if not c and a in stock else orig(a,c)if a in IRQ else (_ for _ in ()).throw(b.Refusal('unqualified link shadow dependency '+hex(a)))
lo_table=struct.unpack('<10I',b.a.read(L,40));hi_table=struct.unpack('<10I',b.a.read(H,40));assert lo_table==(0x7022d9,)*10 and hi_table==tuple(0xf003c2|((1<<(i+1))-1)<<10 for i in range(10))
rng=random.Random(2201);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
def check(root,args,m,want,ret,depth=None):
 global n
 n+=1;icfg=(0x81203400 ^ (n*2654435761))&0xffffffff;final=icfg;trace=()
 if depth is not None:
  m=m|b.d.write(ADDR,4,depth);after=icfg&~0x200;final=after|0x200 if depth==0 else after;trace=(('cli',icfg,after,depth),)+((('sti',after,final,0),)if depth==0 else ())
 delta={k:v for k,v in want.items()if v!=m.get(k,0)}
 try:o,ot,orr,of=b.run(root,False,True,args,5,n,len(ret),m);c,ct,cr,cf=b.run(root,True,True,args,5,n,len(ret),m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=c or o[0]!=ret or o[1]!=delta or o[3:]!=(final,trace):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<4:bad.append(dict(root=hex(root),args=args,stock=o[:2],candidate=c[:2],expected=(ret,delta),irq=(o[3:],c[3:],(final,trace))))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
for enable,flag,mode,dep,rep in itertools.product((0,1,255),(0,1,2,3,255),(0,1,2,255),(0,1,2),range(12)):
 words=[rng.getrandbits(16)for i in range(16)];m={STATE:flag,TABLE+5127:mode};want={STATE:flag|1 if enable else flag&~1};
 for i,v in enumerate(words):
  m|=b.d.write(TABLE+2*i,2,v)
  if not enable:v|=0x1000
  elif not(flag&2):v=(v&~0x1000)|(0x1000 if ((mode==1 and i%2==0)or(mode==0 and i%2==1))else 0)
  want|=b.d.write(TABLE+2*i,2,v)
 check(FLAG,(enable,),m,want,(),dep)
for value in range(32):check(LOW,(value,),{}, {},(lo_table[min(value,9)],));check(HIGH,(value,),{}, {},(hi_table[min(value,9)],))
for bit,on,rep in itertools.product(range(16),(0,1),range(8)):
 m={};want={}
 for i in range(16):v=rng.getrandbits(16);m|=b.d.write(TABLE+2*i,2,v);want|=b.d.write(TABLE+2*i,2,(v|1<<bit)if on else (v&~(1<<bit)))
 check(BIT,(bit,on),m,want,())
for rel,value,limit,rep in itertools.product((0,1),(0,1,8,9,10,127,128,255,256,0xffffffff),(0,1,8,9,10,15),range(16)):
 old=rng.randrange(256);m={REC+184:old}|b.d.write(REC+228,4,TARGET)|b.d.write(LIMIT,2,limit)|b.d.write(TARGET+108,4,rng.getrandbits(32))|b.d.write(TARGET+116,4,rng.getrandbits(32));x=((value+(old if rel else 0))&255);x=x-256 if x&128 else x;status=0
 if x<0:x=0;status=1
 elif x>=10:x=9;status=2
 if x>=limit:x=limit;status=2
 want={REC+184:x}|b.d.write(TARGET+108,4,lo_table[min(x,9)])|b.d.write(TARGET+116,4,hi_table[min(x,9)]);check(GAIN,(REC,rel,value),m,want,(status,))
for flags,length,depth,rep in itertools.product((0,1,2,3,254,255),(0,1,8,15,16),(0,1,2),range(16)):
 idx=flags&1;payload=rng.randbytes(16);v=rng.randrange(256);m={GAME+84:flags,GAME+83:v,GAME+174+idx:length,GAME+174+(1-idx):rng.randrange(17)}|dict(enumerate(payload,GAME+1216+16*idx))|dict(enumerate(rng.randbytes(17),OUT));want={}if not length else {GAME+84:flags|2,OUT:v}|dict(enumerate(payload[:length],OUT+1));check(CACHE,(0,OUT),m,want,(length+1 if length else 0,),depth)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={k:dict(address=hex(v),bytes=len(programs[v].blob),sha256=digest(programs[v].blob))for k,v in roots.items()if programs[v].blob==stock[v].blob},scope='complete RAM shadow-table and gain index state operations and bounded cached report copy; actual IRQ helper model and verified immutable lookup constants; no physical operation or settings changed')
(D/'link-shadow-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
