"""Scoped ready-controller startup, pure RAM prep/profile/callback/task order.
The intervening physical SPI/IRQ setup is excluded in both stock and C."""
import pathlib,sys,os,json,random,collections,re,subprocess,inspect,struct,ast
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;ROOT=0x1e034d2;PRE=0x1e44500;RX=0x6a0c;TX=0x6a2c;COUNTER=0x6a09;PA=0x1e5004;EVENT=0x259e;CHANNEL=0x1e1499c;ZERO=0x1127b4;TASK=0x1e29986;USER=0x1e148aa;BT=0x1e1486c
INIT=0x1e0317a;VALIDATE=0x1e031b2;BUILD=0x1e031c8
symbols={ROOT:'boot_post_callbacks_native',PRE:'boot_spi_prepare_native',INIT:'profile_table_init_native',VALIDATE:'profile_table_validate_native',BUILD:'profile_index_build_native',0x1e44000:'append_index',0x1e44100:'clear_index',0x1e44200:'find_modifier',0x1e02e74:'startup_input_native',0x1e02e58:'main_buttons_native',0x1e03db8:'startup_gate_native',0x1e03dc6:'strap_debounce_native',0x1e04804:'companion_lt',0x1e04814:'companion_rt'}
bind={'stock_game':G,'stock_config':CFG,'stock_spi_rx':RX,'stock_spi_tx':TX,'stock_user_name':USER,'stock_btstack_name':BT,'stock_btmain_name':CHANNEL,'stock_memset':ZERO,'stock_task_create':TASK,'stock_strap_counter':COUNTER,'stock_gpio_a':PA,'stock_event_channel':CHANNEL,'stock_event_post':EVENT,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for path in (A/'maintainable/boot_post_controller_native.o',A/'maintainable/profile_index_native.o',A/'maintainable/startup_input_native.o',A/'maintainable/refactor/companion_input_refactor.o'):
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
stock_pre=b.Program(stock.blob,stock.base,0x1e038d8-stock.base,stock.allowed,stock.tables);stock_post=b.Program(stock.blob,stock.base,0x1e039a4-stock.base,stock.allowed,stock.tables)
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 if root==ROOT and not compiled:return stock_post
 if root==PRE and not compiled:return stock_pre
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute);needle='    while budget[0]>0:\n';assert source.count(needle)==1;source=source.replace(needle,needle+'        if not compiled and ((root==0x1e034d2 and program.base+pc==0x1e03a60) or (root==0x1e44500 and program.base+pc==0x1e03924)):\n            stops.append(program.base+pc);return\n');b.stops=[];exec(source,b.__dict__)
orig=b.execute;origrom=b.rom_helper;origread=b.read;trace=[];gpio_reads=[]
def fixture_read(M,a,n):
 if a==PA:assert n==4;gpio_reads.append((a,n,gpio<<15));return gpio<<15
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==EVENT:trace.append(('event',*R[:4]));R[0]=ret_value;return
 if root==TASK:trace.append(('task',*R[:2]));R[0]=ret_value;return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==ZERO:
  addr,value,n=R[:3];trace.append(('zero',addr,value,n))
  if (addr,value,n)==(CFG+213,255,900):
   assert all(M.ram(addr+i)for i in range(n));M.update({addr+i:255 for i in range(n)});R[0]=addr;return True
 return origrom(t,R,M,budget)
b.rom_helper=rom
tree=ast.parse((A/'maintainable_profile_index_differential.py').read_text());node=next(x for x in tree.body if isinstance(x,ast.FunctionDef)and x.name=='model');exec(compile(ast.Module(body=[node],type_ignores=[]),'prior-index-model','exec'),globals());index_model=model
def model(g,c,buf,count,gpio,root):
 g=bytearray(g);c=bytearray(c);events=[]
 if root==PRE:
  c[92]=3;c[105]=c[106]=0;g[944:968]=bytes(24);struct.pack_into('<I',g,276,0x1e03ee6)
  events.extend((('zero',G+944,0,24),('zero',RX,0,32),('zero',TX,0,32)));return g,c,bytes(64),count,events
 g[376]=1;struct.pack_into('<4I',g,260,0x1e03f2a,0x1e0436e,0x1e031b2,0x1e03dbc)
 g,c,t=index_model(g,c,VALIDATE,c[213:215]);events.extend(('zero',*x)for x in t)
 g[2988:3136]=bytes(148);g[3636:3852]=bytes(216);g[3122]=1
 events.append(('zero',G+2988,0,148));events.extend(('zero',G+3636+36*j,0,36)for j in range(6))
 g,c,t=index_model(g,c,BUILD,c[213:215]);events.extend(('zero',*x)for x in t)
 g[131]=0;g[724:740]=bytes([255])*16;events.append(('zero',G+724,255,16))
 raw=struct.unpack_from('<I',g,949)[0];mapping=(15,14,13,12,2,1,8,3,0,9,4,5,6,7,10,11)
 mapped=sum(((raw>>j)&1)<<v for j,v in enumerate(mapping))|((raw>>24)&1)<<17|((raw>>27)&1)<<16
 struct.pack_into('<I',g,288,mapped);g[12:14]=g[966:968];pulse=not gpio and count>16;count=0 if gpio or pulse else count+1
 if pulse:
  struct.pack_into('<I',c,96,1);struct.pack_into('<H',g,152,80);struct.pack_into('<I',g,500,7);events.append(('event',CHANNEL,0x40000a,0,0))
 events.extend((('task',0x1e0a76e,USER),('event',USER,0x400001,0,0),('task',0x1e1311c,BT),('task',0x1e0b4c6,CHANNEL),('event',CHANNEL,0x400001,0,0)))
 return g,c,buf,count,events
