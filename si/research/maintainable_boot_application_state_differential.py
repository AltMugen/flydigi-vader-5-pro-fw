"""Scoped original application startup shared-RAM blocks and real compiled C.
No physical boot, record device, GPIO or export operation; only RAM fixture."""
import pathlib,sys,os,json,random,collections,re,subprocess,inspect,struct
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;ROOT=0x1e034d2;IDENT=0x1e44500;EXPORT=0x1e1c524;EXPORT_BUF=0x4e0c;COUNTER=0x6a09;PA=0x1e5004;EVENT=0x259e;CHANNEL=0x1e1499c;READ=0x1e29a7e;COPY=0x1127a8;ZERO=0x1127b4
symbols={ROOT:'boot_ram_startup_native',IDENT:'boot_identity_native',EXPORT:'boot_export_identity_native',0x1e02f5e:'boot_record104_native',0x1e02f84:'boot_serial_native',0x1e02fe6:'boot_virtual_spi_native',0x1e03092:'boot_record123_native',0x1e0310a:'boot_transport_native',0x1e02e74:'startup_input_native',0x1e02e58:'main_buttons_native',0x1e03db8:'startup_gate_native',0x1e03dc6:'strap_debounce_native',0x1e04804:'companion_lt',0x1e04814:'companion_rt'}
bind={'stock_game':G,'stock_config':CFG,'stock_identity_template':0x1e14a33,'stock_identity_name':0x1e14d8f,'stock_identity_export':EXPORT_BUF,'stock_config_read':READ,'stock_memcpy':COPY,'stock_memset':ZERO,'stock_serial_fallback':0x1e156c6,'stock_spi_factory':0x1e15676,'stock_spi_tail':0x1e14e56,'stock_strap_counter':COUNTER,'stock_gpio_a':PA,'stock_event_channel':CHANNEL,'stock_event_post':EVENT,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for path in (A/'maintainable/boot_application_state_native.o',A/'maintainable/boot_records_native.o',A/'maintainable/startup_input_native.o',A/'maintainable/refactor/companion_input_refactor.o'):
 obj=Elf(str(path),path.read_bytes());by={};active=None;table=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=(set(),{});table=None
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   off=int(m[1],16);encoded=bytes.fromhex(m[2]);op=m[3].strip();allowed,tables=by[active]
   if re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',op):
    assert table is not None;tables[table][off]=encoded;continue
   table=None;allowed.add(off)
   if re.match(r'tb([bh]) \[r\d+\]',op):table=off;tables[table]={}
 for a,name in symbols.items():
  if name not in by:continue
  blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));allowed,tables=by[name];assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables);n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies;stock=base(ROOT,False)
stock_identity=b.Program(stock.blob,stock.base,0x1e035a8-stock.base,stock.allowed,stock.tables);stock_startup=b.Program(stock.blob,stock.base,0x1e03648-stock.base,stock.allowed,stock.tables)
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 if root==ROOT and not compiled:return stock_startup
 if root==IDENT and not compiled:return stock_identity
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute);needle='    while budget[0]>0:\n';assert source.count(needle)==1;source=source.replace(needle,needle+'        if not compiled and ((root==0x1e034d2 and program.base+pc==0x1e038b0) or (root==0x1e44500 and program.base+pc==0x1e0360c)):\n            stops.append(program.base+pc);return\n');b.stops=[];exec(source,b.__dict__)
orig=b.execute;origrom=b.rom_helper;origread=b.read;trace=[];gpio_reads=[]
def fixture_read(M,a,n):
 if a==PA:assert n==4;gpio_reads.append((a,n,gpio<<15));return gpio<<15
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==READ:
  key,dst,size=R[:3];data=records[key];assert size==len(data)
  if key in (122,126,117):assert dst==G+{122:3444,126:1324,117:156}[key]
  else:assert M.stack(dst)
  trace.append(('read',key,'stack'if M.stack(dst)else dst,size));M.update(dict(enumerate(data,dst)));R[0]=size;return
 if root==EVENT:trace.append(('event',*R[:4]));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,size=R[:3];trace.append(('copy','stack'if M.stack(dst)else dst,'stack'if M.stack(src)else src,size,bytes(M.getbyte(src+i)for i in range(size)).hex()))
 if t==ZERO:trace.append(('zero',*R[:3]))
 return origrom(t,R,M,budget)
