#!/usr/bin/env python3
"""Build and inspect an independent synthetic web USB candidate in CI.
No upload, device interaction or production source. Explicit test-only network and journal adapters.
The historical WP54 flat package is never modified or relabelled.
"""
import argparse
import ast
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile
from inspect_partition_budget import binary_layout, check_layout, csv_layout, image_budget, largest_symbols

PORT=Path(__file__).resolve().parent.parent
ENV='esp32-wroom-web-usb'
NAME='Gaggia-WP60-RC10-integrated-Web-USB-Candidate.zip'
MARKER=b'GAGGIA WP60 RC10-integrated WEB USB CANDIDATE - MACHINE DISCONNECTED'
BANNER=b'USB-ONLY SYNTHETIC WEB TEST'
WARNING='USB-ISOLATED SYNTHETIC WEB CANDIDATE ONLY. Original 4 MiB ESP32 module, powered solely by USB, physically disconnected from the machine, adapter, mains, sensors and actuators. No operational firmware or physical qualification. This is a distinct partition layout; overwrites bootloader, partition table, OTA selection and application. Do not erase or flash automatically. Existing WP54-protocol flasher compatibility is not established.'
# Frozen reviewed dependency closure. Never copy arbitrary checkout sources.
ALLOWED=set('''
control/ControlPrimitives.h
control/ServicePrimitives.h
control/NextionIntake.h
isolated_web/partitions_web_4mb.csv
isolated_web/platformio.ini
isolated_web/src/IsolatedApEndpoint.h
isolated_web/src/IsolatedHmac.h
isolated_web/src/NetworkClock.h
isolated_web/src/TestPreferenceNvs.h
isolated_web/src/StationJoin.h
isolated_web/src/ScanSession.h
host/lcd_preview/WifiScanCatalog.h
host/lcd_preview/WifiProvisioningGate.h
isolated_web/src/SyntheticWebInputs.h
isolated_web/src/SyntheticBrewRuntime.h
isolated_web/src/SyntheticPumpWizard.h
target/RinseIntent.h
isolated_web/src/main.cpp
psm/PsmCore.h
psm/PumpTimingModel.h
psm/TimingInline.h
target/Acquisition.h
target/AdaptiveProfilePreview.h
target/AdaptiveRelief.h
target/AdaptiveRuntimeObserver.h
target/BoundedTextWriter.h
target/BrewControl.h
target/AutoStopPolicy.h
target/CalibrationEvidence.h
target/CommunityPreviewApi.h
target/DashboardAsset.h
target/DeliveryCalibration.h
target/Gen3Compatibility.h
target/Gen3ProfilePreview.h
target/HttpRequestFrame.h
target/HttpsLifecycle.h
target/IsolatedDashboardAsset.h
target/PasswordlessDashboardAsset.h
target/PersistenceOwner.h
target/StopTargetJournal.h
target/StopPreferenceService.h
target/DisplayPreferenceJournal.h
target/DisplayPreferenceService.h
target/DeviceTimeZone.h
target/HmiClockText.h
target/HmiLocalCatalog.h
target/HmiPageWire.h
target/HmiBenchSession.h
target/HmiGraphWire.h
target/HmiDisplayEdit.h
target/HmiManualSelection.h
host/lcd_preview/GraphProjection.h
host/lcd_preview/BrewScreenState.h
target/LocalCatalogCommand.h
target/ProfileJournal.h
target/LegacyProgram.h
target/LinePhase.h
target/LiveTelemetry.h
target/LocalInputs.h
target/MachineSettingsApi.h
target/MachineShadow.h
target/PumpMaintenanceControl.h
target/MonitorApi.h
target/NativeProfileJson.h
target/OperationalStatus.h
target/ProfileApi.h
target/TemporaryProfileApi.h
profile_security/temporary_native_draft.h
target/ProfileCatalog.h
target/ProfileEditor.h
target/ProfileLibrary.h
target/FactoryProfiles.h
target/ProfileSelection.h
target/PumpRegulation.h
target/PumpWizardEvidence.h
target/PumpWizardSequence.h
target/PumpMaintenanceSession.h
target/PumpCalibrationRegistry.h
target/WizardServiceCoordinator.h
target/WizardRuntimeHandoff.h
target/WizardStageRecorder.h
target/SessionCoordinator.h
target/ShadowPump.h
target/ShadowTransaction.h
target/ShotEstimator.h
target/ShotTrace.h
target/TaskLaunch.h
target/TelemetryJson.h
target/ThermalPlan.h
target/ThermalPreferenceApi.h
target/WebConnection.h
target/WebHeaders.h
target/WebPassword.h
target/WebSession.h
target/WebTransportPump.h
target/WizardCaptureService.h
target/WizardServiceMailbox.h
target/WizardUiApi.h
'''.split())
FORBIDDEN=('digitalWrite(', 'pinMode(', 'gpio_set_', 'attachInterrupt(', 'launchShadowTasks(', 'LittleFS.', 'Preferences ', 'WiFi.begin(', 'WIFI_STA', 'WIFI_AP_STA', 'esp_wifi_connect(', 'WIFI_STORAGE_FLASH', 'analogWrite(', 'ledcWrite(')

