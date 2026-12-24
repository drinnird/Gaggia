#!/usr/bin/env python3
import pathlib, subprocess, tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp31-') as tmp:
    tmp=pathlib.Path(tmp); exe=tmp/'https-test'; cert=tmp/'cert.pem'; key=tmp/'key.pem'
    # Test-only ephemeral certificate; never packaged or logged.
    subprocess.run(['openssl','req','-x509','-newkey','ec','-pkeyopt','ec_paramgen_curve:P-256','-nodes','-days','1','-subj','/CN=gaggia.local','-addext','subjectAltName=DNS:gaggia.local','-keyout',str(key),'-out',str(cert)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_https_lifecycle.cpp'),'-lssl','-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe),str(cert),str(key)],check=True,timeout=180)
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-DGAGGIA_OPERATIONAL_GZIP=1',str(HERE/'target/test_https_lifecycle.cpp'),'-lssl','-lcrypto','-o',str(exe)],check=True)
    subprocess.run([str(exe),str(cert),str(key)],check=True,timeout=180)
