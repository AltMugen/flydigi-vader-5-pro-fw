#!/usr/bin/env python3
"""Distinct stock root extents for source-only modules, never sum replayed cases.
Extent coverage is a candidate-source inventory, not path or equivalence proof.
Only unmodified compiler equality results with explicit whole extent count.
"""
import json,pathlib,sys,os,collections
A=pathlib.Path(__file__).parent;M=A.parent;sys.path.insert(0,str(M/'native-pass66'));os.environ['ABI_GATE']='1';os.environ['CORRECT66']='1';import batch66 as b
scoped={0x1e17e48:'controller-ready handshake excludes null allocation assert and spin',0x1e034d2:'application boot identity and RAM records scope only, no full boot',0x1e0a76e:'user_main periodic software tail only, no ADC/queue/full task',0x1e04202:'select mode excludes boot/update route',0x1e0436e:'command dispatcher: scoped supported commands only',0x1e06f48:'USB mailbox: mode10/11 dispatch only',0x1e084b8:'periodic service: scoped modes/states only'}
rows=collections.defaultdict(list);report_sources=[]
for path in sorted(A.glob('maintainable-*differential.json'))+sorted((A/'maintainable/refactor').glob('*differential.json')):
 d=json.loads(path.read_text())
 if d.get('mismatches') or d.get('all_pass') is False:continue
 for r in d.get('compiler_comparisons',[]):
  root=r.get('root')
  if root is None and r.get('symbol')=='lane_report_native':root=d.get('root')
  if root is None:continue
  a=int(root,16)
  if a not in b.a.inst:continue
  extent=r.get('stock_size',r.get('stock_bytes'))
  if extent is None:continue
  n=sum(s for p,s,t in b.a.inst[a]);assert n==extent,(path.name,root,n,extent)
  rows[a].append(dict(report=str(path.relative_to(A)),symbol=r.get('symbol'),direct_exact=bool(r.get('direct_exact')),stock_instruction_bytes=n))
 report_sources.append(str(path.relative_to(A)))
extent_set=set();scoped_set=set();exacts=set();details=[]
for a,records in sorted(rows.items()):
 addresses={k for p,n,t in b.a.inst[a] for k in range(p,p+n)}
 assert len(addresses)==records[0]['stock_instruction_bytes'],hex(a)
 is_scoped=a in scoped;direct=any(r['direct_exact']for r in records) and not is_scoped
 (scoped_set if is_scoped else extent_set).update(addresses)
 if direct:exacts.update(addresses)
 details.append(dict(root=hex(a),bytes=len(addresses),scope=scoped.get(a,'whole-root source candidate, sampled verification only'),direct_exact=direct,records=records))
# Replay footprints from successful stock-vs-native comparisons.
replay=[]
for p in sorted((A/'maintainable/path-audit').glob('*.json')):
 r=json.loads(p.read_text());addrs=set(r['addresses'])
 assert len(addrs)==r['actual_stock_path_bytes']
 replay.append((r,addrs))
path_union=set().union(*(s for r,s in replay))
decoded=set(k for ins in b.a.inst.values() for p,n,t in ins for k in range(p,p+n))
assert path_union<=decoded,sorted(path_union-decoded)[:10]
for d in details:
 a=int(d['root'],16);assert a in rows
 extent={k for p,n,t in b.a.inst[a] for k in range(p,p+n)}
 d['sampled_instruction_bytes']=len(extent&path_union)
 d['all_disassembled_instruction_bytes_visited']=extent<=path_union
 d['sampled_coverage_percent']=100*d['sampled_instruction_bytes']/len(extent)
fixed=json.loads((A/'maintainable/direct-provider-overlap.json').read_text())
fixed_roots={int(x['root'],16):x['bytes'] for x in fixed['direct_IDs']}
known_exact_overlap={k for a in rows if a in fixed_roots and any(r['direct_exact']for r in rows[a]) for p,n,t in b.a.inst[a] for k in range(p,p+n)}
manifest=json.loads((A/'cfgfinish-integrated-audit.json').read_text());den=manifest['decoded_union_bytes']
# extent sets use actual decoder instruction intervals, not a contiguous approximation.
audit=dict(denominator_decoded_bytes=den,whole_root_candidate_count=sum(a not in scoped for a in rows),whole_root_candidate_unique_decoded_bytes=len(extent_set),whole_root_candidate_percent=len(extent_set)*100/den,scoped_root_count=sum(a in scoped for a in rows),scoped_root_extent_upper_bound_distinct_bytes=len(scoped_set-extent_set),total_extent_union_upper_bound=len(extent_set|scoped_set),direct_exact_natural_roots=sum(d['direct_exact']for d in details),direct_exact_natural_unique_bytes=len(exacts),direct_exact_natural_percent=len(exacts)*100/den,not_additive_to_immutable_baseline=True,root_extent_metric_not_executed_path_coverage=True,not_exhaustive_behavioral_proof=True,sampled_stock_path_union_bytes=len(path_union),sampled_stock_path_union_percent=len(path_union)*100/den,sampled_stock_path_in_whole_candidates_bytes=len(path_union&extent_set),sampled_stock_path_in_scoped_candidates_bytes=len((path_union&scoped_set)-extent_set),sampled_stock_path_other_closure_bytes=len(path_union-(extent_set|scoped_set)),whole_root_candidates_all_instruction_bytes_visited=sum(d['all_disassembled_instruction_bytes_visited'] and int(d['root'],16) not in scoped for d in details),direct_exact_overlap_with_fixed_corpus_bytes=len(known_exact_overlap),whole_root_candidates_with_any_sampled_instruction=sum(d['sampled_instruction_bytes']>0 and int(d['root'],16) not in scoped for d in details),sampled_other_closure_roots=[dict(root=hex(a),bytes=len((path_union-(extent_set|scoped_set))&{k for p,n,t in ins for k in range(p,p+n)}))for a,ins in sorted(b.a.inst.items())if (path_union-(extent_set|scoped_set))&{k for p,n,t in ins for k in range(p,p+n)}],replay_families=[dict(script=r['script'],fixtures=r['fixtures'],actual_stock_path_bytes=len(s)) for r,s in replay],details=details,report_sources=report_sources)
(A/'maintainable-coverage-audit.json').write_text(json.dumps(audit,indent=2));print({k:v for k,v in audit.items() if k not in ('details','report_sources')})
