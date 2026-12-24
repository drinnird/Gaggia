#!/usr/bin/env python3
"""Synthetic display/serial smoke test. Never connect to an energized machine.
Default is offline dry run. Requires pyserial only for an isolated panel.
Does not emulate the controller, service, touch admission, Wi-Fi, or persistence.
"""
import argparse,json,time,re,struct
from pathlib import Path
ROOT=Path(__file__).resolve().parent
PROJECT=json.loads((ROOT/'editor-implementation.json').read_text()); PAGES={p['page_id']:p for p in PROJECT['pages']}
SAMPLES=json.loads((ROOT/'synthetic-fixtures.json').read_text()); END=b'\xff'*3
VARIANTS={
 'volume-armed':(20,{'volume':'45 mL','time':'--'}),
 'time-armed':(20,{'volume':'--','time':'30 s'}),
 'local':(21,{'status':'','row0':'IUIUIU Classic NS 93C','row1':'Londinium 8mLs 92C','row2':'Adaptive 93C','pg':'1 / 2'}),
 'online-preview':(21,{'status':'Native preview; not saved','row0':'Example profile','row1':'Use once','row2':'Back','pg':''}),
 'online-failed':(21,{'status':'Download failed','row0':'','row1':'','row2':'Back','pg':''}),
 'unsynced':(20,{'clock':'','pressure':'','temp':'','status':'Unavailable'}),
 'save-reselect':(20,{'status':'Saved - select stop again'}),
 'hidden-ssid':(30,{'ssid':'Example','mask':'7 characters','status':'Enter network name, then Next'}),
 'wifi-rollback':(27,{'status':'Restoring previous network'}),
 'wifi-forget':(27,{'status':'Tap Forget again to confirm'}),
 'rinse-release':(24,{'status':'Release brew switch'}),
 'thermal-reject':(31,{'status':'Controller rejected'})}

def command(text):
    assert text and all(32<=ord(c)<=126 for c in text)
    return text.encode('ascii')+END

def fixtures(pid,variant=None):
    p=PAGES[pid]; fields={a['objname']:a for a in p['components'] if a['vscope']=='global' and a['kind'] in ('text','button')}; values=SAMPLES[str(pid)].copy()
    if variant:
        want,override=VARIANTS[variant];assert pid==want;values.update(override)
    cmds=[]
    for name,val in values.items():
        if name not in fields:continue # manual labels are local; do not overwrite
        assert len(val)<=fields[name]['txt_maxl'] and re.fullmatch(r'[^"\\\x00-\x1f\x7f-\xff]*',val)
        cmds.append(f'{p["page_name"]}.{name}.txt="{val}"')
    if pid==20:
        for name,label in [('volume','vollabel'),('time','timlabel')]:
            active=variant==name+'-armed'
            cmds.extend([f'{name}.bco={8648 if active else 6437}',f'{name}.pco={61342 if active else 33971}',f'{name}.font={5 if active else 2}',f'{label}.bco={8648 if active else 6437}',f'{label}.pco={61342 if active else 33971}'])
    if pid==27:cmds+=['tsw 15,1','tsw 16,1','tsw 17,1']
    if pid==24:cmds+=['tsw 1,0' if variant=='rinse-release' else 'tsw 1,1']
    if pid==33:cmds+=['tsw 5,1','tsw 6,1']
    if pid==30:cmds+=['upper.val=0','symbols.val=0','tsw 5,1']
    if pid==31:cmds+=['tsw 5,1']
    if pid==32:cmds+=['tsw 2,1','tsw 3,1']
    if pid in (23,28):cmds+=['fill 23,39,272,120,0','line 23,140,160,54,32223','line 23,100,160,97,62575']
    cmds+=['dim=80'];return cmds

# Standard fixed-length frame parsing for the selected fixture, not a general transport.
def receive(s,until):
    while time.monotonic()<until:
        h=s.read(1)
        if not h:continue
        n={0x65:3,0x66:1,0x71:4}.get(h[0],0)
        payload=s.read(n);tail=s.read(3)
        if len(payload)==n and tail==END:yield h[0],payload
        else:print('Unexpected or partial serial frame (payload not logged)')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--page',type=int,choices=list(PAGES),default=20);p.add_argument('--state',choices=VARIANTS);p.add_argument('--port');p.add_argument('--isolated-panel',action='store_true',help='Confirm no ESP32/machine/actuator connection');p.add_argument('--seconds',type=int,default=15);p.add_argument('--self-test',action='store_true');a=p.parse_args()
    if a.self_test:
        count=0
        for pid in PAGES:
            for cmd in fixtures(pid):assert command(cmd).endswith(END);count+=1
        for variant,(pid,_) in VARIANTS.items():
            for cmd in fixtures(pid,variant):assert command(cmd).endswith(END);count+=1
        print(f'PASS: {count} offline synthetic commands checked for field capacity and framing. No panel connected.');return
    if a.state and VARIANTS[a.state][0]!=a.page:p.error('--state belongs to a different page')
    cmds=fixtures(a.page,a.state);print('SYNTHETIC fixture only. No real telemetry, Wi-Fi or controller authorization.')
    if not a.port:
        print('\n'.join([f'page {a.page}','sendme',*cmds]));return
    if not a.isolated_panel:p.error('Serial mode requires --isolated-panel; never connect the fixture to a machine.')
    import serial
    with serial.Serial(a.port,115200,timeout=0.15,write_timeout=1) as s:
        s.reset_input_buffer();s.write(command(f'page {a.page}'));s.write(command('sendme'))
        confirmed=False
        for h,d in receive(s,time.monotonic()+3):
            if h==0x66 and d==bytes([a.page]):confirmed=True;break
        if not confirmed:raise SystemExit('No matching page report. Verify boot baud, model and HMI. Nothing else sent.')
        for cmd in cmds:s.write(command(cmd));time.sleep(.035)
        print('Matching page reported. Touch controls to observe standard frame IDs; no actions will be executed.')
        end=time.monotonic()+max(1,min(60,a.seconds));pressed=None
        # Query manual values after a real matched Done pair; no profile is submitted.
        for h,d in receive(s,end):
            if h==0x65:
                pg,c,edge=d;print(f'touch page={pg} id={c} edge={edge}')
                if edge==1:pressed=(pg,c,time.monotonic())
                elif edge==0:
                    paired=pressed and pressed[:2]==(pg,c) and time.monotonic()-pressed[2]<=2
                    pressed=None
                    if paired and pg==29 and c==4:
                        for obj in ['mode','target','limit']:
                            s.write(command(f'get {obj}.val'));value=None
                            for hh,dd in receive(s,time.monotonic()+.5):
                                if hh==0x71:value=struct.unpack('<I',dd)[0];break
                            print(f'{obj}: {value if value is not None else "TIMEOUT"}')
            elif h==0x66:print(f'page report {d[0]}')
            elif h==0x71:print('unsolicited numeric response (not interpreted)')
            else:print(f'standard response header 0x{h:02x}')
if __name__=='__main__':main()
