#!/usr/bin/env python3
import copy
import json
import pathlib
import subprocess
import sys
from pack_delivery_evidence import pack

def fixture():
    docs=[]
    for i in range(6):
        rate=(100,120,50,60,100,120)[i];hz=rate//2 if rate>60 else rate
        start=1000000+i*20000000;total=1000+i*2000;initial=total;rows=[];volume=0
        p=2+3*(i%3)+(.25 if i>=3 else 0)
        for j in range(250):
            t=start+(j+1)*50000;clicks=2;total+=clicks
            volume+=clicks*(.285-.045-.024*p-.0015*p*p+.000685*p**3-.000045*p**4)*60/hz
            rows.append(dict(count_us=str(t),activations=str(total),pressure_us=str(t-5000),pressure_bar=p,edge_rate=rate))
        end=start+250*50000
        docs.append(dict(schema=1,interval=dict(state='complete',shot_id=str(i+1),initial_us=str(start),initial_activations=str(initial),end_us=str(end),edge_rate=rate,count=len(rows),reference_volume_required=True),windows=rows,reference_ml=volume,reference_start_us=str(start),reference_end_us=str(end)))
    return docs

if __name__=='__main__':
    dest=pathlib.Path(sys.argv[1]);docs=fixture()
    for edit in (lambda d:d[0].update(reference_ml=None),lambda d:d[0].update(reference_end_us='1'),lambda d:d[1]['interval'].update(shot_id='1'),lambda d:d[0]['windows'][0].update(edge_rate=60)):
        bad=copy.deepcopy(docs);edit(bad)
        try:pack(bad)
        except ValueError:pass
        else:raise AssertionError('Invalid evidence accepted')
    paths=[]
    for i,d in enumerate(docs):
        path=dest/f'capture-{i}.json';path.write_text(json.dumps(d));paths.append(str(path))
    subprocess.run([sys.executable,str(pathlib.Path(__file__).with_name('pack_delivery_evidence.py')),str(dest/'bundle.gdi'),*paths],check=True)

    native=copy.deepcopy(docs)
    for i,d in enumerate(native): d['interval'].update(boot_id='0123456789abcdef',token=i+1)
    wizard=dest/'wizard.json';wizard.write_text(json.dumps(dict(schema=1,captures=native)))
    subprocess.run([sys.executable,str(pathlib.Path(__file__).with_name('pack_delivery_evidence.py')),str(dest/'wizard.gdi'),str(wizard)],check=True)
    assert (dest/'wizard.gdi').read_bytes()==(dest/'bundle.gdi').read_bytes()
    native[-1]['interval']['boot_id']='fedcba9876543210'
    try:pack(native)
    except ValueError:pass
    else:raise AssertionError('Mixed boots accepted')
    print('PASS: native wizard bundle matches existing GDI1 bytes; mixed boot rejected')