def require(ok,msg):
    if not ok: raise ValueError(msg)

def digest(data): return hashlib.sha256(data).hexdigest()
def source_manifest(root):
    manifest={}
    for name in sorted(ALLOWED):
        p=root/name
        require(p.is_file() and not any((root/Path(*Path(name).parts[:i])).is_symlink() for i in range(1,len(Path(name).parts)+1)), 'Missing or unsafe input '+name)
        manifest[name]=digest(p.read_bytes())
    return manifest

def inspect_source(root, exact=False):
    manifest=source_manifest(root)
    if exact:
        actual={p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file() and '.pio' not in p.relative_to(root).parts}
        require(actual==ALLOWED,'Unreviewed staged source')
    candidate=root/'isolated_web'
    require({p.relative_to(root).as_posix() for p in candidate.rglob('*') if p.is_file() and '.pio' not in p.relative_to(root).parts}=={n for n in ALLOWED if n.startswith('isolated_web/')},'Unexpected web project files')
    c=configparser.ConfigParser(interpolation=None); c.read(candidate/'platformio.ini'); require(c.sections()==['env:'+ENV],'Wrong environment')
    e=c[c.sections()[0]]
    require(dict(e)=={'platform':'espressif32@6.12.0','board':'esp32dev','framework':'arduino','platform_packages':'\nframework-arduinoespressif32@3.20017.0\ntoolchain-xtensa-esp32@8.4.0+2021r2-patch5','board_build.partitions':'partitions_web_4mb.csv','board_upload.maximum_size':'1835008','build_unflags':'-std=gnu++11','build_flags':'-std=gnu++17 -fno-fast-math -DGAGGIA_ISOLATED_WEB_USB=1','monitor_speed':'115200'},'Unreviewed build configuration')
    check_layout(csv_layout((candidate/'partitions_web_4mb.csv').read_text()))
    for n in ALLOWED:
        if not n.endswith(('.h','.cpp')): continue
        text=(root/n).read_text()
        # Generated HTML is not executable C++ machine-driver source.
        if not n.endswith('DashboardAsset.h'):
            require(not any(x in text for x in FORBIDDEN if not (n in ('isolated_web/src/main.cpp','isolated_web/src/IsolatedApEndpoint.h') and x in ('WIFI_STA','WIFI_AP_STA')) and not (n=='isolated_web/src/main.cpp' and x=='WiFi.begin(')),'Forbidden project source: '+n)
        for inc in re.findall(r'^\s*#\s*include\s*"([^"\n]+)"',text,re.M):
            p=(root/n).parent/inc
            require(p.resolve().is_relative_to(root.resolve()) and p.resolve().relative_to(root.resolve()).as_posix() in ALLOWED,'Unreviewed include '+n+': '+inc)
    main=(candidate/'src/main.cpp').read_text(); tls=(candidate/'src/IsolatedApEndpoint.h').read_text()
    require(MARKER.decode() in main and BANNER.decode() in (root/'target/PasswordlessDashboardAsset.h').read_text(),'Missing isolated identity')
    require(main.count('xTaskCreatePinnedToCore(')==1 and 'webWorker,"web_usb",32768' in main,'Unexpected project task composition')
    require('WiFi.persistent(false)' in main and 'WIFI_STORAGE_RAM' in main and 'WiFi.softAP("Gaggia-RC844-Web-USB",nullptr' in main and 'sessions.revokeAll()' in main and 'GAGGIA_USB_PASSWORDLESS' in main and 'local.sin_port=htons(443)' in tls and 'local.sin_port=htons(80)' in tls and 'web->conn.setCaptivePortal(!station)' in main,'Unexpected AP/lifecycle policy')
    require('nvs_open("gaggia-test"' in main and 'esp_partition_erase_range(p,at,Span)' in main and 'WiFi.begin(wanted->ssid,wanted->pass)' in main,'Unexpected test storage or station policy')
    return manifest

