#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp40-') as tmp:
    exe=pathlib.Path(tmp)/'persistence-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_persistence_owner.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'rc10-pre8-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_rc10_pre8.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'rc10-pre9-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_rc10_pre9.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'stop-nvs-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I',str(HERE/'host/nvs_test_shim'),str(HERE/'target/test_stop_preference_nvs.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'display-nvs-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-I',str(HERE/'host/nvs_test_shim'),str(HERE/'target/test_display_preferences.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'deferred-preferences-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_deferred_preferences.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'machine-name-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_machine_name.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
