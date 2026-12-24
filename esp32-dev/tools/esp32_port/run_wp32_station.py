#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp32-') as tmp:
    exe=pathlib.Path(tmp)/'station-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_station_owner.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
with tempfile.TemporaryDirectory(prefix='gaggia-station-rejoin-') as tmp:
    exe=pathlib.Path(tmp)/'rejoin-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_station_rejoin.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only','-I',str(HERE/'runtime_bench_tests/station_sdk_stubs'),str(HERE/'sdk_probe/src/target_station.cpp')],check=True)
subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsyntax-only','-DGAGGIA_OPERATIONAL_HTTP=1','-I',str(HERE/'runtime_bench_tests/station_sdk_stubs'),str(HERE/'sdk_probe/src/target_station.cpp')],check=True)
print('PASS: actual station service host syntax audit, TLS and native HTTP (SDK declarations only).')
