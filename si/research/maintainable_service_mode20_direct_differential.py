#!/usr/bin/env python3
"""Actual stock local-axis tick vs ordinary compiled C, synthetic RAM only."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect,ast
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;ROOT=0x1e084b8;ACTION=0x1e0735e;PACKET_GATE=0x1e0733a;PACKET=0x1e0f594;FT=0x6a00;FA=0x6a04;FB=0x6a08;DISPATCH=0x1e06f48;MAP=0x1e051fc;UPDATE=0x1e0535c;OUTPUT=0x1e0c8d2;HANDSHAKE=0x1e051c4;STARTUP=0x1e02e74;AXES=0x1e04ed8;SAMPLE=0x1e04e7e;MEAN=0x1e04e62;XINPUT=0x1e05088;SUBMIT=0x1e05068;SINK=0x1e00e6a;COPY=0x1127a8;RAW=0x1e02e58;GATE=0x1e03db8;DEBOUNCE=0x1e03dc6;COUNTER=0x6a09;PA=0x1e5004;EVENT=0x259e;CHANNEL=0x1e1499c;rng=random.Random(ROOT)
symbols={ROOT:'service_mode20_direct_native',ACTION:'profile_direct_report_native',PACKET_GATE:'profile_packet_gate_native',0x1e3e100:'service_feedback_native',0x1e3e200:'feedback_start',0x1e3e300:'feedback_clear',0x1e3e600:'service_normal_front_native',0x1e3e400:'service_mode20_report_native',0x1e0472c:'companion_battery',0x1e04798:'companion_gyro_x',0x1e047a8:'companion_gyro_y',0x1e3f000:'service_link_front_native',0x1e3e800:'service_normal_rumble_native',0x1e3ea00:'service_activity_native',0x1e3ec00:'activity',0x1e3ec80:'publish',0x1e3ed00:'pulse_side',OUTPUT:'rumble_output_noop_native',0x1e3f600:'service_prelude_native',0x1e3f800:'service_link_button_native',STARTUP:'startup_input_native',AXES:'local_axes_tick_native',SAMPLE:'axis_sample_native',MEAN:'axis_mean_native',0x1e04740:'companion_lx',0x1e04754:'companion_ly',0x1e0476c:'companion_rx',0x1e04780:'companion_ry',RAW:'main_buttons_native',GATE:'startup_gate_native',DEBOUNCE:'strap_debounce_native',0x1e04804:'companion_lt',0x1e04814:'companion_rt'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/service_mode20_direct_native.o'))),A/'maintainable/service_mode20_native.o',A/'maintainable/service_activity_native.o',A/'maintainable/service_link_native.o',A/'maintainable/refactor/rumble_output_noop.o',A/'maintainable/service_prelude_native.o',A/'maintainable/startup_input_native.o',A/'maintainable/local_axes_native.o',A/'maintainable/refactor/companion_input_refactor.o']
bind={'stock_feedback_timer':FT,'stock_feedback_a':FA,'stock_feedback_b':FB,'stock_profile_packet':PACKET,'xinput_report_native':XINPUT,'stock_mode19_handshake':HANDSHAKE,'stock_xinput_button_table':0x1e14466,'stock_xinput_dpad_table':0x1e164a0,'stock_memcpy':COPY,'stock_transport':SINK,'stock_game':G,'stock_config':CFG,'stock_strap_counter':COUNTER,'stock_gpio_a':PA,'stock_event_channel':CHANNEL,'stock_event_post':EVENT,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in objs:
 obj=Elf(str(objpath),objpath.read_bytes());raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
 for line in raw.splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=set()
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
 for a,name in symbols.items():
  if name not in by:continue
  def resolve(t):
   if t.name in bind:return bind[t.name],'named RAM/function ABI'
   if t.name in ('startup_input_native.map','service_activity_native.hat','service_mode19_report_native.map') and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and t.size==(12 if t.name=='service_mode19_report_native.map' else 16)
    addr={'startup_input_native.map':0xa00000,'service_activity_native.hat':0xa02000,'service_mode19_report_native.map':0xa04000}[t.name];b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'immutable compiler-generated map'
   raise AssertionError(t.name)
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,resolve)
  assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
  n=sum(n for p,n,t in b.a.inst[a]) if a in b.a.inst else 0;st=b.a.read(a,n) if n else b""
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
run_source=inspect.getsource(b.run)
assert run_source.count('[3000]')==1
exec(run_source.replace('[3000]','[30000]'),b.__dict__)
original=b.execute;origread=b.read;origrom=b.rom_helper;captured=[];reads=[];rom=[]
def fixture_read(M,addr,n):
 if addr==PA:
  if n!=4 or reads:raise b.Refusal('unexpected GPIO read')
  reads.append((addr,n,gpio_value));return gpio_value
 return origread(M,addr,n)
b.read=fixture_read;b.d.read=fixture_read
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (OUTPUT,UPDATE):captured.append((root,R[0],R[1]))
 if root==HANDSHAKE:
  captured.append((HANDSHAKE,R[0]));return
 if root==PACKET:
  if R[1]!=20 or not M.stack(R[0]):raise b.Refusal('profile packet ABI')
  captured.append((PACKET,bytes(M.getbyte(R[0]+i)for i in range(20))));return
 if root==SINK:
  captured.append((SINK,R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1]))));return
 if root==EVENT:
  captured.append((EVENT,*R[:4]));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
def rom_abi(t,R,M,budget):
 if t==COPY:
  if M.stack(R[0]):
   if (R[1],R[2]) not in ((G+650,8),(G+945,4),(G+966,2),(G+712,4),(G+716,2)):raise b.Refusal('unexpected stack copy')
   rom.append((t,'stack dest',R[1],R[2],bytes(M.getbyte(R[1]+i)for i in range(R[2]))))
  elif M.stack(R[1]):
   if (R[0],R[2])!=(G+708,16):raise b.Refusal('unexpected packet stack copy')
   rom.append((t,R[0],'stack src',16,bytes(M.getbyte(R[1]+i)for i in range(16))))
  else:rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.rom_helper=rom_abi
mapping=(15,14,13,12,2,1,8,3,0,9,4,5,6,7,10,11)
def extract(path,name):
 tree=ast.parse((A/path).read_text());node=next(x for x in tree.body if isinstance(x,ast.FunctionDef)and x.name==name)
 exec(compile(ast.Module(body=[node],type_ignores=[]),path,'exec'),globals());return globals()[name]
axes_model=extract('maintainable_local_axes_differential.py','model')
button=b.a.read(0x1e14466,12);dpad=struct.unpack('<8I',b.a.read(0x1e164a0,32))
xinput_model=extract('maintainable_xinput_differential.py','model')
# Reuse independent mailbox model, replacing its local rumble-output
# address name so it cannot collide with the XInput transport boundary.
tree=ast.parse((A/'maintainable_usb_mailbox_differential.py').read_text())
for node in tree.body:
 if isinstance(node,ast.FunctionDef)and node.name in ('mapmodel','rumblemodel','dispatchmodel'):
  for name in ast.walk(node):
   if isinstance(name,ast.Name) and name.id=='SINK':name.id='OUTPUT'
  exec(compile(ast.Module(body=[node],type_ignores=[]),'mailbox-model','exec'),globals())
results=collections.Counter();paths=set();mismatch=[];cases=[]
for i,(feedback_enabled,channel,trigger,scenario,packet_gate) in enumerate(itertools.product((0,1,255),range(4),range(3),range(4),(0,1))):
 mode=20;ready=0;enable=1;skip=0;flag=128 if scenario%2 else 0;nibble=channel
 press=(0,1,9,400)[scenario];pressed=scenario%2;connected=nibble%3
 tick=(0,31,32)[i%3];gate=i%2;count=0;high=i%2
 g=bytearray(rng.randbytes(3852));cfg=bytearray(rng.randbytes(120));g[92]=mode;g[96]=0;g[224]=gate;g[14]=tick;g[15]=i%2;g[16]=i%4;g[11]=i%16
 struct.pack_into('<I',g,328,flag);struct.pack_into('<H',g,136,press);g[440]=connected
 raw=struct.unpack_from('<I',g,949)[0];raw=(raw&~((1<<27)|15))|(pressed<<27)|nibble;struct.pack_into('<I',g,949,raw)
 g[444]=(scenario>>1)&1;g[24]=scenario%2;g[312]=scenario
 g[28],g[29]=(0,0) if scenario==0 else (1,2) if scenario==1 else (3,1) if scenario==2 else (0,0)
 g[30],g[31]=(0,1) if scenario==0 else (1,2) if scenario==1 else (2,1) if scenario==2 else (0,0)
 g[32],g[33]=(0,0) if scenario in (0,3) else (64,255)
 g[39],g[40]=(0,2) if scenario==0 else (3,4) if scenario==3 else (1,0)
 g[99]=enable;g[57]=skip;g[131]=1;g[724]=feedback_enabled;g[91]=packet_gate;g[5]=(0,4,5,255)[scenario]
 g[3058]=(0,1,1,2)[scenario];g[3059]=channel%2
 for j in range(3):g[725+5*j:730+5*j]=bytes((j if scenario!=3 else 255,trigger,10+j,3+j,channel))
 raw=struct.unpack_from('<I',g,949)[0];raw=(raw&~7)|(7 if scenario in (0,1) else 0);struct.pack_into('<I',g,949,raw)
 prev=7 if scenario in (1,2) else 0;struct.pack_into('<I',g,252,prev)
 feedback=(scenario,31,42);g[0]=ready;g[34]=(0,0x60,0x90,0xe0)[scenario]
 for off in (1436,2732,2796):
  g[off:off+2]=bytes((0,8)if scenario!=0 else (0,7));g[off+3:off+5]=bytes((0,255)if scenario==1 else (127,1))

 # Cover matching activity shadows as well as changes, including the
 # two alternating axis-change latch states.
 if scenario==0:
  struct.pack_into('<I',g,296,sum(((raw>>j)&1)<<v for j,v in enumerate(mapping))|((raw>>24)&1)<<17|((raw>>27)&1)<<16);g[25:27]=g[966:968]
 if scenario in (0,1):
  steady=tick+(9 if mode==10 and flag&128 else 0)>=32
  g[300:304]=bytes((g[945],255-g[946],g[947],255-g[948])) if steady else bytes([128]*4)

 for a in range(4):
  struct.pack_into('<H',g,658+2*a,4096);struct.pack_into('<H',g,666+2*a,2912);struct.pack_into('<H',g,674+2*a,5280)
  struct.pack_into('<4h',g,1152+a*8,*(rng.randrange(-32768,32768)for _ in range(4)))
 gpio_value=(rng.getrandbits(32)&~(1<<15))|(high<<15)
 expected=bytearray(g);ec=bytearray(cfg);want=[];want_rom=[];loops=9 if mode==10 and flag&128 else 0
 for k in range(loops):
  want_rom.append((COPY,'snapshot',G+650,8,bytes(expected[650:658])))
  expected=axes_model(expected)
  bits=struct.unpack_from('<I',expected,288)[0];d=expected[11];d=d if d<128 else d-256
  expected,p,changed,send=xinput_model(expected,bits,d,struct.unpack_from('<4H',expected,650),expected[12:14])
  want_rom.append((COPY,G+1628,G+1692,20))
  if changed:want_rom.append((COPY,G+1500,G+1628,20))
  if send:want.append((SINK,G+1628,20,p))
 raw=struct.unpack_from('<I',expected,949)[0]
 mapped=sum(((raw>>j)&1)<<v for j,v in enumerate(mapping))|((raw>>24)&1)<<17|((raw>>27)&1)<<16
 struct.pack_into('<I',expected,288,mapped);expected[12:14]=g[966:968]
 pulse=not high and count>16;new_count=0 if high or pulse else count+1
 if pulse:
  struct.pack_into('<I',ec,96,1);struct.pack_into('<H',expected,152,80);struct.pack_into('<I',expected,500,7);want.append((EVENT,CHANNEL,0x40000a,0,0))
 # Independent link button transition after Main input and before local axes.
 flags=struct.unpack_from('<I',expected,328)[0];ticks=struct.unpack_from('<H',expected,136)[0]
 if not pressed:
  if flags&0x800000 and 2<=ticks<=399 and connected&1 and mode==19:want.append((HANDSHAKE,0))
  flags|=0x800000;ticks=0
 else:
  ticks=(ticks+1)&65535
  if flags&0x8000 and flags&128 and not flags&0x10000:
   flags|=0x10000;struct.pack_into('<I',expected,500,3);want.append((EVENT,CHANNEL,0x400007,0,0))
  if connected and mode==19 and ticks in (2,10):want.append((HANDSHAKE,int(ticks==2)))
  ticks=min(ticks,10000)
 struct.pack_into('<I',expected,328,flags);struct.pack_into('<H',expected,136,ticks)
 expected=axes_model(expected)
 # Normal path: mapped Main bits never contain bit19; preserve real local
 # amplitude tick and the exact history/activity state independently.
 assert not expected[290]&8
 if not expected[444] and not struct.unpack_from('<I',expected,328)[0]&128:
  expected[58:60]=bytes(2)
 else:
  expected[316]=expected[320]=0
  if not expected[30] and expected[312]&1:expected[312]=0
  for side in range(2):
   hold,raw,aux,out,active,limit=28+side,32+side,39+side,58+side,304+4*side,35+2*side
   if expected[hold]:
    expected[aux]=0;expected[hold]-=1
    if expected[hold]:continue
   elif not expected[raw]:
    if expected[aux]<=2:expected[aux]+=1
    else:
     expected[out]=0;want.append((OUTPUT,expected[58],expected[59]));expected[active]=0
    continue
   else:expected[aux]=0
   expected[out]=(expected[limit]+int(expected[raw]*(expected[limit+1]-expected[limit])/255))&255
   want.append((OUTPUT,expected[58],expected[59]))
  for side in range(2):
   if expected[30+side]:
    expected[30+side]-=1
    if not expected[30+side]:
     expected[58+side]=expected[32+side]=expected[39+side]=0;want.append((OUTPUT,expected[58],expected[59]))
 def mark():
  struct.pack_into('<H',expected,138,0);struct.pack_into('<I',expected,328,struct.unpack_from('<I',expected,328)[0]|8)
 if expected[288:292]!=expected[296:300]:expected[296:300]=expected[288:292];mark()
 if expected[17:21]!=expected[300:304]:
  if expected[24]:expected[24]=0;expected[300:304]=expected[17:21];mark()
  else:expected[24]=1
 for side in range(2):
  if expected[12+side]!=expected[25+side]:expected[25+side]=expected[12+side];mark()
 hat_index=((mapped>>15)&1)|((mapped>>13)&2)|((mapped>>11)&4)|((mapped>>9)&8)
 expected[11]=(15,0,2,1,4,15,3,15,6,7,15,15,5,15,15,15)[hat_index]
 # Exact raw Main 16-byte report, including signed inverted Y gyro.
 if enable:
  p=bytearray(16)
  p[:4]=expected[949:953];p[4:8]=expected[945:949];p[8:10]=expected[966:968]
  gx=struct.unpack_from('<H',expected,954)[0];gy=struct.unpack_from('<H',expected,956)[0]
  struct.pack_into('<HHH',p,10,gx,(-gy)&65535,expected[944]&15)
  want_rom.extend(((COPY,'stack dest',G+945,4,bytes(p[4:8])),(COPY,'stack dest',G+966,2,bytes(p[8:10])),(COPY,G+708,'stack src',16,bytes(p))))
  expected[708:724]=p
  if enable==1 and skip:expected[57]=0
 # Direct action profile branch; feedback table is shared three-entry
 # timer/channel state. No offline mapping engine is invoked.
 ft,fa,fb=feedback
 if feedback_enabled not in (0,255):
  bits=struct.unpack_from('<I',expected,708)[0];previous=struct.unpack_from('<I',expected,252)[0]
  for j in range(3):
   index,kind,effect,duration,side=expected[725+5*j:730+5*j]
   if index==255:continue
   pressed=bool(bits&(1<<index));old=bool(previous&(1<<index))
   start=kind==0 and pressed and not old or kind==1 and pressed
   if start:ft=duration;fa=0 if side==2 else effect;fb=0 if side==1 else effect
   elif kind==0:
    if ft:ft-=1
    else:ft=fa=fb=0
   elif kind==1 and old:ft=fa=fb=0
  ec[105]=fa;ec[106]=fb;struct.pack_into('<I',expected,252,bits)
 p=bytearray(20);raw=expected[708:724];bits=struct.unpack_from('<I',raw)[0]
 p[:4]=raw[4:8];p[4:6]=raw[:2];p[6:8]=raw[8:10];p[8]=(bits>>24)&127;p[9]=(bits>>16)&255
 gx,gy=struct.unpack_from('<HH',raw,10);p[11]=gx&255;p[12]=((gx>>8)&15)|((gy<<4)&255);p[13]=(gy>>4)&255
 if expected[3058]==1:
  cx,cy=struct.unpack_from('<HH',expected,3060);p[14]=cx&255;p[15]=((cx>>8)&15)|((cy<<4)&255);p[16]=(cy>>4)&255;p[17]=3 if expected[3059]==1 else 1
 p[18]=254
 want_rom.extend(((COPY,'stack dest',G+712,4,bytes(raw[4:8])),(COPY,'stack dest',G+716,2,bytes(raw[8:10]))))
 if expected[91] and expected[5]<=4:
  expected[5]+=1;struct.pack_into('<H',expected,132,0);want.append((PACKET,bytes(p)))
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),COUNTER:count,FT:feedback[0],FA:feedback[1],FB:feedback[2]};case=dict(i=i,feedback_enabled=feedback_enabled,channel=channel,trigger=trigger,packet_gate=packet_gate,enable=enable,skip=skip,mode=mode,flag=flag,tick=tick,gate=gate,count=count,high=high,loops=loops,press=press,pressed=pressed,connected=connected,ready=ready,scenario=scenario);cases.append(case)
 try:
  reads.clear();captured.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(),5,i,0,mem);wa=tuple(captured);we=tuple(reads);wx=tuple(rom)
  reads.clear();captured.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(),5,i,0,mem);qa=tuple(captured);qe=tuple(reads);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 actual=dict(mem);actual.update(w[1])
 if any(bytes(actual[a+j]for j in range(len(exp)))!=bytes(exp)for a,exp in ((G,expected),(CFG,ec))) or actual[COUNTER]!=new_count or tuple(actual[a]for a in (FT,FA,FB))!=(ft,fa,fb) or wa!=tuple(want) or we!=((PA,4,gpio_value),) or wx!=tuple(want_rom):
  mismatch.append(dict(case=case,kind='stock/model',stock_calls=repr(wa),want_calls=repr(want),stock_rom=repr(wx),want_rom=repr(want_rom),ram_diff=[(j,actual[G+j],expected[j])for j in range(len(g))if actual[G+j]!=expected[j]]));continue
 # Both complete this mode10 return path; full returned ABI and visible memory compared.
 if q!=w or qa!=wa or qe!=we or qx!=wx:
  mismatch.append(dict(case=case,kind='compiled observable or ABI',stock_calls=repr(wa),compiled_calls=repr(qa),stock_rom=repr(wx),compiled_rom=repr(qx)));continue
 results['matched']+=1;results['profile packet emitted' if any(c[0]==PACKET for c in wa) else 'packet gate disabled']+=1
 if feedback_enabled==1:results['feedback table active']+=1
 results['mailbox rumble update calls']+=sum(c[0]==UPDATE for c in wa);results['rumble RTS calls']+=sum(c[0]==OUTPUT for c in wa);results['transport boundary count']+=sum(c[0]==SINK for c in wa);results['handshake boundary count']+=sum(c[0]==HANDSHAKE for c in wa);results['link event boundary count']+=sum(c[0]==EVENT and c[2]==0x400007 for c in wa)
 if pulse:results['event pulse']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C mode20 direct active profile path',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_full_return=True,not_whole_task=True,not_actual_io=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-service-mode20-direct-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
