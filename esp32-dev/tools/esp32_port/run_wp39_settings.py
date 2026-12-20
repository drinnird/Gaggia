#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
subprocess.run(['node',str(HERE/'web/test_machine_settings.js')],check=True,timeout=30)
with tempfile.TemporaryDirectory(prefix='gaggia-wp39-') as tmp:
    exe=pathlib.Path(tmp)/'settings-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_machine_settings.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)

with tempfile.TemporaryDirectory(prefix='gaggia-thermal-prefs-') as tmp:
    exe=pathlib.Path(tmp)/'thermal-preferences-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_thermal_preferences.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)

# Consolidated functional regression: existing controller, local journal and
# worker exchange. Not physical or SDK qualification; mandatory stage set unchanged.
with tempfile.TemporaryDirectory(prefix='gaggia-functional-closure-') as tmp:
    exe=pathlib.Path(tmp)/'functional-closure-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_functional_closure.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)

# Workspace admission and lifetime under allocation faults; same existing gate.
with tempfile.TemporaryDirectory(prefix='gaggia-sdk-memory-') as tmp:
    exe=pathlib.Path(tmp)/'workspace-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_sdk_memory_workspaces.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
