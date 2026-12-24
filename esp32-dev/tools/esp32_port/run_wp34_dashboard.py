#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
subprocess.run(['python3',str(HERE/'web/embed_dashboard.py'),'--check'],check=True)
subprocess.run(['node',str(HERE/'web/test_dashboard.js')],check=True,timeout=30)
with tempfile.TemporaryDirectory(prefix='gaggia-wp34-') as tmp:
    exe=pathlib.Path(tmp)/'dashboard-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_dashboard.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    # Exercise the exact operational gzip-only compile branch as well.
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-DGAGGIA_OPERATIONAL_GZIP=1',str(HERE/'target/test_dashboard.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    symbols=subprocess.check_output(['nm','--defined-only',str(exe)],text=True)
    assert 'DashboardGzip' in symbols and 'DashboardHtml' not in symbols
with tempfile.TemporaryDirectory(prefix='gaggia-network-clock-') as tmp:
    exe=pathlib.Path(tmp)/'network-clock'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_network_clock.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
