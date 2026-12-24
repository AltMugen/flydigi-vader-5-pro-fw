#!/usr/bin/env python3
"""Actual natural C lighting configuration versus independent state/ABI model.
All writes synthetic; observe exact ROM call arguments and stop before DMA."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess,inspect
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
ROOT=0x1e042fc;S=0x600500;F=0x600600;BUF=0x601000
symbols={ROOT:'chunk_native',SELECT:'animation_select_native',DEFAULT:'animation_select_default_native',UPLOAD:'animation_upload_native',RGB:'animation_rgb_upload_native',HEADER:'animation_load_header_native'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/chunk_native.o'))), A/'maintainable/refactor/lighting_config_abi.o', A/'maintainable/lighting_native.o']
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
source=inspect.getsource(b.execute)
old="            elif k[0] in ('swi','rep','table','callreg','nop'):raise Refusal('control '+k[0])"
new="""            elif k[0]=='callreg':
                t=R[k[1]]
                if root!=0x1e042fc or t!=0x1e04824 or R[0]!=0x601000 or R[1]>400:
                    raise Refusal('unproved chunk callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1
exec(source.replace(old,new),b.__dict__)
original=b.execute;origrom=b.rom_helper;capture=[];rom=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==UPLOAD:capture.append((root,R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1]))))
 if root==SINK:
  capture.append(bytes(M.getbyte(G+1928+i)for i in range(30)));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t in (CMP,COPY):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=boundary;b.rom_helper=rom_abi
results=collections.Counter();paths_union=set();mismatch=[];cases=[]
for i,(cap,used,n,seq,expected,total,bank,phase,enabled) in enumerate(itertools.product(
 (320,),(0,296,319,320),(0,1,24,25),(0,1),(0,1),(1,3),(0,5),(0,1),(True,))):
 # 512 distinct bounded cases, including exact 320-byte callback and invalid ranges.
 g=bytearray(rng.randbytes(5100));cfg=bytearray(rng.randbytes(8153));g[9]=bank
 struct.pack_into('<I',g,1964,phase)
 buf=bytearray(rng.randbytes(344));state=bytearray(rng.randbytes(16))
 struct.pack_into('<IHB',state,0,BUF,cap,expected);struct.pack_into('<H',state,8,used);struct.pack_into('<I',state,12,UPLOAD)
 frame=bytes((seq,total,n))+rng.randbytes(24)
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(buf,BUF)),**dict(enumerate(state,S)),**dict(enumerate(frame,F))}
 eg=bytearray(g);ec=bytearray(cfg);eb=bytearray(buf);es=bytearray(state);ret=1;callbacks=[];expected_rom=[]
 if not 1<=n<=24 or seq!=expected or used+n>cap:
  es[6]=0;struct.pack_into('<H',es,8,0)
 else:
  es[6]=(seq+1)&255;struct.pack_into('<H',es,8,used+n);eb[used:used+n]=frame[3:3+n];ret=2
  expected_rom.append((COPY,BUF+used,F+3,n))
  if es[6]>=total:
   callbacks.append((UPLOAD,BUF,used+n,bytes(eb[:used+n])))
   eg,ec,_=model(g,cfg,eb,UPLOAD,(BUF,used+n))
   es[6]=0;struct.pack_into('<H',es,8,0);ret=3
   if used+n==320:
    expected_rom.append((CMP,CFG+1113,BUF,320))
    if cfg[1113:1433]!=eb[:320]:
     expected_rom.append((COPY,CFG+1113,BUF,320))
     if bank==0:
      expected_rom.append((CMP,G+4677,CFG+1113,320))
      if phase!=1:expected_rom.append((COPY,G+4677,CFG+1113,320))
 case=dict(i=i,capacity=cap,used=used,count=n,seq=seq,expected=expected,total=total,bank=bank,phase=phase,ret=ret)
 cases.append(case)
 try:
  capture.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(S,F),5,i,1,mem);ws=tuple(capture);wa=tuple(rom)
  capture.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(S,F),5,i,1,mem);qs=tuple(capture);qa=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1])
 if w[0]!=(ret,) or any(bytes(vis[a+j]for j in range(len(model)))!=bytes(model) for a,model in ((G,eg),(CFG,ec),(BUF,eb),(S,es))) or ws!=tuple(callbacks) or wa!=tuple(expected_rom):
  mismatch.append(dict(case=case,kind='stock/model',stock_return=w[0],stock_abi=wa,expected_abi=expected_rom));continue
 if q!=w or qs!=ws or qa!=wa:
  mismatch.append(dict(case=case,kind='compiled observable',stock_return=w[0],compiled_return=q[0],stock_abi=wa,compiled_abi=qa));continue
 results['matched']+=1;results['return '+str(ret)]+=1
 if ret==3 and used+n==320:results['full 320B callback']+=1
 paths_union.update(p for f,p in wf)
report=dict(candidate='source-only natural C chunk callback',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths_union),mismatches=mismatch,cases=cases,not_actual_lighting=True,only_callback=hex(UPLOAD))
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-chunk-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
