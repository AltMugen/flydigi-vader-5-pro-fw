"""Guard-safe board RAM state and timer-plan arithmetic. Original traversal
ends before first MMIO/callback, no physical acquisition or storage."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass230';PLAN=0x1e0c9c2;CFG=0x1e0c5f0;D0=0x1e0c35a;D1=0x1e0c388;D2=0x1e0c3a0;TICK=0x1e0cad8;TH=0x1e0d2e4;CB=0x1e0d8f2;G=29456;BS=70944;CLOCK=72108;DIV=31540600+3908;S=0x600100;NODES=[0x601000+i*64 for i in range(5)];RECS=[0x602000+i*64 for i in range(5)]
roots={'native_board_timer_plan':PLAN,'native_board_config_prefix':CFG,'native_board_debounce':D0,'native_board_tick_tail':TICK,'native_board_threshold':TH,'native_board_callback_scope':CB};parents={D0:0x1e0c33e,D1:0x1e0c33e,D2:0x1e0c33e,TICK:0x1e0caac};programs={};stock={};meta={};direct={};obj=D/'board_config_native.o';E=Elf(str(obj),obj.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(obj)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:({'game':G,'board_state':BS,'timer_clock':CLOCK,'timer_dividers':DIV}[z.name],'actual RAM or immutable table'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[parents.get(addr,addr)];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),relocations=rr,compiled_sha256=digest(blob));
 if addr==lo and len(blob)==hi-lo and blob==stock[addr].blob:direct[hex(addr)]=len(blob)
for addr in(D1,D2):
 inst=b.a.inst[parents[addr]];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,addr-lo,{p-lo for p,n,t in inst},{});programs[addr]=programs[D0]
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified board dependency '+hex(a)))
stop=[]
def boundary(root,pc,R):
 marker={(CFG,0x1e0c8c8):0,(CFG,0x1e0c618):1,(D0,0x1e0c386):0,(D0,0x1e0c436):1,(D1,0x1e0c39e):0,(D1,0x1e0c3d8):2,(D2,0x1e0c3b6):0,(D2,0x1e0c4e8):3,(TICK,0x1e0cb04):0,(CB,0x1e0d914):1,(CB,0x1e0d92e):2}.get((root,pc))
 if root==PLAN and pc==0x1e0caa2:marker=R[6]
 if marker is None:return False
 stop.append(marker);return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and boundary(root,program.base+pc,R):return\n'+pt),b.__dict__)
oldrom=b.rom_helper
def rom_eq(t,R,M,budget):
 if t!=0x1127b8:return oldrom(t,R,M,budget)
 x,y=R[0],R[1]
 for i in range(32):
  a,c=b.read(M,x+i,1),b.read(M,y+i,1)
  if a!=c or not a:break
 else:raise b.Refusal('nonterminated fixed strcmp')
 R[0]=0 if a==c else 1;R.invalid.update((1,2,3));return True
b.rom_helper=rom_eq
# Constant proof: actual decoded table and string values, not mutable fixture.
assert b.a.read(31540600+240,6)==b'timer\0';dividers=[int.from_bytes(b.a.read(DIV+4*i,4),'little')for i in range(16)];assert dividers==[1,4,16,64,2,8,32,128,256,1024,4096,16384,512,2048,8192,32768]
def original(root,m,args,regs,n):
 Rg=b.Registers(list(args)+[0x5a5a0000+i for i in range(len(args),16)]+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear()
 for k,v in regs.items():Rg[k]=v
 b.execute(root,False,True,Rg,M,[5000],[],f);return Rg[0],M.diff(),stop[:],f
rng=random.Random(2301);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
sn=lambda x:x-0x100000000 if x&0x80000000 else x;u=lambda x:x&0xffffffff

def check(root,args,origargs,regs,m,e,route,ret):
 global n
 n+=1;want={k:v for k,v in e.items()if v!=m.get(k,0)};exp=[route]if root not in(TH,CB)or root==CB and route else []
 try:r,o,s,of=original(root,m,origargs,regs,n);c,ct,cr,cf=b.run(root,True,True,args,5,n,ret,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;return
 if o!=want or c[1]!=want or s!=exp or (ret and (c[0]!=(route,)or root==TH and r!=route)):
  counts[(hex(root),'mismatch')]+=1
  if len(bad)<8:bad.append(dict(root=hex(root),stock=o==want,candidate=c[1]==want,stock_route=s,route=route,candidate_ret=c[0],stock_ret=r,stock_diff={hex(k):v for k,v in o.items()if want.get(k)!=v},missing={hex(k):v for k,v in want.items()if o.get(k)!=v}))
  return
 counts[(hex(root),'matched')]+=1
 for owner,p in of:paths[owner].add(p)
clocks=[0,1,1000,128000,129000,24000000,48000000,96000000,0x7fffffff,0x80000000,0xffffffff]+[rng.getrandbits(32)for _ in range(512)]
for freq in clocks:
 m=b.d.write(CLOCK,4,freq)|b.d.write(72100,4,rng.getrandbits(32))|b.d.write(72104,4,rng.getrandbits(32))|b.d.write(G+972,4,rng.getrandbits(32))|b.d.write(G+976,4,rng.getrandbits(32));i=0;ratio=0;control=9
 for i,den in enumerate(dividers):
  q=abs(sn(freq))//1000*(-1 if sn(freq)<0 else 1);ratio=u(q*2)//den
  if 257<=ratio<=32766:break
  control+=16
 else:i=16
 check(PLAN,(),(),{},m,b.d.write(G+972,4,i)|b.d.write(G+976,4,ratio),control,1)
for p,rep in itertools.product((0,S),range(128)):
 m=b.d.write(G+756,4,rng.getrandbits(32))|{G+516:rng.randrange(256),10548:rng.randrange(256)};e=b.d.write(G+756,4,p)
 if p:e[G+516]=0
 check(CFG,(p,),(0,p),{},m,e,int(bool(p)),1)
for state,value,limit,rep in itertools.product(range(3),(0,1,9,10,49,50,51,65534,65535),(0,1,40,65535),range(32)):
 g=bytearray(rng.randbytes(1024));off=(162,166,164)[state];g[off:off+2]=value.to_bytes(2,'little');g[756:760]=S.to_bytes(4,'little');m=dict(enumerate(g,G))|b.d.write(S+6,2,limit);e=bytearray(g);route=0
 if state==0:
  e[348]=e[516]=0;e[164:168]=bytes(4)
  if value<limit+10:e[162:164]=((value+1)&65535).to_bytes(2,'little')
  else:e[760]=0;e[162:164]=bytes(2);route=1
 elif state==1:
  e[162:166]=bytes(4)
  if value<50:e[166:168]=(value+1).to_bytes(2,'little')
  else:e[348]=e[516]=e[760]=1;e[166:168]=bytes(2);route=2
 else:
  e[166:168]=e[162:164]=bytes(2)
  if value<50:e[164:166]=(value+1).to_bytes(2,'little')
  else:e[760]=1;e[348]=e[516]=0;e[164:166]=bytes(2);route=3
 check((D0,D1,D2)[state],(state,),(),{4:G},m,dict(enumerate(e,G)),route,1)
for countdown,tick,rep in itertools.product((0,1,2,0xffffffff),(0,1,4,5,499,500,501,0xffffffff),range(16)):
 count=rng.getrandbits(32);m=b.d.write(G+388,4,countdown)|b.d.write(G+392,4,count)|b.d.write(G+396,4,tick);e=b.d.write(G+388,4,countdown-1 if countdown else 0)|b.d.write(G+392,4,u(count+(tick%5==0)))|b.d.write(G+396,4,0 if tick==500 else tick);check(TICK,(),(),{4:G,5:G+388},m,e,0,0)
for bank,position,percentage,rep in itertools.product((0,1),(0,1,100,0x7fffffff,0xffffffff),(0,1,50,100,255),range(32)):
 t=G+5000+12*bank;base=rng.getrandbits(32);size=rng.getrandbits(32);m={G+5365:bank<<1,G+5364:percentage}|b.d.write(G+5360,4,position)|b.d.write(t,4,base)|b.d.write(t+4,4,size);want=int(position>u(base+u(size*percentage)//100));check(TH,(),(),{},m,{},want,1)
for count,phase,rep in itertools.product(range(6),(0,1,2),range(64)):
 nodes=NODES[:count];m={BS+44:rng.randrange(256)};seq=[BS,*nodes];chosen=rep%count if count else -1
 for i,p in enumerate(seq):m.update(b.d.write(p,4,seq[(i+1)%len(seq)]))
 for i,p in enumerate(nodes):
  rec=RECS[i]if rep&1 or i==chosen else 0;m.update(b.d.write(p+12,4,rec)|b.d.write(p+8,4,0x1234));
  if rec:m.update(b.d.write(rec+16,4,0x1234 if phase==1 and i==chosen else 0)|b.d.write(rec+20,4,0x1234 if phase==2 and i==chosen else 0))
 check(CB,(),(0,),{},m,{BS+44:0},phase if count else 0,1)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact=direct,scope='board timer-plan before MMIO, config pointer and debounce post-sampled state, tick tail, complete pure RAM threshold and guarded callback list; no hardware')
(D/'board-config-report.json').write_text(json.dumps(report,indent=2));print('tests',n,'matched',sum(v for k,v in counts.items()if k[-1]=='matched'),'refs',refs,'bad',bad[:4],'paths',{hex(k):len(v)for k,v in paths.items()},'direct',direct);assert not bad and not refs
