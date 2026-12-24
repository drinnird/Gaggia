#!/usr/bin/env python3
"""Read audited factory presets and isolate the native water-threshold blocker.
Host only; does not produce recipes for execution or alter any policy.
"""
import pathlib, re, subprocess, tempfile
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[3]
source = (ROOT / 'src/eeprom_data/default_profiles.h').read_text()
source = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
fields = re.findall(r'(?:char|bool|uint16_t|float)\s+(\w+)(?:\[\d+\])?\s*;', source)
rows = []
for entry in re.findall(r'\{("[^"\n]+",[^{}]+)\}', source):
    values = [v.strip() for v in entry.split(',')]
    assert len(values) == len(fields)
    rows.append(dict(zip(fields, values)))
assert len(rows) == 5
policy = (HERE.parent / 'isolated_web/src/SyntheticWebInputs.h').read_text()
assert 'PhaseLimits limits{12,12,100,200,180000,85,98}' in policy
thresholds = [int(row['preinfusionFilled']) for row in rows]
assert thresholds == [600, 650, 600, 600, 650]
for row in rows:
    print(row['name'], 'preinfusionFilled='+row['preinfusionFilled'], 'preinfusionFlowVol='+row['preinfusionFlowVol'], 'preinfusionFlowTime='+row['preinfusionFlowTime'], 'setpoint='+row['setpoint'], flush=True)
fixture = r'''
#include "NativeProfileJson.h"
#include <cassert>
#include <string>
#include <iostream>
using namespace gaggia::target;
int main(){constexpr PhaseLimits limits{12,12,100,200,180000,85,98};const int thresholds[]={THRESHOLDS};for(int w:thresholds){std::string prefix="{\"format\":\"gaggia-native-v1\",\"name\":\"Threshold fixture\",\"stop\":[-1,-1,-1],\"phases\":[{\"predictive\":[false,false,false,false,0,0,0],\"target\":[-1,2,4,4,0],\"stop\":[10000,4,-1,-1,-1,-1,";std::string suffix="]}]}";NativeRecipe r;auto control=prefix+"200"+suffix;assert(NativeProfileJson::decode(control.data(),control.size(),limits,r)==NativeJsonResult::Ok);auto original=prefix+std::to_string(w)+suffix;assert(NativeProfileJson::decode(original.data(),original.size(),limits,r)==NativeJsonResult::Invalid);std::cout<<"Original threshold "<<w<<": rejected; 200 control accepted (synthetic policy only).\n";}}
'''.replace('THRESHOLDS', ','.join(map(str, thresholds)))
with tempfile.TemporaryDirectory(prefix='rc93-legacy-threshold-') as temp:
    cpp = pathlib.Path(temp)/'audit.cpp'; exe = pathlib.Path(temp)/'audit'
    cpp.write_text(fixture)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I',str(HERE.parent/'target'),str(cpp),'-o',str(exe)],check=True,timeout=60)
    subprocess.run([str(exe)],check=True,timeout=10)
print('PASS: isolated field-rejection audit, not full recipe translation or equivalence.')
