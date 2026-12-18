#!/usr/bin/env python3
"""Required nonblocking relief, popup encoding and scheduled runtime checks."""
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp14-runtime-') as t:
    exe=pathlib.Path(t)/'runtime'
    subprocess.run(['g++','-std=gnu++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_relief_display_runtime.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
