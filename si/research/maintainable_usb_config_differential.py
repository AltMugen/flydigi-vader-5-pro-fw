#!/usr/bin/env python3
"""Actual natural C USB config descriptor assembly and registration.
Bounded real indirect-call closure: ONLY actual stock mass/HID descriptor
builders from fixture-owned callback slots, no hardware callbacks."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;OUT=0x600100;CTX=0x600500;INDEX=0x600900;BUILD=0x1e018bc;PART=0x1e01864;SETUP=0x1e0038c;RESET=0x1e003b2;HID=0x1e003d2;MASS=0x1e00b18;COPY=0x1127a8;ZERO=0x1127b4;rng=random.Random(BUILD)
headers=b.a.read(0x1e14874,18);assert headers==bytes((9,2,0,0,2,1,0,0x80,0xaf,9,2,0,0,0,1,0,0x80,0xfa))
mass=b.a.read(0x1e14380,23);hid_other=b.a.read(0x1e15027,32);hid_x360=b.a.read(0x1e155f4,130)
assert 0x1e15027+0x5cd==0x1e155f4
symbols={BUILD:'usb_config_build_native',PART:'usb_config_register_part_native',SETUP:'usb_register_setup_native',RESET:'usb_register_reset_native',HID:'usb_hid_part_native',MASS:'usb_mass_part_native',0x1e3f300:'mode',0x1e3f400:'register_callback'}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/usb_config_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
bind={'stock_game':G,'stock_config_headers':0x1e14874,'stock_interface_template':0x1e15027,'stock_mass_template':0x1e14380,'stock_hid_setup':0x1e004ee,'stock_hid_reset':0x1e00788,'stock_hid_aux_setup':0x1e007a2,'stock_mass_setup':0x1e00d74,'stock_mass_reset':0x1e00e14,'stock_assert':0x1e003ac,'stock_fault':0x198,'stock_memcpy':COPY,'stock_memset':ZERO,**{v:k for k,v in symbols.items()}}
raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None
for line in raw.splitlines():
 if line.startswith('Disassembly of section '):
  name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
  if active:by[active]=set()
  continue
 if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
  assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
programs={};comparisons=[]
for a,name in symbols.items():
 if name not in by:continue
 sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
 assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
 r=dict(root=hex(a),symbol=name,compiler_size=len(blob),compiled_sha256=digest(blob),relocations=rr)
 if a in (BUILD,PART,SETUP,RESET,HID,MASS):
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n);r.update(stock_size=n,direct_exact=blob==st)
 comparisons.append(r)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
# Extend the existing interpreter in memory only, with strict target, caller,
# and stack argument constraints. This is NOT a general arbitrary call oracle.
src=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e018bc or t not in (0x1e003d2,0x1e00b18) or not M.stack(R[2]):
                    raise Refusal('unproved config part callback')
                if not 0x600100<=R[1]<0x600300 or R[0]>1:raise Refusal('config callback fixture ABI')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert src.count(old)==1
exec(src.replace(old,new),b.__dict__)
original=b.execute;capture=[];rom=[];origrom=b.rom_helper
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (HID,MASS):
  idx=sum(M.getbyte(R[2]+j)<<(8*j)for j in range(4));capture.append((root,R[0],R[1],idx))
 elif root in (SETUP,RESET):capture.append((root,R[0],R[1]))
 elif root in (0x1e003ac,0x198):raise b.Refusal('fatal/assert endpoint excluded')
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t in (COPY,ZERO):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=observer;b.rom_helper=rom_abi
def put32(buf,off,n):struct.pack_into('<I',buf,off,n)
def regmodel(ctx,present,index,value,base):
 if index>5:return 0
 if present:put32(ctx,base+index*4,value)
 return index
def partmodel(ctx,present,mode,kind,index,controller,dest):
 calls=[];rom=[]
 if kind==MASS:
  p=bytearray(mass);p[2]=index;rom.append((COPY,dest,0x1e14380,23))
  for root,off,val in [(SETUP,0x220,0x1e00d74),(RESET,0x234,0x1e00e14)]:
   calls.append((root,index,val));regmodel(ctx,present,index,val,off)
  return p,index+1,calls,rom
 p=bytearray(hid_x360 if mode==10 else hid_other);p[2]=index;rom.append((COPY,dest,0x1e155f4 if mode==10 else 0x1e15027,len(p)))
 for root,off,val in [(SETUP,0x220,0x1e004ee),(RESET,0x234,0x1e00788)]:
  calls.append((root,index,val));assert regmodel(ctx,present,index,val,off)==index
 if mode==12:
  index+=1;calls.append((SETUP,index,0x1e007a2));assert regmodel(ctx,present,index,0x1e007a2,0x220)==index
 p[16]=120 if mode==10 else 203;p[17]=0
 return p,index+1,calls,rom
results=collections.Counter();paths_union=collections.defaultdict(set);mismatch=[];cases=[]
def check(root,args,mem,expected,ret,want_calls,want_rom,case):
 i=len(cases);cases.append(case)
 try:
  capture.clear();rom.clear();w,wt,wr,wf=b.run(root,False,False,args,5,i,1,mem);wa=tuple(capture);wx=tuple(rom)
  capture.clear();rom.clear();q,qt,qr,qf=b.run(root,True,True,args,5,i,1,mem);qa=tuple(capture);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;return
 actual=dict(mem);actual.update(w[1])
 if actual!=expected or w[0]!=(ret,)or wa!=tuple(want_calls) or wx!=tuple(want_rom):mismatch.append(dict(case=case,kind='stock/model',state_diff=[hex(k)for k in actual if actual[k]!=expected.get(k)],ret=w[0],expected_ret=ret,calls=wa,want_calls=want_calls,rom=wx,want_rom=want_rom));return
 results[hex(root)+' stock model matched']+=1
 if q!=w or qa!=wa or qx!=wx:mismatch.append(dict(case=case,kind='compiled observable or ABI',stock=w,compiled=q,stock_calls=wa,compiled_calls=qa,stock_rom=wx,compiled_rom=qx));return
 results[hex(root)+' compiled full ABI matched']+=1;paths_union[root].update(p for f,p in wf)
def seed(mode,present):
 g=bytearray(rng.randbytes(1024));ctx=bytearray(rng.randbytes(640));out=bytearray(rng.randbytes(512));g[0x5c]=mode;put32(g,0x19c,CTX if present else 0)
 return g,ctx,out
plans=[(),(MASS,),(HID,),(MASS,HID),(HID,MASS),(MASS,0,HID),(MASS,MASS),(MASS,MASS,MASS,MASS,MASS)]
for mode,controller,present,plan in itertools.product((10,12,18),(0,1),(False,True),plans):
 g,ctx,out=seed(mode,present);selected=list(plan)+[0]*(5-len(plan))
 for i,value in enumerate(selected):put32(g,0x370+controller*20+4*i,value)
 mem={**dict(enumerate(g,G)),**dict(enumerate(ctx,CTX)),**dict(enumerate(out,OUT))};expected=dict(mem)
 h=headers[:9]if mode==12 else headers[9:];out[:9]=h;rom=[(COPY,OUT,0x1e14874 if mode==12 else 0x1e1487d,9)];calls=[];cursor=9;idx=0
 for part in selected:
  if not part:break
  calls.append((part,controller,OUT+cursor,idx))
  p,idx,ca,ro=partmodel(ctx,present,mode,part,idx,controller,OUT+cursor);out[cursor:cursor+len(p)]=p;cursor+=len(p);calls+=ca;rom+=ro
 struct.pack_into('<H',out,2,cursor);out[4]=idx;expected.update(dict(enumerate(ctx,CTX)));expected.update(dict(enumerate(out,OUT)))
 check(BUILD,(controller,OUT),mem,expected,cursor,calls,rom,dict(root=hex(BUILD),mode=mode,controller=controller,present=present,plan=plan))
for root,present,index in itertools.product((SETUP,RESET),(False,True),range(7)):
 g,ctx,out=seed(10,present);mem={**dict(enumerate(g,G)),**dict(enumerate(ctx,CTX))};expected=dict(mem);value=rng.getrandbits(32);ret=regmodel(ctx,present,index,value,0x220 if root==SETUP else 0x234);expected.update(dict(enumerate(ctx,CTX)))
 check(root,(index,value),mem,expected,ret,[(root,index,value)],[],dict(root=hex(root),present=present,index=index))
for controller,slot in itertools.product((0,1),range(8)):
 g,ctx,out=seed(10,True);mem=dict(enumerate(g,G));expected=dict(mem);value=rng.getrandbits(32);a=0x370+controller*20;calls=[]
 if slot<6:put32(g,a+slot*4,value)
 else:g[a:a+20]=bytes(20);calls=[(ZERO,G+a,0,20)]
 expected.update(dict(enumerate(g,G)));check(PART,(controller,slot,value),mem,expected,G+a,[],calls,dict(root=hex(PART),controller=controller,slot=slot))
# Negative safety boundary: unknown indirect target must be refused before
# execution. No semantic equivalence assigned to these refusal probes.
unknown_refusals=[]
for compiled in (False,True):
 g,ctx,out=seed(10,True);put32(g,0x370,0x1e00e6a)
 mem={**dict(enumerate(g,G)),**dict(enumerate(ctx,CTX)),**dict(enumerate(out,OUT))}
 try:b.run(BUILD,compiled,compiled,(0,OUT),5,0,1,mem)
 except b.Refusal as ex:
  assert str(ex)=='unproved config part callback';unknown_refusals.append(dict(compiled=compiled,reason=str(ex)))
 else:raise AssertionError('unknown callback unexpectedly admitted')
assert len(unknown_refusals)==2
report=dict(candidate='source-only natural C USB config construction',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),stock_total_bytes=sum(x.get('stock_size',0)for x in comparisons),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths_union.items()},distinct_stock_path_union=len(set.union(set(),*paths_union.values())),mismatches=mismatch,cases=cases,not_actual_usb=True,indirect_callback_allowlist=[hex(HID),hex(MASS)],unknown_callback_refusal_probes=unknown_refusals)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-usb-config-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
