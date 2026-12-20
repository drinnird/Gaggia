#!/usr/bin/env python3
"""Required legacy behavioral gate, in addition to all cumulative tests."""
import argparse,pathlib,subprocess,tempfile,shutil,sys
HERE=pathlib.Path(__file__).resolve().parent
ROOT=HERE.parents[1]
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);a=p.parse_args()
with tempfile.TemporaryDirectory(prefix='gaggia-wp12-behavior-') as t:
    t=pathlib.Path(t); work=t/'src';shutil.copytree(a.source,work,ignore=shutil.ignore_patterns('.git','.pio','node_modules','__pycache__'))
    subprocess.run(['git','apply',str(ROOT/'review-patches/B03-zero-pressure.patch')],cwd=work,check=True)
    exe=t/'behavior'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie','-I',str(HERE/'host/shims'),'-I',str(work/'src'),'-I',str(work/'src/peripherals'),'-I',str(work/'lib/Common'),str(HERE/'host/test_legacy_behavior.cpp'),str(work/'src/peripherals/pump.cpp'),str(work/'lib/Common/profiling_phases.cpp'),str(work/'lib/Common/utils.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=120)
    thermal=t/'thermal'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie','-DSINGLE_BOARD','-include',str(HERE/'host/thermal_gpio_shim.h'),'-I',str(HERE/'host/shims'),'-I',str(work/'src'),'-I',str(work/'lib/Common'),str(HERE/'host/test_legacy_thermal.cpp'),str(work/'src/functional/just_do_coffee.cpp'),str(work/'lib/Common/utils.cpp'),'-o',str(thermal)],check=True)
    subprocess.run([str(thermal)],check=True,timeout=60)
# Compile the actual audited original factory phase builder for migration review.
subprocess.run([sys.executable,'-B',str(HERE/'profile_security/audit_factory_migration.py'),'--source',str(a.source.resolve())],check=True,timeout=90)
