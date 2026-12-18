#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp50-') as tmp:
    data=pathlib.Path(tmp)/'recipes.jsonl';exe=pathlib.Path(tmp)/'adaptive-guide-test'
    subprocess.run(['node',str(HERE/'web/test_adaptive_guide.js'),str(data)],check=True,timeout=30)
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_adaptive_guide.cpp'),'-o',str(exe)],check=True,timeout=120)
    subprocess.run([str(exe),str(data)],check=True,timeout=120)
