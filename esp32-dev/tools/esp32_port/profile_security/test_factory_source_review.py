import tempfile
from pathlib import Path
from factory_source_review import FACTORY,review
from test_gen3_preview import sample,encode
from gen3_preview import Rejected
with tempfile.TemporaryDirectory() as d:
    root=Path(d)
    for slug,name in FACTORY:
        fixture=sample();fixture['name']=name
        (root/(slug+'.json')).write_bytes(encode(fixture))
    report=review(root);assert not report['executable'] and not report['installed'] and len(report['profiles'])==5
    assert len({p['profile']['source_sha256'] for p in report['profiles']})==5
    slug,_=FACTORY[0]; f=root/(slug+'.json');f.write_bytes(encode(sample()))
    try:review(root)
    except Rejected:pass
    else:raise AssertionError('Wrong recipe accepted')
    f.unlink()
    try:review(root)
    except OSError:pass
    else:raise AssertionError('Incomplete collection accepted')
print('PASS: five-source review, exact source digests, wrong names and missing files; synthetic fixtures only, not installed recipes.')

# Rendered upstream data transcription: inspect only; never executable.
from decimal import Decimal
from gen3_preview import parse_profile_preview
from test_gen3_preview import POLICY
source_dir=Path(__file__).parent/'factory_sources'
records=review(source_dir)
assert not records['executable'] and not records['installed']
counts=[4,5,4,3,4]
weights=[36,40,33,36,36]
for i,(slug,name) in enumerate(FACTORY):
    raw=(source_dir/(slug+'.json')).read_bytes()
    profile=parse_profile_preview(raw)
    assert len(profile.phases)==counts[i]
    assert profile.global_stops.weight_g==Decimal(weights[i])
    assert profile.global_stops.time_ms==0 and profile.global_stops.water_ml==0
    assert 'weight_termination_not_qualified' in profile.issues
print('PASS: five upstream rendered JSON transcriptions, all positive global weight stops and no global time/water stop; not executable.')

for item in records['profiles']:
    migration=item['migration'];assert not migration['auto_stop_armed'] and not migration['installed'] and not migration['executable']
    raw=(source_dir/item['file']).read_bytes();profile=parse_profile_preview(raw)
    assert migration['suggested_stop']['weight_g']==str(profile.global_stops.weight_g)
    assert migration['phase_weight_dependencies']==[i for i,p in enumerate(profile.phases) if p.stops.weight_g is not None and p.stops.weight_g>0]
    if item['file']=='londinium.json':assert migration['screening_error']=='phases[0].target.end: exceeds screening limit'
print('PASS: factory migration reports suggested stops without arming, separate phase-weight dependencies and exact screening blockers.')