def check_symbols(text):
    symbols=[line for line in text.splitlines() if re.search(r'\s[TtWw]\s',line)]
    for bad in ('LegacyHmiProfileAccess', 'HmiSelectionBridge', 'editLocalMain', 'editLocalPhase', 'gaggia_', 'launchShadowTasks', 'EspDisplayRx', 'EspAcquisition', 'zeroEdge(', 'alarmExpired(', 'gaggia::target::physical', 'gpio_isr_handler_add'):
        require(not any(bad in s for s in symbols),'Unexpected machine/anchor symbol '+bad)
    for required in ('webWorker(void*)','mbedtls_ssl_handshake_step','WiFiAPClass::softAP','esp_wifi_set_storage'):
        require(any(required in s for s in symbols),'Missing native runtime symbol '+required)

# Local image parsing retained for the optional isolated web test.
FIXED_IMAGES = {
    'partitions.bin': (3072, '148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1'),
    'boot_app0.bin': (8192, 'f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0'),
}

def fixed_compatible(name, blob):
    return name not in FIXED_IMAGES or (len(blob), hashlib.sha256(blob).hexdigest()) == FIXED_IMAGES[name]

def extra_images(text):
    # Read only the list from SCons envdump, never evaluate its code or other values.
    m = re.search(r"['\"]FLASH_EXTRA_IMAGES['\"]\s*:\s*", text)
    require(m is not None, 'No FLASH_EXTRA_IMAGES in resolved PlatformIO environment')
    tail = text[m.end():].lstrip()
    require(tail.startswith('['), 'Unexpected flash image list')
    # Find balanced brackets, accounting for quoted strings and escape sequences.
    depth = 0
    quote = None
    escaped = False
    for i, c in enumerate(tail):
        if quote:
            if escaped:
                escaped = False
            elif c == '\\':
                escaped = True
            elif c == quote:
                quote = None
        elif c in "'\"":
            quote = c
        elif c == '[':
            depth += 1
        elif c == ']':
            depth -= 1
            if not depth:
                value = ast.literal_eval(tail[:i + 1])
                require(isinstance(value, list), 'Bad flash image list')
                result = {}
                for pair in value:
                    require(isinstance(pair, (list, tuple)) and len(pair) == 2 and isinstance(pair[1], str), 'Bad flash image entry')
                    offset = int(str(pair[0]), 0)
                    require(offset not in result, 'Duplicate flash address')
                    result[offset] = pair[1]
                require(set(result) == {0x1000, 0x8000, 0xe000}, 'Unexpected framework flash offsets')
                return result
    raise ValueError('Incomplete flash image list')

def image(data, label):
    require(len(data) >= 24 and data[0] == 0xe9 and data[1] > 0, label + ': invalid ESP image header')
    require(int.from_bytes(data[12:14], 'little') == 0, label + ': not original ESP32')
    require(data[3] == 0x20 and data[2] == 2, label + ': expected 4 MB / 40 MHz / DIO header')

def package_helpers():
    sys.path.insert(0,str(PORT.parents[2]/'.github/scripts'))
    return extra_images,image,fixed_compatible

def run_logged(cmd,cwd,env,log,timeout):
    with log.open('x') as f:
        subprocess.run([str(x) for x in cmd],cwd=cwd,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=timeout)


