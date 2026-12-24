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
CHUNK=0x1e042fc;ROOT=0x1e0436e;CHECK=0x1e03eca;REPLY=0x1e041e0;F=0x600600
symbols={CHUNK:'chunk_native',ROOT:'chunk_route_native',CHECK:'display_checksum_native',SELECT:'animation_select_native',DEFAULT:'animation_select_default_native',UPLOAD:'animation_upload_native',RGB:'animation_rgb_upload_native',HEADER:'animation_load_header_native'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/chunk_route_native.o'))), A/'maintainable/chunk_native.o', A/'maintainable/display_routing_native.o', A/'maintainable/refactor/lighting_config_abi.o', A/'maintainable/lighting_native.o']
bind={'stock_game':G,'stock_config':CFG,'stock_first_bank':CFG+1113,'stock_output_grb':G+1928,'stock_memcpy':COPY,'stock_memcmp':CMP,'stock_submit':SINK,'stock_reply_status':REPLY,**{v:k for k,v in symbols.items()}}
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
                if root!=0x1e042fc or (t,R[0]) not in ((0x1e04824,0x6a4c),(0x1e04910,0x6bdc)) or R[1]>400:
                    raise Refusal('unproved chunk callback')
                trace.append(t);execute(t,compiled and closure,closure,R,M,budget,trace,footprint,depth+1)
            elif k[0] in ('swi','rep','table','nop'):raise Refusal('control '+k[0])"""
assert source.count(old)==1
exec(source.replace(old,new),b.__dict__)
original=b.execute;origrom=b.rom_helper;capture=[];rom=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root in (UPLOAD,RGB):capture.append((root,R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1]))))
 if root==REPLY:capture.append((root,R[0],R[1]))
 if root==CHECK and M.stack(R[0]):capture.append((root,bytes(M.getbyte(R[0]+i)for i in range(29))))
 if root==SINK:
  capture.append(bytes(M.getbyte(G+1928+i)for i in range(30)));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t in (CMP,COPY) and not any(M.stack(v) for v in R[:2]):rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=boundary;b.rom_helper=rom_abi
results=collections.Counter();paths_union=set();mismatch=[];cases=[]
fixtures=list(itertools.product((0x31,0x33),(0,1),(0,1),(0,1,24,25),(0,1),(0,1)))
fixtures+= [(cmd,1,1,24,0,bad) for cmd in (0x31,0x33) for bad in (2,3,4,5,6)]
for i,(cmd,seq,expected,n,final,bad) in enumerate(fixtures):
 cap,ptr,off,cb,full=(400,0x6a4c,60,UPLOAD,320) if cmd==0x31 else (100,0x6bdc,76,RGB,30)
 used=full-n if final and n<=24 else 1
 g=bytearray(rng.randbytes(7452));cfg=bytearray(rng.randbytes(8153));g[9]=i%2*5;g[276:280]=bytes(4)
 struct.pack_into('<I',g,1964,i%2)
 buf=bytearray(rng.randbytes(568));which=ptr-0x6a4c
 struct.pack_into('<IHB',cfg,off,ptr,cap,expected);struct.pack_into('<H',cfg,off+8,used);struct.pack_into('<I',cfg,off+12,cb)
 f=bytearray(rng.randbytes(32));f[:7]=bytes((0x5a,0xa5,cmd,32,seq,seq+1 if final else 255,n));f[31]=sum(f[2:31])&255
 length=31 if bad==5 else 32
 if bad==1:f[31]^=1
 if bad==2:f[0]^=1
 if bad==3:f[1]^=1
 if bad==4:f[3]^=1
 if bad==6:f[2]=0xee;f[31]=sum(f[2:31])&255
 mem={**dict(enumerate(g,G)),**dict(enumerate(cfg,CFG)),**dict(enumerate(buf,0x6a4c)),**dict(enumerate(f,F))}
 eg=bytearray(g);ec=bytearray(cfg);eb=bytearray(buf);callbacks=[];expected_rom=[];reply=None
 if not bad:
  if not 1<=n<=24 or seq!=expected:
   ec[off+6]=0;struct.pack_into('<H',ec,off+8,0);reply=255
  else:
   ec[off+6]=seq+1;struct.pack_into('<H',ec,off+8,used+n);eb[which+used:which+used+n]=f[7:7+n];reply=seq
   if final:
    data=eb[which:which+used+n];callbacks.append((cb,ptr,len(data),bytes(data)))
    eg,ec,sink=model(g,ec,data,cb,(ptr,len(data)));callbacks.extend(sink)
    ec[off+6]=0;struct.pack_into('<H',ec,off+8,0)
  callbacks.append((REPLY,cmd,reply))
 case=dict(i=i,cmd=cmd,seq=seq,expected=expected,n=n,final=final,bad=bad,reply=reply);cases.append(case)
 try:
  capture.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(F,length),5,i,0,mem);ws=tuple(capture);wa=tuple(rom)
  capture.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(F,length),5,i,0,mem);qs=tuple(capture);qa=tuple(rom)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
 vis=dict(mem);vis.update(w[1])
 # local checksum payload is normalized for independent model; compare it in full between both actual executors.
 filtered=tuple(v for v in ws if not (isinstance(v,tuple) and v[0]==CHECK))
 if any(bytes(vis[a+j]for j in range(len(model)))!=bytes(model) for a,model in ((G,eg),(CFG,ec),(0x6a4c,eb))) or filtered!=tuple(callbacks):
  mismatch.append(dict(case=case,kind='stock/model',stock_callbacks=repr(filtered),expected_callbacks=repr(callbacks)));continue
 if q!=w or qs!=ws or qa!=wa:
  mismatch.append(dict(case=case,kind='compiled observable',stock_callbacks=repr(ws),compiled_callbacks=repr(qs),stock_abi=repr(wa),compiled_abi=repr(qa)));continue
 results['matched']+=1;results['bad frame' if bad else 'valid frame']+=1
 if not bad and reply!=255 and final:results['complete '+hex(cmd)]+=1
 paths_union.update(p for f,p in wf)
report=dict(candidate='source-only natural C scoped chunk route',compiler_comparisons=comparisons,tests=len(cases),results=results,distinct_stock_path_union=len(paths_union),mismatches=mismatch,cases=cases,not_actual_lighting=True,scoped_commands=[49,51])
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-chunk-route-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
if results['matched']!=len(cases):raise SystemExit(1)
