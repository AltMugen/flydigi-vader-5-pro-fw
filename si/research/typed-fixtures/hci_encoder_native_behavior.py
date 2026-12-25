"""Original/native variadic command packet ABI, explicit bounded synthetic
argument stack and observed send intent. No HCI command is transmitted."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass200';ROOT=0x1e17c10;DESC=0x600100;FMT=0x600200;DATA=0x600400;SLOT=0xe578;SEND=0x1dfff08;STRLEN=0x1127c0
anchors={'stock_memcpy':0x1127a8,'stock_memset':0x1127b4,'stock_strlen':STRLEN,'stock_hci_send_slot':SLOT,'memcpy':0x1127a8,'memset':0x1127b4}
P=D/'hci_encoder_native.o';E=Elf(str(P),P.read_bytes());allowed={int(m[1],16)for l in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines()if(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',l))};blob,rr=relocate(E,E.one('native_hci_encode'),ROOT,lambda z:(anchors[z.name],'native decoded ABI/data/ROM'));program=b.Program(blob,ROOT,0,allowed,{})
orig=b.bodies;inst=b.a.inst[ROOT];base=min(p for p,n,t in inst);end=max(p+n for p,n,t in inst);assert base==ROOT and end-base<1024;stock=b.Program(b.a.read(base,end-base),base,0,{p-base for p,n,t in inst},{ });site=0x1e17c3a-stock.base;_,_,n,t=b.d.dec.decode(stock.blob,site);assert t=='tbh [r1]' and n==2;_,_,_,guard=b.d.dec.decode(stock.blob,site-6);assert guard.startswith('if (r0 > 24) goto');start=site+n;entries={start+i*2:stock.blob[start+i*2:start+(i+1)*2]for i in range(25)};assert all(start+2*int.from_bytes(v,'little')in stock.allowed for v in entries.values());stock.tables[site]=entries
b.bodies=lambda a,c:(program if c else stock)if a==ROOT else (_ for _ in ()).throw(b.Refusal('unqualified dependency '+hex(a)))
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
def run(compiled,m,args,seed):
 vals=[DESC,*args[:3]];regs=b.Registers(vals+[0x5a5a0000+i for i in range(len(vals),16)]+[b.d.SP]);M=Mem(5,seed,m);path=set();capture.clear();b.execute(ROOT,compiled,True,regs,M,[5000],[],path);return regs[0],M.diff(),tuple(regs[4:17]),capture[:],path
rng=random.Random(2005);formats=['','1','2','3','4','H','B','D','P','E','N','L','Y','LV','LZ','LX','YV','YZ','YX','LVZ','B1P','22111B11','1LV','12H34B','E111','N1','?1U','YVP','D2PB1','LVYV','44','H2222','HP'];counts=collections.Counter();refs=collections.Counter();bad=[];paths=set();n=0
for fmt in formats:
 for repn in range(96):
  n+=1;opcode=rng.randrange(65536);m=b.d.write(DESC,2,opcode)|b.d.write(DESC+4,4,FMT)|b.d.write(SLOT,4,SEND)|dict(enumerate(fmt.encode()+bytes(1),FMT));args=[];packet=bytearray(opcode.to_bytes(2,'little')+b'\0');variable=0
  for ch in fmt:
   if ch in '1234H':
    v=rng.getrandbits(32);args.append(v);packet.extend(v.to_bytes(4,'little')[:(2 if ch=='H' else int(ch))]);continue
   if ch in 'LY':variable=rng.randrange(20);args.append(variable);packet.extend(bytes((variable,))if ch=='Y'else b'');continue
   if ch not in 'BDPENXVZ':continue
   if ch=='X':variable*=4
   if ch=='N':
    q=bytes(rng.randrange(1,256)for _ in range(rng.randrange(300)))+b'\0';packet.extend(q[:-1][:248].ljust(248,b'\0'))
   else:
    q=rng.randbytes({'B':6,'D':8,'P':16,'E':240}.get(ch,variable));packet.extend(q[::-1]if ch=='B'else q)
   addr=DATA+len(args)*512;m.update(dict(enumerate(q,addr)));args.append(addr)
  assert len(packet)<=256;packet[2]=len(packet)-3;m.update({b.d.SP+4*i+j:v for i,x in enumerate(args[3:])for j,v in enumerate(x.to_bytes(4,'little'))})
  try:o=run(False,m,args,n);c=run(True,m,args,n)
  except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[str(ex)]+=1;continue
  if o[:4]!=c[:4] or o[0]!=len(packet) or o[1] or o[3]!=[packet.hex()]:
   counts['mismatch']+=1
   if len(bad)<16:bad.append(dict(fmt=fmt,case=n,stock=o[:4],candidate=c[:4],expected=packet.hex()))
   continue
  counts['matched']+=1;paths.update(p for f,p in o[4])
report=dict(tests=n,counts=counts,refusals=refs,mismatches=bad,root_paths=sorted(paths),source_object=dict(bytes=len(blob),stock_bytes=sum(n for p,n,t in b.a.inst[ROOT]),compiled_sha256=digest(blob),relocations=rr),scope='native variadic argument home and caller stack, original/compiled read-only descriptor encoding, synthetic send intent only')
(D/'hci-encoder-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_object')else len(v)for k,v in report.items()});print(bad[:1]);assert not bad and not refs
