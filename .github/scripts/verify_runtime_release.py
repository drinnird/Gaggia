#!/usr/bin/env python3
"""Fail-closed release gate. Never includes the machine SDK probe in a flash ZIP."""
import argparse, hashlib, json, os, pathlib, re, zipfile, sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[2]/"esp32-dev/tools/esp32_port/diagnostics"))
from regression_cache import ALLOW, valid_origin
from package_runtime_bench import partition_table, image, MARKER, REVISION_MARKER, FLASH_BYTES, fixed_compatible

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
        require(report['suite'].startswith('Gaggia WP60 '),'Wrong diagnostic revision')
        require(report['overall']=='PASS' and report['hardware_qualification']=='NOT PERFORMED' and report['deployable_firmware'] is False,'Diagnostic gate failed')
        steps=report['steps']; actual={s['name'] for s in steps}
        require(len(steps)==len(actual)==71 and actual==REQUIRED and all(s['status']=='PASS' for s in steps),'Missing, duplicate, unexpected or failed diagnostic stages')
        cache=json.loads(z.read('regression-cache-evidence.json'))
        reused=[s for s in steps if s.get('execution')=='REUSED_VERIFIED']
        require(cache['schema']==1 and cache['fresh_count']==71-len(reused) and isinstance(cache['force_full'],bool),'Cache evidence count mismatch')
        require(not reused or (not cache['force_full'] and isinstance(cache['key'],str) and re.fullmatch('[0-9a-f]{64}',cache['key'])),'Invalid cache key/full-run claim')
        expected=[]
        for s in reused:
            require(s['name'] in ALLOW and s['cache_key']==cache['key'] and valid_origin(s['origin']) and s['exit_code']==0 and s['seconds']==0,'Disallowed or invalid reused stage')
            require(s['log']==s['name']+'.txt' and digest(z.read(s['log']))==s['log_sha256'],'Reused log integrity mismatch')
            expected.append(dict(name=s['name'],origin=s['origin'],log_sha256=s['log_sha256']))
        require(cache['reused']==expected,'Cache provenance mismatch')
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
        require(m['development_revision']==60 and m['release_protocol']=='wp54-runtime-v1' and e['development_revision']==60 and e['network_bench'] is True and e['network_transport']=='http-and-tls12-open-ap-only','WP60 revision or network composition mismatch')
        require(m['schema_version']==1 and m['kind']=='runtime-usb-bench' and m['chip']=='esp32' and m['flash_size_bytes']==FLASH_BYTES and m['flash_mode']=='dio' and m['flash_frequency_hz']==40000000 and m['monitor_baud']==115200,'Wrong flash target')
        require(m['verified_source_checkpoint']=='50238071348-1' and m['platformio']=='6.1.18' and m['platform']=='espressif32@6.12.0','Existing flasher source/toolchain contract mismatch')
        require(m['machine_firmware'] is False and m['hardware_qualified'] is False and m['automatic_erase'] is False and m['requires_isolated_usb_module'] is True and m['synthetic_only'] is True,'Wrong firmware classification')
        require(e['synthetic_only'] is True and e['hardware_qualification'] is False and e['machine_driver_symbols']==e['project_machine_driver_sources']==e['forced_anchors']==0 and e['runtime_tasks']==3 and e['synthetic_controller_headers']==25 and e['translation_units']==['src/main.cpp'],'Wrong runtime composition')
        require(len(m['parts'])==4 and {p['path'] for p in m['parts']}==set(NAMES),'Wrong image count')
        for p in m['parts']:
            blob=z.read(p['path']); require(p['offset']==NAMES[p['path']] and p['bytes']==len(blob)>0 and p['sha256']==digest(blob),'Image metadata mismatch'); require(fixed_compatible(p['path'],blob),'Existing flasher fixed image mismatch')
        app=z.read('firmware.bin'); boot=z.read('bootloader.bin'); table, capacity=partition_table(z.read('partitions.bin'))
        image(boot,'bootloader'); image(app,'application')
        require(len(table)==6 and table==m['partitions'] and MARKER in app and REVISION_MARKER in app and b"WP60 RC8.3 DEVICE REGRESSION SUMMARY" in app and len(boot)<=0x7000 and len(z.read('boot_app0.bin'))==0x2000 and len(app)<=capacity,'Image region mismatch')
        require(e['binary_sha256']==digest(app) and e['binary_bytes']==len(app),'Inspected application mismatch')
    require(m['firmware_version']=='WP60 RC8.3' and m['build_completed_utc']==e['build_completed_utc'] and re.fullmatch(r'\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\+00:00',m['build_completed_utc']) is not None,'Invalid build identity')
    return {'schema_version':1,'firmware_version':m['firmware_version'],'build_completed_utc':m['build_completed_utc'],'development_revision':60,'release_protocol':'wp54-runtime-v1','kind':'gaggia-wp54-validated-runtime','repository':repo,'branch':'esp32-firmware','commit':commit,'run_id':run,'run_attempt':attempt,'tag':f'gaggia-wp54-validated-{run}-{attempt}','overall':'PASS','mandatory_stages':len(steps),'fresh_stages':cache['fresh_count'],'reused_verified_stages':len(reused),'firmware_asset':ASSET,'firmware_sha256':sha,'firmware_bytes':len(data),'diagnostics_asset':diagnostics.name,'diagnostics_sha256':digest(diagnostics.read_bytes()),'machine_firmware':False,'hardware_qualified':False,'requires_isolated_usb_module':True}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--bundle',type=pathlib.Path,required=True);p.add_argument('--diagnostics',type=pathlib.Path,required=True);a=p.parse_args()
    result=inspect(a.bundle,a.diagnostics,os.environ['GITHUB_SHA'],os.environ['GITHUB_RUN_ID'],os.environ['GITHUB_RUN_ATTEMPT'],os.environ['GITHUB_REPOSITORY'])
    with (a.bundle/GATE).open('x') as f:json.dump(result,f,indent=2);f.write('\n')
    print(json.dumps(result,indent=2))