def build(source,pio,core,nm,out,logs,env):
    source=source.resolve(); manifest=inspect_source(source)
    extra_images,image,fixed_compatible=package_helpers()
    require(not out.exists(),'Candidate output already exists')
    with tempfile.TemporaryDirectory(prefix='gaggia-web-stage-') as td:
        stage=Path(td)
        for n in sorted(ALLOWED):
            f=stage/n;f.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(source/n,f)
        require(inspect_source(stage,True)==manifest,'Staged source mismatch')
        project=stage/'isolated_web'; compile_log=logs/'sdk_web_candidate_compile.txt'; env_log=logs/'sdk_web_candidate_envdump.txt'
        run_logged([pio,'run','-d',project,'-e',ENV],project,env,compile_log,900)
        run_logged([pio,'run','-d',project,'-e',ENV,'-t','envdump'],project,env,env_log,120)
        files=project/'.pio/build'/ENV; fw=files/'firmware.bin'; elf=files/'firmware.elf'; table=files/'partitions.bin'
        require(MARKER in fw.read_bytes() and BANNER in fw.read_bytes(),'Missing synthetic firmware identity')
        symbols=subprocess.run([str(nm),'--defined-only','--demangle',str(elf)],check=True,capture_output=True,text=True,timeout=60).stdout
        (logs/'sdk_web_candidate_symbols.txt').write_text(symbols);check_symbols(symbols)
        layout=binary_layout(table.read_bytes());check_layout(layout);require(layout==csv_layout((project/'partitions_web_4mb.csv').read_text()),'Partition mismatch')
        budget=image_budget(compile_log.read_text(),fw.stat().st_size)
        require(budget['static_ram']['remaining_bytes']>=32768,'Static RAM leaves less than the requested service stack')
        raw=env_log.read_text();require(re.search(r"['\"]ESP32_APP_OFFSET['\"]\s*:\s*['\"]0x10000['\"]",raw),'Unexpected app offset')
        expected={0x1000:files/'bootloader.bin',0x8000:table,0xe000:core/'packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin'}
        for offset,path in extra_images(raw).items():
            path=path.replace('${BUILD_DIR}',str(files)).replace('$BUILD_DIR',str(files))
            require((project/path).resolve()==expected[offset].resolve(),'Unexpected flash input')
        paths={**expected,0x10000:fw}; data={off:p.read_bytes() for off,p in paths.items()}
        image(data[0x1000],'bootloader');image(data[0x10000],'application')
        require(len(data[0x1000])<=0x7000 and len(data[0xe000])==0x2000 and fixed_compatible('boot_app0.bin',data[0xe000]),'Invalid framework flash image')
        parts=[dict(path=paths[o].name,offset=o,bytes=len(data[o]),sha256=digest(data[o])) for o in sorted(paths)]
        commit=os.environ['GITHUB_SHA'];run=os.environ['GITHUB_RUN_ID'];attempt=os.environ['GITHUB_RUN_ATTEMPT']
        require(re.fullmatch('[0-9a-f]{40}',commit) and run.isdecimal() and attempt.isdecimal(),'Missing run provenance')
        evidence=dict(schema_version=1,source_sha256=manifest,elf_sha256=digest(elf.read_bytes()),firmware_sha256=digest(data[0x10000]),partition_budget=budget,project_translation_units=['isolated_web/src/main.cpp'],physical_authority=False,hardware_qualified=False,source_commit=commit,run_id=run,run_attempt=attempt)
        meta=dict(schema_version=1,kind='isolated-web-usb-candidate',firmware_version='WP60 RC10-integrated',release_protocol='wp60-web-usb-candidate-v1',chip='esp32',flash_size_bytes=4194304,flash_mode='dio',flash_frequency_hz=40000000,monitor_baud=115200,machine_firmware=False,synthetic_only=True,hardware_qualified=False,requires_isolated_usb_module=True,automatic_erase=False,warning=WARNING,source_commit=commit,github_run_id=run,github_run_attempt=attempt,parts=parts,partitions=[dict(name=n,type=t,subtype=s,offset=o,size=z,flags=f) for n,t,s,o,z,f in layout])
        out.mkdir(); package=out/NAME
        with zipfile.ZipFile(package,'x',zipfile.ZIP_DEFLATED) as z:
            for off,blob in data.items():z.writestr(paths[off].name,blob)
            z.writestr('manifest.json',json.dumps(meta,indent=2)+'\n');z.writestr('composition-evidence.json',json.dumps(evidence,indent=2)+'\n')
            z.writestr('README.txt',WARNING+'\n\nOpen captive fallback AP or browser/USB-configured test-network station. Both HTTP and HTTPS support the synthetic dashboard and all test API routes. No web login password. HTTP exposes passwords in plaintext; prefer HTTPS and verify the certificate fingerprint on USB serial. Explicit opt-in test Wi-Fi storage is unencrypted. Test-only profile and brew-setting A/B storage. No calibration authority or machine driver. No physical qualification.\n')
        (out/(NAME+'.sha256')).write_text(digest(package.read_bytes())+'  '+NAME+'\n')
        verify(out,source,commit,run,attempt)
        (logs/'sdk_web_candidate_evidence.json').write_text(json.dumps(evidence,indent=2)+'\n')
        print('Separate RC10-integrated USB web candidate compiled and inspected; no hardware testing.')


