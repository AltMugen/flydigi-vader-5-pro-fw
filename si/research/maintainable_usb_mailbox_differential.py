#!/usr/bin/env python3
"""Actual stock and natural C mailbox/XInput-mode report software model.
USB input is an explicit receive count and read-only synthetic DMA buffer.
Other USB modes/commands and physical transfer are excluded."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;DMA=0x11b08;RECEIVE=0x1e0033e;DRIVER=0x1e00292;DISPATCH=0x1e06f48;MAP=0x1e051fc;UPDATE=0x1e0535c;SINK=0x1e0c8d2;COPY=0x1127a8;rng=random.Random(RECEIVE)
def rxmodel(g,data,n):
 out=bytearray(g);ready=out[0];bank=out[1]if ready else 0
 if not ready:out[1]=0
 out[2732+64*bank:2732+64*bank+n]=data[:n];out[0]=ready|(2 if bank else 1);out[1]=0 if bank else 1
 return out,out[1]
def mapmodel(g,side,v):
 profile=g[34];latch=28+side;active=304+4*side;lo=35+2*side
 if profile==0:g[latch]=g[lo]=g[lo+1]=0;return 0
 profiles={0x60:(25,128,103,178,153),0x90:(25,191,166,204,153),0xb8:(51,254,203,204,204),0xe0:(76,255,179,255,204)}
 if profile not in profiles:return side
 mn,mx,scale,left,right=profiles[profile];g[lo]=mn;g[lo+1]=mx
 if not g[latch]:
  if g[active]:return mn+(v*scale)//255
  g[latch]=5 if side else 10
 return right if side else left
def rumblemodel(g,left,right):
 g[58:60]=bytes(2)
 if not g[34]:g[32:34]=g[28:30]=bytes(2);return (0,0)
 for side,v in enumerate((left,right)):
  active=304+4*side;amp=0
  if v:amp=mapmodel(g,side,v);g[32+side]=v;g[active]=1
  else:
   if g[active]:amp=mapmodel(g,side,g[32+side])
   g[32+side]=0
  g[58+side]=amp
 return tuple(g[58:60])
def dispatchmodel(g):
 out=bytearray(g);ready=out[0];calls=[];rom=[]
 if not ready:return out,calls,rom
 if ready&1:out[1436:1500]=out[2732:2796];out[0]=ready&~1;rom.append((COPY,G+1436,G+2732,64))
 elif ready&2:out[1436:1500]=out[2796:2860];out[0]=ready&~2;rom.append((COPY,G+1436,G+2796,64))
 else:out[0]=0
 p=out[1436:1500];trigger=None
 if out[92]==10 and p[0]==0 and p[1]==8:trigger=(p[3],p[4])
 elif out[92]==11:
  if p[0]==1:
   out[43]=p[2];v=struct.unpack_from('<I',out,328)[0];struct.pack_into('<I',out,328,v|0x2000)
  elif p[0]==2:trigger=(p[3],p[2])
 if trigger:
  calls.append((UPDATE,*trigger));amp=rumblemodel(out,*trigger);calls.append((SINK,*amp))
 return out,calls,rom
symbols={RECEIVE:'usb_mailbox_receive_native',DISPATCH:'usb_dispatch_xinput_native',MAP:'rumble_map_native',UPDATE:'rumble_update_native',SINK:'rumble_output_noop_native'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/usb_mailbox_native.o'))),A/'maintainable/refactor/rumble_abi.o',A/'maintainable/refactor/rumble_output_noop.o']
bind={'stock_game':G,'stock_rx_dma':DMA,'stock_usb_receive':DRIVER,'stock_memcpy':COPY,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in paths:
 obj=Elf(str(objpath),objpath.read_bytes())
 raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
 for line in raw.splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=set()
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
 for a,name in symbols.items():
  if name not in by:continue
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
  assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr,scoped_modes_only=a==DISPATCH))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;capture=[];rom=[];origrom=b.rom_helper;n_fixture=None
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==DRIVER:
  assert n_fixture is not None and 0<=n_fixture<=64
  capture.append((root,*R[:4]));R[0]=n_fixture;return
 if root in (UPDATE,SINK):capture.append((root,*R[:2]))
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t==COPY:rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=observer;b.rom_helper=rom_abi
results=collections.Counter();paths_union=collections.defaultdict(set);mismatch=[];cases=[]
def check(root,args,g,data,expected,ret,want_calls,want_rom,case):
 i=len(cases);cases.append(case);mem={**dict(enumerate(g,G)),**dict(enumerate(data,DMA))}
 try:
  capture.clear();rom.clear();w,wt,wr,wf=b.run(root,False,False,args,5,i,ret is not None,mem);wa=tuple(capture);wx=tuple(rom)
  capture.clear();rom.clear();q,qt,qr,qf=b.run(root,True,True,args,5,i,ret is not None,mem);qa=tuple(capture);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;return
 actual=dict(mem);actual.update(w[1]);gg=bytes(actual[G+j]for j in range(len(g)))
 if gg!=bytes(expected) or(ret is not None and w[0]!=(ret,)) or wa!=tuple(want_calls) or wx!=tuple(want_rom):mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],ret=w[0],want_ret=ret,calls=wa,want_calls=want_calls,rom=wx,want_rom=want_rom));return
 results[hex(root)+' stock model matched']+=1
 if q!=w or qa!=wa or qx!=wx:mismatch.append(dict(case=case,kind='compiled observable or ABI',stock=w,compiled=q,stock_calls=wa,compiled_calls=qa,stock_rom=wx,compiled_rom=qx));return
 results[hex(root)+' compiled full ABI matched']+=1;paths_union[root].update(p for f,p in wf)
for ready,index,n,endpoint in itertools.product((0,1,2,3,0x80),(0,1),(0,1,7,32,63,64),(1,3)):
 g=bytearray(rng.randbytes(3000));data=rng.randbytes(64);g[0]=ready;g[1]=index;n_fixture=n;exp,ret=rxmodel(g,data,n)
 check(RECEIVE,(0xabc,endpoint),g,data,exp,ret,[(DRIVER,endpoint,0,64,0)],[],dict(root=hex(RECEIVE),ready=ready,index=index,length=n,endpoint=endpoint))
n_fixture=None
for mode,ready,packet,variant in itertools.product((10,11),(0,1,2,3,4,5,6,7,0x80),((0,8),(0,7),(1,0),(2,0),(255,255)),range(3)):
 g=bytearray(rng.randbytes(3000));data=rng.randbytes(64);g[0]=ready;g[1]=variant&1;g[92]=mode;g[34]=(0,0x60,0xe0)[variant];g[28]=variant&1;g[29]=(variant+1)&1;g[304]=variant&1;g[308]=(variant+1)&1
 for report_off in (1436,2732,2796):g[report_off:report_off+2]=bytes(packet);g[report_off+2:report_off+5]=bytes((0,127,255)if variant==0 else (255,0,1)if variant==1 else (3,255,127))
 exp,calls,rc=dispatchmodel(g)
 check(DISPATCH,(),g,data,exp,None,calls,rc,dict(root=hex(DISPATCH),mode=mode,ready=ready,packet=packet,variant=variant))
report=dict(candidate='source-only natural C mailbox and scoped mode10/11 USB dispatch',compiler_comparisons=comparisons,compiled_new_bytes=sum(x['compiler_size']for x in comparisons if x['root'] in (hex(RECEIVE),hex(DISPATCH))),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths_union.items()},distinct_stock_path_union=len(set.union(set(),*paths_union.values())),mismatches=mismatch,cases=cases,not_actual_usb=True,receive_driver_not_executed=hex(DRIVER),not_whole_dispatch=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-usb-mailbox-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
