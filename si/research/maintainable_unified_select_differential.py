#!/usr/bin/env python3
"""Replay prior independent scoped models through an actual common C dispatcher.
Each family runs in a separate interpreter to preserve its strict fixture
boundaries. Synthetic helper addresses are oracle-only; no linked image.
"""
import json,os,pathlib,subprocess,sys
A=pathlib.Path(__file__).parent
families={
 'select_pair':('maintainable_select_pair_differential.py','select_pair_native',0x1e3f200,'objs'),
 'identify':('maintainable_identify_route_differential.py','identify_route_native',0x1e3f600,'objs'),
 'exchange':('maintainable_exchange_route_differential.py','exchange_route_native',0x1e3f800,'objs'),
 'chunk':('maintainable_chunk_route_differential.py','chunk_route_native',0x1e3fa00,'paths'),
 'display':('maintainable_display_differential.py','display_frame_native',0x1e3fc00,'paths'),
}
routes={method:addr for _,method,addr,_ in families.values()}
obj=pathlib.Path(os.environ.get('MAINTAINABLE_OBJECT',str(A/'maintainable/board_dispatch_select_native.o')))
report=pathlib.Path(os.environ.get('MAINTAINABLE_REPORT',str(A/'maintainable-unified-select-differential.json')))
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
 # Compiler-selected jump table in the common entry is supported by
 # validating its decoded boundaries and relocated bytes, as in display.
 if family!='display':
  import re
  text=text.replace('by[active]=set()','by[active]=(set(),{});table=None')
  pat=r"(?m)^( +)assert not re\.fullmatch\(r'[^\n]+?;by\[active\]\.add\(int\(m\[1\],16\)\)$"
  match=re.search(pat,text)
  assert match,(family,pat)
  ind=match.group(1)
  lines=[
    "off=int(m[1],16);encoded=bytes.fromhex(m[2]);op=m[3].strip();allowed,tables=by[active]",
    "if re.fullmatch(r'< -?\\d+ : 0x[0-9a-fA-F]+ >',op):",
    " assert table is not None;tables[table][off]=encoded;continue",
    "table=None;allowed.add(off)",
    "if re.match(r'tb([bh]) \\[r\\d+\\]',op):table=off;tables[table]={}",
  ]
  text=text[:match.start()]+'\n'.join(ind+x for x in lines)+text[match.end():]
  old="assert 0 in by[name];programs[a]=b.Program(blob,a,0,by[name],{})"
  assert text.count(old)==1
  text=text.replace(old,"allowed,tables=by[name];assert 0 in allowed;assert all(blob[i:i+len(w)]==w for vals in tables.values() for i,w in vals.items());programs[a]=b.Program(blob,a,0,allowed,tables)")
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
out=dict(candidate='actual unified natural C parser of commands 20/22/23/24/31/32/33, excluding active update boot',families=records,tests=sum(r['tests']for r in records.values()),all_pass=True,distinct_paths_nonadditive=True,not_whole_parser=True,not_actual_io=True)
report.write_text(json.dumps(out,indent=2));print({k:v if k!='families' else {f:r['tests']for f,r in v.items()} for k,v in out.items()})
