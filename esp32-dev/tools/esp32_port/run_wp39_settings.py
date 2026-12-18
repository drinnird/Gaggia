#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
subprocess.run(['node',str(HERE/'web/test_machine_settings.js')],check=True,timeout=30)
with tempfile.TemporaryDirectory(prefix='gaggia-wp39-') as tmp:
    exe=pathlib.Path(tmp)/'settings-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_machine_settings.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
