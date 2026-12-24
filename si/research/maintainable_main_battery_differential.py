"""Scoped user_main periodic tail, original live-frame entry/stop and actual
compiled C. A second original instruction interpreter independently checks
individual block outputs; external radio/GPIO are synthetic only."""
import pathlib,sys,os,json,random,collections,re,subprocess,inspect,struct
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
sys.path.insert(0,str(D/'recovered/si-readable/tests'));import differential_service as legacy
G=0x7310;ROOT=0x1e0a76e;START=0x1e0a938;STOP=0x1e0ac2a;GPIO=0x1e5004
PROBE=0x1e04a1a;RESTART=0x1e04a2e;DISCONNECT=0x1e01d38;CONNECT=0x1e21c3e
symbols={ROOT:'main_event_native',0x1e44900:'main_battery_tick_native',0x1e44b00:'post_tick',0x1e0497a:'adc_lookup_native',0x1e44c00:'main_periodic_tail_native',0x1e44000:'main_indicator_native',0x1e44200:'main_reconnect_native',0x1e44400:'main_charge_native',0x1e44600:'main_slow_native',0x1e44800:'indicator_toggle',0x1e0499e:'companion_imu_push',0x1e04798:'companion_gyro_x',0x1e047a8:'companion_gyro_y',0x1e047be:'companion_gyro_z',0x1e047ce:'companion_accel_x',0x1e047de:'companion_accel_y',0x1e047f4:'companion_accel_z'}
ADC=0x1e0497a;BAT=0x1e44900;DELAY=0x1908;EVENT=0x259e;CHANNEL=0x1e148aa;GAMEPAD=0x1e084b8;ANIMATION=0x1e0a59c;TRIM=0x69de
bind={'stock_game':G,'stock_charge_gpio':GPIO,'stock_indicator_probe':PROBE,'stock_discovery_restart':RESTART,'stock_disconnect':DISCONNECT,'stock_connect_peer':CONNECT,'stock_battery_trim':TRIM,'stock_user_task_channel':CHANNEL,'stock_delay':DELAY,'stock_event_post':EVENT,'stock_gamepad_service':GAMEPAD,'stock_animation_render':ANIMATION,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for path in (A/'maintainable/main_battery_native.o',A/'maintainable/main_periodic_native.o',A/'maintainable/refactor/companion_input_refactor.o'):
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
  blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'));allowed,tables=by[name];assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
  n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),compiled_sha256=digest(blob),relocations=rr))
assert ROOT in programs
base=b.bodies;stock=base(ROOT,False)
stock_interior=b.Program(stock.blob,stock.base,0x1e0a79a-stock.base,stock.allowed,stock.tables)
stock_battery=b.Program(stock.blob,stock.base,0x1e0a7f0-stock.base,stock.allowed,stock.tables)
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 if root==ROOT and not compiled:return stock_interior
 if root==BAT and not compiled:return stock_battery
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute);needle='    while budget[0]>0:\n';assert source.count(needle)==1
source=source.replace(needle,needle+'        if not compiled and ((root==0x1e0a76e and program.base+pc==0x1e0a794) or (root==0x1e44900 and program.base+pc==0x1e0a934)):\n            stops.append(program.base+pc);return\n')
b.stops=[];exec(source,b.__dict__)
orig=b.execute;origread=b.read;trace=[];gpio_reads=[];math_trace=[]
def fixture_read(M,a,n):
 if isinstance(M,dict):return sum(M.get(a+i,legacy.raw[a+i-legacy.BASE] if legacy.BASE<=a+i<legacy.BASE+len(legacy.raw) else 0)<<(8*i) for i in range(n))
 if a==GPIO:
  assert n==4;gpio_reads.append((a,n,gpio<<8));return gpio<<8
 return origread(M,a,n)
b.read=fixture_read;b.d.read=fixture_read
from struct import pack,unpack
def pair(a,b):return unpack('<d',pack('<II',a,b))[0]
def dbl(x):return unpack('<II',pack('<d',x))
def observer(root,compiled,closure,R,M,budget,tr,footprint,depth=0):
 if root==PROBE:trace.append(('indicator',));return
 if root==DISCONNECT:trace.append(('disconnect',));return
 if root==RESTART:
  trace.append(('restart',));M.update(b.d.write(G+328,4,b.read(M,G+328,4)&~(1<<20)));return
 if root==CONNECT:
  assert M.stack(R[0]) and R[1]==1000
  trace.append(('peer',bytes(M.getbyte(R[0]+j)for j in range(6)).hex(),R[1]));return
 if root in(GAMEPAD,ANIMATION):trace.append(('gamepad'if root==GAMEPAD else 'animation',));return
 if root==DELAY:trace.append(('delay',R[0]));return
 if root==EVENT:trace.append(('post',*R[:4]));return
 if root==ADC:trace.append(('adc-table',R[0]))
 # Standard finite double helper ABI, independently established in SDK
 # fingerprint. Observe original calls and model IEEE arithmetic only;
 # no claim of executing these library bodies in this particular oracle.
 if root in (0x1e14046,0x1e140b0,0x1e14374,0x1e13c96,0x1e13fbe):
  assert not compiled
  math_trace.append(root)
  if root==0x1e14046:R[0],R[1]=dbl(float(R[0]))
  elif root==0x1e140b0:R[0],R[1]=dbl(pair(*R[:2])*pair(*R[2:4]))
  elif root==0x1e14374:R[0],R[1]=dbl(pair(*R[:2])-pair(*R[2:4]))
  elif root==0x1e13c96:R[0],R[1]=dbl(pair(*R[:2])+pair(*R[2:4]))
  else:R[0]=int(pair(*R[:2]))
  return
 return orig(root,compiled,closure,R,M,budget,tr,footprint,depth)
