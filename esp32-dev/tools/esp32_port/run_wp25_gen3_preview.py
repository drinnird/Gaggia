#!/usr/bin/env python3
"""Host/target-portable schema differential tests, never executable recipes."""
import copy
import json
import pathlib
import random
import struct
import subprocess
import sys
import tempfile
from decimal import Decimal
HERE=pathlib.Path(__file__).resolve().parent
sys.path.insert(0,str(HERE/'profile_security'))
from gen3_preview import parse_profile_preview, screen_preview, Rejected
from test_gen3_preview import sample, encode, POLICY

rng=random.Random(2519)
cases=[]
def add(d): cases.append(encode(d))
base=sample();add(base)
# Independent exact numeric cases, including numbers that binary64 would round.
for token in ('0','-0','-0.000','1e-64','0.000000000000000000000001','1e-65','1e99999','1e-99999','-1','9007199254740991','9007199254740991.00000000001','9007199254740992','0.'+'0'*61+'1','0.'+'0'*62+'1','0e64','0e65','1.000000000000000000000000000000000001','01','1.','1e','+1','NaN','Infinity','1e+3','1e-3'):
    cases.append(encode(base).replace(b'"end":7',b'"end":'+token.encode(),1))
for token in ('0','4294967295','4294967296','4294967295.0000000001','10000.00000000000000000001','1e3','10e-1','1e-1','-0','-1','0.0','0.000000000000000000000001'):
    cases.append(encode(base).replace(b'"time":10000',b'"time":'+token.encode(),1))
for n in ('',' ','\u00a0','a'*128,'a'*129,'咖啡☕','café','🚀','bad\x00','bad\n','bad\u202e','bad\u2067','bad\ud800','../../<script>"'):
    d=copy.deepcopy(base);d['name']=n;add(d)
for count in (0,1,16,32,33):
    d=copy.deepcopy(base);d['phases']=[copy.deepcopy(base['phases'][0]) for _ in range(count)];add(d)
for k in ('name','waterTemperature','phases'):
    d=copy.deepcopy(base);del d[k];add(d)
for k in ('type','target'):
    d=copy.deepcopy(base);del d['phases'][0][k];add(d)
for k in ('end','curve'):
    d=copy.deepcopy(base);del d['phases'][0]['target'][k];add(d)
for k in ('name','id','waterTemperature','phases','globalStopConditions','recipe'):
    raw=encode(base);value=encode({k:base[k]})[1:-1];cases.append(raw[:-1]+b','+value+b'}')
for loc in ((),('phases',0),('phases',0,'target'),('phases',0,'stopConditions'),('globalStopConditions',),('recipe',)):
    for key in ('heaterPower','machineLimits','__proto__'):
        d=copy.deepcopy(base);p=d
        for x in loc:p=p[x]
        p[key]=True;add(d)
# Explicit duplicate in nested object, escaped duplicate key, malformed data,
# UTF-8, array and resource bounds.
raw=encode(base)
cases.extend([raw.replace(b'"end":7',b'"end":7,"end":7',1),raw.replace(b'"end":7',b'"end":7,"\\u0065nd":7',1),raw+b'{}',b'\xff'+raw,b'',b' '*16385,raw.replace(b'"Fill"',b'"\xc0\x80"'),raw.replace(b'"Fill"',b'"\xed\xa0\x80"'),raw.replace(b'"Fill"',b'"\xf4\x90\x80\x80"')])
# All truncated prefixes are invalid, even when earlier fields were valid.
cases.extend(raw[:i] for i in range(len(raw)))
# Valid permutations of all known fields and absent/zero/positive values.
for _ in range(1000):
    d={'name':rng.choice(['test','<x>','咖啡','Café','double espresso']), 'waterTemperature':rng.choice([88,93.5,96]), 'phases':[]}
    if rng.randrange(2):d['id']=rng.randrange(2**32)
    if rng.randrange(2):d['recipe']={k:rng.choice([0,18,36.5]) for k in ('coffeeIn','coffeeOut','ratio') if rng.randrange(2)}
    if rng.randrange(2):
        d['globalStopConditions']={k:rng.choice([0,35,60000]) for k in ('time','weight','waterPumped') if rng.randrange(2)}
        d['globalStopConditions'].update({k:bool(rng.randrange(2)) for k in ('switchToManualPressureCtrl','switchToManuaFlowCtrl') if rng.randrange(2)})
    for i in range(rng.randrange(1,33)):
        p={'type':rng.choice(['FLOW','PRESSURE','MANUAL'])}
        if rng.randrange(2):p['name']=rng.choice(['','phase','☕'])
        if p['type']!='MANUAL' or rng.randrange(2):
            p['target']={'end':rng.choice([0,0.5,7,9]),'curve':rng.choice(['INSTANT','LINEAR','EASE_IN','EASE_OUT','EASE_IN_OUT'])}
            for k in ('start','time','volume'):
                if rng.randrange(2):p['target'][k]=rng.choice([0,1,500])
        for k in ('restriction','waterTemperature'):
            if rng.randrange(2):p[k]=rng.choice([0,1,93])
        if rng.randrange(2):p['skip']=bool(rng.randrange(2))
        if rng.randrange(2):p['stopConditions']={k:rng.choice([0,3,1500]) for k in ('time','pressureAbove','pressureBelow','flowAbove','flowBelow','weight','waterPumpedInPhase') if rng.randrange(2)}
        d['phases'].append(p)
    d['phases'][0]['skip']=False
    def shuffle(x):
        if isinstance(x,dict):
            items=list(x.items());rng.shuffle(items);return {k:shuffle(v) for k,v in items}
        if isinstance(x,list):return [shuffle(v) for v in x]
        return x
    add(shuffle(d))
