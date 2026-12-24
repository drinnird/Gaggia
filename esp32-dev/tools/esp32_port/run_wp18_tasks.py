#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp18-') as t:
    exe=pathlib.Path(t)/'task-launch'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-pthread','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_task_launch.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=30)
with tempfile.TemporaryDirectory(prefix='gaggia-peripheral-boot-') as t:
    exe=pathlib.Path(t)/'peripheral-boot'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-DGAGGIA_HOST_POSIX_VFS=1','-I',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'target/test_peripheral_boot.cpp'),str(HERE/'sdk_probe/src/target_peripheral_boot.cpp'),str(HERE/'sdk_probe/src/target_local_enrollment.cpp'),'-o',str(exe)],check=True)
    for mode in ('flash','launch','success','calibration'):
        subprocess.run([str(exe),mode],check=True,timeout=30)
    print('PASS: actual boot adapter rejects unexpected flash capacity and task launch failure')
