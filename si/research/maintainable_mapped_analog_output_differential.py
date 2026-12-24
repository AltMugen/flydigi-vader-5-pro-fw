#!/usr/bin/env python3
"""Actual stock local-axis tick vs ordinary compiled C, synthetic RAM only."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect,ast,math
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;ROOT=0x1e084b8;SAT=0x1e07fc8;LIMIT=0x1e07cac;LANEREPORT=0x1e08232;LANEGUARD=0x1e08486;LANEPACKET=0x1e0f62e;INHIBIT=0x2930;TICK=0x1e40000;BANK=0x1e07b74;SOURCE=0x1e07bba;CURVE=0x1e07c70;ANALLOC=0x1e07a68;DIRECTION=0x1e07b46;MAPACTION=0x1e07608;SHORT=0x1e07412;LANERESET=0x1e074a4;LANESTEP=0x1e074c8;LANEALLOC=0x1e07558;CB=0x1e03dbc;NORMALIZE=0x1e079cc;MAG=0x1e07964;CLAMP=0x1e079b8;ACTION=0x1e0735e;PACKET_GATE=0x1e0733a;PACKET=0x1e0f594;FT=0x6a00;FA=0x6a04;FB=0x6a08;DISPATCH=0x1e06f48;MAP=0x1e051fc;UPDATE=0x1e0535c;OUTPUT=0x1e0c8d2;HANDSHAKE=0x1e051c4;STARTUP=0x1e02e74;AXES=0x1e04ed8;SAMPLE=0x1e04e7e;MEAN=0x1e04e62;XINPUT=0x1e05088;SUBMIT=0x1e05068;SINK=0x1e00e6a;COPY=0x1127a8;RAW=0x1e02e58;GATE=0x1e03db8;DEBOUNCE=0x1e03dc6;COUNTER=0x6a09;PA=0x1e5004;EVENT=0x259e;CHANNEL=0x1e1499c;rng=random.Random(ROOT)
symbols={0x1e07cf6:'profile_follow_native',0x1e07eac:'profile_ease_native',0x1e08012:'profile_trigger_native',0x1e44000:'advance',0x1e44100:'axis_value',ROOT:'service_mapped_full_scoped_native',0x1e41000:'service_mapped_motion_front_native',TICK:'profile_lane_tick_native',0x1e42000:'profile_output_native',SAT:'profile_saturate_native',LIMIT:'profile_limit_native',LANEGUARD:'profile_lane_guard_native',LANEREPORT:'lane_report_native',0x1e43000:'axis_saturate',0x1e43100:'update_record_byte',0x1e43200:'center_motion',0x1e43400:'increment',0x1e43500:'macro_axis',0x1e43800:'query',0x1e3cc00:'service_mapped_axis_front_native',0x1e3c000:'profile_motion_native',0x1e3c600:'motion_activity',0x1e3c680:'allowed',0x1e3c800:'curve_axis',0x1e3ca00:'type11_pair',BANK:'profile_bank_native',SOURCE:'profile_source_native',CURVE:'profile_curve_native',0x1e3d800:'service_mapped_buttons_front_native',0x1e3d000:'profile_axis_gates_native',0x1e3d200:'gate10',0x1e3d500:'gate14',ANALLOC:'profile_analog_allocate_native',DIRECTION:'profile_direction_native',0x1e3e000:'profile_buttons_native',MAPACTION:'profile_action_native',SHORT:'profile_short_allocate_native',0x1e3da00:'free_lane',0x1e3db00:'replaceable',LANERESET:'profile_lane_reset_native',LANESTEP:'profile_lane_step_native',LANEALLOC:'profile_lane_allocate_native',NORMALIZE:'analog_normalize_native',MAG:'analog_magnitude_native',CLAMP:'analog_clamp_native',ACTION:'profile_direct_report_native',PACKET_GATE:'profile_packet_gate_native',0x1e3e100:'service_feedback_native',0x1e3e200:'feedback_start',0x1e3e300:'feedback_clear',0x1e3e600:'service_normal_front_native',0x1e3e400:'service_mode20_report_native',0x1e0472c:'companion_battery',0x1e04798:'companion_gyro_x',0x1e047a8:'companion_gyro_y',0x1e3f000:'service_link_front_native',0x1e3e800:'service_normal_rumble_native',0x1e3ea00:'service_activity_native',0x1e3ec00:'activity',0x1e3ec80:'publish',0x1e3ed00:'pulse_side',OUTPUT:'rumble_output_noop_native',0x1e3f600:'service_prelude_native',0x1e3f800:'service_link_button_native',STARTUP:'startup_input_native',AXES:'local_axes_tick_native',SAMPLE:'axis_sample_native',MEAN:'axis_mean_native',0x1e04740:'companion_lx',0x1e04754:'companion_ly',0x1e0476c:'companion_rx',0x1e04780:'companion_ry',RAW:'main_buttons_native',GATE:'startup_gate_native',DEBOUNCE:'strap_debounce_native',0x1e04804:'companion_lt',0x1e04814:'companion_rt'}
objs=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/profile_lane_tick_analog_native.o'))),A/'maintainable/profile_analog_native.o',A/'maintainable/profile_motion_native.o',A/'maintainable/lane_report_native.o',A/'maintainable/profile_axis_gates_native.o',A/'maintainable/profile_buttons_native.o',A/'maintainable/profile_action_native.o',A/'maintainable/profile_lane_native.o',A/'maintainable/input_native.o',A/'maintainable/service_mode20_direct_native.o',A/'maintainable/service_mode20_native.o',A/'maintainable/service_activity_native.o',A/'maintainable/service_link_native.o',A/'maintainable/refactor/rumble_output_noop.o',A/'maintainable/service_prelude_native.o',A/'maintainable/startup_input_native.o',A/'maintainable/local_axes_native.o',A/'maintainable/refactor/companion_input_refactor.o']
bind={'stock_profile_inhibit':INHIBIT,'stock_lane_packet':LANEPACKET,'stock_feedback_timer':FT,'stock_feedback_a':FA,'stock_feedback_b':FB,'stock_profile_packet':PACKET,'xinput_report_native':XINPUT,'stock_mode19_handshake':HANDSHAKE,'stock_xinput_button_table':0x1e14466,'stock_xinput_dpad_table':0x1e164a0,'stock_memcpy':COPY,'stock_transport':SINK,'stock_game':G,'stock_config':CFG,'stock_strap_counter':COUNTER,'stock_gpio_a':PA,'stock_event_channel':CHANNEL,'stock_event_post':EVENT,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in objs:
 obj=Elf(str(objpath),objpath.read_bytes());raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None;table=None
 for line in raw.splitlines():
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
  def resolve(t):
   if t.name in bind:return bind[t.name],'named RAM/function ABI'
   if t.name=='tick_lane.factor' and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and t.size==4
    addr=0xa04000;b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'immutable ramp table'
   if t.name=='service_activity_native.hat' and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and t.size==16
    addr=0xa02000;b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'immutable hat table'
   if t.name.startswith('.Lswitch.table') and t.binding=='LOCAL' and t.kind==1 and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and 0<t.size<=4096
    addr=0xa00000;b.local_constants.update(dict(enumerate(obj.body(t),addr)));return addr,'compiler immutable table'
   raise AssertionError(t.name)
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,resolve)
  allowed,tables=by[name];assert 0 in allowed;assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
  n=sum(n for p,n,t in b.a.inst[a]) if a in b.a.inst else 0;st=b.a.read(a,n) if n else b''
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==st),compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
source=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if t!=0x1e03dbc or not M.stack(R[0]) or not ((root in (0x1e07558,0x1e07412,0x1e07a68) and R[1]==2) or (root in (0x1e084b8,0x1e40000) and R[1]==1)):
                    raise Refusal('unproved profile adjustment callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1;source=source.replace(old,new)
exec(source,b.__dict__)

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
 if root in (MAPACTION,ANALLOC,SOURCE):captured.append((root,R[0]))
 if root==CURVE:
  if not M.stack(R[0]) or not M.stack(R[1]):raise b.Refusal('curve local ABI')
  captured.append((CURVE,b.signed(b.read(M,R[0],2),16),b.signed(b.read(M,R[1],2),16),b.signed(R[2],32)))
 if root==CB:
  if not M.stack(R[0]) or R[1] not in (1,2):raise b.Refusal('adjustment ABI')
  captured.append((CB,R[1],bytes(M.getbyte(G+3636+j)for j in range(216))))
  if R[1]==1:M.update({R[0]:sample_value})
  else:M.update({R[0]:ax&255,R[0]+1:ay&255})
  R[0]=1;return
 if root==LANEPACKET:
  if R[1]!=16 or not M.stack(R[0]):raise b.Refusal('lane packet ABI')
  captured.append((LANEPACKET,bytes(M.getbyte(R[0]+i)for i in range(16))));return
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
tree=ast.parse((A/'maintainable_profile_action_differential.py').read_text())
for node in tree.body:
 if isinstance(node,ast.FunctionDef)and node.name in ('signed','model'):
  exec(compile(ast.Module(body=[node],type_ignores=[]),'action-model','exec'),globals())
action_model=model
tree=ast.parse((A/'maintainable_input_differential.py').read_text())
for node in tree.body:
 if isinstance(node,ast.FunctionDef)and node.name in ('clamp','model'):
  exec(compile(ast.Module(body=[node],type_ignores=[]),'normalize-model','exec'),globals())
normalize_model=model
tree=ast.parse((A/'maintainable_lane_report_differential.py').read_text())
for node in tree.body:
 if isinstance(node,ast.FunctionDef)and node.name=='model':
  exec(compile(ast.Module(body=[node],type_ignores=[]),'lane-report-model','exec'),globals())
lane_report_model=model
results=collections.Counter();lane_types=collections.Counter();paths=set();mismatch=[];cases=[]
for i,(feedback_enabled,channel,trigger,scenario,packet_gate) in enumerate(itertools.product((0,1),range(4),range(3),range(4),(0,1))):
 mode=20;ready=0;enable=1;skip=0;flag=128 if scenario%2 else 0;nibble=channel
 press=(0,1,9,400)[scenario];pressed=scenario%2;connected=nibble%3
 tick=(0,31,32)[i%3];gate=i%2;count=0;high=i%2
 g=bytearray(rng.randbytes(3852));cfg=bytearray(rng.randbytes(1096));g[92]=mode;g[96]=0;g[224]=gate;g[14]=tick;g[15]=i%2;g[16]=i%4;g[11]=i%16
 struct.pack_into('<I',g,328,flag);struct.pack_into('<H',g,136,press);g[440]=connected
 raw=struct.unpack_from('<I',g,949)[0];raw=(raw&~((1<<27)|15))|(pressed<<27)|nibble;struct.pack_into('<I',g,949,raw)
 g[444]=(scenario>>1)&1;g[24]=scenario%2;g[312]=scenario
 g[28],g[29]=(0,0) if scenario==0 else (1,2) if scenario==1 else (3,1) if scenario==2 else (0,0)
 g[30],g[31]=(0,1) if scenario==0 else (1,2) if scenario==1 else (2,1) if scenario==2 else (0,0)
 g[32],g[33]=(0,0) if scenario in (0,3) else (64,255)
 g[39],g[40]=(0,2) if scenario==0 else (3,4) if scenario==3 else (1,0)
 g[99]=enable;g[57]=skip;g[131]=0;g[724]=feedback_enabled;g[91]=packet_gate;g[5]=(0,4,5,255)[scenario]
 g[3058]=(0,1,1,2)[scenario];g[3059]=channel%2
 for j in range(3):g[725+5*j:730+5*j]=bytes((j if scenario!=3 else 255,trigger,10+j,3+j,channel))
 raw=struct.unpack_from('<I',g,949)[0];raw=(raw&~7)|(7 if scenario in (0,1) else 0);struct.pack_into('<I',g,949,raw)
 prev=7 if scenario in (1,2) else 0;struct.pack_into('<I',g,252,prev)
 struct.pack_into('<I',g,272,CB)
 ax,ay=((-128,127),(-7,7),(-8,8),(127,-128))[scenario]
 for j in range(6):
  off=3636+36*j;g[off+1]=1;g[off+3]=255 if j%2 else 4
 g[3637]=0;g[3639]=255;g[3673]=0;g[3675]=255
 for j in range(32):g[1088+j]=(0,1,3,4,255)[(j+scenario)%5]
 for j in range(12):
  off=1248+3*j;g[off:off+3]=bytes((255,255,0))
 g[1248:1251]=bytes((0|(128 if channel&1 else 0),1|(128 if channel&2 else 0),scenario%3))
 for j in range(60):
  cfg[376+4*j]=254;cfg[616+8*j]=j%4;cfg[621+8*j]=max(1,cfg[621+8*j])
 for j in range(15):cfg[256+8*j]=254
 cfg[376:380]=bytes((32,(1,3,40,51)[scenario],scenario,0))
 cfg[380:384]=bytes((2,(1,4,41,7)[scenario],scenario,0))
 cfg[256:264]=bytes((0,(15,20,27,33)[scenario],127,255,128,127,scenario,4))
 struct.pack_into('<I',g,2988,0 if scenario%2==0 else 7)
 # Exercise both configured axis types and timer/active/free/blocked state.
 cfg[229:238]=bytes(((0,10,14,10)[scenario],128,128,64,64,0,scenario,0,0))
 cfg[238:247]=bytes(((0,10,13,14)[channel],128,128,64,64,0,scenario,0,0))
 g[3010:3017]=bytes((scenario,channel,0,scenario%2,channel%2,0,trigger%2))
 g[3008]=0 if packet_gate else 127
 if scenario==1:g[3636+2*36+3]=20;g[3636+2*36+14]=2
 if scenario==3:g[3636+3*36+3]=22;g[3636+3*36+14]=trigger
 # Axis magnitudes: center, cardinal extremes, diagonal.
 g[945:949]=bytes(((128,128,128,128),(255,128,128,0),(0,128,255,255),(255,255,0,0))[trigger if trigger<3 else 3])
 # Motion-specific initial states and ordered row lookup. Some cases
 # exercise fallback automatic lane11, others source query/type31 hold.
 g[3018]=scenario%2;g[3019]=0 if scenario!=3 else 1;g[3020]=channel
 g[3027:3033]=bytes((5,255,255,255,255,255))
 raw=struct.unpack_from('<I',g,949)[0];struct.pack_into('<I',g,949,(raw|(1<<30)) if packet_gate else (raw&~(1<<30)))
 cfg[296:304]=bytes((30 if packet_gate else 44,34 if scenario==1 else 20,127,255,128,127,64,200))
 if channel==0 and scenario==2:cfg[229]=11
 if channel==1 and scenario==2:cfg[238]=11
 if channel==3 and scenario==1:
  off=3636+4*36;g[off+2:off+4]=bytes((30,31));g[off+12:off+16]=bytes((128,127,64,200))
 if channel==2 and scenario==3:g[3636+4*36+3]=34
 # No analog follow/ease/trigger lanes in this scoped full-return proof.
 # Configure multiple nonanalog states; table actions avoid allocating
 # excluded types, including existing lanes in a mix of simple/macro/misc.
 cfg[229]=11 if channel==0 else 14 if channel==1 else 0
 cfg[238]=11 if channel==2 else 14 if channel==3 else 0
 cfg[257]=(15,27,33,35)[scenario];cfg[297]=34 if scenario==1 else 15
 # 5 existing lane candidates + one free, varied state and type.
 pool=(10,13,20,21,22,10,13,20,21,22,255,255)
 for j in range(6):
  off=3636+36*j
  g[off]=scenario%2;g[off+1]=1;g[off+2]=30 if packet_gate else 44;g[off+3]=pool[(i+j*3)%len(pool)]
  g[off+14]=(0,1,7,255)[scenario];g[off+15]=(1,2,3,7)[(j+scenario)%4]
  struct.pack_into('<H',g,off+20,(0,1,4,255)[scenario]);g[off+22]=scenario%2;g[off+23]=scenario%2;g[off+30]=j;g[off+31]=44;g[off+32]=scenario%3;g[off+33]=scenario%2
  if j==5:g[off+1]=0;g[off+3]=255
 for j in range(5):
  off=3636+36*j
  if g[off+3] in (10,13):g[off+2]=240+(j%2)
  else:g[off+2]=30 if packet_gate else 0
  g[off+24]=j%2
 # Output fixtures guarantee three initialized records when a lane packet
 # is emitted. Uninitialized partial scratch is deliberately not admitted.
 g[3026]=channel;g[3095:3101]=bytes([3]*6);g[572:578]=bytes([1]*6);cfg[228]=trigger%4
 g[91]=packet_gate;g[5]=(0,4,5,255)[scenario]
 inhibit=trigger%2;sample_value=(0,64,128,255)[scenario]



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
 loops=0;pulse=False
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),COUNTER:count,FT:feedback[0],FA:feedback[1],FB:feedback[2],INHIBIT:inhibit};case=dict(i=i,feedback_enabled=feedback_enabled,channel=channel,trigger=trigger,packet_gate=packet_gate,enable=enable,skip=skip,mode=mode,flag=flag,tick=tick,gate=gate,count=count,high=high,loops=loops,press=press,pressed=pressed,connected=connected,ready=ready,scenario=scenario);cases.append(case)
 try:
  reads.clear();captured.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(),5,i,0,mem);wa=tuple(captured);we=tuple(reads);wx=tuple(rom)
  reads.clear();captured.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(),5,i,0,mem);qa=tuple(captured);qe=tuple(reads);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 # Both complete this mode10 return path; full returned ABI and visible memory compared.
 if q!=w or qa!=wa or qe!=we or qx!=wx:
  mismatch.append(dict(case=case,kind='compiled observable or ABI',stock_calls=repr(wa),compiled_calls=repr(qa),stock_rom=repr(wx),compiled_rom=repr(qx),ram_diff=[(hex(a),w[1].get(a),q[1].get(a))for a in set(w[1])|set(q[1]) if w[1].get(a)!=q[1].get(a)][:30]));continue
 results['matched']+=1;results['matched output mode '+str(channel)]+=1;results['actions']+=sum(c[0]==MAPACTION for c in wa);results['adjustment callbacks']+=sum(c[0]==CB for c in wa);results['sample callbacks']+=sum(c[0]==CB and c[1]==1 for c in wa);results['two-byte adjustment callbacks']+=sum(c[0]==CB and c[1]==2 for c in wa);results['analog allocations']+=sum(c[0]==ANALLOC for c in wa);results['source queries']+=sum(c[0]==SOURCE for c in wa);results['motion curve calls']+=sum(c[0]==CURVE for c in wa);results['lane packets']+=sum(c[0]==LANEPACKET for c in wa);results['direct packets']+=sum(c[0]==PACKET for c in wa)
 if feedback_enabled==1:results['feedback table active']+=1
 results['mailbox rumble update calls']+=sum(c[0]==UPDATE for c in wa);results['rumble RTS calls']+=sum(c[0]==OUTPUT for c in wa);results['transport boundary count']+=sum(c[0]==SINK for c in wa);results['handshake boundary count']+=sum(c[0]==HANDSHAKE for c in wa);results['link event boundary count']+=sum(c[0]==EVENT and c[2]==0x400007 for c in wa)
 if pulse:results['event pulse']+=1
 paths.update(p for f,p in wf)
report=dict(candidate='source-only natural C analog profile full return, all output modes where initialized',compiler_comparisons=comparisons,tests=len(cases),results=results,lane_types_present_at_tick=lane_types,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,stock_full_return=True,not_whole_task=True,not_actual_io=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-mapped-analog-output-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
