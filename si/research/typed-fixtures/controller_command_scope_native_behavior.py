"""Bounded RAM-only command table subset and explicit response argument intent.
Stop before any actual callback. No device, protocol transmission or storage."""
import pathlib,sys,os,json,re,subprocess,itertools,random,collections,inspect
A=pathlib.Path(__file__).resolve().parent;sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
from pi32 import Elf,relocate,digest
D=A/'typed-controller-pass221';ROOT=0x1e206d4;LE16=0x1e0e5f4;LE24=0x1e0eebe;S=20192;C=19800;FMT=31540596;DATA=0x600100;OUT=0x600200;STRLEN=0x1127c0
roots={'native_command_scope':ROOT,'native_command_le16':LE16,'native_command_le24':LE24};bind=roots|{'command_state':S,'command_config':C,'command_formats':FMT,'memcpy':0x1127a8,'native_command_strlen':STRLEN};programs={};meta={};stock={};P=D/'controller_command_scope_native.o';E=Elf(str(P),P.read_bytes());allowed={};active=None
for line in subprocess.check_output([b.OBJDUMP,'-d',str(P)],text=True).splitlines():
 if line.startswith('Disassembly of section '):active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
 if active and(m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
for sym,addr in roots.items():
 blob,rr=relocate(E,E.one(sym),addr,lambda z:(bind[z.name],'actual ROM or verified RAM/static format'));programs[addr]=b.Program(blob,addr,0,allowed[sym],{});inst=b.a.inst[addr];lo=min(p for p,n,t in inst);hi=max(p+n for p,n,t in inst);stock[addr]=b.Program(b.a.read(lo,hi-lo),lo,0,{p-lo for p,n,t in inst},{});meta[sym]=dict(compiled_bytes=len(blob),stock_bytes=sum(n for p,n,t in inst),relocations=rr,compiled_sha256=digest(blob))
site=0x1e206fc-ROOT;p=stock[ROOT];start=site+2;table={start+2*i:p.blob[start+2*i:start+2*i+2]for i in range(105)};assert b.d.dec.decode(p.blob,0x1e206e2-ROOT)[3].startswith('if (r1 > 104)') and all(start+2*int.from_bytes(v,'little')in p.allowed for v in table.values());p.tables[site]=table
b.bodies=lambda a,c:(programs if c else stock)[a] if a in (programs if c else stock)else (_ for _ in ()).throw(b.Refusal('unqualified command dependency '+hex(a)))
formats={0:'1',31:'12',34:'11',37:'1H',40:'13',152:'1H1',156:'122',160:'113',164:'1H2'}
assert all(b.a.read(FMT+k,16).split(bytes(1))[0].decode()==v for k,v in formats.items())
stop=[]
def boundary(pc,R,M):
 if pc not in (0x1e20a54,0x1e20a72):return False
 fmt=R[1]-FMT;assert fmt in formats and R[2]==0;fields=formats[fmt];a=R[3]if len(fields)>1 else 0;v=b.read(M,R[16],4)if len(fields)>2 else 0;stop.append((R[0],fmt,a,v));return True
b.boundary=boundary;pt='        if pc not in program.allowed:raise Refusal';src=inspect.getsource(b.execute);assert src.count(pt)==1;exec(src.replace(pt,'        if not compiled and root==0x1e206d4 and boundary(program.base+pc,R,M):return\n'+pt),b.__dict__)
oldrom=b.rom_helper
def rom(t,R,M,budget):
 if t==STRLEN:
  if R[0]!=DATA:raise b.Refusal('unqualified RAM strlen pointer')
  n=0
  while n<32 and M.getbyte(DATA+n):n+=1
  if n==32:raise b.Refusal('invalid bounded name')
  R[0]=n;R.invalid.update((1,2,3));return True
 return oldrom(t,R,M,budget)
b.rom_helper=rom
def original(args,m,n):
 R=b.Registers(list(args)+[0]*14+[b.d.SP]);M=b.Mem(5,n,m);f=set();stop.clear();b.execute(ROOT,False,True,R,M,[5000],[],f);return R[0],M.diff(),stop[:],f
rng=random.Random(2211);counts=collections.Counter();refs=collections.Counter();bad=[];paths=collections.defaultdict(set);n=0
for code,rep in itertools.product([i for i in range(3077,3182)if i not in (3092,3098,3154)]+[0,3076,3182,65535],range(16)):
 n+=1;s=bytearray(rng.randbytes(128));c=bytearray(rng.randbytes(180));data=bytearray(rng.randbytes(32));length=rep*2;data[length]=0;data[:length]=bytes(v if v else 1 for v in data[:length]);m=dict(enumerate(s,S))|dict(enumerate(c,C))|dict(enumerate(data,DATA))|dict(enumerate(rng.randbytes(12),OUT));ss=bytearray(s);cc=bytearray(c);fmt=0;a=v=0;route=1
 def get16(buf,i):return int.from_bytes(buf[i:i+2],'little')
 if code in (3077,3089,3130,3135,3181):pass
 elif code==3081:fmt=34;a=(s[0]>>1)&1
 elif code in (3082,3104,3139,3141,3143):
  shift={3082:1,3104:0,3139:2,3141:4,3143:3}[code];mask=3 if code==3141 else 1;ss[0]=(s[0]&~(mask<<shift))|((data[0]&mask)<<shift)
 elif code==3085:fmt=156
 elif code==3090:fmt=31
 elif code==3091:ss[7:8+length]=data[:length+1]
 elif code in (3093,3094,3096,3100,3102,3110):
  off={3093:72,3094:72,3096:62,3100:64,3102:68,3110:74}[code];size=4 if code in(3100,3102)else 2;ss[off:off+size]=data[:size]
  if code==3093:fmt=31;a=get16(data,0)
 elif code in (3099,3101):fmt=156;off=64 if code==3099 else 68;a=get16(s,off);v=get16(s,off+2)
 elif code==3103:fmt=34;a=s[0]&1
 elif code==3107:fmt=40;a=int.from_bytes(s[84:88],'little')
 elif code==3108:ss[84:88]=data[:3]+bytes(1)
 elif code==3109:fmt=34;a=get16(s,74)
 elif code in (3111,3112,3127):fmt=37;a=get16(data,0)
 elif code==3117:fmt=152;a=get16(data,0);v=8
 elif code in (3118,3119,3121):route=2
 elif code==3123:cc[147:155]=data[:3]+bytes(1)+data[3:7]
 elif code==3126:fmt=164;a=get16(data,0)
 elif code==3128:fmt=34;a=s[91]
 elif code==3129:fmt=160;a=s[92];v=S+88
 elif code==3142:pass
 elif code==3157:fmt=34;a=c[129]&1
 elif code==3158:cc[129]=(c[129]&~1)|(data[0]!=0)
 elif code==3160:fmt=34
 else:route=0
 delta={S+i:x for i,x in enumerate(ss)if x!=s[i]}|{C+i:x for i,x in enumerate(cc)if x!=c[i]};cdelta=delta.copy()
 if route==1:cdelta|={k:x for k,x in (b.d.write(OUT,4,FMT+fmt)|b.d.write(OUT+4,4,a)|b.d.write(OUT+8,4,v)).items()if x!=m[k]}
 try:r,o,stop_,of=original((code,DATA),m,n);cand,ct,cr,cf=b.run(ROOT,True,True,(code,DATA,OUT),5,n,1,m)
 except (b.Refusal,ValueError,TypeError,AssertionError)as ex:refs[(code,str(ex))]+=1;continue
 expected=[(code,fmt,a,v)]if route==1 else []
 if o!=delta or cand[1]!=cdelta or stop_!=expected or cand[0]!=(route,)or (route!=1 and r!=int(route==2)):
  counts[(code,'mismatch')]+=1
  if len(bad)<16:bad.append(dict(code=code,stock_match=o==delta,candidate_match=cand[1]==cdelta,stock_intent=stop_,expected_intent=expected,candidate_return=cand[0],stock_return=r,route=route))
  continue
 counts[(code,'matched')]+=1
 for owner,p in of:paths[owner].add(p)
report=dict(tests=n,counts={str(k):v for k,v in counts.items()},refusals={str(k):v for k,v in refs.items()},mismatches=bad,root_paths={hex(k):sorted(v)for k,v in paths.items()},source_objects=meta,direct_exact={},scope='105-entry table independently validated; guarded safe subset and unsupported defaults, exact RAM and original pre-submission argument intent; complex allocation/unknown external operations excluded, no actual protocol or hardware')
(D/'controller-command-scope-report.json').write_text(json.dumps(report,indent=2));print({k:v if k not in ('root_paths','mismatches','source_objects','counts')else len(v)for k,v in report.items()});print({hex(k):len(v)for k,v in paths.items()},bad[:4]);assert not bad and not refs
