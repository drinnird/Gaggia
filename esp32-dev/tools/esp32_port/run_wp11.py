#!/usr/bin/env python3
import argparse,pathlib,subprocess,sys,tempfile
HERE=pathlib.Path(__file__).resolve().parent
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);a=p.parse_args();base=a.source.resolve()
subprocess.run([sys.executable,'-B',str(HERE/'run_wp10.py'),'--source',str(base)],check=True)
flags=['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie']
with tempfile.TemporaryDirectory(prefix='gaggia-wp11-') as t:
    t=pathlib.Path(t);exe=t/'legacy_program'
    subprocess.run([*flags,'-I',str(HERE/'host/shims'),'-I',str(base/'src'),'-I',str(base/'lib/Common'),str(HERE/'host/test_legacy_program.cpp'),str(base/'lib/Common/profiling_phases.cpp'),str(base/'lib/Common/utils.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    for test in ('profile_brew','thermal_plan'):
        exe=t/test
        subprocess.run([*flags,'-Wall','-Wextra','-Werror',str(HERE/f'target/test_{test}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True,timeout=60)
print('PASS: cumulative WP11 host suite; native legacy profile shadow integration and separate thermal/fill planning; no physical output or target execution')
