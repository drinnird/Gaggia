#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp40-') as tmp:
    exe=pathlib.Path(tmp)/'persistence-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_persistence_owner.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
