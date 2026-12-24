#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp52-') as tmp:
    for source in ('test_wp52_runtime_integration.cpp','test_profile_brew.cpp'):
        exe=pathlib.Path(tmp)/source.replace('.cpp','')
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target'/source),'-o',str(exe)],check=True,timeout=120)
        subprocess.run([str(exe)],check=True,timeout=120)
