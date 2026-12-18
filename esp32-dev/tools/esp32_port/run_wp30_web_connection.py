#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp30-') as tmp:
    exe=pathlib.Path(tmp)/'web-connection-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_web_connection.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=180)
