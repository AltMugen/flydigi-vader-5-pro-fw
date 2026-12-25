"""Offline PI32v2 IRQ primitive oracle; actual original/candidate instructions.
No asynchronous IRQ dispatch, timing or physical CPU access. Only the exact
two local IRQ routines may execute CLI/STI, with explicit synthetic ICFG and
ordered architectural trace and actual RAM depth visible to callers.
"""
import json,pathlib,re,inspect,subprocess,functools,sys,os
A=pathlib.Path(__file__).resolve().parent
sys.path.insert(0,str(A.parent/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1'
import batch66 as b
from pi32 import Elf,relocate
IRQ={0xd5e:'local_irq_disable_native',0xd70:'local_irq_enable_native'}
ADDR=72036
def install():
    olddecode=b.decode
    @functools.lru_cache(maxsize=131072)
    def decode(blob,off):
        try:return olddecode(blob,off)
        except b.Refusal as ex:
            if str(ex) not in ('special/control cli','special/control sti','special/control csync'):raise
            i,v,n,s=b.d.dec.decode(blob,off)
            if s not in ('cli','sti','csync') or n!=2:raise b.Refusal('unproved IRQ primitive')
            return i.id,v,n,s,False
    b.decode=decode
    # Fresh independent interpreter, execution of both complete instruction
    # sequences, with CLI/STI allowed only in named original/compiled providers.
    source=inspect.getsource(b.execute)
    point='            direct=regop(s,R)'
    assert source.count(point)==1
    source=source.replace(point,'''            if s=='csync':
                if root!=0x2648:raise Refusal('unqualified architecture sync')
                M.irq_trace.append(('csync',M.icfg,read(M,72036,4)))
                pc=nxt;continue
            if s in ('cli','sti'):
                if root not in (0xd5e,0xd70) or (root==0xd5e)!=(s=='cli'):raise Refusal('unapproved IRQ architecture instruction')
                previous=M.icfg
                M.icfg=(previous & ~0x200) if s=='cli' else (previous | 0x200)
                M.irq_trace.append((s,previous,M.icfg,read(M,72036,4)))
                pc=nxt;continue
'''+point)
    exec(compile(source,'irq_arch_scope','exec'),b.__dict__)
    class Mem(b.Mem):
        def ram(self,k):
            # Independently recovered scheduler RAM globals; no physical
            # peripheral access and no broad low executable mapping.
            return any(a<=k<a+4 for a in (10472,10484,10496,10500,71324,72036))or super().ram(k)
        def __init__(self,mode,seed,override={}):
            super().__init__(mode,seed,override)
            self.icfg=(0x81203400 ^ (seed*2654435761))&0xffffffff
            self.irq_trace=[]
    def run(root,compiled,closure,args,mode,seed,ret,override={},poison=0x5a5a0000):
        R=b.Registers(list(args)+[poison+i for i in range(len(args),16)]+[b.d.SP])
        M=Mem(mode,seed,override);trace=[];footprint=set()
        b.execute(root,compiled,closure,R,M,[3000],trace,footprint)
        return (tuple(R[:ret]),M.diff(),tuple(R[4:17]),M.icfg,tuple(M.irq_trace)),trace,len(M.reads),footprint
    b.run=run
    path=A/'typed-irq-model/irq_native.o';obj=Elf(str(path),path.read_bytes())
    allowed={};active=None
    for line in subprocess.check_output([b.OBJDUMP,'-d',str(path)],text=True).splitlines():
        if line.startswith('Disassembly of section '):
            active=line.removeprefix('Disassembly of section .text.').removesuffix(':');allowed[active]=set();continue
        if active and (m:=re.match(r'^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$',line)):allowed[active].add(int(m[1],16))
    programs={}
    for root,name in IRQ.items():
        blob,_=relocate(obj,obj.one(name),root,lambda t:(_ for _ in ()).throw(b.Refusal('unexpected IRQ relocation')))
        programs[root]=b.Program(blob,root,0,allowed[name],{})
    return programs
def check():
    programs=install();old=b.bodies
    b.bodies=lambda a,c:programs[a]if c and a in programs else old(a,c)
    import random
    r=random.Random(0xd70);matches=0;counts={};paths=set()
    for root in IRQ:
        for i,depth in enumerate([0,1,2,0xffffffff,0x80000000,0x7fffffff,0x80000001]+[r.getrandbits(32)for _ in range(249)]):
            fixture={ADDR+j:(depth>>(8*j))&255 for j in range(4)}
            stock,_,_,wf=b.run(root,False,True,(),5,i,0,fixture)
            compiled,*_=b.run(root,True,True,(),5,i,0,fixture)
            expected=(depth+(1 if root==0xd5e else -1))&0xffffffff
            flag=(0x81203400 ^ (i*2654435761))&0xffffffff
            final=(flag&~0x200)if root==0xd5e else (flag|0x200)if expected==0 else flag
            # Explicit third independent mathematical state, including
            # expected depth byte delta and ordered ICFG transition.
            delta={ADDR+j:(expected>>(8*j))&255 for j in range(4)if ((depth>>(8*j))&255)!=((expected>>(8*j))&255)}
            trace=(('cli',flag,final,depth),)if root==0xd5e else (('sti',flag,final,expected),)if expected==0 else ()
            assert stock==compiled and stock[1]==delta and stock[3:]==(final,trace),(hex(root),hex(depth),stock,compiled,delta,final,trace)
            matches+=1;paths.update(a for f,a in wf if f==root)
        counts[hex(root)]={'stock_bytes':len(old(root,False).blob),'candidate_bytes':len(programs[root].blob),'exact':old(root,False).blob==programs[root].blob}
    report=dict(matches=matches,mismatches=0,addresses=sorted(paths),roots=counts,scope='actual stock/candidate entire leaf instructions, synthetic ICFG and depth, no physical IRQ',erratum='PASS43 signed depth gate was wrong: stock bgt.ri unsigned; STI iff decremented depth is zero')
    (A/'typed-irq-model/report.json').write_text(json.dumps(report,indent=2));print(report)
if __name__=='__main__':check()