def verify(out,source,commit,run,attempt,diagnostics=None):
    _,image,fixed_compatible=package_helpers(); package=out/NAME
    require({p.name for p in out.iterdir()}=={NAME,NAME+'.sha256'},'Unexpected candidate assets')
    require((out/(NAME+'.sha256')).read_text()==digest(package.read_bytes())+'  '+NAME+'\n','Candidate ZIP hash mismatch')
    with zipfile.ZipFile(package) as z:
        names={'bootloader.bin','partitions.bin','boot_app0.bin','firmware.bin','manifest.json','composition-evidence.json','README.txt'}
        require(len(z.namelist())==7 and set(z.namelist())==names and z.testzip() is None,'Invalid candidate ZIP')
        m=json.loads(z.read('manifest.json'));e=json.loads(z.read('composition-evidence.json'))
        for key,value in dict(schema_version=1,firmware_version='WP60 RC10-integrated',release_protocol='wp60-web-usb-candidate-v1',kind='isolated-web-usb-candidate',chip='esp32',flash_size_bytes=4194304,flash_mode='dio',flash_frequency_hz=40000000,monitor_baud=115200,source_commit=commit,github_run_id=run,github_run_attempt=attempt,warning=WARNING).items(): require(m.get(key)==value,'Candidate metadata mismatch '+key)
        for key,value in dict(machine_firmware=False,hardware_qualified=False,synthetic_only=True,requires_isolated_usb_module=True,automatic_erase=False).items():require(m.get(key) is value,'Candidate authority mismatch '+key)
        require(e.get('source_sha256')==inspect_source(source) and e.get('source_commit')==commit and e.get('run_id')==run and e.get('run_attempt')==attempt,'Candidate provenance mismatch')
        require(e.get('physical_authority') is False and e.get('hardware_qualified') is False and e.get('project_translation_units')==['isolated_web/src/main.cpp'] and re.fullmatch('[0-9a-f]{64}',e.get('elf_sha256','')),'Invalid inspection evidence')
        part_map={'bootloader.bin':0x1000,'partitions.bin':0x8000,'boot_app0.bin':0xe000,'firmware.bin':0x10000}
        expected=[dict(path=n,offset=o,bytes=len(z.read(n)),sha256=digest(z.read(n))) for n,o in part_map.items()]
        require(m.get('parts')==expected,'Candidate part mismatch')
        fw=z.read('firmware.bin'); image(fw,'application');image(z.read('bootloader.bin'),'bootloader')
        require(MARKER in fw and BANNER in fw and digest(fw)==e.get('firmware_sha256') and len(fw)<=0x1c0000,'Invalid candidate application')
        require(len(z.read('bootloader.bin'))<=0x7000 and fixed_compatible('boot_app0.bin',z.read('boot_app0.bin')),'Invalid framework images')
        layout=binary_layout(z.read('partitions.bin'));check_layout(layout)
        require(m.get('partitions')==[dict(name=n,type=t,subtype=s,offset=o,size=size,flags=f) for n,t,s,o,size,f in layout],'Candidate partition manifest mismatch')
        budget=e.get('partition_budget',{});require(budget.get('binary_bytes')==len(fw) and budget.get('static_ram',{}).get('remaining_bytes',0)>=32768,'Candidate memory evidence mismatch')
    if diagnostics is not None:
        with zipfile.ZipFile(diagnostics) as z:
            require(json.loads(z.read("sdk_web_candidate_evidence.json"))==e,"Candidate differs from archived inspection evidence")
            require(all(n in z.namelist() for n in ("sdk_web_candidate_compile.txt","sdk_web_candidate_envdump.txt","sdk_web_candidate_symbols.txt")),"Missing candidate inspection logs")
            check_symbols(z.read("sdk_web_candidate_symbols.txt").decode())
            require(image_budget(z.read("sdk_web_candidate_compile.txt").decode(),len(fw))==budget,"Candidate size report differs from archived compile log")
    return True


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source',type=Path,default=PORT);p.add_argument('--verify',type=Path);p.add_argument('--diagnostics',type=Path);a=p.parse_args()
    if a.verify:verify(a.verify,a.source,os.environ['GITHUB_SHA'],os.environ['GITHUB_RUN_ID'],os.environ['GITHUB_RUN_ATTEMPT'],a.diagnostics);print('RC10-integrated independent web candidate package verified.')
    else:print(f'RC10-integrated web source inspected: {len(inspect_source(a.source))} allowlisted files; no target compile.')
if __name__=='__main__':main()
