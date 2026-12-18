#!/usr/bin/env python3
"""Supplementary composition evidence; never electrical safety proof."""
import argparse,configparser,hashlib,json,pathlib,subprocess
MARKER=b'GAGGIA WP54 RUNTIME USB BENCH - MACHINE DISCONNECTED'
FORBIDDEN=('gaggia_','launchShadowTasks','EspDisplayRx','EspAcquisition','zeroEdge(', 'alarmExpired(', 'gaggia::target::physical','WiFiClass::begin','gpio_isr_handler_add')
def check_symbols(text):
    bad=[line for line in text.splitlines() if any(x in line for x in FORBIDDEN) and (' T ' in line or ' t ' in line or ' W ' in line)]
    assert not bad, '\n'.join(bad)
    assert 'controller(void*)' in text and 'services(void*)' in text, 'missing runtime tasks'
    return {'machine_driver_symbols':0,'forced_anchors':0,'runtime_tasks':2}
def inspect_source(root):
    c=configparser.ConfigParser(interpolation=None);c.read(root/'platformio.ini');assert c.sections()==['env:esp32-wroom-runtime-bench']; e=c[c.sections()[0]]
    assert e['framework']=='arduino' and e['board']=='esp32dev' and e['platform']=='espressif32@6.12.0' and e['build_flags']=='-std=gnu++17 -fno-fast-math'
    assert set(e)=={'platform','board','framework','platform_packages','build_unflags','build_flags','monitor_speed'}
    files={p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file() and '.pio' not in p.relative_to(root).parts}
    assert 'platformio.ini' in files and 'src/main.cpp' in files and 'include/BenchScenario.h' in files
    assert len(files)==28 and all(n in ('platformio.ini','src/main.cpp') or n.startswith('include/') and n.endswith('.h') for n in files)
    for name in files-{'platformio.ini'}:
        s=(root/name).read_text()
        assert all(token not in s for token in ('digitalWrite(', 'pinMode(', 'gpio_set_', 'attachInterrupt(', 'launchShadowTasks(', 'WiFi.', 'LittleFS.', 'Preferences ')),name
    assert MARKER.decode() in (root/'src/main.cpp').read_text()
    return {'translation_units':['src/main.cpp'],'project_machine_driver_sources':0,'synthetic_controller_headers':25,'forced_anchors':0,'hardware_qualification':False,'synthetic_only':True}
def main():
    p=argparse.ArgumentParser();p.add_argument('--root',type=pathlib.Path,required=True)
    for n in ('elf','bin','nm','out'):p.add_argument('--'+n,type=pathlib.Path)
    a=p.parse_args();r=inspect_source(a.root)
    if a.elf:
        assert a.bin and a.nm and a.out
        data=a.bin.read_bytes();assert MARKER in data
        text=subprocess.run([str(a.nm),'--defined-only','--demangle',str(a.elf)],check=True,capture_output=True,text=True,timeout=30).stdout
        r.update(check_symbols(text));r.update(binary_bytes=len(data),binary_sha256=hashlib.sha256(data).hexdigest(),elf_sha256=hashlib.sha256(a.elf.read_bytes()).hexdigest());a.out.write_text(json.dumps(r,indent=2)+'\n')
    else:
        assert check_symbols('4000 t (anonymous namespace)::controller(void*)\n4001 t (anonymous namespace)::services(void*)')['runtime_tasks']==2
        for bad in ['4000 T gaggia_task_health_link_check','4000 T launchShadowTasks()','4000 T WiFiClass::begin()']:
            try:check_symbols('4000 t controller(void*)\n4001 t services(void*)\n'+bad)
            except AssertionError:pass
            else:raise AssertionError('bad symbol accepted')
    print(json.dumps(r,indent=2))
if __name__=='__main__':main()