b.execute=observer
def lookup(g,ch):
 return next((struct.unpack_from('<H',g,1824+8*j)[0]for j in range(8)if struct.unpack_from('<I',g,1820+8*j)[0]==ch),0)
def battery_model(g,trim):
 g=bytearray(g);g[124]=(g[124]+2)&255;ref=lookup(g,15);bat=lookup(g,0x50000f)
 vref=int(1168.0+(-1 if trim&512 else 1)*((trim>>4)&31)*3.2)
 assert ref>0
 total=(struct.unpack_from('<I',g,292)[0]+(vref*bat//ref)*4)&0xffffffff
 g[21]=(g[21]+1)&255
 if g[21]>63:
  mv=(total>>6)&65535;level=g[22]
  if level==0:
   if mv<=3449:g[23]=(g[23]+1)&255
   else:g[22]=int(mv>3600);g[23]=0
  elif level==1:g[22]=0 if mv<3500 else 2 if mv>3700 else 1
  elif level==2:g[22]=1 if mv<3600 else 3 if mv>3900 else 2;g[23]=0
  elif level==3:g[22]=2 if mv<3800 else 4 if mv>4100 else 3;g[23]=0
  elif level==4:g[22]=4 if (mv&0xffe0)>=4000 else 3;g[23]=0
  else:g[22]=4
  total=0;g[21]=0
 g[125]=min(g[22],4)<<5;struct.pack_into('<I',g,292,total);return g
def imu_model(g):
 g=bytearray(g);a,b,c,d,e,f=struct.unpack_from('<6H',g,954);values=(d,-e,f,a,-b,c)
 for j,off in enumerate((140,146,142,144,148)):struct.pack_into('<H',g,off,values[j]&65535)
 for j,val in enumerate(values):
  off=578+6*j;g[off:off+4]=g[off+2:off+6];struct.pack_into('<H',g,off+4,val&65535)
 return g
def old_housekeeping(g,gpio):
 prefix=bytes(g[:700]);events=[]
 for block in range(4):
  prefix,tr=legacy.run(block,prefix,gpio);i=0
  while i<len(tr):
   code=tr[i]
   if code==4:events.append(('peer',bytes(tr[i+1:i+7]).hex(),tr[i+7]|tr[i+8]<<8));i+=9
   else:events.append(({1:'indicator',2:'disconnect',3:'restart'}[code],));i+=1
 return bytearray(prefix)+g[700:],events
def event_model(g,trim,result,event,gpio):
 g=bytearray(g);trace=[]
 if result!=13:return g,trace
 if event==0x400001:g[352]=0;trace.append(('delay',1))
 elif event==0x400003:
  trace.append(('delay',1))
  if g[352]:return g,trace+[('post',CHANNEL,0x400007,0,0)]
  if g[96]:
   trace.append(('delay',2));n=(struct.unpack_from('<I',g,356)[0]+1)&0xffffffff
   if n>=101:n=0;g[96]=0
   struct.pack_into('<I',g,356,n)
  else:
   trace.extend((('adc-table',15),('adc-table',0x50000f)));g=battery_model(g,trim);g=imu_model(g)
   g,extra=old_housekeeping(g,gpio);trace.extend(extra);trace.extend((('gamepad',),('animation',)))
 else:return g,trace
 return g,trace+[('post',CHANNEL,0x400003,0,0)]
rng=random.Random(173);results=collections.Counter();paths=set();mismatch=[];cases=[]
for kind,ncase in (('lookup',192),('battery',768),('event',384)):
 for k in range(ncase):
  baseg,gpio=legacy.sample(rng,0);g=bytearray(baseg)+bytearray(rng.randbytes(4000-len(baseg)))
  trim=((k//2%32)<<4)|(512 if k&1 else 0)|rng.randrange(16)
  # Duplicate lookup keys (first match wins), missing test only in lookup
  # cases; battery/event always have a nonzero reference.
  for j in range(8):struct.pack_into('<IH',g,1820+8*j,0xffffffff,rng.randrange(65536))
  ri=k%8;bi=(ri+3)%8
  ref=(1,1024,2048,4095)[k//64%4];bat=(0,512,1024,4095)[k//16%4]
  struct.pack_into('<IH',g,1820+8*ri,15,ref);struct.pack_into('<IH',g,1820+8*bi,0x50000f,bat)
  if k%3==0:
   j=min((ri+1)%8,(ri+2)%8)
   if j!=bi and j>ri:struct.pack_into('<IH',g,1820+8*j,15,65535)
  ch=(15,0x50000f,42)[k%3]
  g[21]=(0,62,63,64,255)[k//3%5];g[22]=(0,1,2,3,4,5,255)[k//5%7]
  # Exercise exact average voltage edges while count triggers rollover.
  if k>=128:
   target=(3449,3450,3500,3600,3601,3700,3701,3800,3900,3901,3999,4000,4001,4100,4101,65535)[k//7%16]
   vref=int(1168.0+(-1 if trim&512 else 1)*((trim>>4)&31)*3.2)
   struct.pack_into('<I',g,292,((target<<6)+k%64-(vref*bat//ref)*4)&0xffffffff)
  else:struct.pack_into('<I',g,292,rng.getrandbits(32))
  if kind=='event':
   result=(13,13,13,13,12,0)[k%6];event=(0x400003,0x400001,0x400007,0x400003)[k//6%4];g[352]=(0,0,1,0)[k//24%4];g[96]=(0,1,0,1)[k//96%4];struct.pack_into('<I',g,356,(0,99,100,101,0xffffffff)[k//2%5])
  else:result=event=0
  mem=dict(enumerate(g,G));mem.update(b.d.write(TRIM,2,trim));case=dict(kind=kind,i=k,trim=trim,result=result,event=event,ref=ref,bat=bat,count=g[21],level=g[22]);cases.append(case)
  if kind=='lookup':eg=g;want=[('adc-table',ch)];args=(ch,);ret=1;root=ADC
  elif kind=='battery':eg=battery_model(g,trim);want=[('adc-table',15),('adc-table',0x50000f)];args=();ret=0;root=BAT
  else:eg,want=event_model(g,trim,result,event,gpio);args=(result,event);ret=0;root=ROOT
  try:
   trace.clear();gpio_reads.clear();math_trace.clear();b.stops.clear()
   if kind=='lookup':
    w,wt,wr,wf=b.run(root,False,True,args,5,k,ret,mem);ww=w[1]
    assert w[0]==(lookup(g,ch),)
   else:
    M=b.Mem(5,k,mem);sp=b.d.SP-44;M.stack_alloc(sp,b.d.SP);M.update(b.d.write(sp,4,sp+36));M.update(b.d.write(sp+4,4,event))
    R=b.Registers([0]*16+[sp]);R[13]=G;R[0]=result;R[4]=0x400003;R[5]=CHANNEL;R[8]=352;R[9]=0;R[11]=0x400001;R[12]=0x400007
    wf=set();b.execute(root,False,True,R,M,[20000],[],wf);assert b.stops==([0x1e0a934]if kind=='battery'else [0x1e0a794]);ww=M.diff()
   wa=trace.copy();wr=tuple(gpio_reads);ma=math_trace.copy()
   trace.clear();gpio_reads.clear();math_trace.clear();q,qt,qr,qf=b.run(root,True,True,args,5,k,ret,mem);qa=trace.copy();qe=tuple(gpio_reads)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[kind+' refusal:'+str(ex)]+=1;continue
  actual=mem|ww;wg=bytes(actual[G+j]for j in range(len(g)))
  if wg!=eg or wa!=want or q[1]!=ww or qa!=wa or qe!=wr or (kind=='lookup' and q[0]!=(lookup(g,ch),)):
   mismatch.append(dict(case=case,stock_model_g=[(j,x,y)for j,(x,y)in enumerate(zip(wg,eg))if x!=y][:10],stock_calls=wa,want_calls=want,compiled_calls=qa,compiled_diff=[(hex(a),ww.get(a),q[1].get(a))for a in set(ww)|set(q[1])if ww.get(a)!=q[1].get(a)][:10]));continue
  results[kind+' matched']+=1;results['modeled float helper calls']+=len(ma);results['ADC lookup entries']+=sum(t[0]=='adc-table'for t in wa);results['normal tick']+=sum(t[0]=='gamepad'for t in wa);results['post entry']+=sum(t[0]=='post'for t in wa);paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C battery math and bounded queue event',tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_stop='before next queue read or after battery arithmetic',not_whole_task=True,not_actual_io=True,floating_helpers_modeled_not_executed=True,gamepad_and_animation_entry_observation_only=True)
(A/'maintainable-main-battery-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2]);assert sum(v for k,v in results.items()if k.endswith(' matched'))==len(cases)and not mismatch
