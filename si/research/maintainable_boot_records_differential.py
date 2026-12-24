"""Startup native record loading, pure synthetic config replies + RAM defaults."""
import pathlib,sys,os,json,random,collections,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;REC104=0x1e02f5e;SERIAL=0x1e02f84;SPI=0x1e02fe6;REC123=0x1e03092;TRANSPORT=0x1e0310a;READ=0x1e29a7e;COPY=0x1127a8
symbols={REC104:'boot_record104_native',SERIAL:'boot_serial_native',SPI:'boot_virtual_spi_native',REC123:'boot_record123_native',TRANSPORT:'boot_transport_native'}
bind={'stock_game':G,'stock_config':CFG,'stock_config_read':READ,'stock_memcpy':COPY,'stock_serial_fallback':0x1e156c6,'stock_spi_factory':0x1e15676,'stock_spi_tail':0x1e14e56,**{v:k for k,v in symbols.items()}}
path=A/'maintainable/boot_records_native.o';obj=Elf(str(path),path.read_bytes());by={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
 if line.startswith('Disassembly of section '):
  name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
  if active:by[active]=set()
  continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
programs={};comparisons=[]
for a,name in symbols.items():
 blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));programs[a]=b.Program(blob,a,0,by[name],{})
 n=sum(n for p,n,t in b.a.inst[a]);comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==b.a.read(a,n),compiled_sha256=digest(blob),relocations=rr))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
orig=b.execute;origrom=b.rom_helper;trace=[]
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==READ:
  key,dst,size=R[:3];data=records[key];assert size==len(data)
  if key==122:assert dst==G+3444
  else:assert M.stack(dst)
  trace.append(('read',key,'stack'if M.stack(dst)else dst,size));M.update(dict(enumerate(data,dst)));R[0]=size;return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,size=R[:3];trace.append(('copy',dst,'stack'if M.stack(src)else src,size,bytes(M.getbyte(src+i)for i in range(size)).hex()))
 return origrom(t,R,M,budget)
b.rom_helper=rom
serial=b.a.read(bind['stock_serial_fallback'],13);factory=b.a.read(bind['stock_spi_factory'],192);tail=b.a.read(bind['stock_spi_tail'],48)
def model(g,c,root,records):
 g=bytearray(g);c=bytearray(c);events=[]
 if root==REC104:
  r=records[104];events.extend((('read',104,'stack',382),('copy',G+5368,'stack',380,r[2:].hex())));g[5368:5748]=r[2:]
 if root in(SERIAL,SPI):
  r=records[125];events.append(('read',125,'stack',16));g[695:708]=r[1:14]if r[0]==53 else serial
 if root==SPI:
  r=records[122];events.append(('read',122,G+3444,192));g[3444:3636]=r
  if r[128]!=80 and r[129]!=253:
   events.append(('copy',G+3444,bind['stock_spi_factory'],192,factory.hex()));g[3444:3636]=factory
  g[3524:3537]=g[695:708];g[1756:1820]=b'\xff'*16+tail
 if root==REC123:
  r=records[123];events.append(('read',123,'stack',24));c[0]=r[2]if r[0]==85 and r[2]<=8 else 0;g[46]=198 if r[0]==85 and r[5]==198 else 255;g[27]=4;g[34]=184
 if root==TRANSPORT:
  g[440]=g[444]=0;g[176:190]=b'\x3f'+bytes(13);g[88:92]=bytes((48,0,0,0));g[448:456]=bytes(8)
 return g,c,events
rng=random.Random(170);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((REC104,32),(SERIAL,64),(SPI,128),(REC123,96),(TRANSPORT,32)):
 for k in range(ncase):
  g=rng.randbytes(6000);c=rng.randbytes(1200)
  records={j:bytearray(rng.randbytes(n))for j,n in ((104,382),(125,16),(122,192),(123,24))}
  records[125][0]=53 if k%2 else 54
  records[122][128]=80 if k&2 else 81;records[122][129]=253 if k&4 else 254
  records[123][0]=85 if k&1 else 84;records[123][2]=[0,8,9,255][k//2%4];records[123][5]=198 if k&8 else 199
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CFG))}
  eg,ec,events=model(g,c,root,records);case=dict(root=hex(root),k=k,valid_serial=records[125][0]==53,spi_marker=[records[122][128],records[122][129]],settings=list(records[123][:6]));cases.append(case)
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,(),5,k,0,mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,(),5,k,0,mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w[1];ag=bytes(actual[G+j]for j in range(len(g)));ac=bytes(actual[CFG+j]for j in range(len(c)))
  if ag!=eg or ac!=ec or wa!=events or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_model_g=[(i,x,y)for i,(x,y)in enumerate(zip(ag,eg))if x!=y][:8],stock_model_c=[(i,x,y)for i,(x,y)in enumerate(zip(ac,ec))if x!=y][:8],stock_calls=wa,want_calls=events,compiled_calls=qa,compiled_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1])if w[1].get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1;paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C boot record extraction and RAM defaults',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,storage_reads_fully_initialized_synthetic_only=True)
(A/'maintainable-boot-records-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases) and not mismatch
