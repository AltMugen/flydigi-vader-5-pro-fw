"""Diagnostic natural LED waveform + link-state / pairing-record composition.
Every physical or persistent operation is a captured synthetic boundary."""
import pathlib,sys,os,json,random,collections,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;DMA=0x6c40;SEM=0x7b5c;LED=0x1e0485c;CLAMP=0x1e0a588;PAIR=0x1e0ac98;CLEAR=0x1e0adbc;LINK=0x1e0adaa
WAIT=0x2442;ENABLE=0x1e03142;BAUD=0x1e02820;SEND=0x1e03e38;COPY=0x1127a8;WRITE=0x1e29b48;DELAY=0x1908;EVENT=0x259e;CHANNEL=0x1e1486c
symbols={LED:'led_submit_native',CLAMP:'led_clamp_native',PAIR:'pairing_commit_native',CLEAR:'main_link_clear_native',LINK:'main_link_event_native'}
bind={'stock_game':G,'stock_led_dma':DMA,'stock_led_semaphore':SEM,'stock_led_wait':WAIT,'stock_spi_enable':ENABLE,'stock_spi_baud':BAUD,'stock_spi_send':SEND,'stock_memcpy':COPY,'stock_config_write':WRITE,'stock_delay':DELAY,'stock_event_post':EVENT,'stock_link_channel':CHANNEL,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for path in (A/'maintainable/led_transport_native.o',A/'maintainable/main_link_native.o'):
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
  blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));allowed,tables=by[name];assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables);n=sum(n for p,n,t in b.a.inst[a]);comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==b.a.read(a,n),compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
orig=b.execute;origrom=b.rom_helper;trace=[]
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==WRITE:
  key,addr,n=R[:3];assert (key,n)in((126,52),(116,22),(120,4),(119,88))
  trace.append(('write',key,'stack'if M.stack(addr)else addr,n,bytes(M.getbyte(addr+i)for i in range(n)).hex()));R[0]=ret_value;return
 if root==WAIT:assert R[:2]==[SEM,0];trace.append(('wait',*R[:2]));R[0]=ret_value;return
 if root==ENABLE:trace.append(('enable',*R[:2]));return
 if root==BAUD:trace.append(('baud',*R[:2]));R[0]=ret_value;return
 if root==SEND:
  assert R[:4]==[2,DMA,241,0];trace.append(('send',*R[:4],bytes(M.getbyte(DMA+i)for i in range(241)).hex()));return
 if root==DELAY:trace.append(('delay',R[0]));return
 if root==EVENT:trace.append(('event',*R[:4]));return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def rom(t,R,M,budget):
 if t==COPY:
  dst,src,n=R[:3];trace.append(('copy','stack'if M.stack(dst)else dst,'stack'if M.stack(src)else src,n,bytes(M.getbyte(src+i)for i in range(n)).hex()))
 return origrom(t,R,M,budget)
b.rom_helper=rom
def model(g,buf,root,args):
 g=bytearray(g);buf=bytearray(buf);events=[];ret=()
 if root==CLAMP:ret=(max(0,min(255,b.signed(args[0],32))),)
 if root==LED:
  waveform=bytes(252 if v&(128>>i)else 192 for v in g[1928:1958]for i in range(8))
  buf[:]=waveform+b'\0'
  events.extend((('wait',SEM,0),('enable',2,1),('copy',DMA,'stack',240,waveform.hex()),('baud',2,8000000),('send',2,DMA,241,0,buf.hex())))
 if root==CLEAR:
  for i,v in ((101,0),(47,1),(488,0),(444,0),(440,0),(436,1),(62,0),(61,0),(340,0)):g[i]=v
  g[329]&=~0x20;g[154:156]=bytes(2);g[158:160]=bytes(2);g[500:504]=bytes((4,0,0,0))
 if root in(CLEAR,LINK):events.append(('event',CHANNEL,0x400004,0,0))
 if root==PAIR and g[324]:
  events.append(('write',126,G+1324,52,g[1324:1376].hex()));g[324]=0
  key=bytes(g[772:788]);peer=bytes(g[626:632]);active=key+peer;events.extend((('copy','stack',G+772,16,key.hex()),('copy','stack',G+626,6,peer.hex()),('write',116,'stack',22,active.hex()),('write',120,'stack',4,bytes((83,g[92],g[42],g[41])).hex())))
  slot={15:3 if g[41]else 2,18:1,19:0}.get(g[92])
  if slot is not None:
   a=2444+22*slot;g[a:a+22]=active;events.extend((('copy',G+a,G+772,16,key.hex()),('copy',G+a+16,G+626,6,peer.hex()),('write',119,G+2444,88,g[2444:2532].hex())))
  elif g[92]==20 and not g[99]:g[44]=30
  events.append(('delay',1))
 return g,buf,ret,events
rng=random.Random(171);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root,ncase in ((LED,256),(CLAMP,128),(PAIR,192),(CLEAR,64),(LINK,16)):
 for k in range(ncase):
  g=bytearray(rng.randbytes(4000));buf=rng.randbytes(241)
  if root==LED and k<32:g[1928:1958]=bytes([k*8&255])*30
  g[324]=k%2;g[92]=[0,10,15,16,17,18,19,20,255][k//2%9];g[41]=(k//18)%2;g[99]=(k//36)%2
  args=(([-2147483648,-1,0,1,254,255,256,2147483647][k%8] if k<64 else rng.randrange(-2147483648,2147483648))&0xffffffff,)if root==CLAMP else ()
  ret_value=[0,1,0xffffffff,22][k%4]
  mem={**dict(enumerate(g,G)),**dict(enumerate(buf,DMA))}
  eg,eb,er,want=model(g,buf,root,args);case=dict(root=hex(root),k=k,mode=g[92],pending=g[324],args=args);cases.append(case)
  try:
   trace.clear();w,wt,wr,wf=b.run(root,False,True,args,5,k,len(er),mem);wa=trace.copy()
   trace.clear();q,qt,qr,qf=b.run(root,True,True,args,5,k,len(er),mem);qa=trace.copy()
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;continue
  actual=mem|w[1];ag=bytes(actual[G+j]for j in range(len(g)));ab=bytes(actual[DMA+j]for j in range(len(buf)))
  if ag!=eg or ab!=eb or w[0]!=er or wa!=want or q!=w or qa!=wa:mismatch.append(dict(case=case,stock_model_g=[(i,x,y)for i,(x,y)in enumerate(zip(ag,eg))if x!=y][:8],stock_model_buf=[(i,x,y)for i,(x,y)in enumerate(zip(ab,eb))if x!=y][:8],stock_calls=wa,want_calls=want,compiled_calls=qa,compiled_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1])if w[1].get(a)!=q[1].get(a)][:10]));continue
  results[hex(root)+' matched']+=1;paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C LED waveform and link record composition',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True,storage_and_peripherals_observed_only=True)
(A/'maintainable-led-link-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases) and not mismatch
