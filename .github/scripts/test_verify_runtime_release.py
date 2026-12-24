#!/usr/bin/env python3
"""Synthetic gate fixtures, never a hardware or firmware build test."""
import copy, hashlib, json, pathlib, tempfile, zipfile
import verify_runtime_release as v
from flasher_v11_fixtures import fixed

def write_zip(path, entries):
    with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
        for name,data in entries.items():z.writestr(name,data)

def reject(fn):
    try:fn()
    except (ValueError,KeyError,zipfile.BadZipFile):return
    raise AssertionError('invalid release accepted')

def main():
    import struct
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td); b=p/'bundle'; b.mkdir(); commit='1'*40;run='12345';attempt='1';repo='drinnird/Gaggia'
        header=bytes([0xe9,1,2,0x20])+bytes(20);app=header+v.MARKER+v.REVISION_MARKER+b'WP60 RC8.3 DEVICE REGRESSION SUMMARY'+b' NON-FLASHABLE TEST ONLY'
        table=fixed('partitions.bin');parts={'bootloader.bin':header+b'fixture','partitions.bin':table,'boot_app0.bin':fixed('boot_app0.bin'),'firmware.bin':app}
        e=dict(build_completed_utc='2026-12-18T20:00:00+00:00',development_revision=60,network_bench=True,network_transport='http-and-tls12-open-ap-only',machine_driver_symbols=0,project_machine_driver_sources=0,forced_anchors=0,runtime_tasks=3,synthetic_controller_headers=25,synthetic_only=True,hardware_qualification=False,translation_units=['src/main.cpp'],binary_bytes=len(app),binary_sha256=v.digest(app))
        m=dict(firmware_version='WP60 RC8.3',build_completed_utc=e['build_completed_utc'],verified_source_checkpoint='50238071348-1',platformio='6.1.18',platform='espressif32@6.12.0',schema_version=1,development_revision=60,release_protocol='wp54-runtime-v1',kind='runtime-usb-bench',chip='esp32',flash_size_bytes=4194304,flash_mode='dio',flash_frequency_hz=40000000,monitor_baud=115200,machine_firmware=False,hardware_qualified=False,automatic_erase=False,requires_isolated_usb_module=True,synthetic_only=True,source_commit=commit,github_run_id=run,github_run_attempt=attempt,partitions=v.partition_table(table)[0],parts=[dict(path=n,offset=v.NAMES[n],bytes=len(d),sha256=v.digest(d)) for n,d in parts.items()])
        encode=lambda x:json.dumps(x).encode(); fw=dict(parts,**{'manifest.json':encode(m),'composition-evidence.json':encode(e),'README.txt':b'fixture only'})
        report=dict(suite='Gaggia WP60 fixture',overall='PASS',hardware_qualification='NOT PERFORMED',deployable_firmware=False,steps=[dict(name=n,status='PASS') for n in sorted(v.REQUIRED)]);ctx=dict(github_sha=commit,github_run_id=run,github_run_attempt=attempt)
        logs={'regression-cache-evidence.json':encode(dict(schema=1,key=None,force_full=False,reused=[],fresh_count=71)),'results.json':encode(report),'context.json':encode(ctx),'sdk-runtime-bench.json':encode(e),'source_commit.txt':commit.encode()+b'\n'};dp=b/f'Gaggia-diagnostics-{run}-{attempt}.zip'
        def build(f=fw,l=logs):
            write_zip(b/v.ASSET,f);write_zip(dp,l);(b/(v.ASSET+'.sha256')).write_text(v.digest((b/v.ASSET).read_bytes())+'  '+v.ASSET+'\n')
        def inspect():return v.inspect(b,dp,commit,run,attempt,repo)
        build();gate=inspect();assert gate['mandatory_stages']==71 and gate['overall']=='PASS' and gate['tag']==f'gaggia-wp54-validated-{run}-{attempt}'
        for extra in ('nested/firmware.bin','outer.zip','extra.txt'):
            build(dict(fw,**{extra:b'bad'}));reject(inspect)
        for mode in ('failed','missing','duplicate','unexpected'):
            r=copy.deepcopy(report)
            if mode=='failed':r['steps'][0]['status']='FAIL'
            elif mode=='missing':r['steps'].pop()
            elif mode=='duplicate':r['steps'].append(r['steps'][0])
            else:r['steps'][0]['name']='unexpected'
            build(l=dict(logs,**{'results.json':encode(r)}));reject(inspect)
        build(l=dict(logs,**{'context.json':encode(dict(ctx,github_sha='2'*40))}));reject(inspect)
        build(l=dict(logs,**{'sdk-runtime-bench.json':encode(dict(e,binary_sha256='0'*64))}));reject(inspect)
        build(f=dict(fw,**{'firmware.bin':app+b'tampered'}));reject(inspect)
        build(f=dict(fw,**{'manifest.json':encode(dict(m,machine_firmware=True))}));reject(inspect)
        build();(b/(v.ASSET+'.sha256')).write_text('wrong');reject(inspect)
        build(f=dict(fw,**{'manifest.json':encode(dict(m,development_revision=54))}));reject(inspect)
        build(f=dict(fw,**{'manifest.json':encode(dict(m,build_completed_utc='2026-12-18T21:00:00+00:00'))}));reject(inspect)
        build(f=dict(fw,**{'manifest.json':encode(dict(m,firmware_version='WP60 RC2'))}));reject(inspect)
        build(f=dict(fw,**{'composition-evidence.json':encode(dict(e,network_bench=False))}),l=dict(logs,**{'sdk-runtime-bench.json':encode(dict(e,network_bench=False))}));reject(inspect)
        build(f=dict(fw,**{'manifest.json':encode(dict(m,platformio='other'))}));reject(inspect)
        r=copy.deepcopy(report); stage=next(x for x in r['steps'] if x['name']=='machine_integration'); o=dict(repository=repo,branch='refs/heads/esp32-firmware',commit='a'*40,run='123',attempt='1'); log=b'Command: fixture\nPASS\n'; k='b'*64
        stage.update(execution='REUSED_VERIFIED',cache_key=k,origin=o,log_sha256=v.digest(log),log='machine_integration.txt',exit_code=0,seconds=0)
        c=dict(schema=1,key=k,force_full=False,reused=[dict(name=stage['name'],origin=o,log_sha256=v.digest(log))],fresh_count=70)
        reused_logs=dict(logs,**{'results.json':encode(r),'regression-cache-evidence.json':encode(c),'machine_integration.txt':log});build(l=reused_logs);assert inspect()['reused_verified_stages']==1
        build(l=dict(reused_logs,**{'machine_integration.txt':b'changed'}));reject(inspect)
        build(l=dict(reused_logs,**{'regression-cache-evidence.json':encode(dict(c,force_full=True))}));reject(inspect)
        build(l=dict(reused_logs,**{'regression-cache-evidence.json':encode(dict(c,fresh_count=71))}));reject(inspect)
        bad=copy.deepcopy(report);stage2=next(x for x in bad['steps'] if x['name']=='sdk_compile');stage2.update({a:b for a,b in stage.items() if a not in ('name',)});stage2['log']='sdk_compile.txt';bad_cache=dict(c,reused=[dict(name='sdk_compile',origin=o,log_sha256=v.digest(log))]);build(l=dict(logs,**{'results.json':encode(bad),'sdk_compile.txt':log,'regression-cache-evidence.json':encode(bad_cache)}));reject(inspect)
        build();assert inspect()['development_revision']==60 and inspect()['firmware_sha256']==v.digest((b/v.ASSET).read_bytes())
    print('PASS: 71-stage release-gate synthetic fixture; 21 rejection cases (flat ZIP, diagnostics, provenance, image, authority and checksum). No actual firmware or device.')
if __name__=='__main__':main()