b.rom_helper=rom
identity=b.a.read(bind['stock_identity_template'],16);name=b.a.read(bind['stock_identity_name'],21)
serial=b.a.read(bind['stock_serial_fallback'],13);factory=b.a.read(bind['stock_spi_factory'],192);tail=b.a.read(bind['stock_spi_tail'],48)
def model(g,c,export,count,gpio,root,records):
 g=bytearray(g);c=bytearray(c);events=[]
 def cp(dst,src,val):events.append(('copy',dst,src,len(val),bytes(val).hex()))
 def read(key,dst):events.append(('read',key,dst,len(records[key])));return records[key]
 if root==IDENT:
  g[620:626]=c[196:202];cp(G+620,CFG+196,g[620:626])
  g[644:650]=g[620:626];cp(G+644,G+620,g[644:650])
  g[740:756]=identity;cp(G+740,bind['stock_identity_template'],identity);g[64]=21
  g[1376:1397]=name;cp(G+1376,bind['stock_identity_name'],name)
  g[632:638]=g[644:650];cp(G+632,G+644,g[632:638]);g[636]=(g[648]+34)&255;g[637]=(g[649]+34)&255
  export=bytes(g[632:638]);cp(EXPORT_BUF,G+632,export);return g,c,export,count,events
 # Main input/debounce and actual record/serial/virtual SPI helper sequence.
 raw=struct.unpack_from('<I',g,949)[0];mapping=(15,14,13,12,2,1,8,3,0,9,4,5,6,7,10,11)
 mapped=sum(((raw>>j)&1)<<v for j,v in enumerate(mapping))|((raw>>24)&1)<<17|((raw>>27)&1)<<16
 struct.pack_into('<I',g,288,mapped);g[12:14]=g[966:968]
 pulse=not gpio and count>16;count=0 if gpio or pulse else count+1
 if pulse:
  struct.pack_into('<I',c,96,1);struct.pack_into('<H',g,152,80);struct.pack_into('<I',g,500,7);events.append(('event',CHANNEL,0x40000a,0,0))
 r=read(104,'stack');g[5368:5748]=r[2:];cp(G+5368,'stack',r[2:])
 g[360:364]=g[288:292]
 r=read(125,'stack');g[695:708]=r[1:14]if r[0]==53 else serial
 r=read(122,G+3444);g[3444:3636]=r
 if r[128]!=80 and r[129]!=253:g[3444:3636]=factory;cp(G+3444,bind['stock_spi_factory'],factory)
 g[3524:3537]=g[695:708];g[1756:1820]=b'\xff'*16+tail
 # Defaults: byte/word exact final state.
 for off,n in ((328,12),(288,4),(150,6),(28,6)):g[off:off+n]=bytes(n)
 for off,v in ((92,18),(504,0),(99,0),(436,0),(47,1),(96,0),(41,0),(48,0),(324,0),(88,0),(156,0),(22,160),(43,15),(536,0),(340,0),(224,0),(120,0),(532,0),(27,4),(304,0),(308,0),(312,0),(107,25),(512,1),(344,0),(49,0),(464,1),(34,184)):g[off]=v
 c[0]=0
 g[1324:1376]=read(126,G+1324)
 if g[1324]!=85:g[1324:1376]=bytes(52);events.append(('zero',G+1324,0,52))
 for dst,src in ((5890,1328),(5906,1344)):g[dst:dst+16]=g[src:src+16];cp(G+dst,G+src,g[dst:dst+16])
 r=read(116,'stack');g[772:788]=r[:16];g[626:632]=r[16:];cp(G+772,'stack',r[:16]);cp(G+626,'stack',r[16:])
 r=read(119,'stack')
 for j in range(4):g[2444+22*j:2466+22*j]=r[22*j:22*j+22];cp(G+2444+22*j,'stack',r[22*j:22*j+22])
 r=read(120,'stack');slot=None
 if r[0]!=83:g[92]=18;g[42]=g[41]=0;slot=1
 else:
  g[92],g[42],g[41]=r[1:4]
  if g[92]==15:
   slot=3 if g[41]else 2
   if not g[41]:g[42]=0
  elif g[92]==18:slot=1
  elif g[92]==19:slot=0
 if slot is not None:
  a=2444+22*slot;g[772:788]=g[a:a+16];g[626:632]=g[a+16:a+22];cp(G+772,G+a,g[772:788]);cp(G+626,G+a+16,g[626:632])
 if g[92]==15:g[43]=15 if g[41]else 1
 elif g[92]==19:g[43]=3
 elif g[92]==20:g[43]=15
 elif g[92]!=18:g[92]=18;g[43]=15
 r=read(123,'stack');c[0]=r[2]if r[0]==85 and r[2]<=8 else 0;g[46]=198 if r[0]==85 and r[5]==198 else 255;g[27]=4;g[34]=184
 r=read(118,'stack');g[15]=int(r[0]==83)
 if g[15]:g[658:682]=r[26:50]
 g[156:158]=read(117,G+156);g[14]=0;g[50]=1
 g[440]=g[444]=0;g[176:190]=b'\x3f'+bytes(13);g[88:92]=bytes((48,0,0,0));g[448:456]=bytes(8)
 return g,c,export,count,events
