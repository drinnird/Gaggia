import sys, copy, json, tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from build_operational_firmware import preflight_review_header, load_review
from generate_reviewed_startup import template, FIELDS, EVIDENCE, generate, PUMP_FIELDS, FACTORY_INHERITED_FIELDS
from subprocess import CalledProcessError
# Strictly host-only test fixture, not a physical config or deliverable.
d=template();d['machine'].update(dict(zip(FIELDS['machine'],[1,170,-.2,10.5,150000,30000,20000,20000,180000000,-.2,10.5,50000,120000,50000,10,12,100,200,180000,85,98,4,4,2,3,900000000])))
d['reviewEvidence']={k:('HOST TEST ONLY' if k in EVIDENCE[:5] or k==EVIDENCE[-1] else None) for k in EVIDENCE};d['deliverySource']='factory';d['reviewConfirmed']=True
q=dict(zip(('minReferenceSpan','minInteriorFraction','minSlope','maxSlope','maxResidual','maxAbsOffset'),(1,.2,100,120,1,5)))
d['runtimeCalibration']={'pressure':q,'temperature':None,'pump':False,'reviewReference':'HOST TEST ONLY'}
preflight_review_header(generate(d))
nominal=copy.deepcopy(d);nominal['runtimeCalibration']=None
with tempfile.TemporaryDirectory() as tmp:
    manifest=Path(tmp)/'factory.json';manifest.write_text(json.dumps(nominal))
    result=preflight_review_header(load_review(manifest))
    assert result=={'mode':'reviewed','factory_nominal':True,'pressure_zero_adjustment':True,'pump_wizard':False,'adaptive_relief':False}
assert preflight_review_header(None)['mode']=='diagnostic'
# Source defaults reduce the machine manifest without inheriting hardware
# bounds or timing from synthetic fixtures. Explicit overrides still work.
compact=copy.deepcopy(nominal)
for field in FACTORY_INHERITED_FIELDS: compact['machine'][field]=None
compact_header=generate(compact)
assert 'c.calibration.minPressure=c.policy.minPressure;' in compact_header
assert 'c.calibration.maxPressure=std::min(c.policy.maxPressure,gaggia::target::FactoryNominalModelMaxBar);' in compact_header
assert 'c.phaseLimits.timeMs=uint32_t(std::min<uint64_t>' in compact_header
assert preflight_review_header(compact_header)['factory_nominal']
for field in FACTORY_INHERITED_FIELDS: del compact['machine'][field]
assert generate(compact).splitlines()[3:]==compact_header.splitlines()[3:] # manifest hash differs, generated C++ identical
assert preflight_review_header(generate(compact))['factory_nominal']
# Factory-only does not require fields or references for the retired importer.
minimal=copy.deepcopy(compact);del minimal['delivery']
minimal['reviewEvidence']={k:minimal['reviewEvidence'][k] for k in EVIDENCE[:5]}
assert preflight_review_header(generate(minimal))['factory_nominal']
assert generate(minimal).splitlines()[3:]==generate(compact).splitlines()[3:]
for field in set(FIELDS['machine'])-FACTORY_INHERITED_FIELDS:
    bad=copy.deepcopy(compact);bad['machine'][field]=None
    try:generate(bad)
    except ValueError:pass
    else:raise AssertionError('Physical/operating field unexpectedly defaulted: '+field)
higher=copy.deepcopy(compact);higher['machine']['policy.maxPressure']=11
assert preflight_review_header(generate(higher))['factory_nominal'] # host fixture, no hardware approval
for overrides in ({'policy.maxPressure':9}, {'policy.maxSession':50000000}):
    bad=copy.deepcopy(compact);bad['machine'].update(overrides)
    try:preflight_review_header(generate(bad))
    except CalledProcessError:pass
    else:raise AssertionError('Inherited defaults accepted incompatible operating limits')
print('PASS: 13 inherited factory preferences/model fields; all 13 independent fields remain explicit; incompatible pressure/session rejected.')

