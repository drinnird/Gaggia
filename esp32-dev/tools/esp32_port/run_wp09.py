#!/usr/bin/env python3
import argparse,pathlib,subprocess,sys,tempfile,shutil
HERE=pathlib.Path(__file__).resolve().parent
ROOT=HERE.parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);a=p.parse_args()
subprocess.run([sys.executable,'-B',str(HERE/'run_wp08.py'),'--source',str(a.source.resolve())],check=True)
with tempfile.TemporaryDirectory(prefix='gaggia-wp09-') as t:
    t=pathlib.Path(t); work=t/'src';shutil.copytree(a.source,work,ignore=shutil.ignore_patterns('.git','.pio','node_modules'))
    subprocess.run(['git','apply',str(ROOT/'review-patches/B03-zero-pressure.patch')],cwd=work,check=True)
    exe=t/'pump_regulation'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie','-I',str(HERE/'host/shims'),'-I',str(work/'src'),'-I',str(work/'src/peripherals'),'-I',str(work/'lib/Common'),str(HERE/'host/test_pump_regulation.cpp'),str(work/'src/peripherals/pump.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
    exe=t/"flow_integration"
    subprocess.run(["g++","-std=c++17","-O1","-g","-Wall","-Wextra","-Werror","-fno-fast-math","-fsanitize=address,undefined,float-cast-overflow","-fno-sanitize-recover=all","-no-pie",str(HERE/"target/test_flow_integration.cpp"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('PASS: cumulative WP09 host suite; no actuator output or target execution')
