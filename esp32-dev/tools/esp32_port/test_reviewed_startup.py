#!/usr/bin/env python3
"""Host-only source/schema checks, never a qualified machine configuration."""
from pathlib import Path
import copy
import json
import subprocess
import tempfile
from generate_reviewed_startup import FIELDS, EVIDENCE, PUMP_FIELDS, generate, template
HERE=Path(__file__).resolve().parent
assert json.loads((HERE/'sdk_probe/reviewed-startup-template.json').read_text())==template()
try: generate(template())
except ValueError: pass
else: raise AssertionError('Incomplete configuration accepted')
d=template()
# Type/compile fixture only. These values and labels never ship as a local header.
d['machine'].update(dict(zip(FIELDS['machine'],[1,170,-.2,12,150000,30000,20000,20000,180000000,-.2,12,50000,120000,50000,10,12,100,200,180000,85,98,4,11,2,3,900000000])))
d['delivery'].update(dict(zip(FIELDS['delivery'],[1,1000,2,.004,.0001,100000,25000,100,3,.08])))
d['reviewEvidence']={key:'HOST TEST ONLY' for key in EVIDENCE};d['deliverySource']='local-import';d['reviewConfirmed']=True
for change in [lambda x:x.update(reviewConfirmed=False),lambda x:x['reviewEvidence'].update(resetAndElectricalVerified=None),lambda x:x['machine'].update(flowPeriod=0),lambda x:x['machine'].update(**{'policy.maxPressure':'12;'}),lambda x:x['delivery'].update(minClicks=True),lambda x:x.update(deliverySource='anything')]:
    bad=copy.deepcopy(d);change(bad)
    try: generate(bad)
    except ValueError: pass
    else: raise AssertionError('Malformed review input accepted')
with tempfile.TemporaryDirectory() as tmp:
    t=Path(tmp);(t/'reviewed_local_config.h').write_text(generate(d))
    # Compile the real startup adapter against host SDK declarations, no link or execution.
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DGAGGIA_LOCAL_COMMISSIONED_RUNTIME=1','-fsyntax-only','-I',str(t),'-idirafter',str(HERE/'runtime_bench_tests/commissioning_stubs'),'-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'sdk_probe/src/target_local_commissioning.cpp')],check=True)
    rc=copy.deepcopy(d);rc['deliverySource']='stored'
    q=dict(zip(('minReferenceSpan','minInteriorFraction','minSlope','maxSlope','maxResidual','maxAbsOffset'),(1,.2,.5,200,1,5)))
    rc['runtimeCalibration']={'pressure':q,'temperature':q,'pump':True,'reviewReference':'HOST TEST ONLY'}
    (t/'reviewed_local_config.h').write_text(generate(rc))
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DGAGGIA_LOCAL_COMMISSIONED_RUNTIME=1','-fsyntax-only','-I',str(t),'-idirafter',str(HERE/'runtime_bench_tests/commissioning_stubs'),'-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'sdk_probe/src/target_local_commissioning.cpp')],check=True)
    for bad in (dict(rc,deliverySource='local-import'),dict(rc,runtimeCalibration=dict(rc['runtimeCalibration'],reviewReference=''))):
        try: generate(bad)
        except ValueError: pass
        else: raise AssertionError('Invalid runtime review accepted')
    ap=copy.deepcopy(rc);ap['automatedPump']={**{k:1 for k in PUMP_FIELDS},'demands':[20,40,80],'reviewReference':'HOST TEST ONLY','estimatorReference':'HOST TEST ONLY'}
    (t/'reviewed_local_config.h').write_text(generate(ap))
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-DGAGGIA_LOCAL_COMMISSIONED_RUNTIME=1','-fsyntax-only','-I',str(t),'-idirafter',str(HERE/'runtime_bench_tests/commissioning_stubs'),'-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'sdk_probe/src/target_local_commissioning.cpp')],check=True)
    for bad in (dict(ap,deliverySource='local-import'),dict(ap,automatedPump=dict(ap['automatedPump'],reviewReference=''))):
        try:generate(bad)
        except ValueError:pass
        else:raise AssertionError('Invalid pump review accepted')
    exe=t/'defaults' 
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror',str(HERE/'target/test_legacy_startup_defaults.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('PASS: review manifest rejection, generated header syntax and startup compatibility checks; host test data only')
