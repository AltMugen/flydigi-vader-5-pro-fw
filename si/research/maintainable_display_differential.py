#!/usr/bin/env python3
"""Command 0x32 path only: actual original parser vs natural C frame routing.
Not a replacement of full dispatcher. Actual ROM and routing ABI calls checked."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
ROOT=0x1e0436e;CHECK=0x1e03eca;G=0x7310;CFG=0x2960;FRAME=0x600100;SELECT=0x1e02a42;DEFAULT=0x1e02ac0;HEADER=0x1e02a14;REPLY=0x1e041e0;MODEL=0x1e042dc;GUARD=0x1e042cc;CMP=0x1127b0;COPY=0x1127a8;rng=random.Random(0x4512)
def expected_bank(group,sub,flag,packed,disp,model,current):
 if disp==0:return 17,0
 if disp==1:return (20 if model==145 else 18 if model==144 else 1),1
 if disp==4:return None,0
 if disp==5:return 8,0
 if flag:
  if sub in (0,2,3):
   low=group&15
   return ((6 if sub==2 else 7)if low==4 else (4 if sub==2 else 5)if low==3 else (2 if sub==2 else 3)if low==1 else 14),0
  if sub==1:return (9 if packed<16 and packed&14<2 else 0),0
  return None,0
 high=packed>>4;low=packed&15
 if high==1:return (10 if low<2 else 11 if low<4 else 12),0
 if high==2:return (21 if model==145 else 19 if model==144 else 13),1
 return (current if disp==2 else 0),0
def model_state(g,cfg,f,length):
 g=bytearray(g);cfg=bytearray(cfg)
 if length!=32 or f[:2]!=bytes((0x5a,0xa5)) or f[3]!=32 or sum(f[2:31])&255!=f[31] or f[2]!=0x32 or f[6]>1:return g,cfg,False,None
 if bytes(cfg[100:105])==bytes(f[4:9]):return g,cfg,True,None
 cfg[100:105]=f[4:9];struct.pack_into('<I',cfg,96,f[6])
 bank,mode=expected_bank(*f[4:9],g[1136],g[9])
 if bank is None or bank==g[9] and (bank or g[4677:4997]==cfg[1113:1433]):return g,cfg,True,bank
 if struct.unpack_from('<I',g,1964)[0]==1:g[10]=bank;g[280]=1
 else:
  g[9]=bank;src=cfg[1113+320*bank:1433+320*bank];g[4677:4997]=src
  g[1892]=src[3];g[1893]=src[4];g[1896]=src[6];g[1897]=src[2];struct.pack_into('<H',g,1894,src[5]*10);struct.pack_into('<H',g,134,0);struct.pack_into('<II',g,1960,mode,int(mode==1))
 return g,cfg,True,bank
symbols={ROOT:'display_frame_native',CHECK:'display_checksum_native',SELECT:'animation_select_native',DEFAULT:'animation_select_default_native',HEADER:'animation_load_header_native'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/display_routing_native.o'))),A/'maintainable/refactor/lighting_config_abi.o',A/'maintainable/lighting_native.o']
bind={'stock_game':G,'stock_config':CFG,'stock_first_bank':CFG+1113,'stock_output_grb':G+1928,'stock_memcpy':COPY,'stock_memcmp':CMP,'stock_model_id':MODEL,'stock_reply_status':REPLY,'stock_select_guarded':GUARD,**{v:k for k,v in symbols.items()}}
programs={};comparisons=[]
for objpath in paths:
 obj=Elf(str(objpath),objpath.read_bytes())
 raw=subprocess.check_output([b.OBJDUMP,'-d',str(objpath)],text=True);by={};active=None;table=None
 for line in raw.splitlines():
  if line.startswith('Disassembly of section '):
   name=line.removeprefix('Disassembly of section .text.').removesuffix(':');active=name if name in symbols.values() else None
   if active:by[active]=(set(),{});table=None
   continue
  if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):
   off=int(m[1],16);encoded=bytes.fromhex(m[2]);text=m[3].strip();allowed,tables=by[active]
   if re.fullmatch(r'< -?\d+ : 0x[0-9a-fA-F]+ >',text):
    assert table is not None;tables[table][off]=encoded;continue
   table=None;allowed.add(off)
   if re.match(r'tb([bh]) \[r\d+\]',text):table=off;tables[table]={}
 for a,name in symbols.items():
  if name not in by:continue
  def resolve(t):
   if t.name in bind:return bind[t.name],'named RAM/function ABI'
   # Compiler-created immutable scalar lookup table, allocated only in oracle.
   if t.binding=='LOCAL' and t.kind==1 and t.name.startswith('.Lswitch.table') and t.section:
    sec=obj.sec[t.section];assert sec[1]==1 and not sec[2]&5 and sec[2]&2 and not obj.relas.get(t.section) and 0<t.size<=4096
    key=(obj.label,t.section,t.index)
    if key not in b.local_keys:
     addr=0xa00000+0x2000*len(b.local_keys);b.local_keys[key]=addr;b.local_constants.update(dict(enumerate(obj.body(t),addr)))
    return b.local_keys[key],'compiler immutable table (behavior only)'
   raise AssertionError(t.name)
  sym=obj.one(name);blob,rr=relocate(obj,sym,a,resolve)
  allowed,tables=by[name];assert 0 in allowed;assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr,scoped_command_only=a==ROOT))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;origrom=b.rom_helper;calls=[];rom=[]
tracked={CHECK:1,SELECT:2,DEFAULT:1,GUARD:1,MODEL:0,REPLY:2,HEADER:0}
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==CHECK and M.stack(R[0]):
  # Reply frame lives at different native stack offsets. Compare the full
  # initialized checksum input, rather than numerical frame pointer.
  calls.append((root,'local checksum payload',bytes(M.getbyte(R[0]+i)for i in range(29)).hex()))
 elif root in tracked:calls.append((root,*R[:tracked[root]]))
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 # Only actual stable input/config addresses; reply's local stack layout
 # is not identical between function frames and isn't an external ABI.
 if t in (CMP,COPY) and all(0x2900<=v<0x2bf00 or v==FRAME+4 for v in R[:2]):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=boundary;b.rom_helper=rom_abi
fixtures=[]
for disp in (0,1,4,5):
 for model in (0,144,145):fixtures.append((1,1,0,0,disp,model,1,0))
for disp in (2,3,6,255):
 for sub in (0,1,2,3,4,255):
  for group in (0,1,3,4,0xf4):fixtures.append((group,sub,1,0,disp,144,1,0))
 for packed in (0,1,2,3,4,0xf,0x10,0x11,0x12,0x13,0x14,0x1f,0x20,0x2f,0x30,0xff):
  for model in (0,144,145):fixtures.append((0,1,0,packed,disp,model,1,0))
 for packed in (0,1,2,15,16,255):fixtures.append((0,1,1,packed,disp,0,1,0))
for phase in (0,2):
 for disp,flag,packed in itertools.product((0,1,2,4,5,6),(0,1),(0,0x13,0x22)):
  fixtures.append((4,2,flag,packed,disp,145,phase,0))
for bad in (1,2,3,4,5,6,7):fixtures.append((1,1,0,0,0,144,1,bad))
results=collections.Counter();paths_union=set();mismatch=[];cases=[]
for i,(group,sub,flag,packed,disp,model,phase,bad)in enumerate(fixtures):
 game=bytearray(rng.randbytes(7452));cfg=bytearray(rng.randbytes(8153));f=bytearray(rng.randbytes(32))
 game[9]=15;game[10]=0xff;game[280]=0;game[284]=1;game[1136]=model;game[276:280]=bytes(4);struct.pack_into('<I',game,1964,phase);cfg[96:100]=bytes(4)
 for k in range(22):
  p=1113+k*320;cfg[p+3]=0;cfg[p+4]=k%10;cfg[p+5]=(k+1)%256;cfg[p+6]=k*4
 f[:9]=bytes((0x5a,0xa5,0x32,32,group,sub,flag,packed,disp));cfg[100:105]=bytes([group^0xff,sub,flag,packed,disp])
 if bad==1:f[0]^=1
 if bad==2:f[1]^=1
 if bad==3:f[3]^=1
 if bad==5:f[6]=2
 if bad==6:cfg[100:105]=f[4:9]
 f[31]=sum(f[2:31])&255
 if bad==4:f[31]^=1
 length=31 if bad==7 else 32
 expected,exp_cfg,reply,bank=model_state(game,cfg,f,length)
 mem={**dict(enumerate(game,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(f,FRAME))};args=(FRAME,length);case=dict(i=i,group=group,sub=sub,flag=flag,packed=packed,display=disp,model=model,phase=phase,bad=bad,want_bank=bank);cases.append(case)
 try:
  calls.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,args,5,i,0,mem);wa=tuple(calls);wx=tuple(rom)
  calls.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,args,5,i,0,mem);qa=tuple(calls);qx=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 state=dict(mem);state.update(w[1]);gg=bytes(state[G+j]for j in range(len(game)));cc=bytes(state[CFG+j]for j in range(len(cfg)))
 if gg!=bytes(expected) or cc!=bytes(exp_cfg) or ((REPLY,0x32,1)in wa)!=reply:mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],cfg_diff=[k for k,(x,y)in enumerate(zip(cc,exp_cfg))if x!=y],calls=wa));continue
 results['stock independent model pass']+=1
 if q!=w:mismatch.append(dict(case=case,kind='compiled observable',stock=w,compiled=q));continue
 results['compiled observable match']+=1
 if qa!=wa or qx!=wx:mismatch.append(dict(case=case,kind='ABI mismatch',stock_calls=wa,compiled_calls=qa,stock_rom=wx,compiled_rom=qx));continue
 results['compiled full tracked ABI match']+=1;paths_union.update(p for f,p in wf)
report=dict(candidate='source-only natural C scoped command 0x32',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths_union),mismatches=mismatch,cases=cases,not_whole_parser=True,not_actual_lighting=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-display-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
