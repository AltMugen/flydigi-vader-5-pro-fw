#!/usr/bin/env python3
"""Actual target natural C against stock input getters and history/pack chain.
Named RAM ABI only, no sensor or USB I/O."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;OUT=0x600100;PUSH=0x1e0499e;PACK=0x1e057f0;rng=random.Random(PUSH)
symbols={
 0x1e0472c:'companion_battery',0x1e04740:'companion_lx',0x1e04754:'companion_ly',
 0x1e0476c:'companion_rx',0x1e04780:'companion_ry',
 0x1e04798:'companion_gyro_x',0x1e047a8:'companion_gyro_y',0x1e047be:'companion_gyro_z',
 0x1e047ce:'companion_accel_x',0x1e047de:'companion_accel_y',0x1e047f4:'companion_accel_z',
 0x1e04804:'companion_lt',0x1e04814:'companion_rt',PUSH:'companion_imu_push',PACK:'companion_switch_imu_pack'}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/companion_input_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
bind={'stock_game':G,**{v:k for k,v in symbols.items()}}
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
def sword(v):return (v&65535)-65536 if v&32768 else v&65535
def getvals(raw):
 gyro=[sword(int.from_bytes(raw[o:o+2],'little')*(1 if i!=1 else -1))for i,o in enumerate([10,12,14])]
 accel=[sword(int.from_bytes(raw[o:o+2],'little')*(1 if i!=1 else -1))for i,o in enumerate([16,18,20])]
 vals=[raw[0]&15,raw[1]*257,(255-raw[2])*257,raw[3]*257,(255-raw[4])*257,*gyro,*accel,raw[22],raw[23]]
 return [v&0xffffffff for v in vals],accel+gyro
def pushmodel(g,axes):
 out=bytearray(g);scratch=[axes[0],axes[2],axes[3],axes[1],axes[4]]
 struct.pack_into('<5H',out,0x8c,*(v&65535 for v in scratch))
 hist=list(struct.unpack_from('<18H',g,0x242))
 for a,value in enumerate(axes):hist[3*a:3*a+3]=[hist[3*a+1],hist[3*a+2],value&65535]
 struct.pack_into('<18H',out,0x242,*hist)
 return out,hist
def packmodel(report,hist):
 out=bytearray(report);struct.pack_into('<18H',out,23,*(hist[3*a+s]for s in range(3)for a in range(6)));return out
results=collections.Counter();paths=collections.defaultdict(set);mismatch=[];cases=[]
for i in range(48):
 g=bytearray(rng.randbytes(1024));raw=bytearray(rng.randbytes(24));report=bytearray(rng.randbytes(64))
 if i<32:
  vals=(0,1,127,128,254,255)
  for off in (0,1,2,3,4,22,23):raw[off]=vals[(i+off)%len(vals)]
  vals16=(0,1,0x7fff,0x8000,0x8001,0xffff)
  for o in range(10,22,2):struct.pack_into('<H',raw,o,vals16[(i+o//2)%len(vals16)])
 g[0x3b0:0x3c8]=raw
 expected_vals,axes=getvals(raw);expected,hist=pushmodel(g,axes);expected_report=packmodel(report,hist)
 mem={**dict(enumerate(g,G)),**dict(enumerate(report,OUT))};case=dict(i=i,raw=raw.hex(),axes=axes);cases.append(case)
 for a,v in zip(list(symbols)[:13],expected_vals):
  try:w,wt,wr,wf=b.run(a,False,False,(),5,i,1,mem);q,qt,qr,qf=b.run(a,True,True,(),5,i,1,mem)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['getter refusal:'+str(ex)]+=1;continue
  if w[0]!=(v,) or w[1] or q!=w:mismatch.append(dict(case=i,root=hex(a),expected=v,stock=w,compiled=q));continue
  results['getter compiled + model match']+=1;paths[a].update(p for f,p in wf)
 # Execute stock and actual recursive compiled push, compare exact memory and return.
 try:w,wt,wr,wf=b.run(PUSH,False,False,(),5,i,1,mem);q,qt,qr,qf=b.run(PUSH,True,True,(),5,i,1,mem)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['push refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)))
 if gg!=bytes(expected) or w[0]!=(axes[-1]&0xffffffff,) or q!=w:mismatch.append(dict(case=i,root=hex(PUSH),expected_return=axes[-1]&0xffffffff,stock=w,compiled=q));continue
 results['push compiled + model match']+=1;paths[PUSH].update(p for f,p in wf)
 # Actual pack after push; all three histories preserved in stock axis-major ABI.
 args=(OUT,);mem2=dict(mem);mem2.update(w[1])
 try:w,wt,wr,wf=b.run(PACK,False,False,args,5,i,0,mem2);q,qt,qr,qf=b.run(PACK,True,True,args,5,i,0,mem2)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['pack refusal:'+str(ex)]+=1;continue
 vis=dict(mem2);vis.update(w[1]);actual=bytes(vis[OUT+j]for j in range(len(report)))
 if actual!=bytes(expected_report) or q!=w:mismatch.append(dict(case=i,root=hex(PACK),expected=expected_report.hex(),stock=w,compiled=q));continue
 results['pack compiled + model match']+=1;paths[PACK].update(p for f,p in wf)
report=dict(module='companion_input_native.c',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),stock_total_bytes=sum(x['stock_size']for x in comparisons),direct_exact_roots=[r['root']for r in comparisons if r['direct_exact']],direct_exact_bytes=sum(r['stock_size']for r in comparisons if r['direct_exact']),fixtures=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths.items()},distinct_stock_path_union=len(set.union(set(),*paths.values())),mismatches=mismatch,cases=cases,not_actual_input=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-companion-input-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
