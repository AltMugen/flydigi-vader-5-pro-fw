#!/usr/bin/env python3
"""Actual natural C XInput packet + submit gate; compare original, independent
wire model, and exact argument/payload at transport entry. Never execute USB."""
import pathlib,sys,os,json,random,collections,struct,itertools,re,subprocess
A=pathlib.Path(__file__).parent;M=A.parent;D=M.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
ROOT=0x1e05088;SUBMIT=0x1e05068;SINK=0x1e00e6a;COPY=0x1127a8;G=0x7310;rng=random.Random(ROOT)
button=b.a.read(0x1e14466,12);dpad=struct.unpack('<8I',b.a.read(0x1e164a0,32))
def model(g,bits,d,axes,tr):
 out=bytearray(g);mask=0
 for i,v in enumerate(button):
  if bits&(1<<i):mask|=1<<v
 p=bytearray(20);p[1]=20;p[2]=(mask|(dpad[d]if 0<=d<=7 else 0))&255;p[3]=((mask>>8)|((bits>>14)&12))&255;p[4:6]=bytes(tr)
 for i,v in enumerate(axes):struct.pack_into('<H',p,6+2*i,v^0x8000)
 changed=out[1500:1520]!=p;out[1692:1712]=out[1628:1648]=p
 before=struct.unpack_from('<I',out,332)[0];struct.pack_into('<I',out,332,(before&~0x8000)|(0x8000 if changed else 0))
 if changed:out[1500:1520]=p
 send=changed and out[96]!=1 and bool(out[224]&1)
 return out,bytes(p),changed,send
symbols={ROOT:'xinput_report_native',SUBMIT:'xinput_submit_native',0x1e3f200:'put_le16'}
objpath=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/xinput_native.o')));obj=Elf(str(objpath),objpath.read_bytes())
bind={'stock_game':G,'stock_xinput_button_table':0x1e14466,'stock_xinput_dpad_table':0x1e164a0,'stock_memcpy':COPY,'stock_transport':SINK,**{v:k for k,v in symbols.items()}}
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
 if a in (ROOT,SUBMIT):
  n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n);r.update(stock_size=n,direct_exact=blob==st)
 comparisons.append(r)
base=b.bodies
def compiled_provider(root,compiled):
 if compiled and root in programs:return programs[root]
 return base(root,compiled)
b.bodies=compiled_provider
original=b.execute;origrom=b.rom_helper;sink=[];sub=[];rom=[]
def boundary(root,compiled,closure,R,M,budget,trace,footprint,depth=0):
 if root==SUBMIT:sub.append(tuple(R[:2]))
 if root==SINK:
  # No transport implementation or simulated status. Observe memory and stop
  # at exact call boundary; return unused by outer report builder.
  assert R[1]==20;sink.append((R[0],R[1],bytes(M.getbyte(R[0]+i)for i in range(R[1])).hex()));return
 return original(root,compiled,closure,R,M,budget,trace,footprint,depth)
def rom_abi(t,R,M,budget):
 if t==COPY:rom.append((t,*R[:3]))
 return origrom(t,R,M,budget)
b.execute=boundary;b.rom_helper=rom_abi
fixtures=[]
for i,bits in enumerate((0,*[1<<i for i in range(12)],0xfff,0x10000,0x20000,0xffffffff)):
 for d in (i%8,8,255):fixtures.append((bits,d,(0,0x8000,0xffff,0x7fff),(0,255)))
for d in range(8):fixtures.append((rng.getrandbits(32),d,(0x1234,0xabcd,0x7fff,0x8001),(127,128)))
for _ in range(5):fixtures.append((rng.getrandbits(32),rng.randrange(256),tuple(rng.randrange(65536)for _ in range(4)),(rng.randrange(256),rng.randrange(256))))
assert len(fixtures)==64
results=collections.Counter();paths_union=set();mismatch=[];cases=[]
for i,(bits,d,axes,tr)in enumerate(fixtures):
 for same,mode,gate in itertools.product((False,True),(0,1,2),(0,1)):
  g=bytearray(rng.randbytes(1800));g[96]=mode;g[224]=gate;g[11]=d;g[12:14]=bytes(tr);struct.pack_into('<I',g,288,bits);struct.pack_into('<4H',g,650,*axes)
  _,p,_,_=model(g,bits,d,axes,tr);g[1500:1520]=p if same else bytes([p[0]^255])+p[1:]
  expected,p,changed,send=model(g,bits,d,axes,tr);mem=dict(enumerate(g,G));case=dict(i=i,same=same,mode=mode,gate=gate,want_send=send);cases.append(case)
  try:
   sink.clear();sub.clear();rom.clear();w,wt,wr,wf=b.run(ROOT,False,False,(),5,len(cases),0,mem);ws=tuple(sink);wa=tuple(sub);wx=tuple(rom)
   sink.clear();sub.clear();rom.clear();q,qt,qr,qf=b.run(ROOT,True,True,(),5,len(cases),0,mem);qs=tuple(sink);qa=tuple(sub);qx=tuple(rom)
  except (b.Refusal,ValueError,TypeError,AssertionError,ZeroDivisionError,IndexError)as ex:results['refusal:'+str(ex)]+=1;continue
  vis=dict(mem);vis.update(w[1]);gg=bytes(vis[G+j]for j in range(len(g)));want_sink=((G+1628,20,p.hex()),)if send else ();want_sub=((G+1628,20),)if changed else ()
  if gg!=bytes(expected)or ws!=want_sink or wa!=want_sub:mismatch.append(dict(case=case,kind='stock/model',state_diff=[k for k,(x,y)in enumerate(zip(gg,expected))if x!=y],sink=ws,sub=wa));continue
  results['stock independent model pass']+=1
  if q!=w:mismatch.append(dict(case=case,kind='compiled observable',stock=w,compiled=q));continue
  results['compiled observable match']+=1
  if ws!=qs or wa!=qa or wx!=qx:mismatch.append(dict(case=case,kind='ABI mismatch',stock_sink=ws,compiled_sink=qs,stock_sub=wa,compiled_sub=qa,stock_rom=wx,compiled_rom=qx));continue
  results['compiled full tracked ABI match']+=1;results['actual transport boundary' if send else 'no transport']+=1;paths_union.update(p for f,p in wf)
report=dict(candidate='source-only natural C XInput report + submit gate',compiler_comparisons=comparisons,compiled_total_bytes=sum(x['compiler_size']for x in comparisons),tests=len(cases),results=results,distinct_stock_path_union=len(paths_union),mismatches=mismatch,cases=cases,not_actual_usb=True,transport_not_executed=hex(SINK))
pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-xinput-differential.json'))).write_text(json.dumps(report,indent=2));print({k:v if k not in ('mismatches','cases','compiler_comparisons')else len(v)for k,v in report.items()});print(mismatch[:3])
