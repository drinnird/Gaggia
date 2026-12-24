#!/usr/bin/env python3
"""Synthetic package and source gate regression; never emits flashable images."""
import copy
import hashlib
import json
import shutil
import tempfile
import zipfile
from pathlib import Path
import build_isolated_web as b
from inspect_partition_budget import EXPECTED, ENTRY

def reject(fn):
    try: fn()
    except (ValueError, OSError, KeyError): return
    raise AssertionError('Invalid candidate accepted')

def main():
    source=b.PORT; baseline=b.inspect_source(source)
    assert not any("legacy_hmi/" in n or n.endswith("HmiMainProfile.h") for n in baseline)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp); staged=tmp/'staged'; staged.mkdir()
        for n in b.ALLOWED:
            dest=staged/n;dest.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(source/n,dest)
        assert b.inspect_source(staged,True)==baseline
        extra=staged/'isolated_web/src/extra.cpp';extra.write_text('// extra');reject(lambda:b.inspect_source(staged,True));extra.unlink()
        main=staged/'isolated_web/src/main.cpp';original=main.read_text()
        for addition in ('\nvoid x(){digitalWrite(1,1);}', '\n#include "unreviewed.h"'):
            main.write_text(original+addition);reject(lambda:b.inspect_source(staged,True))
        main.unlink();main.symlink_to(source/'isolated_web/src/main.cpp');reject(lambda:b.inspect_source(staged,True));main.unlink();main.write_text(original)
        symbols='\n'.join('00001000 T '+x for x in ('webWorker(void*)','mbedtls_ssl_handshake_step','WiFiAPClass::softAP','mbedtls_md_hmac_update','esp_wifi_set_storage'))
        b.check_symbols(symbols);reject(lambda:b.check_symbols(symbols+'\n00001000 T gpio_isr_handler_add'));reject(lambda:b.check_symbols(symbols+'\n00001000 T LegacyHmiProfileAccess::editLocalMain')); reject(lambda:b.check_symbols(''))
        b.package_helpers();from flasher_v11_fixtures import fixed
        table=b''.join(ENTRY.pack(0x50aa,t,s,o,z,n.encode(),f) for n,t,s,o,z,f in EXPECTED)
        table+=b'\xeb\xeb'+b'\xff'*14+hashlib.md5(table).digest();table=table.ljust(0xc00,b'\xff')
        header=bytes([0xe9,1,2,0x20])+bytes(20);fw=header+b.MARKER+b.BANNER+b'SYNTHETIC TEST FIXTURE ONLY'
        files={'bootloader.bin':header+b'fixture','partitions.bin':table,'boot_app0.bin':fixed('boot_app0.bin'),'firmware.bin':fw}
        commit='1'*40;run='123';attempt='1';out=tmp/'package';out.mkdir()
        meta=dict(schema_version=1,firmware_version='WP60 RC10-integrated',release_protocol='wp60-web-usb-candidate-v1',kind='isolated-web-usb-candidate',chip='esp32',flash_size_bytes=4194304,flash_mode='dio',flash_frequency_hz=40000000,monitor_baud=115200,source_commit=commit,github_run_id=run,github_run_attempt=attempt,warning=b.WARNING,machine_firmware=False,hardware_qualified=False,synthetic_only=True,requires_isolated_usb_module=True,automatic_erase=False)
        meta['parts']=[dict(path=n,offset=o,bytes=len(files[n]),sha256=b.digest(files[n])) for n,o in zip(files,(0x1000,0x8000,0xe000,0x10000))]
        meta['partitions']=[dict(name=n,type=t,subtype=s,offset=o,size=z,flags=f) for n,t,s,o,z,f in EXPECTED]
        size_log='RAM: [=] (used 10000 bytes from 327680 bytes)\nFlash: [=] (used 10000 bytes from 1835008 bytes)\n'
        ev=dict(source_sha256=baseline,source_commit=commit,run_id=run,run_attempt=attempt,physical_authority=False,hardware_qualified=False,project_translation_units=['isolated_web/src/main.cpp'],elf_sha256='2'*64,firmware_sha256=b.digest(fw),partition_budget=b.image_budget(size_log,len(fw)))
        def write(m=meta,e=ev,f=files):
            with zipfile.ZipFile(out/b.NAME,'w') as z:
                for n,v in f.items():z.writestr(n,v)
                z.writestr('manifest.json',json.dumps(m));z.writestr('composition-evidence.json',json.dumps(e));z.writestr('README.txt','SYNTHETIC FIXTURE')
            (out/(b.NAME+'.sha256')).write_text(b.digest((out/b.NAME).read_bytes())+'  '+b.NAME+'\n')
        def verify():return b.verify(out,source,commit,run,attempt)
        write();assert verify()
        archive=tmp/'diagnostics.zip'
        def diagnostic(evidence):
            with zipfile.ZipFile(archive,'w') as z:
                z.writestr('sdk_web_candidate_evidence.json',json.dumps(evidence));z.writestr('sdk_web_candidate_compile.txt',size_log);z.writestr('sdk_web_candidate_envdump.txt','synthetic');z.writestr('sdk_web_candidate_symbols.txt',symbols)
        diagnostic(ev);assert b.verify(out,source,commit,run,attempt,archive)
        diagnostic({**ev,'elf_sha256':'0'*64});reject(lambda:b.verify(out,source,commit,run,attempt,archive))
        for key,value in [('machine_firmware',True),('hardware_qualified',True),('automatic_erase',True),('source_commit','0'*40),('release_protocol','wp54-runtime-v1'),('partitions',[])]:
            write({**meta,key:value});reject(verify)
        write(e={**ev,'physical_authority':True});reject(verify)
        write(e={**ev,'source_sha256':{}});reject(verify)
        write(f={**files,'firmware.bin':fw+b'changed'});reject(verify)
        write();(out/(b.NAME+'.sha256')).write_text('wrong');reject(verify)
    print('PASS: isolated source staging, forbidden source/symbols, distinct package identity, provenance, authority, layout and checksum rejection fixtures. No SDK or firmware.')
if __name__=='__main__':main()
