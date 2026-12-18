#!/usr/bin/env python3
"""Synthetic gate fixtures, never a hardware or firmware build test."""
import copy, hashlib, json, pathlib, tempfile, zipfile
import verify_runtime_release as v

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
        header=bytes([0xe9,1,2,0x20])+bytes(20);app=header+v.MARKER+b' NON-FLASHABLE TEST ONLY'
        rows=b''.join(struct.pack('<HBBII16sI',0x50aa,k,t,o,s,n.encode(),0) for k,t,o,s,n in [(1,2,0x9000,0x5000,'nvs'),(1,0,0xe000,0x2000,'otadata'),(0,16,0x10000,0x140000,'app0'),(0,17,0x150000,0x140000,'app1')]);table=rows+b'\xeb\xeb'+b'\xff'*14+hashlib.md5(rows).digest();table+=b'\xff'*(0xc00-len(table));parts={'bootloader.bin':header+b'fixture','partitions.bin':table,'boot_app0.bin':b'\xff'*0x2000,'firmware.bin':app}
        e=dict(machine_driver_symbols=0,project_machine_driver_sources=0,forced_anchors=0,runtime_tasks=2,synthetic_controller_headers=25,synthetic_only=True,hardware_qualification=False,translation_units=['src/main.cpp'],binary_bytes=len(app),binary_sha256=v.digest(app))
        m=dict(schema_version=1,kind='runtime-usb-bench',chip='esp32',flash_size_bytes=4194304,flash_mode='dio',flash_frequency_hz=40000000,monitor_baud=115200,machine_firmware=False,hardware_qualified=False,automatic_erase=False,requires_isolated_usb_module=True,synthetic_only=True,source_commit=commit,github_run_id=run,github_run_attempt=attempt,partitions=v.partition_table(table)[0],parts=[dict(path=n,offset=v.NAMES[n],bytes=len(d),sha256=v.digest(d)) for n,d in parts.items()])
        encode=lambda x:json.dumps(x).encode(); fw=dict(parts,**{'manifest.json':encode(m),'composition-evidence.json':encode(e),'README.txt':b'fixture only'})
        report=dict(overall='PASS',hardware_qualification='NOT PERFORMED',deployable_firmware=False,steps=[dict(name=n,status='PASS') for n in sorted(v.REQUIRED)]);ctx=dict(github_sha=commit,github_run_id=run,github_run_attempt=attempt)
        logs={'results.json':encode(report),'context.json':encode(ctx),'sdk-runtime-bench.json':encode(e),'source_commit.txt':commit.encode()+b'\n'};dp=b/f'Gaggia-diagnostics-{run}-{attempt}.zip'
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
        build();assert inspect()['firmware_sha256']==v.digest((b/v.ASSET).read_bytes())
    print('PASS: 71-stage release-gate synthetic fixture; 12 rejection cases (flat ZIP, diagnostics, provenance, image, authority and checksum). No actual firmware or device.')
if __name__=='__main__':main()
