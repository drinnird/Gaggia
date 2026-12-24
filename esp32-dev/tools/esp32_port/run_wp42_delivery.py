#!/usr/bin/env python3
import pathlib,subprocess,tempfile
HERE=pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='gaggia-wp42-') as tmp:
    exe=pathlib.Path(tmp)/'delivery-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined,float-cast-overflow','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_delivery_calibration.cpp'),str(HERE/'sdk_probe/src/target_delivery_calibration.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
    exe=pathlib.Path(tmp)/'live-delivery-capture-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_live_delivery_capture.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)
    subprocess.run(['python3','-B',str(HERE/'test_pack_delivery_evidence.py'),tmp],check=True)
    exe=pathlib.Path(tmp)/'delivery-import-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie',str(HERE/'target/test_delivery_import.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),str(pathlib.Path(tmp)/'bundle.gdi'),tmp],check=True,timeout=60)

    subprocess.run(['node',str(HERE/'web/test_delivery_wizard.js')],check=True)
    subprocess.run(['python3','-B',str(HERE/'test_reviewed_startup.py')],check=True)
    exe=pathlib.Path(tmp)/'runtime-calibration-test'
    subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-Wformat','-Wformat-security','-fno-fast-math','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-idirafter',str(HERE/'runtime_bench_tests/sdk_stubs'),str(HERE/'target/test_runtime_calibration.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe),tmp],check=True,timeout=60)
