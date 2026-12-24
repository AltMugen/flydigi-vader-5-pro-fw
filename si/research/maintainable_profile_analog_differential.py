"""Three independent native analog lane update roots; no peripheral access."""
import pathlib,os,sys,struct,random,collections,json,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent
sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;F=0x1e07cf6;E=0x1e07eac;T=0x1e08012
symbols={0x1e44000:'advance',0x1e44100:'axis_value',F:'profile_follow_native',E:'profile_ease_native',T:'profile_trigger_native',0x1e074a4:'profile_lane_reset_native',0x1e07bba:'profile_source_native',0x1e07b74:'profile_bank_native',0x1e07964:'analog_magnitude_native',0x1e07cac:'profile_limit_native'}
bind={'stock_game':G,'stock_config':CFG,**{v:k for k,v in symbols.items()}}
objs=[A/'maintainable'/x for x in ('profile_analog_native.o','profile_lane_native.o','profile_motion_native.o','input_native.o','profile_lane_tick_native.o')]
programs={};comparisons=[]
for path in objs:
 obj=Elf(str(path),path.read_bytes());by={};active=None
 for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=set()
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   assert not re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',m[3].strip());by[active].add(int(m[1],16))
 for a,name in symbols.items():
  if name not in by:continue
  blob,rr=relocate(obj,obj.one(name),a,lambda t:(bind[t.name],'audited symbol'))
  programs[a]=b.Program(blob,a,0,by[name],{})
  n=sum(n for p,n,t in b.a.inst.get(a,[]));comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=bool(n and blob==b.a.read(a,n)),sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
rng=random.Random(168);results=collections.Counter();paths=set();mismatch=[];cases=[]
for root in (F,E,T):
 for k in range(384):
  lane=k%6;axis=k//6%3;off=3636+36*lane
  g=bytearray(rng.randbytes(4000));c=bytearray(rng.randbytes(256))
  enabled=k%7!=0;g[3010+axis]=enabled
  g[off]=int(k%5!=0);g[off+2]=20;g[off+3]=[20,21,22,24][k%4];g[off+22]=[0,0,0,1,2][k%5];g[off+23]=k%3;g[off+28]=k%2
  struct.pack_into('<H',g,off+20,[0,1,2,3,4,5,6,30,31,254,255,65535][k//3%12])
  struct.pack_into('<hh',g,off+16,[-127,-31,0,31,127][k%5],[0,31,127,-127,-31][k%5])
  for j,v in enumerate([(-127,127,127),(-32,31,45),(0,0,0),(1,-1,1),(32,-20,38),(-114,0,114),(115,0,115),(2,-2,2)][k//12%8]):
   g[2992+3*j+axis]=v&255;g[3001+3*j+axis]=v&255
  c[229+axis*9]=[10,13,14][k%3];c[235+axis*9]=k%2;c[237+axis*9]=[0,30,116,127][k//5%4]
  g[3064]=[10,255,20][k%3];g[3123]=k%2;g[3130]=k%20
  for j in range(3):g[3124+2*j]=100+j if g[3123] else 21+j
  # all accesses are pure software and bounded synthetic memory, including real queries.
  mem=dict(enumerate(g,G));mem.update(dict(enumerate(c,CFG)));args=(lane,k%2,axis) if root==T else (lane,axis)
  case=dict(root=hex(root),lane=lane,axis=axis,k=k);cases.append(case)
  try:
   w,wt,wr,wf=b.run(root,False,True,args,5,k,0,mem);q,qt,qr,qf=b.run(root,True,True,args,5,k,0,mem)
   observed={0x1e07bba,0x1e07b74,0x1e074a4,0x1e07964,0x1e07cac}
   # Tail calls from stock are represented differently by the generic interpreter's trace;
   # compare post-state plus returns, not instruction-shape-specific trace.
   if w!=q:mismatch.append(dict(case=case,kind='state',different=[(hex(a),w[1].get(a),q[1].get(a)) for a in set(w[1])|set(q[1]) if w[1].get(a)!=q[1].get(a)][:12]));continue
   results[hex(root)+' matched']+=1;paths.update(p for f,p in wf)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError) as ex:results[hex(root)+' refusal:'+str(ex)]+=1
report=dict(tests=len(cases),results=results,compiler_comparisons=comparisons,distinct_stock_path_union=len(paths),mismatches=mismatch,cases=cases,not_actual_io=True)
(A/'maintainable-profile-analog-differential.json').write_text(json.dumps(report,indent=2));print(results,len(paths),len(mismatch),mismatch[:2])
assert sum(v for k,v in results.items() if k.endswith(' matched'))==len(cases) and not mismatch
