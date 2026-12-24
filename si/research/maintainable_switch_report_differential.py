#!/usr/bin/env python3
"""Actual natural C Switch report30/31, independent frame/CRC model.
Allocation/free and USB/BT transport are synthetic boundary observations only."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
G=0x7310;BUF=0x600100;R30=0x1e0724a;R31=0x1e058a2;HEADER=0x1e0518e;PACK=0x1e057f0;SUBMIT=0x1e05068
ALLOC=0x1e2e53e;FREE=0x1e2e340;BT=0x1e17e94;USB=0x1e00e6a;TEMPLATE=0x1e153ac;CRC_TABLE=0x1e15cc5;rng=random.Random(R30)
template=b.a.read(TEMPLATE,49)
def crc8(data):
 crc=0
 for v in data:
  crc^=v
  for _ in range(8):crc=((crc<<1)^(7 if crc&128 else 0))&255
 return crc
assert b.a.read(CRC_TABLE,256)==bytes(crc8(bytes((i,)))for i in range(256))
expected_template=bytearray(49);expected_template[0]=0x30;expected_template[12]=9
# Exact stock template byte0 is overwritten by report ID; verify all remaining
# bytes against independent recovered semantic description.
assert template[12:]==bytes(expected_template[12:]),template.hex()
def model(g,buf,root):
 out=bytearray(g);pkt=bytearray(buf);n=49 if root==R30 else 362
 pkt[:10]=bytes((2,g[88],32))+struct.pack('<HH',n+5,n+1)+bytes((g[184],g[185],0xa1))
 pkt[10:59]=template
 if root==R30:out[122]=49
 pkt[11]=g[124];pkt[12]=g[125];pkt[13:22]=g[789:798]
 if g[516]:
  pkt[14]|=128
  if g[53]==1:pkt[12]|=16
 if root==R31 or g[129]:
  hist=struct.unpack_from('<18H',g,578);struct.pack_into('<18H',pkt,23,*(hist[3*a+s]for s in range(3)for a in range(6)))
 calls=[(ALLOC,100 if root==R30 else 400)]
 if root==R30 and g[520]:
  pkt[59:74]=bytes(15);pkt[10]=0x30;calls.append((SUBMIT,BUF+10,64))
  if g[96]!=1 and g[224]&1:calls.append((USB,BUF+10,64,bytes(pkt[10:74]).hex()))
 elif root==R30:
  pkt[10]=0x30;calls.append((BT,BUF+1,58,bytes(pkt[1:59]).hex()))
  v=struct.unpack_from('<I',out,452)[0];struct.pack_into('<I',out,452,(v+1)&0xffffffff)
 else:
  pkt[59:371]=g[4364:4676];pkt[371]=crc8(pkt[59:371]);pkt[10]=0x31
  calls.append((BT,BUF+1,371,bytes(pkt[1:372]).hex()))
  v=struct.unpack_from('<I',out,452)[0];struct.pack_into('<I',out,452,(v+1)&0xffffffff);struct.pack_into('<I',out,364,30)
 calls.append((FREE,BUF,bytes(pkt[:100 if root==R30 else 400]).hex()))
 return out,pkt,calls
symbols={R30:'switch_report30_native',R31:'switch_report31_native',HEADER:'switch_header_native',PACK:'companion_switch_imu_pack',SUBMIT:'xinput_submit_native',0x1e3f600:'copy_template',0x1e3f700:'fill_status',0x1e3f800:'increment_bt_count',0x1e3f900:'le16'}
paths=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/switch_report_native.o'))),A/'maintainable/refactor/companion_input_refactor.o',A/'maintainable/xinput_native.o']
bind={'stock_game':G,'stock_switch_template':TEMPLATE,'stock_crc8_table':CRC_TABLE,'stock_alloc':ALLOC,'stock_free':FREE,'stock_bt_send':BT,'stock_transport':USB,**{v:k for k,v in symbols.items()}}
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
  assert 0 in by[name];assert a not in programs;programs[a]=b.Program(blob,a,0,by[name],{})
  r=dict(root=hex(a),symbol=name,compiler_size=len(blob),compiled_sha256=digest(blob),relocations=rr)
  if a in (R30,R31,HEADER,PACK,SUBMIT):
   n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n);r.update(stock_size=n,direct_exact=blob==st)
  comparisons.append(r)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;capture=[];allocated=None
def observer(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 global allocated
 if root==ALLOC:
  assert allocated is None and R[0]in (100,400)
  allocated=R[0];capture.append((ALLOC,R[0]));R[0]=BUF;return
 if root==FREE:
  assert allocated and R[0]==BUF
  capture.append((FREE,R[0],bytes(M.getbyte(BUF+i)for i in range(allocated)).hex()));allocated=None;return
 if root==SUBMIT:capture.append((SUBMIT,*R[:2]))
 if root in (BT,USB):
  assert allocated and BUF<=R[0]<BUF+allocated and 0<R[1]<=allocated-(R[0]-BUF)
  capture.append((root,R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1])).hex()));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
b.execute=observer
results=collections.Counter();paths_union=collections.defaultdict(set);mismatch=[];cases=[]
def run_report(root,compiled,mem,seed):
 # Two bounded 312-byte software loops in extended report exceed generic
 # 3000-operation limit, so use a separately explicit 32000-step bound (includes the bitwise CRC refactor) here.
 R=b.Registers([0x5a5a0000+i for i in range(16)]+[b.d.SP])
 M=b.Mem(5,seed,mem);trace=[];footprint=set()
 b.execute(root,compiled,compiled,R,M,[32000],trace,footprint)
 return ((),M.diff(),tuple(R[4:17])),trace,len(M.reads),footprint

def check(root,g,buf,case):
 global allocated
 i=len(cases);cases.append(case);mem={**dict(enumerate(g,G)),**dict(enumerate(buf,BUF))};exp,pkt,want=model(g,buf,root)
 try:
  capture.clear();allocated=None;w,wt,wr,wf=run_report(root,False,mem,i);assert allocated is None;wa=tuple(capture)
  capture.clear();allocated=None;q,qt,qr,qf=run_report(root,True,mem,i);assert allocated is None;qa=tuple(capture)
 except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results[hex(root)+' refusal:'+str(ex)]+=1;return
 actual=dict(mem);actual.update(w[1]);gg=bytes(actual[G+j]for j in range(len(g)));bb=bytes(actual[BUF+j]for j in range(len(buf)))
 if gg!=bytes(exp) or bb!=bytes(pkt)or wa!=tuple(want):mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,exp))if x!=y],packet_diff=[k for k,(x,y)in enumerate(zip(bb,pkt))if x!=y],stock_calls=wa,want_calls=want));return
 results[hex(root)+' stock model matched']+=1
 if q!=w or qa!=wa:mismatch.append(dict(case=case,kind='compiled observable or ABI',stock=w,compiled=q,stock_calls=wa,compiled_calls=qa));return
 results[hex(root)+' compiled full ABI matched']+=1;paths_union[root].update(p for f,p in wf)
 for c in wa:
  if c[0] in (USB,BT):results['USB boundary'if c[0]==USB else 'BT boundary']+=1
for imu,flag,extra,route,mode,link in itertools.product((0,1),(0,1),(0,1,2),(0,1),(0,1),(0,1)):
 g=bytearray(rng.randbytes(5000));buf=rng.randbytes(400);g[129]=imu;g[516]=flag;g[53]=extra;g[520]=route;g[96]=mode;g[224]=link
 struct.pack_into('<I',g,452,0xffffffff if extra==2 else rng.getrandbits(32))
 check(R30,g,buf,dict(root=hex(R30),imu=imu,flag=flag,extra=extra,route=route,mode=mode,link=link))
for flag,extra,supplement in itertools.product((0,1),(0,1,2),range(4)):
 g=bytearray(rng.randbytes(5000));buf=rng.randbytes(400);g[516]=flag;g[53]=extra;g[129]=supplement&1
 if supplement==0:g[4364:4676]=bytes(312)
 elif supplement==1:g[4364:4676]=bytes([255])*312
 elif supplement==2:g[4364:4676]=bytes((i&255 for i in range(312)))
 struct.pack_into('<I',g,452,0xffffffff if extra==2 else rng.getrandbits(32))
 check(R31,g,buf,dict(root=hex(R31),flag=flag,extra=extra,supplement=supplement))
report=dict(candidate='source-only natural C Switch report30/31',compiler_comparisons=comparisons,compiled_new_bytes=sum(x['compiler_size']for x in comparisons if x['root'] not in (hex(PACK),hex(SUBMIT))),tests=len(cases),results=results,per_root_stock_path_union={hex(a):len(p)for a,p in paths_union.items()},distinct_stock_path_union=len(set.union(set(),*paths_union.values())),mismatches=mismatch,cases=cases,not_actual_transport=True,allocator_fixture_only=True)
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-switch-report-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