# Valid optional-policy fixture: only used by portable tests; never exported as a device configuration.
optional=copy.deepcopy(nominal)
optional['automatedPump']={**dict(zip(PUMP_FIELDS, [120,25,20,5000,35000000,5000000,1000000,200000,60000000,600000000,20,5000,40000000,2000000,20000,40,.2,-.1,.8,1,2000,.01,.7,1.3,2,8,.03,.025,.08])), 'demands':[25,50,75], 'reviewReference':'HOST TEST ONLY','estimatorReference':'HOST TEST ONLY'}
optional['adaptiveRelief']={'routineBar':.7,'closeBar':.4,'guardBar':2,'guardClearBar':1,'maxVentTemp':100,'readyBand':3,'readyHoldUs':10000,'pulseUs':12000,'settleUs':20000,'maxAttempts':2,'reviewReference':'HOST TEST ONLY'}
result=preflight_review_header(generate(optional))
assert result['pump_wizard'] and result['adaptive_relief']
compact_pump=copy.deepcopy(optional)
for key in ('hardClicks','evidence.maxClicks'):del compact_pump['automatedPump'][key]
compact_pump['automatedPump'].update(waitUs=300000000,sessionUs=1800000000)
header=generate(compact_pump)
assert 'out.hardClicks=1500ULL;' in header and 'out.evidence.maxClicks=1500ULL;' in header
assert preflight_review_header(header)['pump_wizard']
auto_pump=copy.deepcopy(compact_pump)
del auto_pump['automatedPump']['edgeRate']
header=generate(auto_pump)
assert 'out.edgeRate=0u;' in header and 'out.hardClicks=1500ULL;' in header
assert preflight_review_header(header)['pump_wizard']
# The checked-in proposal itself is tested with transient host-only review labels.
proposal=json.loads((Path(__file__).resolve().parents[2]/'FACTORY-PLATFORM-REVIEW-TEMPLATE.json').read_text())
proposal['reviewConfirmed']=True
proposal['reviewEvidence']={k:'HOST TEST ONLY' for k in EVIDENCE[:5]}
proposal['automatedPump'].update(reviewReference='HOST TEST ONLY',estimatorReference='HOST TEST ONLY')
proposal['adaptiveRelief']['reviewReference']='HOST TEST ONLY'
assert preflight_review_header(generate(proposal))['pump_wizard']

for change in [lambda x:x['automatedPump'].update(hardClicks=100,primeClicks=20),lambda x:x['automatedPump'].update(stageUs=1000000,primeUs=500000,sampleUs=100000)]:
    bad=copy.deepcopy(optional);change(bad)
    try:preflight_review_header(generate(bad))
    except CalledProcessError:pass
    else:raise AssertionError('Unusable optional pump plan accepted')
print('PASS: optional features disabled/enabled, factory plan construction and impossible stage rejection (host only).')
for change in [lambda x:x['machine'].update(**{'policy.maxPressure':12,'calibration.maxPressure':12}),lambda x:x['runtimeCalibration']['pressure'].update(minSlope=112),lambda x:x['machine'].update(**{'phaseLimits.pressure':8})]:
    bad=copy.deepcopy(d);change(bad)
    try:preflight_review_header(generate(bad))
    except CalledProcessError:pass
    else:raise AssertionError('Invalid compiled configuration accepted')
print('PASS: compiled factory-only configuration acceptance with and without fit policy and three cross-field rejection cases (host fixtures only).')

# Build-mode selection and failure diagnostics must not grant authority or
# export partial firmware, generated review headers, or other unlisted files.
from build_operational_firmware import preserve_diagnostics
from unittest.mock import patch
import os
with tempfile.TemporaryDirectory() as tmp, patch('build_operational_firmware.ROOT', Path(tmp)), patch.dict(os.environ, {'GAGGIA_REVIEWED_STARTUP_JSON': ''}):
    assert load_review(None) is None
    try: load_review(None, require_reviewed=True)
    except ValueError: pass
    else: raise AssertionError('Missing required reviewed configuration silently accepted')
    platform=Path(tmp)/'FACTORY-PLATFORM.json'
    platform.write_text(json.dumps(nominal))
    assert load_review(None, require_reviewed=True)==generate(nominal)
    with patch.dict(os.environ, {'GAGGIA_REVIEWED_STARTUP_JSON':json.dumps(optional)}):
        assert load_review(None, require_reviewed=True)==generate(optional)
        assert load_review(platform, require_reviewed=True)==generate(nominal)
    platform.write_text('{}')
    try: load_review(None)
    except ValueError: pass
    else: raise AssertionError('Invalid platform file silently replaced by diagnostics')
with tempfile.TemporaryDirectory() as tmp:
    base=Path(tmp); evidence=base/'evidence'; evidence.mkdir(); dest=base/'logs'
    try:
        with preserve_diagnostics(evidence, dest):
            (evidence/'compile.txt').write_text('synthetic compile failure')
            (evidence/'firmware.bin').write_bytes(b'not an image')
            (evidence/'reviewed_local_config.h').write_text('not for export')
            raise RuntimeError('synthetic failure')
    except RuntimeError: pass
    else: raise AssertionError('Build failure swallowed')
    assert set(p.name for p in dest.iterdir()) == {'compile.txt'}
    assert (dest/'compile.txt').read_text() == 'synthetic compile failure'
print('PASS: reviewed-mode requirement and failure-log-only artifact handling.')