rng=random.Random(174);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((IDENT,96),(ROOT,384)):
 for k in range(ncase):
  g=rng.randbytes(6200);c=rng.randbytes(1200);export=rng.randbytes(6);count=(0,16,17,255)[k%4];gpio=k//4%2
  records={j:bytearray(rng.randbytes(n))for j,n in ((104,382),(125,16),(122,192),(126,52),(116,22),(119,88),(120,4),(123,24),(118,54),(117,2))}
  records[125][0]=53 if k%2 else 54;records[122][128]=80 if k&2 else 81;records[122][129]=253 if k&4 else 254
  records[126][0]=85 if k&1 else 84;records[120][0]=83 if k&8 else 82;records[120][1]=(15,18,19,20,255,16)[k//16%6];records[120][3]=k//96%2
  records[123][0]=85 if k&2 else 84;records[123][2]=(0,8,9,255)[k//4%4];records[123][5]=198 if k&8 else 199
  records[118][0]=83 if k&4 else 82
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CFG)),**dict(enumerate(export,EXPORT_BUF)),COUNTER:count}
  eg,ec,ee,ex_count,want=model(g,c,export,count,gpio,root,records);case=dict(root=hex(root),k=k,mode=records[120][1],mode_valid=records[120][0]==83,cal_valid=records[118][0]==83);cases.append(case)
  try:
   M=b.Mem(5,k,mem);sp=b.d.SP-144;M.stack_alloc(sp,b.d.SP)
   R=b.Registers([0]*16+[sp]);R[5]=G;R[8]=31540600;R[7]=G+436;R[4]=G+620;R[9]=G+1324;R[10]=CFG;R[11]=0x1e5088;R[12]=G+504
   footprint=set();trace.clear();gpio_reads.clear();b.stops.clear();b.execute(root,False,True,R,M,[15000],[],footprint);assert b.stops==([0x1e0360c]if root==IDENT else [0x1e038b0])
   w=M.diff();wa=trace.copy();wr=tuple(gpio_reads)
   trace.clear();gpio_reads.clear();q,qt,qr,qf=b.run(root,True,True,(),5,k,0,mem);qa=trace.copy();qe=tuple(gpio_reads)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w;wg=bytes(actual[G+j]for j in range(len(g)));wc=bytes(actual[CFG+j]for j in range(len(c)));we=bytes(actual[EXPORT_BUF+j]for j in range(6))
  if wg!=eg or wc!=ec or we!=ee or actual[COUNTER]!=ex_count or wa!=want or q[1]!=w or qa!=wa or qe!=wr:
   mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(wg,eg))if x!=y][:8],stock_model_c=[(j,x,y)for j,(x,y)in enumerate(zip(wc,ec))if x!=y][:8],stock_calls=wa,want_calls=want,compiled_calls=qa,compiled_diff=[(hex(a),w.get(a),q[1].get(a))for a in set(w)|set(q[1])if w.get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1;results['GPIO read fixture']+=len(wr);results['record read entry']+=sum(t[0]=='read'for t in wa);paths.update(p for f,p in footprint)
report=dict(candidate='source-only natural C scoped boot application state',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_live_frame=True,not_whole_boot=True,not_actual_io=True,fully_initialized_synthetic_records_only=True)
(A/'maintainable-boot-application-state-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:1]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
