#!/usr/bin/env python3
"""Actual natural C lighting configuration versus independent state/ABI model.
All writes synthetic; observe exact ROM call arguments and stop before DMA."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;CFG=0x2960;SRC=0x600100;SELECT=0x1e02a42;DEFAULT=0x1e02ac0;UPLOAD=0x1e04824;RGB=0x1e04910;HEADER=0x1e02a14;SINK=0x1e0485c;CMP=0x1127b0;COPY=0x1127a8;rng=random.Random(SELECT)
def model_select(g,cfg,bank,mode):
 if bank&255>=22:return
 if g[9]==bank and (bank or g[4677:4997]==cfg[1113:1433]):return
 if struct.unpack_from('<I',g,1964)[0]==1:g[10]=bank&255;g[280]=1;return
 g[9]=bank&255;src=cfg[1113+320*(bank if bank<22 else 0):1433+320*(bank if bank<22 else 0)];g[4677:4997]=src
 g[1892]=src[3];g[1893]=src[4];g[1896]=src[6];g[1897]=src[2];struct.pack_into('<H',g,1894,src[5]*10);struct.pack_into('<H',g,134,0);struct.pack_into('<II',g,1960,mode,int(mode==1))
def model(g,cfg,src,root,args):
 g=bytearray(g);cfg=bytearray(cfg);sink=()
 if root in (SELECT,DEFAULT):model_select(g,cfg,args[0],args[1]if root==SELECT else 0)
 elif root==UPLOAD and args[1]==320 and cfg[1113:1433]!=src[:320]:
  cfg[1113:1433]=src[:320]
  if not g[9]:model_select(g,cfg,0,0)
 elif root==RGB and args[1]==30:g[1928:1958]=src[:30];sink=(bytes(src[:30]),)
 return g,cfg,sink
symbols={SELECT:'animation_select_native',DEFAULT:'animation_select_default_native',UPLOAD:'animation_upload_native',RGB:'animation_rgb_upload_native',HEADER:'animation_load_header_native'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/lighting_config_native.o'))), A/'maintainable/lighting_native.o']
bind={'stock_game':G,'stock_config':CFG,'stock_first_bank':CFG+1113,'stock_output_grb':G+1928,'stock_memcpy':COPY,'stock_memcmp':CMP,'stock_submit':SINK,**{v:k for k,v in symbols.items()}}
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
  comparisons.append(dict(root=hex(a),symbol=name,compiler_size=len(blob),stock_size=n,direct_exact=blob==st,compiled_sha256=digest(blob),relocations=rr))
assert set(programs)==set(symbols)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;origrom=b.rom_helper;capture=[];rom=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SINK:
  capture.append(bytes(M.getbyte(G+1928+i)for i in range(30)));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t in (CMP,COPY):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=boundary;b.rom_helper=rom_abi
results=collections.Counter();paths_union=collections.defaultdict(set);mismatch=[];cases=[]
def check(root,args,g,cfg,src,case):
 i=len(cases);cases.append(case);mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(src,SRC))}
 expected,exp_cfg,sink=model(g,cfg,src,root,args)
 try:
  capture.clear();rom.clear();w,wt,wr,wf=b.run(root,False,False,args,5,i,0,mem);ws=tuple(capture);wa=tuple(rom)
  capture.clear();rom.clear();q,qt,qr,qf=b.run(root,True,True,args,5,i,0,mem);qs=tuple(capture);qa=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;return
 vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)));cc=bytes(vis[CFG+j]for j in range(len(cfg)))
 if gg!=bytes(expected) or cc!=bytes(exp_cfg) or ws!=sink:mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],cfg_diff=[k for k,(x,y)in enumerate(zip(cc,exp_cfg))if x!=y]));return
 results[hex(root)+' stock model matched']+=1
 if q!=w or qs!=ws:mismatch.append(dict(case=case,kind='compiled observable',stock=w,compiled=q));return
 results[hex(root)+' compiled observable matched']+=1
 if wa!=qa:mismatch.append(dict(case=case,kind='ROM ABI mismatch',stock=wa,compiled=qa));return
 results[hex(root)+' compiled full ABI matched']+=1;paths_union[root].update(p for f,p in wf)
def seed(phase,bank):
 g=bytearray(rng.randbytes(5100));cfg=bytearray(rng.randbytes(8153));src=bytearray(rng.randbytes(320));g[9]=bank&255;g[280]=0
 struct.pack_into('<I',g,1964,phase)
 for k in range(22):
  p=1113+k*320;cfg[p+3]=k%10;cfg[p+4]=9;cfg[p+5]=(k+1)%256;cfg[p+6]=k*4
 return g,cfg,src
for bank,mode,phase,same in itertools.product(range(24),(0,1,2),(0,1,2),(False,True)):
 g,cfg,src=seed(phase,bank if same else (bank+1)%22)
 if same and bank==0:g[4677:4997]=cfg[1113:1433]
 check(SELECT,(bank,mode),g,cfg,src,dict(root=hex(SELECT),bank=bank,mode=mode,phase=phase,same=same))
# Bank zero same ID but new data; noncanonical wide input probe of existing low-byte guard.
for bank,phase in itertools.product((0,256,257,277,278),(0,1,2)):
 g,cfg,src=seed(phase,0);g[4677:4997]=cfg[1113:1433];g[4677]^=1
 check(SELECT,(bank,0),g,cfg,src,dict(root=hex(SELECT),bank=bank,phase=phase,changed=True))
for phase,bank,length,same in itertools.product((0,1,2),(0,5),(0,319,320,321),(False,True)):
 g,cfg,src=seed(phase,bank);g[4677:4997]=cfg[1113:1433]
 if same:src[:]=cfg[1113:1433]
 else:src[:]=cfg[1113:1433];src[17]^=1
 check(UPLOAD,(SRC,length),g,cfg,src,dict(root=hex(UPLOAD),phase=phase,bank=bank,length=length,same=same))
for bank,phase in itertools.product((0,1,21,22),(0,1,2)):
 g,cfg,src=seed(phase,5);check(DEFAULT,(bank,),g,cfg,src,dict(root=hex(DEFAULT),bank=bank,phase=phase))
for i,length in enumerate((0,1,29,30,31,255,65535)):
 g,cfg,src=seed(i%3,5);check(RGB,(SRC,length),g,cfg,src,dict(root=hex(RGB),length=length))
report=dict(candidate='source-only natural C module',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),stock_total_bytes=sum(x['stock_size']for x in comparisons),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths_union.items()},distinct_stock_path_union=len(set.union(set(),*paths_union.values())),mismatches=mismatch,cases=cases,not_actual_lighting=True,excluded_dma=hex(SINK))
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-lighting-config-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
