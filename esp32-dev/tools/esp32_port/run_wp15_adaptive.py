#!/usr/bin/env python3
"""Required adaptive pressure planner shadow regression."""
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp15-adaptive-') as t:
    exe=pathlib.Path(t)/'runtime'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_adaptive_relief.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
