"""Original/native variadic command packet ABI, explicit bounded synthetic
argument stack and observed send intent. No HCI command is transmitted."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass201';ROOT=0x1e17c10;DESC=0x600100;FMT=0x600200;DATA=0x600400;SLOT=0xe578;SEND=0x1dfff08;STRLEN=0x1127c0
anchors={'stock_memcpy':0x1127a8,'stock_memset':0x1127b4,'stock_strlen':STRLEN,'stock_hci_send_slot':SLOT,'memcpy':0x1127a8,'memset':0x1127b4}
P=A/'typed-controller-pass200/hci_encoder_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};blob,rr=relocate(E,E.one('native_hci_encode'),ROOT,lambda z:(anchors[z.name],'native decoded ABI/data/ROM'));program=b.Program(blob,ROOT,0,allowed,{})
orig=b.bodies;inst=b.a.inst[ROOT];base=min(p for p,n,t in inst);end=max(p+n for p,n,t in inst);assert base==ROOT and end-base<1024;stock=b.Program(b.a.read(base,end-base),base,0,{p-base for p,n,t in inst},{ });site=0x1e17c3a-stock.base;_,_,n,t=b.d.dec.decode(stock.blob,site);assert t=='tbh [r1]' and n==2;_,_,_,guard=b.d.dec.decode(stock.blob,site-6);assert guard.startswith('if (r0 > 24) goto');start=site+n;entries={start+i*2:stock.blob[start+i*2:start+(i+1)*2]for i in range(25)};assert all(start+2*int.from_bytes(v,'little')in stock.allowed for v in entries.values());stock.tables[site]=entries
CREATE=0x1e04a2e;DISCONNECT=0x1e01d38;G=29456
programs={ROOT:program};originals={ROOT:stock};meta={}
P=D/'hci_adapters_native.o';E=Elf(str(P),P.read_bytes());by={};active=None
for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if l.startswith('Disassembly of section '):active=l.removeprefix('Disassembly of section .text.').removesuffix(':');by[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l)):by[active].add(int(m[1],16))
bind={'stock_game':G,'stock_create_descriptor':0x1e14474,'stock_disconnect_descriptor':0x1e146e4,'native_hci_encode':ROOT}
for a,name in ((CREATE,'native_create_connection'),(DISCONNECT,'native_disconnect')):
 blob,rel=relocate(E,E.one(name),a,lambda z:(bind[z.name],'decoded caller ABI/data'));programs[a]=b.Program(blob,a,0,by[name],{});inst=b.a.inst[a];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);originals[a]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[name]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rel,compiled_sha256=digest(blob))
b.bodies=lambda a,c:(programs if c else originals)[a] if a in programs else (_ for _ in ()).throw(b.Refusal('unqualified dependency '+hex(a)))
# Actual variadic prologue saves scratch r1-r3 into caller argument home;
# actual epilogue discards twelve bytes instead of restoring scratch regs.
# Only this root and exact matching top frame permit the discard.
src=inspect.getsource(b.execute);point='                else:M.stack_free(old,new)';assert src.count(point)==1
src=src.replace(point,'''                else:
                    if root==0x1e17c10 and step==12 and saved and saved[-1]==([1,2,3],False,old):saved.pop()
                    M.stack_free(old,new)''');old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])";new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e17c10 or t!=0x1dfff08 or R[0]!=1 or not M.stack(R[1]) or not 3<=R[2]<=256:raise Refusal('unproved HCI send ABI')
                trace.append(t);capture_packet(R,M)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])""";assert src.count(old)==1;exec(src.replace(old,new),b.__dict__)
capture=[]
def capture_packet(R,M):capture.append(bytes(M.getbyte(R[1]+i)for i in range(R[2])).hex())
b.capture_packet=capture_packet
oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==STRLEN:
  a=R[0];assert DATA<=a<DATA+8192
  n=0
  while n<512 and M.getbyte(a+n):n+=1
  if n==512:raise b.Refusal('unterminated synthetic string')
  R[0]=n;R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
class Mem(b.Mem):
 def getbyte(self,k):
  # Caller-supplied stack arguments beyond register r3 are read-only and
  # explicitly initialized; other stack reads keep strict original guard.
  if b.d.SP<=k<b.d.SP+64 and k in self.override:return self.override[k]
  return super().getbyte(k)
def run(root,compiled,m,args,seed):
 vals=list(args);regs=b.Registers(vals+[0x5a5a0000+i for i in range(len(vals),16)]+[b.d.SP]);M=Mem(5,seed,m);path=set();capture.clear();b.execute(root,compiled,True,regs,M,[5000],[],path);return regs[0],M.diff(),tuple(regs[4:17]),capture[:],path
rng=random.Random(2015);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for root,mode,handle,flags in itertools.product((CREATE,DISCONNECT),(0,10,12,15,18,19,20,255),(0,1,127,255),(0,1<<20,0xffffffff)):
 for repn in range(8):
  n+=1;g=bytearray(rng.randbytes(700));g[92]=mode;g[88]=handle;g[328:332]=flags.to_bytes(4,'little');m=dict(enumerate(g,G));m.update(b.d.write(SLOT,4,SEND));exp={}
  if root==CREATE:
   p=0xcc18 if mode==15 else 0x3318 if mode==19 else 0x3306;clock=0xe433 if mode==15 else 0;rep=1 if mode==15 else 0
   want=bytes((5,4,13))+g[626:632][::-1]+p.to_bytes(2,'little')+bytes((rep,0))+clock.to_bytes(2,'little')+bytes((1,));exp={G+328+j:v for j,v in enumerate((flags&~(1<<20)).to_bytes(4,'little'))if v!=g[328+j]}
  else:want=bytes((6,4,3,handle,0,0x13))
  try:o=run(root,False,m,(),n);c=run(root,True,m,(),n)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(hex(root),str(ex))]+=1;continue
  if o[:4]!=c[:4] or o[0]!=len(want) or o[1]!=exp or o[3]!=[want.hex()]:
   counts[(hex(root),'mismatch')]+=1
   if len(bad)<16:bad.append(dict(root=hex(root),mode=mode,handle=handle,flags=flags,stock=o[:4],candidate=c[:4],expected=want.hex(),expected_delta=exp))
   continue
  counts[(hex(root),'matched')]+=1
  # Separate closure by stock CFG address ownership (actual spans disjoint).
  for owner,p in o[4]:
   assert owner in originals;paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,scope='actual caller variadic ABI original and compiled, exact captured packet intent no live connection or radio')
(D/'hci-adapters-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:1]);assert not bad and not refs
