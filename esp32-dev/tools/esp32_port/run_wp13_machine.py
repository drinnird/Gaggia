#!/usr/bin/env python3
"""Required integrated machine shadow regression. No hardware or network."""
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp13-machine-') as t:
    exe=pathlib.Path(t)/'machine'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_machine_shadow.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
