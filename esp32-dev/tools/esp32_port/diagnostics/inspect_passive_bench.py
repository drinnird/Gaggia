#!/usr/bin/env python3
"""Composition and ELF evidence for isolated USB bench, never actuator qualification."""
import argparse, configparser, hashlib, json, pathlib, subprocess

MARKER=b'GAGGIA WP53 PASSIVE USB BENCH - MACHINE DISCONNECTED'

def inspect_source(root):
    config=configparser.ConfigParser(interpolation=None)
    config.read(root/'platformio.ini')
    assert config.sections()==['env:esp32-wroom-passive-bench']
    env=config[config.sections()[0]]
    assert env['framework']=='arduino' and env['board']=='esp32dev'
    assert env['platform']=='espressif32@6.12.0'
    assert env['build_flags']=='-std=gnu++17 -fno-fast-math'
    assert set(env)=={'platform','board','framework','platform_packages','build_unflags','build_flags','monitor_speed'}
    assert set(p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file() and '.pio' not in p.relative_to(root).parts)=={'platformio.ini','src/main.cpp'}
    text=(root/'src/main.cpp').read_text()
    assert MARKER.decode() in text
    # Independent, narrowly scoped translation unit: no project headers, no
    # user-defined startup hook or driver binding; this check is supplementary.
    assert all(line.startswith('#include <') and line.endswith('>') for line in text.splitlines() if line.startswith('#include'))
    assert all(token not in text for token in ('digitalWrite(', 'pinMode(', 'gpio_set_', 'attachInterrupt(', 'launchShadowTasks(', 'WiFi.', 'LittleFS.', 'Preferences ', 'gaggia::target', '#include "'))
    return {'translation_units':['src/main.cpp'],'project_machine_sources':0,'forced_anchors':0}

def check_symbols(symbols):
    forbidden=[line for line in symbols.splitlines() if 'gaggia::target::' in line or ('gaggia_' in line and '_link_check' in line)]
    assert not forbidden, '\n'.join(forbidden)
    return {'machine_symbols':0,'forced_anchors':0}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=pathlib.Path,required=True)
    p.add_argument('--elf',type=pathlib.Path);p.add_argument('--bin',type=pathlib.Path);p.add_argument('--nm',type=pathlib.Path);p.add_argument('--out',type=pathlib.Path)
    a=p.parse_args(); result=inspect_source(a.root)
    if a.elf:
        assert a.bin and a.nm and a.out
        data=a.bin.read_bytes(); assert MARKER in data and a.elf.stat().st_size
        symbols=subprocess.run([str(a.nm),'--defined-only','--demangle',str(a.elf)],check=True,capture_output=True,text=True,timeout=30).stdout
        result.update(check_symbols(symbols)); result.update({'binary_bytes':len(data),'binary_sha256':hashlib.sha256(data).hexdigest(),'elf_sha256':hashlib.sha256(a.elf.read_bytes()).hexdigest(),'hardware_qualification':False})
        a.out.write_text(json.dumps(result,indent=2)+'\n')
    else:
        assert check_symbols('4000 T setup()\n4010 T loop()')['machine_symbols']==0
        for bad in ('4000 T gaggia::target::launchShadowTasks()','4000 T gaggia_task_health_link_check'):
            try: check_symbols(bad)
            except AssertionError: pass
            else: raise AssertionError('Forbidden symbol not detected')
    print(json.dumps(result,indent=2)); print('Standalone bench composition only; no physical or machine-control qualification.')
if __name__=='__main__': main()
