#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp24-') as tmp:
    exe=pathlib.Path(tmp)/'native-json-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-pthread',str(HERE/'target/test_native_profile_json.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=90)
