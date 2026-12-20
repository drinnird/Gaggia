#!/usr/bin/env python3
import json,pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp33-') as tmp:
    exe=pathlib.Path(tmp)/'monitor-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-pthread','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_monitor_api.cpp'),'-o',str(exe)],check=True)
    output=subprocess.run([str(exe)],check=True,timeout=60,text=True,stdout=subprocess.PIPE).stdout
    def reject(x):raise ValueError(x)
    docs=[json.loads(line,parse_constant=reject) for line in output.splitlines() if line.startswith('{')]
    assert len(docs)==12
    live,summary,*pages=docs
    assert live['fresh'] and live['pressure_bar']==8.5 and live['estimated_weight_g']==18.1 and live['shot_state']=='profile_complete'
    assert summary['count']==150 and summary['elapsed_us']==30000000 and summary['state']=='profile_complete'
    points=[]
    for pg in pages:
        assert pg['shot_id']=='1' and int(pg['first_ordinal'])==len(points) and pg['available_end']=='150'
        points.extend(pg['points']);assert int(pg['next_ordinal'])==len(points)
    assert len(points)==150
    for i,v in enumerate(points):
        assert v['elapsed_us']==i*200000 and v['phase_index']==2 and not v['gap_before']
        assert v['temperature_c']==93.2 and v['logical_pump_pct']==45 and v['logical_heater_request']==0
        if i==5:assert v['pressure_bar'] is None and v['estimated_flow_ml_s'] is None and v['estimated_weight_g'] is None
        else:assert v['pressure_bar']==8.5 and v['estimated_flow_ml_s']==2.5 and v['estimated_weight_g']==18.1
    print('\n'.join(line for line in output.splitlines() if not line.startswith('{')))
    print('12 independent strict JSON documents, 150 ordered extraction points and missing-value semantics verified.')
