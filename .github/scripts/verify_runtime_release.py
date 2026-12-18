#!/usr/bin/env python3
"""Fail-closed release gate. Never includes the machine SDK probe in a flash ZIP."""
import argparse, hashlib, json, os, pathlib, re, zipfile
from package_runtime_bench import partition_table, image, MARKER, FLASH_BYTES

ASSET = 'Gaggia-WP54-Runtime-USB-Bench.zip'
GATE = 'Gaggia-WP54-release-gate.json'
NAMES = {'bootloader.bin':0x1000,'partitions.bin':0x8000,'boot_app0.bin':0xe000,'firmware.bin':0x10000}
REQUIRED = set(json.loads(pathlib.Path(__file__).with_name('wp54_required_stages.json').read_text()))

def require(ok, msg):
    if not ok: raise ValueError(msg)

def digest(blob): return hashlib.sha256(blob).hexdigest()

def inspect(bundle, diagnostics, commit, run, attempt, repo):
    require(len(REQUIRED)==71, 'Required stage inventory changed')
    require(repo == 'drinnird/Gaggia', 'Unexpected repository')
    require(re.fullmatch('[0-9a-f]{40}',commit) and re.fullmatch('[0-9]{1,20}',run) and re.fullmatch('[0-9]{1,10}',attempt), 'Invalid build identity')
    with zipfile.ZipFile(diagnostics) as z:
        names=z.namelist()
        require(len(names)==len(set(names)) and all('/' not in n and '\\' not in n for n in names) and z.testzip() is None,'Diagnostics ZIP integrity')
        report=json.loads(z.read('results.json')); ctx=json.loads(z.read('context.json')); evidence=json.loads(z.read('sdk-runtime-bench.json'))
        require(report['overall']=='PASS' and report['hardware_qualification']=='NOT PERFORMED' and report['deployable_firmware'] is False,'Diagnostic gate failed')
        steps=report['steps']; actual={s['name'] for s in steps}
        require(len(steps)==len(actual)==71 and actual==REQUIRED and all(s['status']=='PASS' for s in steps),'Missing, duplicate, unexpected or failed diagnostic stages')
        require((ctx['github_sha'],ctx['github_run_id'],ctx['github_run_attempt'])==(commit,run,attempt),'Diagnostics run mismatch')
        require(commit in z.read('source_commit.txt').decode().splitlines(),'Checkout commit mismatch')
    path=bundle/ASSET; data=path.read_bytes(); sha=digest(data)
    require(0<len(data)<=4*1024*1024,'Invalid firmware ZIP size')
    require((bundle/(ASSET+'.sha256')).read_text()==sha+'  '+ASSET+'\n','Firmware checksum sidecar mismatch')
    with zipfile.ZipFile(path) as z:
        names=z.namelist()
        require(len(names)==7 and set(names)==set(NAMES)|{'manifest.json','composition-evidence.json','README.txt'} and z.testzip() is None,'Firmware ZIP must contain exactly seven root files, no nested ZIPs/folders')
        m=json.loads(z.read('manifest.json')); e=json.loads(z.read('composition-evidence.json'))
        require(e==evidence,'Composition evidence differs from inspected build')
        require((m['source_commit'],m['github_run_id'],m['github_run_attempt'])==(commit,run,attempt),'Firmware run mismatch')
        require(m['schema_version']==1 and m['kind']=='runtime-usb-bench' and m['chip']=='esp32' and m['flash_size_bytes']==FLASH_BYTES and m['flash_mode']=='dio' and m['flash_frequency_hz']==40000000 and m['monitor_baud']==115200,'Wrong flash target')
        require(m['machine_firmware'] is False and m['hardware_qualified'] is False and m['automatic_erase'] is False and m['requires_isolated_usb_module'] is True and m['synthetic_only'] is True,'Wrong firmware classification')
        require(e['synthetic_only'] is True and e['hardware_qualification'] is False and e['machine_driver_symbols']==e['project_machine_driver_sources']==e['forced_anchors']==0 and e['runtime_tasks']==2 and e['synthetic_controller_headers']==25 and e['translation_units']==['src/main.cpp'],'Wrong runtime composition')
        require(len(m['parts'])==4 and {p['path'] for p in m['parts']}==set(NAMES),'Wrong image count')
        for p in m['parts']:
            blob=z.read(p['path']); require(p['offset']==NAMES[p['path']] and p['bytes']==len(blob)>0 and p['sha256']==digest(blob),'Image metadata mismatch')
        app=z.read('firmware.bin'); boot=z.read('bootloader.bin'); table, capacity=partition_table(z.read('partitions.bin'))
        image(boot,'bootloader'); image(app,'application')
        require(table==m['partitions'] and MARKER in app and len(boot)<=0x7000 and len(z.read('boot_app0.bin'))==0x2000 and len(app)<=capacity,'Image region mismatch')
        require(e['binary_sha256']==digest(app) and e['binary_bytes']==len(app),'Inspected application mismatch')
    return {'schema_version':1,'kind':'gaggia-wp54-validated-runtime','repository':repo,'branch':'esp32-firmware','commit':commit,'run_id':run,'run_attempt':attempt,'tag':f'gaggia-wp54-validated-{run}-{attempt}','overall':'PASS','mandatory_stages':len(steps),'firmware_asset':ASSET,'firmware_sha256':sha,'firmware_bytes':len(data),'diagnostics_asset':diagnostics.name,'diagnostics_sha256':digest(diagnostics.read_bytes()),'machine_firmware':False,'hardware_qualified':False,'requires_isolated_usb_module':True}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--bundle',type=pathlib.Path,required=True);p.add_argument('--diagnostics',type=pathlib.Path,required=True);a=p.parse_args()
    result=inspect(a.bundle,a.diagnostics,os.environ['GITHUB_SHA'],os.environ['GITHUB_RUN_ID'],os.environ['GITHUB_RUN_ATTEMPT'],os.environ['GITHUB_REPOSITORY'])
    with (a.bundle/GATE).open('x') as f:json.dump(result,f,indent=2);f.write('\n')
    print(json.dumps(result,indent=2))