# Test exact screening at the limits; the values just above the limit can
# round down in binary floating point. Check every dimension independently.
for path, token0, cap in [(('waterTemperature',),'93','100'),(('phases',0,'target','end'),'7','8'),(('phases',0,'restriction'),'3','10'),(('phases',2,'restriction'),'2','8'),(('phases',0,'stopConditions','time'),'10000','60000'),(('globalStopConditions','weight'),'35','80'),(('recipe','coffeeIn'),'18','30')]:
    for v in (cap,cap+'.00000000000000000001','0','0.000000000000000000001'):
        d=copy.deepcopy(base);node=d
        for key in path[:-1]:node=node[key]
        node[path[-1]]='DECIMAL_TEST_VALUE';cases.append(encode(d).replace(b'"DECIMAL_TEST_VALUE"',v.encode()))
# ASCII mutations, so category-database differences cannot hide mismatches.
for _ in range(3000):
    b=bytearray(raw)
    for _ in range(rng.randrange(1,6)):b[rng.randrange(len(b))]=rng.randrange(128)
    cases.append(bytes(b))

with tempfile.TemporaryDirectory(prefix='gaggia-wp25-') as t:
    exe=pathlib.Path(t)/'gen3-preview-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_gen3_wire_preview.cpp'),'-o',str(exe)],check=True)
    result=subprocess.run([str(exe)],input=b''.join(struct.pack('<I',len(c))+c for c in cases),stdout=subprocess.PIPE,check=True,timeout=90)
lines=result.stdout.decode().splitlines();assert len(lines)==len(cases)
accepted=rejected=phases=values=screened=screen_blocked=0
for i,(raw,line) in enumerate(zip(cases,lines)):
    try:p=parse_profile_preview(raw)
    except Rejected:
        assert line=='REJECT',(i,raw[:500],line[:200]);rejected+=1;continue
    assert line.startswith('OK '),(i,raw[:500],line[:200]);accepted+=1
    it=iter(line.split()[1:]);screen=int(next(it))
    try:screen_preview(raw,POLICY)
    except Rejected:
        assert screen in (4,5),(i,screen,raw[:500]);screen_blocked+=1
    else:
        assert screen==0,(i,screen,raw[:500]);screened+=1
    count=int(next(it));assert count==len(p.phases);phases+=count
    issues=int(next(it));expected=0
    if 'global_manual_transition_not_supported' in p.issues:expected|=256
    if 'no_explicit_global_numeric_stop' in p.issues:expected|=64
    if 'weight_termination_not_qualified' in p.issues:expected|=128
    assert issues==expected
    def boolean(expected):assert int(next(it))==(-1 if expected is None else int(expected))
    def text(expected):
        start,n=map(int,next(it).split(':'));assert (json.loads(raw[start:start+n]) if n else None)==expected
    def number(expected):
        global values
        start,n,pos=map(int,next(it).split(':'));actual=Decimal(raw[start:start+n].decode()) if n else None
        assert actual==expected,(i,actual,expected);assert bool(pos)==(expected is not None and expected>0);values+=1
    boolean(p.global_stops.switch_to_manual_pressure);boolean(p.global_stops.switch_to_manual_flow)
    text(p.name);number(p.water_temperature_c)
    for v in (p.global_stops.time_ms,p.global_stops.weight_g,p.global_stops.water_ml,p.recipe.coffee_in_g,p.recipe.coffee_out_g,p.recipe.ratio):number(v)
    for j,v in enumerate(p.phases):
        assert int(next(it))==['FLOW','PRESSURE','MANUAL'].index(v.type.value)
        assert bool(int(next(it)))==(v.target is not None)
        assert int(next(it))==(['INSTANT','LINEAR','EASE_IN','EASE_OUT','EASE_IN_OUT'].index(v.target.curve.value) if v.target else 0)
        boolean(v.skip);flags=int(next(it));f=0
        for key,bit in [('manual_not_supported',1),('skip_mapping_not_qualified',2),('temperature_override_not_qualified',4),('volume_transition_not_qualified',8),('ramp_duration_unresolved',16),('ramp_start_unresolved',32),('no_explicit_numeric_stop',64)]:
            if f'phase_{j}_{key}' in p.issues:f|=bit
        if v.stops.weight_g is not None and v.stops.weight_g>0:f|=128
        assert flags==f,(i,j,flags,f)
        text(v.name);number(v.restriction);number(v.water_temperature_c)
        for x in ((v.target.start,v.target.end,v.target.time_ms,v.target.volume_wire) if v.target else (None,)*4):number(x)
        for x in (v.stops.time_ms,v.stops.pressure_above_bar,v.stops.pressure_below_bar,v.stops.flow_above_ml_s,v.stops.flow_below_ml_s,v.stops.weight_g,v.stops.water_in_phase_ml):number(x)
    assert next(it,None) is None
print(f'{len(cases)} differential inputs: {accepted} preview-only, {rejected} rejected; {phases} phases, {values} exact numeric presence/value comparisons; {screened} screening previews, {screen_blocked} screened out; zero executable.')
