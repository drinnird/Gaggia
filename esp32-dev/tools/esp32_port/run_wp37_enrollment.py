#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp37-') as tmp:
    exe=pathlib.Path(tmp)/'enrollment-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_local_enrollment.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=180)
    exe=pathlib.Path(tmp)/'protected-enrollment-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_protected_enrollment.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)

    exe=pathlib.Path(tmp)/'ordinary-enrollment-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_local_enrollment_journal.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
