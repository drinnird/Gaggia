#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp30-') as tmp:
    for name in ('test_web_connection','test_usb_passwordless'):
        exe=pathlib.Path(tmp)/name
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target'/f'{name}.cpp'),'-lcrypto','-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True,timeout=180)

    exe=pathlib.Path(tmp)/'operational-http'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-DGAGGIA_OPERATIONAL_HTTP=1','-DGAGGIA_OPERATIONAL_GZIP=1',str(HERE/'target/test_web_connection.cpp'),'-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=180)
