#!/usr/bin/env python3
import argparse,pathlib,subprocess,sys,tempfile
HERE=pathlib.Path(__file__).resolve().parent
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);a=p.parse_args();base=a.source.resolve()
subprocess.run([sys.executable,'-B',str(HERE/'run_wp09.py'),'--source',str(base)],check=True)
flags=['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie']
with tempfile.TemporaryDirectory(prefix='gaggia-wp10-') as t:
    t=pathlib.Path(t);exe=t/'predictive'
    subprocess.run([*flags,'-I',str(HERE/'host/shims'),'-I',str(base/'src'),'-I',str(base/'lib/Common'),str(HERE/'host/test_predictive.cpp'),str(base/'lib/Common/profiling_phases.cpp'),str(base/'lib/Common/utils.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    for test in ('brew_control','shadow_transaction'):
        exe=t/test
        subprocess.run([*flags,'-Wall','-Wextra','-Werror',str(HERE/f'target/test_{test}.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True,timeout=60)
subprocess.run([sys.executable,'-B',str(HERE/'diagnostics/test_inspect_isr.py')],check=True)
print('PASS: cumulative WP10 host suite; integrated shadow brew only, no target execution or physical outputs')
