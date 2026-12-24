#!/usr/bin/env python3
"""Actual natural C EP0 descriptor staging/selection, no MMIO or USB bus."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CTX=0x600100;BUF=0x600500;SRC=0x600900;STAGE=0x1e00460;LENGTH=0x1e00492;POINTER=0x1e004b0;CALLBACK=0x1e004d8;COPY=0x1127a8;rng=random.Random(STAGE)
symbols={STAGE:'usb_ep0_stage_native',LENGTH:'usb_hid_descriptor_length_native',POINTER:'usb_hid_descriptor_pointer_native',CALLBACK:'usb_report_callback_native'}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/usb_ep0_descriptor_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
bind={'stock_game':G,'stock_hid_descriptor_table':0x1e1557c,'stock_report_callback':0x1e00a12,'stock_memcpy':COPY,**{v:k for k,v in symbols.items()}}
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
 sym=obj.one(name);blob,rr=relocate(obj,sym,a,lambda t:(bind[t.name],'named RAM/function ABI'))
 assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})
 n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
 comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
origrom=b.rom_helper;rom=[]
def rom_abi(t,R,M,budget):
 if t==COPY:rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.rom_helper=rom_abi
results=collections.Counter();paths_union=collections.defaultdict(set);mismatch=[];cases=[]
def check(root,args,mem,expected,ret,want_calls,case):
 i=len(cases);cases.append(case)
 try:
  rom.clear();w,wt,wr,wf=b.run(root,False,False,args,5,i,1,mem);wa=tuple(rom)
  rom.clear();q,qt,qr,qf=b.run(root,True,True,args,5,i,1,mem);qa=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;return
 actual=dict(mem);actual.update(w[1])
 if actual!=expected or w[0]!=(ret,)or wa!=want_calls:mismatch.append(dict(case=case,kind='stock/model',state_diff=[hex(k)for k in actual if actual[k]!=expected.get(k)],ret=w[0],expected_ret=ret,calls=wa,want_calls=want_calls));return
 results[hex(root)+' stock model matched']+=1
 if q!=w or qa!=wa:mismatch.append(dict(case=case,kind='compiled observable or ABI',stock=w,compiled=q,stock_calls=wa,compiled_calls=qa));return
 results[hex(root)+' compiled full ABI matched']+=1;paths_union[root].update(p for f,p in wf)
for wanted,available,alias in itertools.product((0,1,7,64,255,512,0x10020),(0,1,8,64,512,0x10000),(False,True)):
 ctx=bytearray(rng.randbytes(32));buf=bytearray(rng.randbytes(512));src=bytearray(rng.randbytes(512));struct.pack_into('<I',ctx,4,BUF)
 mem={**dict(enumerate(ctx,CTX)),**dict(enumerate(buf,BUF)),**dict(enumerate(src,SRC))};expected=dict(mem)
 n=min(wanted&65535,available);ctx[1]=1;struct.pack_into('<H',ctx,2,n);struct.pack_into('<I',ctx,8,BUF);ctx[21]=int((wanted&65535)>available)
 expected.update(dict(enumerate(ctx,CTX)));calls=()
 if n and not alias:expected.update(dict(enumerate(src[:n],BUF)));calls=((COPY,BUF,SRC,n),)
 check(STAGE,(CTX,wanted,BUF if alias else SRC,available),mem,expected,BUF,calls,dict(root=hex(STAGE),wanted=wanted,available=available,alias=alias))
for mode,index in itertools.product((0,10,12,255),(0,1,2,3,4,255,0xffffffff)):
 g=bytearray(rng.randbytes(500));g[0x5c]=mode;mem=dict(enumerate(g,G));valid=index in (0,3)
 check(LENGTH,(index,),mem,mem,(120 if mode==10 else 203)if valid else 0,(),dict(root=hex(LENGTH),mode=mode,index=index))
 check(POINTER,(index,),mem,mem,(0x1e1557c+(0 if mode==10 else 0x27e))if valid else 0,(),dict(root=hex(POINTER),mode=mode,index=index))
for gate in (0,1,0x100,0xffffffff):
 g=bytearray(rng.randbytes(500));ctx=bytearray(rng.randbytes(32));struct.pack_into('<I',g,0x19c,gate);mem={**dict(enumerate(g,G)),**dict(enumerate(ctx,CTX))};expected=dict(mem)
 if gate:struct.pack_into('<I',ctx,16,0x1e00a12);expected.update(dict(enumerate(ctx,CTX)))
 check(CALLBACK,(CTX,),mem,expected,CTX,(),dict(root=hex(CALLBACK),gate=gate))
report=dict(candidate='source-only natural C EP0 descriptor staging',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),stock_total_bytes=sum(x['stock_size']for x in comparisons),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths_union.items()},distinct_stock_path_union=len(set.union(set(),*paths_union.values())),mismatches=mismatch,cases=cases,not_actual_usb=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-usb-ep0-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
