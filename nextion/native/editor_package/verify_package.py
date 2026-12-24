#!/usr/bin/env python3
"""Static contract and layout validation, NOT a Nextion compiler."""
from pathlib import Path
import json,re,argparse
from itertools import combinations
root=Path(__file__).resolve().parent
parser=argparse.ArgumentParser();parser.add_argument('--source',type=Path,required=True,help='Verified RC10 tools/esp32_port directory');args=parser.parse_args()
original=json.loads((args.source/'sdk_probe/native-nextion-runtime-contract.json').read_text()); local=json.loads((root/'native-contract-original.json').read_text()); assert original==local
baseline=json.loads((root/'native-contract-rc10-baseline.json').read_text())
new_pages={p['id']:p for p in original['pages']}
for p in baseline['pages']:
    q=new_pages[p['id']];assert p['name']==q['name']
    for c in p['components']:
        a=q['components'][c['id']-1];assert (a['id'],a['name'],a['kind'])==(c['id'],c['name'],c['kind'])
        assert bool(a.get('global_scope'))==bool(c.get('global_scope')) and bool(a.get('send_component_id_press_release'))==bool(c.get('send_component_id_press_release'))
project=json.loads((root/'editor-implementation.json').read_text()); pp={p['page_id']:p for p in project['pages']}; assert list(pp)==[20,21,22,23,24,26,27,28,29,30,31,32,33,34]
assert len(project['page_placeholders'])==21
byname={}; base_count=0; touch_count=0; extras=[]
for p in original['pages']:
    pid=p['id']; page=pp[pid]; assert page['page_name']==p['name']; assert json.loads((root/'pages'/f'{pid:02d}_{p["name"]}.json').read_text())==page
    comps=page['components']; assert [c['id'] for c in comps]==list(range(1,len(comps)+1))
    byname[p['name']]={c['objname']:c for c in comps}
    for c in p['components']:
        a=comps[c['id']-1]; base_count+=1
        assert (c['name'],c['kind'])==(a['objname'],a['kind'])
        assert a['send_id_press']==a['send_id_release']==bool(c.get('send_component_id_press_release'))
        touch_count+=a['send_id_press']
        if c.get('global_scope'):assert a['vscope']=='global' and a['txt_maxl']>=c['max_text_bytes'] and a['txt']==''
        if c.get('hidden'):assert not a['visible_on_entry']
        if c['kind']=='slider':assert (a['minval'],a['maxval'],a['val'])==(c['minval'],c['maxval'],c['initial'])
    extras.extend((pid,c['id'],c['objname']) for c in comps[len(p['components']):])
    post=(root/page['postinitialize_file']).read_text(); assert post.rstrip().endswith('sendme')
    assert not re.search(r'(?m)^\s*(?:printh|prints|print|click|dims|sleep|page)\s+',post)
    for c in comps:
        r=c['rect']
        if c['kind'] in ['button','text','slider']:
            assert r is not None
            x,y,w,h=r;assert 0<=x and 0<=y and w>0 and h>0 and x+w<=320 and y+h<=240,(pid,c)
        else:assert r is None
        if c.get('release_event_file'):assert (root/'events'/f'{pid:02d}_{p["name"]}'/c['release_event_file']).is_file()
        if c.get('timer_event_file'):assert (root/'events'/f'{pid:02d}_{p["name"]}'/c['timer_event_file']).is_file()
    visible=[c for c in comps if c['rect'] and c['rect'][2]>1 and c['rect'][3]>1]
    def overlaps(a,b):
        x,y,w,h=a;X,Y,W,H=b;return x<X+W and X<x+w and y<Y+H and Y<y+h
    for a,b in combinations(visible,2):assert not overlaps(a['rect'],b['rect']),(pid,a['objname'],b['objname'])
    if pid in [23,28]:
        for a in visible:assert not overlaps(a['rect'],[23,39,272,120]),(pid,a['objname'])
assert extras==[(21,13,'tabseen'),(21,14,'tabtimer'),(29,10,'digits')]
wire=(args.source/'target/HmiPageWire.h').read_text();fields=re.findall(r'"([a-z0-9]+\.[a-z0-9]+\.txt)"',wire.split('static_assert')[0]);
for field in fields:
    page,comp,_=field.split('.'); a=byname[page][comp];assert a['vscope']=='global' and a['txt_maxl']>=40
keyboard=next(p for p in original['pages'] if p['id']==30); k=byname['wifikey']; event=(root/'events/30_wifikey/49_keytimer-timer.txt').read_text(); assert event.startswith(keyboard['components'][-1]['timer_event'])
assert k['upper']['initial']==k['symbols']['initial']==0 and k['lastmode']['initial']==255 and k['keytimer']['tim']==100
assert k['connect']['initial_touch_enabled']==False
for i,c in enumerate(keyboard['components'][9:45]):assert c['id']==10+i and c['name']==f'k{i}'
manual=(root/'events/29_manual/page-postinitialize.txt').read_text(); assert 'mode.val=0' in manual and 'target.val=1' in manual and 'limit.val=1' in manual
link=(args.source/'sdk_probe/src/native_nextion_link.h').read_text(); assert '"get mode.val","get target.val","get limit.val"' in link
for eventfile in (root/'events').rglob('*.txt'):
    text=eventfile.read_text();assert not re.search(r'(?m)^\s*(?:printh|prints|print|click|page|dims|sleep)\s+',text),eventfile
print(f'PASS: {len(pp)} native pages; {base_count} runtime contract objects (original IDs preserved); {len(extras)} appended local helper objects; {touch_count} paired touch controls; {len(fields)} global UART text destinations.')
print('PASS: all visual bounds valid, zero intersecting visible component rectangles, no graph rectangle overlay, all postinitialize page reports, exact original keyboard timer prefix, manual query order and range retained.')
print('LIMIT: static source/package checks only; Nextion compiler, actual font metrics, serial timing and panel behavior NOT tested.')
