#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp52-') as tmp:
    exe=pathlib.Path(tmp)/'runtime-integration'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_wp52_runtime_integration.cpp'),'-o',str(exe)],check=True,timeout=120)
    subprocess.run([str(exe)],check=True,timeout=120)
