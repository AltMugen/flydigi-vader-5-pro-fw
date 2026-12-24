#!/usr/bin/env python3
"""Replay source-only scripts without overwriting original reports.
Exports distinct addresses of successful original instruction footprint, not
candidate extent size. Parent runs at <=2 workers, never executes actual I/O.
"""
import pathlib,sys,os,json,runpy,collections,contextlib,io,hashlib
A=pathlib.Path(__file__).parent
name=sys.argv[1]
script=A/('maintainable_'+name+'_differential.py')
out=A/'maintainable'/'path-audit';out.mkdir(exist_ok=True)
if name=='rumble':
 os.environ['MAINTAINABLE_OBJECT']=str(A/'maintainable/refactor/rumble_abi.o')
 os.environ['MAINTAINABLE_SINK_OBJECT']=str(A/'maintainable/refactor/rumble_output_noop.o')
if name=='companion_input':os.environ['MAINTAINABLE_OBJECT']=str(A/'maintainable/refactor/companion_input_refactor.o')
if name=='lighting_config':os.environ['MAINTAINABLE_OBJECT']=str(A/'maintainable/refactor/lighting_config_abi.o')
capture=[];original_write=pathlib.Path.write_text
def write(p,s,*args,**kwargs):
 if p.name.endswith('differential.json'):
  capture.append(json.loads(s));return len(s)
 return original_write(p,s,*args,**kwargs)
pathlib.Path.write_text=write
try:
 with contextlib.redirect_stdout(io.StringIO()):
  ns=runpy.run_path(str(script),run_name='__main__')
finally:pathlib.Path.write_text=original_write
assert len(capture)==1,name
report=capture[0];assert not report.get('mismatches'),name
def collect(x):
 if isinstance(x,set):return x
 if isinstance(x,dict):return set().union(*(collect(y)for y in x.values()))
 return set()
# Recursive native closure preferred over isolated comparison. No addresses
# from cases that fail verification are added by source scripts.
if 'compiled_closure_stock_path_union' in report:
 paths=collect(ns.get('recpaths'));expected=report['compiled_closure_stock_path_union']
else:
 paths=collect(ns.get('paths_union')) or collect(ns.get('paths'))
 expected=report.get('distinct_stock_path_union',report.get('stock_instruction_path_union'))
assert len(paths)==expected,(name,len(paths),expected)
assert all(isinstance(p,int)for p in paths)
record=dict(script=str(script.name),script_sha256=hashlib.sha256(script.read_bytes()).hexdigest(),fixtures=report.get('tests',report.get('fixtures')),actual_stock_path_bytes=len(paths),results=report['results'],addresses=sorted(paths))
(out/(name+'.json')).write_text(json.dumps(record,indent=2));print(name,record['fixtures'],len(paths),flush=True)