rng=random.Random(175);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((PRE,96),(ROOT,384)):
 for k in range(ncase):
  g=bytearray(rng.randbytes(4000));c=bytearray(rng.randbytes(1200));buf=rng.randbytes(64);count=(0,16,17,255)[k%4];gpio=k//4%2;ret_value=(0,1,0xffffffff,22)[k%4]
  c[213]=253 if k%2 else 0;c[214]=(0,187,204,255)[k//2%4];c[228]=(0,3,4,255)[k//8%4]
  for j in range(15):c[256+8*j]=rng.choice((0,10,12,31,32,43,44,255));c[257+8*j]=rng.choice((0,11,15,34,255))
  for j in range(60):c[376+4*j]=rng.choice((0,10,31,32,43,44,127,128,255));c[377+4*j]=rng.choice((0,4,6,8,50,255))
  # Already-established hardware registration context; not executed here.
  struct.pack_into('<I',g,372,0x1e0413a);g[380]=1;g[376]=0
  mem={**dict(enumerate(g,G)),**dict(enumerate(c,CFG)),**dict(enumerate(buf,RX)),COUNTER:count}
  eg,ec,eb,ex_count,want=model(g,c,buf,count,gpio,root);case=dict(root=hex(root),k=k,marker=c[213],format=c[214]);cases.append(case)
  try:
   M=b.Mem(5,k,mem);sp=b.d.SP-144;M.stack_alloc(sp,b.d.SP)
   R=b.Registers([0]*16+[sp]);R[5]=G;R[8]=31540600;R[7]=G+372;R[4]=0;R[9]=1;R[10]=CFG if root==PRE else CFG+92;R[11]=0x1e5088;R[12]=G+260
   footprint=set();trace.clear();gpio_reads.clear();b.stops.clear();b.execute(root,False,True,R,M,[20000],[],footprint);assert b.stops==([0x1e03924]if root==PRE else [0x1e03a60])
   w=M.diff();wa=trace.copy();wr=tuple(gpio_reads)
   trace.clear();gpio_reads.clear();q,qt,qr,qf=b.run(root,True,True,(),5,k,0,mem);qa=trace.copy();qe=tuple(gpio_reads)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w;wg=bytes(actual[G+j]for j in range(len(g)));wc=bytes(actual[CFG+j]for j in range(len(c)));wb=bytes(actual[RX+j]for j in range(64))
  if wg!=eg or wc!=ec or wb!=eb or actual[COUNTER]!=ex_count or wa!=want or q[1]!=w or qa!=wa or qe!=wr:
   mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(wg,eg))if x!=y][:8],stock_model_c=[(j,x,y)for j,(x,y)in enumerate(zip(wc,ec))if x!=y][:8],stock_calls=wa,want_calls=want,compiled_calls=qa,compiled_diff=[(hex(a),w.get(a),q[1].get(a))for a in set(w)|set(q[1])if w.get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1;results['GPIO read fixture']+=len(wr);results['task creation entry']+=sum(t[0]=='task'for t in wa);results['event post entry']+=sum(t[0]=='event'for t in wa);paths.update(p for f,p in footprint)
report=dict(candidate='source-only natural C post-controller startup software scopes',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_live_frame=True,not_whole_boot=True,not_actual_io=True,physical_spi_irq_setup_excluded=True)
(A/'maintainable-boot-post-controller-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:1]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
