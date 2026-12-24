#!/usr/bin/env python3
"""Replay prior independent scoped models through an actual common C dispatcher.
Each family runs in a separate interpreter to preserve its strict fixture
boundaries. Synthetic helper addresses are oracle-only; no linked image.
"""
import json,os,pathlib,subprocess,sys
A=pathlib.Path(__file__).parent
families={
 'identify':('maintainable_identify_route_differential.py','identify_route_native',0x1e3f600,'objs'),
 'exchange':('maintainable_exchange_route_differential.py','exchange_route_native',0x1e3f800,'objs'),
 'chunk':('maintainable_chunk_route_differential.py','chunk_route_native',0x1e3fa00,'paths'),
 'display':('maintainable_display_differential.py','display_frame_native',0x1e3fc00,'paths'),
}
routes={method:addr for _,method,addr,_ in families.values()}
obj=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/board_dispatch_identify_native.o')))
report=pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-unified-identify-differential.json')))
records={}
for family,(filename,method,addr,var) in families.items():
 text=(A/filename).read_text()
 old=f"ROOT:'{method}'"
 new=f"ROOT:'board_dispatch_native',{addr}:'{method}'"
 assert text.count(old)==1;text=text.replace(old,new)
 # Keep the existing source object and add common dispatch.
 mark=f"{var}=[pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/"
 assert mark in text
 text=text.replace(mark,f"{var}=[pathlib.Path(os.environ['UNIFIED_OBJECT']),pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/",1)
 mark="bind={"
 text=text.replace(mark,"bind={**"+repr(routes)+",",1)
 old="n=sum(n for p,n,t in b.a.inst[a]);st=b.a.read(a,n)"
 assert text.count(old)==1
 text=text.replace(old,"n=sum(n for p,n,t in b.a.inst[a]) if a in b.a.inst else 0;st=b.a.read(a,n) if n else b''")
 # The synthetic route is a known source helper, not a original root.
 text=text.replace("stock_size=n,direct_exact=blob==st","stock_size=n or None,direct_exact=bool(n and blob==st)")
 # Explicit route selection gate for this fixture family; other route
 # relocations resolve but are not loaded, so misrouting fails closed.
 target=report.with_name(report.stem+'-'+family+'.json')
 env=dict(os.environ,UNIFIED_OBJECT=str(obj),MAINTAINABLE_REPORT=str(target))
 env.pop('MAINTAINABLE_OBJECT',None)
 subprocess.run([sys.executable,'-B','-c',"__file__="+repr(str(A/filename))+"\n"+text],env=env,check=True)
 data=json.loads(target.read_text())
 matches=data['results'].get('matched',data['results'].get('compiled full tracked ABI match',0))
 assert matches==data['tests'] and not data['mismatches'],(family,data['results'])
 comp=[q for q in data['compiler_comparisons']if q['symbol']=='board_dispatch_native']
 assert len(comp)==1
 records[family]=dict(report=str(target.name),tests=matches,stock_path_union=data['distinct_stock_path_union'],dispatcher=comp[0],cases_reused=True)
out=dict(candidate='actual unified natural C parser of commands 23/24/31/32/33 only',families=records,tests=sum(r['tests']for r in records.values()),all_pass=True,distinct_paths_nonadditive=True,not_whole_parser=True,not_actual_io=True)
report.write_text(json.dumps(out,indent=2));print({k:v if k!='families' else {f:r['tests']for f,r in v.items()} for k,v in out.items()})
