// Decompile the local F5 RF image for review. Scripts never run firmware.
//@category TC32
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.data.*;
import java.util.*;
import java.nio.file.*;
import java.io.*;

public class DumpF5 extends GhidraScript {
    Map<Integer,String> roots=new TreeMap<>();
    void sig(int offset, String ret, String args) throws Exception {
        Function f=getFunctionAt(toAddr(offset));
        if(f==null)return;
        List<Variable> p=new ArrayList<>();
        for(String a:args.split(" ")) {
            if(a.isEmpty()) continue;
            String[] kv=a.split(":");
            p.add(new ParameterImpl(kv[1],dt(kv[0]),currentProgram));
        }
        f.replaceParameters(p,Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS,true,SourceType.USER_DEFINED);
        f.setReturnType(dt(ret),SourceType.USER_DEFINED);
    }
    DataType dt(String t) {
        if(t.equals("v"))return VoidDataType.dataType;
        if(t.equals("p"))return new PointerDataType(ByteDataType.dataType,4);
        if(t.equals("b"))return ByteDataType.dataType;
        if(t.equals("s"))return ShortDataType.dataType;
        return UnsignedIntegerDataType.dataType;
    }
    DataType bytes(int n) {
        return new ArrayDataType(dt("b"),n,1);
    }
    void stateTypes() throws Exception {
        // Structure definitions reflect observed accesses, not guessed fields after them.
        StructureDataType input=new StructureDataType("InputState",0);
        input.add(bytes(4),"unknown00",null);
        input.add(bytes(4),"extra04",null);
        for(String field:new String[]{"lx","ly","rx","ry"})input.add(dt("s"),field,null);
        input.add(bytes(4),"extra16",null);
        input.add(bytes(8),"unknown20",null);
        input.add(bytes(3),"extra28",null);
        input.add(bytes(2),"unknown31",null);
        input.add(dt("s"),"unknown33",null);
        input.add(dt("b"),"unknown35",null);
        input.add(dt("b"),"lt",null);
        input.add(dt("b"),"rt",null);
        input.add(bytes(2),"extra38",null);
        input.add(dt("b"),"buttons_lo",null);
        input.add(dt("b"),"buttons_hi",null);
        input.add(bytes(2),"unknown42",null);
        input.add(dt("b"),"mode",null);
        input.add(bytes(12),"tail",null);
        StructureDataType xi=new StructureDataType("XInputBuffer",0);
        for(String field:new String[]{"id","length","buttons_lo","buttons_hi","lt","rt"})
            xi.add(dt("b"),field,null);
        for(String field:new String[]{"lx","ly","rx","ry"})xi.add(bytes(2),field,null);
        xi.add(bytes(3),"extra28",null);
        xi.add(bytes(4),"extra04",null);
        xi.add(bytes(4),"extra16",null);
        xi.add(bytes(2),"extra38",null);
        xi.add(bytes(18),"tail",null);
        if(input.getLength()!=57 || xi.getLength()!=45)throw new IOException("Bad TC32 structure layout");
        createData(toAddr(0x843a28),input);
        createData(toAddr(0x8439f8),xi);
        createData(toAddr(0x842bb8),bytes(16));
        createData(toAddr(0x842be0),bytes(12));
        createData(toAddr(0x8438d0),bytes(64));
        createData(toAddr(0x84340c),bytes(20));
        createData(toAddr(0x8439b4),bytes(32));
        createData(toAddr(0x843a7c),bytes(45));
        createData(toAddr(0x84385c),bytes(20));
        createData(toAddr(0x8431fc),bytes(32));
        createData(toAddr(0x843260),bytes(8));
        createData(toAddr(0x84326c),bytes(8));
        createData(toAddr(0x842c34),bytes(36));
        createData(toAddr(0x843300),dt("u"));
        createData(toAddr(0x843304),bytes(32));
        for(int off:new int[]{0x843094,0x84389c,0x843070,0x8431f0})createData(toAddr(off),dt("u"));
    }
    public void run() throws Exception {
        Path out=Paths.get(getScriptArgs()[0]);
        Path sym=out.getParent().resolve("controller").resolve("symbols.txt");
        Memory mem=currentProgram.getMemory();
        MemoryBlock code=mem.getBlock(toAddr(0));
        code.setRead(true);code.setWrite(false);code.setExecute(true);
        MemoryBlock regs=mem.createUninitializedBlock("B80_IO",toAddr(0x800000),0x2000,false);
        regs.setVolatile(true);regs.setRead(true);regs.setWrite(true);
        MemoryBlock ram=mem.createUninitializedBlock("SRAM",toAddr(0x840000),0x4000,false);
        ram.setRead(true);ram.setWrite(true);
        for(String row:Files.readAllLines(sym)){
            String[] parts=row.trim().split("\\s+");
            if(parts.length<3)continue;
            String k=parts[parts.length-2],name=parts[parts.length-1].replace('.','_');
            int a=(int)Long.parseLong(parts[0],16);
            if(a>=0x842b00 && a<0x844000 && !name.startsWith("_")) {
                try{createLabel(toAddr(a),name,true);}catch(Exception ex){}
            }
            if(a>=0x230 && a<0x6500 && (k.equals("T") || (k.equals("t")&&parts.length==4)))
                roots.put(a,name);
        }
        for(String line:Files.readAllLines(out.getParent().getParent().resolve("ghidra-roots.txt"))){
            if(line.startsWith("#")||line.isBlank())continue;
            String[] x=line.split(" ");
            roots.put(Integer.parseInt(x[0],16),x[1]);
        }
        // Additional candidates from TC32 long calls. They are treated as hypotheses.
        for(int pc=0x230;pc<0x64fc;pc+=2){
            int x=getShort(toAddr(pc))&65535,y=getShort(toAddr(pc+2))&65535;
            if((x&0xf800)!=0x9000 || (y&0xf800)!=0x9800)continue;
            int target=pc+4+((((x&2047)^1024)-1024)<<12)+2*(y&2047);
            if(target>=0x230 && target<0x6500 && (target&3)==0)
                roots.putIfAbsent(target,String.format("sub_%04x",target));
        }
        for(Map.Entry<Integer,String> e:roots.entrySet()){
            Address a=toAddr(e.getKey());
            if(getInstructionAt(a)==null)disassemble(a);
        }
        for(Map.Entry<Integer,String> e:roots.entrySet()){
            Address a=toAddr(e.getKey());
            try {
                if(getFunctionAt(a)==null && getInstructionAt(a)!=null) createFunction(a,e.getValue());
            }catch(Exception ex){println("Skipped "+a+" "+ex);}
        }
        // PC-relative load literals reside in flash, inside or after a function.
        InstructionIterator ii=currentProgram.getListing().getInstructions(true);
        Set<Integer> pools=new TreeSet<>();
        while(ii.hasNext()){
            Instruction ins=ii.next();
            int pc=(int)ins.getAddress().getOffset(),w=getShort(ins.getAddress())&65535;
            if((w&0xf800)==0x0800) pools.add(((pc+4)&~3)+4*(w&255));
        }
        for(int x:pools){
            if(x>=0x6af0 || getInstructionAt(toAddr(x))!=null)continue;
            if(getDataAt(toAddr(x))==null || !getDataAt(toAddr(x)).isDefined()) {
                try{createDWord(toAddr(x));}catch(Exception ex){}
            }
        }
        for(int offset:roots.keySet()){
            Function f=getFunctionAt(toAddr(offset));
            if(f!=null)f.setCallingConvention("__fastcall");
        }
        stateTypes();
        sig(0x2f18,"v","p:report u:length");
        sig(0x3110,"v","u:dataPhase");
        sig(0x3268,"v","b:dataPhase");
        sig(0x37e0,"u","u:base p:dest b:size");
        sig(0x387c,"v","u:count p:dest");
        sig(0x3a58,"u","p:src u:length");
        sig(0x3aa0,"u","b:status");
        sig(0x3b14,"u","");
        sig(0x3ba4,"b","p:request");
        sig(0x3e98,"v","p:report s:length");
        sig(0x3f20,"v","b:active u:unused s:value");
        sig(0x4eec,"u","u:base u:size p:src p:prev");
        sig(0x4fc0,"u","");
        sig(0x5ba8,"u","u:address");
        sig(0x5bdc,"u","u:address");
        sig(0x5d88,"u","u:state p:data p:table u:length");
        sig(0x5da8,"u","u:initial u:base");
        for(int a:new int[]{0xe54,0x2f64,0x2fd0,0x30b8,0x31e8,0x33bc,0x3420,0x3490,
                0x38ac,0x3fe0,0x4180,0x4310,0x4430,0x452c,0x45f4,0x4678,0x4a74,0x5cd4})sig(a,"v","");
        sig(0xfc0,"u","");
        sig(0xdd8,"v","p:axis u:mode");
        sig(0x3710,"u","p:queue p:payload u:length");
        sig(0x5010,"v","p:report u:length");
        sig(0x50e8,"u","p:report u:length");
        sig(0x5250,"u","b:group p:state");
        sig(0x52ac,"u","p:state");
        sig(0x52e8,"u","b:group p:report b:high");
        sig(0x5350,"u","b:group p:left p:right");
        sig(0x53c8,"v","b:groups p:report b:high p:state");
        sig(0x54a0,"b","p:state p:sent p:buf p:pending");
        sig(0x555c,"v","b:index p:report p:state");
        for(int a:new int[]{0x56bc,0x5724,0x578c})sig(a,"u","p:report b:length");
        sig(0x57f4,"u","b:mods p:keys");
        sig(0x5828,"u","b:buttons u:x u:y u:wheel");
        sig(0x5880,"u","b:buttons");
        sig(0x589c,"u","s:buttons");
        sig(0x58d4,"u","p:report b:length");
        sig(0x5a04,"v","p:report u:length");
        sig(0x818,"v","p:frame");
        sig(0x858,"u","p:frame");
        sig(0xac4,"v","p:frame");
        sig(0xcc8,"u","p:frame");
        sig(0x1348,"u","p:src b:length");
        sig(0x4204,"v","b:oldChannel");
        sig(0x42e8,"v","p:src");
        sig(0x49fc,"u","b:command b:a b:b");
        for(int a:new int[]{0xd78,0x13d0,0x1434,0x4018,0x4098,0x425c,0x5b48})sig(a,"v","");
        sig(0x2418,"p","p:dst p:src u:n");
        sig(0x2404,"p","p:dst u:value u:n");
        sig(0x23d0,"v","p:src p:dst u:n");
        sig(0xfa4,"b","p:data u:n");
        sig(0x5b74,"b","");
        sig(0x147c,"v","p:src");
        sig(0x14d0,"v","p:src");
        sig(0x36b4,"b","p:queue");
        sig(0x36c8,"p","p:queue");
        sig(0x36c0,"v","p:queue");
        sig(0x3654,"u","p:queue p:src u:n");
        sig(0x47b4,"u","");
        sig(0x4298,"b","");
        sig(0x994,"v","p:src u:wait");
        sig(0x6418,"v","b:power");
        sig(0x637c,"v","b:channel s:mode");
        for(int a:new int[]{0x634,0x690,0x6b8,0x7b8,0x9e4,0xa70,0xc34,0x12f8,0x13ac,0x1ffc,0x47f8,0x48c0,0x5b80})sig(a,"v","");
        DecompInterface de=new DecompInterface();
        DecompileOptions opts=new DecompileOptions();
        opts.setRespectReadOnly(true);
        de.setOptions(opts);
        de.toggleCCode(true);
        de.toggleSyntaxTree(true);
        if(!de.openProgram(currentProgram))throw new IOException(de.getLastMessage());
        int ok=0,failed=0;
        try(PrintWriter log=new PrintWriter(out.resolve("index.tsv").toFile(),"UTF-8")){
            log.println("address\tfunction\tbody_bytes\tstatus");
            for(Map.Entry<Integer,String> e:roots.entrySet()) {
                int a=e.getKey();
                String id=String.format("%04x",a),n=e.getValue();
                Function f=getFunctionAt(toAddr(a));
                if(f==null) {log.println(id+"\t"+n+"\t0\tmissing");failed++;continue;}
                DecompileResults res=de.decompileFunction(f,12,monitor);
                if(!res.decompileCompleted() || res.getDecompiledFunction()==null) {
                    log.println(id+"\t"+n+"\t0\tfailed "+res.getErrorMessage()); failed++;continue;
                }
                String body=res.getDecompiledFunction().getC();
                Files.writeString(out.resolve(id+".c.txt"),body);
                log.println(id+"\t"+n+"\t"+f.getBody().getNumAddresses()+"\t"+(body.contains("WARNING")?"review":"generated"));
                ok++;
            }
        }finally{de.dispose();}
        println("TC32 decompiled="+ok+" failed="+failed);
    }
}
