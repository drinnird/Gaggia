#!/usr/bin/env python3
"""Check proposed component manifest against actual C++ text destinations."""
import json,re
from pathlib import Path
here=Path(__file__).resolve().parent
root=here.parent.parent
spec=json.loads((here/'nextion-page-contract.json').read_text())
assert spec['dimensions']==[320,240] and spec['model']=='unconfirmed'
wire=(root/'target/HmiPageWire.h').read_text()
fields=re.findall(r'"([a-z0-9]+\.[a-z0-9]+\.txt)"',wire.split('static_assert',1)[0])
assert len(fields)==len(set(fields))
manifest=[];pages=set();actions={20:['Profiles','Manual','Settings','Weight','Volume','Time'],21:['Local','Online','Refresh','Home'],22:['Minus5','Minus','Plus','Plus5','Off','Done'],23:['Flush','Home']}
for p in spec['pages']:
    assert p['id'] not in pages;pages.add(p['id']);ids=set();names=set()
    for c in p['components']:
        assert c['id'] not in ids and c['name'] not in names;ids.add(c['id']);names.add(c['name'])
        x,y,w,h=c['rect'];assert x>=0 and y>=0 and w>0 and h>0 and x+w<=320 and y+h<=240
        if c.get('global_scope'):
            assert c['max_text_bytes']==40;manifest.append(f"{p['name']}.{c['name']}.txt")
        if 'touch_action' in c:
            assert actions[p['id']][c['id']-1]==c['touch_action']
# Keep the original preview manifest as a historical subset with its exact
# geometry and touch-route assertions above. The authoritative hardware-facing
# runtime contract must account for EVERY fixed text destination, including
# pages implemented after the preview. Artwork/geometry is deferred.
assert set(manifest)<=set(fields),set(manifest)-set(fields)
native=json.loads((root/'sdk_probe/native-nextion-runtime-contract.json').read_text())
assert native['dimensions']==[320,240] and native['model']=='NX3224F028 Discovery'
actual=[];native_pages=set();unplaced=[]
for p in native['pages']:
    assert p['id'] not in native_pages;native_pages.add(p['id']);ids=set();names=set()
    for c in p['components']:
        assert c['id'] not in ids and c['name'] not in names;ids.add(c['id']);names.add(c['name'])
        if 'rect' in c:
            x,y,w,h=c['rect'];assert x>=0 and y>=0 and w>0 and h>0 and x+w<=320 and y+h<=240
        else:unplaced.append(f"{p['name']}.{c['name']}")
        if c.get('global_scope') and 'max_text_bytes' in c:
            assert c['max_text_bytes']==40;actual.append(f"{p['name']}.{c['name']}.txt")
assert len(actual)==len(set(actual)) and set(actual)==set(fields),(set(actual)-set(fields),set(fields)-set(actual))
assert set(manifest)<=set(actual)
print(f'Nextion contract: {len(pages)} historical preview pages; {len(native_pages)} native pages, all {len(fields)} fixed text destinations, unique component IDs and declared geometry verified. {len(unplaced)} native components still need editor placement; no compiled HMI claim.')
