#!/usr/bin/env python3
"""Supplementary composition evidence; never electrical safety proof."""
import argparse,configparser,hashlib,json,pathlib,subprocess,datetime
MARKER=b'GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED'
REVISION_MARKER=b'WP60 NETWORK RUNTIME - WP54-compatible release protocol v1'
FORBIDDEN=('gaggia_','launchShadowTasks','EspDisplayRx','EspAcquisition','zeroEdge(', 'alarmExpired(', 'gaggia::target::physical','WiFiClass::begin','gpio_isr_handler_add')
def check_symbols(text):
    bad=[line for line in text.splitlines() if any(x in line for x in FORBIDDEN) and (' T ' in line or ' t ' in line or ' W ' in line)]
    assert not bad, '\n'.join(bad)
    assert 'controller(void*)' in text and 'services(void*)' in text and 'networkWorker(void*)' in text, 'missing runtime tasks'
    assert 'mbedtls_ssl_handshake_step' in text and 'WiFiAPClass::softAP' in text and 'esp_wifi_start' in text, 'missing actual TLS / AP symbols'
    return {'machine_driver_symbols':0,'forced_anchors':0,'runtime_tasks':3}
def inspect_source(root):
    c=configparser.ConfigParser(interpolation=None);c.read(root/'platformio.ini');assert c.sections()==['env:esp32-wroom-runtime-bench']; e=c[c.sections()[0]]
    assert e['framework']=='arduino' and e['board']=='esp32dev' and e['platform']=='espressif32@6.12.0' and e['build_flags']=='-std=gnu++17 -fno-fast-math'
    assert set(e)=={'platform','board','framework','platform_packages','build_unflags','build_flags','monitor_speed'}
    files={p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file() and '.pio' not in p.relative_to(root).parts}
    assert 'platformio.ini' in files and 'src/main.cpp' in files and 'include/BenchScenario.h' in files
    assert len(files)==30 and all(n in ('platformio.ini','src/main.cpp') or n.startswith('include/') and n.endswith('.h') for n in files)
    for name in files-{'platformio.ini'}:
        s=(root/name).read_text()
        assert all(token not in s for token in ('digitalWrite(', 'pinMode(', 'gpio_set_', 'attachInterrupt(', 'launchShadowTasks(', 'LittleFS.', 'Preferences ', 'WiFi.begin(', 'WIFI_STA', 'WIFI_AP_STA', 'esp_wifi_connect(', 'esp_wifi_set_storage(WIFI_STORAGE_FLASH')),name
        if name!='include/BenchNetwork.h':assert 'WiFi.' not in s and '#include <WiFi.h>' not in s,name
    main=(root/'src/main.cpp').read_text(); network=(root/'include/BenchNetwork.h').read_text()
    assert MARKER.decode() in main and REVISION_MARKER.decode() in main
    assert 'WiFi.persistent(false)' in network and 'WiFi.mode(WIFI_AP)' in network and 'mbedtls_ssl_handshake_step' in network
    assert 'WiFi.softAP("Gaggia-WP60-USB",nullptr,6,false,1)' in network and 'local.sin_port=htons(80)' in network and 'local.sin_port=htons(443)' in network
    assert main.count('xTaskCreatePinnedToCore(')==3
    assert 'services,"bench_service",11264,nullptr,3,&serviceHandle,0' in main and 'networkWorker,"bench_network",14336,nullptr,2,&networkHandle,0' in main
    assert 'network.step(' not in main[main.index('void services('):main.index('void networkWorker(')]
    assert 'WiFi' not in main[main.index('void controller('):main.index('void services(')]
    return {'translation_units':['src/main.cpp'],'project_machine_driver_sources':0,'synthetic_controller_headers':25,'forced_anchors':0,'hardware_qualification':False,'synthetic_only':True,'development_revision':60,'network_bench':True,'network_transport':'http-and-tls12-open-ap-only','project_task_count_excludes_sdk_tasks':True}
def main():
    p=argparse.ArgumentParser();p.add_argument('--root',type=pathlib.Path,required=True)
    for n in ('elf','bin','nm','out'):p.add_argument('--'+n,type=pathlib.Path)
    a=p.parse_args();r=inspect_source(a.root)
    if a.elf:
        assert a.bin and a.nm and a.out
        data=a.bin.read_bytes();assert MARKER in data and REVISION_MARKER in data
        text=subprocess.run([str(a.nm),'--defined-only','--demangle',str(a.elf)],check=True,capture_output=True,text=True,timeout=30).stdout
        r.update(check_symbols(text));r.update(build_completed_utc=datetime.datetime.fromtimestamp(a.bin.stat().st_mtime,datetime.timezone.utc).isoformat(timespec="seconds"),binary_bytes=len(data),binary_sha256=hashlib.sha256(data).hexdigest(),elf_sha256=hashlib.sha256(a.elf.read_bytes()).hexdigest());a.out.write_text(json.dumps(r,indent=2)+'\n')
    else:
        fixture='4000 t controller(void*)\n4001 t services(void*)\n4002 T mbedtls_ssl_handshake_step\n4003 T WiFiAPClass::softAP(char const*)\n4004 T esp_wifi_start\n4005 t networkWorker(void*)'
        assert check_symbols(fixture)['runtime_tasks']==3
        for bad in ['4000 T gaggia_task_health_link_check','4000 T launchShadowTasks()','4000 T WiFiClass::begin()']:
            try:check_symbols(fixture+'\n'+bad)
            except AssertionError:pass
            else:raise AssertionError('bad symbol accepted')
    if not a.elf:
        from qualification_ledger import check
        ledger=pathlib.Path(__file__).resolve().parents[3]/"WP60-PHYSICAL-QUALIFICATION.json"
        print(json.dumps(check(json.loads(ledger.read_text()))))
    print(json.dumps(r,indent=2))
if __name__=='__main__':main()
