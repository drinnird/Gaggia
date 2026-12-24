#!/usr/bin/env python3
import pathlib, subprocess, tempfile, json
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp20-') as t:
    exe=pathlib.Path(t)/'shot-trace'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_shot_trace.cpp'),'-o',str(exe)],check=True)
    output=subprocess.run([str(exe)],check=True,timeout=30,text=True,stdout=subprocess.PIPE).stdout
    print(output,end='')
    def reject(x): raise ValueError(x)
    a,b,c,d,e=[json.loads(line,parse_constant=reject) for line in output.splitlines() if line.startswith('{')]
    assert a['pressure_bar']==8.5 and a['temperature_c']==93.2 and a['logical_pump_pct']==45 and a['shot_id']=='1' and a['logical_heater_request']==0
    assert b=={'schema':1,'fresh':False}
    assert c['pressure_bar'] is None and c['estimated_flow_ml_s'] is None and c['logical_pump_pct'] is None and c['temperature_c']==93.2 and c['logical_heater_request'] is None
    assert d['state']=='running' and not d['live'] and d['last_estimated_weight_g'] is None
    assert e['state']=='profile_complete' and e['last_estimated_weight_g']==18.1 and not e['live']
    print('Five strict JSON fixture comparisons passed; missing values are null, never NaN or infinity.')
