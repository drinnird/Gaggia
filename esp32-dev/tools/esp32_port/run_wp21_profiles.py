#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp21-') as tmp:
    exe=pathlib.Path(tmp)/'profile-library'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_profile_library.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=90)
