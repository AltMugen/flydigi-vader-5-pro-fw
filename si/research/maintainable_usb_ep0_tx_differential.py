"""Whole EP0 IN packet state update, synthetic DMA and CSR boundaries."""
import pathlib,sys,os,json,random,collections,re,subprocess,struct
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;ROOT=0x1e020b8;COUNT=0x1e1808;CSR_READ=0x1e0206c;CSR_WRITE=0x1e0208a;CSR_END=0x1e020b4;COPY=0x1127a8;CTX=0x600100;BUF=0x600200;DESC=0x600600;DMA=0x600700
bind={'stock_game':G,'stock_ep0_count':COUNT,'stock_ep0_csr_read':CSR_READ,'stock_ep0_csr_write':CSR_WRITE,'stock_memcpy':COPY}
path=A/'maintainable/usb_ep0_tx_native.o';obj=Elf(str(path),path.read_bytes());sym=obj.one('usb_ep0_tx_native');blob,rr=relocate(obj,sym,ROOT,lambda t:(bind[t.name],'audited symbol'));allowed=set();active=False
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.endswith('.text.usb_ep0_tx_native:');continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());allowed.add(int(m[1],16))
program=b.Program(blob,ROOT,0,allowed,{})
n=sum(n for p,n,t in b.a.inst[ROOT]);comparisons=[dict(root=hex(ROOT),symbol=sym.name,compiler_size=len(blob),stock_size=n,direct_exact=blob==b.a.read(ROOT,n),compiled_sha256=digest(blob),relocations=rr)]
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root==ROOT:return program
 return base(root,compiled)
b.bodies=compiled_provider
orig=b.execute;origrom=b.rom_helper;trace=[]
class FixtureMem(b.Mem):
 def ram(self,a):return COUNT<=a<COUNT+4 or super().ram(a)
 def update(self,mm):
  if any(COUNT<=a<COUNT+4 for a in mm):
   assert set(mm)==set(range(COUNT,COUNT+4));trace.append(('count',sum(mm[COUNT+j]<<(8*j)for j in range(4))))
  return super().update(mm)
b.Mem=FixtureMem
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==CSR_READ:trace.append(('csr-read',));R[0]=csr;return
 if root in(CSR_WRITE,CSR_END):trace.append(('csr-write',10 if root==CSR_END else R[0]));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,n=R[:3];assert dst==DMA and BUF<=src<BUF+512 and n<=64;trace.append(('copy',dst,src,n,bytes(M.getbyte(src+j)for j in range(n)).hex()))
 return origrom(t,R,M,budget)
b.rom_helper=rom
def model(c,buf,dma,cnt,csr,present):
 c=bytearray(c);dma=bytearray(dma);events=[('csr-read',)]
 if csr&2:return c,dma,cnt,events
 remaining=struct.unpack_from('<H',c,2)[0];cursor=struct.unpack_from('<I',c,8)[0]
 if remaining:
  n=min(64,remaining)
  if present:
   data=buf[cursor-BUF:cursor-BUF+n];dma[:n]=data;cnt=n;events.extend((('copy',DMA,cursor,n,data.hex()),('count',n)))
  remaining-=n;cursor+=n;struct.pack_into('<H',c,2,remaining);struct.pack_into('<I',c,8,cursor)
  if remaining or c[21]:events.append(('csr-write',2));return c,dma,cnt,events
 events.append(('csr-write',10));c[1]=0;return c,dma,cnt,events
rng=random.Random(178);results=collections.Counter();paths=set();mismatch=[];cases=[]
for k in range(512):
 g=bytearray(rng.randbytes(600));c=bytearray(rng.randbytes(24));buf=rng.randbytes(512);dma=rng.randbytes(64);cnt=rng.getrandbits(32);csr=(0,2,1,16,4,255,128,64)[k%8];present=(k//8)%2
 struct.pack_into('<I',g,384,DESC if present else 0);c[1]=(k//16)%5;c[21]=(k//80)%2;struct.pack_into('<H',c,2,(0,1,63,64,65,128,255,65535)[k//5%8]);struct.pack_into('<I',c,8,BUF+(k%400))
 mem={**dict(enumerate(g,G)),**dict(enumerate(c,CTX)),**dict(enumerate(buf,BUF)),**dict(enumerate(dma,DMA)),**b.d.write(DESC,4,DMA),**b.d.write(COUNT,4,cnt)}
 ec,ed,ex,events=model(c,buf,dma,cnt,csr,present);case=dict(i=k,csr=csr,remaining=struct.unpack_from('<H',c,2)[0],present=present);cases.append(case)
 try:
  trace.clear();w,wt,wr,wf=b.run(ROOT,False,True,(CTX,),5,k,0,mem);wa=trace.copy()
  trace.clear();q,qt,qr,qf=b.run(ROOT,True,True,(CTX,),5,k,0,mem);qa=trace.copy()
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=mem|w[1];ac=bytes(actual[CTX+j]for j in range(len(c)));ad=bytes(actual[DMA+j]for j in range(len(dma)));ax=sum(actual[COUNT+j]<<(8*j)for j in range(4))
 if ac!=ec or ad!=ed or ax!=ex or wa!=events or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_calls=wa,want_calls=events,compiled_calls=qa));continue
 results['matched']+=1
 for t in wa:results[t[0]+' entries']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C EP0 transmit helper',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,synthetic_count_word=hex(COUNT))
(A/'maintainable-usb-ep0-tx-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert results['matched']==len(cases)and not mismatch
